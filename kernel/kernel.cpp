#include "fdt/device_tree.hpp"
#include <stddef.h>
#include <stdint.h>

volatile uint8_t *const uart = (uint8_t *)0x09000000;
constexpr uint32_t DTB_ADDR = 0x40000000;
constexpr size_t DTB_CAPACITY = 0x40100000 - DTB_ADDR;

void putchar(char c) { *uart = static_cast<uint8_t>(c); }

void print(const char *text) {
  while (*text != '\0')
    putchar(*text++);
}

void print(fdt::byteslice text) {
  for (uint8_t byte : text)
    putchar(static_cast<char>(byte));
}

void dump_device_tree(const fdt::DtbView &tree) {
  fdt::TokenCursor cursor{tree};

  while (cursor.next()) {
    switch (cursor.kind()) {
    case fdt::TokenKind::BeginNode:
      print("node: ");
      if (cursor.node_name().empty())
        print("/");
      else
        print(cursor.node_name());
      putchar('\n');
      break;

    case fdt::TokenKind::Property:
      print("prop: ");
      print(cursor.property().name());
      print(" value: ");
      print(cursor.property().value());
      putchar('\n');
      break;

    default:
      break;
    }
  }

  if (cursor.error() != nullptr) {
    print("DTB parse error: ");
    print(cursor.error());
    putchar('\n');
  }
}

extern "C" void kmain() {
  print("Hello world!\n");

  fdt::byteslice memory{reinterpret_cast<const uint8_t *>(DTB_ADDR),
                        DTB_CAPACITY};

  fdt::DtbView tree;
  if (!tree.open(memory)) {
    print("DTB error: ");
    print(tree.error());
    putchar('\n');
    return;
  }

  print("found device tree!\n");
  dump_device_tree(tree);
}