/*
 * USB Input System Implementation
 * Multi-device HID support with hub enumeration
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "usb_input.h"
#include "usb_host_config.h"
#include "usb_host.h"
#include "usb_phy.h"
#include "host/usb_host_hid.h"
#if USB_HOST_CONFIG_HUB
#include "host/usb_host_hub.h"
#endif
#include "fsl_device_registers.h"
#include "fsl_debug_console.h"
#include "fsl_gpio.h"
#include "fsl_iomuxc.h"
#include "board.h"
#include <string.h>
#include <stdlib.h>

/*******************************************************************************
 * Definitions
 ******************************************************************************/

/* USB controller ID - use USB OTG2 for host (J10 on EVK) */
#define CONTROLLER_ID    kUSB_ControllerEhci1

/* USB interrupt priority */
#define USB_HOST_INTERRUPT_PRIORITY (6U)

/* HID report buffer size - needs to be large enough for report descriptors */
#define HID_BUFFER_SIZE  (256U)

/* Maximum HID devices (keyboard + mouse + gamepad + extras through hub) */
#define MAX_HID_DEVICES  (4U)

/* USB Host VBUS power enable - GPIO_AD_B0_01 controls power switch on EVK */
#define USB_HOST_VBUS_GPIO     GPIO1
#define USB_HOST_VBUS_PIN      1U

/* HID interface protocols */
#define HID_PROTOCOL_NONE     0x00
#define HID_PROTOCOL_KEYBOARD 0x01
#define HID_PROTOCOL_MOUSE    0x02

/* Application states */
typedef enum {
    kStatus_DEV_Idle = 0,
    kStatus_DEV_Attached,
    kStatus_DEV_Detached,
} usb_host_app_state_t;

/* PS3 DualShock 3 identifiers */
#define PS3_VID  0x054C
#define PS3_PID  0x0268

/* HID run state machine */
typedef enum {
    kHID_RunIdle = 0,
    kHID_RunSetInterface,
    kHID_RunWaitSetInterface,
    kHID_RunSetInterfaceDone,
    kHID_RunWaitSetIdle,
    kHID_RunSetIdleDone,
    kHID_RunWaitGetReportDescriptor,
    kHID_RunGetReportDescriptorDone,
    kHID_RunWaitSetProtocol,
    kHID_RunSetProtocolDone,
    kHID_RunPS3Enable,
    kHID_RunWaitPS3Enable,
    kHID_RunPS3EnableDone,
    kHID_RunWaitDataReceived,
    kHID_RunDataReceived,
    kHID_RunPrimeDataReceive,
} hid_run_state_t;

/* HID device instance structure */
typedef struct {
    usb_device_handle deviceHandle;
    usb_host_class_handle classHandle;
    usb_host_interface_handle interfaceHandle;
    usb_host_configuration_handle configHandle;
    uint8_t *inBuffer;
    uint16_t inMaxPacketSize;
    uint8_t deviceState;
    uint8_t prevState;
    uint8_t runState;
    uint8_t runWaitState;
    hid_device_type_t deviceType;
    uint16_t vid;
    uint16_t pid;
    uint8_t protocol;  /* HID interface protocol: 1=keyboard, 2=mouse, 0=other */
} hid_instance_t;

#if USB_HOST_CONFIG_HUB
/* Hub instance structure */
typedef struct {
    usb_device_handle deviceHandle;
    usb_host_class_handle classHandle;
    usb_host_interface_handle interfaceHandle;
    usb_host_configuration_handle configHandle;
    uint8_t deviceState;
    uint8_t prevState;
} hub_instance_t;
#endif

/*******************************************************************************
 * Variables
 ******************************************************************************/

/* USB host handle */
static usb_host_handle g_hostHandle;

/* HID instances for multiple devices */
static hid_instance_t g_hidInstances[MAX_HID_DEVICES];

#if USB_HOST_CONFIG_HUB
/* Hub instance */
static hub_instance_t g_hubInstance;
#endif

/* HID receive buffers - must be DMA aligned */
USB_DMA_NONINIT_DATA_ALIGN(USB_DATA_ALIGN_SIZE)
static uint8_t s_hidBuffers[MAX_HID_DEVICES][HID_BUFFER_SIZE];

/* Device states */
static keyboard_state_t g_keyboardState;
static mouse_state_t g_mouseState;
static gamepad_state_t g_gamepadState;

/* Previous states for change detection */
static uint8_t g_prevModifiers = 0;
static uint8_t g_prevKeys[KB_MAX_KEYS] = {0};
static uint8_t g_prevMouseButtons = 0;
static uint32_t g_prevGamepadButtons = 0;

/*******************************************************************************
 * Keycode to ASCII mapping (US layout)
 ******************************************************************************/

static const char s_keycodeToAscii[128] = {
    0, 0, 0, 0,                          /* 0x00-0x03 */
    'a', 'b', 'c', 'd', 'e', 'f', 'g',    /* 0x04-0x0A */
    'h', 'i', 'j', 'k', 'l', 'm', 'n',    /* 0x0B-0x11 */
    'o', 'p', 'q', 'r', 's', 't', 'u',    /* 0x12-0x18 */
    'v', 'w', 'x', 'y', 'z',              /* 0x19-0x1D */
    '1', '2', '3', '4', '5', '6', '7',    /* 0x1E-0x24 */
    '8', '9', '0',                        /* 0x25-0x27 */
    '\r', '\x1b', '\b', '\t', ' ',        /* 0x28-0x2C: Enter, Esc, Backspace, Tab, Space */
    '-', '=', '[', ']', '\\',             /* 0x2D-0x31 */
    '#', ';', '\'', '`', ',', '.', '/',   /* 0x32-0x38 */
    0,                                    /* 0x39: Caps Lock */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0,         /* 0x3A-0x43: F1-F10 */
    0, 0,                                 /* 0x44-0x45: F11-F12 */
    0, 0, 0, 0, 0, 0,                     /* 0x46-0x4B: PrintScreen, etc. */
    0, 0, 0, 0,                           /* 0x4C-0x4F: Delete, End, PgDn, Right */
    0, 0, 0, 0,                           /* 0x50-0x53: Left, Down, Up, NumLock */
    '/', '*', '-', '+',                   /* 0x54-0x57: Keypad */
    '\r',                                 /* 0x58: Keypad Enter */
    '1', '2', '3', '4', '5', '6', '7',    /* 0x59-0x5F: Keypad 1-7 */
    '8', '9', '0', '.',                   /* 0x60-0x63: Keypad 8, 9, 0, . */
};

static const char s_keycodeToAsciiShift[128] = {
    0, 0, 0, 0,
    'A', 'B', 'C', 'D', 'E', 'F', 'G',
    'H', 'I', 'J', 'K', 'L', 'M', 'N',
    'O', 'P', 'Q', 'R', 'S', 'T', 'U',
    'V', 'W', 'X', 'Y', 'Z',
    '!', '@', '#', '$', '%', '^', '&',
    '*', '(', ')',
    '\r', '\x1b', '\b', '\t', ' ',
    '_', '+', '{', '}', '|',
    '~', ':', '"', '~', '<', '>', '?',
};

/*******************************************************************************
 * Button/Key name tables
 ******************************************************************************/

static const struct {
    uint32_t mask;
    const char *name;
} s_gamepadButtonNames[] = {
    { GP_BUTTON_B1, "A" },
    { GP_BUTTON_B2, "B" },
    { GP_BUTTON_B3, "X" },
    { GP_BUTTON_B4, "Y" },
    { GP_BUTTON_L1, "LB" },
    { GP_BUTTON_R1, "RB" },
    { GP_BUTTON_L2, "LT" },
    { GP_BUTTON_R2, "RT" },
    { GP_BUTTON_S1, "Select" },
    { GP_BUTTON_S2, "Start" },
    { GP_BUTTON_L3, "LS" },
    { GP_BUTTON_R3, "RS" },
    { GP_BUTTON_DU, "DUp" },
    { GP_BUTTON_DD, "DDown" },
    { GP_BUTTON_DL, "DLeft" },
    { GP_BUTTON_DR, "DRight" },
    { GP_BUTTON_A1, "Home" },
    { GP_BUTTON_A2, "Capture" },
    { 0, NULL }
};

