# XBDK SDK

## Build a CMake project

Install the SDK and any Xbox libraries required by your project into the same
Pacman root. Follow the [installer instructions](../../README.md#install-and-use-the-sdk)
to set up the package repository and host build tools.

Use CMake 3.24 or newer. For example, from an activated Bash shell:

```sh
cmake -S . -B cmake-build-xbox -G 'Unix Makefiles' \
  --toolchain "$XBOX_PACKAGE_PREFIX/share/xbdk/cmake/toolchain.cmake"
cmake --build cmake-build-xbox
```

An IDE or CMake preset can point to the same toolchain with an absolute path
to the installed file. On Windows, use a Windows path in the IDE. The
toolchain looks for MSYS2 in the active shell and at `C:/msys64`. Set
`XBDK_MSYS2_ROOT` in the CMake cache for a different installation.

The toolchain prepares and builds the SDK runtime in a writable workspace
under the build directory. Set `XBDK_BUILD_ROOT` to a short absolute path
outside the package prefix if the default workspace path is too long or
contains spaces. Keep the host build and Xbox cross-build in separate CMake
build directories.

`nxdk-cmake` selects the installed toolchain automatically when
`XBOX_PACKAGE_PREFIX` is set. The [setup action](../../README.md#set-up-github-actions)
also exports this prefix.

### Link SDK and Xbox package libraries

The SDK now builds runtime archives directly in `$NXDK_DIR/lib` without the
`lib` prefix. For example, `lib/libpbkit.lib` becomes `lib/pbkit.lib` and
`lib/xboxkrnl/libxboxkrnl.lib` becomes `lib/xboxkrnl.lib`. Update hard-coded
paths and use a fresh build directory when upgrading. The SDK Makefile and
CMake targets already use the new paths.

CMake static libraries default to `name.lib`. Use
`-DXBDK_STATIC_LIBRARY_PREFIX=lib` to keep producing `libname.lib`.
`find_library` accepts both forms, including existing Xbox packages.

Use CMake package discovery for the SDK targets in your Xbox build:

~~~cmake
find_package(XBDK CONFIG REQUIRED)
add_executable(game main.cpp)
target_link_libraries(game PRIVATE XBDK::Runtime XBDK::Pbkit)

# Install zlib in the Xbox Pacman root before configuring.
xbdk_import_pkgconfig(Game::Zlib zlib)
target_link_libraries(game PRIVATE Game::Zlib)
~~~

- **XBDK::Runtime** tracks the SDK runtime archives added by the toolchain.
- **XBDK::Pbkit** links the Xbox GPU library.
- **XBDK::WinMM** links the Windows multimedia compatibility functions.
- **XBDK::AutomountD** mounts the D drive at startup.

Pass multiple module names to the import function when a target uses
several libraries. The function uses the Xbox pkg-config search path and
adds static archives as link dependencies.

### Package an XBE or ISO

Create a packaging target after defining and linking the executable:

~~~cmake
xbdk_add_xbe(game_xbe TARGET game TITLE "Game" TITLE_ID 0x58424B31 OUTPUT game.xbe)
xbdk_add_iso(game_iso TARGET game TITLE "Game" TITLE_ID 0x58424B31 OUTPUT game.iso)
~~~

Run `cmake --build cmake-build-xbox --target game_iso` to build the
executable and package an ISO containing `default.xbe`. Use `ALL` to
include a packaging target in the default build. Relative output paths
are based on the calling directory's CMake build directory.

Both helpers use the legacy `0xFFFF0002` default when `TITLE_ID` is omitted.
For a new project, set a stable ID of eight hexadecimal digits. The optional
`0x` prefix and both letter cases are accepted.
`cxbe` rejects zero. When an ID is in XBDK's [title dictionary](../../tools/cxbe/title-ids.md),
the `TITLE` must exactly match one of the names recorded for that ID.
Please submit a pull request to
[add your project's title ID](../../tools/cxbe/title-ids.md#adding-a-title-id)
to the dictionary.
The original Xbox uses this ID for the save directory. Keep the same ID across
your project's XBE and ISO builds and subsequent releases.

To add assets, set `STAGING_DIR` to the directory containing the disc's
files. List staged asset files under `DEPENDS` to repack the ISO when they
change. If a target stages the assets, list it as well to order the build.
The ISO helper places `default.xbe` in that directory. Its default staging
directory is `<packaging-target>-disc` under the build directory.

## C++ exception handling

XBDK enables C++ exceptions by default. To disable them, use
`make NXDK_CXX_EXCEPTIONS=n` or configure CMake with
`-DXBDK_CXX_EXCEPTIONS=OFF`. Clean a Make project before switching modes.
Both build systems select the corresponding libc++ archive from the same
pinned SDK release.
Set `NXDK_CXX_EXCEPTIONS=n` in the environment when invoking `nxdk-cxx`
directly without exceptions.

Build every C++ object and static library that exceptions must unwind through
with exceptions enabled. Keep exception propagation inside those C++ boundaries
when calling C or libraries compiled with exceptions disabled.
