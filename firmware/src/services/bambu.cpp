#include "services/bambu.h"

#include <Arduino.h>
#include <WiFi.h>
#include <mqtt_client.h>

#include <cstring>

#include "bus.h"
#include "services/bambu_ca.h"
#include "services/settings.h"

namespace {
constexpr size_t kMsgBuf = 16 * 1024;       // one report, assembled from MQTT fragments
constexpr uint32_t kRetryMinMs = 10000;
constexpr uint32_t kRetryMaxMs = 600000;    // auth failures and repeated drops back off to 10 min
constexpr uint32_t kQuietMs = 330000;       // no report this long: ask for a pushall
constexpr uint32_t kAnswerMs = 30000;       // pushall unanswered this long: printer is off

esp_mqtt_client_handle_t g_client = nullptr;
char* g_buf = nullptr;  // kMsgBuf, allocated only while a Bambu account is set up
bool g_heap_warned = false;
portMUX_TYPE g_mux = portMUX_INITIALIZER_UNLOCKED;

// Shared with the MQTT task (under g_mux).
BambuState g_shared;
volatile bool g_dirty = false;
volatile bool g_connected = false;
volatile bool g_auth_failed = false;
volatile bool g_dropped = false;
volatile uint32_t g_last_report = 0;

// UI task only.
BambuState g_state;
PushallLimiter g_limiter;
uint32_t g_retry_at = 0;
uint32_t g_retry_ms = kRetryMinMs;
uint32_t g_pushall_at = 0;  // 0: no pushall awaiting an answer
char g_topic_req[48];

bool configured() {
  const Settings& s = settings();
  return s.bambu_token[0] && s.bambu_uid[0] && s.bambu_serial[0];
}

void set_phase(BambuPhase p) {
  portENTER_CRITICAL(&g_mux);
  g_shared.phase = p;
  g_dirty = true;
  portEXIT_CRITICAL(&g_mux);
}

void on_event(void*, esp_event_base_t, int32_t id, void* data) {
  auto* e = static_cast<esp_mqtt_event_handle_t>(data);
  switch (static_cast<esp_mqtt_event_id_t>(id)) {
    case MQTT_EVENT_CONNECTED: {
      char topic[48];
      snprintf(topic, sizeof topic, "device/%s/report", settings().bambu_serial);
      esp_mqtt_client_subscribe(g_client, topic, 0);
      g_auth_failed = false;
      g_connected = true;
      break;
    }
    case MQTT_EVENT_DISCONNECTED:
      g_connected = false;
      g_dropped = true;
      break;
    case MQTT_EVENT_ERROR:
      if (e->error_handle && e->error_handle->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED) {
        const auto rc = e->error_handle->connect_return_code;
        if (rc == MQTT_CONNECTION_REFUSE_BAD_USERNAME || rc == MQTT_CONNECTION_REFUSE_NOT_AUTHORIZED) {
          g_auth_failed = true;
        }
      }
      break;
    case MQTT_EVENT_DATA: {
      // Large reports arrive in pieces: total_data_len is the whole message.
      if (e->total_data_len <= 0 || size_t(e->total_data_len) >= kMsgBuf) break;  // drop oversize
      if (e->current_data_offset + e->data_len > e->total_data_len) break;
      memcpy(g_buf + e->current_data_offset, e->data, e->data_len);
      if (e->current_data_offset + e->data_len < e->total_data_len) break;
      BambuState next;
      portENTER_CRITICAL(&g_mux);
      next = g_shared;
      portEXIT_CRITICAL(&g_mux);
      const BambuPhase before = next.phase;
      bambu_merge(next, g_buf, size_t(e->total_data_len));
      // A delta without gcode_state after Offline still proves the printer is there.
      if (next.phase == before && (before == BambuPhase::Offline || before == BambuPhase::NotSetUp)) {
        next.phase = BambuPhase::Idle;
      }
      portENTER_CRITICAL(&g_mux);
      next.token_expired = g_shared.token_expired;
      g_shared = next;
      g_dirty = true;
      portEXIT_CRITICAL(&g_mux);
      g_last_report = millis();
      break;
    }
    default: break;
  }
}

void stop_client() {
  if (!g_client) return;
  esp_mqtt_client_destroy(g_client);  // stops its task and frees the TLS session
  g_client = nullptr;
  g_connected = false;
}

void start_client() {
  const Settings& s = settings();
  char uri[64], user[32];
  snprintf(uri, sizeof uri, "mqtts://%s.mqtt.bambulab.com:8883", strcmp(s.bambu_region, "cn") == 0 ? "cn" : "us");
  snprintf(user, sizeof user, "u_%s", s.bambu_uid);
  snprintf(g_topic_req, sizeof g_topic_req, "device/%s/request", s.bambu_serial);

  esp_mqtt_client_config_t cfg = {};
  cfg.uri = uri;
  cfg.username = user;
  cfg.password = s.bambu_token;
  cfg.cert_pem = kBambuRootCa;
  cfg.buffer_size = 2048;  // fragments land in g_buf, so the client's own buffer stays small
  cfg.out_buffer_size = 512;
  cfg.disable_auto_reconnect = true;  // bambu_loop backs off instead of hammering the broker
  cfg.keepalive = 60;
  cfg.task_stack = 6144;
  log_i("bambu: connecting, free heap %u", ESP.getFreeHeap());
  g_client = esp_mqtt_client_init(&cfg);  // copies the strings
  if (!g_client) return;
  esp_mqtt_client_register_event(g_client, MQTT_EVENT_ANY, on_event, nullptr);
  g_dropped = false;
  if (esp_mqtt_client_start(g_client) != ESP_OK) stop_client();
}

void request_pushall() {
  if (!g_client || !g_connected || !g_limiter.allow(millis())) return;
  esp_mqtt_client_publish(g_client, g_topic_req, R"({"pushing":{"sequence_id":"0","command":"pushall"}})", 0, 0, 0);
  g_pushall_at = millis() | 1;
}

void schedule_retry() {
  g_retry_at = millis() + g_retry_ms;
  g_retry_ms = g_retry_ms * 2 > kRetryMaxMs ? kRetryMaxMs : g_retry_ms * 2;
}
}  // namespace

