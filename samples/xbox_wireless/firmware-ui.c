// SPDX-License-Identifier: GPL-3.0-or-later
#include "firmware-ui.h"
#include "../gamepads.h"

#include <nxdk/net.h>
#include <pbkit/pbkit.h>
#include <windows.h>
#include <xbox-wireless-firmware.h>

static HANDLE job;
static bool current;
static bool previous_button;
static bool replug;
static int result = -1;
static volatile LONG stage;
static volatile LONG received_bytes;
static volatile LONG total_bytes;
static volatile LONG cancel;

void firmwareUiInit(void)
{
    current = xbox_wireless_firmware_is_current();
}

static bool approved(const XboxWirelessFirmwareRelease *release, bool replacing, void *userdata)
{
    (void)release;
    (void)replacing;
    (void)userdata;
    // The UI starts the worker after the player presses Y on the download prompt.
    return !InterlockedCompareExchange(&cancel, 0, 0);
}

static bool update_progress(XboxWirelessFirmwareStage step, size_t received, size_t total, void *userdata)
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
        return XBOX_FIRMWARE_NETWORK_ERROR;
    }
    const XboxWirelessFirmwareCallbacks callbacks = {.approve = approved, .progress = update_progress};
    return xbox_wireless_firmware_prepare(&callbacks);
}

static bool offer_download(XboxWirelessStatus status)
{
    return status == XBOX_WIRELESS_FIRMWARE_REQUIRED || (status == XBOX_WIRELESS_READY && !current);
}

void firmwareUiPoll(XboxWirelessStatus status)
{
    if (job && WaitForSingleObject(job, 0) == WAIT_OBJECT_0) {
        DWORD exit_code;
        result = GetExitCodeThread(job, &exit_code) ? (int)exit_code : XBOX_FIRMWARE_NETWORK_ERROR;
        CloseHandle(job);
        job = NULL;
        if (result == XBOX_FIRMWARE_OK) {
            current = true;
            replug = !xbox_wireless_retry_firmware() && status == XBOX_WIRELESS_READY;
        }
    }

    const SampleGamepads *gamepads = sampleGamepads();
    bool pressed = false;
    for (size_t i = 0; i < gamepads->count; ++i) {
        pressed |= SDL_GetGamepadButton(gamepads->pads[i], SDL_GAMEPAD_BUTTON_NORTH);
    }
    if (pressed && !previous_button && !job && offer_download(status)) {
        InterlockedExchange(&stage, XBOX_FIRMWARE_CONNECTING);
        job = CreateThread(NULL, 0, download_firmware, NULL, 0, NULL);
        if (!job) {
            result = XBOX_FIRMWARE_NO_MEMORY;
        }
    }
    previous_button = pressed;
}

int firmwareUiDraw(XboxWirelessStatus status, int row, int margin)
{
    if (job) {
        static const char *const stages[] = {
            [XBOX_FIRMWARE_CONNECTING] = "Connecting to Microsoft",
            [XBOX_FIRMWARE_DOWNLOADING] = "Downloading firmware",
            [XBOX_FIRMWARE_VERIFYING] = "Verifying archive",
            [XBOX_FIRMWARE_EXTRACTING] = "Extracting firmware",
            [XBOX_FIRMWARE_INSTALLING] = "Saving firmware on E drive",
        };
        const LONG step = InterlockedCompareExchange(&stage, 0, 0);
        const LONG total = InterlockedCompareExchange(&total_bytes, 0, 0);
        if (step == XBOX_FIRMWARE_DOWNLOADING && total) {
            const LONG received = InterlockedCompareExchange(&received_bytes, 0, 0);
            pb_printat(row, margin, "%s  %ld%%", stages[step], 100L * received / total);
        } else {
            pb_printat(row, margin, "%s", stages[step]);
        }
        return 1;
    } else if (offer_download(status)) {
        const XboxWirelessFirmwareRelease *release = xbox_wireless_firmware_release();
        pb_printat(row, margin, "Y Downloads Microsoft driver %s", release->version);
        pb_printat(row + 1, margin, "microsoft.com/en-us/legal/terms-of-use");
        if (result == XBOX_FIRMWARE_TLS_ERROR) {
            pb_printat(row + 2, margin, "Secure connection failed. Check Xbox clock");
        } else if (result > XBOX_FIRMWARE_OK) {
            pb_printat(row + 2, margin, "Download failed (%d). Press Y to retry", result);
        }
        return result > XBOX_FIRMWARE_OK ? 3 : 2;
    } else if (result == XBOX_FIRMWARE_OK) {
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
