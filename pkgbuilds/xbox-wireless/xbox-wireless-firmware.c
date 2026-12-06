// SPDX-License-Identifier: GPL-3.0-or-later
#include "firmware-download.h"

#include <mspack.h>
#include <nxdk/storage.h>
#include <openssl/evp.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <xboxkrnl/xboxkrnl.h>

static const XboxWirelessFirmwareRelease release = {
    .version = "1.0.46.1",
    .url = "https://" FIRMWARE_HOST FIRMWARE_PATH,
    .terms_url = "https://www.microsoft.com/en-us/legal/terms-of-use",
    .filename = NXDK_XBOX_WIRELESS_FIRMWARE,
};

static const uint8_t archive_sha256[32] = {
    0x65,
    0x73,
    0x6a,
    0x84,
    0xff,
    0x40,
    0x36,
    0x64,
    0x5b,
    0x8f,
    0x8e,
    0xc6,
    0x02,
    0xbe,
    0xd9,
    0x1a,
    0xb6,
    0x35,
    0x30,
    0x19,
    0xc9,
    0xcb,
    0x32,
    0x33,
    0xde,
    0xca,
    0xb9,
    0xfe,
    0xec,
    0x0f,
    0x6f,
    0x04,
};
static const uint8_t image_sha256[32] = {
    0x48,
    0x08,
    0x4d,
    0x9f,
    0xa5,
    0x3b,
    0x9b,
    0xb0,
    0x43,
    0x58,
    0xf3,
    0xbb,
    0x12,
    0x7b,
    0x74,
    0x95,
    0xdc,
    0x8f,
    0x7b,
    0xb0,
    0xb3,
    0xca,
    0x14,
    0x37,
    0xbd,
    0x24,
    0xef,
    0x2b,
    0x6e,
    0xab,
    0xdf,
    0x66,
};

static volatile LONG installing;

const XboxWirelessFirmwareRelease *xbox_wireless_firmware_release(void)
{
    return &release;
}

bool firmware_progress(const XboxWirelessFirmwareCallbacks *callbacks, XboxWirelessFirmwareStage stage,
                       size_t received, size_t total)
{
    return !callbacks || !callbacks->progress || callbacks->progress(stage, received, total, callbacks->userdata);
}

static bool file_has_image(FILE *file)
{
    EVP_MD_CTX *context = EVP_MD_CTX_new();
    if (!context) {
        return false;
    }
    bool ok = EVP_DigestInit_ex(context, EVP_sha256(), NULL);
    uint8_t buffer[4096];
    uint8_t digest[32];
    size_t remaining = FIRMWARE_IMAGE_SIZE;
    while (ok && remaining) {
        const size_t count = remaining < sizeof(buffer) ? remaining : sizeof(buffer);
        ok = fread(buffer, 1, count, file) == count && EVP_DigestUpdate(context, buffer, count);
        remaining -= count;
    }
    ok = ok && fgetc(file) == EOF && !ferror(file) && EVP_DigestFinal_ex(context, digest, NULL) &&
         !memcmp(digest, image_sha256, sizeof(digest));
    EVP_MD_CTX_free(context);
    return ok;
}

static bool firmware_is_current(bool *existing)
{
    FILE *file = nxOpenXboxWirelessFirmware();
    *existing = file != NULL;
    if (!file) {
        return false;
    }
    const bool current = file_has_image(file);
    fclose(file);
    return current;
}

bool xbox_wireless_firmware_is_current(void)
{
    bool existing;
    return firmware_is_current(&existing);
}

static bool save_archive(const char *path, const uint8_t *archive)
{
    FILE *file = fopen(path, "wb");
    if (!file) {
        return false;
    }
    const bool written = fwrite(archive, 1, FIRMWARE_CAB_SIZE, file) == FIRMWARE_CAB_SIZE;
    return fclose(file) == 0 && written;
}

static bool extract_image(const char *cab_path, const char *image_path)
{
    int status;
    MSPACK_SYS_SELFTEST(status);
    struct mscab_decompressor *decoder = status == MSPACK_ERR_OK ? mspack_create_cab_decompressor(NULL) : NULL;
    if (!decoder) {
        return false;
    }
    struct mscabd_cabinet *cab = decoder->open(decoder, cab_path);
    bool extracted = false;
    if (cab) {
        for (struct mscabd_file *file = cab->files; file; file = file->next) {
            if (!strcmp(file->filename, release.filename) && file->length == FIRMWARE_IMAGE_SIZE) {
                extracted = decoder->extract(decoder, file, image_path) == MSPACK_ERR_OK;
                break;
            }
        }
        decoder->close(decoder, cab);
    }
    mspack_destroy_cab_decompressor(decoder);
    return extracted;
}

