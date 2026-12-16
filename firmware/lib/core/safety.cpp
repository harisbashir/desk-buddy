#include "safety.h"

#include <cctype>
#include <cstring>

namespace {
constexpr Verdict kOk{true, nullptr};
constexpr const char* kOffline = "Printer is offline";
constexpr const char* kPrinting = "Not available while printing";
constexpr float kMinExtrudeTemp = 170.0f;

bool ready(PrintPhase p) { return p != PrintPhase::Offline && p != PrintPhase::Startup && p != PrintPhase::Error; }
bool running(PrintPhase p) { return p == PrintPhase::Printing || p == PrintPhase::Paused; }

bool iequals(const char* a, const char* b) {
  for (; *a && *b; ++a, ++b) {
    if (toupper(static_cast<unsigned char>(*a)) != toupper(static_cast<unsigned char>(*b))) return false;
  }
  return *a == *b;
}
}  // namespace

Verdict canCommand(const PrinterState& st) { return ready(st.phase) ? kOk : Verdict{false, kOffline}; }

Verdict canJog(const PrinterState& st) {
  if (!ready(st.phase)) return {false, kOffline};
  if (running(st.phase)) return {false, kPrinting};
  return kOk;
}

Verdict canExtrude(const PrinterState& st) {
  Verdict v = canJog(st);
  if (!v.ok) return v;
  if (!(st.nozzle >= kMinExtrudeTemp)) return {false, "Heat the nozzle to 170° first"};
  return kOk;
}

Verdict canStartPrint(const PrinterState& st) {
  if (!ready(st.phase)) return {false, kOffline};
  if (running(st.phase)) return {false, "Already printing"};
  return kOk;
}

Verdict canCancel(const PrinterState& st) {
  if (!ready(st.phase)) return {false, kOffline};
  if (!running(st.phase)) return {false, "No print running"};
  return kOk;
}

Verdict canPause(const PrinterState& st) { return canCancel(st); }

bool isInternalMacro(const char* name) {
  if (!name || !*name || name[0] == '_') return true;
  static const char* const kHidden[] = {"PAUSE",     "RESUME",    "CANCEL_PRINT", "PRINT_START",
                                        "START_PRINT", "PRINT_END", "END_PRINT",    "ADAPTIVE_PURGE"};
  for (const char* h : kHidden) {
    if (iequals(name, h)) return true;
  }
  return false;
}
