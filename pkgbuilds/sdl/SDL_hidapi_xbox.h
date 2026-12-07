/*
  SPDX-License-Identifier: Zlib
  USB and Bluetooth Classic HIDAPI backend for the original Xbox.
*/

#define HAVE_PLATFORM_BACKEND 1
#define udev_ctx 1

#include "../nxdk/joystick/SDL_xboxjoystick.h"
#include "../joystick/usb_ids.h"
#include <btgamepad.h>
#include <usbh_lib.h>

enum {
    XBOX_USB_PACKET_SIZE = 64,
    XBOX_USB_CONTROL_SIZE = 4096,
    XBOX_USB_PENDING_READS = 8,
    XBOX_USB_PUCK_READS_PER_SLOT = 2,
    XBOX_USB_TIMEOUT_MS = 100,
    XBOX_HID_DESCRIPTOR = 0x21,
    XBOX_HID_REPORT_DESCRIPTOR = 0x22,
    XBOX_HID_GET_REPORT = 0x01,
    XBOX_HID_SET_REPORT = 0x09,
    XBOX_HID_INPUT = 1,
    XBOX_HID_OUTPUT = 2,
    XBOX_HID_FEATURE = 3
};

typedef struct XboxHIDInterface {
    IFACE_T *iface;
    EP_INFO_T *in;
    EP_INFO_T *out;
    struct hid_device_info info;
    char path[32];
    wchar_t manufacturer[128];
    wchar_t product[128];
    wchar_t serial[128];
    Uint16 language;
    Uint8 *descriptor;
    int descriptor_size;
    hid_device *open;
    struct XboxHIDInterface *next;
} XboxHIDInterface;

typedef struct XboxHIDBluetooth {
    unsigned connection;
    Uint16 vendor;
    Uint16 product;
    Uint16 version;
    char path[32];
    wchar_t name[XBOX_BT_NAME_CAPACITY];
    wchar_t address[13];
    hid_device *open;
    bool probing_sony;
    bool tried_sony;
} XboxHIDBluetooth;

struct hid_device_ {
    XboxHIDInterface *interface;
    unsigned bluetooth_connection;
    struct hid_device_info *info;
    UTR_T *reads[XBOX_USB_PENDING_READS];
    unsigned int read_count;
    unsigned int read_index;
    bool nonblocking;
    const wchar_t *error;
};

// All interface and transfer state is protected by the shared USB mutex.
// The OHCI DPC owns pending UTRs until it sets bIsTransferDone, including during cancellation.
static XboxHIDInterface *xbox_hid_interfaces;
static XboxHIDBluetooth xbox_hid_bluetooth[XBOX_BT_GAMEPAD_SLOTS];
static UTR_T *xbox_hid_retired;
static Uint32 xbox_hid_generation = 1;

static void XboxHID_FreeTransfer(UTR_T *transfer)
{
    usbh_free_mem(transfer->buff, (int)transfer->data_len);
    free_utr(transfer);
}

static void XboxHID_ReapTransfers(void)
{
    UTR_T **next = &xbox_hid_retired;
    while (*next) {
        UTR_T *transfer = *next;
        if (transfer->bIsTransferDone) {
            *next = transfer->next;
            XboxHID_FreeTransfer(transfer);
        } else {
            next = &transfer->next;
        }
    }
}

static void XboxHID_ReleaseTransfer(UTR_T *transfer)
{
    if (!transfer) {
        return;
    }
    if (transfer->bIsTransferDone) {
        XboxHID_FreeTransfer(transfer);
    } else {
        transfer->next = xbox_hid_retired;
        xbox_hid_retired = transfer;
    }
}

static UTR_T *XboxHID_AllocateTransfer(UDEV_T *udev, size_t length)
{
    UTR_T *transfer = alloc_utr(udev);
    if (!transfer) {
        return NULL;
    }
    transfer->data_len = (Uint32)length;
    transfer->bIsTransferDone = 1;
    if (length) {
        transfer->buff = usbh_alloc_mem((int)length);
        if (!transfer->buff) {
            free_utr(transfer);
            return NULL;
        }
    }
    return transfer;
}

static bool XboxHID_Wait(UTR_T *transfer, Uint64 deadline)
{
    while (!transfer->bIsTransferDone && SDL_GetTicks() < deadline) {
        SDL_Delay(1);
    }
    return transfer->bIsTransferDone;
}

