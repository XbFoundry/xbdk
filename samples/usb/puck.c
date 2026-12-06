// SPDX-License-Identifier: MIT
#ifdef XBDK_SAMPLE_BUNDLE
#include <SDL3/SDL.h>
#include <SDL3/SDL_hidapi.h>
#include <hal/debug.h>
#include <usbh_lib.h>

enum {
    VALVE_VENDOR = 0x28de,
    PROTEUS_PUCK = 0x1304,
    NEREID_PUCK = 0x1305,
    FIRST_SLOT = 2,
    LAST_SLOT = 5,
    SLOT_LIMIT = 8,
    SEND_INTERVAL_MS = 3000,
    MAX_REPORTS_PER_PUMP = 8,
};

typedef struct PuckSlot {
    SDL_hid_device *handle;
    int number;
    int last_send_result;
    Uint64 next_send;
    Uint8 reported[32];
} PuckSlot;

static PuckSlot slots[SLOT_LIMIT];
static bool devices_changed;

static bool is_puck(Uint16 product)
{
    return product == PROTEUS_PUCK || product == NEREID_PUCK;
}

void usbPuckChanged(const UDEV_T *device, bool connected)
{
    if (device->descriptor.idVendor != VALVE_VENDOR || !is_puck(device->descriptor.idProduct)) {
        return;
    }

    devices_changed = true;
    if (connected) {
        const DESC_CONF_T *config = (const DESC_CONF_T *)device->cfd_buff;
        debugPrint("  Puck USB interfaces: %u\n", config->bNumInterfaces);
    }
}

static void scan_slots(void)
{
    for (size_t i = 0; i < SDL_arraysize(slots); ++i) {
        if (slots[i].handle) {
            SDL_hid_close(slots[i].handle);
        }
    }
    SDL_zeroa(slots);

    size_t found = 0;
    struct SDL_hid_device_info *devices = SDL_hid_enumerate(VALVE_VENDOR, 0);
    for (struct SDL_hid_device_info *info = devices; info && found < SDL_arraysize(slots); info = info->next) {
        if (!is_puck(info->product_id) || info->interface_number < FIRST_SLOT || info->interface_number > LAST_SLOT) {
            continue;
        }

        PuckSlot *slot = &slots[found++];
        slot->number = info->interface_number;
        SDL_ClearError();
        slot->handle = SDL_hid_open_path(info->path);
        if (!slot->handle || SDL_hid_set_nonblocking(slot->handle, 1) < 0) {
            debugPrint("  Puck HID %d open failed: %.43s\n", slot->number, SDL_GetError());
            if (slot->handle) {
                SDL_hid_close(slot->handle);
                slot->handle = NULL;
            }
            continue;
        }

        debugPrint("  Puck HID %d open (%04x:%04x)\n", slot->number, info->usage_page, info->usage);
    }
    SDL_hid_free_enumeration(devices);
    debugPrint("  SDL found %u Puck slots\n", (unsigned)found);
}

void usbPuckPump(void)
{
    if (devices_changed) {
        devices_changed = false;
        scan_slots();
    }

    const Uint64 now = SDL_GetTicks();
    for (size_t i = 0; i < SDL_arraysize(slots); ++i) {
        PuckSlot *slot = &slots[i];
        if (!slot->handle) {
            continue;
        }

        if (now >= slot->next_send) {
            // HID feature report 1: write the desktop-mode setting to zero.
            static const Uint8 request[64] = {0x01, 0x87, 0x03, 0x09, 0, 0};
            SDL_ClearError();
            int sent = SDL_hid_send_feature_report(slot->handle, request, sizeof(request));
            if (!slot->next_send || sent != slot->last_send_result) {
                if (sent < 0) {
                    debugPrint("  Puck HID %d feature: %.43s\n", slot->number, SDL_GetError());
                } else {
                    debugPrint("  Puck HID %d feature: %d bytes\n", slot->number, sent);
                }
            }
            slot->next_send = now + SEND_INTERVAL_MS;
            slot->last_send_result = sent;
        }

        for (int j = 0; j < MAX_REPORTS_PER_PUMP; ++j) {
            Uint8 data[64];
            int length = SDL_hid_read(slot->handle, data, sizeof(data));
            if (length < 0) {
                debugPrint("  Puck HID %d input: %.43s\n", slot->number, SDL_GetError());
                SDL_hid_close(slot->handle);
                slot->handle = NULL;
            }
            if (length <= 0) {
                break;
            }

            const unsigned mask = 1u << (data[0] % 8);
            Uint8 *reported = &slot->reported[data[0] / 8];
            if (!(*reported & mask)) {
                *reported |= mask;
                debugPrint("  Puck HID %d report %02x (%d bytes)\n", slot->number, data[0], length);
            }
        }
    }
}
#endif
