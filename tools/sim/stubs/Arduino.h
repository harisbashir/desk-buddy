// Native stand-ins for the bits of the Arduino core the UI code touches.
#pragma once
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

uint32_t millis();
void sim_advance(uint32_t ms);  // moves the fake clock
inline void delay(uint32_t ms) { sim_advance(ms); }
inline void configTime(long, int, const char*) {}

#define HIGH 1
#define LOW 0
#define OUTPUT 1
inline void pinMode(int, int) {}
inline void digitalWrite(int, int) {}

class String {
 public:
  String() = default;
  String(const char* s) : s_(s ? s : "") {}
  String(const std::string& s) : s_(s) {}
  String(int v) : s_(std::to_string(v)) {}
  String operator+(const char* o) const { return String(s_ + o); }
  const char* c_str() const { return s_.c_str(); }
  size_t length() const { return s_.size(); }
  bool isEmpty() const { return s_.empty(); }
  // ArduinoJson's generic writer (serializeJson into a String).
  size_t write(uint8_t c) { s_ += static_cast<char>(c); return 1; }
  size_t write(const uint8_t* p, size_t n) { s_.append(reinterpret_cast<const char*>(p), n); return n; }

 private:
  std::string s_;
};

class IPAddress {
 public:
  IPAddress(uint8_t a = 0, uint8_t b = 0, uint8_t c = 0, uint8_t d = 0) : a_(a), b_(b), c_(c), d_(d) {}
  String toString() const {
    char buf[16];
    snprintf(buf, sizeof buf, "%u.%u.%u.%u", a_, b_, c_, d_);
    return String(buf);
  }

 private:
  uint8_t a_, b_, c_, d_;
};

struct SimSerial {
  void begin(unsigned long) {}
  void setRxBufferSize(size_t) {}
  int printf(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const int n = vfprintf(stderr, fmt, ap);
    va_end(ap);
    return n;
  }
  void println(const char* s) { fprintf(stderr, "%s\n", s); }
  size_t write(const uint8_t*, size_t n) { return n; }
  void flush() {}
};
extern SimSerial Serial;

struct SimEsp {
  uint32_t getFreeHeap() { return 142 * 1024; }
  uint32_t getMinFreeHeap() { return 120 * 1024; }
  uint32_t getMaxAllocHeap() { return 90 * 1024; }
  [[noreturn]] void restart() { exit(0); }
};
extern SimEsp ESP;
