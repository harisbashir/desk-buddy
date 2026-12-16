#include "page_registry.h"

namespace {
PageInfo g_pages[kRegistryMaxPages];
size_t g_count = 0;
}  // namespace

void registry_add(const PageInfo& page) {
  if (g_count >= kRegistryMaxPages) return;
  size_t pos = g_count;
  while (pos > 0 && g_pages[pos - 1].order > page.order) {
    g_pages[pos] = g_pages[pos - 1];
    --pos;
  }
  g_pages[pos] = page;
  ++g_count;
}

size_t registry_count() { return g_count; }

const PageInfo& registry_at(size_t index) { return g_pages[index < g_count ? index : 0]; }

void registry_reset() { g_count = 0; }
