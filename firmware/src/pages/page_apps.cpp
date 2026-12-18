// Apps page: up to six app launchers (3×2 grid) set up in Desk Buddy on the PC.
#include <Arduino.h>
#include <lvgl.h>

#include <cstdio>
#include <cstring>

#include "bus.h"
#include "page_registry.h"
#include "pages/pages.h"
#include "pages/pc_presence.h"
#include "protocol.h"
#include "services/companion_link.h"
#include "ui/rgb565.h"
#include "ui/theme.h"
#include "ui/widgets/state_view.h"

namespace {

constexpr int kIconSrc = 48, kIcon = 28;
constexpr int kM = 8, kGap = 8;
constexpr int kTileW = (theme::kContentWidth - 2 * kM - 2 * kGap) / 3;  // 82
constexpr int kTileH = (240 - 2 * kM - kGap) / 2;                       // 108

struct Tile {
  lv_obj_t* btn;
  lv_obj_t* glyph;  // fallback icon until the bitmap arrives
  lv_obj_t* image;
  lv_obj_t* name;
};

AppList g_apps{};
Rgb565Image g_icons[6];
bool g_have_apps = false;

lv_obj_t* g_root = nullptr;
lv_obj_t* g_no_apps = nullptr;
Tile g_tiles[6];
lv_obj_t* g_state = nullptr;
PcStatus g_shown = PcStatus::Connecting;
char g_state_text[80] = "";

lv_obj_t* label(lv_obj_t* parent, const lv_font_t* font, lv_color_t color) {
  lv_obj_t* l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, color, 0);
  lv_label_set_text(l, "");
  return l;
}

void on_tile(lv_event_t* e) {
  const int i = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
  if (i >= g_apps.count) return;
  if (companion_send_cmd("app.launch", g_apps.slots[i].slot)) {
    // In-place feedback: a short accent outline says the launch was sent.
    lv_obj_t* btn = g_tiles[i].btn;
    lv_obj_set_style_outline_width(btn, 2, 0);
    lv_obj_set_style_outline_color(btn, theme::accent(), 0);
    lv_obj_set_style_outline_pad(btn, 0, 0);
    lv_timer_t* t = lv_timer_create([](lv_timer_t* t) {
      lv_obj_set_style_outline_width(static_cast<lv_obj_t*>(lv_timer_get_user_data(t)), 0, 0);
    }, 600, btn);
    lv_timer_set_repeat_count(t, 1);
  }
}

