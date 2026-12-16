#include "services/wifi_setup.h"

#include <Arduino.h>
#include <DNSServer.h>
#include <ESPAsyncWebServer.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <lvgl.h>

#include "bus.h"
#include "ui/theme.h"

namespace {
constexpr const char* kApName = "DeskBuddy-Setup";
constexpr const char* kHostname = "desk-buddy";
constexpr uint32_t kJoinTimeoutMs = 30000;
constexpr uint32_t kRetryStoredMs = 60000;
constexpr uint16_t kCompanionPort = 81;

enum class Phase { Joining, Portal, PortalJoining, Connected };

Phase g_phase = Phase::Joining;
uint32_t g_phase_ms = 0;
uint32_t g_last_publish = 0;
bool g_mdns = false;
WifiState g_state{};
DNSServer g_dns;
AsyncWebServer* g_http = nullptr;
lv_obj_t* g_screen = nullptr;
lv_obj_t* g_screen_body = nullptr;

// Written by the async_tcp task, read by loop().
portMUX_TYPE g_mux = portMUX_INITIALIZER_UNLOCKED;
volatile bool g_creds_pending = false;
char g_new_ssid[33];
char g_new_pass[65];
char g_join_ssid[33];

bool has_stored_creds() {
  wifi_config_t conf;
  if (esp_wifi_get_config(WIFI_IF_STA, &conf) != ESP_OK) return false;
  return conf.sta.ssid[0] != 0;
}

void set_phase(Phase p) {
  static const char* const kNames[] = {"joining", "portal", "portal-joining", "connected"};
  log_i("wifi phase -> %s", kNames[static_cast<int>(p)]);
  g_phase = p;
  g_phase_ms = millis();
}

// ---- screen -------------------------------------------------------------
void show_screen(const char* body) {
  if (!g_screen) {
    g_screen = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(g_screen);
    lv_obj_set_size(g_screen, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(g_screen, theme::bg(), 0);
    lv_obj_set_style_bg_opa(g_screen, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(g_screen, 24, 0);
    lv_obj_add_flag(g_screen, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_flex_flow(g_screen, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(g_screen, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(g_screen, 10, 0);

    lv_obj_t* icon = lv_label_create(g_screen);
    lv_obj_set_style_text_font(icon, &db_icons_28, 0);
    lv_obj_set_style_text_color(icon, theme::accent(), 0);
    lv_label_set_text(icon, ICON_WIFI);

    lv_obj_t* title = lv_label_create(g_screen);
    lv_obj_set_style_text_font(title, &db_font_title, 0);
    lv_label_set_text(title, "Set Up Wi-Fi");

    g_screen_body = lv_label_create(g_screen);
    lv_obj_set_width(g_screen_body, LV_PCT(100));
    lv_label_set_long_mode(g_screen_body, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_color(g_screen_body, theme::secondary(), 0);
  }
  lv_label_set_text(g_screen_body, body);
}

void hide_screen() {
  if (g_screen) lv_obj_delete(g_screen);
  g_screen = nullptr;
  g_screen_body = nullptr;
}

// ---- portal -------------------------------------------------------------
void html_escape(String& out, const String& in) {
  for (char c : in) {
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      default: out += c;
    }
  }
}

String portal_page() {
  String html;
  html.reserve(3000);
  html += F("<!DOCTYPE html><html><head><meta name=viewport content='width=device-width,initial-scale=1'>"
            "<title>Desk Buddy</title><style>"
            "body{font-family:-apple-system,system-ui,sans-serif;background:#000;color:#fff;margin:0;padding:24px}"
            "h1{font-size:28px;margin:0 0 8px}p{color:#a1a1a6}label{display:block;margin:16px 0 6px;color:#a1a1a6}"
            "select,input{width:100%;box-sizing:border-box;font-size:17px;padding:12px;border-radius:10px;"
            "border:0;background:#1c1c1e;color:#fff}"
            "button{width:100%;margin-top:24px;font-size:17px;font-weight:600;padding:14px;border:0;"
            "border-radius:12px;background:#0a84ff;color:#fff}</style></head><body>"
            "<h1>Desk Buddy</h1><p>Choose the Wi-Fi network Desk Buddy should join.</p>"
            "<form method=post action=/save><label for=s>Network</label><select id=s name=ssid>");
  const int n = WiFi.scanComplete();
  for (int i = 0; i < n; ++i) {
    const String ssid = WiFi.SSID(i);
    if (ssid.isEmpty()) continue;
    html += "<option value=\"";
    html_escape(html, ssid);
    html += "\">";
    html_escape(html, ssid);
    html += "</option>";
  }
  html += F("</select><label for=o>Or type a network name</label><input id=o name=other autocomplete=off>"
            "<label for=p>Password</label><input id=p name=pass type=password>"
            "<button type=submit>Join Network</button></form></body></html>");
  return html;
}

void start_portal() {
  WiFi.mode(WIFI_AP_STA);
  WiFi.setAutoReconnect(false);
  WiFi.softAP(kApName);
  WiFi.scanNetworks(true);
  g_dns.start(53, "*", WiFi.softAPIP());

  if (!g_http) {
    g_http = new AsyncWebServer(80);
    g_http->on("/", HTTP_GET, [](AsyncWebServerRequest* r) { r->send(200, "text/html", portal_page()); });
    g_http->on("/save", HTTP_POST, [](AsyncWebServerRequest* r) {
      String ssid = r->hasParam("other", true) ? r->getParam("other", true)->value() : String();
      if (ssid.isEmpty() && r->hasParam("ssid", true)) ssid = r->getParam("ssid", true)->value();
      const String pass = r->hasParam("pass", true) ? r->getParam("pass", true)->value() : String();
      if (ssid.isEmpty() || ssid.length() > 32 || pass.length() > 64) {
        r->send(400, "text/plain", "Choose a network and enter a password of up to 64 characters.");
        return;
      }
      portENTER_CRITICAL(&g_mux);
      strlcpy(g_new_ssid, ssid.c_str(), sizeof(g_new_ssid));
      strlcpy(g_new_pass, pass.c_str(), sizeof(g_new_pass));
      g_creds_pending = true;
      portEXIT_CRITICAL(&g_mux);
      r->send(200, "text/html",
              F("<!DOCTYPE html><meta name=viewport content='width=device-width'>"
                "<body style='font-family:system-ui;background:#000;color:#fff;padding:24px'>"
                "<h1>Joining…</h1><p style='color:#a1a1a6'>Watch the Desk Buddy screen. "
                "If it can't join, come back to this page and try again.</p>"));
    });
    // Anything else (OS captive-portal probes included) lands on the form.
    g_http->onNotFound([](AsyncWebServerRequest* r) { r->redirect("http://192.168.4.1/"); });
  }
  g_http->begin();
  show_screen("On your phone, join the Wi-Fi network \"DeskBuddy-Setup\". A setup page opens; "
              "pick your network there.");
  set_phase(Phase::Portal);
}

void stop_portal() {
  g_dns.stop();
  if (g_http) g_http->end();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
}

void start_mdns() {
  if (g_mdns) return;
  if (MDNS.begin(kHostname)) {
    MDNS.addService("deskbuddy", "tcp", kCompanionPort);
    MDNS.addServiceTxt("deskbuddy", "tcp", "v", "1");
    g_mdns = true;
  }
}

void publish(bool force) {
  WifiState s{};
  s.connected = WiFi.status() == WL_CONNECTED;
  s.portal = g_phase == Phase::Portal || g_phase == Phase::PortalJoining;
  s.rssi = s.connected ? static_cast<int8_t>(WiFi.RSSI()) : 0;
  s.ip = s.connected ? static_cast<uint32_t>(WiFi.localIP()) : 0;
  const bool changed = s.connected != g_state.connected || s.portal != g_state.portal || s.ip != g_state.ip;
  g_state = s;
  if (force || changed || millis() - g_last_publish > 5000) {
    g_last_publish = millis();
    bus_publish(Topic::Wifi, &g_state);
  }
}
}  // namespace

void wifi_setup_begin() {
  WiFi.persistent(true);
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(kHostname);
  WiFi.setSleep(false);  // keeps WebSocket latency low
  const bool stored = has_stored_creds();
  log_i("wifi stored credentials: %s", stored ? "yes" : "no");
  if (stored) {
    WiFi.begin();
    set_phase(Phase::Joining);
  } else {
    start_portal();
  }
  publish(true);
}

void wifi_setup_loop() {
  const uint32_t now = millis();
  const bool up = WiFi.status() == WL_CONNECTED;

  switch (g_phase) {
    case Phase::Joining:
      if (up) set_phase(Phase::Connected);
      else if (now - g_phase_ms > kJoinTimeoutMs) start_portal();
      break;

    case Phase::Portal:
      g_dns.processNextRequest();
      if (up) {  // a background retry of the stored network worked
        stop_portal();
        hide_screen();
        set_phase(Phase::Connected);
      } else if (g_creds_pending) {
        portENTER_CRITICAL(&g_mux);
        char ssid[33], pass[65];
        strlcpy(ssid, g_new_ssid, sizeof(ssid));
        strlcpy(pass, g_new_pass, sizeof(pass));
        memset(g_new_pass, 0, sizeof(g_new_pass));
        g_creds_pending = false;
        portEXIT_CRITICAL(&g_mux);
        strlcpy(g_join_ssid, ssid, sizeof(g_join_ssid));
        String body = String("Joining \"") + ssid + "\"…";
        show_screen(body.c_str());
        WiFi.begin(ssid, pass);
        memset(pass, 0, sizeof(pass));
        set_phase(Phase::PortalJoining);
      } else if (now - g_phase_ms > kRetryStoredMs && WiFi.softAPgetStationNum() == 0 && has_stored_creds()) {
        WiFi.begin();  // router may have been down at boot
        g_phase_ms = now;
      }
      break;

    case Phase::PortalJoining:
      g_dns.processNextRequest();
      if (up) {
        stop_portal();
        hide_screen();
        set_phase(Phase::Connected);
      } else if (now - g_phase_ms > 20000) {
        WiFi.disconnect(false, false);
        String body = String("Couldn't join \"") + g_join_ssid +
                      "\". Check the password, then try again from the setup page on your phone.";
        show_screen(body.c_str());
        set_phase(Phase::Portal);
      }
      break;

    case Phase::Connected:
      start_mdns();
      break;
  }
  publish(false);
}

const WifiState& wifi_state() { return g_state; }

void wifi_forget() {
  WiFi.disconnect(true, true);
  esp_wifi_restore();
}
