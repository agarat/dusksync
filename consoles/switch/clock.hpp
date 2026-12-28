// The game shows dates in UTC on the Switch: its C++ library has no time zones there. The C library does have the console's.
#pragma once

#include <cstdint>
#include <ctime>

namespace dusksync {

constexpr int64_t kTicks = 40'500'000;  // GameCube ticks per second

struct Date { int sec, min, hour, mday, mon, year, wday, yday, msec, usec; };  // OSCalendarTime

// `date` is what the game made of `ticks`. It changes only a date that is still in UTC, and never a length of time.
inline void to_local(int64_t ticks, Date& date) {
    const std::time_t when = ticks / kTicks + 946'684'800;  // from 2000 to 1970
    std::tm utc{}, local{};
    if (date.year < 2001 || !gmtime_r(&when, &utc) || !localtime_r(&when, &local)) return;
    if (date.min != utc.tm_min || date.hour != utc.tm_hour || date.mday != utc.tm_mday) return;
    date = {local.tm_sec, local.tm_min, local.tm_hour, local.tm_mday, local.tm_mon, local.tm_year + 1900,
        local.tm_wday, local.tm_yday, date.msec, date.usec};
}

}  // namespace dusksync
