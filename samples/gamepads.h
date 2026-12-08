// SPDX-License-Identifier: MIT

#ifndef XBDK_SAMPLES_GAMEPADS_H
#define XBDK_SAMPLES_GAMEPADS_H

#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED
#endif
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

typedef struct SampleGamepads {
    SDL_Gamepad **pads;
    size_t count;
} SampleGamepads;

static inline const SampleGamepads *sampleGamepads(void)
{
    static bool attempted = false;
    static bool initialized = false;
    static SampleGamepads gamepads;
    static size_t capacity;
    static Uint64 nextPoll;

    if (!attempted) {
        attempted = true;
        SDL_SetMainReady();
        bool ownsEvents = !SDL_WasInit(SDL_INIT_GAMEPAD | SDL_INIT_VIDEO);
        initialized = SDL_WasInit(SDL_INIT_GAMEPAD) || SDL_InitSubSystem(SDL_INIT_GAMEPAD);
        if (initialized && ownsEvents) {
            SDL_SetGamepadEventsEnabled(false);
            SDL_SetJoystickEventsEnabled(false);
        }
    }
    Uint64 now = SDL_GetTicks();
    if (!initialized || now < nextPoll) {
        return &gamepads;
    }
    nextPoll = now + 16;

    SDL_UpdateGamepads();
    for (size_t index = 0; index < gamepads.count;) {
        if (SDL_GamepadConnected(gamepads.pads[index])) {
            ++index;
        } else {
            SDL_CloseGamepad(gamepads.pads[index]);
            gamepads.pads[index] = gamepads.pads[--gamepads.count];
        }
    }

    int count = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&count);
    if (ids && (size_t)count > capacity) {
        SDL_Gamepad **pads = (SDL_Gamepad **)SDL_realloc(gamepads.pads, (size_t)count * sizeof(*pads));
        if (pads) {
            gamepads.pads = pads;
            capacity = count;
        }
    }
    for (int index = 0; ids && index < count && gamepads.count < capacity; ++index) {
        size_t slot = 0;
        while (slot < gamepads.count && SDL_GetGamepadID(gamepads.pads[slot]) != ids[index]) {
            ++slot;
        }
        if (slot == gamepads.count) {
            SDL_Gamepad *pad = SDL_OpenGamepad(ids[index]);
            if (pad) {
                gamepads.pads[gamepads.count++] = pad;
            }
        }
    }
    SDL_free(ids);
    return &gamepads;
}

#endif
