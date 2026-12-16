#pragma once
// Pages register once at startup; the shell builds the rail from this list, sorted by `order`.
#include <cstddef>
#include <cstdint>

struct PageInfo {
  const char* id;
  const char* title;
  uint32_t icon;  // Lucide codepoint
  uint8_t order;
  void (*create)(void* parent);  // parent is an lv_obj_t*
  void (*on_show)();
  void (*on_hide)();
};

constexpr size_t kRegistryMaxPages = 12;

void registry_add(const PageInfo& page);  // stable insert by order; ignored past the cap
size_t registry_count();
const PageInfo& registry_at(size_t index);
void registry_reset();
