#include <hal/debug.h>
#include <hal/video.h>
#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <pbkit/pbkit.h>
#include "../quit.h"

static bool is_triton(SDL_Gamepad *pad)
{
    Uint16 product = SDL_GetGamepadProduct(pad);
    return SDL_GetGamepadVendor(pad) == 0x28de && product >= 0x1302 && product <= 0x1305;
}

static bool set_adaptive_triggers(SDL_Gamepad *pad, bool enabled)
{
    // DualSense effect payload used by SDL's testcontroller.
    Uint8 effect[47] = {0};
    effect[0] = 0x0c; // Update both trigger effects.
    if (enabled) {
        const Uint8 resistance[11] = {0x01, 110, 110};
        SDL_memcpy(effect + 10, resistance, sizeof(resistance));
        SDL_memcpy(effect + 21, resistance, sizeof(resistance));
    }
    return SDL_SendGamepadEffect(pad, effect, sizeof(effect));
}

static void clear_adaptive_triggers(SDL_JoystickID id)
{
    if (id) {
        SDL_Gamepad *pad = SDL_GetGamepadFromID(id);
        if (pad) {
            set_adaptive_triggers(pad, false);
        }
    }
}

static void enable_motion(SDL_Gamepad *pad)
{
    if (SDL_GamepadHasSensor(pad, SDL_SENSOR_GYRO)) {
        SDL_SetGamepadSensorEnabled(pad, SDL_SENSOR_GYRO, true);
    }
    if (SDL_GamepadHasSensor(pad, SDL_SENSOR_ACCEL)) {
        SDL_SetGamepadSensorEnabled(pad, SDL_SENSOR_ACCEL, true);
    }
}

static void show_motion(SDL_Gamepad *pad, SDL_SensorType type, const char *name)
{
    float data[3];
    if (SDL_GamepadSensorEnabled(pad, type) && SDL_GetGamepadSensorData(pad, type, data, 3)) {
        pb_print("%s: %+6.2f %+6.2f %+6.2f  (%g Hz)\n",
                 name, data[0], data[1], data[2], SDL_GetGamepadSensorDataRate(pad, type));
    }
}

static void show_touchpads(SDL_Gamepad *pad)
{
    for (int i = 0; i < SDL_GetNumGamepadTouchpads(pad); ++i) {
        for (int j = 0; j < SDL_GetNumGamepadTouchpadFingers(pad, i); ++j) {
            bool down;
            float x, y, pressure;
            if (SDL_GetGamepadTouchpadFinger(pad, i, j, &down, &x, &y, &pressure)) {
                pb_print("Touch %d/%d: %s x:%.2f y:%.2f pressure:%.2f\n",
                         i + 1, j + 1, down ? "down" : "up", x, y, pressure);
            }
        }
    }
}

static SDL_Gamepad *get_open_gamepad(void)
{
    int count;
    SDL_JoystickID *ids = SDL_GetGamepads(&count);
    SDL_Gamepad *pad = NULL;
    for (int i = 0; ids && i < count && !pad; ++i) {
        pad = SDL_GetGamepadFromID(ids[i]);
    }
    SDL_free(ids);
    return pad;
}

static void show_gamepad(SDL_Gamepad *pad)
{
    SDL_PropertiesID props = SDL_GetGamepadProperties(pad);
    int battery;
    SDL_GetGamepadPowerInfo(pad, &battery);
    pb_print("%s  [%04x:%04x]  ID %u\n", SDL_GetGamepadName(pad),
             SDL_GetGamepadVendor(pad), SDL_GetGamepadProduct(pad), (unsigned)SDL_GetGamepadID(pad));
    if (battery >= 0) {
        pb_print("Battery: %d%%\n", battery);
    }
    pb_print("Sticks: L(%6d, %6d) R(%6d, %6d)\nTriggers: L%5d R%5d\n",
             SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX),
             SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY),
             SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX),
             SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY),
             SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER),
             SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER));
    pb_print("Buttons:");
    for (SDL_GamepadButton button = SDL_GAMEPAD_BUTTON_SOUTH; button < SDL_GAMEPAD_BUTTON_COUNT; ++button) {
        if (SDL_GetGamepadButton(pad, button)) {
            pb_print(" %s", SDL_GetGamepadStringForButton(button));
        }
    }
    pb_print("\n");
    if (is_triton(pad)) {
        SDL_Joystick *joystick = SDL_GetGamepadJoystick(pad);
        // SDL 3.4 exposes stick/grip touch as the four existing misc buttons.
        pb_print("Stick touch L%d R%d  Grip L%d R%d  Trigger click L%d R%d\n",
                 SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_MISC3),
                 SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_MISC4),
                 SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_MISC5),
                 SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_MISC6),
                 SDL_GetJoystickButton(joystick, 22), SDL_GetJoystickButton(joystick, 23));
    }
    show_motion(pad, SDL_SENSOR_GYRO, "Gyro ");
    show_motion(pad, SDL_SENSOR_ACCEL, "Accel");
    show_touchpads(pad);

    pb_print("\nA: rumble%s  B: trigger rumble%s  X: LED\n",
             SDL_GetBooleanProperty(props, SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false) ? "" : " (-)",
             SDL_GetBooleanProperty(props, SDL_PROP_GAMEPAD_CAP_TRIGGER_RUMBLE_BOOLEAN, false) ? "" : " (-)");
    if (SDL_GetRealGamepadType(pad) == SDL_GAMEPAD_TYPE_PS5) {
        pb_print("Y: apply DualSense trigger resistance for 2 seconds\n");
    } else if (is_triton(pad)) {
        pb_print("Y: pulse the Steam Controller's left trackpad\n");
    }
}

