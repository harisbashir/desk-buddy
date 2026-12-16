#include "pages/pc_presence.h"

#include <Arduino.h>

#include <cstdio>

#include "bus.h"
#include "format.h"
#include "services/companion_link.h"
#include "stale.h"

namespace {
StaleTracker g_stats(5000);
bool g_authed = false;
uint32_t g_last_ms = 0;
bool g_ready = false;

void on_stats(Topic, const void*, void*) {
  g_last_ms = millis();
  g_stats.touch(g_last_ms);
}

void on_link(Topic, const void* payload, void*) {
  g_authed = static_cast<const LinkState*>(payload)->authed;
}
}  // namespace

void pc_presence_init() {
  if (g_ready) return;
  g_ready = true;
  bus_subscribe(Topic::PcStats, on_stats, nullptr);
  bus_subscribe(Topic::Link, on_link, nullptr);
}

PcStatus pc_presence_status(uint32_t now) {
  if (!g_authed) return PcStatus::Waiting;
  if (!g_stats.ever_seen()) return PcStatus::Connecting;
  return g_stats.stale(now) ? PcStatus::Waiting : PcStatus::Live;
}

bool pc_presence_connected() { return g_authed; }

void pc_presence_waiting_text(uint32_t now, char* out, size_t len) {
  if (!g_stats.ever_seen()) {
    snprintf(out, len, "Waiting for your PC\nOpen Desk Buddy on your PC.");
    return;
  }
  char ago[24];
  format_ago((now - g_last_ms) / 1000, ago, sizeof ago);
  snprintf(out, len, "Waiting for your PC\nLast seen %s", ago);
}
