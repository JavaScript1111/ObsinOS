#ifndef OBSINOS_LWIPOPTS_H
#define OBSINOS_LWIPOPTS_H

#include <stdint.h>
uint32_t NetRandom32(void);

#define NO_SYS                          1
#define SYS_LIGHTWEIGHT_PROT            0
#define LWIP_TIMERS                     1
#define LWIP_CALLBACK_API               1

#define LWIP_IPV4                       1
#define LWIP_IPV6                       0
#define LWIP_ARP                        1
#define LWIP_ETHERNET                   1
#define LWIP_ICMP                       1
#define LWIP_RAW                        1
#define LWIP_UDP                        1
#define LWIP_TCP                        1
#define LWIP_ALTCP                      1
#define LWIP_ALTCP_TLS                  1
#define LWIP_ALTCP_TLS_MBEDTLS           1
#define ALTCP_MBEDTLS_AUTHMODE            MBEDTLS_SSL_VERIFY_REQUIRED
#define LWIP_DHCP                       1
#define LWIP_DNS                        1
#define LWIP_AUTOIP                     0
#define LWIP_IGMP                       0
#define LWIP_DHCP_MAX_DNS_SERVERS       2

#define LWIP_NETCONN                    0
#define LWIP_SOCKET                     0
#define LWIP_NETIF_API                  0
#define LWIP_NETIF_STATUS_CALLBACK      1
#define LWIP_NETIF_LINK_CALLBACK        1
#define LWIP_NETIF_HOSTNAME              1

#define MEM_LIBC_MALLOC                 0
#define MEM_USE_POOLS                   0
#define MEM_SIZE                        (32 * 1024)
#define MEMP_MEM_MALLOC                 0
#define MEMP_NUM_PBUF                   16
#define MEMP_NUM_UDP_PCB                8
#define MEMP_NUM_TCP_PCB                8
#define MEMP_NUM_TCP_PCB_LISTEN          4
#define MEMP_NUM_TCP_SEG                32
#define MEMP_NUM_SYS_TIMEOUT            16
#define PBUF_POOL_SIZE                  24
#define PBUF_POOL_BUFSIZE               1600

#define TCP_MSS                         1460
#define TCP_WND                         32768
#define TCP_SND_BUF                     (4 * TCP_MSS)
#define TCP_SND_QUEUELEN                16
#define TCP_WND_UPDATE_THRESHOLD        (TCP_WND / 4)
#define TCP_QUEUE_OOSEQ                 0
#define TCP_LISTEN_BACKLOG              0

#define LWIP_STATS                      0
#define LWIP_DEBUG                      0
#define LWIP_PROVIDE_ERRNO              1
#define LWIP_DHCP_GET_NTP_SRV           0

#define LWIP_RAND()                     ((u32_t)NetRandom32())

#endif
