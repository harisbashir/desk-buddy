#include "services/moonraker.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WebSocketsClient.h>
#include <WiFi.h>

#include <algorithm>
#include <cstring>

#include "bus.h"
#include "services/settings.h"

namespace {

// Fields we subscribe to. exclude_object's object list (with polygons) can
// exceed the WebSocket library's 15 KB message limit, so names are fetched
// over HTTP with a streaming filter instead (fetch_objects).
constexpr const char* kSubscribe =
    R"({"objects":{"print_stats":["filename","print_duration","state","message","info"],)"
    R"("virtual_sdcard":["progress"],"display_status":["message"],"extruder":["temperature","target"],)"
    R"("heater_bed":["temperature","target"],"fan":["speed"],)"
    R"("gcode_move":["speed_factor","extrude_factor","homing_origin"],"toolhead":["homed_axes"],)"
    R"("idle_timeout":["state"],"exclude_object":["excluded_objects"],)"
    R"("filament_switch_sensor filament_sensor":["filament_detected"],"webhooks":["state","state_message"]}})";

constexpr uint32_t kCallTimeoutMs = 5000;
constexpr uint32_t kGcodeTimeoutMs = 120000;  // G28, M109 and friends reply when done
constexpr uint32_t kOfflineGraceMs = 3000;    // heartbeat finds a dead link in ≤ 6 s
constexpr uint32_t kResubscribeMs = 3000;
constexpr int kMaxPending = 8;
constexpr size_t kMacroLen = 32;

// ---- task → UI ---------------------------------------------------------------

enum class Ev : uint8_t { Status, Offline, Banner, Files, Macros };
struct Event {
  Ev kind;
  void* data;  // malloc'd; freed on the UI side
  size_t count;
};

// ---- UI → task ---------------------------------------------------------------

enum class Cmd : uint8_t { Call, Files, Macros, Objects };
struct Command {
  Cmd kind;
  char method[40];
  char* params;  // malloc'd JSON or nullptr
};

struct Config {
  char url[96];
  char key[64];
};

QueueHandle_t g_events = nullptr;
QueueHandle_t g_cmds = nullptr;
QueueHandle_t g_cfg = nullptr;
volatile bool g_connected = false;

// ---- UI-side state -----------------------------------------------------------

SovolState g_state;
void (*g_files_cb)(const FileEntry*, size_t) = nullptr;
void (*g_macros_cb)(const char* const*, size_t) = nullptr;
char g_last_filename[sizeof(PrinterState::filename)] = {};

void post(Ev kind, void* data, size_t count) {
  Event ev{kind, data, count};
  if (xQueueSend(g_events, &ev, 0) != pdTRUE) free(data);
}

char* dup(const char* s, size_t len) {
  char* p = static_cast<char*>(malloc(len + 1));
  if (!p) return nullptr;
  memcpy(p, s, len);
  p[len] = '\0';
  return p;
}

void post_text(Ev kind, const char* s, size_t len) {
  if (char* p = dup(s, len)) post(kind, p, len);
}

void post_text(Ev kind, const char* s) { post_text(kind, s, strlen(s)); }

// ---- task side ---------------------------------------------------------------

enum class Pending : uint8_t { None, Subscribe, Call, Macros };
struct PendingCall {
  Pending kind = Pending::None;
  uint32_t id = 0;
  uint32_t deadline = 0;
  char method[40] = {};
};

WebSocketsClient* g_ws = nullptr;
Config g_conf{};
MoonrakerUrl g_url{};
bool g_have_url = false;
PendingCall g_pending[kMaxPending];
uint32_t g_next_id = 1;
bool g_subscribed = false;
uint32_t g_subscribe_at = 0;
uint32_t g_down_since = 0;
bool g_offline_posted = false;

PendingCall* add_pending(Pending kind, const char* method, uint32_t timeout) {
  for (auto& p : g_pending) {
    if (p.kind == Pending::None) {
      p.kind = kind;
      p.id = g_next_id++;
      p.deadline = millis() + timeout;
      strlcpy(p.method, method, sizeof p.method);
      return &p;
    }
  }
  return nullptr;
}

bool send_rpc(Pending kind, const char* method, const char* params, uint32_t timeout) {
  PendingCall* p = add_pending(kind, method, timeout);
  if (!p) return false;
  String msg;
  msg.reserve(64 + strlen(method) + (params ? strlen(params) : 0));
  msg += R"({"jsonrpc":"2.0","method":")";
  msg += method;
  msg += '"';
  if (params && *params) {
    msg += R"(,"params":)";
    msg += params;
  }
  msg += R"(,"id":)";
  msg += p->id;
  msg += '}';
  if (!g_ws->sendTXT(msg)) {
    p->kind = Pending::None;
    return false;
  }
  return true;
}

