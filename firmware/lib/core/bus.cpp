#include "bus.h"

namespace {
struct Slot {
  Subscriber fn;
  void* ctx;
};
constexpr int kTopics = static_cast<int>(Topic::Count);
Slot g_slots[kTopics][kBusMaxSubscribers];
uint8_t g_count[kTopics];
}  // namespace

void bus_subscribe(Topic topic, Subscriber fn, void* ctx) {
  const int t = static_cast<int>(topic);
  if (t < 0 || t >= kTopics || fn == nullptr || g_count[t] >= kBusMaxSubscribers) return;
  g_slots[t][g_count[t]++] = Slot{fn, ctx};
}

void bus_publish(Topic topic, const void* payload) {
  const int t = static_cast<int>(topic);
  if (t < 0 || t >= kTopics) return;
  for (int i = 0; i < g_count[t]; ++i) g_slots[t][i].fn(topic, payload, g_slots[t][i].ctx);
}

void bus_reset() {
  for (auto& c : g_count) c = 0;
}
