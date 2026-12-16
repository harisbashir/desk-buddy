#include <unity.h>

#include <cstring>

#include "clock_fmt.h"
#include "goal_timer.h"
#include "protocol.h"

namespace {
ParsedMsg g_msg;
MsgType parse(const char* json) { return protocol_parse(json, strlen(json), g_msg); }
}  // namespace

void setUp() { memset(&g_msg, 0, sizeof g_msg); }
void tearDown() {}

// --- goal timer ---

void test_timer_idle_by_default() {
  GoalTimer t;
  TEST_ASSERT_FALSE(t.running());
  TEST_ASSERT_EQUAL_UINT32(0, t.remaining_s(1000));
  TEST_ASSERT_FALSE(t.poll_done(1000));
}

void test_timer_counts_down_rounding_up() {
  GoalTimer t;
  t.start(5000, 600000);
  TEST_ASSERT_TRUE(t.running());
  TEST_ASSERT_EQUAL_UINT32(600, t.remaining_s(5000));
  TEST_ASSERT_EQUAL_UINT32(600, t.remaining_s(5001));  // 599.999 s shows as 10:00
  TEST_ASSERT_EQUAL_UINT32(599, t.remaining_s(6000));
  TEST_ASSERT_EQUAL_UINT32(1, t.remaining_s(604999));
}

void test_timer_done_fires_once_and_stops() {
  GoalTimer t;
  t.start(0, 1000);
  TEST_ASSERT_FALSE(t.poll_done(999));
  TEST_ASSERT_TRUE(t.poll_done(1000));
  TEST_ASSERT_FALSE(t.running());
  TEST_ASSERT_FALSE(t.poll_done(2000));
  TEST_ASSERT_EQUAL_UINT32(0, t.remaining_s(2000));
}

void test_timer_done_when_polled_late() {
  GoalTimer t;
  t.start(0, 1000);
  TEST_ASSERT_TRUE(t.poll_done(50000));
}

void test_timer_cancel_never_fires() {
  GoalTimer t;
  t.start(0, 1000);
  t.cancel();
  TEST_ASSERT_FALSE(t.running());
  TEST_ASSERT_FALSE(t.poll_done(5000));
}

void test_timer_survives_millis_wrap() {
  GoalTimer t;
  t.start(0xFFFFFC18u, 2000);  // 1 s before the wrap
  TEST_ASSERT_EQUAL_UINT32(2, t.remaining_s(0xFFFFFC18u));
  TEST_ASSERT_FALSE(t.poll_done(0x000003E7u));  // 1.999 s later
  TEST_ASSERT_TRUE(t.poll_done(0x000003E8u));
}

void test_timer_progress_permille() {
  GoalTimer t;
  t.start(0, 10000);
  TEST_ASSERT_EQUAL(0, t.progress_permille(0));
  TEST_ASSERT_EQUAL(250, t.progress_permille(2500));
  TEST_ASSERT_EQUAL(1000, t.progress_permille(20000));
}

// --- clock ---

void test_civil_epoch() {
  CivilTime c;
  civil_from_unix(0, c);
  TEST_ASSERT_EQUAL(1970, c.year);
  TEST_ASSERT_EQUAL(1, c.month);
  TEST_ASSERT_EQUAL(1, c.day);
  TEST_ASSERT_EQUAL(4, c.wday);  // Thursday
}

void test_civil_known_date() {
  CivilTime c;
  civil_from_unix(1797379200LL + 14 * 3600 + 5 * 60 + 9, c);  // 2026-12-16 14:05:09 (Wednesday)
  TEST_ASSERT_EQUAL(2026, c.year);
  TEST_ASSERT_EQUAL(12, c.month);
  TEST_ASSERT_EQUAL(16, c.day);
  TEST_ASSERT_EQUAL(14, c.hour);
  TEST_ASSERT_EQUAL(5, c.minute);
  TEST_ASSERT_EQUAL(9, c.second);
  TEST_ASSERT_EQUAL(3, c.wday);
}

void test_civil_leap_day() {
  CivilTime c;
  civil_from_unix(1709164800LL, c);  // 2024-02-29 00:00
  TEST_ASSERT_EQUAL(2024, c.year);
  TEST_ASSERT_EQUAL(2, c.month);
  TEST_ASSERT_EQUAL(29, c.day);
}

void test_format_clock_24h() {
  CivilTime c{2026, 12, 16, 9, 5, 0, 3};
  char b[8];
  const char* ap = "x";
  format_clock(c, true, b, sizeof b, &ap);
  TEST_ASSERT_EQUAL_STRING("09:05", b);
  TEST_ASSERT_EQUAL_STRING("", ap);
}

