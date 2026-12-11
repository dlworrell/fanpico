/* lwIP options for the C23 certificate renewal test: the firmware's netlink options
   with the services (TLS, MQTT) turned on, plus PPP server support for the
   stand-in module. */
#ifndef LWIPOPTS_H
#define LWIPOPTS_H
#define PPP_SERVER       1
#define NETLINK_SERVICES 1
#include "lwipopts_netlink.h"
#endif
