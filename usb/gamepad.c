/*
 * USB Gamepad Implementation
 * Uses NXP USB Host HID driver with generic gamepad support
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "gamepad.h"
#include "usb_host_config.h"
#include "usb_host.h"
#include "usb_phy.h"
#include "host/usb_host_hid.h"
#include "fsl_device_registers.h"
#include "fsl_debug_console.h"
#include "fsl_gpio.h"
#include "board.h"

/*******************************************************************************
 * Definitions
 ******************************************************************************/

/* USB controller ID - use USB OTG2 for host (J10 on EVK) */
#define CONTROLLER_ID    kUSB_ControllerEhci1

/* USB interrupt priority */
#define USB_HOST_INTERRUPT_PRIORITY (6U)

/* HID report buffer size */
#define HID_BUFFER_SIZE  (64U)

/* USB Host VBUS power enable - GPIO_AD_B0_01 controls power switch on EVK */
#define USB_HOST_VBUS_GPIO     GPIO1
#define USB_HOST_VBUS_PIN      1U

/* Application states */
typedef enum {
    kStatus_DEV_Idle = 0,
    kStatus_DEV_Attached,
    kStatus_DEV_Detached,
} usb_host_app_state_t;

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
    kHID_RunWaitDataReceived,
    kHID_RunDataReceived,
    kHID_RunPrimeDataReceive,
} hid_run_state_t;

/* HID gamepad instance structure */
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
} gamepad_hid_instance_t;

/*******************************************************************************
 * Variables
 ******************************************************************************/

/* USB host handle */
static usb_host_handle g_hostHandle;

/* HID instance */
static gamepad_hid_instance_t g_hidInstance;

/* HID receive buffer - must be DMA aligned */
USB_DMA_NONINIT_DATA_ALIGN(USB_DATA_ALIGN_SIZE)
static uint8_t s_hidBuffer[HID_BUFFER_SIZE];

/* Current gamepad state */
static gamepad_state_t g_gamepadState;

/* Previous button state for edge detection */
static uint32_t g_prevButtons = 0;

/*******************************************************************************
 * Button name table for debug output
 ******************************************************************************/

