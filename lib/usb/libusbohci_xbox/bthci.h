// SPDX-License-Identifier: MIT
#ifndef XBDK_USB_BTHCI_H
#define XBDK_USB_BTHCI_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct XboxBluetoothHci XboxBluetoothHci;
typedef void (*XboxBluetoothHciNotify)(XboxBluetoothHci *radio, void *userdata);

enum {
    XBOX_HCI_COMMAND_MAX = 258,
    XBOX_HCI_EVENT_MAX = 257,
    XBOX_HCI_ACL_MAX = 4100,
};

// Register once after starting libusbohci and before polling hubs. Call the APIs
// on the USB polling thread or under the application's USB host lock. The
// connect callback identifies a USB radio; send commands only after polling returns.
// Radio handles are valid until the disconnect callback returns.
int xbox_hci_register(XboxBluetoothHciNotify connect, XboxBluetoothHciNotify disconnect, void *userdata);

// Retire cancelled DMA requests. Call periodically, even without a connected radio.
void xbox_hci_poll(void);
void xbox_hci_get_ids(const XboxBluetoothHci *radio, uint16_t *vendor, uint16_t *product);
// Counts HCI frames discarded due to invalid USB framing since attach.
void xbox_hci_get_discard_counts(const XboxBluetoothHci *radio, unsigned *events, unsigned *acl);

// Packets omit the H4 type byte. Reads return bytes copied, zero if no complete
// packet is available, or a USBH_ERR_* value. A small destination leaves the
// completed packet queued so that it can be read again with a larger buffer.
int xbox_hci_read_event(XboxBluetoothHci *radio, uint8_t *data, size_t capacity);
int xbox_hci_read_acl(XboxBluetoothHci *radio, uint8_t *data, size_t capacity);

// A successful send queues one packet and copies it out of the caller's buffer.
// A send returns USBH_ERR_OHCI_EP_BUSY while that direction has a request in flight.
// Flush before reuse to observe asynchronous failures. Flush returns USBH_OK when
// idle and USBH_ERR_OHCI_EP_BUSY while a packet is still being sent.
int xbox_hci_send_command(XboxBluetoothHci *radio, const uint8_t *data, size_t length);
int xbox_hci_send_acl(XboxBluetoothHci *radio, const uint8_t *data, size_t length);
int xbox_hci_flush_command(XboxBluetoothHci *radio);
int xbox_hci_flush_acl(XboxBluetoothHci *radio);

#ifdef __cplusplus
}
#endif
#endif
