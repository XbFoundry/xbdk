XBE_TITLE = XBDK\ sample\ -\ Xbox\ Wireless
GEN_XISO = $(XBE_TITLE).iso
SRCS = $(CURDIR)/main.c $(CURDIR)/../firmware-ui.c
NXDK_DIR ?= $(CURDIR)/../..
NXDK_PACKAGES = xbox-wireless xbox-wireless-firmware jitterentropy
NXDK_SDL = y

include $(NXDK_DIR)/Makefile
include $(CURDIR)/../https-trust.mk
