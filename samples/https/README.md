# Fetch publisher terms over HTTPS

From an activated XBDK SDK, install the dependencies and build the sample.

```sh
xbdk-pacman -Syu ca-certificates-update libcurl driver-firmware jitterentropy sdl
make -C samples/https
```

The Makefile uses `NXDK_PACKAGES` to obtain include flags and link the static
archives. For the reusable [fetch code](fetch.c), the relevant flags come from
`nxdk-pkg-config --cflags --libs libcurl`. The sample also links the firmware
release table, the example entropy callback, and SDL gamepad input.

Load the resulting ISO in xemu or deploy the contents of `samples/https/bin`
together to the Xbox. The sample calls
[`nxInitCaCertificates()`](../../pkgbuilds/ca-certificates-update/README.md)
at startup to install or refresh the shared bundle at `E:\xbdk\certs`.
Enable networking and set the Xbox clock to the current date and time before
fetching. The
sample checks its entropy source through OpenSSL before starting TLS. See the
[jitterentropy documentation](../../pkgbuilds/jitterentropy/README.md) for
target-specific entropy validation.

The sample fetches both `DriverFirmwareRelease.terms_url` values and displays
the byte count and a preview. Press **B** to cancel. The request code limits
connection setup to 10 seconds, the full transfer to 30 seconds, redirects
to five HTTPS hops, and the response body to 512 KiB at the call site. It
enforces the body bound even for chunked responses or when the server omits
the length. It only exposes the response after a successful, nonempty HTTP
200. The request loop polls in intervals of up to 100 milliseconds so the UI
can cancel while the network is idle. A title can run `fetch_text()` on a
worker and have the cancellation callback read an atomic flag owned by the UI.

The current release table points to these documents.

- [Microsoft terms of use](https://www.microsoft.com/en-us/legal/terms-of-use)
- [Realtek firmware license at linux-firmware tag 20260221](https://gitlab.com/kernel-firmware/linux-firmware/-/raw/20260221/LICENCE.rtlwifi_firmware.txt)

## Validation

The CA, libcurl, and driver-firmware recipes were built and staged with the
Xbox SDK under MSYS2. A CMake C++ consumer linked through
`xbdk_import_pkgconfig()` and found both trust assets through pkg-config.

On December 8, 2026, an Xbox probe using [fetch.c](fetch.c) ran in xemu 0.8.140
with user-mode networking, the host UTC clock, OpenSSL 4.1.0, and the sample's
jitterentropy source. The guest used the exact URLs returned by
`driver_firmware_release()` for the publisher requests.

For the shared-storage check, the same probe disc booted before and after a
separate installer disc copied the PEM to the virtual hard drive. The probe
disc carried no PEM. The installer reached the shared file through `Q:\`,
and the probe reserved `Q:\` to verify the same file was accessible through
`R:\`. The trusted, publisher, certificate rejection, HTTPS redirect, and
missing bundle cases were rerun with that layout.

| Guest check | Observed result |
| --- | --- |
| Trusted request to `https://example.com/` | HTTP 200, 577 bytes |
| Microsoft publisher terms | HTTP 200, 158,656 bytes |
| Realtek publisher terms | HTTP 200, 2,115 bytes |
| `https://self-signed.badssl.com/` | Certificate verification failed, self-signed certificate |
| `https://wrong.host.badssl.com/` | Certificate verification failed, hostname mismatch |
| HTTPS-to-HTTPS redirect through `httpbingo.org` | HTTP 200 after redirect |
| HTTPS-to-HTTP redirect through `httpbingo.org` | Redirect rejected |
| Body limit set to 15 bytes | Oversized response rejected |
| Host listener stalled the TLS handshake | Connection timed out after 10 seconds. With cancellation enabled, the request returned `CURLE_ABORTED_BY_CALLBACK` in 316 ms. |
| Console missing its CA bundle | `CURLE_SSL_CACERT_BADFILE` |

The driver-firmware OpenSSL downloader also fetched the pinned 199,891-byte
Microsoft CAB into memory. Its SHA-256 matched the release pin. The same
downloader returned `XBDK_FIRMWARE_TLS_ERROR` without the bundle.
The probe stopped after checking the downloaded bytes.

A host-side run of Sunshine-client's existing parser produced 71 Microsoft
paragraphs and seven Realtek paragraphs from the two publisher responses.
The runtime checks used xemu. Physical console and radio hardware were outside
the test setup.
