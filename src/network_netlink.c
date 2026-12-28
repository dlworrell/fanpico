/* network_netlink.c
   CUBIX K80 (C19): Fanpico's network services over the PPP link to the
   Wi-Fi module, for NETLINK_PPP builds (0400Z_K80). It provides the same
   functions as network.c, which serves the Pico W radio and is not built
   here.

   SPDX-License-Identifier: GPL-3.0-or-later

   Security policy, enforced here and in sshd.c / mqtt.c whatever the
   configuration says:
   - HTTPS only. The status pages are read-only. Plain HTTP is never
     started. First boot makes a self-signed certificate; a provider's
     certificate can replace it (tls_cert.c).
   - SSH: public-key login only, always required; host keys are created on
     first boot. Changes to settings are made over SSH (or USB).
   - Telnet is removed entirely: no server, no SYS:TELNET commands. SNMP
     is not built.
   - MQTT: publish only, over TLS only, and only to a broker whose
     certificate chains to the CA loaded with SYS:MQTT:CA and matches its
     name; nothing received is acted on.
   Who may reach HTTPS and SSH is limited by the Wi-Fi module's port
   forwards (C20). SSH also honours its own allow-list (SYS:SSH:ACLS).
*/

#include <stdio.h>
#include <string.h>
#include <time.h>
#include "pico/stdlib.h"
#include "pico/aon_timer.h"

#include "fanpico.h"

#if NETLINK_PPP

#include "lwip/dns.h"
#include "lwip/apps/sntp.h"
#include "lwip/apps/httpd.h"
#include "util_net.h"
#include "util_rp2.h"
#include "syslog.h"
#include "netlink.h"
#include "netlink_port.h"

uint16_t fanpico_http_server_port = HTTP_SERVER_DEFAULT_PORT;
uint16_t fanpico_https_server_port = HTTPS_SERVER_DEFAULT_PORT;

static bool network_started = false;
static bool init_msg_sent = false;
static uint32_t last_ups = 0;
static absolute_time_t ABSOLUTE_TIME_INITIALIZED_VAR(t_link_up, 0);


static void start_sntp(void)
{
	int n = 0;

	for (int i = 0; i < SNTP_MAX_SERVERS; i++) {
		const ip_addr_t *ip = &cfg->ntp_servers[i];

		ip_addr_copy(net_state->ntp_servers[i], *ip);
		if (ip_addr_isany(ip))
			continue;
		log_msg(LOG_NOTICE, "NTP Server #%d: %s", i + 1, ipaddr_ntoa(ip));
		sntp_setserver(i, ip);
		n++;
	}
	if (n < 1) {
		/* PPP has no DHCP to supply one */
		log_msg(LOG_NOTICE, "NTP: no server configured, not started");
		return;
	}
	sntp_init();
}

static void start_https(void)
{
	struct altcp_tls_config *tls_config;

	if (cfg->https_port > 0)
		fanpico_https_server_port = cfg->https_port;
	/* C20: first boot makes a key and a self-signed certificate */
	if (tls_ensure_server_cert() < 0) {
		log_msg(LOG_ERR, "HTTPS not started: no usable certificate");
		return;
	}
	if (tls_check_pair() != 0) {
		log_msg(LOG_ERR, "HTTPS not started: certificate does not match the"
			" private key (see SYS:TLS:STATUS?)");
		return;
	}
	/* C23: renewal from step-ca, if set up; the config hands the newest
	 * certificate to each new handshake */
	tls_renew_init();
	if (!(tls_config = tls_renew_server_config())) {
		log_msg(LOG_ERR, "HTTPS not started: TLS setup failed");
		return;
	}
	httpd_inits(tls_config);
	http_set_ssi_handler(fanpico_ssi_handler, NULL, 0);
	log_msg(LOG_NOTICE, "HTTPS server on port %u (plain HTTP disabled)",
		fanpico_https_server_port);
}

