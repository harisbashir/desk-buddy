#include <unity.h>

#include "idle_dim.h"

void setUp() {}
void tearDown() {}

void test_dims_after_idle_time() {
  IdleDimmer d;
  d.activity(0);
  TEST_ASSERT_FALSE(d.tick(299999, 300));
  TEST_ASSERT_FALSE(d.dimmed());
  TEST_ASSERT_TRUE(d.tick(300000, 300));  // true: level changed
  TEST_ASSERT_TRUE(d.dimmed());
  TEST_ASSERT_FALSE(d.tick(400000, 300));
}

void test_zero_never_dims() {
  IdleDimmer d;
  d.activity(0);
  TEST_ASSERT_FALSE(d.tick(100000000, 0));
  TEST_ASSERT_FALSE(d.dimmed());
}

void test_waking_touch_is_swallowed() {
  IdleDimmer d;
  d.activity(0);
  d.tick(300000, 300);
  TEST_ASSERT_TRUE(d.touch(310000));   // swallowed: wakes only
  TEST_ASSERT_FALSE(d.dimmed());
  TEST_ASSERT_TRUE(d.touch(310020));   // same press continues to be swallowed
  d.release();
  TEST_ASSERT_FALSE(d.touch(311000));  // next press goes through
}

void test_touch_while_awake_passes_and_resets() {
  IdleDimmer d;
  d.activity(0);
  TEST_ASSERT_FALSE(d.touch(200000));
  d.release();
  TEST_ASSERT_FALSE(d.tick(450000, 300));
  TEST_ASSERT_TRUE(d.tick(500000, 300));
}

void test_wrap_safe() {
  IdleDimmer d;
  d.activity(0xFFFFF000u);
  TEST_ASSERT_FALSE(d.tick(0x00001000u, 300));
}

void test_wake_reports_change() {
  IdleDimmer d;
  d.activity(0);
  d.tick(300000, 300);
  d.touch(300100);
  TEST_ASSERT_TRUE(d.take_changed());
  TEST_ASSERT_FALSE(d.take_changed());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_dims_after_idle_time);
  RUN_TEST(test_zero_never_dims);
  RUN_TEST(test_waking_touch_is_swallowed);
  RUN_TEST(test_touch_while_awake_passes_and_resets);
  RUN_TEST(test_wrap_safe);
  RUN_TEST(test_wake_reports_change);
  return UNITY_END();
}
