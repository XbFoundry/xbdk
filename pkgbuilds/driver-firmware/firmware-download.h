// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef XBDK_FIRMWARE_DOWNLOAD_H
#define XBDK_FIRMWARE_DOWNLOAD_H

#include "driver-firmware.h"
#include <stdint.h>

typedef struct FirmwareDownload {
    const char *host;
    const char *path;
    size_t size;
    size_t previous_bytes;
    size_t total_bytes;
} FirmwareDownload;

bool firmware_progress(const DriverFirmwareCallbacks *callbacks, DriverFirmwareStage stage,
                       size_t received, size_t total);
DriverFirmwareResult firmware_download(const FirmwareDownload *download, uint8_t *body,
                                       const DriverFirmwareCallbacks *callbacks);

#endif
