#pragma once
// Display formatting shared by pages. Every function always NUL-terminates `out`.
#include <cstddef>
#include <cstdint>

// clock=false: "1h 12m" / "12m". clock=true: "3:40" / "1:02:05". Negative → "—".
void format_duration(int32_t seconds, char* out, size_t len, bool clock);
// Whole degrees: "62°"; NAN → "—".
void format_temp(float celsius, char* out, size_t len);
// Megabytes as gigabytes (1024), one decimal: 18841 → "18.4".
void format_gb(uint32_t mb, char* out, size_t len);
// Cuts `s` to at most max_bytes bytes without splitting a UTF-8 code point.
void utf8_truncate(char* s, size_t max_bytes);
// "just now" (< 60 s), "3 min ago", "2 h ago".
void format_ago(uint32_t seconds, char* out, size_t len);
