# MIMXRT1060-EVK BSP Makefile
# Standalone GNU Make build - no CMake required

# Toolchain
CROSS_COMPILE ?= arm-none-eabi-
CC      = $(CROSS_COMPILE)gcc
AS      = $(CROSS_COMPILE)gcc
LD      = $(CROSS_COMPILE)gcc
OBJCOPY = $(CROSS_COMPILE)objcopy
OBJDUMP = $(CROSS_COMPILE)objdump
SIZE    = $(CROSS_COMPILE)size

# Project
TARGET = mimxrt1060-evk-demo
BUILD_DIR = build

# LinkServer for flashing
LINKSERVER = /usr/local/LinkServer_25.6.131/LinkServer
BOARD = MIMXRT1062xxxxA:MIMXRT1060-EVKB

# Directories
BSP_ROOT = .
DEVICE_DIR = $(BSP_ROOT)/device
BOARD_DIR = $(BSP_ROOT)/board
APP_DIR = $(BSP_ROOT)/app
CMSIS_DIR = $(BSP_ROOT)/CMSIS
COMPONENTS_DIR = $(BSP_ROOT)/components
USB_DIR = $(BSP_ROOT)/usb
SDMMC_DIR = $(BSP_ROOT)/sdmmc
FATFS_DIR = $(BSP_ROOT)/fatfs
LWIP_DIR = $(BSP_ROOT)/lwip

# Linker script
LDSCRIPT = $(DEVICE_DIR)/gcc/MIMXRT1062xxxxx_flexspi_nor.ld

# CPU flags for Cortex-M7 with FPU
CPU_FLAGS = -mcpu=cortex-m7 -mfloat-abi=hard -mfpu=fpv5-d16 -mthumb

# C flags
CFLAGS  = $(CPU_FLAGS)
CFLAGS += -Wall -fno-common -ffunction-sections -fdata-sections -fno-builtin
CFLAGS += -g -O0 -DDEBUG
CFLAGS += -DXIP_EXTERNAL_FLASH=1 -DXIP_BOOT_HEADER_ENABLE=1
CFLAGS += -DCPU_MIMXRT1062DVL6A -DCPU_MIMXRT1062DVL6A_cm7
CFLAGS += -DSERIAL_PORT_TYPE_UART=1
CFLAGS += -DSDK_DEBUGCONSOLE=1 -D__MCUXPRESSO
CFLAGS += -std=gnu99
# USB Host defines
CFLAGS += -DUSB_STACK_BM=1
CFLAGS += -DFSL_OSA_BM_TASK_ENABLE=0
CFLAGS += -DFSL_OSA_BM_TIMER_CONFIG=0
# SD Card / FATFS defines
CFLAGS += -DSD_ENABLED
# Ethernet / LWIP defines
CFLAGS += -DENET_ENABLED
CFLAGS += -DFSL_FEATURE_PHYKSZ8081_USE_RMII50M_MODE=1

# Assembler flags
ASFLAGS = $(CPU_FLAGS) -x assembler-with-cpp
# Enable RAM function initialization (copy CodeQuickAccess from flash to ITCM)
ASFLAGS += -D__STARTUP_INITIALIZE_RAMFUNCTION

# Linker flags
LDFLAGS  = $(CPU_FLAGS)
LDFLAGS += -T$(LDSCRIPT)
LDFLAGS += --specs=nano.specs --specs=nosys.specs
LDFLAGS += -Wl,--gc-sections -Wl,-Map=$(BUILD_DIR)/$(TARGET).map
LDFLAGS += -Wl,--print-memory-usage

# Libraries
LIBS = -lm -lc -lgcc -lnosys

# Include paths
INCLUDES  = -I$(CMSIS_DIR)/Include
INCLUDES += -I$(DEVICE_DIR)
INCLUDES += -I$(DEVICE_DIR)/drivers
INCLUDES += -I$(DEVICE_DIR)/utilities
INCLUDES += -I$(DEVICE_DIR)/utilities/debug_console_lite
INCLUDES += -I$(DEVICE_DIR)/utilities/str
INCLUDES += -I$(BOARD_DIR)
INCLUDES += -I$(BOARD_DIR)/xip
INCLUDES += -I$(APP_DIR)
INCLUDES += -I$(APP_DIR)/raster_road
INCLUDES += -I$(COMPONENTS_DIR)/codec/wm8960
INCLUDES += -I$(COMPONENTS_DIR)/codec/i2c
INCLUDES += -I$(COMPONENTS_DIR)/uart
INCLUDES += -I$(COMPONENTS_DIR)/lists
INCLUDES += -I$(COMPONENTS_DIR)/i2c
INCLUDES += -I$(COMPONENTS_DIR)/osa
# USB Host includes
INCLUDES += -I$(USB_DIR)
INCLUDES += -I$(USB_DIR)/host
# SD Card / FATFS includes
INCLUDES += -I$(SDMMC_DIR)
INCLUDES += -I$(FATFS_DIR)
INCLUDES += -I$(COMPONENTS_DIR)/gpio
# Ethernet / LWIP includes
INCLUDES += -I$(LWIP_DIR)
INCLUDES += -I$(LWIP_DIR)/port
INCLUDES += -I$(LWIP_DIR)/port/arch
INCLUDES += -I$(LWIP_DIR)/src/include
INCLUDES += -I$(COMPONENTS_DIR)/phy
INCLUDES += -I$(COMPONENTS_DIR)/silicon_id

