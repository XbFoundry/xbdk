// SPDX-License-Identifier: MIT
#ifndef NXDK_CA_CERTIFICATES_UPDATE_H
#define NXDK_CA_CERTIFICATES_UPDATE_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum NxCaCertificatesResult {
    NX_CA_CERTIFICATES_UNAVAILABLE,  // No usable shared bundle could be opened or installed.
    NX_CA_CERTIFICATES_CURRENT,      // The installed bundle matches the upstream digest.
    NX_CA_CERTIFICATES_UPDATED,      // Installed the latest verified bundle.
    NX_CA_CERTIFICATES_BOOTSTRAPPED, // Installed the SDK's dated bundle for offline use.
    NX_CA_CERTIFICATES_CACHED,       // A previously installed bundle is available, but refresh failed.
} NxCaCertificatesResult;

// Call on the title thread during startup before TLS workers. Configure lwIP
// and entropy first to enable online refresh. Returns after the update attempt.
NxCaCertificatesResult nxInitCaCertificates(void);

#ifdef __cplusplus
}
#endif

#endif
