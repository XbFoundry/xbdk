// SPDX-License-Identifier: MIT
#include "storage.h"
#include "mount.h"

#include <string.h>
#include <windef.h>
#include <xboxkrnl/xboxkrnl.h>

static const char shared_directory[] = "\\Device\\Harddisk0\\Partition1\\xbdk";
static char drive;

static bool matches_shared_directory(char letter, ANSI_STRING *directory)
{
    char path[] = "\\??\\Q:";
    path[4] = letter;
    ANSI_STRING name;
    OBJECT_ATTRIBUTES attributes;
    HANDLE link;
    RtlInitAnsiString(&name, path);
    InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, NULL, NULL);
    if (!NT_SUCCESS(NtOpenSymbolicLinkObject(&link, &attributes))) {
        return false;
    }

    char buffer[sizeof(shared_directory)];
    ANSI_STRING target = {.MaximumLength = sizeof(buffer), .Buffer = buffer};
    const NTSTATUS status = NtQuerySymbolicLinkObject(link, &target, NULL);
    NtClose(link);
    return NT_SUCCESS(status) && RtlEqualString(&target, directory, TRUE);
}

bool nxGetSharedStoragePath(char path[NXDK_SHARED_STORAGE_PATH_LENGTH])
{
    if (!path) {
        return false;
    }
    if (!drive) {
        ANSI_STRING name;
        OBJECT_ATTRIBUTES attributes;
        IO_STATUS_BLOCK io;
        HANDLE directory;
        RtlInitAnsiString(&name, shared_directory);
        InitializeObjectAttributes(&attributes, &name, OBJ_CASE_INSENSITIVE, NULL, NULL);
        const NTSTATUS status = NtCreateFile(&directory, FILE_LIST_DIRECTORY | SYNCHRONIZE, &attributes,
                                             &io, NULL, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                             FILE_OPEN_IF, FILE_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT);
        if (!NT_SUCCESS(status)) {
            return false;
        }
        NtClose(directory);

        for (char candidate = 'Q'; candidate <= 'W'; ++candidate) {
            if (matches_shared_directory(candidate, &name) ||
                (!nxIsDriveMounted(candidate) && nxMountDrive(candidate, shared_directory))) {
                drive = candidate;
                break;
            }
        }
        if (!drive) {
            return false;
        }
    }

    memcpy(path, " :\\", NXDK_SHARED_STORAGE_PATH_LENGTH);
    path[0] = drive;
    return true;
}

FILE *nxOpenDriverFile(const char *name)
{
    if (!name || !name[0] || strpbrk(name, "\\/:") || strlen(name) > 42) {
        return NULL;
    }

    char path[MAX_PATH];
    char root[NXDK_SHARED_STORAGE_PATH_LENGTH];
    if (nxGetSharedStoragePath(root)) {
        snprintf(path, sizeof(path), "%s" NXDK_DRIVER_DIRECTORY "\\%s", root, name);
        FILE *file = fopen(path, "rb");
        if (file) {
            return file;
        }
    }

    snprintf(path, sizeof(path), "D:\\%s", name);
    return fopen(path, "rb");
}

FILE *nxOpenXboxWirelessFirmware(void)
{
    FILE *file = nxOpenDriverFile(NXDK_XBOX_WIRELESS_FIRMWARE);
    return file ? file : nxOpenDriverFile("xone_dongle_02fe.bin");
}
