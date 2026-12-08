// SPDX-License-Identifier: MIT
#include "btgamepad.h"
#include "bt_bonds.h"
#include "bt_rtl8761bu.h"
#include "bthci.h"

#include <nxdk/path.h>
#include <nxdk/storage.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <usbh_lib.h>
#include <windows.h>

enum {
    HCI_INQUIRY = 0x0401,
    HCI_INQUIRY_CANCEL = 0x0402,
    HCI_CREATE_CONNECTION = 0x0405,
    HCI_DISCONNECT = 0x0406,
    HCI_CREATE_CANCEL = 0x0408,
    HCI_ACCEPT_CONNECTION = 0x0409,
    HCI_REJECT_CONNECTION = 0x040a,
    HCI_LINK_KEY_REPLY = 0x040b,
    HCI_LINK_KEY_NEGATIVE = 0x040c,
    HCI_PIN_NEGATIVE = 0x040e,
    HCI_AUTHENTICATION = 0x0411,
    HCI_ENCRYPT = 0x0413,
    HCI_REMOTE_NAME = 0x0419,
    HCI_IO_CAPABILITY_REPLY = 0x042b,
    HCI_CONFIRM_REPLY = 0x042c,
    HCI_CONFIRM_NEGATIVE = 0x042d,
    HCI_IO_CAPABILITY_NEGATIVE = 0x0434,
    HCI_SET_EVENT_MASK = 0x0c01,
    HCI_RESET = 0x0c03,
    HCI_DELETE_STORED_LINK_KEY = 0x0c12,
    HCI_WRITE_NAME = 0x0c13,
    HCI_WRITE_PAGE_TIMEOUT = 0x0c18,
    HCI_WRITE_SCAN = 0x0c1a,
    HCI_WRITE_PAGE_SCAN_ACTIVITY = 0x0c1c,
    HCI_WRITE_CLASS = 0x0c24,
    HCI_WRITE_INQUIRY_MODE = 0x0c45,
    HCI_WRITE_PAGE_SCAN_TYPE = 0x0c47,
    HCI_WRITE_SSP = 0x0c56,
    HCI_READ_LOCAL_VERSION = 0x1001,
    HCI_READ_LOCAL_FEATURES = 0x1003,
    HCI_READ_BUFFERS = 0x1005,
    HCI_READ_ADDRESS = 0x1009,
    HCI_REALTEK_DOWNLOAD = 0xfc20,
    HCI_REALTEK_READ_ROM = 0xfc6d,

    REALTEK_FRAGMENT_SIZE = 252,
    REALTEK_FRAGMENT_LAST = 0x80,

    EVT_INQUIRY_COMPLETE = 0x01,
    EVT_INQUIRY_RESULT = 0x02,
    EVT_CONNECTION_COMPLETE = 0x03,
    EVT_CONNECTION_REQUEST = 0x04,
    EVT_DISCONNECTION_COMPLETE = 0x05,
    EVT_AUTHENTICATION_COMPLETE = 0x06,
    EVT_REMOTE_NAME = 0x07,
    EVT_ENCRYPTION_CHANGE = 0x08,
    EVT_COMMAND_COMPLETE = 0x0e,
    EVT_COMMAND_STATUS = 0x0f,
    EVT_ROLE_CHANGE = 0x12,
    EVT_COMPLETED_PACKETS = 0x13,
    EVT_MODE_CHANGE = 0x14,
    EVT_PIN_REQUEST = 0x16,
    EVT_LINK_KEY_REQUEST = 0x17,
    EVT_LINK_KEY_NOTIFY = 0x18,
    EVT_INQUIRY_RSSI = 0x22,
    EVT_EXTENDED_INQUIRY_RESULT = 0x2f,
    EVT_IO_CAPABILITY_REQUEST = 0x31,
    EVT_CONFIRM_REQUEST = 0x33,
    EVT_PAIRING_COMPLETE = 0x36,

    HCI_PAGE_TIMEOUT = 0x04,
    HCI_PIN_OR_KEY_MISSING = 0x06,
    HCI_CONNECTION_TIMEOUT = 0x08,
    HCI_TRANSACTION_COLLISION = 0x23,
    PAGE_SCAN_R2 = 2,
    TRACE_VERSION = 12,

    L2CAP_SIGNAL = 1,
    L2CAP_PSM_SDP = 1,
    L2CAP_PSM_CONTROL = 0x11,
    L2CAP_PSM_INTERRUPT = 0x13,
    L2CAP_CONTROL = 0x40,
    L2CAP_INTERRUPT = 0x41,
    L2CAP_SDP = 0x42,
    L2CAP_CHANNEL_COUNT = L2CAP_SDP - L2CAP_CONTROL + 1,
    L2CAP_REJECT = 1,
    L2CAP_CONNECT_REQUEST = 2,
    L2CAP_CONNECT_RESPONSE = 3,
    L2CAP_CONFIG_REQUEST = 4,
    L2CAP_CONFIG_RESPONSE = 5,
    L2CAP_DISCONNECT_REQUEST = 6,
    L2CAP_DISCONNECT_RESPONSE = 7,
    L2CAP_INFORMATION_REQUEST = 10,
    L2CAP_INFORMATION_RESPONSE = 11,
    L2CAP_INFO_EXTENDED_FEATURES = 2,
    SDP_ERROR = 1,
    SDP_SEARCH = 2,
    SDP_SEARCH_RESPONSE = 3,
    SDP_ATTRIBUTES = 4,
    SDP_SEARCH_ATTRIBUTES = 6,
    SDP_SEARCH_ATTRIBUTES_RESPONSE = 7,
    SDP_INVALID_RECORD_HANDLE = 2,
    SDP_INVALID_REQUEST_SYNTAX = 3,
    SDP_INVALID_PDU_SIZE = 4,
    SDP_INVALID_CONTINUATION = 5,
    HIDP_INPUT = 0xa1,
    HIDP_OUTPUT = 0xa2,
    HIDP_GET_REPORT = 0x40,
    HIDP_SET_REPORT = 0x50,
    HIDP_DATA = 0xa0,
    HIDP_HANDSHAKE = 0,

    ACL_QUEUE_DEPTH = 24,
    ACL_TX_CAPACITY = XBOX_BT_HID_REPORT_CAPACITY + 9,
    ACL_MIN_CAPACITY = 48,
    ACL_RX_CAPACITY = 672,
    COMMAND_QUEUE_DEPTH = 16,
    PAIRING_MS = 60000,
    NEGOTIATION_MS = 15000,
    PEER_NEGOTIATION_MS = 4000,
    PEER_HID_DISCONNECT_MS = 250,
    COMMAND_TIMEOUT_MS = 3000,
    PAGE_COLLISION_TIMEOUT_MS = 3500,
    DISCOVERY_LIMIT = 12,
    RECONNECT_INTERVAL_MS = 1500,
    RECONNECT_STARTUP_MS = 30000,
    RECONNECT_IDLE_MS = 12000,
    PEER_AUTH_GRACE_MS = 750,
    HID_RECONNECT_GRACE_MS = 750,
    HID_REPORT_TIMEOUT_MS = 350,
    INPUT_QUEUE_DEPTH = 16,
    HANDOFF_TIMEOUT_MS = 250,
    TRACE_LIMIT = 128 * 1024,
    TRACE_FLUSH_MS = 250,
    LMP_NO_FLUSH_FEATURE = 0x40,
};

typedef struct HciCommand {
    uint8_t bytes[XBOX_HCI_COMMAND_MAX];
} HciCommand;

typedef struct AclPacket {
    uint8_t bytes[ACL_TX_CAPACITY];
} AclPacket;

typedef struct L2capChannel {
    uint16_t remote;
    uint16_t mtu;
    uint8_t incoming_connect;
    uint8_t pending_connect;
    uint8_t pending_config;
    bool configured_local;
    bool configured_remote;
} L2capChannel;

typedef struct HidReport {
    uint8_t bytes[XBOX_BT_HID_REPORT_CAPACITY];
    uint8_t length;
} HidReport;

typedef struct HidTransaction {
    HidReport response;
    DWORD deadline;
    uint8_t expected;
    uint8_t id;
    uint8_t sent_size;
    int result;
    bool pending;
} HidTransaction;

typedef struct BluetoothLink {
    XboxBluetoothGamepad state;
    uint16_t handle;
    uint16_t acl_in_flight;
    DWORD deadline;
    DWORD authenticate_at;
    DWORD initiate_hid_at;
    L2capChannel channels[L2CAP_CHANNEL_COUNT];
    HidReport inputs[INPUT_QUEUE_DEPTH];
    unsigned input_head;
    unsigned input_count;
    HidTransaction control;
    uint8_t fragment[ACL_RX_CAPACITY + 4];
    size_t fragment_size;
    size_t fragment_length;
    bool encrypted;
    bool bonding;
    bool have_key;
    bool outgoing;
    bool retried_pairing_page;
    bool accepting;
    bool peer_reconnect;
    bool open_interrupt_after_control;
    bool defer_authentication;
    bool retried_authentication;
    bool wait_for_peer_hid;
    bool initiated_hid;
    bool peer_hid_disconnecting;
    bool closing;
    bool used;
    bool resolve_name;
    uint8_t key[BT_LINK_KEY_SIZE];
} BluetoothLink;

typedef struct Candidate {
    XboxBluetoothDevice device;
    uint8_t page_scan;
    uint16_t clock;
    uint16_t vendor_id;
    uint16_t product_id;
    uint16_t version;
    bool complete_name;
} Candidate;

typedef struct BluetoothHost {
    XboxBluetoothHci *radio;
    XboxBluetoothStatus status;
    uint8_t local_version[8];
    bool local_version_known;
    bool rtl8761bu;
    uint8_t *realtek_patch;
    size_t realtek_patch_size;
    size_t realtek_patch_sent;
    uint8_t realtek_fragment_index;
    bool verify_realtek_patch;
    BluetoothBonds bonds;
    BluetoothLink links[XBOX_BT_GAMEPAD_SLOTS];
    uint8_t next_signal;
    uint16_t acl_capacity;
    uint16_t acl_limit;
    unsigned acl_in_flight;
    uint16_t last_signal_handle;
    uint8_t last_signal_code;
    uint8_t last_signal_id;
    unsigned traced_event_discards;
    unsigned traced_acl_discards;
    bool inquiry;
    bool command_credit;
    bool awaiting_command;
    bool disconnecting;
    bool non_flushable_acl;
    bool reconnect_requested;
    uint8_t reconnect_address[BT_ADDRESS_SIZE];
    uint16_t current_opcode;
    DWORD command_started;
    DWORD pairing_started;
    DWORD next_inquiry;
    DWORD next_reconnect;
    DWORD reconnect_startup_end;
    unsigned reconnect_index;
    unsigned pairing_connection_id;
    Candidate candidates[DISCOVERY_LIMIT];
    unsigned candidate_count;
    HciCommand commands[COMMAND_QUEUE_DEPTH];
    unsigned command_head, command_count;
    AclPacket packets[ACL_QUEUE_DEPTH];
    unsigned packet_head, packet_count;
    char error[48];
} BluetoothHost;

static BluetoothHost host;
static unsigned next_connection_id;
static bool channel_ready(const L2capChannel *channel);
static void enable_link(BluetoothLink *link);

static HANDLE trace_file = INVALID_HANDLE_VALUE;
static DWORD trace_size;
static DWORD trace_flush_at;
static char trace_buffer[4096];
static DWORD trace_used;
static bool rotate_trace(void);

#define TRACE_PEER "%02x:%02x"
#define TRACE_SUFFIX(address) (unsigned)(address)[1], (unsigned)(address)[0]

static void flush_trace(void)
{
    if (trace_used) {
        DWORD written;
        if (WriteFile(trace_file, trace_buffer, trace_used, &written, NULL)) {
            trace_size += written;
        }
        trace_used = 0;
    }
}