Tile make_tile(int i) {
  Tile t;
  const int col = i % 3, row = i / 3;
  t.btn = lv_obj_create(g_root);
  lv_obj_remove_style_all(t.btn);
  lv_obj_add_style(t.btn, theme::button_style(), 0);
  lv_obj_add_style(t.btn, theme::button_pressed_style(), LV_STATE_PRESSED);
  lv_obj_set_style_bg_color(t.btn, theme::card(), 0);
  lv_obj_set_size(t.btn, kTileW, kTileH);
  lv_obj_set_pos(t.btn, kM + col * (kTileW + kGap), kM + row * (kTileH + kGap));
  lv_obj_add_flag(t.btn, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(t.btn, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(t.btn, on_tile, LV_EVENT_CLICKED, reinterpret_cast<void*>(static_cast<intptr_t>(i)));

  t.glyph = label(t.btn, &db_icons_28, theme::secondary());
  lv_label_set_text(t.glyph, ICON_APP);
  lv_obj_align(t.glyph, LV_ALIGN_TOP_MID, 0, 26);
  t.image = lv_image_create(t.btn);
  lv_obj_align(t.image, LV_ALIGN_TOP_MID, 0, 26);
  lv_obj_add_flag(t.image, LV_OBJ_FLAG_HIDDEN);
  t.name = label(t.btn, &db_font_caption, theme::label());
  lv_obj_set_width(t.name, kTileW - 8);
  lv_label_set_long_mode(t.name, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(t.name, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(t.name, LV_ALIGN_TOP_MID, 0, 66);
  return t;
}

void render_tile_image(int i) {
  Tile& t = g_tiles[i];
  if (g_icons[i].loaded) {
    lv_image_set_src(t.image, &g_icons[i].dsc);
    lv_obj_remove_flag(t.image, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(t.glyph, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(t.image, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(t.glyph, LV_OBJ_FLAG_HIDDEN);
  }
}

void render_apps() {
  if (!g_root) return;
  for (int i = 0; i < 6; ++i) {
    if (i < g_apps.count) {
      lv_obj_remove_flag(g_tiles[i].btn, LV_OBJ_FLAG_HIDDEN);
      lv_label_set_text(g_tiles[i].name, g_apps.slots[i].name);
      render_tile_image(i);
    } else {
      lv_obj_add_flag(g_tiles[i].btn, LV_OBJ_FLAG_HIDDEN);
    }
  }
  if (g_apps.count == 0) lv_obj_remove_flag(g_no_apps, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(g_no_apps, LV_OBJ_FLAG_HIDDEN);
}

void load_icon(int i) {
  char path[32];
  snprintf(path, sizeof path, "/icons/%lu.bin", static_cast<unsigned long>(g_apps.slots[i].icon_id));
  g_icons[i].loaded = false;
  if (g_apps.slots[i].icon_id != 0) rgb565_load(g_icons[i], path, kIconSrc, kIconSrc);
}

void render_state() {
  if (!g_root) return;
  const uint32_t now = millis();
  const PcStatus s = pc_presence_status(now);
  char text[80];
  if (s == PcStatus::Waiting) pc_presence_waiting_text(now, text, sizeof text);
  else if (s == PcStatus::Connecting) snprintf(text, sizeof text, "Connecting to your PC\xE2\x80\xA6");
  else text[0] = '\0';
  if (s == g_shown && strcmp(text, g_state_text) == 0) return;
  g_shown = s;
  snprintf(g_state_text, sizeof g_state_text, "%s", text);
  // Launching needs the PC: grey the tiles behind the message, or hide them if none arrived yet.
  const bool opaque = s == PcStatus::Connecting || (s == PcStatus::Waiting && !g_have_apps);
  state_view_set(g_state, s == PcStatus::Live ? ViewState::Live : (opaque ? ViewState::Connecting : ViewState::Unavailable),
                 text);
}

void on_apps(Topic, const void* p, void*) {
  g_apps = *static_cast<const AppList*>(p);
  g_have_apps = true;
  for (int i = 0; i < g_apps.count; ++i) load_icon(i);
  render_apps();
  render_state();
}

void on_icon(Topic, const void* p, void*) {
  const uint32_t id = static_cast<const ImageReady*>(p)->id;
  for (int i = 0; i < g_apps.count; ++i) {
    if (g_apps.slots[i].icon_id != id) continue;
    load_icon(i);
    if (g_root) render_tile_image(i);
  }
}

void on_link(Topic, const void*, void*) { render_state(); }

void tick(lv_timer_t*) { render_state(); }

void create(void* parent) {
  g_root = static_cast<lv_obj_t*>(parent);
  for (int i = 0; i < 6; ++i) g_tiles[i] = make_tile(i);
  g_no_apps = label(g_root, &db_font_body, theme::secondary());
  lv_obj_set_width(g_no_apps, theme::kContentWidth - 4 * kM);
  lv_label_set_long_mode(g_no_apps, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_align(g_no_apps, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_text(g_no_apps, "Add apps in Desk Buddy on your PC, under Settings \xE2\x80\xBA Apps.");
  lv_obj_center(g_no_apps);
  g_state = state_view_create(g_root);
  g_shown = PcStatus::Connecting;
  g_state_text[0] = 1;  // force the first render
  render_apps();
  render_state();
  lv_timer_create(tick, 500, nullptr);
}

}  // namespace

void page_apps_register() {
  // Allocated once at boot (static .bss is full); never freed, so no fragmentation.
  auto* px = static_cast<uint8_t*>(malloc(6 * kIcon * kIcon * 2));
  for (int i = 0; i < 6; ++i) rgb565_init(g_icons[i], px ? px + i * kIcon * kIcon * 2 : nullptr, kIcon, kIcon);
  bus_subscribe(Topic::Apps, on_apps, nullptr);
  bus_subscribe(Topic::AppIcon, on_icon, nullptr);
  bus_subscribe(Topic::Link, on_link, nullptr);
  registry_add(PageInfo{"apps", "Apps", 0xE0FF /* layout-grid */, 15, create, nullptr, nullptr});
}
