// PC page: CPU/GPU rings, RAM/VRAM bars and up to six app launchers (2×3 grid).
#include <Arduino.h>
#include <lvgl.h>

#include <cmath>
#include <cstdio>
#include <cstring>

#include "bus.h"
#include "format.h"
#include "page_registry.h"
#include "pages/pages.h"
#include "pages/pc_presence.h"
#include "protocol.h"
#include "services/companion_link.h"
#include "ui/rgb565.h"
#include "ui/theme.h"
#include "ui/widgets/ring_gauge.h"
#include "ui/widgets/state_view.h"

namespace {

constexpr float kCpuHot = 85.0f;  // °C: ring and temperature turn orange at or above
constexpr float kGpuHot = 83.0f;
constexpr int kIconSrc = 48, kIcon = 28;
constexpr int kLeftX = 8, kLeftW = 136;
constexpr int kTileX = theme::kContentWidth - 8 - 2 * 58 - 4, kTileW = 58, kTileH = 68, kTileGap = 4, kTileY = 10;

struct Gauge {
  lv_obj_t* ring;
  lv_obj_t* value;
  lv_obj_t* temp;
};
struct Meter {
  lv_obj_t* value;  // used, in the body font
  lv_obj_t* total;  // "/ 33.9 GB", smaller and secondary so the pair fits beside the title
  lv_obj_t* bar;
};
struct Tile {
  lv_obj_t* btn;
  lv_obj_t* glyph;  // fallback icon until the bitmap arrives
  lv_obj_t* image;
  lv_obj_t* name;
};

PcStats g_stats{};
bool g_have_stats = false;
AppList g_apps{};
Rgb565Image g_icons[6];

lv_obj_t* g_root = nullptr;
Gauge g_cpu, g_gpu;
Meter g_ram, g_vram;
lv_obj_t* g_gpu_name = nullptr;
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

Gauge make_gauge(int x, const char* title) {
  Gauge g;
  lv_obj_t* t = label(g_root, &db_font_caption, theme::secondary());
  lv_label_set_text(t, title);
  lv_obj_set_width(t, 64);
  lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_pos(t, x, 10);
  g.ring = ring_gauge_create(g_root, 64);
  lv_obj_set_pos(g.ring, x, 28);
  g.value = label(g.ring, &db_font_headline, theme::label());
  lv_obj_center(g.value);
  g.temp = label(g_root, &db_font_body, theme::label());
  lv_obj_set_width(g.temp, 64);
  lv_obj_set_style_text_align(g.temp, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_pos(g.temp, x, 96);
  return g;
}

Meter make_meter(int y, const char* title) {
  Meter m;
  lv_obj_t* t = label(g_root, &db_font_caption, theme::secondary());
  lv_label_set_text(t, title);
  lv_obj_set_pos(t, kLeftX, y + 3);
  lv_obj_t* row = lv_obj_create(g_root);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, kLeftW - 36, 20);
  lv_obj_set_pos(row, kLeftX + 36, y);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
  lv_obj_set_style_pad_column(row, 3, 0);
  m.value = label(row, &db_font_body, theme::label());
  m.total = label(row, &db_font_caption, theme::secondary());
  lv_obj_set_style_pad_bottom(m.total, 2, 0);
  m.bar = lv_bar_create(g_root);
  lv_obj_set_size(m.bar, kLeftW, 6);
  lv_obj_set_pos(m.bar, kLeftX, y + 24);
  lv_bar_set_range(m.bar, 0, 1000);
  lv_obj_set_style_bg_color(m.bar, theme::control(), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(m.bar, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(m.bar, theme::label(), LV_PART_INDICATOR);
  lv_obj_set_style_radius(m.bar, 3, LV_PART_MAIN);
  lv_obj_set_style_radius(m.bar, 3, LV_PART_INDICATOR);
  return m;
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
  const int col = i % 2, row = i / 2;
  t.btn = lv_obj_create(g_root);
  lv_obj_remove_style_all(t.btn);
  lv_obj_add_style(t.btn, theme::button_style(), 0);
  lv_obj_add_style(t.btn, theme::button_pressed_style(), LV_STATE_PRESSED);
  lv_obj_set_style_bg_color(t.btn, theme::card(), 0);
  lv_obj_set_size(t.btn, kTileW, kTileH);
  lv_obj_set_pos(t.btn, kTileX + col * (kTileW + kTileGap), kTileY + row * (kTileH + kTileGap));
  lv_obj_add_flag(t.btn, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(t.btn, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(t.btn, on_tile, LV_EVENT_CLICKED, reinterpret_cast<void*>(static_cast<intptr_t>(i)));

  t.glyph = label(t.btn, &db_icons_28, theme::secondary());
  lv_label_set_text(t.glyph, ICON_APP);
  lv_obj_align(t.glyph, LV_ALIGN_TOP_MID, 0, 10);
  t.image = lv_image_create(t.btn);
  lv_obj_align(t.image, LV_ALIGN_TOP_MID, 0, 10);
  lv_obj_add_flag(t.image, LV_OBJ_FLAG_HIDDEN);
  t.name = label(t.btn, &db_font_caption, theme::label());
  lv_obj_set_width(t.name, kTileW - 2);
  lv_obj_set_style_text_letter_space(t.name, -1, 0);  // "WhatsApp" fits at 12 px
  lv_label_set_long_mode(t.name, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(t.name, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(t.name, LV_ALIGN_TOP_MID, 0, 46);
  return t;
}

void set_gauge(Gauge& g, float load, float temp, float hot) {
  const bool is_hot = !std::isnan(temp) && temp >= hot;
  const lv_color_t c = is_hot ? theme::warning() : theme::label();
  const int pct = static_cast<int>(lroundf(load));
  ring_gauge_set(g.ring, pct, c);
  lv_label_set_text_fmt(g.value, "%d%%", pct < 0 ? 0 : (pct > 100 ? 100 : pct));
  char b[16];
  format_temp(temp, b, sizeof b);
  lv_label_set_text(g.temp, b);
  lv_obj_set_style_text_color(g.temp, c, 0);
}

void set_meter(Meter& m, uint32_t used, uint32_t total) {
  if (total == 0) {
    lv_label_set_text(m.value, "\xE2\x80\x94");
    lv_label_set_text(m.total, "");
    lv_bar_set_value(m.bar, 0, LV_ANIM_OFF);
    return;
  }
  char u[12], t[12];
  format_gb(used, u, sizeof u);
  format_gb(total, t, sizeof t);
  lv_label_set_text(m.value, u);
  lv_label_set_text_fmt(m.total, "/ %s GB", t);
  lv_bar_set_value(m.bar, static_cast<int32_t>((used * 1000ULL) / total), LV_ANIM_OFF);
}

void render_stats() {
  if (!g_root || !g_have_stats) return;
  set_gauge(g_cpu, g_stats.cpu_load, g_stats.cpu_temp, kCpuHot);
  set_gauge(g_gpu, g_stats.gpu_load, g_stats.gpu_temp, kGpuHot);
  set_meter(g_ram, g_stats.ram_used_mb, g_stats.ram_total_mb);
  set_meter(g_vram, g_stats.vram_used_mb, g_stats.vram_total_mb);
  lv_label_set_text(g_gpu_name, g_stats.gpu_name);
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
  // Never seen: hide the empty layout entirely. Seen before: grey the last values behind it.
  const bool opaque = s == PcStatus::Connecting || (s == PcStatus::Waiting && !g_have_stats);
  state_view_set(g_state, s == PcStatus::Live ? ViewState::Live : (opaque ? ViewState::Connecting : ViewState::Unavailable),
                 text);
}

void on_stats(Topic, const void* p, void*) {
  g_stats = *static_cast<const PcStats*>(p);
  g_have_stats = true;
  render_stats();
  render_state();
}

void on_apps(Topic, const void* p, void*) {
  g_apps = *static_cast<const AppList*>(p);
  for (int i = 0; i < g_apps.count; ++i) load_icon(i);
  render_apps();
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
  g_cpu = make_gauge(kLeftX, "CPU");
  g_gpu = make_gauge(kLeftX + 72, "GPU");
  g_ram = make_meter(124, "RAM");
  g_vram = make_meter(162, "VRAM");
  g_gpu_name = label(g_root, &db_font_caption, theme::secondary());
  lv_obj_set_width(g_gpu_name, kLeftW);
  lv_label_set_long_mode(g_gpu_name, LV_LABEL_LONG_DOT);
  lv_obj_set_pos(g_gpu_name, kLeftX, 206);
  for (int i = 0; i < 6; ++i) g_tiles[i] = make_tile(i);
  g_no_apps = label(g_root, &db_font_caption, theme::secondary());
  lv_obj_set_width(g_no_apps, kTileW * 2 + kTileGap);
  lv_label_set_long_mode(g_no_apps, LV_LABEL_LONG_WRAP);
  lv_label_set_text(g_no_apps, "Add apps in Desk Buddy on your PC.");
  lv_obj_set_pos(g_no_apps, kTileX, kTileY + 4);
  g_state = state_view_create(g_root);
  g_shown = PcStatus::Connecting;
  g_state_text[0] = 1;  // force the first render
  render_stats();
  render_apps();
  render_state();
  lv_timer_create(tick, 500, nullptr);
}

}  // namespace

void page_pc_register() {
  pc_presence_init();
  // Allocated once at boot (static .bss is full); never freed, so no fragmentation.
  auto* px = static_cast<uint8_t*>(malloc(6 * kIcon * kIcon * 2));
  for (int i = 0; i < 6; ++i) rgb565_init(g_icons[i], px ? px + i * kIcon * kIcon * 2 : nullptr, kIcon, kIcon);
  bus_subscribe(Topic::PcStats, on_stats, nullptr);
  bus_subscribe(Topic::Apps, on_apps, nullptr);
  bus_subscribe(Topic::AppIcon, on_icon, nullptr);
  bus_subscribe(Topic::Link, on_link, nullptr);
  registry_add(PageInfo{"pc", "PC", 0xE11D /* monitor */, 10, create, nullptr, nullptr});
}