static void trace(const char *format, ...)
{
    if (trace_file == INVALID_HANDLE_VALUE) {
        return;
    }
    char line[160];
    const int prefix = snprintf(line, sizeof(line), "%lu ", (unsigned long)GetTickCount());
    va_list args;
    va_start(args, format);
    const int count = vsnprintf(line + prefix, sizeof(line) - prefix - 1, format, args);
    va_end(args);
    if (count < 0 || (size_t)(prefix + count) >= sizeof(line) - 1) {
        return;
    }
    line[prefix + count] = '\n';
    const DWORD length = prefix + count + 1;
    if ((trace_size >= TRACE_LIMIT || trace_used + length > TRACE_LIMIT - trace_size) && !rotate_trace()) {
        return;
    }
    if (trace_used + length > sizeof(trace_buffer)) {
        flush_trace();
    }
    if (!trace_used) {
        trace_flush_at = GetTickCount() + TRACE_FLUSH_MS;
    }
    memcpy(trace_buffer + trace_used, line, length);
    trace_used += length;
}

static bool trace_paths(char directory[48], char marker[64], char log[64])
{
    char root[NXDK_SHARED_STORAGE_PATH_LENGTH];
    if (!nxGetSharedStoragePath(root)) {
        return false;
    }
    snprintf(directory, 48, "%s" NXDK_BLUETOOTH_DIRECTORY, root);
    snprintf(marker, 64, "%s\\reconnect.on", directory);
    snprintf(log, 64, "%s\\reconnect.log", directory);
    return true;
}

static void close_trace(void)
{
    if (trace_file != INVALID_HANDLE_VALUE) {
        flush_trace();
        CloseHandle(trace_file);
        trace_file = INVALID_HANDLE_VALUE;
    }
}

static bool open_trace(const char *log, DWORD disposition)
{
    trace_file = CreateFileA(log, GENERIC_WRITE, FILE_SHARE_READ, NULL, disposition,
                             FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH, NULL);
    if (trace_file == INVALID_HANDLE_VALUE) {
        return false;
    }
    trace_size = SetFilePointer(trace_file, 0, NULL, FILE_END);
    if (trace_size == INVALID_SET_FILE_POINTER) {
        close_trace();
        return false;
    }
    return true;
}

static void trace_title(void)
{
    if (trace_file != INVALID_HANDLE_VALUE) {
        char path[MAX_PATH];
        nxGetCurrentXbeNtPath(path);
        const char *title = path;
        // Include the sample directory, since bundled XBEs share a filename.
        char *separator = strrchr(path, '\\');
        if (separator) {
            title = separator + 1;
            *separator = '\0';
            const char *parent = strrchr(path, '\\');
            if (parent) {
                title = parent + 1;
            }
            *separator = '\\';
        }
        trace("title %.80s (Bluetooth trace v%u)", title, (unsigned)TRACE_VERSION);
    }
}

static void restore_trace(void)
{
    char directory[48], marker[64], log[64];
    if (trace_file == INVALID_HANDLE_VALUE && trace_paths(directory, marker, log) &&
        GetFileAttributesA(marker) != INVALID_FILE_ATTRIBUTES) {
        if (open_trace(log, OPEN_ALWAYS)) {
            trace_title();
        }
    }
}

static uint16_t get16(const uint8_t *data)
{
    return (uint16_t)data[0] | ((uint16_t)data[1] << 8);
}

static uint16_t get_be16(const uint8_t *data)
{
    return ((uint16_t)data[0] << 8) | data[1];
}

static void set16(uint8_t *data, uint16_t value)
{
    data[0] = (uint8_t)value;
    data[1] = (uint8_t)(value >> 8);
}

static bool due(DWORD now, DWORD when)
{
    return (int32_t)(now - when) >= 0;
}

static void record_error(const char *operation, int code)
{
    snprintf(host.error, sizeof(host.error), "%s (%d)", operation, code);
    trace("%s (%d)", operation, code);
}

static bool sony_bond(const BluetoothBond *bond)
{
    return bond->vendor_id ? bond->vendor_id == 0x054c : !strncmp(bond->name, "DualSense", 9) || !strcmp(bond->name, "Wireless Controller");
}

static bool bond_pages_host(const BluetoothBond *bond)
{
    if (bond->vendor_id) {
        return bond->vendor_id == 0x054c || bond->vendor_id == 0x057e;
    }
    // Older bonds only carry the advertised name.
    return sony_bond(bond) || !strcmp(bond->name, "Pro Controller") || !strcmp(bond->name, "Pro Control");
}

static void trace_bonds(void)
{
    trace("saved bonds=%u persistent=%u", host.bonds.count, (unsigned)host.bonds.persistent);
    for (unsigned i = 0; i < host.bonds.count; ++i) {
        const BluetoothBond *bond = &host.bonds.entries[i];
        trace("saved " TRACE_PEER " %04x:%04x %.47s %s pages", TRACE_SUFFIX(bond->address),
              (unsigned)bond->vendor_id, (unsigned)bond->product_id, bond->name,
              bond_pages_host(bond) ? "controller" : "host");
    }
}

static void trace_radio_version(void)
{
    if (host.local_version_known) {
        const uint8_t *version = host.local_version;
        trace("radio HCI version=%02x revision=%04x manufacturer=%04x LMP subversion=%04x",
              (unsigned)version[0], (unsigned)get16(version + 1), (unsigned)get16(version + 4),
              (unsigned)get16(version + 6));
    }
}

static void trace_radio(const XboxBluetoothHci *radio)
{
    if (!radio || trace_file == INVALID_HANDLE_VALUE) {
        return;
    }
    uint16_t vendor, product;
    xbox_hci_get_ids(radio, &vendor, &product);
    xbox_hci_get_discard_counts(radio, &host.traced_event_discards, &host.traced_acl_discards);
    trace("adapter USB %04x:%04x", (unsigned)vendor, (unsigned)product);
    trace_radio_version();
    trace("USB HCI framing discards event=%u ACL=%u", host.traced_event_discards, host.traced_acl_discards);
}

static bool rotate_trace(void)
{
    char directory[48], marker[64], log[64], previous[64];
    close_trace();
    if (!trace_paths(directory, marker, log)) {
        return false;
    }
    snprintf(previous, sizeof(previous), "%s\\reconnect.prev.log", directory);
    if (!CopyFileA(log, previous, FALSE) || !open_trace(log, CREATE_ALWAYS)) {
        // Leave the capture on disk if it could not be archived.
        DeleteFileA(marker);
        return false;
    }
    trace("capture continued from reconnect.prev.log (Bluetooth trace v%u)", (unsigned)TRACE_VERSION);
    trace_radio(host.radio);
    trace_bonds();
    return true;
}

static void fail_host(const char *operation, int code)
{
    free(host.realtek_patch);
    host.realtek_patch = NULL;
    record_error(operation, code);
    host.status = XBOX_BT_FAILED;
}

static void enqueue_command(uint16_t opcode, const void *data, uint8_t length)
{
    if (host.command_count == COMMAND_QUEUE_DEPTH) {
        fail_host("HCI command queue full", opcode);
        return;
    }
    uint8_t *packet = host.commands[(host.command_head + host.command_count++) % COMMAND_QUEUE_DEPTH].bytes;
    set16(packet, opcode);
    packet[2] = length;
    if (length) {
        memcpy(packet + 3, data, length);
    }
}

static BluetoothLink *link_from_address(const uint8_t *address)
{
    for (unsigned i = 0; i < XBOX_BT_GAMEPAD_SLOTS; ++i) {
        BluetoothLink *link = &host.links[i];
        if (link->used && !memcmp(link->state.address, address, BT_ADDRESS_SIZE)) {
            return link;
        }
    }
    return NULL;
}

static BluetoothLink *link_from_handle(uint16_t handle)
{
    for (unsigned i = 0; i < XBOX_BT_GAMEPAD_SLOTS; ++i) {
        BluetoothLink *link = &host.links[i];
        if (link->used && link->handle == handle) {
            return link;
        }
    }
    return NULL;
}

static bool link_ready(const BluetoothLink *link)
{
    return link->used && !link->closing && link->encrypted &&
           channel_ready(&link->channels[0]) && channel_ready(&link->channels[1]);
}

static BluetoothLink *link_from_connection(unsigned id)
{
    if (id && host.status != XBOX_BT_FAILED) {
        for (unsigned i = 0; i < XBOX_BT_GAMEPAD_SLOTS; ++i) {
            BluetoothLink *link = &host.links[i];
            if (link->state.connection_id == id && link_ready(link)) {
                return link;
            }
        }
    }
    return NULL;
}

static BluetoothLink *allocate_link(const uint8_t *address, bool bonding)
{
    if (link_from_address(address)) {
        return NULL;
    }
    for (unsigned i = 0; i < XBOX_BT_GAMEPAD_SLOTS; ++i) {
        BluetoothLink *link = &host.links[i];
        if (!link->used) {
            *link = (BluetoothLink){.used = true, .handle = UINT16_MAX, .deadline = GetTickCount() + NEGOTIATION_MS, .bonding = bonding};
            memcpy(link->state.address, address, BT_ADDRESS_SIZE);
            if (++next_connection_id == 0) {
                ++next_connection_id;
            }
            link->state.connection_id = next_connection_id;
            const BluetoothBond *bond = bt_bonds_find(&host.bonds, address);
            if (bond) {
                memcpy(link->state.name, bond->name, sizeof(link->state.name));
                link->state.vendor_id = bond->vendor_id;
                link->state.product_id = bond->product_id;
                link->state.version = bond->version;
            }
            return link;
        }
    }
    return NULL;
}

static void finish_pairing(const BluetoothLink *link)
{
    if (host.status == XBOX_BT_PAIRING && host.pairing_connection_id == link->state.connection_id) {
        host.status = XBOX_BT_READY;
        host.pairing_connection_id = 0;
    }
}

static void forget_link(BluetoothLink *link)
{
    finish_pairing(link);
    host.acl_in_flight -= link->acl_in_flight;
    memset(link, 0, sizeof(*link));
}

static void close_link(BluetoothLink *link)
{
    finish_pairing(link);
    if (link->handle == UINT16_MAX) {
        if (link->outgoing) {
            enqueue_command(HCI_CREATE_CANCEL, link->state.address, BT_ADDRESS_SIZE);
        }
        forget_link(link);
    } else if (!link->closing) {
        trace("disconnect requested " TRACE_PEER, TRACE_SUFFIX(link->state.address));
        uint8_t data[] = {0, 0, 0x13}; // Remote user terminated connection.
        set16(data, link->handle);
        enqueue_command(HCI_DISCONNECT, data, sizeof(data));
        link->closing = true;
    }
}

static bool is_gamepad_class(const uint8_t *class_bytes)
{
    const uint8_t peripheral = class_bytes[0] & 0x3c;
    return (class_bytes[1] & 0x1f) == 5 && (peripheral == 4 || peripheral == 8);
}

static void cancel_inquiry(void)
{
    if (host.inquiry) {
        enqueue_command(HCI_INQUIRY_CANCEL, NULL, 0);
        host.inquiry = false;
    }
}

static bool has_negotiating_link(void)
{
    for (unsigned i = 0; i < XBOX_BT_GAMEPAD_SLOTS; ++i) {
        const BluetoothLink *link = &host.links[i];
        if (link->used && !link_ready(link)) {
            return true;
        }
    }
    return false;
}

static void page_gamepad(BluetoothLink *link, uint8_t page_scan, uint16_t clock)
{
    link->outgoing = true;
    uint8_t data[13] = {0};
    memcpy(data, link->state.address, BT_ADDRESS_SIZE);
    set16(data + 6, 0xcc18);
    data[8] = page_scan;
    set16(data + 10, clock);
    data[12] = 1; // Allow role switch.
    trace("outbound page " TRACE_PEER " pairing=%u repetition=%u clock=%s", TRACE_SUFFIX(link->state.address),
          (unsigned)link->bonding, (unsigned)page_scan, clock & 0x8000 ? "from inquiry" : "unknown");
    enqueue_command(HCI_CREATE_CONNECTION, data, sizeof(data));
}

