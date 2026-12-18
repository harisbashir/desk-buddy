#pragma once
#include "Arduino.h"
struct WiFiUDP {
  bool beginPacket(IPAddress, uint16_t) { return true; }
  size_t write(const uint8_t*, size_t n) { return n; }
  bool endPacket() { return true; }
};
