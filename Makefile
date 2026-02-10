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
SOURCES_C += $(APP_DIR)/network_manager.c
SOURCES_C += $(APP_DIR)/tcp_test.c
SOURCES_C += $(APP_DIR)/gdb_server.c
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
