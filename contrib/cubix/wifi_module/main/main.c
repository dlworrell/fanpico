/* main.c - CUBIX K80 Wi-Fi module firmware, ESP32-C3 (C21)

   SPDX-License-Identifier: GPL-3.0-or-later

   Joins Wi-Fi as a station and gives the RP2350 controller an IP link over
   UART1 (PPP, 460800 baud, C18): NAT for the controller's outbound
   traffic, and TCP forwards for its HTTPS and SSH only, from allow-listed
   addresses (module_net.c, module_core.c).

   Configuration is over the USB serial console only (the ESP32-C3's
   built-in USB): the module offers no network service of its own. Type
   "help". Settings are kept in NVS.

   The module holds the Wi-Fi password, but no TLS or SSH keys: those stay
   on the RP2350, and HTTPS/SSH are end-to-end through the module.
*/
#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/timers.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "driver/uart.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "lwip/tcpip.h"
#include "netif/ppp/pppos.h"

#include "module_core.h"
#include "module_net.h"

static const char *TAG = "cubix-wifi";

#define LINK_UART      UART_NUM_1
#define LINK_RX_BUF    4096
#define LINK_TX_BUF    4096

static struct core_cfg live;     /* read by the packet filter (tcpip thread) */
static struct core_cfg edit;     /* changed by the console */
static esp_netif_t *sta;
static volatile uint32_t wan_addr, dns_addr;
static int wifi_retry_s = 1;
static TimerHandle_t wifi_retry_timer;

/* ---- configuration in NVS ---- */

static void cfg_load(struct core_cfg *c)
{
	nvs_handle_t h;
	size_t len = sizeof(*c);

	core_defaults(c);
	if (nvs_open("cubix", NVS_READONLY, &h) != ESP_OK)
		return;
	if (nvs_get_blob(h, "cfg", c, &len) != ESP_OK || len != sizeof(*c) || core_validate(c)) {
		ESP_LOGW(TAG, "no valid saved configuration; using defaults (nothing forwarded in)");
		core_defaults(c);
	}
	nvs_close(h);
}

static esp_err_t cfg_save(const struct core_cfg *c)
{
	nvs_handle_t h;
	esp_err_t e = nvs_open("cubix", NVS_READWRITE, &h);

	if (e != ESP_OK)
		return e;
	e = nvs_set_blob(h, "cfg", c, sizeof(*c));
	if (e == ESP_OK)
		e = nvs_commit(h);
	nvs_close(h);
	return e;
}

/* ---- lwIP work, always in the tcpip thread ---- */

static void tcpip_start(void *arg);

static void uart_write(const uint8_t *data, size_t len)
{
	uart_write_bytes(LINK_UART, data, len);
}

static void tcpip_apply_cfg(void *arg)
{
	(void)arg;
	live = edit;
	mnet_apply_forwards();
}

static void tcpip_wan(void *arg)
{
	(void)arg;
	mnet_wan_changed(wan_addr, dns_addr);
}

static void tcpip_start(void *arg)
{
	(void)arg;
	if (mnet_start(&live, uart_write))
		ESP_LOGE(TAG, "PPP server did not start");
}

/* ---- UART link to the RP2350 ---- */

static void link_rx_task(void *arg)
{
	static uint8_t buf[512];

	(void)arg;
	for (;;) {
		int n = uart_read_bytes(LINK_UART, buf, sizeof(buf), pdMS_TO_TICKS(20));
		if (n > 0 && mnet_ppp())
			pppos_input_tcpip(mnet_ppp(), buf, n);
	}
}

static void link_init(void)
{
	const uart_config_t uc = {
		.baud_rate = CONFIG_CUBIX_LINK_BAUD,
		.data_bits = UART_DATA_8_BITS,
		.parity = UART_PARITY_DISABLE,
		.stop_bits = UART_STOP_BITS_1,
		.flow_ctrl = UART_HW_FLOWCTRL_DISABLE,   /* no RTS/CTS pins (C18) */
		.source_clk = UART_SCLK_DEFAULT,
	};

	ESP_ERROR_CHECK(uart_driver_install(LINK_UART, LINK_RX_BUF, LINK_TX_BUF, 0, NULL, 0));
	ESP_ERROR_CHECK(uart_param_config(LINK_UART, &uc));
	ESP_ERROR_CHECK(uart_set_pin(LINK_UART, CONFIG_CUBIX_LINK_TX_GPIO, CONFIG_CUBIX_LINK_RX_GPIO,
				     UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
	tcpip_callback(tcpip_start, NULL);
	xTaskCreate(link_rx_task, "link_rx", 3072, NULL, 12, NULL);
}

/* ---- Wi-Fi station ---- */

static void wifi_retry(TimerHandle_t t)
{
	(void)t;
	esp_wifi_connect();
}

static void wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
	(void)arg;
	if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
		if (live.ssid[0])
			esp_wifi_connect();
		else
			ESP_LOGW(TAG, "no Wi-Fi network set: use the console (wifi <ssid> <password>)");
	} else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
		wan_addr = 0;
		tcpip_callback(tcpip_wan, NULL);
		/* retry from a timer, never by blocking the event loop */
		ESP_LOGW(TAG, "Wi-Fi lost; retry in %d s", wifi_retry_s);
		xTimerChangePeriod(wifi_retry_timer, pdMS_TO_TICKS(wifi_retry_s * 1000), 0);
		xTimerStart(wifi_retry_timer, 0);
		if (wifi_retry_s < 30)
			wifi_retry_s *= 2;
	} else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
		const ip_event_got_ip_t *ev = data;
		esp_netif_dns_info_t dns;

		wifi_retry_s = 1;
		wan_addr = ev->ip_info.ip.addr;
		if (esp_netif_get_dns_info(sta, ESP_NETIF_DNS_MAIN, &dns) == ESP_OK)
			dns_addr = dns.ip.u_addr.ip4.addr;
		ESP_LOGI(TAG, "Wi-Fi up: " IPSTR, IP2STR(&ev->ip_info.ip));
		tcpip_callback(tcpip_wan, NULL);
	}
}

