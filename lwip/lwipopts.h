/*
 * LWIP Configuration for MIMXRT1060-EVK
 * Bare-metal (NO_SYS) configuration - OPTIMIZED FOR PERFORMANCE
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
#define MEM_SIZE (16 * 1024)  /* 16KB heap (in DTCM) */

/* MEMP options - balanced for performance within 128KB DTCM */
#define MEMP_NUM_PBUF          16
#define MEMP_NUM_UDP_PCB       4
#define MEMP_NUM_TCP_PCB       4
#define MEMP_NUM_TCP_PCB_LISTEN 6  /* TcpTest + FTP control + GDB + FirmwareRecv + PASV + spare */
#define MEMP_NUM_TCP_SEG       32   /* Must be >= TCP_SND_QUEUELEN */
#define MEMP_NUM_SYS_TIMEOUT   6
#define MEMP_NUM_REASSDATA     1

/* ---------- Pbuf options ---------- */
#define PBUF_POOL_SIZE 16  /* Reduced to fit in 128KB DTCM */

/* ---------- TCP options - OPTIMIZED for 128KB DTCM ---------- */
#define LWIP_TCP 1
#define TCP_TTL 255
#define TCP_QUEUE_OOSEQ 0
#define TCP_MSS (1500 - 40)
#define TCP_SND_BUF (8 * TCP_MSS)   /* ~11.6KB send buffer */
#define TCP_SND_QUEUELEN ((4 * TCP_SND_BUF) / TCP_MSS)
#define TCP_SNDQUEUELOWAT ((TCP_SND_QUEUELEN) / 2)
#define TCP_WND (8 * TCP_MSS)       /* ~11.6KB receive window */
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
#define LWIP_STATS 0  /* Disable stats for performance */
#define TCP_STATS 0
#define LWIP_PROVIDE_ERRNO 1

/* ---------- Checksum options ---------- */
/* HARDWARE CHECKSUM OFFLOAD - i.MX RT1060 ENET accelerator */
/* Setting these to 0 enables ENET_HW_CHKSUM in ethernetif */
#define CHECKSUM_GEN_IP 0      /* HW generates IP checksum */
#define CHECKSUM_GEN_UDP 0     /* HW generates UDP checksum */
#define CHECKSUM_GEN_TCP 0     /* HW generates TCP checksum */
#define CHECKSUM_GEN_ICMP 0    /* HW generates ICMP checksum */
#define CHECKSUM_GEN_ICMP6 1   /* SW - ENET HW doesn't support ICMPv6 */
#define CHECKSUM_CHECK_IP 0    /* HW verifies IP checksum */
#define CHECKSUM_CHECK_UDP 0   /* HW verifies UDP checksum */
#define CHECKSUM_CHECK_TCP 0   /* HW verifies TCP checksum */
#define CHECKSUM_CHECK_ICMP 0  /* HW verifies ICMP checksum */
#define CHECKSUM_CHECK_ICMP6 1 /* SW - ENET HW doesn't support ICMPv6 */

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

/* ENET driver configuration - OPTIMIZED */
#define ENET_RXBD_NUM               (8)   /* More RX buffer descriptors */
#define ENET_TXBD_NUM               (8)   /* More TX buffer descriptors */
#define ENET_RXBUFF_SIZE            (ENET_FRAME_MAX_FRAMELEN)
#define ENET_TXBUFF_SIZE            (ENET_FRAME_MAX_FRAMELEN)

#endif /* __LWIPOPTS_H__ */
