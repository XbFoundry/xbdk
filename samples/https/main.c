// SPDX-License-Identifier: GPL-3.0-or-later
#include "../gamepads.h"
#include "../quit.h"
#include "fetch.h"

#include <driver-firmware.h>
#include <hal/debug.h>
#include <hal/video.h>
#include <nxdk/ca-certificates-update.h>
#include <nxdk/configsector.h>
#include <nxdk/entropy.h>
#include <nxdk/jitterentropy.h>
#include <nxdk/net.h>
#include <openssl/rand.h>
#include <stdlib.h>
#include <windows.h>

enum { DOCUMENT_LIMIT = 512 * 1024 };

static bool cancel_fetch(void *unused)
{
    (void)unused;
    const SampleGamepads *gamepads = sampleGamepads();
    for (size_t i = 0; i < gamepads->count; ++i) {
        if (SDL_GetGamepadButton(gamepads->pads[i], SDL_GAMEPAD_BUTTON_EAST)) {
            return true;
        }
    }
    return sampleQuitRequested();
}

static void show_terms(void)
{
    const DriverFirmwareTarget targets[] = {XBDK_FIRMWARE_XBOX_WIRELESS, XBDK_FIRMWARE_RTL8761BU};
    char *text = malloc(DOCUMENT_LIMIT + 1);
    CURLM *curl = curl_multi_init();
    if (text && curl) {
        for (size_t i = 0; i < sizeof(targets) / sizeof(*targets); ++i) {
            char error[CURL_ERROR_SIZE];
            const char *url = driver_firmware_release(targets[i])->terms_url;
            debugPrint("Fetching %s\n", url);
            CURLcode code = fetch_text(curl, url, text, DOCUMENT_LIMIT + 1, cancel_fetch, NULL, error);
            if (code == CURLE_OK) {
                debugPrint("Received %zu bytes\n%.100s\n\n", strlen(text), text);
            } else {
                debugPrint("HTTPS error %d (%s)\n", (int)code, error);
                if (code == CURLE_ABORTED_BY_CALLBACK) {
                    break;
                }
            }
        }
    } else {
        debugPrint("Could not allocate the HTTPS request or response buffer.\n");
    }
    if (curl) {
        curl_multi_cleanup(curl);
    }
    free(text);
}

int main(void)
{
    XVideoSetMode(640, 480, 32, REFRESH_DEFAULT);
    debugPrint("Publisher terms over HTTPS\nPress B to cancel the transfer.\n\n");
    const nx_net_parameters_t dhcp = {.ipv4_mode = NX_NET_DHCP};
    nxdk_network_config_sector_t saved;
    unsigned char probe;
    const bool entropy_ready = nxSetEntropySource(nxJitterEntropy) == 0 && RAND_bytes(&probe, sizeof(probe)) == 1;
    const bool network_ready = entropy_ready && nxNetInit(nxLoadNetworkConfig(&saved) ? NULL : &dhcp) == 0;
    const NxCaCertificatesResult trust = nxInitCaCertificates();
    if (!entropy_ready) {
        debugPrint("The configured entropy source failed.\n");
    } else if (!network_ready) {
        debugPrint("Could not initialize networking.\n");
    } else if (trust == NX_CA_CERTIFICATES_UNAVAILABLE) {
        debugPrint("Could not initialize the shared CA certificates.\n");
    } else if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
        debugPrint("Could not initialize libcurl.\n");
    } else {
        show_terms();
        curl_global_cleanup();
    }
    for (;;) {
        sampleQuitDelay(16);
    }
}