static bool connect_gamepad(const uint8_t *address, uint8_t page_scan, uint16_t clock, bool bonding)
{
    // Finish the current page before issuing another Create Connection command.
    for (unsigned i = 0; i < XBOX_BT_GAMEPAD_SLOTS; ++i) {
        const BluetoothLink *link = &host.links[i];
        if (link->used && link->outgoing && link->handle == UINT16_MAX) {
            return false;
        }
    }
    BluetoothLink *link = allocate_link(address, bonding);
    if (!link) {
        return false;
    }
    cancel_inquiry();
    page_gamepad(link, page_scan, clock);
    return true;
}

static void copy_name(char *name, const uint8_t *data, size_t length)
{
    size_t i = 0;
    for (; i < length && i < XBOX_BT_NAME_CAPACITY - 1 && data[i]; ++i) {
        const uint8_t ch = data[i];
        name[i] = (ch >= ' ' && ch <= '~') ? ch : '?';
    }
    name[i] = '\0';
}

static Candidate *find_candidate(const uint8_t *address)
{
    for (unsigned i = 0; i < host.candidate_count; ++i) {
        if (!memcmp(host.candidates[i].device.address, address, BT_ADDRESS_SIZE)) {
            return &host.candidates[i];
        }
    }
    return NULL;
}

static void read_advertisement(Candidate *candidate, const uint8_t *data, size_t length)
{
    while (length > 1 && data[0] && data[0] < length) {
        const size_t field_size = data[0] + 1u;
        if (data[1] == 0x09) { // Complete Local Name
            if (field_size > 2 && data[2]) {
                copy_name(candidate->device.name, data + 2, field_size - 2);
                candidate->complete_name = true;
            }
        } else if (data[1] == 0x08 && !candidate->device.name[0]) { // Shortened Local Name
            copy_name(candidate->device.name, data + 2, field_size - 2);
        } else if (data[1] == 0x10 && field_size == 10 && get16(data + 2) == 2) { // Device ID, USB vendor namespace
            candidate->vendor_id = get16(data + 4);
            candidate->product_id = get16(data + 6);
            candidate->version = get16(data + 8);
        }
        data += field_size;
        length -= field_size;
    }
}

static void inquiry_result(const uint8_t *data, size_t length, uint8_t event)
{
    if (host.status != XBOX_BT_DISCOVERING || !length || !data[0]) {
        return;
    }
    const size_t stride = event == EVT_EXTENDED_INQUIRY_RESULT ? 254 : 14;
    if ((length - 1) / stride < data[0]) {
        return;
    }
    for (unsigned i = 0; i < data[0]; ++i) {
        const uint8_t *result = data + 1 + i * stride;
        const unsigned class_offset = event == EVT_INQUIRY_RESULT ? 9 : 8;
        if (!is_gamepad_class(result + class_offset) || link_from_address(result)) {
            continue;
        }
        Candidate *candidate = find_candidate(result);
        if (!candidate) {
            if (host.candidate_count == DISCOVERY_LIMIT) {
                continue;
            }
            candidate = &host.candidates[host.candidate_count++];
            memset(candidate, 0, sizeof(*candidate));
            memcpy(candidate->device.address, result, BT_ADDRESS_SIZE);
        }
        candidate->page_scan = result[6] <= PAGE_SCAN_R2 ? result[6] : PAGE_SCAN_R2;
        candidate->clock = get16(result + class_offset + 3) | 0x8000;
        if (event == EVT_EXTENDED_INQUIRY_RESULT) {
            read_advertisement(candidate, result + 14, 240);
        }
    }
}

static bool queue_l2cap(BluetoothLink *link, uint16_t cid, const uint8_t *data, size_t length)
{
    uint8_t message[ACL_TX_CAPACITY - 4];
    const size_t total = length + 4;
    const size_t payload = host.acl_capacity < sizeof(message) ? host.acl_capacity : sizeof(message);
    if (total > sizeof(message) || !payload || (total + payload - 1) / payload > ACL_QUEUE_DEPTH - host.packet_count) {
        return false;
    }
    set16(message, (uint16_t)length);
    set16(message + 2, cid);
    memcpy(message + 4, data, length);
    const uint16_t first_fragment = host.non_flushable_acl &&
                                            (cid == L2CAP_SIGNAL || cid == link->channels[L2CAP_SDP - L2CAP_CONTROL].remote)
                                        ? 0
                                        : 0x2000;
    for (size_t offset = 0; offset < total; offset += payload) {
        const size_t remaining = total - offset;
        const size_t chunk = remaining < payload ? remaining : payload;
        uint8_t *packet = host.packets[(host.packet_head + host.packet_count++) % ACL_QUEUE_DEPTH].bytes;
        set16(packet, link->handle | (offset ? 0x1000 : first_fragment));
        set16(packet + 2, (uint16_t)chunk);
        memcpy(packet + 4, message + offset, chunk);
    }
    return true;
}

static void signal(BluetoothLink *link, uint8_t code, uint8_t id, const void *data, size_t length)
{
    uint8_t payload[14];
    if (length > sizeof(payload) - 4) {
        close_link(link);
        return;
    }
    payload[0] = code;
    payload[1] = id;
    set16(payload + 2, (uint16_t)length);
    memcpy(payload + 4, data, length);
    if (!queue_l2cap(link, L2CAP_SIGNAL, payload, length + 4)) {
        record_error("ACL signaling queue full", code);
        close_link(link);
    }
}

static uint8_t next_signal(void)
{
    if (++host.next_signal == 0) {
        ++host.next_signal;
    }
    return host.next_signal;
}

static bool channel_ready(const L2capChannel *channel)
{
    return channel->configured_local && channel->configured_remote;
}

static void request_channel(BluetoothLink *link, unsigned index)
{
    L2capChannel *channel = &link->channels[index];
    if (channel->remote || channel->pending_connect) {
        return;
    }
    uint8_t data[4];
    set16(data, index ? L2CAP_PSM_INTERRUPT : L2CAP_PSM_CONTROL);
    set16(data + 2, L2CAP_CONTROL + index);
    channel->pending_connect = next_signal();
    if (!index) {
        link->initiated_hid = true;
    }
    trace("host HID open " TRACE_PEER " channel=%u", TRACE_SUFFIX(link->state.address), index);
    signal(link, L2CAP_CONNECT_REQUEST, channel->pending_connect, data, sizeof(data));
}

static void request_config(BluetoothLink *link, L2capChannel *channel)
{
    uint8_t data[8] = {0, 0, 0, 0, 1, 2, 0, 0};
    set16(data, channel->remote);
    set16(data + 6, ACL_RX_CAPACITY);
    channel->pending_config = next_signal();
    // SDP accepts the default Basic-mode MTU and needs no configuration options.
    const size_t length = channel == &link->channels[L2CAP_SDP - L2CAP_CONTROL] ? 4 : sizeof(data);
    signal(link, L2CAP_CONFIG_REQUEST, channel->pending_config, data, length);
}

static void accept_channel(BluetoothLink *link, unsigned index)
{
    L2capChannel *channel = &link->channels[index];
    uint8_t reply[8] = {0};
    set16(reply, L2CAP_CONTROL + index);
    set16(reply + 2, channel->remote);
    trace("L2CAP accepted " TRACE_PEER " cid=%04x remote=%04x", TRACE_SUFFIX(link->state.address),
          L2CAP_CONTROL + index, (unsigned)channel->remote);
    signal(link, L2CAP_CONNECT_RESPONSE, channel->incoming_connect, reply, sizeof(reply));
    channel->incoming_connect = 0;
    request_config(link, channel);
}

static void configure_channel(BluetoothLink *link, uint8_t id, const uint8_t *data, size_t length)
{
    const uint16_t cid = get16(data);
    if (cid < L2CAP_CONTROL || cid > L2CAP_SDP) {
        return;
    }
    L2capChannel *channel = &link->channels[cid - L2CAP_CONTROL];
    if (!channel->remote) {
        return;
    }

    uint8_t reply[10] = {0};
    size_t reply_length = 6;
    set16(reply, channel->remote);
    const uint16_t flags = get16(data + 2);
    for (size_t offset = 4; offset < length;) {
        if (length - offset < 2 || data[offset + 1] > length - offset - 2) {
            close_link(link);
            return;
        }
        const uint8_t size = data[offset + 1];
        if ((data[offset] & 0x7f) == 1 && size == 2) {
            channel->mtu = get16(data + offset + 2);
            // Acknowledge the peer's explicit MTU in the response.
            reply[6] = 1;
            reply[7] = 2;
            set16(reply + 8, channel->mtu);
            reply_length = sizeof(reply);
        }
        if (data[offset] == 4 && (size != 9 || data[offset + 2] != 0)) {
            set16(reply + 4, 1); // Request Basic mode.
        }
        offset += size + 2;
    }
    set16(reply + 2, flags & 1);
    signal(link, L2CAP_CONFIG_RESPONSE, id, reply, reply_length);
    channel->configured_remote = !flags && !get16(reply + 4);
    trace("L2CAP peer config " TRACE_PEER " cid=%04x result=%u",
          TRACE_SUFFIX(link->state.address), (unsigned)cid, (unsigned)get16(reply + 4));
}

static uint16_t local_cid_for_psm(uint16_t psm)
{
    switch (psm) {
    case L2CAP_PSM_CONTROL:
        return L2CAP_CONTROL;
    case L2CAP_PSM_INTERRUPT:
        return L2CAP_INTERRUPT;
    case L2CAP_PSM_SDP:
        return L2CAP_SDP;
    default:
        return 0;
    }
}