/*******************************************************************************
 * Prototypes
 ******************************************************************************/

static usb_status_t USB_HostEvent(usb_device_handle deviceHandle,
                                  usb_host_configuration_handle configurationHandle,
                                  uint32_t eventCode);
static void USB_HostHidControlCallback(void *param, uint8_t *data, uint32_t dataLength, usb_status_t status);
static void USB_HostHidInCallback(void *param, uint8_t *data, uint32_t dataLength, usb_status_t status);
static void ProcessKeyboardReport(hid_instance_t *hid, const uint8_t *report, uint16_t len);
static void ProcessMouseReport(hid_instance_t *hid, const uint8_t *report, uint16_t len);
static void ProcessGamepadReport(hid_instance_t *hid, const uint8_t *report, uint16_t len);
static hid_instance_t* FindFreeHidInstance(void);
static hid_instance_t* FindHidInstanceByDevice(usb_device_handle deviceHandle);
static hid_instance_t* FindHidInstanceByConfig(usb_host_configuration_handle configHandle);

/*******************************************************************************
 * USB IRQ Handlers
 ******************************************************************************/

static volatile uint32_t g_usb_irq_count = 0;

void USB_OTG2_IRQHandler(void)
{
    g_usb_irq_count++;
    USB_HostEhciIsrFunction(g_hostHandle);
}

/*******************************************************************************
 * USB Host Clock and Power Setup
 ******************************************************************************/

static void USB_HostClockInit(void)
{
    usb_phy_config_struct_t phyConfig = {
        BOARD_USB_PHY_D_CAL,
        BOARD_USB_PHY_TXCAL45DP,
        BOARD_USB_PHY_TXCAL45DM,
    };

    CLOCK_EnableUsbhs1PhyPllClock(kCLOCK_Usbphy480M, 480000000U);
    CLOCK_EnableUsbhs1Clock(kCLOCK_Usb480M, 480000000U);
    USB_EhciPhyInit(CONTROLLER_ID, BOARD_XTAL0_CLK_HZ, &phyConfig);
}

static void USB_HostVbusInit(void)
{
    gpio_pin_config_t pinConfig = {
        .direction = kGPIO_DigitalOutput,
        .outputLogic = 0U,  /* LOW = VBUS ON (NMOS Q15 inverts: LOW→EN high→power on) */
        .interruptMode = kGPIO_NoIntmode
    };

    /* Configure GPIO_AD_B0_01 pin mux as GPIO1_IO01 */
    IOMUXC_SetPinMux(IOMUXC_GPIO_AD_B0_01_GPIO1_IO01, 0U);
    IOMUXC_SetPinConfig(IOMUXC_GPIO_AD_B0_01_GPIO1_IO01,
        IOMUXC_SW_PAD_CTL_PAD_DSE(6U) |   /* Drive strength */
        IOMUXC_SW_PAD_CTL_PAD_SPEED(2U) | /* Fast */
        IOMUXC_SW_PAD_CTL_PAD_SRE_MASK);  /* Fast slew rate */

    GPIO_PinInit(USB_HOST_VBUS_GPIO, USB_HOST_VBUS_PIN, &pinConfig);
    PRINTF("[USB] VBUS power enabled (GPIO1.1=LOW, pin mux configured)\r\n");
}

static void USB_HostIsrEnable(void)
{
    uint8_t irqNumber;
    uint8_t usbHOSTEhciIrq[] = USBHS_IRQS;

    irqNumber = usbHOSTEhciIrq[CONTROLLER_ID - kUSB_ControllerEhci0];
    NVIC_SetPriority((IRQn_Type)irqNumber, USB_HOST_INTERRUPT_PRIORITY);
    EnableIRQ((IRQn_Type)irqNumber);
}

/*******************************************************************************
 * HID Instance Management
 ******************************************************************************/

static hid_instance_t* FindFreeHidInstance(void)
{
    for (int i = 0; i < MAX_HID_DEVICES; i++) {
        if (g_hidInstances[i].deviceState == kStatus_DEV_Idle &&
            g_hidInstances[i].deviceHandle == NULL) {
            g_hidInstances[i].inBuffer = s_hidBuffers[i];
            return &g_hidInstances[i];
        }
    }
    return NULL;
}

static hid_instance_t* FindHidInstanceByDevice(usb_device_handle deviceHandle)
{
    for (int i = 0; i < MAX_HID_DEVICES; i++) {
        if (g_hidInstances[i].deviceHandle == deviceHandle) {
            return &g_hidInstances[i];
        }
    }
    return NULL;
}

static hid_instance_t* FindHidInstanceByConfig(usb_host_configuration_handle configHandle)
{
    for (int i = 0; i < MAX_HID_DEVICES; i++) {
        if (g_hidInstances[i].configHandle == configHandle) {
            return &g_hidInstances[i];
        }
    }
    return NULL;
}

/*******************************************************************************
 * Keyboard Report Processing
 ******************************************************************************/

static void ProcessKeyboardReport(hid_instance_t *hid, const uint8_t *report, uint16_t len)
{
    if (len < 8) return;  /* Boot protocol keyboard report is 8 bytes */

    /* Boot protocol format:
     * Byte 0: Modifier keys
     * Byte 1: Reserved
     * Bytes 2-7: Key codes (up to 6 keys) */

    uint8_t modifiers = report[0];
    const uint8_t *keys = &report[2];

    /* Update keyboard state */
    g_keyboardState.modifiers = modifiers;
    memcpy(g_keyboardState.keys, keys, KB_MAX_KEYS);

    /* Check for new key presses */
    for (int i = 0; i < KB_MAX_KEYS; i++) {
        uint8_t key = keys[i];
        if (key == 0 || key == 1) continue;  /* No key or error rollover */

        /* Check if this is a new key press */
        bool isNew = true;
        for (int j = 0; j < KB_MAX_KEYS; j++) {
            if (g_prevKeys[j] == key) {
                isNew = false;
                break;
            }
        }

        if (isNew) {
            char ch = USB_Input_KeycodeToAscii(key, modifiers);
            if (ch >= 32 && ch < 127) {
                PRINTF("[Keyboard] Key pressed: '%c' (0x%02X)\r\n", ch, key);
            } else if (ch == '\r') {
                PRINTF("[Keyboard] Key pressed: Enter\r\n");
            } else if (ch == '\b') {
                PRINTF("[Keyboard] Key pressed: Backspace\r\n");
            } else if (ch == '\t') {
                PRINTF("[Keyboard] Key pressed: Tab\r\n");
            } else if (ch == '\x1b') {
                PRINTF("[Keyboard] Key pressed: Escape\r\n");
            } else {
                PRINTF("[Keyboard] Key pressed: 0x%02X\r\n", key);
            }
        }
    }

    /* Check for key releases */
    for (int i = 0; i < KB_MAX_KEYS; i++) {
        uint8_t prevKey = g_prevKeys[i];
        if (prevKey == 0 || prevKey == 1) continue;

        bool isReleased = true;
        for (int j = 0; j < KB_MAX_KEYS; j++) {
            if (keys[j] == prevKey) {
                isReleased = false;
                break;
            }
        }

        if (isReleased) {
            char ch = USB_Input_KeycodeToAscii(prevKey, 0);
            if (ch >= 32 && ch < 127) {
                PRINTF("[Keyboard] Key released: '%c'\r\n", ch);
            } else {
                PRINTF("[Keyboard] Key released: 0x%02X\r\n", prevKey);
            }
        }
    }

    /* Check for modifier changes */
    uint8_t modChanged = modifiers ^ g_prevModifiers;
    if (modChanged) {
        if (modChanged & KB_MOD_LSHIFT) {
            PRINTF("[Keyboard] %s: Left Shift\r\n",
                   (modifiers & KB_MOD_LSHIFT) ? "Pressed" : "Released");
        }
        if (modChanged & KB_MOD_RSHIFT) {
            PRINTF("[Keyboard] %s: Right Shift\r\n",
                   (modifiers & KB_MOD_RSHIFT) ? "Pressed" : "Released");
        }
        if (modChanged & KB_MOD_LCTRL) {
            PRINTF("[Keyboard] %s: Left Ctrl\r\n",
                   (modifiers & KB_MOD_LCTRL) ? "Pressed" : "Released");
        }
        if (modChanged & KB_MOD_RCTRL) {
            PRINTF("[Keyboard] %s: Right Ctrl\r\n",
                   (modifiers & KB_MOD_RCTRL) ? "Pressed" : "Released");
        }
        if (modChanged & KB_MOD_LALT) {
            PRINTF("[Keyboard] %s: Left Alt\r\n",
                   (modifiers & KB_MOD_LALT) ? "Pressed" : "Released");
        }
        if (modChanged & KB_MOD_RALT) {
            PRINTF("[Keyboard] %s: Right Alt\r\n",
                   (modifiers & KB_MOD_RALT) ? "Pressed" : "Released");
        }
    }

    g_prevModifiers = modifiers;
    memcpy(g_prevKeys, keys, KB_MAX_KEYS);
}

