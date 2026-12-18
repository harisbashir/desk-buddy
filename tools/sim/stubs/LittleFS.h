// LittleFS backed by a host directory (SIM_FS, default "fs" next to the binary's cwd).
#pragma once
#include <cstdio>
#include <cstdlib>
#include <string>

class File {
 public:
  File(FILE* f = nullptr) : f_(f) {}
  File(const File&) = delete;
  File(File&& o) : f_(o.f_) { o.f_ = nullptr; }
  ~File() { if (f_) fclose(f_); }
  explicit operator bool() const { return f_ != nullptr; }
  size_t size() {
    long cur = ftell(f_);
    fseek(f_, 0, SEEK_END);
    long n = ftell(f_);
    fseek(f_, cur, SEEK_SET);
    return static_cast<size_t>(n);
  }
  bool seek(uint32_t pos) { return fseek(f_, pos, SEEK_SET) == 0; }
  size_t read(uint8_t* buf, size_t n) { return fread(buf, 1, n, f_); }

 private:
  FILE* f_;
};

struct SimLittleFS {
  static std::string full(const char* p) {
    const char* root = getenv("SIM_FS");
    return std::string(root ? root : "fs") + p;
  }
  bool exists(const char* p) {
    FILE* f = fopen(full(p).c_str(), "rb");
    if (f) fclose(f);
    return f != nullptr;
  }
  File open(const char* p, const char*) { return File(fopen(full(p).c_str(), "rb")); }
};
extern SimLittleFS LittleFS;
