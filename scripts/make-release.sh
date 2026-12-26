#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Build the player's release zip: the programs and CONVERT.TOS, no game data. The player copies their
# DOS files next to them and the game converts them at first start (docs/design/first_boot_convert.md).
# The PC installer (docs/design/pc_installer.md) goes at the top: U6E-INSTALL.EXE for Windows, u6e-install-linux for Linux.
# It installs for the Atari, and for the Amiga when the package holds the Amiga's programs.
# With RELEASE_AMIGA=1 each game folder also holds the Amiga's programs (U6E for a 68020 or better, U6E68000) and converter (CONVERT), with
# Workbench icons made by tools/amiga/mkicon.py, and each folder has a drawer icon (docs/design/amiga_port.md,
# step 6); the README keeps its "#A " lines (the Amiga's) instead of its "#N " lines.
# usage: [RELEASE_AMIGA=1] scripts/make-release.sh [version]     -> build/u6e-<version>.zip
set -eu
BUILD=${BUILD:-build}
VER=${1:-$(git rev-parse --short HEAD)}
OUT=$BUILD/release/u6e-$VER
STRIP=${STRIP:-m68k-atari-mint-strip}
A68K_BUILD=${A68K_BUILD:-$BUILD/rel68k}   # and the 68000 Amiga's (make release)
PRG_BUILD=${PRG_BUILD:-$BUILD}     # where the programs come from (make release: the U6E_RELEASE build)
AMIGA=${RELEASE_AMIGA:-0}

# one folder per game: each game's programs carry only its own code (make release, U6E_GAME), and
# CONVERT.TOS (which converts any of the three) beside them; the same for the Amiga (already stripped)
rm -rf "${OUT:?}"; mkdir -p "$OUT"
for g in u6:ULTIMA6 se:SAVAGE md:MARTIAN; do
    D="$OUT/${g#*:}"; mkdir -p "$D"
    for f in game.prg:GAME.PRG gamest.prg:GAMEST.PRG gamevc.prg:GAMEVC.PRG; do
        "$STRIP" -o "$D/${f#*:}" "$PRG_BUILD/${g%:*}/${f%:*}"
    done
    "$STRIP" -o "$D/CONVERT.TOS" "$PRG_BUILD/CONVERT.TOS"
    [ "$AMIGA" = 1 ] || continue
    cp "$PRG_BUILD/${g%:*}/amiga/U6E" "$D/U6E"
    cp "$A68K_BUILD/${g%:*}/amiga/U6E" "$D/U6E68000"
    cp "$PRG_BUILD/amiga/CONVERT" "$D/CONVERT"
    chmod 755 "$D/U6E" "$D/U6E68000" "$D/CONVERT"       # the zip keeps the x bit; a host folder mounted on an Amiga needs it
    python3 tools/amiga/mkicon.py tool "$D/U6E.info"
    python3 tools/amiga/mkicon.py tool "$D/U6E68000.info"
    python3 tools/amiga/mkicon.py convert "$D/CONVERT.info"
    python3 tools/amiga/mkicon.py drawer "$OUT/${g#*:}.info"
done
cp "$PRG_BUILD/u6e-install.exe" "$OUT/U6E-INSTALL.EXE"
cp "$PRG_BUILD/u6e-install" "$OUT/u6e-install-linux"; chmod 755 "$OUT/u6e-install-linux"
sed 's/$/\r/' LICENSE > "$OUT/LICENSE.TXT"
if [ "$AMIGA" = 1 ]; then keep=A drop=N; else keep=N drop=A; fi
sed -e "/^#$drop\( \|\$\)/d" -e "s/^#$keep //" -e "s/^#$keep\$//" -e "s/@VER@/$VER/" -e 's/$/\r/' \
    scripts/release-readme.txt > "$OUT/README.TXT"

# only what is listed here may go out: the zip is public, the player's data is not
for f in "$OUT"/* "$OUT"/*/*; do
    case "${f#"$OUT"/}" in ULTIMA6|SAVAGE|MARTIAN|ULTIMA6.info|SAVAGE.info|MARTIAN.info|LICENSE.TXT|README.TXT|U6E-INSTALL.EXE|u6e-install-linux) ;;
    ULTIMA6/*|SAVAGE/*|MARTIAN/*) case "${f##*/}" in GAME.PRG|GAMEST.PRG|GAMEVC.PRG|CONVERT.TOS) ;;
        U6E|U6E.info|U6E68000|U6E68000.info|CONVERT|CONVERT.info) [ "$AMIGA" = 1 ] || { echo "Amiga file in an Atari release: $f" >&2; exit 1; } ;;
        *) echo "unexpected file in release: $f" >&2; exit 1 ;; esac ;;
    *) echo "unexpected file in release: $f" >&2; exit 1 ;; esac
done
rm -f "$BUILD/u6e-$VER.zip"
(cd "$OUT" && zip -q -X -9 -r "../../u6e-$VER.zip" ./*)
ls -l "$BUILD/u6e-$VER.zip"
