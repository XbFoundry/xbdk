# Xbox Wireless

The optional `xbox-wireless` package drives the slim Xbox One/Series Wireless
Adapter for Windows (`045e:02fe`) on the original Xbox. It starts the radio,
handles the adapter's sync button, exchanges GIP authentication with
controllers, and exposes buttons, sticks, triggers, and four rumble motors.
An application registers the driver using `xbox-wireless.h`, calls its poll
function on the USB host thread, and reads gamepad slots by index. Call
`xbox_wireless_stop()` before shutting down the USB host to turn off the adapter.

SDL titles can expose authenticated slots through `SDL_AttachVirtualJoystick()`.
Track each slot's `connection_id` and detach its virtual gamepad when the slot
disappears, loses authentication, or changes ID. Check the ID again under the
USB host lock before sending rumble, since a replacement controller can reuse
the same slot.

The package uses the portable radio and GIP core from
[Jacckii/Xbox360-Series-Controllers-Native](https://github.com/Jacckii/Xbox360-Series-Controllers-Native/tree/7e533d7cff16b92d5271cea645a52d5092070864/core),
which ports [xone](https://github.com/medusalix/xone). The package includes the
GPL and micro-ecc license files. The sample uses the SDK's jitter entropy
source for the controller handshake and OpenSSL for legacy RSA.

## Firmware

The original filename is `FW_ACC_00U.bin`. Place it in `E:\xbdk\drivers` to
share it between titles. The title's `D:\` drive is also searched. Earlier
installs using `xone_dongle_02fe.bin` continue to work.

Applications can link [`driver-firmware`](../driver-firmware/README.md) to
provision this adapter or an RTL8761BU radio through the same API. The
`xbox-wireless-firmware` compatibility API remains available alongside
`xbox-wireless`. Use `xbox_wireless_firmware_release()` for
the version, source URL, and terms link to show in the UI.
`xbox_wireless_firmware_is_current()` checks the local image.
`xbox_wireless_firmware_prepare()` uses the title's approval and progress
callbacks and runs on a worker with networking and entropy initialized by the
title. A title can cancel through the progress callback. After installing
missing firmware, call `xbox_wireless_retry_firmware()` on the USB polling
thread. Replug an adapter that was already running to load the updated image.

The SDK pins the tested Microsoft Update Catalog driver 1.0.46.1 for `045e:02fe`.
It downloads directly from Microsoft over HTTPS and checks the SHA-256 of both
the CAB and extracted firmware. Future SDK versions can change the pinned
version and hashes. Microsoft supplies the firmware, and its applicable terms
govern use. [Microsoft Update Catalog entry](https://www.catalog.update.microsoft.com/ScopedViewInline.aspx?updateid=513f853d-52a7-4659-84c0-5b1230b8ea86)
[Microsoft Terms of Use](https://www.microsoft.com/en-us/legal/terms-of-use)

## Test on an original Xbox

Install `xbox-wireless` and `jitterentropy` from a package repository built from
this checkout. Activate the SDK and run `make -C samples/xbox_wireless` to
build the standalone tester. The [full sample bundle](../../README.md#build-samples)
includes `xbox_wireless` in the launcher.

1. Launch the tester and connect the adapter. If asked, press **Y** on a wired
   gamepad to download the pinned release. For offline setup, extract
   `FW_ACC_00U.bin` and place it in `E:\xbdk\drivers` or next to the tester's
   `default.xbe`. [Microsoft driver CAB](https://catalog.s.download.windowsupdate.com/c/msdownload/update/driver/drvs/2017/07/1cd6a87c-623f-4407-a52d-c31be49e925c_e19f60808bdcbfbd3c3df6be3e71ffc52e43261e.cab)
2. When the screen says pairing is open, press Sync on the controller. The
   button on the adapter opens pairing again if it expires.
3. The tester shows **Pair reply sent** while it waits for the controller to
   associate. Look for an associated slot followed by **Authenticated** and an
   increasing report count. The tester selects a gamepad automatically when
   it is the only one ready. With multiple gamepads, press **View** on the one
   you want to show. The selection stays active until you switch or disconnect
   that gamepad. The **Share** readout shows `ON` while the button is held on a
   supported Series controller.
   **A** tests body rumble, **X** tests the left trigger motor, and **Y** tests
   the right trigger motor.

The tester uses one slim adapter and exposes the connected gamepad slots.
The larger `045e:02e6` adapter and accessories such as chatpads and headsets
are outside the current driver.
