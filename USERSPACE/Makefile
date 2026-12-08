BUILD_DIR ?= build
OUTPUT ?= $(BUILD_DIR)/initrd.tar.gz
OCC_SOURCE ?= ../OCC
SYSTEM_DIR ?= ../SYSTEM
LIBC_DIR ?= libc
OCC_BUILD := $(abspath $(BUILD_DIR)/occ)
OCC ?= $(OCC_BUILD)/bin/occ
OCC_DEP := $(filter $(OCC_BUILD)/bin/occ,$(OCC))
LIBC_SRCS := $(wildcard $(LIBC_DIR)/src/*.c)
LIBC_OBJS := $(patsubst $(LIBC_DIR)/src/%.c,$(BUILD_DIR)/libc/%.o,$(LIBC_SRCS))
LIBC_HEADERS := $(wildcard $(LIBC_DIR)/include/*.h) $(wildcard $(LIBC_DIR)/include/orbit/*.h)
APPS := $(sort $(patsubst apps/%/Makefile,%,$(wildcard apps/*/Makefile)))
PROGRAMS := $(patsubst %,$(BUILD_DIR)/apps/%.orb,$(APPS))
APP_HEADERS := $(LIBC_HEADERS) $(SYSTEM_DIR)/include/CORE/fs.h \
               $(SYSTEM_DIR)/include/GUI/ogd.h $(SYSTEM_DIR)/include/GUI/surface.h \
               $(OCC_SOURCE)/include/stdint.h $(OCC_SOURCE)/include/stddef.h \
               $(OCC_SOURCE)/include/stdbool.h
OCC_INCLUDES := -I"$(LIBC_DIR)/include" -I"$(SYSTEM_DIR)/include" -I"$(OCC_SOURCE)/include"

.PHONY: all clean FORCE

all: $(OUTPUT)

$(OCC_BUILD)/bin/occ: FORCE
	$(MAKE) -C "$(OCC_SOURCE)" BUILD_DIR="$(OCC_BUILD)" SYSTEM_DIR="$(abspath $(SYSTEM_DIR))"

$(BUILD_DIR)/libc/%.o: $(LIBC_DIR)/src/%.c $(APP_HEADERS) $(OCC_DEP) Makefile
	mkdir -p "$(@D)"
	$(OCC) -c $(OCC_INCLUDES) -o "$@" "$<"

$(BUILD_DIR)/apps/%.orb: $(LIBC_OBJS) $(APP_HEADERS) $(OCC_DEP) Makefile FORCE
	$(MAKE) -C "apps/$*" \
		BUILD_DIR="$(abspath $(BUILD_DIR))/apps/$*" \
		OUTPUT="$(abspath $@)" \
		OCC="$(abspath $(OCC))" \
		OCC_SOURCE="$(abspath $(OCC_SOURCE))" \
		SYSTEM_DIR="$(abspath $(SYSTEM_DIR))" \
		LIBC_DIR="$(abspath $(LIBC_DIR))" \
		LIBC_OBJS="$(abspath $(LIBC_OBJS))"

$(OUTPUT): $(PROGRAMS) FORCE
	mkdir -p "$(@D)"
	set -e; \
	stage=$$(mktemp -d "$(@D)/.initrd.XXXXXX"); \
	trap 'rm -rf "$$stage"' 0; \
	mkdir -p "$$stage/apps" "$$stage/assets" "$$stage/config"; \
	for program in $(PROGRAMS); do cp "$$program" "$$stage/apps/"; done; \
	for dir in assets config; do \
		if [ -d "$$dir" ]; then cp -R "$$dir/." "$$stage/$$dir/"; fi; \
	done; \
	tar --format=ustar --sort=name --mtime=@0 --owner=0 --group=0 \
		-C "$$stage" -cf "$$stage/initrd.tar" apps assets config; \
	gzip -n -c "$$stage/initrd.tar" > "$$stage/initrd.tar.gz"; \
	if ! cmp -s "$$stage/initrd.tar.gz" "$@"; then mv "$$stage/initrd.tar.gz" "$@"; fi

clean:
	rm -rf "$(BUILD_DIR)/apps" "$(BUILD_DIR)/libc" "$(OCC_BUILD)"
	rm -f "$(OUTPUT)"
