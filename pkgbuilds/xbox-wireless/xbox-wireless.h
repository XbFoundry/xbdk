// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef XBDK_XBOX_WIRELESS_H
#define XBDK_XBOX_WIRELESS_H

#include <stdbool.h>
#include <stdint.h>

#define XBOX_WIRELESS_SLOTS 16

typedef enum XboxWirelessStatus {
    XBOX_WIRELESS_DISCONNECTED,
    XBOX_WIRELESS_STARTING,
    XBOX_WIRELESS_READY,
    XBOX_WIRELESS_PAIRING,
    XBOX_WIRELESS_FAILED,
    XBOX_WIRELESS_FIRMWARE_REQUIRED,
} XboxWirelessStatus;

enum XboxWirelessButtons {
    XBOX_WIRELESS_MENU = 1 << 2,
    XBOX_WIRELESS_VIEW = 1 << 3,
    XBOX_WIRELESS_A = 1 << 4,
    XBOX_WIRELESS_B = 1 << 5,
    XBOX_WIRELESS_X = 1 << 6,
    XBOX_WIRELESS_Y = 1 << 7,
    XBOX_WIRELESS_UP = 1 << 8,
    XBOX_WIRELESS_DOWN = 1 << 9,
    XBOX_WIRELESS_LEFT = 1 << 10,
    XBOX_WIRELESS_RIGHT = 1 << 11,
    XBOX_WIRELESS_LB = 1 << 12,
    XBOX_WIRELESS_RB = 1 << 13,
    XBOX_WIRELESS_LS = 1 << 14,
    XBOX_WIRELESS_RS = 1 << 15,
};

typedef struct XboxWirelessGamepad {
    uint16_t vendor, product;
    uint16_t buttons;
    uint16_t trigger_left, trigger_right;     // 0 to 1023
    int16_t left_x, left_y, right_x, right_y; // Positive Y points up.
    bool guide;
    bool has_share;
    bool share;
    bool authenticated;
    unsigned reports;
    unsigned connection_id; // Nonzero for the lifetime of this radio association.
} XboxWirelessGamepad;

typedef struct XboxWirelessDiagnostics {
    unsigned pair_requests, pair_replies, association_requests;
    unsigned channel;
    unsigned command_reads, wlan_reads;
} XboxWirelessDiagnostics;

// Register once after starting the USB core and before polling hubs. Pass NULL
// to search E:\xbdk\drivers and D:\, or supply a path that remains valid until exit.
// Install a source with nxSetEntropySource() before authenticating controllers.
// Call all APIs, including poll, on the USB thread or with the host lock held.
// One slim 045e:02fe adapter is supported per application.
bool xbox_wireless_register(const char *firmware_path);
void xbox_wireless_poll(void);
// Stop the adapter while USB is still available, before shutting down the USB host.
void xbox_wireless_stop(void);
// Retry a missing or invalid default firmware image after it is installed.
bool xbox_wireless_retry_firmware(void);
XboxWirelessStatus xbox_wireless_status(void);
const char *xbox_wireless_message(void);
// Counters cover the adapter's current USB connection and survive pairing timeouts.
bool xbox_wireless_diagnostics(XboxWirelessDiagnostics *diagnostics);
// The same slot may return a different connection_id after reassociation.
bool xbox_wireless_read(unsigned slot, XboxWirelessGamepad *state);
// Motor intensities are percentages in the order left, right, LT, RT.
bool xbox_wireless_rumble(unsigned slot, uint8_t left, uint8_t right, uint8_t lt, uint8_t rt);

#endif
