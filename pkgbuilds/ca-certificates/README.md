# CA certificates

Install `ca-certificates` with `xbdk-pacman`. The package contains the dated
[curl CA Extract](https://curl.se/docs/caextract.html) conversion of Mozilla's
server-authentication roots, licensed under MPL 2.0. This PEM format carries
the roots. Browser-specific additional constraints described by CA Extract
are outside this format.

## Install once on the console

Create `E:\xbdk\certs` on the Xbox hard drive, alongside `E:\xbdk\bluetooth`
and `E:\xbdk\drivers`. Copy the following two SDK package files into that
directory using your dashboard's file manager or FTP server. For xemu, use
the virtual hard drive that will also be used to launch the titles.

```sh
nxdk-pkg-config --variable=bundle ca-certificates        # Upload as cacert.pem
nxdk-pkg-config --variable=license_file ca-certificates  # Upload as MPL-2.0.txt
```

Installing the SDK package on a build host supplies the two files for this
transfer. Each console keeps one bundle that disc and dashboard-installed
titles can share. The console owner controls updates to that bundle.

At runtime, XBDK resolves `E:\xbdk` through the same shared mount used by
Bluetooth and driver firmware. The process may see a path such as
`Q:\certs\cacert.pem` to the same file. Call `curl_global_init()` on the title
thread during startup to resolve the shared path before starting workers.
The OpenSSL backend loads the file for verified connections when the caller
supplies no CA options.

## Use directly with OpenSSL

Install `openssl` and `ca-certificates` and use both pkg-config modules.
Resolve the shared path on the title thread during startup. Load the bundle
before creating the connection, check all return values, and report
OpenSSL's error queue if loading or the handshake fails.

```c
#include <nxdk/ca-certificates.h>
#include <openssl/ssl.h>

/* ctx was created with TLS_client_method(). */
char ca_file[XBDK_CA_CERTIFICATES_PATH_LENGTH];
if (!nxGetCaCertificatesPath(ca_file) ||
    SSL_CTX_load_verify_file(ctx, ca_file) != 1)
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
`xbdk-pacman -Syu` on the build host and replace the shared files on the
console. Restart titles so their next verified connection loads the new
bundle. This update works for existing titles and read-only discs.
