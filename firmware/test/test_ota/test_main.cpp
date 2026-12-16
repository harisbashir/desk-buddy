#include <unity.h>

#include <cstring>

#include "ota_check.h"

void setUp() {}
void tearDown() {}

static const char* kHex = "00112233445566778899aabbccddeeff00112233445566778899AABBCCDDEEFF";

void test_begin_rejects_bad_hex_and_zero_size() {
  OtaTracker t;
  TEST_ASSERT_FALSE(t.begin(1000, "abc"));
  TEST_ASSERT_FALSE(t.begin(1000, "zz112233445566778899aabbccddeeff00112233445566778899aabbccddeeff"));
  TEST_ASSERT_FALSE(t.begin(0, kHex));
  TEST_ASSERT_FALSE(t.begin(1000, kHex, 999));  // larger than the slot
  TEST_ASSERT_TRUE(t.begin(1000, kHex, 1000));
  TEST_ASSERT_TRUE(t.active());
}

void test_chunks_must_arrive_in_order() {
  OtaTracker t;
  t.begin(10000, kHex);
  TEST_ASSERT_EQUAL(OtaChunk::Write, t.accept(0, 4096));
  TEST_ASSERT_EQUAL(OtaChunk::Reject, t.accept(8192, 4096));  // gap
  TEST_ASSERT_EQUAL(OtaChunk::Write, t.accept(4096, 4096));
  TEST_ASSERT_EQUAL(OtaChunk::Reject, t.accept(8192, 4096));  // past the end
  TEST_ASSERT_EQUAL(OtaChunk::Write, t.accept(8192, 1808));
  TEST_ASSERT_TRUE(t.complete());
}

void test_resent_last_chunk_is_acknowledged_not_rewritten() {
  OtaTracker t;
  t.begin(10000, kHex);
  t.accept(0, 4096);
  t.accept(4096, 4096);
  TEST_ASSERT_EQUAL(OtaChunk::Repeat, t.accept(4096, 4096));  // our ack was lost
  TEST_ASSERT_EQUAL(8192u, t.written());
  TEST_ASSERT_EQUAL(OtaChunk::Reject, t.accept(0, 4096));     // older than the last one
  TEST_ASSERT_EQUAL(OtaChunk::Reject, t.accept(4096, 100));   // not the same chunk
}

void test_chunk_without_begin_rejected() {
  OtaTracker t;
  TEST_ASSERT_EQUAL(OtaChunk::Reject, t.accept(0, 10));
  TEST_ASSERT_FALSE(t.complete());
}

void test_progress_percent() {
  OtaTracker t;
  t.begin(2000000, kHex);
  TEST_ASSERT_EQUAL(0, t.percent());
  t.accept(0, 840000);
  TEST_ASSERT_EQUAL(42, t.percent());
}

void test_digest_compare_case_insensitive() {
  OtaTracker t;
  t.begin(10, kHex);
  uint8_t d[32];
  for (int i = 0; i < 32; ++i) d[i] = uint8_t((i % 16) * 0x11);
  TEST_ASSERT_TRUE(t.digest_matches(d));
  d[31] ^= 1;
  TEST_ASSERT_FALSE(t.digest_matches(d));
}

void test_reset_clears() {
  OtaTracker t;
  t.begin(10, kHex);
  t.accept(0, 10);
  t.reset();
  TEST_ASSERT_FALSE(t.active());
  TEST_ASSERT_FALSE(t.complete());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_begin_rejects_bad_hex_and_zero_size);
  RUN_TEST(test_chunks_must_arrive_in_order);
  RUN_TEST(test_resent_last_chunk_is_acknowledged_not_rewritten);
  RUN_TEST(test_chunk_without_begin_rejected);
  RUN_TEST(test_progress_percent);
  RUN_TEST(test_digest_compare_case_insensitive);
  RUN_TEST(test_reset_clears);
  return UNITY_END();
}
