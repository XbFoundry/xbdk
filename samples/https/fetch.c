// SPDX-License-Identifier: MIT
#include "fetch.h"

#include <stdio.h>
#include <string.h>

typedef struct Transfer {
    char *text;
    size_t capacity;
    size_t length;
    bool too_large;
} Transfer;

static size_t write_text(char *data, size_t size, size_t count, void *userdata)
{
    // libcurl always supplies size == 1 to the write callback.
    (void)size;
    Transfer *transfer = userdata;
    if (count > transfer->capacity - transfer->length - 1) {
        transfer->too_large = true;
        return CURL_WRITEFUNC_ERROR;
    }
    memcpy(transfer->text + transfer->length, data, count);
    transfer->length += count;
    return count;
}

static CURLcode perform(CURLM *multi, CURL *curl, bool (*cancelled)(void *), void *userdata, char *error)
{
    CURLcode result = CURLE_FAILED_INIT;
    CURLMcode status = curl_multi_add_handle(multi, curl);
    if (status == CURLM_OK) {
        for (;;) {
            if (cancelled && cancelled(userdata)) {
                snprintf(error, CURL_ERROR_SIZE, "Cancelled");
                result = CURLE_ABORTED_BY_CALLBACK;
                break;
            }
            int running;
            status = curl_multi_perform(multi, &running);
            if (status != CURLM_OK || !running) {
                int remaining;
                CURLMsg *message = curl_multi_info_read(multi, &remaining);
                if (message && message->msg == CURLMSG_DONE) {
                    result = message->data.result;
                }
                break;
            }
            // Bound the wait even when DNS or the TLS handshake produces no events.
            status = curl_multi_poll(multi, NULL, 0, 100, NULL);
            if (status != CURLM_OK) {
                break;
            }
        }
        curl_multi_remove_handle(multi, curl);
    }
    if (status != CURLM_OK) {
        snprintf(error, CURL_ERROR_SIZE, "%s", curl_multi_strerror(status));
    }
    return result;
}

CURLcode fetch_text(CURLM *multi, const char *url, char *text, size_t capacity,
                    bool (*cancelled)(void *), void *userdata, char *error)
{
    error[0] = '\0';
    if (!capacity) {
        snprintf(error, CURL_ERROR_SIZE, "Response buffer is empty");
        return CURLE_BAD_FUNCTION_ARGUMENT;
    }
    text[0] = '\0';
    CURL *curl = curl_easy_init();
    if (!curl) {
        snprintf(error, CURL_ERROR_SIZE, "Could not allocate an HTTPS request");
        return CURLE_OUT_OF_MEMORY;
    }

    Transfer transfer = {.text = text, .capacity = capacity};
    CURLcode result;
    long status = 0;

    // The port supplies the default CA file. Keep verification enabled on every hop.
#define SET_OPTION(option, value)                         \
    do {                                                  \
        result = curl_easy_setopt(curl, (option), (value)); \
        if (result != CURLE_OK) {                         \
            goto done;                                    \
        }                                                 \
    } while (0)
    SET_OPTION(CURLOPT_ERRORBUFFER, error);
    SET_OPTION(CURLOPT_URL, url);
    SET_OPTION(CURLOPT_USERAGENT, "XBDK");
    SET_OPTION(CURLOPT_PROTOCOLS_STR, "https");
    SET_OPTION(CURLOPT_REDIR_PROTOCOLS_STR, "https");
    SET_OPTION(CURLOPT_FOLLOWLOCATION, 1L);
    SET_OPTION(CURLOPT_MAXREDIRS, 5L);
    SET_OPTION(CURLOPT_SSL_VERIFYPEER, 1L);
    SET_OPTION(CURLOPT_SSL_VERIFYHOST, 2L);
    SET_OPTION(CURLOPT_SSLVERSION, (long)CURL_SSLVERSION_TLSv1_2);
    SET_OPTION(CURLOPT_CONNECTTIMEOUT_MS, 10000L);
    SET_OPTION(CURLOPT_TIMEOUT_MS, 30000L);
    SET_OPTION(CURLOPT_MAXFILESIZE_LARGE, (curl_off_t)(capacity - 1));
    SET_OPTION(CURLOPT_WRITEFUNCTION, write_text);
    SET_OPTION(CURLOPT_WRITEDATA, &transfer);
#undef SET_OPTION

    result = perform(multi, curl, cancelled, userdata, error);
    if (result == CURLE_OK) {
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
        if (status != 200 || !transfer.length) {
            snprintf(error, CURL_ERROR_SIZE, "Expected a nonempty HTTP 200 response, got HTTP %ld", status);
            result = CURLE_HTTP_RETURNED_ERROR;
        }
    }

done:
    curl_easy_cleanup(curl);
    if (transfer.too_large) {
        result = CURLE_FILESIZE_EXCEEDED;
        snprintf(error, CURL_ERROR_SIZE, "HTTPS response exceeds %zu bytes", capacity - 1);
    }
    if (result != CURLE_OK && !error[0]) {
        snprintf(error, CURL_ERROR_SIZE, "%s", curl_easy_strerror(result));
    }
    text[result == CURLE_OK ? transfer.length : 0] = '\0';
    return result;
}