static void process_signal(BluetoothLink *link, uint8_t code, uint8_t id, const uint8_t *data, size_t length)
{
    trace("L2CAP RX " TRACE_PEER " code=%02x id=%u", TRACE_SUFFIX(link->state.address), (unsigned)code, (unsigned)id);
    const bool hid_was_ready = link_ready(link);
    const bool control_was_ready = channel_ready(&link->channels[0]);
    switch (code) {
    case L2CAP_CONNECT_REQUEST:
        if (length == 4) {
            const uint16_t psm = get16(data);
            const uint16_t scid = get16(data + 2);
            const uint16_t cid = local_cid_for_psm(psm);
            L2capChannel *channel = cid ? &link->channels[cid - L2CAP_CONTROL] : NULL;
            uint8_t reply[8] = {0};
            set16(reply + 2, scid);
            trace("L2CAP open " TRACE_PEER " psm=%04x scid=%04x", TRACE_SUFFIX(link->state.address),
                  (unsigned)psm, (unsigned)scid);
            if (!channel) {
                set16(reply + 4, 2); // PSM not supported.
            } else if (scid < 0x40) {
                set16(reply + 4, 6); // Invalid source CID.
            } else if (channel->remote || link->peer_hid_disconnecting) {
                set16(reply + 4, 4); // No resources.
            } else {
                // The controller can start its own HID channels during a
                // reconnect. Prefer that request to our outstanding open.
                channel->pending_connect = 0;
                if (cid == L2CAP_CONTROL) {
                    link->initiated_hid = false;
                }
                channel->remote = scid;
                channel->incoming_connect = id;
                trace("peer channel open " TRACE_PEER " psm=%04x encrypted=%u",
                      TRACE_SUFFIX(link->state.address), (unsigned)psm, (unsigned)link->encrypted);
                if (link->encrypted) {
                    accept_channel(link, cid - L2CAP_CONTROL);
                    break;
                }
                set16(reply, cid);
                set16(reply + 4, 1); // Pending.
                set16(reply + 6, 1); // Authentication pending.
            }
            trace("L2CAP open reply " TRACE_PEER " psm=%04x result=%u", TRACE_SUFFIX(link->state.address),
                  (unsigned)psm, (unsigned)get16(reply + 4));
            signal(link, L2CAP_CONNECT_RESPONSE, id, reply, sizeof(reply));
        }
        break;
    case L2CAP_CONNECT_RESPONSE:
        if (length == 8) {
            const uint16_t cid = get16(data + 2);
            if (cid == L2CAP_CONTROL || cid == L2CAP_INTERRUPT) {
                L2capChannel *channel = &link->channels[cid - L2CAP_CONTROL];
                if (channel->pending_connect != id) {
                    return;
                }
                const uint16_t result = get16(data + 4);
                trace("HID open reply " TRACE_PEER " cid=%04x dcid=%04x result=%u status=%u",
                      TRACE_SUFFIX(link->state.address), (unsigned)cid, (unsigned)get16(data),
                      (unsigned)result, (unsigned)get16(data + 6));
                if (result == 1) {
                    return;
                }
                channel->pending_connect = 0;
                if (result || get16(data) < 0x40) {
                    record_error("HID channel rejected", result);
                    close_link(link);
                    return;
                }
                channel->remote = get16(data);
                request_config(link, channel);
            }
        }
        break;
    case L2CAP_CONFIG_REQUEST:
        if (length >= 4 && link->encrypted) {
            trace("L2CAP config request " TRACE_PEER " dcid=%04x flags=%04x options=%u",
                  TRACE_SUFFIX(link->state.address), (unsigned)get16(data),
                  (unsigned)get16(data + 2), (unsigned)(length - 4));
            configure_channel(link, id, data, length);
        }
        break;
    case L2CAP_CONFIG_RESPONSE:
        if (length >= 6) {
            for (unsigned i = 0; i < L2CAP_CHANNEL_COUNT; ++i) {
                L2capChannel *channel = &link->channels[i];
                if (channel->pending_config == id) {
                    channel->configured_local = !get16(data + 2) && !get16(data + 4);
                    trace("L2CAP host config " TRACE_PEER " cid=%04x scid=%04x flags=%04x result=%u",
                          TRACE_SUFFIX(link->state.address), L2CAP_CONTROL + i, (unsigned)get16(data),
                          (unsigned)get16(data + 2), (unsigned)get16(data + 4));
                    if (channel->configured_local) {
                        channel->pending_config = 0;
                    }
                    break;
                }
            }
        }
        break;
    case L2CAP_DISCONNECT_REQUEST:
        if (length == 4) {
            signal(link, L2CAP_DISCONNECT_RESPONSE, id, data, length);
            const uint16_t cid = get16(data);
            const uint16_t peer_cid = get16(data + 2);
            trace("L2CAP disconnect " TRACE_PEER " dcid=%04x scid=%04x",
                  TRACE_SUFFIX(link->state.address), (unsigned)cid, (unsigned)peer_cid);
            if (cid < L2CAP_CONTROL || cid > L2CAP_SDP || !peer_cid) {
                break;
            }
            L2capChannel *channel = &link->channels[cid - L2CAP_CONTROL];
            if (channel->remote == peer_cid) {
                *channel = (L2capChannel){0};
                if (cid != L2CAP_SDP && !link->peer_hid_disconnecting && !link->closing) {
                    // Keep the ACL link alive for the response and let the
                    // pad close its other HID channel before we disconnect.
                    finish_pairing(link);
                    link->peer_hid_disconnecting = true;
                    link->deadline = GetTickCount() + PEER_HID_DISCONNECT_MS;
                }
            }
        }
        break;
    case L2CAP_INFORMATION_REQUEST:
        if (length == 2) {
            uint8_t reply[8] = {data[0], data[1], 0, 0};
            const bool extended_features = get16(data) == L2CAP_INFO_EXTENDED_FEATURES;
            // Support Basic mode with an empty extended feature mask.
            reply[2] = extended_features ? 0 : 1;
            signal(link, L2CAP_INFORMATION_RESPONSE, id, reply, extended_features ? sizeof(reply) : 4);
        }
        break;
    case L2CAP_REJECT:
        for (unsigned i = 0; i < L2CAP_CHANNEL_COUNT; ++i) {
            if (link->channels[i].pending_connect == id || link->channels[i].pending_config == id) {
                record_error("HID signaling rejected", id);
                close_link(link);
                break;
            }
        }
        break;
    default: {
        const uint8_t reply[2] = {0, 0};
        signal(link, L2CAP_REJECT, id, reply, sizeof(reply));
        break;
    }
    }

    if (!link->peer_hid_disconnecting && !link->wait_for_peer_hid &&
        !control_was_ready && channel_ready(&link->channels[0])) {
        if (link->initiated_hid || link->open_interrupt_after_control) {
            request_channel(link, 1);
        } else {
            // Give a pad that opened control time to open interrupt too.
            link->initiate_hid_at = GetTickCount() + HID_RECONNECT_GRACE_MS;
        }
    }
    if (!hid_was_ready && link_ready(link)) {
        trace("HID channels ready " TRACE_PEER, TRACE_SUFFIX(link->state.address));
    }
}

static void receive_report(BluetoothLink *link, const uint8_t *data, size_t length)
{
    if (!link->state.reports) {
        trace("first input " TRACE_PEER, TRACE_SUFFIX(link->state.address));
    }
    link->state.report_size = (unsigned)length;
    memcpy(link->state.report, data, length);
    ++link->state.reports;
    if (link->input_count == INPUT_QUEUE_DEPTH) {
        link->input_head = (link->input_head + 1) % INPUT_QUEUE_DEPTH;
        --link->input_count;
    }
    HidReport *report = &link->inputs[(link->input_head + link->input_count++) % INPUT_QUEUE_DEPTH];
    report->length = (uint8_t)length;
    memcpy(report->bytes, data, length);
    finish_pairing(link);
}

static void receive_control(BluetoothLink *link, const uint8_t *data, size_t length)
{
    HidTransaction *transaction = &link->control;
    if (!transaction->pending || transaction->result) {
        return;
    }
    if (data[0] == transaction->expected && length > 1 && length <= sizeof(transaction->response.bytes) + 1 &&
        data[1] == transaction->id) {
        transaction->result = transaction->response.length = (uint8_t)(length - 1);
        memcpy(transaction->response.bytes, data + 1, length - 1);
    } else if ((data[0] & 0xf0) == HIDP_HANDSHAKE) {
        transaction->result = data[0] == HIDP_HANDSHAKE && transaction->expected == HIDP_HANDSHAKE ? transaction->sent_size : -1;
    }
}

// Return the size of one SDP data element sequence, including its header.
static size_t sdp_sequence(const uint8_t *data, size_t length)
{
    if (length < 2 || data[0] < 0x35 || data[0] > 0x37) {
        return 0;
    }
    const size_t size_bytes = 1u << (data[0] - 0x35);
    if (length <= size_bytes) {
        return 0;
    }
    size_t size = 0;
    for (size_t i = 1; i <= size_bytes; ++i) {
        size = size * 256 + data[i];
    }
    return size && size <= length - size_bytes - 1 ? size + size_bytes + 1 : 0;
}

static unsigned sdp_request_error(uint8_t pdu, const uint8_t *data, size_t length)
{
    size_t offset;
    if (pdu == SDP_ATTRIBUTES) {
        offset = 4; // Service record handle.
    } else {
        offset = sdp_sequence(data, length);
        if (!offset) {
            return SDP_INVALID_REQUEST_SYNTAX;
        }
    }
    if (length < offset + 3 || get_be16(data + offset) < (pdu == SDP_SEARCH ? 1 : 7)) {
        return SDP_INVALID_REQUEST_SYNTAX;
    }
    offset += 2; // Maximum record count or attribute byte count.
    if (pdu != SDP_SEARCH) {
        const size_t attrs = sdp_sequence(data + offset, length - offset);
        if (!attrs) {
            return SDP_INVALID_REQUEST_SYNTAX;
        }
        offset += attrs;
    }
    if (offset >= length || data[offset] != length - offset - 1 || data[offset]) {
        return SDP_INVALID_CONTINUATION;
    }
    return pdu == SDP_ATTRIBUTES ? SDP_INVALID_RECORD_HANDLE : 0;
}

static void receive_sdp(BluetoothLink *link, const uint8_t *data, size_t length)
{
    if (length < 5 || (data[0] != SDP_SEARCH && data[0] != SDP_ATTRIBUTES && data[0] != SDP_SEARCH_ATTRIBUTES)) {
        return;
    }
    const uint8_t pdu = data[0];
    const unsigned error = get_be16(data + 3) == length - 5 ? sdp_request_error(pdu, data + 5, length - 5) : SDP_INVALID_PDU_SIZE;
    uint8_t reply[10] = {SDP_ERROR, data[1], data[2], 0, 2, 0, (uint8_t)error};
    if (!error) {
        // This host has no SDP records. Return an empty, final result.
        reply[0] = pdu == SDP_SEARCH ? SDP_SEARCH_RESPONSE : SDP_SEARCH_ATTRIBUTES_RESPONSE;
        reply[4] = 5;
        reply[6] = pdu == SDP_SEARCH ? 0 : 2;
        reply[7] = pdu == SDP_SEARCH ? 0 : 0x35;
    }
    trace("SDP " TRACE_PEER " request=%02x reply=%02x error=%u", TRACE_SUFFIX(link->state.address),
          (unsigned)pdu, (unsigned)reply[0], error);
    if (!queue_l2cap(link, link->channels[L2CAP_SDP - L2CAP_CONTROL].remote, reply, 5u + reply[4])) {
        record_error("SDP transmit queue full", pdu);
        close_link(link);
    }
}

static void process_l2cap(BluetoothLink *link, const uint8_t *packet, size_t length)
{
    const uint16_t cid = get16(packet + 2);
    const uint8_t *data = packet + 4;
    length -= 4;
    if (cid == L2CAP_SIGNAL) {
        while (length >= 4) {
            const unsigned payload = get16(data + 2);
            if (payload > length - 4 || !data[1]) {
                return;
            }
            process_signal(link, data[0], data[1], data + 4, payload);
            data += payload + 4;
            length -= payload + 4;
        }
    } else if (cid == L2CAP_INTERRUPT && link_ready(link) &&
               length > 1 && length <= sizeof(link->state.report) + 1 && data[0] == HIDP_INPUT) {
        receive_report(link, data + 1, length - 1);
    } else if (cid == L2CAP_CONTROL && link_ready(link) && length) {
        receive_control(link, data, length);
    } else if (cid == L2CAP_SDP && link->encrypted && channel_ready(&link->channels[L2CAP_SDP - L2CAP_CONTROL])) {
        receive_sdp(link, data, length);
    } else if (!link_ready(link)) {
        trace("L2CAP data during setup " TRACE_PEER " cid=%04x bytes=%u",
              TRACE_SUFFIX(link->state.address), (unsigned)cid, (unsigned)length);
    }
}

static void receive_acl(const uint8_t *packet, size_t length)
{
    if (length < 4 || get16(packet + 2) != length - 4) {
        trace("ACL RX invalid HCI length=%u", (unsigned)length);
        return;
    }
    const uint16_t header = get16(packet);
    BluetoothLink *link = link_from_handle(header & 0xfff);
    if (!link || link->closing) {
        return;
    }
    const uint8_t *data = packet + 4;
    length -= 4;

    if ((header & 0x3000) != 0x1000) {
        link->fragment_length = 0;
        link->fragment_size = 0;
        if (length < 4) {
            trace("ACL RX missing L2CAP header handle=%04x bytes=%u", (unsigned)link->handle, (unsigned)length);
            return;
        }
        link->fragment_size = (size_t)get16(data) + 4;
        if (link->fragment_size > sizeof(link->fragment)) {
            trace("ACL RX oversized L2CAP frame handle=%04x bytes=%u", (unsigned)link->handle,
                  (unsigned)link->fragment_size);
            link->fragment_size = 0;
            return;
        }
    }
    if (!link->fragment_size || length > link->fragment_size - link->fragment_length) {
        trace("ACL RX unexpected fragment handle=%04x bytes=%u expected=%u buffered=%u", (unsigned)link->handle,
              (unsigned)length, (unsigned)link->fragment_size, (unsigned)link->fragment_length);
        link->fragment_size = 0;
        return;
    }
    memcpy(link->fragment + link->fragment_length, data, length);
    link->fragment_length += length;
    if (link->fragment_length == link->fragment_size) {
        link->fragment_size = 0;
        process_l2cap(link, link->fragment, link->fragment_length);
    }
}

