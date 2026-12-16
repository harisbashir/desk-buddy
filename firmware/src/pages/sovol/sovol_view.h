#pragma once
// Sovol control view: pushed from the Printers page. Header (back, E-Stop
// hold button, ⋯ menu), segmented control over a scrolling tab body. Tabs build their widgets on show and
// drop them on hide, so only one tab's objects exist at a time.
#include <lvgl.h>

#include "safety.h"
#include "services/moonraker.h"

void sovol_view_init();  // once at startup: subscribes to Topic::Sovol
void sovol_view_open();

// --- shared by the tabs ---
lv_obj_t* sv_label(lv_obj_t* parent, const lv_font_t* font, lv_color_t color, const char* text = "");
void sv_text(lv_obj_t* label, const char* text);  // no redraw when unchanged
lv_obj_t* sv_button(lv_obj_t* parent, const char* icon, const char* text, lv_color_t bg, lv_event_cb_t cb,
                    void* user = nullptr);
void sv_button_text(lv_obj_t* button, const char* text);
void sv_enable(lv_obj_t* obj, bool on);
lv_obj_t* sv_row(lv_obj_t* parent);  // full-width flex row, children spaced apart
// Checks `v` against the newest state: shows the reason and returns false when refused.
bool sv_allowed(Verdict v);
// Sends G-code if Klipper is ready (checked now, not when the screen was drawn).
void sv_gcode(const char* script);

struct SovolTab {
  const char* title;
  void (*create)(lv_obj_t* body);
  void (*update)(const SovolState& st);
  void (*destroy)();  // forget widget pointers; the body is deleted by the view
};
extern const SovolTab kTabStatus;
extern const SovolTab kTabTemps;
extern const SovolTab kTabMove;
extern const SovolTab kTabMacros;
extern const SovolTab kTabFiles;