/*******************************************************************************
 * Mouse Report Processing
 ******************************************************************************/

static void ProcessMouseReport(hid_instance_t *hid, const uint8_t *report, uint16_t len)
{
    if (len < 3) return;  /* Minimum: buttons, X, Y */

    /* Boot protocol format:
     * Byte 0: Buttons
     * Byte 1: X movement (signed)
     * Byte 2: Y movement (signed)
     * Note: Wheel requires report protocol with HID descriptor parsing */

    uint8_t buttons = report[0];
    int8_t deltaX = (int8_t)report[1];
    int8_t deltaY = (int8_t)report[2];
    int8_t wheel = 0;  /* Boot protocol doesn't include wheel */

    /* Update mouse state */
    g_mouseState.buttons = buttons;
    g_mouseState.delta_x = deltaX;
    g_mouseState.delta_y = deltaY;
    g_mouseState.wheel = wheel;

    /* Accumulate position (could implement clamping or wrapping) */
    g_mouseState.x += deltaX;
    g_mouseState.y += deltaY;

    /* Print button changes */
    uint8_t buttonChanged = buttons ^ g_prevMouseButtons;
    if (buttonChanged) {
        if (buttonChanged & MOUSE_BTN_LEFT) {
            PRINTF("[Mouse] Left button %s\r\n",
                   (buttons & MOUSE_BTN_LEFT) ? "pressed" : "released");
        }
        if (buttonChanged & MOUSE_BTN_RIGHT) {
            PRINTF("[Mouse] Right button %s\r\n",
                   (buttons & MOUSE_BTN_RIGHT) ? "pressed" : "released");
        }
        if (buttonChanged & MOUSE_BTN_MIDDLE) {
            PRINTF("[Mouse] Middle button %s\r\n",
                   (buttons & MOUSE_BTN_MIDDLE) ? "pressed" : "released");
        }
    }

    /* Print movement if significant */
    /* Note: SDK PRINTF has issues with negative values, handle manually */
    if (abs(deltaX) > 5 || abs(deltaY) > 5) {
        char xsign = (deltaX < 0) ? '-' : '+';
        char ysign = (deltaY < 0) ? '-' : '+';
        int dx = (deltaX < 0) ? -deltaX : deltaX;
        int dy = (deltaY < 0) ? -deltaY : deltaY;
        PRINTF("[Mouse] Move: X=%c%d Y=%c%d\r\n", xsign, dx, ysign, dy);
    }

    g_prevMouseButtons = buttons;
}

/*******************************************************************************
 * Gamepad Report Processing
 ******************************************************************************/

