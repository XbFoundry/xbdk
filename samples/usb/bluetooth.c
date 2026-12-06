// SPDX-License-Identifier: MIT
#include <bthci.h>
#include <hal/debug.h>
#include <stdbool.h>
#include <stdlib.h>
#include <usbh_lib.h>
#include <windows.h>

enum {
    HCI_EVT_INQUIRY_COMPLETE = 0x01,
    HCI_EVT_INQUIRY_RESULT = 0x02,
    HCI_EVT_INQUIRY_RESULT_RSSI = 0x22,
    HCI_EVT_INQUIRY_RESULT_EXTENDED = 0x2f,
    HCI_EVT_COMMAND_COMPLETE = 0x0e,
    HCI_EVT_COMMAND_STATUS = 0x0f,
    HCI_EVT_LE_META = 0x3e,
    HCI_LE_ADVERTISING_REPORT = 0x02,
    COMMAND_TIMEOUT_MS = 1000,
    INQUIRY_TIMEOUT_MS = 7000,
    LE_SCAN_MS = 5000,
};

typedef enum ScanStep {
    RESET_RADIO,
    READ_VERSION,
    READ_FEATURES,
    SET_EVENT_MASK,
    CLASSIC_INQUIRY,
    SET_LE_EVENT_MASK,
    SET_LE_PARAMETERS,
    ENABLE_LE_SCAN,
    SCAN_LE,
    DISABLE_LE_SCAN,
    SCAN_DONE,
} ScanStep;

typedef struct BluetoothTest {
    struct BluetoothTest *next;
    XboxBluetoothHci *radio;
    ScanStep step;
    DWORD deadline;
    unsigned classic_responses;
    unsigned le_advertisements;
    uint16_t vendor;
    uint16_t product;
    bool classic;
    bool le;
    bool waiting;
} BluetoothTest;

static const uint8_t reset_radio[] = {0x03, 0x0c, 0};
static const uint8_t read_version[] = {0x01, 0x10, 0};
static const uint8_t read_features[] = {0x03, 0x10, 0};
// Keep the normal BR/EDR events and enable the LE Meta Event (bit 61).
static const uint8_t event_mask[] = {0x01, 0x0c, 8, 0xff, 0xff, 0xff, 0xff, 0xff, 0x1f, 0, 0x20};
static const uint8_t inquiry[] = {0x01, 0x04, 5, 0x33, 0x8b, 0x9e, 4, 0};
static const uint8_t le_event_mask[] = {0x01, 0x20, 8, 0x02, 0, 0, 0, 0, 0, 0, 0};
static const uint8_t le_parameters[] = {0x0b, 0x20, 7, 0, 0x30, 0, 0x30, 0, 0, 0};
static const uint8_t le_enable[] = {0x0c, 0x20, 2, 1, 1};
static const uint8_t le_disable[] = {0x0c, 0x20, 2, 0, 1};
static const struct {
    const uint8_t *data;
    size_t size;
} commands[] = {
    [RESET_RADIO] = {reset_radio, sizeof(reset_radio)},
    [READ_VERSION] = {read_version, sizeof(read_version)},
    [READ_FEATURES] = {read_features, sizeof(read_features)},
    [SET_EVENT_MASK] = {event_mask, sizeof(event_mask)},
    [CLASSIC_INQUIRY] = {inquiry, sizeof(inquiry)},
    [SET_LE_EVENT_MASK] = {le_event_mask, sizeof(le_event_mask)},
    [SET_LE_PARAMETERS] = {le_parameters, sizeof(le_parameters)},
    [ENABLE_LE_SCAN] = {le_enable, sizeof(le_enable)},
    [DISABLE_LE_SCAN] = {le_disable, sizeof(le_disable)},
};

static BluetoothTest *radios;

static void attach_radio(XboxBluetoothHci *radio, void *userdata)
{
    BluetoothTest *test = calloc(1, sizeof(*test));
    if (!test) {
        debugPrint("Bluetooth: could not allocate scan state\n");
        return;
    }

    test->radio = radio;
    xbox_hci_get_ids(radio, &test->vendor, &test->product);
    test->next = radios;
    radios = test;
}

static void detach_radio(XboxBluetoothHci *radio, void *userdata)
{
    BluetoothTest **next = &radios;
    while (*next && (*next)->radio != radio) {
        next = &(*next)->next;
    }
    if (*next) {
        BluetoothTest *test = *next;
        *next = test->next;
        free(test);
    }
}

void usbBluetoothInit(void)
{
    if (xbox_hci_register(attach_radio, detach_radio, NULL) != USBH_OK) {
        debugPrint("Could not register the Bluetooth HCI transport\n");
    }
}

static void set_step(BluetoothTest *test, ScanStep step)
{
    test->step = step;
    test->waiting = false;
}

static void command_failed(BluetoothTest *test, int status)
{
    debugPrint("Bluetooth %04x:%04x test step %u failed (%d)\n", test->vendor, test->product, test->step, status);
    if (test->step == SET_EVENT_MASK && test->classic) {
        test->le = false;
        set_step(test, CLASSIC_INQUIRY);
    } else {
        set_step(test, test->step == CLASSIC_INQUIRY && test->le ? SET_LE_EVENT_MASK : SCAN_DONE);
    }
}

