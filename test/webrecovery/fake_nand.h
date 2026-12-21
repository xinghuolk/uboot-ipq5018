/* SPDX-License-Identifier: GPL-2.0+ */
#ifndef WR_FAKE_NAND_H
#define WR_FAKE_NAND_H

#include <wr_flash.h>

#define BLOCK 0x20000
enum fault { NONE, ERASE_FAIL, SHORT_WRITE, ECC_FAIL, MISMATCH };
struct event {
	char op;
	unsigned int off, len;
};
extern struct event events[100000];
extern unsigned int event_count, erase_calls, write_calls, fault_off;
extern enum fault fault;
extern int wr_fake_probe[1024];
extern unsigned char flash_data[1024 * BLOCK];
extern const struct wr_io wr_fake_io;
void wr_fake_reset(void);

#endif