static int XboxHID_Control(UDEV_T *udev, Uint8 type, Uint8 request, Uint16 value,
                           Uint16 index, void *data, size_t length)
{
    const bool read = (type & REQ_TYPE_IN) != 0;
    UTR_T *transfer;
    int result;

    if (length > XBOX_USB_CONTROL_SIZE) {
        return USBH_ERR_INVALID_PARAM;
    }
    transfer = XboxHID_AllocateTransfer(udev, length);
    if (!transfer) {
        return USBH_ERR_MEMORY_OUT;
    }
    transfer->setup.bmRequestType = type;
    transfer->setup.bRequest = request;
    transfer->setup.wValue = value;
    transfer->setup.wIndex = index;
    transfer->setup.wLength = (Uint16)length;
    if (!read && length) {
        SDL_memcpy(transfer->buff, data, length);
    }

    transfer->bIsTransferDone = 0;
    result = udev->hc_driver->ctrl_xfer(transfer);
    if (result != USBH_OK) {
        transfer->bIsTransferDone = 1;
    } else if (!XboxHID_Wait(transfer, SDL_GetTicks() + XBOX_USB_TIMEOUT_MS)) {
        usbh_quit_utr(transfer);
        result = USBH_ERR_TIMEOUT;
    } else if (transfer->status != USBH_OK) {
        result = transfer->status;
    } else if (transfer->xfer_len > length) {
        result = USBH_ERR_DATA_BUFF;
    } else {
        result = (int)transfer->xfer_len;
        if (read && result > 0) {
            SDL_memcpy(data, transfer->buff, result);
        }
    }
    XboxHID_ReleaseTransfer(transfer);
    return result;
}

static int XboxHID_GetString(XboxHIDInterface *interface, Uint8 index, wchar_t *string, size_t capacity)
{
    Uint8 descriptor[255];
    int size;

    if (!capacity) {
        return -1;
    }
    string[0] = 0;
    if (!index) {
        return 0;
    }
    size = XboxHID_Control(interface->iface->udev, REQ_TYPE_IN | REQ_TYPE_TO_DEV, USB_REQ_GET_DESCRIPTOR,
                           (USB_DT_STRING << 8) | index, interface->language, descriptor, sizeof(descriptor));
    if (size < 2 || descriptor[0] < 2 || descriptor[1] != USB_DT_STRING) {
        return -1;
    }
    size_t count = SDL_min((SDL_min(size, descriptor[0]) - 2) / 2, (int)capacity - 1);
    for (size_t i = 0; i < count; ++i) {
        string[i] = (wchar_t)(descriptor[2 + 2 * i] | (descriptor[3 + 2 * i] << 8));
    }
    string[count] = 0;
    return 0;
}

static void XboxHID_GetReportDescriptor(XboxHIDInterface *interface)
{
    const IFACE_T *iface = interface->iface;
    const Uint8 *config = iface->udev->cfd_buff;
    const Uint8 *limit = config + ((const DESC_CONF_T *)config)->wTotalLength;
    const Uint8 *cursor = (const Uint8 *)iface->aif->ifd;
    cursor += cursor[0];
    while (limit - cursor >= 2 && cursor[0] >= 2 && cursor[0] <= limit - cursor &&
           cursor[1] != USB_DT_INTERFACE && cursor[1] != USB_DT_ENDPOINT) {
        if (cursor[1] == XBOX_HID_DESCRIPTOR && cursor[0] >= 9) {
            for (int offset = 6; offset + 2 < cursor[0]; offset += 3) {
                if (cursor[offset] == XBOX_HID_REPORT_DESCRIPTOR) {
                    int size = cursor[offset + 1] | (cursor[offset + 2] << 8);
                    if (size > 0 && size <= HID_API_MAX_REPORT_DESCRIPTOR_SIZE) {
                        interface->descriptor = SDL_malloc(size);
                        if (interface->descriptor) {
                            interface->descriptor_size = XboxHID_Control(
                                iface->udev, REQ_TYPE_IN | REQ_TYPE_TO_IFACE, USB_REQ_GET_DESCRIPTOR,
                                XBOX_HID_REPORT_DESCRIPTOR << 8, iface->if_num, interface->descriptor, size);
                        }
                    }
                    return;
                }
            }
        }
        cursor += cursor[0];
    }
}