static void ProcessGamepadReport(hid_instance_t *hid, const uint8_t *report, uint16_t len)
{
    /* Check for PS3 controller */
    if (hid->vid == PS3_VID && hid->pid == PS3_PID) {
        /*
         * PS3 DualShock 3 Report Format (64 bytes):
         * Byte 0:    Report ID (0x01)
         * Byte 1:    Unknown/padding
         * Byte 2:    Buttons low byte
         *            Bit 0: Select,  Bit 1: L3,    Bit 2: R3,    Bit 3: Start
         *            Bit 4: D-Up,    Bit 5: D-Right, Bit 6: D-Down, Bit 7: D-Left
         * Byte 3:    Buttons high byte
         *            Bit 0: L2,      Bit 1: R2,    Bit 2: L1,    Bit 3: R1
         *            Bit 4: Triangle, Bit 5: Circle, Bit 6: Cross, Bit 7: Square
         * Byte 4:    PS button
         * Byte 5:    Unknown/padding
         * Byte 6:    Left stick X (0=left, 128=center, 255=right)
         * Byte 7:    Left stick Y (0=up, 128=center, 255=down)
         * Byte 8:    Right stick X
         * Byte 9:    Right stick Y
         * Bytes 10-21: Pressure sensors (L2 at byte 19, R2 at byte 20)
         */
        if (len < 10) return;

        uint32_t buttons = 0;
        /* Note: bytes shifted +1 compared to joypad-os structure */
        uint8_t btnLow = report[2];   /* select, l3, r3, start, dpad */
        uint8_t btnHigh = report[3];  /* l2, r2, l1, r1, triangle, circle, cross, square */
        uint8_t psBtn = report[4];    /* PS button */

        /* D-pad (byte 1, bits 4-7) */
        if (btnLow & 0x10) buttons |= GP_BUTTON_DU;  /* Up */
        if (btnLow & 0x40) buttons |= GP_BUTTON_DD;  /* Down */
        if (btnLow & 0x80) buttons |= GP_BUTTON_DL;  /* Left */
        if (btnLow & 0x20) buttons |= GP_BUTTON_DR;  /* Right */

        /* Start/Select/L3/R3 (byte 1, bits 0-3) */
        if (btnLow & 0x08) buttons |= GP_BUTTON_S2;  /* Start */
        if (btnLow & 0x01) buttons |= GP_BUTTON_S1;  /* Select */
        if (btnLow & 0x02) buttons |= GP_BUTTON_L3;  /* L3 */
        if (btnLow & 0x04) buttons |= GP_BUTTON_R3;  /* R3 */

        /* Shoulder buttons (byte 2, bits 2-3) */
        if (btnHigh & 0x04) buttons |= GP_BUTTON_L1;  /* L1 */
        if (btnHigh & 0x08) buttons |= GP_BUTTON_R1;  /* R1 */

        /* Triggers digital (byte 2, bits 0-1) */
        if (btnHigh & 0x01) buttons |= GP_BUTTON_L2;  /* L2 */
        if (btnHigh & 0x02) buttons |= GP_BUTTON_R2;  /* R2 */

        /* Face buttons (byte 2, bits 4-7) */
        if (btnHigh & 0x40) buttons |= GP_BUTTON_B1;  /* Cross (A) */
        if (btnHigh & 0x20) buttons |= GP_BUTTON_B2;  /* Circle (B) */
        if (btnHigh & 0x80) buttons |= GP_BUTTON_B3;  /* Square (X) */
        if (btnHigh & 0x10) buttons |= GP_BUTTON_B4;  /* Triangle (Y) */

        /* PS button (byte 3) */
        if (psBtn) buttons |= GP_BUTTON_A1;

        /* Analog sticks (bytes 6-9, already 0-255 format) */
        /* Note: extra padding byte at 5 compared to joypad-os structure */
        g_gamepadState.axis[GP_AXIS_LX] = report[6];
        g_gamepadState.axis[GP_AXIS_LY] = report[7];
        g_gamepadState.axis[GP_AXIS_RX] = report[8];
        g_gamepadState.axis[GP_AXIS_RY] = report[9];

        /* Analog triggers from pressure sensors (bytes 19-20) */
        if (len >= 21) {
            g_gamepadState.axis[GP_AXIS_L2] = report[19];  /* L2 pressure */
            g_gamepadState.axis[GP_AXIS_R2] = report[20];  /* R2 pressure */
        }

        g_gamepadState.buttons = buttons;

        /* Print button changes */
        uint32_t pressed = buttons & ~g_prevGamepadButtons;
        uint32_t released = g_prevGamepadButtons & ~buttons;

        for (int i = 0; s_gamepadButtonNames[i].name != NULL; i++) {
            if (pressed & s_gamepadButtonNames[i].mask) {
                PRINTF("[Gamepad] %s pressed\r\n", s_gamepadButtonNames[i].name);
            }
            if (released & s_gamepadButtonNames[i].mask) {
                PRINTF("[Gamepad] %s released\r\n", s_gamepadButtonNames[i].name);
            }
        }

        /* Print analog changes */
        static uint8_t ps3_prevLX = 128, ps3_prevLY = 128, ps3_prevRX = 128, ps3_prevRY = 128;
        if (abs((int)g_gamepadState.axis[GP_AXIS_LX] - (int)ps3_prevLX) > 10 ||
            abs((int)g_gamepadState.axis[GP_AXIS_LY] - (int)ps3_prevLY) > 10) {
            PRINTF("[Gamepad] Left stick: X=%d Y=%d\r\n",
                   g_gamepadState.axis[GP_AXIS_LX], g_gamepadState.axis[GP_AXIS_LY]);
            ps3_prevLX = g_gamepadState.axis[GP_AXIS_LX];
            ps3_prevLY = g_gamepadState.axis[GP_AXIS_LY];
        }
        if (abs((int)g_gamepadState.axis[GP_AXIS_RX] - (int)ps3_prevRX) > 10 ||
            abs((int)g_gamepadState.axis[GP_AXIS_RY] - (int)ps3_prevRY) > 10) {
            PRINTF("[Gamepad] Right stick: X=%d Y=%d\r\n",
                   g_gamepadState.axis[GP_AXIS_RX], g_gamepadState.axis[GP_AXIS_RY]);
            ps3_prevRX = g_gamepadState.axis[GP_AXIS_RX];
            ps3_prevRY = g_gamepadState.axis[GP_AXIS_RY];
        }

        g_prevGamepadButtons = buttons;
        return;
    }

    if (len < 14) return;

    /*
     * Xbox 360 Controller Report Format (20 bytes):
     * Byte 0:     0x00 (message type)
     * Byte 1:     0x14 (length = 20)
     * Byte 2:     Digital buttons low byte
     *             Bit 0: D-pad Up
     *             Bit 1: D-pad Down
     *             Bit 2: D-pad Left
     *             Bit 3: D-pad Right
     *             Bit 4: Start
     *             Bit 5: Back/Select
     *             Bit 6: L3 (left stick click)
     *             Bit 7: R3 (right stick click)
     * Byte 3:     Digital buttons high byte
     *             Bit 0: LB (L1)
     *             Bit 1: RB (R1)
     *             Bit 2: Guide (Xbox button)
     *             Bit 3: (unused)
     *             Bit 4: A
     *             Bit 5: B
     *             Bit 6: X
     *             Bit 7: Y
     * Byte 4:     Left trigger (0-255)
     * Byte 5:     Right trigger (0-255)
     * Bytes 6-7:  Left stick X (int16_t, little-endian)
     * Bytes 8-9:  Left stick Y (int16_t, little-endian)
     * Bytes 10-11: Right stick X (int16_t, little-endian)
     * Bytes 12-13: Right stick Y (int16_t, little-endian)
     */

    uint32_t buttons = 0;
    uint8_t btnLow = report[2];
    uint8_t btnHigh = report[3];

    /* D-pad (byte 2, bits 0-3) */
    if (btnLow & 0x01) buttons |= GP_BUTTON_DU;
    if (btnLow & 0x02) buttons |= GP_BUTTON_DD;
    if (btnLow & 0x04) buttons |= GP_BUTTON_DL;
    if (btnLow & 0x08) buttons |= GP_BUTTON_DR;

    /* Start/Back/L3/R3 (byte 2, bits 4-7) */
    if (btnLow & 0x10) buttons |= GP_BUTTON_S2;  /* Start */
    if (btnLow & 0x20) buttons |= GP_BUTTON_S1;  /* Back/Select */
    if (btnLow & 0x40) buttons |= GP_BUTTON_L3;  /* Left stick click */
    if (btnLow & 0x80) buttons |= GP_BUTTON_R3;  /* Right stick click */

    /* LB/RB/Guide (byte 3, bits 0-2) */
    if (btnHigh & 0x01) buttons |= GP_BUTTON_L1;  /* LB */
    if (btnHigh & 0x02) buttons |= GP_BUTTON_R1;  /* RB */
    if (btnHigh & 0x04) buttons |= GP_BUTTON_A1;  /* Guide/Xbox button */

    /* Face buttons A/B/X/Y (byte 3, bits 4-7) */
    if (btnHigh & 0x10) buttons |= GP_BUTTON_B1;  /* A */
    if (btnHigh & 0x20) buttons |= GP_BUTTON_B2;  /* B */
    if (btnHigh & 0x40) buttons |= GP_BUTTON_B3;  /* X */
    if (btnHigh & 0x80) buttons |= GP_BUTTON_B4;  /* Y */

    /* Triggers (bytes 4-5, 0-255) */
    g_gamepadState.axis[GP_AXIS_L2] = report[4];
    g_gamepadState.axis[GP_AXIS_R2] = report[5];
    if (report[4] > 128) buttons |= GP_BUTTON_L2;
    if (report[5] > 128) buttons |= GP_BUTTON_R2;

    /* Analog sticks (bytes 6-13, int16_t little-endian → uint8_t 0-255) */
    int16_t lx = (int16_t)(report[6] | (report[7] << 8));
    int16_t ly = (int16_t)(report[8] | (report[9] << 8));
    int16_t rx = (int16_t)(report[10] | (report[11] << 8));
    int16_t ry = (int16_t)(report[12] | (report[13] << 8));

    /* Convert int16_t (-32768 to +32767) to uint8_t (0-255, 128=center) */
    g_gamepadState.axis[GP_AXIS_LX] = (uint8_t)((lx >> 8) + 128);
    g_gamepadState.axis[GP_AXIS_LY] = (uint8_t)(255 - ((ly >> 8) + 128));  /* Invert Y */
    g_gamepadState.axis[GP_AXIS_RX] = (uint8_t)((rx >> 8) + 128);
    g_gamepadState.axis[GP_AXIS_RY] = (uint8_t)(255 - ((ry >> 8) + 128));  /* Invert Y */

    g_gamepadState.buttons = buttons;

    /* Print button changes */
    uint32_t pressed = buttons & ~g_prevGamepadButtons;
    uint32_t released = g_prevGamepadButtons & ~buttons;

    for (int i = 0; s_gamepadButtonNames[i].name != NULL; i++) {
        if (pressed & s_gamepadButtonNames[i].mask) {
            PRINTF("[Gamepad] %s pressed\r\n", s_gamepadButtonNames[i].name);
        }
        if (released & s_gamepadButtonNames[i].mask) {
            PRINTF("[Gamepad] %s released\r\n", s_gamepadButtonNames[i].name);
        }
    }

    /* Print analog changes */
    static uint8_t prevLX = 128, prevLY = 128, prevRX = 128, prevRY = 128;
    if (abs((int)g_gamepadState.axis[GP_AXIS_LX] - (int)prevLX) > 10 ||
        abs((int)g_gamepadState.axis[GP_AXIS_LY] - (int)prevLY) > 10) {
        PRINTF("[Gamepad] Left stick: X=%d Y=%d\r\n",
               g_gamepadState.axis[GP_AXIS_LX], g_gamepadState.axis[GP_AXIS_LY]);
        prevLX = g_gamepadState.axis[GP_AXIS_LX];
        prevLY = g_gamepadState.axis[GP_AXIS_LY];
    }
    if (abs((int)g_gamepadState.axis[GP_AXIS_RX] - (int)prevRX) > 10 ||
        abs((int)g_gamepadState.axis[GP_AXIS_RY] - (int)prevRY) > 10) {
        PRINTF("[Gamepad] Right stick: X=%d Y=%d\r\n",
               g_gamepadState.axis[GP_AXIS_RX], g_gamepadState.axis[GP_AXIS_RY]);
        prevRX = g_gamepadState.axis[GP_AXIS_RX];
        prevRY = g_gamepadState.axis[GP_AXIS_RY];
    }

    g_prevGamepadButtons = buttons;
}

