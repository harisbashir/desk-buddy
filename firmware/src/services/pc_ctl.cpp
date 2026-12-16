#include "services/pc_ctl.h"

#include <WiFi.h>
#include <WiFiUdp.h>

#include <cstring>

#include "bus.h"
#include "services/settings.h"
#include "services/wifi_setup.h"

namespace {
PcCtlMsg g_state{false, false, false, "", false, {}, {PcAction::Mic, PcAction::Output, PcAction::Lock}};
bool g_known = false;
}  // namespace

void pc_ctl_set(const PcCtlMsg& msg) {
  g_state = msg;
  g_known = true;
  Settings& s = settings();
  if (msg.has_mac && (!s.has_wol_mac || memcmp(s.wol_mac, msg.mac, sizeof s.wol_mac) != 0)) {
    memcpy(s.wol_mac, msg.mac, sizeof s.wol_mac);
    s.has_wol_mac = true;
    settings_save();
  }
  bus_publish(Topic::PcCtl, &g_state);
}

const PcCtlMsg& pc_ctl_state() { return g_state; }
bool pc_ctl_known() { return g_known; }

bool pc_ctl_can_wake() { return settings().has_wol_mac && wifi_state().connected; }

bool pc_ctl_wake() {
  if (!pc_ctl_can_wake()) return false;
  uint8_t pkt[102];
  wol_packet(settings().wol_mac, pkt);
  WiFiUDP udp;
  bool ok = true;
  for (int i = 0; i < 3 && ok; ++i) {  // UDP can drop one; three is the usual habit
    ok = udp.beginPacket(IPAddress(255, 255, 255, 255), 9) && udp.write(pkt, sizeof pkt) == sizeof pkt &&
         udp.endPacket();
  }
  return ok;
}
