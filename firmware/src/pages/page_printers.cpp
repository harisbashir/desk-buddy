// Printers overview: one card per printer. The Sovol card opens its control
// view; the A1 mini card is cloud status only. Also drives the rail's print pill.
#include <lvgl.h>

#include <cmath>
#include <cstdio>
#include <cstring>

#include "bus.h"
#include "format.h"
#include "page_registry.h"
#include "pages/pages.h"
#include "pages/sovol/sovol_view.h"
#include "services/bambu.h"
#include "services/moonraker.h"
#include "ui/shell.h"
#include "ui/theme.h"
#include "ui/widgets/ring_gauge.h"

namespace {
constexpr int kCardW = (theme::kContentWidth - 3 * theme::kGap) / 2;  // 124
constexpr int kCardH = 240 - 2 * theme::kGap;

struct Card {
  lv_obj_t* root;
  lv_obj_t* dot;
  lv_obj_t* status;
  lv_obj_t* detail;  // filename or the "not set up" sentence
  lv_obj_t* live;    // ring row + temps, dimmed when offline
  lv_obj_t* ring;
  lv_obj_t* pct;
  lv_obj_t* left;
  lv_obj_t* layer;
  lv_obj_t* nozzle;
  lv_obj_t* bed;
  lv_obj_t* footer;
  lv_obj_t* swatch;  // Bambu: loaded filament colour
  lv_obj_t* note;    // Bambu: "Via PC app · read-only" or the HMS error
};

Card g_sovol{};
Card g_bambu{};

lv_obj_t* text(lv_obj_t* parent, const lv_font_t* font, lv_color_t color, const char* s = "") {
  lv_obj_t* l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, color, 0);
  lv_label_set_text(l, s);
  return l;
}

void set_text(lv_obj_t* l, const char* s) {
  if (l && strcmp(lv_label_get_text(l), s) != 0) lv_label_set_text(l, s);
}