static bool XboxHID_HasGamepadUsage(XboxHIDInterface *interface)
{
    Uint32 page = 0, usage = 0;
    int depth = 0;
    const Uint8 *descriptor = interface->descriptor;
    const int size = interface->descriptor_size;

    for (int offset = 0; offset < size;) {
        Uint8 prefix = descriptor[offset++];
        int length = prefix & 3;
        Uint32 value = 0;
        if (prefix == 0xFE) {
            if (size - offset < 2 || descriptor[offset] > size - offset - 2) {
                break;
            }
            offset += descriptor[offset] + 2;
            continue;
        }
        if (length == 3) {
            length = 4;
        }
        if (length > size - offset) {
            break;
        }
        for (int i = 0; i < length; ++i) {
            value |= (Uint32)descriptor[offset++] << (8 * i);
        }
        switch (prefix & 0xFC) {
        case 0x04: // Usage Page
            page = value;
            break;
        case 0x08: // Usage
            usage = length == 4 ? value : (page << 16) | value;
            break;
        case 0xA0:                            // Collection
            if (depth++ == 0 && value == 1) { // Application
                Uint16 usage_page = (Uint16)(usage >> 16);
                Uint16 id = (Uint16)usage;
                if ((usage_page == USB_USAGEPAGE_GENERIC_DESKTOP &&
                     (id == USB_USAGE_GENERIC_JOYSTICK || id == USB_USAGE_GENERIC_GAMEPAD ||
                      id == USB_USAGE_GENERIC_MULTIAXISCONTROLLER)) ||
                    (interface->info.vendor_id == USB_VENDOR_VALVE && usage_page >= 0xFF00)) {
                    interface->info.usage_page = usage_page;
                    interface->info.usage = id;
                    return true;
                }
            }
            usage = 0;
            break;
        case 0xC0: // End Collection
            if (depth > 0) {
                --depth;
            }
            usage = 0;
            break;
        default:
            if ((prefix & 0x0C) == 0) { // Other main items consume local usages.
                usage = 0;
            }
            break;
        }
    }
    return false;
}

static bool XboxHID_IsXboxInterface(const DESC_DEV_T *device, const DESC_IF_T *iface)
{
    const bool receiver = device->idVendor == USB_VENDOR_MICROSOFT &&
                          (device->idProduct == USB_PRODUCT_XBOX360_WIRELESS_RECEIVER ||
                           device->idProduct == USB_PRODUCT_XBOX360_WIRELESS_RECEIVER_THIRDPARTY1 ||
                           device->idProduct == USB_PRODUCT_XBOX360_WIRELESS_RECEIVER_THIRDPARTY2);
    return iface->bInterfaceClass == 0xFF &&
           ((iface->bInterfaceSubClass == 93 &&
             (iface->bInterfaceProtocol == 1 || iface->bInterfaceProtocol == 129)) ||
            (iface->bInterfaceSubClass == 71 && iface->bInterfaceProtocol == 208 &&
             iface->bInterfaceNumber == 0) ||
            (receiver && iface->bInterfaceProtocol == 0));
}

static bool XboxHID_IsPuckSlot(const DESC_DEV_T *device, const DESC_IF_T *iface)
{
    return device->idVendor == USB_VENDOR_VALVE &&
           (device->idProduct == USB_PRODUCT_VALVE_STEAM_PROTEUS_DONGLE ||
            device->idProduct == USB_PRODUCT_VALVE_STEAM_NEREID_DONGLE) &&
           iface->bInterfaceNumber >= 2 && iface->bInterfaceNumber <= 5;
}

static int XboxHID_Probe(IFACE_T *iface)
{
    const DESC_IF_T *description = iface->aif->ifd;
    const DESC_DEV_T *device = &iface->udev->descriptor;
    const bool hid = description->bInterfaceClass == USB_CLASS_HID && description->bInterfaceSubClass == 0;
    EP_INFO_T *in = usbh_iface_find_ep(iface, 0, EP_ADDR_DIR_IN | EP_ATTR_TT_INT);
    Uint8 languages[32];
    XboxHIDInterface *interface;

    if (!in || !in->wMaxPacketSize || in->wMaxPacketSize > XBOX_USB_PACKET_SIZE ||
        (!hid && !XboxHID_IsXboxInterface(device, description))) {
        return USBH_ERR_NOT_MATCHED;
    }
    interface = SDL_calloc(1, sizeof(*interface));
    if (!interface) {
        return USBH_ERR_MEMORY_OUT;
    }
    interface->iface = iface;
    interface->in = in;
    interface->out = usbh_iface_find_ep(iface, 0, EP_ADDR_DIR_OUT | EP_ATTR_TT_INT);
    interface->info.vendor_id = device->idVendor;
    interface->info.product_id = device->idProduct;
    interface->info.release_number = device->bcdDevice;
    interface->info.interface_number = description->bInterfaceNumber;
    interface->info.interface_class = description->bInterfaceClass;
    interface->info.interface_subclass = description->bInterfaceSubClass;
    interface->info.interface_protocol = description->bInterfaceProtocol;
    interface->info.bus_type = HID_API_BUS_USB;
    if (hid) {
        XboxHID_GetReportDescriptor(interface);
        // SDL's Triton driver identifies Puck slots by USB interface number.
        // Keep those slots available when their HID report descriptor cannot be read.
        if (!XboxHID_HasGamepadUsage(interface) && !XboxHID_IsPuckSlot(device, description)) {
            SDL_free(interface->descriptor);
            SDL_free(interface);
            return USBH_ERR_NOT_MATCHED;
        }
    }
    if (device->iManufacturer || device->iProduct || device->iSerialNumber) {
        int size = XboxHID_Control(iface->udev, REQ_TYPE_IN | REQ_TYPE_TO_DEV, USB_REQ_GET_DESCRIPTOR,
                                   USB_DT_STRING << 8, 0, languages, sizeof(languages));
        interface->language = size >= 4 ? (languages[2] | (languages[3] << 8)) : 0x0409;
        XboxHID_GetString(interface, device->iManufacturer, interface->manufacturer, SDL_arraysize(interface->manufacturer));
        XboxHID_GetString(interface, device->iProduct, interface->product, SDL_arraysize(interface->product));
        XboxHID_GetString(interface, device->iSerialNumber, interface->serial, SDL_arraysize(interface->serial));
    }
    // A new generation distinguishes a replacement from the previous device at the same address.
    SDL_snprintf(interface->path, sizeof(interface->path), "xbox-usb:%08x:%u:%u",
                 ++xbox_hid_generation, (unsigned)iface->udev->dev_num, (unsigned)iface->if_num);
    interface->info.path = interface->path;
    interface->info.manufacturer_string = interface->manufacturer;
    interface->info.product_string = interface->product;
    interface->info.serial_number = interface->serial;
    interface->next = xbox_hid_interfaces;
    xbox_hid_interfaces = interface;
    iface->context = interface;
    return USBH_OK;
}

