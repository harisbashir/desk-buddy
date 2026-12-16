#include "pages/sovol/sovol_view.h"

#include <cstdio>
#include <cstring>

#include "bus.h"
#include "ui/shell.h"
#include "ui/theme.h"
#include "ui/widgets/banner.h"
#include "ui/widgets/state_view.h"

namespace {

// Move / Macros / Files land with the safety-checked motion tabs.
void placeholder_create(lv_obj_t* body) {
  lv_obj_t* l = sv_label(body, &db_font_body, theme::secondary(), "Coming soon.");
  lv_obj_set_width(l, LV_PCT(100));
}
void noop_update(const SovolState&) {}
void noop_destroy() {}
const SovolTab kTabMove{"Move", placeholder_create, noop_update, noop_destroy};
const SovolTab kTabMacros{"Macros", placeholder_create, noop_update, noop_destroy};
const SovolTab kTabFiles{"Files", placeholder_create, noop_update, noop_destroy};

const SovolTab* const kTabs[] = {&kTabStatus, &kTabTemps, &kTabMove, &kTabMacros, &kTabFiles};
constexpr int kTabCount = sizeof kTabs / sizeof kTabs[0];
constexpr int kHeaderH = 40, kSegH = 40, kBodyY = kHeaderH + kSegH + 8;

lv_obj_t* g_view = nullptr;
lv_obj_t* g_phase = nullptr;
lv_obj_t* g_segs[kTabCount] = {};
lv_obj_t* g_body = nullptr;
lv_obj_t* g_state = nullptr;
int g_tab = -1;
uint32_t g_banner_seen = 0;
char g_state_text[96] = "";
int g_state_kind = -1;

void select_tab(int index);

void on_back(lv_event_t*) { shell_pop(); }

void on_seg(lv_event_t* e) { select_tab(static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)))); }

void on_view_deleted(lv_event_t*) {
  if (g_tab >= 0) kTabs[g_tab]->destroy();
  g_view = g_phase = g_body = g_state = nullptr;
  memset(g_segs, 0, sizeof g_segs);
  g_tab = -1;
  g_state_kind = -1;
  banner_hide();
}

const char* phase_text(const SovolState& s) {
  if (!s.configured) return "Not set up";
  switch (s.printer.phase) {
    case PrintPhase::Offline: return "Offline";
    case PrintPhase::Startup: return "Starting";
    case PrintPhase::Error: return "Error";
    case PrintPhase::Standby: return "Ready";
    case PrintPhase::Printing: return "Printing";
    case PrintPhase::Paused: return "Paused";
    case PrintPhase::Complete: return "Finished";
    case PrintPhase::Cancelled: return "Cancelled";
  }
  return "";
}

void update_state_view(const SovolState& s) {
  ViewState kind = ViewState::Live;
  char text[96] = "";
  const PrinterState& p = s.printer;
  if (!s.configured) {
    kind = ViewState::Unavailable;
    snprintf(text, sizeof text, "Add the Sovol's address in Desk Buddy on your PC.");
  } else if (p.phase == PrintPhase::Offline) {
    kind = ViewState::Unavailable;
    snprintf(text, sizeof text, "The Sovol is off or out of reach.\nCheck that it's powered on.");
  } else if (p.phase == PrintPhase::Startup) {
    kind = ViewState::Connecting;
    snprintf(text, sizeof text, "Klipper is starting…");
  } else if (p.phase == PrintPhase::Error) {
    kind = ViewState::Unavailable;
    snprintf(text, sizeof text, "%s", p.message[0] ? p.message : "Klipper reported an error.");
  }
  if (static_cast<int>(kind) == g_state_kind && strcmp(text, g_state_text) == 0) return;
  g_state_kind = static_cast<int>(kind);
  strlcpy(g_state_text, text, sizeof g_state_text);
  state_view_set(g_state, kind, text);
}

void render(const SovolState& s) {
  if (!g_view) return;
  sv_text(g_phase, phase_text(s));
  update_state_view(s);
  if (g_tab >= 0) kTabs[g_tab]->update(s);
}

