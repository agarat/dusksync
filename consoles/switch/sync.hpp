// Decides when to sync on the Switch. It knows nothing about the SDK, so it is tested on a PC with a simulated save.
#pragma once

#include "core/sync_types.hpp"
#include "words.hpp"

#include <functional>
#include <optional>
#include <string>

namespace dusksync {

using crosssave::Bytes;

struct Reply {
    bool ok = false;  // there was an HTTP answer
    int status = 0;
    std::string action;
    std::string version;
    std::string error;  // X-Dusksync-Error
    Bytes body;
};

// Sends the .gci (empty: there is no save) with the last synced version. Calls done once.
using Send = std::function<void(Bytes gci, std::string base, std::function<void(Reply)> done)>;
using Notify = std::function<void(const std::string&)>;

class Sync {
public:
    Sync(crosssave::LocalStore& local, const Words& words, Send send, Notify notify)
        : m_local(local), m_words(words), m_send(std::move(send)), m_notify(std::move(notify)) {}

    void now() { m_due = 0; }         // when the game opens, or on request
    void saved(int64_t time);         // the game finished saving
    void tick(int64_t time);
    const std::string& message() const { return m_message; }

private:
    struct Download {
        std::string version;
        Bytes snapshot;
        std::string expected;  // digest of the save it will replace
        bool notified = false;
    };

    void start();
    void received(const Reply& reply);
    void apply();
    const char* explain(const std::string& error) const;
    void say(std::string message, bool notify = false);

    crosssave::LocalStore& m_local;
    const Words& m_words;
    Send m_send;
    Notify m_notify;
    std::string m_message;
    std::optional<int64_t> m_due;
    std::optional<Download> m_download;
    crosssave::LocalSnapshot m_sent;  // what was sent: digest and data of other mods
    int64_t m_time = 0;
    bool m_busy = false;
    int m_failures = 0;  // in a row, for lack of network: only the second one is announced
};

}  // namespace dusksync
