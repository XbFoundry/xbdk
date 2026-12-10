# libcurl

Install `libcurl` with `xbdk-pacman`. The Xbox build is a static HTTP/1.1
library with OpenSSL, lwIP, and asynchronous IPv4 DNS. It uses curl's own
OpenSSL BIO and needs no Winsock implementation. Cookies, proxies, content
compression, multipart forms, and other transfer protocols are disabled.
Socketpair-based `curl_multi_wakeup()` is unavailable on this port.

Use `NXDK_PACKAGES = libcurl` in XBDK Makefiles or
`nxdk-pkg-config --cflags --libs libcurl` with other build systems. In CMake
with the XBDK toolchain, use `xbdk_import_pkgconfig(MyApp::Curl libcurl)`.
The metadata supplies `CURL_STATICLIB` and the static link dependencies.

Initialize lwIP and register an [OpenSSL entropy source](../openssl/README.md)
before HTTPS, then call `curl_global_init()` on the title thread before starting
workers. This also resolves the shared trust path.
Give each worker its own easy handle and call `curl_global_cleanup()` after all
curl users have finished. Install the
[shared CA bundle and license](../ca-certificates/README.md) once per console
at `E:\xbdk\certs` for verified connections that use the default trust store.
A missing or unreadable bundle causes `CURLE_SSL_CACERT_BADFILE`. A rejected
certificate chain or hostname causes `CURLE_PEER_FAILED_VERIFICATION`. The
`CURLOPT_ERRORBUFFER` text gives the reason. A caller can select a different
trust source with the standard libcurl CA options.

The [HTTPS sample](../../samples/https/README.md) shows the package install,
deployment and a bounded, cancellable text request.