void subscribe() {
  g_subscribe_at = millis() + kResubscribeMs;  // retry unless the result arrives
  send_rpc(Pending::Subscribe, "printer.objects.subscribe", kSubscribe, kCallTimeoutMs);
}

void post_klippy_not_ready(const char* why) {
  char buf[192];
  JsonDocument d;
  d[0]["webhooks"]["state"] = "startup";
  d[0]["webhooks"]["state_message"] = why;
  d[1] = 0;
  size_t n = serializeJson(d, buf, sizeof buf);
  post_text(Ev::Status, buf, n);
}

void banner(const char* method, const char* message) {
  char buf[96];
  snprintf(buf, sizeof buf, "%s", message && *message ? message : method);
  post_text(Ev::Banner, buf);
}

// Text after `"key":` in a JSON-RPC message; ArduinoJson stops at the end of
// the first value, so the rest of the envelope doesn't matter.
const char* after_key(const char* msg, size_t len, const char* key, size_t& rest) {
  const char* p = static_cast<const char*>(memmem(msg, len, key, strlen(key)));
  if (!p) return nullptr;
  p += strlen(key);
  rest = len - size_t(p - msg);
  return p;
}

void handle_macros(const char* msg, size_t len) {
  JsonDocument filter;
  filter["result"]["objects"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, msg, len, DeserializationOption::Filter(filter))) return;
  auto* names = static_cast<char(*)[kMacroLen]>(calloc(kMaxMacros, kMacroLen));
  if (!names) return;
  size_t n = 0;
  for (const char* o : doc["result"]["objects"].as<JsonArrayConst>()) {
    if (!o || strncmp(o, "gcode_macro ", 12) != 0) continue;
    const char* name = o + 12;
    if (*name == '_' || strlen(name) >= kMacroLen) continue;
    if (n >= kMaxMacros) break;
    strlcpy(names[n++], name, kMacroLen);
  }
  post(Ev::Macros, names, n);
}

void handle_response(const char* msg, size_t len) {
  JsonDocument filter;
  filter["id"] = true;
  filter["error"]["message"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, msg, len, DeserializationOption::Filter(filter))) return;
  uint32_t id = doc["id"] | 0u;
  PendingCall* call = nullptr;
  for (auto& p : g_pending)
    if (p.kind != Pending::None && p.id == id) call = &p;
  if (!call) return;
  const Pending kind = call->kind;
  call->kind = Pending::None;
  const char* err = doc["error"]["message"];
  const bool failed = !doc["error"].isNull();

  switch (kind) {
    case Pending::Subscribe:
      if (failed) {
        post_klippy_not_ready(err ? err : "Klipper not ready");
        return;  // retried at g_subscribe_at
      } else {
        size_t rest;
        if (const char* r = after_key(msg, len, "\"result\":", rest)) post_text(Ev::Status, r, rest);
        g_subscribed = true;
      }
      return;
    case Pending::Call:
      if (failed) banner(call->method, err);
      return;
    case Pending::Macros:
      if (!failed) handle_macros(msg, len);
      return;
    case Pending::None: return;
  }
}

void handle_text(const char* msg, size_t len) {
  static const char kMethod[] = "\"method\":\"";
  size_t rest;
  if (const char* m = after_key(msg, len, kMethod, rest)) {
    if (rest >= 20 && !strncmp(m, "notify_status_update", 20)) {
      size_t prest;
      if (const char* p = after_key(msg, len, "\"params\":", prest)) post_text(Ev::Status, p, prest);
    } else if (rest >= 19 && !strncmp(m, "notify_klippy_ready", 19)) {
      subscribe();
    } else if (rest >= 26 && !strncmp(m, "notify_klippy_disconnected", 26)) {
      g_subscribed = false;
      post_klippy_not_ready("Klipper disconnected");
      g_subscribe_at = millis() + kResubscribeMs;
    } else if (rest >= 22 && !strncmp(m, "notify_klippy_shutdown", 22)) {
      // webhooks.state arrives through the subscription.
    }
    return;
  }
  if (memmem(msg, len, "\"id\":", 5)) handle_response(msg, len);
}

void on_ws(WStype_t type, uint8_t* payload, size_t len) {
  switch (type) {
    case WStype_CONNECTED:
      g_connected = true;
      g_subscribed = false;
      g_offline_posted = false;
      subscribe();
      break;
    case WStype_DISCONNECTED:
      if (g_connected) g_down_since = millis();
      g_connected = false;
      g_subscribed = false;
      for (auto& p : g_pending) p.kind = Pending::None;
      break;
    case WStype_TEXT: handle_text(reinterpret_cast<const char*>(payload), len); break;
    default: break;
  }
}

String base_url() {
  String s = "http://";
  s += g_url.host;
  s += ':';
  s += g_url.port;
  return s;
}