static void connection_request(const uint8_t *data)
{
    const BluetoothBond *bond = bt_bonds_find(&host.bonds, data);
    const bool allowed = !host.disconnecting && data[9] == 1 && bond;
    BluetoothLink *link = link_from_address(data);
    // If the selected pad pages us while the host is paging it, accept the request
    // using the same link. The radio reports one connection-complete event.
    if (link) {
        if (data[9] == 1 && link->accepting) {
            return;
        }
        if (host.disconnecting || data[9] != 1 || link->handle != UINT16_MAX || link->closing) {
            link = NULL;
        }
    } else if (allowed) {
        link = allocate_link(data, false);
    }
    if (link) {
        cancel_inquiry();
        link->accepting = true;
        link->peer_reconnect = !link->bonding && !link->outgoing && bond && bond_pages_host(bond);
        // Sony pads open SDP and then both HID channels on a saved inbound
        // connection. Opening HID here races the pad's own requests.
        link->wait_for_peer_hid = link->peer_reconnect && sony_bond(bond);
        link->open_interrupt_after_control = link->peer_reconnect && !sony_bond(bond);
    }
    trace("inbound page " TRACE_PEER " %s%s", TRACE_SUFFIX(data), link ? "accepted" : "rejected",
          link && link->peer_reconnect ? " controller reconnect" : "");
    uint8_t reply[7];
    memcpy(reply, data, BT_ADDRESS_SIZE);
    reply[6] = 0x0f;
    if (link) {
        // Request the central role for Switch Pro reconnects.
        reply[6] = link->open_interrupt_after_control ? 0 : 1;
    }
    enqueue_command(link ? HCI_ACCEPT_CONNECTION : HCI_REJECT_CONNECTION, reply, sizeof(reply));
}

static void page_failed(BluetoothLink *link, uint8_t status)
{
    if (link->outgoing && link->accepting) {
        // The outbound attempt may fail independently of the accepted page.
        link->outgoing = false;
        link->deadline = GetTickCount() + PAGE_COLLISION_TIMEOUT_MS;
        return;
    }
    if (link->bonding && !host.disconnecting && !link->retried_pairing_page && status == HCI_PAGE_TIMEOUT) {
        // The discovery clock estimate can age while a user picks a device.
        // Retry once without it and allow for a slower page scan interval.
        link->retried_pairing_page = true;
        link->deadline = GetTickCount() + NEGOTIATION_MS;
        trace("retry pairing page " TRACE_PEER " without inquiry clock", TRACE_SUFFIX(link->state.address));
        page_gamepad(link, PAGE_SCAN_R2, 0);
        return;
    }
    if (link->bonding && !host.disconnecting) {
        record_error(status == HCI_PAGE_TIMEOUT ? "Bluetooth page timed out" : "Bluetooth connection", status);
    }
    // Leave time for incoming pages between automatic reconnect attempts.
    if (link->outgoing) {
        const DWORD now = GetTickCount();
        host.next_reconnect = now + (due(now, host.reconnect_startup_end) ? RECONNECT_IDLE_MS : RECONNECT_INTERVAL_MS);
    }
    forget_link(link);
}

static void authenticate_link(BluetoothLink *link)
{
    uint8_t request[2];
    set16(request, link->handle);
    link->defer_authentication = false;
    trace("host authentication " TRACE_PEER, TRACE_SUFFIX(link->state.address));
    enqueue_command(HCI_AUTHENTICATION, request, sizeof(request));
}

static void defer_authentication(BluetoothLink *link)
{
    link->defer_authentication = true;
    link->authenticate_at = GetTickCount() + PEER_AUTH_GRACE_MS;
    trace("waiting for controller authentication " TRACE_PEER, TRACE_SUFFIX(link->state.address));
}

static void connection_complete(const uint8_t *data)
{
    BluetoothLink *link = link_from_address(data + 3);
    trace("ACL " TRACE_PEER " status=%02x encrypted=%u", TRACE_SUFFIX(data + 3),
          (unsigned)data[0], (unsigned)data[10]);
    if (data[0]) {
        if (link && link->handle == UINT16_MAX) {
            page_failed(link, data[0]);
        }
    } else if (link && link->handle == UINT16_MAX && data[9] == 1 && !host.disconnecting) {
        const bool xbox_reconnect = link->accepting && !link->bonding &&
                                    (link->state.vendor_id == 0x045e ||
                                     !strcmp(link->state.name, "Xbox Wireless Controller"));
        link->handle = get16(data + 1) & 0xfff;
        link->deadline = GetTickCount() + NEGOTIATION_MS;
        link->accepting = false;
        if (data[10] && !link->bonding) {
            enable_link(link);
        } else if (xbox_reconnect || link->open_interrupt_after_control) {
            // Xbox and Switch Pro can start security on an inbound link.
            defer_authentication(link);
        } else {
            authenticate_link(link);
        }
    } else if (!link || link->handle != (get16(data + 1) & 0xfff)) {
        uint8_t disconnect[] = {data[1], data[2], 0x13};
        enqueue_command(HCI_DISCONNECT, disconnect, sizeof(disconnect));
    }
}

static void link_key_request(const uint8_t *address)
{
    const BluetoothLink *link = link_from_address(address);
    const BluetoothBond *bond = bt_bonds_find(&host.bonds, address);
    // A radio may ask for the key before reporting the incoming ACL link.
    // Explicitly selecting a device can replace an old bond.
    if (!bond || host.disconnecting || (link && (link->bonding || link->closing))) {
        trace("saved key " TRACE_PEER " declined", TRACE_SUFFIX(address));
        enqueue_command(HCI_LINK_KEY_NEGATIVE, address, BT_ADDRESS_SIZE);
        return;
    }
    trace("saved key " TRACE_PEER " supplied", TRACE_SUFFIX(address));
    uint8_t reply[BT_ADDRESS_SIZE + BT_LINK_KEY_SIZE];
    memcpy(reply, address, BT_ADDRESS_SIZE);
    memcpy(reply + BT_ADDRESS_SIZE, bond->key, BT_LINK_KEY_SIZE);
    enqueue_command(HCI_LINK_KEY_REPLY, reply, sizeof(reply));
}

static void commit_link_key(BluetoothLink *link)
{
    if (link->encrypted && link->have_key) {
        BluetoothBond bond = {0};
        memcpy(bond.address, link->state.address, sizeof(bond.address));
        memcpy(bond.key, link->key, sizeof(bond.key));
        memcpy(bond.name, link->state.name, sizeof(bond.name));
        bond.vendor_id = link->state.vendor_id;
        bond.product_id = link->state.product_id;
        bond.version = link->state.version;
        if (!bt_bonds_save(&host.bonds, &bond)) {
            trace("could not save Bluetooth pairing");
        }
        memset(link->key, 0, sizeof(link->key));
        link->have_key = false;
    }
}

static void link_key_notification(const uint8_t *data)
{
    BluetoothLink *link = link_from_address(data);
    const uint8_t type = data[BT_ADDRESS_SIZE + BT_LINK_KEY_SIZE];
    const bool refreshed = type == 6 && bt_bonds_find(&host.bonds, data);
    trace("link key notification " TRACE_PEER " type=%u", TRACE_SUFFIX(data), (unsigned)type);
    // Bond with production SSP keys. Debug keys are unsuitable for persistence.
    if (link && !link->closing &&
        ((link->bonding && (type == 4 || type == 5 || type == 7 || type == 8)) || refreshed)) {
        memcpy(link->key, data + BT_ADDRESS_SIZE, sizeof(link->key));
        link->have_key = true;
        commit_link_key(link);
    }
}

static void io_capability_request(const uint8_t *address)
{
    const BluetoothLink *link = link_from_address(address);
    uint8_t reply[9];
    memcpy(reply, address, BT_ADDRESS_SIZE);
    if (link && link->bonding) {
        reply[6] = 3; // NoInputNoOutput.
        reply[7] = 0; // No OOB data.
        reply[8] = 4; // General bonding, without MITM protection.
        enqueue_command(HCI_IO_CAPABILITY_REPLY, reply, sizeof(reply));
    } else {
        reply[6] = 0x18; // Pairing not allowed.
        enqueue_command(HCI_IO_CAPABILITY_NEGATIVE, reply, 7);
    }
}

static void enable_link(BluetoothLink *link)
{
    if (link->encrypted) {
        return;
    }
    link->defer_authentication = false;
    link->encrypted = true;
    if (link->peer_reconnect) {
        link->deadline = GetTickCount() + PEER_NEGOTIATION_MS;
    }
    commit_link_key(link);
    // Older bonds may only have a shortened inquiry name. Resolve the full
    // name after authentication so SDL can identify the restored HID device.
    if (link->resolve_name || !link->state.vendor_id || !link->state.name[0]) {
        uint8_t name_request[10] = {0};
        memcpy(name_request, link->state.address, BT_ADDRESS_SIZE);
        name_request[6] = 1;
        enqueue_command(HCI_REMOTE_NAME, name_request, sizeof(name_request));
    }
    for (unsigned i = 0; i < L2CAP_CHANNEL_COUNT; ++i) {
        if (link->channels[i].incoming_connect) {
            accept_channel(link, i);
        }
    }
    const BluetoothBond *bond = bt_bonds_find(&host.bonds, link->state.address);
    if (link->outgoing && (link->bonding || (bond && bond_pages_host(bond)))) {
        request_channel(link, 0);
    }
    link->initiate_hid_at = GetTickCount() + HID_RECONNECT_GRACE_MS;
}

static void encryption_changed(BluetoothLink *link, const uint8_t *data)
{
    trace("encryption " TRACE_PEER " status=%02x mode=%u", TRACE_SUFFIX(link->state.address),
          (unsigned)data[0], (unsigned)data[3]);
    if (data[0] || !data[3]) {
        record_error("Bluetooth encryption", data[0]);
        close_link(link);
        return;
    }
    enable_link(link);
}

static void authentication_complete(BluetoothLink *link, const uint8_t *data)
{
    link->defer_authentication = false;
    const uint8_t status = data[0];
    trace("authentication " TRACE_PEER " status=%02x", TRACE_SUFFIX(link->state.address), (unsigned)status);
    if (status == HCI_TRANSACTION_COLLISION && !link->bonding) {
        if (link->encrypted) {
            return;
        }
        if (!link->retried_authentication) {
            // Give the peer's transaction time to finish on this ACL link.
            link->retried_authentication = true;
            defer_authentication(link);
            return;
        }
    }
    if (status) {
        record_error(status == HCI_PIN_OR_KEY_MISSING && !link->bonding ? "Link key missing. Pair again"
                                                                        : "Bluetooth authentication",
                     status);
        close_link(link);
    } else if (!link->encrypted) {
        uint8_t request[3] = {data[1], data[2], 1};
        enqueue_command(HCI_ENCRYPT, request, sizeof(request));
    }
}

static bool trace_hci_command(uint16_t opcode)
{
    return opcode == HCI_CREATE_CONNECTION || opcode == HCI_ACCEPT_CONNECTION || opcode == HCI_LINK_KEY_REPLY ||
           opcode == HCI_AUTHENTICATION || opcode == HCI_ENCRYPT || opcode == HCI_REMOTE_NAME;
}

