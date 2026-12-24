/* SPDX-License-Identifier: GPL-2.0+ */
#ifndef WR_FIXTURE_H
#define WR_FIXTURE_H
#include <ipq_webrecovery.h>

/* Caller owns the returned allocation. */
struct wr_view fixture(const char *env_name);
unsigned int fixture_min_blocks(struct wr_view ubi);
#endif
