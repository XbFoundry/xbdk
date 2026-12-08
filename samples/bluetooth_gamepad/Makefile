XBE_TITLE = XBDK\ sample\ -\ Bluetooth\ Gamepads
GEN_XISO = $(XBE_TITLE).iso
SRCS = $(CURDIR)/main.c $(CURDIR)/../firmware-ui.c
NXDK_DIR ?= $(CURDIR)/../..
NXDK_PACKAGES = sdl3 driver-firmware jitterentropy

include $(NXDK_DIR)/Makefile
include $(CURDIR)/../https-trust.mk