/*******************************************************************************
 * USB Host HID Callbacks
 ******************************************************************************/

static void USB_HostHidControlCallback(void *param, uint8_t *data, uint32_t dataLength, usb_status_t status)
{
    hid_instance_t *hid = (hid_instance_t *)param;

    if (status != kStatus_USB_Success) {
        PRINTF("[USB] HID control transfer failed: %d\r\n", status);
    }

    if (hid->runWaitState == kHID_RunWaitSetInterface) {
        hid->runState = kHID_RunSetInterfaceDone;
    } else if (hid->runWaitState == kHID_RunWaitSetIdle) {
        hid->runState = kHID_RunSetIdleDone;
    } else if (hid->runWaitState == kHID_RunWaitGetReportDescriptor) {
        hid->runState = kHID_RunGetReportDescriptorDone;
    } else if (hid->runWaitState == kHID_RunWaitSetProtocol) {
        hid->runState = kHID_RunSetProtocolDone;
    } else if (hid->runWaitState == kHID_RunWaitPS3Enable) {
        hid->runState = kHID_RunPS3EnableDone;
    }
}

static void USB_HostHidInCallback(void *param, uint8_t *data, uint32_t dataLength, usb_status_t status)
{
    hid_instance_t *hid = (hid_instance_t *)param;

    if (hid->runWaitState == kHID_RunWaitDataReceived) {
        if (status == kStatus_USB_Success) {
            hid->runState = kHID_RunDataReceived;
        } else {
            if (hid->deviceState == kStatus_DEV_Attached) {
                hid->runState = kHID_RunPrimeDataReceive;
            }
        }
    }
}

/*******************************************************************************
 * USB Host Event Handler
 ******************************************************************************/

static usb_status_t USB_HostHidEvent(usb_device_handle deviceHandle,
                                     usb_host_configuration_handle configurationHandle,
                                     uint32_t eventCode)
{
    usb_status_t status = kStatus_USB_Success;
    uint32_t pid, vid;
    usb_host_configuration_t *configuration;
    usb_host_interface_t *interface;
    hid_instance_t *hid;

    switch (eventCode) {
        case kUSB_HostEventAttach:
            configuration = (usb_host_configuration_t *)configurationHandle;
            PRINTF("[USB] HidEvent: Attach, %d interfaces\r\n", configuration->interfaceCount);

            for (uint8_t i = 0; i < configuration->interfaceCount; i++) {
                interface = &configuration->interfaceList[i];
                uint8_t ifClass = interface->interfaceDesc->bInterfaceClass;
                uint8_t ifSubClass = interface->interfaceDesc->bInterfaceSubClass;
                uint8_t ifProto = interface->interfaceDesc->bInterfaceProtocol;

                PRINTF("[USB]   IF%d: class=0x%02X subclass=0x%02X proto=0x%02X\r\n",
                       i, ifClass, ifSubClass, ifProto);

                /* Check for standard HID class (0x03) or Xbox 360 controller (0xFF/0x5D) */
                uint8_t isHid = (ifClass == USB_HOST_HID_CLASS_CODE);
                uint8_t isXbox360 = (ifClass == 0xFF && ifSubClass == 0x5D && ifProto == 0x01);

                if (!isHid && !isXbox360) {
                    continue;
                }

                USB_HostHelperGetPeripheralInformation(deviceHandle, kUSB_HostGetDevicePID, &pid);
                USB_HostHelperGetPeripheralInformation(deviceHandle, kUSB_HostGetDeviceVID, &vid);

                const char *typeName;
                hid_device_type_t devType;

                if (isXbox360) {
                    devType = HID_TYPE_GAMEPAD;
                    typeName = "Xbox 360 Controller";
                } else if (ifProto == HID_PROTOCOL_KEYBOARD) {
                    devType = HID_TYPE_KEYBOARD;
                    typeName = "Keyboard";
                } else if (ifProto == HID_PROTOCOL_MOUSE) {
                    devType = HID_TYPE_MOUSE;
                    typeName = "Mouse";
                } else {
                    devType = HID_TYPE_GAMEPAD;
                    typeName = "Gamepad/HID";
                }

                PRINTF("[USB] %s attached: VID=0x%04X PID=0x%04X\r\n", typeName, vid, pid);

                hid = FindFreeHidInstance();
                if (hid != NULL) {
                    hid->deviceHandle = deviceHandle;
                    hid->interfaceHandle = interface;
                    hid->configHandle = configurationHandle;
                    hid->deviceType = devType;
                    hid->protocol = ifProto;
                    hid->vid = (uint16_t)vid;
                    hid->pid = (uint16_t)pid;
                    return kStatus_USB_Success;
                } else {
                    PRINTF("[USB] No free HID slots!\r\n");
                }
            }
            status = kStatus_USB_NotSupported;
            break;

        case kUSB_HostEventEnumerationDone:
            hid = FindHidInstanceByConfig(configurationHandle);
            if (hid != NULL && hid->deviceHandle != NULL && hid->interfaceHandle != NULL) {
                if (hid->deviceState == kStatus_DEV_Idle) {
                    hid->deviceState = kStatus_DEV_Attached;

                    uint32_t addr;
                    USB_HostHelperGetPeripheralInformation(deviceHandle, kUSB_HostGetDeviceAddress, &addr);

                    PRINTF("[USB] HID device enumerated, address=%d type=%d\r\n", addr, hid->deviceType);
                }
            }
            break;

        case kUSB_HostEventDetach:
            hid = FindHidInstanceByConfig(configurationHandle);
            if (hid != NULL) {
                hid->configHandle = NULL;
                if (hid->deviceState != kStatus_DEV_Idle) {
                    hid->deviceState = kStatus_DEV_Detached;
                }
            }
            break;
    }

    return status;
}

#if USB_HOST_CONFIG_HUB
static usb_status_t USB_HostHubEvent(usb_device_handle deviceHandle,
                                     usb_host_configuration_handle configurationHandle,
                                     uint32_t eventCode)
{
    usb_status_t status = kStatus_USB_Success;
    usb_host_configuration_t *configuration;
    usb_host_interface_t *interface;
    uint32_t pid, vid;

    switch (eventCode) {
        case kUSB_HostEventAttach:
            configuration = (usb_host_configuration_t *)configurationHandle;

            for (uint8_t i = 0; i < configuration->interfaceCount; i++) {
                interface = &configuration->interfaceList[i];

                if (interface->interfaceDesc->bInterfaceClass == USB_HOST_HUB_CLASS_CODE) {
                    USB_HostHelperGetPeripheralInformation(deviceHandle, kUSB_HostGetDevicePID, &pid);
                    USB_HostHelperGetPeripheralInformation(deviceHandle, kUSB_HostGetDeviceVID, &vid);
                    PRINTF("[USB] Hub attached: VID=0x%04X PID=0x%04X\r\n", vid, pid);

                    if (g_hubInstance.deviceState == kStatus_DEV_Idle) {
                        g_hubInstance.deviceHandle = deviceHandle;
                        g_hubInstance.interfaceHandle = interface;
                        g_hubInstance.configHandle = configurationHandle;
                        return kStatus_USB_Success;
                    }
                }
            }
            status = kStatus_USB_NotSupported;
            break;

        case kUSB_HostEventEnumerationDone:
            if (g_hubInstance.configHandle == configurationHandle) {
                if (g_hubInstance.deviceState == kStatus_DEV_Idle) {
                    g_hubInstance.deviceState = kStatus_DEV_Attached;
                    PRINTF("[USB] Hub enumerated\r\n");

                    /* Initialize hub class */
                    if (USB_HostHubInit(g_hubInstance.deviceHandle, &g_hubInstance.classHandle) != kStatus_USB_Success) {
                        PRINTF("[USB] Hub init failed\r\n");
                    }
                }
            }
            break;

        case kUSB_HostEventDetach:
            if (g_hubInstance.configHandle == configurationHandle) {
                PRINTF("[USB] Hub detached\r\n");
                if (g_hubInstance.deviceState != kStatus_DEV_Idle) {
                    USB_HostHubDeinit(g_hubInstance.deviceHandle, g_hubInstance.classHandle);
                    memset(&g_hubInstance, 0, sizeof(g_hubInstance));
                }
            }
            break;
    }

    return status;
}
#endif /* USB_HOST_CONFIG_HUB */

