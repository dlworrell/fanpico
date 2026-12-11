/* netlink_rp2.c
   CUBIX K80 (C18): RP2350 side of the link to the Wi-Fi module.
   UART byte transport for netlink_ppp.c, plus the lwIP NO_SYS time hooks.

   SPDX-License-Identifier: GPL-3.0-or-later

   - UART NETLINK_UART at NETLINK_BAUD, 8N1, no flow control (the
     RP2350-Zero header has no free CTS/RTS pins).
   - RX: interrupt-fed ring of NETLINK_RX_RING bytes. If the core0 loop
     stalls long enough to fill it, bytes are dropped and counted; PPP
     discards the damaged frame and TCP resends it.
   - TX: interrupt-drained ring of NETLINK_TX_RING bytes, so lwIP never
     waits on the wire. A frame that does not fit is dropped and counted;
     again TCP resends.
   - All lwIP calls stay on core0 (netlink_poll()); the interrupt handler
     touches only the rings.
*/

#include "pico/stdlib.h"
#include "hardware/uart.h"
#include "hardware/irq.h"
#include "hardware/sync.h"
#include "pico/mutex.h"

#include "lwip/sys.h"

#include "fanpico.h"
#include "netlink_port.h"

#if NETLINK_PPP

#ifndef NETLINK_RX_RING
#define NETLINK_RX_RING 8192    /* about 180 ms at 460800 baud */
#endif
#ifndef NETLINK_TX_RING
#define NETLINK_TX_RING 4096
#endif
#if (NETLINK_RX_RING & (NETLINK_RX_RING - 1)) || (NETLINK_TX_RING & (NETLINK_TX_RING - 1))
#error "netlink ring sizes must be powers of two"
#endif

#define NL_UART  UART_INSTANCE(NETLINK_UART)
#define NL_IRQ   UART_IRQ_NUM(NL_UART)

static uint8_t rx_ring[NETLINK_RX_RING];
static uint8_t tx_ring[NETLINK_TX_RING];
static volatile uint32_t rx_head, rx_tail;   /* head: IRQ writes; tail: loop reads */
static volatile uint32_t tx_head, tx_tail;   /* head: loop writes; tail: IRQ reads */
static volatile uint32_t rx_overruns;        /* ring full, or UART FIFO overrun */
static uint32_t tx_drops;

/* lwIP lock: recursive, so lwIP callbacks running inside netlink_poll()
 * can call code that takes it again. Core1 code that logs to syslog waits
 * here while core0 is inside lwIP, as it waits on the radio driver's lock
 * in the Pico W builds. */
auto_init_recursive_mutex(lwip_mutex);

void netlink_lwip_lock(void)
{
	recursive_mutex_enter_blocking(&lwip_mutex);
}

void netlink_lwip_unlock(void)
{
	recursive_mutex_exit(&lwip_mutex);
}


/* lwIP NO_SYS hooks (the SDK's pico_lwip_nosys needs async_context,
 * which this firmware does not use). */
u32_t sys_now(void)
{
	return to_ms_since_boot(get_absolute_time());
}

u32_t sys_jiffies(void)
{
	return time_us_32();
}


/* Move bytes from the TX ring into the UART FIFO. Called from the IRQ,
 * and from netlink_port_write() with interrupts off. */
static void tx_fill(void)
{
	uart_hw_t *hw = uart_get_hw(NL_UART);

	while (tx_tail != tx_head && !(hw->fr & UART_UARTFR_TXFF_BITS)) {
		hw->dr = tx_ring[tx_tail & (NETLINK_TX_RING - 1)];
		tx_tail++;
	}
	uart_set_irqs_enabled(NL_UART, true, tx_tail != tx_head);
}

static void netlink_uart_irq(void)
{
	uart_hw_t *hw = uart_get_hw(NL_UART);

	while (!(hw->fr & UART_UARTFR_RXFE_BITS)) {
		uint32_t d = hw->dr;
		if (d & UART_UARTDR_OE_BITS)
			rx_overruns++;
		if (rx_head - rx_tail >= NETLINK_RX_RING) {
			rx_overruns++;
			continue;
		}
		rx_ring[rx_head & (NETLINK_RX_RING - 1)] = (uint8_t)d;
		rx_head++;
	}
	tx_fill();
}

void netlink_port_init(void)
{
	uart_init(NL_UART, NETLINK_BAUD);
	gpio_set_function(NETLINK_TX_PIN, UART_FUNCSEL_NUM(NL_UART, NETLINK_TX_PIN));
	gpio_set_function(NETLINK_RX_PIN, UART_FUNCSEL_NUM(NL_UART, NETLINK_RX_PIN));
	gpio_pull_up(NETLINK_RX_PIN);   /* idle-high if the module is unplugged */
	uart_set_hw_flow(NL_UART, false, false);
	uart_set_format(NL_UART, 8, 1, UART_PARITY_NONE);
	uart_set_fifo_enabled(NL_UART, true);

	irq_set_exclusive_handler(NL_IRQ, netlink_uart_irq);
	irq_set_enabled(NL_IRQ, true);
	uart_set_irqs_enabled(NL_UART, true, false);
	log_msg(LOG_NOTICE, "netlink: UART%d at %u baud (TX GP%d, RX GP%d)",
		NETLINK_UART, NETLINK_BAUD, NETLINK_TX_PIN, NETLINK_RX_PIN);
}

int netlink_port_read(uint8_t *buf, int len)
{
	int n = 0;

	while (n < len && rx_tail != rx_head) {
		buf[n++] = rx_ring[rx_tail & (NETLINK_RX_RING - 1)];
		rx_tail++;
	}
	return n;
}

void netlink_port_write(const uint8_t *buf, int len)
{
	uint32_t irq = save_and_disable_interrupts();

	if ((uint32_t)len > NETLINK_TX_RING - (tx_head - tx_tail)) {
		tx_drops++;      /* whole frame or nothing: a partial frame is junk */
	} else {
		for (int i = 0; i < len; i++)
			tx_ring[(tx_head + i) & (NETLINK_TX_RING - 1)] = buf[i];
		tx_head += len;
		tx_fill();
	}
	restore_interrupts(irq);
}

uint32_t netlink_port_overruns(void)
{
	return rx_overruns + tx_drops;
}

#endif /* NETLINK_PPP */
