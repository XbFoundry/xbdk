// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef XBDK_DRIVER_FIRMWARE_H
#define XBDK_DRIVER_FIRMWARE_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum DriverFirmwareTarget {
    XBDK_FIRMWARE_XBOX_WIRELESS,
    XBDK_FIRMWARE_RTL8761BU,
} DriverFirmwareTarget;

// Retain the struct tag used by the Xbox Wireless compatibility API.
typedef struct XboxWirelessFirmwareRelease {
    const char *version;
    const char *url;
    const char *terms_url;
    const char *filename;
} DriverFirmwareRelease;

typedef enum DriverFirmwareStage {
    XBDK_FIRMWARE_CONNECTING,
    XBDK_FIRMWARE_DOWNLOADING,
    XBDK_FIRMWARE_VERIFYING,
    XBDK_FIRMWARE_EXTRACTING,
    XBDK_FIRMWARE_INSTALLING,
} DriverFirmwareStage;

typedef enum DriverFirmwareResult {
    XBDK_FIRMWARE_OK,
    XBDK_FIRMWARE_BUSY,
    XBDK_FIRMWARE_DECLINED,
    XBDK_FIRMWARE_CANCELLED,
    XBDK_FIRMWARE_NETWORK_ERROR,
    XBDK_FIRMWARE_TLS_ERROR,
    XBDK_FIRMWARE_VERIFY_ERROR,
    XBDK_FIRMWARE_EXTRACT_ERROR,
    XBDK_FIRMWARE_STORAGE_ERROR,
    XBDK_FIRMWARE_NO_MEMORY,
    XBDK_FIRMWARE_INVALID_TARGET,
} DriverFirmwareResult;

typedef struct DriverFirmwareCallbacks {
    // Called before connecting when the pinned files are missing or out of date.
    bool (*approve)(const DriverFirmwareRelease *release, bool replacing, void *userdata);
    // Download progress counts bytes across all files. Return false to cancel.
    bool (*progress)(DriverFirmwareStage stage, size_t received, size_t total, void *userdata);
    void *userdata;
} DriverFirmwareCallbacks;

const DriverFirmwareRelease *driver_firmware_release(DriverFirmwareTarget target);
// Call on the title thread before starting a worker to mount shared storage.
bool driver_firmware_is_current(DriverFirmwareTarget target);
// Blocking operation. Initialize networking and entropy before calling it on
// a worker. Callbacks run on that worker. A missing approval callback declines
// downloads, and cached files can be used without networking or approval.
DriverFirmwareResult driver_firmware_prepare(DriverFirmwareTarget target, const DriverFirmwareCallbacks *callbacks);

#ifdef __cplusplus
}
#endif

#endif
