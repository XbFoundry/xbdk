// SPDX-License-Identifier: MIT
#include "btgamepad.h"
#include "bt_bonds.h"
#include "bthci.h"

#include <string.h>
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
    HCI_WRITE_NAME = 0x0c13,
    HCI_WRITE_SCAN = 0x0c1a,
    HCI_DELETE_STORED_LINK_KEY = 0x0c12,
    HCI_WRITE_CLASS = 0x0c24,
    HCI_WRITE_INQUIRY_MODE = 0x0c45,
    HCI_WRITE_SSP = 0x0c56,
    HCI_READ_BUFFERS = 0x1005,
    HCI_READ_ADDRESS = 0x1009,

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
    EVT_COMPLETED_PACKETS = 0x13,
    EVT_PIN_REQUEST = 0x16,
    EVT_LINK_KEY_REQUEST = 0x17,
    EVT_LINK_KEY_NOTIFY = 0x18,
    EVT_INQUIRY_RSSI = 0x22,
    EVT_EXTENDED_INQUIRY_RESULT = 0x2f,
    EVT_IO_CAPABILITY_REQUEST = 0x31,
    EVT_CONFIRM_REQUEST = 0x33,

    L2CAP_SIGNAL = 1,
    L2CAP_PSM_CONTROL = 0x11,
    L2CAP_PSM_INTERRUPT = 0x13,
    L2CAP_CONTROL = 0x40,
    L2CAP_INTERRUPT = 0x41,
    L2CAP_REJECT = 1,
    L2CAP_CONNECT_REQUEST = 2,
    L2CAP_CONNECT_RESPONSE = 3,
    L2CAP_CONFIG_REQUEST = 4,
    L2CAP_CONFIG_RESPONSE = 5,
    L2CAP_DISCONNECT_REQUEST = 6,
    L2CAP_DISCONNECT_RESPONSE = 7,
    L2CAP_INFORMATION_REQUEST = 10,
    L2CAP_INFORMATION_RESPONSE = 11,
    HIDP_INPUT = 0xa1,

    ACL_QUEUE_DEPTH = 24,
    ACL_TX_CAPACITY = 48,
    ACL_RX_CAPACITY = 672,
    COMMAND_QUEUE_DEPTH = 16,
    PAIRING_MS = 60000,
    NEGOTIATION_MS = 15000,
    COMMAND_TIMEOUT_MS = 3000,
    DISCOVERY_LIMIT = 12,
    RECONNECT_INTERVAL_MS = 1500,
};

typedef struct HciCommand {
    uint8_t bytes[XBOX_HCI_COMMAND_MAX];
} HciCommand;

typedef struct AclPacket {
    uint8_t bytes[ACL_TX_CAPACITY];
} AclPacket;

typedef struct HidChannel {
    uint16_t remote;
    uint8_t incoming_connect;
    uint8_t pending_connect;
    uint8_t pending_config;
    bool configured_local;
    bool configured_remote;
} HidChannel;

typedef struct BluetoothLink {
    XboxBluetoothGamepad state;
    uint16_t handle;
    uint16_t acl_in_flight;
    DWORD deadline;
    HidChannel channels[2];
    uint8_t fragment[ACL_RX_CAPACITY + 4];
    size_t fragment_size;
    size_t fragment_length;
    bool encrypted;
    bool bonding;
    bool have_key;
    bool outgoing;
    bool closing;
    bool used;
    uint8_t key[BT_LINK_KEY_SIZE];
} BluetoothLink;

typedef struct Candidate {
    XboxBluetoothDevice device;
    uint8_t page_scan;
    uint16_t clock;
} Candidate;

typedef struct BluetoothHost {
    XboxBluetoothHci *radio;
    XboxBluetoothStatus status;
    BluetoothBonds bonds;
    BluetoothLink links[XBOX_BT_GAMEPAD_SLOTS];
    uint8_t next_signal;
    uint16_t acl_capacity;
    uint16_t acl_limit;
    unsigned acl_in_flight;
    bool inquiry;
    bool command_credit;
    bool awaiting_command;
    uint16_t current_opcode;
    DWORD command_started;
    DWORD pairing_started;
    DWORD next_inquiry;
    DWORD next_reconnect;
    unsigned reconnect_index;
    unsigned pairing_connection_id;
    Candidate candidates[DISCOVERY_LIMIT];
    unsigned candidate_count;
    HciCommand commands[COMMAND_QUEUE_DEPTH];
    unsigned command_head, command_count;
    AclPacket packets[ACL_QUEUE_DEPTH];
    unsigned packet_head, packet_count;
} BluetoothHost;

