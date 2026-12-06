// SPDX-License-Identifier: MIT
#include <hal/debug.h>
#include <nxdk/storage.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <usb_xfer.h>

enum {
    MICROSOFT_VID = 0x045e,
    XBOX_WIRELESS_SLIM = 0x02fe,
    MT76_BULK_OUT = 0x04,
    MT76_COMMAND_IN = 0x85,
    MT76_WLAN_IN = 0x84,
    MT76_READ_REGISTER = 0x07,
    MT76_WRITE_REGISTER = 0x06,
    MT76_READ_CONFIG = 0x47,
    MT76_WRITE_CONFIG = 0x46,
    MT76_DEVICE_MODE = 0x01,
    MT76_LOAD_IVB = 0x12,
    MT76_ASIC_VERSION = 0x0000,
    MT76_DMA_ADDRESS = 0x0230,
    MT76_DMA_LENGTH = 0x0234,
    MT76_ILM_ADDRESS = 0x080000,
    MT76_DLM_ADDRESS = 0x110800,
    MT76_FIRMWARE_HEADER = 32,
    MT76_CHUNK = 1024, // Bound the contiguous OHCI allocation on the original Xbox.
    MT76_TIMEOUT_MS = 1000,
};

typedef struct AdapterProbe {
    struct AdapterProbe *next;
    UDEV_T *device;
    EP_INFO_T *out;
    bool tested;
} AdapterProbe;

typedef struct FirmwareLayout {
    uint32_t instructions;
    uint32_t data;
} FirmwareLayout;

static AdapterProbe *adapters;
static UTR_T *retired;