static void configure_adapter(void)
{
    static const uint8_t ssp = 1;
    static const uint8_t page_scan = 2;
    static const uint8_t page_timeout[] = {0x00, 0x10};        // 2.56 seconds.
    static const uint8_t scan_activity[] = {0x50, 0, 0x12, 0}; // 50 ms interval, 11.25 ms window.
    static const uint8_t interlaced = 1;
    static const uint8_t extended_inquiry = 2;
    static const uint8_t name[248] = "XBDK";
    static const uint8_t computer[] = {0x04, 0x01, 0};
    static const uint8_t events[] = {EVT_INQUIRY_COMPLETE, EVT_INQUIRY_RESULT, EVT_INQUIRY_RSSI,
                                     EVT_EXTENDED_INQUIRY_RESULT, EVT_CONNECTION_COMPLETE, EVT_CONNECTION_REQUEST,
                                     EVT_DISCONNECTION_COMPLETE, EVT_AUTHENTICATION_COMPLETE, EVT_REMOTE_NAME,
                                     EVT_ENCRYPTION_CHANGE, EVT_COMMAND_COMPLETE, EVT_COMMAND_STATUS, EVT_ROLE_CHANGE,
                                     EVT_COMPLETED_PACKETS, EVT_MODE_CHANGE, EVT_PIN_REQUEST, EVT_LINK_KEY_REQUEST,
                                     EVT_LINK_KEY_NOTIFY, EVT_IO_CAPABILITY_REQUEST, EVT_CONFIRM_REQUEST,
                                     EVT_PAIRING_COMPLETE};
    uint8_t mask[8] = {0};
    for (unsigned i = 0; i < sizeof(events); ++i) {
        const unsigned bit = events[i] - 1;
        mask[bit / 8] |= 1u << (bit % 8);
    }
    enqueue_command(HCI_SET_EVENT_MASK, mask, sizeof(mask));
    enqueue_command(HCI_READ_ADDRESS, NULL, 0);
    enqueue_command(HCI_READ_LOCAL_FEATURES, NULL, 0);
    enqueue_command(HCI_READ_BUFFERS, NULL, 0);
    enqueue_command(HCI_WRITE_NAME, name, sizeof(name));
    enqueue_command(HCI_WRITE_CLASS, computer, sizeof(computer));
    enqueue_command(HCI_WRITE_SSP, &ssp, sizeof(ssp));
    enqueue_command(HCI_WRITE_PAGE_TIMEOUT, page_timeout, sizeof(page_timeout));
    // Older radios can fall back to plain inquiry with address-only results.
    enqueue_command(HCI_WRITE_INQUIRY_MODE, &extended_inquiry, sizeof(extended_inquiry));
    // Scan frequently for short controller-initiated reconnect attempts.
    enqueue_command(HCI_WRITE_PAGE_SCAN_ACTIVITY, scan_activity, sizeof(scan_activity));
    enqueue_command(HCI_WRITE_PAGE_SCAN_TYPE, &interlaced, sizeof(interlaced));
    enqueue_command(HCI_WRITE_SCAN, &page_scan, sizeof(page_scan));
}

static bool rtl8761bu_rom(const uint8_t *version)
{
    return version[0] == 0x0a && get16(version + 1) == 0x000b && version[3] == 0x0a &&
           get16(version + 4) == 0x005d && get16(version + 6) == 0x8761;
}

static void send_realtek_fragment(void)
{
    uint8_t data[1 + REALTEK_FRAGMENT_SIZE];
    const size_t remaining = host.realtek_patch_size - host.realtek_patch_sent;
    const bool last = remaining < REALTEK_FRAGMENT_SIZE;
    const size_t length = last ? remaining : REALTEK_FRAGMENT_SIZE;
    data[0] = host.realtek_fragment_index | (last ? REALTEK_FRAGMENT_LAST : 0);
    memcpy(data + 1, host.realtek_patch + host.realtek_patch_sent, length);
    host.realtek_patch_sent += length;
    host.realtek_fragment_index = host.realtek_fragment_index == 0x7f ? 1 : host.realtek_fragment_index + 1;
    host.verify_realtek_patch = last;
    enqueue_command(HCI_REALTEK_DOWNLOAD, data, length + 1);
}

static void setup_realtek_patch(uint8_t rom)
{
    const BtRtl8761buPatchResult result = bt_rtl8761bu_read_patch(rom, &host.realtek_patch, &host.realtek_patch_size);
    if (result == BT_RTL8761BU_PATCH_READY) {
        trace("RTL8761BU ROM %u, uploading %u firmware bytes", (unsigned)rom, (unsigned)host.realtek_patch_size);
        send_realtek_fragment();
        return;
    }
    const char *issue = result == BT_RTL8761BU_PATCH_MISSING ? "missing" : "invalid";
    snprintf(host.error, sizeof(host.error), "RTL8761BU firmware %s", issue);
    trace("%s; using ROM", host.error);
    configure_adapter();
}

static void read_adapter_version(const uint8_t *version, size_t length)
{
    if (length == sizeof(host.local_version)) {
        memcpy(host.local_version, version, sizeof(host.local_version));
        host.local_version_known = true;
        trace_radio_version();
        if (host.verify_realtek_patch) {
            if (get16(version + 4) != 0x005d || rtl8761bu_rom(version)) {
                fail_host("RTL8761BU firmware did not start", get16(version + 6));
                return;
            }
            host.verify_realtek_patch = false;
            trace("RTL8761BU firmware active");
        } else if (rtl8761bu_rom(version)) {
            host.rtl8761bu = true;
            enqueue_command(HCI_REALTEK_READ_ROM, NULL, 0);
            return;
        }
    } else if (host.verify_realtek_patch) {
        fail_host("RTL8761BU version reply", (int)length);
        return;
    }
    configure_adapter();
}

static void command_complete(uint16_t opcode, const uint8_t *data, size_t length)
{
    if (!host.awaiting_command || opcode != host.current_opcode || !length) {
        return;
    }
    host.awaiting_command = false;
    if (trace_hci_command(opcode) || data[0]) {
        trace("HCI reply opcode=%04x status=%02x", (unsigned)opcode, (unsigned)data[0]);
    }
    if (data[0]) {
        const bool optional_setup = opcode == HCI_READ_LOCAL_FEATURES ||
                                    opcode == HCI_WRITE_INQUIRY_MODE || opcode == HCI_WRITE_PAGE_TIMEOUT ||
                                    opcode == HCI_WRITE_PAGE_SCAN_ACTIVITY || opcode == HCI_WRITE_PAGE_SCAN_TYPE;
        if (opcode == HCI_READ_LOCAL_VERSION && !host.verify_realtek_patch) {
            configure_adapter();
        } else if (opcode == HCI_REALTEK_DOWNLOAD || opcode == HCI_REALTEK_READ_ROM || host.verify_realtek_patch) {
            fail_host("RTL8761BU firmware setup", data[0]);
        } else if (host.status == XBOX_BT_STARTING && !optional_setup) {
            fail_host("Bluetooth adapter setup", data[0]);
        } else if (opcode == HCI_INQUIRY) {
            host.inquiry = false;
        } else if (opcode == HCI_CREATE_CONNECTION) {
            for (unsigned i = 0; i < XBOX_BT_GAMEPAD_SLOTS; ++i) {
                BluetoothLink *link = &host.links[i];
                if (link->used && link->outgoing && link->handle == UINT16_MAX) {
                    page_failed(link, data[0]);
                }
            }
        }
        return;
    }

    switch (opcode) {
    case HCI_RESET:
        if (host.status == XBOX_BT_STARTING) {
            enqueue_command(HCI_READ_LOCAL_VERSION, NULL, 0);
        }
        break;
    case HCI_REALTEK_READ_ROM:
        if (length == 2) {
            setup_realtek_patch(data[1]);
        } else {
            fail_host("RTL8761BU ROM reply", (int)length);
        }
        break;
    case HCI_REALTEK_DOWNLOAD:
        if (length != 2) {
            fail_host("RTL8761BU download reply", (int)length);
        } else if (host.verify_realtek_patch) {
            free(host.realtek_patch);
            host.realtek_patch = NULL;
            enqueue_command(HCI_READ_LOCAL_VERSION, NULL, 0);
        } else {
            send_realtek_fragment();
        }
        break;
    case HCI_READ_ADDRESS:
        if (length == 7) {
            bt_bonds_load(&host.bonds, data + 1);
            trace("radio " TRACE_PEER, TRACE_SUFFIX(data + 1));
            trace_bonds();
        } else {
            fail_host("Bluetooth address reply", (int)length);
        }
        break;
    case HCI_READ_BUFFERS:
        if (length == 8) {
            host.acl_capacity = get16(data + 1);
            host.acl_limit = get16(data + 4);
            trace("ACL buffers capacity=%u slots=%u", (unsigned)host.acl_capacity, (unsigned)host.acl_limit);
        }
        if (host.acl_capacity < ACL_MIN_CAPACITY || !host.acl_limit) {
            fail_host("Bluetooth ACL buffer size", host.acl_capacity);
        }
        break;
    case HCI_READ_LOCAL_FEATURES:
        if (length == 9) {
            host.non_flushable_acl = (data[7] & LMP_NO_FLUSH_FEATURE) != 0;
            trace("radio non-flushable ACL=%u", (unsigned)host.non_flushable_acl);
        }
        break;
    case HCI_READ_LOCAL_VERSION:
        read_adapter_version(data + 1, length - 1);
        break;
    case HCI_WRITE_SCAN:
        host.next_reconnect = GetTickCount();
        host.reconnect_startup_end = host.next_reconnect + RECONNECT_STARTUP_MS;
        host.reconnect_index = host.bonds.count;
        host.status = XBOX_BT_READY;
        trace("radio ready, page scan enabled");
        break;
    }
}

static void completed_packets(const uint8_t *data, size_t length)
{
    if (!length || data[0] > (length - 1) / 4) {
        return;
    }
    const unsigned count = *data++;
    for (unsigned i = 0; i < count; ++i, data += 4) {
        BluetoothLink *link = link_from_handle(get16(data) & 0xfff);
        if (link) {
            const unsigned completed = get16(data + 2);
            const unsigned credited = completed > link->acl_in_flight ? link->acl_in_flight : completed;
            link->acl_in_flight -= credited;
            host.acl_in_flight -= credited;
            if (credited && !link->state.reports) {
                trace("ACL credits " TRACE_PEER " returned=%u in_flight=%u", TRACE_SUFFIX(link->state.address),
                      credited, host.acl_in_flight);
            }
        }
    }
}