# Source files - Device
SOURCES_C  = $(DEVICE_DIR)/system_MIMXRT1062.c
SOURCES_C += $(DEVICE_DIR)/drivers/fsl_clock.c
SOURCES_C += $(DEVICE_DIR)/drivers/fsl_common.c
SOURCES_C += $(DEVICE_DIR)/drivers/fsl_common_arm.c
SOURCES_C += $(DEVICE_DIR)/drivers/fsl_gpio.c
SOURCES_C += $(DEVICE_DIR)/drivers/fsl_lpuart.c
SOURCES_C += $(DEVICE_DIR)/drivers/fsl_semc.c
SOURCES_C += $(DEVICE_DIR)/drivers/fsl_gpt.c
SOURCES_C += $(DEVICE_DIR)/drivers/fsl_cache.c
SOURCES_C += $(DEVICE_DIR)/drivers/fsl_sai.c
SOURCES_C += $(DEVICE_DIR)/drivers/fsl_sai_edma.c
SOURCES_C += $(DEVICE_DIR)/drivers/fsl_edma.c
SOURCES_C += $(DEVICE_DIR)/drivers/fsl_dmamux.c
SOURCES_C += $(DEVICE_DIR)/drivers/fsl_lpi2c.c
SOURCES_C += $(DEVICE_DIR)/drivers/fsl_elcdif.c
SOURCES_C += $(DEVICE_DIR)/drivers/fsl_pxp.c
SOURCES_C += $(DEVICE_DIR)/drivers/fsl_enet.c
SOURCES_C += $(DEVICE_DIR)/xip/fsl_flexspi_nor_boot.c
SOURCES_C += $(DEVICE_DIR)/utilities/fsl_sbrk.c
SOURCES_C += $(DEVICE_DIR)/utilities/fsl_syscall_stub.c
SOURCES_C += $(DEVICE_DIR)/utilities/debug_console_lite/fsl_debug_console.c
SOURCES_C += $(DEVICE_DIR)/utilities/debug_console_lite/fsl_assert.c
SOURCES_C += $(DEVICE_DIR)/utilities/str/fsl_str.c

# Source files - Board
SOURCES_C += $(BOARD_DIR)/board.c
SOURCES_C += $(BOARD_DIR)/clock_config.c
SOURCES_C += $(BOARD_DIR)/pin_mux.c
SOURCES_C += $(BOARD_DIR)/dcd.c
SOURCES_C += $(BOARD_DIR)/sdram.c
SOURCES_C += $(BOARD_DIR)/xip/evkmimxrt1060_flexspi_nor_config.c
SOURCES_C += $(BOARD_DIR)/lcd_driver.c
SOURCES_C += $(BOARD_DIR)/crash_screen.c
SOURCES_C += $(BOARD_DIR)/fault_handler.c

# Source files - Components
SOURCES_C += $(COMPONENTS_DIR)/uart/fsl_adapter_lpuart.c
SOURCES_C += $(COMPONENTS_DIR)/lists/fsl_component_generic_list.c
SOURCES_C += $(COMPONENTS_DIR)/codec/wm8960/fsl_wm8960.c
SOURCES_C += $(COMPONENTS_DIR)/codec/i2c/fsl_codec_i2c.c
SOURCES_C += $(COMPONENTS_DIR)/i2c/fsl_adapter_lpi2c.c
SOURCES_C += $(COMPONENTS_DIR)/gpio/fsl_adapter_igpio.c
SOURCES_C += $(COMPONENTS_DIR)/phy/fsl_phyksz8081.c
SOURCES_C += $(COMPONENTS_DIR)/silicon_id/fsl_silicon_id.c
SOURCES_C += $(COMPONENTS_DIR)/silicon_id/fsl_silicon_id_soc.c

# Source files - Application
SOURCES_C += $(APP_DIR)/main.c
SOURCES_C += $(APP_DIR)/audio_driver.c
SOURCES_C += $(APP_DIR)/audio_test_tones.c
SOURCES_C += $(APP_DIR)/sd_manager.c
SOURCES_C += $(APP_DIR)/sd_benchmark.c
SOURCES_C += $(APP_DIR)/network_manager.c
SOURCES_C += $(APP_DIR)/tcp_test.c
SOURCES_C += $(APP_DIR)/gdb_server.c
SOURCES_C += $(APP_DIR)/sd_boot_writer.c
SOURCES_C += $(APP_DIR)/firmware_receiver.c
# Raster Road demo (Pole Position style)
SOURCES_C += $(APP_DIR)/raster_road/road.c
SOURCES_C += $(APP_DIR)/raster_road/text.c
SOURCES_C += $(APP_DIR)/raster_road/raster.c
SOURCES_C += $(APP_DIR)/raster_road/sprite.c
SOURCES_C += $(APP_DIR)/raster_road/trackmap.c
SOURCES_C += $(APP_DIR)/raster_road/billboard.c
SOURCES_C += $(APP_DIR)/raster_road/mercator.c

# Source files - SDMMC (SD card driver)
SOURCES_C += $(SDMMC_DIR)/fsl_sd.c
SOURCES_C += $(SDMMC_DIR)/fsl_sdmmc_common.c
SOURCES_C += $(SDMMC_DIR)/fsl_sdmmc_host.c
SOURCES_C += $(SDMMC_DIR)/fsl_sdmmc_osa.c
SOURCES_C += $(SDMMC_DIR)/fsl_usdhc.c
SOURCES_C += $(SDMMC_DIR)/sdmmc_config.c

# Source files - FATFS (filesystem)
SOURCES_C += $(FATFS_DIR)/ff.c
SOURCES_C += $(FATFS_DIR)/diskio.c
SOURCES_C += $(FATFS_DIR)/ffsystem.c
SOURCES_C += $(FATFS_DIR)/ffunicode.c
SOURCES_C += $(FATFS_DIR)/fsl_sd_disk.c

