// SPDX-License-Identifier: GPL-2.0+
#ifndef USE_HOSTCC
#include <common.h>
#include <console.h>
#include <watchdog.h>
#include <linux/mii.h>
#include <asm-generic/errno.h>
#endif
#include <wr_debug.h>
#include <wr_link.h>

#ifndef USE_HOSTCC
extern int ipq_mdio_read(int, int, unsigned short *);

/* Preserve the samples used by the link decision. Do not reread latched bits. */
static unsigned char states[2][32];

static void trace_phy(int (*read_phy)(int, int, unsigned short *), int addr,
		      int control, int status, int ready)
{
	unsigned int bus = read_phy == ipq_mdio_read;
	unsigned char state = ready < 0 ? 1 : ready ? 2 :
		(control & BMCR_RESET) ? 3 : (status & BMSR_LSTATUS) ? 4 : 5;
	static const char *const names[] = {"", "MDIO error", "ready",
					    "reset", "negotiating", "down"};

	if (!wr_debug || (unsigned int)addr >= 32 || states[bus][addr] == state)
		return;
	if (!states[bus][addr] && wr_debug >= 2 && ready >= 0) {
		int id1 = read_phy(addr, MII_PHYSID1, NULL);
		int id2 = read_phy(addr, MII_PHYSID2, NULL);

		WR_LOG(2, "PHY", "MDIO%u addr=%d ID=%04x:%04x", bus, addr, id1, id2);
	}
	states[bus][addr] = state;
	WR_LOG(1, "PHY", "MDIO%u addr=%d %s", bus, addr, names[state]);
	WR_LOG(2, "PHY", "BMCR=%04x BMSR=%04x result=%d", control, status, ready);
}
#endif

int wr_phy_ready(int (*read_phy)(int, int, unsigned short *), int addr)
{
	int control, status = 0, ret = 0, required = BMSR_LSTATUS;

	control = read_phy(addr, MII_BMCR, NULL);
	if (control < 0 || control == 0xffff)
		ret = control < 0 ? control : -EIO;
	if (ret || (control & BMCR_RESET))
		goto done;
	if (control & BMCR_ANENABLE)
		required |= BMSR_ANEGCOMPLETE;

	status = read_phy(addr, MII_BMSR, NULL);
	/* Link down is latched until the first read. */
	if (status >= 0 && !(status & BMSR_LSTATUS))
		status = read_phy(addr, MII_BMSR, NULL);
	if (status < 0 || status == 0xffff)
		ret = status < 0 ? status : -EIO;
	else
		ret = (status & required) == required;
done:
#ifndef USE_HOSTCC
	trace_phy(read_phy, addr, control, status, ret);
#endif
	return ret;
}

int wr_wait_link(int (*try_start)(void))
{
	int ret, waiting = 0;
#ifndef USE_HOSTCC
	unsigned long last = get_timer(0);

	memset(states, 0, sizeof(states));
#endif

	for (;;) {
		WATCHDOG_RESET();
		if (ctrlc())
			return -EINTR;
		ret = try_start();
		if (ret < 0) {
			printf("Recovery Ethernet error %d\n", ret);
			return ret;
		}
		if (ret)
			return 0;
		if (!waiting) {
			puts("Waiting for Ethernet link (Ctrl+C to exit)...\n");
			waiting = 1;
		}
#ifndef USE_HOSTCC
		if (get_timer(last) >= 5000) {
			WR_LOG(1, "PHY", "waiting for link");
			last = get_timer(0);
		}
#endif
		mdelay(100);
	}
}
