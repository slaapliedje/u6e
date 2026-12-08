#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# check-se-scripts: the quest steps of SE's later chapters through the conversation VM on the host
# (tools/convvm.c, SE dialect): each case seeds the pack and talk flags, speaks the keywords, and wants a text,
# a flag or an event in the result. Usage: se_scripts_check.sh <convvm> <TALK.LZC>
VM=$1; T=$2; fail=0
want() {  # want "<env>" "<pattern>" actor kw...
    e=$1; p=$2; shift 2
    out=$(env $e "$VM" "$T" "$@" bye 2>&1)
    if printf '%s' "$out" | grep -q -- "$p"; then echo "ok   $*: $p"; else echo "FAIL $*: $p"; fail=1; fi
}
want "CVM_FLAGS=19=0x21,42=1 CVM_INV=78" "npc19=0x00a1" 19 y                       # Balakai takes the orchid bulb, Barrab
want "CVM_FLAGS=19=0x21,42=1" "cruelly lied to" 19 y                               # ... not without it
want "CVM_FLAGS=17=0x41,4=0x40 CVM_INV=33,33,33,33,33,33,33,33,33,33" "npc17=0x00c1" 17 unit   # Apaton takes 10 swords, Yolaru
want "CVM_ROOM=500 CVM_INV=73,73,73,73,73,73" "She takes 3 emeralds" 18 trade swor 1   # Atlipacta sells a sword (NEW's 0x1D)
want "CVM_INV=73" "can't afford 1 sword" 18 trade swor 1
want "CVM_ROOM=500" "npc52=0x0041" 52 drum y larg real bigg                        # Tuomaxx asks for a hide
want "CVM_FLAGS=52=0x41 CVM_INV=92" "events: 150" 52 y                            # ... takes the folded skin: the drum
want "CVM_FLAGS=52=0x41" "Where hide" 52 y
want "CVM_FLAGS=11=0x40" "events: 222" 11 name door                               # Yunapotli opens the Kotl door
want "" "npc40=0x0041" 40 huit unit                                                # Moctapotl's unit
[ $fail = 0 ] && echo "SE scripts: ALL PASS" || { echo "SE scripts: FAIL"; exit 1; }
