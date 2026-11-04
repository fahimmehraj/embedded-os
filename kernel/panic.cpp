#include "core/panic.hpp"

namespace core {

volatile PanicInfo panic_info;

[[noreturn]] void panic(const char *message, const char *file,
                        const char *function, unsigned line) noexcept {
  panic_info.complete = 0;
  panic_info.message = message;
  panic_info.file = file;
  panic_info.function = function;
  panic_info.line = line;
  panic_info.complete = panic_complete;
  // Keep the completed diagnostic stores before the terminal trap.
  __asm__ volatile("" ::: "memory");
  __builtin_trap();
}

} // namespace core
