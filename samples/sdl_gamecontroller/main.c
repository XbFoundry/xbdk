#include <hal/debug.h>
#include <hal/video.h>
#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <pbkit/pbkit.h>
#include "../quit.h"

// Inset the text from both edges of PBKit's 60-column screen for CRTs and capture devices.
enum {
    TEXT_LEFT = 5,
    TEXT_WIDTH = 50,
    TRITON_LEFT_TRIGGER_CLICK = 22,
    TRITON_RIGHT_TRIGGER_CLICK = 23,
};

static const Uint8 trigger_off[11] = {0x05};
static const Uint8 trigger_resistance[11] = {0x01, 0, 110};
static const Uint8 trigger_vibration[11] = {0x06, 15, 63, 128};

static bool is_triton(SDL_Gamepad *pad)
{
    Uint16 product = SDL_GetGamepadProduct(pad);
    return SDL_GetGamepadVendor(pad) == 0x28de && product >= 0x1302 && product <= 0x1305;
}

static bool trigger_crossed(Sint16 value, bool *held)
{
    // Fire at about 90% travel and re-arm below 80% to avoid chatter.
    if (value <= 26214) {
        *held = false;
    } else if (value >= 29490 && !*held) {
        *held = true;
        return true;
    }
    return false;
}

static void pulse_triton_triggers(SDL_Gamepad *pad, bool held[2], char *result, size_t size)
{
    bool left = trigger_crossed(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER), &held[0]);
    bool right = trigger_crossed(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER), &held[1]);
    if (left || right) {
        // SDL sends the two rumble channels to Triton's left and right grip motors.
        bool ok = SDL_RumbleGamepad(pad, left ? 0xc000 : 0, right ? 0xc000 : 0, 35);
        const char *side = left && right ? "Both" : left ? "Left"
                                                         : "Right";
        SDL_snprintf(result, size, "%s trigger feedback: %s", side, ok ? "sent" : SDL_GetError());
    }
}

static bool set_adaptive_triggers(SDL_Gamepad *pad, const Uint8 *trigger_effect)
{
    // DualSense effect payload used by SDL's testcontroller.
    Uint8 effect[47] = {0};
    effect[0] = 0x0c; // Update both trigger effects.
    SDL_memcpy(effect + 10, trigger_effect, sizeof(trigger_off));
    SDL_memcpy(effect + 21, trigger_effect, sizeof(trigger_off));
    return SDL_SendGamepadEffect(pad, effect, sizeof(effect));
}

