// SPDX-License-Identifier: GPL-3.0-or-later
#include "firmware-download.h"

#include <mspack.h>
#include <nxdk/storage.h>
#include <openssl/evp.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <xboxkrnl/xboxkrnl.h>

#define MICROSOFT_HOST "catalog.s.download.windowsupdate.com"
#define MICROSOFT_CAB "/c/msdownload/update/driver/drvs/2017/07/" \
                      "1cd6a87c-623f-4407-a52d-c31be49e925c_e19f60808bdcbfbd3c3df6be3e71ffc52e43261e.cab"
#define REALTEK_HOST "gitlab.com"
#define REALTEK_TAG "20260221"
#define REALTEK_PATH "/kernel-firmware/linux-firmware/-/raw/" REALTEK_TAG "/"

typedef struct FirmwareAsset {
    const char *path;
    size_t size;
    uint8_t sha256[32];
} FirmwareAsset;

typedef struct FirmwareImage {
    const char *filename;
    FirmwareAsset asset;
} FirmwareImage;

typedef struct FirmwarePackage {
    DriverFirmwareRelease release;
    const char *host;
    const FirmwareImage *images;
    size_t image_count;
    const FirmwareAsset *cab;
} FirmwarePackage;

static const FirmwareAsset xbox_cab = {
    .path = MICROSOFT_CAB,
    .size = 199891,
    .sha256 = {0x65, 0x73, 0x6a, 0x84, 0xff, 0x40, 0x36, 0x64, 0x5b, 0x8f, 0x8e, 0xc6, 0x02, 0xbe, 0xd9, 0x1a,
               0xb6, 0x35, 0x30, 0x19, 0xc9, 0xcb, 0x32, 0x33, 0xde, 0xca, 0xb9, 0xfe, 0xec, 0x0f, 0x6f, 0x04},
};

static const FirmwareImage xbox_images[] = {{
    .filename = NXDK_XBOX_WIRELESS_FIRMWARE,
    .asset = {.size = 70620,
              .sha256 = {0x48, 0x08, 0x4d, 0x9f, 0xa5, 0x3b, 0x9b, 0xb0, 0x43, 0x58, 0xf3, 0xbb, 0x12, 0x7b, 0x74, 0x95,
                         0xdc, 0x8f, 0x7b, 0xb0, 0xb3, 0xca, 0x14, 0x37, 0xbd, 0x24, 0xef, 0x2b, 0x6e, 0xab, 0xdf, 0x66}},
}};

static const FirmwareImage realtek_images[] = {
    // The stock config contains no overrides. Install it before replacing the patch.
    {.filename = NXDK_RTL8761BU_CONFIG,
     .asset = {.path = REALTEK_PATH "rtl_bt/" NXDK_RTL8761BU_CONFIG,
               .size = 6,
               .sha256 = {0x6c, 0x28, 0xa3, 0xf0, 0x7c, 0x6a, 0x30, 0xed, 0x20, 0x8c, 0x4b, 0x64, 0x86, 0x2a, 0x23, 0xf0,
                          0x2b, 0x7d, 0x93, 0x54, 0x3e, 0xa9, 0x80, 0xed, 0xd2, 0x4d, 0xf1, 0x6b, 0xab, 0x45, 0x09, 0x5f}}},
    {.filename = NXDK_RTL8761BU_FIRMWARE,
     .asset = {.path = REALTEK_PATH "rtl_bt/" NXDK_RTL8761BU_FIRMWARE,
               .size = 44484,
               .sha256 = {0x1d, 0x7a, 0x95, 0x97, 0x34, 0x9a, 0xd8, 0x93, 0x44, 0xfa, 0x16, 0xc1, 0x91, 0x3d, 0x3e, 0x39,
                          0xe9, 0xa1, 0x2e, 0x96, 0x6e, 0x41, 0x7c, 0xa1, 0x68, 0x71, 0xbc, 0x79, 0xbb, 0xe5, 0x9e, 0xdb}}},
};

static const FirmwarePackage packages[] = {
    [XBDK_FIRMWARE_XBOX_WIRELESS] = {
        .release = {.version = "1.0.46.1", // NOSONAR(c:S1313): Dotted Microsoft firmware version.
                    .url = "https://" MICROSOFT_HOST MICROSOFT_CAB,
                    .terms_url = "https://www.microsoft.com/en-us/legal/terms-of-use",
                    .filename = NXDK_XBOX_WIRELESS_FIRMWARE},
        .host = MICROSOFT_HOST,
        .images = xbox_images,
        .image_count = sizeof(xbox_images) / sizeof(*xbox_images),
        .cab = &xbox_cab,
    },
    [XBDK_FIRMWARE_RTL8761BU] = {
        .release = {.version = "dfc6d922 (" REALTEK_TAG ")", .url = "https://" REALTEK_HOST REALTEK_PATH "rtl_bt/" NXDK_RTL8761BU_FIRMWARE, .terms_url = "https://" REALTEK_HOST REALTEK_PATH "LICENCE.rtlwifi_firmware.txt", .filename = NXDK_RTL8761BU_FIRMWARE},
        .host = REALTEK_HOST,
        .images = realtek_images,
        .image_count = sizeof(realtek_images) / sizeof(*realtek_images),
    },
};

