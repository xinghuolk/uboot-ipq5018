/* SPDX-License-Identifier: GPL-2.0+ */
#ifndef WR_BOARD_H
#define WR_BOARD_H

#include <wr_plan.h>

int wr_appsbl_index(const void *page);
int wr_snapshot(struct wr_board *out);
int wr_serve(unsigned char *buffer, unsigned char *scratch);
enum wr_led_mode {
	WR_LED_OFF, WR_LED_ON, WR_LED_FAST = 100, WR_LED_UPLOAD = 250, WR_LED_WEB = 500
};
void wr_led_set(enum wr_led_mode mode);
enum wr_button_state { WR_RELEASED, WR_HOLDING, WR_TRIGGERED };
void wr_button_init(void);
enum wr_button_state wr_button_poll(void);
void wr_button_enter(void);

#endif
