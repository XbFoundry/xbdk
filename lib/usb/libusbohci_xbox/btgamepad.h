// SPDX-License-Identifier: MIT
#ifndef XBDK_USB_BTGAMEPAD_H
#define XBDK_USB_BTGAMEPAD_H

#include <stdbool.h>
#include <stddef.h>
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

typedef enum XboxBluetoothConnectionState {
    XBOX_BT_CONNECTION_OFFLINE,
    XBOX_BT_CONNECTION_QUEUED,
    XBOX_BT_CONNECTION_PAGING,
    XBOX_BT_CONNECTION_SECURING,
    XBOX_BT_CONNECTION_OPENING_HID,
    XBOX_BT_CONNECTION_CONNECTED,
} XboxBluetoothConnectionState;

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
    uint16_t vendor_id;     // USB identity from Device ID, if advertised.
    uint16_t product_id;
    uint16_t version;
} XboxBluetoothGamepad;

// Register after starting the USB core. Call these functions on the USB thread.
// The host owns the adapter's HCI endpoints and supports Bluetooth Classic HID.
bool xbox_bt_gamepads_register(void);
void xbox_bt_gamepads_poll(void);
XboxBluetoothStatus xbox_bt_gamepads_status(void);
// Indicates that the attached radio uses RTL8761BU firmware. Apps can offer
// the optional SDK downloader and ask the user to replug after installation.
bool xbox_bt_gamepads_uses_rtl8761bu(void);
// True when the attached Realtek radio is running patched firmware.
bool xbox_bt_gamepads_rtl8761bu_firmware_active(void);
// Most recent radio or pairing error, as a short diagnostic suitable for display.
const char *xbox_bt_gamepads_error(void);
// Capture Bluetooth connection events to E:\xbdk\bluetooth\reconnect.log.
// Starting a capture clears the previous log. Capture stays on across titles
// until stopped. The log omits keys, full device addresses, and HID payloads.
bool xbox_bt_gamepads_trace_enabled(void);
bool xbox_bt_gamepads_set_trace(bool enabled);
// End active radio links before a title change. Waits at most 250 milliseconds.
void xbox_bt_gamepads_disconnect_all(void);

// Discover candidates for 60 seconds. Discovery alone never authorizes a new bond.
bool xbox_bt_gamepads_scan(void);
unsigned xbox_bt_gamepads_candidates(void);
bool xbox_bt_gamepads_candidate(unsigned index, XboxBluetoothDevice *device);
// Only this discovered address may create a bond. Saved devices can always reconnect.
bool xbox_bt_gamepads_pair(const uint8_t address[XBOX_BT_ADDRESS_SIZE]);
// Queue a host-initiated connection using an existing bond.
bool xbox_bt_gamepads_reconnect(const uint8_t address[XBOX_BT_ADDRESS_SIZE]);
// Report the current connection stage for a specific device.
XboxBluetoothConnectionState xbox_bt_gamepads_connection_state(const uint8_t address[XBOX_BT_ADDRESS_SIZE]);
void xbox_bt_gamepads_cancel_scan(void);
bool xbox_bt_gamepads_read(unsigned slot, XboxBluetoothGamepad *gamepad);
// Report I/O uses the HID report ID as the first byte. Reads return zero if
// pending, a byte count on success, or -1 if the link or transaction failed.
int xbox_bt_gamepads_read_report(unsigned connection_id, uint8_t *data, size_t capacity);
bool xbox_bt_gamepads_write_report(unsigned connection_id, const uint8_t *data, size_t length);
bool xbox_bt_gamepads_request_report(unsigned connection_id, unsigned type, bool read,
                                     const uint8_t *data, size_t length);
int xbox_bt_gamepads_report_result(unsigned connection_id, uint8_t *data, size_t capacity);
unsigned xbox_bt_gamepads_bonds(void);
bool xbox_bt_gamepads_bond(unsigned index, XboxBluetoothDevice *device);
// Delete the saved key and disconnect the controller. If saving fails, keep the bond.
bool xbox_bt_gamepads_unpair(const uint8_t address[XBOX_BT_ADDRESS_SIZE]);
bool xbox_bt_gamepads_bonds_persistent(void);

#ifdef __cplusplus
}
#endif

#endif