bool http_get(HTTPClient& http, const String& path) {
  http.setTimeout(kCallTimeoutMs);
  http.useHTTP10(true);  // no chunked encoding: lets us stream-parse
  if (!http.begin(base_url() + path)) return false;
  if (g_conf.key[0]) http.addHeader("X-Api-Key", g_conf.key);
  if (http.GET() != 200) {
    http.end();
    return false;
  }
  return true;
}

void fetch_files() {
  HTTPClient http;
  if (!http_get(http, "/server/files/list?root=gcodes")) {
    banner("files", "Couldn't load the file list");
    return;
  }
  JsonDocument filter;
  filter["result"][0]["path"] = true;
  filter["result"][0]["modified"] = true;
  JsonDocument doc;
  DeserializationError e = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (e) {
    banner("files", "Couldn't read the file list");
    return;
  }
  auto* files = static_cast<FileEntry*>(calloc(kMaxFiles, sizeof(FileEntry)));
  if (!files) return;
  size_t n = 0;
  for (JsonObjectConst f : doc["result"].as<JsonArrayConst>()) {
    const char* path = f["path"];
    if (!path || strlen(path) >= sizeof files[0].path) continue;  // can't start a cut-off path
    FileEntry entry{};
    strlcpy(entry.path, path, sizeof entry.path);
    entry.modified = uint32_t(f["modified"] | 0.0);
    if (n < kMaxFiles) {
      files[n++] = entry;
    } else {
      // Replace the oldest kept entry if this one is newer.
      auto oldest = std::min_element(files, files + n,
                                     [](const FileEntry& a, const FileEntry& b) { return a.modified < b.modified; });
      if (entry.modified > oldest->modified) *oldest = entry;
    }
  }
  std::sort(files, files + n, [](const FileEntry& a, const FileEntry& b) { return a.modified > b.modified; });
  post(Ev::Files, files, n);
}

void fetch_objects() {
  HTTPClient http;
  if (!http_get(http, "/printer/objects/query?exclude_object=objects,excluded_objects")) return;
  JsonDocument filter;
  filter["result"]["status"]["exclude_object"]["objects"][0]["name"] = true;
  filter["result"]["status"]["exclude_object"]["excluded_objects"] = true;
  JsonDocument doc;
  DeserializationError e = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (e) return;
  String out;
  serializeJson(doc["result"], out);
  post_text(Ev::Status, out.c_str(), out.length());
}

void apply_config(const Config& c) {
  g_conf = c;
  if (g_ws) g_ws->disconnect();
  g_connected = false;
  g_subscribed = false;
  g_have_url = moonraker_parse_url(c.url, g_url);
  g_down_since = millis();
  g_offline_posted = false;
  if (!g_have_url) return;
  if (!g_ws) {
    g_ws = new WebSocketsClient();
    g_ws->onEvent(on_ws);
  }
  if (c.key[0]) {
    char header[80];
    snprintf(header, sizeof header, "X-Api-Key: %s", c.key);
    g_ws->setExtraHeaders(header);
  } else {
    g_ws->setExtraHeaders(nullptr);
  }
  g_ws->begin(g_url.host, g_url.port, "/websocket");
  g_ws->setReconnectInterval(1000);
  g_ws->enableHeartbeat(2000, 2000, 2);
}

void run_command(const Command& c) {
  switch (c.kind) {
    case Cmd::Call: {
      const bool gcode = !strcmp(c.method, "printer.gcode.script");
      if (!g_connected || !send_rpc(Pending::Call, c.method, c.params, gcode ? kGcodeTimeoutMs : kCallTimeoutMs))
        banner(c.method, "Printer isn't connected");
      break;
    }
    case Cmd::Macros:
      if (g_connected) send_rpc(Pending::Macros, "printer.objects.list", nullptr, kCallTimeoutMs);
      break;
    case Cmd::Files: fetch_files(); break;
    case Cmd::Objects: fetch_objects(); break;
  }
}

