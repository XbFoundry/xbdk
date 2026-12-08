// SPDX-License-Identifier: MIT
#include <btgamepad.h>
#include <hal/video.h>
#include <nxdk/entropy.h>
#include <nxdk/jitterentropy.h>
#include <pbkit/pbkit.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

#include "../firmware-ui.h"
#include "../gamepads.h"
#include "../quit.h"
#include <SDL3/SDL_xbox.h>

enum { LEFT_MARGIN = 5,
       DEVICES_PER_PAGE = 6,
       FIRST_REPORT_ROW = 6,
       FIRMWARE_ROW = FIRST_REPORT_ROW + XBOX_BT_GAMEPAD_SLOTS };

typedef enum Page {
    REPORTS,
    DISCOVERED,
    SAVED,
} Page;

static Page page;
static unsigned selected;
static bool confirm_forget;
static XboxBluetoothDevice forget_device;
static bool reconnect_requested;
static XboxBluetoothDevice reconnect_device;
static const char *notice;
static bool firmware_download_available;

static bool offer_firmware(void)
{
    return firmware_download_available && xbox_bt_gamepads_uses_rtl8761bu() && firmwareUiNeedsDownload();
}

static const char *status_text(XboxBluetoothStatus status)
{
    switch (status) {
    case XBOX_BT_NO_ADAPTER:
        return "Connect a USB Bluetooth Classic adapter";
    case XBOX_BT_STARTING:
        return "Starting the Bluetooth radio";
    case XBOX_BT_READY:
        return "Radio ready. Saved gamepads can reconnect.";
    case XBOX_BT_DISCOVERING:
        return "Scanning. Put your gamepad in sync mode.";
    case XBOX_BT_PAIRING:
        return "Connecting to the selected gamepad...";
    case XBOX_BT_FAILED:
        return "Bluetooth failed. Replug the USB adapter.";
    }
    return "";
}

static void change_page(Page next)
{
    page = next;
    selected = 0;
    confirm_forget = false;
    notice = NULL;
}

static unsigned device_count(void)
{
    return page == SAVED ? xbox_bt_gamepads_bonds() : xbox_bt_gamepads_candidates();
}

static bool read_device(unsigned index, XboxBluetoothDevice *device)
{
    return page == SAVED ? xbox_bt_gamepads_bond(index, device) : xbox_bt_gamepads_candidate(index, device);
}

static const char *saved_connection_text(const XboxBluetoothDevice *device)
{
    const bool requested = reconnect_requested && !memcmp(device->address, reconnect_device.address, sizeof(device->address));
    switch (xbox_bt_gamepads_connection_state(device->address)) {
    case XBOX_BT_CONNECTION_OFFLINE:
        return requested ? "Reconnect ended. Device offline." : "Device offline.";
    case XBOX_BT_CONNECTION_QUEUED:
        return "Reconnect queued.";
    case XBOX_BT_CONNECTION_PAGING:
        return "Waiting for a Bluetooth page reply.";
    case XBOX_BT_CONNECTION_SECURING:
        return "Securing the Bluetooth link.";
    case XBOX_BT_CONNECTION_OPENING_HID:
        return "Opening gamepad channels.";
    case XBOX_BT_CONNECTION_CONNECTED:
        if (requested) {
            reconnect_requested = false;
        }
        return "Gamepad connected.";
    }
    return "";
}

static void confirm_selection(void)
{
    XboxBluetoothDevice device;
    if (!read_device(selected, &device)) {
        return;
    }
    if (page == DISCOVERED) {
        if (xbox_bt_gamepads_pair(device.address)) {
            change_page(REPORTS);
        } else {
            notice = "Could not connect. Wait or scan again.";
        }
    } else if (confirm_forget && !memcmp(device.address, forget_device.address, sizeof(device.address))) {
        notice = xbox_bt_gamepads_unpair(device.address) ? "Device forgotten." : "Could not forget device.";
        confirm_forget = false;
    } else {
        forget_device = device;
        confirm_forget = true;
        notice = "Press A again to forget. B cancels.";
    }
}

