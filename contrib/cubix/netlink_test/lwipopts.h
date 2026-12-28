/* lwIP options for the C18 host test: the firmware's netlink options,
   plus PPP server support for the test's stand-in Wi-Fi module. */
#ifndef LWIPOPTS_H
#define LWIPOPTS_H
#define PPP_SERVER 1
#include "lwipopts_netlink.h"
#endif
