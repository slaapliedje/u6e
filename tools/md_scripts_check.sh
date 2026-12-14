#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# check-md-scripts: Martian Dreams' conversations through the conversation VM on the host (tools/convvm.c, the SE
# dialect, converse.md §6e). Each case seeds the state, speaks the keywords and wants a text, a flag, a member
# or an event in the result. Usage: md_scripts_check.sh <convvm> <TALK.LZC>
VM=$1; T=$2; fail=0
want() {  # want "<env>" "<pattern>" actor kw...
    e=$1; p=$2; shift 2
    out=$(env $e "$VM" "$T" "$@" bye 2>&1); rc=$?
    if [ $rc = 0 ] && printf '%s' "$out" | grep -q -- "$p"; then echo "ok   $*: $p"; else echo "FAIL $*: $p (exit $rc)"; fail=1; fi
}
want "" "party: 2" 2 name join                                          # Spector joins
want "" "I am Dr. Johann Spector" 2 name
want "" "party: 5" 5 join                                               # Dibbs joins ...
want "CVM_JOIN=2" "adequate number of people" 5 join                    # ... not into a full party (JOIN's answer 2)
want "" "Nellie Bly" 3 name
want "" "Homestead Steel" 58 job
want "" "He gives you the note" 54 proo                                 # NEW into the pack: 0x1D = 0 (converse.md §6e) ...
want "" "npc54=0x0009" 54 proo                                          # ... so flag 3, not 4
want "CVM_FLAGS=54=0x01" "I cannot admit you" 54 name                   # met, no note: the ELSE past a Y/N list (usecode_vm.md §3a)
want "CVM_FLAGS=54=0x09,5=0x08,25=0x08,26=0x08 CVM_INV=151" "paperwork is in order" 54 y   # the signed voucher
want "" "presses his Masonic symbol into your hand" 60 name             # Jean's gift goes into the pack
[ $fail = 0 ] && echo "MD scripts: ALL PASS" || { echo "MD scripts: FAIL"; exit 1; }
