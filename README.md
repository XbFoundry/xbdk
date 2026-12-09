xbdk
====
xbdk is XbFoundry's software development kit for the original Xbox.
It is a fork of [nxdk](https://github.com/XboxDev/nxdk), which the XboxDev community built on
[OpenXDK](https://web.archive.org/web/20170624051336/http://openxdk.sourceforge.net:80/).

Notable features:
- Portable toolchain that works on modern versions of Windows, macOS and Linux.
- No complicated cross-compiling or big library dependencies! Builds with `make` and just needs standard tools and llvm.
- Modern C / C++ standards and compiler features.
- Supports popular APIs like Windows API and BSD sockets.
- SDL3 packages for input, audio and 2D graphics.
- Custom API for 3D graphics using NVIDIA-designed shader-languages (with additional Xbox extensions).
- Open-Source drivers which can be modified to get the most out of the hardware.
- Modifiable startup code, for as much system control as necessary.
- Supported by an active community that can help with problems and responds to bug reports.

Build Status
------
![CI status](https://github.com/XbFoundry/xbdk/actions/workflows/ci.yml/badge.svg)

Status
------
The [samples](samples/) show how to use common SDK features. The upstream wiki lists [projects using nxdk](https://github.com/XboxDev/nxdk/wiki/Projects-using-nxdk).

Getting Started
---------------
### Prerequisites
You will need the following tools:
- GNU make
- [clang](http://clang.llvm.org/)
- [GNU bison](https://www.gnu.org/software/bison/) and [flex](http://flex.sourceforge.net/)
- [lld](http://lld.llvm.org/)
- [CMake](https://cmake.org/)
- [pkgconf](https://github.com/pkgconf/pkgconf) for installed Xbox packages
- Pacman for installing the SDK and Xbox packages

The [installer](#install-and-use-the-sdk) can set up the host tools. For manual setup, see the [upstream prerequisites guide](https://github.com/XboxDev/nxdk/wiki/Install-the-Prerequisites).

### Run samples

Download the sample bundle for your platform from the **Assets** of the
[latest XBDK release](https://github.com/XbFoundry/xbdk/releases/latest).

- **Original Xbox** — Extract `xbdk-samples.zip`. Copy the extracted files and
  directories together to a folder on an Xbox that can run homebrew. Open the
  top-level `default.xbe` from your dashboard.
- **xemu** — Load `xbdk-samples.iso` as a disc and reset the emulated Xbox if it
  is already running. [xemu disc image documentation](https://xemu.app/docs/disc-images/)

Use the D-pad to select a sample and **A** to open it. Press **Start + Back
(Select) + LT + RT + White + Black** together on one controller to return to the
launcher. With xemu's default keyboard mapping, use **Enter + Backspace + W +
O + 1 + 2**. [xemu controls](https://xemu.app/docs/controller/)

To reboot the Xbox from the launcher, press the same shortcut again after
releasing it, or select **Restart console** at the end of the menu and press **A**.

To try samples from a pull request, download the bundle from **Artifacts** in
the corresponding [CI run](https://github.com/XbFoundry/xbdk/actions/workflows/ci.yml).

### Build samples

[Install and activate the SDK](#install-and-use-the-sdk), then run `make` in a
sample directory. xbdk supports automatic
[creation of ISO files](https://github.com/XboxDev/nxdk/wiki/Create-an-XISO).

To build all samples, install `ca-certificates-update`, `cxxmcp`, `driver-firmware`, `jitterentropy`,
`libcurl`, `libusbohci`, `lwip`, `openssl`, `sdl_image`, `sdl_ttf`, and `xbox-wireless`
alongside the SDK. Activate the SDK, then run `sh samples/build.sh bundle 4`
from the repository root to write the ZIP and ISO to `.work/samples/`. Use
`standalone` to build each sample in its own directory or `all` for both builds.

Next Steps
----------
Copy a sample directory and the shared `samples/quit.h` to get started,
keeping the header one level above the sample. Activate the SDK in your Bash
session, then run `make` in the sample directory.

### Add a quit shortcut to an app

Include `<nxdk/quit.h>` and call `nxQuitChordPressed(pressed, 0)` with the
`NX_QUIT_BUTTON_*` bits from one controller. Pass your own combination of bits
as the second argument to override the default chord. SDL3 apps can include
`<nxdk/quit_sdl.h>` and call `nxSdlQuitChordPressed(gamepad, 0)` on an open
gamepad after pumping events.

Once the chord matches, save any pending state before calling
`nxQuit(NX_QUIT_REBOOT, NULL)`. To return to a launcher, use
`nxQuit(NX_QUIT_LAUNCH_XBE, launcherPath)`. To reload the current executable,
use `nxQuit(NX_QUIT_RESTART_XBE, NULL)`. Apps that restart themselves can wait
for the buttons to be released on startup before enabling the shortcut.

### Develop with MCP

Run the [Xbox MCP developer server](samples/mcp/) to deploy and launch XBDK
builds and inspect logs, saves, and files over your development network.
Games can link the [cxxmcp package](pkgbuilds/cxxmcp/) to expose their own
debugging tools while they run.

Pacman Packages
---------------
The package workflow uses [LizardByte's Pacman Repo Builder](https://github.com/LizardByte/pacman-repo-builder)
to build recipes from `pkgbuilds/<package>/PKGBUILD` against this SDK checkout.
Recipes declare the console architecture with `arch=('xbox')` and stage files
under `$pkgdir$XBOX_PREFIX`. The original Xbox package prefix is `/opt/xbfoundry/xbox`.

Packages for XBDK-owned libraries use `pkgver=${XBDK_SDK_VERSION:-0}` to
follow the SDK version. Packages for upstream libraries and data use the
upstream release, revision, or snapshot date.

### Build a local repository

On Arch Linux, install Git and the SDK build prerequisites and put
`build-pacman-repo` on `PATH`. Clone the repository with full Git history and
build as an unprivileged user. The checkout provides the SDK source and the
pinned extract-xiso submodule. The PDCLib and libc++ recipes fetch their pinned
sources, and Xbox library builds use the SDK package from the local repository.

```sh
git clone --recursive https://github.com/XbFoundry/xbdk.git
cd xbdk
bash scripts/build-repo.sh xbox "$PWD/.work/repository"
```

Pass a previous repository directory for the same console as the third
argument to reuse unchanged packages. Use a checkout of the SDK commit you
want the packages to target.

### Publish and install

Each console has its own Pacman index and GitHub release tag named
`<arch>-packages`. Successful default-branch builds with package changes
publish `xbox.db` and its packages to `xbox-packages`. Publication uses the
`GH_BOT_TOKEN` secret. Releases are unsigned by default. To enable signing,
set the `PACMAN_SIGNING_PRIVATE_KEY` secret and the
`PACMAN_SIGNING_FINGERPRINT` variable. Set the
`PACMAN_SIGNING_PASSPHRASE` secret if the key requires a passphrase.

The package workflow rebuilds all packages when the SDK fingerprint changes
and publishes them after the installed SDK, CMake consumer, and xemu tests pass.
With the same SDK fingerprint, the builder reuses packages whose recipes are
unchanged. The SDK and its components share a version that advances with SDK
source changes. Bump the affected recipes' `pkgrel` for packaging-only updates
that should reach existing installations.

To cover a package's CMake exports, add `tests/<pacman-package>/cmake/CMakeLists.txt`
with a small executable that finds the installed package and links its exported
targets. The CMake consumer job discovers these directories and installs the
matching packages and their dependencies from the repository built by CI.

For the unsigned release, save the following as `.work/xbox.conf`.

```ini
[options]
Architecture = xbox
SigLevel = Never

[xbox]
Server = https://github.com/XbFoundry/xbdk/releases/download/xbox-packages
```

Use the wrapper to install a package in a dedicated root.

```sh
bash scripts/xbdk-pacman.sh "$PWD/.work/packages" "$PWD/.work/xbox.conf" -Syu PACKAGE_NAME
```

Xbox library packages provide static libraries, headers, and pkg-config metadata.
For a local SDK checkout, set `XBOX_PACKAGE_PREFIX` to the installed package
prefix, such as `$PWD/.work/packages/opt/xbfoundry/xbox`. The SDK's
`nxdk-pkg-config` wrapper searches that prefix for Xbox packages. Makefile
projects can request package modules with `NXDK_PACKAGES`.

See the [lwIP package documentation](pkgbuilds/lwip/README.md) for Xbox networking.
See the [HTTPS sample](samples/https/README.md) for verified requests and CA bundle deployment.
Use [`nxInitCaCertificates()`](pkgbuilds/ca-certificates-update/README.md) to install or refresh the shared CA bundle during title startup.
See the [USB package documentation](pkgbuilds/libusbohci/README.md) for Xbox USB support and class-driver options.
See the [SDL package documentation](pkgbuilds/sdl/README.md) for the SDL samples and migration guidance.

### Install and use the SDK

Run the installer from Bash. Use an up-to-date MSYS2 UCRT64 shell on Windows
or install Homebrew first on macOS. On Debian and Ubuntu, the installer can
install the host tools with apt. On other Linux distributions, install the
host prerequisites and Pacman first.

```sh
curl --proto '=https' --proto-redir '=https' -fsSLo xbdk-install.sh https://raw.githubusercontent.com/XbFoundry/xbdk/master/install.sh && bash xbdk-install.sh
```

The installer configures a separate Pacman repository and package database in
`~/.local/share/xbdk` by default, or under `$XDG_DATA_HOME/xbdk` when set.
Source the activation script to make `xbdk-pacman` available in your Bash
session. It runs Pacman with the Xbox configuration, keeping the host package
database separate.

```sh
source "${XDG_DATA_HOME:-$HOME/.local/share}/xbdk/activate.sh"
xbdk-pacman -Syu xbdk zlib
xbdk-activate
```

Use Pacman to install extra libraries, search, upgrade, and remove packages.

```sh
xbdk-pacman -Syu sdl sdl_image sdl_ttf
xbdk-pacman -Ss sdl
xbdk-pacman -Syu
xbdk-pacman -R sdl_ttf
```

Run `xbdk-activate` in each Bash session where you build for Xbox and again
after upgrading the SDK. It prepares a writable workspace for the installed
SDK version and sets `NXDK_DIR`. A project can include
`$(NXDK_DIR)/Makefile` and build with `make`. To override the legacy
`0xFFFF0002` default, set `XBE_TITLE_ID` in the project's Makefile or pass it
on the command line, for example `make XBE_TITLE_ID=0x58424B31`.
Choose your own stable eight-digit hexadecimal
ID for a new project. Packaging rejects zero. For a [known title ID](tools/cxbe/title-ids.md),
`XBE_TITLE` must exactly match a name recorded for that ID. Please submit a
pull request to [add your project's title ID](tools/cxbe/title-ids.md#adding-a-title-id)
to the dictionary. Escape spaces in Makefile titles, for example
`XBE_TITLE = Halo\ 2`. ISO builds compile
extract-xiso on the host from the SDK's pinned sources.

The installer configures the public `xbox-packages` release by default.
Use `--repository` to select a different HTTPS mirror or local snapshot,
and `--location` to create a separate configuration in a new directory
whose path contains neither whitespace nor `#`.
You can also use the generated `pacman.conf` directly with
`pacman --config /path/to/xbdk/pacman.conf` and your usual Pacman options.
Use `sudo` for package transactions on Linux and macOS.

For CMake projects, see the [SDK package documentation](pkgbuilds/xbdk/README.md#build-a-cmake-project).

### Set up GitHub Actions

The setup action installs the `xbdk` package and configures the toolchain
on GitHub-hosted Windows, macOS, and Linux runners. Later steps can use the
`nxdk` shell and the `NXDK_DIR` environment variable in the same job.

```yaml
- uses: XbFoundry/xbdk@master
  with:
    install: >-
      googletest
      sdl_image
      sdl_ttf
    msys2-install: mingw-w64-ucrt-x86_64-gperf

- name: Build for Xbox
  shell: nxdk {0}
  run: make
```

| Input           | Purpose                                                                  |
| --------------- | ------------------------------------------------------------------------ |
| `xbox-arch`     | Console architecture. Defaults to `xbox`.                                |
| `install`       | Space-separated Xbox package names for an unsigned repository.           |
| `repository`    | HTTPS server or local snapshot. Defaults to the `xbox-packages` release. |
| `sdk-revision`  | Optional full Git commit SHA required in the selected package snapshot.  |
| `msys2-install` | Additional packages for the Windows MSYS2 UCRT64 environment.            |

Pin the `uses:` ref to a Git commit to keep the action implementation fixed.
Pass a fixed snapshot to `repository` to pin the SDK and package archives.
Set `sdk-revision` to require the exact Git commit recorded by that snapshot.
The default `xbox-packages` release moves as new packages are published.
MSYS2 package installation uses the normal MSYS2 repositories with system
updates disabled.

The action outputs `sdk-path`, `sdk-revision`, and `package-prefix`, and
sets `PKG_CONFIG_LIBDIR` so later steps can find the installed Xbox packages.

### Run guest tests

Build the local xemu image with `docker buildx bake --load xbox`.
See the [GoogleTest guest smoke test](tests/googletest/README.md) for instructions
on building the guest ISO, running it locally, and finding the CI reports.

Credits
-------
- [OpenXDK](https://web.archive.org/web/20170624051336/http://openxdk.sourceforge.net:80/) is the inspiration for nxdk, and large parts of it have been reused. (License: MIT)
- Large parts of [pbkit](https://web.archive.org/web/20141024145308/http://forums.xbox-scene.com/index.php?/topic/573524-pbkit/), by openxdkman, are included, with modifications. (License: MIT)
- A network stack is included based on [lwIP](http://savannah.nongnu.org/projects/lwip/) (License: Modified BSD)
- The SDK uses [PDCLib](https://github.com/DevSolar/pdclib) for its C standard library (License: CC0)
- Large parts of the runtime library are derived from LLVM's [compiler-rt](https://compiler-rt.llvm.org/) library (License: MIT)
- vp20compiler is based on nvvertparse.c from [Mesa](http://www.mesa3d.org/) (License: MIT)
- fp20compiler is based on nvparse from the [NVIDIA SDK 9.52](https://www.nvidia.com/object/sdk-9.html).
- The [NVIDIA Cg compiler](https://developer.nvidia.com/cg-toolkit) is bundled.
- extract-xiso developed by in et al. (License: BSD)

Code Overview
-------------
* `lib/hal` - Barebones Hardware Abstraction Layer for the Xbox, from OpenXDK.
* `lib/net` - Xbox Ethernet driver and lwIP port configuration.
* `lib/pbkit` - A low level library for interfacing with the Xbox GPU.
* `lib/pdclib` - Xbox port of PDCLib, a CC0-licensed C standard library.
* `lib/usb` - Xbox USB host controller integration and XID controller driver.
* `lib/winapi` - Xbox specific implementations of common useful WinAPI-functions.
* `lib/xboxkrnl` - Header and import library for interfacing with the Xbox kernel.
* `lib/xboxrt` - Miscellaneous functionality for debugging etc.
* `pkgbuilds` - SDK package recipes.
  * [`bcrypt`](pkgbuilds/bcrypt/) - Provides the Windows-compatible `BCryptGenRandom` API.
  * [`ca-certificates`](pkgbuilds/ca-certificates/) - Mozilla CA roots for TLS server authentication.
  * [`ca-certificates-update`](pkgbuilds/ca-certificates-update/) - Installs and refreshes the shared CA bundle during title startup.
  * [`cxxmcp`](pkgbuilds/cxxmcp/) - Embeds an MCP protocol and server library in C++ applications.
  * [`driver-firmware`](pkgbuilds/driver-firmware/) - Downloads and verifies pinned driver firmware on demand.
  * [`ffmpeg`](pkgbuilds/ffmpeg/) -
    Decodes audio and video, reads media containers, scales video, and resamples audio.
  * [`freetype`](pkgbuilds/freetype/) - Rasterizes fonts for text rendering, including through SDL_ttf.
  * [`googletest`](pkgbuilds/googletest/) - Provides a C++ unit testing and mocking framework.
  * [`jitterentropy`](pkgbuilds/jitterentropy/) - Provides an opt-in entropy source based on CPU timing jitter.
  * [`libcurl`](pkgbuilds/libcurl/) - Provides HTTP and verified HTTPS over lwIP.
  * [`libcxx`](pkgbuilds/libcxx/) - LLVM C++ standard library sources and headers.
  * [`libjpeg-turbo`](pkgbuilds/libjpeg-turbo/) - Encodes and decodes JPEG images, including JPEG support for SDL_image.
  * [`libpng`](pkgbuilds/libpng/) - Reads and writes PNG images, including PNG support for SDL_image.
  * [`libusbohci`](pkgbuilds/libusbohci/) - USB host library with OHCI, XID, and optional USB class drivers.
  * [`lwip`](pkgbuilds/lwip/) - Lightweight TCP/IP stack with Ethernet integration.
  * [`openssl`](pkgbuilds/openssl/) - Provides TLS and general-purpose cryptography.
  * [`pdclib`](pkgbuilds/pdclib/) - C standard library sources and headers.
  * [`sdl`](pkgbuilds/sdl/) - SDL3 library for input, audio, and graphics.
  * [`sdl_image`](pkgbuilds/sdl_image/) - Loads PNG, JPEG, and other image formats for SDL.
  * [`sdl_ttf`](pkgbuilds/sdl_ttf/) - Renders TrueType and other fonts for SDL.
  * [`ttf-vegur`](pkgbuilds/ttf-vegur/) - Vegur Regular font used by the SDL_ttf sample.
  * [`xbdk`](pkgbuilds/xbdk/) - XBDK runtime sources, tooling, and build system.
  * [`xbdk-compiler`](pkgbuilds/xbdk-compiler/) - Compiler, linker, and build environment wrappers.
  * [`xbox-wireless`](pkgbuilds/xbox-wireless/) - Radio and gamepad driver for the Xbox Wireless Adapter.
  * [`zlib`](pkgbuilds/zlib/) - Compresses and decompresses DEFLATE data, including PNG image data through libpng.
* `samples/` - Sample applications to get started.
* `tools/cxbe` - Simple converter for PE executables to the Xbox executable format, from OpenXDK.
* `tools/extract-xiso` - Generates and extracts ISO images compatible with the Xbox (and XQEMU).
* `tools/fp20compiler` - Translates register combiner descriptions to Xbox pushbuffer commands.
* `tools/vp20compiler` - Translates vertex program assembly to Xbox microcode.
