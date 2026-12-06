// SPDX-License-Identifier: MIT
#include <btgamepad.h>
#include <hal/video.h>
#include <pbkit/pbkit.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

#include "../gamepads.h"
#include "../quit.h"

enum { LEFT_MARGIN = 5, DEVICES_PER_PAGE = 6 };

typedef enum Page {
    REPORTS,
    DISCOVERED,
    SAVED,
} Page;

static Page page;
static unsigned selected;
static bool confirm_forget;
static XboxBluetoothDevice forget_device;
static const char *notice;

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
        SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_EAST,
        SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_DOWN,
    };
    enum { SCAN = 1, SAVED_OR_NEARBY = 2, BACK = 4, ACCEPT = 8, UP = 16, DOWN = 32 };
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
            }
        }
    }
}

static void show_devices(void)
{
    const unsigned count = device_count();
    pb_printat(4, LEFT_MARGIN, "%s (%u)", page == SAVED ? "Saved devices" : "Nearby devices", count);
    pb_printat(5, LEFT_MARGIN, "%s", page == SAVED ? "A forgets. X shows nearby. B goes back."
                                                    : "A pairs. X shows saved. B goes back.");
    if (notice) {
        pb_printat(6, LEFT_MARGIN, "%s", notice);
    }
    if (!count) {
        pb_printat(8, LEFT_MARGIN, "%s", page == SAVED ? "No saved devices."
                                                        : "No devices found. Y starts a scan.");
        return;
    }
    const unsigned current = selected < count ? selected : count - 1;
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
    pb_printat(5, LEFT_MARGIN, "Bonds %u   %s", xbox_bt_gamepads_bonds(),
               xbox_bt_gamepads_bonds_persistent() ? "E:\\xbdk\\bluetooth" : "Session only");
    int row = 7;
    for (unsigned slot = 0; slot < XBOX_BT_GAMEPAD_SLOTS; ++slot) {
        XboxBluetoothGamepad pad;
        if (!xbox_bt_gamepads_read(slot, &pad)) {
            continue;
        }
        pb_printat(row++, LEFT_MARGIN, "%u  %.25s  Reports %u", slot + 1,
                   pad.name[0] ? pad.name : "Bluetooth gamepad", pad.reports);
        if (pad.report_size) {
            char bytes[28];
            const unsigned shown = pad.report_size < 9 ? pad.report_size : 9;
            for (unsigned i = 0; i < shown; ++i) {
                snprintf(bytes + 3 * i, 4, "%02x ", pad.report[i]);
            }
            pb_printat(row++, LEFT_MARGIN, "%3u bytes %s", pad.report_size, bytes);
        }
    }
    if (row == 7) {
        pb_printat(7, LEFT_MARGIN, "Waiting for gamepad input.");
    }
}

int main(void)
{
    XVideoSetMode(640, 480, 32, REFRESH_DEFAULT);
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
        pb_printat(3, LEFT_MARGIN, "%s", status_text(xbox_bt_gamepads_status()));
        if (page == REPORTS) {
            show_gamepads();
        } else {
            show_devices();
        }
        pb_draw_text_screen();
        while (pb_busy())
            ;
        while (pb_finished())
            ;
    }

    pb_kill();
    SDL_Quit();
    sampleReturnToLauncher();
    return 0;
}
