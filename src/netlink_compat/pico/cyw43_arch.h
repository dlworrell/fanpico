/* pico/cyw43_arch.h stand-in for boards without the CYW43 radio
   CUBIX K80 (C19): used only by NETLINK_PPP builds (0400Z_K80), where
   CMakeLists.txt puts this directory ahead of the SDK's include paths.

   SPDX-License-Identifier: GPL-3.0-or-later

   Fanpico, pico-sshd and pico-telnetd bracket lwIP calls with
   cyw43_arch_lwip_begin()/end(), the radio driver's lwIP lock. On the
   netlink build lwIP runs from the core0 loop (netlink_poll()), so the
   same calls take netlink's recursive lwIP lock instead. Nothing else from
   the radio driver is provided: code that needs the radio must not build.
*/

#ifndef NETLINK_COMPAT_CYW43_ARCH_H
#define NETLINK_COMPAT_CYW43_ARCH_H 1

/* The real header brings these in indirectly, and syslog.c relies on it */
#include <stdlib.h>
#include <string.h>
#include "netlink.h"

#define cyw43_arch_lwip_begin()  netlink_lwip_lock()
#define cyw43_arch_lwip_end()    netlink_lwip_unlock()

#endif /* NETLINK_COMPAT_CYW43_ARCH_H */
