// SPDX-License-Identifier: GPL-3.0-or-later
#include <hal/debug.h>
#include <hal/video.h>
#include <nxdk/entropy.h>
#include <nxdk/jitterentropy.h>
#include <pbkit/pbkit.h>
#include <windows.h>
#include <xbox-wireless.h>

#include "../firmware-ui.h"
#include "../gamepads.h"
#include "../quit.h"
#include <SDL3/SDL_xbox.h>

enum { LEFT_MARGIN = 5,
       TEXT_WIDTH = 49,
       FOOTER_ROW = 13,
       FOOTER_ROWS = 3 }; // The pbkit text overlay has 16 rows, numbered 0 through 15.

static unsigned selected = XBOX_WIRELESS_SLOTS;
static uint16_t previous_views;
static uint16_t previous_buttons;
static DWORD stop_rumble;

static bool firmware_download_pressed(void)
{
    static bool previous;
    const SampleGamepads *gamepads = sampleGamepads();
    bool pressed = false;
    for (size_t i = 0; i < gamepads->count; ++i) {
        pressed |= SDL_GetGamepadButton(gamepads->pads[i], SDL_GAMEPAD_BUTTON_NORTH);
    }
    const bool down = pressed && !previous;
    previous = pressed;
    return down;
}

static void register_driver(void)
{
    if (!xbox_wireless_register(NULL)) {
        debugPrint("  Could not register Xbox Wireless\n");
    }
}

static const char *status_text(XboxWirelessStatus status)
{
    switch (status) {
    case XBOX_WIRELESS_DISCONNECTED:
        return "Connect the slim adapter (045e:02fe)";
    case XBOX_WIRELESS_STARTING:
        return "Starting the adapter";
    case XBOX_WIRELESS_READY:
        return "Radio ready. Adapter button starts pairing";
    case XBOX_WIRELESS_PAIRING:
        return "Pairing open. Press Sync on the controller";
    case XBOX_WIRELESS_FAILED:
        return "Adapter failed. Unplug and reconnect to retry";
    case XBOX_WIRELESS_FIRMWARE_REQUIRED:
        return "Firmware required. Press Y on a wired pad";
    }
    return "";
}

static unsigned select_controller(unsigned *radio_slots)
{
    unsigned candidate = XBOX_WIRELESS_SLOTS;
    unsigned view_pressed = XBOX_WIRELESS_SLOTS;
    unsigned gamepads = 0;
    bool selected_ready = false;
    uint16_t views = 0;
    *radio_slots = 0;
    for (unsigned i = 0; i < XBOX_WIRELESS_SLOTS; ++i) {
        XboxWirelessGamepad pad;
        if (!xbox_wireless_read(i, &pad)) {
            continue;
        }
        ++*radio_slots;

        // A radio association alone does not establish a gamepad session.
        if (!pad.authenticated && !pad.reports) {
            continue;
        }
        ++gamepads;
        candidate = i;
        selected_ready |= i == selected;
        if (pad.buttons & XBOX_WIRELESS_VIEW) {
            const uint16_t slot_bit = 1u << i;
            views |= slot_bit;
            if (!(previous_views & slot_bit)) {
                view_pressed = i;
            }
        }
    }
    previous_views = views;
    if (view_pressed != XBOX_WIRELESS_SLOTS) {
        selected = view_pressed;
    } else if (!selected_ready) {
        selected = gamepads == 1 ? candidate : XBOX_WIRELESS_SLOTS;
    }
    return gamepads;
}

static void show_controller(unsigned slot)
{
    XboxWirelessGamepad pad;
    if (!xbox_wireless_read(slot, &pad)) {
        return;
    }
    pb_printat(6, LEFT_MARGIN, "Slot %u  %04x:%04x  %s",
               slot + 1, pad.vendor, pad.product, pad.authenticated ? "Authenticated" : "Associated");
    pb_printat(7, LEFT_MARGIN, "Sticks L(%6d,%6d) R(%6d,%6d)", pad.left_x, pad.left_y, pad.right_x, pad.right_y);
    const char *share = pad.has_share ? (pad.share ? "ON" : "off") : "--";
    pb_printat(8, LEFT_MARGIN, "LT %4u RT %4u  Guide %s  Share %s",
               pad.trigger_left, pad.trigger_right, pad.guide ? "ON" : "off", share);
    pb_printat(9, LEFT_MARGIN, "Face %c %c %c %c  Menu %c View %c",
               pad.buttons & XBOX_WIRELESS_A ? 'A' : '-', pad.buttons & XBOX_WIRELESS_B ? 'B' : '-',
               pad.buttons & XBOX_WIRELESS_X ? 'X' : '-', pad.buttons & XBOX_WIRELESS_Y ? 'Y' : '-',
               pad.buttons & XBOX_WIRELESS_MENU ? '+' : '-', pad.buttons & XBOX_WIRELESS_VIEW ? '+' : '-');
    pb_printat(10, LEFT_MARGIN, "D-pad %c %c %c %c  LB/RB %c%c  LS/RS %c%c",
               pad.buttons & XBOX_WIRELESS_UP ? 'U' : '-', pad.buttons & XBOX_WIRELESS_DOWN ? 'D' : '-',
               pad.buttons & XBOX_WIRELESS_LEFT ? 'L' : '-', pad.buttons & XBOX_WIRELESS_RIGHT ? 'R' : '-',
               pad.buttons & XBOX_WIRELESS_LB ? '+' : '-', pad.buttons & XBOX_WIRELESS_RB ? '+' : '-',
               pad.buttons & XBOX_WIRELESS_LS ? '+' : '-', pad.buttons & XBOX_WIRELESS_RS ? '+' : '-');
    pb_printat(11, LEFT_MARGIN, "Reports %u", pad.reports);
    if (pad.authenticated) {
        pb_printat(12, LEFT_MARGIN, "A Body rumble  X Left trigger  Y Right trigger");
    }

    const DWORD now = GetTickCount();
    const uint16_t pressed = pad.buttons & ~previous_buttons;
    const uint8_t body = pressed & XBOX_WIRELESS_A ? 35 : 0;
    const uint8_t lt = pressed & XBOX_WIRELESS_X ? 85 : 0;
    const uint8_t rt = pressed & XBOX_WIRELESS_Y ? 85 : 0;
    if ((body || lt || rt) && xbox_wireless_rumble(slot, body, body, lt, rt)) {
        stop_rumble = now + 600;
    }
    if (stop_rumble && (int32_t)(now - stop_rumble) >= 0) {
        xbox_wireless_rumble(slot, 0, 0, 0, 0);
        stop_rumble = 0;
    }
    previous_buttons = pad.buttons;
}