static void clear_adaptive_triggers(SDL_JoystickID id)
{
    if (id) {
        SDL_Gamepad *pad = SDL_GetGamepadFromID(id);
        if (pad) {
            set_adaptive_triggers(pad, trigger_off);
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

static void show_motion(SDL_Gamepad *pad, int row, SDL_SensorType type, const char *name)
{
    float data[3];
    if (!SDL_GamepadHasSensor(pad, type)) {
        pb_printat(row, TEXT_LEFT, "%s unavailable", name);
    } else if (SDL_GamepadSensorEnabled(pad, type) && SDL_GetGamepadSensorData(pad, type, data, 3)) {
        char line[32];
        SDL_snprintf(line, sizeof(line), "%-5s X%+6.2f Y%+6.2f Z%+6.2f", name, data[0], data[1], data[2]);
        pb_printat(row, TEXT_LEFT, "%s", line);
    } else {
        pb_printat(row, TEXT_LEFT, "%s could not start", name);
    }
}

static void show_buttons(SDL_Gamepad *pad)
{
    int row = 6;
    int col = TEXT_LEFT + 8;
    const int end = TEXT_LEFT + TEXT_WIDTH;
    pb_printat(row, TEXT_LEFT, "Buttons:");
    for (SDL_GamepadButton button = SDL_GAMEPAD_BUTTON_SOUTH; button < SDL_GAMEPAD_BUTTON_COUNT; ++button) {
        if (!SDL_GetGamepadButton(pad, button)) {
            continue;
        }
        const char *name = SDL_GetGamepadStringForButton(button);
        int length = SDL_strlen(name) + 1;
        if (col + length > end - 4) {
            if (row == 7) {
                pb_printat(row, col, " ...");
                break;
            }
            ++row;
            col = TEXT_LEFT + 8;
        }
        pb_printat(row, col, " %s", name);
        col += length;
    }
    if (row == 6 && col == TEXT_LEFT + 8) {
        pb_printat(row, col, " -");
    }
}

static void show_touchpads(SDL_Gamepad *pad, bool triton)
{
    int count = SDL_min(SDL_GetNumGamepadTouchpads(pad), 2);
    const int left = 384;
    const int top = 248;
    const int height = 66;
    const int width = count == 1 ? 164 : 76;
    for (int i = 0; i < count; ++i) {
        int x0 = left + i * (width + 12);
        SDL_GamepadButton button = i == 0 ? SDL_GAMEPAD_BUTTON_TOUCHPAD : SDL_GAMEPAD_BUTTON_MISC2;
        bool clicked = SDL_GetGamepadButton(pad, button);
        const char *label = clicked ? "Click" : "Touchpad";
        if (triton) {
            label = i == 0 ? (clicked ? "L click" : "L pad") : (clicked ? "R click" : "R pad");
        }
        pb_printat(8, 37 + i * 9, "%s", label);
        pb_fill(x0, top, width, height, clicked ? 0xf4bd56 : 0x668298);
        pb_fill(x0 + 2, top + 2, width - 4, height - 4, 0x13212c);

        int fingers = SDL_min(SDL_GetNumGamepadTouchpadFingers(pad, i), 2);
        for (int j = 0; j < fingers; ++j) {
            bool down;
            float x, y;
            if (SDL_GetGamepadTouchpadFinger(pad, i, j, &down, &x, &y, NULL) && down) {
                int px = x0 + 3 + (int)(SDL_clamp(x, 0.0f, 1.0f) * (width - 14));
                int py = top + 3 + (int)(SDL_clamp(y, 0.0f, 1.0f) * (height - 14));
                pb_fill(px, py, 8, 8, j == 0 ? 0x59d7ff : 0xf990dc);
            }
        }
    }
}

static const char *light_label(SDL_PropertiesID props, SDL_GamepadType type)
{
    if (SDL_GetBooleanProperty(props, SDL_PROP_GAMEPAD_CAP_RGB_LED_BOOLEAN, false)) {
        return "Light bar";
    }
    if (SDL_GetBooleanProperty(props, SDL_PROP_GAMEPAD_CAP_MONO_LED_BOOLEAN, false)) {
        return type == SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO ? "Home LED" : "LED";
    }
    return SDL_GetBooleanProperty(props, SDL_PROP_GAMEPAD_CAP_PLAYER_LED_BOOLEAN, false) ? "Player LEDs" : NULL;
}

static bool test_led(SDL_Gamepad *pad, unsigned *led_step, bool *player_led, const char **operation)
{
    SDL_PropertiesID props = SDL_GetGamepadProperties(pad);
    bool rgb = SDL_GetBooleanProperty(props, SDL_PROP_GAMEPAD_CAP_RGB_LED_BOOLEAN, false);
    bool mono = SDL_GetBooleanProperty(props, SDL_PROP_GAMEPAD_CAP_MONO_LED_BOOLEAN, false);
    bool player = SDL_GetBooleanProperty(props, SDL_PROP_GAMEPAD_CAP_PLAYER_LED_BOOLEAN, false);
    if (player && ((!rgb && !mono) || SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_BACK))) {
        *operation = "Player LEDs";
        *player_led = !*player_led;
        return SDL_SetGamepadPlayerIndex(pad, *player_led ? 2 : 0);
    }
    if (rgb) {
        static const Uint8 colors[][3] = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}};
        static const char *const labels[] = {"Light bar red", "Light bar green", "Light bar blue"};
        unsigned index = (*led_step)++ % SDL_arraysize(colors);
        *operation = labels[index];
        return SDL_SetGamepadLED(pad, colors[index][0], colors[index][1], colors[index][2]);
    }
    *operation = light_label(props, SDL_GetRealGamepadType(pad));
    if (mono) {
        Uint8 brightness = ((*led_step)++ % 2 == 0) ? 255 : 0;
        return SDL_SetGamepadLED(pad, brightness, brightness, brightness);
    }
    *operation = "LED";
    return SDL_SetError("unavailable");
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

static void show_gamepad(SDL_Gamepad *pad, const unsigned clicks[2], bool trigger_feedback)
{
    SDL_PropertiesID props = SDL_GetGamepadProperties(pad);
    SDL_GamepadType type = SDL_GetRealGamepadType(pad);
    bool triton = is_triton(pad);
    int battery;
    SDL_GetGamepadPowerInfo(pad, &battery);
    SDL_JoystickConnectionState connection = SDL_GetGamepadConnectionState(pad);
    const char *transport = "";
    if (connection == SDL_JOYSTICK_CONNECTION_WIRELESS) {
        transport = "Wireless";
    } else if (connection == SDL_JOYSTICK_CONNECTION_WIRED) {
        transport = "Wired";
    }
    pb_printat(2, TEXT_LEFT, "%.*s", TEXT_WIDTH, SDL_GetGamepadName(pad));
    pb_printat(3, TEXT_LEFT, "%04x:%04x  ID %u  %s",
               SDL_GetGamepadVendor(pad), SDL_GetGamepadProduct(pad), (unsigned)SDL_GetGamepadID(pad), transport);
    if (battery >= 0) {
        pb_printat(3, TEXT_LEFT + 35, "Battery %d%%", battery);
    }
    pb_printat(4, TEXT_LEFT, "Sticks: L(%6d,%6d) R(%6d,%6d)",
               SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX),
               SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY),
               SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX),
               SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY));
    pb_printat(5, TEXT_LEFT, "Triggers: L%5d R%5d",
               SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER),
               SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER));
    show_buttons(pad);
    show_motion(pad, 8, SDL_SENSOR_GYRO, "Gyro");
    show_motion(pad, 9, SDL_SENSOR_ACCEL, "Accel");
    show_touchpads(pad, triton);

    if (triton) {
        SDL_Joystick *joystick = SDL_GetGamepadJoystick(pad);
        if (SDL_GetNumJoystickButtons(joystick) > TRITON_RIGHT_TRIGGER_CLICK) {
            pb_printat(10, TEXT_LEFT, "Raw clicks: L%s %-5u R%s %-5u",
                       SDL_GetJoystickButton(joystick, TRITON_LEFT_TRIGGER_CLICK) ? "*" : "-", clicks[0],
                       SDL_GetJoystickButton(joystick, TRITON_RIGHT_TRIGGER_CLICK) ? "*" : "-", clicks[1]);
        } else {
            pb_printat(10, TEXT_LEFT, "Trigger clicks unavailable");
        }
        pb_printat(11, TEXT_LEFT, "Stick touch %c%c  Grip %c%c",
                   SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_MISC3) ? 'L' : '-',
                   SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_MISC4) ? 'R' : '-',
                   SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_MISC5) ? 'L' : '-',
                   SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_MISC6) ? 'R' : '-');
    }

    const char *light = light_label(props, type);
    const char *trigger = "Trigger rumble [-]";
    if (type == SDL_GAMEPAD_TYPE_PS5) {
        trigger = "Trigger vibration";
    } else if (triton) {
        trigger = trigger_feedback ? "Trigger click [on]" : "Trigger click [off]";
    } else if (SDL_GetBooleanProperty(props, SDL_PROP_GAMEPAD_CAP_TRIGGER_RUMBLE_BOOLEAN, false)) {
        trigger = "Trigger rumble";
    }
    pb_printat(12, TEXT_LEFT, "A Rumble%s  B %s  X %s",
               SDL_GetBooleanProperty(props, SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false) ? "" : " [-]",
               trigger, light ? light : "LED [-]");
    if (type == SDL_GAMEPAD_TYPE_PS5 || triton) {
        pb_printat(13, TEXT_LEFT, "Y %s", triton ? "Left pad pulse" : "Trigger resistance");
    }
    if (light && (SDL_GetBooleanProperty(props, SDL_PROP_GAMEPAD_CAP_RGB_LED_BOOLEAN, false) || SDL_GetBooleanProperty(props, SDL_PROP_GAMEPAD_CAP_MONO_LED_BOOLEAN, false)) &&
        SDL_GetBooleanProperty(props, SDL_PROP_GAMEPAD_CAP_PLAYER_LED_BOOLEAN, false)) {
        pb_printat(13, TEXT_LEFT + 23, "Back+X Player LEDs");
    }
}

