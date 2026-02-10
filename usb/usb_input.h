/*
 * USB Input System - Unified HID Input Support
 * Supports keyboard, mouse, and gamepad over USB Host with hub support
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef _USB_INPUT_H_
#define _USB_INPUT_H_

#include <stdint.h>
#include <stdbool.h>
#include "gamepad.h"

/*******************************************************************************
 * Keyboard Definitions
 ******************************************************************************/

/* Modifier key bits */
#define KB_MOD_LCTRL   (1U << 0)
#define KB_MOD_LSHIFT  (1U << 1)
#define KB_MOD_LALT    (1U << 2)
#define KB_MOD_LGUI    (1U << 3)
#define KB_MOD_RCTRL   (1U << 4)
#define KB_MOD_RSHIFT  (1U << 5)
#define KB_MOD_RALT    (1U << 6)
#define KB_MOD_RGUI    (1U << 7)

/* Maximum simultaneous keys (boot protocol limit) */
#define KB_MAX_KEYS    6

/* Keyboard state */
typedef struct {
    uint8_t  modifiers;           /* Modifier keys bitmap */
    uint8_t  keys[KB_MAX_KEYS];   /* Currently pressed key codes */
    bool     connected;           /* Keyboard is connected */
    uint16_t vid;                 /* Vendor ID */
    uint16_t pid;                 /* Product ID */
} keyboard_state_t;

/*******************************************************************************
 * Mouse Definitions
 ******************************************************************************/

/* Mouse button bits */
#define MOUSE_BTN_LEFT    (1U << 0)
#define MOUSE_BTN_RIGHT   (1U << 1)
#define MOUSE_BTN_MIDDLE  (1U << 2)
#define MOUSE_BTN_4       (1U << 3)
#define MOUSE_BTN_5       (1U << 4)

/* Mouse state */
typedef struct {
    uint8_t  buttons;             /* Button bitmap */
    int16_t  x;                   /* Accumulated X movement */
    int16_t  y;                   /* Accumulated Y movement */
    int8_t   wheel;               /* Wheel delta (since last read) */
    int8_t   delta_x;             /* X delta this frame */
    int8_t   delta_y;             /* Y delta this frame */
    bool     connected;           /* Mouse is connected */
    uint16_t vid;                 /* Vendor ID */
    uint16_t pid;                 /* Product ID */
} mouse_state_t;

/*******************************************************************************
 * HID Device Type
 ******************************************************************************/

typedef enum {
    HID_TYPE_UNKNOWN = 0,
    HID_TYPE_KEYBOARD,
    HID_TYPE_MOUSE,
    HID_TYPE_GAMEPAD,
} hid_device_type_t;

/*******************************************************************************
 * API
 ******************************************************************************/

/* Initialize USB host input system */
void USB_Input_Init(void);

/* Process USB host task (call from main loop) */
void USB_Input_Task(void);

/* Get current keyboard state (returns NULL if no keyboard connected) */
const keyboard_state_t* USB_Input_GetKeyboard(void);

/* Get current mouse state (returns NULL if no mouse connected) */
const mouse_state_t* USB_Input_GetMouse(void);

/* Get current gamepad state (returns NULL if no gamepad connected) */
const gamepad_state_t* USB_Input_GetGamepad(void);

/* Check if specific device type is connected */
bool USB_Input_IsKeyboardConnected(void);
bool USB_Input_IsMouseConnected(void);
bool USB_Input_IsGamepadConnected(void);

/* Clear accumulated mouse movement (call after reading) */
void USB_Input_ClearMouseDelta(void);

/* Convert HID keycode to ASCII (basic, no shift handling) */
char USB_Input_KeycodeToAscii(uint8_t keycode, uint8_t modifiers);

/* Get modifier key name */
const char* USB_Input_GetModifierName(uint8_t modifier);

#endif /* _USB_INPUT_H_ */
