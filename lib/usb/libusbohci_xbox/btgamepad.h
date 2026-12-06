// SPDX-License-Identifier: MIT
#ifndef XBDK_USB_BTGAMEPAD_H
#define XBDK_USB_BTGAMEPAD_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { XBOX_BT_GAMEPAD_SLOTS = 4,
       XBOX_BT_HID_REPORT_CAPACITY = 128,
       XBOX_BT_ADDRESS_SIZE = 6,
       XBOX_BT_NAME_CAPACITY = 48 };

typedef enum XboxBluetoothStatus {
    XBOX_BT_NO_ADAPTER,
    XBOX_BT_STARTING,
    XBOX_BT_READY,
    XBOX_BT_DISCOVERING,
    XBOX_BT_PAIRING,
    XBOX_BT_FAILED,
} XboxBluetoothStatus;

typedef struct XboxBluetoothDevice {
    uint8_t address[XBOX_BT_ADDRESS_SIZE];
    char name[XBOX_BT_NAME_CAPACITY];
} XboxBluetoothDevice;

typedef struct XboxBluetoothGamepad {
    uint8_t address[XBOX_BT_ADDRESS_SIZE];
    char name[XBOX_BT_NAME_CAPACITY]; // Optional remote device name, sanitized for display.
    // HID report bytes following the HIDP DATA header, including the report ID if used.
    uint8_t report[XBOX_BT_HID_REPORT_CAPACITY];
    unsigned report_size;
    unsigned reports;
    unsigned connection_id; // Changes when this slot gets a new link.
} XboxBluetoothGamepad;

// Register after starting the USB core. Call these functions on the USB thread.
// The host owns the adapter's HCI endpoints and supports Bluetooth Classic HID.
bool xbox_bt_gamepads_register(void);
void xbox_bt_gamepads_poll(void);
XboxBluetoothStatus xbox_bt_gamepads_status(void);

// Discover candidates for 60 seconds. Discovery alone never authorizes a new bond.
bool xbox_bt_gamepads_scan(void);
unsigned xbox_bt_gamepads_candidates(void);
bool xbox_bt_gamepads_candidate(unsigned index, XboxBluetoothDevice *device);
// Only this discovered address may create a bond. Saved devices can always reconnect.
bool xbox_bt_gamepads_pair(const uint8_t address[XBOX_BT_ADDRESS_SIZE]);
void xbox_bt_gamepads_cancel_scan(void);
bool xbox_bt_gamepads_read(unsigned slot, XboxBluetoothGamepad *gamepad);
unsigned xbox_bt_gamepads_bonds(void);
bool xbox_bt_gamepads_bond(unsigned index, XboxBluetoothDevice *device);
// Delete the saved key and disconnect the controller. If saving fails, keep the bond.
bool xbox_bt_gamepads_unpair(const uint8_t address[XBOX_BT_ADDRESS_SIZE]);
bool xbox_bt_gamepads_bonds_persistent(void);

#ifdef __cplusplus
}
#endif

#endif
