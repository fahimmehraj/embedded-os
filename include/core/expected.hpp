#pragma once

#include "optional.hpp"

namespace core {

struct unexpect_t {};
inline constexpr unexpect_t unexpect{};

template <class E> struct unexpected {
  E error;
};
template <class E> unexpected(E) -> unexpected<E>;

template <class T, class E> class [[nodiscard]] expected {
  union {
    T value_;
    E error_;
  };
  bool has_value_;

public:
  using value_type = T;
  using error_type = E;

  expected() : value_(), has_value_(true) {}
  expected(const T &value) : value_(value), has_value_(true) {}
  expected(T &&value) : value_(static_cast<T &&>(value)), has_value_(true) {}

  template <class... Args>
  explicit expected(in_place_t, Args &&...args)
      : value_(static_cast<Args &&>(args)...), has_value_(true) {}

  expected(const unexpected<E> &error)
      : error_(error.error), has_value_(false) {}
  expected(unexpected<E> &&error)
      : error_(static_cast<E &&>(error.error)), has_value_(false) {}

  template <class... Args>
  explicit expected(unexpect_t, Args &&...args)
      : error_(static_cast<Args &&>(args)...), has_value_(false) {}

  expected(const expected &other) { construct_from(other); }

  expected(expected &&other) {
    construct_from(static_cast<expected &&>(other));
  }

  ~expected() { destroy(); }

  // Assignment replaces the active object, just as optional::emplace does.
  expected &operator=(const expected &other) {
    if (this != &other) {
      destroy();
      construct_from(other);
    }
    return *this;
  }

  expected &operator=(expected &&other) {
    if (this != &other) {
      destroy();
      construct_from(static_cast<expected &&>(other));
    }
    return *this;
  }

  bool has_value() const noexcept { return has_value_; }
  explicit operator bool() const noexcept { return has_value_; }

  template <class Self>
  decltype(auto) value(this Self &&self, const char *file = __builtin_FILE(),
                       const char *function = __builtin_FUNCTION(),
                       unsigned line = __builtin_LINE()) {
    if (!self.has_value_)
      panic("expected has no value", file, function, line);
    return (static_cast<Self &&>(self).value_);
  }

  template <class Self>
  decltype(auto) error(this Self &&self, const char *file = __builtin_FILE(),
                       const char *function = __builtin_FUNCTION(),
                       unsigned line = __builtin_LINE()) {
    if (self.has_value_)
      panic("expected has no error", file, function, line);
    return (static_cast<Self &&>(self).error_);
  }

  template <class Self> decltype(auto) operator*(this Self &&self) {
    return static_cast<Self &&>(self).value();
  }
  T *operator->() { return __builtin_addressof(value()); }
  const T *operator->() const { return __builtin_addressof(value()); }

  // Keep the value as an optional, explicitly discarding error information.
  optional<T> ok() const & {
    if (has_value_)
      return optional<T>{in_place, value_};
    return nullopt;
  }

  optional<T> ok() && {
    if (has_value_)
      return optional<T>{in_place, static_cast<T &&>(value_)};
    return nullopt;
  }

  // Fallback expressions are evaluated before the call. Returned views still
  // borrow their backing storage; value_or does not extend its lifetime.
  template <class U = T> T value_or(U &&fallback) const & {
    if (has_value())
      return **this;
    return static_cast<T>(static_cast<U &&>(fallback));
  }

  template <class U = T> T value_or(U &&fallback) && {
    if (has_value())
      return *static_cast<expected &&>(*this);
    return static_cast<T>(static_cast<U &&>(fallback));
  }

  template <class G = E> E error_or(G &&fallback) const & {
    if (!has_value())
      return error();
    return static_cast<E>(static_cast<G &&>(fallback));
  }

  template <class G = E> E error_or(G &&fallback) && {
    if (!has_value())
      return static_cast<expected &&>(*this).error();
    return static_cast<E>(static_cast<G &&>(fallback));
  }

  template <class Self, class F> auto transform(this Self &&self, F &&f) {
    using U = decltype(static_cast<F &&>(f)(*static_cast<Self &&>(self)));
    if (!self)
      return expected<U, E>{unexpect, static_cast<Self &&>(self).error()};
    if constexpr (__is_void(U)) {
      static_cast<F &&>(f)(*static_cast<Self &&>(self));
      return expected<void, E>{};
    } else {
      return expected<U, E>{in_place,
                            static_cast<F &&>(f)(*static_cast<Self &&>(self))};
    }
  }

  template <class Self, class F> auto and_then(this Self &&self, F &&f) {
    using R = decltype(static_cast<F &&>(f)(*static_cast<Self &&>(self)));
    static_assert(__is_same(R, expected<typename R::value_type, E>),
                  "and_then must return expected<U, E>");
    if (self)
      return static_cast<F &&>(f)(*static_cast<Self &&>(self));
    return R{unexpect, static_cast<Self &&>(self).error()};
  }

  template <class Self, class F> auto or_else(this Self &&self, F &&f) {
    using R =
        decltype(static_cast<F &&>(f)(static_cast<Self &&>(self).error()));
    static_assert(__is_same(R, expected<T, typename R::error_type>),
                  "or_else must return expected<T, G>");
    if (self)
      return R{in_place, *static_cast<Self &&>(self)};
    return static_cast<F &&>(f)(static_cast<Self &&>(self).error());
  }

  template <class Self, class F> auto transform_error(this Self &&self, F &&f) {
    using G =
        decltype(static_cast<F &&>(f)(static_cast<Self &&>(self).error()));
    if (self)
      return expected<T, G>{in_place, *static_cast<Self &&>(self)};
    return expected<T, G>{
        unexpect, static_cast<F &&>(f)(static_cast<Self &&>(self).error())};
  }

private:
  // Used by copy/move construction and assignment; only one member is alive.
  template <class Other> void construct_from(Other &&other) {
    has_value_ = other.has_value_;
    if (has_value_)
      ::new (placement_at{__builtin_addressof(value_)})
          T(*static_cast<Other &&>(other));
    else
      ::new (placement_at{__builtin_addressof(error_)})
          E(static_cast<Other &&>(other).error());
  }

  void destroy() noexcept {
    if (has_value_)
      value_.~T();
    else
      error_.~E();
  }
};

// A void success needs no payload; optional already handles the error lifetime.
template <class E> class [[nodiscard]] expected<void, E> {
  optional<E> error_;

public:
  using value_type = void;
  using error_type = E;

  expected() = default;
  explicit expected(in_place_t) {}
  expected(const unexpected<E> &error) : error_(error.error) {}
  expected(unexpected<E> &&error) : error_(static_cast<E &&>(error.error)) {}

  template <class... Args>
  explicit expected(unexpect_t, Args &&...args)
      : error_(in_place, static_cast<Args &&>(args)...) {}

  bool has_value() const noexcept { return !error_; }
  explicit operator bool() const noexcept { return has_value(); }

  void value(const char *file = __builtin_FILE(),
             const char *function = __builtin_FUNCTION(),
             unsigned line = __builtin_LINE()) const {
    if (error_)
      panic("expected has no value", file, function, line);
  }
  void operator*() const { value(); }

  template <class Self>
  decltype(auto) error(this Self &&self, const char *file = __builtin_FILE(),
                       const char *function = __builtin_FUNCTION(),
                       unsigned line = __builtin_LINE()) {
    if (!self.error_)
      panic("expected has no error", file, function, line);
    return *static_cast<Self &&>(self).error_;
  }

  // error_or has the same eager fallback and borrowing rules as value_or.
  template <class G = E> E error_or(G &&fallback) const & {
    return error_.value_or(static_cast<G &&>(fallback));
  }

  template <class G = E> E error_or(G &&fallback) && {
    return static_cast<optional<E> &&>(error_).value_or(
        static_cast<G &&>(fallback));
  }

  template <class Self, class F> auto transform(this Self &&self, F &&f) {
    using U = decltype(static_cast<F &&>(f)());
    if (!self)
      return expected<U, E>{unexpect, static_cast<Self &&>(self).error()};
    if constexpr (__is_void(U)) {
      static_cast<F &&>(f)();
      return expected<void, E>{};
    } else {
      return expected<U, E>{in_place, static_cast<F &&>(f)()};
    }
  }

  template <class Self, class F> auto and_then(this Self &&self, F &&f) {
    using R = decltype(static_cast<F &&>(f)());
    static_assert(__is_same(R, expected<typename R::value_type, E>),
                  "and_then must return expected<U, E>");
    if (self)
      return static_cast<F &&>(f)();
    return R{unexpect, static_cast<Self &&>(self).error()};
  }

  template <class Self, class F> auto or_else(this Self &&self, F &&f) {
    using R =
        decltype(static_cast<F &&>(f)(static_cast<Self &&>(self).error()));
    static_assert(__is_same(R, expected<void, typename R::error_type>),
                  "or_else must return expected<void, G>");
    if (self)
      return R{};
    return static_cast<F &&>(f)(static_cast<Self &&>(self).error());
  }

  template <class Self, class F> auto transform_error(this Self &&self, F &&f) {
    using G =
        decltype(static_cast<F &&>(f)(static_cast<Self &&>(self).error()));
    if (self)
      return expected<void, G>{};
    return expected<void, G>{
        unexpect, static_cast<F &&>(f)(static_cast<Self &&>(self).error())};
  }
};

} // namespace core
