// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef XBOX_WIRELESS_SAMPLE_FIRMWARE_UI_H
#define XBOX_WIRELESS_SAMPLE_FIRMWARE_UI_H

#include <xbox-wireless.h>

void firmwareUiInit(void);
void firmwareUiPoll(XboxWirelessStatus status);
// Draw up to three rows starting at row and return the number used.
int firmwareUiDraw(XboxWirelessStatus status, int row, int margin);
void firmwareUiStop(void);

#endif
