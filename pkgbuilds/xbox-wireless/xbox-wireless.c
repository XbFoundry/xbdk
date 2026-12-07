// SPDX-License-Identifier: GPL-3.0-or-later
#include "xbox-wireless.h"

#include <nxdk/entropy.h>
#include <nxdk/storage.h>
#include <openssl/evp.h>
#include <openssl/rsa.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <windows.h>
#include <usb_xfer.h>

#include "gip.h"

enum {
    MICROSOFT_VENDOR = 0x045e,
    SLIM_ADAPTER = 0x02fe,
    WLAN_READ_SIZE = 4096, // Keep each receive in a single OHCI TD so a short packet completes it.
    USB_TIMEOUT_MS = 500,
    FIRMWARE_LIMIT = 128 * 1024,
    STARTUP_DISPLAY_MS = 34,
};

typedef struct WirelessReceive {
    EP_INFO_T *endpoint;
    UTR_T *transfer;
    uint32_t size;
    unsigned reads;
    bool pending;
} WirelessReceive;

struct xa_usb {
    UDEV_T *device;
    EP_INFO_T *out;
    WirelessReceive receive[2];
    struct xa_dongle radio;
    XboxWirelessGamepad pads[XBOX_WIRELESS_SLOTS];
    XboxWirelessStatus status;
    bool firmware_ready;
    u64 continue_at;
};

static struct xa_usb *adapter;
static UTR_T *retired;
static bool registered;
static unsigned next_connection_id;
static const char *image_path;
static char message[160];
int xa_debug;

void xa_log(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    message[strcspn(message, "\r\n")] = '\0';
}

void xa_sleep_ms(unsigned int milliseconds)
{
    Sleep(milliseconds);
}

u64 xa_now_ms(void)
{
    static DWORD previous;
    static u64 elapsed;
    const DWORD now = GetTickCount();
    elapsed += now - previous;
    previous = now;
    return elapsed;
}

int xa_random(void *buffer, int length)
{
    return length > 0 && getentropy(buffer, (size_t)length) == 0 ? 0 : -XA_EIO;
}

void xa_clear_secret(void *buffer, size_t length)
{
    OPENSSL_cleanse(buffer, length);
}

int xa_encrypt_premaster(const u8 *certificate, size_t length, const u8 secret[48], u8 ciphertext[256])
{
    // Legacy controllers carry the PKCS#1 key in a device certificate with an
    // empty subject. Decode the bounded RSA key directly for the GIP exchange.
    static const u8 rsa_sequence[] = {0x30, 0x82, 0x01, 0x0a};
    enum { RSA_KEY_SIZE = 270 };
    EVP_PKEY *key = NULL;
    for (size_t i = 0; i + RSA_KEY_SIZE <= length; ++i) {
        if (memcmp(certificate + i, rsa_sequence, sizeof(rsa_sequence)) != 0) {
            continue;
        }
        const u8 *cursor = certificate + i;
        key = d2i_PublicKey(EVP_PKEY_RSA, NULL, &cursor, RSA_KEY_SIZE);
        if (key && cursor == certificate + i + RSA_KEY_SIZE && EVP_PKEY_get_bits(key) == 2048) {
            break;
        }
        EVP_PKEY_free(key);
        key = NULL;
    }
    if (!key) {
        return -XA_EINVAL;
    }

    EVP_PKEY_CTX *context = EVP_PKEY_CTX_new(key, NULL);
    size_t size = 256;
    const bool ok = context && EVP_PKEY_encrypt_init(context) > 0 &&
                    EVP_PKEY_CTX_set_rsa_padding(context, RSA_PKCS1_PADDING) > 0 &&
                    EVP_PKEY_encrypt(context, ciphertext, &size, secret, 48) > 0 && size == 256;
    EVP_PKEY_CTX_free(context);
    EVP_PKEY_free(key);
    return ok ? 0 : -XA_EIO;
}