static void XboxHID_Stop(hid_device *device)
{
    XboxHIDInterface *interface = device->interface;
    usbh_quit_xfer(interface->iface->udev, interface->in);
    if (interface->out) {
        usbh_quit_xfer(interface->iface->udev, interface->out);
    }
    for (int i = 0; i < XBOX_USB_PENDING_READS; ++i) {
        XboxHID_ReleaseTransfer(device->reads[i]);
        device->reads[i] = NULL;
    }
    interface->open = NULL;
    device->interface = NULL;
}

static void XboxHID_Disconnect(IFACE_T *iface)
{
    XboxHIDInterface *interface = iface->context;
    XboxHIDInterface **next = &xbox_hid_interfaces;
    if (interface->open) {
        XboxHID_Stop(interface->open);
    }
    while (*next != interface) {
        next = &(*next)->next;
    }
    *next = interface->next;
    SDL_free(interface->descriptor);
    SDL_free(interface);
    ++xbox_hid_generation;
}

static UDEV_DRV_T xbox_hid_driver = {
    XboxHID_Probe, XboxHID_Disconnect, NULL, NULL};

bool SDL_XBOX_RegisterHID(void)
{
    return usbh_register_driver(&xbox_hid_driver) == USBH_OK;
}

static bool XboxHID_IdentifyBluetooth(XboxHIDBluetooth *slot, const XboxBluetoothGamepad *state)
{
    if (state->vendor_id && state->product_id) {
        slot->vendor = state->vendor_id;
        slot->product = state->product_id;
        slot->version = state->version;
        return true;
    }
    if (SDL_strcmp(state->name, "Xbox Wireless Controller") == 0) {
        slot->vendor = USB_VENDOR_MICROSOFT;
        slot->product = USB_PRODUCT_XBOX_ONE_S_REV2_BLUETOOTH;
    } else if (SDL_strcmp(state->name, "Pro Controller") == 0) {
        slot->vendor = USB_VENDOR_NINTENDO;
        slot->product = USB_PRODUCT_NINTENDO_SWITCH_PRO;
    } else if (SDL_strcmp(state->name, "DualSense Wireless Controller") == 0) {
        slot->vendor = USB_VENDOR_SONY;
        slot->product = USB_PRODUCT_SONY_DS5;
    } else if (SDL_strcmp(state->name, "DualSense Edge Wireless Controller") == 0) {
        slot->vendor = USB_VENDOR_SONY;
        slot->product = USB_PRODUCT_SONY_DS5_EDGE;
    } else if (SDL_strcmp(state->name, "Wireless Controller") == 0) {
        // Both DualShock 4 and some DualSense firmware use this name.
        // Their full Bluetooth reports differ. For basic input mode, probe the
        // DualSense firmware feature report before selecting the SDL driver.
        static const Uint8 firmware = 0x20;
        if (slot->probing_sony) {
            Uint8 data[XBOX_BT_HID_REPORT_CAPACITY];
            const int result = xbox_bt_gamepads_report_result(slot->connection, data, sizeof(data));
            if (!result) {
                return false;
            }
            slot->probing_sony = false;
            if (result >= 46) {
                slot->product = USB_PRODUCT_SONY_DS5;
            }
        }
        if (state->report_size == 78 && state->report[0] == 0x31) {
            slot->product = USB_PRODUCT_SONY_DS5;
        } else if (state->report_size > 10 && state->report[0] == 0x11) {
            slot->product = USB_PRODUCT_SONY_DS4;
        } else if (!slot->product && slot->tried_sony && state->report_size >= 10 && state->report[0] == 0x01) {
            slot->product = USB_PRODUCT_SONY_DS4;
        }
        if (!slot->product && !slot->tried_sony) {
            slot->tried_sony = slot->probing_sony =
                xbox_bt_gamepads_request_report(slot->connection, XBOX_HID_FEATURE, true, &firmware, 1);
        }
        if (!slot->product) {
            return false;
        }
        slot->vendor = USB_VENDOR_SONY;
    }
    return slot->product != 0;
}

