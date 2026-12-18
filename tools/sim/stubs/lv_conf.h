// The firmware's LVGL config, with a bigger pool: pointers are twice as wide on a 64-bit host.
#pragma once
#include "../../../firmware/include/lv_conf.h"
#undef LV_MEM_SIZE
#define LV_MEM_SIZE (256U * 1024U)
