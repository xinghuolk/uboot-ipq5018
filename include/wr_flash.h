/* SPDX-License-Identifier: GPL-2.0+ */
#ifndef WR_FLASH_H
#define WR_FLASH_H

#include <wr_plan.h>

struct wr_io {
	int (*probe)(unsigned long long off);
	int (*erase)(unsigned long long off);
	int (*write)(unsigned long long off, const void *buf, size_t len);
	int (*read)(unsigned long long off, void *buf, size_t len);
};

enum wr_block { WR_GOOD, WR_BAD, WR_IO_ERROR };
enum wr_job_phase { WR_JOB_ERASE, WR_JOB_WRITE, WR_JOB_VERIFY, WR_JOB_DONE };

struct wr_job {
	struct wr_plan plan;
	enum wr_job_phase phase;
	unsigned int item, block, page, source;
	unsigned int done, total;
	int error;
	const char *reason;
};

extern const struct wr_io wr_qpic_io;
enum wr_block wr_classify_qpic(int raw);
/* Pass only wr_make_plan output. Keep payloads immutable until completion. */
int wr_preflight(struct wr_plan *plan, const struct wr_io *io);
int wr_job_init(struct wr_job *job, const struct wr_plan *plan);
int wr_step(struct wr_job *job, const struct wr_io *io);

#endif
