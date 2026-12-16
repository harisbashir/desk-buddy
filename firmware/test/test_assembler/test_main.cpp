#include <unity.h>

#include <cstdlib>
#include <cstring>

#include "assembler.h"

void setUp() {}
void tearDown() {}

static const uint8_t kData[10] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};

void test_whole_frame_completes_at_once() {
  FrameAssembler a(64);
  Assembled out;
  TEST_ASSERT_TRUE(a.feed(7, true, 0, 0, 10, kData, 10, out));
  TEST_ASSERT_EQUAL_UINT32(7, out.client);
  TEST_ASSERT_EQUAL(10, out.len);
  TEST_ASSERT_EQUAL_MEMORY(kData, out.data, 10);
  free(out.data);
}

void test_chunked_frame_reassembles() {
  FrameAssembler a(64);
  Assembled out;
  TEST_ASSERT_FALSE(a.feed(7, true, 0, 0, 10, kData, 4, out));
  TEST_ASSERT_FALSE(a.feed(7, true, 0, 4, 10, kData + 4, 3, out));
  TEST_ASSERT_TRUE(a.feed(7, true, 0, 7, 10, kData + 7, 3, out));
  TEST_ASSERT_EQUAL(10, out.len);
  TEST_ASSERT_EQUAL_MEMORY(kData, out.data, 10);
  free(out.data);
}

void test_oversized_frame_is_dropped() {
  FrameAssembler a(8);
  Assembled out;
  TEST_ASSERT_FALSE(a.feed(7, true, 0, 0, 10, kData, 5, out));
  TEST_ASSERT_FALSE(a.feed(7, true, 0, 5, 10, kData + 5, 5, out));
}

void test_fragmented_message_is_dropped() {
  FrameAssembler a(64);
  Assembled out;
  TEST_ASSERT_FALSE(a.feed(7, false, 0, 0, 4, kData, 4, out));
  TEST_ASSERT_FALSE(a.feed(7, true, 1, 0, 4, kData, 4, out));
}

void test_out_of_order_chunk_discards() {
  FrameAssembler a(64);
  Assembled out;
  TEST_ASSERT_FALSE(a.feed(7, true, 0, 0, 10, kData, 4, out));
  TEST_ASSERT_FALSE(a.feed(7, true, 0, 6, 10, kData + 6, 4, out));
  // A fresh frame afterwards still works.
  TEST_ASSERT_TRUE(a.feed(7, true, 0, 0, 2, kData, 2, out));
  free(out.data);
}

void test_other_client_chunk_discards_partial() {
  FrameAssembler a(64);
  Assembled out;
  TEST_ASSERT_FALSE(a.feed(7, true, 0, 0, 10, kData, 4, out));
  TEST_ASSERT_TRUE(a.feed(8, true, 0, 0, 3, kData, 3, out));
  TEST_ASSERT_EQUAL_UINT32(8, out.client);
  free(out.data);
  TEST_ASSERT_FALSE(a.feed(7, true, 0, 4, 10, kData + 4, 6, out));
}

void test_reset_drops_partial() {
  FrameAssembler a(64);
  Assembled out;
  TEST_ASSERT_FALSE(a.feed(7, true, 0, 0, 10, kData, 4, out));
  a.reset(7);
  TEST_ASSERT_FALSE(a.feed(7, true, 0, 4, 10, kData + 4, 6, out));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_whole_frame_completes_at_once);
  RUN_TEST(test_chunked_frame_reassembles);
  RUN_TEST(test_oversized_frame_is_dropped);
  RUN_TEST(test_fragmented_message_is_dropped);
  RUN_TEST(test_out_of_order_chunk_discards);
  RUN_TEST(test_other_client_chunk_discards_partial);
  RUN_TEST(test_reset_drops_partial);
  return UNITY_END();
}
