XBE_TITLE = XBDK\ sample\ -\ HTTPS
GEN_XISO = $(XBE_TITLE).iso
SRCS = $(CURDIR)/main.c $(CURDIR)/fetch.c
NXDK_DIR ?= $(CURDIR)/../..
NXDK_PACKAGES = libcurl driver-firmware jitterentropy sdl3

include $(NXDK_DIR)/Makefile
include $(CURDIR)/../https-trust.mk

$(OUTPUT_DIR)/default.xbe: $(OUTPUT_DIR)/libcurl-license.txt

$(OUTPUT_DIR)/libcurl-license.txt: $(XBOX_PACKAGE_PREFIX)/share/licenses/libcurl/COPYING | $(OUTPUT_DIR)
	cp "$<" "$@"