int main(void)
{
    XVideoSetMode(640, 480, 32, REFRESH_DEFAULT);
    if (nxSetEntropySource(nxJitterEntropy) != 0) {
        debugPrint("  Could not install entropy source\n");
        sampleQuitDelay(3000);
        sampleReturnToLauncher();
        return 1;
    }

    firmwareUiInit(XBDK_FIRMWARE_XBOX_WIRELESS);
    SDL_SetXboxUSBInputCallbacks(register_driver, xbox_wireless_poll);
    SDL_SetMainReady();
    // The Xbox video event pump invokes the registered USB poll callback.
    if (!SDL_Init(SDL_INIT_GAMEPAD | SDL_INIT_VIDEO)) {
        debugPrint("  SDL init failed: %s\n", SDL_GetError());
        sampleQuitDelay(3000);
        sampleReturnToLauncher();
        return 1;
    }

    if (pb_init() != 0) {
        return 1;
    }
    pb_show_front_screen();

    DWORD last_frame = 0;
    while (!sampleQuitRequested()) {
        SDL_PumpEvents();
        const DWORD frame = pb_get_vbl_counter();
        if (frame == last_frame) {
            Sleep(1);
            continue;
        }
        last_frame = frame;
        if (firmwareUiPoll()) {
            firmwareUiRequireReplug(!xbox_wireless_retry_firmware() && xbox_wireless_status() == XBOX_WIRELESS_READY);
        }
        const XboxWirelessStatus status = xbox_wireless_status();
        const bool offer_firmware = status == XBOX_WIRELESS_FIRMWARE_REQUIRED ||
                                    (status == XBOX_WIRELESS_READY && firmwareUiNeedsDownload());
        if (firmware_download_pressed() && offer_firmware) {
            firmwareUiStart();
        }
        const unsigned previous = selected;
        unsigned radio_slots;
        const unsigned gamepads = select_controller(&radio_slots);
        if (selected != previous) {
            if (stop_rumble) {
                xbox_wireless_rumble(previous, 0, 0, 0, 0);
            }
            previous_buttons = 0;
            stop_rumble = 0;
        }

        pb_target_back_buffer();
        pb_reset();
        pb_fill(0, 0, 640, 480, 0);
        pb_erase_text_screen();
        pb_printat(1, LEFT_MARGIN, "Xbox Wireless Adapter test");
        if (gamepads > 1) {
            pb_printat(2, LEFT_MARGIN, "Press View on a gamepad to show it");
        }
        pb_printat(3, LEFT_MARGIN, "%.*s", TEXT_WIDTH, status_text(status));
        pb_printat(4, LEFT_MARGIN, "%.*s", TEXT_WIDTH, xbox_wireless_message());
        pb_printat(5, LEFT_MARGIN, "Gamepads %u   Radio slots %u", gamepads, radio_slots);
        show_controller(selected);
        const int firmware_rows = firmwareUiDraw(offer_firmware, "Y downloads Microsoft driver", FOOTER_ROW, LEFT_MARGIN);
        XboxWirelessDiagnostics diagnostics;
        if (firmware_rows + 2 <= FOOTER_ROWS && xbox_wireless_diagnostics(&diagnostics)) {
            const int row = FOOTER_ROW + firmware_rows;
            pb_printat(row, LEFT_MARGIN, "Pair %u Reply %u Assoc %u",
                       diagnostics.pair_requests, diagnostics.pair_replies, diagnostics.association_requests);
            pb_printat(row + 1, LEFT_MARGIN, "Channel %u USB CMD %u WLAN %u",
                       diagnostics.channel, diagnostics.command_reads, diagnostics.wlan_reads);
        }
        pb_draw_text_screen();
        while (pb_busy())
            ;
        while (pb_finished())
            ;
    }

    firmwareUiStop();
    xbox_wireless_stop();
    pb_kill();
    SDL_Quit();
    sampleReturnToLauncher();
    return 0;
}