int main(void)
{
    SDL_Gamepad *pad = NULL;
    SDL_JoystickID adaptive_pad = 0;
    Uint64 adaptive_end = 0;
    char result[TEXT_WIDTH + 1] = "";
    unsigned clicks[2] = {0};
    unsigned led_step = 0;
    bool trigger_feedback = false;
    bool trigger_held[2] = {false};
    bool player_led = false;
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
            SDL_Gamepad *previous = pad;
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
            } else if (event.type == SDL_EVENT_JOYSTICK_BUTTON_DOWN && pad &&
                       event.jbutton.which == SDL_GetGamepadID(pad) && is_triton(pad) &&
                       (event.jbutton.button == TRITON_LEFT_TRIGGER_CLICK || event.jbutton.button == TRITON_RIGHT_TRIGGER_CLICK)) {
                ++clicks[event.jbutton.button - TRITON_LEFT_TRIGGER_CLICK];
            } else if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && event.gbutton.button == SDL_GAMEPAD_BUTTON_START) {
                SDL_Gamepad *source = SDL_GetGamepadFromID(event.gbutton.which);
                if (source) {
                    pad = source;
                }
            } else if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                SDL_Gamepad *source = SDL_GetGamepadFromID(event.gbutton.which);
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
                case SDL_GAMEPAD_BUTTON_WEST:
                    ok = test_led(pad, &led_step, &player_led, &operation);
                    break;
                case SDL_GAMEPAD_BUTTON_EAST:
                case SDL_GAMEPAD_BUTTON_NORTH: {
                    bool east = event.gbutton.button == SDL_GAMEPAD_BUTTON_EAST;
                    if (SDL_GetRealGamepadType(pad) == SDL_GAMEPAD_TYPE_PS5) {
                        operation = east ? "Trigger vibration" : "Trigger resistance";
                        ok = set_adaptive_triggers(pad, east ? trigger_vibration : trigger_resistance);
                        if (ok) {
                            adaptive_pad = event.gbutton.which;
                            adaptive_end = SDL_GetTicks() + 3000;
                        }
                    } else if (east && is_triton(pad)) {
                        trigger_feedback = !trigger_feedback;
                        // A trigger already held when enabling the test must be released first.
                        trigger_held[0] = trigger_held[1] = true;
                        SDL_strlcpy(result, trigger_feedback ? "Pull LT or RT to feel feedback" : "Trigger feedback off",
                                    sizeof(result));
                        continue;
                    } else if (east) {
                        operation = "Trigger rumble";
                        ok = SDL_RumbleGamepadTriggers(pad, 0x8000, 0xb000, 400);
                    } else if (is_triton(pad)) {
                        // Triton pulse: report ID, actuator, on/off microseconds, repeats (LE).
                        const Uint8 pulse[] = {0x81, 0, 0xe8, 0x03, 0xe8, 0x03, 20, 0};
                        operation = "Trackpad haptic pulse";
                        ok = SDL_SendGamepadEffect(pad, pulse, sizeof(pulse));
                    } else {
                        continue;
                    }
                    break;
                }
                default:
                    continue;
                }
                SDL_snprintf(result, sizeof(result), "%s: %s", operation, ok ? "sent" : SDL_GetError());
            }
            if (pad != previous) {
                clear_adaptive_triggers(adaptive_pad);
                adaptive_pad = 0;
                clicks[0] = clicks[1] = 0;
                trigger_feedback = false;
                led_step = 0;
                player_led = false;
                result[0] = '\0';
            }
        }
        if (sampleQuitRequested()) {
            break;
        }
        if (adaptive_pad && SDL_GetTicks() >= adaptive_end) {
            clear_adaptive_triggers(adaptive_pad);
            adaptive_pad = 0;
        }
        if (trigger_feedback) {
            pulse_triton_triggers(pad, trigger_held, result, sizeof(result));
        }

        pb_wait_for_vbl();
        pb_target_back_buffer();
        pb_reset();
        pb_fill(0, 0, 640, 480, 0);
        pb_erase_text_screen();
        pb_printat(1, TEXT_LEFT, "USB gamepad test    Start selects a pad");
#ifdef XBDK_SAMPLE_BUNDLE
        pb_printat(15, TEXT_LEFT, "Quit: Start+Back+LT+RT+LB+RB (White/Black)");
#endif
        if (pad) {
            show_gamepad(pad, clicks, trigger_feedback);
            pb_printat(14, TEXT_LEFT, "%s", result);
        } else {
            pb_printat(3, TEXT_LEFT, "Connect a USB controller.");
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
