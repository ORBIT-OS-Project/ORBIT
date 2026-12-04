CC := gcc
SYSTEM_DIR ?= ../SYSTEM
LIBS_DIR ?= ../LIBS
CFLAGS := -Wall -Wextra -std=c99 -Iinclude -I$(SYSTEM_DIR)/include -I$(LIBS_DIR)
BUILD_DIR ?= build

SRC_FILES := $(wildcard src/*.c) main.c
OBJ_FILES := $(patsubst %.c,$(BUILD_DIR)/obj/%.o,$(SRC_FILES))
LIB_OBJ := $(filter-out $(BUILD_DIR)/obj/main.o,$(OBJ_FILES))
SYSTEM_OBJ := $(BUILD_DIR)/obj-system/VM/emitter.o $(BUILD_DIR)/obj-libs/libmemory.o
OASM_BIN := $(BUILD_DIR)/bin/oasm

TEST_SRC := $(wildcard test/*_tests.c)
TEST_BINS := $(patsubst test/%.c,$(BUILD_DIR)/test_bin/%,$(TEST_SRC))

.PHONY: all test clean compile_flags

all: $(OASM_BIN)

$(OASM_BIN): $(OBJ_FILES) $(SYSTEM_OBJ)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $^ -o $@

$(OBJ_FILES): include/oasm.h include/oasm_fragment.h
$(OBJ_FILES) $(BUILD_DIR)/obj-system/VM/emitter.o: $(SYSTEM_DIR)/include/VM/emitter.h $(SYSTEM_DIR)/include/VM/vm.h

$(BUILD_DIR)/obj/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/obj-system/%.o: $(SYSTEM_DIR)/src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/obj-libs/%.o: $(LIBS_DIR)/%.c $(LIBS_DIR)/%.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/test_bin/%: test/%.c $(LIBS_DIR)/libtest.h $(LIB_OBJ) $(SYSTEM_OBJ)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -I$(LIBS_DIR) $(filter-out %.h,$^) -o $@

test: $(TEST_BINS)
	@for bin in $(TEST_BINS); do \
		echo "Running $$bin"; \
		$$bin || exit $$?; \
	done

clean:
	rm -rf $(BUILD_DIR)

compile_flags:
	@printf '%s\n' $(CFLAGS) -I$(LIBS_DIR) > $@.txt