# Source files - USB Host (keyboard, mouse, gamepad, hub)
SOURCES_C += $(USB_DIR)/usb_input.c
SOURCES_C += $(USB_DIR)/usb_phy.c
SOURCES_C += $(USB_DIR)/host/usb_host_ehci.c
SOURCES_C += $(USB_DIR)/host/usb_host_hci.c
SOURCES_C += $(USB_DIR)/host/usb_host_devices.c
SOURCES_C += $(USB_DIR)/host/usb_host_framework.c
SOURCES_C += $(USB_DIR)/host/usb_host_hid.c
# Hub support disabled for now - enable in usb_host_config.h and uncomment below
#SOURCES_C += $(USB_DIR)/host/usb_host_hub.c
#SOURCES_C += $(USB_DIR)/host/usb_host_hub_app.c

# Source files - LWIP core
SOURCES_C += $(LWIP_DIR)/src/core/init.c
SOURCES_C += $(LWIP_DIR)/src/core/def.c
SOURCES_C += $(LWIP_DIR)/src/core/dns.c
SOURCES_C += $(LWIP_DIR)/src/core/inet_chksum.c
SOURCES_C += $(LWIP_DIR)/src/core/ip.c
SOURCES_C += $(LWIP_DIR)/src/core/mem.c
SOURCES_C += $(LWIP_DIR)/src/core/memp.c
SOURCES_C += $(LWIP_DIR)/src/core/netif.c
SOURCES_C += $(LWIP_DIR)/src/core/pbuf.c
SOURCES_C += $(LWIP_DIR)/src/core/raw.c
SOURCES_C += $(LWIP_DIR)/src/core/stats.c
SOURCES_C += $(LWIP_DIR)/src/core/sys.c
SOURCES_C += $(LWIP_DIR)/src/core/altcp.c
SOURCES_C += $(LWIP_DIR)/src/core/altcp_alloc.c
SOURCES_C += $(LWIP_DIR)/src/core/altcp_tcp.c
SOURCES_C += $(LWIP_DIR)/src/core/tcp.c
SOURCES_C += $(LWIP_DIR)/src/core/tcp_in.c
SOURCES_C += $(LWIP_DIR)/src/core/tcp_out.c
SOURCES_C += $(LWIP_DIR)/src/core/timeouts.c
SOURCES_C += $(LWIP_DIR)/src/core/udp.c
# LWIP IPv4
SOURCES_C += $(LWIP_DIR)/src/core/ipv4/autoip.c
SOURCES_C += $(LWIP_DIR)/src/core/ipv4/dhcp.c
SOURCES_C += $(LWIP_DIR)/src/core/ipv4/etharp.c
SOURCES_C += $(LWIP_DIR)/src/core/ipv4/icmp.c
SOURCES_C += $(LWIP_DIR)/src/core/ipv4/igmp.c
SOURCES_C += $(LWIP_DIR)/src/core/ipv4/ip4.c
SOURCES_C += $(LWIP_DIR)/src/core/ipv4/ip4_addr.c
SOURCES_C += $(LWIP_DIR)/src/core/ipv4/ip4_frag.c
# LWIP netif
SOURCES_C += $(LWIP_DIR)/src/netif/ethernet.c
# LWIP port (ethernetif for ENET)
SOURCES_C += $(LWIP_DIR)/port/ethernetif.c
SOURCES_C += $(LWIP_DIR)/port/enet_ethernetif.c
SOURCES_C += $(LWIP_DIR)/port/enet_ethernetif_kinetis.c
SOURCES_C += $(LWIP_DIR)/port/sys_arch.c

# Source files - OS Abstraction (bare-metal)
SOURCES_C += $(COMPONENTS_DIR)/osa/fsl_os_abstraction_bm.c

# Assembly sources
SOURCES_S  = $(DEVICE_DIR)/gcc/startup_MIMXRT1062.S
SOURCES_S += $(DEVICE_DIR)/utilities/fsl_memcpy.S

# Object files
OBJECTS  = $(addprefix $(BUILD_DIR)/,$(notdir $(SOURCES_C:.c=.o)))
OBJECTS += $(addprefix $(BUILD_DIR)/,$(notdir $(SOURCES_S:.S=.o)))

# VPATH for source lookup
VPATH  = $(sort $(dir $(SOURCES_C)))
VPATH += $(sort $(dir $(SOURCES_S)))

# Output files
ELF = $(BUILD_DIR)/$(TARGET).elf
BIN = $(BUILD_DIR)/$(TARGET).bin
HEX = $(BUILD_DIR)/$(TARGET).hex

#------------------------------------------------------------------------------
# Targets
#------------------------------------------------------------------------------

.PHONY: all clean program debug rebuild size

all: $(ELF) $(BIN) $(HEX) size

$(BUILD_DIR):
	mkdir -p $@

$(BUILD_DIR)/%.o: %.c | $(BUILD_DIR)
	@echo "CC  $<"
	@$(CC) $(CFLAGS) $(INCLUDES) -c $< -o $@

$(BUILD_DIR)/%.o: %.S | $(BUILD_DIR)
	@echo "AS  $<"
	@$(AS) $(ASFLAGS) $(INCLUDES) -c $< -o $@

$(ELF): $(OBJECTS)
	@echo "LD  $@"
	@$(LD) $(LDFLAGS) $(OBJECTS) $(LIBS) -o $@

$(BIN): $(ELF)
	@echo "BIN $@"
	@$(OBJCOPY) -O binary $< $@

$(HEX): $(ELF)
	@echo "HEX $@"
	@$(OBJCOPY) -O ihex $< $@

size: $(ELF)
	@$(SIZE) $<

clean:
	rm -rf $(BUILD_DIR)