static void XboxHID_UpdateBluetooth(void)
{
    for (unsigned i = 0; i < SDL_arraysize(xbox_hid_bluetooth); ++i) {
        XboxHIDBluetooth *slot = &xbox_hid_bluetooth[i];
        XboxBluetoothGamepad state;
        const bool connected = xbox_bt_gamepads_read(i, &state);
        if (!connected || slot->connection != state.connection_id) {
            if (slot->product) {
                ++xbox_hid_generation;
            }
            SDL_zero(*slot);
        }
        if (!connected || slot->product) {
            continue;
        }
        slot->connection = state.connection_id;
        if (!XboxHID_IdentifyBluetooth(slot, &state)) {
            continue;
        }
        SDL_snprintf(slot->path, sizeof(slot->path), "xbox-bt:%u", slot->connection);
        for (size_t n = 0; n < SDL_arraysize(slot->name) - 1 && state.name[n]; ++n) {
            slot->name[n] = (unsigned char)state.name[n];
        }
        static const wchar_t hex[] = L"0123456789ABCDEF";
        for (unsigned n = 0; n < XBOX_BT_ADDRESS_SIZE; ++n) {
            const Uint8 b = state.address[XBOX_BT_ADDRESS_SIZE - n - 1];
            slot->address[2 * n] = hex[b >> 4];
            slot->address[2 * n + 1] = hex[b & 15];
        }
        ++xbox_hid_generation;
    }
}

static Uint32 SDL_XBOX_HIDDeviceChangeCount(void)
{
    SDL_XBOX_PollUSB();
    SDL_XBOX_LockUSB();
    XboxHID_ReapTransfers();
    XboxHID_UpdateBluetooth();
    Uint32 generation = xbox_hid_generation ? xbox_hid_generation : 1;
    SDL_XBOX_UnlockUSB();
    return generation;
}

static int hid_init(void)
{
    return SDL_XBOX_InitUSB() ? 0 : -1;
}

static int hid_exit(void)
{
    // The same host stays available to the XID driver and other USB classes.
    SDL_XBOX_LockUSB();
    XboxHID_ReapTransfers();
    SDL_XBOX_UnlockUSB();
    return 0;
}

static void hid_free_enumeration(struct hid_device_info *info)
{
    while (info) {
        struct hid_device_info *next = info->next;
        SDL_free(info->path);
        SDL_free(info->manufacturer_string);
        SDL_free(info->product_string);
        SDL_free(info->serial_number);
        SDL_free(info);
        info = next;
    }
}

static struct hid_device_info *XboxHID_CopyInfo(const struct hid_device_info *source)
{
    struct hid_device_info *info = SDL_malloc(sizeof(*info));
    if (info) {
        *info = *source;
        info->next = NULL;
        info->path = SDL_strdup(source->path);
        info->manufacturer_string = SDL_wcsdup(source->manufacturer_string);
        info->product_string = SDL_wcsdup(source->product_string);
        info->serial_number = SDL_wcsdup(source->serial_number);
        if (!info->path || !info->manufacturer_string || !info->product_string || !info->serial_number) {
            hid_free_enumeration(info);
            info = NULL;
        }
    }
    return info;
}

static struct hid_device_info *XboxHID_CopyBluetoothInfo(XboxHIDBluetooth *slot)
{
    const struct hid_device_info info = {
        .path = slot->path,
        .vendor_id = slot->vendor,
        .product_id = slot->product,
        .release_number = slot->version,
        .manufacturer_string = L"",
        .product_string = slot->name,
        .serial_number = slot->address,
        .usage_page = 1,
        .usage = 5,
        .interface_number = -1,
        .bus_type = HID_API_BUS_BLUETOOTH,
    };
    return XboxHID_CopyInfo(&info);
}

static struct hid_device_info *hid_enumerate(unsigned short vendor_id, unsigned short product_id)
{
    struct hid_device_info *list = NULL;
    struct hid_device_info **tail = &list;

