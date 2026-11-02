#include "fdt/device_tree.hpp"
#include "core/pair.hpp"

namespace fdt {
namespace {

uint32_t read_be32(const uint8_t *p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) |
         (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

// first: text excluding its terminator.
// second: offset immediately after the terminator.
core::optional<core::pair<byteslice, size_t>> read_text(byteslice bytes,
                                                        size_t offset) {
  size_t end = offset;

  while (end < bytes.size() && bytes[end] != 0)
    ++end;

  if (end >= bytes.size())
    return core::nullopt;

  // The scan above establishes that this subspan is in bounds.
  auto text = bytes.subspan(offset, end - offset).value();
  return core::pair{text, end + 1};
}

class HeaderView {
  byteslice bytes_;

  uint32_t word(size_t offset) const {
    return read_be32(bytes_.data() + offset);
  }

public:
  explicit HeaderView(byteslice bytes) : bytes_(bytes) {}

  bool readable() const { return bytes_.size() >= 40; }

  uint32_t magic() const { return word(0); }
  uint32_t total_size() const { return word(4); }
  uint32_t structure_offset() const { return word(8); }
  uint32_t strings_offset() const { return word(12); }
  uint32_t version() const { return word(20); }
  uint32_t compatible_version() const { return word(24); }
  uint32_t strings_size() const { return word(32); }
  uint32_t structure_size() const { return word(36); }
};

} // namespace

core::optional<uint32_t> PropertyView::as_u32() const {
  if (value_.size() != 4)
    return core::nullopt;

  return read_be32(value_.data());
}

core::optional<byteslice> PropertyView::as_string() const {
  auto text = read_text(value_, 0);

  if (!text || text->second != value_.size())
    return core::nullopt;

  return text->first;
}

bool DtbView::fail(const char *message) {
  error_ = message;
  return false;
}

bool DtbView::open(byteslice memory) {
  error_ = nullptr;
  structure_ = byteslice{};
  strings_ = byteslice{};

  HeaderView header{memory};
  if (!header.readable())
    return fail("truncated DTB header");

  if (header.magic() != 0xd00dfeed)
    return fail("invalid DTB magic");

  if (header.version() < 17 || header.compatible_version() > 17)
    return fail("unsupported DTB version");

  const size_t total = header.total_size();
  if (total < 40 || total > memory.size())
    return fail("DTB exceeds available memory range");

  auto blob = memory.subspan(0, total);
  if (!blob)
    return fail("invalid DTB range");

  const size_t structure_offset = header.structure_offset();
  const size_t strings_offset = header.strings_offset();

  if (structure_offset < 40 || strings_offset < 40)
    return fail("DTB block overlaps header");

  if ((structure_offset & 3) != 0)
    return fail("unaligned structure block");

  auto structure = blob->subspan(structure_offset, header.structure_size());
  if (!structure)
    return fail("structure block outside DTB");

  auto strings = blob->subspan(strings_offset, header.strings_size());
  if (!strings)
    return fail("strings block outside DTB");

  if (structure->size() < 4)
    return fail("structure block too short");

  if (!strings->empty() &&
      structure_offset < strings_offset + strings->size() &&
      strings_offset < structure_offset + structure->size())
    return fail("DTB blocks overlap");

  structure_ = *structure;
  strings_ = *strings;
  return true;
}

bool TokenCursor::fail(const char *message) {
  error_ = message;
  return false;
}

bool TokenCursor::read_word(uint32_t &out) {
  auto bytes = structure_.subspan(position_, 4);
  if (!bytes)
    return fail("truncated token or property metadata");

  out = read_be32(bytes->data());
  position_ += 4;
  return true;
}

bool TokenCursor::align_position() {
  const size_t padding = (4 - (position_ & 3)) & 3;

  if (!structure_.subspan(position_, padding))
    return fail("padding extends outside structure block");

  position_ += padding;
  return true;
}

bool TokenCursor::next() {
  if (finished_ || error_ != nullptr)
    return false;

  if (position_ == structure_.size())
    return fail("missing FDT_END");

  uint32_t token;
  if (!read_word(token))
    return false;

  kind_ = static_cast<TokenKind>(token);

  switch (kind_) {
  case TokenKind::BeginNode: {
    if (depth_ == 0 && root_seen_)
      return fail("multiple root nodes");

    auto name = read_text(structure_, position_);
    if (!name)
      return fail("unterminated node name");

    node_name_ = name->first;
    position_ = name->second;

    if (!align_position())
      return false;

    if (depth_ == 0) {
      if (!node_name_.empty())
        return fail("root node name is not empty");

      root_seen_ = true;
    }

    ++depth_;
    return true;
  }

  case TokenKind::Property: {
    if (depth_ == 0)
      return fail("property outside a node");

    uint32_t length;
    uint32_t name_offset;
    if (!read_word(length) || !read_word(name_offset))
      return false;

    auto value = structure_.subspan(position_, length);
    if (!value)
      return fail("property value outside structure block");

    auto name = read_text(strings_, name_offset);
    if (!name)
      return fail("invalid property name");

    position_ += length;
    if (!align_position())
      return false;

    property_ = PropertyView{name->first, *value};
    return true;
  }

  case TokenKind::EndNode:
    if (depth_ == 0)
      return fail("unmatched FDT_END_NODE");

    --depth_;
    return true;

  case TokenKind::Nop:
    return true;

  case TokenKind::End:
    if (!root_seen_ || depth_ != 0)
      return fail("FDT_END before root node closes");

    if (position_ != structure_.size())
      return fail("data follows FDT_END");

    finished_ = true;
    return true;

  default:
    return fail("unknown token");
  }
}

} // namespace fdt