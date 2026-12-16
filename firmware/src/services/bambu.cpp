#include "services/bambu.h"

#include "bus.h"

namespace {
BambuState g_state = [] {
  BambuState s;
  bambu_reset(s);
  return s;
}();
}  // namespace

void bambu_set(const BambuState& st) {
  g_state = st;
  bus_publish(Topic::Bambu, &g_state);
}

void bambu_link_lost() {
  if (g_state.phase == BambuPhase::NotSetUp) return;
  bambu_reset(g_state);
  g_state.phase = BambuPhase::Offline;
  bus_publish(Topic::Bambu, &g_state);
}

const BambuState& bambu_state() { return g_state; }