    SDL_XBOX_PollUSB();
    SDL_XBOX_LockUSB();
    for (XboxHIDInterface *interface = xbox_hid_interfaces; interface; interface = interface->next) {
        const struct hid_device_info *info = &interface->info;
        if ((vendor_id && info->vendor_id != vendor_id) || (product_id && info->product_id != product_id) ||
            HIDAPI_IGNORE_DEVICE(info->bus_type, info->vendor_id, info->product_id,
                                 info->usage_page, info->usage, false, false)) {
            continue;
        }
        *tail = XboxHID_CopyInfo(info);
        if (!*tail) {
            break;
        }
        tail = &(*tail)->next;
    }
    XboxHID_UpdateBluetooth();
    for (unsigned i = 0; i < SDL_arraysize(xbox_hid_bluetooth); ++i) {
        XboxHIDBluetooth *slot = &xbox_hid_bluetooth[i];
        if (!slot->product || (vendor_id && slot->vendor != vendor_id) ||
            (product_id && slot->product != product_id) ||
            HIDAPI_IGNORE_DEVICE(HID_API_BUS_BLUETOOTH, slot->vendor, slot->product, 1, 5, false, false)) {
            continue;
        }
        *tail = XboxHID_CopyBluetoothInfo(slot);
        if (!*tail) {
            break;
        }
        tail = &(*tail)->next;
    }
    SDL_XBOX_UnlockUSB();
    return list;
}

static int XboxHID_Submit(UTR_T *transfer)
{
    transfer->xfer_len = 0;
    transfer->bIsTransferDone = 0;
    int result = usbh_int_xfer(transfer);
    if (result != USBH_OK) {
        transfer->bIsTransferDone = 1;
    }
    return result;
}

static hid_device *XboxHID_Open(XboxHIDInterface *interface)
{
    if (interface->open) {
        SDL_SetError("Xbox USB gamepad interface is already open");
        return NULL;
    }
    hid_device *device = SDL_calloc(1, sizeof(*device));
    if (!device) {
        SDL_OutOfMemory();
        return NULL;
    }
    device->info = XboxHID_CopyInfo(&interface->info);
    if (!device->info) {
        SDL_free(device);
        SDL_OutOfMemory();
        return NULL;
    }
    device->interface = interface;
    interface->open = device;
    // A Puck opens four slots even when only one is paired. Give each a small
    // queue so idle slots leave host descriptors available for control traffic.
    const unsigned reads = XboxHID_IsPuckSlot(&interface->iface->udev->descriptor, interface->iface->aif->ifd)
                               ? XBOX_USB_PUCK_READS_PER_SLOT
                               : XBOX_USB_PENDING_READS;
    for (unsigned i = 0; i < reads; ++i) {
        UTR_T *transfer = XboxHID_AllocateTransfer(interface->iface->udev, interface->in->wMaxPacketSize);
        device->reads[i] = transfer;
        int result = USBH_ERR_MEMORY_OUT;
        if (transfer) {
            transfer->ep = interface->in;
            result = XboxHID_Submit(transfer);
        }
        if (result != USBH_OK) {
            XboxHID_Stop(device);
            hid_free_enumeration(device->info);
            SDL_free(device);
            SDL_SetError("Queue Xbox USB input %u failed (%d)", i + 1, result);
            return NULL;
        }
        ++device->read_count;
    }
    return device;
}

static hid_device *hid_open_path(const char *path)
{
    hid_device *device = NULL;
    SDL_XBOX_LockUSB();
    if (SDL_strncmp(path, "xbox-bt:", 8) == 0) {
        XboxHID_UpdateBluetooth();
        for (unsigned i = 0; i < SDL_arraysize(xbox_hid_bluetooth); ++i) {
            XboxHIDBluetooth *slot = &xbox_hid_bluetooth[i];
            if (!slot->open && slot->product && SDL_strcmp(slot->path, path) == 0) {
                device = SDL_calloc(1, sizeof(*device));
                if (device) {
                    device->info = XboxHID_CopyBluetoothInfo(slot);
                    if (device->info) {
                        device->bluetooth_connection = slot->connection;
                        slot->open = device;
                    } else {
                        SDL_free(device);
                        device = NULL;
                    }
                }
                break;
            }
        }
        SDL_XBOX_UnlockUSB();
        return device;
    }
    for (XboxHIDInterface *interface = xbox_hid_interfaces; interface; interface = interface->next) {
        if (SDL_strcmp(interface->path, path) == 0) {
            device = XboxHID_Open(interface);
            break;
        }
    }
    SDL_XBOX_UnlockUSB();
    return device;
}

static hid_device *hid_open(unsigned short vendor_id, unsigned short product_id, const wchar_t *serial)
{
    struct hid_device_info *list = hid_enumerate(vendor_id, product_id);
    hid_device *device = NULL;
    for (const struct hid_device_info *info = list; info; info = info->next) {
        if (!serial || SDL_wcscmp(info->serial_number, serial) == 0) {
            device = hid_open_path(info->path);
            if (device) {
                break;
            }
        }
    }
    hid_free_enumeration(list);
    return device;
}