void bambu_begin() {
  bambu_reset(g_shared);
  bambu_reset(g_state);
  bambu_reconfigure();
}

void bambu_reconfigure() {
  stop_client();
  g_limiter.reset();
  g_retry_ms = kRetryMinMs;
  g_retry_at = 0;
  g_pushall_at = 0;
  g_heap_warned = false;
  if (!configured() && g_buf) {  // the heap is tight: hold the buffer only while signed in
    free(g_buf);
    g_buf = nullptr;
  }
  portENTER_CRITICAL(&g_mux);
  bambu_reset(g_shared);
  g_shared.phase = configured() ? BambuPhase::Offline : BambuPhase::NotSetUp;
  g_dirty = true;
  portEXIT_CRITICAL(&g_mux);
}

void bambu_loop() {
  const uint32_t now = millis();
  if (configured() && !g_buf) {
    const size_t free8 = heap_caps_get_free_size(MALLOC_CAP_8BIT);
    if (bambu_heap_ok(free8)) {
      g_buf = static_cast<char*>(malloc(kMsgBuf));
    } else if (!g_heap_warned) {
      g_heap_warned = true;
      log_w("bambu: not started, %u bytes free (needs %u)", (unsigned)free8, (unsigned)kBambuMinHeap);
    }
  }
  if (configured() && g_buf) {
    if (g_auth_failed) {
      // Token rejected: say so and wait for the companion to push a new one.
      g_auth_failed = false;
      stop_client();
      portENTER_CRITICAL(&g_mux);
      g_shared.token_expired = true;
      g_shared.phase = BambuPhase::Offline;
      g_dirty = true;
      portEXIT_CRITICAL(&g_mux);
      g_retry_ms = kRetryMaxMs;
      schedule_retry();
    } else if (g_client && g_dropped) {
      stop_client();
      set_phase(BambuPhase::Offline);
      schedule_retry();
    } else if (!g_client && WiFi.isConnected() && int32_t(now - g_retry_at) >= 0) {
      start_client();
      if (!g_client) schedule_retry();
    }

    if (g_connected) {
      if (g_shared.token_expired) {
        portENTER_CRITICAL(&g_mux);
        g_shared.token_expired = false;
        g_dirty = true;
        portEXIT_CRITICAL(&g_mux);
      }
      if (g_last_report && now - g_last_report < kQuietMs) g_retry_ms = kRetryMinMs;  // healthy again
      // Full report on connect, then whenever the printer has gone quiet (limited to every 5 min).
      if (!g_last_report || now - g_last_report >= kQuietMs) request_pushall();
      if (g_pushall_at && int32_t(g_last_report - g_pushall_at) >= 0) g_pushall_at = 0;  // answered
      if (g_pushall_at && now - g_pushall_at >= kAnswerMs) {
        g_pushall_at = 0;
        set_phase(BambuPhase::Offline);  // the broker is up but the printer didn't answer
      }
    }
  }

  if (!g_dirty) return;
  portENTER_CRITICAL(&g_mux);
  g_state = g_shared;
  g_dirty = false;
  portEXIT_CRITICAL(&g_mux);
  bus_publish(Topic::Bambu, &g_state);
}

const BambuState& bambu_state() { return g_state; }
