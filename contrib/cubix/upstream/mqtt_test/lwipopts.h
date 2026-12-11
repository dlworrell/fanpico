/* lwIP options for the upstream MQTT test: the CUBIX netlink transport (only
   to carry the TLS traffic), with the auth mode from the upstream patch. */
#ifndef LWIPOPTS_H
#define LWIPOPTS_H
#define PPP_SERVER 1
#define NETLINK_SERVICES 1
#include "lwipopts_netlink.h"
#undef ALTCP_MBEDTLS_AUTHMODE
#define ALTCP_MBEDTLS_AUTHMODE \
	((!is_server && have_ca) ? MBEDTLS_SSL_VERIFY_REQUIRED : MBEDTLS_SSL_VERIFY_OPTIONAL)
#endif
