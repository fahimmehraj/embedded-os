#pragma once

namespace core {

template <class T1, class T2> struct pair {
  T1 first;
  T2 second;

  constexpr pair() : first(), second() {}

  template <class U1 = T1, class U2 = T2>
  constexpr pair(U1 &&a, U2 &&b)
      : first(static_cast<U1 &&>(a)), second(static_cast<U2 &&>(b)) {}

  pair(const pair &) = default;
  pair(pair &&) = default;

  pair &operator=(const pair &) = default;
  pair &operator=(pair &&) = default;

  template <class U1, class U2>
  constexpr pair(const pair<U1, U2> &other)
      : first(other.first), second(other.second) {}

  template <class U1, class U2>
  constexpr pair(pair<U1, U2> &&other)
      : first(static_cast<U1 &&>(other.first)),
        second(static_cast<U2 &&>(other.second)) {}
};

// Infer value types; array arguments decay to pointers.
template <class T1, class T2> pair(T1, T2) -> pair<T1, T2>;

template <class T1, class T2, class U1, class U2>
constexpr bool operator==(const pair<T1, T2> &a, const pair<U1, U2> &b) {
  return a.first == b.first && a.second == b.second;
}

} // namespace core