static uint32_t read_le32(const uint8_t *data)
{
    return (uint32_t)data[0] | ((uint32_t)data[1] << 8) | ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

static void write_le32(uint8_t *data, uint32_t value)
{
    data[0] = (uint8_t)value;
    data[1] = (uint8_t)(value >> 8);
    data[2] = (uint8_t)(value >> 16);
    data[3] = (uint8_t)(value >> 24);
}

static bool parse_layout(const uint8_t header[MT76_FIRMWARE_HEADER], long size, FirmwareLayout *layout)
{
    if (size < MT76_FIRMWARE_HEADER || size > 512 * 1024) {
        return false;
    }
    uint32_t payload = (uint32_t)size - MT76_FIRMWARE_HEADER;
    uint32_t instructions = read_le32(header);
    uint32_t data = read_le32(header + 4);
    if (!instructions || instructions > payload || data != payload - instructions) {
        return false;
    }
    *layout = (FirmwareLayout){instructions, data};
    return true;
}

static bool run_transfer(UTR_T *transfer)
{
    if (xbox_usb_submit_transfer(transfer) != USBH_OK) {
        return false;
    }
    DWORD start = GetTickCount();
    while (!transfer->bIsTransferDone && GetTickCount() - start < MT76_TIMEOUT_MS) {
        Sleep(1);
    }
    return transfer->bIsTransferDone && transfer->status == USBH_OK && transfer->xfer_len == transfer->data_len;
}

static bool control(const AdapterProbe *adapter, bool input, uint8_t request, uint16_t value,
                    uint16_t index, void *data, uint16_t length)
{
    UTR_T *transfer = xbox_usb_alloc_transfer(adapter->device, NULL, length);
    if (!transfer) {
        return false;
    }
    transfer->setup.bmRequestType = (input ? REQ_TYPE_IN : REQ_TYPE_OUT) | REQ_TYPE_VENDOR_DEV;
    transfer->setup.bRequest = request;
    transfer->setup.wValue = value;
    transfer->setup.wIndex = index;
    transfer->setup.wLength = length;
    if (!input && length) {
        memcpy(transfer->buff, data, length);
    }

    bool ok = run_transfer(transfer);
    if (ok && input && length) {
        memcpy(data, transfer->buff, length);
    }
    xbox_usb_retire_transfer(&transfer, &retired);
    return ok;
}

static bool read_register(const AdapterProbe *adapter, bool config, uint16_t address, uint32_t *value)
{
    uint8_t data[4];
    if (!control(adapter, true, config ? MT76_READ_CONFIG : MT76_READ_REGISTER, 0, address, data, sizeof(data))) {
        return false;
    }
    *value = read_le32(data);
    return true;
}

static bool write_register(const AdapterProbe *adapter, bool config, uint16_t address, uint32_t value)
{
    uint8_t data[4];
    write_le32(data, value);
    return control(adapter, false, config ? MT76_WRITE_CONFIG : MT76_WRITE_REGISTER, 0, address, data, sizeof(data));
}

static bool wait_register(const AdapterProbe *adapter, uint16_t address, uint32_t mask, uint32_t expected)
{
    DWORD start = GetTickCount();
    do {
        uint32_t value;
        if (!read_register(adapter, true, address, &value)) {
            return false;
        }
        if ((value & mask) == expected) {
            return true;
        }
        Sleep(10);
    } while (GetTickCount() - start < MT76_TIMEOUT_MS);
    return false;
}

static bool transfer_section(const AdapterProbe *adapter, FILE *file, uint32_t address, uint32_t length)
{
    while (length) {
        uint32_t count = length < MT76_CHUNK ? length : MT76_CHUNK;
        uint32_t aligned = (count + 3) & ~3u;
        UTR_T *transfer = xbox_usb_alloc_transfer(adapter->device, adapter->out, aligned + 8);
        if (!transfer) {
            return false;
        }

        // Firmware DMA packet: CPU TX port, command flag, aligned length, then a four-byte trailer.
        write_le32(transfer->buff, 0x50000000u | aligned);
        memset(transfer->buff + 4 + count, 0, (size_t)aligned - count + 4);
        bool ok = fread(transfer->buff + 4, 1, count, file) == count &&
                  write_register(adapter, true, MT76_DMA_ADDRESS, address) &&
                  write_register(adapter, true, MT76_DMA_LENGTH, aligned << 16) &&
                  run_transfer(transfer);
        xbox_usb_retire_transfer(&transfer, &retired);
        if (!ok || !wait_register(adapter, MT76_DMA_LENGTH, UINT32_MAX, 0xc0000000u | (aligned << 16))) {
            return false;
        }
        address += count;
        length -= count;
    }
    return true;
}

static bool start_firmware(const AdapterProbe *adapter, FILE *file, const FirmwareLayout *layout)
{
    // MT76 DMA and front-end control setup for volatile firmware upload.
    static const struct {
        bool config;
        uint16_t address;
        uint32_t value;
    } startup[] = {
        {true, 0x9018, 0x00c00000},
        {false, 0x0800, 0x00000001},
        {false, 0x09a0, 0x00400230},
        {false, 0x09a4, 0x00000001},
        {false, 0x09a8, 0x00000001},
        {false, 0x09c4, 0x00000044},
        {false, 0x0a6c, 0x00000003},
    };
    for (size_t i = 0; i < sizeof(startup) / sizeof(startup[0]); ++i) {
        if (!write_register(adapter, startup[i].config, startup[i].address, startup[i].value)) {
            return false;
        }
    }

    return transfer_section(adapter, file, MT76_ILM_ADDRESS, layout->instructions) &&
           transfer_section(adapter, file, MT76_DLM_ADDRESS, layout->data) &&
           write_register(adapter, true, MT76_DMA_ADDRESS, 0) &&
           control(adapter, false, MT76_DEVICE_MODE, MT76_LOAD_IVB, 0, NULL, 0) &&
           wait_register(adapter, MT76_DMA_ADDRESS, 1, 1);
}

static void check_adapter(const AdapterProbe *adapter)
{
    uint32_t asic;
    if (!read_register(adapter, false, MT76_ASIC_VERSION, &asic)) {
        debugPrint("Xbox Wireless: ASIC register read failed\n");
        return;
    }
    debugPrint("Xbox Wireless USB ASIC %08x\n", (unsigned)asic);
    if (asic == 0 || asic == UINT32_MAX) {
        debugPrint("Xbox Wireless: unexpected ASIC value\n");
        return;
    }

    uint32_t state;
    if (!read_register(adapter, true, MT76_DMA_ADDRESS, &state)) {
        debugPrint("Xbox Wireless: firmware state read failed\n");
        return;
    }
    if (state & 1) {
        debugPrint("Xbox Wireless firmware is already running\n");
        return;
    }
    if (state) {
        debugPrint("Xbox Wireless: unplug and reconnect for a cold start\n");
        return;
    }

    FILE *file = nxOpenXboxWirelessFirmware();
    if (!file) {
        debugPrint("Xbox Wireless: " NXDK_XBOX_WIRELESS_FIRMWARE " missing\n");
        debugPrint("Search paths: E:\\xbdk\\drivers and D:\\\n");
        return;
    }
    uint8_t header[MT76_FIRMWARE_HEADER];
    FirmwareLayout layout;
    if (fseek(file, 0, SEEK_END)) {
        debugPrint("Xbox Wireless: could not size firmware\n");
        fclose(file);
        return;
    }
    long size = ftell(file);
    if (fseek(file, 0, SEEK_SET) || fread(header, 1, sizeof(header), file) != sizeof(header) ||
        !parse_layout(header, size, &layout)) {
        debugPrint("Xbox Wireless: invalid firmware layout\n");
        fclose(file);
        return;
    }

    debugPrint("Xbox Wireless: loading firmware into adapter RAM\n");
    bool ok = start_firmware(adapter, file, &layout);
    fclose(file);
    debugPrint(ok ? "Xbox Wireless firmware started\n" : "Xbox Wireless firmware upload failed\n");
}

static EP_INFO_T *full_speed_bulk_endpoint(IFACE_T *interface, uint8_t address)
{
    EP_INFO_T *ep = usbh_iface_find_ep(interface, address, 0);
    return ep && (ep->bmAttributes & EP_ATTR_TT_MASK) == EP_ATTR_TT_BULK &&
                   ep->wMaxPacketSize > 0 && ep->wMaxPacketSize <= 64
               ? ep
               : NULL;
}

static int probe_adapter(IFACE_T *interface)
{
    UDEV_T *device = interface->udev;
    if (device->descriptor.idVendor != MICROSOFT_VID || device->descriptor.idProduct != XBOX_WIRELESS_SLIM ||
        interface->aif->ifd->bInterfaceNumber != 0 || interface->aif->ifd->bAlternateSetting != 0 ||
        device->speed != SPEED_FULL) {
        return USBH_ERR_NOT_MATCHED;
    }

    EP_INFO_T *bulk_out = full_speed_bulk_endpoint(interface, MT76_BULK_OUT);
    if (!bulk_out || !full_speed_bulk_endpoint(interface, MT76_COMMAND_IN) ||
        !full_speed_bulk_endpoint(interface, MT76_WLAN_IN)) {
        debugPrint("Xbox Wireless: expected full-speed endpoints unavailable\n");
        return USBH_ERR_NOT_MATCHED;
    }

    AdapterProbe *adapter = calloc(1, sizeof(*adapter));
    if (!adapter) {
        return USBH_ERR_MEMORY_OUT;
    }
    adapter->device = device;
    adapter->out = bulk_out;
    adapter->next = adapters;
    adapters = adapter;
    interface->context = adapter;
    return USBH_OK;
}

static void disconnect_adapter(IFACE_T *interface)
{
    AdapterProbe *adapter = interface->context;
    AdapterProbe **next = &adapters;
    while (*next != adapter) {
        next = &(*next)->next;
    }
    *next = adapter->next;
    free(adapter);
}

static UDEV_DRV_T wireless_driver = {probe_adapter, disconnect_adapter, NULL, NULL};

void usbWirelessInit(void)
{
    if (usbh_register_driver(&wireless_driver) != USBH_OK) {
        debugPrint("Could not register the Xbox Wireless probe\n");
    }
}

void usbWirelessPump(void)
{
    xbox_usb_reap_transfers(&retired);
    for (AdapterProbe *adapter = adapters; adapter; adapter = adapter->next) {
        if (!adapter->tested) {
            adapter->tested = true;
            check_adapter(adapter);
        }
    }
}
