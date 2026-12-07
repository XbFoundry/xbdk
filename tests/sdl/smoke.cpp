#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_hidapi.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_test_crc32.h>
#include <SDL3/SDL_xbox.h>

#include <hal/video.h>
#include <windows.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <memory>

#include <gtest/gtest.h>

namespace {

class SDL3Package : public testing::Test {
  protected:
    void SetUp() override { SDL_SetMainReady(); }
    void TearDown() override { SDL_Quit(); }
};

SDL_JoystickID wait_for_gamepad()
{
    const Uint64 deadline = SDL_GetTicks() + 10000;
    do {
        SDL_PumpEvents();
        int count = 0;
        SDL_JoystickID *gamepads = SDL_GetGamepads(&count);
        const SDL_JoystickID gamepad = gamepads && count > 0 ? gamepads[0] : 0;
        SDL_free(gamepads);
        if (gamepad) {
            return gamepad;
        }
        SDL_Delay(10);
    } while (SDL_GetTicks() < deadline);
    return 0;
}

bool wait_for_gamepad_update(SDL_JoystickID id)
{
    const Uint64 deadline = SDL_GetTicks() + 3000;
    do {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_GAMEPAD_UPDATE_COMPLETE && event.gdevice.which == id) {
                return true;
            }
        }
        SDL_Delay(10);
    } while (SDL_GetTicks() < deadline);
    return false;
}

bool wait_for_button(SDL_Gamepad *gamepad, SDL_EventType type, bool down)
{
    const SDL_JoystickID id = SDL_GetGamepadID(gamepad);
    const Uint64 deadline = SDL_GetTicks() + 10000;
    do {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == type && event.gbutton.which == id &&
                event.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH) {
                return SDL_GetGamepadButton(gamepad, SDL_GAMEPAD_BUTTON_SOUTH) == down;
            }
        }
        SDL_Delay(10);
    } while (SDL_GetTicks() < deadline);
    return false;
}

TEST_F(SDL3Package, PresentsAFrameWithTheXboxAndSoftwareRenderers)
{
    ASSERT_TRUE(SDL_Init(SDL_INIT_VIDEO)) << SDL_GetError();
    std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
        SDL_CreateWindow("SDL3 package test", 640, 480, 0), SDL_DestroyWindow);
    ASSERT_NE(window, nullptr) << SDL_GetError();
    for (const char *driver : {"nxdk_xgu", "software"}) {
        std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(
            SDL_CreateRenderer(window.get(), driver), SDL_DestroyRenderer);
        ASSERT_NE(renderer, nullptr) << SDL_GetError();
        ASSERT_TRUE(SDL_SetRenderDrawColor(renderer.get(), 32, 64, 128, 255));
        ASSERT_TRUE(SDL_RenderClear(renderer.get())) << SDL_GetError();
        EXPECT_TRUE(SDL_RenderPresent(renderer.get())) << SDL_GetError();
    }
}

TEST_F(SDL3Package, UsesTheSdkModuleHandleForWin32Fallbacks)
{
    const HMODULE main_module = GetModuleHandle(nullptr);
    ASSERT_NE(main_module, nullptr);
    EXPECT_EQ(GetProcAddress(main_module, "xbdk_test_missing_export"), nullptr);
    EXPECT_EQ(GetLastError(), static_cast<DWORD>(ERROR_PROC_NOT_FOUND));
    EXPECT_EQ(GetModuleHandle("kernel32.dll"), nullptr);
    EXPECT_EQ(GetLastError(), static_cast<DWORD>(ERROR_MOD_NOT_FOUND));
}

TEST_F(SDL3Package, KeepsSDLTestAvailableThroughTheMakefileModule)
{
    SDLTest_Crc32Context context{};
    ASSERT_TRUE(SDLTest_Crc32Init(&context));
    CrcUint8 message[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    CrcUint32 crc = 0;
    ASSERT_TRUE(SDLTest_Crc32Calc(&context, message, sizeof(message), &crc));
    EXPECT_EQ(crc, 0xcbf43926u);
    EXPECT_TRUE(SDLTest_Crc32Done(&context));
}

TEST_F(SDL3Package, PreservesAndTracksTheApplicationVideoMode)
{
    ASSERT_TRUE(SDL_Init(SDL_INIT_VIDEO)) << SDL_GetError();
    ASSERT_TRUE(XVideoSetMode(720, 480, 32, REFRESH_DEFAULT));

    std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
        SDL_CreateWindow("SDL3 package video mode test", 720, 480, 0),
        SDL_DestroyWindow);
    ASSERT_NE(window, nullptr) << SDL_GetError();

    int width = 0, height = 0;
    ASSERT_TRUE(SDL_GetWindowSize(window.get(), &width, &height));
    EXPECT_EQ(width, 720);
    EXPECT_EQ(height, 480);
    EXPECT_EQ(XVideoGetMode().width, 720);

    ASSERT_TRUE(XVideoSetMode(640, 480, 32, REFRESH_DEFAULT));
    ASSERT_TRUE(SDL_SetWindowSize(window.get(), 640, 480)) << SDL_GetError();
    ASSERT_TRUE(SDL_GetWindowSize(window.get(), &width, &height));
    EXPECT_EQ(width, 640);
    EXPECT_EQ(height, 480);
    ASSERT_TRUE(SDL_GetWindowSizeInPixels(window.get(), &width, &height));
    EXPECT_EQ(width, 640);
    EXPECT_EQ(height, 480);
}