static int transfer_result(UTR_T *transfer)
{
    if (xbox_usb_submit_transfer(transfer) != USBH_OK) {
        return -XA_EIO;
    }
    const u64 start = xa_now_ms();
    while (!transfer->bIsTransferDone && xa_now_ms() - start < USB_TIMEOUT_MS) {
        Sleep(1);
    }
    if (!transfer->bIsTransferDone) {
        return -XA_ETIMEDOUT;
    }
    return transfer->status == USBH_OK && transfer->xfer_len <= transfer->data_len ? (int)transfer->xfer_len : -XA_EIO;
}

int xa_usb_ctrl(struct xa_usb *usb, u8 type, u8 request, u16 value, u16 index, void *data, u16 length)
{
    const bool input = (type & USB_DIR_IN) != 0;
    UTR_T *transfer = xbox_usb_alloc_transfer(usb->device, NULL, length);
    if (!transfer) {
        return -XA_ENOMEM;
    }
    transfer->setup.bmRequestType = type;
    transfer->setup.bRequest = request;
    transfer->setup.wValue = value;
    transfer->setup.wIndex = index;
    transfer->setup.wLength = length;
    if (!input && length) {
        memcpy(transfer->buff, data, length);
    }
    const int result = transfer_result(transfer);
    if (input && result > 0) {
        memcpy(data, transfer->buff, (size_t)result);
    }
    xbox_usb_retire_transfer(&transfer, &retired);
    return result;
}

static int bulk_out(struct xa_usb *usb, const void *data, uint32_t length)
{
    UTR_T *transfer = xbox_usb_alloc_transfer(usb->device, usb->out, length);
    if (!transfer) {
        return -XA_ENOMEM;
    }
    if (length) {
        memcpy(transfer->buff, data, length);
    }
    const int result = transfer_result(transfer);
    xbox_usb_retire_transfer(&transfer, &retired);
    return result == (int)length ? 0 : result < 0 ? result
                                                  : -XA_EIO;
}

int xa_usb_bulk_out(struct xa_usb *usb, u8 endpoint, const void *data, int length)
{
    if (endpoint != XA_MT_EP_OUT || length <= 0 || length > WLAN_READ_SIZE) {
        return -XA_EINVAL;
    }

    const int result = bulk_out(usb, data, (uint32_t)length);
    if (result) {
        return result;
    }
    // The pairing reply fills one full-speed USB packet. Delimit it before
    // sending another command so firmware can consume this message on its own.
    if (length % usb->out->wMaxPacketSize == 0) {
        return bulk_out(usb, NULL, 0);
    }
    return 0;
}

static XboxWirelessGamepad *gamepad_state(const struct xa_client *client)
{
    return &client->dongle->mt.usb->pads[client->wcid - 1];
}

static void gamepad_ready(struct gip_client *gip)
{
    XboxWirelessGamepad *pad = gamepad_state(gip->xc);
    pad->vendor = gip->vendor;
    pad->product = gip->product;
    pad->authenticated = true;
}

static void gamepad_input(struct gip_client *gip, const struct gip_gamepad_state *state)
{
    XboxWirelessGamepad *pad = gamepad_state(gip->xc);
    pad->vendor = gip->vendor;
    pad->product = gip->product;
    pad->buttons = state->buttons;
    pad->trigger_left = state->trigger_left;
    pad->trigger_right = state->trigger_right;
    pad->left_x = state->stick_left_x;
    pad->left_y = state->stick_left_y;
    pad->right_x = state->stick_right_x;
    pad->right_y = state->stick_right_y;
    pad->guide = state->guide;
    pad->has_share = gip->share_tail_size != 0;
    pad->share = state->share;
    ++pad->reports;
}

static void gamepad_gone(struct gip_client *gip)
{
    XboxWirelessGamepad *pad = gamepad_state(gip->xc);
    // GIP can turn off while its radio slot is still associated.
    *pad = (XboxWirelessGamepad){.connection_id = pad->connection_id};
}

