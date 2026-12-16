#include <unity.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "moonraker_model.h"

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

static void merge(PrinterState& st, const std::string& js) { moonraker_merge(st, js.data(), js.size()); }

void test_reset_is_offline() {
  PrinterState st;
  moonraker_reset(st);
  TEST_ASSERT_EQUAL(int(PrintPhase::Offline), int(st.phase));
  TEST_ASSERT_EQUAL(-1, st.eta_s);
}

void test_merge_idle_fixture() {
  PrinterState st;
  moonraker_reset(st);
  merge(st, load("moonraker_idle.json"));
  TEST_ASSERT_EQUAL(int(PrintPhase::Standby), int(st.phase));
  TEST_ASSERT_FLOAT_WITHIN(0.01, 24.3, st.nozzle);
  TEST_ASSERT_FLOAT_WITHIN(0.01, 23.8, st.bed);
  TEST_ASSERT_FLOAT_WITHIN(0.01, 0, st.nozzle_target);
  TEST_ASSERT_TRUE(st.homed_x && st.homed_y && st.homed_z);
  TEST_ASSERT_TRUE(st.filament_present);
  TEST_ASSERT_FALSE(st.busy);
  TEST_ASSERT_EQUAL(0, st.object_count);
  TEST_ASSERT_EQUAL(-1, st.eta_s);
}

void test_merge_printing_fixture() {
  PrinterState st;
  moonraker_reset(st);
  merge(st, load("moonraker_printing.json"));
  TEST_ASSERT_EQUAL(int(PrintPhase::Printing), int(st.phase));
  TEST_ASSERT_EQUAL_STRING("Sovol SV06 ACE_CYD_CASE_v10(1)_PLA_0.12_59m36s.gcode", st.filename);
  TEST_ASSERT_FLOAT_WITHIN(0.001, 0.936, st.progress);
  TEST_ASSERT_EQUAL(3993, st.elapsed_s);
  TEST_ASSERT_FLOAT_WITHIN(0.01, 210.17, st.nozzle);
  TEST_ASSERT_FLOAT_WITHIN(0.01, 55.0, st.bed_target);
  TEST_ASSERT_FLOAT_WITHIN(0.001, 0.761, st.fan);
  TEST_ASSERT_EQUAL(100, st.speed_pct);
  TEST_ASSERT_EQUAL(100, st.flow_pct);
  TEST_ASSERT_TRUE(st.busy);
  TEST_ASSERT_EQUAL(2, st.object_count);
  TEST_ASSERT_EQUAL_STRING("CYD_CASE_V10.STL_1_ID_1_COPY_0", st.objects[0]);
  TEST_ASSERT_EQUAL(0, st.excluded_mask);
  TEST_ASSERT_EQUAL(0, st.layer);  // null in the fixture → unknown
}

void test_merge_printing_progress_eta() {
  PrinterState st;
  moonraker_reset(st);
  merge(st, R"({"status":{"print_stats":{"state":"printing","print_duration":3000},
               "virtual_sdcard":{"progress":0.42}}})");
  TEST_ASSERT_FLOAT_WITHIN(0.0001, 0.42, st.progress);
  TEST_ASSERT_EQUAL(3000, st.elapsed_s);
  TEST_ASSERT_EQUAL(4143, st.eta_s);
}

void test_merge_eta_unknown_below_one_percent() {
  PrinterState st;
  moonraker_reset(st);
  merge(st, R"({"status":{"print_stats":{"state":"printing","print_duration":30},
               "virtual_sdcard":{"progress":0.005}}})");
  TEST_ASSERT_EQUAL(-1, st.eta_s);
}

