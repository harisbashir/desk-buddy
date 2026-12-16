#include "pages/printer_status.h"

#include "ui/theme.h"

lv_color_t phase_color(PrintPhase p) {
  switch (p) {
    case PrintPhase::Printing: return theme::ok();
    case PrintPhase::Paused:
    case PrintPhase::Startup: return theme::warning();
    case PrintPhase::Error: return theme::destructive();
    default: return theme::secondary();
  }
}

const char* phase_name(PrintPhase p) {
  switch (p) {
    case PrintPhase::Offline: return "Offline";
    case PrintPhase::Startup: return "Starting";
    case PrintPhase::Error: return "Error";
    case PrintPhase::Standby: return "Ready";
    case PrintPhase::Printing: return "Printing";
    case PrintPhase::Paused: return "Paused";
    case PrintPhase::Complete: return "Finished";
    case PrintPhase::Cancelled: return "Cancelled";
  }
  return "";
}

lv_color_t bambu_color(BambuPhase p) {
  switch (p) {
    case BambuPhase::Printing: return theme::ok();
    case BambuPhase::Preparing:
    case BambuPhase::Paused: return theme::warning();
    case BambuPhase::Failed: return theme::destructive();
    default: return theme::secondary();
  }
}

const char* bambu_name(BambuPhase p) {
  switch (p) {
    case BambuPhase::NotSetUp: return "Not set up";
    case BambuPhase::Offline: return "Offline";
    case BambuPhase::Idle: return "Ready";
    case BambuPhase::Preparing: return "Preparing";
    case BambuPhase::Printing: return "Printing";
    case BambuPhase::Paused: return "Paused";
    case BambuPhase::Finished: return "Finished";
    case BambuPhase::Failed: return "Failed";
  }
  return "";
}
