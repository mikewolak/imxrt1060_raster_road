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
├── armgcc/                 # ARM GCC toolchain
│   └── toolchain.cmake    # CMake toolchain file
├── CMakeLists.txt         # Build configuration
└── Makefile               # Convenience wrapper
```

## Requirements

- ARM GCC toolchain (`arm-none-eabi-gcc`)
- CMake 3.10+
- NXP LinkServer (for flashing)

## Building

```bash
# Default build (flexspi_nor_debug)
make

# Build and flash
make program

# Clean build
make rebuild

# Alternative build types
make flexspi_nor_release
make ram_debug
make sdram_debug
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
