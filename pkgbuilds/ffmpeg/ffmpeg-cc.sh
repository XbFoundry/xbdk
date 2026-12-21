#!/usr/bin/env sh
# Adapt nxdk-cc for FFmpeg's configure probes and cross-build.
set -eu

# The recipe installs this wrapper next to the port's compatibility headers.
port=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)

# Skip link flags for compile, preprocess, assembly output, and dependency-only calls.
link=1
for argument in "$@"; do
    case $argument in
        -c|-E|-S|-M|-MM) link=0 ;;
    esac
done

# Link test programs with a main entry point and the SDK libraries normally
# supplied by the SDK Makefile.
if [ "$link" -eq 1 ]; then
    set -- "$@" -Wl,-entry:main,-subsystem:windows \
        "$NXDK_DIR/lib/pdclib.lib" "$NXDK_DIR/lib/xboxrt.lib" \
        "$NXDK_DIR/lib/winapi.lib" "$NXDK_DIR/lib/nxdk_hal.lib" \
        "$NXDK_DIR/lib/xboxkrnl.lib"
fi

# Use plain LLD for configure's test executables.
# Hide desktop Windows macros and preload FFmpeg's Xbox compatibility header.
exec nxdk-cc -fuse-ld=lld -U_WIN32 -UWIN32 -I"$port" -include "$port/compat.h" "$@"
