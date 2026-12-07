# Build the original OHCI core and Xbox XID driver with the SDK configuration.
XBOX_USB := $(NXDK_DIR)/lib/usb/libusbohci_xbox
CLASSES := cdc hid msc uac uvc
CORE_SOURCES := $(addprefix $(USB_DIR)/src_core/,hub.c mem_alloc.c ohci.c support.c usb_core.c) \
                $(addprefix $(XBOX_USB)/,usbh_xbox.c xid_driver.c usb_xfer.c bthci.c btgamepad.c bt_bonds.c bt_rtl8761bu.c)
LIBRARIES := nxdk_usb.lib $(addprefix nxdk_usb_,$(addsuffix .lib,$(CLASSES)))

CPPFLAGS += -I$(USB_DIR)/inc -I$(XBOX_USB) -DUSBH_USE_EXTERNAL_CONFIG=\"usbh_config_xbox.h\"
vpath %.c $(sort $(dir $(CORE_SOURCES))) $(addprefix $(USB_DIR)/src_,$(CLASSES))

all: $(LIBRARIES)
.PHONY: all

nxdk_usb.lib: $(notdir $(CORE_SOURCES:.c=.obj))

define class_archive
nxdk_usb_$(1).lib: $(notdir $(patsubst %.c,%.obj,$(wildcard $(USB_DIR)/src_$(1)/*.c)))
endef
$(foreach class,$(CLASSES),$(eval $(call class_archive,$(class))))

$(LIBRARIES):
	llvm-lib "-out:$@" $^

%.obj: %.c
	nxdk-cc $(CPPFLAGS) $(CFLAGS) -c "$<" -o "$@"
