// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef XBDK_SAMPLE_FIRMWARE_UI_H
#define XBDK_SAMPLE_FIRMWARE_UI_H

#include <driver-firmware.h>

void firmwareUiInit(DriverFirmwareTarget target);
bool firmwareUiNeedsDownload(void);
void firmwareUiStart(void);
// Returns true when the running job successfully installed firmware.
bool firmwareUiPoll(void);
void firmwareUiRequireReplug(bool required);
// Draw up to three rows starting at row and return the number used.
int firmwareUiDraw(bool offer, const char *prompt, int row, int margin);
void firmwareUiStop(void);

#endif
