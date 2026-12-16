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

// Rate limit for pairing. Each code allows 3 guesses; once a code is burned
// by wrong guesses, new codes are refused for a cooldown that starts at 30 s
// and doubles up to 1 h, so the 6-digit code can't be brute-forced from the
// network. A successful pairing resets it. millis()-wrap safe.
class PairThrottle {
 public:
  bool allowed(uint32_t now) const { return !locked_ || static_cast<int32_t>(now - until_) >= 0; }
  void burned(uint32_t now) {
    step_s_ = step_s_ ? (step_s_ * 2 > 3600 ? 3600 : step_s_ * 2) : 30;
    until_ = now + step_s_ * 1000;
    locked_ = true;
  }
  void reset() { *this = PairThrottle{}; }

 private:
  uint32_t until_ = 0;
  uint32_t step_s_ = 0;
  bool locked_ = false;
};