rebuild: clean all

program: $(ELF)
	$(LINKSERVER) flash "$(BOARD)" load $<

debug: $(ELF)
	$(LINKSERVER) gdbserver --no-reset "$(BOARD)" &
	$(CROSS_COMPILE)gdb $< -ex "target remote :3333"

# Print variables for debugging
print-%:
	@echo $* = $($*)

#------------------------------------------------------------------------------
# Debug Monitor Build (RAM-only, fits in ITCM for full hardware breakpoints)
#------------------------------------------------------------------------------
# This builds a minimal debug monitor that:
# - Runs entirely from ITCM (0x00000000) where FPB breakpoints work
# - Provides network + GDB server for remote debugging
# - Can upload and execute user code in SDRAM
# - No audio, USB, SD card, or demo code - just the essentials
#------------------------------------------------------------------------------

MONITOR_TARGET = debug-monitor
MONITOR_BUILD_DIR = build-monitor
MONITOR_LDSCRIPT = $(DEVICE_DIR)/gcc/MIMXRT1062xxxxx_monitor_ocram.ld

# Monitor C flags - no XIP flash, no USB, no SD
MONITOR_CFLAGS  = $(CPU_FLAGS)
MONITOR_CFLAGS += -Wall -fno-common -ffunction-sections -fdata-sections -fno-builtin
MONITOR_CFLAGS += -g -Os -DDEBUG
MONITOR_CFLAGS += -DCPU_MIMXRT1062DVL6A -DCPU_MIMXRT1062DVL6A_cm7
MONITOR_CFLAGS += -DSERIAL_PORT_TYPE_UART=1
MONITOR_CFLAGS += -DSDK_DEBUGCONSOLE=1 -D__MCUXPRESSO
MONITOR_CFLAGS += -std=gnu99
MONITOR_CFLAGS += -DENET_ENABLED
MONITOR_CFLAGS += -DFSL_FEATURE_PHYKSZ8081_USE_RMII50M_MODE=1
MONITOR_CFLAGS += -DDEBUG_MONITOR_BUILD=1

# Monitor linker flags
MONITOR_LDFLAGS  = $(CPU_FLAGS)
MONITOR_LDFLAGS += -T$(MONITOR_LDSCRIPT)
MONITOR_LDFLAGS += --specs=nano.specs --specs=nosys.specs
MONITOR_LDFLAGS += -Wl,--gc-sections -Wl,-Map=$(MONITOR_BUILD_DIR)/$(MONITOR_TARGET).map
MONITOR_LDFLAGS += -Wl,--print-memory-usage

# Monitor sources - minimal set for network + GDB debugging
MONITOR_SOURCES_C  = $(DEVICE_DIR)/system_MIMXRT1062.c
MONITOR_SOURCES_C += $(DEVICE_DIR)/drivers/fsl_clock.c
MONITOR_SOURCES_C += $(DEVICE_DIR)/drivers/fsl_common.c
MONITOR_SOURCES_C += $(DEVICE_DIR)/drivers/fsl_common_arm.c
MONITOR_SOURCES_C += $(DEVICE_DIR)/drivers/fsl_gpio.c
MONITOR_SOURCES_C += $(DEVICE_DIR)/drivers/fsl_lpuart.c
MONITOR_SOURCES_C += $(DEVICE_DIR)/drivers/fsl_semc.c
MONITOR_SOURCES_C += $(DEVICE_DIR)/drivers/fsl_gpt.c
MONITOR_SOURCES_C += $(DEVICE_DIR)/drivers/fsl_cache.c
MONITOR_SOURCES_C += $(DEVICE_DIR)/drivers/fsl_elcdif.c
MONITOR_SOURCES_C += $(DEVICE_DIR)/drivers/fsl_enet.c
MONITOR_SOURCES_C += $(DEVICE_DIR)/utilities/fsl_sbrk.c
MONITOR_SOURCES_C += $(DEVICE_DIR)/utilities/fsl_syscall_stub.c
MONITOR_SOURCES_C += $(DEVICE_DIR)/utilities/debug_console_lite/fsl_debug_console.c
MONITOR_SOURCES_C += $(DEVICE_DIR)/utilities/debug_console_lite/fsl_assert.c
MONITOR_SOURCES_C += $(DEVICE_DIR)/utilities/str/fsl_str.c
# Board
MONITOR_SOURCES_C += $(BOARD_DIR)/board.c
MONITOR_SOURCES_C += $(BOARD_DIR)/clock_config.c
MONITOR_SOURCES_C += $(BOARD_DIR)/pin_mux.c
MONITOR_SOURCES_C += $(BOARD_DIR)/dcd.c
MONITOR_SOURCES_C += $(BOARD_DIR)/sdram.c
MONITOR_SOURCES_C += $(BOARD_DIR)/lcd_driver.c
MONITOR_SOURCES_C += $(BOARD_DIR)/crash_screen.c
MONITOR_SOURCES_C += $(BOARD_DIR)/fault_handler.c
# Components
MONITOR_SOURCES_C += $(COMPONENTS_DIR)/uart/fsl_adapter_lpuart.c
MONITOR_SOURCES_C += $(COMPONENTS_DIR)/lists/fsl_component_generic_list.c
MONITOR_SOURCES_C += $(COMPONENTS_DIR)/phy/fsl_phyksz8081.c
MONITOR_SOURCES_C += $(COMPONENTS_DIR)/silicon_id/fsl_silicon_id.c
MONITOR_SOURCES_C += $(COMPONENTS_DIR)/silicon_id/fsl_silicon_id_soc.c
# Application - debug monitor main
MONITOR_SOURCES_C += $(APP_DIR)/debug_monitor.c
MONITOR_SOURCES_C += $(APP_DIR)/network_manager.c
MONITOR_SOURCES_C += $(APP_DIR)/gdb_server.c
# LWIP core (minimal)
MONITOR_SOURCES_C += $(LWIP_DIR)/src/core/init.c
MONITOR_SOURCES_C += $(LWIP_DIR)/src/core/def.c
MONITOR_SOURCES_C += $(LWIP_DIR)/src/core/inet_chksum.c
MONITOR_SOURCES_C += $(LWIP_DIR)/src/core/ip.c
MONITOR_SOURCES_C += $(LWIP_DIR)/src/core/mem.c
MONITOR_SOURCES_C += $(LWIP_DIR)/src/core/memp.c
MONITOR_SOURCES_C += $(LWIP_DIR)/src/core/netif.c
MONITOR_SOURCES_C += $(LWIP_DIR)/src/core/pbuf.c
MONITOR_SOURCES_C += $(LWIP_DIR)/src/core/tcp.c
MONITOR_SOURCES_C += $(LWIP_DIR)/src/core/tcp_in.c
MONITOR_SOURCES_C += $(LWIP_DIR)/src/core/tcp_out.c
MONITOR_SOURCES_C += $(LWIP_DIR)/src/core/timeouts.c
MONITOR_SOURCES_C += $(LWIP_DIR)/src/core/ipv4/etharp.c
MONITOR_SOURCES_C += $(LWIP_DIR)/src/core/ipv4/icmp.c
MONITOR_SOURCES_C += $(LWIP_DIR)/src/core/ipv4/ip4.c
MONITOR_SOURCES_C += $(LWIP_DIR)/src/core/ipv4/ip4_addr.c
MONITOR_SOURCES_C += $(LWIP_DIR)/src/core/ipv4/ip4_frag.c
MONITOR_SOURCES_C += $(LWIP_DIR)/src/core/udp.c
MONITOR_SOURCES_C += $(LWIP_DIR)/src/core/raw.c
MONITOR_SOURCES_C += $(LWIP_DIR)/src/netif/ethernet.c
MONITOR_SOURCES_C += $(LWIP_DIR)/port/ethernetif.c
MONITOR_SOURCES_C += $(LWIP_DIR)/port/enet_ethernetif.c
MONITOR_SOURCES_C += $(LWIP_DIR)/port/enet_ethernetif_kinetis.c
MONITOR_SOURCES_C += $(LWIP_DIR)/port/sys_arch.c

