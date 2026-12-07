// SPDX-License-Identifier: MIT
#include "bt_bonds.h"

#include <nxdk/storage.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <xboxkrnl/xboxkrnl.h>

typedef struct BondSnapshot {
    uint8_t magic[4];
    uint32_t generation;
    uint32_t count;
    BluetoothBond entries[BT_BOND_LIMIT];
    uint32_t checksum;
} BondSnapshot;

typedef struct BondSnapshotV1 {
    uint8_t magic[4];
    uint32_t generation;
    uint32_t count;
    uint8_t entries[BT_BOND_LIMIT][BT_ADDRESS_SIZE + BT_LINK_KEY_SIZE];
    uint32_t checksum;
} BondSnapshotV1;

typedef struct BondSnapshotV2 {
    uint8_t magic[4];
    uint32_t generation;
    uint32_t count;
    uint8_t entries[BT_BOND_LIMIT][BT_ADDRESS_SIZE + BT_LINK_KEY_SIZE + XBOX_BT_NAME_CAPACITY];
    uint32_t checksum;
} BondSnapshotV2;

static const uint8_t magic[] = {'X', 'B', 'B', '3'};

static uint32_t checksum(const void *snapshot, size_t size)
{
    const uint8_t *bytes = (const uint8_t *)snapshot;
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < size; ++i) {
        hash = (hash ^ bytes[i]) * 16777619u;
    }
    return hash;
}

static bool read_snapshot(const char *path, BondSnapshot *snapshot)
{
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    LARGE_INTEGER length;
    DWORD size = 0;
    // Validate the length before reading. A read past the last sector can
    // report an I/O error on Xbox even when the snapshot itself is complete.
    const bool complete = GetFileSizeEx(file, &length) &&
                          (length.QuadPart == sizeof(*snapshot) ||
                           length.QuadPart == sizeof(BondSnapshotV2) ||
                           length.QuadPart == sizeof(BondSnapshotV1)) &&
                          ReadFile(file, snapshot, (DWORD)length.QuadPart, &size, NULL) &&
                          size == (DWORD)length.QuadPart;
    CloseHandle(file);
    if (!complete || snapshot->count > BT_BOND_LIMIT) {
        return false;
    }
    if (size == sizeof(*snapshot)) {
        return !memcmp(snapshot->magic, magic, sizeof(magic)) &&
               snapshot->checksum == checksum(snapshot, offsetof(BondSnapshot, checksum));
    }
    if (size == sizeof(BondSnapshotV2)) {
        BondSnapshotV2 old;
        memcpy(&old, snapshot, sizeof(old));
        if (memcmp(old.magic, "XBB2", 4) || old.checksum != checksum(&old, offsetof(BondSnapshotV2, checksum))) {
            return false;
        }
        memset(snapshot->entries, 0, sizeof(snapshot->entries));
        for (unsigned i = 0; i < old.count; ++i) {
            memcpy(snapshot->entries[i].address, old.entries[i], BT_ADDRESS_SIZE);
            memcpy(snapshot->entries[i].key, old.entries[i] + BT_ADDRESS_SIZE, BT_LINK_KEY_SIZE);
            memcpy(snapshot->entries[i].name, old.entries[i] + BT_ADDRESS_SIZE + BT_LINK_KEY_SIZE, XBOX_BT_NAME_CAPACITY);
        }
        return true;
    }
    if (size == sizeof(BondSnapshotV1)) {
        BondSnapshotV1 old;
        memcpy(&old, snapshot, sizeof(old));
        if (memcmp(old.magic, "XBB1", 4) || old.checksum != checksum(&old, offsetof(BondSnapshotV1, checksum))) {
            return false;
        }
        memset(snapshot->entries, 0, sizeof(snapshot->entries));
        for (unsigned i = 0; i < old.count; ++i) {
            memcpy(snapshot->entries[i].address, old.entries[i], BT_ADDRESS_SIZE);
            memcpy(snapshot->entries[i].key, old.entries[i] + BT_ADDRESS_SIZE, BT_LINK_KEY_SIZE);
        }
        return true;
    }
    return false;
}

