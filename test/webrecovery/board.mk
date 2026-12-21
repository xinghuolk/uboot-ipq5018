# SPDX-License-Identifier: GPL-2.0+
.PHONY: check check-button
check-button: | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -o build/test_board test_board.c
	./build/test_board
check-port: check-button
check: check-fit check-ubi check-plan check-flash check-http check-session check-port check-backend
