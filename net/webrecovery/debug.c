// SPDX-License-Identifier: GPL-2.0+
#ifndef USE_HOSTCC
#include <common.h>
#endif
#include <wr_debug.h>

int wr_debug;
unsigned long wr_started;
static struct {
	unsigned long stats, frame, http;
	unsigned int packets[2], arp[2], echo[2], tcp[2], requests;
} trace;

void wr_debug_init(const char *value)
{
	wr_debug = value && *value >= '0' && *value <= '3' && !value[1] ?
		*value - '0' : 0;
	memset(&trace, 0, sizeof(trace));
	wr_started = trace.stats = get_timer(0);
	WR_LOG(1, "ETH", "debug=%d", wr_debug);
}

int wr_http_trace(void)
{
	if (!wr_debug || (trace.requests++ && get_timer(trace.http) < 1000))
		return 0;
	trace.http = get_timer(0);
	return 1;
}

/* TX counts submissions, not delivery. Never print payload or HTTP headers. */
void wr_frame(const unsigned char *p, int len, int tx)
{
	const char *dir = tx ? "TX" : "RX";
	unsigned int type;

	if (wr_debug < 2 || len < 14)
		return;
	type = (p[12] << 8) | p[13];
	if (wr_debug == 3 && ((!trace.packets[0] && !trace.packets[1]) ||
			      get_timer(trace.frame) >= 250)) {
		trace.frame = get_timer(0);
		WR_LOG(3, "FRAME", "%s ethertype=%04x len=%d", dir, type, len);
	}
	trace.packets[tx]++;
	if (type == 0x806 && len >= 42 && !p[20] && p[21] == 1 + tx) {
		if (!trace.arp[tx]++)
			WR_LOG(2, "ARP", "%s ARP %s", dir, tx ? "reply" : "request");
	} else if (type == 0x800 && len >= 42 && p[14] == 0x45) {
		if (p[23] == 1 && p[34] == (tx ? 0 : 8) && !trace.echo[tx]++)
			WR_LOG(2, "ICMP", "%s echo %s", dir, tx ? "reply" : "request");
		if (p[23] == 6 && len >= 54)
			trace.tcp[tx]++;
	}
}

void wr_stats(void)
{
	if (wr_debug < 2 || get_timer(trace.stats) < 5000)
		return;
	trace.stats = get_timer(0);
	WR_LOG(2, "NET", "RX=%u TX=%u ARP=%u/%u ICMP=%u/%u TCP=%u/%u",
	       trace.packets[0], trace.packets[1], trace.arp[0], trace.arp[1],
	       trace.echo[0], trace.echo[1], trace.tcp[0], trace.tcp[1]);
}
