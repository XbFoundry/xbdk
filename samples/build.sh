#!/bin/sh
# SPDX-License-Identifier: CC0-1.0

set -eu
export LC_ALL=C

mode=${1:-bundle}
jobs=${2:-1}
case "$mode" in
    bundle|standalone|all) ;;
    *) echo "Usage: sh $0 [bundle|standalone|all] [jobs]" >&2; exit 2 ;;
esac
: "${NXDK_DIR:?Activate the XBDK SDK before building samples}"
cd "$(dirname "$0")/.."

begin_group() {
    if [ "${GITHUB_ACTIONS:-}" = true ]; then
        printf '::group::%s\n' "$1"
    else
        printf '%s\n' "$1"
    fi
}

end_group() {
    if [ "${GITHUB_ACTIONS:-}" = true ]; then
        printf '::endgroup::\n'
    fi
}

stage_sample() {
    folder=$2
    # Use a FATX-compatible folder name for the C++ sample.
    if [ "$folder" = 'hello++' ]; then
        folder=hello-cpp
    fi
    case "$folder" in
        *[!a-zA-Z0-9_-]*)
            echo "Unsupported Xbox sample directory name: $folder" >&2
            exit 1
            ;;
    esac
    if [ "${#folder}" -gt 42 ]; then
        echo "Xbox sample directory name exceeds the FATX limit: $folder" >&2
        exit 1
    fi

    destination=$work/image/samples/$folder
    mkdir "$destination"
    make -C "$1" -j "$jobs" GEN_XISO= OUTPUT_DIR="../../image/samples/$folder" \
        NXDK_SDL=y "CFLAGS=${CFLAGS:-} -DXBDK_SAMPLE_BUNDLE" "CXXFLAGS=${CXXFLAGS:-} -DXBDK_SAMPLE_BUNDLE"
    test -s "$destination/default.xbe"
    printf '    {"%s", ".\\\\samples\\\\%s\\\\default.xbe"},\n' "$2" "$folder" >> "$work/sample-list.inc"
}

if [ "$mode" != standalone ]; then
    output=.work/samples
    mkdir -p "$output"
    work=$(mktemp -d "$output/build.XXXXXX")
    trap 'rm -rf -- "$work"' EXIT
    mkdir -p "$work/image/samples"
    # Keep the bundle's objects separate from the standalone builds.
    tar --exclude=bin --exclude='*.obj' --exclude='*.exe' --exclude='*.lib' \
        --exclude='*.d' --exclude='*.inl' --exclude='*.iso' -cf "$work/sources.tar" samples
    tar -xf "$work/sources.tar" -C "$work"
fi

found_samples=false
for directory in samples/*; do
    [ -f "$directory/Makefile" ] || continue
    name=${directory##*/}
    if [ "$name" = xbox_wireless ] && [ "${XBDK_BUILD_XBOX_WIRELESS:-0}" != 1 ]; then
        continue
    fi
    found_samples=true
    begin_group "Building sample $name"
    if [ "$mode" != bundle ]; then
        make -C "$directory" -j "$jobs"
    fi
    if [ "$mode" != standalone ]; then
        stage_sample "$work/$directory" "$name"
    fi
    end_group
done

if [ "$found_samples" = false ]; then
    echo 'No samples found.' >&2
    exit 1
fi
if [ "$mode" = standalone ]; then
    exit 0
fi

begin_group 'Building the sample launcher and archives'
cp pkgbuilds/ttf-vegur/LICENSE "$work/image/samples/sdl_ttf/vegur-license.txt"
cp "${XBOX_PACKAGE_PREFIX:?Set the installed package prefix}/share/licenses/driver-firmware/"*.txt \
    "$work/image/samples/bluetooth_gamepad/"
if [ "${XBDK_BUILD_XBOX_WIRELESS:-0}" = 1 ]; then
    cp "${XBOX_PACKAGE_PREFIX:?Set the installed package prefix}/share/licenses/xbox-wireless/"*.txt \
        "$work/image/samples/xbox_wireless/"
fi
cp samples/launcher.c "$work/launcher.c"
(
    cd "$work"
    make -f "$NXDK_DIR/Makefile" -j "$jobs" 'XBE_TITLE=XBDK\ Samples' \
        NXDK_PACKAGES=sdl3 SRCS=launcher.c OUTPUT_DIR=image GEN_XISO=xbdk-samples.iso
    cd image
    cmake -E tar cf ../xbdk-samples.zip --format=zip -- default.xbe samples
)
mv -f "$work/xbdk-samples.zip" "$work/xbdk-samples.iso" "$output/"
end_group
