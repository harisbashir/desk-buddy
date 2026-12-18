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
// "1250"; "—" when unknown (NAN).
void format_rpm(float rpm, char* out, size_t len);
// Ring fill for a fan, 0..100, against the fastest speed seen so far (`peak`, kept by the caller),
// or `floor_rpm` until something faster shows up. Unknown (NAN) reads 0.
int fan_ring_percent(float rpm, float& peak, float floor_rpm);
// Ring fill for a temperature: degrees Celsius out of 100, clamped. Unknown reads 0.
int temp_ring_percent(float celsius);
// Cuts `s` to at most max_bytes bytes without splitting a UTF-8 code point.
void utf8_truncate(char* s, size_t max_bytes);
// "just now" (< 60 s), "3 min ago", "2 h ago".
void format_ago(uint32_t seconds, char* out, size_t len);
// Button label for a Klipper macro: splits on "_" and title-cases words,
// LEVEL_BED → "Level Bed". When `prefix` (case-insensitive, may be null) was
// stripped, the rest names a material, so words of up to 4 letters stay upper
// case: PREHEAT_PETG → "PETG", PREHEAT_NYLON_CF → "Nylon CF".
void macro_label(const char* name, const char* prefix, char* out, size_t len);
