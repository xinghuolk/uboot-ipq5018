# SPDX-License-Identifier: GPL-2.0+
WEB := $(ROOT)/net/webrecovery
HTTP_SRCS := $(WEB)/session.c $(WEB)/http.c
HTTP_CC = $(CC) $(CPPFLAGS) $(CFLAGS) -I$(WEB) -Ibuild
.PHONY: check-http check-session preview
build/index.inc: $(WEB)/index.html | build
	od -An -v -tu1 $< | awk '{for(i=1;i<=NF;i++) print $$i ","}' > $@

check-session: | build
	$(HTTP_CC) -o build/test_session test_session.c $(WEB)/session.c $(LDLIBS)
	./build/test_session

check-http: build/index.inc
	$(HTTP_CC) -o build/test_http test_http.c $(HTTP_SRCS) $(LDLIBS)
	./build/test_http

build/preview: build/index.inc FORCE
	$(HTTP_CC) -o build/preview preview.c $(HTTP_SRCS) $(PREVIEW_SRCS) $(LDLIBS)
.PHONY: FORCE
FORCE:
preview: build/preview
	./build/preview

.PHONY: check-browser
check-browser: build/preview
	node test_cancel.js
	node test_browser.cjs
