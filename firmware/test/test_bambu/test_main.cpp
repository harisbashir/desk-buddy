#include <unity.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "bambu_model.h"

void setUp() {}
void tearDown() {}

static std::string load(const char* name) {
  std::string path = std::string("test/fixtures/") + name;
  FILE* f = fopen(path.c_str(), "rb");
  TEST_ASSERT_NOT_NULL_MESSAGE(f, path.c_str());
  std::string s;
  char buf[1024];
  size_t n;
  while ((n = fread(buf, 1, sizeof buf, f)) > 0) s.append(buf, n);
  fclose(f);
  return s;
}

static void merge(BambuState& st, const std::string& s) { bambu_merge(st, s.data(), s.size()); }

void test_merge_pushall_printing() {
  BambuState st;
  bambu_reset(st);
  TEST_ASSERT_EQUAL(int(BambuPhase::NotSetUp), int(st.phase));
  merge(st, load("bambu_pushall.json"));
  TEST_ASSERT_EQUAL(int(BambuPhase::Printing), int(st.phase));
  TEST_ASSERT_EQUAL_STRING("Cable clip v2", st.filename);
  TEST_ASSERT_EQUAL(42, st.percent);
  TEST_ASSERT_EQUAL(73, st.remaining_min);
  TEST_ASSERT_EQUAL(57, st.layer);
  TEST_ASSERT_EQUAL(210, st.layer_total);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 219.94f, st.nozzle);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 220.0f, st.nozzle_target);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 64.97f, st.bed);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 65.0f, st.bed_target);
  TEST_ASSERT_EQUAL_HEX32(0xFF000000u, st.ams_color);  // slot 1 is black: alpha set, so not "none"
  TEST_ASSERT_EQUAL_STRING("", st.error);
  TEST_ASSERT_FALSE(st.token_expired);
}

void test_delta_keeps_unmentioned_fields() {
  BambuState st;
  bambu_reset(st);
  merge(st, load("bambu_pushall.json"));
  merge(st, load("bambu_delta.json"));
  TEST_ASSERT_EQUAL(43, st.percent);
  TEST_ASSERT_EQUAL(71, st.remaining_min);
  TEST_ASSERT_EQUAL(58, st.layer);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 220.12f, st.nozzle);
  TEST_ASSERT_EQUAL(int(BambuPhase::Printing), int(st.phase));
  TEST_ASSERT_EQUAL_STRING("Cable clip v2", st.filename);
  TEST_ASSERT_EQUAL(210, st.layer_total);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 65.0f, st.bed_target);
  TEST_ASSERT_EQUAL_HEX32(0xFF000000u, st.ams_color);
}

void test_tray_change_uses_cached_colours() {
  BambuState st;
  bambu_reset(st);
  merge(st, load("bambu_pushall.json"));
  const char d1[] = R"({"print":{"ams":{"tray_now":"0"}}})";
  bambu_merge(st, d1, strlen(d1));
  TEST_ASSERT_EQUAL_HEX32(0xFFFF6A13u, st.ams_color);
  const char ext[] = R"({"print":{"ams":{"tray_now":"254"}}})";
  bambu_merge(st, ext, strlen(ext));
  TEST_ASSERT_EQUAL_HEX32(0xFF00AE42u, st.ams_color);  // external spool
  const char none[] = R"({"print":{"ams":{"tray_now":"255"}}})";
  bambu_merge(st, none, strlen(none));
  TEST_ASSERT_EQUAL_HEX32(0u, st.ams_color);
}

void test_unknown_gcode_state_maps_offline_safe() {
  BambuState st;
  bambu_reset(st);
  const char m[] = R"({"print":{"gcode_state":"SOMETHING_NEW","mc_percent":5}})";
  bambu_merge(st, m, strlen(m));
  TEST_ASSERT_EQUAL(int(BambuPhase::Idle), int(st.phase));
  TEST_ASSERT_EQUAL(5, st.percent);
}

void test_all_gcode_states() {
  struct { const char* s; BambuPhase p; } cases[] = {
      {"IDLE", BambuPhase::Idle},         {"PREPARE", BambuPhase::Preparing}, {"RUNNING", BambuPhase::Printing},
      {"PAUSE", BambuPhase::Paused},      {"FINISH", BambuPhase::Finished},   {"FAILED", BambuPhase::Failed},
  };
  for (auto& c : cases) {
    BambuState st;
    bambu_reset(st);
    char m[80];
    snprintf(m, sizeof m, R"({"print":{"gcode_state":"%s"}})", c.s);
    bambu_merge(st, m, strlen(m));
    TEST_ASSERT_EQUAL_MESSAGE(int(c.p), int(st.phase), c.s);
  }
}

