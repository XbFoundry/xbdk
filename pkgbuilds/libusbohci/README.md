# libusbohci

Install the `libusbohci` Xbox package for the USB host stack and Xbox
controller (XID) driver. Makefile projects can require it through
`NXDK_PACKAGES`. Installing `sdl` also installs it.

With the installed XBDK CMake toolchain, import the core library or the class
drivers you use. The class-driver targets link the core automatically.

```cmake
find_package(libusbohci CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE libusbohci::hid)
```

The core is available as `libusbohci::libusbohci` in CMake or as the
`libusbohci` pkg-config module. Select class drivers with the corresponding
CMake targets, Makefile options, or pkg-config modules.

| Makefile option          | CMake target       | pkg-config module |
|--------------------------|--------------------|-------------------|
| `NXDK_USB_ENABLE_CDC=y`  | `libusbohci::cdc`  | `libusbohci-cdc`  |
| `NXDK_USB_ENABLE_HID=y`  | `libusbohci::hid`  | `libusbohci-hid`  |
| `NXDK_USB_ENABLE_MSC=y`  | `libusbohci::msc`  | `libusbohci-msc`  |
| `NXDK_USB_ENABLE_UAC=y`  | `libusbohci::uac`  | `libusbohci-uac`  |
| `NXDK_USB_ENABLE_UVC=y`  | `libusbohci::uvc`  | `libusbohci-uvc`  |

The package builds the libraries with the SDK's USB configuration. Rebuild
the package when changing compile-time settings such as the USB memory pool
or the maximum number of XID devices.

## Bluetooth Classic gamepads

`btgamepad.h` provides a Bluetooth Classic HID host over one USB Bluetooth
radio. SDL starts and polls it automatically. Applications using the host
directly can register it after starting USB and poll it on the USB thread.
The API lists discovered candidates and saved bonds, pairs with a selected
address, forgets a saved bond, and exchanges HID input, output, and control
reports over an established link. The latest raw report is also available
per slot for diagnostics.

In **bluetooth_gamepad**, press **Y** on a working gamepad to scan. Put the new
gamepad into sync mode, choose it by name or Bluetooth address with the
D-pad, and press **A** to pair. Move a stick and check that the report count
increases. Press **X** to open the saved-device list. Press **Menu** to reconnect
the selected device using its saved bond, or press **A** twice to forget it.

Titles using the SDK store Bluetooth Classic bonds in `E:\xbdk\bluetooth` by
the USB adapter's Bluetooth address. Use the same radio in another title to
reuse its bonds. The host saves the controller identity with each bond.
Older bond files remain readable. Wake a paired DualSense or Switch Pro
with PS or Home to let it reconnect. The radio accepts pages from saved
devices and also periodically pages Xbox controllers. Two snapshots retain
the last complete copy after an interrupted write.
The sample shows **Session only** if storage is unavailable.

### Tested USB Bluetooth adapters

These results are from an original Xbox running the XBDK samples. USB IDs
are included where they were captured on the console.

| Adapter | USB VID:PID | Pairing | Reconnect | Caveat |
| ------- | ----------- | ------- | --------- | ------ |
| [Belkin F8T016 Mini Bluetooth Adapter](https://www.amazon.com/dp/B001E96JBK) | `050d:016a` | Works | Works | Tested with DualSense and Switch Pro. |
| [ASUS USB-BT500](https://www.amazon.com/dp/B08DFBNG7F) | `0b05:190e` | Works | Works with firmware | Pairing worked from ROM. Reconnect with DualSense and Switch Pro, including across XBEs, required the RTL8761BU firmware described below. |
| [Plugable USB-BT4LE](https://www.amazon.com/dp/B009ZIILLI) | Unrecorded | Unavailable in testing | Unavailable in testing | Plugable advertises Bluetooth Classic and LE. The cause of the console failure is unresolved. |
| [ASUS USB-BT400](https://www.amazon.com/dp/B00DJ83070) | Unrecorded | Unavailable in testing | Unavailable in testing | ASUS describes this as a dual-mode adapter. The cause of the console failure is unresolved. |

Bluetooth Classic support describes the radio's capabilities. XBDK also
needs to recognize its USB HCI interface. If **bluetooth_gamepad** stays on
**Connect a USB Bluetooth Classic adapter**, plug the adapter in while the
**usb** sample is open. Record whether it shows a USB VID:PID and a Bluetooth
HCI version. Those readouts distinguish USB enumeration from Bluetooth
driver initialization. [Plugable specifications](https://plugable.com/products/usb-bt4le)
· [ASUS USB-BT400 specifications](https://www.asus.com/sa-en/networking-iot-servers/wireless-adapters/all-series/usbbt400/)

### RTL8761BU firmware

When an RTL8761BU radio such as the ASUS USB-BT500 needs firmware, press
**RB** (**Black** on an original Xbox controller) on the Bluetooth Gamepads
input screen to download and install it.
Replug the adapter when prompted and look for **RTL8761BU firmware active**.
Applications can use the optional
[`driver-firmware` package](../driver-firmware/README.md) for this workflow.
For offline setup, use the original file names
[`rtl8761bu_fw.bin`](https://gitlab.com/kernel-firmware/linux-firmware/-/raw/20260221/rtl_bt/rtl8761bu_fw.bin)
and [`rtl8761bu_config.bin`](https://gitlab.com/kernel-firmware/linux-firmware/-/raw/20260221/rtl_bt/rtl8761bu_config.bin)
in `E:\xbdk\drivers`.
The driver loads the matching patch into adapter RAM before enabling
connections. Without the firmware file the radio runs from its built-in ROM.

### Reconnect capture

In **bluetooth_gamepad**, press **Menu** on the input screen to start or
stop a reconnect capture. The capture follows the adapter across XBDK
titles. `E:\xbdk\bluetooth\reconnect.log` contains the latest events and
`reconnect.prev.log` retains the previous segment after rollover. Share
the capture when diagnosing reconnect trouble. Keep the bond files private.
