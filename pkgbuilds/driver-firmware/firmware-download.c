// SPDX-License-Identifier: GPL-3.0-or-later
#include "firmware-download.h"
#include "firmware-roots.h"

#include <errno.h>
#include <lwip/netdb.h>
#include <lwip/sockets.h>
#include <openssl/ssl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

enum { DOWNLOAD_TIMEOUT_MS = 60000,
       HEADER_LIMIT = 8192 };

typedef struct Transfer {
    int socket;
    DWORD started;
    const FirmwareDownload *download;
    const DriverFirmwareCallbacks *callbacks;
    DriverFirmwareStage stage;
    size_t received;
    bool cancelled;
} Transfer;

static bool report(Transfer *transfer)
{
    const bool downloading = transfer->stage == XBDK_FIRMWARE_DOWNLOADING;
    const size_t received = downloading ? transfer->download->previous_bytes + transfer->received : 0;
    const size_t total = downloading ? transfer->download->total_bytes : 0;
    if (!firmware_progress(transfer->callbacks, transfer->stage, received, total)) {
        transfer->cancelled = true;
        return false;
    }
    return GetTickCount() - transfer->started < DOWNLOAD_TIMEOUT_MS;
}

static bool wait_socket(Transfer *transfer, bool read)
{
    while (report(transfer)) {
        fd_set ready;
        FD_ZERO(&ready);
        FD_SET(transfer->socket, &ready);
        struct timeval timeout = {.tv_usec = 250000};
        const int result = lwip_select(transfer->socket + 1, read ? &ready : NULL, read ? NULL : &ready, NULL, &timeout);
        if (result != 0) {
            return result > 0;
        }
    }
    return false;
}

static bool connect_socket(Transfer *transfer)
{
    const struct addrinfo hints = {.ai_family = AF_INET, .ai_socktype = SOCK_STREAM};
    struct addrinfo *addresses;
    if (!report(transfer) || lwip_getaddrinfo(transfer->download->host, "443", &hints, &addresses)) {
        return false;
    }
    bool connected = false;
    for (const struct addrinfo *address = addresses; address && report(transfer); address = address->ai_next) {
        transfer->socket = lwip_socket(address->ai_family, address->ai_socktype, address->ai_protocol);
        if (transfer->socket < 0) {
            continue;
        }
        unsigned long nonblocking = 1;
        if (!lwip_ioctl(transfer->socket, FIONBIO, &nonblocking)) {
            if (!lwip_connect(transfer->socket, address->ai_addr, address->ai_addrlen)) {
                connected = true;
                break;
            }
            int error;
            socklen_t size = sizeof(error);
            if ((errno == EINPROGRESS || errno == EWOULDBLOCK) && wait_socket(transfer, false) &&
                !lwip_getsockopt(transfer->socket, SOL_SOCKET, SO_ERROR, &error, &size) && !error) {
                connected = true;
                break;
            }
        }
        lwip_close(transfer->socket);
        transfer->socket = -1;
    }
    lwip_freeaddrinfo(addresses);
    return connected;
}

static int socket_read(BIO *bio, char *data, int length)
{
    const Transfer *transfer = BIO_get_data(bio);
    BIO_clear_retry_flags(bio);
    const int count = (int)lwip_recv(transfer->socket, data, (size_t)length, 0);
    if (count < 0 && (errno == EWOULDBLOCK || errno == EAGAIN)) {
        BIO_set_retry_read(bio);
    }
    return count;
}

static int socket_write(BIO *bio, const char *data, int length)
{
    const Transfer *transfer = BIO_get_data(bio);
    BIO_clear_retry_flags(bio);
    const int count = (int)lwip_send(transfer->socket, data, (size_t)length, 0);
    if (count < 0 && (errno == EWOULDBLOCK || errno == EAGAIN)) {
        BIO_set_retry_write(bio);
    }
    return count;
}

static long socket_control(BIO *bio, int command, long arg, void *data)
{
    (void)bio;
    (void)arg;
    (void)data;
    return command == BIO_CTRL_FLUSH;
}

static bool add_trusted_root(SSL_CTX *context, const uint8_t *der, size_t length)
{
    X509 *root = d2i_X509(NULL, &der, (long)length);
    const bool added = root && X509_STORE_add_cert(SSL_CTX_get_cert_store(context), root);
    X509_free(root);
    return added;
}

static bool tls_retry(Transfer *transfer, SSL *ssl, int result)
{
    const int error = SSL_get_error(ssl, result);
    return (error == SSL_ERROR_WANT_READ || error == SSL_ERROR_WANT_WRITE) &&
           wait_socket(transfer, error == SSL_ERROR_WANT_READ);
}

static bool tls_request(Transfer *transfer, SSL *ssl)
{
    char request[512];
    const int length = snprintf(request, sizeof(request),
                                "GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: XBDK\r\n"
                                "Accept-Encoding: identity\r\nConnection: close\r\n\r\n",
                                transfer->download->path, transfer->download->host);
    if (length < 0 || (size_t)length >= sizeof(request)) {
        return false;
    }
    int result;
    while ((result = SSL_connect(ssl)) != 1) {
        if (!tls_retry(transfer, ssl, result)) {
            return false;
        }
    }

    size_t offset = 0;
    while (offset < (size_t)length) {
        result = SSL_write(ssl, request + offset, length - (int)offset);
        if (result > 0) {
            offset += (size_t)result;
        } else if (!tls_retry(transfer, ssl, result)) {
            return false;
        }
    }
    return true;
}

