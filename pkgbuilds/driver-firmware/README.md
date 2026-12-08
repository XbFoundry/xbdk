# Driver firmware

Link the optional `driver-firmware` package and include `<driver-firmware.h>`
to provision the Xbox Wireless Adapter or RTL8761BU Bluetooth radio. The
package provides the shared downloader under GPL-3.0-or-later. Both radio
drivers can also load firmware files supplied locally.

Call `driver_firmware_is_current(target)` on the title thread to mount shared
storage and check the pinned release. For an RTL8761BU radio, use
`xbox_bt_gamepads_uses_rtl8761bu()` under the USB host lock to decide whether
to offer setup. Use `driver_firmware_release(target)` for the version,
download URL, and terms.

Call `driver_firmware_prepare(target, &callbacks)` on a worker owned by the
title, with networking and an entropy source configured. Install the
[shared XBDK CA bundle](../ca-certificates/README.md) once on the console.
Downloads require a valid certificate chain and hostname and return
`XBDK_FIRMWARE_TLS_ERROR` if the bundle cannot be loaded or TLS fails. The approval
callback runs before any download and indicates whether local files would be
replaced. The progress callback reports connecting, downloading, verifying,
extracting a CAB if applicable, and saving. Returning false cancels the job.
A current cached release works without networking or an approval callback.

Files keep their original names in `E:\xbdk\drivers` and can be reused by
other titles. The SDK validates downloads against pinned sizes and SHA-256
digests. A newer SDK can offer an update when its pin changes. Replug a
running adapter after installing a new release to load it into radio RAM.
The SDK downloads firmware on demand from the upstream sources.

The Bluetooth Gamepads sample offers **RB** (**Black** on an original Xbox
controller) for Realtek firmware when an
RTL8761BU is attached and its cached files need installing or updating.
The Xbox Wireless sample offers **Y** for the pinned Microsoft CAB.
