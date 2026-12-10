XBE_TITLE = XBDK\ sample\ -\ HTTPS
GEN_XISO = $(XBE_TITLE).iso
SRCS = $(CURDIR)/main.c $(CURDIR)/fetch.c
NXDK_DIR ?= $(CURDIR)/../..
NXDK_PACKAGES = ca-certificates-update libcurl driver-firmware jitterentropy sdl3

include $(NXDK_DIR)/Makefile

$(OUTPUT_DIR)/default.xbe: $(OUTPUT_DIR)/libcurl-license.txt $(OUTPUT_DIR)/ca-certificates-MPL-2.0.txt

$(OUTPUT_DIR)/libcurl-license.txt: $(XBOX_PACKAGE_PREFIX)/share/licenses/libcurl/COPYING | $(OUTPUT_DIR)
	cp "$<" "$@"

$(OUTPUT_DIR)/ca-certificates-MPL-2.0.txt: $(XBOX_PACKAGE_PREFIX)/share/licenses/ca-certificates-update/MPL-2.0.txt | $(OUTPUT_DIR)
	cp "$<" "$@"
