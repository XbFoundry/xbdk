#!/bin/sh

# SPDX-License-Identifier: CC0-1.0

# SPDX-FileCopyrightText: 2018-2026 Stefan Schmidt
# SPDX-FileCopyrightText: 2021 Margen67

set -e

export XBOX_PACKAGE_PREFIX="${XBOX_PACKAGE_PREFIX:-$PWD/.work/xbox}"
export NXDK_DIR="$PWD/.work/sdk"
bash "$XBOX_PACKAGE_PREFIX/share/xbdk/prepare-sdk.sh" "$NXDK_DIR"
eval "$("$NXDK_DIR/bin/activate" -s)"

NUMCORES=$(nxdk-nproc)

echo "::group::Building nxdk"
make -f "$NXDK_DIR/Makefile" NXDK_ONLY=y -j"$NUMCORES"
echo "::endgroup::"

sh samples/build.sh all "$NUMCORES"

echo "::group::Building CMake samples with the SDK runtime"
unset XBOX_PACKAGE_PREFIX
if command -v cygpath >/dev/null 2>&1; then
    # Native Windows CMake needs a drive-letter path for the SDK environment variable.
    NXDK_DIR=$(cygpath -m "$NXDK_DIR")
fi
cmake -S tests/cmake-toolchain -B .work/cmake-toolchain -G 'Unix Makefiles' \
    "-DCMAKE_TOOLCHAIN_FILE=$NXDK_DIR/share/toolchain-nxdk.cmake"
cmake --build .work/cmake-toolchain --parallel "$NUMCORES"
echo "::endgroup::"
