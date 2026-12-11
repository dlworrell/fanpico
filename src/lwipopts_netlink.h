/* lwipopts_netlink.h
   CUBIX K80 (C18): lwIP options for the PPP-over-UART link to the Wi-Fi
   module. Included by lwipopts.h when NETLINK_PPP is set (0400Z_K80), and
   by the host test.

   SPDX-License-Identifier: GPL-3.0-or-later

   Deliberately small: IPv4 only, no Ethernet/ARP/DHCP (PPP's IPCP assigns
   the address), no PPP authentication (the link is a wire inside the
   enclosure).

   NETLINK_SERVICES (set by CMakeLists.txt for the firmware, not by the host
   test) adds what Fanpico's services need over this link (C19): HTTPS
   with TLS, MQTT and SNTP. Plain HTTP, Telnet and SNMP are not built.
*/

#ifndef LWIPOPTS_NETLINK_H
#define LWIPOPTS_NETLINK_H

#define NO_SYS                      1
#define LWIP_SOCKET                 0
#define LWIP_NETCONN                0
#define SYS_LIGHTWEIGHT_PROT        0

#define MEM_LIBC_MALLOC             0
#define MEM_ALIGNMENT               4
#if NETLINK_SERVICES
#define MEM_SIZE                    32768
#else
#define MEM_SIZE                    16384
#endif
#if NETLINK_SERVICES
/* C22: TLS over TCP takes two altcp pcbs per connection and per listener,
 * and lwIP sizes that pool from MEMP_NUM_TCP_PCB. With 8, the HTTPS
 * listener plus MQTT left room for only two HTTPS connections, fewer than
 * a browser opens at once. (The Pico W build uses 32 TCP pcbs.) */
#define MEMP_NUM_TCP_PCB            16
#define MEMP_NUM_ALTCP_PCB          (2 * MEMP_NUM_TCP_PCB + 2 * MEMP_NUM_TCP_PCB_LISTEN)
#else
#define MEMP_NUM_TCP_PCB            8
#endif
#define MEMP_NUM_TCP_PCB_LISTEN     4
#define MEMP_NUM_TCP_SEG            32
#define MEMP_NUM_UDP_PCB            4
#define MEMP_NUM_SYS_TIMEOUT        (LWIP_NUM_SYS_TIMEOUT_INTERNAL + 8)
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

#if NETLINK_SERVICES
/* C19: Fanpico's services over the link. Values follow lwipopts.h (the
 * Pico W build) except where noted. */
#include <stdint.h>
#include "fanpico-compile.h"
#if !TLS_SUPPORT
#error "NETLINK_PPP builds serve HTTPS only and need TLS_SUPPORT=1"
#endif

extern uint16_t fanpico_http_server_port;
extern uint16_t fanpico_https_server_port;

#define LWIP_ALTCP                        1
#define LWIP_ALTCP_TLS                    1
#define LWIP_ALTCP_TLS_MBEDTLS            1
/* C22: certificate checking. lwIP applies one auth mode to servers and
 * clients alike, defaulting to OPTIONAL: a TLS client then connects even
 * when the server's certificate fails to verify. This macro is expanded
 * inside altcp_tls_create_config(int is_server, ...) (both lwIP's
 * altcp_tls_mbedtls.c and the Pico SDK's patched copy, which the firmware
 * builds), so is_server picks the mode: clients (MQTT) must verify the
 * server's certificate; the HTTPS server asks browsers for no
 * certificate. If that function changes, this fails to compile. */
#define ALTCP_MBEDTLS_AUTHMODE \
	(is_server ? MBEDTLS_SSL_VERIFY_NONE : MBEDTLS_SSL_VERIFY_REQUIRED)

#define HTTPD_ENABLE_HTTPS                1
#define HTTPD_FSDATA_FILE                 "fanpico_fsdata.c"
#define HTTPD_SERVER_PORT                 fanpico_http_server_port
#define HTTPD_SERVER_PORT_HTTPS           fanpico_https_server_port
/* Off, unlike the Pico W build: httpd's pools are set up by httpd_init(),
 * the plain-HTTP start-up, which this build never calls. */
#define HTTPD_USE_MEM_POOL                0
#define LWIP_HTTPD_FILE_STATE             1
#define LWIP_HTTPD_SSI                    1
#define LWIP_HTTPD_SSI_RAW                1
#define LWIP_HTTPD_SSI_MULTIPART          1
#define LWIP_HTTPD_SSI_INCLUDE_TAG        0
#define LWIP_HTTPD_SSI_EXTENSIONS         ".shtml", ".xml", ".json", ".csv"

/* SNMP is not built, but the configuration layout keeps its field size */
#define SNMP_MAX_COMMUNITY_STR_LEN        32

#define MQTT_OUTPUT_RINGBUF_SIZE          4096
#define MQTT_REQ_MAX_IN_FLIGHT            32

/* No DHCP on PPP: NTP servers come from the configuration only */
#define SNTP_GET_SERVERS_FROM_DHCP        0
#define SNTP_STARTUP_DELAY                1
#define SNTP_STARTUP_DELAY_FUNC           (5000 + LWIP_RAND() % 4000)
#define SNTP_MAX_SERVERS                  2
void pico_set_system_time(long int sec);
#define SNTP_SET_SYSTEM_TIME(sec)         pico_set_system_time(sec)
#endif /* NETLINK_SERVICES */

#endif /* LWIPOPTS_NETLINK_H */
