// SPDX-License-Identifier: MIT
#ifndef NXDK_CA_CERTIFICATES_H
#define NXDK_CA_CERTIFICATES_H

#include <nxdk/storage.h>
#include <string.h>

#define XBDK_CA_CERTIFICATES_RELATIVE_PATH "certs\\cacert.pem"
#define XBDK_CA_CERTIFICATES_PATH_LENGTH \
    (NXDK_SHARED_STORAGE_PATH_LENGTH - 1 + sizeof(XBDK_CA_CERTIFICATES_RELATIVE_PATH))

// Resolve the shared bundle at E:\xbdk\certs\cacert.pem through the SDK mount.
// Resolve the path during title startup before using shared storage from workers.
static inline bool nxGetCaCertificatesPath(char path[XBDK_CA_CERTIFICATES_PATH_LENGTH])
{
    if (!nxGetSharedStoragePath(path)) {
        return false;
    }
    memcpy(path + NXDK_SHARED_STORAGE_PATH_LENGTH - 1, XBDK_CA_CERTIFICATES_RELATIVE_PATH,
           sizeof(XBDK_CA_CERTIFICATES_RELATIVE_PATH));
    return true;
}

#endif