static BluetoothHost host;
static unsigned next_connection_id;
static bool channel_ready(const HidChannel *channel);

static uint16_t get16(const uint8_t *data)
{
    return (uint16_t)data[0] | ((uint16_t)data[1] << 8);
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

static void enqueue_command(uint16_t opcode, const void *data, uint8_t length)
{
    if (host.command_count == COMMAND_QUEUE_DEPTH) {
        host.status = XBOX_BT_FAILED;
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

static BluetoothLink *allocate_link(const uint8_t *address, bool bonding)
{
    if (link_from_address(address)) {
        return NULL;
    }
    for (unsigned i = 0; i < XBOX_BT_GAMEPAD_SLOTS; ++i) {
        BluetoothLink *link = &host.links[i];
        if (!link->used) {
            *link = (BluetoothLink){.used = true, .handle = UINT16_MAX,
                                    .deadline = GetTickCount() + NEGOTIATION_MS, .bonding = bonding};
            memcpy(link->state.address, address, BT_ADDRESS_SIZE);
            if (++next_connection_id == 0) {
                ++next_connection_id;
            }
            link->state.connection_id = next_connection_id;
            const BluetoothBond *bond = bt_bonds_find(&host.bonds, address);
            if (bond) {
                memcpy(link->state.name, bond->name, sizeof(link->state.name));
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
        if (link->used && (!link->encrypted || !channel_ready(&link->channels[1]) || link->closing)) {
            return true;
        }
    }
    return false;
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
    link->outgoing = true;
    uint8_t data[13] = {0};
    memcpy(data, address, BT_ADDRESS_SIZE);
    set16(data + 6, 0xcc18); // Basic Rate DM/DH packet types.
    data[8] = page_scan;
    set16(data + 10, clock);
    data[12] = 1; // Allow role switch.
    enqueue_command(HCI_CREATE_CONNECTION, data, sizeof(data));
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

static void read_advertised_name(char *name, const uint8_t *data, size_t length)
{
    while (length > 1 && data[0] && data[0] < length) {
        const size_t field_size = data[0] + 1u;
        if (data[1] == 0x09) { // Complete Local Name
            copy_name(name, data + 2, field_size - 2);
            return;
        }
        if (data[1] == 0x08 && !name[0]) { // Shortened Local Name
            copy_name(name, data + 2, field_size - 2);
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
        candidate->page_scan = result[6];
        candidate->clock = get16(result + class_offset + 3) | 0x8000;
        if (event == EVT_EXTENDED_INQUIRY_RESULT) {
            read_advertised_name(candidate->device.name, result + 14, 240);
        }
    }
}

static void signal(BluetoothLink *link, uint8_t code, uint8_t id, const void *data, size_t length)
{
    const size_t payload = length + 4;
    if (host.packet_count == ACL_QUEUE_DEPTH || payload + 4 > host.acl_capacity || payload + 8 > ACL_TX_CAPACITY) {
        close_link(link);
        return;
    }
    uint8_t *packet = host.packets[(host.packet_head + host.packet_count++) % ACL_QUEUE_DEPTH].bytes;
    set16(packet, link->handle | 0x2000);
    set16(packet + 2, (uint16_t)payload + 4);
    set16(packet + 4, (uint16_t)payload);
    set16(packet + 6, L2CAP_SIGNAL);
    packet[8] = code;
    packet[9] = id;
    set16(packet + 10, (uint16_t)length);
    memcpy(packet + 12, data, length);
}

static uint8_t next_signal(void)
{
    if (++host.next_signal == 0) {
        ++host.next_signal;
    }
    return host.next_signal;
}

static bool channel_ready(const HidChannel *channel)
{
    return channel->configured_local && channel->configured_remote;
}

static void request_channel(BluetoothLink *link, unsigned index)
{
    HidChannel *channel = &link->channels[index];
    if (channel->remote || channel->pending_connect) {
        return;
    }
    uint8_t data[4];
    set16(data, index ? L2CAP_PSM_INTERRUPT : L2CAP_PSM_CONTROL);
    set16(data + 2, L2CAP_CONTROL + index);
    channel->pending_connect = next_signal();
    signal(link, L2CAP_CONNECT_REQUEST, channel->pending_connect, data, sizeof(data));
}

static void request_config(BluetoothLink *link, HidChannel *channel)
{
    uint8_t data[8] = {0, 0, 0, 0, 1, 2, 0, 0};
    set16(data, channel->remote);
    set16(data + 6, ACL_RX_CAPACITY);
    channel->pending_config = next_signal();
    signal(link, L2CAP_CONFIG_REQUEST, channel->pending_config, data, sizeof(data));
}

static void accept_channel(BluetoothLink *link, unsigned index)
{
    HidChannel *channel = &link->channels[index];
    uint8_t reply[8] = {0};
    set16(reply, L2CAP_CONTROL + index);
    set16(reply + 2, channel->remote);
    signal(link, L2CAP_CONNECT_RESPONSE, channel->incoming_connect, reply, sizeof(reply));
    channel->incoming_connect = 0;
    request_config(link, channel);
}

static void configure_channel(BluetoothLink *link, uint8_t id, const uint8_t *data, size_t length)
{
    const uint16_t cid = get16(data);
    if (cid != L2CAP_CONTROL && cid != L2CAP_INTERRUPT) {
        return;
    }
    HidChannel *channel = &link->channels[cid - L2CAP_CONTROL];
    if (!channel->remote) {
        return;
    }

    uint8_t reply[6] = {0};
    set16(reply, channel->remote);
    const uint16_t flags = get16(data + 2);
    for (size_t offset = 4; offset < length;) {
        if (length - offset < 2 || data[offset + 1] > length - offset - 2) {
            close_link(link);
            return;
        }
        const uint8_t size = data[offset + 1];
        if (data[offset] == 4 && (size != 9 || data[offset + 2] != 0)) {
            set16(reply + 4, 1); // Request Basic mode.
        }
        offset += size + 2;
    }
    set16(reply + 2, flags & 1);
    signal(link, L2CAP_CONFIG_RESPONSE, id, reply, sizeof(reply));
    channel->configured_remote = !flags && !get16(reply + 4);
}

static void process_signal(BluetoothLink *link, uint8_t code, uint8_t id, const uint8_t *data, size_t length)
{
    switch (code) {
    case L2CAP_CONNECT_REQUEST:
        if (length == 4) {
            const uint16_t psm = get16(data);
            const unsigned index = psm == L2CAP_PSM_INTERRUPT;
            HidChannel *channel = &link->channels[index];
            uint8_t reply[8] = {0};
            set16(reply + 2, get16(data + 2));
            if (psm != L2CAP_PSM_CONTROL && psm != L2CAP_PSM_INTERRUPT) {
                set16(reply + 4, 2); // PSM not supported.
            } else if (channel->remote || get16(data + 2) < 0x40) {
                set16(reply + 4, 4); // No resources.
            } else {
                channel->remote = get16(data + 2);
                channel->incoming_connect = id;
                if (link->encrypted) {
                    accept_channel(link, index);
                    break;
                }
                set16(reply, L2CAP_CONTROL + index);
                set16(reply + 4, 1); // Pending.
                set16(reply + 6, 1); // Authentication pending.
            }
            signal(link, L2CAP_CONNECT_RESPONSE, id, reply, sizeof(reply));
        }
        break;
    case L2CAP_CONNECT_RESPONSE:
        if (length == 8) {
            const uint16_t cid = get16(data + 2);
            if (cid == L2CAP_CONTROL || cid == L2CAP_INTERRUPT) {
                HidChannel *channel = &link->channels[cid - L2CAP_CONTROL];
                if (channel->pending_connect != id || get16(data + 4) == 1) {
                    return;
                }
                channel->pending_connect = 0;
                if (get16(data + 4) || get16(data) < 0x40) {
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
            configure_channel(link, id, data, length);
        }
        break;
    case L2CAP_CONFIG_RESPONSE:
        if (length >= 6) {
            for (unsigned i = 0; i < 2; ++i) {
                HidChannel *channel = &link->channels[i];
                if (channel->pending_config == id) {
                    channel->configured_local = !get16(data + 2) && !get16(data + 4);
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
            close_link(link);
        }
        break;
    case L2CAP_INFORMATION_REQUEST:
        if (length == 2) {
            uint8_t reply[4] = {data[0], data[1], 1, 0}; // Optional information unavailable.
            signal(link, L2CAP_INFORMATION_RESPONSE, id, reply, sizeof(reply));
        }
        break;
    case L2CAP_REJECT:
        close_link(link);
        break;
    default: {
        const uint8_t reply[2] = {0, 0};
        signal(link, L2CAP_REJECT, id, reply, sizeof(reply));
        break;
    }
    }

    if (link->outgoing && channel_ready(&link->channels[0])) {
        request_channel(link, 1);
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
    } else if (cid == L2CAP_INTERRUPT && link->encrypted && channel_ready(&link->channels[1]) &&
               length > 1 && length <= sizeof(link->state.report) + 1 && data[0] == HIDP_INPUT) {
        link->state.report_size = (unsigned)length - 1;
        memcpy(link->state.report, data + 1, length - 1);
        ++link->state.reports;
        finish_pairing(link);
    }
}

static void receive_acl(const uint8_t *packet, size_t length)
{
    if (length < 4 || get16(packet + 2) != length - 4) {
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
            return;
        }
        link->fragment_size = (size_t)get16(data) + 4;
        if (link->fragment_size > sizeof(link->fragment)) {
            link->fragment_size = 0;
            return;
        }
    }
    if (!link->fragment_size || length > link->fragment_size - link->fragment_length) {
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
    const bool allowed = data[9] == 1 && bt_bonds_find(&host.bonds, data);
    if (link_from_address(data)) {
        return;
    }
    BluetoothLink *link = allowed ? allocate_link(data, false) : NULL;
    if (link) {
        cancel_inquiry();
    }
    uint8_t reply[7];
    memcpy(reply, data, BT_ADDRESS_SIZE);
    reply[6] = link ? 1 : 0x0f; // Remain peripheral, or reject an unauthorized connection.
    enqueue_command(link ? HCI_ACCEPT_CONNECTION : HCI_REJECT_CONNECTION, reply, sizeof(reply));
}

static void connection_complete(const uint8_t *data)
{
    BluetoothLink *link = link_from_address(data + 3);
    if (data[0]) {
        if (link) {
            forget_link(link);
        }
    } else if (link && data[9] == 1) {
        link->handle = get16(data + 1) & 0xfff;
        link->deadline = GetTickCount() + NEGOTIATION_MS;
        uint8_t name_request[10] = {0};
        memcpy(name_request, link->state.address, BT_ADDRESS_SIZE);
        name_request[6] = 1;
        enqueue_command(HCI_AUTHENTICATION, data + 1, 2);
        enqueue_command(HCI_REMOTE_NAME, name_request, sizeof(name_request));
    } else {
        uint8_t disconnect[] = {data[1], data[2], 0x13};
        enqueue_command(HCI_DISCONNECT, disconnect, sizeof(disconnect));
    }
}

static void link_key_request(const uint8_t *address)
{
    const BluetoothLink *link = link_from_address(address);
    const BluetoothBond *bond = bt_bonds_find(&host.bonds, address);
    // Explicitly selecting a device can replace an old bond.
    if (!bond || !link || link->bonding) {
        enqueue_command(HCI_LINK_KEY_NEGATIVE, address, BT_ADDRESS_SIZE);
        return;
    }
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
        bt_bonds_save(&host.bonds, &bond);
        memset(link->key, 0, sizeof(link->key));
        link->have_key = false;
    }
}

static void link_key_notification(const uint8_t *data)
{
    BluetoothLink *link = link_from_address(data);
    const uint8_t type = data[BT_ADDRESS_SIZE + BT_LINK_KEY_SIZE];
    // Bond with production SSP keys. Debug keys are unsuitable for persistence.
    if (link && link->bonding && (type == 4 || type == 5 || type == 7 || type == 8)) {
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

static void encryption_changed(BluetoothLink *link, const uint8_t *data)
{
    if (data[0] || !data[3]) {
        close_link(link);
        return;
    }
    if (link->encrypted) {
        return;
    }
    link->encrypted = true;
    commit_link_key(link);
    for (unsigned i = 0; i < 2; ++i) {
        if (link->channels[i].incoming_connect) {
            accept_channel(link, i);
        }
    }
    if (link->outgoing) {
        request_channel(link, 0);
    }
}

static void authentication_complete(BluetoothLink *link, const uint8_t *data)
{
    if (data[0]) {
        close_link(link);
    } else if (!link->encrypted) {
        uint8_t request[3] = {data[1], data[2], 1};
        enqueue_command(HCI_ENCRYPT, request, sizeof(request));
    }
}

static void command_complete(uint16_t opcode, const uint8_t *data, size_t length)
{
    if (!host.awaiting_command || opcode != host.current_opcode || !length) {
        return;
    }
    host.awaiting_command = false;
    if (data[0]) {
        if (host.status == XBOX_BT_STARTING && opcode != HCI_WRITE_INQUIRY_MODE) {
            host.status = XBOX_BT_FAILED;
        } else if (opcode == HCI_INQUIRY) {
            host.inquiry = false;
        } else if (opcode == HCI_CREATE_CONNECTION) {
            for (unsigned i = 0; i < XBOX_BT_GAMEPAD_SLOTS; ++i) {
                BluetoothLink *link = &host.links[i];
                if (link->used && link->outgoing && link->handle == UINT16_MAX) {
                    forget_link(link);
                }
            }
        }
        return;
    }

    switch (opcode) {
    case HCI_RESET: {
        if (host.status != XBOX_BT_STARTING) {
            break;
        }
        static const uint8_t ssp = 1;
        static const uint8_t page_scan = 2;
        static const uint8_t extended_inquiry = 2;
        static const uint8_t name[248] = "XBDK";
        static const uint8_t computer[] = {0x04, 0x01, 0};
        static const uint8_t events[] = {EVT_INQUIRY_COMPLETE, EVT_INQUIRY_RESULT, EVT_INQUIRY_RSSI,
                                         EVT_EXTENDED_INQUIRY_RESULT, EVT_CONNECTION_COMPLETE, EVT_CONNECTION_REQUEST,
                                         EVT_DISCONNECTION_COMPLETE, EVT_AUTHENTICATION_COMPLETE, EVT_REMOTE_NAME,
                                         EVT_ENCRYPTION_CHANGE, EVT_COMMAND_COMPLETE, EVT_COMMAND_STATUS,
                                         EVT_COMPLETED_PACKETS, EVT_PIN_REQUEST, EVT_LINK_KEY_REQUEST,
                                         EVT_LINK_KEY_NOTIFY, EVT_IO_CAPABILITY_REQUEST, EVT_CONFIRM_REQUEST};
        uint8_t mask[8] = {0};
        for (unsigned i = 0; i < sizeof(events); ++i) {
            const unsigned bit = events[i] - 1;
            mask[bit / 8] |= 1u << (bit % 8);
        }
        enqueue_command(HCI_SET_EVENT_MASK, mask, sizeof(mask));
        enqueue_command(HCI_READ_ADDRESS, NULL, 0);
        enqueue_command(HCI_READ_BUFFERS, NULL, 0);
        enqueue_command(HCI_WRITE_NAME, name, sizeof(name));
        enqueue_command(HCI_WRITE_CLASS, computer, sizeof(computer));
        enqueue_command(HCI_WRITE_SSP, &ssp, sizeof(ssp));
        // Older radios can fall back to plain inquiry with address-only results.
        enqueue_command(HCI_WRITE_INQUIRY_MODE, &extended_inquiry, sizeof(extended_inquiry));
        enqueue_command(HCI_WRITE_SCAN, &page_scan, sizeof(page_scan));
        break;
    }
    case HCI_READ_ADDRESS:
        if (length == 7) {
            bt_bonds_load(&host.bonds, data + 1);
        } else {
            host.status = XBOX_BT_FAILED;
        }
        break;
    case HCI_READ_BUFFERS:
        if (length == 8) {
            host.acl_capacity = get16(data + 1);
            host.acl_limit = get16(data + 4);
        }
        if (host.acl_capacity < ACL_TX_CAPACITY || !host.acl_limit) {
            host.status = XBOX_BT_FAILED;
        }
        break;
    case HCI_WRITE_SCAN:
        host.next_reconnect = GetTickCount();
        host.reconnect_index = host.bonds.count;
        host.status = XBOX_BT_READY;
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
    case EVT_DISCONNECTION_COMPLETE:
        if (length == 4 && !data[0] && (link = link_from_handle(get16(data + 1)))) {
            forget_link(link);
        }
        break;
    case EVT_AUTHENTICATION_COMPLETE:
        if (length == 3 && (link = link_from_handle(get16(data + 1))) && !link->closing) {
            authentication_complete(link, data);
        }
        break;
    case EVT_REMOTE_NAME:
        if (length > 7 && !data[0] && (link = link_from_address(data + 1)) && !link->closing && data[7]) {
            copy_name(link->state.name, data + 7, length - 7);
            const BluetoothBond *bond = bt_bonds_find(&host.bonds, link->state.address);
            if (link->encrypted && bond && strcmp(bond->name, link->state.name)) {
                BluetoothBond named = *bond;
                memcpy(named.name, link->state.name, sizeof(named.name));
                bt_bonds_save(&host.bonds, &named);
            }
        }
        break;
    case EVT_ENCRYPTION_CHANGE:
        if (length >= 4 && (link = link_from_handle(get16(data + 1))) && !link->closing) {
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

static void schedule_reconnect(DWORD now)
{
    if (host.status != XBOX_BT_READY || !due(now, host.next_reconnect) || has_negotiating_link()) {
        return;
    }
    // Page each existing bond once on startup. The radio remains page-scannable
    // afterward so known controllers can initiate a connection whenever they wake.
    while (host.reconnect_index) {
        const unsigned index = --host.reconnect_index;
        if (index < host.bonds.count && connect_gamepad(host.bonds.entries[index].address, 2, 0, false)) {
            host.next_reconnect = now + RECONNECT_INTERVAL_MS;
            return;
        }
    }
}

static void send_commands(DWORD now)
{
    if (host.awaiting_command || (!host.command_credit && host.command_count)) {
        if (due(now, host.command_started + COMMAND_TIMEOUT_MS)) {
            host.status = XBOX_BT_FAILED;
        }
        return;
    }
    if (!host.command_count) {
        return;
    }
    const uint8_t *data = host.commands[host.command_head].bytes;
    const int result = xbox_hci_send_command(host.radio, data, data[2] + 3);
    if (result == USBH_OK) {
        host.awaiting_command = true;
        host.command_credit = false;
        host.current_opcode = get16(data);
        host.command_started = now;
        host.command_head = (host.command_head + 1) % COMMAND_QUEUE_DEPTH;
        --host.command_count;
    } else if (result != USBH_ERR_OHCI_EP_BUSY) {
        host.status = XBOX_BT_FAILED;
    }
}

static void send_acl(void)
{
    while (host.packet_count && host.acl_in_flight < host.acl_limit) {
        const uint8_t *data = host.packets[host.packet_head].bytes;
        BluetoothLink *link = link_from_handle(get16(data) & 0xfff);
        if (link) {
            const int result = xbox_hci_send_acl(host.radio, data, get16(data + 2) + 4);
            if (result == USBH_ERR_OHCI_EP_BUSY) {
                return;
            }
            if (result != USBH_OK) {
                host.status = XBOX_BT_FAILED;
                return;
            }
            ++link->acl_in_flight;
            ++host.acl_in_flight;
        }
        host.packet_head = (host.packet_head + 1) % ACL_QUEUE_DEPTH;
        --host.packet_count;
    }
}

static void adapter_connected(XboxBluetoothHci *radio, void *userdata)
{
    if (!host.radio) {
        host.radio = radio;
        host.status = XBOX_BT_STARTING;
        host.command_credit = true;
        enqueue_command(HCI_RESET, NULL, 0);
    }
}

static void adapter_disconnected(XboxBluetoothHci *radio, void *userdata)
{
    if (radio == host.radio) {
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
    if (!host.radio || host.status == XBOX_BT_FAILED) {
        return;
    }

    uint8_t event[XBOX_HCI_EVENT_MAX];
    int count = xbox_hci_read_event(host.radio, event, sizeof(event));
    if (count > 0) {
        receive_event(event, (size_t)count);
    }
    if (count < 0 || host.status == XBOX_BT_FAILED) {
        host.status = XBOX_BT_FAILED;
        return;
    }

    // USB may deliver a complete packet even when its L2CAP message is fragmented.
    static uint8_t acl[XBOX_HCI_ACL_MAX];
    count = xbox_hci_read_acl(host.radio, acl, sizeof(acl));
    if (count > 0) {
        receive_acl(acl, (size_t)count);
    } else if (count < 0) {
        host.status = XBOX_BT_FAILED;
        return;
    }

    const DWORD now = GetTickCount();
    for (unsigned i = 0; i < XBOX_BT_GAMEPAD_SLOTS; ++i) {
        BluetoothLink *link = &host.links[i];
        if (link->used && due(now, link->deadline)) {
            if (!channel_ready(&link->channels[1])) {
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

bool xbox_bt_gamepads_scan(void)
{
    if (host.status != XBOX_BT_READY) {
        return false;
    }
    host.pairing_started = GetTickCount();
    host.next_inquiry = host.pairing_started;
    host.candidate_count = 0;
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
    if (candidate->device.name[0]) {
        memcpy(link->state.name, candidate->device.name, sizeof(link->state.name));
    }
    host.pairing_connection_id = link->state.connection_id;
    host.status = XBOX_BT_PAIRING;
    return true;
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
    if (link->closing || !link->encrypted || !channel_ready(&link->channels[1])) {
        return false;
    }
    *gamepad = link->state;
    return true;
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