static void hid_close(hid_device *device)
{
    SDL_XBOX_LockUSB();
    if (device->interface) {
        XboxHID_Stop(device);
    }
    if (device->bluetooth_connection) {
        for (unsigned i = 0; i < SDL_arraysize(xbox_hid_bluetooth); ++i) {
            if (xbox_hid_bluetooth[i].open == device) {
                xbox_hid_bluetooth[i].open = NULL;
                break;
            }
        }
    }
    XboxHID_ReapTransfers();
    SDL_XBOX_UnlockUSB();
    hid_free_enumeration(device->info);
    SDL_free(device);
}

static int hid_read_timeout(hid_device *device, unsigned char *data, size_t length, int milliseconds)
{
    Uint64 deadline = SDL_GetTicks() + SDL_max(milliseconds, 0);
    do {
        SDL_XBOX_LockUSB();
        if (device->bluetooth_connection) {
            SDL_XBOX_PollBluetooth();
            int count = xbox_bt_gamepads_read_report(device->bluetooth_connection, data, length);
            if (count < 0) {
                device->error = L"Bluetooth gamepad disconnected";
            }
            SDL_XBOX_UnlockUSB();
            if (count || (milliseconds >= 0 && SDL_GetTicks() >= deadline)) {
                return count;
            }
            SDL_Delay(1);
            continue;
        }
        if (!device->interface) {
            device->error = L"Xbox USB gamepad disconnected";
            SDL_XBOX_UnlockUSB();
            return -1;
        }
        UTR_T *transfer = device->reads[device->read_index];
        if (transfer->bIsTransferDone) {
            int count = -1;
            if (transfer->status == USBH_OK && transfer->xfer_len <= transfer->data_len) {
                count = (int)SDL_min(length, transfer->xfer_len);
                SDL_memcpy(data, transfer->buff, count);
            }
            int result = count >= 0 ? XboxHID_Submit(transfer) : transfer->status;
            if (count >= 0 && result == USBH_OK) {
                device->read_index = (device->read_index + 1) % device->read_count;
                SDL_XBOX_UnlockUSB();
                return count;
            }
            device->error = L"Xbox USB interrupt input failed";
            SDL_SetError("Xbox USB input failed (%d)", count < 0 && result == USBH_OK ? USBH_ERR_DATA_BUFF : result);
            SDL_XBOX_UnlockUSB();
            return -1;
        }
        SDL_XBOX_UnlockUSB();
        if (milliseconds >= 0 && SDL_GetTicks() >= deadline) {
            return 0;
        }
        SDL_Delay(1);
    } while (true);
}

static int hid_read(hid_device *device, unsigned char *data, size_t length)
{
    return hid_read_timeout(device, data, length, device->nonblocking ? 0 : -1);
}

static int hid_set_nonblocking(hid_device *device, int nonblock)
{
    device->nonblocking = nonblock != 0;
    return 0;
}

static int XboxHID_ControlReport(hid_device *device, Uint8 type, bool read, void *data, size_t length)
{
    if (!data || !length) {
        return -1;
    }
    if (device->bluetooth_connection) {
        SDL_XBOX_LockUSB();
        bool sent = xbox_bt_gamepads_request_report(device->bluetooth_connection, type, read, data, length);
        SDL_XBOX_UnlockUSB();
        if (!sent) {
            device->error = L"Could not send Bluetooth HID control report";
            return -1;
        }
        int result;
        do {
            SDL_XBOX_LockUSB();
            SDL_XBOX_PollBluetooth();
            result = xbox_bt_gamepads_report_result(device->bluetooth_connection, read ? data : NULL, length);
            SDL_XBOX_UnlockUSB();
            if (!result) {
                SDL_Delay(1);
            }
        } while (!result);
        if (result < 0) {
            device->error = L"Bluetooth HID control report failed or timed out";
        }
        return result;
    }
    const Uint8 report_id = *(const Uint8 *)data;
    const int prefix = report_id == 0 ? 1 : 0;
    int result = USBH_ERR_NOT_SUPPORTED;
    SDL_XBOX_LockUSB();
    XboxHIDInterface *interface = device->interface;
    if (interface && interface->info.interface_class == USB_CLASS_HID) {
        result = XboxHID_Control(interface->iface->udev,
                                 REQ_TYPE_CLASS_DEV | REQ_TYPE_TO_IFACE | (read ? REQ_TYPE_IN : REQ_TYPE_OUT),
                                 read ? XBOX_HID_GET_REPORT : XBOX_HID_SET_REPORT, (type << 8) | report_id,
                                 interface->iface->if_num, (Uint8 *)data + prefix, length - prefix);
    }
    if (result < 0) {
        device->error = L"Xbox USB control report failed";
        SDL_SetError("Xbox USB control report failed (%d)", result);
    }
    SDL_XBOX_UnlockUSB();
    return result >= 0 ? result + prefix : -1;
}