static bool replace_image(const char *temporary, const char *destination)
{
    HANDLE file = CreateFileA(temporary, DELETE | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    FILE_RENAME_INFORMATION rename = {.ReplaceIfExists = TRUE, .RootDirectory = ObDosDevicesDirectory()};
    RtlInitAnsiString(&rename.FileName, destination);
    IO_STATUS_BLOCK io;
    const bool installed = NT_SUCCESS(NtFlushBuffersFile(file, &io)) &&
                           NT_SUCCESS(NtSetInformationFile(file, &io, &rename, sizeof(rename), FileRenameInformation));
    CloseHandle(file);
    return installed;
}

static XboxWirelessFirmwareResult provision(const XboxWirelessFirmwareCallbacks *callbacks)
{
    bool existing;
    if (firmware_is_current(&existing)) {
        return XBOX_FIRMWARE_OK;
    }
    if (!callbacks || !callbacks->approve || !callbacks->approve(&release, existing, callbacks->userdata)) {
        return XBOX_FIRMWARE_DECLINED;
    }

    char root[NXDK_SHARED_STORAGE_PATH_LENGTH];
    if (!nxGetSharedStoragePath(root)) {
        return XBOX_FIRMWARE_STORAGE_ERROR;
    }
    char directory[32];
    snprintf(directory, sizeof(directory), "%s" NXDK_DRIVER_DIRECTORY, root);
    if (!CreateDirectoryA(directory, NULL)) {
        const DWORD attributes = GetFileAttributesA(directory);
        if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY)) {
            return XBOX_FIRMWARE_STORAGE_ERROR;
        }
    }

    uint8_t *archive = malloc(FIRMWARE_CAB_SIZE);
    if (!archive) {
        return XBOX_FIRMWARE_NO_MEMORY;
    }
    char cab_path[MAX_PATH];
    char image_path[MAX_PATH];
    char destination[MAX_PATH];
    snprintf(cab_path, sizeof(cab_path), "%s\\xbox-wireless.cab.tmp", directory);
    snprintf(image_path, sizeof(image_path), "%s\\FW_ACC_00U.bin.tmp", directory);
    snprintf(destination, sizeof(destination), "%s\\%s", directory, release.filename);

    XboxWirelessFirmwareResult result = firmware_download(archive, callbacks);
    if (result == XBOX_FIRMWARE_OK) {
        uint8_t digest[32];
        if (!firmware_progress(callbacks, XBOX_FIRMWARE_VERIFYING, 0, 0)) {
            result = XBOX_FIRMWARE_CANCELLED;
        } else if (!EVP_Digest(archive, FIRMWARE_CAB_SIZE, digest, NULL, EVP_sha256(), NULL) ||
                   memcmp(digest, archive_sha256, sizeof(digest))) {
            result = XBOX_FIRMWARE_VERIFY_ERROR;
        } else if (!save_archive(cab_path, archive)) {
            result = XBOX_FIRMWARE_STORAGE_ERROR;
        }
    }
    free(archive);

    if (result == XBOX_FIRMWARE_OK) {
        if (!firmware_progress(callbacks, XBOX_FIRMWARE_EXTRACTING, 0, 0)) {
            result = XBOX_FIRMWARE_CANCELLED;
        } else if (!extract_image(cab_path, image_path)) {
            result = XBOX_FIRMWARE_EXTRACT_ERROR;
        } else {
            FILE *image = fopen(image_path, "rb");
            const bool valid = image && file_has_image(image);
            if (image) {
                fclose(image);
            }
            if (!valid) {
                result = XBOX_FIRMWARE_VERIFY_ERROR;
            } else if (!firmware_progress(callbacks, XBOX_FIRMWARE_INSTALLING, 0, 0)) {
                result = XBOX_FIRMWARE_CANCELLED;
            } else if (!replace_image(image_path, destination)) {
                result = XBOX_FIRMWARE_STORAGE_ERROR;
            }
        }
    }
    DeleteFileA(cab_path);
    DeleteFileA(image_path);
    return result;
}

XboxWirelessFirmwareResult xbox_wireless_firmware_prepare(const XboxWirelessFirmwareCallbacks *callbacks)
{
    if (InterlockedCompareExchange(&installing, 1, 0)) {
        return XBOX_FIRMWARE_BUSY;
    }
    const XboxWirelessFirmwareResult result = provision(callbacks);
    InterlockedExchange(&installing, 0);
    return result;
}
