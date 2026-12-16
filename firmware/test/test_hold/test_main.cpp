#include <unity.h>

#include "hold.h"

void setUp() {}
void tearDown() {}

void test_release_before_hold_does_nothing() {
  HoldTimer h;
  h.press(0);
  TEST_ASSERT_FALSE(h.tick(1000, 1500));
  h.release();
  TEST_ASSERT_FALSE(h.tick(2000, 1500));
}

void test_fires_once_at_hold_time() {
  HoldTimer h;
  h.press(100);
  TEST_ASSERT_FALSE(h.tick(1599, 1500));
  TEST_ASSERT_TRUE(h.tick(1600, 1500));
  TEST_ASSERT_FALSE(h.tick(1700, 1500));
  TEST_ASSERT_FALSE(h.tick(5000, 1500));
}

void test_new_press_starts_over() {
  HoldTimer h;
  h.press(0);
  h.tick(1500, 1500);
  h.release();
  h.press(2000);
  TEST_ASSERT_FALSE(h.tick(3000, 1500));
  TEST_ASSERT_TRUE(h.tick(3500, 1500));
}

void test_progress() {
  HoldTimer h;
  TEST_ASSERT_EQUAL_FLOAT(0.0f, h.progress(10, 1500));
  h.press(0);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.5f, h.progress(750, 1500));
  TEST_ASSERT_EQUAL_FLOAT(1.0f, h.progress(9000, 1500));
  h.release();
  TEST_ASSERT_EQUAL_FLOAT(0.0f, h.progress(9000, 1500));
}

void test_tick_wraps_with_uint32() {
  HoldTimer h;
  h.press(0xFFFFFF00u);
  TEST_ASSERT_FALSE(h.tick(0x00000100u, 1500));  // 512 ms later
  TEST_ASSERT_TRUE(h.tick(0x000005E0u, 1500));   // 1760 ms later
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_release_before_hold_does_nothing);
  RUN_TEST(test_fires_once_at_hold_time);
  RUN_TEST(test_new_press_starts_over);
  RUN_TEST(test_progress);
  RUN_TEST(test_tick_wraps_with_uint32);
  return UNITY_END();
}
