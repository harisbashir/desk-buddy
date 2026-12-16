#pragma once
// Protocol v1 between the companion and the board. See docs/protocol.md.
#include <cstddef>
#include <cstdint>

constexpr uint32_t kProtocolVersion = 1;

struct PcStats {
  float cpu_load;
  float cpu_temp;  // NAN if unknown
  float gpu_load;
  float gpu_temp;  // NAN if unknown
  uint32_t ram_used_mb, ram_total_mb, vram_used_mb, vram_total_mb;
  char gpu_name[32];
};

struct Media {
  char title[96];
  char artist[64];
  char app[24];
  bool playing;
  int32_t position_s, duration_s;  // -1 unknown
  uint8_t volume;
  uint32_t art_id;
};

struct AppSlot {
  uint8_t slot;
  char name[24];
  uint32_t icon_id;
};

struct AppList {
  uint8_t count;
  AppSlot slots[6];
};

struct ConfigMsg {
  bool has_moonraker;
  char moonraker_url[96];
  char moonraker_key[64];
  bool has_bambu;
  char bambu_token[1024];
  char bambu_uid[24];
  char bambu_serial[24];
  char bambu_region[8];
  bool has_brightness;
  uint8_t brightness;
  bool has_idle_dim;
  uint16_t idle_dim_s;
};

struct HelloMsg {
  uint32_t v;
  bool newer;  // client speaks a newer protocol than this firmware
  char client[32];
};

struct AuthMsg {
  char mac[65];
};

struct PairRequestMsg {
  char client[32];
};

struct PairConfirmMsg {
  char nonce[65];
  char mac[65];
};

struct OtaBeginMsg {
  uint32_t size;
  char sha256[65];
};

enum class MsgType { Hello, Auth, PairRequest, PairConfirm, Stats, Media, Apps, Config, OtaBegin, OtaEnd, Unknown };

struct ParsedMsg {
  MsgType type;
  union {
    HelloMsg hello;
    AuthMsg auth;
    PairRequestMsg pair_request;
    PairConfirmMsg pair_confirm;
    PcStats stats;
    ::Media media;
    AppList apps;
    ConfigMsg config;
    OtaBeginMsg ota_begin;
  };
};

// Parses one text frame. Never crashes on bad input; returns Unknown for
// malformed JSON or an unknown "t".
MsgType protocol_parse(const char* json, size_t len, ParsedMsg& out);

// Writes {"t":"cmd","cmd":<cmd>} plus "slot" (app.launch) or "value" (others)
// when arg >= 0. Returns bytes written (without NUL), 0 if it does not fit.
size_t protocol_write_cmd(char* buf, size_t cap, const char* cmd, int32_t arg);

// Binary frames: kind byte + 4-byte little-endian id + payload.
enum class FrameKind : uint8_t { Art = 0x01, Icon = 0x02, OtaChunk = 0x03 };
constexpr size_t kFrameHeaderLen = 5;
constexpr uint16_t kArtSize = 96;   // 96x96 RGB565
constexpr uint16_t kIconSize = 48;  // 48x48 RGB565

struct FrameHeader {
  FrameKind kind;
  uint32_t id;
  const uint8_t* payload;
  size_t payload_len;
};

bool protocol_frame_header(const uint8_t* data, size_t len, FrameHeader& out);

// Copies src into dst (cap bytes incl. NUL), cutting at a UTF-8 boundary.
void protocol_copy_utf8(char* dst, size_t cap, const char* src);
