// SPDX-License-Identifier: MIT

#include <stdbool.h>

#include <hal/debug.h>
#include <hal/video.h>
#include <hal/xbox.h>
#include <nxdk/quit.h>

#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

static const struct {
    const char *name;
    const char *path;
} menu_items[] = {
#include "sample-list.inc"
    {"Restart console", NULL},
};

enum {
    MENU_ITEM_COUNT = SDL_arraysize(menu_items),
    ITEMS_PER_PAGE = 17
};

static void draw_menu(int selected, const char *error)
{
    debugClearScreen();
    debugMoveCursor(40, 42);
    debugPrint("XBDK Samples");
    debugMoveCursor(40, 65);
    debugPrint("D-pad: Move    A: Select");
    debugMoveCursor(40, 82);
    debugPrint("Start + Back + LT + RT + White + Black: Return from a sample");

    int first = selected / ITEMS_PER_PAGE * ITEMS_PER_PAGE;
    for (int row = 0; row < ITEMS_PER_PAGE && first + row < MENU_ITEM_COUNT; ++row) {
        int index = first + row;
        debugMoveCursor(40, 100 + row * 17);
        debugPrint("%c %s", index == selected ? '>' : ' ', menu_items[index].name);
    }

    if (error) {
        debugMoveCursor(40, 410);
        debugPrint("%s", error);
    }
}

int main(void)
{
    XVideoSetMode(640, 480, 32, REFRESH_DEFAULT);

    SDL_SetMainReady();
    if (!SDL_Init(SDL_INIT_GAMEPAD)) {
        draw_menu(0, "Could not initialize controller input.");
        while (true) {
            SDL_Delay(1000);
        }
    }

    int selected = 0;
    draw_menu(selected, NULL);
    while (true) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            switch (event.type) {
            case SDL_EVENT_GAMEPAD_ADDED:
                SDL_OpenGamepad(event.gdevice.which);
                break;
            case SDL_EVENT_GAMEPAD_REMOVED: {
                SDL_Gamepad *gamepad = SDL_GetGamepadFromID(event.gdevice.which);
                if (gamepad) {
                    SDL_CloseGamepad(gamepad);
                }
                break;
            }
            case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
                switch (event.gbutton.button) {
                case SDL_GAMEPAD_BUTTON_DPAD_UP:
                    selected = (selected + MENU_ITEM_COUNT - 1) % MENU_ITEM_COUNT;
                    draw_menu(selected, NULL);
                    break;
                case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
                    selected = (selected + 1) % MENU_ITEM_COUNT;
                    draw_menu(selected, NULL);
                    break;
                case SDL_GAMEPAD_BUTTON_SOUTH: {
                    const char *path = menu_items[selected].path;
                    if (path) {
                        XLaunchXBE(path);
                        draw_menu(selected, "Sample could not be launched.");
                    } else {
                        nxQuit(NX_QUIT_REBOOT, NULL);
                        draw_menu(selected, "Console could not be restarted.");
                    }
                    break;
                }
                }
                break;
            }
        }
        SDL_Delay(16);
    }
}
