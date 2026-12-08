// SPDX-License-Identifier: MIT
#ifndef XBDK_SAMPLE_HTTPS_FETCH_H
#define XBDK_SAMPLE_HTTPS_FETCH_H

#include <curl/curl.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// Keep the multi handle alive for the worker's lifetime and use it for one request at a time.
// The response buffer must have room for a trailing NUL.
// Supply at least CURL_ERROR_SIZE bytes for the error string.
CURLcode fetch_text(CURLM *multi, const char *url, char *text, size_t capacity,
                    bool (*cancelled)(void *), void *userdata, char *error);

#ifdef __cplusplus
}
#endif

#endif
