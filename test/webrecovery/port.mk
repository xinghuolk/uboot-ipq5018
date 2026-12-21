# SPDX-License-Identifier: GPL-2.0+
.PHONY: check-port check-uip
check-port: check-uip
check-uip: build/index.inc
	$(HTTP_CC) -std=gnu89 -fno-strict-aliasing -o build/test_port test_port.c \
		$(HTTP_SRCS) $(WEB)/port.c $(WEB)/uip/uip.c $(WEB)/uip/uip_arp.c $(LDLIBS)
	./build/test_port
