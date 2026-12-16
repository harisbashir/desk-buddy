#include "ui/widgets/hold_button.h"

#include <cstdlib>

#include "hold.h"
#include "ui/theme.h"
#include "ui/widgets/banner.h"

namespace {
struct HoldState {
  HoldTimer timer;
  uint32_t hold_ms;
  void (*on_fire)(void*);
  void* ctx;
  const char* hint;
  lv_obj_t* fill;
  lv_timer_t* tick;
};

void set_fill(HoldState* s, lv_obj_t* button) {
  const int32_t w = lv_obj_get_width(button);
  lv_obj_set_width(s->fill, static_cast<int32_t>(w * s->timer.progress(lv_tick_get(), s->hold_ms)));
}

void stop_tick(HoldState* s) {
  if (s->tick) lv_timer_delete(s->tick);
  s->tick = nullptr;
}

void on_tick(lv_timer_t* t) {
  auto* button = static_cast<lv_obj_t*>(lv_timer_get_user_data(t));
  auto* s = static_cast<HoldState*>(lv_obj_get_user_data(button));
  set_fill(s, button);
  if (s->timer.tick(lv_tick_get(), s->hold_ms)) {
    stop_tick(s);
    s->on_fire(s->ctx);  // may delete the button's screen: touch nothing after
  }
}

void on_event(lv_event_t* e) {
  auto* button = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
  auto* s = static_cast<HoldState*>(lv_obj_get_user_data(button));
  switch (lv_event_get_code(e)) {
    case LV_EVENT_PRESSED:
      s->timer.press(lv_tick_get());
      if (!s->tick) s->tick = lv_timer_create(on_tick, 20, button);
      break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST: {
      const bool early = s->timer.active() && s->timer.progress(lv_tick_get(), s->hold_ms) < 1.0f;
      s->timer.release();
      stop_tick(s);
      set_fill(s, button);
      if (early && s->hint) banner_show(s->hint, theme::control(), 2500);
      break;
    }
    case LV_EVENT_DELETE:
      stop_tick(s);
      free(s);
      lv_obj_set_user_data(button, nullptr);
      break;
    default: break;
  }
}
}  // namespace

lv_obj_t* hold_button_create(lv_obj_t* parent, const char* label, uint32_t hold_ms, void (*on_fire)(void*), void* ctx,
                             const char* icon, const char* hint) {
  auto* s = static_cast<HoldState*>(calloc(1, sizeof(HoldState)));
  lv_obj_t* b = lv_obj_create(parent);
  lv_obj_remove_style_all(b);
  lv_obj_add_style(b, theme::button_style(), 0);
  lv_obj_set_style_bg_color(b, theme::destructive(), 0);
  lv_obj_set_height(b, theme::kTouchMin);
  lv_obj_set_style_pad_hor(b, 10, 0);
  lv_obj_set_style_pad_column(b, 4, 0);
  lv_obj_set_style_clip_corner(b, true, 0);
  lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLL_CHAIN);
  lv_obj_set_flex_flow(b, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

  lv_obj_t* fill = lv_obj_create(b);
  lv_obj_remove_style_all(fill);
  lv_obj_add_flag(fill, LV_OBJ_FLAG_IGNORE_LAYOUT);
  lv_obj_remove_flag(fill, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_bg_color(fill, lv_color_white(), 0);
  lv_obj_set_style_bg_opa(fill, LV_OPA_40, 0);
  lv_obj_set_size(fill, 0, LV_PCT(100));
  lv_obj_set_pos(fill, -10, 0);  // undo pad_hor so the sweep starts at the edge

  if (icon) {
    lv_obj_t* i = lv_label_create(b);
    lv_obj_set_style_text_font(i, &db_icons_20, 0);
    lv_label_set_text(i, icon);
  }
  if (label) {
    lv_obj_t* l = lv_label_create(b);
    lv_obj_set_style_text_font(l, &db_font_headline, 0);
    lv_label_set_text(l, label);
  }

  *s = HoldState{HoldTimer{}, hold_ms, on_fire, ctx, hint, fill, nullptr};
  lv_obj_set_user_data(b, s);
  lv_obj_add_event_cb(b, on_event, LV_EVENT_ALL, nullptr);
  return b;
}
