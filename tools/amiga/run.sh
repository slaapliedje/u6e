#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# tools/amiga/run.sh — drive the Amiga build in Amiberry, headless (docs/design/amiga_port.md, step 5).
#   run.sh suite OUTDIR PRG PAK SAVE TRIGGER DONE [TIMEOUT]
#       boot PRG on a folder holding PAK as U6.PAK, SAVE as SAVE.000 and a file TRIGGER (each may be "-"), wait until
#       CONSOLE.TXT holds DONE (or TIMEOUT s), then OUTDIR/console.txt = the console text (CR removed)
#   run.sh shots OUTDIR MOUNTDIR SECONDS [EVERY]     boot MOUNTDIR (a prepared game folder), screenshot every EVERY s
#   run.sh keys OUTDIR MOUNTDIR BOOTSECS KEY...      boot, wait, then send each xdotool KEY (or sleep:N), a shot after each
# A game folder boots through a one-line S/Startup-Sequence that runs DH0:U6E (written here if missing).
# Amiberry: the flatpak (com.blitterstudio.amiberry), on its own Xvfb ($AMIGA_DISPLAY, default :151). Its X11
# socket is shared only when no Wayland session shows, hence env -u WAYLAND_DISPLAY + --socket=x11. Only the
# amiberry started on that display is ever stopped. Kickstart 3.x ROM: $AMIGA_KICK.
# The flatpak sees the host's files but has its own /tmp and /var/tmp: the game folder must live elsewhere
# (the build folder is fine), and the config goes to ~/.cache/u6e-amiga/.
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
D=${AMIGA_DISPLAY:-:151}; KICK=${AMIGA_KICK:-$HOME/Amiberry/ROMs/kicka1200.rom}
mine() { for p in $(pgrep -x amiberry); do tr '\0' '\n' < /proc/$p/environ 2>/dev/null | grep -qx "DISPLAY=$D" && echo $p; done; }
stop() { for p in $(mine); do kill $p; done; sleep 1; for p in $(mine); do kill -9 $p; done; }
xvfb() { [ -e /tmp/.X11-unix/X${D#:} ] || { Xvfb $D -screen 0 1024x768x24 -nolisten tcp >/dev/null 2>&1 & sleep 1; }; }
boot() {   # boot MOUNTDIR OUTDIR
    mkdir -p "$1/S" "$2"; [ -f "$1/S/Startup-Sequence" ] || printf 'DH0:U6E >DH0:OUT.TXT\n' > "$1/S/Startup-Sequence"
    CFG=${XDG_CACHE_HOME:-$HOME/.cache}/u6e-amiga/run${D#:}.uae; mkdir -p "$(dirname "$CFG")"
    sed -e "s|@KICK@|$KICK|" -e "s|@MOUNT@|$1|" "$HERE/a1200.uae.in" > "$CFG"; cp "$CFG" "$2/run.uae"
    xvfb; stop
    ( env -u WAYLAND_DISPLAY DISPLAY=$D flatpak run --socket=x11 --nosocket=wayland --env=SDL_VIDEODRIVER=x11 \
        --env=SDL_AUDIODRIVER=dummy com.blitterstudio.amiberry --log --config "$CFG" -G >"$2/amiberry.log" 2>&1 & )
}
shot() { DISPLAY=$D import -window root "$1" 2>/dev/null; }
mode=${1:?mode}; shift
case $mode in
suite)
    O=$1; PRG=$2; PAK=$3; SAVE=$4; TRIG=$5; DONE=$6; TMO=${7:-1200}; M=$O/mount
    rm -rf "${O:?}"; mkdir -p "$M"
    cp "$PRG" "$M/U6E"; [ "$PAK" != - ] && cp "$PAK" "$M/U6.PAK"; [ "$SAVE" != - ] && cp "$SAVE" "$M/SAVE.000"
    [ "$TRIG" != - ] && printf x > "$M/$TRIG"
    t0=$(date +%s); boot "$M" "$O"; st=timeout
    while [ $(( $(date +%s) - t0 )) -lt "$TMO" ]; do sleep 5
        if grep -aq "$DONE" "$M/CONSOLE.TXT" 2>/dev/null; then sleep 3; st=done; break; fi; done
    shot "$O/last.png"; stop
    tr -d '\r' < "$M/CONSOLE.TXT" > "$O/console.txt" 2>/dev/null
    echo "amiga suite $(basename "$O"): $st after $(( $(date +%s) - t0 )) s"; [ $st = done ] ;;
shots)
    O=$1; M=$2; S=${3:-60}; E=${4:-5}; boot "$M" "$O"; t=0
    while [ $t -lt "$S" ]; do sleep "$E"; t=$((t+E)); shot "$O/s$(printf %03d $t).png"; done; stop ;;
keys)
    O=$1; M=$2; B=${3:-40}; shift 3; boot "$M" "$O"; sleep "$B"
    W=$(DISPLAY=$D xwininfo -root -tree | grep -io '0x[0-9a-f]* "Amiberry' | head -1 | cut -d' ' -f1)
    shot "$O/k00_boot.png"; i=0
    for k in "$@"; do i=$((i+1))
        if [ "${k#sleep:}" != "$k" ]; then sleep "${k#sleep:}"; continue; fi
        DISPLAY=$D xdotool windowfocus --sync "$W" 2>/dev/null || DISPLAY=$D xdotool windowfocus "$W"
        DISPLAY=$D xdotool key --clearmodifiers "$k"; sleep 1.5; shot "$O/k$(printf %02d $i)_$k.png"
    done; stop ;;
*) echo "run.sh: suite | shots | keys" >&2; exit 2 ;;
esac
