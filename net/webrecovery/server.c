// SPDX-License-Identifier: GPL-2.0+
#include <common.h>
#include <console.h>
#include <net.h>
#include <watchdog.h>
#include <wr_board.h>
#include <wr_link.h>
#include "port.h"
#include <wr_debug.h>
#include "backend.h"

static struct wr_session session;
static struct wr_backend backend;

static void transmit(const unsigned char *frame, int len)
{
	if (len < ETHER_HDR_SIZE || len > PKTSIZE_ALIGN)
		return;
	memcpy(net_tx_packet, frame, len);
	if (len < 60) {
		memset(net_tx_packet + len, 0, 60 - len);
		len = 60;
	}
	wr_frame(net_tx_packet, len, 1);
	eth_send(net_tx_packet, len);
}

static void update_led(void)
{
	switch (session.phase) {
	case WR_UPLOAD:
		wr_led_set(WR_LED_UPLOAD);
		break;
	case WR_FLASH: /* Includes NAND readback verification. */
		wr_led_set(WR_LED_FAST);
		break;
	case WR_SUCCESS:
		wr_led_set(WR_LED_ON);
		break;
	default:
		wr_led_set(WR_LED_WEB);
	}
}

/* Called between CRC / NAND chunks too. Never recurse into wr_poll(). */
void wr_service(void)
{
	WATCHDOG_RESET();
	wr_port_tick(get_timer(0));
	eth_rx();
	wr_stats();
	update_led();
}

int wr_serve(unsigned char *buffer, unsigned char *scratch)
{
	struct wr_session *s = &session;
	unsigned char *mac;
	unsigned long finished = 0;
	unsigned int last = ~0U;
	int reboot = 0, from_env;

	wr_debug_init(getenv("wr_debug"));
	wr_enter(s, get_timer(0));
	memset(&backend, 0, sizeof(backend));
	backend.snapshot = wr_snapshot;
	backend.io = &wr_qpic_io;
	backend.scratch = scratch;
	s->buffer = buffer;
	s->work = wr_backend_work;
	s->ctx = &backend;
#ifndef CONFIG_IPQ5018_RECOVERY_WRITE
	s->readonly = 1;
#endif
	if (!wr_snapshot(&backend.board))
		snprintf(s->device, sizeof(s->device),
			 "IPQ5018 · %08x · NAND %u MiB · 2K/128K",
			 backend.board.machid, (unsigned int)(backend.board.capacity >> 20));
	else {
		strcpy(s->device, "IPQ5018 · Hardware or boot status unknown");
		s->readonly = 1;
	}
	if (backend.board.config_name[0])
		WR_LOG(1, "BOARD", "config=%.31s", backend.board.config_name);
	WR_LOG(1, "BOARD", "%s readonly=%d", s->device, s->readonly);
	/* GMAC needs net_rx_packets before it can arm RX DMA. */
	net_init();
	if (wr_wait_link(ipq5018_recovery_start) < 0)
		goto failed;
	mac = eth_get_ethaddr();
	if (!mac || !is_valid_ethaddr(mac)) {
		eth_halt();
		goto failed;
	}

	memcpy(net_ethaddr, mac, 6);
	from_env = wr_port_open(s, mac, getenv("ipaddr"), getenv("netmask"),
				transmit);
	WR_LOG(1, "HTTP", "%s %pM listening on %s:80", eth_get_dev()->name, mac, s->host);
	printf("Web recovery on %s at http://%s/ netmask %s (%s, %s)\n",
	       eth_get_dev()->name, s->host, s->netmask,
	       from_env ? "environment" : "fallback",
	       s->readonly ? "preview only" : "writes enabled");
	for (;;) {
		unsigned int current;

		wr_service();
		wr_poll(s, get_timer(0));
		update_led();
		current = s->phase * 100 + backend.stage;
		if (s->phase == WR_FLASH)
			current += 3 * backend.job.item + backend.job.phase;
		if (current != last) {
			WR_LOG(1, "STATE", "phase=%u %s %s", s->phase, s->operation, s->partition);
			if (*s->error)
				printf("[WR] %s\n", s->error);
			last = current;
		}
		if (s->phase == WR_SUCCESS) {
			if (!reboot) {
				finished = get_timer(0);
				reboot = 1;
				puts("Verified. Reboot in 5 s\n");
			}
			if (get_timer(finished) >= 5000)
				break;
		} else if (s->phase != WR_FLASH && s->phase != WR_RECHECK && ctrlc()) {
			break;
		}
	}
	wr_port_close();
	eth_halt();
	wr_debug = 0;
	if (reboot)
		do_reset(NULL, 0, 0, NULL);
	wr_led_set(WR_LED_OFF);
	return 0;
failed:
	wr_debug = 0;
	return -1;
}
