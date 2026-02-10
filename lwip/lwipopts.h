/*
 * LWIP Configuration for MIMXRT1060-EVK
 * Bare-metal (NO_SYS) configuration
 */

#ifndef __LWIPOPTS_H__
#define __LWIPOPTS_H__

#include "fsl_device_registers.h"

/* ---------- NO_SYS Configuration (Bare Metal) ---------- */
#define NO_SYS       1
#define LWIP_NETCONN 0
#define LWIP_SOCKET  0

/* ---------- Core locking ---------- */
void sys_check_core_locking(void);
#define LWIP_ASSERT_CORE_LOCKED() sys_check_core_locking()

/* ---------- Memory options ---------- */
#define MEM_ALIGNMENT 4
#define MEM_SIZE (16 * 1024)  /* 16KB heap */

/* MEMP options - balanced for TCP throughput */
#define MEMP_NUM_PBUF          12
#define MEMP_NUM_UDP_PCB       4
#define MEMP_NUM_TCP_PCB       4
#define MEMP_NUM_TCP_PCB_LISTEN 2
#define MEMP_NUM_TCP_SEG       32
#define MEMP_NUM_SYS_TIMEOUT   6
#define MEMP_NUM_REASSDATA     1

/* ---------- Pbuf options ---------- */
#define PBUF_POOL_SIZE 16

/* ---------- TCP options ---------- */
#define LWIP_TCP 1
#define TCP_TTL 255
#define TCP_QUEUE_OOSEQ 0
#define TCP_MSS (1500 - 40)
#define TCP_SND_BUF (4 * TCP_MSS)  /* 4 segments for sending */
#define TCP_SND_QUEUELEN ((4 * TCP_SND_BUF) / TCP_MSS)
#define TCP_SNDQUEUELOWAT ((TCP_SND_QUEUELEN) / 2)
#define TCP_WND (4 * TCP_MSS)  /* 4 segments receive window */
#define TCP_LISTEN_BACKLOG 1

/* ---------- ICMP options ---------- */
#define LWIP_ICMP 1

/* ---------- RAW options ---------- */
#define LWIP_RAW 1

/* ---------- DHCP options ---------- */
#define LWIP_DHCP 0  /* Static IP */

/* ---------- UDP options ---------- */
#define LWIP_UDP 1
#define UDP_TTL 255

/* ---------- Statistics options ---------- */
#define LWIP_STATS 1
#define TCP_STATS 1
#define LWIP_PROVIDE_ERRNO 1

/* ---------- Checksum options ---------- */
/* Software checksum - HW offload disabled for debugging */
#define CHECKSUM_GEN_IP 1
#define CHECKSUM_GEN_UDP 1
#define CHECKSUM_GEN_TCP 1
#define CHECKSUM_GEN_ICMP 1
#define CHECKSUM_GEN_ICMP6 1   /* SW - ENET HW doesn't support */
#define CHECKSUM_CHECK_IP 1
#define CHECKSUM_CHECK_UDP 1
#define CHECKSUM_CHECK_TCP 1
#define CHECKSUM_CHECK_ICMP 1
#define CHECKSUM_CHECK_ICMP6 1 /* SW - ENET HW doesn't support */

/* ---------- IPv4 options ---------- */
#define LWIP_IPV4 1

/* ---------- IPv6 options ---------- */
#define LWIP_IPV6 0

/* ---------- Network interface options ---------- */
#define LWIP_SINGLE_NETIF 1
#define LWIP_NETIF_STATUS_CALLBACK 1
#define LWIP_NETIF_LINK_CALLBACK 1

/* ---------- ARP options ---------- */
#define LWIP_ARP 1
#define ARP_TABLE_SIZE 10
#define ARP_QUEUEING 1

/* ---------- IP fragment reassembly ---------- */
#define IP_REASS_MAX_PBUFS 4

/* ---------- Debugging options ---------- */
/* LWIP_DEBUG disabled for performance */
#undef LWIP_DEBUG
#ifdef LWIP_DEBUG
#define U8_F  "c"
#define S8_F  "c"
#define X8_F  "02x"
#define U16_F "u"
#define S16_F "d"
#define X16_F "x"
#define U32_F "u"
#define S32_F "d"
#define X32_F "x"
#define SZT_F "u"
#endif

/* Debug output control */
#define ETHARP_DEBUG     LWIP_DBG_OFF
#define NETIF_DEBUG      LWIP_DBG_OFF
#define PBUF_DEBUG       LWIP_DBG_OFF
#define API_LIB_DEBUG    LWIP_DBG_OFF
#define API_MSG_DEBUG    LWIP_DBG_OFF
#define SOCKETS_DEBUG    LWIP_DBG_OFF
#define ICMP_DEBUG       LWIP_DBG_OFF
#define IGMP_DEBUG       LWIP_DBG_OFF
#define INET_DEBUG       LWIP_DBG_OFF
#define IP_DEBUG         LWIP_DBG_OFF
#define IP_REASS_DEBUG   LWIP_DBG_OFF
#define RAW_DEBUG        LWIP_DBG_OFF
#define MEM_DEBUG        LWIP_DBG_OFF
#define MEMP_DEBUG       LWIP_DBG_OFF
#define SYS_DEBUG        LWIP_DBG_OFF
#define TIMERS_DEBUG     LWIP_DBG_OFF
#define TCP_DEBUG        LWIP_DBG_OFF
#define TCP_INPUT_DEBUG  LWIP_DBG_OFF
#define TCP_FR_DEBUG     LWIP_DBG_OFF
#define TCP_RTO_DEBUG    LWIP_DBG_OFF
#define TCP_CWND_DEBUG   LWIP_DBG_OFF
#define TCP_WND_DEBUG    LWIP_DBG_OFF
#define TCP_OUTPUT_DEBUG LWIP_DBG_OFF
#define TCP_RST_DEBUG    LWIP_DBG_OFF
#define TCP_QLEN_DEBUG   LWIP_DBG_OFF
#define UDP_DEBUG        LWIP_DBG_OFF
#define TCPIP_DEBUG      LWIP_DBG_OFF
#define SLIP_DEBUG       LWIP_DBG_OFF
#define DHCP_DEBUG       LWIP_DBG_OFF
#define AUTOIP_DEBUG     LWIP_DBG_OFF

/* ENET driver configuration */
#define ENET_RXBD_NUM               (5)
#define ENET_TXBD_NUM               (5)
#define ENET_RXBUFF_SIZE            (ENET_FRAME_MAX_FRAMELEN)
#define ENET_TXBUFF_SIZE            (ENET_FRAME_MAX_FRAMELEN)

#endif /* __LWIPOPTS_H__ */
