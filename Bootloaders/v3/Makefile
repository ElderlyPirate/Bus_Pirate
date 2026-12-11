# SPDX-FileCopyrightText: 2026 Bus Pirate contributors
# SPDX-License-Identifier: Apache-2.0
# Original #214 V3 bootloader build; see ../NOTICE and
# ../../LICENSES/Apache-2.0.txt.

XC16 ?= xc16-
.PHONY: all clean
all: build/bpv3-bootloader.hex
build:
	cmake -E make_directory build
build/bpv3-bootloader.elf: p24qp.s config.c p24FJ64GA002.gld | build
	"$(XC16)gcc" -mcpu=24FJ64GA002 -nostartfiles -nostdlib -Wall -Wextra -Werror -Wa,--fatal-warnings -I. -Wl,--no-data-init,--script=p24FJ64GA002.gld,-Map=build/bpv3-bootloader.map p24qp.s config.c -o $@
build/bpv3-bootloader.hex: build/bpv3-bootloader.elf
	"$(XC16)bin2hex" -a $<
clean:
	cmake -E rm -rf build