void on_sovol(Topic, const void* payload, void*) {
  const auto& s = *static_cast<const SovolState*>(payload);
  if (s.banner_seq != g_banner_seen) {
    g_banner_seen = s.banner_seq;
    if (g_view && s.banner[0]) banner_show(s.banner, theme::destructive(), 8000);
  }
  render(s);
}

void style_seg(int i, bool selected) {
  lv_obj_set_style_bg_opa(g_segs[i], selected ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
  lv_obj_set_style_text_color(lv_obj_get_child(g_segs[i], 0), selected ? theme::label() : theme::secondary(), 0);
}

void select_tab(int index) {
  if (index == g_tab || index < 0 || index >= kTabCount) return;
  if (g_tab >= 0) {
    kTabs[g_tab]->destroy();
    style_seg(g_tab, false);
  }
  lv_obj_clean(g_body);
  lv_obj_scroll_to_y(g_body, 0, LV_ANIM_OFF);
  g_tab = index;
  style_seg(index, true);
  kTabs[index]->create(g_body);
  kTabs[index]->update(moonraker_state());
}

}  // namespace

lv_obj_t* sv_label(lv_obj_t* parent, const lv_font_t* font, lv_color_t color, const char* text) {
  lv_obj_t* l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, color, 0);
  lv_label_set_text(l, text ? text : "");
  return l;
}

void sv_text(lv_obj_t* label, const char* text) {
  if (!label) return;
  if (strcmp(lv_label_get_text(label), text) != 0) lv_label_set_text(label, text);
}

lv_obj_t* sv_button(lv_obj_t* parent, const char* icon, const char* text, lv_color_t bg, lv_event_cb_t cb,
                    void* user) {
  lv_obj_t* b = lv_obj_create(parent);
  lv_obj_remove_style_all(b);
  lv_obj_add_style(b, theme::button_style(), 0);
  lv_obj_set_style_bg_color(b, bg, 0);
  lv_obj_add_style(b, theme::button_pressed_style(), LV_STATE_PRESSED);
  lv_obj_set_style_opa(b, LV_OPA_40, LV_STATE_DISABLED);
  lv_obj_set_height(b, theme::kTouchMin);
  lv_obj_set_style_pad_hor(b, 10, 0);
  lv_obj_set_style_pad_column(b, 6, 0);
  lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(b, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user);
  if (icon) {
    lv_obj_t* i = lv_label_create(b);
    lv_obj_set_style_text_font(i, &db_icons_20, 0);
    lv_label_set_text(i, icon);
  }
  if (text) {
    // Semibold on coloured fills keeps white text ≥ 3:1 (accent 4.7:1, red 5.0:1 at any size).
    lv_obj_t* l = lv_label_create(b);
    lv_obj_set_style_text_font(l, &db_font_headline, 0);
    lv_label_set_text(l, text);
  }
  return b;
}

void sv_button_text(lv_obj_t* button, const char* text) {
  const uint32_t n = lv_obj_get_child_count(button);
  if (n > 0) sv_text(lv_obj_get_child(button, n - 1), text);
}

void sv_enable(lv_obj_t* obj, bool on) {
  if (!obj) return;
  if (on) lv_obj_remove_state(obj, LV_STATE_DISABLED);
  else lv_obj_add_state(obj, LV_STATE_DISABLED);
}