# Monitor assembly
MONITOR_SOURCES_S  = $(DEVICE_DIR)/gcc/startup_MIMXRT1062.S
MONITOR_SOURCES_S += $(DEVICE_DIR)/utilities/fsl_memcpy.S

# Monitor objects
MONITOR_OBJECTS  = $(addprefix $(MONITOR_BUILD_DIR)/,$(notdir $(MONITOR_SOURCES_C:.c=.o)))
MONITOR_OBJECTS += $(addprefix $(MONITOR_BUILD_DIR)/,$(notdir $(MONITOR_SOURCES_S:.S=.o)))

# Monitor VPATH
MONITOR_VPATH  = $(sort $(dir $(MONITOR_SOURCES_C)))
MONITOR_VPATH += $(sort $(dir $(MONITOR_SOURCES_S)))

# Monitor output files
MONITOR_ELF = $(MONITOR_BUILD_DIR)/$(MONITOR_TARGET).elf
MONITOR_BIN = $(MONITOR_BUILD_DIR)/$(MONITOR_TARGET).bin

.PHONY: monitor monitor-clean monitor-size

$(MONITOR_BUILD_DIR):
	mkdir -p $@

# Pattern rules for monitor build
$(MONITOR_BUILD_DIR)/%.o: %.c | $(MONITOR_BUILD_DIR)
	@echo "CC  $<"
	@$(CC) $(MONITOR_CFLAGS) $(INCLUDES) -c $< -o $@

$(MONITOR_BUILD_DIR)/%.o: %.S | $(MONITOR_BUILD_DIR)
	@echo "AS  $<"
	@$(AS) $(ASFLAGS) $(INCLUDES) -c $< -o $@

# Need to set VPATH for monitor build
monitor: VPATH = $(MONITOR_VPATH)
monitor: $(MONITOR_ELF) $(MONITOR_BIN) monitor-size

$(MONITOR_ELF): $(MONITOR_OBJECTS)
	@echo "LD  $@"
	@$(LD) $(MONITOR_LDFLAGS) $(MONITOR_OBJECTS) $(LIBS) -o $@

$(MONITOR_BIN): $(MONITOR_ELF)
	@echo "BIN $@"
	@$(OBJCOPY) -O binary $< $@

monitor-size: $(MONITOR_ELF)
	@$(SIZE) $<

monitor-clean:
	rm -rf $(MONITOR_BUILD_DIR)

monitor-program: $(MONITOR_ELF)
	@echo "Loading debug monitor via LinkServer..."
	$(LINKSERVER) flash "$(BOARD)" load $<

#------------------------------------------------------------------------------
# Test Application Build (runs from ITCM, loadable by debug monitor)
#------------------------------------------------------------------------------
# This builds a minimal test app that:
# - Runs from ITCM (0x00000000) where FPB hardware breakpoints work
# - Is uploaded and executed by the debug monitor over GDB
# - Has access to 128KB code (ITCM) + 128KB data (DTCM)
#------------------------------------------------------------------------------

TESTAPP_TARGET = testapp
TESTAPP_BUILD_DIR = build-testapp
TESTAPP_LDSCRIPT = $(DEVICE_DIR)/gcc/MIMXRT1062xxxxx_userapp.ld

