# MIMXRT1060-EVK Board Support Package

Standalone BSP for NXP i.MX RT1060 Evaluation Kit (MIMXRT1060-EVK/EVKB).

## Features

- ARM Cortex-M7 @ 600 MHz
- 32 MB SDRAM (IS42S16160J) at 133 MHz
- 8 MB QSPI Flash (XIP boot)
- WM8960 audio codec with I2S/SAI interface
- DMA-driven audio ring buffer for A/V synchronization
- USB Host HID (keyboard, mouse, gamepad)
- SD Card with FATFS (exFAT, Unicode long filenames)
- Auto mount/unmount on card insert/removal
- LCD display support (eLCDIF with double buffering)
- HardFault crash screen with register dump
- LED blink demo with GPT timer interrupt

## Directory Structure

```
mimxrt1060-evk-bsp/
├── app/                    # Application code
│   ├── main.c             # Main application
│   ├── audio_driver.c     # DMA audio driver
│   ├── audio_test_tones.c # Test tone generator
│   └── sd_manager.c       # SD card auto-mount manager
├── board/                  # Board-specific files
│   ├── board.c            # Board initialization
│   ├── clock_config.c     # Clock configuration
│   ├── pin_mux.c          # Pin multiplexing
│   ├── sdram.c            # SDRAM/SEMC driver
│   ├── lcd_driver.c       # eLCDIF LCD driver
│   ├── crash_screen.c     # Fault display handler
│   ├── fault_handler.c    # HardFault handler
│   └── xip/               # XIP flash configuration
├── device/                 # Device-specific files
│   ├── drivers/           # NXP MCUXpresso drivers
│   ├── gcc/               # Linker scripts
│   ├── utilities/         # Debug console, memory
│   └── xip/               # XIP boot headers
├── usb/                    # USB Host stack
│   ├── usb_input.c        # HID keyboard/mouse/gamepad
│   ├── usb_phy.c          # USB PHY configuration
│   └── host/              # USB host core drivers
├── sdmmc/                  # SD card driver
│   ├── fsl_sd.c           # SD protocol layer
│   ├── fsl_usdhc.c        # USDHC controller driver
│   └── sdmmc_config.c     # Board-specific SD config
├── fatfs/                  # FAT filesystem
│   ├── ff.c               # FatFs core
│   ├── ffunicode.c        # Unicode support
│   └── fsl_sd_disk.c      # SD disk I/O layer
├── CMSIS/                  # ARM CMSIS headers
├── components/             # External components
│   ├── codec/             # WM8960 codec driver
│   ├── gpio/              # GPIO HAL adapter
│   ├── i2c/               # I2C adapter
│   ├── osa/               # OS abstraction (bare-metal)
│   └── uart/              # UART adapter
└── Makefile               # Build system
```

## Requirements

- ARM GCC toolchain (`arm-none-eabi-gcc`)
- GNU Make
- NXP LinkServer (for flashing)

### Installing Dependencies (Ubuntu/Debian)

```bash
# ARM GCC toolchain
sudo apt-get install gcc-arm-none-eabi

# NXP LinkServer (required for flashing)
# Download from: https://www.nxp.com/design/design-center/software/development-software/mcuxpresso-software-and-tools-/linkserver-for-microcontrollers:LINKERSERVER
# Extract and install to /usr/local:
tar -xzf LinkServer_*.tar.gz
sudo mv LinkServer_* /usr/local/
# Update LINKSERVER path in Makefile if installed elsewhere
```

## Building

```bash
# Build
make

# Build and flash
make program

# Clean build
make rebuild

# Show size
make size
```

## Memory Map

| Region | Address | Size | Description |
|--------|---------|------|-------------|
| QSPI Flash | 0x60000000 | 8 MB | XIP code execution |
| DTCM | 0x20000000 | 128 KB | Fast data RAM |
| OCRAM2 | 0x20200000 | 768 KB | General purpose RAM |
| SDRAM | 0x80000000 | 32 MB | External SDRAM |

## Hardware Setup

1. Connect USB cable to J28 (Debug USB)
2. Set boot mode switches SW7 for QSPI boot (see below)
3. Audio output: J12 (Line Out) or J10 (Headphone)
4. USB Host: J9 (USB1 Host port) for keyboard/mouse/gamepad
5. SD Card: J39 (SD card slot)

### SW7 Boot Mode Settings

| Mode | SW7-1 | SW7-2 | SW7-3 | SW7-4 | Description |
|------|-------|-------|-------|-------|-------------|
| QSPI Boot | OFF | OFF | ON | OFF | Normal boot from QSPI flash |
| ISP Mode | ON | OFF | ON | OFF | Serial Download Protocol (recovery) |

