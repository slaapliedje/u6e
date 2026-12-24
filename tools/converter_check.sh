#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# converter_check.sh BUILD U6DIR SEDIR MDDIR: the converters against the packs the bots play
# (docs/design/first_boot_convert.md, "Savage Empire and Martian Dreams, 2026-12-24").
# The PC installer's conversion, whose three steps CONVERT.TOS shares, must give the same bytes as `make world`,
# `world-se` and `world-md`. Without this check both left out SE's and MD's new-game state in every release up to
# 0.9.8, and nothing noticed. It works in BUILD/cvcheck and overwrites its own files there.
set -u
ROOT=$(pwd)
BUILD=$1

one() {
    key=$1
    from=$2
    want=$3
    dir="$ROOT/$BUILD/cvcheck/$key"
    mkdir -p "$dir"
    find "$from" -maxdepth 1 -type f -exec cp -t "$dir" {} +
    # `make world` adds ScummVM's optional roofs where it finds them (roof-extract): the same for the converter
    if [ "$key" = u6 ] && [ -f "$BUILD/roof_map_00.dat" ]; then cp "$BUILD/roof_map_00.dat" "$BUILD/roof_tiles.bmp" "$dir/"; fi
    (cd "$dir" && "$ROOT/$BUILD/u6e-install" --convert . "$key") || return 1
    cmp "$dir/U6.PAK" "$ROOT/$BUILD/$want" || { echo "FAILED: the converted $want is not the one the bots play"; return 1; }
    echo "ok   $want"
}

fail=0
one u6 "$2" U6.PAK || fail=1
one se "$3" SE.PAK || fail=1
one md "$4" MD.PAK || fail=1
cmp "$ROOT/$BUILD/cvcheck/u6/U6FE.PAK" "$ROOT/$BUILD/U6FE.PAK" || fail=1
# CONVERT.TOS runs the same three programs: mkworld must get all three lists there too
grep -q '"mkworld", src, "U6.TMP", "0", "0", "CV_OBB.TMP", "CV_OBL.TMP", "CV_INV.TMP"' tools/convert.c || { echo "FAILED: tools/convert.c does not pass mkworld the new-game state"; fail=1; }
if [ $fail = 0 ]; then echo "converter: ALL PASS"; else echo "converter: FAIL"; fi
exit $fail
