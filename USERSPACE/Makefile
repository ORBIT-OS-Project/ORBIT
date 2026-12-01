BUILD_DIR ?= build
OUTPUT ?= $(BUILD_DIR)/initrd.tar.gz
OASM_SOURCE ?= ../OASM
OASM_BUILD := $(abspath $(BUILD_DIR)/oasm)
OASM ?= $(OASM_BUILD)/bin/oasm
OASM_DEP := $(filter $(OASM_BUILD)/bin/oasm,$(OASM))
PROGRAMS := $(patsubst apps/%.oasm,$(BUILD_DIR)/apps/%.orb,$(wildcard apps/*.oasm))

.PHONY: all clean FORCE

all: $(OUTPUT)

$(OASM_BUILD)/bin/oasm: FORCE
	$(MAKE) -C "$(OASM_SOURCE)" BUILD_DIR="$(OASM_BUILD)"

$(BUILD_DIR)/apps/%.orb: apps/%.oasm $(OASM_DEP)
	mkdir -p "$(@D)"
	$(OASM) -o "$@" "$<"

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
	rm -rf "$(BUILD_DIR)/apps" "$(OASM_BUILD)"
	rm -f "$(OUTPUT)"
