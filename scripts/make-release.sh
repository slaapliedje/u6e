#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Build the player's release zip: the programs and CONVERT.TOS, no game data. The player copies their
# DOS files next to them and the game converts them at first start (docs/design/first_boot_convert.md).
# usage: scripts/make-release.sh [version]     -> build/u6e-<version>.zip
set -eu
BUILD=${BUILD:-build}
VER=${1:-$(git rev-parse --short HEAD)}
OUT=$BUILD/release/u6e-$VER
STRIP=${STRIP:-m68k-atari-mint-strip}
PRG_BUILD=${PRG_BUILD:-$BUILD}     # where the programs come from (make release: the U6E_RELEASE build)

# one folder per game: each game's programs carry only its own code (make release, U6E_GAME), and
# CONVERT.TOS (which converts any of the three) beside them
rm -rf "${OUT:?}"; mkdir -p "$OUT"
for g in u6:ULTIMA6 se:SAVAGE md:MARTIAN; do
    D="$OUT/${g#*:}"; mkdir -p "$D"
    for f in game.prg:GAME.PRG gamest.prg:GAMEST.PRG gamevc.prg:GAMEVC.PRG; do
        "$STRIP" -o "$D/${f#*:}" "$PRG_BUILD/${g%:*}/${f%:*}"
    done
    "$STRIP" -o "$D/CONVERT.TOS" "$PRG_BUILD/CONVERT.TOS"
done
sed 's/$/\r/' LICENSE > "$OUT/LICENSE.TXT"
sed -e "s/@VER@/$VER/" -e 's/$/\r/' scripts/release-readme.txt > "$OUT/README.TXT"

# only what is listed here may go out: the zip is public, the player's data is not
for f in "$OUT"/* "$OUT"/*/*; do
    case "${f#"$OUT"/}" in ULTIMA6|SAVAGE|MARTIAN|LICENSE.TXT|README.TXT) ;;
    ULTIMA6/*|SAVAGE/*|MARTIAN/*) case "${f##*/}" in GAME.PRG|GAMEST.PRG|GAMEVC.PRG|CONVERT.TOS) ;;
        *) echo "unexpected file in release: $f" >&2; exit 1 ;; esac ;;
    *) echo "unexpected file in release: $f" >&2; exit 1 ;; esac
done
rm -f "$BUILD/u6e-$VER.zip"
(cd "$OUT" && zip -q -X -9 -r "../../u6e-$VER.zip" ./*)
ls -l "$BUILD/u6e-$VER.zip"
