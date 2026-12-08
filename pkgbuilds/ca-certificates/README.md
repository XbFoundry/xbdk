# CA certificates

Install `ca-certificates` with `xbdk-pacman`. The package contains the dated
[curl CA Extract](https://curl.se/docs/caextract.html) conversion of Mozilla's
server-authentication roots, licensed under MPL 2.0. This PEM format carries
the roots. Browser-specific additional constraints described by CA Extract
are outside this format.

## Deploy with the title

Copy the package's PEM and license into the same directory as the title's XBE
before making the XISO, ZIP, or dashboard install.

```sh
cp "$(nxdk-pkg-config --variable=bundle ca-certificates)" "$staging_dir/cacert.pem"
cp "$(nxdk-pkg-config --variable=license ca-certificates)" "$staging_dir/ca-certificates-MPL-2.0.txt"
```

XBDK mounts the running XBE's directory as `D:\` when the title links the
SDK's automatic mount support. Makefile projects get this by default.
CMake projects should link `XBDK::AutomountD`. On Xbox, libcurl uses
`D:\cacert.pem` as its compiled-in CA file. The SDK leaves the copy in each
title's deployment so a disc and a dashboard-installed application work the
same way. The build sysroot is only the source for that copy.

## Use directly with OpenSSL

Install `openssl` and `ca-certificates` and use both pkg-config modules.
Load the bundle before creating the connection, check all return values, and
report OpenSSL's error queue if loading or the handshake fails.

```c
#include <nxdk/ca-certificates.h>
#include <openssl/ssl.h>

/* ctx was created with TLS_client_method(). */
if (SSL_CTX_load_verify_file(ctx, XBDK_CA_CERTIFICATES_FILE) != 1)
    return false;
SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, NULL);

/* ssl was created from ctx. Configure SNI and the expected DNS name. */
if (SSL_set_tlsext_host_name(ssl, host) != 1 ||
    X509_VERIFY_PARAM_set1_host(SSL_get0_param(ssl), host, 0) != 1)
    return false;
```

For IP literals, use `X509_VERIFY_PARAM_set1_ip_asc()` on the connection's
verification parameters and omit SNI. This loads the same trust file as
driver-firmware. Use the Xbox's correct UTC wall clock so OpenSSL can enforce
certificate validity dates. Set it through the dashboard on hardware and
initialize the emulated RTC from the host in xemu.

## Update the roots

For an SDK update, choose a new dated CA Extract entry, confirm the published
SHA-256, and update the version and checksum in the recipe. Users update with
`xbdk-pacman -Syu`, restage the PEM, and redistribute or replace the deployed
`cacert.pem` together with its license. The static libraries can keep using the
updated file at the same path. A read-only disc needs a rebuilt image.
