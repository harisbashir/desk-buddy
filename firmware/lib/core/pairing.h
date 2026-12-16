#pragma once
#include <cstddef>
#include <cstdint>

// 6-digit pairing code, 100000-999999.
uint32_t pairing_new_code(uint32_t (*rng)());

// key = HMAC-SHA256(key = code as decimal string, msg = client_nonce)
bool pairing_derive_key(uint32_t code, const char* client_nonce, uint8_t out[32]);

// Verifies mac_hex == HMAC-SHA256(key, nonce || "deskbuddy-v1"), constant time.
bool pairing_check(const uint8_t key[32], const char* nonce, const char* mac_hex);

void pairing_hmac_sha256(const uint8_t* key, size_t key_len, const uint8_t* msg, size_t msg_len, uint8_t out[32]);
