# MIMXRT1060-EVK LCD Connector J8 Pinout

## Overview

The EVK uses a 40-pin FPC connector (J8) for parallel RGB LCD interface plus a 6-pin touch interface connector. The eLCDIF peripheral supports up to 24-bit RGB with hardware scaling.

## 40-Pin LCD Connector (J8)

| Pin | Signal    | i.MX RT1060 GPIO  | Description              |
|-----|-----------|-------------------|--------------------------|
| 1   | VBL-      | -                 | Backlight LED cathode    |
| 2   | VBL+      | -                 | Backlight LED anode      |
| 3   | GND       | -                 | Ground                   |
| 4   | VDD       | -                 | 3.3V LCD power           |
| 5   | R0        | GPIO_B0_04        | Red bit 0 (LSB)          |
| 6   | R1        | GPIO_B0_05        | Red bit 1                |
| 7   | R2        | GPIO_B0_06        | Red bit 2                |
| 8   | R3        | GPIO_B0_07        | Red bit 3                |
| 9   | R4        | GPIO_B0_08        | Red bit 4                |
| 10  | R5        | GPIO_B0_09        | Red bit 5                |
| 11  | R6        | GPIO_B0_10        | Red bit 6                |
| 12  | R7        | GPIO_B0_11        | Red bit 7 (MSB)          |
| 13  | G0        | GPIO_B0_12        | Green bit 0 (LSB)        |
| 14  | G1        | GPIO_B0_13        | Green bit 1              |
| 15  | G2        | GPIO_B0_14        | Green bit 2              |
| 16  | G3        | GPIO_B0_15        | Green bit 3              |
| 17  | G4        | GPIO_B1_00        | Green bit 4              |
| 18  | G5        | GPIO_B1_01        | Green bit 5              |
| 19  | G6        | GPIO_B1_02        | Green bit 6              |
| 20  | G7        | GPIO_B1_03        | Green bit 7 (MSB)        |
| 21  | B0        | GPIO_B1_04        | Blue bit 0 (LSB)         |
| 22  | B1        | GPIO_B1_05        | Blue bit 1               |
| 23  | B2        | GPIO_B1_06        | Blue bit 2               |
| 24  | B3        | GPIO_B1_07        | Blue bit 3               |
| 25  | B4        | GPIO_B1_08        | Blue bit 4               |
| 26  | B5        | GPIO_B1_09        | Blue bit 5               |
| 27  | B6        | GPIO_B1_10        | Blue bit 6               |
| 28  | B7        | GPIO_B1_11        | Blue bit 7 (MSB)         |
| 29  | GND       | -                 | Ground                   |
| 30  | DCLK      | GPIO_B0_00        | Pixel clock              |
| 31  | DISP      | GPIO_B0_01        | Display enable           |
| 32  | HSYNC     | GPIO_B0_02        | Horizontal sync          |
| 33  | VSYNC     | GPIO_B0_03        | Vertical sync            |
| 34  | DE        | GPIO_B0_01        | Data enable (active)     |
| 35  | NC        | -                 | Not connected            |
| 36  | NC        | -                 | Not connected            |
| 37  | NC        | -                 | Not connected            |
| 38  | NC        | -                 | Not connected            |
| 39  | NC        | -                 | Not connected            |
| 40  | GND       | -                 | Ground                   |

## 6-Pin Touch Interface

| Pin | Signal | i.MX RT1060 GPIO | Description              |
|-----|--------|------------------|--------------------------|
| 1   | VDD    | -                | 3.3V touch power         |
| 2   | RESET  | GPIO_AD_B0_02    | Touch controller reset   |
| 3   | INT    | GPIO_AD_B0_11    | Touch interrupt          |
| 4   | SCL    | GPIO_AD_B1_00    | I2C clock (LPI2C1)       |
| 5   | SDA    | GPIO_AD_B1_01    | I2C data (LPI2C1)        |
| 6   | GND    | -                | Ground                   |

## IOMUXC Pin Mux Configuration

