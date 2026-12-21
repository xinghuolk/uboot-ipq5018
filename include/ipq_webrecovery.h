/* SPDX-License-Identifier: GPL-2.0+ */
#ifndef IPQ_WEBRECOVERY_H
#define IPQ_WEBRECOVERY_H

#include <stddef.h>

#ifdef USE_HOSTCC
#define WR_SERVICE() ((void)0)
#else
void wr_service(void);
#define WR_SERVICE() wr_service()
#endif

unsigned int wr_crc32(const unsigned char *data, size_t len);

struct wr_view {
	const unsigned char *data;
	size_t len;
};

enum wr_kind { WR_APPS, WR_SINGLE };

struct wr_image {
	enum wr_kind kind;
	unsigned int count;
	struct wr_view script, ubi, sbl1, mibib, bootconfig, bootconfig1;
	struct wr_view tz, devcfg, ddr[4], uboot;
};

/* Exact-length, word-aligned FIT blobs. Views borrow the input buffer. */
int wr_check_fdt(struct wr_view file);
int wr_parse_fit(struct wr_view file, struct wr_image *out);

#endif