void network_init()
{
	netlink_init();

	netlink_lwip_lock();
	if (cfg->ntp_active)
		start_sntp();
	if (cfg->http_active)
		start_https();
	if (cfg->telnet_active)
		log_msg(LOG_NOTICE, "Telnet is removed from this build; setting ignored");
	if (cfg->snmp_active)
		log_msg(LOG_NOTICE, "SNMP is not available in this build");
	if (cfg->ssh_active) {
		log_msg(LOG_NOTICE, "SSH Server enabled");
		sshserver_init();
	}
	netlink_lwip_unlock();

	if (cfg->syslog_active)
		ip_addr_copy(net_state->syslog_server, cfg->syslog_server);
	network_started = true;
}


/* Mirror the link into net_state, which the status commands print. */
static void update_net_state(const struct netlink_status *st)
{
	bool up = (st->state == NETLINK_UP);

	if (up) {
		ip_addr_set_ip4_u32(&net_state->ip, st->local_ip);
		ip_addr_set_ip4_u32(&net_state->gateway, st->peer_ip);
		ip_addr_set_ip4_u32(&net_state->netmask, 0xffffffffUL);
		for (int i = 0; i < DNS_MAX_SERVERS; i++)
			ip_addr_copy(net_state->dns_servers[i], *dns_getserver(i));
	} else {
		ip_addr_set_zero(&net_state->ip);
		ip_addr_set_zero(&net_state->gateway);
		ip_addr_set_zero(&net_state->netmask);
	}
	if (net_state->netif_up != up) {
		net_state->netif_up = up;
		net_state->wifi_status_change = get_absolute_time();
	}
	net_state->wifi_status = st->state;
}

static void mqtt_poll(void)
{
	static absolute_time_t ABSOLUTE_TIME_INITIALIZED_VAR(publish_status_t, 0);
	static absolute_time_t ABSOLUTE_TIME_INITIALIZED_VAR(publish_temp_t, 0);
	static absolute_time_t ABSOLUTE_TIME_INITIALIZED_VAR(publish_vsensor_t, 0);
	static absolute_time_t ABSOLUTE_TIME_INITIALIZED_VAR(publish_rpm_t, 0);
	static absolute_time_t ABSOLUTE_TIME_INITIALIZED_VAR(publish_duty_t, 0);
	static absolute_time_t ABSOLUTE_TIME_INITIALIZED_VAR(reconnect_t, 0);

	if (!fanpico_mqtt_client_active())
		return;

	/* No fanpico_mqtt_scpi_command(): nothing received is acted on. */
	if (cfg->mqtt_status_interval > 0 &&
	    time_passed(&publish_status_t, cfg->mqtt_status_interval * 1000))
		fanpico_mqtt_publish();
	if (cfg->mqtt_temp_interval > 0 &&
	    time_passed(&publish_temp_t, cfg->mqtt_temp_interval * 1000))
		fanpico_mqtt_publish_temp();
	if (cfg->mqtt_vsensor_interval > 0 &&
	    time_passed(&publish_vsensor_t, cfg->mqtt_vsensor_interval * 1000))
		fanpico_mqtt_publish_vsensor();
	if (cfg->mqtt_rpm_interval > 0 &&
	    time_passed(&publish_rpm_t, cfg->mqtt_rpm_interval * 1000))
		fanpico_mqtt_publish_rpm();
	if (cfg->mqtt_duty_interval > 0 &&
	    time_passed(&publish_duty_t, cfg->mqtt_duty_interval * 1000))
		fanpico_mqtt_publish_duty();
	if (time_passed(&reconnect_t, 1000))
		fanpico_mqtt_reconnect();
}

