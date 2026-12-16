#pragma once
// Full-screen flash when a goal timer finishes: the screen pulses in the accent
// colour and the RGB LED blinks for 30 s, keeping the backlight awake. A tap
// dismisses it. A second alert while one shows replaces the text and restarts it.
void timer_alert_init();  // LED pins off
void timer_alert_show(const char* text);
void timer_alert_hide();
bool timer_alert_visible();
