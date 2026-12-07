// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef XBDK_XBOX_WIRELESS_FIRMWARE_H
#define XBDK_XBOX_WIRELESS_FIRMWARE_H

#include <driver-firmware.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef DriverFirmwareRelease XboxWirelessFirmwareRelease;

typedef enum XboxWirelessFirmwareStage {
    XBOX_FIRMWARE_CONNECTING = XBDK_FIRMWARE_CONNECTING,
    XBOX_FIRMWARE_DOWNLOADING = XBDK_FIRMWARE_DOWNLOADING,
    XBOX_FIRMWARE_VERIFYING = XBDK_FIRMWARE_VERIFYING,
    XBOX_FIRMWARE_EXTRACTING = XBDK_FIRMWARE_EXTRACTING,
    XBOX_FIRMWARE_INSTALLING = XBDK_FIRMWARE_INSTALLING,
} XboxWirelessFirmwareStage;

typedef enum XboxWirelessFirmwareResult {
    XBOX_FIRMWARE_OK = XBDK_FIRMWARE_OK,
    XBOX_FIRMWARE_BUSY = XBDK_FIRMWARE_BUSY,
    XBOX_FIRMWARE_DECLINED = XBDK_FIRMWARE_DECLINED,
    XBOX_FIRMWARE_CANCELLED = XBDK_FIRMWARE_CANCELLED,
    XBOX_FIRMWARE_NETWORK_ERROR = XBDK_FIRMWARE_NETWORK_ERROR,
    XBOX_FIRMWARE_TLS_ERROR = XBDK_FIRMWARE_TLS_ERROR,
    XBOX_FIRMWARE_VERIFY_ERROR = XBDK_FIRMWARE_VERIFY_ERROR,
    XBOX_FIRMWARE_EXTRACT_ERROR = XBDK_FIRMWARE_EXTRACT_ERROR,
    XBOX_FIRMWARE_STORAGE_ERROR = XBDK_FIRMWARE_STORAGE_ERROR,
    XBOX_FIRMWARE_NO_MEMORY = XBDK_FIRMWARE_NO_MEMORY,
} XboxWirelessFirmwareResult;

typedef struct XboxWirelessFirmwareCallbacks {
    // Called before connecting if a download is required. Return true to proceed.
    bool (*approve)(const XboxWirelessFirmwareRelease *release, bool replacing, void *userdata);
    // For the download stage, received and total are CAB bytes. Return false to cancel.
    bool (*progress)(XboxWirelessFirmwareStage stage, size_t received, size_t total, void *userdata);
    void *userdata;
} XboxWirelessFirmwareCallbacks;

const XboxWirelessFirmwareRelease *xbox_wireless_firmware_release(void);
// Checks locally without contacting Microsoft. Call on the title thread once
// before using the downloader on a worker to mount the shared directory.
bool xbox_wireless_firmware_is_current(void);

// Blocking operation for a worker thread. The title owns lwIP and the entropy
// source, and must initialize them before approving a download. Callbacks run on
// the calling thread. A NULL approval callback leaves a required download pending.
// The SDK pins one tested release. A title built against a newer pin can update
// the cached image after approval. The loaded radio uses the new file at next start.
XboxWirelessFirmwareResult xbox_wireless_firmware_prepare(const XboxWirelessFirmwareCallbacks *callbacks);

#ifdef __cplusplus
}
#endif

#endif
