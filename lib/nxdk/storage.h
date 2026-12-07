// SPDX-License-Identifier: MIT
#ifndef NXDK_STORAGE_H
#define NXDK_STORAGE_H

#include <stdbool.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NXDK_SHARED_STORAGE_PATH_LENGTH 4
#define NXDK_DRIVER_DIRECTORY "drivers"
#define NXDK_BLUETOOTH_DIRECTORY "bluetooth"
#define NXDK_XBOX_WIRELESS_FIRMWARE "FW_ACC_00U.bin"
#define NXDK_RTL8761BU_FIRMWARE "rtl8761bu_fw.bin"
#define NXDK_RTL8761BU_CONFIG "rtl8761bu_config.bin"

// Create E:\xbdk if needed and return a DOS path (for example, Q:\) to it.
// The pathname is valid for the life of this title. Call during startup before
// using the shared directory from multiple threads.
bool nxGetSharedStoragePath(char path[NXDK_SHARED_STORAGE_PATH_LENGTH]);

// Open a driver file from E:\xbdk\drivers, with D:\ as the fallback.
FILE *nxOpenDriverFile(const char *name);

// Open the slim Xbox Wireless adapter firmware by its original CAB filename.
// Older titles and sample bundles used xone_dongle_02fe.bin.
FILE *nxOpenXboxWirelessFirmware(void);

#ifdef __cplusplus
}
#endif

#endif
