#pragma once
#include "Arduino.h"
struct SimWiFi {
  IPAddress localIP() { return IPAddress(192, 168, 1, 40); }  // documentation-style example address
};
extern SimWiFi WiFi;
