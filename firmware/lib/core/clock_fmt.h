#pragma once
// Wall-clock maths for the Home page. Input is local seconds since 1970
// (UTC epoch + the PC's UTC offset), so no time-zone database is needed.
#include <cstddef>
#include <cstdint>

struct CivilTime {
  int year, month, day;  // month 1..12
  int hour, minute, second;
  int wday;  // 0 = Sunday
};

void civil_from_unix(int64_t local_s, CivilTime& out);
// "09:05" (h24) or "2:05" with *ampm = "PM"; *ampm is "" in 24 h mode.
void format_clock(const CivilTime& t, bool h24, char* out, size_t len, const char** ampm);
// "Wed, Dec 16".
void format_date(const CivilTime& t, char* out, size_t len);
