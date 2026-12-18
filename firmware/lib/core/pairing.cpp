#include "pairing.h"

#include <cstdio>
#include <cstring>

#ifndef DB_NATIVE
#include <mbedtls/md.h>
#endif

namespace {
// From the project's old name; kept so apps on either side of the rename still pair.
constexpr char kAuthSuffix[] = "deskbuddy-v1";

#ifdef DB_NATIVE
// Minimal SHA-256 for host tests; the device uses mbedTLS.
struct Sha256 {
  uint32_t h[8];
  uint8_t buf[64];
  uint64_t bits;
  size_t used;
};

constexpr uint32_t kK[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

inline uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

void sha_block(Sha256& s, const uint8_t* p) {
  uint32_t w[64];
  for (int i = 0; i < 16; ++i)
    w[i] = uint32_t(p[i * 4]) << 24 | uint32_t(p[i * 4 + 1]) << 16 | uint32_t(p[i * 4 + 2]) << 8 | p[i * 4 + 3];
  for (int i = 16; i < 64; ++i) {
    uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
    uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
    w[i] = w[i - 16] + s0 + w[i - 7] + s1;
  }
  uint32_t a = s.h[0], b = s.h[1], c = s.h[2], d = s.h[3], e = s.h[4], f = s.h[5], g = s.h[6], h = s.h[7];
  for (int i = 0; i < 64; ++i) {
    uint32_t t1 = h + (rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25)) + ((e & f) ^ (~e & g)) + kK[i] + w[i];
    uint32_t t2 = (rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
    h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
  }
  s.h[0] += a; s.h[1] += b; s.h[2] += c; s.h[3] += d; s.h[4] += e; s.h[5] += f; s.h[6] += g; s.h[7] += h;
}

void sha_init(Sha256& s) {
  static const uint32_t iv[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
  memcpy(s.h, iv, sizeof iv);
  s.bits = 0;
  s.used = 0;
}

void sha_update(Sha256& s, const uint8_t* p, size_t n) {
  s.bits += uint64_t(n) * 8;
  while (n--) {
    s.buf[s.used++] = *p++;
    if (s.used == 64) {
      sha_block(s, s.buf);
      s.used = 0;
    }
  }
}

void sha_final(Sha256& s, uint8_t out[32]) {
  uint64_t bits = s.bits;
  uint8_t pad = 0x80;
  sha_update(s, &pad, 1);
  pad = 0;
  while (s.used != 56) sha_update(s, &pad, 1);
  uint8_t len[8];
  for (int i = 0; i < 8; ++i) len[i] = uint8_t(bits >> (56 - 8 * i));
  sha_update(s, len, 8);
  for (int i = 0; i < 8; ++i)
    for (int j = 0; j < 4; ++j) out[i * 4 + j] = uint8_t(s.h[i] >> (24 - 8 * j));
}
#endif

int hex_val(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}
}  // namespace

void pairing_hmac_sha256(const uint8_t* key, size_t key_len, const uint8_t* msg, size_t msg_len, uint8_t out[32]) {
#ifdef DB_NATIVE
  uint8_t k[64] = {0};
  if (key_len > 64) {
    Sha256 s;
    sha_init(s);
    sha_update(s, key, key_len);
    sha_final(s, k);
  } else {
    memcpy(k, key, key_len);
  }
  uint8_t ipad[64], opad[64];
  for (int i = 0; i < 64; ++i) {
    ipad[i] = k[i] ^ 0x36;
    opad[i] = k[i] ^ 0x5c;
  }
  uint8_t inner[32];
  Sha256 s;
  sha_init(s);
  sha_update(s, ipad, 64);
  sha_update(s, msg, msg_len);
  sha_final(s, inner);
  sha_init(s);
  sha_update(s, opad, 64);
  sha_update(s, inner, 32);
  sha_final(s, out);
#else
  mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), key, key_len, msg, msg_len, out);
#endif
}

uint32_t pairing_new_code(uint32_t (*rng)()) { return 100000u + rng() % 900000u; }

bool pairing_derive_key(uint32_t code, const char* client_nonce, uint8_t out[32]) {
  if (!client_nonce || !*client_nonce || code < 100000u || code > 999999u) return false;
  char digits[8];
  snprintf(digits, sizeof digits, "%lu", static_cast<unsigned long>(code));
  pairing_hmac_sha256(reinterpret_cast<const uint8_t*>(digits), strlen(digits),
                      reinterpret_cast<const uint8_t*>(client_nonce), strlen(client_nonce), out);
  return true;
}

bool pairing_check(const uint8_t key[32], const char* nonce, const char* mac_hex) {
  if (!key || !nonce || !mac_hex || strlen(mac_hex) != 64) return false;
  size_t nlen = strlen(nonce);
  if (nlen > 64) return false;
  uint8_t msg[64 + sizeof kAuthSuffix];
  memcpy(msg, nonce, nlen);
  memcpy(msg + nlen, kAuthSuffix, sizeof kAuthSuffix - 1);
  uint8_t mac[32];
  pairing_hmac_sha256(key, 32, msg, nlen + sizeof kAuthSuffix - 1, mac);
  uint8_t diff = 0;
  for (int i = 0; i < 32; ++i) {
    int hi = hex_val(mac_hex[i * 2]), lo = hex_val(mac_hex[i * 2 + 1]);
    if (hi < 0 || lo < 0) return false;
    diff |= static_cast<uint8_t>((hi << 4 | lo) ^ mac[i]);
  }
  return diff == 0;
}
