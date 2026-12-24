// SPDX-License-Identifier: GPL-2.0+
#include <stdio.h>
#include <string.h>
#include <assert.h>
static unsigned long now;
#define get_timer(t) (now - (t))
#define WR_DEBUG_TEST
#include "../../net/webrecovery/debug.c"

int main(void)
{
	unsigned char frame[42] = { [12]=8, [13]=6, [21]=1 };
	int i;

	wr_debug_init(NULL);
	assert(!wr_debug);
	wr_debug_init("2a");
	assert(!wr_debug);
	wr_debug_init("4");
	assert(!wr_debug);
	wr_debug_init("3");
	assert(wr_debug == 3);
	for (i = 0; i < 100; i++)
		wr_frame(frame, sizeof(frame), 0);
	now = 5000;
	wr_stats();
	wr_frame(frame, sizeof(frame), 0);
	wr_debug_init("0");
	wr_frame(frame, sizeof(frame), 0);
	return 0;
}
