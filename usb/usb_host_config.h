/*
 * USB Host Configuration for MIMXRT1060-EVK
 * Uses USB_OTG2 (J10) as dedicated USB Host port
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef _USB_HOST_CONFIG_H_
#define _USB_HOST_CONFIG_H_

/*******************************************************************************
 * Host Controller Configuration
 ******************************************************************************/

/* Use EHCI controller (USB OTG2 on RT1060)
 * NOTE: Set to 2 to support both USB1 (Ehci0) and USB2 (Ehci1).
 * Even though we only use USB2, the stack uses (controllerId - kUSB_ControllerEhci0)
 * as index, so using Ehci1 requires index 1 to be valid.
 */
#define USB_HOST_CONFIG_KHCI        (0U)
#define USB_HOST_CONFIG_EHCI        (2U)
#define USB_HOST_CONFIG_OHCI        (0U)
#define USB_HOST_CONFIG_IP3516HS    (0U)

/* Total host controllers */
#define USB_HOST_CONFIG_MAX_HOST \
    (USB_HOST_CONFIG_KHCI + USB_HOST_CONFIG_EHCI + USB_HOST_CONFIG_OHCI + USB_HOST_CONFIG_IP3516HS)

/*******************************************************************************
 * USB Stack Resource Configuration
 ******************************************************************************/

/* Maximum pipes (endpoints) */
#define USB_HOST_CONFIG_MAX_PIPES           (8U)

/* Maximum pending transfers */
#define USB_HOST_CONFIG_MAX_TRANSFERS       (8U)

/* Maximum endpoints per interface */
#define USB_HOST_CONFIG_INTERFACE_MAX_EP    (4U)

/* Maximum interfaces per configuration */
#define USB_HOST_CONFIG_CONFIGURATION_MAX_INTERFACE (5U)

/* Maximum power (mA) host can provide */
#define USB_HOST_CONFIG_MAX_POWER           (500U)

/* Enumeration retry count */
#define USB_HOST_CONFIG_ENUMERATION_MAX_RETRIES      (3U)
#define USB_HOST_CONFIG_ENUMERATION_MAX_STALL_RETRIES (1U)

/* NAK retry limit */
#define USB_HOST_CONFIG_MAX_NAK             (3000U)

/* Buffer caching */
#define USB_HOST_CONFIG_BUFFER_PROPERTY_CACHEABLE (0U)

/* Compliance testing */
#define USB_HOST_CONFIG_COMPLIANCE_TEST     (0U)

/* Auto-clear stall */
#define USB_HOST_CONFIG_CLASS_AUTO_CLEAR_STALL (0U)

/*******************************************************************************
 * EHCI Configuration
 ******************************************************************************/

#if ((defined USB_HOST_CONFIG_EHCI) && (USB_HOST_CONFIG_EHCI))

/* Periodic frame list size (must be power of 2: 8-1024) */
#define USB_HOST_CONFIG_EHCI_FRAME_LIST_SIZE (256U)

/* Queue Head (QH) count */
#define USB_HOST_CONFIG_EHCI_MAX_QH         (8U)

/* Queue Transfer Descriptor (QTD) count */
#define USB_HOST_CONFIG_EHCI_MAX_QTD        (8U)

/* Isochronous Transfer Descriptor (ITD) - not needed for HID */
#define USB_HOST_CONFIG_EHCI_MAX_ITD        (0U)

/* Split Isochronous Transfer Descriptor (SITD) */
#define USB_HOST_CONFIG_EHCI_MAX_SITD       (0U)

#endif /* USB_HOST_CONFIG_EHCI */

/*******************************************************************************
 * Class Driver Configuration
 ******************************************************************************/

/* HUB class - disabled for now (keyboard/mouse/gamepad directly) */
#define USB_HOST_CONFIG_HUB                 (0U)

/* HID class - required for gamepad */
#define USB_HOST_CONFIG_HID                 (1U)

/* MSD class - not needed */
#define USB_HOST_CONFIG_MSD                 (0U)

/* CDC class - not needed */
#define USB_HOST_CONFIG_CDC                 (0U)

/* AUDIO class - not needed */
#define USB_HOST_CONFIG_AUDIO               (0U)

/* PHDC class - not needed */
#define USB_HOST_CONFIG_PHDC                (0U)

/* Printer class - not needed */
#define USB_HOST_CONFIG_PRINTER             (0U)

/*******************************************************************************
 * OSA (Operating System Abstraction) Configuration
 ******************************************************************************/

/* Bare-metal (no RTOS) */
#define USB_HOST_CONFIG_OSA_BM              (1U)

#endif /* _USB_HOST_CONFIG_H_ */