static void check_buttons(void)
{
    static const SDL_GamepadButton buttons[] = {
        SDL_GAMEPAD_BUTTON_NORTH,
        SDL_GAMEPAD_BUTTON_WEST,
        SDL_GAMEPAD_BUTTON_EAST,
        SDL_GAMEPAD_BUTTON_SOUTH,
        SDL_GAMEPAD_BUTTON_DPAD_UP,
        SDL_GAMEPAD_BUTTON_DPAD_DOWN,
        SDL_GAMEPAD_BUTTON_START,
        SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
    };
    enum { SCAN = 1,
           SAVED_OR_NEARBY = 2,
           BACK = 4,
           ACCEPT = 8,
           UP = 16,
           DOWN = 32,
           MENU = 64,
           DOWNLOAD = 128 };
    static unsigned previous;
    unsigned pressed = 0;
    const SampleGamepads *gamepads = sampleGamepads();
    for (size_t i = 0; i < gamepads->count; ++i) {
        for (unsigned button = 0; button < SDL_arraysize(buttons); ++button) {
            if (SDL_GetGamepadButton(gamepads->pads[i], buttons[button])) {
                pressed |= 1u << button;
            }
        }
    }
    const unsigned down = pressed & ~previous;
    previous = pressed;

    SDL_LockXboxUSBInput();
    const bool start_download = page == REPORTS && (down & DOWNLOAD) && offer_firmware();
    if (down & SCAN) {
        xbox_bt_gamepads_cancel_scan();
        if (xbox_bt_gamepads_scan()) {
            change_page(DISCOVERED);
        }
    } else if (down & SAVED_OR_NEARBY) {
        xbox_bt_gamepads_cancel_scan();
        change_page(page == SAVED ? DISCOVERED : SAVED);
    } else if (down & BACK) {
        if (confirm_forget) {
            confirm_forget = false;
            notice = NULL;
        } else {
            xbox_bt_gamepads_cancel_scan();
            change_page(REPORTS);
        }
    } else if (page == REPORTS && (down & MENU)) {
        const bool enable = !xbox_bt_gamepads_trace_enabled();
        notice = xbox_bt_gamepads_set_trace(enable) ? NULL : "Could not change Bluetooth logging.";
    } else if (page != REPORTS) {
        const unsigned count = device_count();
        if (count) {
            if (selected >= count) {
                selected = count - 1;
            }
            if (down & (UP | DOWN)) {
                selected = (selected + ((down & UP) ? count - 1 : 1)) % count;
                confirm_forget = false;
                notice = NULL;
            }
            if (down & ACCEPT) {
                confirm_selection();
            } else if (page == SAVED && (down & MENU)) {
                XboxBluetoothDevice device;
                if (read_device(selected, &device) && xbox_bt_gamepads_reconnect(device.address)) {
                    reconnect_device = device;
                    reconnect_requested = true;
                    confirm_forget = false;
                    notice = NULL;
                } else {
                    notice = "Could not start reconnect.";
                }
            }
        }
    }
    SDL_UnlockXboxUSBInput();
    if (start_download) {
        firmwareUiStart();
    }
}

static void show_devices(void)
{
    const unsigned count = device_count();
    pb_printat(4, LEFT_MARGIN, "%s (%u)", page == SAVED ? "Saved devices" : "Nearby devices", count);
    pb_printat(5, LEFT_MARGIN, "%s", page == SAVED ? "A forgets. X shows nearby. B goes back." : "A pairs. X shows saved. B goes back.");
    if (notice) {
        pb_printat(6, LEFT_MARGIN, "%s", notice);
    }
    if (page == SAVED) {
        pb_printat(7, LEFT_MARGIN, "Menu reconnects the selected device.");
    }
    if (!count) {
        pb_printat(8, LEFT_MARGIN, "%s", page == SAVED ? "No saved devices." : "No devices found. Y starts a scan.");
        return;
    }
    const unsigned current = selected < count ? selected : count - 1;
    if (!notice) {
        XboxBluetoothDevice device;
        if (read_device(current, &device)) {
            if (page == SAVED) {
                pb_printat(6, LEFT_MARGIN, "%s", saved_connection_text(&device));
            } else if (strlen(device.name) > 19) {
                pb_printat(6, LEFT_MARGIN, "%.38s", device.name);
            }
        }
    }
    const unsigned first = current / DEVICES_PER_PAGE * DEVICES_PER_PAGE;
    for (unsigned i = first; i < count && i - first < DEVICES_PER_PAGE; ++i) {
        XboxBluetoothDevice device;
        if (read_device(i, &device)) {
            const uint8_t *address = device.address;
            pb_printat(8 + i - first, LEFT_MARGIN, "%c %-19.19s %02x:%02x:%02x:%02x:%02x:%02x",
                       i == current ? '>' : ' ', device.name[0] ? device.name : "Bluetooth gamepad",
                       address[5], address[4], address[3], address[2], address[1], address[0]);
        }
    }
    pb_printat(14, LEFT_MARGIN, "D-pad selects. Y scans. Device %u of %u", current + 1, count);
}

