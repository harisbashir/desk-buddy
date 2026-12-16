#include "ui/widgets/state_view.h"

#include "ui/theme.h"

lv_obj_t* state_view_create(lv_obj_t* parent) {
  lv_obj_t* ov = lv_obj_create(parent);
  lv_obj_remove_style_all(ov);
  lv_obj_add_flag(ov, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_IGNORE_LAYOUT | LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_CLICKABLE));
  lv_obj_remove_flag(ov, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(ov, LV_PCT(100), LV_PCT(100));
  lv_obj_set_pos(ov, 0, 0);
  lv_obj_set_style_bg_color(ov, theme::bg(), 0);
  lv_obj_set_style_pad_hor(ov, 16, 0);

  lv_obj_t* msg = lv_label_create(ov);
  lv_obj_set_width(msg, LV_PCT(100));
  lv_label_set_long_mode(msg, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_align(msg, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(msg, &db_font_body, 0);
  lv_obj_set_style_text_color(msg, theme::label(), 0);
  lv_obj_center(msg);

  state_view_set(ov, ViewState::Connecting, "Connecting…");
  return ov;
}

void state_view_set(lv_obj_t* view, ViewState state, const char* message) {
  lv_obj_t* msg = lv_obj_get_child(view, 0);
  if (state == ViewState::Live) {
    lv_obj_add_flag(view, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_remove_flag(view, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(view);
  lv_label_set_text(msg, message ? message : "");
  lv_obj_set_style_bg_opa(view, state == ViewState::Connecting ? LV_OPA_COVER : LV_OPA_60, 0);
  lv_obj_set_style_text_color(msg, state == ViewState::Connecting ? theme::secondary() : theme::label(), 0);
}
