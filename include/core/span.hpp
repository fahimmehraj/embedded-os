#pragma once

#include "optional.hpp"
#include <stddef.h>

namespace core {

template <class T> class span {
public:
  constexpr span() noexcept = default;

  template <class U>
    requires requires(U (*p)[]) { static_cast<T(*)[]>(p); }
  constexpr span(U *data, size_t count) noexcept : data_(data), size_(count) {}

  // Precondition: count == 0.
  constexpr span(decltype(nullptr), size_t count) noexcept
      : data_(nullptr), size_(count) {}

  template <class U, size_t N>
    requires requires(U (*p)[]) { static_cast<T(*)[]>(p); }
  constexpr span(U (&array)[N]) noexcept : data_(array), size_(N) {}

  template <class U>
    requires requires(U (*p)[]) { static_cast<T(*)[]>(p); }
  constexpr span(span<U> other) noexcept
      : data_(other.data()), size_(other.size()) {}

  constexpr T *data() const noexcept { return data_; }

  constexpr size_t size() const noexcept { return size_; }

  constexpr bool empty() const noexcept { return size_ == 0; }

  // Precondition: index < size().
  constexpr T &operator[](size_t index) const noexcept { return data_[index]; }

  constexpr T *begin() const noexcept { return data_; }

  constexpr T *end() const noexcept {
    // Avoid pointer arithmetic on nullptr for a default-empty span.
    return size_ == 0 ? data_ : data_ + size_;
  }

  optional<span<T>> subspan(size_t offset, size_t count) const noexcept;
  optional<span<T>> subspan(size_t offset) const noexcept;

private:
  T *data_ = nullptr;
  size_t size_ = 0;
};

template <class T>
optional<span<T>> span<T>::subspan(size_t offset, size_t count) const noexcept {
  if (offset > size_ || count > size_ - offset) {
    return nullopt;
  }

  T *start = offset == 0 ? data_ : data_ + offset;
  return span<T>{start, count};
}

template <class T>
optional<span<T>> span<T>::subspan(size_t offset) const noexcept {
  if (offset > size_) {
    return nullopt;
  }

  return subspan(offset, size_ - offset);
}

// Deduction guides: infer T from a pointer or array.
template <class T> span(T *, size_t) -> span<T>;

template <class T, size_t N> span(T (&)[N]) -> span<T>;

} // namespace core