void test_merge_partial_update_keeps_other_fields() {
  PrinterState st;
  moonraker_reset(st);
  merge(st, load("moonraker_printing.json"));
  // notify_status_update params: [status, eventtime]
  merge(st, R"([{"extruder":{"temperature":215.5}},459300.1])");
  TEST_ASSERT_FLOAT_WITHIN(0.01, 215.5, st.nozzle);
  TEST_ASSERT_FLOAT_WITHIN(0.01, 210.0, st.nozzle_target);
  TEST_ASSERT_FLOAT_WITHIN(0.01, 55.01, st.bed);
  TEST_ASSERT_EQUAL(int(PrintPhase::Printing), int(st.phase));
  TEST_ASSERT_EQUAL(2, st.object_count);
}

void test_merge_webhooks_shutdown_is_error_with_message() {
  PrinterState st;
  moonraker_reset(st);
  merge(st, load("moonraker_idle.json"));
  merge(st, R"([{"webhooks":{"state":"shutdown","state_message":"MCU 'extra_mcu' shutdown: Timer too close"}},1.0])");
  TEST_ASSERT_EQUAL(int(PrintPhase::Error), int(st.phase));
  TEST_ASSERT_EQUAL_STRING("MCU 'extra_mcu' shutdown: Timer too close", st.message);
  merge(st, R"([{"webhooks":{"state":"ready","state_message":"Printer is ready"}},2.0])");
  TEST_ASSERT_EQUAL(int(PrintPhase::Standby), int(st.phase));
}

void test_merge_startup_phase() {
  PrinterState st;
  moonraker_reset(st);
  merge(st, R"({"status":{"webhooks":{"state":"startup","state_message":"Klipper is starting"}}})");
  TEST_ASSERT_EQUAL(int(PrintPhase::Startup), int(st.phase));
}

void test_merge_paused_complete_cancelled() {
  PrinterState st;
  moonraker_reset(st);
  merge(st, R"({"status":{"print_stats":{"state":"paused"}}})");
  TEST_ASSERT_EQUAL(int(PrintPhase::Paused), int(st.phase));
  merge(st, R"({"status":{"print_stats":{"state":"complete"}}})");
  TEST_ASSERT_EQUAL(int(PrintPhase::Complete), int(st.phase));
  merge(st, R"({"status":{"print_stats":{"state":"cancelled"}}})");
  TEST_ASSERT_EQUAL(int(PrintPhase::Cancelled), int(st.phase));
}

void test_merge_long_filename_truncated() {
  PrinterState st;
  moonraker_reset(st);
  std::string name(200, 'a');
  name.replace(60, 2, "\xC3\xA9");  // a 2-byte character across the cut
  merge(st, "{\"status\":{\"print_stats\":{\"filename\":\"" + name + "\"}}}");
  TEST_ASSERT_TRUE(strlen(st.filename) <= sizeof(st.filename) - 1);
  TEST_ASSERT_EQUAL(0, strncmp(st.filename, name.c_str(), strlen(st.filename)));
  // Never ends in half a UTF-8 character.
  size_t n = strlen(st.filename);
  TEST_ASSERT_TRUE(n == 0 || (static_cast<unsigned char>(st.filename[n - 1]) & 0xC0) != 0xC0);
}

void test_merge_more_than_16_objects_clamped() {
  PrinterState st;
  moonraker_reset(st);
  std::string js = R"({"status":{"exclude_object":{"objects":[)";
  for (int i = 0; i < 20; i++) {
    if (i) js += ",";
    js += "{\"name\":\"OBJ_" + std::to_string(i) + "\",\"center\":[1,2],\"polygon\":[[1,2],[3,4]]}";
  }
  js += R"(],"excluded_objects":["OBJ_3","OBJ_18"]}}})";
  merge(st, js);
  TEST_ASSERT_EQUAL(16, st.object_count);
  TEST_ASSERT_EQUAL_STRING("OBJ_15", st.objects[15]);
  TEST_ASSERT_EQUAL_HEX16(1u << 3, st.excluded_mask);
}

void test_merge_excluded_update_alone() {
  PrinterState st;
  moonraker_reset(st);
  merge(st, load("moonraker_printing.json"));
  merge(st, R"([{"exclude_object":{"excluded_objects":["CYD_CASE_V10.STL_2_ID_0_COPY_0"]}},1.0])");
  TEST_ASSERT_EQUAL_HEX16(1u << 1, st.excluded_mask);
}

