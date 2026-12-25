#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# tools/amiga/run.sh — drive the Amiga build in Amiberry, headless (docs/design/amiga_port.md, step 5).
#   run.sh suite OUTDIR PRG PAK SAVE TRIGGER DONE [TIMEOUT]
#       boot PRG on a folder holding PAK as U6.PAK, SAVE as SAVE.000 and a file TRIGGER (each may be "-"), wait until
#       CONSOLE.TXT holds DONE (or TIMEOUT s), then OUTDIR/console.txt = the console text (CR removed)
#   run.sh until OUTDIR MOUNTDIR FILE PATTERN [TIMEOUT]   boot MOUNTDIR (a prepared folder with its own
#       S/Startup-Sequence), wait until MOUNTDIR/FILE holds PATTERN (or TIMEOUT s), screenshot, stop
#   run.sh shots OUTDIR MOUNTDIR SECONDS [EVERY]     boot MOUNTDIR (a prepared game folder), screenshot every EVERY s
#   run.sh start MOUNTDIR OUTDIR    boot MOUNTDIR, capture the mouse and return: the caller drives it (the bot,
#       tools/bot/u6bot.py: keys by xdotool on $AMIGA_DISPLAY, reports from MOUNTDIR/CONSOLE.TXT); run.sh stop ends it
#   run.sh keys OUTDIR MOUNTDIR BOOTSECS STEP...     boot, wait, then each STEP: an xdotool key name, sleep:N,
#       move:DX,DY (relative host pixels), click or rclick (held 0.3 s: Amiberry samples the button per frame);
#       a screenshot after each. The mouse is captured by a click at the window centre 4 s after launch.
# AMIGA_EXTRA="FILE..." (suite): more files for the game folder, e.g. song files.
#   run.sh sys SRC      make the graphics-card machine's system drive ($AMIGA_SYS) from SRC, a Workbench 3.2 folder
#       with Picasso96 installed (its LIBS:Picasso96/uaegfx.card and DEVS:Monitors/uaegfx): the system folders
#       are copied and S/Startup-sequence becomes ours (ENV: and T: in RAM:, the uaegfx monitor, then DH0:U6E;
#       or, when the game folder holds WB.REQ: RexxMast, LoadWB, then Execute DH0:WB.REQ, which can drive
#       Workbench over ARexx, e.g. SYS:Rexxc/RX "ADDRESS WORKBENCH; ICON WINDOW 'U6E:' NAMES U6E OPEN")
# AMIGA_MACHINE=a1200 (default: AGA, tools/amiga/a1200.uae.in), ecs (A600 chipset + 68020, ecs.uae.in) or rtg (the
#   ecs machine plus Amiberry's UAE graphics card, rtg.uae.in; boots from $AMIGA_SYS, the game folder is still DH0:),
#   or a1200wb / a500wb (the A1200 / a 68000 booting Workbench from $AMIGA_SYS, for the icons and a Workbench start).
#   or a500 (a 68000 at 7 MHz, cycle-exact, ECS, 1 MB chip + 8 MB fast).
# AMIGA_CPU_SPEED=max: the CPU unthrottled (cpu_speed=max; the machine's file says real), as an accelerated machine;
#   the a500 then is not cycle-exact, but still a 68000 that faults on odd word addresses.
# AMIGA_FAST=N, AMIGA_CHIP=N: other fast RAM (MB) and Chip RAM (in 512 KB) than the machine's file has.
# AMIGA_MIDIOUT=NAME: the serial port's MIDI goes to that host MIDI port (an ALSA port name, e.g. aseqdump's).
# AMIGA_SOUND=FILE (a path the flatpak can see, e.g. under ~/.cache) records the sound; unset = silent.
# A game folder boots through a one-line S/Startup-Sequence that runs DH0:U6E (written here if missing).
# Amiberry: the flatpak (com.blitterstudio.amiberry), on its own Xvfb ($AMIGA_DISPLAY, default :151). Its X11
# socket is shared only when no Wayland session shows, hence env -u WAYLAND_DISPLAY + --socket=x11. Only the
# amiberry started on that display is ever stopped. Kickstart 3.x ROM: $AMIGA_KICK.
# The flatpak sees the host's files but has its own /tmp and /var/tmp: the game folder must live elsewhere
# (the build folder is fine), and the config goes to ~/.cache/u6e-amiga/.
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
D=${AMIGA_DISPLAY:-:151}; MACH=${AMIGA_MACHINE:-a1200}
case $MACH in ecs|a500|a500wb) DEFKICK=$HOME/Amiberry/ROMs/CDTVA500A600A2000.47.115.rom ;; *) DEFKICK=$HOME/Amiberry/ROMs/kicka1200.rom ;; esac
case $MACH in rtg) DEFKICK=$HOME/Amiberry/ROMs/CDTVA500A600A2000.47.115.rom ;; esac
KICK=${AMIGA_KICK:-$DEFKICK}
SYSD=${AMIGA_SYS:-${XDG_CACHE_HOME:-$HOME/.cache}/u6e-amiga/sys}
mine() { for p in $(pgrep -x amiberry); do tr '\0' '\n' < /proc/$p/environ 2>/dev/null | grep -qx "DISPLAY=$D" && echo $p; done; }
stop() { for p in $(mine); do kill $p; done; sleep 1; for p in $(mine); do kill -9 $p; done; }
xvfb() { [ -e /tmp/.X11-unix/X${D#:} ] || { Xvfb $D -screen 0 1024x768x24 -nolisten tcp >/dev/null 2>&1 & sleep 1; }; }
boot() {   # boot MOUNTDIR OUTDIR
    mkdir -p "$1/S" "$2"; [ -f "$1/S/Startup-Sequence" ] || printf 'DH0:U6E >DH0:OUT.TXT\n' > "$1/S/Startup-Sequence"
    CFG=${XDG_CACHE_HOME:-$HOME/.cache}/u6e-amiga/run${D#:}.uae; mkdir -p "$(dirname "$CFG")"
    if grep -q @SYS@ "$HERE/$MACH.uae.in" && [ ! -f "$SYSD/S/Startup-sequence" ]; then
        echo "run.sh: no system drive at $SYSD (run.sh sys SRC first)" >&2; exit 2; fi
    sed -e "s|@KICK@|$KICK|" -e "s|@MOUNT@|$1|" -e "s|@SYS@|$SYSD|" "$HERE/$MACH.uae.in" > "$CFG"
    [ -n "${AMIGA_CPU_SPEED:-}" ] && sed -i "s/^cpu_speed=.*/cpu_speed=$AMIGA_CPU_SPEED/" "$CFG"
    # a cycle-exact CPU cannot run unthrottled; cpu_compatible keeps a 68000's address errors
    [ "${AMIGA_CPU_SPEED:-}" = max ] && sed -i "s/^cycle_exact=true/cycle_exact=false\ncpu_compatible=true/" "$CFG"
    [ -n "${AMIGA_FAST:-}" ] && sed -i "s/^fastmem_size=.*/fastmem_size=$AMIGA_FAST/" "$CFG"
    [ -n "${AMIGA_CHIP:-}" ] && sed -i "s/^chipmem_size=.*/chipmem_size=$AMIGA_CHIP/" "$CFG"
    [ -n "${AMIGA_MIDIOUT:-}" ] && printf 'amiberry.midiout_device_name=%s\nmidiout_device_name=%s\n' "$AMIGA_MIDIOUT" "$AMIGA_MIDIOUT" >> "$CFG"
    cp "$CFG" "$2/run.uae"
    xvfb; stop
    # sound: SDL3 reads SDL_AUDIO_DRIVER (SDL2's SDL_AUDIODRIVER is ignored): silent by default; with AMIGA_SOUND set,
    # SDL's disk driver writes Paula's output there (raw, the format Amiberry opens: 44100 Hz, 2 x float32 here)
    if [ -n "${AMIGA_SOUND:-}" ]; then SND="--env=SDL_AUDIO_DRIVER=disk --env=SDL_AUDIO_DISK_OUTPUT_FILE=$AMIGA_SOUND"
    else SND="--env=SDL_AUDIO_DRIVER=dummy"; fi
    ( env -u WAYLAND_DISPLAY DISPLAY=$D flatpak run --socket=x11 --nosocket=wayland --env=SDL_VIDEODRIVER=x11 \
        $SND com.blitterstudio.amiberry --log --config "$CFG" -G >"$2/amiberry.log" 2>&1 & )
}
shot() { DISPLAY=$D import -window root "$1" 2>/dev/null; }
# capture the mouse before the game starts: Amiberry's first click in the window grabs the host
# pointer, and from then on only RELATIVE host moves reach the Amiga (OpenUA's finding). Sets W, the window.
capture() {
    sleep 4; W=
    for _ in $(seq 60); do         # (a busy host shows the window late; xwininfo with an empty id would wait for a click)
        W=$(DISPLAY=$D xwininfo -root -tree | grep -io '0x[0-9a-f]* "Amiberry' | head -1 | cut -d' ' -f1)
        [ -n "$W" ] && break; sleep 0.5; done
    [ -n "$W" ] || { echo "run.sh: no Amiberry window on $D" >&2; stop; exit 2; }
    G=$(DISPLAY=$D xwininfo -id "$W" | awk '/Absolute upper-left X/{x=$4} /Absolute upper-left Y/{y=$4} /Width/{w=$2} /Height/{h=$2} END{print x+w/2, y+h/2}')
    DISPLAY=$D xdotool windowfocus "$W"; DISPLAY=$D xdotool mousemove $G
    DISPLAY=$D xdotool mousedown 1; sleep 0.3; DISPLAY=$D xdotool mouseup 1
}
mode=${1:?mode}; shift
case $mode in
suite)
    O=$1; PRG=$2; PAK=$3; SAVE=$4; TRIG=$5; DONE=$6; TMO=${7:-1200}; M=$O/mount
    rm -rf "${O:?}"; mkdir -p "$M"
    cp "$PRG" "$M/U6E"; [ "$PAK" != - ] && cp "$PAK" "$M/U6.PAK"; [ "$SAVE" != - ] && cp "$SAVE" "$M/SAVE.000"
    [ "$TRIG" != - ] && printf x > "$M/$TRIG"
    for f in ${AMIGA_EXTRA:-}; do cp "$f" "$M/"; done
    t0=$(date +%s); boot "$M" "$O"; st=timeout
    while [ $(( $(date +%s) - t0 )) -lt "$TMO" ]; do sleep 5
        if grep -aq "$DONE" "$M/CONSOLE.TXT" 2>/dev/null; then sleep 3; st=done; break; fi; done
    shot "$O/last.png"; stop
    tr -d '\r' < "$M/CONSOLE.TXT" > "$O/console.txt" 2>/dev/null
    echo "amiga suite $(basename "$O"): $st after $(( $(date +%s) - t0 )) s"; [ $st = done ] ;;
until)
    # until OUTDIR MOUNTDIR FILE PATTERN [TIMEOUT]: boot MOUNTDIR (a prepared folder with its own
    # S/Startup-Sequence), wait until MOUNTDIR/FILE holds PATTERN, screenshot, stop
    O=$1; M=$2; F=$3; P=$4; TMO=${5:-1800}; t0=$(date +%s); boot "$M" "$O"; st=timeout
    while [ $(( $(date +%s) - t0 )) -lt "$TMO" ]; do sleep 5
        if grep -aq "$P" "$M/$F" 2>/dev/null; then sleep 3; st=done; break; fi; done
    shot "$O/last.png"; stop
    echo "amiga until $(basename "$O"): $st after $(( $(date +%s) - t0 )) s"; [ $st = done ] ;;
shots)
    O=$1; M=$2; S=${3:-60}; E=${4:-5}; boot "$M" "$O"; t=0
    while [ $t -lt "$S" ]; do sleep "$E"; t=$((t+E)); shot "$O/s$(printf %03d $t).png"; done; stop ;;
keys)
    O=$1; M=$2; B=${3:-40}; shift 3; boot "$M" "$O"; capture
    sleep $((B > 4 ? B - 4 : 1)); shot "$O/k00_boot.png"; i=0
    for k in "$@"; do i=$((i+1))
        case $k in
        sleep:*) sleep "${k#sleep:}"; continue ;;
        move:*)  m=${k#move:}; DISPLAY=$D xdotool mousemove_relative -- "${m%,*}" "${m#*,}"; sleep 0.6 ;;
        click)   DISPLAY=$D xdotool mousedown 1; sleep 0.3; DISPLAY=$D xdotool mouseup 1; sleep 1.2 ;;
        rclick)  DISPLAY=$D xdotool mousedown 3; sleep 0.3; DISPLAY=$D xdotool mouseup 3; sleep 1.2 ;;
        *)       DISPLAY=$D xdotool windowfocus --sync "$W" 2>/dev/null || DISPLAY=$D xdotool windowfocus "$W"
                 DISPLAY=$D xdotool key --clearmodifiers "$k"; sleep 1.5 ;;
        esac
        shot "$O/k$(printf %02d $i)_$(echo "$k" | tr ':,' '__').png"
    done; stop ;;
