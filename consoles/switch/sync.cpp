#include "sync.hpp"

#include "core/dusksave.hpp"

namespace dusksync {
namespace {

using crosssave::LocalStatus;
namespace dusksave = crosssave::dusksave;

constexpr int64_t kAfterSaveMs = 4000;  // the game may write several times in a row
constexpr int64_t kNotReadyMs = 5000;
constexpr int64_t kMenuMs = 2000;
constexpr int64_t kFirstRetryMs = 10000;  // a short cut: nothing to announce yet
constexpr int64_t kOfflineMs = 60000;

bool valid_version(const std::string& text) {
    return text.size() == 64 && text.find_first_not_of("0123456789abcdef") == std::string::npos;
}

bool not_ready(LocalStatus status) {
    return status == LocalStatus::NoDisc || status == LocalStatus::NoCard || status == LocalStatus::Busy;
}

}  // namespace

const char* Sync::explain(const std::string& error) const {
    if (error.empty()) return m_words.unknown;
    if (error == "unauthorized") return m_words.unauthorized;
    if (error == "wrong_region") return m_words.region;
    if (error == "not_a_save") return m_words.notSave;
    if (error == "empty_save" || error == "save_damaged") return m_words.empty;
    return m_words.server;
}

void Sync::say(std::string message, bool notify) {
    m_message = std::move(message);
    if (notify) m_notify(m_message);
}

void Sync::saved(int64_t time) {
    m_download.reset();  // it was meant for a save that is no longer the current one
    m_due = time + kAfterSaveMs;
}

void Sync::tick(int64_t time) {
    m_time = time;
    if (m_busy || !m_due || time < *m_due) return;
    m_due.reset();
    if (m_download) apply();
    else start();
}

void Sync::start() {
    const auto identity = m_local.identity();
    Bytes gci;
    m_sent = {};
    m_sent.status = identity.status;
    m_sent.message = identity.message;
    if (identity.status == LocalStatus::Ok && identity.hasSave) m_sent = m_local.capture();
    if (m_sent.status != LocalStatus::Ok) {
        if (not_ready(m_sent.status)) m_due = m_time + kNotReadyMs;
        return say(m_words.unreadable + m_sent.message, !not_ready(m_sent.status));
    }
    if (identity.hasSave) {
        std::string error;
        auto snapshot = dusksave::read(m_sent.bytes, error);
        if (!snapshot) return say(m_words.unreadable + error, true);
        gci = std::move(snapshot->gci);
    }
    auto base = m_local.readRecord().value_or("");
    if (!valid_version(base)) base.clear();
    m_busy = true;
    say(m_words.syncing);
    m_send(std::move(gci), std::move(base), [this](Reply reply) { received(reply); });
}

void Sync::received(const Reply& reply) {
    m_busy = false;
    if (!reply.ok || reply.status >= 500) {
        if (!m_due) m_due = m_time + (m_failures ? kOfflineMs : kFirstRetryMs);
        const bool second = ++m_failures == 2;
        return say(m_words.offline, second);
    }
    m_failures = 0;
    if (reply.status == 409 && reply.action == "conflict")
        return say(m_words.conflict, true);
    if (reply.status != 200)
        return say(explain(reply.error), true);
    if (reply.action == "same" && reply.version.empty()) return say(m_words.nothing);
    if (!valid_version(reply.version)) return say(m_words.unknown, true);
    if (reply.action == "same" || reply.action == "uploaded") {
        m_local.writeRecord(reply.version);
        return reply.action == "same" ? say(m_words.same) : say(m_words.uploaded, true);
    }
    const auto header = reply.action == "download" ? dusksave::parse_gci(reply.body) : std::nullopt;
    if (!header) return say(m_words.unknown, true);
    if (m_due) return;  // the game saved meanwhile: that save goes now
    std::string error;
    dusksave::ModFiles mods;
    if (!m_sent.bytes.empty())
        if (auto snapshot = dusksave::read(m_sent.bytes, error)) mods = std::move(snapshot->modFiles);
    auto packed = dusksave::pack(reply.body, mods, "");
    if (!packed) return say(m_words.unknown, true);
    m_download = Download{reply.version, std::move(*packed), m_sent.digest};
    apply();
}

void Sync::apply() {
    const auto check = m_local.apply(m_download->snapshot, m_download->expected, false);
    if (check.status == LocalStatus::InGame) {
        const bool first = !m_download->notified;
        m_download->notified = true;
        m_due = m_time + kMenuMs;
        return say(m_words.newer, first);
    }
    if (not_ready(check.status)) {
        m_due = m_time + kMenuMs;
        return;
    }
    const auto version = m_download->version;
    m_download.reset();
    if (check.status == LocalStatus::LocalChanged) return now();
    if (check.status != LocalStatus::Ok && check.status != LocalStatus::RemountFailed)
        return say(m_words.unusable + check.message, true);
    m_local.writeRecord(version);
    say(check.status == LocalStatus::Ok ? m_words.downloaded : m_words.restart, true);
}

}  // namespace dusksync
