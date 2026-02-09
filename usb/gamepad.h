/*
 * USB Gamepad Interface
 * Based on joypad-os button definitions (W3C Gamepad API compatible)
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef _GAMEPAD_H_
#define _GAMEPAD_H_

#include <stdint.h>
#include <stdbool.h>

/*******************************************************************************
 * Button Definitions (W3C Gamepad API order)
 ******************************************************************************/

/* Face buttons */
#define GP_BUTTON_B1     (1U << 0)   /* A/B/Cross - Bottom face button */
#define GP_BUTTON_B2     (1U << 1)   /* B/A/Circle - Right face button */
#define GP_BUTTON_B3     (1U << 2)   /* X/Y/Square - Left face button */
#define GP_BUTTON_B4     (1U << 3)   /* Y/X/Triangle - Top face button */

/* Shoulder buttons */
#define GP_BUTTON_L1     (1U << 4)   /* Left bumper / L / L1 */
#define GP_BUTTON_R1     (1U << 5)   /* Right bumper / R / R1 */
#define GP_BUTTON_L2     (1U << 6)   /* Left trigger / ZL / L2 (digital) */
#define GP_BUTTON_R2     (1U << 7)   /* Right trigger / ZR / R2 (digital) */

/* Meta buttons */
#define GP_BUTTON_S1     (1U << 8)   /* Select / Back / Share / - */
#define GP_BUTTON_S2     (1U << 9)   /* Start / Menu / Options / + */

/* Stick clicks */
#define GP_BUTTON_L3     (1U << 10)  /* Left stick click / LS */
#define GP_BUTTON_R3     (1U << 11)  /* Right stick click / RS */

/* D-pad */
#define GP_BUTTON_DU     (1U << 12)  /* D-pad Up */
#define GP_BUTTON_DD     (1U << 13)  /* D-pad Down */
#define GP_BUTTON_DL     (1U << 14)  /* D-pad Left */
#define GP_BUTTON_DR     (1U << 15)  /* D-pad Right */

/* Auxiliary buttons */
#define GP_BUTTON_A1     (1U << 16)  /* Home / Guide / PS */
#define GP_BUTTON_A2     (1U << 17)  /* Capture / Touchpad click */
#define GP_BUTTON_A3     (1U << 18)  /* FN / Extra */
#define GP_BUTTON_A4     (1U << 19)  /* Turbo / Extra */

/*******************************************************************************
 * Analog Axis Indices
 ******************************************************************************/

#define GP_AXIS_LX       0   /* Left stick X */
#define GP_AXIS_LY       1   /* Left stick Y */
#define GP_AXIS_RX       2   /* Right stick X */
#define GP_AXIS_RY       3   /* Right stick Y */
#define GP_AXIS_L2       4   /* Left trigger analog */
#define GP_AXIS_R2       5   /* Right trigger analog */
#define GP_AXIS_COUNT    6

/* Analog center value */
#define GP_AXIS_CENTER   128

/*******************************************************************************
 * Gamepad State Structure
 ******************************************************************************/

typedef struct {
    uint32_t buttons;            /* Button bitmap (GP_BUTTON_*) */
    uint8_t  axis[GP_AXIS_COUNT]; /* Analog axes (0-255, 128=center for sticks) */
    bool     connected;          /* Controller is connected */
    uint16_t vid;                /* Vendor ID */
    uint16_t pid;                /* Product ID */
    uint8_t  dev_addr;           /* USB device address */
} gamepad_state_t;

/*******************************************************************************
 * API
 ******************************************************************************/

/* Initialize USB host for gamepad */
void Gamepad_Init(void);

/* Process USB host task (call from main loop) */
void Gamepad_Task(void);

/* Get current gamepad state (returns NULL if no gamepad connected) */
const gamepad_state_t* Gamepad_GetState(void);

/* Check if gamepad is connected */
bool Gamepad_IsConnected(void);

/* Get button name for debug output */
const char* Gamepad_GetButtonName(uint32_t button);

#endif /* _GAMEPAD_H_ */
