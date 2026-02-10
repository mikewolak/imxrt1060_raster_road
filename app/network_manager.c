/*
 * Network Manager for MIMXRT1060-EVK
 * Handles Ethernet PHY initialization and LWIP stack
 */

#include "network_manager.h"
#include "fsl_enet.h"
#include "fsl_phy.h"
#include "fsl_phyksz8081.h"
#include "fsl_iomuxc.h"
#include "fsl_gpio.h"
#include "fsl_debug_console.h"
#include "fsl_silicon_id.h"
#include "clock_config.h"

#include "lwip/opt.h"
#include "lwip/init.h"
#include "lwip/timeouts.h"
#include "netif/ethernet.h"
#include "ethernetif.h"

#include <string.h>

/*******************************************************************************
 * Definitions
 ******************************************************************************/

/* ENET peripheral instance */
#define NETWORK_ENET         ENET
#define NETWORK_PHY_ADDRESS  (0x02U)  /* KSZ8081 address on EVK */
#define NETWORK_CLOCK_FREQ   CLOCK_GetFreq(kCLOCK_IpgClk)

/* PHY reset/interrupt GPIO */
#define PHY_RESET_GPIO       GPIO1
#define PHY_RESET_PIN        9U
#define PHY_INT_GPIO         GPIO1
#define PHY_INT_PIN          10U

/*******************************************************************************
 * Variables
 ******************************************************************************/

/* PHY resource for MDIO access */
static phy_ksz8081_resource_t s_phyResource;

/* PHY handle */
static phy_handle_t s_phyHandle;

/* LWIP network interface */
static struct netif s_netif;

/* Network info */
static network_info_t s_info;

/* ENET clock table - defined in fsl_enet.c, declared extern in fsl_enet.h */

/*******************************************************************************
 * Prototypes
 ******************************************************************************/

static void Network_InitModuleClock(void);
static void Network_InitPins(void);
static void MDIO_Init(void);
static status_t MDIO_Write(uint8_t phyAddr, uint8_t regAddr, uint16_t data);
static status_t MDIO_Read(uint8_t phyAddr, uint8_t regAddr, uint16_t *pData);

/*******************************************************************************
 * Code
 ******************************************************************************/

static void Network_InitModuleClock(void)
{
    /* Configure ENET PLL for 50MHz output to PHY */
    const clock_enet_pll_config_t config = {
        .enableClkOutput = true,
        .enableClkOutput25M = false,
        .loopDivider = 1
    };
    CLOCK_InitEnetPll(&config);
}

static void Network_InitPins(void)
{
    /* ENET MDIO/MDC pins - GPIO_EMC_40/41 */
    IOMUXC_SetPinMux(IOMUXC_GPIO_EMC_40_ENET_MDC, 0U);
    IOMUXC_SetPinMux(IOMUXC_GPIO_EMC_41_ENET_MDIO, 0U);

    /* ENET RMII pins - GPIO_B1_xx */
    IOMUXC_SetPinMux(IOMUXC_GPIO_B1_04_ENET_RX_DATA00, 0U);
    IOMUXC_SetPinMux(IOMUXC_GPIO_B1_05_ENET_RX_DATA01, 0U);
    IOMUXC_SetPinMux(IOMUXC_GPIO_B1_06_ENET_RX_EN, 0U);
    IOMUXC_SetPinMux(IOMUXC_GPIO_B1_07_ENET_TX_DATA00, 0U);
    IOMUXC_SetPinMux(IOMUXC_GPIO_B1_08_ENET_TX_DATA01, 0U);
    IOMUXC_SetPinMux(IOMUXC_GPIO_B1_09_ENET_TX_EN, 0U);
    IOMUXC_SetPinMux(IOMUXC_GPIO_B1_10_ENET_REF_CLK, 1U);  /* Software input on */
    IOMUXC_SetPinMux(IOMUXC_GPIO_B1_11_ENET_RX_ER, 0U);

    /* PHY Reset and Interrupt GPIO pins */
    IOMUXC_SetPinMux(IOMUXC_GPIO_AD_B0_09_GPIO1_IO09, 0U);  /* PHY Reset */
    IOMUXC_SetPinMux(IOMUXC_GPIO_AD_B0_10_GPIO1_IO10, 0U);  /* PHY INT */

    /* Configure pin drive strength and speed */
    /* MDC: 200MHz speed, R0/5 drive strength */
    IOMUXC_SetPinConfig(IOMUXC_GPIO_EMC_40_ENET_MDC, 0xB0E9U);
    /* MDIO: 50MHz speed, R0/5 drive strength, open drain, pull-up */
    IOMUXC_SetPinConfig(IOMUXC_GPIO_EMC_41_ENET_MDIO, 0xB829U);

    /* RMII data pins: 200MHz speed, R0/5 drive strength, fast slew */
    IOMUXC_SetPinConfig(IOMUXC_GPIO_B1_04_ENET_RX_DATA00, 0xB0E9U);
    IOMUXC_SetPinConfig(IOMUXC_GPIO_B1_05_ENET_RX_DATA01, 0xB0E9U);
    IOMUXC_SetPinConfig(IOMUXC_GPIO_B1_06_ENET_RX_EN, 0xB0E9U);
    IOMUXC_SetPinConfig(IOMUXC_GPIO_B1_07_ENET_TX_DATA00, 0xB0E9U);
    IOMUXC_SetPinConfig(IOMUXC_GPIO_B1_08_ENET_TX_DATA01, 0xB0E9U);
    IOMUXC_SetPinConfig(IOMUXC_GPIO_B1_09_ENET_TX_EN, 0xB0E9U);
    IOMUXC_SetPinConfig(IOMUXC_GPIO_B1_10_ENET_REF_CLK, 0x31U);  /* 50MHz, keeper disabled */
    IOMUXC_SetPinConfig(IOMUXC_GPIO_B1_11_ENET_RX_ER, 0xB0E9U);

    /* Enable ENET TX clock output to PHY */
    IOMUXC_EnableMode(IOMUXC_GPR, kIOMUXC_GPR_ENET1TxClkOutputDir, true);
}

