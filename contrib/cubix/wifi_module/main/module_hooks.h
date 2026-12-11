/* module_hooks.h - lwIP hook for the CUBIX K80 Wi-Fi module (C21)
   SPDX-License-Identifier: GPL-3.0-or-later

   Injected into ESP-IDF's lwIP build (see the project CMakeLists.txt) as
   ESP_IDF_LWIP_HOOK_FILENAME. LWIP_HOOK_IP4_INPUT runs at the start of
   ip4_input(), before esp-lwip's NAPT rewrites anything, so the filter
   sees the real destination address and the forwarded (external) port. */
#ifndef MODULE_HOOKS_H
#define MODULE_HOOKS_H

struct pbuf;
struct netif;
int mnet_ip4_input_hook(struct pbuf *p, struct netif *inp);

#define LWIP_HOOK_IP4_INPUT(p, inp) mnet_ip4_input_hook((p), (inp))

#endif