void task(void*) {
  Config c;
  for (;;) {
    if (xQueueReceive(g_cfg, &c, 0) == pdTRUE) apply_config(c);

    if (g_have_url && WiFi.status() == WL_CONNECTED) {
      g_ws->loop();
      const uint32_t now = millis();
      if (!g_connected) {
        // Back off 1 → 30 s: half the time we've been down.
        uint32_t down = now - g_down_since;
        g_ws->setReconnectInterval(std::min<uint32_t>(30000, std::max<uint32_t>(1000, down / 2)));
      } else if (!g_subscribed && int32_t(now - g_subscribe_at) >= 0) {
        subscribe();
      }
      for (auto& p : g_pending) {
        if (p.kind != Pending::None && int32_t(now - p.deadline) >= 0) {
          if (p.kind == Pending::Call) banner(p.method, "Printer didn't respond");
          p.kind = Pending::None;
        }
      }
    }
    if (g_have_url && !g_connected && !g_offline_posted && millis() - g_down_since > kOfflineGraceMs) {
      g_offline_posted = true;
      post(Ev::Offline, nullptr, 0);
    }

    Command cmd;
    while (xQueueReceive(g_cmds, &cmd, 0) == pdTRUE) {
      run_command(cmd);
      free(cmd.params);
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

bool queue_cmd(Cmd kind, const char* method, const char* params) {
  if (!g_cmds) return false;
  Command c{kind, {}, nullptr};
  if (method) strlcpy(c.method, method, sizeof c.method);
  if (params && !(c.params = dup(params, strlen(params)))) return false;
  if (xQueueSend(g_cmds, &c, 0) != pdTRUE) {
    free(c.params);
    return false;
  }
  return true;
}

}  // namespace

void moonraker_begin() {
  moonraker_reset(g_state.printer);
  g_events = xQueueCreate(16, sizeof(Event));
  g_cmds = xQueueCreate(8, sizeof(Command));
  g_cfg = xQueueCreate(1, sizeof(Config));
  xTaskCreatePinnedToCore(task, "moonraker", 6656, nullptr, 1, nullptr, 0);
  moonraker_reconfigure();
}

void moonraker_reconfigure() {
  Config c{};
  strlcpy(c.url, settings().moonraker_url, sizeof c.url);
  strlcpy(c.key, settings().moonraker_key, sizeof c.key);
  g_state.configured = c.url[0] != '\0';
  if (!g_state.configured) moonraker_reset(g_state.printer);
  xQueueOverwrite(g_cfg, &c);
  bus_publish(Topic::Sovol, &g_state);
}

void moonraker_loop() {
  Event ev;
  bool changed = false;
  while (xQueueReceive(g_events, &ev, 0) == pdTRUE) {
    switch (ev.kind) {
      case Ev::Status:
        moonraker_merge(g_state.printer, static_cast<const char*>(ev.data), ev.count);
        changed = true;
        break;
      case Ev::Offline:
        g_state.printer.phase = PrintPhase::Offline;
        g_state.printer.klippy = 0;
        changed = true;
        break;
      case Ev::Banner:
        strlcpy(g_state.banner, static_cast<const char*>(ev.data), sizeof g_state.banner);
        g_state.banner_seq++;
        changed = true;
        break;
      case Ev::Files:
        if (g_files_cb) g_files_cb(static_cast<const FileEntry*>(ev.data), ev.count);
        g_files_cb = nullptr;
        break;
      case Ev::Macros: {
        auto* names = static_cast<char(*)[kMacroLen]>(ev.data);
        const char* ptrs[kMaxMacros];
        for (size_t i = 0; i < ev.count; i++) ptrs[i] = names[i];
        if (g_macros_cb) g_macros_cb(ptrs, ev.count);
        g_macros_cb = nullptr;
        break;
      }
    }
    free(ev.data);
  }
  if (!changed) return;
  // A new file means new objects: fetch their names (not subscribed, see kSubscribe).
  if (strcmp(g_last_filename, g_state.printer.filename) != 0) {
    strlcpy(g_last_filename, g_state.printer.filename, sizeof g_last_filename);
    if (g_last_filename[0]) queue_cmd(Cmd::Objects, nullptr, nullptr);
    else g_state.printer.object_count = 0, g_state.printer.excluded_mask = 0;
  }
#ifdef DB_MOONRAKER_LOG
  static uint32_t last_log = 0;
  if (millis() - last_log > 5000) {
    last_log = millis();
    const PrinterState& p = g_state.printer;
    log_w("sovol phase=%d nozzle=%.1f/%.0f bed=%.1f/%.0f progress=%.3f eta=%ld objects=%u msg='%s'", int(p.phase),
          p.nozzle, p.nozzle_target, p.bed, p.bed_target, p.progress, long(p.eta_s), p.object_count, p.message);
  }
#endif
  bus_publish(Topic::Sovol, &g_state);
}

const SovolState& moonraker_state() { return g_state; }

bool moonraker_call(const char* method, const char* params_json) {
  if (!g_connected) return false;
  return queue_cmd(Cmd::Call, method, params_json);
}

bool moonraker_gcode(const char* script) {
  JsonDocument d;
  d["script"] = script;
  String params;
  serializeJson(d, params);
  return moonraker_call("printer.gcode.script", params.c_str());
}

void moonraker_list_files(void (*cb)(const FileEntry*, size_t)) {
  g_files_cb = cb;
  if (!queue_cmd(Cmd::Files, nullptr, nullptr)) g_files_cb = nullptr;
}

void moonraker_list_macros(void (*cb)(const char* const*, size_t)) {
  g_macros_cb = cb;
  if (!queue_cmd(Cmd::Macros, nullptr, nullptr)) g_macros_cb = nullptr;
}
