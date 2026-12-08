#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
root=$(cd -- "$source_dir/../../.." && pwd)
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

bonds_dir=$root/lib/usb/libusbohci_xbox
flags=(-std=c11 -Wall -Wextra -Werror "-I$source_dir/include" "-I$root/lib" "-I$bonds_dir")

"${CC:-cc}" "${flags[@]}" -Dmalloc=bt_test_malloc -c "$bonds_dir/bt_bonds.c" -o "$work/bt_bonds.o"
"${CC:-cc}" "${flags[@]}" "$source_dir/bt_bonds_test.c" "$work/bt_bonds.o" -o "$work/bt_bonds_test"
(cd -- "$work" && ./bt_bonds_test)
