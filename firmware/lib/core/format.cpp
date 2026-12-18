#include "format.h"

#include <strings.h>

#include <cctype>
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

void format_rpm(float rpm, char* out, size_t len) {
  if (len == 0) return;
  if (std::isnan(rpm)) return put(out, len, kDash);
  snprintf(out, len, "%ld", lroundf(rpm));
}

int fan_ring_percent(float rpm, float& peak, float floor_rpm) {
  if (std::isnan(rpm) || rpm <= 0) return 0;
  if (rpm > peak) peak = rpm;
  const float scale = peak > floor_rpm ? peak : floor_rpm;
  const long pct = lroundf(100.0f * rpm / scale);
  return pct > 100 ? 100 : static_cast<int>(pct);
}

int temp_ring_percent(float celsius) {
  if (std::isnan(celsius) || celsius <= 0) return 0;
  const long pct = lroundf(celsius);
  return pct > 100 ? 100 : static_cast<int>(pct);
}

void format_ago(uint32_t seconds, char* out, size_t len) {
  if (len == 0) return;
  if (seconds < 60) return put(out, len, "just now");
  if (seconds < 3600) snprintf(out, len, "%lu min ago", (unsigned long)(seconds / 60));
  else snprintf(out, len, "%lu h ago", (unsigned long)(seconds / 3600));
}

void macro_label(const char* name, const char* prefix, char* out, size_t len) {
  if (len == 0) return;
  out[0] = 0;
  if (!name) return;
  bool stripped = false;
  if (prefix && *prefix) {
    size_t n = strlen(prefix);
    if (strncasecmp(name, prefix, n) == 0) {
      name += n;
      stripped = true;
    }
  }
  size_t o = 0;
  while (*name && o + 1 < len) {
    while (*name == '_') ++name;
    const char* end = name;
    while (*end && *end != '_') ++end;
    if (end == name) break;
    if (o > 0 && o + 1 < len) out[o++] = ' ';
    const bool keep = stripped && (end - name) <= 4;  // material names
    for (const char* c = name; c < end && o + 1 < len; ++c) {
      const unsigned char ch = static_cast<unsigned char>(*c);
      out[o++] = static_cast<char>((keep || c == name) ? toupper(ch) : tolower(ch));
    }
    name = end;
  }
  out[o] = 0;
}
