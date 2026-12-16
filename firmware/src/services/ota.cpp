#include "services/ota.h"

#include <Arduino.h>
#include <esp_ota_ops.h>
#include <lvgl.h>
#include <mbedtls/sha256.h>

#include "ota_check.h"
#include "ui/theme.h"

#ifndef DB_VERSION
#define DB_VERSION "dev"
#endif

namespace {
OtaTracker g_track;
esp_ota_handle_t g_handle = 0;
const esp_partition_t* g_part = nullptr;
mbedtls_sha256_context g_sha;
lv_obj_t* g_overlay = nullptr;
lv_obj_t* g_title = nullptr;
lv_obj_t* g_bar = nullptr;
lv_obj_t* g_note = nullptr;
int g_shown_pct = -1;
lv_timer_t* g_hide_timer = nullptr;  // pending "Update Failed" dismissal

void hide_overlay(lv_timer_t*) {
  // A retry within 5 s of a failure must not have its overlay removed by the
  // old failure's timer, so there is one timer and it is cancelled here.
  if (g_hide_timer) lv_timer_delete(g_hide_timer);
  g_hide_timer = nullptr;
  if (g_overlay) lv_obj_delete(g_overlay);
  g_overlay = g_title = g_bar = g_note = nullptr;
}

void show_overlay() {
  if (g_overlay) return;
  g_overlay = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(g_overlay);
  lv_obj_set_size(g_overlay, LV_PCT(100), LV_PCT(100));
  lv_obj_set_style_bg_color(g_overlay, theme::bg(), 0);
  lv_obj_set_style_bg_opa(g_overlay, LV_OPA_COVER, 0);
  lv_obj_add_flag(g_overlay, LV_OBJ_FLAG_CLICKABLE);  // blocks touches underneath
  lv_obj_set_flex_flow(g_overlay, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(g_overlay, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(g_overlay, 12, 0);

  g_title = lv_label_create(g_overlay);
  lv_obj_set_style_text_font(g_title, &db_font_headline, 0);
  lv_obj_set_style_text_color(g_title, theme::label(), 0);

  g_bar = lv_bar_create(g_overlay);
  lv_obj_set_size(g_bar, 200, 6);
  lv_obj_set_style_bg_color(g_bar, theme::control(), 0);
  lv_obj_set_style_bg_color(g_bar, theme::accent(), LV_PART_INDICATOR);
  lv_bar_set_range(g_bar, 0, 100);

  g_note = lv_label_create(g_overlay);
  lv_obj_set_style_text_font(g_note, &db_font_caption, 0);
  lv_obj_set_style_text_color(g_note, theme::secondary(), 0);
  lv_obj_set_width(g_note, 240);
  lv_obj_set_style_text_align(g_note, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(g_note, LV_LABEL_LONG_WRAP);
  lv_label_set_text(g_note, "Keep the PC on until this finishes.");
  g_shown_pct = -1;
}

void show_pct(int pct) {
  if (!g_overlay || pct == g_shown_pct) return;
  g_shown_pct = pct;
  lv_label_set_text_fmt(g_title, "Updating… %d%%", pct);
  lv_bar_set_value(g_bar, pct, LV_ANIM_OFF);
}

void fail(const char* why) {
  log_w("ota failed: %s", why);
  if (g_handle) esp_ota_abort(g_handle);
  g_handle = 0;
  mbedtls_sha256_free(&g_sha);
  g_track.reset();
  show_overlay();
  lv_label_set_text(g_title, "Update Failed");
  lv_obj_add_flag(g_bar, LV_OBJ_FLAG_HIDDEN);
  lv_label_set_text_fmt(g_note, "Still on version %s. Try the update again from Desk Buddy on your PC.", DB_VERSION);
  if (g_hide_timer) lv_timer_delete(g_hide_timer);
  g_hide_timer = lv_timer_create(hide_overlay, 5000, nullptr);
}
}  // namespace

bool ota_begin_session(uint32_t size, const char* sha256_hex) {
  if (g_track.active()) ota_abort();
  hide_overlay(nullptr);
  g_part = esp_ota_get_next_update_partition(nullptr);
  if (!g_part) {
    fail("no update partition");
    return false;
  }
  if (!g_track.begin(size, sha256_hex, g_part->size)) {
    fail("bad size or sha256");
    return false;
  }
  // Sequential mode erases as it writes, so the loop (and the link) never
  // stalls for the seconds a full-slot erase takes.
  esp_err_t err = esp_ota_begin(g_part, OTA_WITH_SEQUENTIAL_WRITES, &g_handle);
  if (err != ESP_OK) {
    g_handle = 0;
    fail(esp_err_to_name(err));
    return false;
  }
  mbedtls_sha256_init(&g_sha);
  mbedtls_sha256_starts_ret(&g_sha, 0);
  log_i("ota: %lu bytes to %s, heap %lu", (unsigned long)size, g_part->label, (unsigned long)ESP.getFreeHeap());
  show_overlay();
  show_pct(0);
  return true;
}

bool ota_write(uint32_t offset, const uint8_t* data, size_t len) {
  const OtaChunk c = g_track.accept(offset, len);
  if (c == OtaChunk::Repeat) return true;  // already written; just acknowledge again
  if (c == OtaChunk::Reject) {
    if (g_track.active()) fail("chunk out of order");
    return false;
  }
  esp_err_t err = esp_ota_write(g_handle, data, len);
  if (err != ESP_OK) {
    fail(esp_err_to_name(err));
    return false;
  }
  mbedtls_sha256_update_ret(&g_sha, data, len);
  show_pct(g_track.percent());
  return true;
}

bool ota_finish() {
  if (!g_track.complete()) {
    fail(g_track.active() ? "short image" : "no session");
    return false;
  }
  uint8_t digest[32];
  mbedtls_sha256_finish_ret(&g_sha, digest);
  mbedtls_sha256_free(&g_sha);
  if (!g_track.digest_matches(digest)) {
    fail("sha256 mismatch");
    return false;
  }
  esp_err_t err = esp_ota_end(g_handle);  // also validates the image header
  g_handle = 0;
  if (err != ESP_OK) {
    g_track.reset();
    fail(esp_err_to_name(err));
    return false;
  }
  err = esp_ota_set_boot_partition(g_part);
  if (err != ESP_OK) {
    g_track.reset();
    fail(esp_err_to_name(err));
    return false;
  }
  g_track.reset();
  show_overlay();
  lv_label_set_text(g_title, "Restarting…");
  lv_obj_add_flag(g_bar, LV_OBJ_FLAG_HIDDEN);
  lv_label_set_text(g_note, "");
  return true;  // the caller replies ota_done, then restarts
}

void ota_abort() {
  if (!g_track.active()) return;
  fail("link dropped");
}

bool ota_active() { return g_track.active(); }
int ota_percent() { return g_track.percent(); }
