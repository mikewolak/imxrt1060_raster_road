# MIMXRT1060-EVK BSP Makefile
# Simplified build interface for standalone BSP

BUILD_TYPE ?= flexspi_nor_debug
BUILD_DIR = build/$(BUILD_TYPE)
LINKSERVER = /usr/local/LinkServer_25.6.131/LinkServer
TARGET = MIMXRT1062xxxxA:MIMXRT1060-EVKB
ELF = $(BUILD_DIR)/mimxrt1060-evk-demo.elf

.PHONY: all clean program debug rebuild

all: $(ELF)

$(BUILD_DIR)/Makefile:
	@mkdir -p $(BUILD_DIR)
	cd $(BUILD_DIR) && cmake ../.. \
		-DCMAKE_TOOLCHAIN_FILE=../../armgcc/toolchain.cmake \
		-DCMAKE_BUILD_TYPE=$(BUILD_TYPE)

$(ELF): $(BUILD_DIR)/Makefile
	$(MAKE) -C $(BUILD_DIR) -j$$(nproc)

clean:
	rm -rf build

rebuild: clean all

program: $(ELF)
	$(LINKSERVER) flash "$(TARGET)" load $(ELF)

debug: $(ELF)
	$(LINKSERVER) gdbserver --no-reset "$(TARGET)" &
	arm-none-eabi-gdb $(ELF) -ex "target remote :3333"

# Build variants
flexspi_nor_debug:
	$(MAKE) BUILD_TYPE=flexspi_nor_debug all

flexspi_nor_release:
	$(MAKE) BUILD_TYPE=flexspi_nor_release all

ram_debug:
	$(MAKE) BUILD_TYPE=ram_debug all

sdram_debug:
	$(MAKE) BUILD_TYPE=sdram_debug all
