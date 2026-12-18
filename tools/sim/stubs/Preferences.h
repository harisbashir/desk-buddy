// In-memory NVS: nothing persists between runs.
#pragma once
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

class Preferences {
 public:
  bool begin(const char* ns, bool = false) { ns_ = ns; return true; }
  void end() {}
  bool isKey(const char* k) { return store().count(key(k)) != 0; }
  bool remove(const char* k) { return store().erase(key(k)) != 0; }
  size_t getString(const char* k, char* out, size_t cap) {
    auto it = store().find(key(k));
    if (it == store().end() || cap == 0) return 0;
    const size_t n = it->second.size() < cap - 1 ? it->second.size() : cap - 1;
    memcpy(out, it->second.data(), n);
    out[n] = 0;
    return n;
  }
  size_t putString(const char* k, const char* v) { return put(k, v, strlen(v)); }
  size_t getBytesLength(const char* k) { auto it = store().find(key(k)); return it == store().end() ? 0 : it->second.size(); }
  size_t getBytes(const char* k, void* out, size_t cap) {
    auto it = store().find(key(k));
    if (it == store().end() || it->second.size() > cap) return 0;
    memcpy(out, it->second.data(), it->second.size());
    return it->second.size();
  }
  size_t putBytes(const char* k, const void* v, size_t n) { return put(k, v, n); }
  template <typename T> T get(const char* k, T d) { T v; return getBytes(k, &v, sizeof v) == sizeof v ? v : d; }
  bool getBool(const char* k, bool d = false) { return get<bool>(k, d); }
  uint8_t getUChar(const char* k, uint8_t d = 0) { return get<uint8_t>(k, d); }
  uint16_t getUShort(const char* k, uint16_t d = 0) { return get<uint16_t>(k, d); }
  int32_t getInt(const char* k, int32_t d = 0) { return get<int32_t>(k, d); }
  size_t putBool(const char* k, bool v) { return put(k, &v, sizeof v); }
  size_t putUChar(const char* k, uint8_t v) { return put(k, &v, sizeof v); }
  size_t putUShort(const char* k, uint16_t v) { return put(k, &v, sizeof v); }
  size_t putInt(const char* k, int32_t v) { return put(k, &v, sizeof v); }

 private:
  static std::map<std::string, std::string>& store() { static std::map<std::string, std::string> m; return m; }
  std::string key(const char* k) const { return ns_ + "/" + k; }
  size_t put(const char* k, const void* v, size_t n) {
    store()[key(k)] = std::string(static_cast<const char*>(v), n);
    return n;
  }
  std::string ns_;
};
