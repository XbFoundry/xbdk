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
address, forgets a saved bond, and exposes the latest raw HID report per slot.

In **bluetooth_gamepad**, press **Y** on a working gamepad to scan. Put the new
gamepad into sync mode, choose it by name or Bluetooth address with the
D-pad, and press **A** to pair. Move a stick and check that the report count
increases. Press **X** to open the saved-device list and press **A** twice on a
device to forget it and disconnect it.

Titles using the SDK store Bluetooth Classic bonds in `E:\xbdk\bluetooth` by
the USB adapter's Bluetooth address. Use the same radio in another title to
reuse its bonds. The host tries saved addresses when the radio starts and
accepts reconnects from saved devices when they wake. Two snapshots retain
the last complete copy after an interrupted write. The sample shows
**Session only** if storage is unavailable.
Keep this directory private when sharing disk images or logs.