void bt_bonds_load(BluetoothBonds *bonds, const uint8_t radio_address[BT_ADDRESS_SIZE])
{
    memset(bonds, 0, sizeof(*bonds));
    char root[NXDK_SHARED_STORAGE_PATH_LENGTH];
    if (!nxGetSharedStoragePath(root)) {
        return;
    }

    char directory[32];
    snprintf(directory, sizeof(directory), "%s" NXDK_BLUETOOTH_DIRECTORY, root);
    const DWORD attributes = GetFileAttributesA(directory);
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        if (!CreateDirectoryA(directory, NULL)) {
            return;
        }
    } else if (!(attributes & FILE_ATTRIBUTE_DIRECTORY)) {
        return;
    }

    snprintf(bonds->path, sizeof(bonds->path), "%s\\%02x%02x%02x%02x%02x%02x.br0", directory,
             radio_address[5], radio_address[4], radio_address[3], radio_address[2], radio_address[1], radio_address[0]);
    bonds->persistent = true;

    BondSnapshot snapshots[2] = {0};
    bool valid[2];
    const size_t suffix = strlen(bonds->path) - 1;
    for (unsigned i = 0; i < 2; ++i) {
        bonds->path[suffix] = '0' + i;
        valid[i] = read_snapshot(bonds->path, &snapshots[i]);
    }
    if (!valid[0] && !valid[1]) {
        return;
    }
    const unsigned newest = valid[1] && (!valid[0] || (int32_t)(snapshots[1].generation - snapshots[0].generation) > 0);
    bonds->generation = snapshots[newest].generation;
    bonds->count = snapshots[newest].count;
    memcpy(bonds->entries, snapshots[newest].entries, sizeof(bonds->entries));
    for (unsigned i = 0; i < bonds->count; ++i) {
        bonds->entries[i].name[XBOX_BT_NAME_CAPACITY - 1] = '\0';
    }
}

const BluetoothBond *bt_bonds_find(const BluetoothBonds *bonds, const uint8_t address[BT_ADDRESS_SIZE])
{
    for (unsigned i = 0; i < bonds->count; ++i) {
        if (!memcmp(bonds->entries[i].address, address, BT_ADDRESS_SIZE)) {
            return &bonds->entries[i];
        }
    }
    return NULL;
}

static bool write_snapshot(BluetoothBonds *bonds)
{
    if (!bonds->path[0]) {
        return true;
    }

    BondSnapshot snapshot = {.generation = bonds->generation + 1, .count = bonds->count};
    memcpy(snapshot.magic, magic, sizeof(magic));
    memcpy(snapshot.entries, bonds->entries, sizeof(snapshot.entries));
    snapshot.checksum = checksum(&snapshot, offsetof(BondSnapshot, checksum));

    // Replace the older snapshot so a failed write preserves the last complete one.
    const size_t suffix = strlen(bonds->path) - 1;
    bonds->path[suffix] = '0' + (snapshot.generation & 1);
    HANDLE file = CreateFileA(bonds->path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    bonds->persistent = false;
    if (file != INVALID_HANDLE_VALUE) {
        DWORD written;
        IO_STATUS_BLOCK io;
        const bool saved = WriteFile(file, &snapshot, sizeof(snapshot), &written, NULL) && written == sizeof(snapshot) &&
                           NT_SUCCESS(NtFlushBuffersFile(file, &io));
        bonds->persistent = CloseHandle(file) && saved;
        if (bonds->persistent) {
            bonds->generation = snapshot.generation;
        }
    }
    return bonds->persistent;
}

void bt_bonds_save(BluetoothBonds *bonds, const BluetoothBond *bond)
{
    const BluetoothBond *old = bt_bonds_find(bonds, bond->address);
    const unsigned count = bonds->count;
    if (old && bonds->persistent && !memcmp(old, bond, sizeof(*bond))) {
        return;
    }
    if (old) {
        bonds->entries[old - bonds->entries] = *bond;
    } else {
        if (count == BT_BOND_LIMIT) {
            memmove(bonds->entries, bonds->entries + 1, (count - 1) * sizeof(*bond));
        } else {
            ++bonds->count;
        }
        bonds->entries[bonds->count - 1] = *bond;
    }
    write_snapshot(bonds);
}

bool bt_bonds_remove(BluetoothBonds *bonds, const uint8_t address[BT_ADDRESS_SIZE])
{
    const BluetoothBond *bond = bt_bonds_find(bonds, address);
    if (!bond) {
        return false;
    }
    BluetoothBonds next = *bonds;
    const unsigned index = (unsigned)(bond - bonds->entries);
    --next.count;
    memmove(&next.entries[index], &next.entries[index + 1], (next.count - index) * sizeof(*bond));
    memset(&next.entries[next.count], 0, sizeof(*bond));
    if (!write_snapshot(&next)) {
        return false;
    }
    *bonds = next;
    return true;
}
