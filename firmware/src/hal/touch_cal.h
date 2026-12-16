#pragma once

// Loads stored calibration into the touch driver. Returns false if none.
bool touch_cal_load();

// Runs the 4-corner calibration (blocking) and stores the result in NVS.
void touch_cal_run();

// Forgets the stored calibration.
void touch_cal_clear();
