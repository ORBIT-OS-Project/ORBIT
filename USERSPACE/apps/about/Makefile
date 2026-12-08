APP_NAME := about
PACKAGE_NAME := About ORBIT
PACKAGE_AUTHOR := ORBIT
PACKAGE_VERSION := 1.0

USERSPACE_DIR ?= ../..
OCC_SOURCE ?= $(USERSPACE_DIR)/../OCC
SYSTEM_DIR ?= $(USERSPACE_DIR)/../SYSTEM
LIBC_DIR ?= $(USERSPACE_DIR)/libc
BUILD_DIR ?= build
OUTPUT ?= $(BUILD_DIR)/$(APP_NAME).orb
OCC ?= $(USERSPACE_DIR)/build/occ/bin/occ
LIBC_OBJS ?= $(patsubst $(LIBC_DIR)/src/%.c,$(USERSPACE_DIR)/build/libc/%.o,$(wildcard $(LIBC_DIR)/src/*.c))

SRCS := $(sort $(wildcard src/*.c))
OBJS := $(patsubst src/%.c,$(BUILD_DIR)/obj/%.o,$(SRCS))
HEADERS := $(wildcard include/*.h) \
           $(wildcard $(LIBC_DIR)/include/*.h) \
           $(wildcard $(LIBC_DIR)/include/orbit/*.h) \
           $(SYSTEM_DIR)/include/CORE/fs.h \
           $(SYSTEM_DIR)/include/GUI/ogd.h \
           $(SYSTEM_DIR)/include/GUI/surface.h \
           $(OCC_SOURCE)/include/stdint.h \
           $(OCC_SOURCE)/include/stddef.h \
           $(OCC_SOURCE)/include/stdbool.h
OCC_INCLUDES := -Iinclude -I"$(LIBC_DIR)/include" -I"$(SYSTEM_DIR)/include" -I"$(OCC_SOURCE)/include"

.PHONY: all clean

all: $(OUTPUT)

$(BUILD_DIR)/obj/%.o: src/%.c $(HEADERS) $(OCC) Makefile
	mkdir -p "$(@D)"
	$(OCC) -c $(OCC_INCLUDES) -o "$@" "$<"

$(OUTPUT): $(OBJS) $(LIBC_OBJS) $(OCC) Makefile
	mkdir -p "$(@D)"
	$(OCC) --package-name "$(PACKAGE_NAME)" \
		--package-author "$(PACKAGE_AUTHOR)" \
		--package-version "$(PACKAGE_VERSION)" \
		-o "$@" $(OBJS) $(LIBC_OBJS)

clean:
	rm -rf "$(BUILD_DIR)"