# Testapp C flags - minimal standalone app
TESTAPP_CFLAGS  = $(CPU_FLAGS)
TESTAPP_CFLAGS += -Wall -fno-common -ffunction-sections -fdata-sections -fno-builtin
TESTAPP_CFLAGS += -g -O2
TESTAPP_CFLAGS += -DCPU_MIMXRT1062DVL6A -DCPU_MIMXRT1062DVL6A_cm7
TESTAPP_CFLAGS += -std=gnu99

# Testapp linker flags - no startup code from SDK, we provide our own
TESTAPP_LDFLAGS  = $(CPU_FLAGS)
TESTAPP_LDFLAGS += -T$(TESTAPP_LDSCRIPT)
TESTAPP_LDFLAGS += -nostartfiles
TESTAPP_LDFLAGS += --specs=nano.specs --specs=nosys.specs
TESTAPP_LDFLAGS += -Wl,--gc-sections -Wl,-Map=$(TESTAPP_BUILD_DIR)/$(TESTAPP_TARGET).map
TESTAPP_LDFLAGS += -Wl,--print-memory-usage

# Testapp sources - just the test app
TESTAPP_SOURCES_C = testapp/testapp.c

# Testapp objects
TESTAPP_OBJECTS = $(TESTAPP_BUILD_DIR)/testapp.o

# Testapp output files
TESTAPP_ELF = $(TESTAPP_BUILD_DIR)/$(TESTAPP_TARGET).elf
TESTAPP_BIN = $(TESTAPP_BUILD_DIR)/$(TESTAPP_TARGET).bin

.PHONY: testapp testapp-clean testapp-size

$(TESTAPP_BUILD_DIR):
	mkdir -p $@

# Explicit rule for testapp build
$(TESTAPP_BUILD_DIR)/testapp.o: testapp/testapp.c | $(TESTAPP_BUILD_DIR)
	@echo "CC  $<"
	@$(CC) $(TESTAPP_CFLAGS) -I$(DEVICE_DIR) -c $< -o $@

testapp: $(TESTAPP_ELF) $(TESTAPP_BIN) testapp-size

$(TESTAPP_ELF): $(TESTAPP_OBJECTS)
	@echo "LD  $@"
	@$(LD) $(TESTAPP_LDFLAGS) $(TESTAPP_OBJECTS) -lgcc -o $@

$(TESTAPP_BIN): $(TESTAPP_ELF)
	@echo "BIN $@"
	@$(OBJCOPY) -O binary $< $@

testapp-size: $(TESTAPP_ELF)
	@$(SIZE) $<
	@echo ""
	@echo "Test app entry point:"
	@$(CROSS_COMPILE)nm $< | grep -E "^[0-9a-f]+ T _start" || echo "  (not found)"

testapp-clean:
	rm -rf $(TESTAPP_BUILD_DIR)

#------------------------------------------------------------------------------
# SD Boot Build (runs from SDRAM, bootable from SD card)
#------------------------------------------------------------------------------
# This builds the full demo but linked to run from SDRAM at 0x80000000.
# Used with SD card boot - the boot ROM loads the image from SD to SDRAM.
#------------------------------------------------------------------------------

SDBOOT_TARGET = mimxrt1060-sdboot
SDBOOT_BUILD_DIR = build-sdboot
SDBOOT_LDSCRIPT = $(DEVICE_DIR)/gcc/MIMXRT1062xxxxx_sdram.ld

# SD boot C flags - no XIP flash, runs from RAM
SDBOOT_CFLAGS  = $(CPU_FLAGS)
SDBOOT_CFLAGS += -Wall -fno-common -ffunction-sections -fdata-sections -fno-builtin
SDBOOT_CFLAGS += -g -O2
SDBOOT_CFLAGS += -DCPU_MIMXRT1062DVL6A -DCPU_MIMXRT1062DVL6A_cm7
SDBOOT_CFLAGS += -DSERIAL_PORT_TYPE_UART=1
SDBOOT_CFLAGS += -DSDK_DEBUGCONSOLE=1 -D__MCUXPRESSO
SDBOOT_CFLAGS += -std=gnu99
# SD boot specific - no XIP
SDBOOT_CFLAGS += -DXIP_EXTERNAL_FLASH=0 -DXIP_BOOT_HEADER_ENABLE=0
SDBOOT_CFLAGS += -DSDBOOT=1
# USB Host defines
SDBOOT_CFLAGS += -DUSB_STACK_BM=1
SDBOOT_CFLAGS += -DFSL_OSA_BM_TASK_ENABLE=0
SDBOOT_CFLAGS += -DFSL_OSA_BM_TIMER_CONFIG=0
# SD Card / FATFS defines
SDBOOT_CFLAGS += -DSD_ENABLED
# Ethernet / LWIP defines
SDBOOT_CFLAGS += -DENET_ENABLED
SDBOOT_CFLAGS += -DFSL_FEATURE_PHYKSZ8081_USE_RMII50M_MODE=1

# SD boot assembler flags - no RAM function init needed (already in RAM)
SDBOOT_ASFLAGS = $(CPU_FLAGS) -x assembler-with-cpp

# SD boot linker flags
SDBOOT_LDFLAGS  = $(CPU_FLAGS)
SDBOOT_LDFLAGS += -T$(SDBOOT_LDSCRIPT)
SDBOOT_LDFLAGS += --specs=nano.specs --specs=nosys.specs
SDBOOT_LDFLAGS += -Wl,--gc-sections -Wl,-Map=$(SDBOOT_BUILD_DIR)/$(SDBOOT_TARGET).map
SDBOOT_LDFLAGS += -Wl,--print-memory-usage

