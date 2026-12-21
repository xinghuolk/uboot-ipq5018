# SPDX-License-Identifier: GPL-2.0+
BACKEND_SRCS = $(WEB)/backend.c $(FIT_SRCS) $(UBI_SRCS) $(PLAN_SRCS) $(FLASH_SRCS) board_fixture.c
PREVIEW_SRCS = preview_backend.c $(BACKEND_SRCS)
.PHONY: check-backend
check-backend: | build
	$(HTTP_CC) -o build/test_backend test_backend.c $(BACKEND_SRCS) $(FIXTURE_SRCS) $(WEB)/session.c $(LDLIBS)
	./build/test_backend
