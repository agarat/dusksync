// Tests of the mod on a PC, against a simulated server with the rules of the real one.
#include "core/dusksave.hpp"
#include "clock.hpp"
#include "sync.hpp"

#include <cstdio>
#include <cstdlib>

using namespace crosssave;
using dusksync::Reply;

#define CHECK(condition) \
    do { if (!(condition)) { std::printf("  FAILED line %d: %s\n", __LINE__, #condition); ++failures; } } while (0)
static int failures;

static Bytes gci(uint8_t value) {
    Bytes data(64 + 4 * 0x2000, value);
    const char name[] = "GZ2E01\xff\x02gczelda2";
    std::fill(data.begin(), data.begin() + 64, 0);
    std::copy(name, name + sizeof(name), data.begin());
    data[0x39] = 4;
    return data;
}

struct Console : LocalStore {
    std::optional<Bytes> save;
    dusksave::ModFiles mods;
    std::string record;
    LocalStatus status = LocalStatus::Ok, applyStatus = LocalStatus::Ok;
    int applied = 0;

    std::string digest() const { return save ? dusksave::digest(*save, mods) : ""; }
    LocalIdentity identity() override {
        LocalIdentity id;
        id.status = status;
        id.hasSave = save.has_value();
        id.digest = digest();
        return id;
    }
    LocalSnapshot capture() override {
        LocalSnapshot snapshot;
        snapshot.digest = digest();
        snapshot.bytes = *dusksave::pack(*save, mods, "");
        return snapshot;
    }
    LocalCheck inspect(const Bytes&) override { std::abort(); }
    LocalCheck apply(const Bytes& bytes, const std::optional<std::string>& expected, bool conversion) override {
        LocalCheck check;
        check.status = applyStatus;
        if (applyStatus != LocalStatus::Ok) return check;
        CHECK(!conversion && expected.has_value());
        if (*expected != digest()) {
            check.status = LocalStatus::LocalChanged;
            return check;
        }
        std::string error;
        auto snapshot = dusksave::read(bytes, error);
        save = snapshot->gci;
        mods = snapshot->modFiles;
        ++applied;
        return check;
    }
    std::optional<std::string> readRecord() override { return record; }
    bool writeRecord(const std::string& text) override { record = text; return true; }
};

struct Game {
    Console console;
    Bytes head;  // what the server has
    int requests = 0, notices = 0;
    int64_t time = 0;
    bool offline = false, hold = false;
    int forced = 0;
    std::string error;
    std::function<void()> held;
    dusksync::Sync sync{console, dusksync::kEnglish,
        [this](Bytes sent, std::string base, std::function<void(Reply)> done) {
            ++requests;
            Reply reply;
            reply.ok = !offline;
            reply.status = forced ? forced : 200;
            const auto version = [](const Bytes& data) { return data.empty() ? "" : std::string(64, 'a' + data[100]); };
            if (sent == head) reply.action = "same";
            else if (sent.empty() || version(sent) == base) reply.action = "download", reply.body = head;
            else if (base == version(head)) reply.action = "uploaded", offline || forced ? void() : void(head = sent);
            else reply.action = "conflict", reply.status = 409;
            reply.version = version(head);
            reply.error = error;
            if (hold) held = [done, reply] { done(reply); };
            else done(reply);
        },
        [this](const std::string&) { ++notices; }};

    void run(int seconds) { for (int i = 0; i < seconds; ++i) sync.tick(time += 1000); }
    void play(uint8_t value) { console.save = gci(value); sync.saved(time); }
};

int main() {
    { std::puts("opening the game downloads the save and keeps the data of other mods");
      Game g; g.head = gci(2); g.console.save = gci(1); g.console.record = std::string(64, 'b');
      g.console.mods["other.mod"] = {'{', '}'};
      g.sync.now(); g.run(5);
      CHECK(g.console.save == gci(2)); CHECK(g.console.mods.size() == 1);
      CHECK(g.console.record == std::string(64, 'c')); CHECK(g.notices == 1); CHECK(g.requests == 1); }
    { std::puts("it also downloads without a local save");
      Game g; g.head = gci(2); g.sync.now(); g.run(5); CHECK(g.console.save == gci(2)); }
    { std::puts("it uploads shortly after saving, only once");
      Game g; g.head = gci(1); g.console.save = gci(1); g.sync.now(); g.run(5);
      g.play(2); g.run(2); g.play(3); g.run(2); CHECK(g.requests == 1); g.run(30);
      CHECK(g.requests == 2); CHECK(g.head == gci(3)); CHECK(g.console.record == std::string(64, 'd')); CHECK(g.notices == 2); }
    { std::puts("while playing it waits for the menu to replace, and tells once");
      Game g; g.head = gci(2); g.console.save = gci(1); g.console.record = std::string(64, 'b');
      g.console.applyStatus = LocalStatus::InGame; g.sync.now(); g.run(30);
      CHECK(g.console.save == gci(1)); CHECK(g.notices == 1); CHECK(g.requests == 1);
      g.console.applyStatus = LocalStatus::Ok; g.run(5); CHECK(g.console.save == gci(2)); }
    { std::puts("saving before the replacement loses no progress");
      Game g; g.head = gci(2); g.console.save = gci(1); g.console.record = std::string(64, 'b');
      g.console.applyStatus = LocalStatus::InGame; g.sync.now(); g.run(5);
      g.play(3); g.console.applyStatus = LocalStatus::Ok; g.run(30);
      CHECK(g.console.save == gci(3)); CHECK(g.head == gci(2)); CHECK(g.console.applied == 0);
      CHECK(g.notices == 2); CHECK(g.requests == 2); }
    { std::puts("saving during a transfer sends again");
      Game g; g.head = gci(1); g.console.save = gci(1); g.sync.now(); g.run(5);
      g.play(2); g.hold = true; g.run(10); g.play(3); g.hold = false; CHECK(g.held); if (g.held) g.held(); g.run(30);
      CHECK(g.head == gci(3)); CHECK(g.console.record == std::string(64, 'd')); }
    { std::puts("without network it retries calmly, and uploads when it returns");
      Game g; g.head = gci(1); g.console.save = gci(1); g.sync.now(); g.run(5);
      g.offline = true; g.play(2); g.run(600); CHECK(g.requests >= 5 && g.requests <= 15);
      g.offline = false; g.run(120); CHECK(g.head == gci(2)); CHECK(g.notices == 3); }
    { std::puts("a cut of a few seconds is not announced");
      Game g; g.head = gci(1); g.console.save = gci(1); g.offline = true; g.sync.now(); g.run(5); CHECK(g.requests == 1);
      CHECK(g.notices == 0); g.offline = false; g.run(15); CHECK(g.requests == 2); CHECK(g.notices == 1);
      CHECK(g.sync.message() == dusksync::kEnglish.same); }
    { std::puts("a rejected key is not tried again until the next save");
      Game g; g.console.save = gci(1); g.forced = 401; g.error = "unauthorized"; g.sync.now(); g.run(600); CHECK(g.requests == 1);
      CHECK(g.console.record.empty());
      CHECK(g.sync.message() == dusksync::kEnglish.unauthorized); }
    { std::puts("a page that is not Dusksync changes nothing");
      Game g; g.console.save = gci(1); g.forced = 404; g.sync.now(); g.run(60); CHECK(g.requests == 1);
      CHECK(g.sync.message() == dusksync::kEnglish.unknown); CHECK(g.console.save == gci(1)); }
    { std::puts("it waits until the disc is ready");
      Game g; g.head = gci(1); g.console.status = LocalStatus::NoDisc; g.sync.now(); g.run(20); CHECK(g.requests == 0);
      g.console.status = LocalStatus::Ok; g.run(20); CHECK(g.console.save == gci(1)); }
    { std::puts("a download that is not a save is not applied");
      Game g; g.head = Bytes(500, 7); g.sync.now(); g.run(20); CHECK(!g.console.save); CHECK(g.console.record.empty()); }
    { std::puts("the game's dates are shown in the console's zone, once");
      setenv("TZ", "<-03>+03:00:00", 1);
      tzset();
      const int64_t saved = int64_t{852426719} * dusksync::kTicks;  // 2027-01-05 01:11:59 UTC
      dusksync::Date date{59, 11, 1, 5, 0, 2027, 2, 4, 250, 7};
      dusksync::to_local(saved, date);
      CHECK(date.hour == 22); CHECK(date.min == 11); CHECK(date.mday == 4); CHECK(date.mon == 0); CHECK(date.year == 2027);
      CHECK(date.wday == 1); CHECK(date.yday == 3); CHECK(date.msec == 250); CHECK(date.usec == 7);
      dusksync::to_local(saved, date);  // an edition that already converts it
      CHECK(date.hour == 22); CHECK(date.mday == 4);
      dusksync::Date time{5, 0, 1, 1, 0, 2000, 6, 0, 0, 0};  // 1:00:05 of play, not a date
      dusksync::to_local(int64_t{3605} * dusksync::kTicks, time);
      CHECK(time.hour == 1); CHECK(time.year == 2000); }
    std::printf("%d failures\n", failures);
    return failures != 0;
}
