#include "bambu_model.h"

#include <ArduinoJson.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
BambuPhase phase_from(const char* s) {
  if (!strcmp(s, "IDLE")) return BambuPhase::Idle;
  if (!strcmp(s, "PREPARE") || !strcmp(s, "SLICING")) return BambuPhase::Preparing;
  if (!strcmp(s, "RUNNING")) return BambuPhase::Printing;
  if (!strcmp(s, "PAUSE")) return BambuPhase::Paused;
  if (!strcmp(s, "FINISH")) return BambuPhase::Finished;
  if (!strcmp(s, "FAILED")) return BambuPhase::Failed;
  return BambuPhase::Idle;  // unknown future state: show the printer as present, not printing
}

int as_int(JsonVariantConst v) { return v.is<const char*>() ? atoi(v.as<const char*>()) : v.as<int>(); }

// "RRGGBBAA" → 0xFFRRGGBB; empty or fully transparent → 0.
uint32_t parse_color(const char* s) {
  if (!s || strlen(s) < 6) return 0;
  char rgb[7];
  memcpy(rgb, s, 6);
  rgb[6] = '\0';
  if (strlen(s) >= 8 && !strncmp(s + 6, "00", 2)) return 0;
  return 0xFF000000u | uint32_t(strtoul(rgb, nullptr, 16));
}

void update_ams_color(BambuState& st) {
  if (st.tray_now < 4) st.ams_color = st.tray_rgb[st.tray_now];
  else if (st.tray_now == 254) st.ams_color = st.external_rgb;
  else st.ams_color = 0;  // 255 none, or a second AMS the A1 mini doesn't have
}
}  // namespace

void bambu_reset(BambuState& st) {
  memset(&st, 0, sizeof st);
  st.phase = BambuPhase::NotSetUp;
  st.tray_now = 255;
}

void bambu_merge(BambuState& st, const char* json, size_t len) {
  if (!json || !len) return;
  JsonDocument filter;
  JsonObject f = filter["print"].to<JsonObject>();
  for (const char* k : {"gcode_state", "mc_percent", "mc_remaining_time", "layer_num", "total_layer_num",
                        "nozzle_temper", "nozzle_target_temper", "bed_temper", "bed_target_temper", "subtask_name"}) {
    f[k] = true;
  }
  f["hms"][0]["attr"] = true;
  f["hms"][0]["code"] = true;
  f["ams"]["tray_now"] = true;
  f["ams"]["ams"][0]["id"] = true;
  f["ams"]["ams"][0]["tray"][0]["id"] = true;
  f["ams"]["ams"][0]["tray"][0]["tray_color"] = true;
  f["vt_tray"]["tray_color"] = true;

  JsonDocument doc;
  if (deserializeJson(doc, json, len, DeserializationOption::Filter(filter))) return;
  JsonObjectConst p = doc["print"];
  if (p.isNull()) return;

  if (const char* s = p["gcode_state"]) st.phase = phase_from(s);
  if (!p["mc_percent"].isNull()) st.percent = as_int(p["mc_percent"]);
  if (!p["mc_remaining_time"].isNull()) st.remaining_min = as_int(p["mc_remaining_time"]);
  if (!p["layer_num"].isNull()) st.layer = as_int(p["layer_num"]);
  if (!p["total_layer_num"].isNull()) st.layer_total = as_int(p["total_layer_num"]);
  if (!p["nozzle_temper"].isNull()) st.nozzle = p["nozzle_temper"].as<float>();
  if (!p["nozzle_target_temper"].isNull()) st.nozzle_target = p["nozzle_target_temper"].as<float>();
  if (!p["bed_temper"].isNull()) st.bed = p["bed_temper"].as<float>();
  if (!p["bed_target_temper"].isNull()) st.bed_target = p["bed_target_temper"].as<float>();
  if (const char* s = p["subtask_name"]) strlcpy(st.filename, s, sizeof st.filename);

  JsonArrayConst hms = p["hms"];
  if (!hms.isNull()) {
    if (hms.size() == 0) {
      st.error[0] = '\0';
    } else {
      const uint32_t attr = hms[0]["attr"] | 0u, code = hms[0]["code"] | 0u;
      snprintf(st.error, sizeof st.error, "HMS %04X_%04X_%04X_%04X", unsigned(attr >> 16), unsigned(attr & 0xFFFF),
               unsigned(code >> 16), unsigned(code & 0xFFFF));
    }
  }

  bool tray_changed = false;
  JsonObjectConst ams = p["ams"];
  for (JsonObjectConst unit : ams["ams"].as<JsonArrayConst>()) {
    if (as_int(unit["id"]) != 0) continue;  // A1 mini: one AMS lite
    for (JsonObjectConst t : unit["tray"].as<JsonArrayConst>()) {
      const int id = as_int(t["id"]);
      if (id < 0 || id > 3) continue;
      st.tray_rgb[id] = parse_color(t["tray_color"]);
      tray_changed = true;
    }
  }
  if (!ams["tray_now"].isNull()) {
    const int n = as_int(ams["tray_now"]);
    st.tray_now = uint8_t(n < 0 || n > 255 ? 255 : n);
    tray_changed = true;
  }
  if (const char* c = p["vt_tray"]["tray_color"]) {
    st.external_rgb = parse_color(c);
    tray_changed = true;
  }
  if (tray_changed) update_ams_color(st);
}
