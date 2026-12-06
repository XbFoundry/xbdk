#include <hal/debug.h>
#include <hal/video.h>
#include <windows.h>
#include "../quit.h"
#ifdef XBDK_SAMPLE_BUNDLE
#include <SDL3/SDL_xbox.h>
#endif
#include <usbh_lib.h>

void usbBluetoothInit(void);
void usbBluetoothPump(void);
void usbWirelessInit(void);
void usbWirelessPump(void);
#ifdef XBDK_SAMPLE_BUNDLE
void usbPuckChanged(const UDEV_T *device, bool connected);
void usbPuckPump(void);
#endif

/*
 * This demo will initialise the usb stack, detect events on the usb ports
 * and print the device PID and VID.
*/
void device_connection_callback(UDEV_T *udev, int status)
{
    const char *speed = "unknown";
    switch (udev->speed) {
    case SPEED_LOW:
        speed = "low";
        break;
    case SPEED_FULL:
        speed = "full";
        break;
    case SPEED_HIGH:
        speed = "high";
        break;
    }
    debugPrint("USB port %u: %04x:%04x connected (%s speed)\n", udev->port_num,
               udev->descriptor.idVendor, udev->descriptor.idProduct, speed);
#ifdef XBDK_SAMPLE_BUNDLE
    usbPuckChanged(udev, true);
#endif
}

void device_disconnect_callback(UDEV_T *udev, int status)
{
    debugPrint("Device disconnected on USB hub port %u (VID: %04x PID: %04x)\n", udev->port_num,
               udev->descriptor.idVendor,
               udev->descriptor.idProduct);
#ifdef XBDK_SAMPLE_BUNDLE
    usbPuckChanged(udev, false);
#endif
}

static void install_usb_callbacks(void)
{
    usbh_install_conn_callback(&device_connection_callback, &device_disconnect_callback);
    usbBluetoothInit();
    usbWirelessInit();
}

static void pump_usb_tests(void)
{
    usbBluetoothPump();
    usbWirelessPump();
}

int main(void)
{
    XVideoSetMode(640, 480, 32, REFRESH_DEFAULT);

#ifdef XBDK_SAMPLE_BUNDLE
    // SDL starts and polls the USB core when gamepad support is active.
    SDL_SetHint(SDL_HINT_XBOX_BLUETOOTH_GAMEPADS, "0");
    SDL_SetXboxUSBInputCallbacks(install_usb_callbacks, pump_usb_tests);
    SDL_SetMainReady();
    // Leave the Puck's HID handles available for raw reads in this sample.
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_STEAM, "0");
    if (!SDL_Init(SDL_INIT_GAMEPAD | SDL_INIT_VIDEO)) {
        debugPrint("SDL init failed: %s\n", SDL_GetError());
        sampleQuitDelay(3000);
        sampleReturnToLauncher();
        return 1;
    }
    SDL_SetGamepadEventsEnabled(false);
    SDL_SetJoystickEventsEnabled(false);
#else
    usbh_core_init();
    install_usb_callbacks();
#endif
    debugPrint("Plug and unplug USB devices to print the USB device VID and PID\n");

    while (1) {
#ifdef XBDK_SAMPLE_BUNDLE
        SDL_PumpEvents();
        usbPuckPump();
        sampleQuitDelay(16);
#else
        usbh_pooling_hubs();
        pump_usb_tests();
        Sleep(1);
#endif
    }

    //Never reached, but shown for clarity
    usbh_core_deinit();
    return 0;
}
