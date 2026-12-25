#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# talk_frames.sh DRIVE OUT: does a talk open and close in one frame on an original-chipset Amiga? (docs/design/amiga_port.md)
# DRIVE holds an installed Ultima VI for the Amiga (U6E and its files, no MENU.REQ: it starts in play). On the A500 (68000, 16 colours) and
# the ecs machine (68020, 32 colours) the screen is recorded at 25 frames a second while a talk to Dupre opens and closes;
# talk_frames.py then wants the picture to change as a whole exactly twice. OUT/NAME/talk.png shows the face.
# Needs what run.sh needs, and ffmpeg, python3 with numpy.
set -u
HERE=$(cd "$(dirname "$0")" && pwd); DRIVE=$1; OUT=$2; rm -rf "${OUT:?}"; mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd)
one() {   # one MACHINE DISPLAY BOOTSECS
    local O="$OUT/$1" W X Y; export AMIGA_MACHINE=$1 AMIGA_DISPLAY=$2 DISPLAY=$2; mkdir -p "$O"; cp -r "$DRIVE" "$O/hd"
    bash "$HERE/run.sh" start "$O/hd" "$O" || return; sleep "$3"
    W=$(xwininfo -root -tree | grep -io '0x[0-9a-f]* "Amiberry' | head -1 | cut -d' ' -f1)
    eval "$(xwininfo -id "$W" | awk '/Absolute upper-left X/{print "X=" $4} /Absolute upper-left Y/{print "Y=" $4}')"
    k() { xdotool windowfocus "$W"; xdotool keydown "$1"; sleep 0.12; xdotool keyup "$1"; sleep "${2:-1.5}"; }
    ffmpeg -v error -y -f x11grab -framerate 25 -draw_mouse 0 -video_size 720x540 -i "$DISPLAY+$X,$Y" -t 60 -c:v libx264rgb -crf 0 -preset ultrafast "$O/r.mkv" < /dev/null &
    local F=$!; sleep 1; k t; k Right; k Down; k Return 14; k space 6; k b; k y; k e; k Return 10; k space 8
    wait $F; bash "$HERE/run.sh" stop; rm -rf "$O/hd"
    ffmpeg -v error -y -ss 20 -i "$O/r.mkv" -frames:v 1 "$O/talk.png"
}
(one a500 :157 120) & (one ecs :158 60) & wait
rc=0; for m in a500 ecs; do python3 -I "$HERE/talk_frames.py" "$OUT/$m/r.mkv" || rc=1; done
[ $rc = 0 ] && echo "Amiga talk: ALL PASS" || echo "Amiga talk: FAIL ($OUT)"
exit $rc
