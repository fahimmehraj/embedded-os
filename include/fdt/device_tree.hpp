#pragma once

#include "core/optional.hpp"
#include "core/span.hpp"
#include "core/string_view.hpp"

#include <stddef.h>
#include <stdint.h>

namespace fdt {

using byteslice = core::span<const uint8_t>;
using String = core::string_view;

inline constexpr size_t max_depth = 64;
inline constexpr size_t no_offset = static_cast<size_t>(-1);

struct Sentinel {};

class Dtb;
class Node;
class Properties;
class Children;
class Nodes;

template<class T>
struct ValueDecoder;

// A sequence of big-endian 32-bit cells.
class Cells {
    byteslice bytes_;

    explicit Cells(byteslice bytes) : bytes_(bytes) {}

    friend struct ValueDecoder<Cells>;
    friend class Reg;

public:
    Cells() = default;

    byteslice bytes() const { return bytes_; }
    size_t size() const { return bytes_.size() / 4; }
    bool empty() const { return bytes_.empty(); }

    // Precondition: index < size().
    uint32_t operator[](size_t index) const;

    // Supported initially for uint32_t and uint64_t.
    // Leading zero cells are permitted; overflow returns nullopt.
    template<class T>
    core::optional<T> as_value() const {
        return ValueDecoder<T>::decode_cells(bytes_);
    }

    class Iterator {
        const uint8_t* data_;
        size_t index_;

    public:
        Iterator(const uint8_t* data, size_t index)
            : data_(data), index_(index) {}

        uint32_t operator*() const;

        Iterator& operator++() {
            ++index_;
            return *this;
        }

        bool operator==(const Iterator& other) const {
            return data_ == other.data_ && index_ == other.index_;
        }
    };

    Iterator begin() const { return {bytes_.data(), 0}; }
    Iterator end() const { return {bytes_.data(), size()}; }
};

// sequence of lazily decoded null-terminated strings
class StringList {
    byteslice bytes_;

    explicit StringList(byteslice bytes) : bytes_(bytes) {}

    friend struct ValueDecoder<StringList>;

public:
    StringList() = default;

    bool empty() const { return bytes_.empty(); }
    bool contains(String text) const;
    bool contains(const char* text) const;

    class Iterator {
        byteslice bytes_;
        size_t position_ = 0;

    public:
        explicit Iterator(byteslice bytes) : bytes_(bytes) {}

        String operator*() const;
        Iterator& operator++();

        bool operator==(Sentinel) const {
            return position_ == bytes_.size();
        }
    };

    Iterator begin() const { return Iterator{bytes_}; }
    Sentinel end() const { return {}; }
};

class Property {
    String name_;
    byteslice value_;

public:
    Property() = default;

    Property(String name, byteslice value)
        : name_(name), value_(value) {}

    String name() const { return name_; }
    byteslice value() const { return value_; }

    template<class T>
    core::optional<T> as_value() const {
        return ValueDecoder<T>::decode(value_);
    }
};

struct RegEntry {
    Cells address;

    // Disengaged when the parent's #size-cells is zero.
    core::optional<Cells> length;
};

// The complete sequence represented by one reg property.
class Reg {
    byteslice bytes_;
    size_t address_bytes_ = 0;
    size_t length_bytes_ = 0;

    Reg(byteslice bytes, size_t address_bytes, size_t length_bytes)
        : bytes_(bytes),
          address_bytes_(address_bytes),
          length_bytes_(length_bytes) {}

public:
    Reg() = default;

    static core::optional<Reg> parse(
        byteslice bytes,
        uint32_t address_cells,
        uint32_t size_cells,
        const char** error = nullptr);

    size_t address_cells() const { return address_bytes_ / 4; }
    size_t size_cells() const { return length_bytes_ / 4; }

    size_t size() const {
        const size_t stride = address_bytes_ + length_bytes_;
        return stride == 0 ? 0 : bytes_.size() / stride;
    }

    bool empty() const { return bytes_.empty(); }

    class Iterator {
        byteslice bytes_;
        size_t address_bytes_;
        size_t length_bytes_;
        size_t position_ = 0;

    public:
        Iterator(byteslice bytes, size_t address_bytes, size_t length_bytes)
            : bytes_(bytes),
              address_bytes_(address_bytes),
              length_bytes_(length_bytes) {}

        RegEntry operator*() const;

        Iterator& operator++() {
            position_ += address_bytes_ + length_bytes_;
            return *this;
        }

        bool operator==(Sentinel) const {
            return position_ == bytes_.size();
        }
    };

    Iterator begin() const {
        return Iterator{bytes_, address_bytes_, length_bytes_};
    }

    Sentinel end() const { return {}; }
};

enum class TokenKind : uint32_t {
    BeginNode = 1,
    EndNode = 2,
    Property = 3,
    Nop = 4,
    End = 9
};

// Structural token reader. Whole-tree rules are checked by Dtb::open().
class TokenCursor {
    byteslice structure_;
    byteslice strings_;

    size_t position_ = 0;
    size_t offset_ = 0;
    bool finished_ = false;
    const char* error_ = nullptr;

    TokenKind kind_ = TokenKind::Nop;
    String node_name_;
    Property property_;

    bool fail(const char* message);
    bool read_word(uint32_t& out);
    bool align_position();

public:
    TokenCursor() = default;

    // offset must identify a token boundary.
    explicit TokenCursor(const Dtb& tree, size_t offset = 0);