static void MDIO_Init(void)
{
    (void)CLOCK_EnableClock(s_enetClock[ENET_GetInstance(NETWORK_ENET)]);
    ENET_SetSMI(NETWORK_ENET, NETWORK_CLOCK_FREQ, false);
}

static status_t MDIO_Write(uint8_t phyAddr, uint8_t regAddr, uint16_t data)
{
    return ENET_MDIOWrite(NETWORK_ENET, phyAddr, regAddr, data);
}

static status_t MDIO_Read(uint8_t phyAddr, uint8_t regAddr, uint16_t *pData)
{
    return ENET_MDIORead(NETWORK_ENET, phyAddr, regAddr, pData);
}

bool Network_Init(void)
{
    ip4_addr_t ipaddr, netmask, gateway;
    ethernetif_config_t enetConfig;
    gpio_pin_config_t gpioConfig = {kGPIO_DigitalOutput, 0, kGPIO_NoIntmode};

    memset(&s_info, 0, sizeof(s_info));
    s_info.state = kNetwork_StateInitializing;

    PRINTF("Network: Initializing...\r\n");

    /* Initialize ENET clock */
    Network_InitModuleClock();

    /* Initialize ENET pins (separate from main pin_mux to avoid conflicts) */
    Network_InitPins();

    /* Initialize PHY reset and interrupt GPIO */
    GPIO_PinInit(PHY_RESET_GPIO, PHY_RESET_PIN, &gpioConfig);
    GPIO_PinInit(PHY_INT_GPIO, PHY_INT_PIN, &gpioConfig);

    /* Pull up ENET_INT before reset */
    GPIO_WritePinOutput(PHY_INT_GPIO, PHY_INT_PIN, 1);

    /* Reset PHY */
    GPIO_WritePinOutput(PHY_RESET_GPIO, PHY_RESET_PIN, 0);
    SDK_DelayAtLeastUs(10000, CLOCK_GetFreq(kCLOCK_CpuClk));
    GPIO_WritePinOutput(PHY_RESET_GPIO, PHY_RESET_PIN, 1);
    SDK_DelayAtLeastUs(30000, CLOCK_GetFreq(kCLOCK_CpuClk));  /* PHY power-up time */

    /* Initialize MDIO interface */
    MDIO_Init();

    /* Setup PHY resource for MDIO access */
    s_phyResource.read = MDIO_Read;
    s_phyResource.write = MDIO_Write;

    /* Get unique MAC address from silicon ID */
    (void)SILICONID_ConvertToMacAddr(&enetConfig.macAddress);

    /* Store MAC address in info */
    memcpy(s_info.macAddr, enetConfig.macAddress, 6);

    /* Configure ethernetif */
    enetConfig.phyHandle = &s_phyHandle;
    enetConfig.phyAddr = NETWORK_PHY_ADDRESS;
    enetConfig.phyOps = &phyksz8081_ops;
    enetConfig.phyResource = &s_phyResource;
    enetConfig.srcClockHz = NETWORK_CLOCK_FREQ;

    /* Set static IP address */
    IP4_ADDR(&ipaddr, NETWORK_IP_ADDR0, NETWORK_IP_ADDR1, NETWORK_IP_ADDR2, NETWORK_IP_ADDR3);
    IP4_ADDR(&netmask, NETWORK_NETMASK0, NETWORK_NETMASK1, NETWORK_NETMASK2, NETWORK_NETMASK3);
    IP4_ADDR(&gateway, NETWORK_GW_ADDR0, NETWORK_GW_ADDR1, NETWORK_GW_ADDR2, NETWORK_GW_ADDR3);

    /* Store IP info */
    s_info.ipAddr[0] = NETWORK_IP_ADDR0;
    s_info.ipAddr[1] = NETWORK_IP_ADDR1;
    s_info.ipAddr[2] = NETWORK_IP_ADDR2;
    s_info.ipAddr[3] = NETWORK_IP_ADDR3;
    s_info.netmask[0] = NETWORK_NETMASK0;
    s_info.netmask[1] = NETWORK_NETMASK1;
    s_info.netmask[2] = NETWORK_NETMASK2;
    s_info.netmask[3] = NETWORK_NETMASK3;
    s_info.gateway[0] = NETWORK_GW_ADDR0;
    s_info.gateway[1] = NETWORK_GW_ADDR1;
    s_info.gateway[2] = NETWORK_GW_ADDR2;
    s_info.gateway[3] = NETWORK_GW_ADDR3;

    /* Initialize LWIP */
    lwip_init();

    /* Add network interface */
    netif_add(&s_netif, &ipaddr, &netmask, &gateway, &enetConfig,
              ethernetif0_init, ethernet_input);
    netif_set_default(&s_netif);
    netif_set_up(&s_netif);

    s_info.state = kNetwork_StateWaitingLink;

    PRINTF("Network: MAC: %02X:%02X:%02X:%02X:%02X:%02X\r\n",
           s_info.macAddr[0], s_info.macAddr[1], s_info.macAddr[2],
           s_info.macAddr[3], s_info.macAddr[4], s_info.macAddr[5]);
    PRINTF("Network: IP: %d.%d.%d.%d\r\n",
           s_info.ipAddr[0], s_info.ipAddr[1], s_info.ipAddr[2], s_info.ipAddr[3]);
    PRINTF("Network: Waiting for link...\r\n");

    return true;
}

