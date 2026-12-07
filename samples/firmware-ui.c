// SPDX-License-Identifier: GPL-3.0-or-later
#include "firmware-ui.h"
#include <nxdk/net.h>
#include <pbkit/pbkit.h>
#include <windows.h>

static DriverFirmwareTarget target;
static HANDLE job;
static bool current;
static bool replug;
static int result = -1;
static volatile LONG stage;
static volatile LONG received_bytes;
static volatile LONG total_bytes;
static volatile LONG cancel;

void firmwareUiInit(DriverFirmwareTarget driver)
{
    target = driver;
    current = driver_firmware_is_current(target);
}

bool firmwareUiNeedsDownload(void)
{
    return !current;
}

static bool approved(const DriverFirmwareRelease *release, bool replacing, void *userdata)
{
    (void)release;
    (void)replacing;
    (void)userdata;
    // The sample starts the worker after the player accepts the download.
    return !InterlockedCompareExchange(&cancel, 0, 0);
}

static bool update_progress(DriverFirmwareStage step, size_t received, size_t total, void *userdata)
{
    (void)userdata;
    InterlockedExchange(&received_bytes, (LONG)received);
    InterlockedExchange(&total_bytes, (LONG)total);
    InterlockedExchange(&stage, step);
    return !InterlockedCompareExchange(&cancel, 0, 0);
}

static DWORD WINAPI download_firmware(LPVOID userdata)
{
    (void)userdata;
    static bool network_attempted;
    static int network_result;
    if (!network_attempted) {
        network_attempted = true;
        network_result = nxNetInit(NULL);
    }
    if (network_result) {
        if (network_result == -2) {
            // The interface is up and DHCP is still running.
            network_result = 0;
        }
        return XBDK_FIRMWARE_NETWORK_ERROR;
    }
    const DriverFirmwareCallbacks callbacks = {.approve = approved, .progress = update_progress};
    return driver_firmware_prepare(target, &callbacks);
}

void firmwareUiStart(void)
{
    if (!job) {
        InterlockedExchange(&cancel, 0);
        InterlockedExchange(&stage, XBDK_FIRMWARE_CONNECTING);
        job = CreateThread(NULL, 0, download_firmware, NULL, 0, NULL);
        if (!job) {
            result = XBDK_FIRMWARE_NO_MEMORY;
        }
    }
}

bool firmwareUiPoll(void)
{
    if (job && WaitForSingleObject(job, 0) == WAIT_OBJECT_0) {
        DWORD exit_code;
        result = GetExitCodeThread(job, &exit_code) ? (int)exit_code : XBDK_FIRMWARE_NETWORK_ERROR;
        CloseHandle(job);
        job = NULL;
        if (result == XBDK_FIRMWARE_OK) {
            current = true;
            return true;
        }
    }
    return false;
}

void firmwareUiRequireReplug(bool required)
{
    replug = required;
}

int firmwareUiDraw(bool offer, const char *prompt, int row, int margin)
{
    if (job) {
        static const char *const stages[] = {
            [XBDK_FIRMWARE_CONNECTING] = "Connecting to firmware source",
            [XBDK_FIRMWARE_DOWNLOADING] = "Downloading firmware",
            [XBDK_FIRMWARE_VERIFYING] = "Verifying download",
            [XBDK_FIRMWARE_EXTRACTING] = "Extracting firmware",
            [XBDK_FIRMWARE_INSTALLING] = "Saving firmware on E drive",
        };
        const LONG step = InterlockedCompareExchange(&stage, 0, 0);
        const LONG total = InterlockedCompareExchange(&total_bytes, 0, 0);
        if (step == XBDK_FIRMWARE_DOWNLOADING && total) {
            const LONG received = InterlockedCompareExchange(&received_bytes, 0, 0);
            pb_printat(row, margin, "%s  %ld%%", stages[step], 100L * received / total);
        } else {
            pb_printat(row, margin, "%s", stages[step]);
        }
        return 1;
    } else if (offer) {
        const DriverFirmwareRelease *release = driver_firmware_release(target);
        if (target == XBDK_FIRMWARE_XBOX_WIRELESS) {
            pb_printat(row, margin, "%s %s", prompt, release->version);
            // Keep the Microsoft terms URL inside the overscan-safe width.
            pb_printat(row + 1, margin, "microsoft.com/en-us/legal/terms-of-use");
        } else {
            pb_printat(row, margin, "%s", prompt);
            pb_printat(row + 1, margin, "linux-firmware  %.29s", release->version);
        }
        if (result == XBDK_FIRMWARE_TLS_ERROR) {
            pb_printat(row + 2, margin, "Secure connection failed. Check Xbox clock");
        } else if (result > XBDK_FIRMWARE_OK) {
            pb_printat(row + 2, margin, "Download failed (%d). Try again", result);
        }
        return result > XBDK_FIRMWARE_OK ? 3 : 2;
    } else if (result == XBDK_FIRMWARE_OK) {
        pb_printat(row, margin, replug ? "Firmware saved. Replug the USB adapter" : "Firmware saved in E:\\xbdk\\drivers");
        return 1;
    }
    return 0;
}

void firmwareUiStop(void)
{
    if (job) {
        InterlockedExchange(&cancel, 1);
        WaitForSingleObject(job, INFINITE);
        CloseHandle(job);
        job = NULL;
    }
}
