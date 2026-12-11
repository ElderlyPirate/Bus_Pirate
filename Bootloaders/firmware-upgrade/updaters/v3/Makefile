# SPDX-License-Identifier: GPL-3.0-or-later
# Bus Pirate v3 legacy ds30/5.0 -> P24QP bootloader updater.
# The combined updater embeds the GPL-3.0-or-later P24QP loader image.
XC16 ?= xc16-
PYTHON ?= python
LOADER_HEX ?= ../../../v3/build/bpv3-bootloader.hex
BUILD := build
GENERATED := $(BUILD)/image_data.c $(BUILD)/image_meta.h $(BUILD)/image_manifest.json

.PHONY: all clean image
all: $(BUILD)/bp3-updater.hex

$(BUILD):
	cmake -E make_directory $(BUILD)

$(BUILD)/.image.stamp: $(LOADER_HEX) ../tools/make_image.py | $(BUILD)
	$(PYTHON) ../tools/make_image.py --target v3 --hex "$(LOADER_HEX)" --out $(BUILD)
	cmake -E touch $@

$(GENERATED): $(BUILD)/.image.stamp

$(BUILD)/bp3-updater.elf: main.c flash.c image.c image.h flash.h \
		p24FJ64GA002_updater.gld $(GENERATED)
	"$(XC16)gcc" -mcpu=24FJ64GA002 -O1 -msmall-code -std=gnu99 -Wall -Wextra -Werror \
		-I$(BUILD) -I. \
		-Wl,--script=p24FJ64GA002_updater.gld,-Map=$(BUILD)/bp3-updater.map \
		main.c flash.c image.c $(BUILD)/image_data.c -o $@

$(BUILD)/bp3-updater.hex: $(BUILD)/bp3-updater.elf ../tools/make_updater_manifest.py
	"$(XC16)bin2hex" -a $<
	$(PYTHON) ../tools/make_updater_manifest.py --target v3 --hex $@ \
		--image-manifest $(BUILD)/image_manifest.json --out $(BUILD)/manifest.json

image: $(GENERATED)

clean:
	cmake -E rm -rf $(BUILD)
