// SPDX-License-Identifier: GPL-2.0+
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <linux/mii.h>

static int ticks, starts, watchdog, stop, fault, reads, forced;
static int read_phy(int addr, int reg, unsigned short *data)
{
	if (fault)
		return fault;
	if (reg == MII_BMCR)
		return forced ? 0 : BMCR_ANENABLE;
	assert(reg == MII_BMSR);
	reads++;
	if (ticks < 600 || reads == 1)
		return 0;
	return BMSR_LSTATUS | (ticks > 600 ? BMSR_ANEGCOMPLETE : 0);
}

static void mdelay(int ms)
{
	assert(ms == 100 && ++ticks < 700);
}
#define WATCHDOG_RESET() (++watchdog)
#define ctrlc() (ticks == stop)

#include "../../net/webrecovery/link.c"

static int try_start(void)
{
	int ret = wr_phy_ready(read_phy, 1);

	if (ret <= 0)
		return ret;
	return ++starts > 1;
}

int main(void)
{
	stop = -1;
	assert(!wr_wait_link(try_start));
	assert(ticks == 602 && starts == 2 && watchdog >= ticks);
	ticks = 600;
	reads = 0;
	forced = 1;
	assert(wr_phy_ready(read_phy, 1) == 1 && reads == 2);
	forced = 0;
	stop = 601;
	assert(wr_wait_link(try_start) == -EINTR);
	stop = -1;
	fault = 0xffff;
	assert(wr_wait_link(try_start) == -EIO);
	fault = -ETIMEDOUT;
	assert(wr_wait_link(try_start) == -ETIMEDOUT);
	puts("Recovery link tests passed");
}
