#pragma once

#include "core/optional.hpp"
#include "core/span.hpp"
#include <stddef.h>
#include <stdint.h>

namespace fdt {

using byteslice = core::span<const uint8_t>;

class PropertyView {
  byteslice name_;
  byteslice value_;

public:
  PropertyView(byteslice name, byteslice value) : name_(name), value_(value) {}

  byteslice name() const { return name_; }
  byteslice value() const { return value_; }

  core::optional<uint32_t> as_u32() const;

  // Decode exactly one NUL-terminated string.
  // The returned view excludes the terminator.
  core::optional<byteslice> as_string() const;
};

class DtbView {
  byteslice structure_;
  byteslice strings_;
  const char *error_ = nullptr;

  bool fail(const char *message);

public:
  bool open(byteslice memory);

  byteslice structure() const { return structure_; }
  byteslice strings() const { return strings_; }
  const char *error() const { return error_; }
};

enum class TokenKind : uint32_t {
  BeginNode = 1,
  EndNode = 2,
  Property = 3,
  Nop = 4,
  End = 9
};

class TokenCursor {
  byteslice structure_;
  byteslice strings_;

  size_t position_ = 0;
  size_t depth_ = 0;
  bool root_seen_ = false;
  bool finished_ = false;
  const char *error_ = nullptr;

  TokenKind kind_ = TokenKind::Nop;
  byteslice node_name_;
  PropertyView property_{byteslice{}, byteslice{}};

  bool fail(const char *message);
  bool read_word(uint32_t &out);
  bool align_position();

public:
  explicit TokenCursor(const DtbView &tree)
      : structure_(tree.structure()), strings_(tree.strings()) {}

  TokenKind kind() const { return kind_; }
  byteslice node_name() const { return node_name_; }
  const PropertyView &property() const { return property_; }
  const char *error() const { return error_; }

  bool next();
};

} // namespace fdt