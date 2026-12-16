#include "pages/pages.h"

#include <lvgl.h>

#include "page_registry.h"
#include "ui/theme.h"
#include "ui/widgets/state_view.h"

namespace {
// Placeholders until the real pages land (Tasks 9-13).
void placeholder(void* parent, const char* title, const char* body) {
  lv_obj_t* root = static_cast<lv_obj_t*>(parent);
  lv_obj_set_style_pad_all(root, 12, 0);
  lv_obj_t* t = lv_label_create(root);
  lv_obj_set_style_text_font(t, &db_font_title, 0);
  lv_label_set_text(t, title);
  lv_obj_t* b = lv_label_create(root);
  lv_obj_set_style_text_color(b, theme::secondary(), 0);
  lv_label_set_text(b, body);
  lv_obj_align(b, LV_ALIGN_TOP_LEFT, 0, 36);
}

void create_pc(void* p) { placeholder(p, "PC", "Swipe left or tap the rail."); }
void create_music(void* p) { placeholder(p, "Music", "Nothing playing."); }
void create_printers(void* p) {
  placeholder(p, "Printers", "Sovol SV06 · Bambu A1 mini");
  lv_obj_t* sv = state_view_create(static_cast<lv_obj_t*>(p));
  state_view_set(sv, ViewState::Unavailable, "Printers will appear here.");
}
}  // namespace

void pages_register_all() {
  registry_add(PageInfo{"pc", "PC", 0xE11D /* monitor */, 10, create_pc, nullptr, nullptr});
  registry_add(PageInfo{"music", "Music", 0xE122 /* music */, 20, create_music, nullptr, nullptr});
  registry_add(PageInfo{"printers", "Printers", 0xE141 /* printer */, 30, create_printers, nullptr, nullptr});
}