static void handle_inquiry(BluetoothTest *test, const uint8_t *event, size_t size)
{
    if (size < 3) {
        return;
    }
    if (event[0] == HCI_EVT_INQUIRY_COMPLETE) {
        if (event[2] == 0) {
            debugPrint("Bluetooth Classic inquiry responses: %u\n", test->classic_responses);
            set_step(test, test->le ? SET_LE_EVENT_MASK : SCAN_DONE);
        } else {
            command_failed(test, event[2]);
        }
    } else if (event[0] == HCI_EVT_INQUIRY_RESULT || event[0] == HCI_EVT_INQUIRY_RESULT_RSSI ||
               event[0] == HCI_EVT_INQUIRY_RESULT_EXTENDED) {
        test->classic_responses += event[2];
    } else if (event[0] == HCI_EVT_COMMAND_STATUS && size == 6 && event[4] == inquiry[0] &&
               event[5] == inquiry[1] && event[2] != 0) {
        command_failed(test, event[2]);
    }
}

static void handle_event(BluetoothTest *test, const uint8_t *event, size_t size)
{
    if (!test->waiting) {
        return;
    }
    if (test->step == CLASSIC_INQUIRY) {
        handle_inquiry(test, event, size);
        return;
    }
    if (test->step == SCAN_LE) {
        if (size >= 4 && event[0] == HCI_EVT_LE_META && event[2] == HCI_LE_ADVERTISING_REPORT) {
            test->le_advertisements += event[3];
        }
        return;
    }

    const uint8_t *command = commands[test->step].data;
    if (size < 6 || event[0] != HCI_EVT_COMMAND_COMPLETE || event[3] != command[0] || event[4] != command[1]) {
        return;
    }
    if (event[5] != 0) {
        command_failed(test, event[5]);
        return;
    }

    switch (test->step) {
    case RESET_RADIO:
        set_step(test, READ_VERSION);
        break;
    case READ_VERSION:
        if (size != 14) {
            command_failed(test, USBH_ERR_INVALID_PARAM);
            break;
        }
        debugPrint("Bluetooth %04x:%04x HCI version %02x, manufacturer %04x\n",
                   test->vendor, test->product, event[6], event[10] | (event[11] << 8));
        set_step(test, READ_FEATURES);
        break;
    case READ_FEATURES:
        if (size != 14) {
            command_failed(test, USBH_ERR_INVALID_PARAM);
            break;
        }
        // Page zero, octet 4 contains BR/EDR Not Supported and LE Supported.
        test->classic = (event[10] & 0x20) == 0;
        test->le = (event[10] & 0x40) != 0;
        if (test->le) {
            set_step(test, SET_EVENT_MASK);
        } else {
            set_step(test, test->classic ? CLASSIC_INQUIRY : SCAN_DONE);
        }
        break;
    case SET_EVENT_MASK:
        set_step(test, test->classic ? CLASSIC_INQUIRY : SET_LE_EVENT_MASK);
        break;
    case SET_LE_EVENT_MASK:
        set_step(test, SET_LE_PARAMETERS);
        break;
    case SET_LE_PARAMETERS:
        set_step(test, ENABLE_LE_SCAN);
        break;
    case ENABLE_LE_SCAN:
        test->step = SCAN_LE;
        test->deadline = GetTickCount() + LE_SCAN_MS;
        break;
    case DISABLE_LE_SCAN:
        debugPrint("Bluetooth LE advertising reports: %u\n", test->le_advertisements);
        set_step(test, SCAN_DONE);
        break;
    default:
        break;
    }
}

static void pump_radio(BluetoothTest *test)
{
    int status = xbox_hci_flush_command(test->radio);
    if (status != USBH_OK && status != USBH_ERR_OHCI_EP_BUSY) {
        command_failed(test, status);
        return;
    }

    uint8_t event[XBOX_HCI_EVENT_MAX];
    int length = xbox_hci_read_event(test->radio, event, sizeof(event));
    if (length < 0) {
        command_failed(test, length);
        return;
    }
    if (length > 0) {
        handle_event(test, event, (size_t)length);
    }

    if (test->waiting) {
        if ((int32_t)(GetTickCount() - test->deadline) >= 0) {
            if (test->step == SCAN_LE) {
                set_step(test, DISABLE_LE_SCAN);
            } else {
                command_failed(test, USBH_ERR_TIMEOUT);
            }
        }
        return;
    }
    if (test->step == SCAN_DONE || status == USBH_ERR_OHCI_EP_BUSY) {
        return;
    }

    status = xbox_hci_send_command(test->radio, commands[test->step].data, commands[test->step].size);
    if (status == USBH_OK) {
        test->waiting = true;
        test->deadline = GetTickCount() + (test->step == CLASSIC_INQUIRY ? INQUIRY_TIMEOUT_MS : COMMAND_TIMEOUT_MS);
    } else {
        command_failed(test, status);
    }
}

void usbBluetoothPump(void)
{
    xbox_hci_poll();
    for (BluetoothTest *test = radios; test; test = test->next) {
        if (test->step != SCAN_DONE) {
            pump_radio(test);
        }
    }
}
