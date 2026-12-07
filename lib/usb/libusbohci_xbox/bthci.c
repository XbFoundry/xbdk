// SPDX-License-Identifier: MIT
#include "bthci.h"
#include "usb_xfer.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

enum {
    USB_CLASS_WIRELESS = 0xe0,
    USB_CLASS_VENDOR_SPECIFIC = 0xff,
    USB_SUBCLASS_RF_CONTROLLER = 1,
    USB_PROTOCOL_BLUETOOTH = 1,
};

typedef struct HciReceive {
    UTR_T *transfer;
    uint8_t *packet;
    size_t capacity;
    size_t received;
    size_t expected;
    unsigned discarded;
    bool pending;
} HciReceive;

struct XboxBluetoothHci {
    UDEV_T *device;
    EP_INFO_T *acl_out;
    UTR_T *command;
    UTR_T *acl_tx;
    HciReceive event_rx;
    HciReceive acl_rx;
    uint8_t event_packet[XBOX_HCI_EVENT_MAX];
    uint8_t acl_packet[XBOX_HCI_ACL_MAX];
};

static UTR_T *retired;
static XboxBluetoothHciNotify connected;
static XboxBluetoothHciNotify disconnected;
static void *callback_userdata;

static bool usable_endpoint(const EP_INFO_T *endpoint)
{
    return endpoint && endpoint->wMaxPacketSize > 0 && endpoint->wMaxPacketSize <= 64;
}

static int init_radio(IFACE_T *interface)
{
    const DESC_IF_T *descriptor = interface->aif->ifd;
    const uint16_t vendor = interface->udev->descriptor.idVendor;
    const uint16_t product = interface->udev->descriptor.idProduct;
    // The Plugable USB-BT4LE and ASUS USB-BT400 use the standard Bluetooth
    // HCI endpoints on interface 0 with a vendor-specific class.
    const bool broadcom = descriptor->bInterfaceClass == USB_CLASS_VENDOR_SPECIFIC &&
                          ((vendor == 0x0a5c && product == 0x21e8) || (vendor == 0x0b05 && product == 0x17cb));
    if ((descriptor->bInterfaceClass != USB_CLASS_WIRELESS && !broadcom) ||
        descriptor->bInterfaceSubClass != USB_SUBCLASS_RF_CONTROLLER ||
        descriptor->bInterfaceProtocol != USB_PROTOCOL_BLUETOOTH ||
        descriptor->bAlternateSetting != 0 || descriptor->bInterfaceNumber != 0) {
        return USBH_ERR_NOT_MATCHED;
    }

    EP_INFO_T *event = usbh_iface_find_ep(interface, 0, EP_ADDR_DIR_IN | EP_ATTR_TT_INT);
    EP_INFO_T *acl_in = usbh_iface_find_ep(interface, 0, EP_ADDR_DIR_IN | EP_ATTR_TT_BULK);
    EP_INFO_T *acl_out = usbh_iface_find_ep(interface, 0, EP_ADDR_DIR_OUT | EP_ATTR_TT_BULK);
    if (!usable_endpoint(event) || !usable_endpoint(acl_in) || !usable_endpoint(acl_out)) {
        return USBH_ERR_NOT_MATCHED;
    }

    XboxBluetoothHci *radio = calloc(1, sizeof(*radio));
    if (!radio) {
        return USBH_ERR_MEMORY_OUT;
    }
    radio->device = interface->udev;
    radio->acl_out = acl_out;
    radio->event_rx.packet = radio->event_packet;
    radio->event_rx.capacity = sizeof(radio->event_packet);
    radio->event_rx.transfer = xbox_usb_alloc_transfer(radio->device, event, event->wMaxPacketSize);
    radio->acl_rx.packet = radio->acl_packet;
    radio->acl_rx.capacity = sizeof(radio->acl_packet);
    radio->acl_rx.transfer = xbox_usb_alloc_transfer(radio->device, acl_in, acl_in->wMaxPacketSize);
    if (!radio->event_rx.transfer || !radio->acl_rx.transfer) {
        xbox_usb_retire_transfer(&radio->event_rx.transfer, &retired);
        xbox_usb_retire_transfer(&radio->acl_rx.transfer, &retired);
        free(radio);
        return USBH_ERR_MEMORY_OUT;
    }

    interface->context = radio;
    if (connected) {
        connected(radio, callback_userdata);
    }
    return USBH_OK;
}

static void remove_radio(IFACE_T *interface)
{
    XboxBluetoothHci *radio = interface->context;
    if (disconnected) {
        disconnected(radio, callback_userdata);
    }
    xbox_usb_retire_transfer(&radio->event_rx.transfer, &retired);
    xbox_usb_retire_transfer(&radio->acl_rx.transfer, &retired);
    xbox_usb_retire_transfer(&radio->command, &retired);
    xbox_usb_retire_transfer(&radio->acl_tx, &retired);
    free(radio);
}

static UDEV_DRV_T bluetooth_driver = {init_radio, remove_radio, NULL, NULL};

int xbox_hci_register(XboxBluetoothHciNotify connect, XboxBluetoothHciNotify disconnect, void *userdata)
{
    int result = usbh_register_driver(&bluetooth_driver);
    if (result == USBH_OK) {
        // A newly started USB core owns a new DMA pool.
        retired = NULL;
        connected = connect;
        disconnected = disconnect;
        callback_userdata = userdata;
    }
    return result;
}

void xbox_hci_poll(void)
{
    xbox_usb_reap_transfers(&retired);
}

