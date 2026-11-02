#pragma once

#include <stddef.h>

namespace core {

struct nullopt_t {};
struct in_place_t {};

inline constexpr nullopt_t nullopt{};
inline constexpr in_place_t in_place{};

struct placement_at {
  void *address;
};

} // namespace core

// Non-allocating placement new: return the supplied storage.
inline void *operator new(size_t, core::placement_at where) noexcept {
  return where.address;
}

// Matching cleanup overload if construction throws.
inline void operator delete(void *, core::placement_at) noexcept {}

namespace core {

template <class T> class optional {
public:
  optional() noexcept = default;
  optional(nullopt_t) noexcept {}

  optional(const T &value) { emplace(value); }

  optional(T &&value) { emplace(static_cast<T &&>(value)); }

  template <class... Args> explicit optional(in_place_t, Args &&...args) {
    emplace(static_cast<Args &&>(args)...);
  }

  optional(const optional &other) {
    if (other.engaged_) {
      emplace(*other);
    }
  }

  optional(optional &&other) {
    if (other.engaged_) {
      emplace(static_cast<T &&>(*other));
    }
  }

  ~optional() { destroy(); }

  optional &operator=(const optional &other) {
    if (this == &other) {
      return *this;
    }

    if (engaged_ && other.engaged_) {
      **this = *other;
    } else if (other.engaged_) {
      emplace(*other);
    } else {
      destroy();
    }

    return *this;
  }

  optional &operator=(optional &&other) {
    if (this == &other) {
      return *this;
    }

    if (engaged_ && other.engaged_) {
      **this = static_cast<T &&>(*other);
    } else if (other.engaged_) {
      emplace(static_cast<T &&>(*other));
    } else {
      destroy();
    }

    return *this;
  }

  bool has_value() const noexcept { return engaged_; }

  explicit operator bool() const noexcept { return engaged_; }

  T &value() { return *ptr(); }
  const T &value() const { return *ptr(); }

  T &operator*() { return *ptr(); }
  const T &operator*() const { return *ptr(); }

  T *operator->() { return ptr(); }
  const T *operator->() const { return ptr(); }

  template <class... Args> T &emplace(Args &&...args) {
    destroy();

    T *object = ::new (placement_at{storage_}) T(static_cast<Args &&>(args)...);

    engaged_ = true;
    return *object;
  }

private:
  alignas(T) unsigned char storage_[sizeof(T)];
  bool engaged_ = false;

  /*
  TODO: replace trap compiler macros with a more standardized fault mechanism
  */

  T *ptr() noexcept {
    if (!engaged_) {
      __builtin_trap();
    }

    return __builtin_launder(reinterpret_cast<T *>(storage_));
  }

  const T *ptr() const noexcept {
    if (!engaged_) {
      __builtin_trap();
    }

    return __builtin_launder(reinterpret_cast<const T *>(storage_));
  }

  void destroy() noexcept {
    if (engaged_) {
      ptr()->~T();
      engaged_ = false;
    }
  }
};

} // namespace core