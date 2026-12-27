#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""se.py: Savage Empire bot runs (docs/design/bot_harness.md), on the same Game/Player as U6's run.py.

  se.py OUT [--from CKPT] [segment | save:CKPT ...]   segments: smoke, talk, and the route's chapters
                                                     (docs/design/se_walkthrough.md; default: smoke talk)

SE_START=x,y starts the party there (a pack built with that start). The drive folder (BOT_SE_HD, default build/se-bot) is rebuilt from build/SE.PAK and the
bot's SE program build/bot-se/gamef.prg each run: `make world-se bot-prg` first. smoke boots SE and checks that walking, looking,
talking and save/restore answer; talk speaks every keyword of every scripted actor it can walk to
(BOTTOUGH.TXT: the party takes no damage, so the jungle does not end the sweep)."""
import json, os, re, shutil, signal, subprocess, sys, time
from u6bot import Game
from play import Player, keywords, SKIP_WORDS, Danger
from nav import NavError
from run import checkpoint as _checkpoint, restore as _restore, ckpt_dir, CKPT_FILES, ready, get_at, count, drop_here, give_to, use_at
from nav import VDIR, DIRV
from u6bot import AMIGA

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
REF = os.path.join(ROOT, os.environ.get('SE_REFDATA', 'refdata/dos/savage/SAVAGE'))
VM_ERRORS = ('unknown command', 'control char', 'error')        # the interpreter's own complaints (converse.md §6c)

MACHINE = os.environ.get('BOT_MACHINE', 'falcon')    # st / tt / falcon


def restore(p, name):
    """the named checkpoint back into the drive's slot 1, then run.restore: slot 1 holds whatever was saved last, and a
    checkpoint taken inside a retried walk (the hub's) would otherwise stand in for the walk's own"""
    d = ckpt_dir(p.g.out, name)
    if name != 'slot 1' and all(os.path.isfile(os.path.join(d, f)) for f in CKPT_FILES):
        for f in CKPT_FILES: shutil.copyfile(os.path.join(d, f), os.path.join(p.g.hd, f))
    _restore(p, name)

def peace(p):
    """combat mode off: a foe's landing blow forces it on (se_combat.md §3c), and while it is on solo, R)est and S)ave
    are refused ('Not in combat mode!', se_save.md, se_rest.md §1)"""
    if p.g.state.get('combat'): p.key('b', 'combat off'); p.log('  combat mode was on: off')

def checkpoint(p, hd, out, name):
    """run.checkpoint, made sure: a stray key ('1' with the slot page not open puts the Avatar alone) is undone and
    the save tried again; an issue if it never says saved"""
    p.idle()
    for t in range(3):
        peace(p)                                        # (each try: a foe's blow while waiting puts it back on)
        sid = (p.g.state or {}).get('solo')                             # the one alone before the save (None: the report has no solo=)
        solo = getattr(p, 'solo', False) and getattr(p, 'solo_key', None)
        _checkpoint(p, hd, out, name); msg = p.g.state['msg']
        if 'saved' in msg.lower():
            if sid is not None:                                         # after the save the list is in party order: its key from there
                ids = [m['id'] for m in p.g.state['party']]
                solo = str(ids.index(sid) + 1) if sid and sid in ids else None
            if solo:                                                    # the save ends solo mode (do_save): the one alone again
                st = p.key(solo, 'alone again after the save')          # (2026-12-16: the party followed the Avatar to the
                p.log('  alone again after the save: %r' % st['msg'][-30:])   # Syrtis car and stood in its way)
            return True
        if 'Solo' in msg: p.key('0', 'party mode')
        p.idle(); p.key('space', 'settle')
    p.issue('save', 'checkpoint %s never saved: %r' % (name, p.g.state['msg'][-40:])); return False

def prepare(hd, tough, start=None):
    """the drive: build/SE.PAK, or with start='x,y' a pack whose party starts there (mkworld's start, as
    make world-se SE_X= SE_Y=)"""
    if os.path.isdir(hd): shutil.rmtree(hd)
    os.makedirs(hd)
    b = os.path.join(ROOT, 'build')
    prg = {'st': ('bot-se-st/gamest.prg', 'GAMEST.PRG'), 'tt': ('game.prg', 'GAME.PRG')}.get(MACHINE, ('bot-se/gamef.prg', 'GAMEF.PRG'))   # make bot-prg (bot-prg-st)
    if MACHINE in AMIGA: prg = ('bot-se-%s/amiga/U6E' % ('a68k' if MACHINE == 'a500' else 'amiga'), 'U6E')   # make bot-prg-amiga (-68k)
    if os.environ.get('BOT_PRG'): prg = (os.path.abspath(os.environ['BOT_PRG']), prg[1])   # another build of it (one with checks compiled in)
    for src, dst in (('SE.PAK', 'U6.PAK'), ('SAVE.SE', 'SAVE.000'), prg) + ((('NEWDESK.INF', 'NEWDESK.INF'),) if MACHINE not in AMIGA else ()):
        shutil.copyfile(os.path.join(b, src), os.path.join(hd, dst))
    if MACHINE in AMIGA: os.chmod(os.path.join(hd, 'U6E'), 0o755)        # (a host folder mounted on an Amiga: the x bit is its 'e')
    if start:
        x, y = start.split(',')
        subprocess.run([os.path.join(b, 'mkworld'), REF, os.path.join(hd, 'U6.PAK'), x, y] +
                       [os.path.join(b, f) for f in ('se.objblk', 'se.objlist', 'se.inv')],
                       env=dict(os.environ, MKWORLD_GAME='savage'), check=True, capture_output=True)
    if tough: open(os.path.join(hd, 'BOTTOUGH.TXT'), 'w').write('1')

def vm_check(p, aid, out):
    for w, reply in out:
        low = reply.lower()
        for e in VM_ERRORS:
            if e in low: p.issue('talk-vm', '%d: %r gave %r' % (aid, w, reply[-160:]), shot=False)

# ---- smoke ------------------------------------------------------------------------------------
def smoke(p, kw):
    g = p.g; st = g.state
    ids = [m['id'] for m in st['party']]
    if 1 not in ids or st['L'] != 0: p.issue('smoke', 'boot: party %s on level %d' % (ids, st['L']))
    x0, y0 = p.nav.pos(); moved = 0
    for k, back in (('up', 'down'), ('left', 'right'), ('down', 'up'), ('right', 'left')):
        st = p.key(k, 'walk')
        if (st['X'], st['Y']) != (x0, y0): moved += 1; p.key(back, 'walk back')
    if not moved: p.issue('smoke', 'walk: no direction moved from (%d,%d)' % (x0, y0))
    for d in ('up', 'down', 'left', 'right'):                  # L)ook: something answers
        p.key('l'); p.key(d); st = p.key('ret', 'look')          # the crosshair a step that way, Enter
        if not st['msg'].strip(): p.issue('smoke', 'look %s: no text' % d)
        p.idle()
    party = set(ids)                                           # T)alk: the nearest scripted actor not in the party
    x, y = p.nav.pos()
    near = sorted((a for a in g.actors() if a['id'] in kw and a['id'] not in party and not a['hostile']),
                  key=lambda a: abs(a['x'] - x) + abs(a['y'] - y))
    if near:
        a = near[0]; name = kw[a['id']][0]
        out = p.talk_to(a['id'], ['name', 'job'], name)
        if out is None: p.issue('smoke', 'talk: could not talk to %d %s' % (a['id'], name))
        else: vm_check(p, a['id'], out)
    else: p.issue('smoke', 'talk: no scripted actor in the actor dump')
    st = g.state; here = (st['L'], st['X'], st['Y'], st['min'])  # S)ave slot 1, walk off, Ctrl-R slot 1: back where saved
    p.idle(); p.key('s', 'the slot page'); p.key('1', 'slot 1'); st = p.key('ret', 'save')
    saved = (st['L'], st['X'], st['Y'])
    p.log('  save: %r at L%d (%d,%d)' % (st['msg'], *saved))
    for k in ('up', 'up', 'left', 'left'): p.key(k, 'walk off')
    g.key('r', ctrl=True); p.key('1', 'slot 1'); st = p.key('ret', 'restore')
    p.log('  restore: %r at L%d (%d,%d)' % (st['msg'], st['L'], st['X'], st['Y']))
    if (st['L'], st['X'], st['Y']) != saved:
        p.issue('smoke', 'save/restore: saved at %s, restored to L%d (%d,%d): %r' % (saved, st['L'], st['X'], st['Y'], st['msg']))
    p.nav.refresh()

def wake(p):
    """Intanya's talk, which the game opens when play begins and after a load until his talk flag says begun
    (GAME.EXE 0x4ffd / 0x6115): his question is answered from his script's own sections (Player.answer);
    a wrong answer would end the game (EVENT 10)"""
    g = p.g
    try: g.state = g.wait(lambda l: l.startswith('@S'), 8)          # the report sent as the talk opens
    except TimeoutError: return
    while g.state.get('cwait'): g.state = g.press('space')
    if g.state.get('talk') != 33: return
    out = p._converse(33, g.state, [], 'Intanya', False)
    fl = g.flags().get(33, (0, 0))[0]
    p.log('  Intanya: %d replies, his flag %#x, %r' % (len(out), fl, out[-1][1][-120:] if out else ''))
    if not fl & 1: p.issue('route', 'Intanya\'s talk left his flag clear (%#x)' % fl)

# ---- the route (docs/design/se_walkthrough.md) -----------------------------------------------
CHIEFS = {16: 'Aloron', 17: 'Apaton', 19: 'Balakai', 20: 'Chafblum', 27: 'Grugorr', 29: 'Halawa', 32: 'Inara',
          34: 'Jumu', 40: 'Moctapotl', 48: 'Sysskarr', 53: 'Wamap'}      # the drum plays once all have talk flag 7 (se_use.md §5r)

def chiefs(p):
    """the chiefs whose tribes have joined (talk flag 7 set)"""
    fl = p.g.flags(); return sorted(c for c in CHIEFS if fl.get(c, (0, 0))[0] & 0x80)

def in_party(p, aid): return any(m['id'] == aid for m in p.g.state['party'])

def say(p, aid, words, yes=False):
    """talk to aid, say the words; an issue if not reached. Returns the replies joined"""
    name = CHIEFS.get(aid, str(aid))
    out = p.talk_to(aid, words, name, yes=yes)
    if out is None: p.issue('route', 'could not talk to %d %s' % (aid, name)); return ''
    return ' '.join(r for _, r in out)

def shun_trex(a): return 1360 <= a.get('tile', 0) < 1456      # the tyrannosaurus (293-295): armour 255, only the spear of shamap stops it (se_combat.md §3c, §4)

def shun_se(a):
    """the foes a walk goes round, not at: the tyrannosaurus, and a carnivorous orchid's root (292) and heads (282). An
    orchid never moves; its heads strike only beside them and reach at most 5 tiles from the root (se_eggs.md §6), so
    walking off beats fighting it (2026-12-19: one hatched by the gem stand, and seven tries at the hub's plate were
    lost, each walk turned aside to fight it and fed it the party one by one). Barrab's chapter fights it on purpose
    (orchid_fight)"""
    return shun_trex(a) or a.get('on') in (292, 282)

def hazards(p, r=4):
    """the tiles within r of a tyrannosaurus (its body spans (x-1,y-1) to (x,y+2)), each the dearer the nearer: a way
    past it in a narrow place (the Urali ford, 7 tiles wide) keeps as far off as the place allows (2026-12-15: the
    flat cost hugged it, and the followers behind were killed)"""
    h = {}
    for a in p.g.actors():
        if a.get('hostile') and a['hp'] > 0 and shun_trex(a):
            for dx in range(-r - 1, r + 1):
                for dy in range(-r - 1, r + 3):
                    d = max(-1 - dx if dx < -1 else dx if dx > 0 else 0, -1 - dy if dy < -1 else dy - 2 if dy > 2 else 0)   # off the body
                    t = ((a['x'] + dx) % 1024, (a['y'] + dy) % 1024); h[t] = max(h.get(t, 0), 40 * (r + 1 - d))
            f = ((a.get('tile', 1408) - 1408) // 6) & 3                # its facing (frame / 6, base tile 1408: se_big.md §5)
            (x0, x1), (y0, y1) = REX_REACH[f]                         # and its blow's reach, the box before its head: dearest
            for dx in range(x0, x1 + 1):
                for dy in range(y0, y1 + 1):
                    t = ((a['x'] + dx) % 1024, (a['y'] + dy) % 1024); h[t] = h.get(t, 0) + 600
        elif a.get('hostile') and a['hp'] > 0 and a.get('on') in (292, 282):   # an orchid: its heads' reach (root 292: 6 off), and beside a head
            rr = 6 if a.get('on') == 292 else 1
            for dx in range(-rr, rr + 1):
                for dy in range(-rr, rr + 1):
                    t = ((a['x'] + dx) % 1024, (a['y'] + dy) % 1024); h[t] = max(h.get(t, 0), 40 * (rr + 1 - max(abs(dx), abs(dy))) + (300 if rr == 1 else 0))
    return h

REX_REACH = (((-2, 1), (-3, -1)), ((0, 2), (-2, 1)), ((-2, 1), (0, 2)), ((-3, -1), (-2, 1)))   # north, east, south, west (se_big.md §5)

def rex_body(p):
    """the cells a tyrannosaurus covers (se_big.md §1: the creature 294 and its pieces 293, 295, each piece's quality the
    actor's number; the tiles are double-high or double-wide, so two by four in all): shut to the walk, read each plan, so
    a way round it is planned rather than a step into a piece (the Urali ford, 2026-12-15)"""
    rex = {a['id']: (a['x'], a['y']) for a in p.g.actors() if a.get('hostile') and a['hp'] > 0 and shun_trex(a)}
    if not rex: return set()
    cells = set(rex.values()) | {(o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] in (293, 295) and o.get('q') in rex}
    return {((x + dx) % 1024, (y + dy) % 1024) for x, y in cells for dx in (-1, 0) for dy in (-1, 0)}

def seg_start(p, kw):
    """Aloron, Kurak's chief: his daughter Aiela, taken by Darden (the route's first lead)"""
    r = say(p, 16, ['aiel', 'dard'])
    if 'Darden' not in r and 'DARDEN' not in r: p.issue('route', 'Aloron said nothing of Darden: %r' % r[-200:])

def seg_rafkin(p, kw):
    """Rafkin in Yolaru joins. Beside him first, as a player walks in: talked to through his hut's shut door (593,331)
    he joins but stays shut in, since a follower opens no doors (movement_turns.md §3c)"""
    get_cloth(p)                                              # the cloth on his hut's floor, for the grenades' strips: before he joins,
    w = p.g.where(7)                                          # as a follower he can't find his own door once the leader is out
    if w: p.walk(w[0], w[1], adj=True)                        # (a table and a bed beside it: movement_turns.md §3c)
    say(p, 7, ['join'], yes=True)
    if not in_party(p, 7): p.issue('route', 'Rafkin did not join (party %s)' % [m['id'] for m in p.g.state['party']])


CLOSE, RANGE, FLEE = 8, 4, 7                              # combat modes (se_ai.md §1)
RANGED = (31, 32, 39, 40, 50)                             # bow, blowgun, boomerang, rifle, flintlock: worth RANGE
ARMS = ((44, 1), (31, 2))                                 # the start's knife on the Avatar, Triolo's bow on Triolo (roster order)
WEAPONS = (1, 21, 24, 25, 26, 27, 28, 29, 31, 32, 33, 34, 37, 39, 40, 44, 50, 118, 119)   # held to fight (se_combat.md §1)

def arm(p):
    """ready what the start carries unreadied (DOS starts so too: E:0 on both): a player readies the knife and the bow"""
    p.g.objects(); have = {(r['id'], r['obj']) for r in p.g.ready}
    party = [m['id'] for m in p.g.state['party']]
    for obj, member in ARMS:
        if member > len(party) or any(r['id'] == party[member - 1] and r['obj'] in WEAPONS for r in p.g.ready): continue
        ready(p, obj, member)

def set_close(p):
    """every companion in RANGE goes to CLOSE, as a player would at the inventory's mode button: RANGE without a
    ranged weapon only steps back and says it has none (se_ai.md §3: Triolo died that way to a jaguar)"""
    p.g.objects(); shooters = {r['id'] for r in p.g.ready if r['obj'] in RANGED}
    set_modes(p, {m['id']: CLOSE for m in p.g.state['party'] if m['id'] != 1 and m.get('cm') == RANGE and m['id'] not in shooters})

def set_modes(p, want):
    """{member: combat mode} at the inventory's mode button (CMND, RANGE, FLEE, CLOSE and round; se_ai.md §1). Keys:
    Tab (the crosshair in the display), + / - to the member, down to the button row, Enter steps the mode"""
    have = {m['id']: m.get('cm') for m in p.g.state['party']}
    todo = [a for a, cm in want.items() if a in have and a != 1 and have[a] != cm]
    if not todo: return
    st = p.key('tab', 'the display')
    for aid in todo:
        ids = [m['id'] for m in st['party']]
        for _ in range(10):
            if st.get('sa') == aid: break
            st = p.key('plus' if ids.index(aid) > ids.index(st['sa']) else 'minus', 'the member')
        for _ in range(12):
            if st.get('pfy', 0) >= 0x66: break
            st = p.key('down', 'to the mode button')
        for _ in range(5):
            cm = next((m.get('cm') for m in st['party'] if m['id'] == aid), None)
            if cm == want[aid]: break
            st = p.key('ret', 'the next mode')
        cm = next((m.get('cm') for m in st['party'] if m['id'] == aid), None)
        p.log('  %d combat mode %s' % (aid, cm))
        if cm != want[aid]: p.issue('route', 'could not set %d to mode %d (mode %s)' % (aid, want[aid], cm))
        if st.get('pfy', 0) >= 0x66: st = p.key('up', 'off the buttons')
    if st.get('pf'): st = p.key('tab', 'back to the map')
    p.key('f10', 'party view'); p.idle()

POTS = ((384, 558), (381, 553), (406, 556))              # Disquiqui's fired clay pots (133), the new game's object list
BRANCHES = ((397, 564), (405, 555))                       # tree branches (206) there: tarred strip on one = a torch

def make_grenades(p):
    """a tarred strip on a fired pot with 5 gunpowder in the holder's pack = a grenade (se_use.md §5s); two
    strips go to torches"""
    if not count(p, 191): return
    for x, y in POTS:
        if count(p, 133) >= min(count(p, 191), count(p, 204) // 5): break
        get_at(p, x, y, 133)
    for _ in range(4):
        if not (count(p, 191) and count(p, 133) and count(p, 204) >= 5): break
        n = count(p, 137); use_on_pack(p, 191, 133, 'a grenade')
        if count(p, 137) <= n: break
    for x, y in BRANCHES:
        if count(p, 191) < 1: break
        if get_at(p, x, y, 206, tries=5): use_on_pack(p, 191, 206, 'a torch')     # (under a paddle, a pole and a strip)
    p.log('  grenades %d, torches %d, gunpowder %d, tarred strips %d' % (count(p, 137), count(p, 208), count(p, 204), count(p, 191)))
    if count(p, 137) < 3: p.issue('route', 'only %d grenades' % count(p, 137))

JIMMY_DOOR = (388, 565)                                   # his cell's shut door in Disquiqui (se_use.md §4); opened from the north

def seg_jimmy(p, kw):
    """Disquiqui: over the stepping stones below the village (the ladder and the stump: movement_turns.md §4),
    to Jimmy's cell door; opening it wakes him, he joins and his talk opens"""
    dx, dy = JIMMY_DOOR
    arm(p); set_close(p)
    make_grenades(p)
    st = p.walk(dx, dy - 1)
    if p.nav.pos() != (dx, dy - 1): p.issue('route', 'did not reach Jimmy\'s door: at %s' % (p.nav.pos(),)); return
    st = p.act('u', 'down', 'open Jimmy\'s door')
    p.log('  door: %r ask=%s' % (st['msg'][-120:], st['ask']))
    if st['ask']: p.nav.dismiss()
    if not in_party(p, 4): p.issue('route', 'Jimmy did not join (party %s)' % [m['id'] for m in p.g.state['party']])
    if not gather(p, r=3): p.log('  left behind (plate 9 gathers them): %s' % [(m['id'], p.g.where(m['id'])) for m in p.g.state['party']])
    set_close(p)

LEG = 12                                                  # a long walk goes in legs this long, the party gathered after each

def far_members(p, r):
    x, y = p.nav.pos(); ids = {m['id'] for m in p.g.state['party']} - {1}
    return [(a['id'], a['x'], a['y']) for a in p.g.actors() if a['id'] in ids and max(abs(a['x'] - x), abs(a['y'] - y)) > r]

def off_cave(p):
    """after an arrival a follower may stand on the cave's tile (its place behind the leader), boxed in by the others,
    who stay beside it (movement_turns.md §3c): each such member in solo, walked off beside the Avatar (stepping off a
    cave is allowed, onto one is not, se_levels.md §1), then party mode"""
    lv = p.g.state['L']; party = p.g.state['party']
    on = [(k, a) for k, m in enumerate(party) for a in p.g.actors() if a['id'] == m['id'] and a['id'] != 1 and (lv, a['x'], a['y']) in p.nav.avoid]
    if not on: return
    home = p.nav.pos(); p.idle(); peace(p); p.log('  on the cave tile: %s' % [(a['id'], a['x'], a['y']) for _, a in on])
    try:
        for k, a in on:
            st = p.key(str(k + 1), 'solo'); p.solo = True
            if 'Solo' not in st['msg']: continue
            try: p.walk(home[0], home[1], near=1)
            except NavError as e: p.log('  off the cave %d: %s' % (a['id'], e))
    finally:
        st = p.key('0', 'party mode'); p.solo = 'Party' not in st['msg']
        if p.solo: p.issue('party', 'party mode refused off the cave: %r' % st['msg'][-40:])

def fetch(p, walk, r=4, only=None):
    """the followers jammed (the first boxed in by the others, who stay as they stand beside it; or caught in a pocket,
    movement_turns.md §3c): each far member in solo (key 1 + its place), walked to beside the Avatar (a soloist passes
    through the others), then party mode (0), as a player would"""
    home = p.nav.pos(); party = [m for m in p.g.state['party']]
    far = {aid for aid, _, _ in far_members(p, r)}
    if only is not None: far &= set(only)
    if not far: return True
    if getattr(p, 'shun', None) in (shun_trex, shun_se):            # a soloist walks among the foes without striking: never
        rex = [(a['x'], a['y']) for a in p.g.actors() if a.get('hostile') and a['hp'] > 0 and shun_trex(a)   # in a tyrannosaurus's reach
               and max(abs(a['x'] - home[0]), abs(a['y'] - home[1])) <= 10]   # (2026-12-15: the party died one by one there)
        if rex: p.log('  fetch put off: a tyrannosaurus at %s' % rex[0]); return False
    if getattr(p, 'fetch_fights', False):                           # foes beside a far member: the party goes back to them and fights
        fs = [(a['x'], a['y']) for a in p.g.actors() if a.get('hostile') and a['hp'] > 0 and a['id'] not in far]   # (a soloist walks
        hot = [(aid, mx, my) for aid, mx, my in far_members(p, r) if aid in far   # past them without striking: Spector, full, fell
               and any(max(abs(fx - mx), abs(fy - my)) <= 4 for fx, fy in fs)]    # twice by the Olympus summit's proto martians,
        if hot:                                                                  # the A1200 2026-12-22)
            p.log('  fetch put off: foes beside %s; back to them' % [h[0] for h in hot])
            try: walk(hot[0][1], hot[0][2], near=2)
            except NavError as e: p.log('  back to %d: %s' % (hot[0][0], e))
            return False
    p.log('  fetching %s to %s' % (sorted(far), home))
    p.idle(); peace(p)
    try:
        for k, m in enumerate(party):
            if m['id'] not in far or m.get('hp', 1) <= 0: continue
            st = p.key(str(k + 1), 'solo'); p.solo = True
            if 'Solo' not in st['msg']: p.idle(); st = p.key(str(k + 1), 'solo again')   # the hour's lines (no food) can take the key
            if 'Solo' not in st['msg']: p.log('  solo %d: %r' % (m['id'], st['msg'][-40:])); continue
            avoid = p.nav.avoid; p.nav.avoid = set()                # a soloist's step changes no level (se_levels.md §1, md_levels.md §1):
            sn = getattr(p, 'sneak', False); p.sneak = True          # straight back, no fight: in solo mode the rest stand by, the Avatar
            try: walk(home[0], home[1], near=2)                     # alone among the foes (the party fights after, in party mode)
            except NavError as e: p.log('  fetch %d: %s' % (m['id'], e))   # (the cave mouths, stairs and plates are open to a soloist)
            finally: p.nav.avoid = avoid; p.sneak = sn
    finally:
        st = p.key('0', 'party mode')
        if 'Party' not in st['msg'] and 'Not everyone' not in st['msg']: p.idle(); st = p.key('0', 'party mode again')
        if 'Not everyone' in st['msg']:                              # a soloist more than 8 off: the Avatar goes to it, then party mode
            p.key('1', 'solo'); fm = far_members(p, 6)
            if fm:
                try: walk(fm[0][1], fm[0][2], near=3)
                except NavError as e: p.log('  to %d: %s' % (fm[0][0], e))
            st = p.key('0', 'party mode')
        p.solo = not ('Party' in st['msg'] or ('Not everyone' not in st['msg'] and not far_members(p, 8)))   # the key ends solo mode unless
        p.log('  %r; far now %s' % (st['msg'][-30:], far_members(p, r)))   # someone is over 8 off; a light's burn-out line that turn replaces
                                                                            # "Party mode" (2026-12-19: the flag stayed, and the next save put
                                                                            # member 4 alone again, so the Avatar's tongs went to the wrong doll)
        if p.solo: p.issue('party', 'party mode refused after the fetch: %r' % st['msg'][-40:])
    for aid, mx, my in [m for m in far_members(p, r) if only is None or m[0] in only][:1]:   # cut off but for a cave's tile (a soloist may not enter it): led over it instead
        try: walk(mx, my, near=2)
        except NavError as e: p.log('  lead %d: %s' % (aid, e)); break
        shuffle(p, 8); p.log('  led: far now %s' % far_members(p, r))
    return not [m for m in far_members(p, r) if only is None or m[0] in only]

def shuffle(p, n):
    """the Avatar steps to a free neighbour and back, n steps: the followers move only when the leader steps (movement_turns.md §3c)"""
    x, y = p.nav.pos(); occ = {(a['x'], a['y']) for a in p.g.actors()}
    for d, (dx, dy) in ((d, v) for v, d in VDIR.items() if abs(v[0]) + abs(v[1]) == 1):
        if (x + dx, y + dy) not in occ and p.nav.cost(x + dx, y + dy) is not None and p.nav.step_ok(x, y, x + dx, y + dy):
            back = VDIR[(-dx, -dy)]
            for i in range(n): p.key(d if i % 2 == 0 else back, 'shuffle')
            return
    for _ in range(n): p.key('space', 'shuffle')

def keep_party(p):
    """p.walk in legs, the party gathered after each: a follower only scores its eight neighbours (movement_turns.md
    §3c) and is caught on a wall or in a wood by a long walk, as in DOS, or the line jams (the first boxed in by the
    others, who stay beside it); a player fetches each in solo (walking back to lead them failed: they jam again). A leg is LEG tiles, halved (to 1) after a gather that fails and grown back after one that holds; after
    12 walks back a straggler is left (a plate's gather brings it, se_levels.md §1b). Wraps p.walk (talk_to and get_at
    walk through it)"""
    orig = p.walk
    def regroup():
        if getattr(p, 'loose', False): return True                    # where a climb will gather them (se_levels.md §3: the gather brings every member along)
        if getattr(p, 'fighting', False) or p.foes(): return True     # never mid-fight: the fetch's solo walks turn combat off, and
                                                                      # the members left standing don't strike back (MD: the whole party
                                                                      # killed twice by jumping beans and sextellegers so, 2026-12-14)
        shun = getattr(p, 'shun', None); x, y = p.nav.pos()
        if shun and any(a.get('hostile') and a['hp'] > 0 and shun(a) and max(abs(a['x'] - x), abs(a['y'] - y)) <= 12 for a in p.g.actors()):
            return True                                              # one no blow can hurt (SE's tyrannosaurus at the Urali ford):
                                                                      # walk on past it, no waiting for the stragglers (2026-12-15)
        if gather(p, r=4, turns=4): return True
        return fetch(p, orig)                                        # caught or jammed (a follower moves only beside those before it): each fetched in solo
    def walk(tx, ty, **kw):
        if getattr(p, 'solo', False): return orig(tx, ty, **kw)              # one member alone: nobody follows
        lv = p.g.state['L']; leg = LEG; backs = 0; replans = 0
        for _ in range(120):
            x, y = p.nav.pos()
            if max(abs(tx - x), abs(ty - y)) <= leg: break
            p.nav.ensure(); p.nav.goal_tile = (tx, ty)
            goal = {(tx + dx, ty + dy) for dx in (-1, 0, 1) for dy in (-1, 0, 1)}
            goal = {t for t in goal if p.nav.cost(*t) is not None}
            path = p.nav.route(x, y, goal) if goal else None
            if not path or len(path) <= leg: break
            wx, wy = path[leg - 1]
            try: orig(wx, wy, near=1)                                       # (beside the leg's end will do: a creature that never
                                                                            # moved stood on one on MD's walk to Olympus, (660,368))
            except NavError as e:                                           # the leg's end shut by what came into view since the plan
                replans += 1                                                # (MD's cacti): the whole way planned again from here
                if replans > 3: raise
                p.log('  leg to (%d,%d) shut (%s): planned again' % (wx, wy, str(e)[:60])); continue
            nx, ny = p.nav.pos()
            if p.g.state['L'] != lv or max(abs(nx - wx), abs(ny - wy)) > 3: return p.g.state      # a level change or a jump ends it
            if backs >= 12: leg = LEG; continue
            if regroup(): leg = min(LEG, leg * 2)
            else: leg = max(1, leg // 2); backs += 1
        return orig(tx, ty, **kw)
    p.walk = walk

def gather(p, r=3, turns=12):
    """pass turns until every member stands within r of the Avatar (a hand-over is refused out of reach: 'Out of range!')"""
    if getattr(p, 'solo', False): return True
    for _ in range(turns):
        x, y = p.nav.pos(); ids = {m['id'] for m in p.g.state['party']} - {1}
        far = [a['id'] for a in p.g.actors() if a['id'] in ids and max(abs(a['x'] - x), abs(a['y'] - y)) > r]
        if not far: return True
        if getattr(p, 'in_mine', False) and any(a['id'] != 1 and a.get('hostile') and a['hp'] > 0 and max(abs(a['x'] - x), abs(a['y'] - y)) <= 2
                                                for a in p.g.actors()): break   # (MD's mine: no standing still with a worm beside him)
        p.key('space', 'wait for %s' % far)
    p.log('  gather: still out of reach %s' % far); return False

LAB = ((118, 479, 399), (119, 476, 399), (94, 472, 396), (177, 473, 399), (136, 473, 398))
# Rafkin's lab south-east of Kurak (the new game's object list): the fire axe, the metal hammer, the fire extinguisher,
# a wire screen, the empty bucket. The axe (15) and the hammer (6) are the best weapons a start can have (se_combat.md)

def seg_lab(p, kw):
    """the lab's tools; the fire axe and the metal hammer readied on the unarmed companions (the hub's drones killed
    Rafkin and Jimmy bare-handed)"""
    if not count(p, 180) and get_cloth(p) and not gather(p):  # (a run from the rafkin checkpoint: his hut's cloth)
        p.log('  after the cloth: %s' % far_members(p, 3))
    for obj, x, y in LAB: get_at(p, x, y, obj)
    if not gather(p): p.issue("route", "the party did not keep up to the lab")
    party = [m['id'] for m in p.g.state['party']]
    for obj, aid in ((118, 1), (119, 7)):                     # the axe to the Avatar (who fights most), the hammer to Rafkin
        if aid in party: ready(p, obj, party.index(aid) + 1)
    arm(p)                                                    # Triolo's bow (the axe took the Avatar's hands: the knife stays packed)
    set_close(p)

# ---- the display's containers (rules/se_move.md §3, §4) --------------------------------------
PIC = (0x118, 0x10)                                       # the open container's picture above the pack: a thing moved onto it goes out
                                                          # of the container; clicked with no verb, the display goes back up a level

def rows_of(p, obj_n, own=None, inside=None):
    """the pack's @I rows of obj_n (own: that member's; inside: in that container's id, 0 = loose)"""
    return [r for r in p.g.objects()[1] if r['obj'] == obj_n and (own is None or r.get('own', 1) == own)
            and (inside is None or r.get('in', 0) == inside)]

def to_picture(p, what):
    """the display's crosshair onto the open container's picture, Enter"""
    st = p.g.state
    if not st.get('pf'): st = p.key('tab', 'the display')
    for _ in range(24):
        if (st['pfx'], st['pfy']) == PIC: return p.key('ret', what)
        if st['pfy'] > 0x20: st = p.key('up', 'up the pack')
        elif st['pfx'] < PIC[0]: st = p.key('right', 'to the picture')
        elif st['pfx'] > PIC[0]: st = p.key('left', 'to the picture')
        elif st.get('ifst'): st = p.key('up', 'the pack to its top')
        else: st = p.key('up', 'onto the picture')
    p.issue('display', 'the crosshair never reached the picture (%#x,%#x)' % (st['pfx'], st['pfy'])); return st

def to_top(p):
    """the display back to the pack itself (each click on the picture goes up a level), then the map"""
    st = p.g.state
    for _ in range(4):
        if not st.get('ic'): break
        st = to_picture(p, 'up a level')
    if st.get('pf'): st = p.key('tab', 'back to the map')
    p.idle(); return p.g.state

def open_cont(p, cid, own):
    """open the carried container whose id is cid in the display (Enter on its cell, no verb armed)"""
    if p.g.state.get('ic') == cid: return True
    to_top(p)
    row = next((r for r in p.g.objects()[1] if r.get('id') == cid), None)
    if not row: return False
    st = p.display_pick(row)
    return bool(st) and st.get('ic') == cid

def move_pick(p, row, what):
    """M, the crosshair on row (its container opened first), the count for a stack: the state at 'To '"""
    if row.get('in') and not open_cont(p, row['in'], row.get('own', 1)): p.log('  %s: could not open %d' % (what, row['in'])); return None
    if not row.get('in'): to_top(p)
    p.key('m', what)
    st = p.display_pick(row)
    if st and 'How many' in st['msg']: st = p.g.type(str(row['qty'] or 1))
    return st

def take_out(p, obj_n, what):
    """every obj_n carried inside a container goes up to the pack: M, the thing, onto the container's picture"""
    for _ in range(8):
        rows = [r for r in rows_of(p, obj_n) if r.get('in')]
        if not rows: break
        st = move_pick(p, rows[0], what)
        if st is None: break
        st = to_picture(p, what)
        p.log('  %s: %r' % (what, st['msg'][-60:]))
    to_top(p)
    return not any(r.get('in') for r in rows_of(p, obj_n))

def put_in(p, obj_n, cont_n, what):
    """the loose obj_n into the carried container cont_n: M, the thing, the container's cell"""
    rows = rows_of(p, obj_n, inside=0); cont = rows_of(p, cont_n, inside=0)
    if not rows or not cont: p.log('  %s: none (%d %s, %d %s)' % (what, obj_n, len(rows), cont_n, len(cont))); return False
    st = move_pick(p, rows[0], what)
    if st is None: return False
    st = p.display_pick(cont[0])
    p.log('  %s: %r' % (what, st and st['msg'][-60:]))
    to_top(p)
    return not rows_of(p, obj_n, inside=0)

def asks_on(st): return st.get('verb') == 'X' or st['msg'].rstrip().endswith('On')     # SE's "On " (se_use.md §5): verb X armed

def cut_cloth(p):
    """the cloth (180) into strips with a loose knife: the knives (44), the obsidian knife (25) or the scissors (52), whichever
    is loose (se_use.md §5f; 2026-12-16: Jimmy had readied the knives, and the one picked up by plate 13 was obsidian)"""
    for k in (44, 25, 52):
        if not count(p, 180): break
        if count(p, k): use_on_pack(p, k, 180, 'the knife (%d) on the cloth' % k)
    if not count(p, 134):                                               # the strips go to the knife's holder only if the cloth
        x, y = p.nav.pos()                                              # was in its pack, else onto the holder's tile (§5f table)
        for o in [o for o in p.g.objects()[0] if o['obj'] == 134 and max(abs(o['x'] - x), abs(o['y'] - y)) <= 3]:
            try: get_at(p, o['x'], o['y'], 134)
            except NavError as e: p.log('  the strips at (%d,%d): %s' % (o['x'], o['y'], e))
        p.log('  cloth strips %d' % count(p, 134))

def use_on_pack(p, tool, obj_n, what):
    """U)se a carried tool that asks 'On ' (se_use.md §5), the answer a thing in the pack"""
    to_top(p)
    st = p.use_pack(tool)
    if not st or not asks_on(st): p.log('  %s: %r verb %r' % (what, st and st['msg'][-60:], st and st.get('verb'))); to_top(p); return st
    rows = rows_of(p, obj_n, inside=0)
    if not rows: p.log('  %s: no %d loose' % (what, obj_n)); p.key('esc'); to_top(p); return None
    st = p.display_pick(rows[0])
    p.log('  %s: %r' % (what, st and st['msg'][-80:]))
    to_top(p); return st

JARS = ((473, 393, 2), (476, 393, 2), (477, 393, 1))      # the lab's jars (97): potassium nitrate 10+20, sulfur 10+20, charcoal 18
MORTAR = (59, 472, 399)
POWDERS = (129, 123, 130)                                 # charcoal, sulfur, potassium nitrate (se_use.md §5l)
CLOTH = ((597, 332), (571, 332), (556, 314), (571, 297))  # cloth (180): Rafkin's hut first, then Yolaru's others
TARS = ((450, 339), (451, 338), (450, 338), (449, 330), (448, 329), (446, 330), (447, 328), (455, 320), (456, 321), (453, 320))   # the tar field north of the lab (229 pits)

def get_cloth(p):
    if count(p, 180) or count(p, 134) or count(p, 191): return True
    x, y = p.nav.pos()
    for cx, cy in sorted(CLOTH[1:] if in_party(p, 7) else CLOTH, key=lambda c: abs(c[0] - x) + abs(c[1] - y)):
        if any(o['obj'] == 180 and (o['x'], o['y']) == (cx, cy) for o in p.g.objects()[0]) or max(abs(cx - x), abs(cy - y)) > 20:
            if get_at(p, cx, cy, 180): return True
    return False

def tar_strips(p):
    """the cloth strips (134) tarred at the first pit of the tar field the party can stand beside (se_use.md §5v)"""
    for x, y in TARS:                                     # the first pit with a tile beside it the party can reach
        try: p.walk(x, y, adj=True)
        except NavError as e: p.log('  tar pit (%d,%d): %s' % (x, y, e)); continue
        px, py = p.nav.pos()
        if (x - px, y - py) in VDIR: break
    else: p.issue('route', 'no tar pit reached'); return False
    to_top(p)                                             # (the pit asks for the member in the panel: the strips' holder)
    st = p.act('u', VDIR[(x - px, y - py)], 'the tar pit')
    if asks_on(st):
        rows = rows_of(p, 134, inside=0)
        st = p.display_pick(rows[0]) if rows else st
    p.log('  tar: %r' % st['msg'][-80:]); to_top(p)
    if not count(p, 191):                                 # tarred strips not the panel member's go where the strips were:
        x, y = p.nav.pos()                                # on the ground (§5v; 2026-12-16: 10 strips, none in a pack)
        for o in [o for o in p.g.objects()[0] if o['obj'] == 191 and max(abs(o['x'] - x), abs(o['y'] - y)) <= 3]:
            try: get_at(p, o['x'], o['y'], 191)
            except NavError as e: p.log('  the tarred strips at (%d,%d): %s' % (o['x'], o['y'], e))
        p.log('  tarred strips %d' % count(p, 191))
    return True

def seg_grenades(p, kw):
    """gunpowder at the lab (the jars' powders into the mortar, ground), cloth cut to strips with the knife, the
    strips tarred at the tar field (se_use.md §5l, §5f, §5v). The pots are fired in Disquiqui (seg_jimmy)"""
    if not get_cloth(p): p.issue('route', 'no cloth')
    if not count(p, 204):
        for x, y, n in JARS:
            for _ in range(n): get_at(p, x, y, 97)
        for o in POWDERS: take_out(p, o, 'the %d out of its jar' % o)
        get_at(p, MORTAR[1], MORTAR[2], MORTAR[0])
        for o in POWDERS: put_in(p, o, 59, 'the %d into the mortar' % o)
        st = p.use_pack(59); p.log('  grind: %r' % (st and st['msg'][-80:])); to_top(p)
        take_out(p, 204, 'the gunpowder out of the mortar')
        p.log('  gunpowder %d' % count(p, 204))
        if count(p, 204) < 15: p.issue('route', 'only %d gunpowder' % count(p, 204))
        while rows_of(p, 97, inside=0) and drop_here(p, 97): pass       # the empty jars and the mortar stay at the lab
        drop_here(p, 59)
    if count(p, 180) and not count(p, 134):
        cut_cloth(p)
    if count(p, 134) and not tar_strips(p): return
    p.log('  tarred strips %d, gunpowder %d' % (count(p, 191), count(p, 204)))
    if count(p, 191) < 3: p.issue('route', 'only %d tarred strips' % count(p, 191))
    p.walk(472, 398)                                          # back by the lab: the way south from the tar field swings far east and
    if not gather(p, r=4): p.log('  left behind: %s' % far_members(p, 4))   # strands followers; the lab's way to Disquiqui keeps them

PLATES = {1: (182, 456), 2: (184, 457), 3: (186, 457), 4: (187, 455), 5: (182, 454), 6: (187, 453), 7: (183, 452),
          8: (206, 619), 9: (369, 604), 10: (689, 775), 11: (619, 602), 12: (103, 615), 13: (534, 286), 14: (376, 173)}
# the surface's floor plates by quality (the new game's object list); 1-7 ring the hub west of the middle, q and q+7
# lead to each other (se_levels.md §1b): stepping on one moves the party onto the other

STEP_LEVEL = ('163', '227', '259', '160')               # a step onto these changes the level (se_levels.md §1): caves down and up, the stairs, the trap door

def level_changes():
    """{(z, x, y)} of every object a step onto changes the level, from the new-game object lists (build/objfind). The
    game's pass map flags only U6's cave mouth and hole, so these are kept off every walk unless one is the goal"""
    import subprocess
    exe = os.path.join(ROOT, 'build', 'objfind')
    if not os.path.exists(exe): subprocess.run(['make', '-C', ROOT, 'objfind'], check=True, capture_output=True)
    out = subprocess.run([exe, REF] + list(STEP_LEVEL), check=True, capture_output=True, text=True).stdout
    return {(int(f[6]), int(f[4]), int(f[5])) for f in (l.split() for l in out.splitlines()) if f[7] == '-1'}

def ride(p, q, rush=False):
    """walk onto plate q; the party arrives on its partner plate (q+7 or q-7). rush: walk on through foes (a plate
    ends a combat, se_levels.md §1b): the hub's egg (177,458) hatches drones on arrival 1 time in 4 (se_eggs.md §2)"""
    p.nav.avoid |= {(0, x, y) for x, y in PLATES.values()}         # never onto a plate by the way
    x, y = PLATES[q]; tx, ty = PLATES[q + 7 if q <= 7 else q - 7]
    if p.nav.pos() == (x, y):                                      # standing on it already (where the last ride ended): a step off first
        for d, (dx, dy) in ((d, v) for v, d in VDIR.items()):
            if p.nav.cost(x + dx, y + dy) is not None and p.nav.step_ok(x, y, x + dx, y + dy):
                p.key(d, 'off the plate')
                if p.nav.pos() != (x, y): break
    if not rush and max(abs(p.nav.pos()[0] - x), abs(p.nav.pos()[1] - y)) > 1:
        p.walk(x, y, adj=True)                                     # fighting on the way, as any walk
    p.nav.goto(x, y)                                               # the last step(s) alone: the jump ends it (walk would walk back)
    p.idle(); at = p.nav.pos()
    p.log('  plate %d (%d,%d): at %s' % (q, x, y, at))
    if max(abs(at[0] - tx), abs(at[1] - ty)) > 2: p.issue('route', 'plate %d did not take the party to (%d,%d): at %s' % (q, tx, ty, at))

TRIES = 3                                               # a chapter's tries while a member dies in it

class PartyDied(BaseException): pass                    # a death ends the chapter's try at once (BaseException: the walks' and rests'
                                                        # `except Exception` let it through)

def wait_turns(p, n):
    """pass n turns so a reloaded save's dice differ; with a foe in view only n // 5 (the try's number): five passes
    beside the drones by the trap door killed Aiela and the Avatar before the try began, and none replayed the same
    death every try (the A1200, 2026-12-22)"""
    x, y = p.nav.pos()
    if any(a['id'] != 1 and a.get('hostile') and a['hp'] > 0 and max(abs(a['x'] - x), abs(a['y'] - y)) <= 8 for a in p.g.actors()):
        n = max(1, n // 5); p.log('  foes in view: %d turn(s) only' % n)
    for _ in range(n): p.key('space', 'a few turns')
    p.idle()

def retried(p, name, fn, tries=4, expect=()):
    """run fn again from a save (checkpoint name) while a member dies on the way, as a player would reload. Issues
    of a try that is retried are only logged. One save for every try: saved again before each, a try that began beside
    foes left the next ones a worse start. And the Avatar's death ends the try at once: he wakes in Intanya's hut, and
    the others were fetched to him from across the valley for twenty minutes (Disquiqui, 2026-12-23)"""
    ids = {m['id'] for m in p.g.state['party']}
    for t in range(tries):
        if not t: checkpoint(p, p.g.hd, p.g.out, name)
        held = []; real = p.issue
        def hold(kind, detail, shot=True, t=t, held=held):
            held.append((kind, detail))
            if kind == 'death' and t < tries - 1: raise Danger('the Avatar died')
        p.issue = hold
        danger = None
        try: fn()
        except Danger as e:                                                # a member near death with no heal: the walk gives up; a reload
            danger = e; held.append(('danger', str(e)))
        except NavError as e:                                              # stuck on the way (a foe that keeps the way, a jam): a reload too
            danger = e; held.append(('route', 'NavError: %s' % e))
        finally: p.issue = real
        lost = ids - {m['id'] for m in p.g.state['party'] if m.get('hp', 1) > 0} - set(expect)   # (a death the story makes)
        if any(k == 'death' for k, _ in held): lost |= {1}                 # the Avatar's death: everyone wakes restored in Intanya's
        lost |= {i for i in ids - set(expect) for k, d in held if k == 'combat' and 'party member %d died' % i in d}   # hut,
                                                                           # so the party looks whole: a reload all the same (the
                                                                           # drones killed them all on the way back to Sysskarr, 2026-12-15)
        if danger and t == tries - 1: raise danger
        if (not lost and not danger) or t == tries - 1: break
        p.log('  %s try %d lost %s (%s): back to the save' % (name, t + 1, sorted(lost) or 'none (in danger)', '; '.join(d for _, d in held)[-200:]))
        restore(p, name)
        gone = ids - set(expect) - {m['id'] for m in p.g.state['party'] if m.get('hp', 1) > 0}
        if gone: raise NavError('%s: the save itself lacks %s' % (name, sorted(gone)))   # (Aiela fell just before it: eight tries for nothing)
        if not p.g.state['foes']: wait_turns(p, 5 * (t + 1))   # the save replays the same dice: a few turns' wait so the next try differs
    for kind, detail in held: p.issue(kind, detail)
    if lost: p.issue('party', '%s: the last try lost %s' % (name, sorted(lost)))

def hub(p, legs, tries=8):
    """plate rides through the hub: every surface ride passes the hub and its egg's 6 drones hatch 1 time in 4 on
    arrival (se_eggs.md §2-3). Eight tries: on the ST (2026-12-19) the drones were there on four tries running and
    took two members each time"""
    def go():
        for i, (q, rush) in enumerate(legs): ride(p, q, rush and i == 0)   # out of the hub: its drones fought, not fled (a night key is 2 minutes of their blows on the rear)
    retried(p, 'hub', go, tries)

ASLEEP = 0x91                                             # the sleeping worktype (se_ai.md): a sleeper gives "No response"

def wait_for_day(p, aid, tries=4):
    """R)est until sunrise while aid sleeps (se_rest.md §2: one key, Y); too noisy or foes near: a few tiles off first"""
    for _ in range(tries):
        a = p.actor(aid)
        if not a or a.get('wt') != ASLEEP: return True
        peace(p); st = p.key('r', 'rest'); p.log('  rest: %r' % st['msg'][-60:])
        if 'sunset' in st['msg']:                                         # day already, but aid sleeps on (a schedule of their own): turns, not a rest
            p.g.type('n', enter=False); p.idle()
            for i in range(240):
                p.key('space', 'waiting for them to wake')
                if p.g.state.get('foes'): p.fight()
                if i % 10 == 9:
                    a = p.actor(aid)
                    if not a or a.get('wt') != ASLEEP: break
            p.log('  waited for %d to wake: min %s' % (aid, p.g.state.get('min'))); continue
        if 'sunrise' in st['msg']:
            p.g.type('y', enter=False); p.rest_out()
            p.idle(); continue                                           # the waking's last words cleared before any verb
        if 'foes are near' in st['msg']:                                 # a foe within 39 tiles (a swimmer off the shore): the night passes turn by turn
            p.idle(); h0 = p.g.state.get('min')
            for i in range(2000):
                p.key('space', 'waiting for day')
                if p.g.state.get('foes'): p.fight()
                if i % 50 == 49:
                    a = p.actor(aid)
                    if not a or a.get('wt') != ASLEEP: break
            p.log('  waited the night out: min %s -> %s' % (h0, p.g.state.get('min'))); continue
        p.idle(); x, y = p.nav.pos()                                   # too noisy (se_rest.md §1): a tile more than 5 off anyone awake
        party = {m['id'] for m in p.g.state['party']}
        awake = [(a['x'], a['y']) for a in p.g.actors() if a['id'] not in party and a.get('wt') != ASLEEP and a['hp'] > 0
                 and abs(a['x'] - x) <= 20 and abs(a['y'] - y) <= 20]
        spots = sorted(((x + dx, y + dy) for dx in range(-10, 11) for dy in range(-10, 11)
                        if p.nav.cost(x + dx, y + dy) is not None and all(max(abs(x + dx - ax), abs(y + dy - ay)) > 6 for ax, ay in awake)),
                       key=lambda t: abs(t[0] - x) + abs(t[1] - y))
        for t in spots[:6]:
            try: p.walk(*t); gather(p, 2); break
            except NavError: continue
    a = p.actor(aid); return not a or a.get('wt') != ASLEEP

def seg_party(p, kw):
    """the fifth member (the party takes five besides Aiela, Yunapotli and Johann: se_use.md §4 joining):
    Shamuru in Barako, nearer than Dokray in Pindiro"""
    arm(p); set_close(p)
    hub(p, ((9, True), (7, True)))                                                            # Disquiqui's plate to the hub, the hub to Barako's (376,173)
    w = p.g.where(8)
    if w and p.actor(8) and p.actor(8).get('wt') == ASLEEP:          # night in Barako: wait for him beside his village
        try: p.walk(w[0], w[1], near=3)
        except NavError as e: p.log('  to Shamuru: %s' % e)
        if not wait_for_day(p, 8): p.issue('route', 'Shamuru still asleep after resting')
    say(p, 8, ['join'], yes=True)
    if not in_party(p, 8): p.issue('route', 'Shamuru did not join (party %s)' % [m['id'] for m in p.g.state['party']])
    else:
        gather(p); n = [m['id'] for m in p.g.state['party']].index(8) + 1
        for obj in (8, 31): ready(p, obj, n)                       # his own leather armour and bow, carried unreadied
        ids = [m['id'] for m in p.g.state['party']]
        if 4 in ids and not ready(p, 44, ids.index(4) + 1):         # the Avatar's knife to Jimmy; open: in Disquiqui at night the
            p.log('  Jimmy did not take the knife')                  # hand-over said "Out of range!" beside him, here the pick fails
    set_close(p)

def seg_pindiro(p, kw):
    """Inara, Pindiro's queen: `unit` allies her tribe (talk flag 7). Pindiro is not walkable from Barako: Barako's
    plate to the hub, the hub's plate 6 out to (534,286) east of Yolaru, then north on foot"""
    arm(p); set_close(p)
    if p.nav.pos()[1] < 250: hub(p, ((14, True), (6, True)))
    out = []
    def go():                                                     # allosaurs roam the way north: a reload if one kills
        gather(p); out[:] = [say(p, 32, ['unit'])]
    retried(p, 'north', go)
    p.log('  Inara: %r' % (out or [''])[0][-200:])
    if 32 not in chiefs(p): p.issue('route', 'Inara\'s tribe did not join (flag %s)' % (p.g.flags().get(32),))
    set_close(p)

SE_W = open(os.path.join(REF, 'TILEFLAG'), 'rb').read()[0x1000:0x1400]   # weights x10 by obj_n (tileflag.md), as the party's wt/lim

def tops(p, who, rows=None):
    """member who's things not inside a container (SE refuses a 17th: se_move.md §5, `carrying too much`)"""
    return [r for r in (rows if rows is not None else p.g.objects()[1]) if r.get('own', 1) == who and not r.get('in', 0) and r['obj'] < 1024]

def things(p, who, rows):
    """what SE counts against the 16: the pack's loose things and the readied ones (g.ready, read with rows)"""
    return len(tops(p, who, rows)) + sum(1 for r in p.g.ready if r['id'] == who)

def se_lighten(p, need=60, slots=1):
    """the Avatar laden (G)et takes into his pack: 'The total is too heavy.'): his heaviest things he does not use himself
    go one by one to the companion with the most room, from beside it (M)ove reaches a member beside only, se_move.md
    §5), until need more fits. Replaces U6's lighten in get_at (run.py), whose heavy list is U6's quest things"""
    keep = {PINDE, TORCH, LIT_TORCH, BLACK_STAFF, CRYSTALS, SMALL_BONES}   # (the staff went to Aiela for room for food, and in the
                                                                          # queen's caves no hand-over brought it back, 2026-12-22)
    fits = lambda me, all_: (not me.get('lim') or me['wt'] + need <= me['lim']) and things(p, 1, all_) + slots <= 16
    for _ in range(16):
        me = next(m for m in p.g.state['party'] if m['id'] == 1); all_ = p.g.objects()[1]
        if fits(me, all_): return True
        worn = {r['obj'] for r in p.g.ready if r['id'] == 1}
        rows = [r for r in tops(p, 1, all_) if r['obj'] not in keep and r['obj'] not in worn and 0 < SE_W[r['obj']] < 255]
        if not rows: break
        r = max(rows, key=lambda r: SE_W[r['obj']])
        mates = [m for m in p.g.state['party'] if m['id'] != 1 and m['hp'] > 0 and m.get('lim') and m['lim'] - m['wt'] >= SE_W[r['obj']]
                 and things(p, m['id'], all_) < 16]
        if not mates: break
        who = max(mates, key=lambda m: m['lim'] - m['wt'])['id']; a = p.actor(who)
        if a and max(abs(a['x'] - p.nav.pos()[0]), abs(a['y'] - p.nav.pos()[1])) > 1:
            try: p.walk(a['x'], a['y'], near=1)
            except NavError as e: p.log('  lighten: to %d: %s' % (who, e)); break
        show(p, 1); p.key('f10', 'shut the display')                   # the Avatar's pack listed, the display shut (as hand_over)
        if not give_one(p, r['obj'], 1, who): break
    p.log('  lighten: loads %s' % ' '.join('%d:%s/%s' % (m['id'], m.get('wt'), m.get('lim')) for m in p.g.state['party']))
    me = next(m for m in p.g.state['party'] if m['id'] == 1)
    return fits(me, p.g.objects()[1])

def give_one(p, obj_n, src, who):
    """M)ove one obj_n from member src's pack to member who (equipment.md §5 M)ove: the display's crosshair on it,
    Enter, 1 for a stack, the crosshair on the holder, Enter)"""
    rows = [r for r in p.g.objects()[1] if r['obj'] == obj_n and r.get('own', 1) == src and not r.get('in', 0)]
    if not rows: p.log('  give %d: none loose with %d' % (obj_n, src)); return False
    p.idle(); p.key('m', 'move'); st = p.display_pick(rows[0])
    if st is None: p.log('  give %d from %d: not picked' % (obj_n, src)); p.idle(); return False
    if 'How many' in st['msg']: p.g.type('1')
    st = p.aim_at(who, 'to the holder'); p.idle()
    p.log('  %s from %d to %d: %r' % (rows[0].get('name', obj_n), src, who, st['msg'][-40:]))
    tail = st['msg'][-60:]                                              # refused: the caller must not count it as given (MD's
    return not any(w in tail for w in ('ourself', 'nobody', 'Out of range', "isn't here", 'not around', 'Only within', "Can't carry", 'No place'))
                                                                        # rifle offered 12 times to an unseen Chsheket, 2026-12-14)

PADDLE = 12

def paddles(p, own=None):
    """paddles carried (the pack keeps alike things as one row with a count; M)ove hands over one of them)"""
    return count(p, PADDLE, own)

def deal_paddles(p):
    """a paddle in each of four members' packs (se_use.md §5w: carried, counted up to 4)"""
    gather(p)
    for _ in range(8):
        ids = [m['id'] for m in p.g.state['party'] if m.get('hp', 1) > 0]
        have = {i: paddles(p, i) for i in ids}
        if sum(1 for i in ids if have[i]) >= 4: return True
        lack = [i for i in ids if not have[i]]; rich = [i for i in ids if have[i] > 1]
        if not lack or not rich: break
        give_one(p, PADDLE, rich[0], lack[0])
    ids = [m['id'] for m in p.g.state['party']]
    p.log('  paddles: %s' % {i: paddles(p, i) for i in ids}); return False

def raft_route(p, start, goal, refused=()):
    """the raft's steps (se_use.md §5w: N E S W, the two tiles of its leading edge water) from start (its tile, the
    bottom-right one) to a place where one of its four tiles touches a tile of goal; the list of places, or None"""
    import collections
    S, pm = p.nav.span, p.nav.pm
    wet = lambda x, y: pm[(y % S) * S + x % S] & 8
    edge = {(1, 0): ((1, 0), (1, -1)), (-1, 0): ((-2, 0), (-2, -1)), (0, -1): ((0, -2), (-1, -2)), (0, 1): ((0, 1), (-1, 1))}
    def near(x, y): return any(((x - i + a) % S, (y - j + b) % S) in goal for i in (0, 1) for j in (0, 1) for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1)))
    came = {start: None}; q = collections.deque([start])
    while q:
        c = q.popleft()
        if c != start and near(*c):
            path = []
            while c != start: path.append(c); c = came[c]
            return path[::-1]
        for (dx, dy), lead in edge.items():
            n = ((c[0] + dx) % S, (c[1] + dy) % S)
            if n in came or (c, n) in refused or not all(wet(c[0] + a, c[1] + b) for a, b in lead): continue
            came[n] = c; q.append(n)
    return None

def paddle_to(p, goal, tries=10):
    """aboard the raft: paddle to the goal's shore and land (U)se on the raft's own tile); a place that will not land
    (`Only next to land.`) is left for the next; True when ashore on goal"""
    bad = set(); refused = set()
    for _ in range(tries):
        start = p.nav.pos()
        path = raft_route(p, start, goal - bad, refused)
        if not path: p.issue('route', 'no raft route from %s' % (start,)); return False
        p.log('  paddling %d steps from %s to %s' % (len(path), start, path[-1]))
        for nx, ny in path:
            x, y = p.nav.pos()
            p.key(VDIR[(nx - x, ny - y)], 'paddle')
            if p.nav.pos() != (nx, ny):                              # something in the way the pass map does not show: route round it
                refused.add(((x, y), (nx, ny))); p.log('  the raft stopped at %s (%r)' % (p.nav.pos(), p.g.state['msg'][-50:])); break
        else:
            p.key('u'); st = p.key('ret', 'land')
            p.log('  land: %r at (%d,%d) veh=%s' % (st['msg'][-50:], st['X'], st['Y'], st.get('veh')))
            if not st.get('veh'): p.nav.refresh(); return True
            x, y = p.nav.pos()
            bad |= {t for t in goal if abs(t[0] - x) <= 2 and abs(t[1] - y) <= 2}
    p.issue('route', 'the raft never landed (at %s)' % (p.nav.pos(),)); return False

def seg_topuru(p, kw):
    """Topuru on his island west of Barako (se_use.md §5w): four paddles from beside Pindiro, Barako's raft
    (282,193) with four paddlers, and his words `blue`/`ston`: he wants a blue stone"""
    from run import region
    arm(p); set_close(p)
    if paddles(p) < 4 and p.nav.pos()[1] < 200:                      # Pindiro's paddles lie by its gate (570,117-118)
        for x, y in ((570, 117), (570, 118)):
            p.walk(x, y, adj=True); px, py = p.nav.pos()
            for _ in range(6):
                if paddles(p) >= 4 or (x - px, y - py) not in VDIR: break
                n = paddles(p); st = p.act('g', VDIR[(x - px, y - py)], 'get a paddle')
                if paddles(p) == n: p.log('  get at (%d,%d): %r' % (x, y, st['msg'][-60:])); break
    p.log('  paddles carried: %d' % paddles(p))
    if p.nav.pos()[0] > 450 and p.nav.pos()[1] < 300:              # south to plate 13, the hub, out at Barako's
        def south(): gather(p); ride(p, 13); ride(p, 7, True)
        retried(p, 'south', south)
    out = []
    def go():                                                    # gorillas roam Barako's shore: a reload if one kills
        out[:] = []
        if not deal_paddles(p): p.issue('route', 'not four paddlers')
        p.rest_if_hurt(0.6)
        p.walk(282, 193, adj=True); x, y = p.nav.pos()
        st = p.act('u', VDIR[(282 - x, 193 - y)], 'board the raft')
        p.log('  raft: %r veh=%s at %s' % (st['msg'][-60:], st.get('veh'), p.nav.pos()))
        if not st.get('veh'): p.issue('route', 'could not board the raft: %r' % st['msg'][-80:]); return
        if not paddle_to(p, region(p, 268, 185)): return
        talk_topuru()
    def talk_topuru():
        if not wait_for_day(p, 50): p.issue('route', 'Topuru still asleep after resting')
        out.append(say(p, 50, ['blue', 'ston']))
    x, y = p.nav.pos()
    if 262 <= x <= 274 and 179 <= y <= 190: talk_topuru()                  # on his island already
    else: retried(p, 'raft', go)
    r = (out or [''])[0]
    p.log('  Topuru: %r' % r[-200:])
    if 'stone' not in r.lower(): p.issue('route', 'Topuru said nothing of a stone')
    set_close(p)

RAFT, BLUE_STONE, METAL_HAMMER, TURTLE_BAIT = 233, 58, 119, 47
BOULDERS = ((116, 603), (169, 600), (160, 618))           # the blue boulders (172) on the surface near plate 12 (the new game's object list)
DOCK = (283, 194)                                         # Barako's shore by the raft's first place (282,193)

def raft_off(p, goal):
    """from where the raft was left: board it (U)se, a tile off) and paddle to the goal's shore"""
    rafts = [o for o in p.g.objects()[0] if o['obj'] == RAFT]
    if not rafts:                                                # the objects reported reach 24 tiles: to the dock, where it is left
        p.walk(*DOCK, near=2); rafts = [o for o in p.g.objects()[0] if o['obj'] == RAFT]
    if not rafts: p.issue('route', 'no raft near %s' % (p.nav.pos(),)); return False
    o = min(rafts, key=lambda o: abs(o['x'] - p.nav.pos()[0]) + abs(o['y'] - p.nav.pos()[1]))
    gather(p)
    cells = {(o['x'] - i, o['y'] - j) for i in (0, 1) for j in (0, 1)}
    p.walk(o['x'], o['y'], adj=True); x, y = p.nav.pos()
    c = next(((cx - x, cy - y) for cx, cy in [(o['x'], o['y'])] + sorted(cells) if (cx - x, cy - y) in VDIR), None)   # the raft's own tile first:
                                                                    # U)se on another of its cells read the ground, 'Use-nothing!' (2026-12-15)
    if c is None: p.issue('route', 'not beside the raft at (%d,%d): at %s' % (o['x'], o['y'], (x, y))); return False
    st = p.act('u', VDIR[c], 'board the raft')
    p.log('  raft (%d,%d): %r veh=%s' % (o['x'], o['y'], st['msg'][-60:], st.get('veh')))
    if not st.get('veh'): p.issue('route', 'could not board the raft: %r' % st['msg'][-80:]); return False
    return paddle_to(p, goal)

def hammer_stone(p, tries=20):
    """Rafkin alone (solo: the hammer works from its holder, a tile off, se_use.md §5g) beside a blue boulder, U)se the
    readied metal hammer, the crosshair on the boulder; until a blue stone flakes off. True with a stone"""
    p.g.objects(); ids = [m['id'] for m in p.g.state['party']]
    eq = [(r['id'], r['slot']) for r in p.g.ready if r['obj'] == METAL_HAMMER]
    if not eq: p.issue('route', 'no readied metal hammer'); return False
    who, slot = eq[0]
    home = p.nav.pos()                                           # where the others wait (party mode wants them all within 8 tiles)
    peace(p); st = p.key(str(ids.index(who) + 1), 'solo'); p.log('  solo %d: %r' % (who, st['msg'][-40:])); p.nav.refresh(); p.solo = True
    try:
        for bx, by in BOULDERS:
            try: p.walk(bx, by, adj=True)
            except NavError as e: p.log('  boulder (%d,%d): %s' % (bx, by, e)); continue
            x, y = p.nav.pos()
            if (bx - x, by - y) not in VDIR: continue
            for _ in range(tries):
                if count(p, BLUE_STONE): return True
                p.idle(); p.key('u'); st = p.doll_pick(who, slot, se=True)    # (the list keeps its order in solo since e3f8fb7: the display's 1 is
                                                                                # the Avatar; picked there, his fire axe: 'Not possible.', 2026-12-15)
                if not st or not asks_on(st):
                    p.log('  hammer: %r verb %r (who %d slot %d; %d holds %s; party %s)' % (st and st['msg'][-60:], st and st.get('verb'), who, slot, who,
                          [(r['slot'], r['obj']) for r in p.g.ready if r['id'] == who], [m['id'] for m in p.g.state['party']]))
                    p.g.shot('hammer_fail.png'); p.idle(); break
                st = p.at(VDIR[(bx - x, by - y)], 'the blue boulder')
                p.log('  hammer: %r' % st['msg'][-60:])
                if 'No effect' in st['msg'] or 'Out of range' in st['msg']: break
            if count(p, BLUE_STONE): return True
        return False
    finally:
        p.idle()
        try: p.walk(home[0], home[1], near=2)
        except NavError as e: p.log('  back to the others: %s' % e)
        p.solo = False
        p.idle(); st = p.key('0', 'party mode'); p.log('  %r' % st['msg'][-40:]); p.nav.refresh()
        if 'Party mode' not in st['msg']: p.issue('route', 'back to party mode: %r' % st['msg'][-60:])

def seg_bluestone(p, kw):
    """Topuru's mind: a blue stone off a blue boulder by plate 12 in the south-west (the metal hammer, se_use.md §5g),
    back to his island; his `Has the spirit-stranger found Topuru's mind?` answered y: he swallows the stone; `turt`
    and y: turtle bait (8, to a member with room); `hidd`: the Urali's cave"""
    from run import region
    arm(p); set_close(p)
    x, y = p.nav.pos()
    if not count(p, BLUE_STONE):
        if 262 <= x <= 274 and 179 <= y <= 190:                              # on Topuru's island: the raft back to Barako
            retried(p, 'raft back', lambda: raft_off(p, region(p, *DOCK)))
        if p.nav.pos()[1] < 300: hub(p, ((14, True), (5, True)))            # Barako's plate, the hub, out at plate 12 (103,615)
        def get():
            gather(p)
            if not hammer_stone(p): p.issue('route', 'no blue stone off the boulders')
        retried(p, 'boulder', get)
        if not count(p, BLUE_STONE): return
        hub(p, ((12, True), (7, True)))                                          # back: plate 12 to the hub, the hub to Barako
    out = []
    def go():
        out[:] = []
        if not deal_paddles(p): p.issue('route', 'not four paddlers')
        p.rest_if_hurt(0.6)
        x, y = p.nav.pos()
        if not (262 <= x <= 274 and 179 <= y <= 190) and not raft_off(p, region(p, 268, 185)): return
        if not wait_for_day(p, 50): p.issue('route', 'Topuru still asleep after resting')
        out.append(say(p, 50, ['turt', 'hidd'], yes=True))     # y to `found Topuru's mind?` and to `Want some turtle food?`
    retried(p, 'raft', go)
    r = (out or [''])[0]
    p.log('  Topuru: %r' % r[-300:])
    if count(p, BLUE_STONE): p.issue('route', 'Topuru did not take the blue stone')
    if not count(p, TURTLE_BAIT): p.issue('route', 'no turtle bait from Topuru')
    set_close(p)

URALI_DOWN, URALI_UP = (685, 373), (149, 236)           # the caves (163 quality 114 down; 227 quality 105 up on level 2: se_levels.md §2)

URALI_FORD = (931, 331)                                   # the tyrannosaurus (179) stands in the 7-tile ford before the Urali
URALI_FORD_W, URALI_FORD_E = (912, 331), (950, 331)       # from the new game on: the party waits west, out of its reach

def rex_near(p, at, r):
    return [a for a in p.g.actors() if a.get('hostile') and a['hp'] > 0 and shun_trex(a) and max(abs(a['x'] - at[0]), abs(a['y'] - at[1])) <= r]

def cross_alone(p, frm, to, what):
    """past a tyrannosaurus in a narrow place: the party waits at frm, out of its reach, and each member walks alone to
    `to`, by a way the path keeps out of the box its blow reaches (hazards, REX_REACH); party mode at `to`. Followers
    trail the leader by several tiles and turn the slow creature (dexterity 5) toward them, into its blow of 150
    (se_combat.md §4; 2026-12-15: two to four killed each try at the Urali ford), so a player takes them over one by one"""
    p.walk(*frm, near=1); p.idle(); gather(p, r=3); peace(p)
    party = list(p.g.state['party']); p.log('  %s: one at a time, %s' % (what, [(a['x'], a['y'], a.get('tile')) for a in rex_near(p, to, 40)]))
    try:
        for k, m in enumerate(party):
            if m.get('hp', 1) <= 0: continue
            st = p.key(str(k + 1), 'solo')
            if 'Solo' not in st['msg']: p.idle(); st = p.key(str(k + 1), 'solo again')
            if 'Solo' not in st['msg']: p.log('  %s: solo %d refused: %r' % (what, m['id'], st['msg'][-40:])); continue
            p.solo = True; sn = getattr(p, 'sneak', False); p.sneak = True        # (straight on: no blow can hurt it)
            try: p.walk(to[0], to[1], near=2)
            except NavError as e: p.log('  %s: %d: %s' % (what, m['id'], e))
            finally: p.sneak = sn
            p.log('  %s: %d at %s; it at %s' % (what, m['id'], p.nav.pos(), [(a['x'], a['y'], a.get('tile')) for a in rex_near(p, to, 40)]))
    finally:
        st = p.key('0', 'party mode')
        if 'Party' not in st['msg']: p.idle(); st = p.key('0', 'party mode again')
        p.solo = 'Party' not in st['msg']
        if p.solo: p.issue('party', '%s: party mode refused: %r' % (what, st['msg'][-40:]))

def seg_urali(p, kw):
    """into the Urali's swamp past the Mighty Lizard: Topuru's tunnel, the second cave from the north north-east of
    the Nahuatla city (685,373) down to level 2 (13,244), through the caves to the one up (149,236), out at (821,349)
    on the swamp's west edge;
    then Wamap (53), the Urali's shaman, and his `ques`"""
    from run import region
    arm(p); set_close(p)
    x, y = p.nav.pos()
    if p.g.state['L'] == 0 and 262 <= x <= 274 and 179 <= y <= 190:      # on Topuru's island: the raft back to Barako
        retried(p, 'raft back', lambda: raft_off(p, region(p, *DOCK)))
    if p.g.state['L'] == 0 and p.nav.pos()[0] < 450: hub(p, ((14, True), (6, True)))   # Barako's plate, the hub, out at (534,286)
    def go():                                                        # the tunnel: a reload if a member dies in it
        gather(p); p.rest_if_hurt(0.6)
        if p.g.state['L'] == 0 and p.nav.pos()[0] < 800:
            p.walk(*URALI_DOWN); p.idle()
            st = p.g.state; p.log('  down: L%d (%d,%d)' % (st['L'], st['X'], st['Y']))
            if st['L'] != 2: p.issue('route', 'the cave (%d,%d) did not lead down: L%d (%d,%d)' % (URALI_DOWN + (st['L'], st['X'], st['Y']))); return
        if p.g.state['L'] == 2:
            gather(p); p.walk(*URALI_UP); p.idle()
            st = p.g.state; p.log('  up: L%d (%d,%d)' % (st['L'], st['X'], st['Y']))
            if st['L'] != 0: p.issue('route', 'the cave (%d,%d) did not lead up: L%d (%d,%d)' % (URALI_UP + (st['L'], st['X'], st['Y']))); return
        gather(p)
    retried(p, 'tunnel', go)
    if p.g.state['L'] != 0 or p.nav.pos()[0] < 800: return
    out = []
    def wamap():
        if p.nav.pos()[0] < URALI_FORD[0] and rex_near(p, URALI_FORD, 8): cross_alone(p, URALI_FORD_W, URALI_FORD_E, 'the Urali ford')
        out[:] = [say(p, 53, ['ques'])]
    retried(p, 'swamp', wamap)
    p.log('  Wamap: %r' % (out or [''])[0][-300:])
    if 'quest' not in (out or [''])[0].lower(): p.issue('route', 'Wamap said nothing of a quest')
    set_close(p)

def collect(p, rounds=4, only=None):
    """walk back to each member left behind (nearest first) until all stand within 4 of the Avatar: a follower more than
    a few tiles off a wall or a wood is left where it stands, as in DOS (movement_turns.md §3c); a player fetches it"""
    for _ in range(rounds):
        far = [t for t in far_members(p, 4) if only is None or t[0] == only]
        if not far: return True
        x, y = p.nav.pos(); aid, mx, my = min(far, key=lambda t: max(abs(t[1] - x), abs(t[2] - y)))
        p.log('  fetching %d at (%d,%d)' % (aid, mx, my))
        try: p.walk(mx, my, near=1)
        except NavError as e: p.log('  (%s)' % e); return False
        gather(p, r=4, turns=8)
    return not [t for t in far_members(p, 4) if only is None or t[0] == only]

TORCH, LIT_TORCH = 208, 209

def light(p, force=False):
    """underground (or force: night on the surface), a lit torch in someone's hand (se_use.md §5t: U)se a torch, it is
    readied lit in a free arm; it lights the dark, lighting.md): the party sees, and fights, only what it can see"""
    if p.g.state['L'] == 0 and not force: return True
    p.g.objects()
    if any(r['obj'] == LIT_TORCH for r in p.g.ready): return True
    mine = [r for r in p.g.objects()[1] if r['obj'] == TORCH and r.get('own', 1) == 1 and not r.get('in', 0)]
    if mine:                                                        # the Avatar's own first: only a torch in the Avatar's hand can burn a web (U)se snaps the display back to the Avatar)
        p.key('u'); st = p.display_pick(mine[0])
        if st is None: p.idle()
    else: st = p.use_pack(TORCH)
    p.idle()
    if p.g.state.get('pf'): p.key('f10', 'shut the display')     # left open ("No place to put!"), the arrows would move its crosshair, not the party
    p.g.objects(); ok = any(r['obj'] == LIT_TORCH for r in p.g.ready)
    p.log('  torch: %r lit=%s (torches left %d)' % (st and st['msg'][-50:], ok, count(p, TORCH)))
    return ok

CAMERA, FABOZZ_CAVE, FABOZZ_AT = 51, (956, 235), (46, 205)
# the cave north of the Urali village (163 quality 119) to level 2 (20,218); the stone head (actor 25, 2x2 anchored at
# (48,206)) wakes to a flash within 2 tiles west or north of it, or 1 east or south (se_use.md §5e)

def seg_fabozz(p, kw):
    """the Great Fabozz: the cave north of the Urali village (Wamap's `fabo` tells of it; lore only, not said); the camera's flash (Jimmy's,
    handed to the Avatar so the flash is at the leader's tile) beside the stone head: it talks, sets Wamap's flag
    (53, 0x80) and fades away to its place in the sun (EVENT 175)"""
    arm(p); set_close(p)
    if not count(p, CAMERA, 1):                                     # fetch the holder (the swamp walk leaves followers behind) and take it there
        own = [r.get('own', 1) for r in p.g.objects()[1] if r['obj'] == CAMERA]
        if own:
            collect(p, only=own[0]); give_one(p, CAMERA, own[0], 1)
    if not count(p, CAMERA, 1): p.issue('route', 'the Avatar has no camera'); return
    out = []
    def go():
        out[:] = []; gather(p); p.rest_if_hurt(0.6)
        if p.g.state['L'] == 0:
            p.walk(*FABOZZ_CAVE); p.idle()
            st = p.g.state; p.log('  down: L%d (%d,%d)' % (st['L'], st['X'], st['Y']))
            if st['L'] != 2: p.issue('route', 'the cave (%d,%d) did not lead down: L%d (%d,%d)' % (FABOZZ_CAVE + (st['L'], st['X'], st['Y']))); return
        light(p); gather(p); p.walk(*FABOZZ_AT); p.idle()
        if p.nav.pos() != FABOZZ_AT: p.issue('route', 'not beside the stone head: at %s' % (p.nav.pos(),)); return
        st = p.use_pack(CAMERA)
        if st is None: return
        p.log('  camera: %r talk=%s ask=%s conv=%r' % (st['msg'][-80:], st.get('talk'), st.get('ask'), st.get('conv', '')[-120:]))
        if os.environ.get('SE_SHOTS'):
            p.g.shot('flash0.png')
            for i in range(3): st = p.g.key('space'); p.log('  after flash key %d: talk=%s ask=%s more=%s conv=%r' % (i, st.get('talk'), st.get('ask'), st.get('more'), st.get('conv', '')[-120:])); p.g.shot('flash%d.png' % (i + 1))
        if st.get('ask'): out.extend(p._converse(25, st, [], 'Fabozz', False))
        else: out.append(('', st.get('conv', '') + ' ' + st['msg']))
    retried(p, 'head', go)
    said = ' '.join(r for _, r in out)
    p.log('  Fabozz: %r' % said[-300:])
    fl = p.g.flags().get(53, (0, 0))[0]
    if not fl & 0x80: p.issue('route', 'Wamap\'s flag 0x80 not set (flags %#x): the head did not wake' % fl)
    w = p.g.where(25)
    p.log('  the head now at %s' % (w,))
    if w and w[2] == 2: p.issue('route', 'the stone head is still in the cave at %s' % (w,))
    set_close(p)

FABOZZ_UP, AIELA_CAVE, CAGE, AIELA, DARDEN, GEM, WAMAP_AT = (20, 219), (986, 412), (116, 163), 2, 23, 6, (951, 331)
SWAMP_BRANCHES = ((986, 314),)                            # a tree branch (206) east of Wamap's village (the new game's object list; the one at (986,338) is in a hut)
# the head's cave up (227 quality 119) to (956,235); the cave south of the Urali village (163 quality 106) down to
# level 2 (74,196), the one way to Aiela's cage (the swinging door 275); she stands inside at (116,162)

def down_or_up(p, cave, want, via=(), step=None):
    """walk onto a cave (by the tiles via: a long swamp walk is more than the route search's limit) and check the
    level it took the party to. step: the direction of the last step onto it; the members arrive behind the leader's
    facing (movement_turns.md §3c), so it picks the side they land on (a pocket behind a cave reached only through it)"""
    for t in via: p.walk(*t, near=2); gather(p)
    if step:
        dx, dy = DIRV[step]; before = (cave[0] - dx, cave[1] - dy)
        try: p.walk(*before); p.idle(); p.key(step, 'onto the cave')
        except NavError as e: p.log('  to %s before the cave: %s' % (before, e))
    if p.g.state['L'] != want: p.walk(*cave)
    p.idle()
    st = p.g.state; p.log('  cave (%d,%d): L%d (%d,%d)' % (cave + (st['L'], st['X'], st['Y'])))
    if st['L'] != want: p.issue('route', 'the cave (%d,%d) did not lead to level %d: L%d (%d,%d)' % (cave + (want, st['L'], st['X'], st['Y']))); return False
    if getattr(p, 'loose', False): return True                       # the members trail in party mode (followers may cross the cave's tile; a soloist may not)
    off_cave(p)
    if not gather(p, r=4, turns=4): fetch(p, p.walk)   # the arrival may jam the line at a cave mouth (Triolo on the cave tile, boxed in)
    return True

def seg_aiela(p, kw):
    """Aiela's cage: a village woman's `aiel` tells of the cave south of the village (lore only, not said). Opening
    the swinging door with Aiela no more than 2 tiles west and north of it plays her scene (se_use.md §4, se_scenes.md
    §3): she joins with the giant gem, and Darden (23) is put at (115,168) to fight; his death sets Wamap's talk flag 5
    (se_combat.md §3d), which Wamap's `unit` asks for"""
    arm(p); set_close(p)
    def there():                                                     # to the cage: a reload if a member dies on the way
        gather(p); p.rest_if_hurt(0.6)
        if p.g.state['L'] == 2 and max(abs(p.nav.pos()[0] - CAGE[0]), abs(p.nav.pos()[1] - CAGE[1])) > 60:
            light(p)
            if not down_or_up(p, FABOZZ_UP, 0): return
            gather(p)
        if p.g.state['L'] == 0:
            for x, y in SWAMP_BRANCHES:                              # torches for the dark: a tarred strip on a branch (se_use.md §5s)
                if count(p, 191) < 1 or count(p, TORCH) >= 3: break
                if get_at(p, x, y, 206, tries=3): use_on_pack(p, 191, 206, 'a torch')
            p.log('  torches %d, tarred strips %d' % (count(p, TORCH), count(p, 191)))
            if not down_or_up(p, AIELA_CAVE, 2, via=(WAMAP_AT,)): return
            gather(p)
        light(p); p.walk(CAGE[0], CAGE[1] + 1); p.idle(); gather(p, r=2)
    retried(p, 'cage', there)
    if p.nav.pos() != (CAGE[0], CAGE[1] + 1): p.issue('route', 'not at the cage door: at %s L%d' % (p.nav.pos(), p.g.state['L'])); return
    out = []
    def scene():
        out[:] = []
        st = p.act('u', 'up', 'the cage door'); p.idle(); st = p.g.state
        p.log('  door: %r talk=%s ask=%s conv=%r' % (st['msg'][-80:], st.get('talk'), st.get('ask'), st.get('conv', '')[-160:]))
        if st.get('ask'): out.extend(p._converse(AIELA, st, [], 'Aiela', False))
        for _ in range(4):                                           # the scene's pages
            if not (p.g.state.get('talk') or p.g.state.get('more')): break
            p.key('space', 'the scene'); out.append(('', p.g.state.get('conv', '')))
        p.idle()
        if not in_party(p, AIELA): p.issue('route', 'Aiela did not join: %r' % p.g.state['msg'][-80:]); return
        d = p.g.where(DARDEN); p.log('  Darden at %s' % (d,))
        for _ in range(3):
            fs = [a for a in p.foes() if a['id'] == DARDEN]
            if not fs: break
            p.fight(loot=False)
        p.idle()
    retried(p, 'darden', scene)
    p.log('  scene: %r' % ' '.join(r for _, r in out)[-300:])
    p.log('  party %s; gem %d' % ([m['id'] for m in p.g.state['party']], count(p, GEM)))
    if not count(p, GEM): p.issue('route', 'no giant gem in the party')
    a = p.actor(DARDEN)
    fl = p.g.flags().get(53, (0, 0))[0]
    p.log('  Darden %s; Wamap flags %#x' % (a and (a['x'], a['y'], a['hp']), fl))
    if not fl & 0x20: p.issue('route', 'Wamap\'s flag 5 not set (flags %#x): Darden lives' % fl)
    set_close(p)

AIELA_UP, URALI_BACK, URALI_OUT, KURAK = (74, 196), (821, 349), (13, 245), (409, 284)
# back from the cage: the cave up (227 quality 106) to (986,413) over the stepping stones; the swamp's cave
# (163 quality 105) down to level 2 by (149,236); the cave up (227 quality 114) to Topuru's tunnel mouth (685,373);
# west overland to Aloron (16) in Kurak

def seg_kurak(p, kw):
    """back to Aloron with Aiela: his `unit` (yes): Kurak's bit was set by her scene (se_scenes.md §3); his talk
    says so ("rescued Aiela"). He sleeps past sunrise: the bot waits turn by turn for him to wake"""
    arm(p); set_close(p)
    def back():
        gather(p); p.rest_if_hurt(0.6)
        if p.g.state['L'] == 2 and p.nav.pos()[0] > 60:              # by the cage
            light(p)
            if not down_or_up(p, AIELA_UP, 0): return
            gather(p)
        if p.g.state['L'] == 0 and p.nav.pos()[0] > 800:
            if not down_or_up(p, URALI_BACK, 2, via=(WAMAP_AT,)): return
            gather(p)
        if p.g.state['L'] == 2:
            light(p)
            if not down_or_up(p, URALI_OUT, 0): return
            gather(p)
    retried(p, 'swamp back', back)
    if p.g.state['L'] != 0 or p.nav.pos()[0] > 800: p.issue('route', 'not out of the swamp: L%d %s' % (p.g.state['L'], p.nav.pos())); return
    out = []
    def aloron():
        for t in ((600, 330),):                                        # the long walk west by Yolaru (the route search's limit)
            if p.nav.pos()[0] > t[0] + 20: p.walk(*t, near=3); gather(p)
        w = p.g.where(16)
        if w: p.walk(w[0], w[1], near=3)
        wait_for_day(p, 16)                                            # asleep at night (worktype 0x91): rest till sunrise
        out[:] = [say(p, 16, ['unit'], yes=True)]
    retried(p, 'kurak', aloron)
    r = (out or [''])[0]
    p.log('  Aloron: %r' % r[-400:])
    if 16 not in chiefs(p): p.issue('route', 'Kurak has not joined (chiefs %s)' % [CHIEFS[c] for c in chiefs(p)])
    if 'rescued aiela' not in r.lower(): p.issue('route', 'Aloron did not speak of Aiela\'s rescue')
    set_close(p)

HALAWA, HALISA, GRENADE, LIT_GRENADE, BOULDER = 29, 30, 137, 138, 167
BOULDER_EGG, BLAST_AT, FALLS, FALLS_CAVE, PLATEAU_UP, FALLS_FOOT = (295, 64), (296, 64), (292, 66), (293, 67), (25, 132), (292, 67)
PLATEAU_DOWN, FALLS_UP = (272, 68), (45, 131)                 # the plateau's cave down, level 2's cave up to the falls
# the waterfall north of Barako (se_use.md §5c): the egg (295,64) hatches a boulder there (chance 201) once the party
# comes within its window but more than 8 tiles off; a blast centred one east of its anchor pushes it west, three
# steps on the no-east ground, onto (292,64): it dams the falls (292,66) and the cave behind (293,67) opens (163
# quality 101, to level 2 (45,131)); the cave up (25,132) (quality 102) to the gorillas' plateau (272,68), Halisa (30)

def throw_at(p, obj_n, tx, ty):
    """D)rop one obj_n onto (tx,ty) (range 8, the line clear: se_move.md §6): D, the thing in the display, the
    crosshair from the leader to the tile, Enter"""
    rows = [r for r in p.g.objects()[1] if r['obj'] == obj_n and not r.get('in', 0)]
    if not rows: p.log('  throw: no %d loose' % obj_n); return None
    p.idle(); p.key('d', 'throw'); st = p.display_pick(rows[0])
    if st is None: p.idle(); return None
    if 'How many' in st['msg']: p.g.type('1'); st = p.g.state
    x, y = p.nav.pos(); dx, dy = tx - x, ty - y
    for _ in range(abs(dx)): st = p.key('right' if dx > 0 else 'left', 'aim')
    for _ in range(abs(dy)): st = p.key('down' if dy > 0 else 'up', 'aim')
    st = p.key('ret', 'throw'); p.log('  throw %d at (%d,%d): %r' % (obj_n, tx, ty, st['msg'][-60:])); p.idle()
    return st

def boulder_at(p):
    return [(o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] == BOULDER]

def seg_barako(p, kw):
    """Halawa (29), queen of the Barakos: `hali`, her daughter taken by gorillas. The boulder above the waterfall,
    blasted onto the falls, dams them; through the cave behind and level 2 to the plateau; the gorillas fought;
    Halisa's greeting (her rescue) sets Halawa's bit; Halawa's `unit`"""
    arm(p); set_close(p)
    x, y = p.nav.pos()
    if p.g.state['L'] == 0 and y > 230: hub(p, ((13, False), (7, False)))     # Kurak to plate 13, the hub, out at Barako's plate 14 (376,173)
    out = {}
    def halawa():
        w = p.g.where(HALAWA)
        if w: p.walk(w[0], w[1], near=3)
        wait_for_day(p, HALAWA)
        out['hali'] = say(p, HALAWA, ['hali'])
    x, y = p.nav.pos()
    past = HALAWA in chiefs(p) or p.g.state['L'] == 2 or (abs(x - 273) < 15 and 68 < y < 112)   # Halisa found already, or on the way there
    if not past: retried(p, 'halawa', halawa); p.log('  Halawa: %r' % out.get('hali', '')[-300:])
    def dam():
        gather(p)
        p.walk(*FALLS_FOOT); gather(p, r=4)                             # the walk in from the south passes the egg's window more than 8 off
        b = boulder_at(p); p.log('  boulders %s' % b)
        if BOULDER_EGG not in b: p.issue('route', 'no boulder hatched at %s (%s)' % (BOULDER_EGG, b)); return
        st = p.use_pack(GRENADE); p.log('  grenade: %r' % (st and st['msg'][-60:]))
        st = throw_at(p, LIT_GRENADE, *BLAST_AT)                        # up onto the ledge: a lit grenade thrown bursts where it lands (se_move.md §6)
        for _ in range(5):
            if not count(p, LIT_GRENADE) and not [o for o in p.g.objects()[0] if o['obj'] == LIT_GRENADE]: break
            p.key('space', 'the fuse')
        p.idle(); b = boulder_at(p)
        falls = [o for o in p.g.objects()[0] if o['obj'] == 150 and (o['x'], o['y']) == FALLS]
        p.log('  after the blast: boulders %s, waterfall %s: %r' % (b, 'there' if falls else 'gone', p.g.state['msg'][-80:]))
        if falls: p.issue('route', 'the falls are not dammed (boulders %s)' % b)
    if not past: retried(p, 'falls', dam)
    def plateau():
        gather(p); p.nav.refresh()
        if p.g.state['L'] == 0 and p.nav.pos()[1] < 90 and abs(p.nav.pos()[0] - 280) < 30 and not (abs(p.nav.pos()[0] - 273) < 15 and p.nav.pos()[1] > 68):
            if not down_or_up(p, FALLS_CAVE, 2): return
            gather(p)
        if p.g.state['L'] == 2:
            if not down_or_up(p, PLATEAU_UP, 0): return
            gather(p)
        w = p.g.where(HALISA); p.log('  Halisa at %s' % (w,))
        if w: p.walk(w[0], w[1], near=4)
        if p.foes(): p.fight(loot=False)
        out['halisa'] = say(p, HALISA, [])
    if HALAWA not in chiefs(p): retried(p, 'plateau', plateau); p.log('  Halisa: %r' % out.get('halisa', '')[-300:])
    def unite():
        x, y = p.nav.pos()
        if p.g.state['L'] == 0 and abs(x - 273) < 15 and 68 < y < 112:  # the plateau is closed in: back the way in
            if not down_or_up(p, PLATEAU_DOWN, 2): return
            gather(p)
        if p.g.state['L'] == 2:
            if not down_or_up(p, FALLS_UP, 0): return
            gather(p)
        w = p.g.where(HALAWA)
        if w: p.walk(w[0], w[1], near=3)
        wait_for_day(p, HALAWA)
        out['unit'] = say(p, HALAWA, ['unit'], yes=True)
    retried(p, 'barako', unite)
    p.log('  Halawa: %r' % out.get('unit', '')[-400:])
    if HALAWA not in chiefs(p): p.issue('route', 'Barako has not joined (chiefs %s)' % [CHIEFS[c] for c in chiefs(p)])
    set_close(p)

CHAFBLUM, SHARPTOOTH, BELL, PLACHTA, SPEAR, SHAMAP_SPEAR = 20, 181, 43, 63, 26, 1
DISQ_SPEAR = (378, 564)                                   # a spear (26) lying in Disquiqui (the new game's object list)
LIGHTEN = (128, 124, 177)                                 # the bamboo pole, the rattle, the wire screen: to Aiela when the Avatar is laden

def swap_weapon(p, obj_n):
    """ready obj_n on the Avatar; a weapon in hand comes off first (a readied place selected with no verb armed
    unreadies it, equipment.md §5; a taken place says `No place to put!`)"""
    p.g.objects()
    for r in [r for r in p.g.ready if r['id'] == 1 and r['obj'] in WEAPONS and r['obj'] != obj_n]:
        p.idle()
        if p.g.state.get('inv') or p.g.state.get('pf'): p.key('f10', 'the display shut first')   # left open by earlier display work, its crosshair may not reach the figure
        st = p.doll_pick(1, r['slot'], se=True); p.log('  unready %d: %r' % (r['obj'], st and st['msg'][-40:])); p.idle()
    ready(p, obj_n); p.g.objects()
    p.log('  readied: %s' % [(r['id'], r['obj']) for r in p.g.ready if r['id'] == 1])
    return any(r['id'] == 1 and r['obj'] == obj_n for r in p.g.ready)

def seg_disquiqui(p, kw):
    """Chafblum (20), Disquiqui's chief: `unit`, the plachta drunk (y): the bell (43) and a jug of plachta (63).
    The jug on a spear (26): the spear of Shamap (1) (se_use.md §5m). Readied, one blow that lands puts Sharptooth
    (181, the tyrannosaurus at (421,584)) to sleep (se_combat.md §3c); the bell on its neck (§5i) sets Chafblum's bit"""
    arm(p); set_close(p)
    x, y = p.nav.pos()
    if p.g.state['L'] == 0 and y < 300: hub(p, ((14, False), (2, False)))      # Barako's plate 14, the hub, out at plate 9 (369,604)
    me = p.g.state['party'][0]
    if me.get('lim') and me['wt'] > me['lim'] * 0.7 and in_party(p, AIELA):
        for o in LIGHTEN: give_one(p, o, 1, AIELA)
    out = {}
    def chafblum():
        if count(p, BELL) and count(p, PLACHTA): return
        w = p.g.where(CHAFBLUM)
        if w: p.walk(w[0], w[1], near=3)
        wait_for_day(p, CHAFBLUM)
        out['unit'] = say(p, CHAFBLUM, ['unit'], yes=True)
        if not count(p, SPEAR) and not count(p, SHAMAP_SPEAR): get_at(p, DISQ_SPEAR[0], DISQ_SPEAR[1], SPEAR, tries=3)
    retried(p, 'chafblum', chafblum)
    p.log('  Chafblum: %r' % out.get('unit', '')[-400:])
    p.log('  bell %d, plachta %d, spear %d' % (count(p, BELL), count(p, PLACHTA), count(p, SPEAR)))
    if not count(p, SHAMAP_SPEAR) and not any(r['obj'] == SHAMAP_SPEAR for r in p.g.ready):
        if not (count(p, PLACHTA) and count(p, SPEAR, 1)): p.issue('route', 'no plachta or spear for the spear of Shamap'); return
        use_on_pack(p, PLACHTA, SPEAR, 'the spear of Shamap')
    if not count(p, SHAMAP_SPEAR): p.issue('route', 'no spear of Shamap'); return
    def shamap():                                                    # carried or readied (count sees only the pack)
        p.g.objects(); return count(p, SHAMAP_SPEAR) + sum(1 for r in p.g.ready if r['obj'] == SHAMAP_SPEAR)
    def sharptooth():
        shun, hz = p.shun, p.nav.hazard_fn
        p.shun = None; p.nav.hazard_fn = None; p.nav.hazard = set()      # this one is fought
        home = None
        try:
            w = p.g.where(SHARPTOOTH)
            if not w: p.issue('route', 'no Sharptooth'); return
            p.walk(w[0] - 10, w[1], near=3); gather(p, r=3)              # the others wait out of its reach
            home = p.nav.pos()
            swap_weapon(p, SHAMAP_SPEAR)                                 # only now: its one blow is spent on whatever it lands on (a lesser foe on the way dies of it)
            peace(p); st = p.key('1', 'solo'); p.solo = True; p.nav.refresh(); p.log('  solo: %r' % st['msg'][-40:])
            if not p.g.state['combat']: p.key('b', 'combat on')
            stuck = 0
            for _ in range(250):                                         # the spear of Shamap becomes a plain spear when its blow lands
                                                                         # (250 keys: from the wrong side of the rocks west of it the way
                                                                         # round is 83 steps, and an awake one moves: the ST run, 2026-12-19)
                if not shamap() or p.g.state['over']: break
                a = p.actor(SHARPTOOTH)
                if not a: p.log('  Sharptooth out of sight'); break
                x, y = p.nav.pos()
                if max(abs(a['x'] - x), abs(a['y'] - y)) <= 1:              # a blow finds it at its own tile (its other cells are only drawn)
                    p.key('a', 'attack'); st = p.aim_fire(a['x'] - x, a['y'] - y, 'Sharptooth')
                    a = p.actor(SHARPTOOTH); p.log('  blow: %r; Sharptooth %s' % (st['msg'][-60:], a and {k: a.get(k) for k in ('x', 'y', 'hp', 'sl', 'on')}))
                elif stuck >= 3 and max(abs(a['x'] - x), abs(a['y'] - y)) <= 5:   # no way beside it: thrown (it reaches 5, se_combat.md
                    stuck = 0; p.key('a', 'attack'); st = p.aim_fire(a['x'] - x, a['y'] - y, 'the spear thrown'); p.idle()   # §2); a miss
                    a = p.actor(SHARPTOOTH); p.log('  thrown from %s: %r; Sharptooth %s' % ((x, y), st['msg'][-60:], a and {k: a.get(k) for k in ('x', 'y', 'sl')}))
                    lie = [o for o in p.g.objects()[0] if o['obj'] == SHAMAP_SPEAR]   # lies where it ended (§3b): fetched
                    if lie and not shamap():
                        get_at(p, lie[0]['x'], lie[0]['y'], SHAMAP_SPEAR, tries=3); p.idle()
                        if count(p, SHAMAP_SPEAR): swap_weapon(p, SHAMAP_SPEAR)
                else:
                    # it fills two columns and four rows: (x-1,y-2)..(x,y+1) facing north, one lower facing south: no way through
                    body = {(a['x'] + dx, a['y'] + dy) for dx in (-1, 0) for dy in (-2, -1, 0, 1, 2)}   # (2026-12-23: walked against its
                    keep = p.nav.temp; p.nav.temp = {**keep, **{t: 1 for t in body}}
                    try: path = p.nav.route(x, y, {(a['x'] + dx, a['y'] + dy) for dx in (-1, 0, 1) for dy in (-1, 0, 1)} - body, limit=20000)
                    finally: p.nav.temp = keep
                    if not path and not getattr(p, '_st_noway', 0):
                        p._st_noway = 1; p.log('  no way to Sharptooth\'s side from %s: it at (%d,%d) %s' % ((x, y), a['x'], a['y'], {k: a.get(k) for k in ('sl', 'on', 'wt')}))
                    st = p.key(VDIR[(path[0][0] - x, path[0][1] - y)] if path else 'space', 'close in')   # head for 180 turns)
                    stuck = stuck + 1 if p.nav.pos() == (x, y) else 0
                    if os.environ.get('SE_SHARP_LOG'): p.log('  close in: at %s, it (%d,%d); path %d to %s -> %s' % ((x, y), a['x'], a['y'], len(path or []), path and path[-1], p.nav.pos()))
            if p.g.state['combat']: p.key('b', 'combat off')
            a = p.actor(SHARPTOOTH); p.log('  Sharptooth after the spear: %s; spear of Shamap %d' % (a and {k: a.get(k) for k in ('x', 'y', 'sl', 'on')}, shamap()))
            if shamap(): raise NavError('the spear of Shamap never landed')
            if not (a and a.get('sl')): raise NavError('struck, and Sharptooth woke at once')   # (a sleeper wakes 1 turn in 21, se_combat.md
                                                                         # §3i, and the spear is a plain one now: the save again)
            x, y = p.nav.pos()
            if max(abs(a['x'] - x), abs(a['y'] - y)) > 1:                  # struck by a throw: up to it, round the sleeper as the game has it
                p.idle(); p.nav.refresh(); sn = getattr(p, 'sneak', False); p.sneak = True
                try: p.walk(a['x'], a['y'], near=1); p.idle()
                except NavError as e: p.log('  to the sleeping Sharptooth: %s' % e)
                finally: p.sneak = sn
                x, y = p.nav.pos()
            if a and max(abs(a['x'] - x), abs(a['y'] - y)) <= 1:            # the bell on its own tile, from the tile beside it
                st = p.use_pack(BELL)
                if st and asks_on(st):
                    for _ in range(abs(a['x'] - x)): st = p.key('right' if a['x'] > x else 'left', 'aim')
                    for _ in range(abs(a['y'] - y)): st = p.key('down' if a['y'] > y else 'up', 'aim')
                    st = p.key('ret', 'the bell')
                p.log('  bell: %r' % (st and st['msg'][-80:])); p.idle()
            else: p.issue('route', 'not beside Sharptooth for the bell: at (%d,%d), it %s' % (x, y, a and (a['x'], a['y'])))
        finally:
            p.shun, p.nav.hazard_fn = shun, hz
            if getattr(p, 'solo', False):
                p.idle()
                try: p.walk(home[0], home[1], near=2)
                except NavError as e: p.log('  back to the others: %s' % e)
                p.solo = False
                st = p.key('0', 'party mode'); p.log('  %r' % st['msg'][-40:]); p.nav.refresh()
    retried(p, 'sharptooth', sharptooth)
    if count(p, 118): swap_weapon(p, 118)                          # the fire axe back in hand
    p.log('  Chafblum flags %#x' % p.g.flags().get(CHAFBLUM, (0, 0))[0])
    if CHAFBLUM not in chiefs(p): p.issue('route', 'Disquiqui has not joined (chiefs %s)' % [CHIEFS[c] for c in chiefs(p)])
    set_close(p)

APHAZZ, PINDE = 88, 55

def invoke_heal(p, frac=0.6, tries=8):
    """Triolo invokes Aphazz with pinde (se_invoke.md §1-2): U)se his totem, the offering picked from his pack;
    the hurt members near heal 1-10. Stands in for U6's Heal (Player.heal_up); the number of invocations"""
    n = 0
    if getattr(p, 'solo', False): return 0                           # in solo mode the display shows the soloist alone: no other
                                                                     # member's totem (a fetch's walk can meet a fight, 2026-12-15)
    for _ in range(tries):
        party = p.g.state['party']
        x, y = p.nav.pos()
        def near(m):                                                 # Aphazz reaches the 11 x 9 tiles round the leader
            a = p.actor(m['id']) if m['id'] != 1 else {'x': x, 'y': y}
            return a and abs(a['x'] - x) <= 5 and abs(a['y'] - y) <= 4
        hurt = [m for m in party if m['max'] and 0 < m['hp'] < m['max'] * frac]
        if not hurt or not in_party(p, 9): break
        snap = tuple((m['id'], m['hp']) for m in party)
        if getattr(p, 'aphazz_idle', None) == (snap, (x, y)): break     # it did nothing here a moment ago
        if not any(near(m) for m in hurt):
            if p.g.state.get('combat'):                               # in a fight the others chase their foe and do not come: the Avatar
                w = min(hurt, key=lambda m: m['hp'] / m['max']); a = p.actor(w['id'])   # goes to the worst hurt (2026-12-23: Triolo died of
                if a and max(abs(a['x'] - x), abs(a['y'] - y)) <= 20:                  # a serpent woman's poison while he was waited for)
                    try: p.nav.goto(a['x'], a['y'], near=3)
                    except NavError as e: p.log('  to the hurt %d: %s' % (w['id'], e))
                    p.idle(); x, y = p.nav.pos()
            if not any(near(m) for m in hurt): gather(p); x, y = p.nav.pos()
            if not any(near(m) for m in hurt): p.log('  the hurt %s are out of Aphazz\'s reach' % [m['id'] for m in hurt]); break
        pin = rows_of(p, PINDE, inside=0)
        if not pin and rows_of(p, PINDE): take_out(p, PINDE, 'pinde out of the pouch'); pin = rows_of(p, PINDE, inside=0)
        if not pin: p.log('  no pinde left for Aphazz'); break
        if not rows_of(p, APHAZZ, inside=0) and rows_of(p, APHAZZ): take_out(p, APHAZZ, 'the totem out of the pouch')
        p.idle(); peace(p); st = p.use_pack(APHAZZ)                    # (with combat mode on the display would not leave the Avatar: 2026-12-12)
        if st is None or st.get('verb') != 'X': p.log('  invoke: %r' % (st and st['msg'][-80:])); p.idle(); break
        st = p.display_pick(pin[0])
        p.log('  Aphazz: %r' % (st and st['msg'][-80:])); p.idle()
        if not st or 'healed' not in st['msg']: p.aphazz_idle = (snap, (x, y)); break
        n += 1
    if n: p.log('  invoked x%d: party %s' % (n, ' '.join('%d:%d/%d' % (m['id'], m['hp'], m['max']) for m in p.g.state['party'])))
    return n

def crystal_heal(p, frac=0.35):
    """the Kotl city's healing crystals (252, se_use.md §5v): U)se one `On ` a member below frac, healed to the full;
    after Aphazz, when the pinde is gone (the panel's robosauruses and argent sergeants, the A1200 2026-12-22)"""
    n = 0
    if getattr(p, 'solo', False): return 0
    for m in sorted(p.g.state['party'], key=lambda m: m['hp'] / max(1, m['max'])):
        if not (m['max'] and 0 < m['hp'] < m['max'] * frac and p.in_view(m['id'])): continue
        if m['id'] == 1: continue                                    # (the engine's `On ` finds no person on the Avatar's own tile,
                                                                     # npc_at: a crystal meant for him went to Shamuru or nothing;
                                                                     # whether DOS takes him there is still to read, 2026-12-22)
        if not rows_of(p, CRYSTALS, inside=0):
            if not rows_of(p, CRYSTALS): break
            take_out(p, CRYSTALS, 'a crystal out of the pouch')
        rows = rows_of(p, CRYSTALS, inside=0)
        if not rows: break
        own = rows[0].get('own', 1); a = p.actor(m['id']) if m['id'] != 1 else None
        if a and own != m['id']:                                     # `On ` reaches one tile from the holder (se_use.md §5v:
            h = p.actor(own) if own != 1 else dict(zip(('x', 'y'), p.nav.pos()))   # `Out of range!`, Johann, the A1200 2026-12-22)
            if h and max(abs(a['x'] - h['x']), abs(a['y'] - h['y'])) > 1:
                if own != 1: p.log('  crystal: %d holds them, %d is not beside' % (own, m['id'])); continue
                try: p.nav.goto(a['x'], a['y'], near=1)
                except NavError as e: p.log('  crystal: to %d: %s' % (m['id'], e)); continue
        p.idle(); peace(p); st = p.use_pack(CRYSTALS)
        if st is None: p.idle(); break
        x0, y0 = p.nav.pos(); a = p.actor(m['id']) if m['id'] != 1 else {'x': x0, 'y': y0}
        if not a: p.idle(); continue
        dx, dy = a['x'] - x0, a['y'] - y0                                # the `On ` crosshair starts where the last one was, not on the
        st = p.g.state                                                   # Avatar (aim_at's start): a crystal for him went to Shamuru,
        for _ in range(14):                                              # a body, nothing (the A1200 2026-12-22): walked by its place
            cx, cy = int(st.get('cx', 0)), int(st.get('cy', 0))
            if (cx, cy) == (dx, dy): break
            st = p.key('right' if cx < dx else 'left' if cx > dx else 'down' if cy < dy else 'up', 'the crystal\'s crosshair')
        st = p.key('ret', 'a crystal on %d' % m['id']); p.idle()
        p.log('  crystal on %d: %r' % (m['id'], st['msg'][-60:]))
        if 'healed' in st['msg']: n += 1
    if n: p.log('  crystals x%d (%d left): party %s' % (n, count(p, CRYSTALS), ' '.join('%d:%d/%d' % (m['id'], m['hp'], m['max']) for m in p.g.state['party'])))
    return n

def se_heal(p, frac=0.6, tries=8):
    """Aphazz, then the crystals. In solo mode (a fetch) neither reaches the others: party mode first, as a player would
    (the Avatar stood alone while a soloist walked, was beaten to near death and the try was lost: the panel and
    the queen, the A1200 2026-12-22); the fetch then goes on with the next straggler"""
    if getattr(p, 'solo', False):
        st = p.key('0', 'party mode to heal')
        if 'Party' in st['msg']: p.solo = False; p.log('  out of solo mode to heal')
    return invoke_heal(p, frac, tries) + crystal_heal(p)

def seg_totemdbg(p, kw):
    """dev: U, the display, then + a few times: the shown member and combat mode after each key"""
    st = p.g.state
    p.log('  start: combat %s foes %s party %s sa %s' % (st.get('combat'), len(st.get('foes') or []), [m['id'] for m in st['party']], st.get('sa')))
    peace(p); st = p.g.state; p.log('  after peace: combat %s' % st.get('combat'))
    st = p.key('u'); p.log('  u: verb %r sa %s pf %s msg %r combat %s' % (st.get('verb'), st.get('sa'), st.get('pf'), st['msg'][-50:], st.get('combat')))
    if not st.get('pf'): st = p.key('tab'); p.log('  tab: sa %s pf %s combat %s' % (st.get('sa'), st.get('pf'), st.get('combat')))
    for i in range(6):
        st = p.key('plus'); p.log('  plus %d: sa %s pf %s verb %r combat %s msg %r' % (i, st.get('sa'), st.get('pf'), st.get('verb'), st.get('combat'), st['msg'][-50:]))
    p.idle()

def seg_members(p, kw):
    """dev: the members' actor records, then again after 6 steps south and 6 turns"""
    def show(t):
        for m in p.g.state['party']:
            a = p.actor(m['id']); p.log('  %s %d: %s' % (t, m['id'], {k: a.get(k) for k in ('x', 'y', 'wt', 'wn', 'sl', 'pa', 'z', 'hp')} if a else None))
    show('before'); x, y = p.nav.pos()
    for _ in range(6): p.key('down', 'step')
    for _ in range(6): p.key('space', 'pass')
    show('after')

def seg_plate(p, kw):
    """dev: ride plate SE_PLATE, then the members and the foes each key for SE_N keys (a shot each)"""
    def show(t):
        for m in p.g.state['party']:
            a = p.actor(m['id']); p.log('  %s %d: %s' % (t, m['id'], {k: a.get(k) for k in ('x', 'y', 'wt', 'sl', 'pa', 'hp')} if a else None))
        p.log('  %s foes %s min %s msg %r' % (t, [(a['id'], a['x'], a['y'], a['hp']) for a in p.foes()], p.g.state.get('min'), p.g.state['msg'][-120:]))
    show('before'); ride(p, int(os.environ.get('SE_PLATE', '14')), True); show('arrived'); p.g.shot('plate.png')
    for i in range(int(os.environ.get('SE_N', '4'))):
        p.g.key('space'); show('key %d' % i); p.g.shot('plate%02d.png' % i)

def seg_reach(p, kw):
    """dev: route lengths from here to each x,y in SE_TO (semicolon separated); SE_AVOID x,y;... kept off"""
    p.nav.refresh(); x, y = p.nav.pos()
    for t in filter(None, os.environ.get('SE_AVOID', '').split(';')):
        ax, ay = map(int, t.split(',')); p.nav.avoid.add((p.g.state['L'], ax, ay))
    for t in os.environ.get('SE_TO', '').split(';'):
        tx, ty = map(int, t.split(',')); r = p.nav.route(x, y, [(tx, ty)])
        p.log('  reach (%d,%d) from (%d,%d): %s' % (tx, ty, x, y, len(r) if r else r))
        if not r:                                                  # the nearest walkable tile to it
            from nav import DIRV
            seen = {(x, y)}; q = [(x, y)]; S = p.nav.span
            for cx, cy in q:
                for dx, dy in DIRV.values():
                    n = ((cx + dx) % S, (cy + dy) % S)
                    if n not in seen and p.nav.cost(*n) is not None and p.nav.step_ok(cx, cy, *n): seen.add(n); q.append(n)
            b = min(seen, key=lambda t: abs(t[0] - tx) + abs(t[1] - ty)); p.log('    nearest of %d walkable: %s' % (len(seen), b))

def seg_passmap(p, kw):
    """dev: the pass map over SE_BOX x0,y0,x1,y1 into passmap.txt (. walkable, + walkable but harmful, ~ water, # neither), then a walk to SE_SHOT x,y and a shot"""
    p.nav.refresh(); x0, y0, x1, y1 = map(int, os.environ['SE_BOX'].split(','))
    reach = set()
    if os.environ.get('SE_FLOOD'):                                   # o: reached from here by the bot's own step test (edges, diagonals)
        from nav import DIRV, DBIT
        q = [tuple(map(int, os.environ['SE_FROM'].split(','))) if os.environ.get('SE_FROM') else p.nav.pos()]; reach = set(q)
        for cx, cy in q:
            for dx, dy in list(DIRV.values()) + list(DBIT):
                n = (cx + dx, cy + dy)
                if n in reach or not (x0 <= n[0] <= x1 and y0 <= n[1] <= y1): continue
                if p.nav.cost(*n) is not None and p.nav.step_ok(cx, cy, *n): reach.add(n); q.append(n)
    with open(os.path.join(p.g.out, 'passmap.txt'), 'w') as f:
        for y in range(y0, y1 + 1): f.write('%4d ' % y + ''.join('o' if (x, y) in reach else {None: None, 25: '+'}.get(p.nav.cost(x, y), '.') or ( '~' if p.nav.pm[(y % p.nav.span) * p.nav.span + x % p.nav.span] & 8 else '#') for x in range(x0, x1 + 1)) + '\n')
    if os.environ.get('SE_SHOT'):
        tx, ty = map(int, os.environ['SE_SHOT'].split(',')); p.walk(tx, ty); p.idle(); p.g.shot('there.png')

def seg_edges(p, kw):
    """dev: the step test both ways along SE_COL x,y0,y1 (S = south step ok, N = north step ok)"""
    p.nav.refresh(); x, y0, y1 = map(int, os.environ['SE_COL'].split(','))
    for y in range(y0, y1):
        p.log('  (%d,%d)->(%d,%d): S=%d N=%d cost=%s/%s' % (x, y, x, y + 1, p.nav.step_ok(x, y, x, y + 1), p.nav.step_ok(x, y + 1, x, y), p.nav.cost(x, y), p.nav.cost(x, y + 1)))
    objs = p.g.objects()[0]
    for y in range(y0, y1):
        here = [(o['obj'], o.get('tile'), o.get('name')) for o in objs if (o['x'], o['y']) == (x, y)]
        if here: p.log('  objects at (%d,%d): %s' % (x, y, here))

def seg_kinds(p, kw):
    """dev: the actors of this level whose kind is in SE_KIND (comma separated obj numbers)"""
    want = {int(k) for k in os.environ.get('SE_KIND', '292').split(',')}
    for a in p.g.actors():
        if a.get('on') in want: p.log('  kind %s' % a)

def seg_actors(p, kw):
    """dev: the actors within 10 tiles"""
    x, y = p.nav.pos()
    for a in p.g.actors():
        if abs(a['x'] - x) <= 10 and abs(a['y'] - y) <= 10: p.log('  actor %s' % a)

def seg_gear(p, kw):
    """dev: what each member carries and has readied"""
    p.log('  talk flags of 33 (a game begun = bit 0): %s' % (p.g.flags().get(33),))
    _, inv = p.g.objects()
    for m in p.g.state['party']:
        p.log('  %d cm=%s ready=%s pack=%s' % (m['id'], m.get('cm'), [(r['slot'], r['obj']) for r in p.g.ready if r['id'] == m['id']],
              [(r['obj'], r.get('name'), r.get('qty')) for r in inv if r.get('own', 1) == m['id']]))

def seg_state(p, kw):
    """dev: the state as the game reports it"""
    st = p.g.state; p.log('  state: talk=%s ask=%s askc=%r conv=%r' % (st.get('talk'), st.get('ask'), st.get('askc'), st.get('conv', '')[-300:]))

def seg_where(p, kw):
    """dev: where the actors in SE_WHO (comma separated ids) stand"""
    for a in os.environ.get('SE_WHO', '3,8').split(','):
        p.log('  %s %s at %s %s' % (a, kw.get(int(a), ('?',))[0], p.g.where(int(a)), next((r for r in p.g.actors() if r['id'] == int(a)), '')))

def seg_objs(p, kw):
    """dev: the objects and actors near the party (within SE_R, default 10)"""
    r = int(os.environ.get('SE_R', '10')); x, y = p.nav.pos()
    for o in sorted(p.g.objects()[0], key=lambda o: (o['y'], o['x'])):
        if max(abs(o['x'] - x), abs(o['y'] - y)) <= r: p.log('  obj %s' % {k: v for k, v in o.items() if k in ('obj', 'x', 'y', 'fr', 'q', 'i', 'name', 'st')})
    for a in p.g.actors():
        if max(abs(a['x'] - x), abs(a['y'] - y)) <= r: p.log('  actor %s' % a)

def seg_doors(p, kw):
    """dev: the doors near the party, from a fresh pass map"""
    p.nav.refresh(); x, y = p.nav.pos()
    p.log('  doors: %s' % sorted((k, v) for k, v in p.nav.doors.items() if abs(k[0] - x) <= 6 and abs(k[1] - y) <= 6))

def seg_reload(p, kw):
    """dev: Ctrl-R slot 1 (after a save:NAME)"""
    restore(p, 'slot 1')

JUMU, HIDE, EXTINGUISHER, FROZEN_LAVA = 34, 19, 94, 57
LAVA_EDGE, LAVA_WAY = (761, 835), ((762, 835), (763, 835), (764, 835), (765, 835))   # the flowing rock east of the village: four tiles hardened, one by one, from the west
HIDE_AT, SACRED_CAVE, SACRED_VIA, SACRED_UP = (170, 100), (929, 844), (), (177, 132)   # the sacred hide on level 2; the cave far east of the village (163 quality 120, to (177,132))

def probe_box(p):
    """dev (SE_BOX set): the pass map where the party stands into passmap.txt, then the segment ends"""
    if not os.environ.get('SE_BOX'): return False
    seg_passmap(p, {}); return True

def seg_jukari(p, kw):
    """Jumu (34), chief of the Jukari: `hide`, the sacred hide (19) lost beyond the flowing rock. The fire
    extinguisher (94, the Avatar's) U)sed on lava hardens it (se_use.md §5o): the way to the hide on level 2;
    back with it, Jumu's `unit` (yes)"""
    arm(p); set_close(p)
    x, y = p.nav.pos()
    if p.g.state['L'] == 0 and x < 600: hub(p, ((9, False), (3, False)))     # Disquiqui's plate 9 to the hub, the hub's plate 3 out at plate 10 (689,775)
    out = {}
    def jumu():
        w = p.g.where(JUMU)
        if w: p.walk(w[0], w[1], near=3)
        wait_for_day(p, JUMU)
        out['hide'] = say(p, JUMU, ['hide'])
    if count(p, HIDE) == 0 and p.g.state['L'] == 0 and p.nav.pos()[0] < 800:
        retried(p, 'jumu', jumu); p.log('  Jumu: %r' % out.get('hide', '')[-300:])
    def cross():
        gather(p); p.rest_if_hurt(0.6)
        p.walk(*LAVA_EDGE); gather(p, r=2)
        for tx, ty in LAVA_WAY:
            x, y = p.nav.pos()
            if (x, y) == (tx, ty) or x > tx: continue
            if (tx - x, ty - y) not in VDIR: p.issue('route', 'not beside the lava (%d,%d): at (%d,%d)' % (tx, ty, x, y)); return
            st = p.use_pack(EXTINGUISHER)
            if st and asks_on(st):
                for _ in range(tx - x): st = p.key('right', 'aim')
                st = p.key('ret', 'the lava')
            p.log('  extinguisher on (%d,%d): %r' % (tx, ty, st and st['msg'][-60:])); p.idle()
            st = p.key(VDIR[(tx - x, ty - y)], 'onto the hardened lava')
            if p.nav.pos() != (tx, ty): p.issue('route', 'could not step onto the hardened lava (%d,%d): %r' % (tx, ty, st['msg'][-60:])); return
        st = p.key('right', 'off the lava'); p.log('  over the lava: at %s' % (p.nav.pos(),))
        p.nav.refresh()                                                # the hardened tiles are walkable now
    if count(p, HIDE) == 0 and p.g.state['L'] == 0 and p.nav.pos()[0] < LAVA_EDGE[0] + 2: retried(p, 'lava', cross)
    def down():
        gather(p); p.rest_if_hurt(0.6)
        if p.g.state['L'] == 0 and not down_or_up(p, SACRED_CAVE, 2, via=SACRED_VIA): return   # round the mountains: the route search's limit
        gather(p); light(p)
    if count(p, HIDE) == 0: retried(p, 'sacred cave', down)
    if probe_box(p): return
    def hide():
        if p.g.state['L'] != 2: p.issue('route', 'not on level 2 for the hide: L%d' % p.g.state['L']); return
        get_at(p, *HIDE_AT, HIDE)
    if count(p, HIDE) == 0: retried(p, 'hide', hide)
    p.log('  sacred hide %d' % count(p, HIDE))
    if count(p, HIDE) == 0: p.issue('route', 'no sacred hide'); return
    def back():
        gather(p); p.rest_if_hurt(0.6)
        if p.g.state['L'] == 2 and not down_or_up(p, SACRED_UP, 0): return
        gather(p)
        w = p.g.where(JUMU)
        if w: p.walk(w[0], w[1], near=3)                              # back over the hardened lava
        wait_for_day(p, JUMU)
        out['unit'] = say(p, JUMU, ['unit'], yes=True)
    retried(p, 'jumu again', back)
    r = out.get('unit', ''); p.log('  Jumu: %r' % r[-400:])
    if JUMU not in chiefs(p): p.issue('route', 'Jukari has not joined (chiefs %s)' % [CHIEFS[c] for c in chiefs(p)])
    if 'sacred hide' not in r.lower(): p.issue('route', 'Jumu did not speak of the sacred hide')
    set_close(p)

GRUGORR, KRUKK_SHIELD, WEB, BRANCH, TARRED = 27, 2, 17, 206, 191
SHIELD_AT, HAAKUR_CAVE, HAAKUR_VIA = (229, 44), (845, 653), ((762, 768), (814, 711))   # the shield under a web on level 2; the cave (163 quality 110) to Grugorr's caves (141,61)
JIMMY = 4
HAAKUR_LIGHTEN = (136, 177, 124, 94)                       # the bucket, the wire screen, the rattle, the extinguisher (done with): to Jimmy
SPIDER_CAVE, SPIDER_UP, GRUGORR_UP = (905, 748), (209, 92), (141, 61)   # the spiders' cave (163 quality 104) to (209,92) on level 2, and the caves up
HAAKUR_TREE = ((843, 655), (844, 655))                    # a tree by the cave, and the tile beside it to pull branches from (se_use.md §1)

def torches(p, want=3):
    """torches for the dark and for the webs: branches pulled from a tree (U)se on the tree's tile), a tarred strip on each (§5s)"""
    (tx, ty), (sx, sy) = HAAKUR_TREE
    while count(p, TORCH) < want and count(p, TARRED) > 0:
        if count(p, BRANCH) == 0:
            p.walk(sx, sy); p.idle()
            if p.nav.pos() != (sx, sy): p.issue('route', 'not beside the tree: at %s' % (p.nav.pos(),)); return
            st = p.key('u', 'use'); st = p.key(VDIR[(tx - sx, ty - sy)], 'the tree'); p.idle()
            p.log('  tree: %r' % st['msg'][-60:])
            if count(p, BRANCH) == 0: p.issue('route', 'no branch from the tree: %r' % st['msg'][-60:]); return
        c = count(p, TORCH); use_on_pack(p, TARRED, BRANCH, 'a torch')
        if count(p, TORCH) <= c: p.issue('route', 'no torch made'); return
    p.log('  torches %d, tarred strips %d' % (count(p, TORCH), count(p, TARRED)))

FOODS = (61, 62, 93, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 113, 114, 120, 197, 213, 214)   # se_rest.md §4
JUKARI_STORE, PINDE_PILE = (668, 811), (390, 201)   # (the pile: 17 pinde loose on the ground, the new game's object list)                                    # loose meat, fish, chops and roast pteranodon by the Jukari huts (666-670, 810-812)

def provision(p, at, want=12, r=3):
    """G)et loose food lying within r of `at` until the party carries `want` (se_rest.md §4: a rest of more than 4
    hours eats one each and heals 5 HP; the pack's food runs out on the long walks)"""
    have = lambda: sum(count(p, f) for f in FOODS)
    n0 = have(); skip = set()
    if n0 >= want: return
    try: p.walk(*at, near=r + 1)                                       # the objects are listed only round the party: there first
    except NavError as e: p.log('  provision: to %s: %s' % (at, e)); return
    for _ in range(want * 2):
        if have() >= want: break
        av = [m for m in p.g.state['party'] if m['id'] == 1][0]
        if av.get('wt', 0) > 0.85 * av.get('lim', 1) and not se_lighten(p, need=int(0.2 * av.get('lim', 100)), slots=2):
            p.log('  provision: the Avatar is full'); break                 # (his load handed round first: the A1200's run reached the
                                                                            # queen with 1 food, the ST's with 10, 2026-12-22)
        fs = [o for o in p.g.objects()[0] if o['obj'] in FOODS and max(abs(o['x'] - at[0]), abs(o['y'] - at[1])) <= r and not o.get('in') and (o['x'], o['y']) not in skip]
        if not fs: break
        x, y = p.nav.pos(); o = min(fs, key=lambda o: abs(o['x'] - x) + abs(o['y'] - y))
        c0 = have()
        try: p.walk(o['x'], o['y'], near=1)                          # on a table: G)et reaches it from any side, the diagonals too
        except NavError as e: p.log('  provision: %s' % e); skip.add((o['x'], o['y'])); continue
        x, y = p.nav.pos(); d = VDIR.get((o['x'] - x, o['y'] - y))
        if d: st = p.act('g', d, 'get food'); p.log('  get at (%d,%d): %r' % (o['x'], o['y'], st['msg'][-60:]))
        if have() <= c0: skip.add((o['x'], o['y']))
    p.log('  provision: food %d -> %d' % (n0, have()))

def seg_haakur(p, kw):
    try: _seg_haakur(p, kw)
    finally: p.shun = None; web_avoid(p, ())

def _seg_haakur(p, kw):
    """Grugorr (27), chief of the Haakur, in the caves on level 2: `unit`, `kruk`: the spiders' cave, the shield of
    Krukk (2) under a web. A lit torch on a web burns it and every web touching it, wave after wave (se_use.md §5s,
    §5t); the shield taken back to Grugorr: Haakur joins"""
    p.shun = web_shun(p)
    arm(p); set_close(p)
    def tree():
        gather(p); p.rest_if_hurt(0.6)
        for t in HAAKUR_VIA:
            if p.nav.pos()[1] > t[1] + 20: p.walk(*t, near=3); gather(p)
        torches(p)
        if count(p, TORCH) + count(p, LIT_TORCH) < 2: raise NavError('only %d torches made' % count(p, TORCH))   # a reload: the spiders' cave without them is death
        hand_over()
    def hand_over():
        me = next(m for m in p.g.state['party'] if m['id'] == 1)
        if me.get('lim') and me['wt'] > me['lim'] * 0.7 and in_party(p, JIMMY):   # the Avatar laden: the shield would be "too heavy"; in daylight, all in view
            if not 6 * 60 <= p.g.state.get('min', 720) < 19 * 60: light(p, force=True)   # a member is "here" only on a tile seen (se_move.md §5): at night, a torch
            for o in HAAKUR_LIGHTEN:
                if not count(p, o, 1): continue
                j = p.actor(JIMMY)
                if j and max(abs(j['x'] - p.nav.pos()[0]), abs(j['y'] - p.nav.pos()[1])) > 1:   # M)ove to a member: beside it only ("Out of range!")
                    try: p.walk(j['x'], j['y'], near=1)
                    except NavError as e: p.log('  to Jimmy: %s' % e)
                show(p, 1); p.key('f10', 'shut the display')               # its pack stays the listed one; open, the M)ove's crosshair would start in it
                give_one(p, o, 1, JIMMY)
            p.log('  loads: %s' % ' '.join('%d:%s/%s' % (m['id'], m.get('wt'), m.get('lim')) for m in p.g.state['party']))
    def restock():                                                   # Aphazz's offering for the spiders' bites: the pile of 17 pinde by Barako
        if p.nav.pos()[0] > 600: hub(p, ((10, False), (7, False)))    # Jukari's plate 10 (689,775), the hub, out at Barako's plate 14 (376,173)
        if not get_at(p, *PINDE_PILE, PINDE, tries=3): p.issue('route', 'no pinde at %s' % (PINDE_PILE,))
        p.log('  pinde %d' % count(p, PINDE))
        hub(p, ((14, False), (3, False)))                              # back: plate 14, the hub, out at plate 10 by Jukari
    if p.g.state['L'] == 0 and count(p, KRUKK_SHIELD) == 0 and count(p, PINDE) < 5: hand_over(); retried(p, 'pinde', restock)
    if p.g.state['L'] == 0 and count(p, KRUKK_SHIELD) == 0 and p.nav.pos()[0] < 760: provision(p, JUKARI_STORE); p.rest_if_hurt(0.8)
    if p.g.state['L'] == 0 and count(p, KRUKK_SHIELD) == 0: retried(p, 'torches', tree)
    def down():
        gather(p); p.rest_if_hurt(0.6)
        p.loose = True                                               # the spiders' caves: no fetching there, the climb out gathers the party
        if p.g.state['L'] == 0 and not down_or_up(p, SPIDER_CAVE, 2): return
        light(p)
    if count(p, KRUKK_SHIELD) == 0: retried(p, 'spider cave', down)
    if probe_box(p): return
    def shield():
        if p.g.state['L'] != 2: p.issue('route', 'not on level 2 for the shield: L%d' % p.g.state['L']); return
        light(p); p.loose = True
        if not through_webs(p, SHIELD_AT): return
        p.loose = True; get_at(p, *SHIELD_AT, KRUKK_SHIELD)
    if count(p, KRUKK_SHIELD) == 0: retried(p, 'shield', shield)
    p.log('  shield of Krukk %d' % count(p, KRUKK_SHIELD))
    if count(p, KRUKK_SHIELD) == 0: p.issue('route', 'no shield of Krukk'); return
    out = {}
    def back():
        gather(p); p.rest_if_hurt(0.6)
        if p.g.state['L'] == 2 and p.nav.pos()[0] > 180:
            light(p); p.loose = True
            try:
                if not through_webs(p, SPIDER_UP): return                # past the spiders on their webs (burnt, not fought), beside the cave
                p.loose = True
                if not down_or_up(p, SPIDER_UP, 0): return
            finally: p.loose = False
            if not gather(p, r=4, turns=4): fetch(p, p.walk)
        if p.g.state['L'] == 0:
            p.loose = True                                             # behind this cave's foot lies a pocket reached only over its tile: no solo fetch there
            try:
                if not down_or_up(p, HAAKUR_CAVE, 2): return
                for _ in range(6): p.key('up', 'off the cave foot')   # north a few steps in party mode: the followers come over the cave's tile
            finally: p.loose = False
        gather(p); light(p)
        w = p.g.where(GRUGORR)
        if w: p.walk(w[0], w[1], near=3)
        wait_for_day(p, GRUGORR)
        out['unit'] = say(p, GRUGORR, ['unit'], yes=True)
        for _ in range(3):                                             # the first talk sets the task; the next greets "Does <P> have shield?": yes
            if 'takes the shield' in out['unit'] or GRUGORR in chiefs(p): break
            p.idle(); p.key('space', 'the talk\'s last words'); p.idle()
            out['unit'] += ' ' + say(p, GRUGORR, ['unit'], yes=True)
        if GRUGORR in chiefs(p):                                       # out to the surface: the climb gathers every member (se_levels.md §3),
            p.idle(); p.loose = True                                   # the ones left in the pocket behind the cave's foot too (no solo fetch: a soloist may not enter)
            try: down_or_up(p, GRUGORR_UP, 0)
            finally: p.loose = False
            gather(p, r=4, turns=4) or fetch(p, p.walk)
    retried(p, 'grugorr', back)
    r = out.get('unit', ''); p.log('  Grugorr: %r' % r[-400:])
    if GRUGORR not in chiefs(p): p.issue('route', 'Haakur has not joined (chiefs %s)' % [CHIEFS[c] for c in chiefs(p)])
    if 'shield' not in r.lower(): p.issue('route', 'Grugorr did not speak of the shield')
    set_close(p)

def show(p, who):
    """the display open on member who (its pack is the one the bot's object list gives)"""
    p.idle(); st = p.g.state
    if not st.get('pf'): st = p.key('tab', 'the display')
    ids = [m['id'] for m in st['party']]
    for _ in range(8):
        if st.get('sa') == who or who not in ids: break
        st = p.key('plus' if ids.index(who) > ids.index(st.get('sa', ids[0]) if st.get('sa') in ids else 0) else 'minus', 'the member')
    return st.get('sa') == who

def burn_web(p, wx, wy):
    """the readied lit torch U)sed on a web beside its holder: a fire, and every web touching it burns, wave after wave (se_use.md §5t)"""
    p.g.objects(); mine = lambda: [(r['id'], r['slot']) for r in p.g.ready if r['obj'] == LIT_TORCH and r['id'] == 1]
    lit = mine()
    if not lit and count(p, TORCH, 1):                              # U)se snaps the display back to the Avatar: only a torch in the Avatar's own hand can be picked
        row = [r for r in p.g.objects()[1] if r['obj'] == TORCH and r.get('own', 1) == 1 and not r.get('in', 0)][0]
        p.key('u'); p.display_pick(row); p.idle(); p.g.objects(); lit = mine()
    if not lit: p.issue('route', 'no lit torch in the Avatar\'s hand for the web (%s)' % [(r['id'], r['obj']) for r in p.g.ready if r['obj'] == LIT_TORCH]); return None
    x, y = p.nav.pos(); d = VDIR.get((wx - x, wy - y))
    if not d: p.log('  web (%d,%d): not beside it, at (%d,%d)' % (wx, wy, x, y)); return False
    who, slot = lit[0]
    p.idle(); p.key('u'); st = p.doll_pick(who, slot, se=True)
    if not st or not asks_on(st): p.log('  torch: %r verb %r' % (st and st['msg'][-60:], st and st.get('verb'))); p.idle(); return None
    st = p.at(d, 'the web'); p.log('  web (%d,%d): %r' % (wx, wy, st['msg'][-60:])); p.idle()
    for _ in range(3): p.key('space', 'the fire burns out')
    return True

def web_shun(p):
    """p.shun for the spider caves: a foe on a web is not fought (a blow there strikes the web, se_combat.md §3b);
    the webs' tiles read once a turn"""
    memo = {}
    def shun(a):
        k = p.g.state['k']
        if memo.get('k') != k: memo['k'] = k; memo['w'] = {(o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] == WEB}; web_avoid(p, memo['w'])
        return (a['x'], a['y']) in memo['w']
    return shun

def web_avoid(p, webs):
    """the webs kept off every walk (a step onto one may hold the walker fast, se_combat.md §3h: held, the Avatar
    gives the lead to the next member); a burnt web's tile freed again"""
    lv = p.g.state['L']; old = getattr(p, 'web_tiles', set())
    new = {(lv, x, y) for x, y in webs}
    p.nav.avoid -= (old - new); p.nav.avoid |= new; p.web_tiles = new

def unstick(p, n=80):
    """held in a web the Avatar gives the lead to the next member (se_combat.md §3h): turns pass till the hold ends"""
    for i in range(n):
        st = p.g.state
        if not st['party'] or st['party'][0]['id'] == 1: return i == 0 or p.log('  the Avatar free after %d turns' % i) or True
        p.key('space', 'held in a web')
    p.issue('combat', 'the Avatar still held in a web after %d turns' % n); return False

def through_webs(p, goal, tries=40):
    """walk to beside goal; a web (17) on the way is burnt from the tile before it (walking into one may hold a
    member fast, se_combat.md §3h); the goal's own web too"""
    orig_foes = p.foes; webs = set()
    p.foes = lambda: [a for a in orig_foes() if (a['x'], a['y']) not in webs]   # a spider on a web: a blow there strikes the web (se_combat.md §3b), fire only
    p.loose = True                                                   # no fetching in the webs: the climb out gathers the party
    try: return _through_webs(p, goal, tries, webs)
    finally: p.foes = orig_foes; p.loose = False

def _through_webs(p, goal, tries, webs):
    for _ in range(tries):
        if not getattr(p, 'solo', False): unstick(p)
        webs.clear(); webs.update((o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] == WEB); web_avoid(p, webs)
        x, y = p.nav.pos()
        on_web = [(a['x'], a['y']) for a in p.g.actors() if a.get('hostile') and a['hp'] > 0 and (a['x'], a['y']) in webs and max(abs(a['x'] - x), abs(a['y'] - y)) <= 6]   # hunted with fire: left, it bites from its web unharmed
        if on_web:                                                   # its web burnt from beside it: the fire on its tile burns the spider too
            fx, fy = min(on_web, key=lambda t: max(abs(t[0] - x), abs(t[1] - y)))
            if (fx - x, fy - y) in VDIR:
                if burn_web(p, fx, fy) is None: p.issue('route', 'the torch would not burn the web at %s' % ((fx, fy),)); return False
                continue
            near = [(fx + dx, fy + dy) for dx, dy in VDIR if (fx + dx, fy + dy) not in webs and p.nav.cost(fx + dx, fy + dy) is not None]
            if near:
                try: p.walk(*min(near, key=lambda t: abs(t[0] - x) + abs(t[1] - y))); continue
                except NavError as e: p.log('  to the spider at %s: %s' % ((fx, fy), e))
        if max(abs(goal[0] - x), abs(goal[1] - y)) <= 1 and (goal[0] - x, goal[1] - y) in VDIR:
            if goal in webs:
                if burn_web(p, *goal) is None: p.issue('route', 'the torch would not burn the web at %s' % (goal,)); return False
                continue
            return True
        p.nav.ensure(); p.nav.goal_tile = goal
        adj = {(goal[0] + dx, goal[1] + dy) for dx, dy in VDIR if abs(dx) + abs(dy) == 1}
        held = p.web_tiles; web_avoid(p, ())                        # the plan goes through webs (each burnt before it is stepped on)
        try: path = p.nav.route(x, y, {t for t in adj if p.nav.cost(*t) is not None} or adj)
        finally: web_avoid(p, {(wx, wy) for _, wx, wy in held})
        if not path: p.issue('route', 'no way to %s through the webs from (%d,%d)' % (goal, x, y)); return False
        k = next((i for i, t in enumerate(path) if t in webs), None)
        if k is None: p.walk(*path[-1]); continue
        stop = path[k - 1] if k else (x, y)
        if (x, y) != stop: p.walk(*stop); continue
        if burn_web(p, *path[k]) is None: p.issue('route', 'the torch would not burn the web at %s' % (path[k],)); return False
    p.issue('route', 'too many webs on the way to %s' % (goal,)); return False

def seg_give(p, kw):
    """dev: hand SE_OBJ from the Avatar to SE_WHO, logging each key"""
    o, who = int(os.environ['SE_OBJ']), int(os.environ['SE_WHO'])
    if os.environ.get('SE_LIGHT'): p.log('  lit: %s' % light(p, force=True))
    if os.environ.get('SE_ADJ'):                                       # beside him first
        a = p.actor(who); p.walk(a['x'], a['y'], adj=True); p.idle()
    p.log('  at %s; %d at %s; pf %s sa %s' % (p.nav.pos(), who, p.actor(who) and (p.actor(who)['x'], p.actor(who)['y']), p.g.state.get('pf'), p.g.state.get('sa')))
    rows = [r for r in p.g.objects()[1] if r['obj'] == o and r.get('own', 1) == 1 and not r.get('in', 0)]
    p.log('  rows %s' % rows)
    p.idle(); st = p.key('m', 'move'); p.log('  m: pf %s msg %r' % (st.get('pf'), st['msg'][-30:]))
    st = p.display_pick(rows[0]); p.log('  picked: pf %s inv %s msg %r verb %r' % (st.get('pf'), st.get('inv'), st['msg'][-40:], st.get('verb')))
    if 'How many' in st['msg']: p.g.type('1')
    a = p.actor(who); x, y = p.nav.pos(); p.log('  cursor %s,%s; avatar (%d,%d) %d (%d,%d)' % (st.get('cx'), st.get('cy'), x, y, who, a['x'], a['y']))
    for _ in range(abs(a['x'] - x)): st = p.key('right' if a['x'] > x else 'left', 'to'); p.log('   cursor %s,%s' % (st.get('cx'), st.get('cy')))
    for _ in range(abs(a['y'] - y)): st = p.key('down' if a['y'] > y else 'up', 'to'); p.log('   cursor %s,%s' % (st.get('cx'), st.get('cy')))
    st = p.key('ret', 'to'); p.log('  to: %r' % st['msg'][-60:])

def seg_follow(p, kw):
    """dev: do the members follow? their places, their rows in the state line, then turns and steps (after a walk to SE_GO x,y)"""
    if os.environ.get('SE_GO'):
        try: st = p.walk(*map(int, os.environ['SE_GO'].split(',')), near=int(os.environ.get('SE_NEAR', '0'))); p.log('  walked: at %s msg %r' % (p.nav.pos(), st and st['msg'][-60:]))
        except Exception as e: p.log('  walk: %s: %s' % (type(e).__name__, e))
        p.idle()
    p.log('  party %s' % p.g.state['party'])
    p.log('  far %s' % far_members(p, 0)); p.g.shot('follow.png')
    ids = {m['id'] for m in p.g.state['party']}
    p.log('  rows %s' % [{k: a.get(k) for k in ('id', 'x', 'y', 'wn', 'sl', 'pa', 'z', 'hp')} for a in p.g.actors() if a['id'] in ids])
    for _ in range(4): p.key('space', 'turn')
    p.log('  after turns: far %s' % far_members(p, 0))
    x, y = p.nav.pos()
    for d in (os.environ.get('SE_STEPS') or 'left left up up right').split():
        st = p.key(d, 'step'); p.log('  %s -> %s %r; members %s' % (d, p.nav.pos(), st['msg'][-30:], [(a['id'], a['x'], a['y']) for a in p.g.actors() if a['id'] in ids and a['id'] != 1]))
    p.log('  after steps from (%d,%d) to %s: far %s' % (x, y, p.nav.pos(), far_members(p, 0)))

def seg_show(p, kw):
    """dev: the display onto SE_WHO, each key logged"""
    who = int(os.environ['SE_WHO']); light(p); p.g.objects()
    p.log('  ready %s' % [(r['id'], r['slot'], r['obj']) for r in p.g.ready])
    p.idle(); st = p.g.state; p.log('  start pf %s sa %s inv %s party %s' % (st.get('pf'), st.get('sa'), st.get('inv'), [m['id'] for m in st['party']]))
    if not st.get('pf'): st = p.key('tab', 'display'); p.log('  tab: pf %s sa %s' % (st.get('pf'), st.get('sa')))
    for k in ('plus', 'plus', 'minus'):
        st = p.key(k, k); p.log('  %s: pf %s sa %s msg %r' % (k, st.get('pf'), st.get('sa'), st['msg'][-30:]))

def seg_lightdbg(p, kw):
    """dev: light, then the ready lists after a few turns and a few steps"""
    light(p); p.log('  after light %s' % [(r['id'], r['slot'], r['obj']) for r in p.g.ready])
    for k in ('space', 'space', 'down', 'down', 'down'):
        p.key(k, k); p.g.objects(); p.log('  %s: %s party %s' % (k, [(r['id'], r['slot'], r['obj']) for r in p.g.ready], [m['id'] for m in p.g.state['party']]))

def seg_swap(p, kw):
    """dev: swap_weapon to SE_OBJ, the state logged per key"""
    w = p.watch if hasattr(p, 'watch') else None
    orig = p.g.key
    def k(code, *a, **kw2):
        st = orig(code, *a, **kw2); p.log('    key %s: pf=%s pfx=%s pfy=%s inv=%s stat=%s sa=%s verb=%r msg=%r' % (code, st.get('pf'), st.get('pfx'), st.get('pfy'), st.get('inv'), st.get('stat'), st.get('sa'), st.get('verb'), st['msg'][-40:])); return st
    p.g.key = k
    try: swap_weapon(p, int(os.environ.get('SE_OBJ', '1')))
    finally: p.g.key = orig

def seg_keys(p, kw):
    """dev: press the keys in SE_KEYS (space separated), a shot after each (keyNN.png)"""
    if os.environ.get('SE_AT'): p.walk(*map(int, os.environ['SE_AT'].split(',')))
    for i, k in enumerate(os.environ.get('SE_KEYS', '').split()):
        st = p.key(k, 'key'); p.log('  key %s: L%d (%d,%d) pf=%s pfx=%s pfy=%s inv=%s stat=%s msg=%r' % (k, st['L'], st['X'], st['Y'], st.get('pf'), st.get('pfx'), st.get('pfy'), st.get('inv'), st.get('stat'), st['msg'][-80:])); p.g.shot('key%02d.png' % i)

# ---- talk sweep -------------------------------------------------------------------------------
def talk(p, kw):
    g = p.g; party = {m['id'] for m in g.state['party']}
    todo = {aid for aid in kw if aid not in party and aid != 1}
    talked, unreached, elsewhere = [], [], []
    while todo:
        here = []                                               # who stands on this level now, nearest first
        for aid in sorted(todo):
            w = g.where(aid)
            if w is None or w[2] != g.state['L']: elsewhere.append(aid); todo.discard(aid); continue
            here.append((aid, w))
        if not here: break
        x, y = p.nav.pos()
        aid, w = min(here, key=lambda t: abs(t[1][0] - x) + abs(t[1][1] - y))
        todo.discard(aid)
        name, words = kw[aid]
        words = [wd for wd in dict.fromkeys(words) if wd not in SKIP_WORDS and len(wd) > 1]
        p.log('talk %d %s at (%d,%d) (%d words)' % (aid, name, w[0], w[1], len(words)))
        try: out = p.talk_to(aid, words, name)
        except NavError as e: p.log('  %s' % e); out = None
        if out is None: unreached.append(aid); continue
        talked.append(aid); vm_check(p, aid, out)
    p.log('talk sweep: %d talked, %d not reached %s, %d on other levels %s' % (len(talked), len(unreached), unreached,
          len(elsewhere), elsewhere))

SYSSKARR, THUNDERER = 48, 180
SAKKHRA_CAVE, SAKKHRA_UP = (124, 597), (228, 181)         # cave pair 108: by plate 12 down to level 2 near Sysskarr (204,162)
THUNDER_VIA = ()                                         # (the hub reaches the ledge round the cliff's west end; the east end is cut off by its edges)
THUNDER_SHUN = {(0, x, y) for x in range(110, 168) for y in range(446, 476)}   # west of the hub the drone eggs at (137-141,455-466) come into the window: no chase there
# (the only way to the ledge passes the egg at (145,418), 6 drones 60%: the strong fight them, the weak flee)
THUNDER_FLEE = (4, 2, 7)                                  # Jimmy and Aiela (no weapon), Rafkin (40 HP): drones overwhelm them in CLOSE
THUNDER_AWAY = (216, 375)                                 # up the valley north of the ledge (no drones): the egg's window centre 31 off, so it is re-armed
THUNDER_BOULDER, THUNDER_BLAST, THUNDER_LEDGE = (211, 403), (212, 402), (211, 400)                               # the boulder (167, an egg's) on the ledge over the Thunderer's canyon (the new game's object list)

ARMOURY = ((580, 572, (14, 8)), (581, 572, (14, 8)), (581, 573, (8,)), (580, 573, (7,)))   # (Rafkin cannot bear a shield: "Too heavy!")
# leather shields (14), leather armour (8) and cloth armour (7) lying west of plate 11 (the new game's object list)
OUTFIT = ((8, 7), (8, 4), (8, 2), (7, 1), (14, 4), (14, 2), (44, 4), (27, 2))
# (thing, actor): Rafkin, Jimmy and Aiela get the leather and the shields, the Avatar the cloth; Jimmy the spare
# knife, Aiela the throwing axe. Unarmoured, a drone pack (dex 45, damage 10, se_combat.md §4) kills them in turns;
# armour takes 1-a off each blow (§1)

def outfitted(p):
    p.g.objects(); return any(r['id'] == 7 and r['obj'] == 8 for r in p.g.ready)

def outfit(p):
    for x, y, objs in ARMOURY:
        for o in objs:
            try: get_at(p, x, y, o)
            except NavError as e: p.log('  outfit: %s' % e)
    if not any(r['obj'] == LIT_TORCH for r in p.g.ready) and not light(p, force=True):   # at night M)ove reaches only a member on a lit tile
        peace(p); st = p.key('r', 'rest'); p.log('  outfit rest: %r' % st['msg'][-60:])
        if 'sunrise' in st['msg']:                                     # night: rest till day (no torch left after the spiders)
            p.g.type('y', enter=False); p.rest_out()
        elif 'sunset' in st['msg']: p.g.type('n', enter=False)        # day already
        p.idle()
    fetch(p, p.walk, r=2); p.idle()                                    # M)ove to a member needs them near and seen (se_here); the followers
    p.log('  outfit: Avatar %s, members %s' % (p.nav.pos(), far_members(p, 0)))   # step only when the leader does, so waiting does not gather them
    for obj, aid in OUTFIT:
        ids = [m['id'] for m in p.g.state['party']]
        if aid not in ids: continue
        def on(): p.g.objects(); return sum(1 for r in p.g.ready if r['id'] == aid and r['obj'] == obj)
        n0 = on()
        for _ in range(2):
            if aid != 1 and not any(r['obj'] == obj and r.get('own', 1) == aid and not r.get('in', 0) for r in p.g.objects()[1]):
                give_one(p, obj, 1, aid)                               # one piece only (give_to hands over every row)
            ready(p, obj, ids.index(aid) + 1)
            if on() > n0: break
            fetch(p, p.walk, r=1)
        p.log('  ready %d on %d: %s' % (obj, aid, on() > n0))
    p.g.objects(); p.log('  readied: %s' % sorted((r['id'], r['obj']) for r in p.g.ready))

def close_walk(p, x, y, near=2, hop=5):
    """walk to (x,y) in hops of a few steps, the party closing up after each: no one is left behind out of the Avatar's
    sight, where a drone's blows start no fight"""
    for _ in range(200):
        px, py = p.nav.pos()
        if max(abs(px - x), abs(py - y)) <= near: return
        p.nav.ensure(); path = p.nav.route(px, py, {(x, y)})
        if not path or len(path) <= hop: p.walk(x, y, near=near); gather(p, r=3, turns=6); return
        p.walk(*path[hop - 1]); gather(p, r=3, turns=6)

def seg_sakkhra(p, kw):
    """Sysskarr (48), chief of the Sakkhra, in the caves on level 2: `unit` sets the task, the Thunderer (actor 180)
    in the canyon north of the hub; a boulder blasted onto him (se_use.md §5c); his death sets Sysskarr's talk flag 7
    (se_combat.md §3d), and Sakkhra joins"""
    arm(p); set_close(p)
    out = {}
    def to_sysskarr():
        gather(p); p.rest_if_hurt(0.6)
        if p.g.state['L'] == 0 and p.nav.pos()[0] > 600:
            for t in reversed(HAAKUR_VIA): p.walk(*t, near=3); gather(p)
            if outfitted(p): hub(p, ((10, False), (5, False)))       # Jukari's plate 10, the hub, plate 5 out at plate 12 (103,615)
            else:
                hub(p, ((10, False), (4, False)))                      # the hub's plate 4 out at plate 11 (619,602): the armour there
                outfit(p)
                hub(p, ((11, False), (5, False)))
        if p.g.state['L'] == 0:
            if not down_or_up(p, SAKKHRA_CAVE, 2): return
        light(p)
        w = p.g.where(SYSSKARR); p.log('  Sysskarr at %s' % (w,))
        if w: p.walk(w[0], w[1], near=3)
        wait_for_day(p, SYSSKARR)
        out['unit'] = say(p, SYSSKARR, ['unit', 'thun'])
    if SYSSKARR not in chiefs(p) and not p.g.flags().get(SYSSKARR, (0, 0))[0] & 0x40: retried(p, 'sysskarr', to_sysskarr)   # (0x40: the task given, by the look of it)
    p.log('  Sysskarr: %r' % out.get('unit', '')[-300:])
    if probe_box(p): return
    way = [0]
    def drone_walk(fn):                                                # the drones' country: the unarmed and the weak flee (se_ai.md §5), the rest fight
        way[0] = 1                                                     # (fleeing, they fell one by one behind the Avatar, seven tries on the
        p.log('  the drones\' country: all fight, in short hops')       # A500, 2026-12-23; fighting, all but one came through at the first)
        try: p.nav.avoid |= THUNDER_SHUN; set_modes(p, {a: CLOSE if way[0] else FLEE for a in THUNDER_FLEE}); fn()
        finally: p.nav.avoid -= THUNDER_SHUN; set_modes(p, {a: CLOSE for a in THUNDER_FLEE})
    def thunderer(): drone_walk(_thunderer)
    def _thunderer():
        ids = {m['id'] for m in p.g.state['party']}
        gather(p); p.rest_if_hurt(0.7)
        if p.g.state['L'] == 2:
            if not down_or_up(p, SAKKHRA_UP, 0): return
            gather(p); p.rest_if_hurt(0.9)                             # (below it is too noisy to sleep)
        near_ledge = lambda: max(abs(p.nav.pos()[0] - THUNDER_LEDGE[0]), abs(p.nav.pos()[1] - THUNDER_LEDGE[1])) <= 1
        if not near_ledge():
            if p.nav.pos()[1] > 560:
                set_modes(p, {a: CLOSE for a in THUNDER_FLEE})         # (the fleeing would run from the hub's drones and be left there by the plate)
                for k in range(6):                                     # plate 12 (103,615) to the hub's plate 5 (182,454); its egg's 6 drones
                    hub(p, ((12, False),)); p.key('space', 'the hub')  # hatch 1 time in 4 on arrival: then straight back out (the egg is
                    if not p.g.state.get('foes'): break                # re-armed once the party is far, se_eggs.md §2) and in again
                    p.log('  drones at the hub: back out to plate 12 and in again')
                    ride(p, 5, True)
                if not way[0]: set_modes(p, {a: FLEE for a in THUNDER_FLEE})
                lost = ids - {m['id'] for m in p.g.state['party'] if m.get('hp', 1) > 0}
                if lost: raise NavError('lost %s at the hub' % sorted(lost))
            for t in THUNDER_VIA: close_walk(p, *t) if way[0] else p.walk(*t, near=2); gather(p)
            if way[0]: close_walk(p, *THUNDER_LEDGE, near=0)
            p.walk(*THUNDER_LEDGE); p.idle(); gather(p, r=3)
            if not near_ledge(): raise NavError('not on the ledge: at %s' % (p.nav.pos(),))
            lost = ids - {m['id'] for m in p.g.state['party'] if m.get('hp', 1) > 0}
            if lost: raise NavError('lost %s on the way to the ledge' % sorted(lost))
            checkpoint(p, p.g.hd, p.g.out, 'thunderer')                # the drones on the way kill: later tries go on from the ledge
        b = boulder_at(p)
        for k in range(3):                                             # the egg hatches it as the party comes from afar (se_eggs.md §2-3): a save keeps
            for _ in range(4):                                         # it hatched and no boulder; it is re-armed once more than 20 tiles off the
                if THUNDER_BOULDER in b: break                         # window's centre, so after a restore: west along the ledge and back
                p.key('space', 'the egg'); b = boulder_at(p)
            if THUNDER_BOULDER in b: break
            try: p.walk(*THUNDER_AWAY, near=2); p.idle(); p.walk(*THUNDER_LEDGE); p.idle(); gather(p, r=3)
            except NavError as e: p.log('  off and back: %s' % e)
            b = boulder_at(p)
        p.log('  boulders %s' % b)
        if THUNDER_BOULDER not in b: p.issue('route', 'no boulder at %s (%s)' % (THUNDER_BOULDER, b)); return
        p.log('  the Thunderer: %s' % p.actor(THUNDERER))
        if not count(p, GRENADE): raise NavError('no grenade left')
        for i in range(200):                                           # he waits at the cliff's foot, under the boulder (he does not come up)
            t = p.actor(THUNDERER)
            if t and 211 <= t['x'] <= 214 and 405 <= t['y'] <= 408: break
            if i % 40 == 0: p.log('  Thunderer at %s' % ((t['x'], t['y'], t['hp']) if t else None,))
            p.key('space', 'waiting for the Thunderer')
        t = p.actor(THUNDERER); p.log('  Thunderer at %s: the blast' % ((t['x'], t['y'], t['hp']) if t else None,))
        st = p.use_pack(GRENADE); p.log('  grenade: %r' % (st and st['msg'][-60:]))
        throw_at(p, LIT_GRENADE, *THUNDER_BLAST)                       # east of it (dx 1): pushed west, then the slopes roll it on (se_use.md §5b, §5c; its own cells take no drop)
        for _ in range(5):
            if not count(p, LIT_GRENADE) and not [o for o in p.g.objects()[0] if o['obj'] == LIT_GRENADE]: break
            p.key('space', 'the fuse')
        p.idle(); t = p.actor(THUNDERER)
        p.log('  after the blast: boulders %s, Thunderer %s: %r' % (boulder_at(p), (t['x'], t['y'], t['hp']) if t else None, p.g.state['msg'][-80:]))
        fl = p.g.flags().get(SYSSKARR, (0, 0))[0]
        if not fl & 0x80: p.issue('route', 'the Thunderer lives on (Sysskarr\'s flags 0x%x)' % fl)
    if SYSSKARR not in chiefs(p) and not p.g.flags().get(SYSSKARR, (0, 0))[0] & 0x80: retried(p, 'thunderer', thunderer, 6)   # (the drones on the way: some tries are lost)
    def sysskarr_again():                                              # his death set the flag (Sakkhra counts as joined); Sysskarr says so
        gather(p); p.rest_if_hurt(0.6)
        if p.g.state['L'] == 0:
            if p.nav.pos()[1] < 560:
                drone_walk(lambda: hub(p, ((5, False),)))              # the hub's plate 5 out at plate 12 (103,615)
            if not down_or_up(p, SAKKHRA_CAVE, 2): return
        w = p.g.where(SYSSKARR)
        if w: p.walk(w[0], w[1], near=3)
        wait_for_day(p, SYSSKARR)
        out['again'] = say(p, SYSSKARR, ['unit'])
    if p.g.flags().get(SYSSKARR, (0, 0))[0] & 0x80: retried(p, 'sysskarr again', sysskarr_again)
    p.log('  Sysskarr again: %r' % out.get('again', '')[-300:])
    if SYSSKARR not in chiefs(p): p.issue('route', 'Sakkhra has not joined (chiefs %s)' % [CHIEFS[c] for c in chiefs(p)])
    elif 'Thunderer' not in out.get('again', ''): p.issue('route', 'Sysskarr did not speak of the Thunderer: %r' % out.get('again', '')[-200:])

BALAKAI, FIRE_AXE, ORCHID_BULB = 19, 118, 78
BARRAB_TREE = (211, 566)                                   # the tall tree (263) north of plate 8: felled, it falls north as a bridge (se_combat.md §3b)
ORCHID_EGG = (175, 509)                                    # the egg (230) holding the carnivorous orchid (292) (the new game's object list)
BULB_RED = 0x80                                            # Balakai's talk flag 7: the bulb given, Barrab joined (make check-se-scripts)

def fallen_tree(p):
    """the fallen tree's pieces (260-262) north of BARRAB_TREE: the bridge is down"""
    x, y = BARRAB_TREE
    return [(o["x"], o["y"]) for o in p.g.objects()[0] if o["obj"] in (260, 261, 262) and x - 1 <= o["x"] <= x + 1 and y - 5 <= o["y"] <= y]

ORCHID_ROOT, ORCHID_HEAD = 292, 282

def orchid_parts(p):
    """the orchid's living root (292) and heads (282) on this level"""
    return [a for a in p.g.actors() if a.get('on') in (ORCHID_ROOT, ORCHID_HEAD) and a['hp'] > 0]

def orchid_fight(p, turns=250):
    """the orchid struck at its stalks and root rather than its heads (se_eggs.md §5): a stalk (292, an object) hands its
    head the whole wound, and a thing that isn't an actor is always hit (se_combat.md §3, step 7); the root (292, an
    actor) hands every head half. A head when nothing else is beside the Avatar. True once root and heads are dead"""
    if not p.g.state['combat']: p.key('b', 'combat on')
    msgs = []
    for t in range(turns):
        t0 = time.time(); st = p.g.state
        if st['over']: p.issue('combat', 'game over at the orchid'); return False
        if not st['combat']: p.key('b', 'combat on')
        parts = orchid_parts(p)
        if not parts: break
        root = [(a['x'], a['y']) for a in parts if a['on'] == ORCHID_ROOT]
        heads = [(a['x'], a['y']) for a in parts if a['on'] == ORCHID_HEAD]
        stalks = [(o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] == ORCHID_ROOT]
        x, y = p.nav.pos()
        near = lambda ts: [(tx, ty) for tx, ty in ts if max(abs(tx - x), abs(ty - y)) == 1]
        adj = near(stalks + root) or near(heads)
        me = st['party'][0]
        if me['max'] and me['hp'] < me['max'] * 0.4 and p.heal_up(0.5, tries=2): continue
        if adj:
            tx, ty = adj[0]; p.key('a', 'attack'); st = p.aim_fire(tx - x, ty - y, 'the orchid at (%d,%d)' % (tx, ty))
        else:
            ts = stalks + root or heads
            goal = {(tx + dx, ty + dy) for tx, ty in ts for dx in (-1, 0, 1) for dy in (-1, 0, 1)} - set(ts) - set(heads)
            path = p.nav.route(x, y, goal, limit=8000)
            st = p.key(VDIR[(path[0][0] - x, path[0][1] - y)] if path else 'space', 'to the orchid')
        m = st['msg'].strip()
        if m and (not msgs or msgs[-1] != m): msgs.append(m)
        dt = time.time() - t0
        if dt > 20 or t % 20 == 0:
            p.log('  orchid turn %d (%.0fs): Avatar %s hp %d; root %s heads %s; %d stalks' % (t, dt, (x, y), me['hp'],
                  [(a['x'], a['y'], a['hp']) for a in parts if a['on'] == ORCHID_ROOT], [(a['x'], a['y'], a['hp']) for a in parts if a['on'] == ORCHID_HEAD], len(stalks)))
    if msgs: p.log('  orchid log: ' + ' | '.join(msgs)[:1500])
    if p.g.state['combat']: p.key('b', 'combat off')
    left = orchid_parts(p); p.log('  the orchid after %d turns: %s' % (t + 1, [(a['id'], a['x'], a['y'], a['hp'], a['on']) for a in left]))
    return not left

def seg_barrab(p, kw):
    """Balakai (19), the Barrab's shaman: `naka`, `root`: his son Nakai is sick, and only the carnivorous orchid's bulb
    cures him. The tall tree north of plate 8 felled with the fire axe bridges the way north (se_combat.md §3b); the
    orchid hatches from its egg at (175,509); its heads killed, the root dies and leaves the bulb (se_eggs.md §5),
    which turns into a new egg if left lying (§3): taken at once. Balakai takes it (y), and Barrab joins (flag 0x80)"""
    arm(p); set_close(p)
    if p.g.state['L'] == 2:                                            # from Sysskarr's caves: up by plate 12, the hub, plate 1 out at plate 8 (206,619)
        retried(p, 'up', lambda: down_or_up(p, SAKKHRA_UP, 0)); gather(p)
    if p.g.state['L'] == 0 and max(abs(p.nav.pos()[0] - PLATES[8][0]), abs(p.nav.pos()[1] - PLATES[8][1])) > 60:
        if p.nav.pos()[0] < 160 and p.nav.pos()[1] > 560: hub(p, ((12, False), (1, False)))
        else: hub(p, ((1, False),))
    fl = lambda: p.g.flags().get(BALAKAI, (0, 0))[0]
    def balakai(words, yes=False):
        w = p.g.where(BALAKAI); p.log('  Balakai at %s' % (w,))
        if w: p.walk(w[0], w[1], near=3)
        wait_for_day(p, BALAKAI)
        return say(p, BALAKAI, words, yes=yes)
    if not fl() & 0x20:
        out = []
        retried(p, 'balakai', lambda: out.append(balakai(['naka', 'root'])))
        p.log('  Balakai: %r' % (out[-1][-300:] if out else ''))
        if not fl() & 0x20: p.issue('route', 'Balakai set no task (flags 0x%x)' % fl()); return
    if not count(p, ORCHID_BULB) and not fl() & BULB_RED:
        def fell():
            gather(p); p.rest_if_hurt(0.6)
            if fallen_tree(p): return
            if not swap_weapon(p, FIRE_AXE): raise NavError('the fire axe not in the Avatar\'s hand')
            x, y = BARRAB_TREE; p.walk(x, y, adj=True); p.idle()            # (no tile beside the trunk lies under its fall: the trunk's own and x-1..x+1, y-5..y-2)
            px, py = p.nav.pos()
            if max(abs(x - px), abs(y - py)) > 1: raise NavError('not beside the tree: at %s' % ((px, py),))
            for _ in range(3):
                p.key('a', 'attack')
                st = p.aim_fire(x - px, y - py, 'fell the tree'); p.log('  the tree: %r' % st['msg'][-80:])
                p.idle()
                if fallen_tree(p): break
            if not fallen_tree(p): p.issue('route', 'the tree at %s did not fall' % (BARRAB_TREE,))
            else: p.log('  the bridge: %s' % fallen_tree(p))
        retried(p, 'tree', fell)
        if not fallen_tree(p): return
        def orchid():
            gather(p); p.rest_if_hurt(0.8)
            p.shun = lambda a: shun_trex(a) or a.get('on') in (ORCHID_ROOT, ORCHID_HEAD)   # the orchid has its own fight (below): walks don't take it on
            try:
                p.walk(*ORCHID_EGG, near=6); p.idle(); gather(p, r=4)
                for k in range(3):                                     # the egg hatches as the party comes near (se_eggs.md §2): if not, off past its window and back
                    for _ in range(4):
                        if orchid_parts(p): break
                        p.key('space', 'the egg')
                    if orchid_parts(p): break
                    p.log('  no orchid yet: off and back')
                    x, y = ORCHID_EGG; p.walk(x + 24, y + 24, near=3); p.idle(); p.walk(*ORCHID_EGG, near=6); p.idle()
                p.log('  the orchid: %s' % [(a['id'], a['x'], a['y'], a['hp'], a.get('on')) for a in orchid_parts(p)])
                if not orchid_parts(p): p.issue('route', 'no orchid hatched at %s' % (ORCHID_EGG,)); return
                orchid_fight(p)
            finally: p.shun = shun_se
            for _ in range(3):
                b = [o for o in p.g.objects()[0] if o['obj'] == ORCHID_BULB and max(abs(o['x'] - ORCHID_EGG[0]), abs(o['y'] - ORCHID_EGG[1])) <= 12]
                if not b: break
                if get_at(p, b[0]['x'], b[0]['y'], ORCHID_BULB): break
            if not count(p, ORCHID_BULB):
                left = [(a['id'], a['x'], a['y'], a['hp'], a.get('on')) for a in p.g.actors() if a.get('on') in (282, 292)]
                raise NavError('no bulb: the orchid left %s' % left)
        retried(p, 'orchid', orchid)
        if not count(p, ORCHID_BULB): p.issue('route', 'no orchid bulb'); return
    if not fl() & BULB_RED:
        out = []
        retried(p, 'bulb', lambda: out.append(balakai(['unit'], yes=True)))
        p.log('  Balakai with the bulb: %r' % (out[-1][-300:] if out else ''))
    if not fl() & BULB_RED: p.issue('route', 'Balakai did not take the bulb (flags 0x%x)' % fl())
    if count(p, ORCHID_BULB): p.issue('route', 'the bulb still carried')

def via_hub(p, out):
    """to plate out (8-14) by the hub: the nearest plate's ride lands in the hub (plates 1-7), and the hub's plate out-7
    rides on to out; nothing to do within 40 tiles of it"""
    x, y = p.nav.pos(); d = lambda q: max(abs(x - PLATES[q][0]), abs(y - PLATES[q][1]))
    if p.g.state['L'] != 0: raise NavError('via the hub: not on the surface (L%d)' % p.g.state['L'])
    if d(out) <= 40: return
    q = min(PLATES, key=d)
    hub(p, ((out - 7, False),) if q <= 7 else ((q, False), (out - 7, False)))

APATON, OBSIDIAN_SWORD = 17, 33
SWORDS = ((633, 553), (633, 570), (644, 571), (577, 570), (577, 571), (577, 572), (573, 601), (549, 570),
          (554, 534), (555, 534), (554, 535), (556, 535), (499, 561), (499, 563), (499, 564))   # lying loose about the Nahuatla city (the new game's object list)
SWORDS_RED = 0x80                                          # Apaton's talk flag 7: the swords taken, Yolaru joined (make check-se-scripts)

def seg_yolaru(p, kw):
    """Apaton (17), Yolaru's chief: `unit`, `y`, `myrm` (the Myrmidex): Yolaru's weapon-maker died in a raid, and 10
    obsidian swords (33) win him. Fifteen lie loose about the Nahuatla city: out by the hub's plate 4 to plate 11
    (619,602), picked up nearest first; then the hub's plate 6 out to plate 13 (534,286) and on to Apaton, who takes
    all ten at `unit`, `y` (flag 0x80)"""
    arm(p); set_close(p)
    fl = lambda: p.g.flags().get(APATON, (0, 0))[0]
    if fl() & SWORDS_RED: return
    if p.g.state['L'] == 2 and max(abs(p.nav.pos()[0] - SAKKHRA_UP[0]), abs(p.nav.pos()[1] - SAKKHRA_UP[1])) <= 40:
        retried(p, 'up', lambda: down_or_up(p, SAKKHRA_UP, 0)); gather(p)
    if count(p, OBSIDIAN_SWORD) < 10:
        via_hub(p, 11)
        left = list(SWORDS)
        def pick():
            while count(p, OBSIDIAN_SWORD) < 10 and left:
                x, y = p.nav.pos(); s = min(left, key=lambda t: max(abs(t[0] - x), abs(t[1] - y)))
                gather(p); p.rest_if_hurt(0.5)
                if max(abs(s[0] - x), abs(s[1] - y)) > 20: p.walk(s[0], s[1], near=4)
                if not any(o['obj'] == OBSIDIAN_SWORD and (o['x'], o['y']) == s for o in p.g.objects()[0]):
                    p.log('  no sword at %s' % (s,)); left.remove(s); continue
                get_at(p, s[0], s[1], OBSIDIAN_SWORD); left.remove(s)
            p.log('  swords: %d (%d places left)' % (count(p, OBSIDIAN_SWORD), len(left)))
        retried(p, 'swords', pick)
        if count(p, OBSIDIAN_SWORD) < 10: p.issue('route', 'only %d obsidian swords found' % count(p, OBSIDIAN_SWORD)); return
    via_hub(p, 13)
    out = []
    def talk():
        w = p.g.where(APATON); p.log('  Apaton at %s' % (w,))
        if w: p.walk(w[0], w[1], near=3)
        wait_for_day(p, APATON)
        out.append(say(p, APATON, ['unit', 'y', 'myrm', 'unit', 'y'], yes=True))
    retried(p, 'apaton', talk)
    p.log('  Apaton: %r' % (out[-1][-300:] if out else ''))
    if not fl() & SWORDS_RED: p.issue('route', 'Apaton did not take the swords (flags 0x%x, %d carried)' % (fl(), count(p, OBSIDIAN_SWORD)))

METAL_HEAD, OAXTEPAC, HEAD_AT = 190, 44, (553, 527)        # Huitlapacti's treasure room (550-556,527-528), the new game's object list

def seg_nahuatlaprep(p, kw):
    """the Nahuatla city (se_walkthrough.md nahuatla prep): the metal head (190) from Huitlapacti's treasure room,
    shut only by sliding doors (234, frames 5 and 7) that U)se opens (se_use.md §4); and Oaxtepac (44) in the prison:
    `unit`, `gian` (the legends of the hidden city's way in)"""
    arm(p); set_close(p)
    if not count(p, METAL_HEAD):
        via_hub(p, 11)
        def fetch():
            gather(p); p.rest_if_hurt(0.5)
            if not get_at(p, *HEAD_AT, METAL_HEAD): raise NavError('no metal head at %s' % (HEAD_AT,))
        retried(p, 'head', fetch)
    p.log('  metal head: %d' % count(p, METAL_HEAD))
    if not count(p, METAL_HEAD): p.issue('route', 'no metal head'); return
    w = p.g.where(OAXTEPAC); p.log('  Oaxtepac at %s' % (w,))
    if w and w[2] == p.g.state['L'] and max(abs(w[0] - p.nav.pos()[0]), abs(w[1] - p.nav.pos()[1])) <= 60:
        try:
            p.walk(w[0], w[1], near=3); p.log('  Oaxtepac: %r' % say(p, OAXTEPAC, ['unit', 'gian', 'gem'])[-200:])
        except NavError as e: p.log('  Oaxtepac: %s' % e)

GIANT_GEM, GEM_STAND, TRAP_DOOR_AT, HUB = 6, (170, 483), (192, 460), (184, 455)   # se_use.md §5d; the hub's plates 1-7

def to_hub(p):
    """to the hub (plates 1-7) by the nearest of plates 8-14, unless within 40 tiles of it"""
    x, y = p.nav.pos(); d = lambda t: max(abs(x - t[0]), abs(y - t[1]))
    if d(HUB) <= 40: return
    q = min((q for q in PLATES if q >= 8), key=lambda q: d(PLATES[q])); hub(p, ((q, False),))

def is_day(p): return 6 * 60 <= p.g.state.get('min', 720) < 19 * 60

def daylight(p):
    """night on the surface: R)est until sunrise (se_rest.md §2), or turns pass when it is refused: a member is "here"
    for M)ove only on a tile seen (se_move.md §5), and the party's torches run out"""
    for _ in range(3):
        if is_day(p): return True
        peace(p); st = p.key('r', 'rest'); p.log('  rest: %r' % st['msg'][-60:])
        if 'sunrise' in st['msg']: p.g.type('y', enter=False); p.rest_out(); p.idle(); continue
        p.idle()
        for i in range(600):
            p.key('space', 'waiting for day')
            if p.g.state.get('foes'): p.fight()
            if is_day(p): break
    return is_day(p)

def trap_open(p):
    return any(o['obj'] == 160 and (o['x'], o['y']) == TRAP_DOOR_AT for o in p.g.objects()[0])

def seg_gem(p, kw):
    """Aiela's giant gem (6) on the gem stand at (170,483), U)sed from beside it: the clock runs on to noon and a trap
    door (160) opens at (192,460) (se_use.md §5d), the way down to the Kotl city"""
    if p.g.state['L'] == 0 and trap_open(p): return
    if not count(p, GIANT_GEM): p.issue('route', 'no giant gem (%s)' % [(r['obj'], r.get('own')) for r in p.g.objects()[1] if r['obj'] == GIANT_GEM]); return
    to_hub(p)
    def place():
        gather(p)
        if not count(p, GIANT_GEM, 1):                                      # its holder looks for the stand around itself: to the Avatar
            daylight(p); gather(p)                                          # first, all together (by the stand the others cannot follow);
            head = count(p, METAL_HEAD) and not count(p, METAL_HEAD, 1)     # the gem weighs 10 stones; the metal head, for the Kotl city's
            se_lighten(p, SE_W[GIANT_GEM] + (SE_W[METAL_HEAD] if head else 0), 2 if head else 1)   # statue below, goes too (in the dark
            give_to(p, GIANT_GEM, 1)                                        # there a holder is not "here")
            if head: give_to(p, METAL_HEAD, 1)
            if not count(p, GIANT_GEM, 1): raise NavError('the gem stayed with %s' % [r.get('own') for r in rows_of(p, GIANT_GEM)])
        p.walk(*GEM_STAND, adj=True)                                        # at night a member is "here" only seen
        st = p.use_pack(GIANT_GEM)
        p.log('  the gem: %r' % (st and st['msg'][-120:])); p.idle()
        if trap_open(p) or not count(p, GIANT_GEM): return                # the scene clears the line and runs the clock to noon
        if not st or 'place the gem' not in st['msg']: raise NavError('the gem: %r' % (st and st['msg'][-60:]))
    retried(p, 'gem', place)
    p.log('  trap door open: %s; the time %02d:%02d' % (trap_open(p), p.g.state.get('min', 0) // 60, p.g.state.get('min', 0) % 60))
    if not trap_open(p): p.issue('route', 'gem: no trap door at %s' % (TRAP_DOOR_AT,))
    if not gather(p): fetch(p, p.walk)                                      # by the stand the others cannot follow: each fetched in solo
                                                                            # (2026-12-13, -15: Jimmy and Rafkin left 10 tiles off)

STATUE, STATUE_AT, YUNAPOTLI, KOTL_DOOR, KOTL_DOOR_AT = 247, (145, 138), 11, 161, (146, 137)

def seg_kotl(p, kw):
    """the Kotl city (se_walkthrough.md kotl): down the open trap door at (192,460) to level 3 (157,137); the metal
    head (190) U)sed beside the headless statue (247) at (145,138): Yunapotli (11) joins (se_use.md §5s); then his
    door (161) at (146,137) U)sed with him on screen slides open (§4)"""
    avoid_plates_below(p)
    arm(p); set_close(p)
    if p.g.state['L'] == 0 and count(p, METAL_HEAD) and not count(p, METAL_HEAD, 1) and not p.foes():   # to the Avatar up here, in
        daylight(p)                                                                     # daylight: below, a holder in the dark is not
                                                                                        # "here". Not with foes in view: the night's
                                                                                        # wait beside the orchid's drones killed the party
                                                                                        # (the A1200, 2026-12-22); then below, by torchlight
        if not gather(p): fetch(p, p.walk)                                              # (by the gem stand the others cannot follow)
        se_lighten(p, SE_W[METAL_HEAD]); give_to(p, METAL_HEAD, 1)
        p.log('  metal head with %s' % [r.get('own') for r in rows_of(p, METAL_HEAD)])
    if p.g.state['L'] != 3:
        if not trap_open(p): p.issue('route', 'kotl: the trap door at %s is shut' % (TRAP_DOOR_AT,)); return
        def down():
            for k in range(6):                                         # the hub's egg hatched its 6 drones on arrival (1 time in 4,
                at = p.nav.pos()                                       # se_eggs.md §2): straight out by plate 6 to plate 13 and in
                if p.g.state['L'] != 0 or not p.g.state.get('foes') or max(abs(at[0] - PLATES[6][0]), abs(at[1] - PLATES[6][1])) > 3: break
                p.log('  drones at the hub: out to plate 13 and in again')   # again, as the thunder chapter does (the A1200 2026-12-22:
                ride(p, 6, True); p.key('space', 'away from the hub')        # they waited at the trap door at 08:39 and killed the
                ride(p, 13, False); p.key('space', 'the hub')                 # party, the Avatar too, on every try)
            gather(p); p.rest_if_hurt(0.6)
            if not count(p, METAL_HEAD, 1):                            # the metal head to the Avatar up here: below, the statue's
                se_lighten(p, SE_W[METAL_HEAD]); give_to(p, METAL_HEAD, 1)   # corridor lies south of the stairs, and a hand-over walked
                                                                       # him to a member north of them, whence the only way back is
                                                                       # a step onto them, up again (`no route` on every try, the
                                                                       # A1200 2026-12-22)
            if not down_or_up(p, TRAP_DOOR_AT, 3): raise NavError('the trap door did not lead down')
            light(p)
        retried(p, 'kotl down', down)
    if p.g.state['L'] != 3: p.issue('route', 'kotl: not on level 3: L%d' % p.g.state['L']); return
    if not any(m['id'] == YUNAPOTLI for m in p.g.state['party']):
        if not count(p, METAL_HEAD): p.issue('route', 'kotl: no metal head'); return
        def head():
            gather(p); p.rest_if_hurt(0.6); light(p)
            if not count(p, METAL_HEAD, 1):                                  # the holder looks round itself: to the Avatar first
                se_lighten(p, SE_W[METAL_HEAD]); give_to(p, METAL_HEAD, 1)
                if not count(p, METAL_HEAD, 1): raise NavError('the metal head stayed with %s' % [r.get('own') for r in rows_of(p, METAL_HEAD)])
            p.walk(*STATUE_AT, adj=True)
            st = p.use_pack(METAL_HEAD)
            p.log('  metal head: %r' % (st and st['msg'][-120:])); p.idle()
            if not st or 'replace the statue' not in st['msg']: raise NavError('the metal head: %r' % (st and st['msg'][-60:]))
        retried(p, 'statue', head)
    joined = any(m['id'] == YUNAPOTLI for m in p.g.state['party'])
    p.log('  Yunapotli in the party: %s' % joined)
    if not joined: p.issue('route', 'kotl: Yunapotli did not join'); return
    if any(o['obj'] == KOTL_DOOR and (o['x'], o['y']) == KOTL_DOOR_AT for o in p.g.objects()[0]):
        gather(p)
        st = use_at(p, *KOTL_DOOR_AT); p.log('  the door: %r' % (st and st['msg'][-140:])); p.idle()
        if any(o['obj'] == KOTL_DOOR and (o['x'], o['y']) == KOTL_DOOR_AT for o in p.g.objects()[0]):
            p.issue('route', 'kotl: door %s still shut: %r' % (KOTL_DOOR_AT, st and st['msg'][-60:]))

BLACK_STAFF, CRYSTALS, PANEL, PANEL_AT, JOHANN, KOTL_STAIRS = 21, 252, 222, (215, 197), 5, (157, 137)
KOTL_LOOT = ((BLACK_STAFF, (106, 151)),)                              # before the panel: no way back after it
PANEL_LOOT = ((CRYSTALS, (171, 198)), (CRYSTALS, (168, 199)))         # in the rooms the plate opens
L3_PLATES = (((144, 133), (147, 212)), ((170, 202), (169, 174)))      # plate 8, then plate 3 into the generator chamber's rooms
                                                                       # (Katalkotl: "Move west until you find a transportation plate")

def avoid_plates_below(p):
    """keep every floor plate (68) below the surface off the routes (a step on one moves the party, se_levels.md §1b)"""
    import subprocess
    out = subprocess.run([os.path.join(ROOT, 'build', 'objfind'), REF, '68'], check=True, capture_output=True, text=True).stdout
    p.nav.avoid |= {(int(f[6]), int(f[4]), int(f[5])) for f in (l.split() for l in out.splitlines()) if len(f) > 7 and f[7] == '-1' and f[6] != '0'}

def l3_plate(p, at, to):
    """step onto a level-3 floor plate (se_levels.md §1b: the partner of the same quality); True when there"""
    p.walk(at[0], at[1], adj=True); p.idle(); p.nav.goto(*at); p.idle()
    x, y = p.nav.pos(); p.log('  plate (%d,%d): at %s' % (at + ((x, y),)))
    return max(abs(x - to[0]), abs(y - to[1])) <= 2

def in_chamber(p):
    x, y = p.nav.pos(); return p.g.state['L'] == 3 and 152 <= x <= 250 and 160 <= y <= 199

def seg_kotlloot(p, kw):
    """the Kotl city's spoils (se_walkthrough.md kotl loot): a black staff (21) and healing crystals (252: `On ` a
    person, healed to the full and cured, se_use.md §5v), taken before the panel, since the city seals after it"""
    avoid_plates_below(p)
    if p.g.state['L'] != 3: p.issue('route', 'kotlloot: not on level 3: L%d' % p.g.state['L']); return
    for obj, at in KOTL_LOOT:                                          # (the objects' dump reaches only round the party: no check from afar)
        def take(obj=obj, at=at):
            gather(p); p.rest_if_hurt(0.6); light(p)
            if not get_at(p, at[0], at[1], obj): raise NavError('no %d at %s' % (obj, at))
        try: retried(p, 'loot %d' % obj, take, tries=2)
        except NavError as e: p.log('  loot %d at %s: %s' % (obj, at, e))
    p.log('  black staves %d, crystals %d' % (count(p, BLACK_STAFF), count(p, CRYSTALS)))

def panel_up(p):
    return any(o['obj'] == PANEL and (o['x'], o['y']) == PANEL_AT for o in p.g.objects()[0])

def seg_panel(p, kw):
    """the generator room: A)ttack the control panel (222, count 15) at (215,197) until it breaks (se_combat.md §3f-3g):
    its burst takes 1-30 from each in the 3x3, then the scene: Yunapotli and the others die, Johann (5) joins, a day
    passes, the plates go inert. Then out by the stairs (259) at (157,137) to the surface (se_levels.md §2)"""
    avoid_plates_below(p)
    if p.g.state['L'] == 3 and not any(m['id'] == JOHANN for m in p.g.state['party']):   # (the panel is seen only from near it)
        def strike():
            gather(p); p.rest_if_hurt(0.9); light(p)
            if not in_chamber(p):                                          # Spector, whom nothing harms, stands on the one grating
                for at, to in L3_PLATES:                                   # into it (215,152-159): the plates instead
                    if in_chamber(p): break
                    x0, y0 = p.nav.pos()
                    if at == L3_PLATES[0][0] and max(abs(x0 - at[0]), abs(y0 - at[1])) > 30: continue   # (from afar, straight to plate 3)
                    gather(p)
                    if not l3_plate(p, at, to): raise NavError('the plate at %s did not lead to %s' % (at, to))
            if not in_chamber(p): raise NavError('not in the generator chamber: at %s' % (p.nav.pos(),))
            for obj, at in PANEL_LOOT:
                try: get_at(p, at[0], at[1], obj)
                except NavError as e: p.log('  loot %d at %s: %s' % (obj, at, e))
            gather(p); p.rest_if_hurt(0.9)
            x, y = PANEL_AT; p.walk(x, y + 1); p.idle()                    # from the south, the one tile beside it
            if not panel_up(p): p.log('  no panel at %s' % (PANEL_AT,)); return
            px, py = p.nav.pos()
            if max(abs(x - px), abs(y - py)) > 1: raise NavError('not beside the panel: at %s' % ((px, py),))
            for _ in range(20):
                if not panel_up(p): break
                if any(m['max'] and m['hp'] < m['max'] * 0.6 for m in p.g.state['party'] if m['id'] == 1): p.heal_up(0.6)
                p.key('a', 'attack')
                st = p.aim_fire(x - px, y - py, 'the panel'); p.log('  the panel: %r' % st['msg'][-80:])
                p.idle()
            if panel_up(p): raise NavError('the panel still stands')
        retried(p, 'panel', strike, expect=(YUNAPOTLI,))                  # (the scene takes him)
    joined = any(m['id'] == JOHANN for m in p.g.state['party'])
    p.log('  panel up: %s; Johann in the party: %s; party %s' % (p.g.state['L'] == 3 and panel_up(p), joined, [m['id'] for m in p.g.state['party']]))
    if not joined: p.issue('route', 'panel: Johann did not join')
    if p.g.state['L'] == 3:
        def out():
            gather(p); p.rest_if_hurt(0.6); light(p)
            if not down_or_up(p, KOTL_STAIRS, 0): raise NavError('the stairs did not lead up')
        retried(p, 'kotl out', out)
    p.log('  out: L%d %s' % (p.g.state['L'], p.nav.pos()))

TUOMAXX, SKIN, SMALL_BONES, DRUM, DRUM_AT = 52, 92, 91, 148, (533, 453)
SKIN_AT, BONES_AT = (569, 603), (634, 572)                             # by plate 11 (the new game's object list)

def drum_built(p):
    return any(o['obj'] == DRUM and (o['x'], o['y']) == DRUM_AT for o in p.g.objects()[0])

def seg_drum(p, kw):
    """Tuomaxx (52) on Drum Hill (se_walkthrough.md drum): `drum`, `y`, `larg`, `real`, `bigg`: he wants a hide; a folded
    skin (92) brought, talk again, `y`: EVENT 150 builds the jungle drum (148) at (533,453). The small bones (91), the
    drumsticks for the march, are picked up by the way"""
    arm(p); set_close(p)
    if p.g.state['L'] != 0: p.issue('route', 'drum: not on the surface: L%d' % p.g.state['L']); return
    if not count(p, SKIN) or not count(p, SMALL_BONES):
        via_hub(p, 11)
        for obj, at in ((SKIN, SKIN_AT), (SMALL_BONES, BONES_AT)):
            if count(p, obj): continue
            def take(obj=obj, at=at):
                gather(p); p.rest_if_hurt(0.6)
                if not get_at(p, at[0], at[1], obj): raise NavError('no %d at %s' % (obj, at))
            try: retried(p, 'take %d' % obj, take, tries=2)
            except NavError as e: p.issue('route', 'drum: %s' % e)
    p.log('  folded skins %d, small bones %d' % (count(p, SKIN), count(p, SMALL_BONES)))
    if not count(p, SKIN): return
    def ask():
        gather(p); p.rest_if_hurt(0.6)
        w = p.g.where(TUOMAXX)
        if w: p.walk(w[0], w[1], near=3)
        wait_for_day(p, TUOMAXX)                                       # (he sleeps from 02:00 to 04:00: the A500 came at 02:05, 2026-12-23)
        r = say(p, TUOMAXX, ['drum', 'y', 'larg', 'real', 'bigg'], yes=True); p.log('  Tuomaxx: %r' % r[-200:])
        r = say(p, TUOMAXX, ['y'], yes=True); p.log('  Tuomaxx again: %r' % r[-240:])
        p.idle()
        if not drum_built(p): raise NavError('no drum at %s' % (DRUM_AT,))
    retried(p, 'tuomaxx', ask, tries=2)
    p.log('  the drum at %s: %s' % (DRUM_AT, drum_built(p)))
    if not drum_built(p): p.issue('route', 'drum: no drum built')

KURAK_FOOD, INTANYA = (411, 290), 33                                    # turnips and bananas by the waking hut; Kurak's shaman

TAR_TREE = (450, 340)                                                   # a tree tile beside the tar field's first pit (SE's MAP)
PLATE13_CLOTH = ((556, 314), (571, 297), (571, 332))                    # cloth (180) by plate 13 (the new game's object list)
PLATE13_FOOD = (560, 305)

def tree_torches(p, tree, want):
    """a branch pulled from a tree tile (U)se on it from beside it, se_use.md §1) and a tarred strip on it, until want torches"""
    while count(p, TORCH) < want and count(p, TARRED) > 0:
        if count(p, BRANCH) == 0:
            p.walk(tree[0], tree[1], adj=True); p.idle(); x, y = p.nav.pos()
            if (tree[0] - x, tree[1] - y) not in VDIR: p.issue('route', 'not beside the tree %s: at %s' % (tree, (x, y))); return
            st = p.act('u', VDIR[(tree[0] - x, tree[1] - y)], 'the tree'); p.log('  tree: %r' % st['msg'][-60:]); to_top(p)
            if count(p, BRANCH) == 0: p.issue('route', 'no branch from the tree: %r' % st['msg'][-60:]); return
        c = count(p, TORCH); use_on_pack(p, TARRED, BRANCH, 'a torch')
        if count(p, TORCH) <= c: p.issue('route', 'no torch made'); return
    p.log('  torches %d, tarred strips %d' % (count(p, TORCH), count(p, TARRED)))

PLATE13_PINDE = (572, 298)                                              # a pouch (182) of 22 pinde by plate 13 (the new game's object list)

def seg_refit(p, kw):
    """before the Kotl city: a run from a new game arrives worn (2026-12-15: the pinde all offered to Aphazz, the
    torches burnt, no food; the orchid hatched again by the gem stand and the drones killed the party three times on
    the way to the trap door). The pinde in the pouch by plate 13, then the supply's errands (Intanya's heal, food,
    torches), then back by plate 13 to the hub, beside the trap door"""
    if p.g.state['L'] != 0: p.issue('route', 'refit: not on the surface: L%d' % p.g.state['L']); return
    food = lambda: sum(count(p, f) for f in FOODS)
    worn = lambda: [m['id'] for m in p.g.state['party'] if m['max'] and m['hp'] < 0.8 * m['max']]
    p.log('  refit: pinde %d, torches %d, food %d, hurt %s' % (count(p, PINDE), count(p, TORCH), food(), worn()))
    if count(p, PINDE) >= 8 and count(p, TORCH) >= 3 and food() >= 6 and not worn(): return
    gather(p); via_hub(p, 13)
    if count(p, PINDE) < 8:
        try: get_at(p, *PLATE13_PINDE, 182)
        except NavError as e: p.log('  refit: the pouch: %s' % e)
        p.log('  refit: pinde %d' % count(p, PINDE))
    supply_core(p)
    if not is_day(p): daylight(p)                                       # the night here, not by the trap door: there the orchid's
                                                                        # drones were waiting at 20:39 and killed the party on every
                                                                        # try (the A1200 2026-12-22; the ST's refit ended at 05:30)
    gather(p); hub(p, ((13, False),))                                   # plate 13 rides to the hub's plate 6
    p.log('  refit done: pinde %d, torches %d, food %d, at %s' % (count(p, PINDE), count(p, TORCH), food(), p.nav.pos()))

def seg_supply(p, kw):
    """before the march: the Myrmidex caves are dark and long (453 steps to the queen; a lit torch burns about 200 turns,
    se_use.md §5t) and resting there needs food (se_rest.md §4). Intanya heals the party (`heal`); food by Kurak and
    plate 13; a cloth by plate 13 cut to strips with the knife, tarred at the tar field, and torches made from the
    tree beside it (to Johann: the Avatar's hands will hold the black staff); then back to Drum Hill"""
    if p.g.state['L'] != 0: p.issue('route', 'supply: not on the surface: L%d' % p.g.state['L']); return
    supply_core(p)
    if count(p, TORCH) < 2: p.issue('route', 'supply: only %d torches' % count(p, TORCH))
    if count(p, TORCH) and in_party(p, JOHANN):                        # M)ove finds him only within 4 tiles on a seen one (se_move.md §5): at
        if not is_day(p) and not light(p, force=True): daylight(p)      # night not even beside the Avatar (2026-12-15): a torch lit (the staff
                                                                        # is one-handed: it goes in the axe's hand), else wait for day (the day's
                                                                        # walk back met an allosaurus that killed Aiela, strung out behind)
        if not gather(p): fetch(p, p.walk)                              # the party together (the tree's walk scatters it: 'To nobody.')
        if not give_to(p, TORCH, JOHANN): p.issue('route', 'supply: the torches did not go to Johann')
    gather(p); p.walk(DRUM_AT[0], DRUM_AT[1] + 2, near=2)

def supply_core(p):
    """Intanya's heal and food by Kurak, then torches (cloth by plate 13, the knife, the tar field, the tree)"""
    food = lambda: sum(count(p, f) for f in FOODS)
    hp = lambda: ' '.join('%d:%d/%d' % (m['id'], m['hp'], m['max']) for m in p.g.state['party'])
    def healed():
        gather(p); provision(p, KURAK_FOOD, want=12, r=6)
        daylight(p)                                                     # he sleeps 22:00-08:00 (SCHEDULE: worktype 0x91), no answer
        for _ in range(600):
            if 8 * 60 + 5 <= p.g.state.get('min', 720) < 21 * 60: break
            p.key('space', 'waiting for Intanya to wake')
            if p.g.state.get('foes'): p.fight()
        r = say(p, INTANYA, ['heal']); p.log('  Intanya: %r' % r[-160:])
        if any(m['hp'] < 0.9 * m['max'] for m in p.g.state['party']): raise NavError('not healed: %s' % hp())
    retried(p, 'intanya', healed, tries=3)
    p.log('  party: %s' % hp())
    if count(p, TORCH) < 4 and not count(p, 180) and count(p, 134) < 4:   # (not for food alone: three tries by the hub lost
        gather(p); via_hub(p, 13)                                       # members to its drones, 2026-12-16; the pinde heal)
        for at in PLATE13_CLOTH:
            try:
                if get_at(p, at[0], at[1], 180, tries=4): break             # (at (556,314) a digging stick and a 131 lie on it)
            except NavError as e: p.log('  cloth at %s: %s' % (at, e))
        if food() < 12: provision(p, PLATE13_FOOD, want=12, r=16)
        if count(p, PINDE) < 20:                                        # the pouch of 22 pinde by plate 13, if still there: the queen's
            se_lighten(p, need=SE_W[182] + 22 * SE_W[PINDE], slots=1)   # caves have no healing but Aphazz (the A1200's run came with 7
            try: get_at(p, *PLATE13_PINDE, 182)                         # and lost the Avatar three times; the ST's had 22, 2026-12-22)
            except NavError as e: p.log('  supply: the pouch: %s' % e)
    cut_cloth(p)
    if count(p, 134): gather(p); tar_strips(p)
    tree_torches(p, TAR_TREE, 4)
    p.log('  supply: torches %d, tarred %d, pinde %d, food %d' % (count(p, TORCH), count(p, TARRED), count(p, PINDE), food()))

def seg_march(p, kw):
    """the march (se_walkthrough.md march): healed, the leader with the small bones (91), U)se the jungle drum: with
    every tribe's chief flag the scene, and the party goes to the Myrmidex caves (243,204) on level 1 (se_use.md §5r)"""
    if p.g.state['L'] == 1: return
    if not count(p, SMALL_BONES): p.issue('route', 'march: no small bones'); return
    def beat():
        gather(p); p.heal_up(0.95); p.rest_if_hurt(0.9)
        for obj in (SMALL_BONES, BLACK_STAFF):                          # the staff too (the queen's caves are dark and a hand-over there
            if count(p, obj) and not count(p, obj, 1):                   # fails, below), so here: the holder beside, a torch at night
                if not is_day(p): light(p, force=True)                   # (M)ove's holder must be seen within 4 tiles, se_here: at 02:00
                own = [r.get('own') for r in rows_of(p, obj) if r.get('own', 1) != 1]   # unlit, `That person isn't here!`, 2026-12-22)
                a = p.actor(own[0]) if own else None
                if a and max(abs(a['x'] - p.nav.pos()[0]), abs(a['y'] - p.nav.pos()[1])) > 1:
                    try: p.walk(a['x'], a['y'], near=1)
                    except NavError as e: p.log('  to %d: %s' % (own[0], e))
                se_lighten(p, SE_W[obj]); give_to(p, obj, 1)
        if count(p, BLACK_STAFF) and not count(p, BLACK_STAFF, 1): raise NavError('the black staff stayed with %s' % [r.get('own') for r in rows_of(p, BLACK_STAFF)])
        if not count(p, SMALL_BONES, 1): raise NavError('the small bones stayed with %s' % [r.get('own') for r in rows_of(p, SMALL_BONES)])
        st = use_at(p, *DRUM_AT); p.log('  the drum: %r' % (st and st['msg'][-140:])); p.idle()
        if p.g.state['L'] != 1: raise NavError('the drum did not move the party: L%d %s' % (p.g.state['L'], p.nav.pos()))
    retried(p, 'drum beat', beat, tries=2)
    p.log('  march: L%d %s' % (p.g.state['L'], p.nav.pos()))
    if p.g.state['L'] != 1: p.issue('route', 'march: not in the Myrmidex caves')

QUEEN, QUEEN_AT, MOONSTONE, MOONSTONE_AT = 54, (67, 74), 147, (67, 67)   # the queen (328) is actor 54; her body fills (67-68, 73-74)
QUEEN_FROM = (68, 77)                                                   # south of her, in the staff's range (7)

def staff_ready(p):
    p.g.objects(); return any(r['id'] == 1 and r['obj'] == BLACK_STAFF for r in p.g.ready)

def queen(p):
    return next((a for a in p.g.actors() if a['id'] == QUEEN and a['hp'] > 0 and (a['x'], a['y']) != (0, 0)), None)

def seg_queen(p, kw):
    """the Myrmidex queen (se_walkthrough.md queen): the Avatar readies the black staff, charged against drones and the
    queen (range 7, 7 hits in 8: se_combat.md §3a), and strikes her (actor 54) from the south until she dies"""
    if p.g.state['L'] != 1: p.issue('route', 'queen: not on level 1: L%d' % p.g.state['L']); return
    if not count(p, BLACK_STAFF): p.issue('route', 'queen: no black staff'); return
    if not staff_ready(p): swap_weapon(p, BLACK_STAFF)                  # the fire axe off first: `No place to put!`
    p.log('  black staff readied: %s' % staff_ready(p))
    if not staff_ready(p): p.issue('route', 'queen: the black staff would not ready'); return
    def strike():
        gather(p); p.heal_up(0.9); p.rest_if_hurt(0.8); light(p)
        for r in range(40):
            q = queen(p)
            if not q: return
            x, y = p.nav.pos()
            if max(abs(q['x'] - x), abs(q['y'] - y)) > 6: p.walk(*QUEEN_FROM); p.idle(); continue
            p.key('a', 'attack'); st = p.aim_fire(q['x'] - x, q['y'] - y, 'the queen')
            p.log('  queen round %d: at (%d,%d) hp %d, %r' % (r, q['x'], q['y'], q['hp'], st['msg'][-80:]))
            if p.g.state['party'][0].get('hp', 1) < 0.5 * p.g.state['party'][0].get('max', 1): p.heal_up(0.6)
        if queen(p): raise NavError('the queen still lives: %s' % queen(p))
    mates = tuple(m['id'] for m in p.g.state['party'] if m['id'] != 1)
    p.brave = True                                                       # the caves have no healing: companions may fall, the Avatar must not
    try: retried(p, 'queen', strike, tries=6, expect=mates)
    finally: p.brave = False
    p.log('  the queen: %s; party %s' % ('dead' if not queen(p) else queen(p), [m['id'] for m in p.g.state['party']]))
    if queen(p): p.issue('route', 'queen: still alive')

def seg_ending(p, kw):
    """the dark moonstone (147) at (67,67), count 20, behind the queen: struck until it breaks, its scene, and the
    ending (se_combat.md §3g; design/se_front_end.md: the game ends after the last page)"""
    if queen(p): p.issue('route', 'ending: the queen lives'); return
    def stone(): return [o for o in p.g.objects()[0] if o['obj'] == MOONSTONE and (o['x'], o['y']) == MOONSTONE_AT]
    p.brave = True; gather(p); p.heal_up(0.9)
    p.nav.refresh()                                                     # her body gone, the passage is open (se_combat.md §3d)
    p.walk(MOONSTONE_AT[0], MOONSTONE_AT[1] + 1); p.idle()
    x, y = p.nav.pos(); p.log('  by the stone: (%d,%d), stone %s' % (x, y, bool(stone())))
    ended = False; p.expect_over = True                                # the stone's breaking ends the game: not an issue
    for r in range(30):
        try:
            if not stone(): break
            p.key('a', 'attack'); st = p.aim_fire(MOONSTONE_AT[0] - x, MOONSTONE_AT[1] - y, 'the dark moonstone')
            p.log('  stone round %d: %r' % (r, st['msg'][-80:]))
        except TimeoutError as e:
            p.log('  stone round %d: no report (%s): the scene or the ending' % (r, e)); ended = True; break
    if not ended and stone(): p.issue('route', 'ending: the stone stands after 30 rounds'); return
    for k in range(18):                                                # the pages (at most 16), a shot of each, then its key
        p.g.shot('se_ending%02d.png' % k); p.g.cmd('hatari-event keypress 0x39'); time.sleep(3)
    p.ended = True                                                     # DOS quits after the last page: no more reports
    p.log('  ending: report lost %s; shots se_ending*.png' % ended)

SEGS = dict(heal=lambda p, kw: invoke_heal(p, 0.95), smoke=smoke, talk=talk, start=seg_start, rafkin=seg_rafkin, jimmy=seg_jimmy, lab=seg_lab, grenades=seg_grenades, party=seg_party, pindiro=seg_pindiro, topuru=seg_topuru, bluestone=seg_bluestone, urali=seg_urali, fabozz=seg_fabozz, aiela=seg_aiela, kurak=seg_kurak, barako=seg_barako, disquiqui=seg_disquiqui, jukari=seg_jukari, haakur=seg_haakur, sakkhra=seg_sakkhra, barrab=seg_barrab, yolaru=seg_yolaru, nahuatlaprep=seg_nahuatlaprep, gem=seg_gem, refit=seg_refit, kotl=seg_kotl, kotlloot=seg_kotlloot, panel=seg_panel, drum=seg_drum, supply=seg_supply, march=seg_march, queen=seg_queen, ending=seg_ending, objs=seg_objs, swap=seg_swap, give=seg_give, show=seg_show, lightdbg=seg_lightdbg, follow=seg_follow, gear=seg_gear, members=seg_members, totemdbg=seg_totemdbg, plate=seg_plate, reach=seg_reach, passmap=seg_passmap, edges=seg_edges, actors=seg_actors, kinds=seg_kinds, state=seg_state, where=seg_where, doors=seg_doors, reload=seg_reload, keys=seg_keys)

def main():
    args = sys.argv[1:]; ck = None
    if '--from' in args: i = args.index('--from'); ck = args[i + 1]; del args[i:i + 2]
    out = os.path.abspath(args[0]); segs = args[1:] or ['smoke', 'talk']
    hd = os.path.abspath(os.environ.get('BOT_SE_HD', os.path.join(ROOT, 'build', 'se-bot')))
    os.makedirs(out, exist_ok=True)
    prepare(hd, tough='talk' in segs, start=os.environ.get('SE_START'))
    if ck:                                                             # the checkpoint's slot into the drive folder
        for f in CKPT_FILES: shutil.copyfile(os.path.join(ckpt_dir(out, ck), f), os.path.join(hd, f))
    logf = open(os.path.join(out, 'run.log'), 'a')
    def log(s):
        line = '%s %s' % (time.strftime('%H:%M:%S'), s); print(line, flush=True); logf.write(line + '\n'); logf.flush()
    def stop(sig, frame): raise SystemExit('signal %d' % sig)
    signal.signal(signal.SIGTERM, stop); signal.signal(signal.SIGHUP, stop)
    kw = keywords(REF)
    g = Game(hd, out, machine=MACHINE, timeout=900 if MACHINE == 'st' else 120); p = Player(g, out, REF, log)
    p.heal_up = lambda frac=0.6, tries=8: se_heal(p, frac, tries)
    p.heal_gap = 3                                     # in a fight: three blows between two heals (play.fight)
    p.spare_ids = ()                                     # (play.near_death's 9 is U6's Sherry; here 9 is Triolo, who fell unheeded)
    import run; run.lighten = lambda p_: se_lighten(p_)               # get_at's 'too heavy': SE's own unloading
    if os.environ.get('SE_WATCH'):                                  # dev: the first key after which the roster no longer leads with the Avatar
        okey = g.key; seen = []
        def wkey(k, *a, **kw):
            st = okey(k, *a, **kw); why = ''
            if not seen and st['party'] and st['party'][0]['id'] != 1:
                seen.append(k); import traceback; p.log('  WATCH: key %r (%s) put %d first: %r\n%s' % (k, why, st['party'][0]['id'], st['msg'][-60:], ''.join(traceback.format_stack(limit=8))))
            return st
        g.key = wkey
    p.remap = True                                         # (a walk with no route takes the map again once: play.walk)
    p.shun = shun_se; p.pass_unhurt = True; p.unhurt = {}; p.nav.hazard_fn = lambda: hazards(p)    # (in view or not in a fight: it stalks)
    p.nav.moving_fn = lambda: rex_body(p)
    keep_party(p); p.nav.avoid |= level_changes(); p.nav.lazy = True
    def on_door(x, y, d, st):                                          # U)se in a direction takes the tile's top thing: a torch lying on a door (Barako's) is
        if 'door' in st['msg'].lower() or 'Use-' not in st['msg']: return st   # picked up first, then the door turned (se_use.md §4)
        if asks_on(st): p.key('esc', 'not on anything')               # a lit torch asks "On" (se_use.md §5t)
        p.idle(); g2 = p.act('g', d, 'off the door'); p.log('  off the door (%d,%d): %r' % (x, y, g2['msg'][-40:]))
        st = p.key('u'); st = p.key(d); p.log('  door (%d,%d) again: %s' % (x, y, st['msg'][-40:])); return st
    p.nav.on_door = on_door; p.mark_stale = True
    t0 = time.time()
    try:
        wake(p)                                                       # the fresh boot's talk first: keys sent into it would answer him
        if ck: restore(p, ck); wake(p)                                # a save from before his talk opens it again
        failed = ''
        for s in segs:
            if s.startswith('save:'):
                if failed and os.environ.get('BOT_STOP'): log('== stopped: the chapter before %s failed (%s)' % (s[5:], failed)); break   # (a full run: what follows would
                if failed: log('== no checkpoint %s: the chapter before it failed (%s)' % (s[5:], failed)); continue                     # only fail in its wake)
                checkpoint(p, hd, out, s[5:]); continue
            log('== segment %s' % s); ts = time.time(); n0 = len(p.issues)
            pre = 'pre-' + s; checkpoint(p, hd, out, pre)              # a death in the chapter reloads it, as a player would (as md.py;
            for t in range(TRIES):                                      # the A1200, 2026-12-22: the drones by the trap door killed
                ids = {m['id'] for m in g.state['party']}               # Rafkin, Triolo and Aiela, the pinde all offered, and the run
                danger = None                                           # went on without them). A step's own retried() holds its
                issue0 = p.issue                                        # deaths; what it lets through on its last try ends this try
                def issue_t(kind, detail, shot=True, t=t):
                    issue0(kind, detail, shot)
                    if t < TRIES - 1 and (kind == 'death' or kind == 'combat' and re.match(r'party member \d+ died', detail)
                                          and not getattr(p, 'brave', False)):   # (the queen's caves: companions may fall, as the
                        raise PartyDied(detail)                                  # ST's won with the Avatar alone; only his death reloads)
                p.issue = issue_t
                try: SEGS[s](p, kw)
                except PartyDied as e: danger = e
                except (Danger, NavError) as e:                         # a step's last retried() try giving up: the chapter again
                    if t == TRIES - 1: p.issue = issue0; p.issue('crash', '%s: %s: %s' % (s, type(e).__name__, e)); raise
                    danger = e
                except Exception as e: p.issue = issue0; p.issue('crash', '%s: %s: %s' % (s, type(e).__name__, e)); raise
                finally: p.issue = issue0
                if getattr(p, 'ended', False) or not danger or t == TRIES - 1: break
                log('  %s try %d lost (%s): back to the save' % (s, t + 1, danger)); del p.issues[n0:]
                for _ in range(3):                                      # (the death came mid-fight: a prompt open, combat mode on,
                    p.idle(); p.key('esc', 'clear'); peace(p)           # which refuses the restore as it does a save, se_save.md)
                    restore(p, pre)
                    if 'restored' in g.state['msg'].lower(): break
                wait_turns(p, 5 * (t + 1))   # the save replays the same dice: a wait so the next try differs
            if getattr(p, 'ended', False): log('== %s: the game has ended (%.0fs)' % (s, time.time() - ts)); break
            far = far_members(p, 8) if s not in ('passmap', 'edges', 'where', 'gear', 'actors', 'state', 'follow', 'give', 'keys', 'reach') else []
            if far and not getattr(p, 'solo', False): p.issue('party', 'members left behind at the end of %s: %s' % (s, far))
            failed = ', '.join(i['kind'] for i in p.issues[n0:] if i['kind'] in ('route', 'crash')   # a chapter's own failure names it
                               or str(i.get('detail', '')).startswith(s + ':'))   # (`raxachk: the ammonoids fought, no talk`: its
                                                                                    # checkpoint, saved anyway, lost the hatched maw, 2026-12-19)
            st = g.state
            log('== %s done in %.0fs: L%d (%d,%d) keys %d issues %d chiefs %s' % (s, time.time() - ts, st['L'], st['X'], st['Y'], st['k'],
                len(p.issues), [CHIEFS[c] for c in chiefs(p)] if s not in ('smoke', 'talk') else '-'))
    finally:
        try:
            json.dump({str(k): v for k, v in p.transcripts.items()}, open(os.path.join(out, 'transcripts.json'), 'w'), indent=1)
            if not getattr(p, 'ended', False): g.shot('final.png')
        finally: g.quit()
        log('run %.0fs, %d issues' % (time.time() - t0, len(p.issues)))
    return 1 if p.issues else 0

if __name__ == '__main__':
    try: sys.exit(main())
    except (RuntimeError, TimeoutError) as e:                                          # Hatari ended from outside (a plain kill signal: it shuts down cleanly,
        n = int(os.environ.get('SE_RELAUNCH', '0'))                    # 'Floppy B: has been removed'): the run again from its start save
        if not ('hatari exited' in str(e) or isinstance(e, TimeoutError) and 'no report' in str(e)) or n >= 3: raise
        print('%s hatari ended from outside: relaunch %d' % (time.strftime('%H:%M:%S'), n + 1), flush=True)
        os.environ['SE_RELAUNCH'] = str(n + 1); os.execv(sys.executable, [sys.executable] + sys.argv)