static const struct gip_ops gamepad_ops = {gamepad_ready, gamepad_input, gamepad_gone};

static void client_added(struct xa_client *client)
{
    if (++next_connection_id == 0) {
        ++next_connection_id;
    }
    *gamepad_state(client) = (XboxWirelessGamepad){.connection_id = next_connection_id};
    client->priv = gip_client_new(client, &gamepad_ops, NULL);
}

static void client_removed(struct xa_client *client)
{
    gip_client_free(client->priv);
    *gamepad_state(client) = (XboxWirelessGamepad){0};
}

static void client_data(struct xa_client *client, const u8 *data, int length)
{
    struct gip_client *gip = client->priv;
    if (gip) {
        gip_rx(gip, data, length);
    }
}

static const struct xa_dongle_ops radio_ops = {client_added, client_removed, client_data};

static bool queue_read(struct xa_usb *usb, WirelessReceive *receive)
{
    if (!receive->transfer) {
        receive->transfer = xbox_usb_alloc_transfer(usb->device, receive->endpoint, receive->size);
        if (!receive->transfer) {
            return false;
        }
    }

    receive->pending = xbox_usb_submit_transfer(receive->transfer) == USBH_OK;
    return receive->pending;
}

static void read_packets(struct xa_usb *usb, WirelessReceive *receive)
{
    if (receive->pending) {
        UTR_T *transfer = receive->transfer;
        if (!transfer->bIsTransferDone) {
            return;
        }
        if (transfer->status != USBH_OK || transfer->xfer_len > receive->size) {
            xa_log("USB receive error on %02x (%d)\n", receive->endpoint->bEndpointAddress, transfer->status);
            usb->status = XBOX_WIRELESS_FAILED;
            return;
        }
        if (transfer->xfer_len) {
            ++receive->reads;
            xa_dongle_rx(&usb->radio, transfer->buff, (int)transfer->xfer_len);
        }
    }
    queue_read(usb, receive);
}

static uint8_t *read_image(uint32_t *size)
{
    FILE *file = image_path ? fopen(image_path, "rb") : nxOpenXboxWirelessFirmware();
    if (!file) {
        return NULL;
    }
    uint8_t *image = NULL;
    if (fseek(file, 0, SEEK_END) == 0) {
        const long length = ftell(file);
        if (length >= XA_MT_FW_HDR_LEN && length <= FIRMWARE_LIMIT && fseek(file, 0, SEEK_SET) == 0) {
            image = malloc((size_t)length);
            if (image && fread(image, 1, (size_t)length, file) == (size_t)length) {
                const uint32_t available = (uint32_t)length - XA_MT_FW_HDR_LEN;
                const uint32_t instructions = get_le32(image);
                if (instructions > 0 && instructions <= available && get_le32(image + 4) == available - instructions) {
                    *size = (uint32_t)length;
                }
            }
        }
    }
    fclose(file);
    if (!*size) {
        free(image);
        image = NULL;
    }
    return image;
}

static void load_firmware(struct xa_usb *usb)
{
    uint32_t size = 0;
    uint8_t *image = read_image(&size);
    if (!image) {
        xa_log("Missing or invalid " NXDK_XBOX_WIRELESS_FIRMWARE "\n");
        usb->status = image_path ? XBOX_WIRELESS_FAILED : XBOX_WIRELESS_FIRMWARE_REQUIRED;
        return;
    }
    const int firmware = xa_mt_load_firmware(&usb->radio.mt, image, size);
    free(image);
    if (firmware == XA_MT_REENUMERATE) {
        xa_log("Waiting for the adapter to reconnect\n");
        // A fresh USB interface will resume startup when the adapter returns.
        usb->status = XBOX_WIRELESS_DISCONNECTED;
        return;
    }
    if (firmware) {
        xa_log("Firmware startup failed (%d)\n", firmware);
        usb->status = XBOX_WIRELESS_FAILED;
        return;
    }

    usb->firmware_ready = true;
    usb->continue_at = xa_now_ms() + STARTUP_DISPLAY_MS;
    xa_log("Firmware running. Starting the radio.\n");
}

