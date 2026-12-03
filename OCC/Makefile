SYSTEM_DIR ?= ../SYSTEM
OASM_DIR ?= ../OASM
LIBS_DIR ?= ../LIBS
CFLAGS := -std=c11 -g -fno-common -Wall -Wno-switch -iquote include -I$(SYSTEM_DIR)/include -I$(OASM_DIR)/include -I$(LIBS_DIR)
BUILD_DIR ?= build

SRC_FILES := $(wildcard src/*.c)
OBJ_FILES := $(patsubst src/%.c,$(BUILD_DIR)/obj/%.o,$(SRC_FILES))
OCC_BIN := $(BUILD_DIR)/bin/occ

SYSTEM_SRC := $(wildcard $(SYSTEM_DIR)/src/*/*.c)
SYSTEM_HEADERS := $(wildcard $(SYSTEM_DIR)/include/*/*.h) $(wildcard $(SYSTEM_DIR)/src/*/*.h) $(LIBS_DIR)/libmemory.h
SYSTEM_OBJ := $(patsubst $(SYSTEM_DIR)/src/%.c,$(BUILD_DIR)/obj-system/%.o,$(SYSTEM_SRC)) $(BUILD_DIR)/obj-libs/libmemory.o
SYSTEM_LIB := $(BUILD_DIR)/lib/libsystem.a

OASM_SRC := $(wildcard $(OASM_DIR)/src/*.c)
OASM_OBJ := $(patsubst $(OASM_DIR)/src/%.c,$(BUILD_DIR)/obj-oasm/%.o,$(OASM_SRC))
OASM_HEADERS := $(wildcard $(OASM_DIR)/include/*.h)

VM_RUNNER := $(BUILD_DIR)/codegen/runner

all: $(OCC_BIN)

$(OCC_BIN): $(OBJ_FILES) $(OASM_OBJ) $(SYSTEM_LIB)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

$(BUILD_DIR)/obj/%.o: src/%.c include/occ.h include/object.h $(SYSTEM_DIR)/include/VM/emitter.h $(SYSTEM_DIR)/include/VM/vm.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/obj/codegen.o: $(OASM_DIR)/include/oasm_fragment.h

$(BUILD_DIR)/obj-oasm/%.o: $(OASM_DIR)/src/%.c $(OASM_HEADERS) $(SYSTEM_HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/obj-system/%.o: $(SYSTEM_DIR)/src/%.c $(SYSTEM_HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/obj-libs/%.o: $(LIBS_DIR)/%.c $(LIBS_DIR)/%.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(SYSTEM_LIB): $(SYSTEM_OBJ)
	@mkdir -p $(dir $@)
	rm -f $@
	$(AR) rcs $@ $^

$(VM_RUNNER): test/codegen/runner.c \
		$(SYSTEM_DIR)/test/utils.h $(LIBS_DIR)/libtest.h $(SYSTEM_LIB)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -iquote $(SYSTEM_DIR)/test -iquote $(LIBS_DIR) \
		$(filter %.c %.a,$^) -o $@ $(LDFLAGS)

test: $(OCC_BIN) $(VM_RUNNER)
	OCC_TEST_BIN="$(abspath $(OCC_BIN))" $(VM_RUNNER)

clean:
	rm -rf $(BUILD_DIR) tmp*

compile_flags:
	@printf '%s\n' $(CFLAGS) > $@.txt

.PHONY: all test clean compile_flags
