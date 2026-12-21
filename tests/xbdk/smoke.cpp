#include <gtest/gtest.h>
#include <hal/video.h>
#include <nxdk/mount.h>
#include <nxdk/quit.h>
#include <windows.h>
#include <cstdio>

namespace {

class FramebufferReserve : public testing::Test {
  protected:
    void TearDown() override
    {
        XVideoSetFramebufferReserve(0);
        if (mode.width != 0) {
            XVideoSetMode(mode.width, mode.height, mode.bpp, mode.refresh);
        }
    }

  private:
    const VIDEO_MODE mode = XVideoGetMode();
};

} // namespace

TEST(XbdkFileTime, RoundTripsLocalTime)
{
    const FILETIME utc = {0x89ABCDEF, 0x01D90000};
    FILETIME local = {};
    FILETIME result = {};
    ASSERT_TRUE(FileTimeToLocalFileTime(&utc, &local));
    ASSERT_TRUE(LocalFileTimeToFileTime(&local, &result));
    EXPECT_EQ(result.dwLowDateTime, utc.dwLowDateTime);
    EXPECT_EQ(result.dwHighDateTime, utc.dwHighDateTime);
}

TEST(XbdkFileTime, RejectsMissingArguments)
{
    FILETIME time = {};
    EXPECT_FALSE(LocalFileTimeToFileTime(nullptr, &time));
    EXPECT_EQ(GetLastError(), static_cast<DWORD>(ERROR_INVALID_PARAMETER));
    EXPECT_FALSE(LocalFileTimeToFileTime(&time, nullptr));
    EXPECT_EQ(GetLastError(), static_cast<DWORD>(ERROR_INVALID_PARAMETER));
}

TEST(XbdkQuit, RequiresAllDefaultButtonsOnTheSameController)
{
    constexpr uint32_t chord = NX_QUIT_BUTTON_START | NX_QUIT_BUTTON_BACK |
                               NX_QUIT_BUTTON_LEFT_TRIGGER | NX_QUIT_BUTTON_RIGHT_TRIGGER |
                               NX_QUIT_BUTTON_WHITE | NX_QUIT_BUTTON_BLACK;
    EXPECT_TRUE(nxQuitChordPressed(chord, 0));
    EXPECT_TRUE(nxQuitChordPressed(chord | NX_QUIT_BUTTON_A, 0));
    for (uint32_t button = 1; button <= NX_QUIT_BUTTON_BLACK; button <<= 1) {
        EXPECT_FALSE(nxQuitChordPressed(chord & ~button, 0));
    }
    EXPECT_FALSE(nxQuitChordPressed(0, 0));
}

TEST(XbdkQuit, AcceptsACustomChord)
{
    constexpr uint32_t chord = NX_QUIT_BUTTON_START | NX_QUIT_BUTTON_Y;
    EXPECT_TRUE(nxQuitChordPressed(chord, chord));
    EXPECT_FALSE(nxQuitChordPressed(NX_QUIT_BUTTON_START, chord));
    EXPECT_FALSE(nxQuitChordPressed(NX_QUIT_DEFAULT_CHORD, chord));
}

TEST(XbdkQuit, ReturnsWhenLaunchPathIsMissing)
{
    nxQuit(NX_QUIT_LAUNCH_XBE, nullptr);
    nxQuit(NX_QUIT_LAUNCH_XBE, "");
}

TEST(XbdkMount, OpensTheRunningXbeThroughTheMountedDrive)
{
    ASSERT_TRUE(nxMountCurrentXbeDirectory('S'));
    std::FILE *executable = std::fopen("S:\\default.xbe", "rb");
    EXPECT_NE(executable, nullptr);
    if (executable) {
        EXPECT_EQ(std::fclose(executable), 0);
    }
    EXPECT_TRUE(nxUnmountDrive('S'));
}

TEST_F(FramebufferReserve, RetainsCpuAllocationAcrossModeChanges)
{
    constexpr SIZE_T reserve = 2 * 1024 * 1024;
    XVideoSetFramebufferReserve(reserve);
    ASSERT_TRUE(XVideoSetMode(720, 480, 32, REFRESH_DEFAULT));
    auto *const framebuffer = XVideoGetFB();
    ASSERT_NE(framebuffer, nullptr);
    EXPECT_GE(MmQueryAllocationSize(framebuffer), reserve);

    ASSERT_TRUE(XVideoSetMode(640, 480, 32, REFRESH_DEFAULT));
    EXPECT_EQ(XVideoGetFB(), framebuffer);

    XVideoSetFramebufferReserve(0);
    ASSERT_TRUE(XVideoSetMode(640, 480, 32, REFRESH_DEFAULT));
    EXPECT_LT(MmQueryAllocationSize(XVideoGetFB()), reserve);
}

TEST_F(FramebufferReserve, FallsBackWhenTheReserveCannotBeAllocated)
{
    XVideoSetFramebufferReserve(0);
    ASSERT_TRUE(XVideoSetMode(640, 480, 32, REFRESH_DEFAULT));
    constexpr SIZE_T reserve = 256 * 1024 * 1024;
    XVideoSetFramebufferReserve(reserve);
    ASSERT_TRUE(XVideoSetMode(720, 480, 32, REFRESH_DEFAULT));
    ASSERT_NE(XVideoGetFB(), nullptr);
    const SIZE_T capacity = MmQueryAllocationSize(XVideoGetFB());
    EXPECT_GE(capacity, 720u * 480u * 4u);
    EXPECT_LT(capacity, reserve);
}
