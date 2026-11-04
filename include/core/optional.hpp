#pragma once

#include "construction.hpp"
#include "panic.hpp"

namespace core {

struct nullopt_t {};
inline constexpr nullopt_t nullopt{};

template <class T> class optional {
public:
  using value_type = T;

  optional() noexcept {}
  optional(nullopt_t) noexcept {}

  optional(const T &value) { emplace(value); }

  optional(T &&value) { emplace(static_cast<T &&>(value)); }

  template <class... Args> explicit optional(in_place_t, Args &&...args) {
    emplace(static_cast<Args &&>(args)...);
  }

  optional(const optional &other) {
    if (other.engaged_)
      emplace(*other);
  }

  optional(optional &&other) {
    if (other.engaged_)
      emplace(*static_cast<optional &&>(other));
  }

  ~optional() { destroy(); }

  optional &operator=(const optional &other) {
    if (this == &other)
      return *this;

    if (engaged_ && other.engaged_)
      **this = *other;
    else if (other.engaged_)
      emplace(*other);
    else
      destroy();

    return *this;
  }

  optional &operator=(optional &&other) {
    if (this == &other)
      return *this;

    if (engaged_ && other.engaged_)
      **this = *static_cast<optional &&>(other);
    else if (other.engaged_)
      emplace(*static_cast<optional &&>(other));
    else
      destroy();

    return *this;
  }

  bool has_value() const noexcept { return engaged_; }
  explicit operator bool() const noexcept { return engaged_; }

  T &value(const char *file = __builtin_FILE(),
           const char *function = __builtin_FUNCTION(),
           unsigned line = __builtin_LINE()) & {
    return static_cast<T &>(*ptr(file, function, line));
  }

  const T &value(const char *file = __builtin_FILE(),
                 const char *function = __builtin_FUNCTION(),
                 unsigned line = __builtin_LINE()) const & {
    return static_cast<const T &>(*ptr(file, function, line));
  }

  T &&value(const char *file = __builtin_FILE(),
            const char *function = __builtin_FUNCTION(),
            unsigned line = __builtin_LINE()) && {
    return static_cast<T &&>(*ptr(file, function, line));
  }

  const T &&value(const char *file = __builtin_FILE(),
                  const char *function = __builtin_FUNCTION(),
                  unsigned line = __builtin_LINE()) const && {
    return static_cast<const T &&>(*ptr(file, function, line));
  }

  T &operator*() & { return *ptr(); }
  const T &operator*() const & { return *ptr(); }
  T &&operator*() && { return static_cast<T &&>(*ptr()); }
  const T &&operator*() const && { return static_cast<const T &&>(*ptr()); }

  T *operator->() { return ptr(); }
  const T *operator->() const { return ptr(); }

  // Fallback expressions are evaluated before the call. Returned views still
  // borrow their backing storage; value_or does not extend its lifetime.
  template <class U = T> T value_or(U &&fallback) const & {
    if (has_value())
      return **this;
    return static_cast<T>(static_cast<U &&>(fallback));
  }

  template <class U = T> T value_or(U &&fallback) && {
    if (has_value())
      return *static_cast<optional &&>(*this);
    return static_cast<T>(static_cast<U &&>(fallback));
  }

  template <class... Args> T &emplace(Args &&...args) {
    destroy();
    T *object = ::new (placement_at{storage_}) T(static_cast<Args &&>(args)...);
    engaged_ = true;
    return *object;
  }

  template <class Self, class F> auto transform(this Self &&self, F &&f) {
    using U = __remove_cvref(decltype(static_cast<F &&>(f)(
        *static_cast<Self &&>(self))));
    static_assert(__is_object(U), "transform must return an object value");
    if (self)
      return optional<U>{in_place,
                         static_cast<F &&>(f)(*static_cast<Self &&>(self))};
    return optional<U>{nullopt};
  }

  template <class Self, class F> auto and_then(this Self &&self, F &&f) {
    using R = decltype(static_cast<F &&>(f)(*static_cast<Self &&>(self)));
    static_assert(__is_same(R, optional<typename R::value_type>),
                  "and_then must return optional<U>");
    if (self)
      return static_cast<F &&>(f)(*static_cast<Self &&>(self));
    return R{nullopt};
  }

  template <class Self, class F> optional or_else(this Self &&self, F &&f) {
    static_assert(__is_same(decltype(static_cast<F &&>(f)()), optional),
                  "or_else must return the same optional type");
    if (self)
      return optional{in_place, *static_cast<Self &&>(self)};
    return static_cast<F &&>(f)();
  }

private:
  alignas(T) unsigned char storage_[sizeof(T)];
  bool engaged_ = false;

  T *ptr(const char *file = __builtin_FILE(),
         const char *function = __builtin_FUNCTION(),
         unsigned line = __builtin_LINE()) noexcept {
    if (!engaged_)
      panic("empty optional access", file, function, line);
    return __builtin_launder(reinterpret_cast<T *>(storage_));
  }

  const T *ptr(const char *file = __builtin_FILE(),
               const char *function = __builtin_FUNCTION(),
               unsigned line = __builtin_LINE()) const noexcept {
    if (!engaged_)
      panic("empty optional access", file, function, line);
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