static void wifi_init(void)
{
	wifi_init_config_t wc = WIFI_INIT_CONFIG_DEFAULT();
	wifi_config_t sc = { 0 };

	wifi_retry_timer = xTimerCreate("wifi_retry", pdMS_TO_TICKS(1000), pdFALSE, NULL, wifi_retry);
	ESP_ERROR_CHECK(esp_netif_init());
	ESP_ERROR_CHECK(esp_event_loop_create_default());
	sta = esp_netif_create_default_wifi_sta();
	ESP_ERROR_CHECK(esp_wifi_init(&wc));
	ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event, NULL));
	ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event, NULL));
	strncpy((char *)sc.sta.ssid, live.ssid, sizeof(sc.sta.ssid));
	strncpy((char *)sc.sta.password, live.pass, sizeof(sc.sta.password));
	sc.sta.threshold.authmode = live.pass[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
	sc.sta.pmf_cfg.capable = true;
	ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
	ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));   /* ours is in NVS "cubix" */
	ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sc));
	ESP_ERROR_CHECK(esp_wifi_start());
}

/* ---- USB serial console ---- */

static void print_status(void)
{
	struct mnet_stats s;
	char ip[16];
	uint32_t a = wan_addr;

	mnet_get_stats(&s);
	core_format_ip(lwip_ntohl(a), ip, sizeof(ip));
	printf("wifi: %s\n", a ? ip : "not connected");
	printf("link to RP2350: %s (up %lu, down %lu)\n", mnet_ppp_up() ? "up" : "down",
	       (unsigned long)s.ppp_ups, (unsigned long)s.ppp_downs);
	printf("forwarded-port packets: %lu allowed, %lu dropped; forwards applied %lu times\n",
	       (unsigned long)s.allowed, (unsigned long)s.dropped, (unsigned long)s.fwd_applied);
}

static void console_task(void *arg)
{
	static char line[CORE_LINE_MAX], out[512];
	usb_serial_jtag_driver_config_t uc = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();

	(void)arg;
	usb_serial_jtag_driver_install(&uc);
	usb_serial_jtag_vfs_use_driver();
	setvbuf(stdin, NULL, _IONBF, 0);
	printf("\nCUBIX K80 Wi-Fi module. Type help.\n");
	for (;;) {
		int rc;

		printf("> ");
		fflush(stdout);
		if (!fgets(line, sizeof(line), stdin)) {
			vTaskDelay(pdMS_TO_TICKS(100));
			continue;
		}
		if (!strncmp(line, "status", 6)) {
			print_status();
			continue;
		}
		rc = core_console(&edit, line, out, sizeof(out));
		fputs(out, stdout);
		if (rc == 1) {
			tcpip_callback(tcpip_apply_cfg, NULL);
			if (!strncmp(line, "wifi", 4))
				printf("the new network is used after save and reboot\n");
		}
		else if (rc == 2)
			printf(cfg_save(&edit) == ESP_OK ? "saved\n" : "error: save failed\n");
		else if (rc == 3)
			esp_restart();
	}
}

void app_main(void)
{
	esp_err_t e = nvs_flash_init();

	if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
		ESP_ERROR_CHECK(nvs_flash_erase());
		e = nvs_flash_init();
	}
	ESP_ERROR_CHECK(e);
	cfg_load(&live);
	edit = live;
	if (!live.n_allow)
		ESP_LOGW(TAG, "allow-list empty: HTTPS and SSH are not reachable from Wi-Fi");
	wifi_init();
	link_init();
	xTaskCreate(console_task, "console", 4096, NULL, 5, NULL);
}
