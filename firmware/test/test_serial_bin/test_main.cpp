#include <unity.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "serial_bin.h"

namespace {

std::string b64(const std::vector<uint8_t>& in) {
  static const char* k = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string s;
  size_t i = 0;
  for (; i + 2 < in.size(); i += 3) {
    uint32_t v = in[i] << 16 | in[i + 1] << 8 | in[i + 2];
    s += k[v >> 18 & 63]; s += k[v >> 12 & 63]; s += k[v >> 6 & 63]; s += k[v & 63];
  }
  if (in.size() - i == 1) {
    uint32_t v = in[i] << 16;
    s += k[v >> 18 & 63]; s += k[v >> 12 & 63]; s += "==";
  } else if (in.size() - i == 2) {
    uint32_t v = in[i] << 16 | in[i + 1] << 8;
    s += k[v >> 18 & 63]; s += k[v >> 12 & 63]; s += k[v >> 6 & 63]; s += '=';
  }
  return s;
}

std::string line(uint32_t off, uint32_t total, const std::vector<uint8_t>& d) {
  char head[64];
  snprintf(head, sizeof head, R"({"t":"bin","off":%u,"len":%u,"d":")", off, total);
  return std::string(head) + b64(d) + "\"}";
}

bool parse(const std::string& s, BinChunk& c) { return serial_bin_parse(s.c_str(), s.size(), c); }

std::vector<uint8_t> bytes(size_t n, uint8_t seed) {
  std::vector<uint8_t> v(n);
  for (size_t i = 0; i < n; ++i) v[i] = static_cast<uint8_t>(seed + i * 7);
  return v;
}

}  // namespace

void test_base64_decodes_all_paddings() {
  uint8_t out[8];
  TEST_ASSERT_EQUAL(3, base64_decode("AQID", 4, out, sizeof out));
  TEST_ASSERT_EQUAL_HEX8(3, out[2]);
  TEST_ASSERT_EQUAL(2, base64_decode("AQI=", 4, out, sizeof out));
  TEST_ASSERT_EQUAL(1, base64_decode("/w==", 4, out, sizeof out));
  TEST_ASSERT_EQUAL_HEX8(0xFF, out[0]);
  TEST_ASSERT_EQUAL(0, base64_decode("", 0, out, sizeof out));
}

void test_base64_rejects_bad_input() {
  uint8_t out[8];
  TEST_ASSERT_EQUAL(-1, base64_decode("AQ!D", 4, out, sizeof out));  // bad char
  TEST_ASSERT_EQUAL(-1, base64_decode("AQI", 3, out, sizeof out));   // not a multiple of 4
  TEST_ASSERT_EQUAL(-1, base64_decode("AQIDBA==", 8, out, 3));       // no room
  TEST_ASSERT_EQUAL(-1, base64_decode("A=ID", 4, out, sizeof out));  // padding in the middle
}

void test_parse_reads_chunk() {
  BinChunk c;
  TEST_ASSERT_TRUE(parse(R"({"t":"bin","off":2048,"len":18437,"d":"AQID"})", c));
  TEST_ASSERT_EQUAL_UINT32(2048, c.off);
  TEST_ASSERT_EQUAL_UINT32(18437, c.total);
  TEST_ASSERT_EQUAL(4, c.b64_len);
  TEST_ASSERT_EQUAL_MEMORY("AQID", c.b64, 4);
}