static volatile LONG installing;

static const FirmwarePackage *package_for(DriverFirmwareTarget target)
{
    return (unsigned)target < sizeof(packages) / sizeof(*packages) ? &packages[target] : NULL;
}

const DriverFirmwareRelease *driver_firmware_release(DriverFirmwareTarget target)
{
    const FirmwarePackage *package = package_for(target);
    return package ? &package->release : NULL;
}

bool firmware_progress(const DriverFirmwareCallbacks *callbacks, DriverFirmwareStage stage, size_t received, size_t total)
{
    return !callbacks || !callbacks->progress || callbacks->progress(stage, received, total, callbacks->userdata);
}

static bool file_matches(FILE *file, const FirmwareAsset *asset)
{
    EVP_MD_CTX *context = EVP_MD_CTX_new();
    if (!context) {
        return false;
    }
    bool ok = EVP_DigestInit_ex(context, EVP_sha256(), NULL);
    uint8_t buffer[4096], digest[32];
    size_t remaining = asset->size;
    while (ok && remaining) {
        const size_t count = remaining < sizeof(buffer) ? remaining : sizeof(buffer);
        ok = fread(buffer, 1, count, file) == count && EVP_DigestUpdate(context, buffer, count);
        remaining -= count;
    }
    ok = ok && fgetc(file) == EOF && !ferror(file) && EVP_DigestFinal_ex(context, digest, NULL) &&
         !memcmp(digest, asset->sha256, sizeof(digest));
    EVP_MD_CTX_free(context);
    return ok;
}

static bool firmware_is_current(const FirmwarePackage *package, bool *replacing)
{
    bool current = true;
    *replacing = false;
    for (size_t i = 0; i < package->image_count; ++i) {
        const FirmwareImage *image = &package->images[i];
        FILE *file = package->cab ? nxOpenXboxWirelessFirmware() : nxOpenDriverFile(image->filename);
        if (file) {
            *replacing = true;
            if (!file_matches(file, &image->asset)) {
                current = false;
            }
            fclose(file);
        } else {
            current = false;
        }
    }
    return current;
}

bool driver_firmware_is_current(DriverFirmwareTarget target)
{
    char root[NXDK_SHARED_STORAGE_PATH_LENGTH];
    nxGetSharedStoragePath(root);
    bool replacing;
    const FirmwarePackage *package = package_for(target);
    return package && firmware_is_current(package, &replacing);
}

static bool write_file(const char *path, const uint8_t *data, size_t size)
{
    FILE *file = fopen(path, "wb");
    if (!file) {
        return false;
    }
    const bool written = fwrite(data, 1, size, file) == size;
    return fclose(file) == 0 && written;
}

