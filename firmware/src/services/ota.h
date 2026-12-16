#pragma once
#include <cstddef>
#include <cstdint>

// Firmware update over the companion link (docs/protocol.md, ota_begin /
// ota_end and binary frames of kind 0x03). Called from the loop task only.
// Each returns false on failure; the session is then aborted, the failure
// is shown on screen and the running firmware keeps going.
bool ota_begin_session(uint32_t size, const char* sha256_hex);
bool ota_write(uint32_t offset, const uint8_t* data, size_t len);
bool ota_finish();  // verifies SHA-256, sets the boot partition, reboots
void ota_abort();   // link dropped mid-update; no-op when idle
bool ota_active();
int ota_percent();