static const struct {
    uint32_t mask;
    const char *name;
} s_buttonNames[] = {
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
static void ProcessHidReport(const uint8_t *report, uint16_t len);
static void PrintButtonChanges(uint32_t buttons);

/*******************************************************************************
 * USB IRQ Handlers
 ******************************************************************************/

void USB_OTG2_IRQHandler(void)
{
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

    /* Enable USB1 (OTG2) PHY PLL */
    CLOCK_EnableUsbhs1PhyPllClock(kCLOCK_Usbphy480M, 480000000U);
    CLOCK_EnableUsbhs1Clock(kCLOCK_Usb480M, 480000000U);

    /* Initialize USB PHY */
    USB_EhciPhyInit(CONTROLLER_ID, BOARD_XTAL0_CLK_HZ, &phyConfig);
}

static void USB_HostVbusInit(void)
{
    /* GPIO_AD_B0_01 controls USB_HOST_PWR on EVK via NX5P3090UK power switch.
     * Q15 (NMOS 2SK3018) inverts the GPIO: LOW = VBUS ON, HIGH = VBUS OFF */
    gpio_pin_config_t pinConfig = {
        .direction = kGPIO_DigitalOutput,
        .outputLogic = 0U,  /* LOW = VBUS ON (NMOS Q15 inverts signal) */
        .interruptMode = kGPIO_NoIntmode
    };

    GPIO_PinInit(USB_HOST_VBUS_GPIO, USB_HOST_VBUS_PIN, &pinConfig);
    PRINTF("[USB] VBUS power enabled (GPIO1.1=LOW)\r\n");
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
 * HID Report Processing
 ******************************************************************************/

/*
 * Process generic HID gamepad report.
 * Most USB gamepads follow a common report structure:
 *   Byte 0: Report ID (may be absent)
 *   Byte 1: X axis (left stick)
 *   Byte 2: Y axis (left stick)
 *   Byte 3: Z axis (right stick X) or RX
 *   Byte 4: Rz axis (right stick Y) or RY
 *   Byte 5-6: Buttons (varies by gamepad)
 *   Byte 7: D-pad (hat switch, 0-7 or 0xF for none)
 *
 * This is a generic parser - specific gamepads may need custom parsing.
 */
static void ProcessHidReport(const uint8_t *report, uint16_t len)
{
    if (len < 4) return;

    uint32_t buttons = 0;
    uint8_t offset = 0;

    /* Check if first byte looks like a report ID (usually 0x01-0x0F) */
    if (report[0] > 0 && report[0] < 0x10 && len > 4) {
        offset = 1;
    }

    /* Parse analog sticks (assume common gamepad layout) */
    if (len >= offset + 4) {
        g_gamepadState.axis[GP_AXIS_LX] = report[offset + 0];
        g_gamepadState.axis[GP_AXIS_LY] = report[offset + 1];
        g_gamepadState.axis[GP_AXIS_RX] = report[offset + 2];
        g_gamepadState.axis[GP_AXIS_RY] = report[offset + 3];
    }

    /* Parse buttons - try common layouts */
    if (len >= offset + 6) {
        uint16_t rawButtons = report[offset + 4] | (report[offset + 5] << 8);

        /* Generic mapping - many gamepads use bits 0-15 for buttons */
        /* This is approximate - specific gamepads need specific mappings */
        if (rawButtons & (1 << 0)) buttons |= GP_BUTTON_B1;  /* A */
        if (rawButtons & (1 << 1)) buttons |= GP_BUTTON_B2;  /* B */
        if (rawButtons & (1 << 2)) buttons |= GP_BUTTON_B3;  /* X */
        if (rawButtons & (1 << 3)) buttons |= GP_BUTTON_B4;  /* Y */
        if (rawButtons & (1 << 4)) buttons |= GP_BUTTON_L1;  /* LB */
        if (rawButtons & (1 << 5)) buttons |= GP_BUTTON_R1;  /* RB */
        if (rawButtons & (1 << 6)) buttons |= GP_BUTTON_S1;  /* Select */
        if (rawButtons & (1 << 7)) buttons |= GP_BUTTON_S2;  /* Start */
        if (rawButtons & (1 << 8)) buttons |= GP_BUTTON_L3;  /* LS */
        if (rawButtons & (1 << 9)) buttons |= GP_BUTTON_R3;  /* RS */
        if (rawButtons & (1 << 10)) buttons |= GP_BUTTON_A1; /* Home */
    }

    /* Parse D-pad (hat switch) - typically byte 6 or 7 */
    if (len >= offset + 7) {
        uint8_t hat = report[offset + 6] & 0x0F;

        /* Hat switch: 0=Up, 1=UpRight, 2=Right, ..., 7=UpLeft, 8-15=Center */
        switch (hat) {
            case 0: buttons |= GP_BUTTON_DU; break;
            case 1: buttons |= GP_BUTTON_DU | GP_BUTTON_DR; break;
            case 2: buttons |= GP_BUTTON_DR; break;
            case 3: buttons |= GP_BUTTON_DD | GP_BUTTON_DR; break;
            case 4: buttons |= GP_BUTTON_DD; break;
            case 5: buttons |= GP_BUTTON_DD | GP_BUTTON_DL; break;
            case 6: buttons |= GP_BUTTON_DL; break;
            case 7: buttons |= GP_BUTTON_DU | GP_BUTTON_DL; break;
            default: break; /* Center/released */
        }
    }

    /* Parse triggers if available */
    if (len >= offset + 9) {
        g_gamepadState.axis[GP_AXIS_L2] = report[offset + 7];
        g_gamepadState.axis[GP_AXIS_R2] = report[offset + 8];

        /* Set digital trigger buttons based on threshold */
        if (g_gamepadState.axis[GP_AXIS_L2] > 128) buttons |= GP_BUTTON_L2;
        if (g_gamepadState.axis[GP_AXIS_R2] > 128) buttons |= GP_BUTTON_R2;
    }

    g_gamepadState.buttons = buttons;

    /* Print button changes for debug */
    PrintButtonChanges(buttons);
}

static void PrintButtonChanges(uint32_t buttons)
{
    uint32_t pressed = buttons & ~g_prevButtons;
    uint32_t released = g_prevButtons & ~buttons;

    for (int i = 0; s_buttonNames[i].name != NULL; i++) {
        if (pressed & s_buttonNames[i].mask) {
            PRINTF("[Gamepad] %s pressed\r\n", s_buttonNames[i].name);
        }
        if (released & s_buttonNames[i].mask) {
            PRINTF("[Gamepad] %s released\r\n", s_buttonNames[i].name);
        }
    }

    /* Print analog values if they changed significantly */
    static uint8_t prevLX = 128, prevLY = 128;
    if (abs((int)g_gamepadState.axis[GP_AXIS_LX] - (int)prevLX) > 10 ||
        abs((int)g_gamepadState.axis[GP_AXIS_LY] - (int)prevLY) > 10) {
        PRINTF("[Gamepad] Left stick: X=%d Y=%d\r\n",
               g_gamepadState.axis[GP_AXIS_LX], g_gamepadState.axis[GP_AXIS_LY]);
        prevLX = g_gamepadState.axis[GP_AXIS_LX];
        prevLY = g_gamepadState.axis[GP_AXIS_LY];
    }

    g_prevButtons = buttons;
}

/*******************************************************************************
 * USB Host HID Callbacks
 ******************************************************************************/

static void USB_HostHidControlCallback(void *param, uint8_t *data, uint32_t dataLength, usb_status_t status)
{
    gamepad_hid_instance_t *hidInstance = (gamepad_hid_instance_t *)param;

    if (status != kStatus_USB_Success) {
        PRINTF("[USB] HID control transfer failed: %d\r\n", status);
    }

    /* Advance state machine based on what we were waiting for */
    if (hidInstance->runWaitState == kHID_RunWaitSetInterface) {
        hidInstance->runState = kHID_RunSetInterfaceDone;
    } else if (hidInstance->runWaitState == kHID_RunWaitSetIdle) {
        hidInstance->runState = kHID_RunSetIdleDone;
    } else if (hidInstance->runWaitState == kHID_RunWaitGetReportDescriptor) {
        hidInstance->runState = kHID_RunGetReportDescriptorDone;
    } else if (hidInstance->runWaitState == kHID_RunWaitSetProtocol) {
        hidInstance->runState = kHID_RunSetProtocolDone;
    }
}

static void USB_HostHidInCallback(void *param, uint8_t *data, uint32_t dataLength, usb_status_t status)
{
    gamepad_hid_instance_t *hidInstance = (gamepad_hid_instance_t *)param;

    if (hidInstance->runWaitState == kHID_RunWaitDataReceived) {
        if (status == kStatus_USB_Success) {
            hidInstance->runState = kHID_RunDataReceived;
        } else {
            if (hidInstance->deviceState == kStatus_DEV_Attached) {
                hidInstance->runState = kHID_RunPrimeDataReceive;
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
    uint8_t id;

    switch (eventCode) {
        case kUSB_HostEventAttach:
            configuration = (usb_host_configuration_t *)configurationHandle;
            PRINTF("[USB] HidEvent: Attach, %d interfaces\r\n", configuration->interfaceCount);

            for (uint8_t i = 0; i < configuration->interfaceCount; i++) {
                interface = &configuration->interfaceList[i];
                id = interface->interfaceDesc->bInterfaceClass;
                PRINTF("[USB]   IF%d: class=0x%02X subclass=0x%02X proto=0x%02X\r\n",
                       i, id,
                       interface->interfaceDesc->bInterfaceSubClass,
                       interface->interfaceDesc->bInterfaceProtocol);

                /* Check if it's a HID device */
                if (id != USB_HOST_HID_CLASS_CODE) {
                    continue;
                }

                /* Get VID/PID */
                USB_HostHelperGetPeripheralInformation(deviceHandle, kUSB_HostGetDevicePID, &pid);
                USB_HostHelperGetPeripheralInformation(deviceHandle, kUSB_HostGetDeviceVID, &vid);

                PRINTF("[USB] HID device attached: VID=0x%04X PID=0x%04X\r\n", vid, pid);

                if (g_hidInstance.deviceState == kStatus_DEV_Idle) {
                    g_hidInstance.inBuffer = s_hidBuffer;
                    g_hidInstance.deviceHandle = deviceHandle;
                    g_hidInstance.interfaceHandle = interface;
                    g_hidInstance.configHandle = configurationHandle;
                    g_gamepadState.vid = (uint16_t)vid;
                    g_gamepadState.pid = (uint16_t)pid;
                    return kStatus_USB_Success;
                }
            }
            status = kStatus_USB_NotSupported;
            break;

        case kUSB_HostEventEnumerationDone:
            if (g_hidInstance.configHandle == configurationHandle) {
                if (g_hidInstance.deviceHandle != NULL && g_hidInstance.interfaceHandle != NULL) {
                    if (g_hidInstance.deviceState == kStatus_DEV_Idle) {
                        g_hidInstance.deviceState = kStatus_DEV_Attached;

                        USB_HostHelperGetPeripheralInformation(deviceHandle, kUSB_HostGetDeviceAddress, &vid);
                        g_gamepadState.dev_addr = (uint8_t)vid;

                        PRINTF("[USB] HID device enumerated, address=%d\r\n", g_gamepadState.dev_addr);
                    }
                }
            }
            break;

        case kUSB_HostEventDetach:
            if (g_hidInstance.configHandle == configurationHandle) {
                g_hidInstance.configHandle = NULL;
                if (g_hidInstance.deviceState != kStatus_DEV_Idle) {
                    g_hidInstance.deviceState = kStatus_DEV_Detached;
                }
            }
            break;

        default:
            break;
    }

    return status;
}

static usb_status_t USB_HostEvent(usb_device_handle deviceHandle,
                                  usb_host_configuration_handle configurationHandle,
                                  uint32_t eventCode)
{
    usb_status_t status = kStatus_USB_Success;
    PRINTF("[USB] HostEvent: code=0x%08X\r\n", eventCode);

    switch (eventCode & 0x0000FFFFU) {
        case kUSB_HostEventAttach:
            status = USB_HostHidEvent(deviceHandle, configurationHandle, eventCode);
            break;

        case kUSB_HostEventNotSupported:
            PRINTF("[USB] Device not supported\r\n");
            break;

        case kUSB_HostEventEnumerationDone:
            status = USB_HostHidEvent(deviceHandle, configurationHandle, eventCode);
            break;

        case kUSB_HostEventDetach:
            status = USB_HostHidEvent(deviceHandle, configurationHandle, eventCode);
            break;

        case kUSB_HostEventEnumerationFail:
            PRINTF("[USB] Enumeration failed\r\n");
            break;

        default:
            break;
    }

    return status;
}

/*******************************************************************************
 * HID Task State Machine
 ******************************************************************************/

static void USB_HostHidTask(void)
{
    usb_host_hid_descriptor_t *hidDescriptor;
    uint32_t hidReportLength = 0;
    uint8_t *descriptor;
    uint32_t endPosition;

    /* Handle device state changes */
    if (g_hidInstance.deviceState != g_hidInstance.prevState) {
        g_hidInstance.prevState = g_hidInstance.deviceState;

        switch (g_hidInstance.deviceState) {
            case kStatus_DEV_Idle:
                break;

            case kStatus_DEV_Attached:
                g_hidInstance.runState = kHID_RunSetInterface;
                if (USB_HostHidInit(g_hidInstance.deviceHandle, &g_hidInstance.classHandle) != kStatus_USB_Success) {
                    PRINTF("[USB] HID class init failed\r\n");
                } else {
                    PRINTF("[USB] Gamepad attached\r\n");
                    g_gamepadState.connected = true;
                }
                break;

            case kStatus_DEV_Detached:
                g_hidInstance.deviceState = kStatus_DEV_Idle;
                g_hidInstance.runState = kHID_RunIdle;
                USB_HostHidDeinit(g_hidInstance.deviceHandle, g_hidInstance.classHandle);
                g_hidInstance.classHandle = NULL;
                PRINTF("[USB] Gamepad detached\r\n");
                g_gamepadState.connected = false;
                memset(&g_gamepadState, 0, sizeof(g_gamepadState));
                break;

            default:
                break;
        }
    }

    /* Run state machine */
    switch (g_hidInstance.runState) {
        case kHID_RunIdle:
            break;

        case kHID_RunSetInterface:
            g_hidInstance.runWaitState = kHID_RunWaitSetInterface;
            g_hidInstance.runState = kHID_RunIdle;
            if (USB_HostHidSetInterface(g_hidInstance.classHandle, g_hidInstance.interfaceHandle, 0,
                                        USB_HostHidControlCallback, &g_hidInstance) != kStatus_USB_Success) {
                PRINTF("[USB] Set interface failed\r\n");
            }
            break;

        case kHID_RunSetInterfaceDone:
            g_hidInstance.inMaxPacketSize = USB_HostHidGetPacketsize(g_hidInstance.classHandle,
                                                                      USB_ENDPOINT_INTERRUPT, USB_IN);
            g_hidInstance.runWaitState = kHID_RunWaitSetIdle;
            g_hidInstance.runState = kHID_RunIdle;
            if (USB_HostHidSetIdle(g_hidInstance.classHandle, 0, 0,
                                   USB_HostHidControlCallback, &g_hidInstance) != kStatus_USB_Success) {
                PRINTF("[USB] Set idle failed\r\n");
            }
            break;

        case kHID_RunSetIdleDone:
            /* Get report descriptor length from HID descriptor */
            hidDescriptor = NULL;
            descriptor = (uint8_t *)((usb_host_interface_t *)g_hidInstance.interfaceHandle)->interfaceExtension;
            endPosition = (uint32_t)descriptor +
                          ((usb_host_interface_t *)g_hidInstance.interfaceHandle)->interfaceExtensionLength;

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
                g_hidInstance.runState = kHID_RunIdle;
                return;
            }

            g_hidInstance.runWaitState = kHID_RunWaitGetReportDescriptor;
            g_hidInstance.runState = kHID_RunIdle;
            USB_HostHidGetReportDescriptor(g_hidInstance.classHandle, g_hidInstance.inBuffer,
                                           hidReportLength, USB_HostHidControlCallback, &g_hidInstance);
            break;

        case kHID_RunGetReportDescriptorDone:
            g_hidInstance.runWaitState = kHID_RunWaitSetProtocol;
            g_hidInstance.runState = kHID_RunIdle;
            if (USB_HostHidSetProtocol(g_hidInstance.classHandle, USB_HOST_HID_REQUEST_PROTOCOL_REPORT,
                                       USB_HostHidControlCallback, &g_hidInstance) != kStatus_USB_Success) {
                PRINTF("[USB] Set protocol failed\r\n");
            }
            break;

        case kHID_RunSetProtocolDone:
            PRINTF("[USB] Gamepad ready - waiting for input\r\n");
            /* Fall through to start receiving */

        case kHID_RunPrimeDataReceive:
            g_hidInstance.runWaitState = kHID_RunWaitDataReceived;
            g_hidInstance.runState = kHID_RunIdle;
            if (USB_HostHidRecv(g_hidInstance.classHandle, g_hidInstance.inBuffer,
                                g_hidInstance.inMaxPacketSize, USB_HostHidInCallback,
                                &g_hidInstance) != kStatus_USB_Success) {
                PRINTF("[USB] Receive error\r\n");
            }
            break;

        case kHID_RunDataReceived:
            /* Process the received HID report */
            ProcessHidReport(g_hidInstance.inBuffer, g_hidInstance.inMaxPacketSize);

            /* Prime next receive */
            g_hidInstance.runWaitState = kHID_RunWaitDataReceived;
            g_hidInstance.runState = kHID_RunIdle;
            if (USB_HostHidRecv(g_hidInstance.classHandle, g_hidInstance.inBuffer,
                                g_hidInstance.inMaxPacketSize, USB_HostHidInCallback,
                                &g_hidInstance) != kStatus_USB_Success) {
                PRINTF("[USB] Receive error\r\n");
            }
            break;

        default:
            break;
    }
}

/*******************************************************************************
 * Public API
 ******************************************************************************/

void Gamepad_Init(void)
{
    usb_status_t status;

    PRINTF("[USB] Initializing USB Host for gamepad\r\n");

    /* Clear state */
    memset(&g_hidInstance, 0, sizeof(g_hidInstance));
    memset(&g_gamepadState, 0, sizeof(g_gamepadState));

    /* Initialize analog axes to center */
    for (int i = 0; i < GP_AXIS_COUNT; i++) {
        g_gamepadState.axis[i] = GP_AXIS_CENTER;
    }

    /* Initialize USB PHY clock */
    USB_HostClockInit();

    /* Enable VBUS power */
    USB_HostVbusInit();

    /* Initialize USB host stack */
    status = USB_HostInit(CONTROLLER_ID, &g_hostHandle, USB_HostEvent);
    if (status != kStatus_USB_Success) {
        PRINTF("[USB] Host init failed: %d\r\n", status);
        return;
    }

    /* Enable USB interrupt */
    USB_HostIsrEnable();

    PRINTF("[USB] USB Host initialized - connect a gamepad to J10\r\n");
}

void Gamepad_Task(void)
{
    /* Process USB host events */
    USB_HostEhciTaskFunction(g_hostHandle);

    /* Process HID state machine */
    USB_HostHidTask();
}

const gamepad_state_t* Gamepad_GetState(void)
{
    if (g_gamepadState.connected) {
        return &g_gamepadState;
    }
    return NULL;
}

bool Gamepad_IsConnected(void)
{
    return g_gamepadState.connected;
}

const char* Gamepad_GetButtonName(uint32_t button)
{
    for (int i = 0; s_buttonNames[i].name != NULL; i++) {
        if (s_buttonNames[i].mask == button) {
            return s_buttonNames[i].name;
        }
    }
    return "Unknown";
}
