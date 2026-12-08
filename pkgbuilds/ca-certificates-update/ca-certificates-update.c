// SPDX-License-Identifier: MIT
#include "ca-certificates-update.h"

#include <curl/curl.h>
#include <lwip/netif.h>
#include <nxdk/ca-certificates.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/sha.h>
#include <openssl/x509_vfy.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <xboxkrnl/xboxkrnl.h>

static const unsigned char bootstrap_bundle[] = {
#include "ca-bootstrap.inl"
};

static const unsigned char mpl_license[] = {
#include "ca-license.inl"
};

static const char bundle_url[] = "https://curl.se/ca/cacert.pem";
static const char checksum_url[] = "https://curl.se/ca/cacert.pem.sha256";

enum { MAX_BUNDLE_SIZE = 512 * 1024,
       SHA256_HEX_LENGTH = 2 * SHA256_DIGEST_LENGTH };

typedef struct Buffer {
    char *data;
    size_t capacity;
    size_t length;
} Buffer;

static size_t receive_bytes(char *data, size_t size, size_t count, void *userdata)
{
    // libcurl always passes size == 1 to the write callback.
    (void)size;
    Buffer *buffer = userdata;
    if (count > buffer->capacity - buffer->length) {
        return CURL_WRITEFUNC_ERROR;
    }
    memcpy(buffer->data + buffer->length, data, count);
    buffer->length += count;
    return count;
}

static bool fetch(CURL *curl, const char *url, Buffer *buffer)
{
    long status;
    buffer->length = 0;
    return curl_easy_setopt(curl, CURLOPT_URL, url) == CURLE_OK &&
           curl_easy_setopt(curl, CURLOPT_WRITEDATA, buffer) == CURLE_OK &&
           curl_easy_setopt(curl, CURLOPT_MAXFILESIZE_LARGE, (curl_off_t)buffer->capacity) == CURLE_OK &&
           curl_easy_perform(curl) == CURLE_OK &&
           curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status) == CURLE_OK &&
           status == 200 && buffer->length != 0;
}

static bool matches_checksum(const Buffer *body, const Buffer *checksum)
{
    if (checksum->length <= SHA256_HEX_LENGTH ||
        (checksum->data[SHA256_HEX_LENGTH] != ' ' && checksum->data[SHA256_HEX_LENGTH] != '\t')) {
        return false;
    }
    unsigned char digest[SHA256_DIGEST_LENGTH];
    size_t length;
    if (!EVP_Q_digest(NULL, "SHA256", NULL, body->data, body->length, digest, &length) || length != sizeof(digest)) {
        return false;
    }

    static const char digits[] = "0123456789abcdef";
    char hex[SHA256_HEX_LENGTH];
    for (size_t i = 0; i < sizeof(digest); ++i) {
        hex[2 * i] = digits[digest[i] >> 4];
        hex[2 * i + 1] = digits[digest[i] & 15];
    }
    return !memcmp(checksum->data, hex, sizeof(hex));
}

static bool read_installed_bundle(const char *path, Buffer *body)
{
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }

    const DWORD length = GetFileSize(file, NULL);
    DWORD read;
    const bool ok = length && length <= body->capacity &&
                    ReadFile(file, body->data, length, &read, NULL) && read == length;
    CloseHandle(file);
    body->length = ok ? length : 0;
    return ok;
}

static bool fetch_latest(CURL *curl, const char *path, Buffer *body)
{
    // The two publisher resources may change between requests. Retry once
    // when the downloaded body and published digest describe different revisions.
    char checksum_bytes[128];
    Buffer checksum = {.data = checksum_bytes, .capacity = sizeof(checksum_bytes)};
    for (unsigned attempt = 0; attempt < 2; ++attempt) {
        if (!fetch(curl, checksum_url, &checksum)) {
            return false;
        }
        if (read_installed_bundle(path, body) && matches_checksum(body, &checksum)) {
            body->length = 0; // Successful check, with nothing to replace.
            return true;
        }
        if (!fetch(curl, bundle_url, body)) {
            return false;
        }
        if (matches_checksum(body, &checksum)) {
            return true;
        }
    }
    return false;
}

