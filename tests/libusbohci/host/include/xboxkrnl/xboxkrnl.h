// SPDX-License-Identifier: MIT
#ifndef XBDK_TEST_XBOXKRNL_H
#define XBDK_TEST_XBOXKRNL_H

#include <windows.h>

typedef int IO_STATUS_BLOCK;
#define NT_SUCCESS(status) ((status) >= 0)

int NtFlushBuffersFile(HANDLE file, IO_STATUS_BLOCK *status);

#endif