void xbox_hci_get_ids(const XboxBluetoothHci *radio, uint16_t *vendor, uint16_t *product)
{
    if (vendor) {
        *vendor = radio->device->descriptor.idVendor;
    }
    if (product) {
        *product = radio->device->descriptor.idProduct;
    }
}

void xbox_hci_get_discard_counts(const XboxBluetoothHci *radio, unsigned *events, unsigned *acl)
{
    *events = radio->event_rx.discarded;
    *acl = radio->acl_rx.discarded;
}

static void reset_receive(HciReceive *rx)
{
    rx->received = 0;
    rx->expected = 0;
}

static int read_packet(HciReceive *rx, bool acl, uint8_t *data, size_t capacity)
{
    UTR_T *transfer = rx->transfer;
    if (!data || !capacity) {
        return USBH_ERR_INVALID_PARAM;
    }
    if (rx->pending) {
        if (!transfer->bIsTransferDone) {
            return 0;
        }
        rx->pending = false;
        if (transfer->status != USBH_OK || transfer->xfer_len > transfer->data_len) {
            reset_receive(rx);
            return transfer->status != USBH_OK ? transfer->status : USBH_ERR_INVALID_PARAM;
        }
        if (transfer->xfer_len <= rx->capacity - rx->received) {
            memcpy(rx->packet + rx->received, transfer->buff, transfer->xfer_len);
            rx->received += transfer->xfer_len;
        } else {
            ++rx->discarded;
            reset_receive(rx);
        }

        size_t header = acl ? 4 : 2;
        if (!rx->expected && rx->received >= header) {
            size_t payload = acl ? (size_t)rx->packet[2] | ((size_t)rx->packet[3] << 8) : rx->packet[1];
            rx->expected = header + payload;
        }
        // A USB short packet ends the HCI transfer. Discard bad framing at
        // that boundary without disabling the radio or unrelated controllers.
        if ((rx->expected && (rx->received > rx->expected || rx->expected > rx->capacity)) ||
            (transfer->xfer_len < transfer->data_len && rx->received && rx->received != rx->expected)) {
            ++rx->discarded;
            reset_receive(rx);
        }
    }

    int received = 0;
    if (rx->expected && rx->received == rx->expected) {
        if (capacity < rx->expected) {
            return USBH_ERR_INVALID_PARAM;
        }
        received = (int)rx->expected;
        memcpy(data, rx->packet, rx->expected);
        reset_receive(rx);
    }

    int result = xbox_usb_submit_transfer(transfer);
    rx->pending = result == USBH_OK;
    return received ? received : result == USBH_ERR_OHCI_EP_BUSY ? 0
                                                                 : result;
}

int xbox_hci_read_event(XboxBluetoothHci *radio, uint8_t *data, size_t capacity)
{
    return read_packet(&radio->event_rx, false, data, capacity);
}

int xbox_hci_read_acl(XboxBluetoothHci *radio, uint8_t *data, size_t capacity)
{
    return read_packet(&radio->acl_rx, true, data, capacity);
}

static int flush(UTR_T **slot)
{
    UTR_T *transfer = *slot;
    if (!transfer) {
        return USBH_OK;
    }
    if (!transfer->bIsTransferDone) {
        return USBH_ERR_OHCI_EP_BUSY;
    }

    int result = transfer->status;
    if (result == USBH_OK && transfer->xfer_len != transfer->data_len) {
        result = USBH_ERR_INVALID_PARAM;
    }
    xbox_usb_retire_transfer(slot, &retired);
    return result;
}

int xbox_hci_flush_command(XboxBluetoothHci *radio)
{
    return flush(&radio->command);
}

int xbox_hci_flush_acl(XboxBluetoothHci *radio)
{
    return flush(&radio->acl_tx);
}

static int send_packet(XboxBluetoothHci *radio, UTR_T **slot, EP_INFO_T *endpoint,
                       const uint8_t *data, size_t length)
{
    int result = flush(slot);
    if (result != USBH_OK) {
        return result;
    }
    UTR_T *transfer = xbox_usb_alloc_transfer(radio->device, endpoint, (uint32_t)length);
    if (!transfer) {
        return USBH_ERR_MEMORY_OUT;
    }
    *slot = transfer;
    memcpy(transfer->buff, data, length);
    if (!endpoint) {
        transfer->setup.bmRequestType = REQ_TYPE_OUT | REQ_TYPE_CLASS_DEV | REQ_TYPE_TO_DEV;
        transfer->setup.wLength = (uint16_t)length;
    }
    result = xbox_usb_submit_transfer(transfer);
    if (result != USBH_OK) {
        xbox_usb_retire_transfer(slot, &retired);
    }
    return result;
}

int xbox_hci_send_command(XboxBluetoothHci *radio, const uint8_t *data, size_t length)
{
    if (!data || length < 3 || length > XBOX_HCI_COMMAND_MAX || data[2] != length - 3) {
        return USBH_ERR_INVALID_PARAM;
    }
    return send_packet(radio, &radio->command, NULL, data, length);
}

int xbox_hci_send_acl(XboxBluetoothHci *radio, const uint8_t *data, size_t length)
{
    if (!data || length < 4 || length > XBOX_HCI_ACL_MAX ||
        ((size_t)data[2] | ((size_t)data[3] << 8)) != length - 4) {
        return USBH_ERR_INVALID_PARAM;
    }
    return send_packet(radio, &radio->acl_tx, radio->acl_out, data, length);
}