void test_parse_rejects_other_lines() {
  BinChunk c;
  TEST_ASSERT_FALSE(parse(R"({"t":"stats","cpu_load":3})", c));
  TEST_ASSERT_FALSE(parse(R"({"t":"bin","off":0,"len":10})", c));           // no data
  TEST_ASSERT_FALSE(parse(R"({"t":"bin","off":x,"len":10,"d":"AQID"})", c));  // bad number
  TEST_ASSERT_FALSE(parse(R"({"t":"bin","off":0,"len":10,"d":"AQID)", c));    // unterminated
}

void test_assembler_builds_frame_and_acks_each_chunk() {
  BinAssembler a(100);
  auto data = bytes(70, 1);
  std::vector<uint8_t> first(data.begin(), data.begin() + 30), second(data.begin() + 30, data.end());
  BinChunk c;
  auto l1 = line(0, 70, first), l2 = line(30, 70, second);
  TEST_ASSERT_TRUE(parse(l1, c));
  TEST_ASSERT_EQUAL(int(BinAssembler::Result::Ack), int(a.feed(c)));
  TEST_ASSERT_EQUAL_UINT32(30, a.next());
  TEST_ASSERT_TRUE(parse(l2, c));
  TEST_ASSERT_EQUAL(int(BinAssembler::Result::Done), int(a.feed(c)));
  TEST_ASSERT_EQUAL_UINT32(70, a.next());
  TEST_ASSERT_EQUAL(70, a.size());
  TEST_ASSERT_EQUAL_MEMORY(data.data(), a.data(), 70);
  a.release();
  TEST_ASSERT_NULL(a.data());
}

void test_assembler_reacks_a_repeated_chunk_without_writing_it_twice() {
  BinAssembler a(100);
  auto data = bytes(40, 9);
  std::vector<uint8_t> first(data.begin(), data.begin() + 20), second(data.begin() + 20, data.end());
  BinChunk c;
  auto l1 = line(0, 40, first), l2 = line(20, 40, second);
  parse(l1, c);
  a.feed(c);
  parse(l1, c);
  TEST_ASSERT_EQUAL(int(BinAssembler::Result::Ack), int(a.feed(c)));  // its ack was lost
  TEST_ASSERT_EQUAL_UINT32(20, a.next());
  parse(l2, c);
  TEST_ASSERT_EQUAL(int(BinAssembler::Result::Done), int(a.feed(c)));
  a.release();
  parse(l2, c);  // the final ack was lost: ack again, don't deliver the frame twice
  TEST_ASSERT_EQUAL(int(BinAssembler::Result::Ack), int(a.feed(c)));
  TEST_ASSERT_EQUAL_UINT32(40, a.next());
}

void test_assembler_rejects_gaps_oversize_and_overrun() {
  BinAssembler a(50);
  BinChunk c;
  auto big = line(0, 51, bytes(10, 0));
  parse(big, c);
  TEST_ASSERT_EQUAL(int(BinAssembler::Result::Bad), int(a.feed(c)));
  auto gap = line(10, 40, bytes(10, 0));
  parse(gap, c);
  TEST_ASSERT_EQUAL(int(BinAssembler::Result::Bad), int(a.feed(c)));
  auto over = line(0, 8, bytes(10, 0));
  parse(over, c);
  TEST_ASSERT_EQUAL(int(BinAssembler::Result::Bad), int(a.feed(c)));
  auto start = line(0, 40, bytes(10, 0));
  parse(start, c);
  TEST_ASSERT_EQUAL(int(BinAssembler::Result::Ack), int(a.feed(c)));
  auto other_total = line(10, 30, bytes(10, 0));
  parse(other_total, c);
  TEST_ASSERT_EQUAL(int(BinAssembler::Result::Bad), int(a.feed(c)));
  TEST_ASSERT_EQUAL_UINT32(0, a.next());
}

void test_assembler_new_frame_restarts() {
  BinAssembler a(50);
  BinChunk c;
  auto l = line(0, 40, bytes(10, 0));
  parse(l, c);
  a.feed(c);
  auto restart = line(0, 20, bytes(20, 3));
  parse(restart, c);
  TEST_ASSERT_EQUAL(int(BinAssembler::Result::Done), int(a.feed(c)));
  TEST_ASSERT_EQUAL(20, a.size());
}

void test_assembler_delivers_equal_single_chunk_frames() {
  BinAssembler a(50);
  BinChunk c;
  auto one = line(0, 10, bytes(10, 1)), two = line(0, 10, bytes(10, 2));
  parse(one, c);
  TEST_ASSERT_EQUAL(int(BinAssembler::Result::Done), int(a.feed(c)));
  a.release();
  parse(two, c);
  TEST_ASSERT_EQUAL(int(BinAssembler::Result::Done), int(a.feed(c)));
  TEST_ASSERT_EQUAL_HEX8(2, a.data()[0]);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_base64_decodes_all_paddings);
  RUN_TEST(test_base64_rejects_bad_input);
  RUN_TEST(test_parse_reads_chunk);
  RUN_TEST(test_parse_rejects_other_lines);
  RUN_TEST(test_assembler_builds_frame_and_acks_each_chunk);
  RUN_TEST(test_assembler_reacks_a_repeated_chunk_without_writing_it_twice);
  RUN_TEST(test_assembler_rejects_gaps_oversize_and_overrun);
  RUN_TEST(test_assembler_new_frame_restarts);
  RUN_TEST(test_assembler_delivers_equal_single_chunk_frames);
  return UNITY_END();
}
