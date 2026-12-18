#include <unity.h>

#include <cmath>
#include <cstring>

#include "format.h"

void setUp() {}
void tearDown() {}

void test_duration_hours() {
  char b[16];
  format_duration(4320, b, sizeof b, false);
  TEST_ASSERT_EQUAL_STRING("1h 12m", b);
}

void test_duration_minutes_only() {
  char b[16];
  format_duration(600, b, sizeof b, false);
  TEST_ASSERT_EQUAL_STRING("10m", b);
}

void test_duration_clock() {
  char b[16];
  format_duration(220, b, sizeof b, true);
  TEST_ASSERT_EQUAL_STRING("3:40", b);
}

void test_duration_clock_hours() {
  char b[16];
  format_duration(3725, b, sizeof b, true);
  TEST_ASSERT_EQUAL_STRING("1:02:05", b);
}

void test_duration_negative_dash() {
  char b[16];
  format_duration(-1, b, sizeof b, true);
  TEST_ASSERT_EQUAL_STRING("\xE2\x80\x94", b);
}

void test_temp_rounds() {
  char b[16];
  format_temp(61.6f, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("62\xC2\xB0", b);
}

void test_temp_nan_dash() {
  char b[16];
  format_temp(NAN, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("\xE2\x80\x94", b);
}

void test_rpm_whole_number_or_dash() {
  char b[16];
  format_rpm(1249.6f, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("1250", b);
  format_rpm(NAN, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("\xE2\x80\x94", b);
}

void test_fan_ring_scales_to_the_fastest_seen() {
  float peak = 0;
  TEST_ASSERT_EQUAL(50, fan_ring_percent(1000, peak, 2000));  // the floor until a faster speed is seen
  TEST_ASSERT_EQUAL(100, fan_ring_percent(2500, peak, 2000));
  TEST_ASSERT_EQUAL(40, fan_ring_percent(1000, peak, 2000));  // now against 2500
  TEST_ASSERT_EQUAL(0, fan_ring_percent(0, peak, 2000));
  TEST_ASSERT_EQUAL(0, fan_ring_percent(NAN, peak, 2000));
}

void test_temp_ring_is_degrees_out_of_100() {
  TEST_ASSERT_EQUAL(62, temp_ring_percent(61.6f));
  TEST_ASSERT_EQUAL(100, temp_ring_percent(104));
  TEST_ASSERT_EQUAL(0, temp_ring_percent(NAN));
}

void test_gb_one_decimal() {
  char b[16];
  format_gb(18841, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("18.4", b);
}

void test_utf8_truncate_never_splits_codepoint() {
  char s[16];
  strcpy(s, "ab\xC3\xA9\xE2\x82\xAC");  // "abé€": 2 + 2 + 3 bytes
  utf8_truncate(s, 5);                   // 5 lands inside "€"
  TEST_ASSERT_EQUAL_STRING("ab\xC3\xA9", s);
  strcpy(s, "ab\xC3\xA9");
  utf8_truncate(s, 3);  // inside "é"
  TEST_ASSERT_EQUAL_STRING("ab", s);
  strcpy(s, "abc");
  utf8_truncate(s, 10);
  TEST_ASSERT_EQUAL_STRING("abc", s);
}

void test_small_buffer_is_terminated() {
  char b[4];
  format_duration(4320, b, sizeof b, false);
  TEST_ASSERT_TRUE(strlen(b) < sizeof b);
}

void test_ago_buckets() {
  char b[24];
  format_ago(42, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("just now", b);
  format_ago(180, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("3 min ago", b);
  format_ago(7300, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("2 h ago", b);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_duration_hours);
  RUN_TEST(test_duration_minutes_only);
  RUN_TEST(test_duration_clock);
  RUN_TEST(test_duration_clock_hours);
  RUN_TEST(test_duration_negative_dash);
  RUN_TEST(test_temp_rounds);
  RUN_TEST(test_temp_nan_dash);
  RUN_TEST(test_gb_one_decimal);
  RUN_TEST(test_rpm_whole_number_or_dash);
  RUN_TEST(test_fan_ring_scales_to_the_fastest_seen);
  RUN_TEST(test_temp_ring_is_degrees_out_of_100);
  RUN_TEST(test_utf8_truncate_never_splits_codepoint);
  RUN_TEST(test_small_buffer_is_terminated);
  RUN_TEST(test_ago_buckets);
  return UNITY_END();
}
