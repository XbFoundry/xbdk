#!/usr/bin/env bash
set -euo pipefail

fixture=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

if [[ ${RUNNER_OS:-} == Windows && ${1:-} != --use-activated-sdk ]]; then
    # Exercise an SDK path long enough to exceed the llvm-lib command-line limit.
    worktree=$work/workspace-for-building-an-xbox-project-from-the-installed-sdk-packages
    mkdir -- "$worktree"
    export NXDK_DIR=$worktree/sdk
    bash "$XBOX_PACKAGE_PREFIX/share/xbdk/prepare-sdk.sh" "$NXDK_DIR"
    eval "$("$NXDK_DIR/bin/activate" -s)"
fi

cp -- "$fixture/Makefile" "$fixture/main.cpp" "$work/"
cd -- "$work"
make -j 4
"$NXDK_DIR/tools/extract-xiso/build/extract-xiso" -l installed-sdk.iso > iso-contents.txt
grep -F 'default.xbe' iso-contents.txt
[[ ! -e $XBOX_PACKAGE_PREFIX/share/xbdk/sdk/lib/pdclib.lib ]]
[[ ! -d $XBOX_PACKAGE_PREFIX/share/xbdk/sdk/tools/extract-xiso/build ]]
