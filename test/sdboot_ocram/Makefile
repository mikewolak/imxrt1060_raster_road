# OCRAM boot test - NO DCD needed
CC = arm-none-eabi-gcc
OBJCOPY = arm-none-eabi-objcopy

CFLAGS = -mcpu=cortex-m7 -mthumb -Os -g -nostdlib -ffreestanding
LDFLAGS = -T link.ld -nostdlib -Wl,--nmagic

all: test.bin

test.elf: main.c link.ld
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ main.c

test.bin: test.elf
	$(OBJCOPY) -O binary $< $@
	@echo "Built test.bin for OCRAM at 0x20201000"
	@echo "  Use: ./tools/fw_send 10.0.1.1 test/sdboot_ocram/test.bin 0x20201000"
	@arm-none-eabi-size test.elf

clean:
	rm -f test.elf test.bin

.PHONY: all clean
