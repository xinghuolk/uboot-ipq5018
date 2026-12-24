/* SPDX-License-Identifier: GPL-2.0+ */
#ifndef WR_DEBUG_H
#define WR_DEBUG_H
#if defined(CONFIG_IPQ5018_WEB_RECOVERY) || defined(WR_DEBUG_TEST)
extern int wr_debug;
extern unsigned long wr_started;
void wr_debug_init(const char *value);
void wr_frame(const unsigned char *frame, int len, int tx);
void wr_stats(void);
int wr_http_trace(void);
#define WR_LOG(level, tag, fmt, ...) do { \
	if (wr_debug >= (level)) \
		printf("[WR][%s] +%lums " fmt "\n", tag, get_timer(wr_started), ##__VA_ARGS__); \
} while (0)
#else
#define WR_LOG(...) do {} while (0)
#define wr_frame(...) do {} while (0)
#define wr_http_trace() 0
#endif
#endif
