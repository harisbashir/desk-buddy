#include "ui/widgets/stepper.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "ui/theme.h"

namespace {
constexpr uint32_t kEchoHoldMs = 2000;

struct Stepper {
  char unit[8];
  float step, min, max, value;
  uint32_t touched_ms;
  bool touched;
  void (*on_change)(float, void*);
  void* ctx;
  lv_obj_t* label;
};

Stepper* get(lv_obj_t* obj) { return static_cast<Stepper*>(lv_obj_get_user_data(obj)); }

void render(Stepper* s) {
  char buf[24];
  const int decimals = s->step < 0.1f ? 2 : (s->step < 1.0f ? 1 : 0);
  snprintf(buf, sizeof buf, "%.*f%s", decimals, static_cast<double>(s->value), s->unit);
  lv_label_set_text(s->label, buf);
}

void on_tap(lv_event_t* e) {
  lv_obj_t* btn = static_cast<lv_obj_t*>(lv_event_get_current_target(e));
  Stepper* s = get(lv_obj_get_parent(btn));
  const int dir = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
  float v = s->value + dir * s->step;
  v = std::round(v / s->step) * s->step;  // snap: 212 + 5 → 215, not 217
  if (v < s->min) v = s->min;
  if (v > s->max) v = s->max;
  if (v == s->value) return;
  s->value = v;
  s->touched = true;
  s->touched_ms = lv_tick_get();
  render(s);
  if (s->on_change) s->on_change(v, s->ctx);
}

void on_delete(lv_event_t* e) {
  free(get(static_cast<lv_obj_t*>(lv_event_get_target(e))));
}

lv_obj_t* button(lv_obj_t* parent, const char* glyph, int dir) {
  lv_obj_t* b = lv_obj_create(parent);
  lv_obj_remove_style_all(b);
  lv_obj_add_style(b, theme::button_style(), 0);
  lv_obj_add_style(b, theme::button_pressed_style(), LV_STATE_PRESSED);
  lv_obj_set_size(b, theme::kTouchMin, theme::kTouchMin);
  lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_opa(b, LV_OPA_40, LV_STATE_DISABLED);
  lv_obj_add_event_cb(b, on_tap, LV_EVENT_CLICKED, reinterpret_cast<void*>(static_cast<intptr_t>(dir)));
  lv_obj_t* i = lv_label_create(b);
  lv_obj_set_style_text_font(i, &db_icons_20, 0);
  lv_label_set_text(i, glyph);
  lv_obj_center(i);
  return b;
}
}  // namespace

lv_obj_t* stepper_create(lv_obj_t* parent, const char* unit, float step, float min, float max,
                         void (*on_change)(float, void*), void* ctx) {
  auto* s = static_cast<Stepper*>(calloc(1, sizeof(Stepper)));
  snprintf(s->unit, sizeof s->unit, "%s", unit ? unit : "");
  s->step = step;
  s->min = min;
  s->max = max;
  s->value = min;
  s->on_change = on_change;
  s->ctx = ctx;

  lv_obj_t* row = lv_obj_create(parent);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, LV_SIZE_CONTENT, theme::kTouchMin);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(row, 4, 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_user_data(row, s);
  lv_obj_add_event_cb(row, on_delete, LV_EVENT_DELETE, nullptr);

  button(row, ICON_MINUS, -1);
  s->label = lv_label_create(row);
  lv_obj_set_width(s->label, 64);
  lv_obj_set_style_text_align(s->label, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(s->label, &db_font_headline, 0);
  button(row, ICON_PLUS, +1);
  render(s);
  return row;
}

void stepper_set(lv_obj_t* stepper, float value) {
  Stepper* s = get(stepper);
  if (s->touched && lv_tick_elaps(s->touched_ms) < kEchoHoldMs) return;
  s->touched = false;
  if (value == s->value) return;
  s->value = value;
  render(s);
}

float stepper_value(lv_obj_t* stepper) { return get(stepper)->value; }
