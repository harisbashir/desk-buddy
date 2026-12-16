#pragma once
// ESP32-2432S028 "CYD" (single and USB-C variants share these pins).

// Display (HSPI)
#define DB_TFT_SCLK 14
#define DB_TFT_MOSI 13
#define DB_TFT_MISO 12
#define DB_TFT_CS 15
#define DB_TFT_DC 2
#define DB_TFT_BL 21

// Touch XPT2046 (separate SPI)
#define DB_TOUCH_CLK 25
#define DB_TOUCH_MOSI 32
#define DB_TOUCH_MISO 39
#define DB_TOUCH_CS 33
#define DB_TOUCH_IRQ 36

// RGB LED (active low)
#define DB_LED_R 4
#define DB_LED_G 16
#define DB_LED_B 17

// Light sensor
#define DB_LDR 34

#define DB_SCREEN_W 320
#define DB_SCREEN_H 240
