// SPDX-License-Identifier: MIT
#include "bt_bonds.h"
#include <assert.h>
#include <nxdk/storage.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <xboxkrnl/xboxkrnl.h>

static unsigned allocations_until_failure;
static unsigned writes;
static bool shared_storage = true;

void *bt_test_malloc(size_t size)
{
    if (allocations_until_failure) {
        --allocations_until_failure;
        if (!allocations_until_failure) {
            return NULL;
        }
    }
    return malloc(size);
}

bool nxGetSharedStoragePath(char root[NXDK_SHARED_STORAGE_PATH_LENGTH])
{
    memcpy(root, "Q:\\", NXDK_SHARED_STORAGE_PATH_LENGTH);
    return shared_storage;
}

DWORD GetFileAttributesA(const char *path)
{
    assert(strcmp(path, "Q:\\bluetooth") == 0);
    return FILE_ATTRIBUTE_DIRECTORY;
}

bool CreateDirectoryA(const char *path, void *security)
{
    (void)path;
    (void)security;
    return false;
}

HANDLE CreateFileA(const char *path, DWORD access, DWORD share, void *security, DWORD disposition, DWORD flags, HANDLE template_file)
{
    (void)share;
    (void)security;
    (void)flags;
    (void)template_file;
    const char prefix[] = "Q:\\bluetooth\\";
    const size_t prefix_length = strlen(prefix);
    assert(strncmp(path, prefix, prefix_length) == 0);
    const char *filename = path + prefix_length;
    if (access == GENERIC_WRITE && disposition == CREATE_ALWAYS) {
        ++writes;
        return fopen(filename, "wb");
    }
    assert(access == GENERIC_READ && disposition == OPEN_EXISTING);
    return fopen(filename, "rb");
}

bool GetFileSizeEx(HANDLE file, LARGE_INTEGER *length)
{
    if (fseek(file, 0, SEEK_END) != 0) {
        return false;
    }
    length->QuadPart = ftell(file);
    return fseek(file, 0, SEEK_SET) == 0 && length->QuadPart >= 0;
}

bool ReadFile(HANDLE file, void *data, DWORD size, DWORD *read, void *overlapped)
{
    (void)overlapped;
    *read = (DWORD)fread(data, 1, size, file);
    return !ferror(file);
}

bool WriteFile(HANDLE file, const void *data, DWORD size, DWORD *written, void *overlapped)
{
    (void)overlapped;
    *written = (DWORD)fwrite(data, 1, size, file);
    return !ferror(file);
}

bool CloseHandle(HANDLE file)
{
    return fclose(file) == 0;
}

int NtFlushBuffersFile(HANDLE file, IO_STATUS_BLOCK *status)
{
    (void)status;
    return fflush(file);
}

static void test_incomplete_load(void)
{
    BluetoothBonds bonds = {0};
    const uint8_t radio[BT_ADDRESS_SIZE] = {0, 0, 0, 0, 0, 2};
    const BluetoothBond first = {.address = {1}};
    const BluetoothBond second = {.address = {2}};
    const BluetoothBond third = {.address = {3}};
    bt_bonds_load(&bonds, radio);
    assert(bonds.persistent);
    assert(bt_bonds_save(&bonds, &first));
    assert(bt_bonds_save(&bonds, &second));
    assert(bt_bonds_save(&bonds, &third));
    const unsigned original_writes = writes;

    // Generation 2 loads from .0 before allocation for generation 3 from .1 fails.
    allocations_until_failure = 2;
    bt_bonds_load(&bonds, radio);
    assert(!bonds.persistent && bonds.count == 2);
    assert(!bt_bonds_remove(&bonds, first.address));
    assert(bonds.count == 2 && bt_bonds_find(&bonds, first.address));
    assert(writes == original_writes);

    bt_bonds_load(&bonds, radio);
    assert(bonds.persistent && bonds.count == 3);
    assert(bt_bonds_find(&bonds, first.address) && bt_bonds_find(&bonds, third.address));
    assert(bt_bonds_remove(&bonds, first.address));
    bt_bonds_load(&bonds, radio);
    assert(bonds.persistent && bonds.count == 2 && !bt_bonds_find(&bonds, first.address));
    bt_bonds_clear(&bonds);
}

static void test_session_only_removal(void)
{
    BluetoothBonds bonds = {0};
    const uint8_t radio[BT_ADDRESS_SIZE] = {0, 0, 0, 0, 0, 2};
    const BluetoothBond bond = {.address = {1}};
    const unsigned original_writes = writes;
    shared_storage = false;
    bt_bonds_load(&bonds, radio);
    assert(!bonds.persistent);
    assert(bt_bonds_save(&bonds, &bond));
    assert(bt_bonds_remove(&bonds, bond.address));
    assert(bonds.count == 0 && writes == original_writes);
    bt_bonds_clear(&bonds);
}

int main(void)
{
    test_incomplete_load();
    test_session_only_removal();
    puts("Bluetooth bond storage host tests passed.");
}
