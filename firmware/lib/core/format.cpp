#include "format.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace {
const char kDash[] = "\xE2\x80\x94";  // em dash

void put(char* out, size_t len, const char* s) {
  if (len == 0) return;
  snprintf(out, len, "%s", s);
  utf8_truncate(out, len - 1);
}
}  // namespace

void utf8_truncate(char* s, size_t max_bytes) {
  size_t n = strlen(s);
  if (n <= max_bytes) return;
  size_t cut = max_bytes;
  // Step back over continuation bytes (10xxxxxx) so the cut lands on a code point start.
  while (cut > 0 && (static_cast<unsigned char>(s[cut]) & 0xC0) == 0x80) --cut;
  s[cut] = '\0';
}

void format_duration(int32_t seconds, char* out, size_t len, bool clock) {
  if (len == 0) return;
  if (seconds < 0) return put(out, len, kDash);
  const int32_t h = seconds / 3600, m = (seconds % 3600) / 60, s = seconds % 60;
  if (clock) {
    if (h > 0) snprintf(out, len, "%ld:%02ld:%02ld", (long)h, (long)m, (long)s);
    else snprintf(out, len, "%ld:%02ld", (long)m, (long)s);
  } else {
    if (h > 0) snprintf(out, len, "%ldh %ldm", (long)h, (long)m);
    else snprintf(out, len, "%ldm", (long)m);
  }
}

void format_temp(float celsius, char* out, size_t len) {
  if (len == 0) return;
  if (std::isnan(celsius)) return put(out, len, kDash);
  char b[16];
  snprintf(b, sizeof b, "%ld\xC2\xB0", lroundf(celsius));
  put(out, len, b);
}

void format_gb(uint32_t mb, char* out, size_t len) {
  if (len == 0) return;
  const uint32_t tenths = (mb * 10ULL + 512) / 1024;
  snprintf(out, len, "%lu.%lu", (unsigned long)(tenths / 10), (unsigned long)(tenths % 10));
}

void format_ago(uint32_t seconds, char* out, size_t len) {
  if (len == 0) return;
  if (seconds < 60) return put(out, len, "just now");
  if (seconds < 3600) snprintf(out, len, "%lu min ago", (unsigned long)(seconds / 60));
  else snprintf(out, len, "%lu h ago", (unsigned long)(seconds / 3600));
}