void test_merge_malformed_is_ignored() {
  PrinterState st;
  moonraker_reset(st);
  merge(st, load("moonraker_idle.json"));
  merge(st, R"({"status":{"extruder":{"temperature":)");
  merge(st, "");
  TEST_ASSERT_FLOAT_WITHIN(0.01, 24.3, st.nozzle);
}

void test_merge_z_offset_and_factors() {
  PrinterState st;
  moonraker_reset(st);
  merge(st, R"({"status":{"gcode_move":{"speed_factor":1.25,"extrude_factor":0.95,"homing_origin":[0,0,-0.15,0]},
               "toolhead":{"homed_axes":"xy"},"print_stats":{"info":{"current_layer":12,"total_layer":80}}}})");
  TEST_ASSERT_EQUAL(125, st.speed_pct);
  TEST_ASSERT_EQUAL(95, st.flow_pct);
  TEST_ASSERT_FLOAT_WITHIN(0.001, -0.15, st.z_offset);
  TEST_ASSERT_TRUE(st.homed_x && st.homed_y);
  TEST_ASSERT_FALSE(st.homed_z);
  TEST_ASSERT_EQUAL(12, st.layer);
  TEST_ASSERT_EQUAL(80, st.layer_total);
}

void test_parse_url_with_port() {
  MoonrakerUrl u;
  TEST_ASSERT_TRUE(moonraker_parse_url("http://printer.local:7125", u));
  TEST_ASSERT_EQUAL_STRING("printer.local", u.host);
  TEST_ASSERT_EQUAL(7125, u.port);
}

void test_parse_url_defaults() {
  MoonrakerUrl u;
  TEST_ASSERT_TRUE(moonraker_parse_url("printer.lan", u));
  TEST_ASSERT_EQUAL_STRING("printer.lan", u.host);
  TEST_ASSERT_EQUAL(7125, u.port);
  TEST_ASSERT_TRUE(moonraker_parse_url("http://10.0.0.5/", u));
  TEST_ASSERT_EQUAL_STRING("10.0.0.5", u.host);
  TEST_ASSERT_EQUAL(80, u.port);
  TEST_ASSERT_TRUE(moonraker_parse_url("ws://10.0.0.5:7125/websocket", u));
  TEST_ASSERT_EQUAL(7125, u.port);
}

void test_parse_url_rejects() {
  MoonrakerUrl u;
  TEST_ASSERT_FALSE(moonraker_parse_url("", u));
  TEST_ASSERT_FALSE(moonraker_parse_url("https://printer.local", u));
  TEST_ASSERT_FALSE(moonraker_parse_url("http://:7125", u));
  TEST_ASSERT_FALSE(moonraker_parse_url("http://printer:99999", u));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_reset_is_offline);
  RUN_TEST(test_merge_idle_fixture);
  RUN_TEST(test_merge_printing_fixture);
  RUN_TEST(test_merge_printing_progress_eta);
  RUN_TEST(test_merge_eta_unknown_below_one_percent);
  RUN_TEST(test_merge_partial_update_keeps_other_fields);
  RUN_TEST(test_merge_webhooks_shutdown_is_error_with_message);
  RUN_TEST(test_merge_startup_phase);
  RUN_TEST(test_merge_paused_complete_cancelled);
  RUN_TEST(test_merge_long_filename_truncated);
  RUN_TEST(test_merge_more_than_16_objects_clamped);
  RUN_TEST(test_merge_excluded_update_alone);
  RUN_TEST(test_merge_malformed_is_ignored);
  RUN_TEST(test_merge_z_offset_and_factors);
  RUN_TEST(test_parse_url_with_port);
  RUN_TEST(test_parse_url_defaults);
  RUN_TEST(test_parse_url_rejects);
  return UNITY_END();
}