static int hid_write(hid_device *device, const unsigned char *data, size_t length)
{
    if (!data || !length) {
        return -1;
    }
    SDL_XBOX_LockUSB();
    if (device->bluetooth_connection) {
        const bool queued = xbox_bt_gamepads_write_report(device->bluetooth_connection, data, length);
        SDL_XBOX_UnlockUSB();
        if (!queued) {
            device->error = L"Could not send Bluetooth HID output report";
        }
        return queued ? (int)length : -1;
    }
    XboxHIDInterface *interface = device->interface;
    int result = -1;
    if (interface && !interface->out) {
        result = XboxHID_ControlReport(device, XBOX_HID_OUTPUT, false, (void *)data, length);
    } else if (interface) {
        // Vendor-specific Xbox packets use all bytes, including a leading zero.
        int prefix = interface->info.interface_class == USB_CLASS_HID && data[0] == 0 ? 1 : 0;
        size_t size = length - prefix;
        if (size && size <= interface->out->wMaxPacketSize && size <= XBOX_USB_PACKET_SIZE) {
            UTR_T *transfer = XboxHID_AllocateTransfer(interface->iface->udev, size);
            if (transfer) {
                transfer->ep = interface->out;
                SDL_memcpy(transfer->buff, data + prefix, size);
                if (XboxHID_Submit(transfer) == USBH_OK) {
                    if (XboxHID_Wait(transfer, SDL_GetTicks() + XBOX_USB_TIMEOUT_MS)) {
                        if (transfer->status == USBH_OK) {
                            result = (int)transfer->xfer_len + prefix;
                        } else {
                            usbh_quit_xfer(interface->iface->udev, interface->out);
                        }
                    } else {
                        usbh_quit_utr(transfer);
                    }
                }
                XboxHID_ReleaseTransfer(transfer);
            }
        }
    }
    if (result < 0) {
        device->error = L"Xbox USB output report failed";
    }
    SDL_XBOX_UnlockUSB();
    return result;
}

static int hid_send_feature_report(hid_device *device, const unsigned char *data, size_t length)
{
    return XboxHID_ControlReport(device, XBOX_HID_FEATURE, false, (void *)data, length);
}

static int hid_get_feature_report(hid_device *device, unsigned char *data, size_t length)
{
    return XboxHID_ControlReport(device, XBOX_HID_FEATURE, true, data, length);
}

static int hid_get_input_report(hid_device *device, unsigned char *data, size_t length)
{
    return XboxHID_ControlReport(device, XBOX_HID_INPUT, true, data, length);
}

static int hid_get_report_descriptor(hid_device *device, unsigned char *data, size_t length)
{
    int size = -1;
    SDL_XBOX_LockUSB();
    if (device->interface && device->interface->descriptor_size > 0) {
        size = (int)SDL_min(length, (size_t)device->interface->descriptor_size);
        SDL_memcpy(data, device->interface->descriptor, size);
    } else {
        device->error = L"Xbox USB interface has no HID report descriptor";
    }
    SDL_XBOX_UnlockUSB();
    return size;
}

static struct hid_device_info *hid_get_device_info(hid_device *device)
{
    return device->info;
}

static int hid_get_indexed_string(hid_device *device, int index, wchar_t *string, size_t capacity)
{
    int result = -1;
    SDL_XBOX_LockUSB();
    if (device->interface && index >= 0 && index <= UINT8_MAX) {
        result = XboxHID_GetString(device->interface, (Uint8)index, string, capacity);
    }
    SDL_XBOX_UnlockUSB();
    return result;
}

static int XboxHID_CopyString(wchar_t *destination, const wchar_t *source, size_t capacity)
{
    if (!capacity) {
        return -1;
    }
    SDL_wcslcpy(destination, source, capacity);
    return 0;
}

static int hid_get_manufacturer_string(hid_device *device, wchar_t *string, size_t capacity)
{
    return XboxHID_CopyString(string, device->info->manufacturer_string, capacity);
}

static int hid_get_product_string(hid_device *device, wchar_t *string, size_t capacity)
{
    return XboxHID_CopyString(string, device->info->product_string, capacity);
}

static int hid_get_serial_number_string(hid_device *device, wchar_t *string, size_t capacity)
{
    return XboxHID_CopyString(string, device->info->serial_number, capacity);
}

static const wchar_t *hid_error(hid_device *device)
{
    return device && device->error ? device->error : L"Xbox USB HID operation failed";
}
