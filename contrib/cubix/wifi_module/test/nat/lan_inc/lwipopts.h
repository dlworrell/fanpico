/* lwIP options for the LAN host in the C21 NAT test (upstream lwIP) */
#ifndef LWIPOPTS_H
#define LWIPOPTS_H
#define NO_SYS               1
#define SYS_LIGHTWEIGHT_PROT 0
#define LWIP_SOCKET          0
#define LWIP_NETCONN         0
#define LWIP_IPV4            1
#define LWIP_IPV6            0
#define LWIP_TCP             1
#define LWIP_UDP             1
#define LWIP_ARP             0
#define LWIP_DHCP            0
#define LWIP_DNS             0
#define MEM_ALIGNMENT        8
#define MEM_SIZE             (64 * 1024)
#define MEMP_NUM_SYS_TIMEOUT 16
#define TCP_MSS              1460
#define TCP_WND              (4 * TCP_MSS)
#define TCP_SND_BUF          (4 * TCP_MSS)
#define LWIP_STATS           0
#endif