**Recovery procedure** (when debug probe can't connect):
1. Set SW7 to ISP mode (1-ON, 2-OFF, 3-ON, 4-OFF)
2. Power cycle the board
3. Flash firmware using `make program`
4. Set SW7 back to QSPI boot mode (1-OFF, 2-OFF, 3-ON, 4-OFF)
5. Power cycle the board

## SD Card Boot

The i.MX RT1060 can boot directly from SD card. This BSP includes tools and test programs for SD card boot.

### SD Boot Mode Switch Settings

| Mode | SW7-1 | SW7-2 | SW7-3 | SW7-4 | Description |
|------|-------|-------|-------|-------|-------------|
| SD Boot | ON | OFF | ON | OFF | Boot from SD card |

### SD Boot Image Layout

The boot ROM expects this layout on the SD card:
- **0x000-0x3FF**: Padding (1KB)
- **0x400**: IVT (Image Vector Table)
- **0x420**: boot_data structure
- **0x430**: DCD (Device Configuration Data) - required for SDRAM boot
- **0x1000**: Application code

### Building Test Firmware

Test programs are provided in `test/sdboot_sdram/` (SDRAM) and `test/sdboot_ocram/` (OCRAM):

```bash
# Build SDRAM boot test (requires DCD for SEMC initialization)
cd test/sdboot_sdram
make

# Build OCRAM boot test (no DCD needed)
cd test/sdboot_ocram
make
```

### Writing Boot Images to SD Card

Use the network firmware sender tool while the main firmware is running:

```bash
# For SDRAM boot (code linked to 0x80001000)
./tools/fw_send 10.0.1.1 test/sdboot_sdram/test.bin 0x80001000

# For OCRAM boot (code linked to 0x20201000)
./tools/fw_send 10.0.1.1 test/sdboot_ocram/test.bin 0x20201000

# For ITCM boot (code linked to 0x1000)
./tools/fw_send 10.0.1.1 firmware.bin 0x1000
```

The `fw_send` tool:
1. Connects to the board over TCP (port 5000)
2. Sends firmware with FWAR header (magic, size, entry point, CRC32)
3. Board writes IVT + DCD + firmware to SD card raw sectors
4. Board verifies the written image

### Memory Targets

| Target | Load Address | Notes |
|--------|--------------|-------|
| ITCM | 0x00001000 | Fast internal RAM, 512KB, no DCD needed |
| OCRAM | 0x20201000 | Internal RAM, 768KB, no DCD needed |
| SDRAM | 0x80001000 | External 32MB, requires DCD for SEMC init |

**Note**: SDRAM boot requires DCD (Device Configuration Data) to initialize the SEMC controller before code can execute from SDRAM. The DCD is automatically included when using `fw_send` with an SDRAM load address.

### Testing SD Boot

1. Set SW7 to QSPI boot mode (normal operation)
2. Use `fw_send` to write the boot image to SD card
3. Set SW7 to SD boot mode (1-ON, 2-OFF, 3-ON, 4-OFF)
4. Power cycle or reset the board
5. Connect to UART1 (115200 baud) to see output

## Subsystems

### USB Host HID

Supports USB keyboards, mice, and gamepads through USB1 host port (J9):
- Keyboard: Key press/release events with modifier support
- Mouse: X/Y movement and button states
- Gamepad: D-pad, buttons, and analog sticks (Xbox-compatible mapping)

### SD Card / FATFS

SD card support with automatic hot-plug handling:
- Card detect via GPIO interrupt (GPIO2_IO28)
- Automatic mount on card insert, unmount on removal
- FATFS with exFAT support for large cards (>32GB)
- Unicode long filename support (UTF-8)
- High-speed USDHC1 controller at 198 MHz clock

### LCD Display

eLCDIF controller with SDRAM framebuffers:
- Double-buffered for tear-free rendering
- Support for RGB565/RGB888 formats
- VSYNC interrupt for frame synchronization

### Fault Handling

HardFault handler displays crash information:
- Register dump (R0-R12, SP, LR, PC, xPSR)
- Fault status registers (CFSR, HFSR, MMFAR, BFAR)
- Stack trace when available

## Demo Application

The demo application demonstrates:

1. **LED Blink**: User LED (GPIO_AD_B0_09) toggles at 500ms intervals
2. **SDRAM Test**: Write/read stress test showing ~164 MB/s write, ~75 MB/s read
3. **Audio Output**: 440 Hz sine wave (A4) through WM8960 codec
4. **USB Input**: HID device enumeration and event logging
5. **SD Card**: Auto-mount with filesystem info display

Audio uses a ring buffer architecture with:
- 48 kHz sample rate, 16-bit stereo
- 8KB ring buffer (4 frames)
- GPT1 timer refills buffer at 60 Hz (A/V sync ready)

## License

BSD-3-Clause (NXP SDK components)
