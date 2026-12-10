// SPDX-License-Identifier: MIT
#include <nxdk/ca-certificates-update.h>

int main()
{
    return nxInitCaCertificates() == NX_CA_CERTIFICATES_UNAVAILABLE;
}
