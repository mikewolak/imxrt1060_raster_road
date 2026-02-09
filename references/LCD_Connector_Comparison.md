# LCD Connector Pinout Comparison

## Overview

Comparison of LCD connector pinouts between:
- **RT1060-EVK (J8)**: 40-pin FPC, RK043FN02H-CT (480x272, RGB565 active)
- **STM32H743 FK743M2**: 40-pin FPC, AT070TN83 V.1 (800x480, RGB565 active)

Both panels support higher color depths (RGB888/RGB666) but are driven in RGB565 mode with LSB pins tied to ground. Both use industry-standard 40-pin parallel RGB LCD interface but with different pinouts.

## AT070TN83 V.1 Pinout (from Innolux Datasheet)

| Pin | Symbol | I/O | Function                              |
|-----|--------|-----|---------------------------------------|
|  1  | VLED   | P   | Power voltage for LED Driver (5V)     |
|  2  | VLED   | P   | Power voltage for LED Driver (5V)     |
|  3  | ADJ    | I   | LED brightness PWM (100-300Hz)        |
|  4  | GLED   | P   | Ground for LED circuit                |
|  5  | GLED   | P   | Ground for LED circuit                |
|  6  | VCC    | P   | Power voltage for digital (3.3V)      |
|  7  | VCC    | P   | Power voltage for digital (3.3V)      |
|  8  | MODE   | I   | DE/HV mode control (H=DE, L=HV)       |
|  9  | DE     | I   | Data enable                           |
| 10  | VS     | I   | Vsync signal input                    |
| 11  | HS     | I   | Hsync signal input                    |
| 12  | GND    | P   | Power ground                          |
| 13  | B5     | I   | Blue data input (MSB)                 |
| 14  | B4     | I   | Blue data input                       |
| 15  | B3     | I   | Blue data input                       |
| 16  | GND    | P   | Power ground                          |
| 17  | B2     | I   | Blue data input                       |
| 18  | B1     | I   | Blue data input                       |
| 19  | B0     | I   | Blue data input (LSB)                 |
| 20  | GND    | P   | Power ground                          |
| 21  | G5     | I   | Green data input (MSB)                |
| 22  | G4     | I   | Green data input                      |
| 23  | G3     | I   | Green data input                      |
| 24  | GND    | P   | Power ground                          |
| 25  | G2     | I   | Green data input                      |
| 26  | G1     | I   | Green data input                      |
| 27  | G0     | I   | Green data input (LSB)                |
| 28  | GND    | P   | Power ground                          |
| 29  | R5     | I   | Red data input (MSB)                  |
| 30  | R4     | I   | Red data input                        |
| 31  | R3     | I   | Red data input                        |
| 32  | GND    | P   | Power ground                          |
| 33  | R2     | I   | Red data input                        |
| 34  | R1     | I   | Red data input                        |
| 35  | R0     | I   | Red data input (LSB)                  |
| 36  | GND    | P   | Power ground                          |
| 37  | DCLK   | I   | Sample clock (33.3 MHz typ)           |
| 38  | GND    | P   | Power ground                          |
| 39  | L/R    | I   | Left/Right scan direction             |
| 40  | U/D    | I   | Up/Down scan direction                |

### AT070TN83 Notes:
- **ADJ (Pin 3)**: PWM brightness control, 0-3.3V, 100-300Hz frequency
- **MODE (Pin 8)**: HIGH = DE mode (HS/VS floating), LOW = HV mode (DE floating)
- **L/R + U/D Scan Direction**:
  | U/D | L/R | Scan Direction |
  |-----|-----|----------------|
  | GND | VCC | Up-down, Left-right |
  | VCC | GND | Down-up, Right-left |
  | GND | GND | Up-down, Right-left |
  | VCC | VCC | Down-up, Left-right |

## RT1060-EVK J8 Pinout (RK043FN02H-CT) - from Rocktech Datasheet

