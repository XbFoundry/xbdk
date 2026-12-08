// SPDX-License-Identifier: MIT
#include "bt_bonds.h"

#include <nxdk/storage.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <xboxkrnl/xboxkrnl.h>

typedef struct SnapshotHeader {
    char magic[4];
    uint32_t generation;
    uint32_t count;
} SnapshotHeader;

typedef struct BondSnapshot {
    uint32_t generation;
    unsigned count;
    BluetoothBond *entries;
} BondSnapshot;

typedef enum SnapshotResult {
    SNAPSHOT_INVALID,
    SNAPSHOT_VALID,
    SNAPSHOT_NO_MEMORY,
} SnapshotResult;

_Static_assert(sizeof(SnapshotHeader) == 12 && sizeof(BluetoothBond) == 76, "Unexpected bond file layout");

static const char snapshot_magic[] = {'X', 'B', 'B', '4'};
// The on-disk length must fit the Win32 file I/O size.
static const unsigned max_snapshot_entries = (UINT32_MAX - sizeof(SnapshotHeader) - sizeof(uint32_t)) / sizeof(BluetoothBond);
static const uint32_t checksum_start = 2166136261u;

static uint32_t checksum(uint32_t hash, const void *data, size_t size)
{
    const uint8_t *bytes = data;
    for (size_t i = 0; i < size; ++i) {
        hash = (hash ^ bytes[i]) * 16777619u;
    }
    return hash;
}

static bool read_exact(HANDLE file, void *data, DWORD size)
{
    DWORD completed;
    return !size || (ReadFile(file, data, size, &completed, NULL) && completed == size);
}

static bool write_exact(HANDLE file, const void *data, DWORD size)
{
    DWORD completed;
    return !size || (WriteFile(file, data, size, &completed, NULL) && completed == size);
}

static SnapshotResult read_payload(HANDLE file, const SnapshotHeader *header, DWORD size, BondSnapshot *snapshot)
{
    if (memcmp(header->magic, snapshot_magic, sizeof(snapshot_magic)) || header->count > max_snapshot_entries) {
        return SNAPSHOT_INVALID;
    }
    const DWORD records_size = header->count * sizeof(BluetoothBond);
    if (size != sizeof(*header) + records_size + sizeof(uint32_t)) {
        return SNAPSHOT_INVALID;
    }

    BluetoothBond *entries = records_size ? malloc(records_size) : NULL;
    if (header->count && !entries) {
        return SNAPSHOT_NO_MEMORY;
    }
    uint32_t expected;
    const uint32_t seed = checksum(checksum_start, header, sizeof(*header));
    if (!read_exact(file, entries, records_size) || !read_exact(file, &expected, sizeof(expected)) ||
        checksum(seed, entries, records_size) != expected) {
        free(entries);
        return SNAPSHOT_INVALID;
    }
    *snapshot = (BondSnapshot){.generation = header->generation, .count = header->count, .entries = entries};
    return SNAPSHOT_VALID;
}

static SnapshotResult read_snapshot(const char *path, BondSnapshot *snapshot)
{
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        return SNAPSHOT_INVALID;
    }
    LARGE_INTEGER length;
    SnapshotHeader header;
    SnapshotResult result = SNAPSHOT_INVALID;
    // Check the length before reading. Reads beyond the last sector can return an I/O error on Xbox.
    if (GetFileSizeEx(file, &length) && length.QuadPart >= (LONGLONG)(sizeof(header) + sizeof(uint32_t)) &&
        length.QuadPart <= UINT32_MAX && read_exact(file, &header, sizeof(header))) {
        result = read_payload(file, &header, (DWORD)length.QuadPart, snapshot);
    }
    CloseHandle(file);
    return result;
}

void bt_bonds_clear(BluetoothBonds *bonds)
{
    free(bonds->entries);
    memset(bonds, 0, sizeof(*bonds));
}

