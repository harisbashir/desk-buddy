#include "clock_fmt.h"

#include <cstdio>

void civil_from_unix(int64_t local_s, CivilTime& out) {
  int64_t days = local_s / 86400;
  int64_t rem = local_s % 86400;
  if (rem < 0) {
    rem += 86400;
    --days;
  }
  out.hour = static_cast<int>(rem / 3600);
  out.minute = static_cast<int>(rem % 3600 / 60);
  out.second = static_cast<int>(rem % 60);
  out.wday = static_cast<int>(((days % 7) + 11) % 7);  // 1970-01-01 was a Thursday
  // Howard Hinnant's days_from_civil inverse.
  const int64_t z = days + 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const int64_t doe = z - era * 146097;
  const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int64_t mp = (5 * doy + 2) / 153;
  out.day = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
  out.month = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
  out.year = static_cast<int>(yoe + era * 400 + (out.month <= 2 ? 1 : 0));
}

void format_clock(const CivilTime& t, bool h24, char* out, size_t len, const char** ampm) {
  if (h24) {
    snprintf(out, len, "%02d:%02d", t.hour, t.minute);
    if (ampm) *ampm = "";
    return;
  }
  const int h = t.hour % 12 == 0 ? 12 : t.hour % 12;
  snprintf(out, len, "%d:%02d", h, t.minute);
  if (ampm) *ampm = t.hour < 12 ? "AM" : "PM";
}

void format_date(const CivilTime& t, char* out, size_t len) {
  static const char* const kDays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  static const char* const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  const int m = t.month >= 1 && t.month <= 12 ? t.month - 1 : 0;
  const int d = t.wday >= 0 && t.wday <= 6 ? t.wday : 0;
  snprintf(out, len, "%s, %s %d", kDays[d], kMonths[m], t.day);
}
