# SDL

## Packages and Makefile modules

Install `sdl` for SDL3. Install `sdl_image` and `sdl_ttf` for the full
stack, including SDL3, libpng, libjpeg-turbo, zlib, and FreeType.

| Package     | Makefile module |
|-------------|-----------------|
| `sdl`       | `sdl3`          |
| `sdl_image` | `SDL3_image`    |
| `sdl_ttf`   | `SDL3_ttf`      |

Pass the modules you use through `NXDK_PACKAGES`. The `NXDK_SDL=y` Makefile
option selects `sdl3`. See the [SDL3 migration guide](https://wiki.libsdl.org/SDL3/README-migration)
when updating application code from SDL2.

## CMake

Configure your project with the installed XBDK toolchain and link the SDL
packages you use through their CMake targets.

```cmake
find_package(SDL3 CONFIG REQUIRED)
find_package(SDL3_image CONFIG REQUIRED)
find_package(SDL3_ttf CONFIG REQUIRED)
target_link_libraries(my_game PRIVATE SDL3::SDL3 SDL3_image::SDL3_image SDL3_ttf::SDL3_ttf)
```

The add-ons also provide the upstream pkg-config names `sdl3-image` and
`sdl3-ttf`.

## Xbox video and USB input

The Xbox video driver preserves an encoder mode selected with `XVideoSetMode`
when the SDL window requests the same dimensions. After changing the mode,
call `SDL_SetWindowSize` with the new dimensions to update SDL's window state.

Applications with their own USB keyboard and mouse driver can include
`<SDL3/SDL_xbox.h>` and call `SDL_SetXboxUSBInputCallbacks` on the main thread
before initializing SDL joystick or gamepad support. The first callback registers
the driver after USB and XID startup and before device enumeration. The second
drains reports on the main thread when SDL pumps events with video initialized.
Either callback is optional. Use `NXDK_USB_ENABLE_HID=y` if the application uses
xbdk's boot HID driver from the [USB package](../libusbohci/README.md).

## USB gamepads

The SDL3 package uses the original Xbox XID driver alongside SDL's HIDAPI
controller drivers. Xbox 360, Xbox One and Series, DualShock 4, DualSense,
Nintendo Switch Pro, and second-generation Steam Controller (Triton) can use
their native USB protocols where the device supports USB full speed. SDL also
has drivers for the Xbox 360 USB receiver and Steam Controller Puck. Support
for device and receiver revisions depends on hardware testing.

Use SDL's gamepad API for buttons, axes, motion, touchpads, LEDs and rumble.
Check each game's connected controller for the capabilities it uses. Send
DualSense adaptive trigger effects and Triton haptic reports through
`SDL_SendGamepadEffect()`. The
[Triton backport](https://github.com/libsdl-org/SDL/pull/16398) exposes the left
and right trigger clicks as raw joystick buttons 22 and 23 on SDL 3.4.20.
Stick touch remains on `MISC3` (left) and `MISC4` (right), and grip touch
remains on `MISC5` (left) and `MISC6` (right).

In the sample menu, open [`sdl_gamecontroller`](../../samples/sdl_gamecontroller/)
and press Start on the controller you want to inspect. Turn the controller to
check gyro axes, tilt it to check the accelerometer, and swipe the touchpads
to move the contact markers. The left and right Triton trigger-click counts
increase on each digital click and reset when you select another controller.

| Button                                           | Output test                                                                                                       |
| ------------------------------------------------ | ----------------------------------------------------------------------------------------------------------------- |
| South (A on Xbox, Cross on DualSense)            | Body rumble                                                                                                       |
| East (B on Xbox and Triton, Circle on DualSense) | Xbox impulse trigger rumble, DualSense adaptive trigger vibration while pulled, or toggle Triton trigger feedback |
| West (X on Xbox, Square on DualSense)            | Cycle light bar color, toggle the Switch Pro Home LED, or change player LEDs                                      |
| Back + West                                      | Change player LEDs on controllers with both types of LED                                                          |
| North (Y on Xbox, Triangle on DualSense)         | DualSense adaptive trigger resistance or Triton left trackpad pulse                                               |

With Triton trigger feedback enabled, pulling either trigger to about 90% of
its travel pulses the matching grip motor. Release the trigger below about
80% travel to repeat the pulse. This test uses the analog trigger readings
independently of the raw click counts shown on screen.

DualSense effects clear after three seconds or when you switch controllers or
return to the launcher. Check reconnect, mixed original and modern pads, and
unplugging during output on physical hardware.

## Wireless USB receivers

- **Xbox 360 Wireless Gaming Receiver for Windows.** Connect the receiver and
  press its connect button, then press the connect button on the Xbox 360
  controller. The official receiver uses USB VID/PID `045e:0719`.
- **Steam Controller Puck.** Use the factory-paired Puck, or pair the controller
  to it in Steam before moving the Puck to the Xbox. The controller's white LED
  indicates Puck mode. With the controller off, hold **Steam + A + R1** for the
  right Puck slot or **Steam + A + L1** for the left slot.

The `sdl_gamecontroller` sample displays **Wireless** for controllers on these
receivers. To check reconnect, start once with the controller already powered
on and once with it powered off. Turn the controller off and back on while the
receiver stays plugged in, then unplug and reconnect the receiver and verify
input and rumble again.

## Native wireless diagnostics

SDL opens the Bluetooth Classic host when initializing Xbox controller
input, including in applications that initialize gamepads without video.
Pair with `bluetooth_gamepad`, then launch another SDL title with the same
USB Bluetooth adapter. SDL uses its controller-specific drivers for Xbox
Wireless Controller, DualSense, DualShock 4, and Switch Pro over Classic HID.
Discovery uses the advertised device identity when present and recognizes
standard controller names and reports as a fallback. The drivers handle
buttons, axes, and device-specific reports such as rumble and battery level.
The Bluetooth sample can also display raw input reports. Bluetooth LE
gamepad input is still pending.

See the [tested USB Bluetooth adapters](../libusbohci/README.md#tested-usb-bluetooth-adapters)
for console results and firmware requirements.

Call `SDL_PrepareXboxBluetoothForTitleLaunch()` before switching XBEs to give
the controllers time to close the existing radio links. The sample launcher
and bundled samples already do this.

Set `SDL_HINT_XBOX_BLUETOOTH_GAMEPADS` to `"0"` before SDL initializes USB
when the application needs to control the USB radio itself. The `usb`
sample uses this option for its HCI diagnostics.

Open the `usb` sample to see the USB IDs and link speeds of attached devices.
A compatible Bluetooth USB adapter reports its HCI version, then runs a
Bluetooth Classic inquiry and a passive BLE scan as supported by the radio.
Put the controller in pairing mode before plugging in the adapter to include
it in the scan. The counts describe nearby Bluetooth responses and
advertisements. Pairing is a separate step.

For the slim Xbox One/Series Wireless Adapter (`045e:02fe`), extract
`FW_ACC_00U.bin` from the [Microsoft driver CAB](https://catalog.s.download.windowsupdate.com/c/msdownload/update/driver/drvs/2017/07/1cd6a87c-623f-4407-a52d-c31be49e925c_e19f60808bdcbfbd3c3df6be3e71ffc52e43261e.cab)
and place it in `E:\xbdk\drivers` or on the title's `D:\` drive. The
`xbox_wireless` sample can also download and install this file on the Xbox.
Unplug and reconnect the adapter, then check for a full-speed connection and
`Xbox Wireless firmware started`. The sample uploads firmware into adapter
RAM. The larger `045e:02e6` adapter uses a different firmware and needs its own
test.

For radio pairing and GIP input over the slim adapter, build the separate
[`xbox_wireless` sample](../xbox-wireless/README.md#test-on-an-original-xbox).

The bundled `usb` sample also probes Steam Puck HID slots. Open it, connect the
Puck, then power on the paired controller and press a button. The screen
reports how many slot interfaces SDL opened, the result of its feature write,
and the first packet length it received for each HID report ID. For example,
`42` and `47` are gamepad states and `40` and `41` are desktop reports.

Controller audio, audio-driven haptics, and NFC still need implementations.