static void start_radio(struct xa_usb *usb)
{
    // Give startup messages a receive request before the MCU begins sending.
    if (!queue_read(usb, &usb->receive[0]) || !queue_read(usb, &usb->receive[1])) {
        xa_log("Could not queue radio USB reads\n");
        usb->status = XBOX_WIRELESS_FAILED;
        return;
    }
    const int status = xa_dongle_start(&usb->radio);
    if (status) {
        xa_log("Radio startup failed (%d)\n", status);
        usb->status = XBOX_WIRELESS_FAILED;
        return;
    }
    usb->status = XBOX_WIRELESS_READY;
    xa_log("Radio ready. Use controller sync to pair.\n");
}

static EP_INFO_T *find_bulk(IFACE_T *interface, uint8_t address)
{
    EP_INFO_T *ep = usbh_iface_find_ep(interface, address, 0);
    return ep && (ep->bmAttributes & EP_ATTR_TT_MASK) == EP_ATTR_TT_BULK && ep->wMaxPacketSize &&
                   ep->wMaxPacketSize <= 64
               ? ep
               : NULL;
}

static int probe(IFACE_T *interface)
{
    UDEV_T *device = interface->udev;
    if (adapter || device->descriptor.idVendor != MICROSOFT_VENDOR ||
        device->descriptor.idProduct != SLIM_ADAPTER || device->speed != SPEED_FULL ||
        interface->if_num || interface->aif->ifd->bAlternateSetting) {
        return USBH_ERR_NOT_MATCHED;
    }
    EP_INFO_T *out = find_bulk(interface, XA_MT_EP_OUT);
    EP_INFO_T *command = find_bulk(interface, USB_DIR_IN | XA_MT_EP_IN_CMD);
    EP_INFO_T *wlan = find_bulk(interface, USB_DIR_IN | XA_MT_EP_IN_WLAN);
    if (!out || !command || !wlan) {
        return USBH_ERR_NOT_MATCHED;
    }
    struct xa_usb *usb = calloc(1, sizeof(*usb));
    if (!usb) {
        return USBH_ERR_MEMORY_OUT;
    }
    usb->device = device;
    usb->out = out;
    usb->receive[0] = (WirelessReceive){.endpoint = command, .size = XA_DONGLE_LEN_CMD_PKT};
    usb->receive[1] = (WirelessReceive){.endpoint = wlan, .size = WLAN_READ_SIZE};
    usb->radio.mt.usb = usb;
    usb->radio.ops = &radio_ops;
    usb->status = XBOX_WIRELESS_STARTING;
    usb->continue_at = xa_now_ms() + STARTUP_DISPLAY_MS;
    xa_log("Looking for " NXDK_XBOX_WIRELESS_FIRMWARE "\n");
    interface->context = usb;
    adapter = usb;
    return USBH_OK;
}

static void disconnect(IFACE_T *interface)
{
    struct xa_usb *usb = interface->context;
    adapter = NULL;
    for (size_t i = 0; i < ARRAY_SIZE(usb->receive); ++i) {
        xbox_usb_retire_transfer(&usb->receive[i].transfer, &retired);
    }
    for (size_t i = 0; i < ARRAY_SIZE(usb->radio.clients); ++i) {
        struct xa_client *client = usb->radio.clients[i];
        if (client) {
            client_removed(client);
            free(client);
        }
    }
    free(usb);
}

static UDEV_DRV_T driver = {probe, disconnect, NULL, NULL};

bool xbox_wireless_register(const char *firmware_path)
{
    if (registered || usbh_register_driver(&driver) != USBH_OK) {
        return false;
    }
    image_path = firmware_path;
    registered = true;
    return true;
}