void test_format_clock_12h() {
  CivilTime c{2026, 12, 16, 14, 5, 0, 3};
  char b[8];
  const char* ap = nullptr;
  format_clock(c, false, b, sizeof b, &ap);
  TEST_ASSERT_EQUAL_STRING("2:05", b);
  TEST_ASSERT_EQUAL_STRING("PM", ap);
  c.hour = 0;
  format_clock(c, false, b, sizeof b, &ap);
  TEST_ASSERT_EQUAL_STRING("12:05", b);
  TEST_ASSERT_EQUAL_STRING("AM", ap);
  c.hour = 12;
  format_clock(c, false, b, sizeof b, &ap);
  TEST_ASSERT_EQUAL_STRING("12:05", b);
  TEST_ASSERT_EQUAL_STRING("PM", ap);
}

void test_format_date() {
  CivilTime c{2026, 12, 16, 14, 5, 0, 3};
  char b[24];
  format_date(c, b, sizeof b);
  TEST_ASSERT_EQUAL_STRING("Wed, Dec 16", b);
}

// --- protocol: env ---

void test_parse_env_full() {
  TEST_ASSERT_EQUAL(MsgType::Env,
                    parse(R"({"t":"env","now":1797436800,"utc_offset_s":-18000,"h24":false,)"
                          R"("wx":{"temp":7.4,"hi":9,"lo":-2.5,"kind":"rain","day":false,"place":"Springfield"}})"));
  const EnvMsg& e = g_msg.env;
  TEST_ASSERT_EQUAL_INT64(1797436800LL, e.now);
  TEST_ASSERT_EQUAL_INT32(-18000, e.utc_offset_s);
  TEST_ASSERT_FALSE(e.h24);
  TEST_ASSERT_TRUE(e.has_wx);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 7.4f, e.temp);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 9.0f, e.hi);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, -2.5f, e.lo);
  TEST_ASSERT_EQUAL(WeatherKind::Rain, e.kind);
  TEST_ASSERT_FALSE(e.day);
  TEST_ASSERT_EQUAL_STRING("Springfield", e.place);
}

void test_parse_env_weather_age() {
  parse(R"({"t":"env","now":1,"wx":{"temp":1,"hi":2,"lo":0,"kind":"clear","age":1800}})");
  TEST_ASSERT_EQUAL_UINT32(1800, g_msg.env.wx_age_s);
  parse(R"({"t":"env","now":1,"wx":{"temp":1,"hi":2,"lo":0,"kind":"clear","age":-5}})");
  TEST_ASSERT_EQUAL_UINT32(0, g_msg.env.wx_age_s);  // nonsense ages count as fresh
  parse(R"({"t":"env","now":1,"wx":{"temp":1,"hi":2,"lo":0,"kind":"clear"}})");
  TEST_ASSERT_EQUAL_UINT32(0, g_msg.env.wx_age_s);  // older PC apps send no age
}

void test_parse_env_without_weather() {
  TEST_ASSERT_EQUAL(MsgType::Env, parse(R"({"t":"env","now":100,"utc_offset_s":3600})"));
  TEST_ASSERT_FALSE(g_msg.env.has_wx);
  TEST_ASSERT_TRUE(g_msg.env.h24);  // default
  TEST_ASSERT_EQUAL_INT32(3600, g_msg.env.utc_offset_s);
}

void test_parse_env_unknown_kind_is_cloudy() {
  parse(R"({"t":"env","now":1,"wx":{"temp":1,"hi":2,"lo":0,"kind":"volcanic ash"}})");
  TEST_ASSERT_TRUE(g_msg.env.has_wx);
  TEST_ASSERT_EQUAL(WeatherKind::Cloudy, g_msg.env.kind);
  TEST_ASSERT_TRUE(g_msg.env.day);
}

void test_parse_env_clamps_offset() {
  parse(R"({"t":"env","now":1,"utc_offset_s":999999})");
  TEST_ASSERT_EQUAL_INT32(0, g_msg.env.utc_offset_s);  // beyond ±18 h is nonsense
}

// --- protocol: pcctl ---

void test_parse_pcctl_full() {
  TEST_ASSERT_EQUAL(MsgType::PcCtl,
                    parse(R"j({"t":"pcctl","mic":true,"muted":false,"out":"Headphones (USB Audio)",)j"
                          R"j("mac":"0a:1B:2c:3D:4e:5F","home":["lock","screenshot","mute"]})j"));
  const PcCtlMsg& p = g_msg.pcctl;
  TEST_ASSERT_TRUE(p.has_mic);
  TEST_ASSERT_TRUE(p.mic_muted);
  TEST_ASSERT_FALSE(p.muted);
  TEST_ASSERT_EQUAL_STRING("Headphones (USB Audio)", p.out);
  TEST_ASSERT_TRUE(p.has_mac);
  const uint8_t mac[6] = {0x0A, 0x1B, 0x2C, 0x3D, 0x4E, 0x5F};
  TEST_ASSERT_EQUAL_UINT8_ARRAY(mac, p.mac, 6);
  TEST_ASSERT_EQUAL(PcAction::Lock, p.home[0]);
  TEST_ASSERT_EQUAL(PcAction::Screenshot, p.home[1]);
  TEST_ASSERT_EQUAL(PcAction::Mute, p.home[2]);
}

