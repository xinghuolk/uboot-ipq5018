/* SPDX-License-Identifier: GPL-2.0+ */
#ifndef WR_BACKEND_H
#define WR_BACKEND_H
#include "http.h"
#include <wr_flash.h>
#include <wr_ubi.h>

struct wr_backend {
	int (*snapshot)(struct wr_board *);
	const struct wr_io *io;
	unsigned char *scratch;
	struct wr_board board;
	struct wr_image im;
	struct wr_plan plan;
	struct wr_job job;
	unsigned int upload_id, stage, crc, minimum_pebs;
};

int wr_backend_work(struct wr_session *s);
#endif
