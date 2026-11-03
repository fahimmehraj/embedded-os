SHELL := /bin/sh
.DEFAULT_GOAL := all
.DELETE_ON_ERROR:

CC := clang
CXX := clang++
LD := ld.lld
QEMU := qemu-system-aarch64

BUILD_DIR := build
LINKER_SCRIPT := platform/virt/linker.ld

CXX_DIRS := kernel
ASM_DIRS := platform/virt
INCLUDE_DIRS := include

ARCH_FLAGS := --target=aarch64-none-elf -mcpu=cortex-a53

CPPFLAGS := $(addprefix -I,$(INCLUDE_DIRS)) \
            -D_LIBCPP_FREESTANDING

CXXFLAGS := -std=c++26 -ffreestanding -nostdinc++ -fno-exceptions -fno-rtti \
            -mgeneral-regs-only -g -O0 -Wall -Wextra

ASFLAGS := -g
LDFLAGS :=

QEMU_FLAGS := -M virt -cpu cortex-a53 -nographic
GDB_OPTS := -S -gdb tcp:127.0.0.1:1234

CXX_SOURCES := $(sort $(shell find $(CXX_DIRS) -type f -name '*.cpp'))
ASM_SOURCES := $(sort $(shell find $(ASM_DIRS) -type f -name '*.s'))

CXX_OBJECTS := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(CXX_SOURCES))
ASM_OBJECTS := $(patsubst %.s,$(BUILD_DIR)/%.o,$(ASM_SOURCES))
OBJECTS := $(ASM_OBJECTS) $(CXX_OBJECTS)

DEPS := $(CXX_OBJECTS:.o=.d)
CXX_JSON := $(CXX_OBJECTS:.o=.json)

ELF := $(BUILD_DIR)/kernel.elf
MAP := $(BUILD_DIR)/kernel.map
COMPILE_DB := $(BUILD_DIR)/compile_commands.json
CONFIG := $(BUILD_DIR)/build-config.txt

.PHONY: all compdb run-qemu run-qemu-gdb clean FORCE

all: $(ELF) $(COMPILE_DB)

# Record configuration changes, including added or removed sources.
# Preserve the timestamp when the configuration is unchanged.
$(CONFIG): FORCE
	@mkdir -p "$(@D)"
	@printf '%s\n' \
		'CC=$(CC)' \
		'CXX=$(CXX)' \
		'LD=$(LD)' \
		'ARCH_FLAGS=$(ARCH_FLAGS)' \
		'CPPFLAGS=$(CPPFLAGS)' \
		'CXXFLAGS=$(CXXFLAGS)' \
		'ASFLAGS=$(ASFLAGS)' \
		'LDFLAGS=$(LDFLAGS)' \
		'CXX_SOURCES=$(CXX_SOURCES)' \
		'ASM_SOURCES=$(ASM_SOURCES)' > "$@.tmp"
	@if cmp -s "$@" "$@.tmp"; then \
		rm -f "$@.tmp"; \
	else \
		mv "$@.tmp" "$@"; \
	fi

# One compilation produces both an object and its clangd database fragment.
$(BUILD_DIR)/%.o $(BUILD_DIR)/%.json: %.cpp Makefile $(CONFIG)
	@mkdir -p "$(@D)"
	$(CXX) $(ARCH_FLAGS) $(CPPFLAGS) $(CXXFLAGS) \
		-MMD -MP -MF "$(BUILD_DIR)/$*.d" \
		-MJ "$(BUILD_DIR)/$*.json" \
		-c "$<" -o "$(BUILD_DIR)/$*.o"

$(BUILD_DIR)/%.o: %.s Makefile $(CONFIG)
	@mkdir -p "$(@D)"
	$(CC) $(ARCH_FLAGS) $(ASFLAGS) -c "$<" -o "$@"

$(ELF): $(OBJECTS) $(LINKER_SCRIPT) Makefile $(CONFIG)
	@mkdir -p "$(@D)"
	$(LD) $(LDFLAGS) -T "$(LINKER_SCRIPT)" $(OBJECTS) \
		-Map="$(MAP)" -o "$@"

# Merge only the current sources' fragments.
# Clang leaves a trailing comma, which sed removes from the final entry.
$(COMPILE_DB): $(CXX_OBJECTS) $(CXX_JSON) FORCE
	@mkdir -p "$(@D)"
	@{ \
		printf '[\n'; \
		cat /dev/null $(CXX_JSON) | sed '$$s/,[[:space:]]*$$//'; \
		printf ']\n'; \
	} > "$@.tmp"
	@mv "$@.tmp" "$@"

compdb: $(COMPILE_DB)

run-qemu: all
	$(QEMU) $(QEMU_FLAGS) -kernel "$(ELF)"

run-qemu-gdb: all
	$(QEMU) $(QEMU_FLAGS) $(GDB_OPTS) -kernel "$(ELF)"

clean:
	rm -rf "$(BUILD_DIR)"

FORCE:

-include $(DEPS)