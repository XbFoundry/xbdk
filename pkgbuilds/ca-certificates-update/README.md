# Initialize the shared CA certificates

Install `ca-certificates-update` with `xbdk-pacman`. Add
`ca-certificates-update` to `NXDK_PACKAGES` in a Makefile project or import
the matching pkg-config module with `xbdk_import_pkgconfig()` in CMake. Other
build systems can use `nxdk-pkg-config --cflags --libs ca-certificates-update`.

After configuring the title's [network](../lwip/README.md) and
[entropy source](../openssl/README.md), call the initializer on the title
thread before starting TLS workers.

```c
#include <nxdk/ca-certificates-update.h>

NxCaCertificatesResult trust = nxInitCaCertificates();
```

The initializer checks the current Mozilla CA bundle directly with
[curl CA Extract](https://curl.se/docs/caextract.html). It verifies TLS and the
hostname on every request and compares the published SHA-256 with the installed
file. When an update is needed, it verifies the new PEM and replaces the
shared file only after the staged write succeeds. The same call installs
`cacert.pem` and the MPL license at `E:\xbdk\certs` on a fresh console.

The first online install uses the pinned roots embedded in the initializer.
When a console is offline or the first download fails, those roots are
installed locally. For subsequent refreshes, the initializer authenticates
the server using the current shared file and keeps that file when a refresh
fails. If the shared roots can no longer verify the server with the correct
console clock, [manual installation](../ca-certificates/README.md#manual-installation)
can restore a current bundle.

The call is synchronous and bounds each network request to six seconds. It
also works before network setup for an offline install. The return value
indicates whether the bundle is current, updated, installed from the SDK,
cached after a failed refresh, or unavailable. Only titles linked with the
initializer carry the seed. Every title that uses the shared trust store
can use the resulting bundle regardless of its build SDK version.
