#include "fdt/device_tree.hpp"
#include <stddef.h>
#include <stdint.h>

volatile uint8_t *const uart = (uint8_t *)0x09000000;
constexpr uint32_t DTB_ADDR = 0x40000000;
constexpr size_t DTB_CAPACITY = 0x40100000 - DTB_ADDR;

void putchar(char c) { *uart = static_cast<uint8_t>(c); }

void print(fdt::String text) {
  for (char c : text)
    putchar(c);
}

extern "C" void kmain() {
  print("Hello world!\n");

  fdt::Dtb tree;

  if (!tree.open({reinterpret_cast<const uint8_t *>(DTB_ADDR), DTB_CAPACITY})) {
    print(tree.error());
    return;
  }

  if (auto uart = tree.find_node("/pl011@9000000")) {
    const char *error = nullptr;

    if (auto reg = uart->reg(&error)) {
      for (auto entry : *reg) {
        auto address = entry.address.as_value<uint64_t>();
        // Break here and inspect address and entry.length.
      }
    }

    if (error != nullptr)
      print(error);
  }
}