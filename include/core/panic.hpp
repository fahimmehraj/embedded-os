#pragma once

#include <stdint.h>

namespace core {

struct PanicInfo {
  const char *message;
  const char *file;
  const char *function;
  unsigned line;
  uint32_t complete;
};

inline constexpr uint32_t panic_complete = 0x50414e49;
extern volatile PanicInfo panic_info;

[[noreturn]] void panic(const char *message,
                        const char *file = __builtin_FILE(),
                        const char *function = __builtin_FUNCTION(),
                        unsigned line = __builtin_LINE()) noexcept;

} // namespace core
