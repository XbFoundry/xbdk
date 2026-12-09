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
fetching. The sample checks its entropy source through OpenSSL before starting
TLS. See the [jitterentropy documentation](../../pkgbuilds/jitterentropy/README.md)
for target-specific entropy validation.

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