start)
    boot "${1:?MOUNTDIR}" "${2:?OUTDIR}"; capture ;;
stop) stop ;;
sys)
    SRC=${1:?Workbench 3.2 folder with Picasso96}
    [ -f "$SRC/Libs/Picasso96/uaegfx.card" ] && [ -f "$SRC/Devs/Monitors/uaegfx" ] || {
        echo "run.sh sys: $SRC has no Picasso96 uaegfx (Libs/Picasso96/uaegfx.card, Devs/Monitors/uaegfx)" >&2; exit 2; }
    rm -rf "${SYSD:?}"; mkdir -p "$SYSD"
    for d in C Classes Devs Expansion Fonts L Libs Locale Prefs Rexxc S Storage System T Tools Utilities WBStartup; do
        [ -d "$SRC/$d" ] && cp -a "$SRC/$d" "$SYSD/"; done
    cp -a "$SRC"/Disk.info* "$SYSD/" 2>/dev/null
    rm -f "$SYSD"/S/Startup-[Ss]equence*
    printf '%s\n' 'C:MakeDir >NIL: RAM:ENV RAM:T RAM:Clipboards' 'Assign >NIL: ENV: RAM:ENV' 'Assign >NIL: T: RAM:T' \
        'Assign >NIL: ENVARC: SYS:Prefs/Env-Archive' 'C:Copy >NIL: ENVARC: RAM:ENV ALL NOREQ QUIET' \
        'Assign >NIL: LOCALE: SYS:Locale' 'Assign >NIL: LIBS: SYS:Classes ADD' 'Assign >NIL: REXX: S:' \
        'Assign >NIL: HELP: LOCALE:Help DEFER' \
        'DEVS:Monitors/uaegfx >NIL:' \
        'IF EXISTS DH0:WB.REQ' \
        'Path >NIL: RAM: C: SYS:Utilities SYS:Rexxc SYS:System S: SYS:Prefs SYS:WBStartup SYS:Tools SYS:Tools/Commodities' \
        'SYS:System/RexxMast >NIL:' 'LoadWB' 'Execute DH0:WB.REQ' 'EndCLI >NIL:' 'ELSE' \
        'CD DH0:' 'DH0:U6E >DH0:OUT.TXT' 'ENDIF' > "$SYSD/S/Startup-sequence"
    echo "system drive: $SYSD ($(du -sh "$SYSD" | cut -f1))" ;;
*) echo "run.sh: suite | until | shots | keys | start | stop | sys" >&2; exit 2 ;;
esac
