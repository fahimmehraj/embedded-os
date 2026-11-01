CC := clang
LD := ld.lld

ARCH_FLAGS := --target=aarch64-none-elf -mcpu=cortex-a53
CFLAGS := -std=c++26 -ffreestanding -fno-exceptions -fno-rtti -mgeneral-regs-only \
          -g -O0 -Wall -Wextra
GDB_OPTS := -S -gdb tcp:127.0.0.1:1234

kernel.elf: boot.o kernel.o linker.ld Makefile
	$(LD) -T linker.ld boot.o kernel.o -Map=kernel.map -o $@

boot.o: boot.s Makefile
	$(CC) $(ARCH_FLAGS) -g -c $< -o $@

kernel.o: kernel.cpp Makefile
	$(CC) $(ARCH_FLAGS) $(CFLAGS) -c $< -o $@

run-qemu: kernel.elf
	qemu-system-arm64 -M virt -cpu cortex-a53 -nographic -kernel kernel.elf

run-qemu-gdb: kernel.elf
	qemu-system-arm64 -M virt -cpu cortex-a53 -nographic $(GDB_OPTS) -kernel kernel.elf

.PHONY: clean
clean:
	rm -f boot.o kernel.o kernel.elf kernel.map