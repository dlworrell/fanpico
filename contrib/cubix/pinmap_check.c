/* pinmap_check.c - host check of the 0400Z_K80 pin map (CUBIX K80, C14)

   SPDX-License-Identifier: GPL-3.0-or-later

   Includes the real board header and checks the rules the firmware and the
   RP2350-Zero impose. Run by run_tests.sh.
*/

#include <stdio.h>

#define ADC_TEMPERATURE_CHANNEL_NUM 8
#include "boards/0400Z_K80.h"

static int failures = 0;

static void fail(const char *msg, int pin)
{
	printf("FAIL  %s (GP%d)\n", msg, pin);
	failures++;
}

/* RP2350-Zero edge header: GP0-GP15 and GP26-GP29 (Waveshare schematic) */
static int on_header(int p) { return (p >= 0 && p <= 15) || (p >= 26 && p <= 29); }
static int pwm_slice(int p) { return (p >> 1) & 7; }

int main(void)
{
	struct { int pin; const char *name; } used[] = {
		{ FAN1_PWM_GEN_PIN, "Fan1 PWM" }, { FAN2_PWM_GEN_PIN, "Fan2 PWM" },
		{ FAN3_PWM_GEN_PIN, "Fan3 PWM" }, { FAN4_PWM_GEN_PIN, "Fan4 PWM" },
		{ FAN1_TACHO_READ_PIN, "Fan1 tach" }, { FAN2_TACHO_READ_PIN, "Fan2 tach" },
		{ FAN3_TACHO_READ_PIN, "Fan3 tach" }, { FAN4_TACHO_READ_PIN, "Fan4 tach" },
		{ SCK_PIN, "LCD SCK" }, { MOSI_PIN, "LCD MOSI" },
		{ DC_PIN, "LCD DC" }, { CS_PIN, "LCD CS" },
		{ ONEWIRE_PIN, "1-Wire bus 1" }, { ONEWIRE_PIN2, "1-Wire bus 2" },
		{ ONEWIRE_PIN3, "1-Wire bus 3" }, { ONEWIRE_PIN4, "1-Wire bus 4" },
		{ FAULT_LADDER_PIN, "fault ladder" },
		{ NETLINK_TX_PIN, "Wi-Fi link TX" }, { NETLINK_RX_PIN, "Wi-Fi link RX" },
		{ HEARTBEAT_PIN_RESERVED, "watchdog heartbeat out" },
	};
	int n = sizeof(used) / sizeof(used[0]);

	for (int i = 0; i < n; i++) {
		if (!on_header(used[i].pin))
			fail(used[i].name, used[i].pin);
		if (used[i].pin == 16)
			fail("GP16 is the on-board WS2812", used[i].pin);
		for (int j = i + 1; j < n; j++)
			if (used[i].pin == used[j].pin) {
				printf("FAIL  %s and %s share GP%d\n", used[i].name, used[j].name, used[i].pin);
				failures++;
			}
	}

	/* setup_pwm_outputs(): consecutive fans must share a PWM slice */
	if (pwm_slice(FAN1_PWM_GEN_PIN) != pwm_slice(FAN2_PWM_GEN_PIN))
		fail("Fan1/Fan2 PWM not on one slice", FAN2_PWM_GEN_PIN);
	if (pwm_slice(FAN3_PWM_GEN_PIN) != pwm_slice(FAN4_PWM_GEN_PIN))
		fail("Fan3/Fan4 PWM not on one slice", FAN4_PWM_GEN_PIN);

	/* bb_spi_lcd hard-codes spi0: SCK must be an SPI0 SCK pin, MOSI an SPI0 TX pin */
	if (!(SCK_PIN == 2 || SCK_PIN == 6 || SCK_PIN == 18 || SCK_PIN == 22))
		fail("LCD SCK is not an SPI0 SCK pin", SCK_PIN);
	if (!(MOSI_PIN == 3 || MOSI_PIN == 7 || MOSI_PIN == 19 || MOSI_PIN == 23))
		fail("LCD MOSI is not an SPI0 TX pin", MOSI_PIN);

	/* the fault ladder needs an ADC pin: GP26-29 are ADC0-3 */
	if (FAULT_LADDER_PIN - 26 != FAULT_LADDER_ADC)
		fail("fault ladder pin and ADC channel disagree", FAULT_LADDER_PIN);

	/* C18: the Wi-Fi link uses UART0 (function 2). On the RP2350, UART0 TX
	 * is on GP0/12/16/28 and RX on GP1/13/17/29. */
	if (NETLINK_UART != 0 ||
	    !(NETLINK_TX_PIN == 0 || NETLINK_TX_PIN == 12 || NETLINK_TX_PIN == 16 || NETLINK_TX_PIN == 28) ||
	    !(NETLINK_RX_PIN == 1 || NETLINK_RX_PIN == 13 || NETLINK_RX_PIN == 17 || NETLINK_RX_PIN == 29))
		fail("Wi-Fi link pins are not a UART0 TX/RX pair", NETLINK_TX_PIN);

	if (HEARTBEAT_PIN_RESERVED != 26)
		fail("Rev B watchdog WDI must use GP26", HEARTBEAT_PIN_RESERVED);

	if (ONEWIRE_BUS_COUNT != 4) {
		printf("FAIL  expected one 1-Wire bus per card (4)\n");
		failures++;
	}

	if (FAN_COUNT != 4 || MBFAN_COUNT != 0 || TACHO_READ_MULTIPLEX != 0) {
		printf("FAIL  expected 4 fans, 0 motherboard inputs, direct tach\n");
		failures++;
	}

	printf("pin map: %d pins checked, %s (%d failure%s)\n", n,
	       failures ? "FAILED" : "all passed", failures, failures == 1 ? "" : "s");
	return failures ? 1 : 0;
}
