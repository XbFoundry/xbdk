// SPDX-License-Identifier: MIT

#ifndef XBDK_SAMPLES_QUIT_H
#define XBDK_SAMPLES_QUIT_H

#include <stdbool.h>

#ifdef XBDK_SAMPLE_BUNDLE
#include "gamepads.h"
#include <SDL3/SDL_xbox.h>
#include <hal/debug.h>
#include <handleapi.h>
#include <nxdk/path.h>
#include <nxdk/quit_sdl.h>
#include <processthreadsapi.h>
#include <string.h>
#include <windef.h>

static inline void sampleReturnToLauncher(void)
{
    char path[MAX_PATH];
    nxGetCurrentXbeNtPath(path);
    // A bundled demo is at <bundle root>\samples\<demo>\default.xbe.
    char *rootEnd = path;
    for (int component = 0; component < 3; ++component) {
        rootEnd = strrchr(path, '\\');
        if (!rootEnd) {
            return;
        }
        *rootEnd = '\0';
    }

    const char launcher[] = "\\default.xbe";
    size_t rootLength = (size_t)(rootEnd - path);
    if (rootLength + sizeof(launcher) <= sizeof(path)) {
        memcpy(path + rootLength, launcher, sizeof(launcher));
        SDL_PrepareXboxBluetoothForTitleLaunch();
        nxQuit(NX_QUIT_LAUNCH_XBE, path);
    }
}

static inline bool sampleQuitRequested(void)
{
    const SampleGamepads *gamepads = sampleGamepads();
    for (size_t index = 0; index < gamepads->count; ++index) {
        if (nxSdlQuitChordPressed(gamepads->pads[index], 0)) {
            return true;
        }
    }
    return false;
}

static inline void sampleQuitPoll(void)
{
    if (sampleQuitRequested()) {
        sampleReturnToLauncher();
    }
}

static inline void sampleQuitDelay(unsigned int milliseconds)
{
    while (milliseconds > 0) {
        sampleQuitPoll();
        unsigned int interval = milliseconds < 16 ? milliseconds : 16;
        SDL_Delay(interval);
        milliseconds -= interval;
    }
}

// Keep polling the controller while a demo is blocked in network setup or I/O.
static inline int sampleRunWithQuit(LPTHREAD_START_ROUTINE run)
{
    HANDLE worker = CreateThread(NULL, 0, run, NULL, 0, NULL);
    if (worker) {
        CloseHandle(worker);
    } else {
        debugPrint("Could not start the sample thread.\n");
    }
    while (true) {
        sampleQuitDelay(16);
    }
}
#else
static inline void sampleReturnToLauncher(void) {}
static inline bool sampleQuitRequested(void) { return false; }
static inline void sampleQuitPoll(void) {}
#define sampleQuitDelay Sleep
#define sampleRunWithQuit(run) ((int)(run)(NULL))
#endif

#endif
