#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# run.sh DRIVE OUT: does the ST show whole pictures? (docs/design/palette_lowcolor.md, "Every frame looked at")
# DRIVE holds an installed Ultima VI for the ST (GAMEST.PRG and its files, no MENU.REQ: it starts in play).
# Hatari records every frame it draws of (1) the game standing still, (2) a talk standing still and, in real time, (3) a talk opened and
# closed. odd.py then counts the frames that show anything but a whole picture. The system tick drifts against the
# frame with a period of about 19 s, so the still recordings run well past that.
# MACH (megaste), TOS (2.06 US) and SECS (120, the still recordings) can be set.
set -u
HERE=$(cd "$(dirname "$0")" && pwd); DRIVE=$1; OUT=$2; SECS=${SECS:-120}; MACH=${MACH:-megaste}; TOS=${TOS:-/usr/share/hatari/tos206us.img}
rm -rf "${OUT:?}"; mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd); : > "$OUT/empty.cfg"
one() {   # one NAME: a run of its own
    local O="$OUT/$1" F="$OUT/$1/fifo"; mkdir -p "$O"; cp -r "$DRIVE" "$O/hd"
    env -u WAYLAND_DISPLAY -u DISPLAY SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout -s KILL $((SECS+240)) \
        hatari -c "$OUT/empty.cfg" --machine "$MACH" --memsize 4 --monitor rgb --tos "$TOS" --harddrive "$O/hd" --auto 'C:\GAMEST.PRG' \
        --fast-boot on --fast-forward on --sound off --drive-a off --drive-b off --statusbar off --drive-led off --confirm-quit off \
        --avi-vcodec png --avi-file "$O/r.avi" --screenshot-dir "$O" --cmd-fifo "$F" > "$O/con.txt" 2>&1 < /dev/null &
    local H=$!; for _ in $(seq 40); do [ -p "$F" ] && break; sleep 0.5; done
    snd() { timeout 3 sh -c "echo '$1' > $F"; }; key() { snd "hatari-event keypress $1"; sleep 0.5; }
    sleep 50                                                      # the boot, in fast forward
    if [ "$1" != play ]; then key 20; key 77; key 80; sleep 1; fi        # T)alk, the crosshair onto Dupre
    if [ "$1" = talk ]; then key 28; sleep 5; key 57; sleep 3; fi
    if [ "$1" = open ]; then snd "hatari-option --fast-forward off"; sleep 1; fi
    snd "hatari-shortcut recanim"; sleep 0.5
    if [ "$1" = open ]; then key 28; sleep 9; key 57; sleep 4; key 48; key 21; key 18; key 28; sleep 7; key 57; sleep 14   # greeting, "bye", the closing key
    else sleep "$SECS"; fi
    snd "hatari-shortcut recanim"; sleep 1; kill -9 $H 2>/dev/null; wait $H 2>/dev/null; rm -rf "$O/hd"
}
for r in play talk open; do one $r 2>/dev/null & done; wait
rc=0; python3 -I "$HERE/odd.py" still "$OUT/play/r.avi" "$OUT/play.png" || rc=1
python3 -I "$HERE/odd.py" still "$OUT/talk/r.avi" "$OUT/talk.png" || rc=1
python3 -I "$HERE/odd.py" talk "$OUT/open/r.avi" "$OUT/open.png" || rc=1
[ $rc = 0 ] && echo "ST frames: ALL PASS" || echo "ST frames: FAIL (the frames: $OUT/*.png)"
exit $rc