void test_hms_error_text_and_clear() {
  BambuState st;
  bambu_reset(st);
  const char m[] = R"({"print":{"hms":[{"attr":117473280,"code":131073},{"attr":1,"code":2}]}})";
  bambu_merge(st, m, strlen(m));
  TEST_ASSERT_EQUAL_STRING("HMS 0700_8000_0002_0001", st.error);
  const char clear[] = R"({"print":{"hms":[]}})";
  bambu_merge(st, clear, strlen(clear));
  TEST_ASSERT_EQUAL_STRING("", st.error);
}

void test_oversize_9kb_message_parses() {
  std::string s = load("bambu_pushall.json");
  // Pad with unrelated arrays inside "print" until the message is over 9 KB.
  std::string pad = R"("junk":[)";
  for (int i = 0; pad.size() < 9500; ++i) pad += (i ? "," : "") + std::to_string(i * 7919);
  pad += "],";
  s.insert(s.find("{", 1) + 1, pad);
  TEST_ASSERT_GREATER_THAN(9216, s.size());
  BambuState st;
  bambu_reset(st);
  merge(st, s);
  TEST_ASSERT_EQUAL(42, st.percent);
  TEST_ASSERT_EQUAL_STRING("Cable clip v2", st.filename);
}

void test_malformed_ignored() {
  BambuState st;
  bambu_reset(st);
  merge(st, load("bambu_pushall.json"));
  const char bad[] = R"({"print":{"mc_percent":99,)";
  bambu_merge(st, bad, strlen(bad));
  TEST_ASSERT_EQUAL(42, st.percent);
  bambu_merge(st, nullptr, 0);
  const char other[] = R"({"info":{"command":"get_version"}})";
  bambu_merge(st, other, strlen(other));
  TEST_ASSERT_EQUAL(int(BambuPhase::Printing), int(st.phase));
}

void test_long_name_truncated() {
  BambuState st;
  bambu_reset(st);
  std::string m = R"({"print":{"subtask_name":")" + std::string(200, 'a') + R"("}})";
  bambu_merge(st, m.data(), m.size());
  TEST_ASSERT_EQUAL(sizeof st.filename - 1, strlen(st.filename));
}

void test_limiter_first_true_then_300s() {
  PushallLimiter l;
  TEST_ASSERT_TRUE(l.allow(5000));
  TEST_ASSERT_FALSE(l.allow(5001));
  TEST_ASSERT_FALSE(l.allow(5000 + 299999));
  TEST_ASSERT_TRUE(l.allow(5000 + 300000));
  TEST_ASSERT_FALSE(l.allow(5000 + 300001));
}

void test_limiter_wrap() {
  PushallLimiter l;
  TEST_ASSERT_TRUE(l.allow(0xFFFFF000u));
  TEST_ASSERT_FALSE(l.allow(0x00001000u));               // 8 s later, across the wrap
  TEST_ASSERT_TRUE(l.allow(0xFFFFF000u + 300000u));      // wraps to a small value
}


// Measured on the CYD with Moonraker and the companion running: ~31 KB of 8-bit heap left,
// and starting MQTT+TLS there left 28 bytes, so mDNS and pairing failed.
void test_heap_gate_refuses_when_tight() {
  TEST_ASSERT_FALSE(bambu_heap_ok(31 * 1024));
  TEST_ASSERT_FALSE(bambu_heap_ok(kBambuMinHeap - 1));
  TEST_ASSERT_TRUE(bambu_heap_ok(kBambuMinHeap));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_merge_pushall_printing);
  RUN_TEST(test_delta_keeps_unmentioned_fields);
  RUN_TEST(test_tray_change_uses_cached_colours);
  RUN_TEST(test_unknown_gcode_state_maps_offline_safe);
  RUN_TEST(test_all_gcode_states);
  RUN_TEST(test_hms_error_text_and_clear);
  RUN_TEST(test_oversize_9kb_message_parses);
  RUN_TEST(test_malformed_ignored);
  RUN_TEST(test_long_name_truncated);
  RUN_TEST(test_limiter_first_true_then_300s);
  RUN_TEST(test_limiter_wrap);
  RUN_TEST(test_heap_gate_refuses_when_tight);
  return UNITY_END();
}
