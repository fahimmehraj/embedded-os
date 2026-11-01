#include "util.hpp"
#include <stdint.h>

volatile uint8_t *uart = (uint8_t *)0x09000000;
constexpr uint32_t DTB_ADDR = 0x40000000;
constexpr uint32_t FDT_BEGIN_NODE = 0x00000001;
constexpr uint32_t FDT_END_NODE = 0x00000002;
constexpr uint32_t FDT_PROP = 0x00000003;
constexpr uint32_t FDT_NOP = 0x00000004;
constexpr uint32_t FDT_END = 0x00000009;

class DeviceTree {
  struct ByteView {
    const unsigned char *data;
    uint32_t size;
  };

private:
  // regions of memory
  uint32_t *device_tree_root;
  uint32_t *string_base;
};

struct __attribute__((packed)) fdt_header {
  uint32_t magic;
  uint32_t totalsize;
  uint32_t off_dt_struct;
  uint32_t off_dt_strings;
  uint32_t off_mem_rsvmap;
  uint32_t version;
  uint32_t last_comp_version;
  uint32_t boot_cpuid_phys;
  uint32_t size_dt_strings;
  uint32_t size_dt_struct;
};

struct __attribute__((packed)) fdt_prop {
  uint32_t len;
  uint32_t nameoff;
};

void putchar(char c) { *uart = c; }

void print(const char *s) {
  while (*s != '\0') {
    putchar(*s);
    s++;
  }
}

uintptr_t print_advance(const char *s) {
  while (*s != '\0') {
    putchar(*s);
    s++;
  }
  putchar('\n');
  return reinterpret_cast<uintptr_t>(s + 1);
}

uintptr_t align_up(uintptr_t unaligned_addr) {
  return ((unaligned_addr) + (4 - 1)) & ~(uintptr_t)(4 - 1);
}

// returns addr of next token
uint32_t *parse_token(uint32_t *beginning, uintptr_t name_base) {
  switch (swap32(*beginning)) {
  case FDT_BEGIN_NODE:
    print("node: ");
    return reinterpret_cast<uint32_t *>(
        align_up(print_advance(reinterpret_cast<char *>(++beginning))));
  case FDT_PROP: {
    print("prop: ");
    fdt_prop *prop = reinterpret_cast<fdt_prop *>(++beginning);
    print(reinterpret_cast<char *>(name_base + swap32(prop->nameoff)));
    putchar('\n');
    uintptr_t unaligned_addr = reinterpret_cast<uintptr_t>(beginning) +
                               sizeof(fdt_prop) + swap32(prop->len);
    uintptr_t aligned_addr = ((unaligned_addr) + (4 - 1)) & ~(uintptr_t)(4 - 1);
    return reinterpret_cast<uint32_t *>(aligned_addr);
  }
  case FDT_END_NODE:
  case FDT_NOP:
  case FDT_END:
  default:
    return ++beginning;
  }
  return nullptr;
}

void parse_device_tree(const fdt_header &header) {
  if (swap32(header.magic) != 0xd00dfeed) {
    print("not valid device tree\n");
    return;
  }
  print("found device tree!\n");
  uintptr_t device_tree_root =
      static_cast<uintptr_t>(swap32(header.off_dt_struct)) + DTB_ADDR;
  uint32_t device_tree_size = swap32(header.size_dt_struct);
  uintptr_t device_tree_ending = device_tree_root + device_tree_size;
  uintptr_t name_base =
      static_cast<uintptr_t>(swap32(header.off_dt_strings)) + DTB_ADDR;

  while (device_tree_root < device_tree_ending) {
    device_tree_root = reinterpret_cast<uintptr_t>(
        parse_token(reinterpret_cast<uint32_t *>(device_tree_root), name_base));
  }
}

extern "C" void kmain(void) {
  print("Hello world!\n");
  auto *header = reinterpret_cast<fdt_header *>(DTB_ADDR);
  parse_device_tree(*header);
}