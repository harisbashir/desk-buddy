// Actions: system volume and mute, then six PC actions (mic, output, snip,
// lock, sleep) plus Wake-on-LAN for when the PC is off.
#include <Arduino.h>
#include <lvgl.h>

#include <cstdio>

#include "bus.h"
#include "page_registry.h"
#include "pages/pages.h"
#include "pages/pc_presence.h"
#include "protocol.h"
#include "services/companion_link.h"
#include "services/pc_ctl.h"
#include "services/settings.h"
#include "ui/theme.h"
#include "ui/widgets/banner.h"
#include "ui/widgets/confirm_sheet.h"

namespace {

constexpr int kW = theme::kContentWidth;  // 280
constexpr int kM = 8;
constexpr int kInner = kW - 2 * kM;  // 264
constexpr int kVolY = 8, kVolH = 44;
constexpr int kTile = 82, kGap = 9;
constexpr int kRow1 = 60, kRow2 = kRow1 + kTile + 8;  // 150
constexpr uint32_t kVolumeDebounceMs = 150;
constexpr uint32_t kVolumeHoldMs = 2000;  // ignore echoed volume this long after a local change

enum Tile { kMic, kOutput, kSnip, kLock, kSleep, kWake, kTiles };

struct TileUi {
  lv_obj_t* btn;
  lv_obj_t* icon;
  lv_obj_t* name;
  lv_obj_t* status;
};

lv_obj_t* g_root = nullptr;
lv_obj_t* g_vol_card = nullptr;
lv_obj_t* g_mute_btn = nullptr;
lv_obj_t* g_mute_icon = nullptr;
lv_obj_t* g_volume = nullptr;
lv_obj_t* g_vol_pct = nullptr;
TileUi g_tiles[kTiles];

uint8_t g_media_volume = 0;
bool g_have_volume = false;
int32_t g_vol_pending = -1;
uint32_t g_vol_changed_ms = 0;
bool g_vol_stale = false;  // a volume update arrived during the hold and is not shown yet
bool g_pc_live = false;    // PC controls usable: connected, and the PC app sends its control state

lv_obj_t* label(lv_obj_t* parent, const lv_font_t* font, lv_color_t color, const char* text = "") {
  lv_obj_t* l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, color, 0);
  lv_label_set_text(l, text);
  return l;
}

lv_obj_t* button(lv_obj_t* parent, int w, int h) {
  lv_obj_t* b = lv_obj_create(parent);
  lv_obj_remove_style_all(b);
  lv_obj_add_style(b, theme::button_style(), 0);
  lv_obj_add_style(b, theme::button_pressed_style(), LV_STATE_PRESSED);
  lv_obj_set_style_bg_color(b, theme::card(), 0);
  lv_obj_set_style_min_width(b, 0, 0);
  lv_obj_set_size(b, w, h);
  lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
  return b;
}

// Disabled controls are drawn in faded colours rather than with style opacity:
// an opacity layer per 82 px tile can run LVGL out of draw memory.
lv_color_t fade(lv_color_t c, bool enabled) { return enabled ? c : lv_color_mix(c, theme::card(), LV_OPA_40); }

// ---- volume --------------------------------------------------------------------

void set_vol_pct(int v) { lv_label_set_text_fmt(g_vol_pct, "%d%%", v); }

