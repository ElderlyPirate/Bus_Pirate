# SPDX-License-Identifier: Apache-2.0
# Bus Pirate v4 legacy CDC/ds30/5.0 -> USB DFU bootloader updater.
# The embedded DFU loader retains CC0, Apache-2.0 and CC-BY-3.0 portions;
# see ../../../v4/COPYING-USB.txt and ../../../NOTICE.
XC16 ?= xc16-
PYTHON ?= python
LOADER_HEX ?= ../../../v4/build/bpv4-bootloader.hex
BUILD := build
GENERATED := $(BUILD)/image_data.c $(BUILD)/image_meta.h $(BUILD)/image_manifest.json

.PHONY: all clean image
all: $(BUILD)/bp4-updater.hex

$(BUILD):
	cmake -E make_directory $(BUILD)

$(BUILD)/.image.stamp: $(LOADER_HEX) ../tools/make_image.py | $(BUILD)
	$(PYTHON) ../tools/make_image.py --target v4 --hex "$(LOADER_HEX)" --out $(BUILD)
	cmake -E touch $@

$(GENERATED): $(BUILD)/.image.stamp

$(BUILD)/bp4-updater.elf: main.c flash.c image.c entry.s image.h flash.h \
		p24FJ256GB106_updater.gld $(GENERATED)
	"$(XC16)gcc" -mcpu=24FJ256GB106 -O1 -msmall-code -std=gnu99 \
		-Wall -Wextra -Werror -I$(BUILD) -I. \
		-Wl,--script=p24FJ256GB106_updater.gld,-Map=$(BUILD)/bp4-updater.map \
		main.c flash.c image.c entry.s $(BUILD)/image_data.c -o $@

$(BUILD)/bp4-updater.hex: $(BUILD)/bp4-updater.elf ../tools/make_updater_manifest.py
	"$(XC16)bin2hex" -a $<
	$(PYTHON) ../tools/make_updater_manifest.py --target v4 --hex $@ \
		--image-manifest $(BUILD)/image_manifest.json --out $(BUILD)/manifest.json

image: $(GENERATED)

clean:
	cmake -E rm -rf $(BUILD)
