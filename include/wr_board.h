/* SPDX-License-Identifier: GPL-2.0+ */
#ifndef WR_BOARD_H
#define WR_BOARD_H

#include <wr_plan.h>

int wr_snapshot(struct wr_board *out);
int wr_serve(unsigned char *buffer, unsigned char *scratch);
int wr_button_entry(void);

#endif
