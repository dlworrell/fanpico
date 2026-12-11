/* Stub util_net.h for sshd_sim */
#ifndef UTIL_NET_H
#define UTIL_NET_H 1
#include "fanpico.h"
void make_netmask(ip_addr_t *nm, uint8_t prefix);
#define ip_addr_netcmp(a, b, m) ((((a)->addr ^ (b)->addr) & (m)->addr) == 0)
#define ip_addr_set_zero(ip) ((ip)->addr = 0)
const char *ipaddr_ntoa(const ip_addr_t *ip);
#endif