void Network_Task(void)
{
    bool linkStatus = false;
    phy_speed_t speed;
    phy_duplex_t duplex;

    /* Poll for incoming packets */
    ethernetif_input(&s_netif);

    /* Process LWIP timeouts */
    sys_check_timeouts();

    /* Check link status periodically */
    if (PHY_GetLinkStatus(&s_phyHandle, &linkStatus) == kStatus_Success)
    {
        if (linkStatus && !s_info.linkUp)
        {
            /* Link just came up */
            s_info.linkUp = true;
            s_info.state = kNetwork_StateLinkUp;

            /* Get speed and duplex */
            if (PHY_GetLinkSpeedDuplex(&s_phyHandle, &speed, &duplex) == kStatus_Success)
            {
                s_info.speed = (speed == kPHY_Speed100M) ? 100 : 10;
                s_info.fullDuplex = (duplex == kPHY_FullDuplex);
            }

            PRINTF("Network: Link up - %d Mbps %s\r\n",
                   s_info.speed,
                   s_info.fullDuplex ? "Full Duplex" : "Half Duplex");

            /* Set LWIP link up flag - required for TCP output! */
            netif_set_link_up(&s_netif);
        }
        else if (!linkStatus && s_info.linkUp)
        {
            /* Link just went down */
            s_info.linkUp = false;
            s_info.state = kNetwork_StateWaitingLink;

            /* Clear LWIP link up flag */
            netif_set_link_down(&s_netif);

            PRINTF("Network: Link down\r\n");
        }
    }
}

network_state_t Network_GetState(void)
{
    return s_info.state;
}

bool Network_GetInfo(network_info_t *info)
{
    if (info == NULL)
    {
        return false;
    }

    memcpy(info, &s_info, sizeof(network_info_t));
    return true;
}

bool Network_IsLinkUp(void)
{
    return s_info.linkUp;
}

void Network_PrintStatus(void)
{
    PRINTF("Network Status:\r\n");

    switch (s_info.state)
    {
        case kNetwork_StateUninitialized:
            PRINTF("  State: Uninitialized\r\n");
            break;
        case kNetwork_StateInitializing:
            PRINTF("  State: Initializing\r\n");
            break;
        case kNetwork_StateWaitingLink:
            PRINTF("  State: Waiting for link\r\n");
            break;
        case kNetwork_StateLinkUp:
            PRINTF("  State: Link up\r\n");
            PRINTF("  Speed: %d Mbps %s\r\n", s_info.speed,
                   s_info.fullDuplex ? "Full Duplex" : "Half Duplex");
            break;
        case kNetwork_StateError:
            PRINTF("  State: Error\r\n");
            break;
    }

    PRINTF("  MAC: %02X:%02X:%02X:%02X:%02X:%02X\r\n",
           s_info.macAddr[0], s_info.macAddr[1], s_info.macAddr[2],
           s_info.macAddr[3], s_info.macAddr[4], s_info.macAddr[5]);
    PRINTF("  IP: %d.%d.%d.%d\r\n",
           s_info.ipAddr[0], s_info.ipAddr[1], s_info.ipAddr[2], s_info.ipAddr[3]);
    PRINTF("  Netmask: %d.%d.%d.%d\r\n",
           s_info.netmask[0], s_info.netmask[1], s_info.netmask[2], s_info.netmask[3]);
    PRINTF("  Gateway: %d.%d.%d.%d\r\n",
           s_info.gateway[0], s_info.gateway[1], s_info.gateway[2], s_info.gateway[3]);
}

/* Note: sys_check_core_locking() and lwip_rand() are provided by sys_arch.c */
