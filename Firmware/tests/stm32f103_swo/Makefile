# SPDX-FileCopyrightText: 2026 Bus Pirate contributors
# SPDX-License-Identifier: Apache-2.0

# Build the STM32F103RBT6 SWO/ITM test image.  Override ARM_PREFIX if the
# toolchain is not on PATH:
#
#   make ARM_PREFIX=C:/msys64/ucrt64/bin/arm-none-eabi-

ARM_PREFIX ?= arm-none-eabi-
CC := $(ARM_PREFIX)gcc
OBJCOPY := $(ARM_PREFIX)objcopy

CFLAGS := -mcpu=cortex-m3 -mthumb -O2 -g -ffreestanding -fno-builtin \
          -Wall -Wextra -Werror -nostdlib -nostartfiles
LDFLAGS := -T stm32f103rbt6.ld -Wl,--gc-sections -Wl,-Map=stm32f103_swo.map

OBJECTS := startup.o main.o

.PHONY: all clean
all: stm32f103_swo.bin

stm32f103_swo.elf: $(OBJECTS) stm32f103rbt6.ld
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(OBJECTS)

stm32f103_swo.bin: stm32f103_swo.elf
	$(OBJCOPY) -O binary $< $@

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

%.o: %.S
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -f $(OBJECTS) stm32f103_swo.elf stm32f103_swo.bin stm32f103_swo.map
