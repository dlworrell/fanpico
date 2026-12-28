/* netlink_port.h
   CUBIX K80 (C18): the byte-stream port under netlink_ppp.c.

   SPDX-License-Identifier: GPL-3.0-or-later

   Firmware: netlink_rp2.c (UART with an interrupt-fed receive ring).
   Host tests: contrib/cubix/netlink_test/ (a socket standing in for the wire).
*/

#ifndef FANPICO_NETLINK_PORT_H
#define FANPICO_NETLINK_PORT_H 1

#include <stdint.h>

void netlink_port_init(void);
/* Non-blocking: copy up to len received bytes into buf, return the count. */
int netlink_port_read(uint8_t *buf, int len);
/* Send len bytes; bytes that cannot be sent are dropped, as on a wire. */
void netlink_port_write(const uint8_t *buf, int len);
/* Bytes lost because the receive ring was full (0 on the host). */
uint32_t netlink_port_overruns(void);

#endif /* FANPICO_NETLINK_PORT_H */
