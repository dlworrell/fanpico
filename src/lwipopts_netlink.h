/* lwipopts_netlink.h
   CUBIX K80 (C18): lwIP options for the PPP-over-UART link to the Wi-Fi
   module. Included by lwipopts.h when NETLINK_PPP is set (0400Z_K80), and
   by the host test.

   SPDX-License-Identifier: GPL-3.0-or-later

   Deliberately small: IPv4 only, no Ethernet/ARP/DHCP (PPP's IPCP assigns
   the address), no PPP authentication (the link is a wire inside the
   enclosure). C19 adds the HTTPS/SSH/MQTT options when those services move
   onto this link.
*/

#ifndef LWIPOPTS_NETLINK_H
#define LWIPOPTS_NETLINK_H

#define NO_SYS                      1
#define LWIP_SOCKET                 0
#define LWIP_NETCONN                0
#define SYS_LIGHTWEIGHT_PROT        0

#define MEM_LIBC_MALLOC             0
#define MEM_ALIGNMENT               4
#define MEM_SIZE                    16384
#define MEMP_NUM_TCP_PCB            8
#define MEMP_NUM_TCP_PCB_LISTEN     4
#define MEMP_NUM_TCP_SEG            32
#define MEMP_NUM_UDP_PCB            4
#define MEMP_NUM_SYS_TIMEOUT        (LWIP_NUM_SYS_TIMEOUT_INTERNAL + 4)
#define PBUF_POOL_SIZE              16

#define LWIP_IPV4                   1
#define LWIP_IPV6                   0
#define LWIP_ARP                    0
#define LWIP_ETHERNET               0
#define LWIP_DHCP                   0
#define LWIP_ICMP                   1
#define LWIP_RAW                    0
#define LWIP_TCP                    1
#define LWIP_UDP                    1
#define LWIP_DNS                    1
#define LWIP_TCP_KEEPALIVE          1

#define TCP_MSS                     1460
#define TCP_WND                     (4 * TCP_MSS)
#define TCP_SND_BUF                 (4 * TCP_MSS)
#define TCP_SND_QUEUELEN            ((4 * (TCP_SND_BUF) + (TCP_MSS - 1)) / (TCP_MSS))

#define LWIP_NETIF_STATUS_CALLBACK  1
#define LWIP_NETIF_LINK_CALLBACK    1
#define LWIP_CHKSUM_ALGORITHM       3
#define LWIP_STATS                  0

/* PPP over serial, client side */
#define PPP_SUPPORT                 1
#define PPPOS_SUPPORT               1
#define PPP_IPV4_SUPPORT            1
#define PPP_IPV6_SUPPORT            0
#define PAP_SUPPORT                 0
#define CHAP_SUPPORT                0
#define MSCHAP_SUPPORT              0
#define EAP_SUPPORT                 0
#define CCP_SUPPORT                 0
#define MPPE_SUPPORT                0
#define VJ_SUPPORT                  0
#define PPP_NOTIFY_PHASE            0
#ifndef PPP_SERVER
#define PPP_SERVER                  0   /* the host test's peer sets 1 */
#endif

/* Dead-link detection: an LCP echo every NETLINK_LCP_ECHO_S seconds,
 * link declared dead after LCP_MAXECHOFAILS unanswered echoes. */
#ifndef NETLINK_LCP_ECHO_S
#define NETLINK_LCP_ECHO_S          5
#endif
#define LCP_ECHOINTERVAL            NETLINK_LCP_ECHO_S
#define LCP_MAXECHOFAILS            3

/* PPP negotiation timers. lwIP's default retry timer is 6 s, which suits
 * modems; the module is a few centimetres of UART away, so 2 s is ample.
 * It also bounds the tail of link-loss detection: after the last missed
 * echo, lwIP sends FSM_DEFMAXTERMREQS Terminate-Requests one timer apart
 * before reporting the link dead (2 x 6 s = 12 s by default, 4 s here).
 * Worst-case detection: 3 x NETLINK_LCP_ECHO_S + 4 s, about 20 s. */
#define FSM_DEFTIMEOUT              2
#define FSM_DEFMAXTERMREQS          2

#endif /* LWIPOPTS_NETLINK_H */
