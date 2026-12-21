/* SPDX-License-Identifier: GPL-2.0+ */
#ifndef WR_UBI_H
#define WR_UBI_H
#include <ipq_webrecovery.h>
#define WR_KERNEL_CAP (6U << 20)
int wr_check_ubi(struct wr_view ubi, const char *config,
		 unsigned char *scratch, size_t capacity);
#endif