TEST_F(SDL3Package, DrainsAudioAfterReopeningTheXboxDevice)
{
    ASSERT_TRUE(SDL_Init(SDL_INIT_AUDIO)) << SDL_GetError();
    ASSERT_STREQ(SDL_GetCurrentAudioDriver(), "nxdk_audio");
    const SDL_AudioSpec format{SDL_AUDIO_S16LE, 2, 48000};
    static const std::array<Sint16, 16384> silence{};

    for (int attempt = 0; attempt < 2; ++attempt) {
        std::unique_ptr<SDL_AudioStream, decltype(&SDL_DestroyAudioStream)> stream(
            SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &format,
                                      nullptr, nullptr),
            SDL_DestroyAudioStream);
        ASSERT_NE(stream, nullptr) << SDL_GetError();
        ASSERT_TRUE(
            SDL_PutAudioStreamData(stream.get(), silence.data(), sizeof(silence)))
            << SDL_GetError();
        ASSERT_TRUE(SDL_ResumeAudioStreamDevice(stream.get())) << SDL_GetError();
        const Uint64 deadline = SDL_GetTicks() + 3000;
        int queued;
        while ((queued = SDL_GetAudioStreamQueued(stream.get())) > 0 &&
               SDL_GetTicks() < deadline) {
            SDL_Delay(10);
        }
        ASSERT_EQ(queued, 0) << SDL_GetError();
    }
}

TEST_F(SDL3Package, ReceivesAnEmulatedGamepadPressAndRelease)
{
    static int initialize_count = 0;
    static int pump_count = 0;
    ASSERT_TRUE(SDL_SetXboxUSBInputCallbacks([] { ++initialize_count; },
                                             [] { ++pump_count; }))
        << SDL_GetError();
    ASSERT_TRUE(SDL_Init(SDL_INIT_VIDEO)) << SDL_GetError();
    SDL_PumpEvents();
    EXPECT_EQ(initialize_count, 0);
    EXPECT_EQ(pump_count, 0);

    ASSERT_TRUE(SDL_InitSubSystem(SDL_INIT_GAMEPAD)) << SDL_GetError();
    EXPECT_EQ(initialize_count, 1);
    ASSERT_GT(SDL_hid_device_change_count(), 0u) << SDL_GetError();
    const SDL_JoystickID id = wait_for_gamepad();
    ASSERT_NE(id, 0u) << "xemu did not expose a controller";
    EXPECT_GT(pump_count, 0);
    std::unique_ptr<SDL_Gamepad, decltype(&SDL_CloseGamepad)> gamepad(
        SDL_OpenGamepad(id), SDL_CloseGamepad);
    ASSERT_NE(gamepad, nullptr) << SDL_GetError();
    ASSERT_FALSE(SDL_GetGamepadButton(gamepad.get(), SDL_GAMEPAD_BUTTON_SOUTH));
    std::unique_ptr<SDL_hid_device_info, decltype(&SDL_hid_free_enumeration)> hid(
        SDL_hid_enumerate(SDL_GetGamepadVendor(gamepad.get()),
                          SDL_GetGamepadProduct(gamepad.get())),
        SDL_hid_free_enumeration);
    EXPECT_EQ(hid, nullptr) << "The emulated XID controller belongs to the Xbox joystick driver";

    ASSERT_TRUE(wait_for_gamepad_update(id)) << "SDL did not report the initial neutral input";
    EXPECT_FALSE(SDL_GetGamepadButton(gamepad.get(), SDL_GAMEPAD_BUTTON_SOUTH));

    puts("NXDK_GAMEPAD_READY");
    std::fflush(stdout);
    ASSERT_TRUE(
        wait_for_button(gamepad.get(), SDL_EVENT_GAMEPAD_BUTTON_DOWN, true))
        << "xemu did not deliver the A button press";
    puts("NXDK_GAMEPAD_PRESSED");
    std::fflush(stdout);
    EXPECT_TRUE(
        wait_for_button(gamepad.get(), SDL_EVENT_GAMEPAD_BUTTON_UP, false))
        << "xemu did not deliver the A button release";
}

// The XID gamepad test registers USB callbacks before the shared host starts.
TEST_F(SDL3Package, ListsAndDetachesAVirtualGamepad)
{
    ASSERT_TRUE(SDL_Init(SDL_INIT_GAMEPAD)) << SDL_GetError();

    SDL_VirtualJoystickDesc descriptor{};
    SDL_INIT_INTERFACE(&descriptor);
    descriptor.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    descriptor.nbuttons = 1;
    descriptor.button_mask = 1u << SDL_GAMEPAD_BUTTON_SOUTH;

    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&descriptor);
    ASSERT_NE(id, 0u) << SDL_GetError();

    int count = 0;
    std::unique_ptr<SDL_JoystickID[], decltype(&SDL_free)> gamepads(
        SDL_GetGamepads(&count), SDL_free);
    ASSERT_NE(gamepads, nullptr) << SDL_GetError();
    EXPECT_NE(std::find(gamepads.get(), gamepads.get() + count, id),
              gamepads.get() + count);

    std::unique_ptr<SDL_Gamepad, decltype(&SDL_CloseGamepad)> gamepad(
        SDL_OpenGamepad(id), SDL_CloseGamepad);
    ASSERT_NE(gamepad, nullptr) << SDL_GetError();
    ASSERT_TRUE(SDL_SetJoystickVirtualButton(SDL_GetGamepadJoystick(gamepad.get()), 0, true)) << SDL_GetError();
    SDL_UpdateJoysticks();
    EXPECT_TRUE(SDL_GetGamepadButton(gamepad.get(), SDL_GAMEPAD_BUTTON_SOUTH));
    gamepad.reset();

    ASSERT_TRUE(SDL_DetachVirtualJoystick(id)) << SDL_GetError();
    gamepads.reset(SDL_GetGamepads(&count));
    ASSERT_NE(gamepads, nullptr) << SDL_GetError();
    EXPECT_EQ(std::find(gamepads.get(), gamepads.get() + count, id),
              gamepads.get() + count);
}

} // namespace