static bool check_for_update(const char *path, bool missing, Buffer *body)
{
    // No default interface means lwIP has not been set up for this title.
    if (!netif_default || !RAND_status() || curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
        return false;
    }

    body->data = malloc(body->capacity);
    struct curl_blob seed = {.data = (void *)bootstrap_bundle, .len = sizeof(bootstrap_bundle), .flags = CURL_BLOB_NOCOPY};
    CURL *curl = body->data ? curl_easy_init() : NULL;
    const bool checked = curl &&
                         curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "https") == CURLE_OK &&
                         curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L) == CURLE_OK &&
                         curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L) == CURLE_OK &&
                         curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L) == CURLE_OK &&
                         curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 3000L) == CURLE_OK &&
                         curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 6000L) == CURLE_OK &&
                         (!missing || curl_easy_setopt(curl, CURLOPT_CAINFO_BLOB, &seed) == CURLE_OK) &&
                         curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, receive_bytes) == CURLE_OK &&
                         fetch_latest(curl, path, body);
    curl_easy_cleanup(curl);
    curl_global_cleanup();
    return checked;
}

static bool is_ca_file(const char *path)
{
    X509_STORE *store = X509_STORE_new();
    const bool valid = store && X509_STORE_load_file(store, path);
    X509_STORE_free(store);
    return valid;
}

static bool replace_file(const char *temporary, const char *path)
{
    HANDLE file = CreateFileA(temporary, DELETE | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    FILE_RENAME_INFORMATION rename = {.ReplaceIfExists = TRUE, .RootDirectory = ObDosDevicesDirectory()};
    RtlInitAnsiString(&rename.FileName, path);
    IO_STATUS_BLOCK io;
    const bool replaced = NT_SUCCESS(NtFlushBuffersFile(file, &io)) &&
                          NT_SUCCESS(NtSetInformationFile(file, &io, &rename, sizeof(rename), FileRenameInformation));
    CloseHandle(file);
    return replaced;
}

static bool install_file(const char *path, const void *data, size_t length, bool ca_file)
{
    char temporary[MAX_PATH];
    const int size = snprintf(temporary, sizeof(temporary), "%s.tmp", path);
    if (size < 0 || (size_t)size >= sizeof(temporary)) {
        return false;
    }
    FILE *file = fopen(temporary, "wb");
    if (!file) {
        return false;
    }
    const bool written = fwrite(data, 1, length, file) == length;
    const bool installed = fclose(file) == 0 && written &&
                           (!ca_file || is_ca_file(temporary)) && replace_file(temporary, path);
    if (!installed) {
        DeleteFileA(temporary);
    }
    return installed;
}

static bool ensure_license(const char *ca_path)
{
    char directory[XBDK_CA_CERTIFICATES_PATH_LENGTH];
    strcpy(directory, ca_path);
    *strrchr(directory, '\\') = '\0';
    if (!CreateDirectoryA(directory, NULL)) {
        const DWORD attributes = GetFileAttributesA(directory);
        if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY)) {
            return false;
        }
    }

    char license[MAX_PATH];
    snprintf(license, sizeof(license), "%s\\MPL-2.0.txt", directory);
    const DWORD attributes = GetFileAttributesA(license);
    return (attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY)) ||
           install_file(license, mpl_license, sizeof(mpl_license), false);
}

NxCaCertificatesResult nxInitCaCertificates(void)
{
    char path[XBDK_CA_CERTIFICATES_PATH_LENGTH];
    if (!nxGetCaCertificatesPath(path)) {
        return NX_CA_CERTIFICATES_UNAVAILABLE;
    }

    const DWORD attributes = GetFileAttributesA(path);
    const bool missing = attributes == INVALID_FILE_ATTRIBUTES;
    if (missing) {
        const DWORD error = GetLastError();
        if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) {
            return NX_CA_CERTIFICATES_UNAVAILABLE;
        }
    } else if (attributes & FILE_ATTRIBUTE_DIRECTORY) {
        return NX_CA_CERTIFICATES_UNAVAILABLE;
    }

    Buffer body = {.capacity = MAX_BUNDLE_SIZE};
    const bool checked = check_for_update(path, missing, &body);
    NxCaCertificatesResult result = NX_CA_CERTIFICATES_UNAVAILABLE;
    if (checked && !body.length && ensure_license(path)) {
        result = NX_CA_CERTIFICATES_CURRENT;
    } else if (checked && body.length && ensure_license(path) && install_file(path, body.data, body.length, true)) {
        result = NX_CA_CERTIFICATES_UPDATED;
    } else if (missing && ensure_license(path) && install_file(path, bootstrap_bundle, sizeof(bootstrap_bundle), true)) {
        result = NX_CA_CERTIFICATES_BOOTSTRAPPED;
    } else if (!missing && is_ca_file(path)) {
        result = NX_CA_CERTIFICATES_CACHED;
    }
    free(body.data);
    return result;
}