void test_parse_pcctl_defaults() {
  parse(R"({"t":"pcctl","mic":null,"mac":"nonsense","home":["mic","bogus"]})");
  const PcCtlMsg& p = g_msg.pcctl;
  TEST_ASSERT_FALSE(p.has_mic);
  TEST_ASSERT_FALSE(p.has_mac);
  TEST_ASSERT_EQUAL(PcAction::Mic, p.home[0]);
  TEST_ASSERT_EQUAL(PcAction::None, p.home[1]);
  TEST_ASSERT_EQUAL(PcAction::None, p.home[2]);
}

void test_parse_pcctl_missing_home_uses_defaults() {
  parse(R"({"t":"pcctl","muted":true})");
  TEST_ASSERT_EQUAL(PcAction::Mic, g_msg.pcctl.home[0]);
  TEST_ASSERT_EQUAL(PcAction::Output, g_msg.pcctl.home[1]);
  TEST_ASSERT_EQUAL(PcAction::Lock, g_msg.pcctl.home[2]);
  TEST_ASSERT_TRUE(g_msg.pcctl.muted);
}

void test_pcctl_mac_with_dashes() {
  parse(R"({"t":"pcctl","mac":"AA-BB-CC-DD-EE-FF"})");
  TEST_ASSERT_TRUE(g_msg.pcctl.has_mac);
  TEST_ASSERT_EQUAL_HEX8(0xFF, g_msg.pcctl.mac[5]);
}

void test_pc_action_cmds() {
  TEST_ASSERT_EQUAL_STRING("pc.mic_toggle", pc_action_cmd(PcAction::Mic));
  TEST_ASSERT_EQUAL_STRING("pc.mute_toggle", pc_action_cmd(PcAction::Mute));
  TEST_ASSERT_EQUAL_STRING("pc.output_next", pc_action_cmd(PcAction::Output));
  TEST_ASSERT_EQUAL_STRING("pc.lock", pc_action_cmd(PcAction::Lock));
  TEST_ASSERT_EQUAL_STRING("pc.sleep", pc_action_cmd(PcAction::Sleep));
  TEST_ASSERT_EQUAL_STRING("pc.screenshot", pc_action_cmd(PcAction::Screenshot));
  TEST_ASSERT_NULL(pc_action_cmd(PcAction::None));
}

void test_wol_packet() {
  const uint8_t mac[6] = {1, 2, 3, 4, 5, 6};
  uint8_t pkt[102];
  wol_packet(mac, pkt);
  for (int i = 0; i < 6; ++i) TEST_ASSERT_EQUAL_HEX8(0xFF, pkt[i]);
  for (int r = 0; r < 16; ++r) TEST_ASSERT_EQUAL_UINT8_ARRAY(mac, pkt + 6 + r * 6, 6);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_timer_idle_by_default);
  RUN_TEST(test_timer_counts_down_rounding_up);
  RUN_TEST(test_timer_done_fires_once_and_stops);
  RUN_TEST(test_timer_done_when_polled_late);
  RUN_TEST(test_timer_cancel_never_fires);
  RUN_TEST(test_timer_survives_millis_wrap);
  RUN_TEST(test_timer_progress_permille);
  RUN_TEST(test_civil_epoch);
  RUN_TEST(test_civil_known_date);
  RUN_TEST(test_civil_leap_day);
  RUN_TEST(test_format_clock_24h);
  RUN_TEST(test_format_clock_12h);
  RUN_TEST(test_format_date);
  RUN_TEST(test_parse_env_full);
  RUN_TEST(test_parse_env_weather_age);
  RUN_TEST(test_parse_env_without_weather);
  RUN_TEST(test_parse_env_unknown_kind_is_cloudy);
  RUN_TEST(test_parse_env_clamps_offset);
  RUN_TEST(test_parse_pcctl_full);
  RUN_TEST(test_parse_pcctl_defaults);
  RUN_TEST(test_parse_pcctl_missing_home_uses_defaults);
  RUN_TEST(test_pcctl_mac_with_dashes);
  RUN_TEST(test_pc_action_cmds);
  RUN_TEST(test_wol_packet);
  return UNITY_END();
}
