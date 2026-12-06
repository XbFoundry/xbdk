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

| Button | Output test |
| ------ | ----------- |
| South (A on Xbox, Cross on DualSense) | Body rumble |
| East (B on Xbox and Triton, Circle on DualSense) | Xbox impulse trigger rumble, DualSense adaptive trigger vibration while pulled, or toggle Triton trigger feedback |
| West (X on Xbox, Square on DualSense) | Cycle light bar color, toggle the Switch Pro Home LED, or change player LEDs |
| Back + West | Change player LEDs on controllers with both types of LED |
| North (Y on Xbox, Triangle on DualSense) | DualSense adaptive trigger resistance or Triton left trackpad pulse |

With Triton trigger feedback enabled, pulling either trigger to about 90% of
its travel pulses the matching grip motor. Release the trigger below about
80% travel to repeat the pulse. This test uses the analog trigger readings
independently of the raw click counts shown on screen.

DualSense effects clear after three seconds or when you switch controllers or
return to the launcher. Check reconnect, mixed original and modern pads, and
unplugging during output on physical hardware.

Bluetooth, the Xbox One/Series Wireless Adapter, controller audio and
audio-driven haptics, and NFC need separate implementations.