static void receive_event(const uint8_t *packet, size_t length)
{
    if (length < 2 || packet[1] != length - 2) {
        return;
    }
    const uint8_t event = packet[0];
    const uint8_t *data = packet + 2;
    length -= 2;
    BluetoothLink *link;

    switch (event) {
    case EVT_COMMAND_COMPLETE:
        if (length >= 3) {
            host.command_credit = data[0] != 0;
            if (length >= 4) {
                command_complete(get16(data + 1), data + 3, length - 3);
            }
        }
        break;
    case EVT_COMMAND_STATUS:
        if (length == 4) {
            host.command_credit = data[1] != 0;
            command_complete(get16(data + 2), data, 1);
        }
        break;
    case EVT_INQUIRY_COMPLETE:
        host.inquiry = false;
        break;
    case EVT_INQUIRY_RESULT:
    case EVT_INQUIRY_RSSI:
    case EVT_EXTENDED_INQUIRY_RESULT:
        inquiry_result(data, length, event);
        break;
    case EVT_CONNECTION_REQUEST:
        if (length == 10) {
            connection_request(data);
        }
        break;
    case EVT_CONNECTION_COMPLETE:
        if (length == 11) {
            connection_complete(data);
        }
        break;
    case EVT_ROLE_CHANGE:
        if (length == 8) {
            trace("ACL role " TRACE_PEER " status=%02x role=%u", TRACE_SUFFIX(data + 1),
                  (unsigned)data[0], (unsigned)data[7]);
        }
        break;
    case EVT_MODE_CHANGE:
        link = length == 6 ? link_from_handle(get16(data + 1)) : NULL;
        if (link) {
            trace("ACL mode " TRACE_PEER " status=%02x mode=%u interval=%u", TRACE_SUFFIX(link->state.address),
                  (unsigned)data[0], (unsigned)data[3], (unsigned)get16(data + 4));
        }
        break;
    case EVT_DISCONNECTION_COMPLETE:
        link = length == 4 && !data[0] ? link_from_handle(get16(data + 1)) : NULL;
        if (link) {
            trace("disconnected " TRACE_PEER " reason=%02x encrypted=%u reports=%u", TRACE_SUFFIX(link->state.address),
                  (unsigned)data[3], (unsigned)link->encrypted, link->state.reports);
            if (data[3] == HCI_CONNECTION_TIMEOUT && link_ready(link) && !link->state.reports) {
                record_error("Bluetooth timed out before input", data[3]);
            }
            forget_link(link);
        }
        break;
    case EVT_AUTHENTICATION_COMPLETE:
        link = length == 3 ? link_from_handle(get16(data + 1)) : NULL;
        if (link && !link->closing) {
            authentication_complete(link, data);
        }
        break;
    case EVT_REMOTE_NAME:
        link = length >= 7 ? link_from_address(data + 1) : NULL;
        if (!link || link->closing) {
            break;
        }
        if (length > 7 && !data[0] && data[7]) {
            copy_name(link->state.name, data + 7, length - 7);
            trace("remote name " TRACE_PEER " %.47s", TRACE_SUFFIX(link->state.address), link->state.name);
            const BluetoothBond *bond = bt_bonds_find(&host.bonds, link->state.address);
            if (link->encrypted && bond && strcmp(bond->name, link->state.name)) {
                BluetoothBond named = *bond;
                memcpy(named.name, link->state.name, sizeof(named.name));
                if (!bt_bonds_save(&host.bonds, &named)) {
                    trace("could not update saved Bluetooth name");
                }
            }
        } else {
            trace("remote name " TRACE_PEER " unavailable status=%02x", TRACE_SUFFIX(link->state.address),
                  (unsigned)data[0]);
        }
        break;
    case EVT_ENCRYPTION_CHANGE:
        link = length >= 4 ? link_from_handle(get16(data + 1)) : NULL;
        if (link && !link->closing) {
            encryption_changed(link, data);
        }
        break;
    case EVT_LINK_KEY_REQUEST:
        if (length == BT_ADDRESS_SIZE) {
            link_key_request(data);
        }
        break;
    case EVT_LINK_KEY_NOTIFY:
        if (length == BT_ADDRESS_SIZE + BT_LINK_KEY_SIZE + 1) {
            link_key_notification(data);
        }
        break;
    case EVT_IO_CAPABILITY_REQUEST:
        if (length == BT_ADDRESS_SIZE) {
            io_capability_request(data);
        }
        break;
    case EVT_CONFIRM_REQUEST:
        if (length == BT_ADDRESS_SIZE + 4) {
            link = link_from_address(data);
            enqueue_command(link && link->bonding ? HCI_CONFIRM_REPLY : HCI_CONFIRM_NEGATIVE, data, BT_ADDRESS_SIZE);
        }
        break;
    case EVT_PAIRING_COMPLETE:
        link = length == 7 && data[0] ? link_from_address(data + 1) : NULL;
        if (link && !link->closing) {
            record_error("Bluetooth pairing", data[0]);
            close_link(link);
        }
        break;
    case EVT_PIN_REQUEST:
        if (length == BT_ADDRESS_SIZE) {
            enqueue_command(HCI_PIN_NEGATIVE, data, BT_ADDRESS_SIZE);
        }
        break;
    case EVT_COMPLETED_PACKETS:
        completed_packets(data, length);
        break;
    }
}

static void schedule_inquiry(DWORD now)
{
    if (host.status != XBOX_BT_DISCOVERING) {
        return;
    }
    if (due(now, host.pairing_started + PAIRING_MS)) {
        xbox_bt_gamepads_cancel_scan();
        return;
    }
    if (host.inquiry || !due(now, host.next_inquiry) || has_negotiating_link()) {
        return;
    }
    static const uint8_t inquiry[] = {0x33, 0x8b, 0x9e, 4, 0}; // GIAC, about five seconds.
    enqueue_command(HCI_INQUIRY, inquiry, sizeof(inquiry));
    host.inquiry = true;
    host.next_inquiry = now + 1000;
}

static void queue_reconnect(const uint8_t *address)
{
    memcpy(host.reconnect_address, address, BT_ADDRESS_SIZE);
    host.reconnect_requested = true;
    trace("saved reconnect queued " TRACE_PEER, TRACE_SUFFIX(address));
}

static void schedule_reconnect(DWORD now)
{
    if (host.disconnecting || host.status != XBOX_BT_READY || !host.bonds.count || has_negotiating_link()) {
        return;
    }
    if (host.reconnect_requested) {
        host.reconnect_requested = false;
        if (bt_bonds_find(&host.bonds, host.reconnect_address) &&
            connect_gamepad(host.reconnect_address, PAGE_SCAN_R2, 0, false)) {
            return;
        }
    }
    if (!due(now, host.next_reconnect)) {
        return;
    }
    const bool startup = !due(now, host.reconnect_startup_end);
    host.next_reconnect = now + (startup ? RECONNECT_INTERVAL_MS : RECONNECT_IDLE_MS);
    // Cycle through saved addresses. Keep listening for controller-initiated
    // pages while also giving controllers woken after title startup a chance
    // to accept another host-initiated page.
    for (unsigned n = 0; n < host.bonds.count; ++n) {
        if (!host.reconnect_index || host.reconnect_index > host.bonds.count) {
            host.reconnect_index = host.bonds.count;
        }
        const BluetoothBond *bond = &host.bonds.entries[--host.reconnect_index];
        if (!bond_pages_host(bond) && connect_gamepad(bond->address, PAGE_SCAN_R2, 0, false)) {
            return;
        }
    }
}

static void send_commands(DWORD now)
{
    const int transfer = xbox_hci_flush_command(host.radio);
    if (transfer != USBH_OK && transfer != USBH_ERR_OHCI_EP_BUSY) {
        fail_host("HCI command USB completion", transfer);
        return;
    }
    if (host.awaiting_command || (!host.command_credit && host.command_count)) {
        if (due(now, host.command_started + COMMAND_TIMEOUT_MS)) {
            fail_host("HCI command timed out", host.current_opcode);
        }
        return;
    }
    if (!host.command_count || transfer == USBH_ERR_OHCI_EP_BUSY) {
        return;
    }
    const uint8_t *data = host.commands[host.command_head].bytes;
    const int result = xbox_hci_send_command(host.radio, data, data[2] + 3);
    if (result == USBH_OK) {
        host.awaiting_command = true;
        host.command_credit = false;
        host.current_opcode = get16(data);
        if (trace_hci_command(host.current_opcode)) {
            trace("HCI USB submit opcode=%04x", (unsigned)host.current_opcode);
        }
        host.command_started = now;
        host.command_head = (host.command_head + 1) % COMMAND_QUEUE_DEPTH;
        --host.command_count;
    } else if (result != USBH_ERR_OHCI_EP_BUSY) {
        fail_host("HCI command USB write", result);
    }
}

static void send_acl(void)
{
    for (;;) {
        const int transfer = xbox_hci_flush_acl(host.radio);
        if (transfer == USBH_ERR_OHCI_EP_BUSY) {
            return;
        }
        if (transfer != USBH_OK) {
            fail_host("Bluetooth ACL USB completion", transfer);
            return;
        }
        if (host.last_signal_code) {
            trace("L2CAP USB complete handle=%04x code=%02x id=%u", (unsigned)host.last_signal_handle,
                  (unsigned)host.last_signal_code, (unsigned)host.last_signal_id);
            host.last_signal_code = 0;
        }
        if (!host.packet_count || host.acl_in_flight >= host.acl_limit) {
            return;
        }
        const uint8_t *data = host.packets[host.packet_head].bytes;
        BluetoothLink *link = link_from_handle(get16(data) & 0xfff);
        if (link && !link->closing && !host.disconnecting) {
            const unsigned payload = get16(data + 2);
            const int result = xbox_hci_send_acl(host.radio, data, payload + 4);
            if (result == USBH_ERR_OHCI_EP_BUSY) {
                return;
            }
            if (result != USBH_OK) {
                fail_host("Bluetooth ACL USB write", result);
                return;
            }
            ++link->acl_in_flight;
            ++host.acl_in_flight;
            if (payload >= 8 && (get16(data) & 0x3000) != 0x1000 && get16(data + 6) == L2CAP_SIGNAL) {
                host.last_signal_handle = link->handle;
                host.last_signal_code = data[8];
                host.last_signal_id = data[9];
                trace("L2CAP USB submit " TRACE_PEER " code=%02x id=%u in_flight=%u",
                      TRACE_SUFFIX(link->state.address), (unsigned)data[8], (unsigned)data[9], host.acl_in_flight);
            }
        }
        host.packet_head = (host.packet_head + 1) % ACL_QUEUE_DEPTH;
        --host.packet_count;
    }
}

static void adapter_connected(XboxBluetoothHci *radio, void *userdata)
{
    if (!host.radio) {
        restore_trace();
        trace_radio(radio);
        uint16_t vendor, product;
        xbox_hci_get_ids(radio, &vendor, &product);
        host.rtl8761bu = vendor == 0x0b05 && product == 0x190e;
        host.radio = radio;
        host.status = XBOX_BT_STARTING;
        host.command_credit = true;
        enqueue_command(HCI_RESET, NULL, 0);
    }
}

static void adapter_disconnected(XboxBluetoothHci *radio, void *userdata)
{
    if (radio == host.radio) {
        trace("adapter removed");
        free(host.realtek_patch);
        bt_bonds_clear(&host.bonds);
        memset(&host, 0, sizeof(host));
    }
}

bool xbox_bt_gamepads_register(void)
{
    return xbox_hci_register(adapter_connected, adapter_disconnected, NULL) == USBH_OK;
}

void xbox_bt_gamepads_poll(void)
{
    xbox_hci_poll();
    if (trace_used && due(GetTickCount(), trace_flush_at) &&
        (host.status == XBOX_BT_FAILED || !has_negotiating_link())) {
        flush_trace();
    }
    if (!host.radio || host.status == XBOX_BT_FAILED) {
        return;
    }

    uint8_t event[XBOX_HCI_EVENT_MAX];
    int count = xbox_hci_read_event(host.radio, event, sizeof(event));
    if (count > 0) {
        receive_event(event, (size_t)count);
    }
    if (count < 0) {
        fail_host("HCI event USB read", count);
    }
    if (host.status == XBOX_BT_FAILED) {
        return;
    }

    // USB may deliver a complete packet even when its L2CAP message is fragmented.
    static uint8_t acl[XBOX_HCI_ACL_MAX];
    count = xbox_hci_read_acl(host.radio, acl, sizeof(acl));
    if (count > 0) {
        receive_acl(acl, (size_t)count);
    } else if (count < 0) {
        fail_host("Bluetooth ACL USB read", count);
        return;
    }
    if (trace_file != INVALID_HANDLE_VALUE) {
        unsigned events, acl_packets;
        xbox_hci_get_discard_counts(host.radio, &events, &acl_packets);
        if (events != host.traced_event_discards || acl_packets != host.traced_acl_discards) {
            trace("USB HCI framing discards event=%u ACL=%u", events, acl_packets);
            host.traced_event_discards = events;
            host.traced_acl_discards = acl_packets;
        }
    }

    const DWORD now = GetTickCount();
    for (unsigned i = 0; i < XBOX_BT_GAMEPAD_SLOTS; ++i) {
        BluetoothLink *link = &host.links[i];
        if (link->used && link->peer_hid_disconnecting) {
            if (due(now, link->deadline)) {
                close_link(link);
            }
            continue;
        }
        if (link->used && !link->closing && link->defer_authentication && due(now, link->authenticate_at)) {
            authenticate_link(link);
        }
        if (link->used && link->encrypted && !link->closing && !link->wait_for_peer_hid &&
            due(now, link->initiate_hid_at)) {
            if (!link->channels[0].remote && !link->peer_reconnect) {
                request_channel(link, 0);
            } else if (channel_ready(&link->channels[0]) && !link->channels[1].remote) {
                request_channel(link, 1);
            }
        }
        if (link->used && due(now, link->deadline)) {
            if (!link_ready(link)) {
                if (!link->closing) {
                    trace("link timeout " TRACE_PEER " handle=%04x encrypted=%u",
                          TRACE_SUFFIX(link->state.address), (unsigned)link->handle, (unsigned)link->encrypted);
                    if (!host.reconnect_requested && link->peer_reconnect && link->encrypted) {
                        // The pad established security but stalled before HID.
                        // Retry once with the host opening the link and HID.
                        queue_reconnect(link->state.address);
                    }
                }
                if (link->bonding && !link->closing && !host.error[0]) {
                    record_error("Bluetooth link timed out", link->handle);
                }
                close_link(link);
            } else {
                finish_pairing(link);
            }
        }
    }
    schedule_inquiry(now);
    schedule_reconnect(now);
    send_commands(now);
    send_acl();
}