static int tls_read(Transfer *transfer, SSL *ssl, void *buffer, size_t size)
{
    int count;
    do {
        count = SSL_read(ssl, buffer, (int)size);
    } while (count <= 0 && tls_retry(transfer, ssl, count));
    return count;
}

static bool response_headers(char *headers, size_t size)
{
    if (strncmp(headers, "HTTP/1.1 200 ", 13) && strncmp(headers, "HTTP/1.0 200 ", 13)) {
        return false;
    }
    bool found_length = false;
    for (char *line = strstr(headers, "\r\n"); line && line[2]; line = strstr(line + 2, "\r\n")) {
        if (!_strnicmp(line + 2, "Transfer-Encoding:", 18)) {
            return false;
        }
        if (!_strnicmp(line + 2, "Content-Length:", 15)) {
            char *end;
            const unsigned long length = strtoul(line + 17, &end, 10);
            if (found_length || length != size || strncmp(end, "\r\n", 2)) {
                return false;
            }
            found_length = true;
        }
    }
    return found_length;
}

static bool read_body(Transfer *transfer, SSL *ssl, uint8_t *output)
{
    const size_t size = transfer->download->size;
    char *headers = malloc(HEADER_LIMIT + 1);
    if (!headers) {
        return false;
    }
    size_t length = 0;
    bool ok = false;
    while (length < HEADER_LIMIT && report(transfer)) {
        const int count = tls_read(transfer, ssl, headers + length, HEADER_LIMIT - length);
        if (count <= 0) {
            break;
        }
        length += (size_t)count;
        headers[length] = '\0';
        char *end = strstr(headers, "\r\n\r\n");
        if (end) {
            char *body = end + 4;
            const size_t initial = length - (size_t)(body - headers);
            end[2] = '\0';
            if (initial <= size && response_headers(headers, size)) {
                memcpy(output, body, initial);
                transfer->received = initial;
                ok = true;
            }
            break;
        }
    }
    free(headers);
    if (!ok) {
        return false;
    }

    while (transfer->received < size && report(transfer)) {
        const int count = tls_read(transfer, ssl, output + transfer->received, size - transfer->received);
        if (count <= 0) {
            return false;
        }
        transfer->received += (size_t)count;
    }
    return transfer->received == size && report(transfer);
}

DriverFirmwareResult firmware_download(const FirmwareDownload *download, uint8_t *body,
                                       const DriverFirmwareCallbacks *callbacks)
{
    Transfer transfer = {.socket = -1, .started = GetTickCount(), .download = download, .callbacks = callbacks, .stage = XBDK_FIRMWARE_CONNECTING};
    if (!connect_socket(&transfer)) {
        return transfer.cancelled ? XBDK_FIRMWARE_CANCELLED : XBDK_FIRMWARE_NETWORK_ERROR;
    }

    DriverFirmwareResult result = XBDK_FIRMWARE_TLS_ERROR;
    SSL_CTX *context = SSL_CTX_new(TLS_client_method());
    SSL *ssl = NULL;
    BIO_METHOD *method = NULL;
    if (context && SSL_CTX_set_min_proto_version(context, TLS1_2_VERSION) &&
        add_trusted_root(context, digicert_g2, sizeof(digicert_g2)) &&
        add_trusted_root(context, digicert_g3, sizeof(digicert_g3)) &&
        add_trusted_root(context, sectigo_r46, sizeof(sectigo_r46))) {
        SSL_CTX_set_verify(context, SSL_VERIFY_PEER, NULL);
        ssl = SSL_new(context);
        method = BIO_meth_new(BIO_TYPE_SOURCE_SINK | BIO_get_new_index(), "xbdk lwIP socket");
        if (ssl && method && SSL_set_tlsext_host_name(ssl, download->host) &&
            X509_VERIFY_PARAM_set1_host(SSL_get0_param(ssl), download->host, 0) &&
            BIO_meth_set_read(method, socket_read) && BIO_meth_set_write(method, socket_write) &&
            BIO_meth_set_ctrl(method, socket_control)) {
            BIO *io = BIO_new(method);
            if (io) {
                BIO_set_data(io, &transfer);
                BIO_set_init(io, 1);
                SSL_set_bio(ssl, io, io);
                if (tls_request(&transfer, ssl)) {
                    transfer.stage = XBDK_FIRMWARE_DOWNLOADING;
                    result = read_body(&transfer, ssl, body) ? XBDK_FIRMWARE_OK : XBDK_FIRMWARE_NETWORK_ERROR;
                }
            }
        }
    }
    SSL_free(ssl);
    BIO_meth_free(method);
    SSL_CTX_free(context);
    lwip_close(transfer.socket);
    return transfer.cancelled ? XBDK_FIRMWARE_CANCELLED : result;
}
