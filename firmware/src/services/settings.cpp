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
  Preferences p;
  if (!p.begin(kNs, false)) return;  // read-write so the namespace exists
  get_str(p, "mr_url", g_settings.moonraker_url, sizeof(g_settings.moonraker_url));
  get_str(p, "mr_key", g_settings.moonraker_key, sizeof(g_settings.moonraker_key));
  get_str(p, "bb_token", g_settings.bambu_token, sizeof(g_settings.bambu_token));
  get_str(p, "bb_uid", g_settings.bambu_uid, sizeof(g_settings.bambu_uid));
  get_str(p, "bb_serial", g_settings.bambu_serial, sizeof(g_settings.bambu_serial));
  get_str(p, "bb_region", g_settings.bambu_region, sizeof(g_settings.bambu_region));
  if (p.isKey("pair_key") && p.getBytesLength("pair_key") == sizeof(g_settings.pair_key)) {
    p.getBytes("pair_key", g_settings.pair_key, sizeof(g_settings.pair_key));
  }
  g_settings.paired = p.getBool("paired", false);
  g_settings.brightness = p.getUChar("bright", g_settings.brightness);
  g_settings.idle_dim_s = p.getUShort("idle_dim", g_settings.idle_dim_s);
  p.end();
}

void settings_save() {
  Preferences p;
  if (!p.begin(kNs, false)) return;
  p.putString("mr_url", g_settings.moonraker_url);
  p.putString("mr_key", g_settings.moonraker_key);
  p.putString("bb_token", g_settings.bambu_token);
  p.putString("bb_uid", g_settings.bambu_uid);
  p.putString("bb_serial", g_settings.bambu_serial);
  p.putString("bb_region", g_settings.bambu_region);
  p.putBytes("pair_key", g_settings.pair_key, sizeof(g_settings.pair_key));
  p.putBool("paired", g_settings.paired);
  p.putUChar("bright", g_settings.brightness);
  p.putUShort("idle_dim", g_settings.idle_dim_s);
  p.end();
}
