#pragma once

#include <stddef.h>

namespace core {

struct in_place_t {};
inline constexpr in_place_t in_place{};

struct placement_at {
  void *address;
};

} // namespace core

// non-allocating placement new
inline void *operator new(size_t, core::placement_at where) noexcept {
  return where.address;
}

inline void operator delete(void *, core::placement_at) noexcept {}
