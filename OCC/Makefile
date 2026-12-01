SYSTEM_DIR ?= ../SYSTEM
LIBS_DIR ?= ../LIBS
CFLAGS := -std=c11 -g -fno-common -Wall -Wno-switch -iquote include -I$(SYSTEM_DIR)/include
BUILD_DIR ?= build

SRC_FILES := $(wildcard src/*.c)
OBJ_FILES := $(patsubst src/%.c,$(BUILD_DIR)/obj/%.o,$(SRC_FILES))
OCC_BIN := $(BUILD_DIR)/bin/occ

SYSTEM_SRC := $(wildcard $(SYSTEM_DIR)/src/*/*.c)
SYSTEM_HEADERS := $(wildcard $(SYSTEM_DIR)/include/*/*.h) $(wildcard $(SYSTEM_DIR)/src/*/*.h)
SYSTEM_OBJ := $(patsubst $(SYSTEM_DIR)/src/%.c,$(BUILD_DIR)/obj-system/%.o,$(SYSTEM_SRC))
SYSTEM_LIB := $(BUILD_DIR)/lib/libsystem.a

TEST_SRC := $(wildcard test/*.c)
TEST_BINS := $(patsubst test/%.c,$(BUILD_DIR)/test_bin/%,$(TEST_SRC))
TEST_LIST := $(BUILD_DIR)/test_list.h
TEST_HEADERS := $(wildcard test/*.h) test/pragma_once.inc $(TEST_LIST) $(LIBS_DIR)/libtest.h

STAGE2_DIR := $(BUILD_DIR)/stage2
STAGE2_OBJS := $(patsubst src/%.c,$(STAGE2_DIR)/obj/%.o,$(SRC_FILES))
STAGE2_BIN := $(STAGE2_DIR)/bin/occ
STAGE2_TEST_BINS := $(patsubst test/%.c,$(STAGE2_DIR)/test_bin/%,$(TEST_SRC))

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

$(TEST_LIST): test/tests.c
	@mkdir -p $(dir $@)
	@{ \
		echo 'static const char *test_names[] = {'; \
		sed -n 's/^TEST("\([^"]*\)").*/    "\1",/p' $<; \
		echo '};'; \
		echo '#define TEST_COUNT (sizeof(test_names) / sizeof(test_names[0]))'; \
	} > $@

$(BUILD_DIR)/test_bin/%: test/%.c $(TEST_HEADERS) test/common $(OCC_BIN)
	@mkdir -p $(dir $@)
	$(OCC_BIN) -Iinclude -Itest -I$(LIBS_DIR) -c -o $@.o $<
	$(CC) -pthread -I$(BUILD_DIR) -o $@ $@.o -xc test/common

test: $(TEST_BINS)
	@failed=0; \
	for bin in $(TEST_BINS); do \
		echo "Running $$bin"; \
		$$bin || failed=1; \
	done; \
	test/driver.sh $(OCC_BIN) || failed=1; \
	exit $$failed

test-all: test test-stage2

$(STAGE2_BIN): $(STAGE2_OBJS) $(SYSTEM_LIB)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS)

$(STAGE2_DIR)/obj/%.o: src/%.c include/occ.h $(OCC_BIN)
	@mkdir -p $(dir $@)
	$(OCC_BIN) -Iinclude -c -o $@ $<

$(STAGE2_DIR)/test_bin/%: test/%.c $(TEST_HEADERS) test/common $(STAGE2_BIN)
	@mkdir -p $(dir $@)
	$(STAGE2_BIN) -Iinclude -Itest -I$(LIBS_DIR) -c -o $@.o $<
	$(CC) -pthread -I$(BUILD_DIR) -o $@ $@.o -xc test/common

test-stage2: $(STAGE2_TEST_BINS)
	@failed=0; \
	for bin in $(STAGE2_TEST_BINS); do \
		echo "Running $$bin"; \
		$$bin || failed=1; \
	done; \
	test/driver.sh $(STAGE2_BIN) || failed=1; \
	exit $$failed

clean:
	rm -rf $(BUILD_DIR) tmp*

compile_flags:
	@printf '%s\n' $(CFLAGS) > $@.txt

.PHONY: all test clean test-all test-stage2 compile_flags