static usb_status_t USB_HostEvent(usb_device_handle deviceHandle,
                                  usb_host_configuration_handle configurationHandle,
                                  uint32_t eventCode)
{
    usb_status_t status;

    PRINTF("[USB] HostEvent: code=0x%08X\r\n", eventCode);

    switch (eventCode & 0x0000FFFFU) {
        case kUSB_HostEventAttach:
            /* Try HID first, then Hub */
            status = USB_HostHidEvent(deviceHandle, configurationHandle, eventCode);
#if USB_HOST_CONFIG_HUB
            if (status == kStatus_USB_NotSupported) {
                status = USB_HostHubEvent(deviceHandle, configurationHandle, eventCode);
            }
#endif
            break;

        case kUSB_HostEventNotSupported:
            PRINTF("[USB] Device not supported\r\n");
            status = kStatus_USB_NotSupported;
            break;

        case kUSB_HostEventEnumerationDone:
            status = USB_HostHidEvent(deviceHandle, configurationHandle, eventCode);
#if USB_HOST_CONFIG_HUB
            if (status != kStatus_USB_Success) {
                status = USB_HostHubEvent(deviceHandle, configurationHandle, eventCode);
            }
#endif
            break;

        case kUSB_HostEventDetach:
            USB_HostHidEvent(deviceHandle, configurationHandle, eventCode);
#if USB_HOST_CONFIG_HUB
            USB_HostHubEvent(deviceHandle, configurationHandle, eventCode);
#endif
            status = kStatus_USB_Success;
            break;

        case kUSB_HostEventEnumerationFail:
            PRINTF("[USB] Enumeration failed\r\n");
            status = kStatus_USB_Error;
            break;

        default:
            status = kStatus_USB_Success;
            break;
    }

    return status;
}

/*******************************************************************************
 * HID Task State Machine
 ******************************************************************************/

static void USB_HostHidTask(hid_instance_t *hid)
{
    usb_host_hid_descriptor_t *hidDescriptor;
    uint32_t hidReportLength = 0;
    uint8_t *descriptor;
    uint32_t endPosition;

    /* Handle device state changes */
    if (hid->deviceState != hid->prevState) {
        hid->prevState = hid->deviceState;

        switch (hid->deviceState) {
            case kStatus_DEV_Idle:
                break;

            case kStatus_DEV_Attached:
                hid->runState = kHID_RunSetInterface;
                if (USB_HostHidInit(hid->deviceHandle, &hid->classHandle) != kStatus_USB_Success) {
                    PRINTF("[USB] HID class init failed\r\n");
                } else {
                    const char *typeName = "Device";
                    switch (hid->deviceType) {
                        case HID_TYPE_KEYBOARD:
                            typeName = "Keyboard";
                            g_keyboardState.connected = true;
                            g_keyboardState.vid = hid->vid;
                            g_keyboardState.pid = hid->pid;
                            break;
                        case HID_TYPE_MOUSE:
                            typeName = "Mouse";
                            g_mouseState.connected = true;
                            g_mouseState.vid = hid->vid;
                            g_mouseState.pid = hid->pid;
                            break;
                        case HID_TYPE_GAMEPAD:
                            typeName = "Gamepad";
                            g_gamepadState.connected = true;
                            g_gamepadState.vid = hid->vid;
                            g_gamepadState.pid = hid->pid;
                            break;
                        default:
                            break;
                    }
                    PRINTF("[USB] %s ready\r\n", typeName);
                }
                break;

            case kStatus_DEV_Detached:
                hid->deviceState = kStatus_DEV_Idle;
                hid->runState = kHID_RunIdle;
                USB_HostHidDeinit(hid->deviceHandle, hid->classHandle);

                switch (hid->deviceType) {
                    case HID_TYPE_KEYBOARD:
                        PRINTF("[USB] Keyboard detached\r\n");
                        memset(&g_keyboardState, 0, sizeof(g_keyboardState));
                        break;
                    case HID_TYPE_MOUSE:
                        PRINTF("[USB] Mouse detached\r\n");
                        memset(&g_mouseState, 0, sizeof(g_mouseState));
                        break;
                    case HID_TYPE_GAMEPAD:
                        PRINTF("[USB] Gamepad detached\r\n");
                        memset(&g_gamepadState, 0, sizeof(g_gamepadState));
                        break;
                    default:
                        break;
                }

                /* Clear instance */
                hid->classHandle = NULL;
                hid->deviceHandle = NULL;
                hid->interfaceHandle = NULL;
                hid->configHandle = NULL;
                break;
        }
    }

    /* Run state machine */
    switch (hid->runState) {
        case kHID_RunIdle:
            break;

        case kHID_RunSetInterface:
            hid->runWaitState = kHID_RunWaitSetInterface;
            hid->runState = kHID_RunIdle;
            USB_HostHidSetInterface(hid->classHandle, hid->interfaceHandle, 0,
                                    USB_HostHidControlCallback, hid);
            break;

        case kHID_RunSetInterfaceDone:
            hid->inMaxPacketSize = USB_HostHidGetPacketsize(hid->classHandle,
                                                            USB_ENDPOINT_INTERRUPT, USB_IN);
            hid->runWaitState = kHID_RunWaitSetIdle;
            hid->runState = kHID_RunIdle;
            USB_HostHidSetIdle(hid->classHandle, 0, 0, USB_HostHidControlCallback, hid);
            break;

        case kHID_RunSetIdleDone:
            /* Get report descriptor length */
            hidDescriptor = NULL;
            descriptor = (uint8_t *)((usb_host_interface_t *)hid->interfaceHandle)->interfaceExtension;
            endPosition = (uint32_t)descriptor +
                          ((usb_host_interface_t *)hid->interfaceHandle)->interfaceExtensionLength;

            while ((uint32_t)descriptor < endPosition) {
                if (*(descriptor + 1) == USB_DESCRIPTOR_TYPE_HID) {
                    hidDescriptor = (usb_host_hid_descriptor_t *)descriptor;
                    break;
                }
                descriptor = (uint8_t *)((uint32_t)descriptor + (*descriptor));
            }

            if (hidDescriptor != NULL) {
                usb_host_hid_class_descriptor_t *hidClassDescriptor;
                hidClassDescriptor = (usb_host_hid_class_descriptor_t *)&(hidDescriptor->bHidDescriptorType);
                for (uint8_t i = 0; i < hidDescriptor->bNumDescriptors; i++) {
                    hidClassDescriptor += i;
                    if (hidClassDescriptor->bHidDescriptorType == USB_DESCRIPTOR_TYPE_HID_REPORT) {
                        hidReportLength = USB_SHORT_FROM_LITTLE_ENDIAN_ADDRESS(hidClassDescriptor->wDescriptorLength);
                        break;
                    }
                }
            }

            if (hidReportLength > HID_BUFFER_SIZE) {
                PRINTF("[USB] Report descriptor too large\r\n");
                hid->runState = kHID_RunIdle;
                return;
            }

            hid->runWaitState = kHID_RunWaitGetReportDescriptor;
            hid->runState = kHID_RunIdle;
            USB_HostHidGetReportDescriptor(hid->classHandle, hid->inBuffer,
                                           hidReportLength, USB_HostHidControlCallback, hid);
            break;

        case kHID_RunGetReportDescriptorDone:
            hid->runWaitState = kHID_RunWaitSetProtocol;
            hid->runState = kHID_RunIdle;
            /* Use boot protocol for keyboard/mouse, report protocol for gamepad */
            if (hid->protocol == HID_PROTOCOL_KEYBOARD || hid->protocol == HID_PROTOCOL_MOUSE) {
                USB_HostHidSetProtocol(hid->classHandle, USB_HOST_HID_REQUEST_PROTOCOL_BOOT,
                                       USB_HostHidControlCallback, hid);
            } else {
                USB_HostHidSetProtocol(hid->classHandle, USB_HOST_HID_REQUEST_PROTOCOL_REPORT,
                                       USB_HostHidControlCallback, hid);
            }
            break;

        case kHID_RunSetProtocolDone:
            /* Check if this is a PS3 controller that needs special enable */
            if (hid->vid == PS3_VID && hid->pid == PS3_PID) {
                PRINTF("[USB] PS3 controller detected - sending enable command\r\n");
                hid->runState = kHID_RunPS3Enable;
            } else {
                PRINTF("[USB] HID device ready - waiting for input\r\n");
                hid->runState = kHID_RunPrimeDataReceive;
            }
            break;

        case kHID_RunPS3Enable:
            /* PS3 DualShock 3 requires SET_REPORT with magic bytes to enable input */
            hid->runWaitState = kHID_RunWaitPS3Enable;
            hid->runState = kHID_RunIdle;
            {
                /* Magic enable command: Report ID 0xF4, data {0x42, 0x0C, 0x00, 0x00} */
                static uint8_t ps3EnableCmd[4] = {0x42, 0x0C, 0x00, 0x00};
                usb_status_t status;
                status = USB_HostHidSetReport(hid->classHandle,
                                              0xF4,  /* Report ID */
                                              3,     /* Report type: Feature (3) */
                                              ps3EnableCmd,
                                              sizeof(ps3EnableCmd),
                                              USB_HostHidControlCallback, hid);
                if (status != kStatus_USB_Success) {
                    PRINTF("[USB] PS3 enable SET_REPORT failed: %d\r\n", status);
                    /* Try to continue anyway */
                    hid->runState = kHID_RunPrimeDataReceive;
                }
            }
            break;

        case kHID_RunPS3EnableDone:
            PRINTF("[USB] PS3 controller enabled - waiting for input\r\n");
            /* Fall through */

        case kHID_RunPrimeDataReceive:
            hid->runWaitState = kHID_RunWaitDataReceived;
            hid->runState = kHID_RunIdle;
            USB_HostHidRecv(hid->classHandle, hid->inBuffer,
                            hid->inMaxPacketSize, USB_HostHidInCallback, hid);
            break;

        case kHID_RunDataReceived:
            /* Process based on device type */
            switch (hid->deviceType) {
                case HID_TYPE_KEYBOARD:
                    ProcessKeyboardReport(hid, hid->inBuffer, hid->inMaxPacketSize);
                    break;
                case HID_TYPE_MOUSE:
                    ProcessMouseReport(hid, hid->inBuffer, hid->inMaxPacketSize);
                    break;
                case HID_TYPE_GAMEPAD:
                    ProcessGamepadReport(hid, hid->inBuffer, hid->inMaxPacketSize);
                    break;
                default:
                    break;
            }

            /* Prime next receive */
            hid->runWaitState = kHID_RunWaitDataReceived;
            hid->runState = kHID_RunIdle;
            USB_HostHidRecv(hid->classHandle, hid->inBuffer,
                            hid->inMaxPacketSize, USB_HostHidInCallback, hid);
            break;
    }
}