void show(lv_obj_t* o, bool on) {
  if (!o) return;
  if (on) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

lv_obj_t* column(lv_obj_t* parent) {
  lv_obj_t* c = lv_obj_create(parent);
  lv_obj_remove_style_all(c);
  lv_obj_set_size(c, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(c, 4, 0);
  lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(c, LV_OBJ_FLAG_CLICKABLE);
  return c;
}

void on_sovol_card(lv_event_t*) {
  if (moonraker_state().configured) sovol_view_open();
}

Card make_card(lv_obj_t* parent, int x, const char* name) {
  Card c{};
  c.root = lv_obj_create(parent);
  lv_obj_remove_style_all(c.root);
  lv_obj_add_style(c.root, theme::card_style(), 0);
  lv_obj_set_size(c.root, kCardW, kCardH);
  lv_obj_set_pos(c.root, x, theme::kGap);
  lv_obj_set_flex_flow(c.root, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(c.root, 4, 0);
  lv_obj_remove_flag(c.root, LV_OBJ_FLAG_SCROLLABLE);

  text(c.root, &db_font_headline, theme::label(), name);
  lv_obj_t* srow = lv_obj_create(c.root);
  lv_obj_remove_style_all(srow);
  lv_obj_set_size(srow, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(srow, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(srow, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(srow, 6, 0);
  lv_obj_remove_flag(srow, LV_OBJ_FLAG_CLICKABLE);
  c.dot = lv_obj_create(srow);
  lv_obj_remove_style_all(c.dot);
  lv_obj_set_size(c.dot, 8, 8);
  lv_obj_set_style_radius(c.dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(c.dot, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(c.dot, theme::secondary(), 0);
  c.status = text(srow, &db_font_caption, theme::label());

  c.detail = text(c.root, &db_font_caption, theme::secondary());
  lv_obj_set_width(c.detail, LV_PCT(100));
  return c;
}

void add_live(Card& c) {
  c.live = column(c.root);
  lv_obj_t* ringrow = lv_obj_create(c.live);
  lv_obj_remove_style_all(ringrow);
  lv_obj_set_size(ringrow, LV_PCT(100), 52);
  lv_obj_remove_flag(ringrow, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(ringrow, LV_OBJ_FLAG_CLICKABLE);
  c.ring = ring_gauge_create(ringrow, 52);
  lv_obj_align(c.ring, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_remove_flag(c.ring, LV_OBJ_FLAG_CLICKABLE);
  c.pct = text(c.ring, &db_font_caption, theme::label());
  lv_obj_center(c.pct);
  lv_obj_t* side = lv_obj_create(ringrow);
  lv_obj_remove_style_all(side);
  lv_obj_set_size(side, 50, LV_SIZE_CONTENT);
  lv_obj_align(side, LV_ALIGN_RIGHT_MID, 0, 0);
  lv_obj_set_flex_flow(side, LV_FLEX_FLOW_COLUMN);
  lv_obj_remove_flag(side, LV_OBJ_FLAG_CLICKABLE);
  c.left = text(side, &db_font_caption, theme::label());
  c.layer = text(side, &db_font_caption, theme::secondary());
  c.nozzle = text(c.live, &db_font_caption, theme::label());
  c.bed = text(c.live, &db_font_caption, theme::label());
}

void create(void* parent) {
  lv_obj_t* root = static_cast<lv_obj_t*>(parent);
  g_sovol = make_card(root, theme::kGap, "SV06 ACE");
  lv_label_set_long_mode(g_sovol.detail, LV_LABEL_LONG_DOT);
  add_live(g_sovol);
  lv_obj_t* spacer = lv_obj_create(g_sovol.root);
  lv_obj_remove_style_all(spacer);
  lv_obj_set_width(spacer, 1);
  lv_obj_set_flex_grow(spacer, 1);
  lv_obj_remove_flag(spacer, LV_OBJ_FLAG_CLICKABLE);
  g_sovol.footer = lv_obj_create(g_sovol.root);
  lv_obj_remove_style_all(g_sovol.footer);
  lv_obj_add_style(g_sovol.footer, theme::button_style(), 0);
  lv_obj_add_style(g_sovol.footer, theme::button_pressed_style(), LV_STATE_PRESSED);
  lv_obj_set_size(g_sovol.footer, LV_PCT(100), theme::kTouchMin);
  lv_obj_remove_flag(g_sovol.footer, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(g_sovol.footer, on_sovol_card, LV_EVENT_CLICKED, nullptr);
  lv_obj_t* fl = text(g_sovol.footer, &db_font_body, theme::label(), "Controls");
  lv_obj_align(fl, LV_ALIGN_LEFT_MID, 10, 0);
  lv_obj_t* fi = text(g_sovol.footer, &db_icons_20, theme::secondary(), ICON_FORWARD);
  lv_obj_align(fi, LV_ALIGN_RIGHT_MID, -6, 0);
  // The whole card opens the control view too.
  lv_obj_add_flag(g_sovol.root, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(g_sovol.root, on_sovol_card, LV_EVENT_CLICKED, nullptr);

  g_bambu = make_card(root, 2 * theme::kGap + kCardW, "A1 mini");
  lv_label_set_long_mode(g_bambu.detail, LV_LABEL_LONG_WRAP);
  add_live(g_bambu);
  lv_obj_t* spacer2 = lv_obj_create(g_bambu.root);
  lv_obj_remove_style_all(spacer2);
  lv_obj_set_width(spacer2, 1);
  lv_obj_set_flex_grow(spacer2, 1);
  lv_obj_t* frow = lv_obj_create(g_bambu.root);
  lv_obj_remove_style_all(frow);
  lv_obj_set_size(frow, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(frow, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(frow, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(frow, 6, 0);
  lv_obj_remove_flag(frow, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(frow, LV_OBJ_FLAG_CLICKABLE);
  g_bambu.swatch = lv_obj_create(frow);
  lv_obj_remove_style_all(g_bambu.swatch);
  lv_obj_set_size(g_bambu.swatch, 12, 12);
  lv_obj_set_style_radius(g_bambu.swatch, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(g_bambu.swatch, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(g_bambu.swatch, 1, 0);
  lv_obj_set_style_border_color(g_bambu.swatch, theme::secondary(), 0);  // black filament stays visible
  g_bambu.note = text(frow, &db_font_caption, theme::secondary(), "Via PC app · read-only");
  lv_obj_set_flex_grow(g_bambu.note, 1);
  lv_label_set_long_mode(g_bambu.note, LV_LABEL_LONG_WRAP);

  // First paint from whatever the client already has.
  SovolState s = moonraker_state();
  bus_publish(Topic::Sovol, &s);
  BambuState b = bambu_state();
  bus_publish(Topic::Bambu, &b);
}

lv_color_t phase_color(PrintPhase p) {
  switch (p) {
    case PrintPhase::Printing: return theme::ok();
    case PrintPhase::Paused:
    case PrintPhase::Startup: return theme::warning();
    case PrintPhase::Error: return theme::destructive();
    default: return theme::secondary();
  }
}

const char* phase_name(PrintPhase p) {
  switch (p) {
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

// The pill follows the Sovol; the A1 mini gets it only when the Sovol has no job.
// Only the few fields the pill needs: full state copies would cost static RAM.
struct PillInput {
  PrintPhase sovol = PrintPhase::Offline;
  bool sovol_job = false;
  int sovol_pct = 0;
  BambuPhase bambu = BambuPhase::NotSetUp;
  int bambu_pct = 0;
} g_pill;

void update_pill() {
  const PillInput& p = g_pill;
  if (p.sovol == PrintPhase::Printing) shell_set_print_pill(true, p.sovol_pct, theme::ok());
  else if (p.sovol == PrintPhase::Paused) shell_set_print_pill(true, p.sovol_pct, theme::warning());
  else if (p.sovol == PrintPhase::Error && p.sovol_job) shell_set_print_pill(true, p.sovol_pct, theme::destructive());
  else if (p.bambu == BambuPhase::Printing) shell_set_print_pill(true, p.bambu_pct, theme::ok());
  else if (p.bambu == BambuPhase::Paused) shell_set_print_pill(true, p.bambu_pct, theme::warning());
  else shell_set_print_pill(false, 0, theme::ok());
}

void on_sovol(Topic, const void* payload, void*) {
  const auto& s = *static_cast<const SovolState*>(payload);
  const PrinterState& p = s.printer;
  g_pill.sovol = p.phase;
  g_pill.sovol_job = p.filename[0] != 0;
  g_pill.sovol_pct = static_cast<int>(p.progress * 100.0f);
  update_pill();
  Card& c = g_sovol;
  if (!c.root) return;

  char buf[64], a[16];
  if (!s.configured) {
    set_text(c.status, "Not set up");
    lv_obj_set_style_bg_color(c.dot, theme::secondary(), 0);
    lv_label_set_long_mode(c.detail, LV_LABEL_LONG_WRAP);
    set_text(c.detail, "Add its address in Desk Buddy on your PC.");
    show(c.live, false);
    show(c.footer, false);
    return;
  }
  lv_label_set_long_mode(c.detail, LV_LABEL_LONG_DOT);
  show(c.live, true);
  show(c.footer, true);
  set_text(c.status, phase_name(p.phase));
  lv_obj_set_style_bg_color(c.dot, phase_color(p.phase), 0);

  const bool offline = p.phase == PrintPhase::Offline;
  const bool running = p.phase == PrintPhase::Printing || p.phase == PrintPhase::Paused;
  const bool has_job = running || p.phase == PrintPhase::Complete || p.phase == PrintPhase::Cancelled;
  if (offline) set_text(c.detail, "Off or out of reach");
  else set_text(c.detail, has_job && p.filename[0] ? p.filename : "No print");
  // Last values stay visible but dimmed, so nothing stale looks live.
  lv_obj_set_style_opa(c.live, offline ? LV_OPA_40 : LV_OPA_COVER, 0);

  const int pct = has_job ? static_cast<int>(p.progress * 100.0f) : 0;
  ring_gauge_set(c.ring, pct, phase_color(p.phase));
  snprintf(buf, sizeof buf, "%d%%", pct);
  set_text(c.pct, buf);
  if (running) {
    format_duration(p.eta_s, a, sizeof a, false);
    set_text(c.left, a);
    if (p.layer_total > 0) snprintf(buf, sizeof buf, "L %d/%d", p.layer, p.layer_total);
    else snprintf(buf, sizeof buf, "left");
    set_text(c.layer, buf);
  } else {
    set_text(c.left, "");
    set_text(c.layer, "");
  }
  format_temp(p.nozzle, a, sizeof a);
  snprintf(buf, sizeof buf, "Nozzle %s", a);
  set_text(c.nozzle, buf);
  format_temp(p.bed, a, sizeof a);
  snprintf(buf, sizeof buf, "Bed %s", a);
  set_text(c.bed, buf);
}
lv_color_t bambu_color(BambuPhase p) {
  switch (p) {
    case BambuPhase::Printing: return theme::ok();
    case BambuPhase::Preparing:
    case BambuPhase::Paused: return theme::warning();
    case BambuPhase::Failed: return theme::destructive();
    default: return theme::secondary();
  }
}

const char* bambu_name(BambuPhase p) {
  switch (p) {
    case BambuPhase::NotSetUp: return "Not set up";
    case BambuPhase::Offline: return "Offline";
    case BambuPhase::Idle: return "Ready";
    case BambuPhase::Preparing: return "Preparing";
    case BambuPhase::Printing: return "Printing";
    case BambuPhase::Paused: return "Paused";
    case BambuPhase::Finished: return "Finished";
    case BambuPhase::Failed: return "Failed";
  }
  return "";
}

void on_bambu(Topic, const void* payload, void*) {
  const auto& b = *static_cast<const BambuState*>(payload);
  g_pill.bambu = b.phase;
  g_pill.bambu_pct = b.percent;
  update_pill();
  Card& c = g_bambu;
  if (!c.root) return;

  if (b.phase == BambuPhase::NotSetUp || b.token_expired) {
    set_text(c.status, b.token_expired ? "Signed out" : "Not set up");
    lv_obj_set_style_bg_color(c.dot, b.token_expired ? theme::warning() : theme::secondary(), 0);
    lv_label_set_long_mode(c.detail, LV_LABEL_LONG_WRAP);
    set_text(c.detail, b.token_expired ? "Sign in again in Desk Buddy on your PC." : "Sign in from Desk Buddy on your PC.");
    show(c.live, false);
    show(c.swatch, false);
    set_text(c.note, "Via PC app · read-only");
    lv_obj_set_style_text_color(c.note, theme::secondary(), 0);
    return;
  }
  show(c.live, true);
  lv_label_set_long_mode(c.detail, LV_LABEL_LONG_DOT);
  set_text(c.status, bambu_name(b.phase));
  lv_obj_set_style_bg_color(c.dot, bambu_color(b.phase), 0);

  const bool offline = b.phase == BambuPhase::Offline;
  const bool running = b.phase == BambuPhase::Printing || b.phase == BambuPhase::Paused ||
                       b.phase == BambuPhase::Preparing;
  const bool has_job = running || b.phase == BambuPhase::Finished || b.phase == BambuPhase::Failed;
  if (offline) set_text(c.detail, "Off or out of reach");
  else set_text(c.detail, has_job && b.filename[0] ? b.filename : "No print");
  lv_obj_set_style_opa(c.live, offline ? LV_OPA_40 : LV_OPA_COVER, 0);

  char buf[64], a[16];
  const int pct = has_job ? b.percent : 0;
  ring_gauge_set(c.ring, pct, bambu_color(b.phase));
  snprintf(buf, sizeof buf, "%d%%", pct);
  set_text(c.pct, buf);
  if (running && b.phase != BambuPhase::Preparing) {
    format_duration(b.remaining_min * 60, a, sizeof a, false);
    set_text(c.left, a);
    if (b.layer_total > 0) snprintf(buf, sizeof buf, "L %d/%d", b.layer, b.layer_total);
    else snprintf(buf, sizeof buf, "left");
    set_text(c.layer, buf);
  } else {
    set_text(c.left, "");
    set_text(c.layer, "");
  }
  format_temp(b.nozzle, a, sizeof a);
  snprintf(buf, sizeof buf, "Nozzle %s", a);
  set_text(c.nozzle, buf);
  format_temp(b.bed, a, sizeof a);
  snprintf(buf, sizeof buf, "Bed %s", a);
  set_text(c.bed, buf);

  show(c.swatch, b.ams_color != 0 && !offline);
  if (b.ams_color) lv_obj_set_style_bg_color(c.swatch, lv_color_hex(b.ams_color & 0xFFFFFF), 0);
  const bool err = b.error[0] && !offline;
  set_text(c.note, err ? b.error : "Via PC app · read-only");
  lv_obj_set_style_text_color(c.note, err ? theme::destructive() : theme::secondary(), 0);
}
}  // namespace

void page_printers_register() {
  registry_add(PageInfo{"printers", "Printers", 0xE141 /* printer */, 30, create, nullptr, nullptr});
  bus_subscribe(Topic::Sovol, on_sovol, nullptr);
  bus_subscribe(Topic::Bambu, on_bambu, nullptr);
  sovol_view_init();
}