| Pin | Signal    | Function                              |
|-----|-----------|---------------------------------------|
|  1  | K         | Backlight LED cathode                 |
|  2  | A         | Backlight LED anode                   |
|  3  | GND       | Ground                                |
|  4  | VDD       | 3.3V LCD power                        |
|  5  | R0        | Red bit 0 (LSB)                       |
|  6  | R1        | Red bit 1                             |
|  7  | R2        | Red bit 2                             |
|  8  | R3        | Red bit 3                             |
|  9  | R4        | Red bit 4                             |
| 10  | R5        | Red bit 5                             |
| 11  | R6        | Red bit 6                             |
| 12  | R7        | Red bit 7 (MSB)                       |
| 13  | G0        | Green bit 0 (LSB)                     |
| 14  | G1        | Green bit 1                           |
| 15  | G2        | Green bit 2                           |
| 16  | G3        | Green bit 3                           |
| 17  | G4        | Green bit 4                           |
| 18  | G5        | Green bit 5                           |
| 19  | G6        | Green bit 6                           |
| 20  | G7        | Green bit 7 (MSB)                     |
| 21  | B0        | Blue bit 0 (LSB)                      |
| 22  | B1        | Blue bit 1                            |
| 23  | B2        | Blue bit 2                            |
| 24  | B3        | Blue bit 3                            |
| 25  | B4        | Blue bit 4                            |
| 26  | B5        | Blue bit 5                            |
| 27  | B6        | Blue bit 6                            |
| 28  | B7        | Blue bit 7 (MSB)                      |
| 29  | GND       | Ground                                |
| 30  | CLK       | Pixel clock (5-12 MHz, typ 9 MHz)     |
| 31  | DISP      | Standby mode (1=normal, 0=standby)    |
| 32  | HSYNC     | Horizontal sync                       |
| 33  | VSYNC     | Vertical sync                         |
| 34  | DE        | Data enable                           |
| 35  | NC        | Not connected                         |
| 36  | GND       | Ground                                |
| 37  | NC        | Not connected                         |
| 38  | NC        | Not connected                         |
| 39  | NC        | Not connected                         |
| 40  | NC        | Not connected                         |

### RK043FN02H-CT Notes:
- **Backlight**: Requires 15-17V @ 40mA (boost converter needed)
- **DISP (Pin 31)**: Standby control, not just display enable
- **Touch IC**: FT5336GQQ (I2C, 5-point multitouch)
- **DCLK range**: 5-12 MHz (typical 9 MHz)

## Side-by-Side Comparison

| Pin | RT1060-EVK (J8)    | AT070TN83 V.1      | Compatible? |
|-----|--------------------|--------------------|-------------|
|  1  | K (BL Cathode)     | VLED (5V power)    | NO          |
|  2  | A (BL Anode)       | VLED (5V power)    | NO          |
|  3  | GND                | ADJ (PWM)          | NO          |
|  4  | VDD (3.3V)         | GLED (GND)         | NO          |
|  5  | R0                 | GLED (GND)         | **DANGER**  |
|  6  | R1                 | VCC (3.3V)         | NO          |
|  7  | R2                 | VCC (3.3V)         | NO          |
|  8  | R3                 | MODE               | NO          |
|  9  | R4                 | DE                 | NO          |
| 10  | R5                 | VS                 | NO          |
| 11  | R6                 | HS                 | NO          |
| 12  | R7                 | GND                | NO          |
| 13  | G0                 | B5                 | NO          |
| 14  | G1                 | B4                 | NO          |
| 15  | G2                 | B3                 | NO          |
| 16  | G3                 | GND                | NO          |
| 17  | G4                 | B2                 | NO          |
| 18  | G5                 | B1                 | NO          |
| 19  | G6                 | B0                 | NO          |
| 20  | G7                 | GND                | NO          |
| 21  | B0                 | G5                 | NO          |
| 22  | B1                 | G4                 | NO          |
| 23  | B2                 | G3                 | NO          |
| 24  | B3                 | GND                | NO          |
| 25  | B4                 | G2                 | NO          |
| 26  | B5                 | G1                 | NO          |
| 27  | B6                 | G0                 | NO          |
| 28  | B7                 | GND                | NO          |
| 29  | GND                | R5                 | NO          |
| 30  | CLK                | R4                 | NO          |
| 31  | DISP (standby)     | R3                 | NO          |
| 32  | HSYNC              | GND                | NO          |
| 33  | VSYNC              | R2                 | NO          |
| 34  | DE                 | R1                 | NO          |
| 35  | NC                 | R0                 | -           |
| 36  | GND                | GND                | YES         |
| 37  | NC                 | DCLK               | -           |
| 38  | NC                 | GND                | -           |
| 39  | NC                 | L/R                | -           |
| 40  | NC                 | U/D                | -           |

## Key Differences Summary

| Feature              | RT1060-EVK              | AT070TN83 V.1           |
|----------------------|-------------------------|-------------------------|
| LCD Panel            | RK043FN02H-CT           | AT070TN83 V.1           |
| Resolution           | 480x272                 | 800x480                 |
| Panel Capability     | RGB888 (24-bit)         | RGB666 (18-bit)         |
| Actual Usage         | **RGB565 (16-bit)**     | **RGB565 (16-bit)**     |
| Red Active Bits      | R7-R3 (5 bits)          | R5-R1 (5 bits)          |
| Green Active Bits    | G7-G2 (6 bits)          | G5-G0 (6 bits)          |
| Blue Active Bits     | B7-B3 (5 bits)          | B5-B1 (5 bits)          |
| LSB Bits             | R0-2, G0-1, B0-2 = GND  | R0, B0 = GND            |
| Pixel Clock          | 9 MHz (typical)         | 33.3 MHz (typical)      |
| Backlight Power      | Pin 1-2                 | Pin 1-2 (5V)            |
| Backlight Control    | External                | Pin 3 (PWM)             |
| Logic Power          | Pin 4 (3.3V)            | Pin 6-7 (3.3V)          |
| Data Order           | R-G-B (pins 5-28)       | B-G-R (pins 13-35)      |
| DCLK Position        | Pin 30                  | Pin 37                  |
| Scan Direction       | Not configurable        | L/R (39), U/D (40)      |