void xbox_wireless_poll(void)
{
    xbox_usb_reap_transfers(&retired);
    struct xa_usb *usb = adapter;
    if (!usb) {
        return;
    }
    if (usb->status == XBOX_WIRELESS_STARTING && xa_now_ms() >= usb->continue_at) {
        if (usb->firmware_ready) {
            start_radio(usb);
        } else {
            load_firmware(usb);
        }
    }
    if (usb->status == XBOX_WIRELESS_FAILED) {
        for (size_t i = 0; i < ARRAY_SIZE(usb->receive); ++i) {
            xbox_usb_retire_transfer(&usb->receive[i].transfer, &retired);
        }
    }
    if (usb->status != XBOX_WIRELESS_READY) {
        return;
    }
    for (size_t i = 0; i < ARRAY_SIZE(usb->receive) && usb->status == XBOX_WIRELESS_READY; ++i) {
        read_packets(usb, &usb->receive[i]);
    }
    if (usb->status != XBOX_WIRELESS_READY) {
        return;
    }
    xa_dongle_poll(&usb->radio);
    for (size_t i = 0; i < ARRAY_SIZE(usb->radio.clients); ++i) {
        const struct xa_client *client = usb->radio.clients[i];
        if (client && client->priv) {
            gip_poll(client->priv);
        }
    }
}

void xbox_wireless_stop(void)
{
    if (adapter && adapter->status == XBOX_WIRELESS_READY) {
        xa_dongle_stop(&adapter->radio);
        adapter->status = XBOX_WIRELESS_DISCONNECTED;
    }
}

bool xbox_wireless_retry_firmware(void)
{
    if (!adapter || adapter->status != XBOX_WIRELESS_FIRMWARE_REQUIRED) {
        return false;
    }
    adapter->status = XBOX_WIRELESS_STARTING;
    adapter->continue_at = xa_now_ms() + STARTUP_DISPLAY_MS;
    return true;
}

XboxWirelessStatus xbox_wireless_status(void)
{
    if (!adapter) {
        return XBOX_WIRELESS_DISCONNECTED;
    }
    return adapter->status == XBOX_WIRELESS_READY && adapter->radio.pairing ? XBOX_WIRELESS_PAIRING : adapter->status;
}

const char *xbox_wireless_message(void)
{
    return adapter ? message : "";
}

bool xbox_wireless_diagnostics(XboxWirelessDiagnostics *diagnostics)
{
    if (!diagnostics || !adapter) {
        return false;
    }
    const struct xa_dongle *radio = &adapter->radio;
    *diagnostics = (XboxWirelessDiagnostics){
        .pair_requests = radio->pair_requests,
        .pair_replies = radio->pair_replies,
        .association_requests = radio->association_requests,
        .channel = radio->mt.channel ? radio->mt.channel->index : 0,
        .command_reads = adapter->receive[0].reads,
        .wlan_reads = adapter->receive[1].reads,
    };
    return true;
}

bool xbox_wireless_read(unsigned slot, XboxWirelessGamepad *state)
{
    if (!state || !adapter || adapter->status != XBOX_WIRELESS_READY ||
        slot >= XBOX_WIRELESS_SLOTS || !adapter->radio.clients[slot]) {
        return false;
    }
    *state = adapter->pads[slot];
    return true;
}

bool xbox_wireless_rumble(unsigned slot, uint8_t left, uint8_t right, uint8_t lt, uint8_t rt)
{
    if (!adapter || adapter->status != XBOX_WIRELESS_READY || slot >= XBOX_WIRELESS_SLOTS) {
        return false;
    }
    const struct xa_client *client = adapter->radio.clients[slot];
    if (!client || !client->priv || !adapter->pads[slot].authenticated) {
        return false;
    }
    gip_set_rumble(client->priv, left, right, lt, rt);
    return true;
}
