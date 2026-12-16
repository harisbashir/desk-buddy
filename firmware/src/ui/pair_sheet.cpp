#include "ui/pair_sheet.h"

#include <Arduino.h>
#include <lvgl.h>

#include "bus.h"
#include "services/companion_link.h"
#include "ui/theme.h"

namespace {
lv_obj_t* g_sheet = nullptr;
lv_obj_t* g_code = nullptr;
lv_obj_t* g_expiry = nullptr;
lv_timer_t* g_timer = nullptr;
uint32_t g_deadline = 0;

void update_expiry(lv_timer_t*) {
  if (!g_expiry) return;
  int32_t left = static_cast<int32_t>(g_deadline - millis()) / 1000;
  if (left < 0) left = 0;
  lv_label_set_text_fmt(g_expiry, "Expires in %ld:%02ld", static_cast<long>(left / 60), static_cast<long>(left % 60));
}

void hide() {
  if (g_timer) lv_timer_delete(g_timer);
  g_timer = nullptr;
  if (g_sheet) lv_obj_delete(g_sheet);
  g_sheet = g_code = g_expiry = nullptr;
}

void on_cancel(lv_event_t*) { companion_link_cancel_pairing(); }

void show(uint32_t code) {
  if (!g_sheet) {
    g_sheet = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(g_sheet);
    lv_obj_set_size(g_sheet, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(g_sheet, theme::bg(), 0);
    lv_obj_set_style_bg_opa(g_sheet, LV_OPA_COVER, 0);
    lv_obj_add_flag(g_sheet, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_flex_flow(g_sheet, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(g_sheet, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(g_sheet, 8, 0);

    lv_obj_t* title = lv_label_create(g_sheet);
    lv_obj_set_style_text_font(title, &db_font_title, 0);
    lv_label_set_text(title, "Pair with PC");

    g_code = lv_label_create(g_sheet);
    lv_obj_set_style_text_font(g_code, &db_font_num44, 0);

    lv_obj_t* body = lv_label_create(g_sheet);
    lv_obj_set_style_text_color(body, theme::secondary(), 0);
    lv_label_set_text(body, "Enter this code in Desk Buddy on your PC.");

    g_expiry = lv_label_create(g_sheet);
    lv_obj_set_style_text_font(g_expiry, &db_font_caption, 0);
    lv_obj_set_style_text_color(g_expiry, theme::secondary(), 0);

    lv_obj_t* cancel = lv_button_create(g_sheet);
    lv_obj_remove_style_all(cancel);
    lv_obj_add_style(cancel, theme::button_style(), 0);
    lv_obj_add_style(cancel, theme::button_pressed_style(), LV_STATE_PRESSED);
    lv_obj_set_size(cancel, 140, 44);
    lv_obj_set_style_margin_top(cancel, 8, 0);
    lv_obj_add_event_cb(cancel, on_cancel, LV_EVENT_CLICKED, nullptr);
    lv_obj_t* l = lv_label_create(cancel);
    lv_obj_set_style_text_font(l, &db_font_headline, 0);
    lv_label_set_text(l, "Cancel");
    lv_obj_center(l);

    g_timer = lv_timer_create(update_expiry, 1000, nullptr);
  }
  lv_label_set_text_fmt(g_code, "%03lu %03lu", static_cast<unsigned long>(code / 1000),
                        static_cast<unsigned long>(code % 1000));
  update_expiry(nullptr);
}

void on_link(Topic, const void* payload, void*) {
  const auto* link = static_cast<const LinkState*>(payload);
  if (link->pair_code) {
    g_deadline = link->pair_deadline_ms;
    show(link->pair_code);
  } else {
    hide();
  }
}
}  // namespace

void pair_sheet_init() { bus_subscribe(Topic::Link, on_link, nullptr); }