    bool next();

    TokenKind kind() const { return kind_; }

    // Offset of the current token, relative to the structure block.
    size_t offset() const { return offset_; }

    // Offset immediately after the current token and its payload.
    size_t position() const { return position_; }

    // Meaningful for BeginNode; the root's encoded name is empty.
    String node_name() const { return node_name_; }

    // Meaningful for Property.
    const Property& property() const { return property_; }

    const char* error() const { return error_; }
};

class Node {
    const Dtb* tree_ = nullptr;
    size_t offset_ = no_offset;
    size_t parent_offset_ = no_offset;

    Node(const Dtb* tree, size_t offset, size_t parent_offset)
        : tree_(tree), offset_(offset), parent_offset_(parent_offset) {}

    friend class Dtb;
    friend class Properties;
    friend class Children;
    friend class Nodes;

public:
    Node() = default;

    bool valid() const;
    size_t offset() const { return offset_; }

    String name() const;

    Properties properties() const;
    Children children() const;

    core::optional<Property> property(String name) const;
    core::optional<Property> property(const char* name) const;

    // Missing reg: nullopt, *error == nullptr.
    // Invalid reg/context: nullopt, *error describes the failure.
    core::optional<Reg> reg(const char** error = nullptr) const;
};

class Properties {
    Node node_;

public:
    explicit Properties(Node node) : node_(node) {}

    class Iterator {
        TokenCursor cursor_;
        Property current_;
        bool done_ = true;

        void advance();

    public:
        explicit Iterator(Node node);

        Property operator*() const { return current_; }

        Iterator& operator++() {
            advance();
            return *this;
        }

        bool operator==(Sentinel) const { return done_; }
    };

    Iterator begin() const { return Iterator{node_}; }
    Sentinel end() const { return {}; }
};

class Children {
    Node parent_;

public:
    explicit Children(Node parent) : parent_(parent) {}

    class Iterator {
        Node parent_;
        TokenCursor cursor_;
        Node current_;
        bool done_ = true;

        void seek_next();

    public:
        explicit Iterator(Node parent);

        Node operator*() const { return current_; }
        Iterator& operator++();

        bool operator==(Sentinel) const { return done_; }
    };

    Iterator begin() const { return Iterator{parent_}; }
    Sentinel end() const { return {}; }
};

// A depth-first traversal, optionally filtered by compatible string.
class Nodes {
    const Dtb* tree_;
    String compatible_;
    bool filtering_;

    Nodes(const Dtb* tree, String compatible, bool filtering)
        : tree_(tree), compatible_(compatible), filtering_(filtering) {}

    friend class Dtb;

public:
    class Iterator {
        const Dtb* tree_;
        TokenCursor cursor_;
        String compatible_;
        bool filtering_;

        // Only the initialized prefix [0, depth_) is read.
        size_t parents_[max_depth];
        size_t depth_ = 0;

        Node current_;
        bool done_ = true;

        void advance();

    public:
        Iterator(const Dtb* tree, String compatible, bool filtering);

        Node operator*() const { return current_; }

        Iterator& operator++() {
            advance();
            return *this;
        }

        bool operator==(Sentinel) const { return done_; }
    };

    Iterator begin() const {
        return Iterator{tree_, compatible_, filtering_};
    }

    Sentinel end() const { return {}; }
};

class Dtb {
    byteslice blob_;
    byteslice structure_;
    byteslice strings_;

    size_t root_offset_ = no_offset;
    const char* error_ = nullptr;

    bool fail(const char* message);

public:
    Dtb() = default;

    // Validates block bounds and token structure before exposing nodes.
    // Reopening invalidates existing nodes and ranges.
    bool open(byteslice memory);

    bool valid() const { return root_offset_ != no_offset; }
    const char* error() const { return error_; }

    byteslice bytes() const { return blob_; }
    byteslice structure() const { return structure_; }
    byteslice strings() const { return strings_; }

    Node root() const;

    // Absolute paths. An omitted @unit-address is accepted only when
    // the matching child is unambiguous. Aliases are not resolved here.
    core::optional<Node> find_node(String path) const;
    core::optional<Node> find_node(const char* path) const;

    Nodes nodes() const { return Nodes{this, {}, false}; }

    // The supplied string storage must outlive iteration.
    Nodes nodes_compatible_with(String compatible) const {
        return Nodes{this, compatible, true};
    }

    Nodes nodes_compatible_with(const char* compatible) const;
};

// Specialize ValueDecoder<T> to add context-free conversions.

template<>
struct ValueDecoder<uint32_t> {
    static core::optional<uint32_t> decode(byteslice bytes);
    static core::optional<uint32_t> decode_cells(byteslice bytes);
};

template<>
struct ValueDecoder<uint64_t> {
    static core::optional<uint64_t> decode(byteslice bytes);
    static core::optional<uint64_t> decode_cells(byteslice bytes);
};

template<>
struct ValueDecoder<String> {
    // Exactly one NUL-terminated string. Excludes its terminator.
    // Checks termination, not UTF-8 or printable-character validity.
    static core::optional<String> decode(byteslice bytes);
};

template<>
struct ValueDecoder<StringList> {
    static core::optional<StringList> decode(byteslice bytes);
};

template<>
struct ValueDecoder<Cells> {
    static core::optional<Cells> decode(byteslice bytes);
};

} // namespace fdt