int main(void)
{
    SDL_Gamepad *pad = NULL;
    SDL_JoystickID adaptive_pad = 0;
    Uint64 adaptive_end = 0;
    char result[100] = "";
    bool led = false;
    bool pbkit_initialized = false;
    int exit_code = 1;

    XVideoSetMode(640, 480, 32, REFRESH_DEFAULT);
    SDL_SetMainReady();
    bool sdl_initialized = SDL_Init(SDL_INIT_GAMEPAD);
    if (!sdl_initialized) {
        debugPrint("SDL_Init failed: %s\n", SDL_GetError());
        SDL_Delay(5000);
        goto cleanup;
    }
    pbkit_initialized = pb_init() == 0;
    if (!pbkit_initialized) {
        debugPrint("pbkit init failed\n");
        SDL_Delay(5000);
        goto cleanup;
    }
    pb_show_front_screen();

    for (;;) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_GAMEPAD_ADDED) {
                SDL_Gamepad *added = SDL_OpenGamepad(event.gdevice.which);
                if (added) {
                    enable_motion(added);
                    if (!pad) {
                        pad = added;
                    }
                }
            } else if (event.type == SDL_EVENT_GAMEPAD_REMOVED) {
                SDL_Gamepad *removed = SDL_GetGamepadFromID(event.gdevice.which);
                if (adaptive_pad == event.gdevice.which) {
                    adaptive_pad = 0;
                }
                if (removed) {
                    bool selected = pad == removed;
                    SDL_CloseGamepad(removed);
                    if (selected) {
                        pad = get_open_gamepad();
                    }
                }
            } else if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                SDL_Gamepad *source = SDL_GetGamepadFromID(event.gbutton.which);
                if (source && event.gbutton.button == SDL_GAMEPAD_BUTTON_START) {
                    pad = source;
                }
                if (!source || source != pad) {
                    continue;
                }
                const char *operation;
                bool ok;
                switch (event.gbutton.button) {
                case SDL_GAMEPAD_BUTTON_SOUTH:
                    operation = "Rumble";
                    ok = SDL_RumbleGamepad(pad, 0x7000, 0xa000, 400);
                    break;
                case SDL_GAMEPAD_BUTTON_EAST:
                    operation = "Trigger rumble";
                    ok = SDL_RumbleGamepadTriggers(pad, 0x8000, 0xb000, 400);
                    break;
                case SDL_GAMEPAD_BUTTON_WEST:
                    operation = "LED";
                    led = !led;
                    if (SDL_GetBooleanProperty(SDL_GetGamepadProperties(pad),
                                               SDL_PROP_GAMEPAD_CAP_PLAYER_LED_BOOLEAN, false)) {
                        ok = SDL_SetGamepadPlayerIndex(pad, led ? 0 : 2);
                    } else {
                        ok = SDL_SetGamepadLED(pad, led ? 160 : 0, 0, led ? 0 : 160);
                    }
                    break;
                case SDL_GAMEPAD_BUTTON_NORTH:
                    if (SDL_GetRealGamepadType(pad) == SDL_GAMEPAD_TYPE_PS5) {
                        if (adaptive_pad && adaptive_pad != event.gbutton.which) {
                            clear_adaptive_triggers(adaptive_pad);
                            adaptive_pad = 0;
                        }
                        operation = "Adaptive triggers";
                        ok = set_adaptive_triggers(pad, true);
                        if (ok) {
                            adaptive_pad = event.gbutton.which;
                            adaptive_end = SDL_GetTicks() + 2000;
                        }
                    } else if (is_triton(pad)) {
                        // Triton pulse: report ID, actuator, on/off microseconds, repeats (LE).
                        const Uint8 pulse[] = {0x81, 0, 0xe8, 0x03, 0xe8, 0x03, 20, 0};
                        operation = "Trackpad haptic pulse";
                        ok = SDL_SendGamepadEffect(pad, pulse, sizeof(pulse));
                    } else {
                        continue;
                    }
                    break;
                default:
                    continue;
                }
                SDL_snprintf(result, sizeof(result), "%s: %s", operation, ok ? "sent" : SDL_GetError());
            }
        }
        if (sampleQuitRequested()) {
            break;
        }
        if (adaptive_pad && SDL_GetTicks() >= adaptive_end) {
            clear_adaptive_triggers(adaptive_pad);
            adaptive_pad = 0;
        }

        pb_wait_for_vbl();
        pb_target_back_buffer();
        pb_reset();
        pb_fill(0, 0, 640, 480, 0);
        pb_erase_text_screen();
        pb_print("Xbox USB gamepad test  |  Start selects a controller\n\n");
#ifdef XBDK_SAMPLE_BUNDLE
        pb_print("Start + Back + both triggers + both shoulders returns to the launcher.\n");
#endif
        if (pad) {
            show_gamepad(pad);
            pb_print("%s\n", result);
        } else {
            pb_print("Connect a USB controller.\n");
        }
        pb_draw_text_screen();
        while (pb_busy())
            ;
        while (pb_finished())
            ;
    }
    exit_code = 0;

cleanup:
    clear_adaptive_triggers(adaptive_pad);
    if (pbkit_initialized) {
        pb_kill();
    }
    if (sdl_initialized) {
        SDL_Quit();
    }
    sampleReturnToLauncher();
    return exit_code;
}
