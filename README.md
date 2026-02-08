# MIMXRT1060-EVK Board Support Package

Standalone BSP for NXP i.MX RT1060 Evaluation Kit (MIMXRT1060-EVK/EVKB).

## Features

- ARM Cortex-M7 @ 600 MHz
- 32 MB SDRAM (IS42S16160J) at 133 MHz
- 8 MB QSPI Flash (XIP boot)
- WM8960 audio codec with I2S/SAI interface
- DMA-driven audio ring buffer for A/V synchronization
- LED blink demo with GPT timer interrupt

## Directory Structure

```
mimxrt1060-evk-bsp/
├── app/                    # Application code
│   ├── main.c             # Main application
│   ├── audio_driver.c     # DMA audio driver
│   └── audio_test_tones.c # Test tone generator
├── board/                  # Board-specific files
│   ├── board.c            # Board initialization
│   ├── clock_config.c     # Clock configuration
│   ├── pin_mux.c          # Pin multiplexing
│   ├── sdram.c            # SDRAM/SEMC driver
│   └── xip/               # XIP flash configuration
├── device/                 # Device-specific files
│   ├── drivers/           # NXP MCUXpresso drivers
│   ├── gcc/               # Linker scripts
│   ├── utilities/         # Debug console, memory
│   └── xip/               # XIP boot headers
├── CMSIS/                  # ARM CMSIS headers
├── components/             # External components
│   ├── codec/             # WM8960 codec driver
│   ├── i2c/               # I2C adapter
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
2. Set boot mode switches SW7: 0110 (QSPI boot)
3. Audio output: J12 (Line Out) or J10 (Headphone)

## Demo Application

The demo application demonstrates:

1. **LED Blink**: User LED (GPIO_AD_B0_09) toggles at 500ms intervals
2. **SDRAM Test**: Write/read stress test showing ~164 MB/s write, ~75 MB/s read
3. **Audio Output**: 440 Hz sine wave (A4) through WM8960 codec

Audio uses a ring buffer architecture with:
- 48 kHz sample rate, 16-bit stereo
- 8KB ring buffer (4 frames)
- GPT1 timer refills buffer at 60 Hz (A/V sync ready)

## License

BSD-3-Clause (NXP SDK components)
