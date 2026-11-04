#include "core/pair.hpp"
#include "core/panic.hpp"
#include "fdt/device_tree.hpp"
#include <stddef.h>
#include <stdint.h>

// discovered dynamically
volatile uint8_t *uart;
constexpr uint32_t DTB_ADDR = 0x40000000;
constexpr size_t DTB_CAPACITY = 0x40100000 - DTB_ADDR;

void putchar(char c) { *uart = static_cast<uint8_t>(c); }

void print(fdt::String text) {
  for (char c : text)
    putchar(c);
}

extern "C" void kmain() {
  // print("Hello world!\n");

  auto tree = fdt::Dtb::create(
      {reinterpret_cast<const uint8_t *>(DTB_ADDR), DTB_CAPACITY});

  if (!tree) {
    core::panic("no device tree");
    return;
  }

  core::optional<core::pair<fdt::Node, core::optional<fdt::String>>>
      stdout_device =
          tree->find_node("/chosen")
              .and_then(
                  [](const auto &node) { return node.property("stdout-path"); })
              .and_then([](const fdt::Property &property) {
                return property.as_value<fdt::String>().ok();
              })
              .and_then([&tree](const fdt::String &s) {
                size_t colon_pos = s.find(':');
                core::optional<fdt::String> config_params =
                    colon_pos != core::string_view::npos
                        ? s.substr(colon_pos + 1)
                        : core::nullopt;
                auto raw_path = colon_pos != core::string_view::npos
                                    ? s.substr(0, colon_pos).value()
                                    : s;
                core::optional<fdt::Node> device_node;
                if (raw_path.starts_with("/")) {
                  device_node = tree->find_node(raw_path);
                } else {
                  device_node =
                      tree->find_node("/aliases")
                          .and_then([raw_path](const fdt::Node &aliases) {
                            return aliases.property(raw_path);
                          })
                          .and_then([](const fdt::Property &property) {
                            return property.as_value<fdt::String>().ok();
                          })
                          .and_then([&tree](fdt::String path) {
                            return tree->find_node(path);
                          });
                }

                return device_node.transform(
                    [config_params](const fdt::Node &node) {
                      return core::pair{node, config_params};
                    });
              });

  if (!stdout_device) {
    core::panic("no stdout device found");
  }
  const auto &node = stdout_device->first;

  auto compatible =
      node.property("compatible").and_then([](const fdt::Property &property) {
        return property.as_value<fdt::StringList>().ok();
      });

  if (!compatible || !compatible->contains("arm,pl011"))
    core::panic("unsupported stdout device");

  uart = reinterpret_cast<uint8_t *>((*node.reg().value().value().begin())
                                         .address.as_value<uint64_t>()
                                         .value());
  print("dynamic output\n");
}