void bt_bonds_load(BluetoothBonds *bonds, const uint8_t radio_address[BT_ADDRESS_SIZE])
{
    bt_bonds_clear(bonds);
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

    snprintf(bonds->path, sizeof(bonds->path), "%s\\%02x%02x%02x%02x%02x%02x.br4.0", directory,
             radio_address[5], radio_address[4], radio_address[3], radio_address[2], radio_address[1], radio_address[0]);

    BondSnapshot snapshots[2];
    SnapshotResult results[2];
    const size_t suffix = strlen(bonds->path) - 1;
    for (unsigned i = 0; i < 2; ++i) {
        bonds->path[suffix] = '0' + i;
        results[i] = read_snapshot(bonds->path, &snapshots[i]);
    }
    // Avoid replacing a snapshot we may have been unable to load.
    bonds->writes_blocked = results[0] == SNAPSHOT_NO_MEMORY || results[1] == SNAPSHOT_NO_MEMORY;
    bonds->persistent = !bonds->writes_blocked;
    const bool first_valid = results[0] == SNAPSHOT_VALID;
    const bool second_valid = results[1] == SNAPSHOT_VALID;
    if (!first_valid && !second_valid) {
        return;
    }
    const unsigned newest = second_valid && (!first_valid || (int32_t)(snapshots[1].generation - snapshots[0].generation) > 0);
    if (first_valid && second_valid) {
        free(snapshots[1 - newest].entries);
    }
    bonds->generation = snapshots[newest].generation;
    bonds->capacity = bonds->count = snapshots[newest].count;
    bonds->entries = snapshots[newest].entries;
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
    if (bonds->writes_blocked) {
        return false;
    }
    if (!bonds->path[0]) {
        return true;
    }

    SnapshotHeader header = {.generation = bonds->generation + 1, .count = bonds->count};
    memcpy(header.magic, snapshot_magic, sizeof(header.magic));
    const DWORD records_size = bonds->count * sizeof(*bonds->entries);
    const uint32_t seed = checksum(checksum_start, &header, sizeof(header));
    const uint32_t digest = checksum(seed, bonds->entries, records_size);

    // Replace the older snapshot so a failed write preserves the last complete one.
    const size_t suffix = strlen(bonds->path) - 1;
    bonds->path[suffix] = '0' + (header.generation & 1);
    HANDLE file = CreateFileA(bonds->path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    bonds->persistent = false;
    if (file != INVALID_HANDLE_VALUE) {
        IO_STATUS_BLOCK io;
        const bool saved = write_exact(file, &header, sizeof(header)) &&
                           write_exact(file, bonds->entries, records_size) &&
                           write_exact(file, &digest, sizeof(digest)) &&
                           NT_SUCCESS(NtFlushBuffersFile(file, &io));
        bonds->persistent = CloseHandle(file) && saved;
        if (bonds->persistent) {
            bonds->generation = header.generation;
        }
    }
    return bonds->persistent;
}

static bool grow_bonds(BluetoothBonds *bonds)
{
    if (bonds->capacity == max_snapshot_entries) {
        return false;
    }
    unsigned capacity = bonds->capacity ? bonds->capacity * 2 : 1;
    if (capacity > max_snapshot_entries) {
        capacity = max_snapshot_entries;
    }
    BluetoothBond *entries = realloc(bonds->entries, capacity * sizeof(*entries));
    if (!entries) {
        return false;
    }
    bonds->entries = entries;
    bonds->capacity = capacity;
    return true;
}

bool bt_bonds_save(BluetoothBonds *bonds, const BluetoothBond *bond)
{
    const BluetoothBond *old = bt_bonds_find(bonds, bond->address);
    if (old) {
        if (bonds->persistent && !memcmp(old, bond, sizeof(*bond))) {
            return true;
        }
        bonds->entries[old - bonds->entries] = *bond;
    } else {
        if (bonds->count == bonds->capacity && !grow_bonds(bonds)) {
            return false;
        }
        bonds->entries[bonds->count++] = *bond;
    }
    return write_snapshot(bonds);
}

bool bt_bonds_remove(BluetoothBonds *bonds, const uint8_t address[BT_ADDRESS_SIZE])
{
    const BluetoothBond *bond = bt_bonds_find(bonds, address);
    if (!bond) {
        return false;
    }
    const BluetoothBond removed = *bond;
    const bool persistent = bonds->persistent;
    const unsigned index = (unsigned)(bond - bonds->entries);
    --bonds->count;
    const size_t following_size = (bonds->count - index) * sizeof(*bond);
    memmove(&bonds->entries[index], &bonds->entries[index + 1], following_size);
    if (write_snapshot(bonds)) {
        memset(&bonds->entries[bonds->count], 0, sizeof(*bond));
        return true;
    }
    memmove(&bonds->entries[index + 1], &bonds->entries[index], following_size);
    bonds->entries[index] = removed;
    ++bonds->count;
    bonds->persistent = persistent;
    return false;
}
