// SPDX-License-Identifier: MIT
#include "bt_rtl8761bu.h"

#include <nxdk/storage.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

enum {
    PATCH_HEADER_SIZE = 14,
    PATCH_ENTRY_SIZE = 8,
    PATCH_VERSION_SIZE = 4,
    PATCH_PROJECT_8761B = 14,
    MAX_FIRMWARE_SIZE = 256 * 1024,
    MAX_CONFIG_SIZE = 4096,
    CONFIG_HEADER_SIZE = 6,
};

static unsigned le16(const uint8_t *bytes)
{
    return bytes[0] | ((unsigned)bytes[1] << 8);
}

static uint32_t le32(const uint8_t *bytes)
{
    return le16(bytes) | ((uint32_t)le16(bytes + 2) << 16);
}

// Check the project record in the extension area at the end of an epatch image.
static bool patch_for_8761b(const uint8_t *image, size_t size, size_t table_end)
{
    static const uint8_t trailer[] = {0x51, 0x04, 0xfd, 0x77};
    size_t end = size - sizeof(trailer);
    if (end < table_end || memcmp(image + end, trailer, sizeof(trailer))) {
        return false;
    }
    while (end - table_end >= 2) {
        const uint8_t opcode = image[--end];
        const uint8_t length = image[--end];
        if (opcode == 0xff || !length || length > end - table_end) {
            return false;
        }
        end -= length;
        if (opcode == 0) {
            return length == 1 && image[end] == PATCH_PROJECT_8761B;
        }
    }
    return false;
}

static size_t extract_rom_patch(uint8_t *image, size_t size, uint8_t rom)
{
    if (size < PATCH_HEADER_SIZE + 4 || memcmp(image, "Realtech", 8)) {
        return 0;
    }
    const unsigned count = le16(image + 12);
    const size_t table_end = PATCH_HEADER_SIZE + count * PATCH_ENTRY_SIZE;
    if (!patch_for_8761b(image, size, table_end)) {
        return 0;
    }

    const uint8_t *chips = image + PATCH_HEADER_SIZE;
    const uint8_t *lengths = chips + 2 * count;
    const uint8_t *offsets = lengths + 2 * count;
    for (unsigned index = 0; index < count; ++index) {
        if (le16(chips + 2 * index) != (unsigned)rom + 1) {
            continue;
        }
        const size_t length = le16(lengths + 2 * index);
        const size_t offset = le32(offsets + 4 * index);
        if (length < PATCH_VERSION_SIZE || offset < table_end || offset > size || length > size - offset) {
            return 0;
        }
        uint8_t version[PATCH_VERSION_SIZE];
        memcpy(version, image + 8, sizeof(version));
        memmove(image, image + offset, length);
        memcpy(&image[length - PATCH_VERSION_SIZE], version, sizeof(version));
        return length;
    }
    return 0;
}

static long file_size(FILE *file)
{
    if (fseek(file, 0, SEEK_END)) {
        return -1;
    }
    const long size = ftell(file);
    return fseek(file, 0, SEEK_SET) ? -1 : size;
}

static bool append_config(uint8_t *data, size_t *size)
{
    FILE *file = nxOpenDriverFile(NXDK_RTL8761BU_CONFIG);
    if (!file) {
        return true;
    }
    const long length = file_size(file);
    uint8_t *config = data + *size;
    const bool valid = length >= CONFIG_HEADER_SIZE && length <= MAX_CONFIG_SIZE &&
                       fread(config, 1, length, file) == (size_t)length &&
                       le32(config) == 0x8723ab55 && le16(config + 4) == (size_t)length - CONFIG_HEADER_SIZE;
    fclose(file);
    if (valid) {
        *size += length;
    }
    return valid;
}

BtRtl8761buPatchResult bt_rtl8761bu_read_patch(uint8_t rom, uint8_t **data, size_t *size)
{
    FILE *file = nxOpenDriverFile(NXDK_RTL8761BU_FIRMWARE);
    if (!file) {
        return BT_RTL8761BU_PATCH_MISSING;
    }
    const long length = file_size(file);
    uint8_t *image = length > 0 && length <= MAX_FIRMWARE_SIZE ? malloc(length + MAX_CONFIG_SIZE) : NULL;
    size_t patch_size = 0;
    if (image && fread(image, 1, length, file) == (size_t)length) {
        patch_size = extract_rom_patch(image, length, rom);
    }
    fclose(file);
    if (!patch_size || !append_config(image, &patch_size)) {
        free(image);
        return BT_RTL8761BU_PATCH_INVALID;
    }
    *data = image;
    *size = patch_size;
    return BT_RTL8761BU_PATCH_READY;
}
