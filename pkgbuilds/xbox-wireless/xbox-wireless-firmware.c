// SPDX-License-Identifier: GPL-3.0-or-later
#include "xbox-wireless-firmware.h"

const XboxWirelessFirmwareRelease *xbox_wireless_firmware_release(void)
{
    return driver_firmware_release(XBDK_FIRMWARE_XBOX_WIRELESS);
}

bool xbox_wireless_firmware_is_current(void)
{
    return driver_firmware_is_current(XBDK_FIRMWARE_XBOX_WIRELESS);
}

static bool approve(const DriverFirmwareRelease *release, bool replacing, void *userdata)
{
    const XboxWirelessFirmwareCallbacks *callbacks = userdata;
    return callbacks->approve && callbacks->approve(release, replacing, callbacks->userdata);
}

static bool progress(DriverFirmwareStage stage, size_t received, size_t total, void *userdata)
{
    const XboxWirelessFirmwareCallbacks *callbacks = userdata;
    return !callbacks->progress || callbacks->progress((XboxWirelessFirmwareStage)stage, received, total, callbacks->userdata);
}

XboxWirelessFirmwareResult xbox_wireless_firmware_prepare(const XboxWirelessFirmwareCallbacks *callbacks)
{
    const DriverFirmwareCallbacks shared = {.approve = approve, .progress = progress, .userdata = (void *)callbacks};
    return (XboxWirelessFirmwareResult)driver_firmware_prepare(XBDK_FIRMWARE_XBOX_WIRELESS, callbacks ? &shared : NULL);
}