lv_obj_t* sv_row(lv_obj_t* parent) {
  lv_obj_t* r = lv_obj_create(parent);
  lv_obj_remove_style_all(r);
  lv_obj_set_size(r, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(r, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(r, theme::kGap, 0);
  lv_obj_remove_flag(r, LV_OBJ_FLAG_SCROLLABLE);
  return r;
}

bool sv_allowed(Verdict v) {
  if (v.ok) return true;
  banner_show(v.reason, theme::control(), 3000);
  return false;
}

void sv_gcode(const char* script) {
  if (!sv_allowed(canCommand(moonraker_state().printer))) return;
  if (!moonraker_gcode(script)) banner_show("Printer isn't connected", theme::destructive(), 4000);
}

void sovol_view_init() { bus_subscribe(Topic::Sovol, on_sovol, nullptr); }

void sovol_view_open() {
  if (g_view) return;
  g_banner_seen = moonraker_state().banner_seq;  // only banners from now on
  g_view = lv_obj_create(shell_content());
  lv_obj_remove_style_all(g_view);
  lv_obj_remove_flag(g_view, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(g_view, theme::bg(), 0);
  lv_obj_set_style_bg_opa(g_view, LV_OPA_COVER, 0);
  lv_obj_add_event_cb(g_view, on_view_deleted, LV_EVENT_DELETE, nullptr);
  shell_push(g_view);

  // Header: back to Printers, phase on the right.
  lv_obj_t* back = lv_obj_create(g_view);
  lv_obj_remove_style_all(back);
  lv_obj_set_size(back, 120, kHeaderH);
  lv_obj_set_pos(back, 0, 0);
  lv_obj_add_flag(back, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(back, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(back, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(back, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_left(back, 4, 0);
  lv_obj_set_style_text_color(back, theme::accent(), 0);
  lv_obj_set_style_opa(back, LV_OPA_60, LV_STATE_PRESSED);
  lv_obj_add_event_cb(back, on_back, LV_EVENT_CLICKED, nullptr);
  lv_obj_t* chev = lv_label_create(back);
  lv_obj_set_style_text_font(chev, &db_icons_20, 0);
  lv_label_set_text(chev, ICON_BACK);
  lv_obj_t* bl = lv_label_create(back);
  lv_obj_set_style_text_font(bl, &db_font_body, 0);
  lv_label_set_text(bl, "Printers");

  g_phase = sv_label(g_view, &db_font_headline, theme::label());
  lv_obj_align(g_phase, LV_ALIGN_TOP_RIGHT, -12, 10);

  // Segmented control.
  lv_obj_t* seg = lv_obj_create(g_view);
  lv_obj_remove_style_all(seg);
  lv_obj_set_size(seg, theme::kContentWidth - 2 * theme::kGap, kSegH);
  lv_obj_set_pos(seg, theme::kGap, kHeaderH);
  lv_obj_set_style_bg_color(seg, theme::card(), 0);
  lv_obj_set_style_bg_opa(seg, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(seg, 10, 0);
  lv_obj_set_style_pad_all(seg, 2, 0);
  lv_obj_set_flex_flow(seg, LV_FLEX_FLOW_ROW);
  lv_obj_remove_flag(seg, LV_OBJ_FLAG_SCROLLABLE);
  for (int i = 0; i < kTabCount; ++i) {
    lv_obj_t* s = lv_obj_create(seg);
    lv_obj_remove_style_all(s);
    lv_obj_set_height(s, LV_PCT(100));
    lv_obj_set_flex_grow(s, 1);
    lv_obj_set_style_radius(s, 8, 0);
    lv_obj_set_style_bg_color(s, theme::control(), 0);
    lv_obj_add_flag(s, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(s, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(s, on_seg, LV_EVENT_CLICKED, reinterpret_cast<void*>(static_cast<intptr_t>(i)));
    lv_obj_t* l = sv_label(s, &db_font_caption, theme::secondary(), kTabs[i]->title);
    lv_obj_center(l);
    g_segs[i] = s;
    style_seg(i, false);
  }

  // Body.
  g_body = lv_obj_create(g_view);
  lv_obj_remove_style_all(g_body);
  lv_obj_set_size(g_body, theme::kContentWidth, 240 - kBodyY);
  lv_obj_set_pos(g_body, 0, kBodyY);
  lv_obj_set_style_pad_hor(g_body, 12, 0);
  lv_obj_set_style_pad_bottom(g_body, 12, 0);
  lv_obj_set_style_pad_row(g_body, 10, 0);
  lv_obj_set_flex_flow(g_body, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_scroll_dir(g_body, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(g_body, LV_SCROLLBAR_MODE_ACTIVE);

  // Covers header-less area below the segmented control when the printer can't take commands.
  lv_obj_t* cover = lv_obj_create(g_view);
  lv_obj_remove_style_all(cover);
  lv_obj_set_size(cover, theme::kContentWidth, 240 - kBodyY);
  lv_obj_set_pos(cover, 0, kBodyY);
  lv_obj_remove_flag(cover, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(cover, LV_OBJ_FLAG_CLICKABLE);
  g_state = state_view_create(cover);
  g_state_kind = -1;

  select_tab(0);
  render(moonraker_state());
}