static bool extract_image(const char *cab_path, const char *image_path, const FirmwareImage *image)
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
            if (!strcmp(file->filename, image->filename) && file->length == image->asset.size) {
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

static DriverFirmwareResult download_file(const FirmwareDownload *download, const FirmwareAsset *asset,
                                          const char *path, const DriverFirmwareCallbacks *callbacks)
{
    uint8_t *data = malloc(asset->size);
    if (!data) {
        return XBDK_FIRMWARE_NO_MEMORY;
    }
    DriverFirmwareResult result = firmware_download(download, data, callbacks);
    if (result == XBDK_FIRMWARE_OK) {
        uint8_t digest[32];
        if (!firmware_progress(callbacks, XBDK_FIRMWARE_VERIFYING, 0, 0)) {
            result = XBDK_FIRMWARE_CANCELLED;
        } else if (!EVP_Digest(data, asset->size, digest, NULL, EVP_sha256(), NULL) ||
                   memcmp(digest, asset->sha256, sizeof(digest))) {
            result = XBDK_FIRMWARE_VERIFY_ERROR;
        } else if (!write_file(path, data, asset->size)) {
            result = XBDK_FIRMWARE_STORAGE_ERROR;
        }
    }
    free(data);
    return result;
}

static DriverFirmwareResult stage_cab(const FirmwarePackage *package, const char *directory,
                                      const char *temporary, const DriverFirmwareCallbacks *callbacks)
{
    const FirmwareImage *image = package->images;
    char cab_path[MAX_PATH];
    snprintf(cab_path, sizeof(cab_path), "%s\\xbox-wireless.cab.tmp", directory);
    const FirmwareDownload download = {.host = package->host, .path = package->cab->path, .size = package->cab->size, .total_bytes = package->cab->size};
    DriverFirmwareResult result = download_file(&download, package->cab, cab_path, callbacks);
    if (result == XBDK_FIRMWARE_OK) {
        if (!firmware_progress(callbacks, XBDK_FIRMWARE_EXTRACTING, 0, 0)) {
            result = XBDK_FIRMWARE_CANCELLED;
        } else if (!extract_image(cab_path, temporary, image)) {
            result = XBDK_FIRMWARE_EXTRACT_ERROR;
        } else {
            FILE *file = fopen(temporary, "rb");
            if (!file || !file_matches(file, &image->asset)) {
                result = XBDK_FIRMWARE_VERIFY_ERROR;
            }
            if (file) {
                fclose(file);
            }
        }
    }
    DeleteFileA(cab_path);
    return result;
}

static DriverFirmwareResult stage_release(const FirmwarePackage *package, const char *directory,
                                          const DriverFirmwareCallbacks *callbacks)
{
    FirmwareDownload download = {.host = package->host};
    for (size_t i = 0; i < package->image_count; ++i) {
        download.total_bytes += package->images[i].asset.size;
    }
    for (size_t i = 0; i < package->image_count; ++i) {
        const FirmwareImage *image = &package->images[i];
        char temporary[MAX_PATH];
        snprintf(temporary, sizeof(temporary), "%s\\%s.tmp", directory, image->filename);
        download.path = image->asset.path;
        download.size = image->asset.size;
        const DriverFirmwareResult result = package->cab ? stage_cab(package, directory, temporary, callbacks) : download_file(&download, &image->asset, temporary, callbacks);
        if (result != XBDK_FIRMWARE_OK) {
            return result;
        }
        download.previous_bytes += download.size;
    }
    return XBDK_FIRMWARE_OK;
}

static DriverFirmwareResult provision(const FirmwarePackage *package, const DriverFirmwareCallbacks *callbacks)
{
    bool replacing;
    if (firmware_is_current(package, &replacing)) {
        return XBDK_FIRMWARE_OK;
    }
    if (!callbacks || !callbacks->approve || !callbacks->approve(&package->release, replacing, callbacks->userdata)) {
        return XBDK_FIRMWARE_DECLINED;
    }

    char root[NXDK_SHARED_STORAGE_PATH_LENGTH];
    if (!nxGetSharedStoragePath(root)) {
        return XBDK_FIRMWARE_STORAGE_ERROR;
    }
    char directory[32];
    snprintf(directory, sizeof(directory), "%s" NXDK_DRIVER_DIRECTORY, root);
    if (!CreateDirectoryA(directory, NULL)) {
        const DWORD attributes = GetFileAttributesA(directory);
        if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY)) {
            return XBDK_FIRMWARE_STORAGE_ERROR;
        }
    }

    DriverFirmwareResult result = stage_release(package, directory, callbacks);
    if (result == XBDK_FIRMWARE_OK && !firmware_progress(callbacks, XBDK_FIRMWARE_INSTALLING, 0, 0)) {
        result = XBDK_FIRMWARE_CANCELLED;
    }
    for (size_t i = 0; i < package->image_count; ++i) {
        char temporary[MAX_PATH], destination[MAX_PATH];
        const char *filename = package->images[i].filename;
        snprintf(destination, sizeof(destination), "%s\\%s", directory, filename);
        snprintf(temporary, sizeof(temporary), "%s\\%s.tmp", directory, filename);
        if (result == XBDK_FIRMWARE_OK && !replace_image(temporary, destination)) {
            result = XBDK_FIRMWARE_STORAGE_ERROR;
        }
        DeleteFileA(temporary);
    }
    return result;
}

DriverFirmwareResult driver_firmware_prepare(DriverFirmwareTarget target, const DriverFirmwareCallbacks *callbacks)
{
    const FirmwarePackage *package = package_for(target);
    if (!package) {
        return XBDK_FIRMWARE_INVALID_TARGET;
    }
    if (InterlockedCompareExchange(&installing, 1, 0)) {
        return XBDK_FIRMWARE_BUSY;
    }
    const DriverFirmwareResult result = provision(package, callbacks);
    InterlockedExchange(&installing, 0);
    return result;
}