void network_poll()
{
	static absolute_time_t ABSOLUTE_TIME_INITIALIZED_VAR(uptime_t, 0);
	struct netlink_status st;

	if (!network_started)
		return;

	netlink_poll();
	tls_renew_poll();
	netlink_get_status(&st);
	update_net_state(&st);
	if (st.ups != last_ups) {
		last_ups = st.ups;
		t_link_up = get_absolute_time();
	}
	if (st.ups < 1)
		return;

	/* First link-up: give the module a moment, then start MQTT */
	if (!init_msg_sent && time_passed(&t_link_up, 2000)) {
		init_msg_sent = true;
		log_msg(LOG_INFO, "Network initialization complete.%s",
			(rebooted_by_watchdog ? " [Rebooted by watchdog]" : ""));
		if (strlen(cfg->mqtt_server) > 0) {
			if (!cfg->mqtt_tls)
				log_msg(LOG_ERR, "MQTT not started: TLS is required in this"
					" build (SYS:MQTT:TLS 1)");
			else if (flash_file_size(MQTT_CA_FILE) <= 0)
				log_msg(LOG_ERR, "MQTT not started: the broker's CA certificate"
					" is required in this build (SYS:MQTT:CA)");
			else
				fanpico_setup_mqtt_client();
		}
	}
	if (time_passed(&uptime_t, 3600 * 1000)) {
		uint32_t secs = to_us_since_boot(get_absolute_time()) / 1000000;
		uint32_t mins =  secs / 60;
		uint32_t hours = mins / 60;
		uint32_t days = hours / 24;

		syslog_msg(LOG_INFO, "Uptime: %lu days %02lu:%02lu:%02lu%s",
			days, hours % 24, mins % 60, secs % 60,
			(rebooted_by_watchdog ? " [Rebooted by watchdog]" : ""));
	}
	mqtt_poll();
}

const char *network_ip()
{
	static char ip_str[16 + 1];

	if (ip_addr_isany(&net_state->ip))
		return NULL;
	return ipaddr_ntoa_r(&net_state->ip, ip_str, sizeof(ip_str));
}

void pico_set_system_time(long int sec)
{
	struct timespec ts;
	struct tm *ntp, ntp_r;
	time_t ntp_time = sec;

	if (!(ntp = localtime_r(&ntp_time, &ntp_r)))
		return;
	time_t_to_timespec(ntp_time, &ts);
	if (aon_timer_is_running())
		aon_timer_set_time(&ts);
	else
		aon_timer_start(&ts);
	log_msg(LOG_NOTICE, "SNTP Set System time: %s", asctime(ntp));
}


/* The SYS:WIFI commands talk to the radio on a Pico W. Here the radio is
 * on the module, so they report the PPP link instead. */

bool wifi_get_auth_type(const char *name, uint32_t *type)
{
	(void)name;
	if (type)
		*type = 0;
	printf("Wi-Fi settings live on the Wi-Fi module in this build\n");
	return false;
}

const char* wifi_auth_type_name(uint32_t type)
{
	(void)type;
	return "n/a (Wi-Fi module)";
}

const char* wifi_link_status_text(int status)
{
	return netlink_state_str((enum netlink_state)status);
}

void wifi_status()
{
	struct netlink_status st;

	netlink_get_status(&st);
	printf("%s\n", netlink_state_str(st.state));
}

void wifi_info_display()
{
	struct netlink_status st;

	netlink_get_status(&st);
	printf("Network link: PPP to the Wi-Fi module (UART%d, %u baud)\n",
		NETLINK_UART, NETLINK_BAUD);
	printf("       State: %s (up %lu times, dropped %lu times, %lu bytes lost)\n",
		netlink_state_str(st.state), (unsigned long)st.ups,
		(unsigned long)st.drops, (unsigned long)netlink_port_overruns());
	printf("  IP Address: %s\n", ipaddr_ntoa(&net_state->ip));
	printf("        Peer: %s\n", ipaddr_ntoa(&net_state->gateway));
	printf(" DNS Servers: %s", ipaddr_ntoa(&net_state->dns_servers[0]));
	for (int i = 1; i < DNS_MAX_SERVERS; i++) {
		if (!ip_addr_isany(&net_state->dns_servers[i]))
			printf(", %s", ipaddr_ntoa(&net_state->dns_servers[i]));
	}
	printf("\n");
	printf(" NTP Servers: %s", ipaddr_ntoa(&net_state->ntp_servers[0]));
	for (int i = 1; i < SNTP_MAX_SERVERS; i++) {
		if (!ip_addr_isany(&net_state->ntp_servers[i]))
			printf(", %s", ipaddr_ntoa(&net_state->ntp_servers[i]));
	}
	printf("\n");
	printf("  Log Server: %s\n", ipaddr_ntoa(&net_state->syslog_server));
}

void wifi_rejoin()
{
	printf("The link redials by itself; Wi-Fi is joined by the module\n");
}


#endif /* NETLINK_PPP */