## Connector Compatibility

**NOT COMPATIBLE - COMPLETELY DIFFERENT PINOUTS!**

Critical differences:
1. **Backlight**: Both use pins 1-2 but EVK is LED +/-, AT070TN83 is 5V power
2. **Power/GND**: Different positions for VCC and GND throughout
3. **Data order**: EVK uses R-G-B, AT070TN83 uses B-G-R
4. **Control signals**: DCLK, DE, HS, VS are in completely different positions
5. **Pin 5 DANGER**: EVK drives R0 data, AT070TN83 expects GND (would short!)

## STM32H743 GPIO Assignments for AT070TN83

The FK743M2-IIT6 board connects to AT070TN83 with the following GPIO mapping:

### LTDC Data Pins (RGB565 active, R0/B0 tied to GND)
| Signal | STM32 GPIO | LCD Pin |
|--------|------------|---------|
| R5     | PG6        | 29      |
| R4     | PH12       | 30      |
| R3     | PH11       | 31      |
| R2     | PH10       | 33      |
| R1     | PH9        | 34      |
| R0     | PH8        | 35      |
| G5     | PI2        | 21      |
| G4     | PI1        | 22      |
| G3     | PI0        | 23      |
| G2     | PH15       | 25      |
| G1     | PH14       | 26      |
| G0     | PH13       | 27      |
| B5     | PI7        | 13      |
| B4     | PI6        | 14      |
| B3     | PI5        | 15      |
| B2     | PI4        | 17      |
| B1     | PA8        | 18      |
| B0     | PD6        | 19      |

### Control Pins
| Signal | STM32 GPIO | LCD Pin |
|--------|------------|---------|
| DCLK   | PG7        | 37      |
| DE     | PF10       | 9       |
| HS     | PI10       | 11      |
| VS     | PI9        | 10      |
| MODE   | PH4        | 8       |
| L/R    | PI11       | 39      |
| U/D    | PI8        | 40      |
| ADJ    | PH6 (PWM)  | 3       |

## Visual Comparison

```
RT1060-EVK J8 (RK043FN02H-CT)       AT070TN83 V.1 (Innolux)
┌────────────────────────────┐      ┌────────────────────────────┐
│ 1  K     │  2  A           │      │ 1  VLED  │  2  VLED        │
│ 3  GND   │  4  VDD         │      │ 3  ADJ   │  4  GLED        │
│ 5  R0    │  6  R1          │      │ 5  GLED  │  6  VCC         │
│ 7  R2    │  8  R3          │      │ 7  VCC   │  8  MODE        │
│ 9  R4    │ 10  R5          │      │ 9  DE    │ 10  VS          │
│ 11 R6    │ 12  R7          │      │ 11 HS    │ 12  GND         │
│ 13 G0    │ 14  G1          │      │ 13 B5    │ 14  B4          │
│ 15 G2    │ 16  G3          │      │ 15 B3    │ 16  GND         │
│ 17 G4    │ 18  G5          │      │ 17 B2    │ 18  B1          │
│ 19 G6    │ 20  G7          │      │ 19 B0    │ 20  GND         │
│ 21 B0    │ 22  B1          │      │ 21 G5    │ 22  G4          │
│ 23 B2    │ 24  B3          │      │ 23 G3    │ 24  GND         │
│ 25 B4    │ 26  B5          │      │ 25 G2    │ 26  G1          │
│ 27 B6    │ 28  B7          │      │ 27 G0    │ 28  GND         │
│ 29 GND   │ 30  CLK         │      │ 29 R5    │ 30  R4          │
│ 31 DISP  │ 32  HSYNC       │      │ 31 R3    │ 32  GND         │
│ 33 VSYNC │ 34  DE          │      │ 33 R2    │ 34  R1          │
│ 35 NC    │ 36  GND         │      │ 35 R0    │ 36  GND         │
│ 37 NC    │ 38  NC          │      │ 37 DCLK  │ 38  GND         │
│ 39 NC    │ 40  NC          │      │ 39 L/R   │ 40  U/D         │
└────────────────────────────┘      └────────────────────────────┘
```

## References

- AT070TN83-V1.pdf - Innolux datasheet (in this directory)
- RK043FN02H-CT.pdf - Rocktech datasheet (in this directory)
- RT1060-EVK schematic - NXP reference design