static void show_gamepads(void)
{
    pb_printat(4, LEFT_MARGIN, "Y scans for gamepads. X shows saved.");
    const int firmware_rows = firmwareUiDraw(offer_firmware(), "RB/Black downloads Realtek firmware",
                                             FIRMWARE_ROW, LEFT_MARGIN);
    if (firmware_rows && notice) {
        pb_printat(5, LEFT_MARGIN, "%s", notice);
    } else {
        pb_printat(5, LEFT_MARGIN, "Bonds %u   %s", xbox_bt_gamepads_bonds(),
                   xbox_bt_gamepads_bonds_persistent() ? "E:\\xbdk\\bluetooth" : "Session only");
    }
    if (!firmware_rows) {
        const char *logging = xbox_bt_gamepads_trace_enabled() ? "Logging reconnects. Menu stops."
                                                               : "Menu starts reconnect logging.";
        pb_printat(14, LEFT_MARGIN, "%s", notice ? notice : logging);
    }
    const int last_row = firmware_rows ? FIRMWARE_ROW : 14;
    XboxBluetoothGamepad pads[XBOX_BT_GAMEPAD_SLOTS];
    bool connected[XBOX_BT_GAMEPAD_SLOTS];
    int detail_rows = last_row - FIRST_REPORT_ROW;
    for (unsigned slot = 0; slot < XBOX_BT_GAMEPAD_SLOTS; ++slot) {
        connected[slot] = xbox_bt_gamepads_read(slot, &pads[slot]);
        detail_rows -= connected[slot];
    }
    int row = FIRST_REPORT_ROW;
    for (unsigned slot = 0; slot < XBOX_BT_GAMEPAD_SLOTS; ++slot) {
        if (!connected[slot]) {
            continue;
        }
        const XboxBluetoothGamepad *pad = &pads[slot];
        pb_printat(row++, LEFT_MARGIN, "%u  %.25s  Reports %u", slot + 1,
                   pad->name[0] ? pad->name : "Bluetooth gamepad", pad->reports);
        if (pad->report_size && detail_rows > 0) {
            char bytes[28];
            const unsigned shown = pad->report_size < 9 ? pad->report_size : 9;
            for (unsigned i = 0; i < shown; ++i) {
                snprintf(bytes + 3 * i, 4, "%02x ", pad->report[i]);
            }
            pb_printat(row++, LEFT_MARGIN, "%3u bytes %s", pad->report_size, bytes);
            --detail_rows;
        }
    }
    if (row == FIRST_REPORT_ROW) {
        pb_printat(FIRST_REPORT_ROW, LEFT_MARGIN, "Waiting for gamepad input.");
    }
    const char *error = xbox_bt_gamepads_error();
    if (*error && !firmware_rows) {
        pb_printat(15, LEFT_MARGIN, "%.39s", error);
    }
}

int main(void)
{
    XVideoSetMode(640, 480, 32, REFRESH_DEFAULT);
    firmware_download_available = nxSetEntropySource(nxJitterEntropy) == 0;
    firmwareUiInit(XBDK_FIRMWARE_RTL8761BU);
    SDL_SetMainReady();
    if (!SDL_Init(SDL_INIT_GAMEPAD)) {
        sampleReturnToLauncher();
        return 1;
    }
    if (pb_init()) {
        SDL_Quit();
        return 1;
    }
    pb_show_front_screen();

    DWORD last_frame = 0;
    while (!sampleQuitRequested()) {
        if (firmwareUiPoll()) {
            firmwareUiRequireReplug(true);
        }
        check_buttons();
        const DWORD frame = pb_get_vbl_counter();
        if (frame == last_frame) {
            Sleep(1);
            continue;
        }
        last_frame = frame;

        pb_target_back_buffer();
        pb_reset();
        pb_fill(0, 0, 640, 480, 0);
        pb_erase_text_screen();
        pb_printat(1, LEFT_MARGIN, "Bluetooth Classic gamepad test");
        SDL_LockXboxUSBInput();
        const XboxBluetoothStatus status = xbox_bt_gamepads_status();
        if (status == XBOX_BT_NO_ADAPTER) {
            firmwareUiRequireReplug(false);
        } else if (xbox_bt_gamepads_rtl8761bu_firmware_active()) {
            pb_printat(2, LEFT_MARGIN, "RTL8761BU firmware active");
        } else if (status == XBOX_BT_READY && xbox_bt_gamepads_uses_rtl8761bu()) {
            pb_printat(2, LEFT_MARGIN, "RTL8761BU running from ROM");
        }
        pb_printat(3, LEFT_MARGIN, "%s", status_text(status));
        if (page == REPORTS) {
            show_gamepads();
        } else {
            show_devices();
        }
        SDL_UnlockXboxUSBInput();
        pb_draw_text_screen();
        while (pb_busy())
            ;
        while (pb_finished())
            ;
    }

    firmwareUiStop();
    pb_kill();
    SDL_Quit();
    sampleReturnToLauncher();
    return 0;
}
