INCLUDE_DIRS := -Iinclude
LIBS_DIR ?= ../LIBS
TEST_CFLAGS := -std=c11 -Wall -Wextra -O2 -g
EMITTER_CFLAGS := -std=c89 -Wall -Wextra
BUILD_DIR ?= build
VM_TEST_SRCS := test/callstack_tests.c test/arith_tests.c test/jump_tests.c test/fib_tests.c test/memory_tests.c test/resource_tests.c test/safety_tests.c test/surface_tests.c test/ogd_tests.c
VM_TEST_BINS := $(patsubst test/%_tests.c,$(BUILD_DIR)/%_tests,$(VM_TEST_SRCS))
VM_SRCS := $(LIBS_DIR)/libmemory.c src/CORE/core.c src/CORE/tasks.c src/CORE/rsmgr.c src/CORE/timer.c src/TMPFS/tmpfs.c src/VM/vm.c src/GFX/gfx.c
VM_HEADERS := $(LIBS_DIR)/libtest.h $(LIBS_DIR)/libmemory.h test/utils.h include/CORE/core.h include/CORE/hal.h include/CORE/rsmgr.h include/CORE/fs.h include/CORE/tasks.h include/CORE/timer.h include/TMPFS/tmpfs.h include/VM/vm.h include/GFX/gfx.h src/CORE/internal.h
EMITTER_TEST_SRC := test/emitter_tests.c
EMITTER_TEST_BIN := $(BUILD_DIR)/emitter_tests
EMITTER_SRCS := src/VM/emitter.c $(LIBS_DIR)/libmemory.c
TEST_BINS := $(VM_TEST_BINS) $(EMITTER_TEST_BIN)

compile_flags:
	@printf '%s\n' $(INCLUDE_DIRS) -I$(LIBS_DIR) $(TEST_CFLAGS) > $@.txt
	$(MAKE) -C src/GFX $@
	$(MAKE) -C src/GUI $@

$(BUILD_DIR):
	mkdir -p $@

$(BUILD_DIR)/resource_tests $(BUILD_DIR)/surface_tests $(BUILD_DIR)/ogd_tests: test/resource_utils.h

$(BUILD_DIR)/resource_tests: src/INPUT/input.c include/INPUT/input.h

$(BUILD_DIR)/surface_tests $(BUILD_DIR)/ogd_tests: src/GUI/surface.c src/GUI/ogd.c src/GUI/ogd_render.c src/GUI/ogd_input.c src/GUI/internal.h include/GUI/desktop.h include/GUI/surface.h include/GUI/ogd.h include/INPUT/input.h

$(BUILD_DIR)/%_tests: test/%_tests.c $(VM_SRCS) $(VM_HEADERS) | $(BUILD_DIR)
	$(CC) $(TEST_CFLAGS) $(INCLUDE_DIRS) -I$(LIBS_DIR) $(filter %.c,$^) -o $@

$(EMITTER_TEST_BIN): $(EMITTER_TEST_SRC) $(LIBS_DIR)/libtest.h $(EMITTER_SRCS) include/VM/emitter.h include/VM/vm.h $(LIBS_DIR)/libmemory.h | $(BUILD_DIR)
	$(CC) $(EMITTER_CFLAGS) $(INCLUDE_DIRS) -I$(LIBS_DIR) -o $@ $(EMITTER_SRCS) $(EMITTER_TEST_SRC)

test: $(TEST_BINS)
	@for bin in $(TEST_BINS); do \
		echo "Running $$bin"; \
		$$bin || exit $$?; \
	done

clean:
	rm -rf $(BUILD_DIR)

.PHONY: compile_flags test clean