void render_volume() {
  if (!g_root) return;
  const PcCtlMsg& st = pc_ctl_state();
  const bool muted = st.muted;
  const bool on = g_pc_live;
  lv_label_set_text(g_mute_icon, muted ? ICON_MUTE : ICON_VOLUME);
  lv_obj_set_style_text_color(g_mute_icon, fade(muted ? theme::destructive() : theme::label(), on), 0);
  lv_obj_set_style_bg_color(g_volume, fade(theme::label(), on), LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(g_volume, fade(theme::label(), on), LV_PART_KNOB);
  lv_obj_set_style_text_color(g_vol_pct, fade(theme::secondary(), on), 0);
  const bool holding = lv_obj_has_state(g_volume, LV_STATE_PRESSED) || g_vol_pending >= 0 ||
                       millis() - g_vol_changed_ms < kVolumeHoldMs;
  g_vol_stale = holding;
  if (!holding) {
    if (g_have_volume) {
      lv_slider_set_value(g_volume, g_media_volume, LV_ANIM_OFF);
      set_vol_pct(g_media_volume);
    } else {
      lv_label_set_text(g_vol_pct, "\xE2\x80\x94");
    }
  }
}

void on_volume(lv_event_t*) {
  g_vol_pending = lv_slider_get_value(g_volume);
  g_vol_changed_ms = millis();
  set_vol_pct(g_vol_pending);
}

bool require_pc() {
  if (g_pc_live) return true;
  banner_show(pc_presence_connected() ? "Update Desk Buddy on your PC" : "PC not connected", theme::control(), 2500);
  return false;
}

void send(const char* cmd) {
  if (!companion_send_cmd(cmd, -1)) banner_show("PC not connected", theme::control(), 2000);
}

void on_mute(lv_event_t*) {
  if (require_pc()) send(pc_action_cmd(PcAction::Mute));
}

// ---- tiles ---------------------------------------------------------------------

void set_tile(Tile t, const char* icon, lv_color_t icon_color, const char* status, bool enabled) {
  TileUi& u = g_tiles[t];
  lv_label_set_text(u.icon, icon);
  lv_obj_set_style_text_color(u.icon, fade(icon_color, enabled), 0);
  lv_obj_set_style_text_color(u.name, fade(theme::label(), enabled), 0);
  lv_label_set_text(u.status, status);
  lv_obj_set_style_text_color(u.status, fade(theme::secondary(), enabled), 0);
}

void render_tiles() {
  if (!g_root) return;
  const PcCtlMsg& st = pc_ctl_state();
  const bool known = pc_ctl_known();
  const bool on = g_pc_live;

  if (known && st.has_mic) {
    set_tile(kMic, st.mic_muted ? ICON_MIC_OFF : ICON_MIC, st.mic_muted ? theme::destructive() : theme::label(),
             st.mic_muted ? "Muted" : "On", on);
  } else {
    set_tile(kMic, ICON_MIC, theme::label(), known ? "No mic" : "", on);
  }
  set_tile(kOutput, ICON_SPEAKER, theme::label(), known ? st.out : "", on);
  set_tile(kSnip, ICON_SCISSORS, theme::label(), "", on);
  set_tile(kLock, ICON_LOCK, theme::label(), "", on);
  set_tile(kSleep, ICON_MOON, theme::label(), "", on);

  const char* wake_status = "";
  bool wake_ok = false;
  if (pc_presence_connected()) wake_status = "PC is on";
  else if (!settings().has_wol_mac) wake_status = "Not set up";
  else if (!pc_ctl_can_wake()) wake_status = "Needs Wi-Fi";
  else wake_ok = true;
  set_tile(kWake, ICON_POWER, wake_ok ? theme::ok() : theme::label(), wake_status, wake_ok);
}

void on_sleep_confirm(void*) { send(pc_action_cmd(PcAction::Sleep)); }

void on_tile(lv_event_t* e) {
  const Tile t = static_cast<Tile>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
  if (t == kWake) {
    if (pc_presence_connected()) return;
    if (!pc_ctl_can_wake()) {
      banner_show(settings().has_wol_mac ? "Wake PC needs Wi-Fi" : "Connect the PC once first", theme::control(), 2500);
      return;
    }
    if (pc_ctl_wake()) banner_show("Wake signal sent", theme::ok(), 2500);
    else banner_show("Couldn't send wake signal", theme::destructive(), 2500);
    return;
  }
  if (!require_pc()) return;
  switch (t) {
    case kMic: send(pc_action_cmd(PcAction::Mic)); break;
    case kOutput: send(pc_action_cmd(PcAction::Output)); break;
    case kSnip: send(pc_action_cmd(PcAction::Screenshot)); break;
    case kLock: send(pc_action_cmd(PcAction::Lock)); break;
    case kSleep:
      confirm_sheet_show("Put PC to sleep?", "Wake it from this page.", "Sleep", false, on_sleep_confirm, nullptr);
      break;
    default: break;
  }
}

void make_tile(Tile t, int col, int y, const char* name) {
  TileUi& u = g_tiles[t];
  u.btn = button(g_root, kTile, kTile);
  lv_obj_set_pos(u.btn, kM + col * (kTile + kGap), y);
  lv_obj_add_event_cb(u.btn, on_tile, LV_EVENT_CLICKED, reinterpret_cast<void*>(static_cast<intptr_t>(t)));
  u.icon = label(u.btn, &db_icons_28, theme::label());
  lv_obj_align(u.icon, LV_ALIGN_TOP_MID, 0, 12);
  u.name = label(u.btn, &db_font_body, theme::label(), name);
  lv_obj_align(u.name, LV_ALIGN_TOP_MID, 0, 44);
  u.status = label(u.btn, &db_font_caption, theme::secondary());
  lv_obj_set_width(u.status, kTile - 8);
  lv_label_set_long_mode(u.status, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(u.status, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(u.status, LV_ALIGN_TOP_MID, 0, 63);
}

// ---- wiring --------------------------------------------------------------------

bool pc_controls_live() { return pc_presence_connected() && pc_ctl_known(); }

void refresh_presence() {
  const bool live = pc_controls_live();
  if (live == g_pc_live) return;
  g_pc_live = live;
  render_volume();
  render_tiles();
}

void tick(lv_timer_t*) {
  if (!g_root) return;
  const uint32_t now = millis();
  if (g_vol_pending >= 0 && now - g_vol_changed_ms >= kVolumeDebounceMs) {
    companion_send_cmd("media.volume", g_vol_pending);
    g_vol_pending = -1;
    g_vol_changed_ms = now;
  }
  static uint32_t last_slow = 0;
  if (now - last_slow >= 500) {
    last_slow = now;
    refresh_presence();
    render_tiles();  // Wi-Fi state has no topic subscription here; cheap to redo
    if (g_vol_stale) render_volume();  // show a PC volume change that came in during the hold
  }
}

void on_media(Topic, const void* p, void*) {
  g_media_volume = static_cast<const Media*>(p)->volume;
  g_have_volume = true;
  render_volume();
}
void on_pcctl(Topic, const void*, void*) {
  if (!g_root) return;
  g_pc_live = pc_controls_live();
  render_volume();
  render_tiles();
}
void on_presence(Topic, const void*, void*) {
  if (g_root) refresh_presence();
}

void create(void* parent) {
  g_root = static_cast<lv_obj_t*>(parent);

  g_vol_card = lv_obj_create(g_root);
  lv_obj_remove_style_all(g_vol_card);
  lv_obj_remove_flag(g_vol_card, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(g_vol_card, kInner, kVolH);
  lv_obj_set_pos(g_vol_card, kM, kVolY);
  lv_obj_set_style_bg_color(g_vol_card, theme::card(), 0);
  lv_obj_set_style_bg_opa(g_vol_card, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(g_vol_card, 10, 0);

  g_mute_btn = button(g_vol_card, kVolH, kVolH);
  lv_obj_set_pos(g_mute_btn, 0, 0);
  lv_obj_add_event_cb(g_mute_btn, on_mute, LV_EVENT_CLICKED, nullptr);
  lv_obj_set_style_bg_opa(g_mute_btn, LV_OPA_TRANSP, 0);  // the card is the background
  lv_obj_set_style_bg_color(g_mute_btn, theme::control(), LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(g_mute_btn, LV_OPA_COVER, LV_STATE_PRESSED);
  g_mute_icon = label(g_mute_btn, &db_icons_20, theme::label(), ICON_VOLUME);
  lv_obj_center(g_mute_icon);

  constexpr int kPctW = 40;
  g_volume = lv_slider_create(g_vol_card);
  // Leave room for the 20 px knob at 100% before the "100%" label.
  lv_obj_set_size(g_volume, kInner - (kVolH + 8) - 10 - kPctW - 16, 6);
  lv_obj_set_pos(g_volume, kVolH + 8, (kVolH - 6) / 2);
  lv_slider_set_range(g_volume, 0, 100);
  lv_obj_set_ext_click_area(g_volume, 16);
  lv_obj_remove_flag(g_volume, LV_OBJ_FLAG_GESTURE_BUBBLE);  // dragging must not swipe pages
  lv_obj_set_style_bg_color(g_volume, theme::control(), LV_PART_MAIN);
  lv_obj_set_style_bg_color(g_volume, theme::label(), LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(g_volume, theme::label(), LV_PART_KNOB);
  lv_obj_set_style_pad_all(g_volume, 7, LV_PART_KNOB);
  lv_obj_set_style_shadow_width(g_volume, 0, LV_PART_KNOB);
  lv_obj_add_event_cb(g_volume, on_volume, LV_EVENT_VALUE_CHANGED, nullptr);

  g_vol_pct = label(g_vol_card, &db_font_caption, theme::secondary());
  lv_obj_set_width(g_vol_pct, kPctW);
  lv_obj_set_style_text_align(g_vol_pct, LV_TEXT_ALIGN_RIGHT, 0);
  lv_obj_align(g_vol_pct, LV_ALIGN_RIGHT_MID, -10, 0);

  make_tile(kMic, 0, kRow1, "Mic");
  make_tile(kOutput, 1, kRow1, "Output");
  make_tile(kSnip, 2, kRow1, "Snip");
  make_tile(kLock, 0, kRow2, "Lock");
  make_tile(kSleep, 1, kRow2, "Sleep");
  make_tile(kWake, 2, kRow2, "Wake PC");

  g_pc_live = pc_controls_live();
  render_volume();
  render_tiles();
  lv_timer_create(tick, 50, nullptr);
}

}  // namespace

void page_actions_register() {
  pc_presence_init();
  bus_subscribe(Topic::Media, on_media, nullptr);
  bus_subscribe(Topic::PcCtl, on_pcctl, nullptr);
  bus_subscribe(Topic::Link, on_presence, nullptr);
  registry_add(PageInfo{"actions", "Actions", 0xE1B4 /* zap */, 40, create, nullptr, nullptr});
}
