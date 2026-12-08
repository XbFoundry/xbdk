// SPDX-License-Identifier: MIT
#ifndef XBDK_TEST_WINDOWS_H
#define XBDK_TEST_WINDOWS_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

typedef FILE *HANDLE;
typedef uint32_t DWORD;
typedef int64_t LONGLONG;
typedef struct {
    LONGLONG QuadPart;
} LARGE_INTEGER;

#define INVALID_HANDLE_VALUE NULL
#define INVALID_FILE_ATTRIBUTES UINT32_MAX

enum {
    GENERIC_READ = 1,
    GENERIC_WRITE = 2,
    FILE_SHARE_READ = 4,
    OPEN_EXISTING = 3,
    CREATE_ALWAYS = 2,
    FILE_ATTRIBUTE_DIRECTORY = 16,
    FILE_ATTRIBUTE_NORMAL = 128,
};

DWORD GetFileAttributesA(const char *path);
bool CreateDirectoryA(const char *path, void *security);
HANDLE CreateFileA(const char *path, DWORD access, DWORD share, void *security, DWORD disposition, DWORD flags, HANDLE template_file);
bool GetFileSizeEx(HANDLE file, LARGE_INTEGER *length);
bool ReadFile(HANDLE file, void *data, DWORD size, DWORD *read, void *overlapped);
bool WriteFile(HANDLE file, const void *data, DWORD size, DWORD *written, void *overlapped);
bool CloseHandle(HANDLE file);

#endif