# SD boot sources - same as main build but without XIP/flash config
SDBOOT_SOURCES_C  = $(DEVICE_DIR)/system_MIMXRT1062.c
SDBOOT_SOURCES_C += $(DEVICE_DIR)/drivers/fsl_clock.c
SDBOOT_SOURCES_C += $(DEVICE_DIR)/drivers/fsl_common.c
SDBOOT_SOURCES_C += $(DEVICE_DIR)/drivers/fsl_common_arm.c
SDBOOT_SOURCES_C += $(DEVICE_DIR)/drivers/fsl_gpio.c
SDBOOT_SOURCES_C += $(DEVICE_DIR)/drivers/fsl_lpuart.c
SDBOOT_SOURCES_C += $(DEVICE_DIR)/drivers/fsl_semc.c
SDBOOT_SOURCES_C += $(DEVICE_DIR)/drivers/fsl_gpt.c
SDBOOT_SOURCES_C += $(DEVICE_DIR)/drivers/fsl_cache.c
SDBOOT_SOURCES_C += $(DEVICE_DIR)/drivers/fsl_sai.c
SDBOOT_SOURCES_C += $(DEVICE_DIR)/drivers/fsl_sai_edma.c
SDBOOT_SOURCES_C += $(DEVICE_DIR)/drivers/fsl_edma.c
SDBOOT_SOURCES_C += $(DEVICE_DIR)/drivers/fsl_dmamux.c
SDBOOT_SOURCES_C += $(DEVICE_DIR)/drivers/fsl_lpi2c.c
SDBOOT_SOURCES_C += $(DEVICE_DIR)/drivers/fsl_elcdif.c
SDBOOT_SOURCES_C += $(DEVICE_DIR)/drivers/fsl_pxp.c
SDBOOT_SOURCES_C += $(DEVICE_DIR)/drivers/fsl_enet.c
# No XIP for SD boot: SDBOOT_SOURCES_C += $(DEVICE_DIR)/xip/fsl_flexspi_nor_boot.c
SDBOOT_SOURCES_C += $(DEVICE_DIR)/utilities/fsl_sbrk.c
SDBOOT_SOURCES_C += $(DEVICE_DIR)/utilities/fsl_syscall_stub.c
SDBOOT_SOURCES_C += $(DEVICE_DIR)/utilities/debug_console_lite/fsl_debug_console.c
SDBOOT_SOURCES_C += $(DEVICE_DIR)/utilities/debug_console_lite/fsl_assert.c
SDBOOT_SOURCES_C += $(DEVICE_DIR)/utilities/str/fsl_str.c
# Board
SDBOOT_SOURCES_C += $(BOARD_DIR)/board.c
SDBOOT_SOURCES_C += $(BOARD_DIR)/clock_config.c
SDBOOT_SOURCES_C += $(BOARD_DIR)/pin_mux.c
SDBOOT_SOURCES_C += $(BOARD_DIR)/dcd.c
SDBOOT_SOURCES_C += $(BOARD_DIR)/sdram.c
# No XIP config for SD boot: SDBOOT_SOURCES_C += $(BOARD_DIR)/xip/evkmimxrt1060_flexspi_nor_config.c
SDBOOT_SOURCES_C += $(BOARD_DIR)/lcd_driver.c
SDBOOT_SOURCES_C += $(BOARD_DIR)/crash_screen.c
SDBOOT_SOURCES_C += $(BOARD_DIR)/fault_handler.c
# Components
SDBOOT_SOURCES_C += $(COMPONENTS_DIR)/uart/fsl_adapter_lpuart.c
SDBOOT_SOURCES_C += $(COMPONENTS_DIR)/lists/fsl_component_generic_list.c
SDBOOT_SOURCES_C += $(COMPONENTS_DIR)/codec/wm8960/fsl_wm8960.c
SDBOOT_SOURCES_C += $(COMPONENTS_DIR)/codec/i2c/fsl_codec_i2c.c
SDBOOT_SOURCES_C += $(COMPONENTS_DIR)/i2c/fsl_adapter_lpi2c.c
SDBOOT_SOURCES_C += $(COMPONENTS_DIR)/gpio/fsl_adapter_igpio.c
SDBOOT_SOURCES_C += $(COMPONENTS_DIR)/phy/fsl_phyksz8081.c
SDBOOT_SOURCES_C += $(COMPONENTS_DIR)/silicon_id/fsl_silicon_id.c
SDBOOT_SOURCES_C += $(COMPONENTS_DIR)/silicon_id/fsl_silicon_id_soc.c
# Application
SDBOOT_SOURCES_C += $(APP_DIR)/main.c
SDBOOT_SOURCES_C += $(APP_DIR)/audio_driver.c
SDBOOT_SOURCES_C += $(APP_DIR)/audio_test_tones.c
SDBOOT_SOURCES_C += $(APP_DIR)/sd_manager.c
SDBOOT_SOURCES_C += $(APP_DIR)/sd_benchmark.c
SDBOOT_SOURCES_C += $(APP_DIR)/network_manager.c
SDBOOT_SOURCES_C += $(APP_DIR)/tcp_test.c
SDBOOT_SOURCES_C += $(APP_DIR)/gdb_server.c
SDBOOT_SOURCES_C += $(APP_DIR)/sd_boot_writer.c
SDBOOT_SOURCES_C += $(APP_DIR)/firmware_receiver.c
SDBOOT_SOURCES_C += $(APP_DIR)/raster_road/road.c
SDBOOT_SOURCES_C += $(APP_DIR)/raster_road/text.c
SDBOOT_SOURCES_C += $(APP_DIR)/raster_road/raster.c
SDBOOT_SOURCES_C += $(APP_DIR)/raster_road/sprite.c
SDBOOT_SOURCES_C += $(APP_DIR)/raster_road/trackmap.c
SDBOOT_SOURCES_C += $(APP_DIR)/raster_road/billboard.c
SDBOOT_SOURCES_C += $(APP_DIR)/raster_road/mercator.c
# SDMMC
SDBOOT_SOURCES_C += $(SDMMC_DIR)/fsl_sd.c
SDBOOT_SOURCES_C += $(SDMMC_DIR)/fsl_sdmmc_common.c
SDBOOT_SOURCES_C += $(SDMMC_DIR)/fsl_sdmmc_host.c
SDBOOT_SOURCES_C += $(SDMMC_DIR)/fsl_sdmmc_osa.c
SDBOOT_SOURCES_C += $(SDMMC_DIR)/fsl_usdhc.c
SDBOOT_SOURCES_C += $(SDMMC_DIR)/sdmmc_config.c
# FATFS
SDBOOT_SOURCES_C += $(FATFS_DIR)/ff.c
SDBOOT_SOURCES_C += $(FATFS_DIR)/diskio.c
SDBOOT_SOURCES_C += $(FATFS_DIR)/ffsystem.c
SDBOOT_SOURCES_C += $(FATFS_DIR)/ffunicode.c
SDBOOT_SOURCES_C += $(FATFS_DIR)/fsl_sd_disk.c
# USB Host
SDBOOT_SOURCES_C += $(USB_DIR)/usb_input.c
SDBOOT_SOURCES_C += $(USB_DIR)/usb_phy.c
SDBOOT_SOURCES_C += $(USB_DIR)/host/usb_host_ehci.c
SDBOOT_SOURCES_C += $(USB_DIR)/host/usb_host_hci.c
SDBOOT_SOURCES_C += $(USB_DIR)/host/usb_host_devices.c
SDBOOT_SOURCES_C += $(USB_DIR)/host/usb_host_framework.c
SDBOOT_SOURCES_C += $(USB_DIR)/host/usb_host_hid.c
# LWIP
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/init.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/def.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/dns.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/inet_chksum.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/ip.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/mem.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/memp.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/netif.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/pbuf.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/raw.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/stats.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/sys.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/altcp.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/altcp_alloc.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/altcp_tcp.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/tcp.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/tcp_in.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/tcp_out.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/timeouts.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/udp.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/ipv4/autoip.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/ipv4/dhcp.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/ipv4/etharp.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/ipv4/icmp.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/ipv4/igmp.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/ipv4/ip4.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/ipv4/ip4_addr.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/core/ipv4/ip4_frag.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/src/netif/ethernet.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/port/ethernetif.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/port/enet_ethernetif.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/port/enet_ethernetif_kinetis.c
SDBOOT_SOURCES_C += $(LWIP_DIR)/port/sys_arch.c
# OSA
SDBOOT_SOURCES_C += $(COMPONENTS_DIR)/osa/fsl_os_abstraction_bm.c

