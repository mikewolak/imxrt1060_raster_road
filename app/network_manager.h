/*
 * Network Manager for MIMXRT1060-EVK
 * Handles Ethernet PHY initialization and LWIP stack
 */

#ifndef _NETWORK_MANAGER_H_
#define _NETWORK_MANAGER_H_

#include <stdbool.h>
#include <stdint.h>

/*******************************************************************************
 * Definitions
 ******************************************************************************/

/* Network configuration */
#define NETWORK_IP_ADDR0    10
#define NETWORK_IP_ADDR1    0
#define NETWORK_IP_ADDR2    1
#define NETWORK_IP_ADDR3    1

#define NETWORK_NETMASK0    255
#define NETWORK_NETMASK1    255
#define NETWORK_NETMASK2    255
#define NETWORK_NETMASK3    0

#define NETWORK_GW_ADDR0    10
#define NETWORK_GW_ADDR1    0
#define NETWORK_GW_ADDR2    1
#define NETWORK_GW_ADDR3    254

/* Network states */
typedef enum {
    kNetwork_StateUninitialized = 0,
    kNetwork_StateInitializing,
    kNetwork_StateWaitingLink,
    kNetwork_StateLinkUp,
    kNetwork_StateError
} network_state_t;

/* Network info structure */
typedef struct {
    network_state_t state;
    uint8_t ipAddr[4];
    uint8_t netmask[4];
    uint8_t gateway[4];
    uint8_t macAddr[6];
    bool linkUp;
    uint32_t speed;     /* 10 or 100 Mbps */
    bool fullDuplex;
} network_info_t;

/*******************************************************************************
 * API
 ******************************************************************************/

#if defined(__cplusplus)
extern "C" {
#endif

/*!
 * @brief Initialize the network stack
 * Configures ENET, PHY, and LWIP with static IP
 * @return true if initialization successful
 */
bool Network_Init(void);

/*!
 * @brief Process network events (call from main loop)
 * Handles incoming packets and LWIP timeouts
 */
void Network_Task(void);

/*!
 * @brief Get current network state
 * @return Current state of network manager
 */
network_state_t Network_GetState(void);

/*!
 * @brief Get network info
 * @param info Pointer to info structure to fill
 * @return true if info is valid
 */
bool Network_GetInfo(network_info_t *info);

/*!
 * @brief Check if network link is up
 * @return true if link is established
 */
bool Network_IsLinkUp(void);

/*!
 * @brief Print network status to debug console
 */
void Network_PrintStatus(void);

#if defined(__cplusplus)
}
#endif

#endif /* _NETWORK_MANAGER_H_ */