```c
/* LCD Clock and Control */
IOMUXC_SetPinMux(IOMUXC_GPIO_B0_00_LCD_CLK, 0U);
IOMUXC_SetPinMux(IOMUXC_GPIO_B0_01_LCD_ENABLE, 0U);
IOMUXC_SetPinMux(IOMUXC_GPIO_B0_02_LCD_HSYNC, 0U);
IOMUXC_SetPinMux(IOMUXC_GPIO_B0_03_LCD_VSYNC, 0U);

/* LCD Data [0:15] - 16-bit mode */
IOMUXC_SetPinMux(IOMUXC_GPIO_B0_04_LCD_DATA00, 0U);
IOMUXC_SetPinMux(IOMUXC_GPIO_B0_05_LCD_DATA01, 0U);
IOMUXC_SetPinMux(IOMUXC_GPIO_B0_06_LCD_DATA02, 0U);
IOMUXC_SetPinMux(IOMUXC_GPIO_B0_07_LCD_DATA03, 0U);
IOMUXC_SetPinMux(IOMUXC_GPIO_B0_08_LCD_DATA04, 0U);
IOMUXC_SetPinMux(IOMUXC_GPIO_B0_09_LCD_DATA05, 0U);
IOMUXC_SetPinMux(IOMUXC_GPIO_B0_10_LCD_DATA06, 0U);
IOMUXC_SetPinMux(IOMUXC_GPIO_B0_11_LCD_DATA07, 0U);
IOMUXC_SetPinMux(IOMUXC_GPIO_B0_12_LCD_DATA08, 0U);
IOMUXC_SetPinMux(IOMUXC_GPIO_B0_13_LCD_DATA09, 0U);
IOMUXC_SetPinMux(IOMUXC_GPIO_B0_14_LCD_DATA10, 0U);
IOMUXC_SetPinMux(IOMUXC_GPIO_B0_15_LCD_DATA11, 0U);
IOMUXC_SetPinMux(IOMUXC_GPIO_B1_00_LCD_DATA12, 0U);
IOMUXC_SetPinMux(IOMUXC_GPIO_B1_01_LCD_DATA13, 0U);
IOMUXC_SetPinMux(IOMUXC_GPIO_B1_02_LCD_DATA14, 0U);
IOMUXC_SetPinMux(IOMUXC_GPIO_B1_03_LCD_DATA15, 0U);

/* LCD Data [16:23] - Full 24-bit mode */
IOMUXC_SetPinMux(IOMUXC_GPIO_B1_04_LCD_DATA16, 0U);
IOMUXC_SetPinMux(IOMUXC_GPIO_B1_05_LCD_DATA17, 0U);
IOMUXC_SetPinMux(IOMUXC_GPIO_B1_06_LCD_DATA18, 0U);
IOMUXC_SetPinMux(IOMUXC_GPIO_B1_07_LCD_DATA19, 0U);
IOMUXC_SetPinMux(IOMUXC_GPIO_B1_08_LCD_DATA20, 0U);
IOMUXC_SetPinMux(IOMUXC_GPIO_B1_09_LCD_DATA21, 0U);
IOMUXC_SetPinMux(IOMUXC_GPIO_B1_10_LCD_DATA22, 0U);
IOMUXC_SetPinMux(IOMUXC_GPIO_B1_11_LCD_DATA23, 0U);
```

## eLCDIF Features

- **Max Resolution**: 1366 x 768 @ 24-bit
- **Color Depths**: 1/2/4/8-bit palette, RGB565, RGB888
- **Hardware Scaling**: PXP (Pixel Pipeline) can scale framebuffer to LCD size
- **Double Buffering**: Automatic buffer switching on VSYNC
- **Bus Width**: 8/16/18/24-bit parallel RGB

## Framebuffer Considerations for Atari ST Emulation

| Mode           | Resolution | BPP | Size   | FlexRAM Fit? |
|----------------|------------|-----|--------|--------------|
| ST Low         | 320x200    | 4   | 32 KB  | Yes (x2)     |
| ST Medium      | 640x200    | 2   | 32 KB  | Yes (x2)     |
| ST High        | 640x400    | 1   | 32 KB  | Yes (x2)     |
| LCD Native     | 480x272    | 16  | 261 KB | No (SDRAM)   |

With PXP hardware scaling, a 32KB ST framebuffer in FlexRAM can be upscaled to the LCD's native resolution without CPU overhead.

## Backlight Control

The backlight is typically controlled via PWM:
- **GPIO_B1_15** (ALT1: GPIO2_IO31) - PWM or GPIO control
- Use GPT or FlexPWM for dimming control

## Notes

1. The EVK uses the RK043FN02H-CT display (480x272, 4.3")
2. Touch controller is FT5406 (I2C address 0x38)
3. Pin drive strength should be set to high (DSE=7) for clean signals
4. DE mode is preferred over HV sync mode for most displays
