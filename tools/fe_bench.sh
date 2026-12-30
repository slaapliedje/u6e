#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# tools/fe_bench.sh BUILD MACHINE(st|tt) — how fast Ultima VI's opening program runs: the story (INTRO.REQ), the creation
# from the wood on and the gargoyles' scene (CHARGEN.REQ) on an emulated 4 MB machine at its own speed (the emulator runs
# ahead, the game's clock does not know), with a program built with -DFEPROF: one line a motion, how many times it was
# drawn and the milliseconds each took (render/u6_front.h). `make bench-front-end`.
set -u
B=${1:?build folder with the program and the packs}; M=${2:?st or tt}; T=${TMO:-420}; O=$(mktemp -d "${TMPDIR:-/var/tmp}/fe_bench.XXXXXX")
case $M in
st) P=gamest.prg; OPT=(--machine st --memsize 4 --monitor rgb --tos "${TOS_ST:-/usr/share/hatari/tos104us.img}") ;;
tt) P=game.prg; OPT=(--machine tt --memsize 4 --ttram 0 --addr24 off --monitor vga --tos "${TOS_TT:-/usr/share/hatari/tos306us.img}") ;;
*) echo "fe_bench.sh: st or tt" >&2; exit 2 ;;
esac
for q in INTRO.REQ CHARGEN.REQ; do
    d=$O/$q; mkdir -p "$d/hd"; cp "$B/fep/$P" "$B/U6.PAK" "$B/U6FE.PAK" "$d/hd/"; printf 0 > "$d/hd/$q"; : > "$d/cfg"
    env -u WAYLAND_DISPLAY -u DISPLAY SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout -s KILL "$T" "${HATARI:-hatari}" -c "$d/cfg" "${OPT[@]}" \
        --harddrive "$d/hd" --auto "C:\\$P" --fast-boot on --fast-forward on --sound off --drive-a off --drive-b off --statusbar off \
        --drive-led off --confirm-quit off --conout 2 > "$d/con.txt" 2>&1 < /dev/null & h=$!
    while kill -0 $h 2>/dev/null; do sleep 1; grep -aq "FEP end" "$d/con.txt" && break; done
    kill -9 $h 2>/dev/null; wait $h 2>/dev/null
    echo "== $M $q"; tr -d '\r' < "$d/con.txt" | grep -a "^FEP " | grep -v "FEP end"
done
rm -rf "${O:?}"