XboxBluetoothStatus xbox_bt_gamepads_status(void)
{
    return host.status;
}

bool xbox_bt_gamepads_uses_rtl8761bu(void)
{
    return host.rtl8761bu;
}

bool xbox_bt_gamepads_rtl8761bu_firmware_active(void)
{
    return host.rtl8761bu && host.local_version_known && get16(host.local_version + 4) == 0x005d &&
           !rtl8761bu_rom(host.local_version);
}

const char *xbox_bt_gamepads_error(void)
{
    return host.error;
}

bool xbox_bt_gamepads_trace_enabled(void)
{
    return trace_file != INVALID_HANDLE_VALUE;
}

bool xbox_bt_gamepads_set_trace(bool enabled)
{
    char directory[48], marker[64], log[64];
    if (!trace_paths(directory, marker, log)) {
        return false;
    }
    if (!enabled) {
        if (GetFileAttributesA(marker) != INVALID_FILE_ATTRIBUTES && !DeleteFileA(marker)) {
            return false;
        }
        trace("capture stopped");
        close_trace();
        return true;
    }
    if (xbox_bt_gamepads_trace_enabled()) {
        return true;
    }
    if (GetFileAttributesA(directory) == INVALID_FILE_ATTRIBUTES && !CreateDirectoryA(directory, NULL)) {
        return false;
    }
    HANDLE flag = CreateFileA(marker, GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (flag == INVALID_HANDLE_VALUE) {
        return false;
    }
    CloseHandle(flag);
    if (!open_trace(log, CREATE_ALWAYS)) {
        DeleteFileA(marker);
        return false;
    }
    trace_title();
    trace_radio(host.radio);
    trace_bonds();
    return true;
}

void xbox_bt_gamepads_disconnect_all(void)
{
    if (!host.radio || host.status == XBOX_BT_FAILED) {
        flush_trace();
        return;
    }
    host.disconnecting = true;
    host.reconnect_requested = false;
    trace("title handoff begins");
    xbox_bt_gamepads_cancel_scan();
    host.reconnect_index = 0;
    const DWORD deadline = GetTickCount() + HANDOFF_TIMEOUT_MS;
    bool pending;
    do {
        pending = false;
        for (unsigned i = 0; i < XBOX_BT_GAMEPAD_SLOTS; ++i) {
            BluetoothLink *link = &host.links[i];
            if (link->used) {
                close_link(link);
                pending |= link->used;
            }
        }
        xbox_bt_gamepads_poll();
        pending |= host.command_count != 0 || host.awaiting_command;
        if (pending) {
            Sleep(1);
        }
    } while (pending && !due(GetTickCount(), deadline) && host.status != XBOX_BT_FAILED);
    host.disconnecting = false;
    trace("title handoff finished, pending=%u", (unsigned)pending);
    flush_trace();
    host.next_reconnect = GetTickCount() + RECONNECT_INTERVAL_MS;
}

bool xbox_bt_gamepads_scan(void)
{
    if (host.status != XBOX_BT_READY) {
        return false;
    }
    host.pairing_started = GetTickCount();
    host.next_inquiry = host.pairing_started;
    host.candidate_count = 0;
    host.error[0] = '\0';
    host.status = XBOX_BT_DISCOVERING;
    return true;
}

unsigned xbox_bt_gamepads_candidates(void)
{
    return host.candidate_count;
}

bool xbox_bt_gamepads_candidate(unsigned index, XboxBluetoothDevice *device)
{
    if (!device || index >= host.candidate_count) {
        return false;
    }
    *device = host.candidates[index].device;
    if (!device->name[0]) {
        const BluetoothBond *bond = bt_bonds_find(&host.bonds, device->address);
        if (bond) {
            memcpy(device->name, bond->name, sizeof(device->name));
        }
    }
    return true;
}

bool xbox_bt_gamepads_pair(const uint8_t address[XBOX_BT_ADDRESS_SIZE])
{
    if (!address || (host.status != XBOX_BT_DISCOVERING && host.status != XBOX_BT_READY) || has_negotiating_link()) {
        return false;
    }
    const Candidate *candidate = find_candidate(address);
    if (!candidate || !connect_gamepad(address, candidate->page_scan, candidate->clock, true)) {
        return false;
    }
    BluetoothLink *link = link_from_address(address);
    link->resolve_name = !candidate->complete_name;
    if (candidate->device.name[0]) {
        memcpy(link->state.name, candidate->device.name, sizeof(link->state.name));
    }
    trace("selected " TRACE_PEER " %04x:%04x inquiry name=%.47s (%s)", TRACE_SUFFIX(address),
          (unsigned)candidate->vendor_id, (unsigned)candidate->product_id, candidate->device.name,
          candidate->complete_name ? "complete" : candidate->device.name[0] ? "short"
                                                                            : "missing");
    if (candidate->vendor_id && candidate->product_id) {
        link->state.vendor_id = candidate->vendor_id;
        link->state.product_id = candidate->product_id;
        link->state.version = candidate->version;
    }
    host.error[0] = '\0';
    host.pairing_connection_id = link->state.connection_id;
    host.status = XBOX_BT_PAIRING;
    return true;
}

bool xbox_bt_gamepads_reconnect(const uint8_t address[XBOX_BT_ADDRESS_SIZE])
{
    if (!address || host.disconnecting || host.status != XBOX_BT_READY || !bt_bonds_find(&host.bonds, address)) {
        return false;
    }
    trace("manual saved reconnect " TRACE_PEER, TRACE_SUFFIX(address));
    BluetoothLink *link = link_from_address(address);
    if (link && (link_ready(link) || (link->outgoing && !link->closing))) {
        return true;
    }
    queue_reconnect(address);
    if (link && link->handle != UINT16_MAX) {
        close_link(link);
    }
    return true;
}

XboxBluetoothConnectionState xbox_bt_gamepads_connection_state(const uint8_t address[XBOX_BT_ADDRESS_SIZE])
{
    if (!address || host.disconnecting || host.status == XBOX_BT_FAILED) {
        return XBOX_BT_CONNECTION_OFFLINE;
    }
    const BluetoothLink *link = link_from_address(address);
    if (link && link_ready(link)) {
        return XBOX_BT_CONNECTION_CONNECTED;
    }
    if (host.reconnect_requested && !memcmp(host.reconnect_address, address, BT_ADDRESS_SIZE)) {
        return XBOX_BT_CONNECTION_QUEUED;
    }
    if (!link || link->closing || link->peer_hid_disconnecting) {
        return XBOX_BT_CONNECTION_OFFLINE;
    }
    if (link->handle == UINT16_MAX) {
        return link->outgoing ? XBOX_BT_CONNECTION_PAGING : XBOX_BT_CONNECTION_SECURING;
    }
    return link->encrypted ? XBOX_BT_CONNECTION_OPENING_HID : XBOX_BT_CONNECTION_SECURING;
}

void xbox_bt_gamepads_cancel_scan(void)
{
    if (host.status == XBOX_BT_DISCOVERING) {
        cancel_inquiry();
        host.status = XBOX_BT_READY;
    }
}

bool xbox_bt_gamepads_read(unsigned slot, XboxBluetoothGamepad *gamepad)
{
    if (!gamepad || slot >= XBOX_BT_GAMEPAD_SLOTS || host.status == XBOX_BT_FAILED) {
        return false;
    }
    const BluetoothLink *link = &host.links[slot];
    if (!link_ready(link)) {
        return false;
    }
    *gamepad = link->state;
    return true;
}

int xbox_bt_gamepads_read_report(unsigned connection_id, uint8_t *data, size_t capacity)
{
    BluetoothLink *link = link_from_connection(connection_id);
    if (!link || !data || !capacity) {
        return -1;
    }
    if (!link->input_count) {
        return 0;
    }
    const HidReport *report = &link->inputs[link->input_head];
    const size_t length = report->length < capacity ? report->length : capacity;
    memcpy(data, report->bytes, length);
    link->input_head = (link->input_head + 1) % INPUT_QUEUE_DEPTH;
    --link->input_count;
    return (int)length;
}

static bool write_hid(BluetoothLink *link, unsigned index, uint8_t opcode, const uint8_t *data, size_t length)
{
    uint8_t packet[XBOX_BT_HID_REPORT_CAPACITY + 1];
    const L2capChannel *channel = &link->channels[index];
    if (!data || !length || length >= sizeof(packet) || (channel->mtu && length + 1 > channel->mtu)) {
        return false;
    }
    packet[0] = opcode;
    memcpy(packet + 1, data, length);
    return queue_l2cap(link, channel->remote, packet, length + 1);
}

bool xbox_bt_gamepads_write_report(unsigned connection_id, const uint8_t *data, size_t length)
{
    BluetoothLink *link = link_from_connection(connection_id);
    return link && write_hid(link, 1, HIDP_OUTPUT, data, length);
}

bool xbox_bt_gamepads_request_report(unsigned connection_id, unsigned type, bool read,
                                     const uint8_t *data, size_t length)
{
    BluetoothLink *link = link_from_connection(connection_id);
    if (!link || type < 1 || type > 3 || !data || !length || link->control.pending ||
        !write_hid(link, 0, (read ? HIDP_GET_REPORT : HIDP_SET_REPORT) | type, data, read ? 1 : length)) {
        return false;
    }
    link->control = (HidTransaction){
        .deadline = GetTickCount() + HID_REPORT_TIMEOUT_MS,
        .expected = read ? HIDP_DATA | type : HIDP_HANDSHAKE,
        .id = data[0],
        .sent_size = read ? 0 : (uint8_t)length,
        .pending = true,
    };
    return true;
}

int xbox_bt_gamepads_report_result(unsigned connection_id, uint8_t *data, size_t capacity)
{
    BluetoothLink *link = link_from_connection(connection_id);
    if (!link || !link->control.pending) {
        return -1;
    }
    HidTransaction *transaction = &link->control;
    if (!transaction->result && !due(GetTickCount(), transaction->deadline)) {
        return 0;
    }
    transaction->pending = false;
    if (transaction->result <= 0) {
        return -1;
    }
    if (transaction->response.length) {
        const size_t length = transaction->response.length < capacity ? transaction->response.length : capacity;
        if (!data || !length) {
            return -1;
        }
        memcpy(data, transaction->response.bytes, length);
        return (int)length;
    }
    return transaction->result;
}

unsigned xbox_bt_gamepads_bonds(void)
{
    return host.bonds.count;
}

bool xbox_bt_gamepads_bond(unsigned index, XboxBluetoothDevice *device)
{
    if (!device || index >= host.bonds.count) {
        return false;
    }
    const BluetoothBond *bond = &host.bonds.entries[index];
    memcpy(device->address, bond->address, sizeof(device->address));
    memcpy(device->name, bond->name, sizeof(device->name));
    return true;
}

bool xbox_bt_gamepads_unpair(const uint8_t address[XBOX_BT_ADDRESS_SIZE])
{
    if (!address || (host.status != XBOX_BT_READY && host.status != XBOX_BT_DISCOVERING)) {
        return false;
    }
    const BluetoothBond *bond = bt_bonds_find(&host.bonds, address);
    if (!bond) {
        return false;
    }
    uint8_t request[BT_ADDRESS_SIZE + 1] = {0};
    memcpy(request, address, BT_ADDRESS_SIZE);
    const unsigned index = (unsigned)(bond - host.bonds.entries);
    if (!bt_bonds_remove(&host.bonds, request)) {
        return false;
    }
    if (index < host.reconnect_index) {
        --host.reconnect_index;
    }
    BluetoothLink *link = link_from_address(request);
    if (link) {
        close_link(link);
    }
    enqueue_command(HCI_DELETE_STORED_LINK_KEY, request, sizeof(request));
    return true;
}

bool xbox_bt_gamepads_bonds_persistent(void)
{
    return host.bonds.persistent;
}