/*******************************************************************************
 * Public API
 ******************************************************************************/

void USB_Input_Init(void)
{
    usb_status_t status;

    PRINTF("[USB] Initializing USB Host Input System\r\n");
    PRINTF("[USB] Controller ID: %d (Ehci1=USB2=J10)\r\n", CONTROLLER_ID);

    /* Clear all state */
    memset(g_hidInstances, 0, sizeof(g_hidInstances));
#if USB_HOST_CONFIG_HUB
    memset(&g_hubInstance, 0, sizeof(g_hubInstance));
#endif
    memset(&g_keyboardState, 0, sizeof(g_keyboardState));
    memset(&g_mouseState, 0, sizeof(g_mouseState));
    memset(&g_gamepadState, 0, sizeof(g_gamepadState));

    /* Initialize analog axes to center */
    for (int i = 0; i < GP_AXIS_COUNT; i++) {
        g_gamepadState.axis[i] = GP_AXIS_CENTER;
    }

    /* Initialize USB PHY clock */
    PRINTF("[USB] Initializing USB2 PHY clock...\r\n");
    USB_HostClockInit();

    /* Enable VBUS power */
    PRINTF("[USB] Enabling VBUS power (GPIO1.1=LOW)...\r\n");
    USB_HostVbusInit();

    /* Initialize USB host stack */
    PRINTF("[USB] Initializing USB host stack...\r\n");
    status = USB_HostInit(CONTROLLER_ID, &g_hostHandle, USB_HostEvent);
    if (status != kStatus_USB_Success) {
        PRINTF("[USB] Host init failed: %d\r\n", status);
        return;
    }
    PRINTF("[USB] Host stack initialized, hostHandle=%p\r\n", g_hostHandle);

    /* Enable USB interrupt */
    PRINTF("[USB] Enabling USB2 interrupt (IRQ %d)...\r\n", USB_OTG2_IRQn);
    USB_HostIsrEnable();

    PRINTF("[USB] USB Host ready - connect keyboard/mouse/gamepad to J10\r\n");
}

/* Timer function from main.c */
extern uint32_t Timer_GetUs(void);

/* Cold-plug detection state machine
 *
 * The USB Host EHCI stack handles enumeration automatically once the port is enabled.
 * Cold-plug detection is ONLY needed when:
 *   - Device was plugged in before/during USB init
 *   - Port shows CCS=1 (connected) but PE=0 (not enabled) for too long
 *
 * CRITICAL: Do NOT force port resets when PE=1 - enumeration is in progress!
 */
static uint8_t g_coldPlugState = 0;  /* 0=initial_delay, 1=check, 2=wait_reset, 3=wait_enum, 4=done */
static uint32_t g_coldPlugStartTime = 0;
static uint32_t g_coldPlugPE0StartTime = 0;

/* Timing constants (in microseconds) */
#define COLDPLUG_INITIAL_DELAY_US    (2000000U)   /* 2 seconds initial delay */
#define COLDPLUG_PE0_TIMEOUT_US      (3000000U)   /* 3 seconds stuck timeout */
#define COLDPLUG_RESET_TIMEOUT_US    (100000U)    /* 100ms port reset timeout */
#define COLDPLUG_ENUM_TIMEOUT_US     (5000000U)   /* 5 seconds enumeration timeout */
#define COLDPLUG_PE_LOSS_TIMEOUT_US  (500000U)    /* 500ms PE loss timeout */

