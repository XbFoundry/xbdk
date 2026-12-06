// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef XBDK_FIRMWARE_DOWNLOAD_H
#define XBDK_FIRMWARE_DOWNLOAD_H

#include "xbox-wireless-firmware.h"
#include <stdint.h>

#define FIRMWARE_HOST "catalog.s.download.windowsupdate.com"
#define FIRMWARE_PATH "/c/msdownload/update/driver/drvs/2017/07/1cd6a87c-623f-4407-a52d-c31be49e925c_e19f60808bdcbfbd3c3df6be3e71ffc52e43261e.cab"

enum { FIRMWARE_CAB_SIZE = 199891,
       FIRMWARE_IMAGE_SIZE = 70620 };

bool firmware_progress(const XboxWirelessFirmwareCallbacks *callbacks, XboxWirelessFirmwareStage stage,
                       size_t received, size_t total);
XboxWirelessFirmwareResult firmware_download(uint8_t *archive, const XboxWirelessFirmwareCallbacks *callbacks);

#endif