# SD boot assembly
SDBOOT_SOURCES_S  = $(DEVICE_DIR)/gcc/startup_MIMXRT1062.S
SDBOOT_SOURCES_S += $(DEVICE_DIR)/utilities/fsl_memcpy.S

# SD boot objects
SDBOOT_OBJECTS  = $(addprefix $(SDBOOT_BUILD_DIR)/,$(notdir $(SDBOOT_SOURCES_C:.c=.o)))
SDBOOT_OBJECTS += $(addprefix $(SDBOOT_BUILD_DIR)/,$(notdir $(SDBOOT_SOURCES_S:.S=.o)))

# SD boot VPATH
SDBOOT_VPATH  = $(sort $(dir $(SDBOOT_SOURCES_C)))
SDBOOT_VPATH += $(sort $(dir $(SDBOOT_SOURCES_S)))

# SD boot output files
SDBOOT_ELF = $(SDBOOT_BUILD_DIR)/$(SDBOOT_TARGET).elf
SDBOOT_BIN = $(SDBOOT_BUILD_DIR)/$(SDBOOT_TARGET).bin

.PHONY: sdboot sdboot-clean sdboot-size

$(SDBOOT_BUILD_DIR):
	mkdir -p $@

# Pattern rules for sdboot build
$(SDBOOT_BUILD_DIR)/%.o: %.c | $(SDBOOT_BUILD_DIR)
	@echo "CC  $<"
	@$(CC) $(SDBOOT_CFLAGS) $(INCLUDES) -c $< -o $@

$(SDBOOT_BUILD_DIR)/%.o: %.S | $(SDBOOT_BUILD_DIR)
	@echo "AS  $<"
	@$(AS) $(SDBOOT_ASFLAGS) $(INCLUDES) -c $< -o $@

# Set VPATH for sdboot build
sdboot: VPATH = $(SDBOOT_VPATH)
sdboot: $(SDBOOT_ELF) $(SDBOOT_BIN) sdboot-size
	@echo ""
	@echo "SD Boot image ready: $(SDBOOT_ELF)"
	@echo "Use: ./tools/fw_send <ip> $(SDBOOT_ELF)"

$(SDBOOT_ELF): $(SDBOOT_OBJECTS)
	@echo "LD  $@"
	@$(LD) $(SDBOOT_LDFLAGS) $(SDBOOT_OBJECTS) $(LIBS) -o $@

$(SDBOOT_BIN): $(SDBOOT_ELF)
	@echo "BIN $@"
	@$(OBJCOPY) -O binary $< $@

sdboot-size: $(SDBOOT_ELF)
	@$(SIZE) $<

sdboot-clean:
	rm -rf $(SDBOOT_BUILD_DIR)
