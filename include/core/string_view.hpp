#pragma once

#include "optional.hpp"
#include <stddef.h>

namespace core {

class string_view {
    const char* data_ = nullptr;
    size_t size_ = 0;

    static constexpr size_t length(const char* text) noexcept {
        size_t result = 0;
        while (text[result] != '\0')
            ++result;
        return result;
    }

public:
    static constexpr size_t npos = static_cast<size_t>(-1);

    constexpr string_view() noexcept = default;

    // ub if text is not null-terminated
    constexpr string_view(const char* text) noexcept
        : data_(text), size_(length(text)) {}

    // does not require a terminator.
    // nullptr is permitted only when size == 0.
    constexpr string_view(const char* data, size_t size) noexcept
        : data_(data), size_(size) {}

    constexpr const char* data() const noexcept { return data_; }
    constexpr size_t size() const noexcept { return size_; }
    constexpr bool empty() const noexcept { return size_ == 0; }

    // Precondition: index < size().
    constexpr const char& operator[](size_t index) const noexcept {
        return data_[index];
    }

    constexpr const char* begin() const noexcept {
        return data_;
    }

    constexpr const char* end() const noexcept {
        return size_ == 0 ? data_ : data_ + size_;
    }

    // ub if count > size().
    constexpr void remove_prefix(size_t count) noexcept {
        if (count != 0)
            data_ += count;
        size_ -= count;
    }

    constexpr void remove_suffix(size_t count) noexcept {
        size_ -= count;
    }

    constexpr bool starts_with(string_view prefix) const noexcept {
        if (prefix.size_ > size_)
            return false;

        for (size_t i = 0; i < prefix.size_; ++i) {
            if (data_[i] != prefix.data_[i])
                return false;
        }

        return true;
    }

    constexpr bool ends_with(string_view suffix) const noexcept {
        if (suffix.size_ > size_)
            return false;

        const size_t offset = size_ - suffix.size_;

        for (size_t i = 0; i < suffix.size_; ++i) {
            if (data_[offset + i] != suffix.data_[i])
                return false;
        }

        return true;
    }

    constexpr size_t find(char value, size_t position = 0) const noexcept {
        for (size_t i = position; i < size_; ++i) {
            if (data_[i] == value)
                return i;
        }

        return npos;
    }

    constexpr size_t find(
        string_view needle,
        size_t position = 0) const noexcept
    {
        if (position > size_ || needle.size_ > size_ - position)
            return npos;

        if (needle.empty())
            return position;

        const size_t last = size_ - needle.size_;

        for (size_t i = position; i <= last; ++i) {
            size_t j = 0;

            while (j < needle.size_ && data_[i + j] == needle.data_[j])
                ++j;

            if (j == needle.size_)
                return i;
        }

        return npos;
    }

    constexpr bool contains(char value) const noexcept {
        return find(value) != npos;
    }

    constexpr bool contains(string_view needle) const noexcept {
        return find(needle) != npos;
    }

    optional<string_view> substr(
        size_t position = 0,
        size_t count = npos) const;

    friend constexpr bool operator==(
        string_view a,
        string_view b) noexcept
    {
        if (a.size_ != b.size_)
            return false;

        for (size_t i = 0; i < a.size_; ++i) {
            if (a.data_[i] != b.data_[i])
                return false;
        }

        return true;
    }
};

inline optional<string_view> string_view::substr(
    size_t position,
    size_t count) const
{
    if (position > size_)
        return nullopt;

    const size_t remaining = size_ - position;
    if (count > remaining)
        count = remaining;

    const char* start = position == 0 ? data_ : data_ + position;
    return string_view{start, count};
}

} // namespace core