static void USB_CheckColdPlug(void)
{
    volatile uint32_t *portsc = (volatile uint32_t *)(0x402E0200 + 0x184);  /* USB2 PORTSC1 */
    uint32_t ps = *portsc;
    uint32_t now = Timer_GetUs();

    uint8_t ccs = (ps >> 0) & 1;   /* Current Connect Status */
    uint8_t pe  = (ps >> 2) & 1;   /* Port Enabled */

    switch (g_coldPlugState) {
        case 0:  /* Initial delay - let USB stack initialize first */
            if (g_coldPlugStartTime == 0) {
                g_coldPlugStartTime = now;
            }
            if ((now - g_coldPlugStartTime) >= COLDPLUG_INITIAL_DELAY_US) {
                g_coldPlugState = 1;
                g_coldPlugPE0StartTime = 0;
            }
            break;

        case 1:  /* Check for cold-plugged device */
            if (!ccs) {
                /* No device connected - reset PE0 timer, keep checking */
                g_coldPlugPE0StartTime = 0;
            } else if (pe) {
                /* Port is enabled - enumeration is in progress or device is working */
                /* Let the USB host stack handle it - DO NOT INTERFERE! */
                g_coldPlugPE0StartTime = 0;
                g_coldPlugState = 3;
                g_coldPlugStartTime = now;
                PRINTF("[USB] Cold-plug: Port enabled (PE=1), waiting for enumeration\r\n");
            } else {
                /* CCS=1 but PE=0 - device connected but port not enabled yet */
                if (g_coldPlugPE0StartTime == 0) {
                    g_coldPlugPE0StartTime = now;  /* Start timing PE=0 duration */
                }

                /* Only intervene if stuck for 3 seconds */
                if ((now - g_coldPlugPE0StartTime) >= COLDPLUG_PE0_TIMEOUT_US) {
                    PRINTF("[USB] Cold-plug: Device stuck (CCS=1 PE=0 for 3s), forcing port reset\r\n");

                    /* Clear CSC (write-1-to-clear) and set Port Reset */
                    uint32_t portScReg = *portsc;
                    portScReg &= ~(0x2AU);  /* Clear W1C bits (don't accidentally clear them) */
                    portScReg |= 0x02;      /* Write 1 to CSC to clear it */
                    *portsc = portScReg;

                    /* Small delay before setting reset */
                    for (volatile int i = 0; i < 10000; i++) {}

                    /* Set port reset */
                    portScReg = *portsc;
                    portScReg &= ~(0x2AU);  /* Clear W1C bits */
                    *portsc = portScReg | (1U << 8);  /* Set PR (Port Reset) */

                    g_coldPlugState = 2;
                    g_coldPlugStartTime = now;
                    g_coldPlugPE0StartTime = 0;
                }
            }
            break;

        case 2:  /* Wait for port reset to complete */
            if (!(ps & (1U << 8))) {  /* PR cleared = reset done */
                PRINTF("[USB] Cold-plug: Port reset complete, PORTSC1=0x%08X\r\n", ps);
                g_coldPlugState = 3;
                g_coldPlugStartTime = now;
            } else if ((now - g_coldPlugStartTime) >= COLDPLUG_RESET_TIMEOUT_US) {
                PRINTF("[USB] Cold-plug: Port reset timeout, going back to check\r\n");
                g_coldPlugState = 1;
                g_coldPlugPE0StartTime = 0;
            }
            break;

        case 3:  /* Wait for EHCI driver to enumerate the device */
            if (USB_Input_IsKeyboardConnected() || USB_Input_IsMouseConnected() ||
                USB_Input_IsGamepadConnected()) {
                PRINTF("[USB] Cold-plug: Device enumerated successfully!\r\n");
                g_coldPlugState = 4;  /* Done */
            } else if (!ccs) {
                /* Device disconnected during enumeration */
                PRINTF("[USB] Cold-plug: Device disconnected during enumeration\r\n");
                g_coldPlugState = 1;
                g_coldPlugPE0StartTime = 0;
            } else if (!pe && (now - g_coldPlugStartTime) >= COLDPLUG_PE_LOSS_TIMEOUT_US) {
                /* Port lost enable status - something went wrong, go back to check */
                PRINTF("[USB] Cold-plug: Port lost PE during enumeration\r\n");
                g_coldPlugState = 1;
                g_coldPlugPE0StartTime = 0;
            } else if ((now - g_coldPlugStartTime) >= COLDPLUG_ENUM_TIMEOUT_US) {
                PRINTF("[USB] Cold-plug: Enumeration timeout\r\n");
                g_coldPlugState = 1;
                g_coldPlugPE0StartTime = 0;
            }
            break;

        case 4:  /* Done - monitor for disconnect/reconnect */
            if (!ccs) {  /* Device disconnected */
                PRINTF("[USB] Device disconnected\r\n");
                g_coldPlugState = 1;
                g_coldPlugPE0StartTime = 0;
            }
            break;
    }
}

void USB_Input_Task(void)
{
    /* Process USB host events */
    USB_HostEhciTaskFunction(g_hostHandle);

#if USB_HOST_CONFIG_HUB
    /* Process hub if attached */
    if (g_hubInstance.deviceState == kStatus_DEV_Attached && g_hubInstance.classHandle != NULL) {
        USB_HostHubTask(g_hubInstance.classHandle);
    }
#endif

    /* Process all HID devices */
    for (int i = 0; i < MAX_HID_DEVICES; i++) {
        if (g_hidInstances[i].deviceHandle != NULL) {
            USB_HostHidTask(&g_hidInstances[i]);
        }
    }
}

const keyboard_state_t* USB_Input_GetKeyboard(void)
{
    return g_keyboardState.connected ? &g_keyboardState : NULL;
}

const mouse_state_t* USB_Input_GetMouse(void)
{
    return g_mouseState.connected ? &g_mouseState : NULL;
}

const gamepad_state_t* USB_Input_GetGamepad(void)
{
    return g_gamepadState.connected ? &g_gamepadState : NULL;
}

bool USB_Input_IsKeyboardConnected(void)
{
    return g_keyboardState.connected;
}

bool USB_Input_IsMouseConnected(void)
{
    return g_mouseState.connected;
}

bool USB_Input_IsGamepadConnected(void)
{
    return g_gamepadState.connected;
}

void USB_Input_ClearMouseDelta(void)
{
    g_mouseState.delta_x = 0;
    g_mouseState.delta_y = 0;
    g_mouseState.wheel = 0;
}

char USB_Input_KeycodeToAscii(uint8_t keycode, uint8_t modifiers)
{
    if (keycode >= sizeof(s_keycodeToAscii)) {
        return 0;
    }

    bool shift = (modifiers & (KB_MOD_LSHIFT | KB_MOD_RSHIFT)) != 0;

    if (shift && keycode < sizeof(s_keycodeToAsciiShift)) {
        char ch = s_keycodeToAsciiShift[keycode];
        if (ch != 0) return ch;
    }

    return s_keycodeToAscii[keycode];
}

const char* USB_Input_GetModifierName(uint8_t modifier)
{
    switch (modifier) {
        case KB_MOD_LCTRL:  return "Left Ctrl";
        case KB_MOD_LSHIFT: return "Left Shift";
        case KB_MOD_LALT:   return "Left Alt";
        case KB_MOD_LGUI:   return "Left GUI";
        case KB_MOD_RCTRL:  return "Right Ctrl";
        case KB_MOD_RSHIFT: return "Right Shift";
        case KB_MOD_RALT:   return "Right Alt";
        case KB_MOD_RGUI:   return "Right GUI";
        default:            return "Unknown";
    }
}

/* Legacy API wrappers for gamepad.h compatibility */
void Gamepad_Init(void)
{
    USB_Input_Init();
}

void Gamepad_Task(void)
{
    USB_Input_Task();
}

const gamepad_state_t* Gamepad_GetState(void)
{
    return USB_Input_GetGamepad();
}

bool Gamepad_IsConnected(void)
{
    return USB_Input_IsGamepadConnected();
}

const char* Gamepad_GetButtonName(uint32_t button)
{
    for (int i = 0; s_gamepadButtonNames[i].name != NULL; i++) {
        if (s_gamepadButtonNames[i].mask == button) {
            return s_gamepadButtonNames[i].name;
        }
    }
    return "Unknown";
}
