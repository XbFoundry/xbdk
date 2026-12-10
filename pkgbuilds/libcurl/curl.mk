# SPDX-License-Identifier: MIT

.DEFAULT_GOAL := libcurl.lib

include lib/Makefile.inc

objects := $(addprefix lib/,$(CSOURCES:.c=.obj))

libcurl.lib: $(objects)
	llvm-lib "-out:$@" $^

lib/%.obj: lib/%.c lib/curl_config.h
	nxdk-cc -O2 -U_WIN32 -UWIN32 -DHAVE_CONFIG_H -DBUILDING_LIBCURL -DCURL_STATICLIB \
	    -Iinclude -Ilib -I"$(XBOX_PACKAGE_PREFIX)/include" \
	    -I"$(XBOX_PACKAGE_PREFIX)/include/lwip" \
	    -c "$<" -o "$@"
