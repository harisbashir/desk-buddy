#pragma once
// Phase names and colours shared by the Printers and Home pages.
#include <lvgl.h>

#include "bambu_model.h"
#include "moonraker_model.h"

lv_color_t phase_color(PrintPhase p);
const char* phase_name(PrintPhase p);
lv_color_t bambu_color(BambuPhase p);
const char* bambu_name(BambuPhase p);
