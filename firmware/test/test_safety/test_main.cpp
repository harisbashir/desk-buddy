#include <unity.h>

#include <cstring>

#include "format.h"
#include "moonraker_model.h"
#include "safety.h"

namespace {
PrinterState st;

void with_phase(PrintPhase p) {
  moonraker_reset(st);
  st.phase = p;
}
}  // namespace

void setUp() { moonraker_reset(st); }
void tearDown() {}

void test_jog_blocked_while_printing() {
  with_phase(PrintPhase::Printing);
  Verdict v = canJog(st);
  TEST_ASSERT_FALSE(v.ok);
  TEST_ASSERT_EQUAL_STRING("Not available while printing", v.reason);
}

void test_jog_blocked_while_paused() {
  with_phase(PrintPhase::Paused);
  Verdict v = canJog(st);
  TEST_ASSERT_FALSE(v.ok);
  TEST_ASSERT_EQUAL_STRING("Not available while printing", v.reason);
}

void test_jog_blocked_offline() {
  with_phase(PrintPhase::Offline);
  TEST_ASSERT_EQUAL_STRING("Printer is offline", canJog(st).reason);
  with_phase(PrintPhase::Startup);
  TEST_ASSERT_FALSE(canJog(st).ok);
  with_phase(PrintPhase::Error);
  TEST_ASSERT_FALSE(canJog(st).ok);
}

void test_jog_ok_standby() {
  with_phase(PrintPhase::Standby);
  TEST_ASSERT_TRUE(canJog(st).ok);
  with_phase(PrintPhase::Complete);
  TEST_ASSERT_TRUE(canJog(st).ok);
  with_phase(PrintPhase::Cancelled);
  TEST_ASSERT_TRUE(canJog(st).ok);
}

void test_extrude_needs_170() {
  with_phase(PrintPhase::Standby);
  st.nozzle = 169.9f;
  Verdict v = canExtrude(st);
  TEST_ASSERT_FALSE(v.ok);
  TEST_ASSERT_EQUAL_STRING("Heat the nozzle to 170° first", v.reason);
  st.nozzle = 170.0f;
  TEST_ASSERT_TRUE(canExtrude(st).ok);
  st.phase = PrintPhase::Printing;
  TEST_ASSERT_EQUAL_STRING("Not available while printing", canExtrude(st).reason);
}

void test_start_print_blocked_when_printing() {
  with_phase(PrintPhase::Printing);
  TEST_ASSERT_EQUAL_STRING("Already printing", canStartPrint(st).reason);
  with_phase(PrintPhase::Paused);
  TEST_ASSERT_FALSE(canStartPrint(st).ok);
  with_phase(PrintPhase::Offline);
  TEST_ASSERT_EQUAL_STRING("Printer is offline", canStartPrint(st).reason);
  with_phase(PrintPhase::Standby);
  TEST_ASSERT_TRUE(canStartPrint(st).ok);
}

void test_cancel_ok_when_paused() {
  with_phase(PrintPhase::Paused);
  TEST_ASSERT_TRUE(canCancel(st).ok);
  with_phase(PrintPhase::Printing);
  TEST_ASSERT_TRUE(canCancel(st).ok);
  with_phase(PrintPhase::Standby);
  TEST_ASSERT_EQUAL_STRING("No print running", canCancel(st).reason);
  with_phase(PrintPhase::Offline);
  TEST_ASSERT_EQUAL_STRING("Printer is offline", canCancel(st).reason);
}

void test_pause_follows_print() {
  with_phase(PrintPhase::Printing);
  TEST_ASSERT_TRUE(canPause(st).ok);
  with_phase(PrintPhase::Paused);  // the same button resumes
  TEST_ASSERT_TRUE(canPause(st).ok);
  with_phase(PrintPhase::Complete);
  TEST_ASSERT_EQUAL_STRING("No print running", canPause(st).reason);
}

void test_command_needs_ready() {
  with_phase(PrintPhase::Printing);
  TEST_ASSERT_TRUE(canCommand(st).ok);
  with_phase(PrintPhase::Standby);
  TEST_ASSERT_TRUE(canCommand(st).ok);
  with_phase(PrintPhase::Error);
  TEST_ASSERT_EQUAL_STRING("Printer is offline", canCommand(st).reason);
}

void test_internal_macros_hidden() {
  TEST_ASSERT_TRUE(isInternalMacro("_HELPER"));
  TEST_ASSERT_TRUE(isInternalMacro("PAUSE"));
  TEST_ASSERT_TRUE(isInternalMacro("ADAPTIVE_PURGE"));
  TEST_ASSERT_TRUE(isInternalMacro("CANCEL_PRINT"));
  TEST_ASSERT_TRUE(isInternalMacro("print_start"));  // Klipper macro names are case-insensitive
  TEST_ASSERT_FALSE(isInternalMacro("PREHEAT_PLA"));
  TEST_ASSERT_FALSE(isInternalMacro("LEVEL_BED"));
  TEST_ASSERT_FALSE(isInternalMacro("PAUSE_AT_LAYER"));
}

void test_macro_label() {
  char out[32];
  macro_label("PREHEAT_PLA", "PREHEAT_", out, sizeof out);
  TEST_ASSERT_EQUAL_STRING("PLA", out);
  macro_label("PREHEAT_PETG", "PREHEAT_", out, sizeof out);
  TEST_ASSERT_EQUAL_STRING("PETG", out);
  macro_label("PREHEAT_NYLON_CF", "PREHEAT_", out, sizeof out);
  TEST_ASSERT_EQUAL_STRING("Nylon CF", out);
  macro_label("LEVEL_BED", nullptr, out, sizeof out);
  TEST_ASSERT_EQUAL_STRING("Level Bed", out);
  macro_label("preheat_tpu", "PREHEAT_", out, sizeof out);
  TEST_ASSERT_EQUAL_STRING("TPU", out);
  macro_label("LOAD_FILAMENT", nullptr, out, 8);
  TEST_ASSERT_EQUAL_STRING("Load Fi", out);
  macro_label("SET_PAUSE_NEXT_LAYER", "", out, sizeof out);  // empty prefix strips nothing
  TEST_ASSERT_EQUAL_STRING("Set Pause Next Layer", out);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_jog_blocked_while_printing);
  RUN_TEST(test_jog_blocked_while_paused);
  RUN_TEST(test_jog_blocked_offline);
  RUN_TEST(test_jog_ok_standby);
  RUN_TEST(test_extrude_needs_170);
  RUN_TEST(test_start_print_blocked_when_printing);
  RUN_TEST(test_cancel_ok_when_paused);
  RUN_TEST(test_pause_follows_print);
  RUN_TEST(test_command_needs_ready);
  RUN_TEST(test_internal_macros_hidden);
  RUN_TEST(test_macro_label);
  return UNITY_END();
}
