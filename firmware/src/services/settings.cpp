#include "services/settings.h"

#include <Preferences.h>

#include <cstring>

namespace {
Settings g_settings;
constexpr const char* kNs = "db";

void get_str(Preferences& p, const char* key, char* out, size_t cap) {
  out[0] = 0;
  if (p.isKey(key)) p.getString(key, out, cap);
  out[cap - 1] = 0;
}
}  // namespace

Settings& settings() { return g_settings; }

void settings_load() {
  memset(&g_settings, 0, sizeof(g_settings));
  g_settings.brightness = 200;
  g_settings.idle_dim_s = 300;
  g_settings.h24 = true;
  Preferences p;
  if (!p.begin(kNs, false)) return;  // read-write so the namespace exists
  get_str(p, "mr_url", g_settings.moonraker_url, sizeof(g_settings.moonraker_url));
  get_str(p, "mr_key", g_settings.moonraker_key, sizeof(g_settings.moonraker_key));
  if (p.isKey("pair_key") && p.getBytesLength("pair_key") == sizeof(g_settings.pair_key)) {
    p.getBytes("pair_key", g_settings.pair_key, sizeof(g_settings.pair_key));
  }
  g_settings.paired = p.getBool("paired", false);
  g_settings.brightness = p.getUChar("bright", g_settings.brightness);
  g_settings.idle_dim_s = p.getUShort("idle_dim", g_settings.idle_dim_s);
  g_settings.utc_offset_s = p.getInt("utc_off", 0);
  g_settings.h24 = p.getBool("h24", true);
  if (p.isKey("wol_mac") && p.getBytesLength("wol_mac") == sizeof(g_settings.wol_mac)) {
    p.getBytes("wol_mac", g_settings.wol_mac, sizeof(g_settings.wol_mac));
    g_settings.has_wol_mac = true;
  }
  // 0.1.0 kept a Bambu cloud token here; the PC app holds it now.
  for (const char* k : {"bb_token", "bb_uid", "bb_serial", "bb_region"}) {
    if (p.isKey(k)) p.remove(k);
  }
  p.end();
}

void settings_save() {
  Preferences p;
  if (!p.begin(kNs, false)) return;
  p.putString("mr_url", g_settings.moonraker_url);
  p.putString("mr_key", g_settings.moonraker_key);
  p.putBytes("pair_key", g_settings.pair_key, sizeof(g_settings.pair_key));
  p.putBool("paired", g_settings.paired);
  p.putUChar("bright", g_settings.brightness);
  p.putUShort("idle_dim", g_settings.idle_dim_s);
  p.putInt("utc_off", g_settings.utc_offset_s);
  p.putBool("h24", g_settings.h24);
  if (g_settings.has_wol_mac) p.putBytes("wol_mac", g_settings.wol_mac, sizeof(g_settings.wol_mac));
  p.end();
}
