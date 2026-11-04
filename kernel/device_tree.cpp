#include "fdt/device_tree.hpp"
#include "core/pair.hpp"

namespace fdt {
namespace {

uint32_t read_be32(const uint8_t *p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) |
         (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

uint64_t read_be64(const uint8_t *p) {
  return (uint64_t(read_be32(p)) << 32) | read_be32(p + 4);
}

String from_cstr(const char *text) {
  if (text == nullptr)
    return {};

  size_t length = 0;
  while (text[length] != '\0')
    ++length;

  return String{text, length};
}

bool equal(String a, String b) {
  if (a.size() != b.size())
    return false;

  for (size_t i = 0; i < a.size(); ++i) {
    if (a[i] != b[i])
      return false;
  }

  return true;
}

bool name_matches(String actual, String requested) {
  for (char c : requested) {
    if (c == '@')
      return equal(actual, requested);
  }

  size_t base_length = 0;
  while (base_length < actual.size() && actual[base_length] != '@')
    ++base_length;

  return equal(String{actual.data(), base_length}, requested);
}

bool in_range(size_t total, size_t offset, size_t length) {
  return offset <= total && length <= total - offset;
}

// Both ranges must already have bounded endpoints.
bool overlaps(size_t a, size_t a_size, size_t b, size_t b_size) {
  return a_size != 0 && b_size != 0 && a < b + b_size && b < a + a_size;
}

core::unexpected<Error> failure(const char *message) {
  return core::unexpected{Error{message}};
}

core::expected<core::pair<String, size_t>, Error>
read_string(byteslice bytes, size_t offset, const char *message) {
  if (offset >= bytes.size())
    return failure(message);

  size_t end = offset;
  while (end < bytes.size() && bytes[end] != 0)
    ++end;

  if (end == bytes.size())
    return failure(message);

  return core::pair{
      String{reinterpret_cast<const char *>(bytes.data() + offset),
             end - offset},
      end + 1};
}

// Ranges only traverse trees already validated by create(). Mutation of the
// backing bytes violates that contract; do not silently treat it as exhaustion.
bool next_validated(TokenCursor &cursor) {
  auto step = cursor.next();
  if (!step)
    core::panic(step.error().message);
  return *step;
}

// The cursor is positioned immediately after a BeginNode payload.
bool skip_subtree(TokenCursor &cursor) {
  size_t depth = 1;

  while (next_validated(cursor)) {
    switch (cursor.kind()) {
    case TokenKind::BeginNode:
      ++depth;
      break;

    case TokenKind::EndNode:
      if (--depth == 0)
        return true;
      break;

    case TokenKind::End:
      return false;

    default:
      break;
    }
  }

  return false;
}

} // namespace

// ----- Context-free value decoding -----

core::expected<uint32_t, Error>
ValueDecoder<uint32_t>::decode(byteslice bytes) {
  if (bytes.size() != 4)
    return failure("property is not one 32-bit value");

  return read_be32(bytes.data());
}

core::expected<uint64_t, Error>
ValueDecoder<uint64_t>::decode(byteslice bytes) {
  if (bytes.size() != 8)
    return failure("property is not one 64-bit value");

  return read_be64(bytes.data());
}

core::expected<uint64_t, Error>
ValueDecoder<uint64_t>::decode_cells(byteslice bytes) {
  if ((bytes.size() & 3) != 0)
    return failure("cell value is malformed or overflows the destination");

  uint64_t value = 0;

  for (size_t offset = 0; offset < bytes.size(); offset += 4) {
    if (value > 0xffffffffULL)
      return failure("cell value is malformed or overflows the destination");

    value = (value << 32) | read_be32(bytes.data() + offset);
  }

  return value;
}

core::expected<uint32_t, Error>
ValueDecoder<uint32_t>::decode_cells(byteslice bytes) {
  return ValueDecoder<uint64_t>::decode_cells(bytes).and_then(
      [](uint64_t value) -> core::expected<uint32_t, Error> {
        if (value > 0xffffffffULL)
          return failure("cell value overflows uint32_t");
        return static_cast<uint32_t>(value);
      });
}

core::expected<String, Error> ValueDecoder<String>::decode(byteslice bytes) {
  if (bytes.empty() || bytes[bytes.size() - 1] != 0)
    return failure("property is not one terminated string");

  for (size_t i = 0; i + 1 < bytes.size(); ++i) {
    if (bytes[i] == 0)
      return failure("property is not one terminated string");
  }

  return String{reinterpret_cast<const char *>(bytes.data()), bytes.size() - 1};
}

core::expected<StringList, Error>
ValueDecoder<StringList>::decode(byteslice bytes) {
  if (!bytes.empty() && bytes[bytes.size() - 1] != 0)
    return failure("unterminated string list");

  return StringList{bytes};
}

core::expected<Cells, Error> ValueDecoder<Cells>::decode(byteslice bytes) {
  if ((bytes.size() & 3) != 0)
    return failure("property is not a whole number of cells");

  return Cells{bytes};
}

// ----- Cell and string-list iteration -----

uint32_t Cells::operator[](size_t index) const {
  return read_be32(bytes_.data() + index * 4);
}

uint32_t Cells::Iterator::operator*() const {
  return read_be32(data_ + index_ * 4);
}

String StringList::Iterator::operator*() const {
  size_t end = position_;
  while (bytes_[end] != 0)
    ++end;

  return String{reinterpret_cast<const char *>(bytes_.data() + position_),
                end - position_};
}

StringList::Iterator &StringList::Iterator::operator++() {
  while (bytes_[position_] != 0)
    ++position_;

  ++position_;
  return *this;
}

bool StringList::contains(String text) const {
  for (auto entry : *this) {
    if (equal(entry, text))
      return true;
  }

  return false;
}

bool StringList::contains(const char *text) const {
  return contains(from_cstr(text));
}

// ----- reg decoding -----

core::expected<Reg, Error> Reg::parse(byteslice bytes, uint32_t address_cells,
                                      uint32_t size_cells) {
  size_t address_bytes;
  size_t length_bytes;
  size_t total_bytes;
  if (__builtin_mul_overflow(size_t(address_cells), size_t(4),
                             &address_bytes) ||
      __builtin_mul_overflow(size_t(size_cells), size_t(4), &length_bytes))
    return failure("reg cell counts overflow size_t");

  if (__builtin_add_overflow(address_bytes, length_bytes, &total_bytes))
    return failure("reg entry width overflows size_t");

  const size_t stride = total_bytes;

  if (stride == 0) {
    if (!bytes.empty())
      return failure("nonempty reg has zero-width entries");
  } else if (bytes.size() % stride != 0) {
    return failure("reg contains an incomplete entry");
  }

  return Reg{bytes, address_bytes, length_bytes};
}

RegEntry Reg::Iterator::operator*() const {
  Cells address{byteslice{bytes_.data() + position_, address_bytes_}};

  if (length_bytes_ == 0)
    return RegEntry{address, core::nullopt};

  Cells length{
      byteslice{bytes_.data() + position_ + address_bytes_, length_bytes_}};

  return RegEntry{address, core::optional<Cells>{length}};
}

// ----- Structural cursor -----

TokenCursor::TokenCursor(const Dtb &tree, size_t offset)
    : structure_(tree.structure()), strings_(tree.strings()),
      position_(offset) {}

core::unexpected<Error> TokenCursor::fail(const char *message) {
  error_ = Error{message};
  return failure(message);
}

core::expected<uint32_t, Error> TokenCursor::read_word() {
  if (!in_range(structure_.size(), position_, 4))
    return fail("truncated token or property metadata");

  uint32_t word = read_be32(structure_.data() + position_);
  position_ += 4;
  return word;
}

core::expected<void, Error> TokenCursor::align_position() {
  const size_t padding = (4 - (position_ & 3)) & 3;

  if (!in_range(structure_.size(), position_, padding))
    return fail("padding extends outside structure block");

  position_ += padding;
  return {};
}

core::expected<bool, Error> TokenCursor::next() {
  if (error_)
    return core::unexpected{*error_};
  if (finished_)
    return false;

  offset_ = position_;
  auto token = read_word();
  if (!token)
    return core::unexpected{token.error()};

  kind_ = static_cast<TokenKind>(*token);

  switch (kind_) {
  case TokenKind::BeginNode: {
    auto name = read_string(structure_, position_, "unterminated node name");
    if (!name)
      return fail(name.error().message);

    node_name_ = name->first;
    position_ = name->second;
    return align_position().transform([] { return true; });
  }

  case TokenKind::Property: {
    auto length = read_word();
    if (!length)
      return core::unexpected{length.error()};
    auto name_offset = read_word();
    if (!name_offset)
      return core::unexpected{name_offset.error()};

    if (!in_range(structure_.size(), position_, *length))
      return fail("property value outside structure block");

    auto name = read_string(strings_, *name_offset, "invalid property name");
    if (!name)
      return fail(name.error().message);

    property_ = Property{name->first,
                         byteslice{structure_.data() + position_, *length}};

    position_ += *length;
    return align_position().transform([] { return true; });
  }

  case TokenKind::EndNode:
  case TokenKind::Nop:
    return true;

  case TokenKind::End:
    finished_ = true;
    return true;

  default:
    return fail("unknown structure token");
  }
}

// ----- DTB opening and structural validation -----

core::expected<Dtb, Error> Dtb::create(byteslice memory) {
  if (memory.data() == nullptr || memory.size() < 40)
    return failure("truncated DTB header");

  const uint8_t *header = memory.data();

  if (read_be32(header) != 0xd00dfeed)
    return failure("invalid DTB magic");

  const size_t total = read_be32(header + 4);
  const size_t structure_offset = read_be32(header + 8);
  const size_t strings_offset = read_be32(header + 12);
  const size_t reservations_offset = read_be32(header + 16);
  const uint32_t version = read_be32(header + 20);
  const uint32_t compatible_version = read_be32(header + 24);
  const size_t strings_size = read_be32(header + 32);
  const size_t structure_size = read_be32(header + 36);

  if (version < 17 || compatible_version > 17 || compatible_version > version)
    return failure("unsupported DTB version");

  if (total < 40 || total > memory.size())
    return failure("DTB exceeds available memory");

  if (structure_offset < 40 || strings_offset < 40 || reservations_offset < 40)
    return failure("DTB block overlaps header");

  if ((structure_offset & 3) != 0 || (structure_size & 3) != 0)
    return failure("unaligned structure block");

  if ((reservations_offset & 7) != 0)
    return failure("unaligned reservation block");

  if (!in_range(total, structure_offset, structure_size))
    return failure("structure block outside DTB");

  if (!in_range(total, strings_offset, strings_size))
    return failure("strings block outside DTB");

  if (structure_size < 12)
    return failure("structure block too short");

  size_t reservations_end = reservations_offset;
  bool terminated = false;

  while (in_range(total, reservations_end, 16)) {
    const uint8_t *entry = header + reservations_end;
    const uint64_t address = read_be64(entry);
    const uint64_t length = read_be64(entry + 8);

    reservations_end += 16;

    if (address == 0 && length == 0) {
      terminated = true;
      break;
    }
  }

  if (!terminated)
    return failure("unterminated reservation block");

  const size_t reservations_size = reservations_end - reservations_offset;

  if (overlaps(structure_offset, structure_size, strings_offset,
               strings_size) ||
      overlaps(reservations_offset, reservations_size, structure_offset,
               structure_size) ||
      overlaps(reservations_offset, reservations_size, strings_offset,
               strings_size))
    return failure("DTB blocks overlap");

  Dtb tree{byteslice{memory.data(), total},
           byteslice{memory.data() + structure_offset, structure_size},
           byteslice{memory.data() + strings_offset, strings_size}};
  TokenCursor cursor{tree};

  size_t depth = 0;
  size_t root_offset = no_offset;

  // Each slot is initialized when entering that depth.
  bool children_started[max_depth];

  for (;;) {
    auto step = cursor.next();
    if (!step)
      return core::unexpected{step.error()};
    if (!*step)
      break;
    switch (cursor.kind()) {
    case TokenKind::BeginNode:
      if (depth == max_depth)
        return failure("DTB exceeds maximum nesting depth");

      if (depth == 0) {
        if (root_offset != no_offset)
          return failure("multiple root nodes");

        if (!cursor.node_name().empty())
          return failure("root node name is not empty");

        root_offset = cursor.offset();
      } else {
        if (cursor.node_name().empty())
          return failure("non-root node name is empty");

        children_started[depth - 1] = true;
      }

      children_started[depth] = false;
      ++depth;
      break;

    case TokenKind::Property:
      if (depth == 0)
        return failure("property outside a node");

      if (children_started[depth - 1])
        return failure("property follows a child node");

      if (cursor.property().name().empty())
        return failure("empty property name");

      break;

    case TokenKind::EndNode:
      if (depth == 0)
        return failure("unmatched FDT_END_NODE");

      --depth;
      break;

    case TokenKind::Nop:
      break;

    case TokenKind::End:
      if (root_offset == no_offset || depth != 0)
        return failure("FDT_END before root closes");

      if (cursor.position() != tree.structure_.size())
        return failure("data follows FDT_END");

      tree.root_offset_ = root_offset;
      return tree;
    }
  }

  return failure("missing FDT_END");
}

// ----- Generic node access -----

bool Node::valid() const {
  return tree_ != nullptr && tree_->valid() &&
         offset_ < tree_->structure().size();
}

String Node::name() const {
  if (!valid())
    return {};

  TokenCursor cursor{*tree_, offset_};

  if (!next_validated(cursor) || cursor.kind() != TokenKind::BeginNode)
    return {};

  return cursor.node_name();
}

Properties Node::properties() const { return Properties{*this}; }

Children Node::children() const { return Children{*this}; }

core::optional<Property> Node::property(String name) const {
  for (auto property : properties()) {
    if (equal(property.name(), name))
      return property;
  }

  return core::nullopt;
}

core::optional<Property> Node::property(const char *name) const {
  return property(from_cstr(name));
}

core::expected<core::optional<Reg>, Error> Node::reg() const {
  if (!valid())
    return failure("invalid node");

  auto encoded = property("reg");
  if (!encoded)
    return core::optional<Reg>{core::nullopt};

  if (parent_offset_ == no_offset)
    return failure("reg has no parent layout");

  // Only the parent's own properties are needed here.
  Node parent{tree_, parent_offset_, no_offset};

  uint32_t address_cells = 2;
  uint32_t size_cells = 1;

  if (auto property = parent.property("#address-cells")) {
    auto count = property->as_value<uint32_t>();

    if (!count)
      return failure("invalid parent #address-cells");

    address_cells = *count;
  }

  if (auto property = parent.property("#size-cells")) {
    auto count = property->as_value<uint32_t>();

    if (!count)
      return failure("invalid parent #size-cells");

    size_cells = *count;
  }

  return Reg::parse(encoded->value(), address_cells, size_cells)
      .transform([](Reg reg) { return core::optional<Reg>{reg}; });
}

// ----- Property iteration -----

Properties::Iterator::Iterator(Node node) {
  if (!node.valid())
    return;

  cursor_ = TokenCursor{*node.tree_, node.offset_};

  if (next_validated(cursor_) && cursor_.kind() == TokenKind::BeginNode)
    advance();
}

void Properties::Iterator::advance() {
  done_ = true;

  while (next_validated(cursor_)) {
    if (cursor_.kind() == TokenKind::Nop)
      continue;

    if (cursor_.kind() == TokenKind::Property) {
      current_ = cursor_.property();
      done_ = false;
    }

    return;
  }
}

// ----- Direct-child iteration -----

Children::Iterator::Iterator(Node parent) : parent_(parent) {
  if (!parent.valid())
    return;

  cursor_ = TokenCursor{*parent.tree_, parent.offset_};

  if (next_validated(cursor_) && cursor_.kind() == TokenKind::BeginNode)
    seek_next();
}

void Children::Iterator::seek_next() {
  done_ = true;

  while (next_validated(cursor_)) {
    switch (cursor_.kind()) {
    case TokenKind::Property:
    case TokenKind::Nop:
      continue;

    case TokenKind::BeginNode:
      current_ = Node{parent_.tree_, cursor_.offset(), parent_.offset_};
      done_ = false;
      return;

    default:
      return;
    }
  }
}

Children::Iterator &Children::Iterator::operator++() {
  if (done_)
    return *this;

  if (skip_subtree(cursor_))
    seek_next();
  else
    done_ = true;

  return *this;
}

// ----- Whole-tree and compatible-filtered iteration -----

Nodes::Iterator::Iterator(const Dtb *tree, String compatible, bool filtering)
    : tree_(tree), compatible_(compatible), filtering_(filtering) {
  if (tree_ == nullptr || !tree_->valid())
    return;

  cursor_ = TokenCursor{*tree_};
  advance();
}

void Nodes::Iterator::advance() {
  done_ = true;

  while (next_validated(cursor_)) {
    switch (cursor_.kind()) {
    case TokenKind::BeginNode: {
      if (depth_ == max_depth)
        return;

      const size_t parent = depth_ == 0 ? no_offset : parents_[depth_ - 1];

      parents_[depth_++] = cursor_.offset();

      Node node{tree_, cursor_.offset(), parent};

      if (filtering_) {
        auto property = node.property("compatible");
        if (!property)
          break;

        auto compatible = property->as_value<StringList>();
        if (!compatible || !compatible->contains(compatible_))
          break;
      }

      current_ = node;
      done_ = false;
      return;
    }

    case TokenKind::EndNode:
      if (depth_ == 0)
        return;

      --depth_;
      break;

    case TokenKind::End:
      return;

    default:
      break;
    }
  }
}

// ----- Tree entry points and path lookup -----

Node Dtb::root() const & {
  if (!valid())
    return {};

  return Node{this, root_offset_, no_offset};
}

core::optional<Node> Dtb::find_node(const char *path) const & {
  return find_node(from_cstr(path));
}

core::optional<Node> Dtb::find_node(String path) const & {
  if (!valid() || path.empty() || path[0] != '/')
    return core::nullopt;

  Node current = root();

  if (path.size() == 1)
    return current;

  size_t position = 1;

  while (position < path.size()) {
    size_t end = position;
    while (end < path.size() && path[end] != '/')
      ++end;

    if (end == position)
      return core::nullopt;

    String component{path.data() + position, end - position};
    core::optional<Node> match;

    for (auto child : current.children()) {
      if (!name_matches(child.name(), component))
        continue;

      if (match)
        return core::nullopt; // Ambiguous component.

      match = core::optional<Node>{child};
    }

    if (!match)
      return core::nullopt;

    current = *match;

    if (end == path.size())
      return current;

    position = end + 1;

    if (position == path.size())
      return core::nullopt; // Trailing slash.
  }

  return core::nullopt;
}

Nodes Dtb::nodes_compatible_with(const char *compatible) const & {
  return nodes_compatible_with(from_cstr(compatible));
}

} // namespace fdt