SYSTEM_DIR ?= ../SYSTEM
OASM_DIR ?= ../OASM
CFLAGS := -std=c11 -g -fno-common -Wall -Wno-switch -iquote include -I$(SYSTEM_DIR)/include
BUILD_DIR ?= build

SRC_FILES := $(wildcard src/*.c)
OBJ_FILES := $(patsubst src/%.c,$(BUILD_DIR)/obj/%.o,$(SRC_FILES))
OCC_BIN := $(BUILD_DIR)/bin/occ

SYSTEM_SRC := $(wildcard $(SYSTEM_DIR)/src/*/*.c)
SYSTEM_HEADERS := $(wildcard $(SYSTEM_DIR)/include/*/*.h) $(wildcard $(SYSTEM_DIR)/src/*/*.h)
SYSTEM_OBJ := $(patsubst $(SYSTEM_DIR)/src/%.c,$(BUILD_DIR)/obj-system/%.o,$(SYSTEM_SRC))
SYSTEM_LIB := $(BUILD_DIR)/lib/libsystem.a

CODEGEN_TEST_DIR := $(BUILD_DIR)/codegen
VM_RUNNER := $(CODEGEN_TEST_DIR)/runner
OASM_BUILD_DIR := $(abspath $(CODEGEN_TEST_DIR)/oasm)
OASM_BIN := $(OASM_BUILD_DIR)/bin/oasm

all: $(OCC_BIN)

$(OCC_BIN): $(OBJ_FILES) $(SYSTEM_LIB)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

$(BUILD_DIR)/obj/%.o: src/%.c include/occ.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/obj-system/%.o: $(SYSTEM_DIR)/src/%.c $(SYSTEM_HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(SYSTEM_LIB): $(SYSTEM_OBJ)
	@mkdir -p $(dir $@)
	rm -f $@
	$(AR) rcs $@ $^

$(VM_RUNNER): test/codegen/runner.c $(SYSTEM_DIR)/test/utils.h $(SYSTEM_LIB)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -iquote $(SYSTEM_DIR)/test $< $(SYSTEM_LIB) -o $@

test: $(OCC_BIN) $(VM_RUNNER)
	$(MAKE) -C $(OASM_DIR) BUILD_DIR=$(OASM_BUILD_DIR) all
	$(OCC_BIN) -S -o $(CODEGEN_TEST_DIR)/control.oasm test/codegen/control.c
	OASM="$(OASM_BIN)" $(OCC_BIN) -o $(CODEGEN_TEST_DIR)/control.exe $(CODEGEN_TEST_DIR)/control.oasm
	$(VM_RUNNER) $(CODEGEN_TEST_DIR)/control.exe
	@printf '%s\n' 'PASS: Integer arithmetic and control flow'
	OASM="$(OASM_BIN)" $(OCC_BIN) -o $(CODEGEN_TEST_DIR)/calls.exe test/codegen/calls.c
	$(VM_RUNNER) $(CODEGEN_TEST_DIR)/calls.exe
	@printf '%s\n' 'PASS: Direct calls, recursion, and 64-bit integers'
	OASM="$(OASM_BIN)" $(OCC_BIN) -o $(CODEGEN_TEST_DIR)/pointers.exe test/codegen/pointers.c
	$(VM_RUNNER) $(CODEGEN_TEST_DIR)/pointers.exe
	@printf '%s\n' 'PASS: Stack pointers and local arrays'
	$(OCC_BIN) -hashmap-test
	@printf '%s\n' 'PASS: Hash map'
	@set -e; \
	printf '%s\n' 'int main(void) { return 1.5; }' | \
	    $(OCC_BIN) -S -x c -o - - > $(CODEGEN_TEST_DIR)/unsupported.oasm 2> $(CODEGEN_TEST_DIR)/unsupported.err && exit 1; \
	test ! -s $(CODEGEN_TEST_DIR)/unsupported.oasm; \
	grep -q 'unsupported expression type' $(CODEGEN_TEST_DIR)/unsupported.err
	@printf '%s\n' 'PASS: Diagnostic for unsupported floating-point expressions'

clean:
	rm -rf $(BUILD_DIR) tmp*

compile_flags:
	@printf '%s\n' $(CFLAGS) > $@.txt

.PHONY: all test clean compile_flags
