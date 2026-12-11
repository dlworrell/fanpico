/* lwIP options for the module side of the C21 host test: esp-lwip built
 * natively, with the firmware's features (PPP server, IP forwarding, NAPT,
 * port maps) and the firmware's filter hook. */
#ifndef LWIPOPTS_H
#define LWIPOPTS_H
#define NO_SYS                 1
#define SYS_LIGHTWEIGHT_PROT   0
#define LWIP_SOCKET            0
#define LWIP_NETCONN           0
#define ESP_LWIP               1
#define LWIP_IPV4              1
#define LWIP_IPV6              0
#define IP_FORWARD             1
#define IP_NAPT                1
#define IP_NAPT_PORTMAP        1
#define LWIP_TCP               1
#define LWIP_UDP               1
#define LWIP_ICMP              1
#define LWIP_DNS               1   /* as in the firmware: PPP passes a DNS server */
#define LWIP_DHCP              0
#define LWIP_ARP               0
#define PPP_SUPPORT            1
#define PPPOS_SUPPORT          1
#define PPP_SERVER             1
#define PPP_IPV4_SUPPORT       1
#define PPP_IPV6_SUPPORT       0
#define LWIP_HOOK_FILENAME     "module_hooks.h"
#define LCP_ECHOINTERVAL       1   /* firmware: 5 s; 1 s keeps the test short */
#define LCP_MAXECHOFAILS       3
#define MEM_ALIGNMENT          8
#define MEM_SIZE               (128 * 1024)
#define MEMP_NUM_PBUF          64
#define PBUF_POOL_SIZE         64
#define MEMP_NUM_TCP_PCB       16
#define MEMP_NUM_UDP_PCB       8
#define MEMP_NUM_SYS_TIMEOUT   32
#define TCP_MSS                1460
#define TCP_WND                (4 * TCP_MSS)
#define TCP_SND_BUF            (4 * TCP_MSS)
#define LWIP_NETIF_STATUS_CALLBACK 1
#define LWIP_STATS             0
#endif
