/* SPDX-License-Identifier: GPL-2.0+ */
#ifndef WR_LINK_H
#define WR_LINK_H

/* Probes return 1 for ready, 0 for pending, or a negative hardware error. */
int wr_phy_ready(int (*read_phy)(int, int, unsigned short *), int addr);
int wr_wait_link(int (*try_start)(void));
int ipq5018_recovery_start(void);

#endif
