#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""md.py: Martian Dreams bot runs (docs/design/bot_harness.md), on the same Game/Player as U6's run.py and the
game-neutral parts of se.py.

  md.py OUT [--from CKPT] [segment | save:CKPT ...]   segments: smoke, talk, where, and the route's chapters
                                                     (docs/design/md_walkthrough.md; default: smoke)

MD_START=x,y starts the party there (a pack built with that start). The drive folder (BOT_MD_HD, default build/md-bot)
is rebuilt from build/MD.PAK, build/SAVE.MD and the bot's MD program build/bot-md/gamef.prg each run:
`make world-md bot-prg` first."""
import json, os, re, shutil, signal, subprocess, sys, time
from u6bot import Game
from play import Player, keywords, Danger
from run import ckpt_dir, CKPT_FILES
import se
from se import restore, checkpoint, smoke, talk, keep_party, far_members, hazards, asks_on, peace, take_out, rows_of
from run import get_at, count, use_at, give_to, ready
import run
from nav import VDIR, NavError
from u6bot import AMIGA

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
REF = os.path.join(ROOT, os.environ.get('MD_REFDATA', 'refdata/dos/martian/MARTIAN'))
MACHINE = os.environ.get('BOT_MACHINE', 'falcon')


def prepare(hd, tough, start=None):
    """the drive: build/MD.PAK and SAVE.MD, or with start='x,y' a pack whose party starts there (make world-md MD_X= MD_Y=)"""
    if os.path.isdir(hd): shutil.rmtree(hd)
    os.makedirs(hd)
    b = os.path.join(ROOT, 'build')
    prg = ('bot-md-st/gamest.prg', 'GAMEST.PRG') if MACHINE == 'st' else ('bot-md/gamef.prg', 'GAMEF.PRG')   # make bot-prg (bot-prg-st)
    if MACHINE in AMIGA: prg = ('bot-md-%s/amiga/U6E' % ('a68k' if MACHINE == 'a500' else 'amiga'), 'U6E')   # make bot-prg-amiga (-68k)
    if os.environ.get('BOT_PRG'): prg = (os.path.abspath(os.environ['BOT_PRG']), prg[1])   # another build of it (one with checks compiled in)
    for src, dst in (('MD.PAK', 'U6.PAK'), ('SAVE.MD', 'SAVE.000'), prg) + ((('NEWDESK.INF', 'NEWDESK.INF'),) if MACHINE not in AMIGA else ()):
        shutil.copyfile(os.path.join(b, src), os.path.join(hd, dst))
    if MACHINE in AMIGA: os.chmod(os.path.join(hd, 'U6E'), 0o755)        # (a host folder mounted on an Amiga: the x bit is its 'e')
    if start:
        x, y = start.split(',')
        subprocess.run([os.path.join(b, 'mkworld'), REF, os.path.join(hd, 'U6.PAK'), x, y] +
                       [os.path.join(b, f) for f in ('md.objblk', 'md.objlist', 'md.inv')],
                       env=dict(os.environ, MKWORLD_GAME='martian'), check=True, capture_output=True)
    if tough: open(os.path.join(hd, 'BOTTOUGH.TXT'), 'w').write('1')

def seg_navgrid(p, kw):
    """(dev) the bot's walkability around MD_GRID=x0,y0,x1,y1 on this level: '.' walkable, '#' not, '@' the party, 'a' an
    actor, 'o' an object"""
    x0, y0, x1, y1 = (int(v) for v in os.environ.get('MD_GRID', '0,0,10,10').split(','))
    p.nav.ensure(); px, py = p.nav.pos()
    acts = {(a['x'], a['y']) for a in p.g.actors()}; objs = {(o['x'], o['y']): o['obj'] for o in p.g.objects()[0]}
    for y in range(y0, y1 + 1):
        row = ''.join('@' if (x, y) == (px, py) else 'a' if (x, y) in acts else ('.' if p.nav.cost(x, y) is not None else '#') if (x, y) not in objs
                      else ('o' if p.nav.cost(x, y) is not None else 'O') for x in range(x0, x1 + 1))
        p.log('  %3d %s' % (y, row))
    p.log('  objects: %s' % sorted((xy, o) for xy, o in objs.items() if x0 <= xy[0] <= x1 and y0 <= xy[1] <= y1))

def seg_where(p, kw):
    """where the party and every scripted actor stand (SE_WHO=a,b,...: only those)"""
    st = p.g.state; who = os.environ.get('MD_WHO')
    p.log('  party at L%d (%d,%d) day %s %02d:%02d: %s' % (st['L'], st['X'], st['Y'], st.get('day'), st['min'] // 60, st['min'] % 60,
          ' '.join('%d:%d/%d' % (m['id'], m['hp'], m['max']) for m in st['party'])))
    want = {int(a) for a in who.split(',')} if who else set(kw)
    for a in sorted(want) if who else ():
        p.log('  %d anywhere: %s' % (a, p.g.where(a)))
    for a in sorted(p.g.actors(), key=lambda a: a['id']):
        if a['id'] in want: p.log('  %d %s at L%s (%d,%d)' % (a['id'], kw.get(a['id'], ('?',))[0], a.get('z', '?'), a['x'], a['y']))
    fl = p.g.flags()                                                  # the dreamers 80-87 (0x80 rescued; md_dream.md §8), 96, Tekapesh 32
    f0 = lambda a: fl.get(a, (0, 0))[0]
    p.log('  dreamers: %s; 96 %#x; Tekapesh %#x' % (' '.join('%d:%#x' % (a, f0(a)) for a in range(80, 88)), f0(96), f0(32)))

# ---- the route (docs/design/md_walkthrough.md) -----------------------------------------------
PRYBAR, CRATE, TRUNK, HATCH, BROKEN_HATCH = 102, 86, 87, 427, 428
GARRETT, TESLA = 19, 16
NAILED = ((401, 626), (402, 626), (402, 628))           # the hold's nailed crates (frame 2): weapons, rounds, tools
SHUT = ((404, 626), (406, 626))                         # shut (frame 1): the sextant's crate, the man's trunk
TAKE = ((403, 628, 89, 'the carpet bag (tongs, wrench, pliers, sledge hammer)', 2), (403, 626, 80, 'the backpack (tent, lantern, oil, tinder box)', 3),
        (402, 628, 66, 'the shovel', 2), (401, 626, 44, 'the rifle', 1), (401, 626, 42, 'the revolver', 2), (401, 626, 45, 'the Belgian combine', 3),
        (402, 626, 57, 'pistol rounds', 2), (402, 626, 58, 'shotgun shells', 3), (402, 626, 59, 'rifle rounds', 1), (404, 626, 96, 'the sextant', 1),
        (406, 626, 21, 'the wool overcoat', 1), (406, 626, 36, 'the work gloves', 1))      # (x, y, obj_n, what, who carries it)

def tool_on(p, tool, x, y, what):
    """walk beside (x,y), U)se the carried tool, and answer its 'On' with that tile; the state after, or None"""
    p.walk(x, y, adj=True); px, py = p.nav.pos(); d = VDIR.get((x - px, y - py))
    if not d: p.log('  %s: not beside (%d,%d), at (%d,%d)' % (what, x, y, px, py)); return None
    p.idle(); st = p.use_pack(tool)
    if not st or not asks_on(st): p.log('  %s: %r verb %r' % (what, st and st['msg'][-60:], st and st.get('verb'))); p.idle(); return None
    st = p.at(d, what); p.log('  %s: %r' % (what, st['msg'][-80:]))
    if not st.get('talk') and st.get('verb') != 'X': p.idle()   # (a talk it opened is left open: Esc there would end it; so is a
    return st                                                    #  'To -' question, which the caller answers)

HOLDERS = (80, 83, 85, 86, 87, 89, 104, 284, 304)       # bags, chests, trunks, crates, the open barrel (md_use.md §3a)
ROOFS = (186,)                                           # the greenhouse's glass roof lies over its piles

def carrier_get(p, x, y, what):
    """G)et the top of the pile at (x,y) by the member with the most room, played alone: the leader takes (md_look.md
    §5), and alone the one played is the leader. For what the Avatar's load refuses (`The total is too heavy.`: the
    east cache's elephant gun over its 58 rifle rounds, 2026-12-19). The state after, or None"""
    party = p.g.state['party']; ids = [m['id'] for m in party]
    room = sorted((m.get('lim', 0) - m.get('wt', 0), m['id']) for m in party if m['id'] != 1 and m['hp'] > 0)
    if not room or room[-1][0] < 20 or p.solo: return None
    who = room[-1][1]
    st = p.key(str(ids.index(who) + 1), 'alone'); p.nav.refresh()
    if 'Solo' not in st['msg']: p.log('  %s: solo %d refused: %r' % (what, who, st['msg'][-40:])); return None
    try:
        p.walk(x, y, adj=True); px, py = p.nav.pos()
        st = p.act('g', VDIR[(x - px, y - py)], what); p.log('  %d (room %d) gets: %r' % (who, room[-1][0], st['msg'][-60:]))
    except (NavError, KeyError) as e: p.log('  %s: %d alone: %s' % (what, who, e)); st = None
    finally: rejoin(p, what)
    return st

ELEPHANT_KEEP = 28                                      # elephant gun rounds kept (84 tenths) of the trunk's 73
def lift_off(p, x, y, top, wanted=False):
    """the pile's top too heavy for anyone as they are (the east cache's trunk: 73 elephant gun rounds, 219 tenths, on the
    58 rifle rounds, and no side takes them): the member with the most room sets things down, lifts it alone, drops it
    behind (but ELEPHANT_KEEP rounds for an elephant gun of its own) and has its things back; True when it is off.
    wanted: kept, and the things set down go to whoever has room"""
    need = obj_wt(top['obj']) * (top.get('qty') or 1); n0 = count(p, top['obj'])
    who = max((m for m in p.g.state['party'] if m['hp'] > 0 and m['id'] != 1), key=lambda m: m.get('lim', 0) - m.get('wt', 0))['id']
    bx, by = p.nav.pos(); stash = pod_unload(p, who, need, bx, by)
    try:
        carrier_get(p, x, y, 'the %s' % top.get('name', ''))
        got_n = count(p, top['obj']) - n0
        if got_n > 0:
            gun = top['obj'] == 60 and any(r['obj'] == 46 and r.get('own', 1) == who for r in p.g.objects()[1])
            drop = 0 if wanted else got_n - (ELEPHANT_KEEP if gun else 0); px, py = p.nav.pos()
            for dx, dy in ((0, 1), (1, 1), (-1, 1), (1, 0), (-1, 0), (0, -1), (1, -1), (-1, -1)):
                c = (px + dx, py + dy)
                if drop <= 0 or c == (x, y) or p.nav.cost(*c) is None or any((o['x'], o['y']) == c for o in p.g.objects()[0]): continue
                if drop_at(p, top['obj'], c[0], c[1], '%d of them down' % drop, drop, own=who): break
    finally:
        for (sx, sy), on in stash:
            try: take(p, sx, sy, on, tries=3)
            except NavError as e: p.log('  back up %d: %s' % (on, e))
    p.log('  lifted off by %d: %d of %d carried' % (who, count(p, top['obj']) - n0, got_n)); return got_n > 0

def take(p, x, y, obj_n, tries=10):
    """G)et obj_n from the pile at (x,y): G)et takes the pile's top (objblk.md "Stacks"), so a thing above it that is not
    wanted is pushed aside with M)ove first (onto a neighbouring tile, or into a container there: md_move.md §3a); True
    if one more obj_n is carried"""
    c0 = count(p, obj_n)
    for _ in range(tries):
        p.walk(x, y, adj=True); px, py = p.nav.pos(); d = VDIR.get((x - px, y - py))
        if not d: p.log('  take %d: not beside (%d,%d)' % (obj_n, x, y)); continue
        pile = [o for o in p.g.objects()[0] if (o['x'], o['y']) == (x, y) and o['obj'] not in ROOFS]   # (G)et steps past a roof)
        if not any(o['obj'] == obj_n for o in pile): p.log('  take %d: none at (%d,%d)' % (obj_n, x, y)); return False
        top = pile[-1]
        if top['obj'] == obj_n or top['obj'] in HOLDERS:
            st = p.act('g', d, 'get at (%d,%d)' % (x, y)); p.log('  get at (%d,%d): %r' % (x, y, st['msg'][-80:]))
            if count(p, obj_n) > c0: return True
            if 'too heavy' in st['msg']:
                p.log('  loads: %s' % ' '.join('%d:%s/%s' % (m['id'], m.get('wt'), m.get('lim')) for m in p.g.state['party']))
                carrier_get(p, x, y, 'get at (%d,%d)' % (x, y))
                if count(p, obj_n) == c0 and top['obj'] == obj_n and not p.solo: lift_off(p, x, y, top, wanted=True)   # (87 shells and the
                return count(p, obj_n) > c0                                              # elephant rounds left no room for the lens, 2026-12-23)
            continue
        said = []
        for dd, (dx, dy) in sorted(((k, v) for k, v in ((VDIR[t], t) for t in VDIR)), key=lambda kv: (x + kv[1][0], y + kv[1][1]) == (px, py)):
            p.act('m', d, 'move %s aside' % top.get('name', ''))
            st = p.key(dd, 'where'); said.append('%s %s' % (dd, st['msg'][-20:].replace('|', ' ').strip()))
            if 'Blocked' not in st['msg'] and 'nowhere' not in st['msg'] and 'not possible' not in st['msg']: said = None; break
            p.idle()
        if said:                                                   # no side takes it (the east cache's trunk, (897,635): the
            p.log('  %s aside: nowhere (%s); taken instead' % (top.get('name', ''), '; '.join(said)))   # Belgian combine on
            st = p.act('g', d, 'get the %s' % top.get('name', ''))                                     # its 58 rifle rounds)
            if 'too heavy' in st['msg'] or 'too much' in st['msg']:
                st = carrier_get(p, x, y, 'the %s' % top.get('name', ''))
                if (not st or 'too heavy' in st['msg'] or 'too much' in st['msg']) and not lift_off(p, x, y, top):
                    p.log('  ... too heavy for anyone'); break
        else: p.log('  %s aside: %r' % (top.get('name', ''), st['msg'][-40:]))
        p.idle()
    p.issue('get', 'no obj %d from (%d,%d): %r' % (obj_n, x, y, p.g.state['msg'][-120:])); return False

GUNS = ((44, 1), (42, 2), (45, 3), (42, 4), (46, 5), (21, 1), (36, 1))    # rifle on the Avatar, revolver on Spector, the Belgian combine on Nellie
                                                        # (roster order). The combine's spread (12 tiles, 20 each, md_combat.md §3c) is
                                                        # what clears the mine's cave worms, which come in swarms: with the derringer
                                                        # instead the Avatar fired 85 rounds in one fight there (the A1200, 2026-12-22).
                                                        # Its cone strikes the party too (it killed the Avatar once beside a bushrat,
                                                        # 2026-12-21): a death reloads the chapter. Every rifle round goes to the Avatar
                                                        # (rounds_home), so the combine fires shells only
                                                        # the wool overcoat and work gloves worn against the cold (md_rest.md: freezing)

def ready(p, obj_n, member=1):
    """run.ready, room made first on a member who could not take the thing: 16 things counting what it has readied
    (`carrying too much already`, se_things), or the weight (the A1200 2026-12-22: the Avatar, full, took no rifle back
    and fought the sextellegers with a machete; Spector died twice)"""
    party = p.g.state['party']
    if 1 <= member <= len(party):
        who = party[member - 1]['id']; inv = p.g.objects()[1]
        if any(r['obj'] == obj_n and r.get('own', 1) != who and not r.get('in', 0) for r in inv) and \
           not any(r['obj'] == obj_n and r.get('own', 1) == who and not r.get('in', 0) for r in inv):
            nr = sum(1 for r in p.g.ready if r['id'] == who)
            m = next((m for m in party if m['id'] == who), {})
            if loose(p, who) + nr >= 15 or (m.get('lim') or 0) - (m.get('wt') or 0) < obj_wt(obj_n):
                p.log('  ready %d on %d: room first (%d loose, %d readied, load %s/%s)' % (obj_n, who, loose(p, who), nr, m.get('wt'), m.get('lim')))
                together(p); make_room(p, who, keep=max(4, 13 - nr), spare=SHED_KEEP + QUEST_TOOLS + tuple(AMMO) + (57, 58, 59, 60, obj_n))
                shed(p, obj_wt(obj_n) + 5, who=who)
    return run.ready(p, obj_n, member)

def arm(p):
    """ready each member's gun, its rounds in the same pack (md_combat.md §3: a gun fires only with its rounds; a
    companion in RANGE with none only says it has no ranged weapon)"""
    p.g.objects(); have = {(r['id'], r['obj']) for r in p.g.ready}
    party = [m['id'] for m in p.g.state['party']]
    for obj, member in GUNS:
        if obj == 46:                                      # (the elephant gun: whoever carries one, Sherman or Dibbs)
            own = next((r.get('own', 1) for r in p.g.objects()[1] if r['obj'] == 46 and not r.get('in', 0) and r.get('own', 1) in party), None)
            member = party.index(own) + 1 if own else member
        if member > len(party) or (party[member - 1], obj) in have or not count(p, obj): continue
        if obj in AMMO:
            if not any(r['obj'] in AMMO[obj] for r in p.g.objects()[1]): continue   # no rounds for it anywhere: the blade stays
            if obj == 46:                                  # (45 a shot, reach 9: the best gun, for who has it and its rounds)
                if not own or sum(r['qty'] or 1 for r in p.g.objects()[1] if r['obj'] == 60 and not r.get('in', 0)) < 12: continue
                unready(p, party[member - 1], (41, 42), 'the small gun off for the elephant gun')
            unready(p, party[member - 1], MELEE, 'the blade off for the gun')  # (a sledge hammer fills both hands)
            if obj == 45: unready(p, party[member - 1], (41,), 'the derringer off for the combine')
        lit = obj in (44, 45) and any(r['id'] == party[member - 1] and r['obj'] in (LANTERN, LIT_LANTERN, LIT_TORCH) for r in p.g.ready)
        if lit: unready(p, party[member - 1], (LANTERN, LIT_LANTERN, LIT_TORCH), 'the light off for the gun')   # a two-handed gun:
        ready(p, obj, member)                           # the lantern is put out and comes off (md_use.md §3g); md_light hands it on
        if lit and p.g.state['L']: md_light(p)          # (Nellie held it lit when the combine came back, the A1200 2026-12-22)
    p.g.objects(); p.log('  readied: %s' % sorted((r['id'], r['obj']) for r in p.g.ready))
    supply(p)
    if not getattr(p, 'fighting', False): rounds_home(p)  # between fights: the rifle's rounds all on the Avatar (the mine's cave
    for k, m in enumerate(p.g.state['party']):          # worms on the A1200, 2026-12-22: the colony's 55 went into the others'
        if not loaded(p, m['id']): blade(p, k + 1)      # packs and he was out of rounds two minutes in)
    md_modes(p)
    p.shoot_range = 5 if loaded(p, 1) else 1             # the rifle reaches 9 (md_combat.md §2): shoot what is on screen

MELEE = (56, 52, 55, 50, 49, 51, 54)                    # saber 25, sledge hammer 25, machete 20, axe 20, hatchet 15, ball-peen 10, knife 10 (md_combat.md §2)

def unready(p, who, objs, why):
    """take off what member `who` has readied of objs (into its pack), by the doll"""
    for r in [r for r in p.g.ready if r['id'] == who and r['obj'] in objs]:
        p.idle()
        if p.g.state.get('inv') or p.g.state.get('pf'): p.key('f10', 'the display shut first')
        st = p.doll_pick(who, r['slot'], md=True); p.log('  %s: %d off %d: %r' % (why, r['obj'], who, st and st['msg'][-40:])); p.idle()
        if p.g.state.get('pf'): p.key('f10', 'shut the display')
        p.g.objects()

def blade(p, member):
    """roster member `member`, with no rounds for a gun, readies the best blade the party carries (out of its bag first)"""
    who = p.g.state['party'][member - 1]['id']
    p.g.objects()
    if any(r['id'] == who and r['obj'] in MELEE for r in p.g.ready): return True
    unready(p, who, AMMO, 'the empty gun off')                               # (a rifle fills both hands: `No place to put!`)
    own = lambda o: [r for r in p.g.objects()[1] if r['obj'] == o and r.get('own', 1) == who]
    for o in sorted(MELEE, key=lambda o: not own(o)):                        # its own first: in the dark no one else is `here`
        rows = [r for r in p.g.objects()[1] if r['obj'] == o]
        if not rows: continue
        if all(r.get('in', 0) for r in rows): take_out(p, o, 'the %s out of its bag' % rows[0].get('name', o))
        ready(p, o, member); p.g.objects()
        ok = any(r['id'] == who and r['obj'] == o for r in p.g.ready)
        p.log('  %d, no rounds: a %s readied %s' % (who, rows[0].get('name', o), ok))
        if ok:
            if who == 1: p.shoot_range = 1                                    # a blade reaches the next tile only: close in
            return True
    return False

AMMO = {41: (57,), 42: (57,), 43: (58,), 44: (59,), 45: (59, 58), 46: (60,), 47: (63,), 48: (64,)}   # md_combat.md §3: what each gun fires
RANGE_MODE, ATTK_MODE = 4, 8                            # MD's modes CMND 2, RANGE 4, WILD 6, FLEE 7, ATTK 8 (MD_CMODE)

def loaded(p, who):
    """member who has a readied gun and its rounds in its own pack (md_combat.md §3: looked for there, not readied)"""
    rows = p.g.objects()[1]                             # one dump: it also fills p.g.ready
    guns = [r['obj'] for r in p.g.ready if r['id'] == who and r['obj'] in AMMO]
    return any(r['obj'] in ((58,) if g == 45 else AMMO[g]) and r.get('own', 1) == who for g in guns for r in rows)   # (the combine:
                                                        # its shells, which supply() gives it; a stray rifle round in Nellie's pack
                                                        # counted as loaded and she got none, the A1200 2026-12-22)

ROOM_KEPT = 30                                          # tenths of a stone left free on the Avatar by rounds_home: the quest's things
                                                        # (the tongs, 1 stone, refused on the A1200 once the rounds filled him, 2026-12-22)

def rounds_home(p):
    """every rifle round (59) to the Avatar while no one else readies a rifle (the revolvers take pistol rounds, and
    Nellie's combine is left its shells): a hand-over mid-fight fails when the carrier is not beside him (`That person
    isn't here!`, md_move.md §3b; the power plant's bushrats on the A1200, 2026-12-21, the rounds in a companion's pack).
    A round weighs 2 tenths of a stone (TILEFLAG): as many go as fit (lightening him first shuffled the quest's things
    from pack to pack, and every companion already held 16 things, 2026-12-22)"""
    p.g.objects()
    if not any(r['id'] == 1 and r['obj'] == 44 for r in p.g.ready) or any(r['id'] != 1 and r['obj'] == 44 for r in p.g.ready): return
    rows = [r for r in p.g.objects()[1] if r['obj'] == 59 and r.get('own', 1) != 1 and not r.get('in', 0)]
    if not rows: return
    together(p); w = obj_wt(59) or 1
    mine = [r for r in p.g.objects()[1] if r['obj'] in MELEE and r.get('own', 1) == 1]
    spare = [r for o in (55, 56, 50, 49) for r in p.g.objects()[1] if r['obj'] == o and r.get('own', 1) != 1 and not r.get('in', 0)]
    if not mine and spare:                              # a blade of his own first, for when the rounds run out: with his pack full of
        give_to(p, spare[0]['obj'], 1)                  # rounds no blade could reach him in the dark (the mine, the A1200 2026-12-22)
        p.log('  a %s to the Avatar for when the rounds run out: %s' % (spare[0].get('name', spare[0]['obj']), count(p, spare[0]['obj'], 1)))
    def room():
        m = next((m for m in p.g.state['party'] if m['id'] == 1), {})
        return (m.get('lim') or 0) - (m.get('wt') or 0)
    for r in rows:
        q = r['qty'] or 1
        n = min(q, max(0, (room() - ROOM_KEPT) // w))
        if not n: p.log('  rifle rounds from %d: no room on the Avatar (%d)' % (r['own'], room())); break
        p.idle(); p.key('m', 'move'); st = p.display_pick(r)
        if st is None: p.idle(); continue
        if 'How many' in st['msg']: p.g.type(str(n))
        st = p.aim_at(1, 'to 1'); p.idle()
        p.log('  %d of %d rifle rounds from %d to the Avatar: %r' % (n, q, r['own'], st['msg'][-40:]))
    p.log('  the Avatar\'s rifle rounds: %d' % count(p, 59, 1))

def apart(p, who):
    """the leader a step off a tile that member who shares with him (after one has walked alone): M)ove's `Where?` picks
    the Avatar there (Dibbs's elephant rounds: `Avatar is carrying too much already.`, the A500 2026-12-23)"""
    for _ in range(4):
        a = p.actor(who) if who != 1 else None; x, y = p.nav.pos()
        if not a or (a['x'], a['y']) != (x, y) or p.solo: return
        taken = {(q['x'], q['y']) for q in (p.actor(m['id']) for m in p.g.state['party'] if m['id'] != 1) if q}
        to = next(((x + dx, y + dy) for dx, dy in VDIR if (x + dx, y + dy) not in taken and p.nav.cost(x + dx, y + dy) is not None), None)
        if not to: p.key('space', 'apart'); continue
        try: p.walk(*to)
        except NavError: p.key('space', 'apart')

def supply(p, keep=10):
    """each member with a readied gun and no rounds for it gets half of the most anyone else carries (M)ove asks how
    many of a counted kind, md_move.md §3b): a companion in RANGE without rounds only says it has no ranged weapon"""
    p.g.objects()
    for m in p.g.state['party']:
        who = m['id']
        if loaded(p, who): continue                                 # (the Avatar too: his A)ttack fires from his own pack)
        for g in [r['obj'] for r in p.g.ready if r['id'] == who and r['obj'] in AMMO]:
            for a in ((58,) if g == 45 else AMMO[g]):              # (the combine: shells; the rifle's rounds are the Avatar's)
                rows = sorted((r for r in p.g.objects()[1] if r['obj'] == a and r.get('own', 1) != who and not r.get('in', 0)
                               and (r['qty'] or 1) > keep), key=lambda r: -(r['qty'] or 1))
                if not rows: continue
                n = (rows[0]['qty'] or 1) // 2
                apart(p, who); p.idle(); p.key('m', 'move'); st = p.display_pick(rows[0])
                if st is None: p.idle(); continue
                if 'How many' in st['msg']: p.g.type(str(n))
                st = p.aim_at(who, 'to %d' % who); p.idle()
                p.log('  %d rounds (%d) to %d: %r' % (n, a, who, st['msg'][-40:]))
                if 'carrying too much' in st['msg'] and not getattr(p, '_supply_shed', False):   # 16 things carried, or the weight
                    p._supply_shed = True                                                         # (md_move.md §4; a rifle round weighs
                    try:                                                                          # 2 tenths, TILEFLAG; he held 30 things
                        together(p); make_room(p, who, keep=12, spare=SHED_KEEP + tuple(AMMO) + (57, 58, 59, 60, 63, 64))   # and fought the sextellegers with
                        shed(p, max(20, obj_wt(a) * n + 5), who=who)                               # a saber, 2026-12-19)
                        return supply(p, keep)
                    finally: p._supply_shed = False
                if loaded(p, who): break
            if loaded(p, who): break

def md_modes(p):
    """a companion with a loaded gun shoots (RANGE), the others close in (ATTK): one in RANGE with no rounds only stands
    back saying it has no ranged weapon, and the sextellegers killed the party so at the trading post"""
    p.g.objects()
    se.set_modes(p, {m['id']: RANGE_MODE if loaded(p, m['id']) else ATTK_MODE for m in p.g.state['party'] if m['id'] != 1})

def open_at(p, x, y, holder):
    """U)se the container holder at (x,y) to open it (md_use.md §3a): U)se takes the pile's top, so what lies on it is
    pushed aside first; the state after, or None"""
    for _ in range(6):
        p.walk(x, y, adj=True); px, py = p.nav.pos(); d = VDIR.get((x - px, y - py))
        if not d: return None
        pile = [o for o in p.g.objects()[0] if (o['x'], o['y']) == (x, y)]
        if not any(o['obj'] == holder for o in pile): return None
        top = pile[-1]
        if top['obj'] == holder:
            st = p.act('u', d, 'open (%d,%d)' % (x, y)); p.log('  open (%d,%d): %r' % (x, y, st['msg'][-80:])); p.idle(); return st
        for (ddx, ddy), dd in sorted(VDIR.items(), key=lambda kv: (x + kv[0][0], y + kv[0][1]) == (px, py)):
            p.act('m', d, 'move %s aside' % top.get('name', '')); st = p.key(dd, 'where')
            if 'Blocked' not in st['msg'] and 'nowhere' not in st['msg'] and 'not possible' not in st['msg']: break
            p.idle()
        p.log('  %s aside: %r' % (top.get('name', ''), st['msg'][-40:])); p.idle()
    return None

def on_tile(p, x, y, obj_n):
    return [o for o in p.g.objects()[0] if (o['x'], o['y']) == (x, y) and o['obj'] == obj_n]

def seg_start(p, kw):
    """the capsule (md_walkthrough.md §1 start): Garrett's pry bar, the hold's crates pried and opened, the gear taken,
    Tesla's talk, the pry bar On the hatch (md_use.md §3a, §3ac)"""
    if not count(p, PRYBAR):
        out = p.talk_to(GARRETT, ['need', 'y'], 'Garrett', yes=True)
        p.log('  Garrett: %r' % (out and out[-1][1][-100:]))
        if not count(p, PRYBAR): p.issue('route', 'Garrett gave no pry bar'); return
    for x, y in NAILED:
        c = on_tile(p, x, y, CRATE)
        if c and c[0].get('fr') == 2: tool_on(p, PRYBAR, x, y, 'pry the crate at (%d,%d)' % (x, y))
    for x, y in NAILED + SHUT:
        st = use_at(p, x, y); p.log('  open (%d,%d): %r' % (x, y, st['msg'][-80:]))
    for x, y, on, what, who in TAKE:
        if not count(p, on):
            if not take(p, x, y, on): p.log('  %s: not taken' % what); continue
        if who != 1 and any(m['id'] == who for m in p.g.state['party']): give_to(p, on, who)
    p.log('  carried: %s' % ' '.join('%d:%s/%s' % (m['id'], m.get('wt'), m.get('lim')) for m in p.g.state['party']))
    arm(p)
    hx, hy = 413, 629                                   # the hatch: the first pry holds Tesla's talk (his flag 0x04), his quiz
    for _ in range(3):                                  # sets 0x10, and the next pry breaks it open (md_use.md §3ac)
        if not on_tile(p, hx, hy, HATCH): break
        tool_on(p, PRYBAR, hx, hy, 'the hatch')
        for _ in range(6):
            st = p.g.state
            if st.get('talk') == TESLA or not (st.get('cwait') or st.get('scene')) and p.g.flags().get(TESLA, (0, 0))[0] & 0x20: break
            p.key('space', 'Tesla comes')
        st = p.g.state
        if st.get('talk') == TESLA:
            out = p._converse(TESLA, st, [], 'Tesla', False)
            p.log('  Tesla: %d replies, flag %#x: %r' % (len(out), p.g.flags().get(TESLA, (0, 0))[0], out[-1][1][-120:] if out else ''))
        while p.g.state.get('cwait') or p.g.state.get('scene'): p.key('space', 'the scene')
    for _ in range(8):                                  # the scene, then Blood's talk (actor 18's flags 0x48, md_use.md §3ac)
        st = p.g.state
        if st.get('talk') == 18:
            out = p._converse(18, st, [], 'Blood', False); p.log('  Blood: %r' % (out[-1][1][-100:] if out else '')); break
        if not (st.get('cwait') or st.get('scene') or st.get('ask')): break
        p.key('space', 'the scene')
    p.nav.dismiss()
    fl = p.g.flags().get(TESLA, (0, 0))[0]
    if not on_tile(p, hx + 1, hy + 1, BROKEN_HATCH) or not fl & 0x20:
        p.issue('route', 'the hatch: no broken hatch at (%d,%d) or Tesla\'s 0x20 clear (%#x)' % (hx + 1, hy + 1, fl)); return
    p.log('  the hatch is open: Tesla %#x' % fl)

def in_party(p, aid): return any(m['id'] == aid for m in p.g.state['party'])

BLOOD = 18
TENT = 106

def tent_spot(p, r=12, alone=False):
    """the nearest reachable party place (x, y) whose tent box x-1..x+1, y-2..y holds no thing and no actor and whose
    ground is open (md_use.md §3m; the bot reads 'no thing at all', a little stricter than DOS's exceptions); alone: no
    one outside the party within 5 tiles either (md_rest.md §2: `<name> is too near to set up camp.`)"""
    p.nav.refresh_if_stale(); x, y = p.nav.pos(); S = p.nav.span
    taken = {(o['x'], o['y']) for o in p.g.objects()[0]}
    others = [(a['x'], a['y']) for a in p.g.actors() if a['id'] not in {m['id'] for m in p.g.state['party']} and a['hp'] > 0]
    taken |= set(others)
    cand = sorted(((x + dx) % S, (y + dy) % S) for dx in range(-r, r + 1) for dy in range(-r, r + 1))
    cand.sort(key=lambda t: abs(t[0] - x) + abs(t[1] - y))
    for cx, cy in cand:
        box = [((cx + a) % S, (cy + b) % S) for a in (-1, 0, 1) for b in (-2, -1, 0)]
        if any(t in taken for t in box) or any(p.nav.cost(*t) is None for t in box): continue
        if (cx, cy) in getattr(p, 'tent_bad', ()): continue            # refused there already
        if any(p.nav.pm[((cy + b) % S) * S + (cx + a) % S] & 2 for a in (-1, 0) for b in (-2, -1, 0)): continue   # a bank or slope: walkable,
                                                                        # but `not flat enough` (its tile flags 0x02; BOTPASS bit 1, 2026-12-15)
        if alone and any(max(abs(ox - cx), abs(oy - cy)) <= 6 for ox, oy in others): continue
        if p.nav.route(x, y, {(cx, cy)}, limit=5000) is not None: return cx, cy
    return None

SHUN = (359, 360)          # sextellegers: a 35-point blow against members of 50-80 HP, and chaotic (md_combat.md §6's table)

def shun_md(a): return a.get('on') in SHUN

CACTUS = 383              # creeping cactus: damage 25 a blow, slow (md_combat.md §4): walked around, not fought

def md_hazards(p, r=6):
    """the tiles within r of a living sextelleger: dear to walk through, not shut"""
    return {((a['x'] + dx) % 1024, (a['y'] + dy) % 1024) for a in p.g.actors() if a['hp'] > 0 and shun_md(a)
            for dx in range(-r, r + 1) for dy in range(-r, r + 1)}

def cacti(p):
    """the creeping cacti about: they hatch from eggs as the 40 x 40 window comes near (md_eggs.md §2) and are in
    the F2 dump from then on, seen or not (at night, unseen till beside them); they creep, slowly. Read again when the
    party has moved 8 tiles"""
    if p.g.state['L'] != 0: return set()
    if not hasattr(p, 'cacti_at'): p.cacti_at = set(); p.cacti_from = None
    here = p.nav.pos()
    if p.cacti_from is None or cheb(here, p.cacti_from) >= 8:
        p.cacti_from = here; n = len(p.cacti_at)
        p.cacti_at = {(a['x'], a['y']) for a in p.g.actors() if a.get('on') == CACTUS and a['hp'] > 0}   # (they creep: where they are now)
        if len(p.cacti_at) != n: p.log('  creeping cacti known: %d' % len(p.cacti_at))
    return p.cacti_at

CACTUS_EGGS = ((130, 408), (130, 440), (131, 435), (137, 430), (138, 407), (192, 394), (315, 651), (320, 475), (324, 636),
               (325, 468), (329, 473), (331, 636), (331, 659), (340, 652), (619, 531), (619, 534), (622, 531), (622, 534),
               (643, 379), (643, 385), (650, 380), (650, 385), (690, 960), (691, 970), (694, 568), (694, 571), (697, 570),
               (700, 563), (751, 516), (820, 429), (844, 636), (955, 556))
# the surface's eggs of creeping cacti (the new game's, 466 holding 383): each makes 1-20 when it hatches, as the 40 x 40
# window takes it in (md_eggs.md §2-3); they creep after the party (25 a blow). Four by (620,532) on the way from Olympus
# to the pumping station made 27 at once. A route keeps out of the window's reach of them where it can.
BEAN_EGGS = ((240, 624), (246, 607), (246, 622), (246, 623), (249, 635), (239, 606), (260, 618), (300, 364), (307, 364),
             (355, 595), (495, 1002), (546, 545), (553, 546), (556, 554), (576, 372), (752, 584), (817, 468), (818, 473),
             (821, 452), (822, 435), (826, 445), (828, 459), (829, 628), (836, 453), (839, 454))
# the surface's eggs of jumping beans (466 holding 385; build/objfind): fast (dexterity 22) and hard to hit, a dozen at
# once wore down and killed every member but the Avatar twice, by (546-556, 545-554) on the way from the pumping station
# to Olympus' chamber. Kept off like the cacti.
MAW_EGGS = ((58, 501), (117, 437), (216, 384), (394, 362), (410, 354), (418, 369), (427, 339), (434, 361), (444, 380),
            (532, 515), (575, 332), (575, 956), (764, 628), (804, 636), (982, 491), (989, 517), (995, 546), (1013, 519))
# the surface's giant maws (373, with their tentacles 362; build/objfind): 30 and 20 a blow; walking past the one at
# (804,636), by Argyre's west side, killed every member but the Avatar in a second (2026-12-14)
MAWS = (373, 362)
NEST_R = 20
NESTS = {((x + dx) % 1024, (y + dy) % 1024) for x, y in CACTUS_EGGS + BEAN_EGGS + MAW_EGGS for dx in range(-NEST_R, NEST_R + 1) for dy in range(-NEST_R, NEST_R + 1)}

def cactus_dear(p, r=3):
    """the tiles within r of a cactus: dear (the followers trail the leader by a tile or two; at night the cacti are
    unseen till beside them), and the cactus nests' reach (hatching)"""
    if p.g.state['L'] != 0: return set()
    return NESTS | {((x + dx) % 1024, (y + dy) % 1024) for x, y in cacti(p) for dx in range(-r, r + 1) for dy in range(-r, r + 1)}

def cactus_ring(p):
    """the tiles beside each living creeping cactus about, shut (it strikes what passes), and within 2 of a giant maw or
    its tentacles; the party's own tile stays open"""
    if p.g.state['L'] != 0: return set()
    here = p.nav.pos()
    maws = {((a['x'] + dx) % 1024, (a['y'] + dy) % 1024) for a in p.g.actors() if a.get('on') in MAWS and a['hp'] > 0
            for dx in range(-2, 3) for dy in range(-2, 3)}
    return ({((x + dx) % 1024, (y + dy) % 1024) for x, y in cacti(p) for dx in (-1, 0, 1) for dy in (-1, 0, 1)} | maws) - {here}

def walking_trees(p):
    """the tiles of the trees in view that walk (408 frame 3, impassable: a walking tree's, md_ai.md 0x17); they move
    with their creature, so the pass map never has them right"""
    if p.g.state['L'] != 0: return set()
    return {(o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] == 408 and o['fr'] == 3}

def close_foes(p, r):
    """the living hostiles within r tiles of a party member"""
    acts = p.g.actors(); ids = {m['id'] for m in p.g.state['party']}; ms = [a for a in acts if a['id'] in ids]
    return [a for a in acts if a.get('hostile') and a['hp'] > 0 and any(max(abs(a['x'] - m['x']), abs(a['y'] - m['y'])) <= r for m in ms)]

def retreat(p, r=45):
    """walk out of the foes' reach (the tent is refused with a foe within 39 tiles, md_rest.md §2): the reachable tile
    about r tiles off whose nearest foe is farthest, sneaking (wounds don't stop the walk); True when there"""
    foes = [a for a in p.g.actors() if a.get('hostile') and a['hp'] > 0]
    if not foes: return True
    p.nav.refresh_if_stale(); x, y = p.nav.pos(); S = p.nav.span
    import math
    cand = [((x + int(r * math.cos(k * math.pi / 8))) % S, (y + int(r * math.sin(k * math.pi / 8))) % S) for k in range(16)]
    far = lambda t: min(max(abs(t[0] - a['x']), abs(t[1] - a['y'])) for a in foes)
    for t in sorted(cand, key=far, reverse=True):
        if far(t) < 40 or p.nav.cost(*t) is None: continue
        if p.nav.route(x, y, {t}, limit=60000) is None: continue
        f0, s0 = getattr(p, 'flee', False), getattr(p, 'sneak', False); p.flee = True; p.sneak = False
        try:                                                           # wounds don't stop the walk, a foe in view does: it is fought
            for _ in range(8):                                         # there (walking on with it behind, the faster sextellegers caught
                p.walk(t[0], t[1], near=2); p.idle()                   # the trailing members one by one: three killed, 2026-12-15)
                if not p.g.state['foes']: break
                p.fight()
        except Exception as e: p.log('  retreat to %s: %s' % (t, e)); continue
        finally: p.flee, p.sneak = f0, s0
        p.log('  retreated to %s (foes %s)' % (p.nav.pos(), [(a['id'], a['x'], a['y']) for a in foes][:4]))
        return True
    p.log('  retreat: nowhere %d tiles off' % r); return False

def md_night(p, s=None):
    """on the surface from 17:00 to 6:59, sleep in the tent until 07:00 (md_rest.md §5): the night's cold wounds whoever
    wears under 10 of warmth, and from 22:00 everyone (§10a); once an hour at most. True when the walk was broken off"""
    s = s or p.g.state
    if s['L'] != 0 or getattr(p, 'camping', False) or s.get('foes'): return False
    h = s['min'] // 60
    if 7 <= h < 17 or getattr(p, 'night_tried', None) == (s['day'], h): return False
    p.night_tried = (s['day'], h); p.camping = True
    try: md_rest(p, 0, 'night', force=True)
    finally: p.camping = False
    return True

def stow_radium(p):
    """radium carried loose (a block 448, chips 449) poisons its carrier each minute (md_rest.md §11), and a poisoned
    sleeper loses hours x 2 hit points (§9): into the lead box (139), where it is harmless"""
    for o in (RCHIPS, RADIUM):
        for _ in range(3):
            if not [r for r in pack_rows(p, o) if not r.get('in', 0)]: break
            if not count(p, LEAD_BOX): p.log('  radium %d loose, no lead box' % o); return False
            together(p); p.idle()
            who = next(r.get('own', 1) for r in pack_rows(p, o) if not r.get('in', 0))
            box = next(r.get('own', 1) for r in pack_rows(p, LEAD_BOX))
            if box != who:                                             # (a container carried by another: `That container belongs to someone else!`)
                h = p.g.state['min'] // 60
                if p.g.state['L'] or not 7 <= h < 19: md_light(p); se.gather(p, r=1, turns=20); p.idle()   # (in the dark no one is here)
                se.give_one(p, LEAD_BOX, box, who); p.idle()
                if "isn't here" in p.g.state['msg'][-30:] and p.g.where(box):   # the leader beside the box's carrier: within 4, its tile seen
                    bx, by_, _ = p.g.where(box); x, y = p.nav.pos()
                    p.log('  lead box: %d at %s, the leader at %s' % (box, (bx, by_), (x, y)))
                    p.walk(bx, by_, adj=True); p.idle()
                    se.give_one(p, LEAD_BOX, box, who); p.idle()
            tongs = who == 1 and count(p, TONGS) and tongs_on(p)       # (bare hands: `OUCH. It is very hot.`, burnt and poisoned, md_use.md)
            try: ok = se.put_in(p, o, LEAD_BOX, 'the radium (%d) into the lead box' % o)
            finally:
                if tongs: tongs_on(p, False)
            if not ok: break
    return not any(r for o in (RCHIPS, RADIUM) for r in pack_rows(p, o) if not r.get('in', 0))

def camp_safe(p):
    """after a walk to a camp spot (nav.goto, which fights nothing): foes come into view are fought there, not walked
    among (Chsheket killed so on the way to a spot, 2026-12-15); True when none is left in view"""
    if not p.g.state['foes']: return True
    p.log('  rest: foes on the way to the spot: fought')
    p.fight()
    return not p.g.state['foes']

def md_rest(p, frac=0.5, why='hurt', force=False):
    """sleep in the folded tent (md_rest.md: MD has no R)est key; U)se the tent, refused with foes within 39 tiles or
    combat mode on); the tent comes out of the backpack first; the obelisks' dream answered (Player.rest_out).
    True if the party slept. Not again from inside itself: its retreat's walk fights, heals and would rest, which
    retreated again (rockworms in the Olympus mine that no blow reached: recursion, an hour lost, 2026-12-15)"""
    if getattr(p, 'resting', False): return False
    p.resting = True
    try: return _md_rest(p, frac, why, force)
    finally: p.resting = False

def mine_refused(p):
    """in the Olympus mine the tent is refused for good (foes shut in the rock count too, within 39 tiles), and a retreat
    only led a hurt party round it into the cave worms' nest (2026-12-23): someone badly hurt = Danger, and mine_try goes
    up to sleep on the island; else no rest, and on"""
    bad = [m['id'] for m in p.g.state['party'] if m['max'] and 0 < m['hp'] < m['max'] * 0.45]
    if bad and not getattr(p, 'flee', False): raise Danger('the tent refused in the mine, %s badly hurt' % bad)
    return False

def _md_rest(p, frac, why, force):
    st = p.g.state
    hurt = [m for m in st['party'] if m['max'] and m['hp'] < m['max'] * frac]
    if (not hurt and not force) or p.g.state['L'] < 0: return False
    hurt = hurt or st['party']
    if st['foes']:                                                     # a flight with foes in view loses the trailing members (the
        if getattr(p, 'fighting', False): return False                 # sextellegers, faster than the party: four killed so, 2026-12-14):
        p.fight(); st = p.g.state                                      # mid-fight the fight goes on; outside one they are fought first
    if st['foes'] and getattr(p, 'in_mine', False): return mine_refused(p)
    if st['foes'] and not retreat(p): return False                     # (every retreat re-arms the eggs it leaves, md_eggs.md §2); those
                                                                       # left (walked past, out of reach) are walked away from
    if not rows_of(p, TENT): p.log('  rest: no tent'); return False
    peace(p)
    if not rows_of(p, TENT, inside=0): take_out(p, TENT, 'the tent out of the backpack')
    stow_radium(p)
    t = 0
    for t in range(150):                                               # poison lifts 1 minute in 26 awake (md_rest.md §11); asleep a
        h = p.g.state['min'] // 60                                     # failed roll costs hours x 2 hit points (§9): wait it out first,
        if p.g.state['L'] == 0 and not 7 <= h < 18: break              # but not out in the night's cold (§10: none while resting)
        if not p.poisoned() or p.g.state['foes']: break
        p.key('space'); p.idle()
    if t: p.log('  rest: waited %d turns for the poison (%s)' % (t, p.poisoned()))
    hp0 = ' '.join('%d:%d/%d' % (m['id'], m['hp'], m['max']) for m in hurt)
    for _ in range(4):
        st = p.use_pack(TENT)
        p.log('  tent: %r' % (st and st['msg'][-80:]))
        if not st: p.idle(); return False
        tail = st['msg'][-60:]
        if 'in the way' in tail or 'not flat' in tail.lower() or 'level' in tail.lower():   # the tent's box (md_use.md §3m): a clear spot
            if not hasattr(p, 'tent_bad'): p.tent_bad = set()
            p.tent_bad.add(p.nav.pos())                                  # (not this one again: eight tries at two spots, freezing, 2026-12-15)
            p.idle(); spot = tent_spot(p)
            if not spot: p.log('  rest: no clear spot'); return False
            try: p.nav.goto(*spot, max_steps=300, on_step=lambda s: bool(s['foes']))
            except Exception as e: p.log('  rest: to %s: %s' % (spot, e)); return False
            if not camp_safe(p): return False
            p.log('  rest: to %s' % (spot,)); continue
        if 'too near to set up camp' in tail:                         # someone outside the party within 5 tiles (md_rest.md §2)
            p.idle(); spot = tent_spot(p, 24, alone=True)
            if not spot: p.log('  rest: no spot away from people'); return False
            try: p.nav.goto(*spot, max_steps=400, on_step=lambda s: bool(s['foes']))
            except Exception as e: p.log('  rest: to %s: %s' % (spot, e)); return False
            if not camp_safe(p): return False
            p.log('  rest: away from people, to %s' % (spot,)); continue
        if 'sleep anyway' in tail:                                    # a member poisoned (md_rest.md §3): sleep all the same
            st = p.key('y', 'sleep anyway'); tail = st['msg'][-60:]
        if 'foes are near' in tail:                                   # within 39 tiles, if not in view
            p.idle()
            if getattr(p, 'in_mine', False): return mine_refused(p)
            if retreat(p, 60): continue
            return False
        if 'solo mode' in tail:                                       # (a fetch or a fight left one member solo)
            p.idle(); st = p.key('0', 'party mode'); p.solo = 'Party' not in st['msg']
            if not p.solo: continue
        if 'Not while' in tail or "can't" in tail or 'No ' in tail: p.idle(); return False
        break
    else: return False
    m = st['msg']; m = m[m.rfind('Use-'):]                          # (md_rest.md §5: until sunrise or sunset; the hour's lines, such as
    j = m.rfind('Rest until')                                       # `freezing!`, may follow the question)
    if j >= 0 and not any(a in m[j:j + 32] for a in ('? Y', '? N', '?Y', '?N')): st = p.key('y', 'rest until')
    st = p.rest_out(); p.idle()
    p.log('  rested (%s): %s -> %s' % (why, hp0, ' '.join('%d:%d/%d' % (m['id'], m['hp'], m['max']) for m in p.g.state['party'])))
    if p.g.state['L']: md_light(p)                                  # below ground the rest's hours burn the lantern out (180 minutes a can):
    return True                                                     # lit again, or M)ove finds `nothing!` in the dark (cooter's crate, the ST run 2026-12-19)

def md_heal(p, frac=0.6, tries=8):
    """MD has no healing spell: Dr. Blood (18) heals the party at the capsule (`heal`: "You are now well."), so a
    hurt party on the surface within 120 tiles of him walks back; the number of heals (0: none to be had)"""
    hurt = [m for m in p.g.state['party'] if m['max'] and 0 < m['hp'] < m['max'] * frac]
    if not hurt or getattr(p, 'healing', False): return 0
    if getattr(p, 'fighting', False) and p.g.state['foes']: return 0  # mid-fight no walk to the doctor or away to camp: the flight lost
                                                                       # the members behind (2026-12-14); the fight goes on
    if close_foes(p, 2):                                # a foe striking: the fight goes on (outside a fight, one starts: a flight
        if getattr(p, 'fighting', False): return 0      # with it at the heels kills the trailing members)
        for _ in range(3):                              # one on the rear beyond the Avatar's reach (fight() sees 8 tiles round
            cf = close_foes(p, 2)                       # him): toward it until it is in reach, then the fight
            if not cf: break
            if not p.foes():
                x, y = p.nav.pos(); f = min(cf, key=lambda a: max(abs(a['x'] - x), abs(a['y'] - y)))
                try: p.nav.goto(f['x'], f['y'], near=1, max_steps=16, on_step=lambda s: bool(p.foes()))
                except NavError as e: p.log('  to the foe on the rear (%d,%d): %s' % (f['x'], f['y'], e))
            for a in cf: p.unhurt.pop(a['id'], None)    # (at the heels: fought, `walked past` before or not; the Avatar stood
            p.fight()                                   # among three such cave worms till he fell, 2026-12-23)
        if close_foes(p, 2): return 0
    b = next((a for a in p.g.actors() if a['id'] == BLOOD), None); x, y = p.nav.pos()
    if p.g.state['L'] != 0 or not b or max(abs(b['x'] - x), abs(b['y'] - y)) > 120:
        return 1 if md_rest(p, frac, 'no doctor near') else 0
    p.healing = True; fl, sn = getattr(p, 'flee', False), getattr(p, 'sneak', False)
    p.flee = p.sneak = True                             # a retreat: no stop to fight or for wounds on the way
    try:
        p.log('  to Dr. Blood: %s' % ' '.join('%d:%d/%d' % (m['id'], m['hp'], m['max']) for m in hurt))
        out = p.talk_to(BLOOD, ['heal'], 'Blood')
    except Exception as e: p.log('  to Dr. Blood: %s' % e); return 0
    finally: p.healing = False; p.flee, p.sneak = fl, sn
    p.log('  Blood: %r; party %s' % (out and out[-1][1][-60:], ' '.join('%d:%d/%d' % (m['id'], m['hp'], m['max']) for m in p.g.state['party'])))
    return 1 if out and all(m['hp'] >= m['max'] * frac for m in p.g.state['party'] if m['max']) else 0

KILLER, SPRAYER, ELEPHANT_GUN, DIBBS = 128, 129, 46, 4
SITE_AMMO = ((581, 634, CRATE, 58, 3), (587, 638, TRUNK, 57, None))    # (x, y, box, rounds, to whom): 90 shells to Nellie; 50 pistol rounds
                                                    # kept by the Avatar, the store supply() shares out (the revolvers')

def seg_site1893(p, kw):
    """the first expedition's capsule (md_walkthrough.md §1 site1893): the weed killer, the weed sprayer from its
    crate, the elephant gun; Lt. Dibbs joins"""
    arm(p)
    if not in_party(p, DIBBS):
        out = p.talk_to(DIBBS, ['join'], 'Dibbs', yes=True)
        p.log('  Dibbs: %r' % (out and out[-1][1][-100:]))
    porter_ = porter(p)                                 # the strongest back (380) carries the finds; the Avatar's spare tools to him
    for on in (PRYBAR, 96): give_to(p, on, porter_)
    if not count(p, KILLER) and take(p, 580, 634, KILLER): give_to(p, KILLER, porter_)
    if not count(p, SPRAYER):
        c = on_tile(p, 589, 641, CRATE)
        if c and c[0].get('fr') == 1: open_at(p, 589, 641, CRATE)
        if take(p, 589, 641, SPRAYER): give_to(p, SPRAYER, porter_)
    if count(p, LAMP_OIL) < 8 and any(o['obj'] == LAMP_OIL and (o['x'], o['y']) == (589, 641) for o in p.g.objects()[0]):
        if take(p, 589, 641, LAMP_OIL):                 # the same crate's cans of lamp oil: the lantern burns one a light, and the
            lh = next((r.get('own', 1) for r in p.g.objects()[1] if r['obj'] in (LANTERN, LIT_LANTERN)), None)   # pod's rusted cache door
            lh = lh if lh and lh != 1 else max((m for m in p.g.state['party'] if m['id'] != 1),            # needs one (the ST run,
                                               key=lambda m: (m.get('lim') or 0) - (m.get('wt') or 0), default={'id': 1})['id']   # 2026-12-19,
            if lh != 1: give_to(p, LAMP_OIL, lh)        # came there with none); to the lantern's holder (it burns from its pack), the Avatar's room kept for the gun
        p.log('  lamp oil: %d (%s)' % (count(p, LAMP_OIL), [(r.get('own', 1), r['qty']) for r in p.g.objects()[1] if r['obj'] == LAMP_OIL]))
    if not count(p, ELEPHANT_GUN) and take(p, 604, 634, ELEPHANT_GUN): give_to(p, ELEPHANT_GUN, porter_)
    for x, y, holder, a, who in SITE_AMMO:              # the expedition's pistol rounds, for the derringer and the revolvers, so the
        try:                                            # rifle's last (2026-12-21, the A1200: the party
            box = on_tile(p, x, y, holder)              # had fired all 100 rifle rounds before Syrtis and the Avatar died there
            if box and box[0].get('fr') == 2 and count(p, PRYBAR): tool_on(p, PRYBAR, x, y, 'pry the box at (%d,%d)' % (x, y))   # three times)
            box = on_tile(p, x, y, holder)
            if box and box[0].get('fr') == 1: open_at(p, x, y, holder)
            elif box and not any(o['obj'] == a and (o['x'], o['y']) == (x, y) for o in p.g.objects()[0]): search_at(p, x, y)
            while any(o['obj'] == a and (o['x'], o['y']) == (x, y) for o in p.g.objects()[0]):
                if not take(p, x, y, a): break
            if who and in_party(p, who) and count(p, a, 1): give_to(p, a, who)
        except NavError as e: p.log('  site1893 rounds at (%d,%d): %s' % (x, y, e))
    p.log('  rounds: %s' % [(r.get('own', 1), r['obj'], r['qty']) for r in p.g.objects()[1] if r['obj'] in (57, 58, 59, 60)])
    for on, what in ((KILLER, 'weed killer'), (SPRAYER, 'weed sprayer'), (ELEPHANT_GUN, 'elephant gun')):
        if not count(p, on): p.issue('route', 'site1893: no %s' % what)
    if not in_party(p, DIBBS): p.issue('route', 'site1893: Dibbs did not join')
    p.log('  carried: %s' % ' '.join('%d:%s/%s' % (m['id'], m.get('wt'), m.get('lim')) for m in p.g.state['party']))

JANE, BILL, PARKA, RUBBER_GLOVES = 27, 28, 23, 38
TRUNK_TP = (658, 566)                                   # the trading post's steamer trunk: rubber gloves, arctic parka, a wrench

def porter(p):
    """who carries the finds: Dibbs (380), else Spector"""
    return DIBBS if in_party(p, DIBBS) else 2

OXIUM, HOLE = 131, 257
OXIUM_HOLES = [(654, 565), (660, 562), (665, 564)]   # by the trading post: holes holding 9, 8 and 28 blobs (the new game's objects)

def search_at(p, x, y):
    """L)ook beside a container on the map: the search puts what it holds out onto its tile (md_look.md §3)"""
    p.walk(x, y, adj=True); px, py = p.nav.pos(); d = VDIR.get((x - px, y - py))
    if not d: return None
    st = p.act('l', d, 'search (%d,%d)' % (x, y)); p.log('  search (%d,%d): %r' % (x, y, st['msg'][-80:])); p.idle()
    return st

def share(p, obj_n, n, name):
    """each member carries n of obj_n of its own (the thin air: each breathes from its own pack, md_rest.md §10a),
    M)oved from whoever has the most"""
    for m in p.g.state['party']:
        who = m['id']
        if count(p, obj_n, who) >= n: continue
        rows = sorted((r for r in p.g.objects()[1] if r['obj'] == obj_n and r.get('own', 1) != who and not r.get('in', 0)
                       and (r['qty'] or 1) > n), key=lambda r: -(r['qty'] or 1))
        if not rows: p.log('  share %s: none to spare for %d' % (name, who)); return False
        p.idle(); p.key('m', 'move'); st = p.display_pick(rows[0])
        if st is None: p.idle(); continue
        if 'How many' in st['msg']: p.g.type(str(n))
        st = p.aim_at(who, 'to %d' % who); p.idle()
        p.log('  %s to %d: %r' % (name, who, st['msg'][-40:]))
    return True

def get_oxium(p, want=40, each=6):
    """the blobs of oxium in the holes by the trading post: searched out and taken, then shared (a blob an hour each
    while the thin air lasts, md_rest.md §11)"""
    for x, y in OXIUM_HOLES:
        if count(p, OXIUM) >= want: break
        if on_tile(p, x, y, DIRT): uncover(p, x, y)
        if on_tile(p, x, y, HOLE) and not on_tile(p, x, y, OXIUM): search_at(p, x, y)
        for _ in range(3):
            if not on_tile(p, x, y, OXIUM) or not take(p, x, y, OXIUM): break
    p.log('  oxium carried: %d' % count(p, OXIUM))
    if count(p, OXIUM) < len(p.g.state['party']): p.issue('route', 'tradingpost: only %d oxium' % count(p, OXIUM))
    share(p, OXIUM, each, 'oxium')

def seg_tradingpost(p, kw):
    """Arsia Mons (md_walkthrough.md §1 tradingpost): Calamity Jane and Buffalo Bill about Cooter; the rubber gloves
    (the power cable) and the arctic parka (the pole) from the steamer trunk"""
    arm(p)
    out = p.talk_to(BILL, ['coot', 'noct'], 'Buffalo Bill'); p.log('  Bill: %r' % (out and out[-1][1][-100:]))
    out = p.talk_to(JANE, ['coot'], 'Calamity Jane'); p.log('  Jane: %r' % (out and out[-1][1][-100:]))
    x, y = TRUNK_TP
    if not (count(p, RUBBER_GLOVES) and count(p, PARKA)):
        t = on_tile(p, x, y, TRUNK)
        if t and t[0].get('fr') == 1: open_at(p, x, y, TRUNK)
        for on in (RUBBER_GLOVES, PARKA):                   # what lay above the gloves was pushed aside: found where it went
            if count(p, on): continue
            spots = [(o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] == on and max(abs(o['x'] - x), abs(o['y'] - y)) <= 1]
            if take(p, *((x, y) if (x, y) in spots or not spots else spots[0]), on): give_to(p, on, porter(p))
    for on, what in ((RUBBER_GLOVES, 'rubber gloves'), (PARKA, 'arctic parka')):
        if not count(p, on): p.issue('route', 'tradingpost: no %s' % what)
    p.log('  carried: %s' % ' '.join('%d:%s/%s' % (m['id'], m.get('wt'), m.get('lim')) for m in p.g.state['party']))

STEP_LEVEL = (175, 163, 210, 178, 180, 197)    # the mine entrance and exit, the hole in the ice, the stairs, the chambers (md_levels.md §1)

def level_changes():
    """{(z, x, y)} of every tile a step onto changes the level (the new game's objects, build/objfind): kept off every
    walk unless one is the goal. Of the stairs' four tiles only those that move the party count (the arrival is on one)"""
    exe = os.path.join(ROOT, 'build', 'objfind')
    if not os.path.exists(exe): subprocess.run(['make', '-C', ROOT, 'objfind'], check=True, capture_output=True)
    out = subprocess.run([exe, REF] + [str(o) for o in STEP_LEVEL], check=True, capture_output=True, text=True).stdout
    tiles = set()
    for f in (l.split() for l in out.splitlines()):
        if len(f) < 8 or f[7] != '-1': continue
        on, fr, x, y, z = int(f[0]), int(f[1]), int(f[4]), int(f[5]), int(f[6])
        if on in (178, 180):                                    # the stairs move the party only from the tiles of parts p whose
            tiles |= {(z, x - (q & 1), y - (q >> 1)) for q in range(4) if fr - q in (0, 1)}   # frame - p is 0 or 1 (md_levels.md §1)
        else: tiles.add((z, x, y))
    return tiles

def go_level(p, x, y, lv, what, there=None):
    """walk onto the level change at (x,y), in party mode (md_levels.md §1): True when the party is on level lv (there:
    when that says so instead, for an alien chamber, which stays on the surface)"""
    done = there or (lambda: p.g.state['L'] == lv)
    if lv and not p.g.state['L']: md_light(p)                         # lit up top: in the dark below no one is `here` (se_here) to hand oil to
    tried = set()
    for k in range(4):
        if done(): break
        se.gather(p)
        p.nav.refresh_if_stale(); px, py = p.nav.pos()                 # to a tile beside it the route reaches (the level changes are kept
        side = [(x - dx, y - dy) for (dx, dy) in VDIR if p.nav.cost(x - dx, y - dy) is not None]   # off every route), then the step on
        side.sort(key=lambda t: max(abs(t[0] - px), abs(t[1] - py)))
        for t in side:
            if t in tried and len(tried) < len(side): continue          # (a side that did nothing: the next one)
            if max(abs(t[0] - px), abs(t[1] - py)) > 1 and p.nav.route(px, py, {t}) is None: continue
            tried.add(t)
            try:
                if (px, py) != t: p.walk(*t)
                p.idle(); se.gather(p); p.idle()
                if p.nav.pos() != t: p.walk(*t); p.idle()
                st = p.key(VDIR[(x - t[0], y - t[1])], what)
                if there: p.log('  %s: stepped from %s: %r at %s' % (what, t, st['msg'][-80:], p.nav.pos()))
                if 'party mode to enter' in st['msg'][-60:]:                 # (someone still alone: party mode, then this side again)
                    rejoin(p, what); tried.discard(t)
            except NavError as e: p.log('  %s: by %s: %s' % (what, t, e)); continue
            break
        else: p.log('  %s: no tile beside (%d,%d) is reached' % (what, x, y))
        p.idle()
    ok = done()
    p.log('  %s: L%d %s' % (what, p.g.state['L'], p.nav.pos()))
    if ok: p.nav.refresh()
    if ok and lv: md_light(p)                                       # below ground: unseen things can't be moved or fought
    return ok

TINDER, LANTERN, LIT_LANTERN, LAMP_OIL = 108, 117, 118, 124
TORCH, LIT_TORCH = 109, 110
COLONY_TORCHES = (706, 466)                              # a shut crate (86) in Olympus with three piles of 6 torches (mksave)

def md_light(p):
    """a lit lantern in someone's hand (md_use.md §3e rule 29: a lighter On an unlit light; the light goes into a free
    hand of its carrier, and the lantern burns 180 minutes on a can of lamp oil in that carrier's pack). The mines are
    dark: M)ove answers `nothing!` for a crate it cannot see. A member holding a two-handed gun has no hand free, so
    the lantern and a can of oil go to the next companion until one can hold it lit"""
    p.g.objects()
    if any(r['obj'] in (LIT_LANTERN, LIT_TORCH) for r in p.g.ready): return True
    for r in [r for r in p.g.ready if r['obj'] == LANTERN]:          # burnt out in a hand (117 again): taken off into the pack first
        p.idle()
        if p.g.state.get('inv') or p.g.state.get('pf'): p.key('f10', 'the display shut first')
        st = p.doll_pick(r['id'], r['slot'], md=True); p.log('  the spent lantern off %d: %r' % (r['id'], st and st['msg'][-40:])); p.idle()
        if p.g.state.get('pf'): p.key('f10', 'shut the display')
        p.g.objects()
    for o, what in ((LANTERN, 'the lantern out of its bag'), (TINDER, 'the tinder box out of its bag'), (LAMP_OIL, 'the oil out of its bag')): take_out(p, o, what)
    def owner(o):
        return next((r.get('own', 1) for r in p.g.objects()[1] if r['obj'] == o and not r.get('in', 0)), None)
    if owner(LANTERN) is None or owner(TINDER) is None: p.issue('route', 'no lantern or tinder box'); return False
    st = None; tried = []
    for who in [owner(LANTERN)] + [m['id'] for m in p.g.state['party'] if m['id'] != 1]:
        if who in tried: continue
        tried.append(who); src = owner(LANTERN)
        if src != who:
            se.give_one(p, LANTERN, src, who); p.idle()
            if owner(LANTERN) != who: continue
        oil = owner(LAMP_OIL)                                       # the oil burns from the holder's own pack: all of it there (a
        if oil is not None and oil != who and not count(p, LAMP_OIL, who):   # pack thing moves only between members `here`: seen, within 4)
            together(p); p.idle(); give_to(p, LAMP_OIL, who); p.idle()
            p.log('  oil to %d: %d there' % (who, count(p, LAMP_OIL, who)))
        p.log('  oil: %s, for %d' % ([(r.get('own', 1), r.get('in', 0), r['qty']) for r in p.g.objects()[1] if r['obj'] == LAMP_OIL], who))
        st = se.use_on_pack(p, TINDER, LANTERN, 'the tinder box On the lantern (held by %d)' % who); p.idle()
        if p.g.state.get('pf'): p.key('f10', 'shut the display')
        p.g.objects()
        if any(r['obj'] == LIT_LANTERN for r in p.g.ready) or not st or 'hands are full' not in st['msg']: break
    ok = any(r['obj'] == LIT_LANTERN for r in p.g.ready)
    p.log('  lantern: %r lit=%s (tried %s, oil %d)' % (st and st['msg'][-60:], ok, tried, count(p, LAMP_OIL)))
    if not ok and count(p, TORCH): ok = md_torch(p)
    if not ok: p.issue('route', 'no light below ground')
    return ok

def md_torch(p, first=None):
    """no oil for the lantern: a torch (rule 29 step 1: a new torch
    from the pile goes into a free hand of its carrier, so the pile goes first to a companion with a hand free); the
    tinder box On it (rule 29), since rule 28 (a torch used alone) asks the leader's own tinder box"""
    st = None
    take_out(p, TORCH, 'the torches out of their bag')               # (G)et put them into a bag in the pack)
    order = [m['id'] for m in p.g.state['party'] if m['id'] != 1] + [1]
    if first is not None: order = [first]
    for who in order:
        together(p); p.idle(); give_to(p, TORCH, who); p.idle()
        if not count(p, TORCH, who): continue
        st = se.use_on_pack(p, TINDER, TORCH, 'the tinder box On a torch (held by %d)' % who); p.idle()   # (rule 28 asks the leader's own tinder box)
        if p.g.state.get('pf'): p.key('f10', 'shut the display')
        p.g.objects()
        if any(r['obj'] == LIT_TORCH and (first is None or r['id'] == first) for r in p.g.ready) or not st or 'hands are full' not in st['msg']: break
    ok = any(r['obj'] == LIT_TORCH and (first is None or r['id'] == first) for r in p.g.ready)
    p.log('  torch: %r lit=%s' % (st and st['msg'][-60:], ok))
    return ok

COOTER, SHOVEL, DIRT, MAP, NOTE = 24, 66, 258, 150, 151
COPRATES_IN, COPRATES_OUT, COOTER_AT = (844, 602), (92, 242), (93, 202)   # the entrance q15 -> (92,241) L1, its exit q16 back
STASH = (800, 587)                                                      # a dirt pile on a hole holding the map 150

def uncover(p, x, y):
    """a hole under a dirt pile (Cooter's stash, the oxium holes): the shovel moves the pile off it (U)se On the pile
    To an empty tile beside the digger: rule 15, md_use.md §3ab), which searches the hole: its things come out"""
    refused = set()
    for _ in range(6):
        if not on_tile(p, x, y, DIRT): break
        st = tool_on(p, SHOVEL, x, y, 'the shovel on the dirt pile')
        if st and st.get('verb') == 'X':                                # "To -": a free tile beside the digger
            px, py = p.nav.pos(); objs = p.g.objects()[0]; aim = None
            for (dx, dy), d in VDIR.items():
                t = (px + dx, py + dy)
                if t != (x, y) and t not in refused and not any((o['x'], o['y']) == t for o in objs) and p.nav.cost(*t) is not None: aim = d; break
            if aim:
                st = p.at(aim, 'the pile to'); p.log('  the pile to %s: %r' % (aim, st['msg'][-80:]))
                if 'not possible' in st['msg'][-40:]:                   # (a cliff beside the stash, (800,589): the next tile, 2026-12-15)
                    refused.add(next((px + dx, py + dy) for (dx, dy), d in VDIR.items() if d == aim))
        p.idle()
        near = [(o['x'], o['y'], o.get('name')) for o in p.g.objects()[0] if abs(o['x'] - x) <= 2 and abs(o['y'] - y) <= 2]
        p.log('  after the shovel: at %s, near %s, people %s' % (p.nav.pos(), near,
              [(a['id'], a['x'], a['y']) for a in p.g.actors() if abs(a['x'] - x) <= 2 and abs(a['y'] - y) <= 2]))

def dig_stash(p):
    """Cooter's stash: uncovered, the map comes out and is taken (walked to first: the bot sees only the things in view)"""
    x, y = STASH; p.walk(x, y, adj=True); p.idle()
    p.log('  at the stash: %s, there %s' % (p.nav.pos(), [o.get('name') for o in p.g.objects()[0] if (o['x'], o['y']) == (x, y)]))
    uncover(p, x, y)
    if on_tile(p, x, y, HOLE) and not on_tile(p, x, y, MAP): search_at(p, x, y)
    for _ in range(3):
        if count(p, MAP) or not on_tile(p, x, y, MAP): break
        take(p, x, y, MAP)
    if not count(p, MAP): p.issue('route', 'cooter: no map from the stash at %s' % (STASH,))
    else: give_to(p, MAP, 1)

def cooter_way(p):
    """the one-tile way into Cooter's room (93,202 L1) is filled by a wooden crate (86) at (91,207) and a brass chest
    (83) at (91,206) (md_walkthrough.md cooter). M)ove reaches only what is beside the leader (md_move.md §3a), and
    the walls let nothing go sideways: the crate is pushed south twice, then the chest north into the room. The
    Avatar works alone (solo) so no follower steps where a thing must go; the ammonoids by the way are fought first"""
    def at(o, xy): return any(x['obj'] == o and (x['x'], x['y']) == xy for x in p.g.objects()[0])
    p.nav.refresh(); x, y = p.nav.pos()
    if p.nav.route(x, y, {(92, 203)}): return True                 # the room is open already
    for _ in range(6):                                              # the ammonoids hold the corridor: fought, then on
        try: p.walk(91, 209); p.idle()
        except NavError as e: p.log('  to the crate: %s' % e)
        if p.foes(): p.fight(); p.idle(); continue
        if p.nav.pos() == (91, 209): break
    if p.nav.pos() != (91, 209): p.issue('route', 'cooter: not below the crate: at %s' % (p.nav.pos(),)); return False
    md_light(p)                                                     # (in the dark M)ove answers `nothing!`)
    st = p.key('1', 'the Avatar alone'); p.log('  solo: %r' % st['msg'][-30:])
    steps = [('k', 'upright'), ('m', 'upleft', 'down'), ('m', 'left', 'down'), ('k', 'left'), ('k', 'up'),
             ('m', 'up', 'up'), ('k', 'up'), ('m', 'up', 'upright'), ('k', 'up')]
    for s_ in steps:
        if s_[0] == 'k': st = p.key(s_[1], 'step')
        else: p.act('m', s_[1], 'move'); st = p.key(s_[2], 'to')
        p.log('  %s: at %s %r' % ('/'.join(s_), p.nav.pos(), st['msg'][-40:])); p.idle()
    rejoin(p, 'the crate and chest moved')                          # (2026-12-23: refused, the others being too far back, and the way out
    ok = not at(86, (91, 207)) and not at(83, (91, 206))             # of the mine takes a whole party only)
    if not ok: p.issue('route', "cooter: the crate and chest still fill the way")
    return ok

def seg_cooter(p, kw):
    """the Coprates Chasma mine (md_walkthrough.md §1 cooter): Cooter (24) `rewa`, `map`, `stas`, `cach` (his stash is
    buried; event 5 sends him home); the ammonoids by the way are fought; then the stash dug up for the power plant's map"""
    arm(p)
    if p.g.state['L'] == 0 and not p.tough: md_rest(p, 0.9, 'before the trip')   # the way to the mine crosses the sextellegers' ground
    if p.g.state['L'] == 0 and not go_level(p, *COPRATES_IN, 1, 'into the Coprates mine'): p.issue('route', 'cooter: no way into the mine'); return
    cooter_way(p)
    w = p.g.where(COOTER); p.log('  Cooter at %s' % (w,))
    out = p.talk_to(COOTER, ['rewa', 'map', 'stas', 'cach'], 'Cooter')
    p.log('  Cooter: %r' % (out and [(k, r[-80:]) for k, r in out]))
    if not out: p.issue('route', 'cooter: never reached Cooter')
    if not go_level(p, *COPRATES_OUT, 0, 'out of the mine'): p.issue('route', 'cooter: no way out'); return
    dig_stash(p)

def seg_go(p, kw):
    """dev: walk toward MD_GO x,y (MD_STEPS steps at most), then list what is near and take a picture"""
    tx, ty = map(int, os.environ['MD_GO'].split(','))
    if os.environ.get('MD_IN') and p.g.state['L'] == 0: go_level(p, *COPRATES_IN, 1, 'into the Coprates mine')   # dev: start in the mine
    try: p.nav.goto(tx, ty, max_steps=int(os.environ.get('MD_STEPS', '400')))
    except Exception as e: p.log('  go: %s' % e)
    p.log('  go: at %s' % (p.nav.pos(),)); se.seg_objs(p, kw); p.g.shot('go.png')
    for k in filter(None, os.environ.get('MD_KEYS', '').split(';')):      # dev: keys after the walk, e.g. 'k:up;m:up:up'
        a = k.split(':')
        if a[0] == 'o': se.seg_objs(p, kw); continue
        if a[0] == 's': p.g.shot(a[1] + '.png'); continue                 # 's:name': a picture now
        if a[0] == 't': take_out(p, int(a[1]), 'obj %s out of its bag' % a[1]); continue   # 't:obj_n': out of its container
        if a[0] == 'w':                                                   # 'w:x,y': walk there
            try: p.walk(*map(int, a[1].split(',')))
            except Exception as e: p.log('  keys w: %s' % e)
            p.log('  keys %s: at %s' % (k, p.nav.pos())); continue
        if a[0] == 'c':                                                   # 'c:r': the pass map around (. open, # shut, @ here)
            r = int(a[1]); p.nav.refresh(); x0, y0 = p.nav.pos()
            for yy in range(y0 - r, y0 + r + 1):
                p.log('  pass %4d %s' % (yy, ''.join('@' if (xx, yy) == (x0, y0) else ('.' if p.nav.cost(xx, yy) is not None else '#')
                                                    for xx in range(x0 - r, x0 + r + 1))))
            p.log('  pass x from %d' % (x0 - r)); continue
        if a[0] == 'p':                                                   # 'p:obj_n:dir[:dir2]': U)se a carried thing On, To
            st = p.use_pack(int(a[1]))
            p.log('  keys p %s: %r verb %r' % (a[1], st and st['msg'][-60:], st and st.get('verb')))
            for i, d in enumerate(a[2:]):
                p.key(d, 'aim'); p.g.shot('go_u%d.png' % i); st = p.key('ret', 'pick')
                p.log('  keys p %s %s: at %s %r verb %r' % (a[1], d, p.nav.pos(), st['msg'][-60:], st.get('verb')))
            p.idle(); continue
        if a[0] == 'K':                                                   # 'K:key': a key in a conversation (no idle after)
            st = p.key(a[1], 'key'); p.log('  keys %s: ask=%s askc=%r conv %r' % (k, st.get('ask'), st.get('askc'), st.get('conv', '')[-160:])); continue
        if a[0] == 'k': st = p.key(a[1], 'key')
        else: st = p.act(a[0], a[1], 'act'); st = p.key(a[2], 'dir') if len(a) > 2 else st
        p.log('  keys %s: at %s %r' % (k, p.nav.pos(), st['msg'][-90:])); p.idle()
    if os.environ.get('MD_KEYS'): se.seg_objs(p, kw); p.g.shot('go2.png')

NATHANIEL, VOUCHER_Q = 54, 0

def voucher(p):
    """the carried voucher: Nathaniel's note 151 of quality 0 (his script's give; Cooter's notes are 151 too, q4/q5)"""
    return [r for r in p.g.objects()[1] if r['obj'] == NOTE and r.get('q', 0) == VOUCHER_Q]

def seg_voucher(p, kw):
    """Olympus Mons' gate (md_walkthrough.md §1 voucher): Nathaniel (54) lets in only those 'known' to the town;
    'proo' and he gives the note 151 (quality 0) for the three explorers at Syrtis to sign (Sherman 5, Duprey 25,
    Yellin 26: each sets its own talk flag 0x08, which his check reads). The give needs a free pack slot"""
    arm(p)
    if not voucher(p):
        out = p.talk_to(NATHANIEL, ['proo'], 'Nathaniel'); p.log('  Nathaniel: %r' % (out and out[-1][1][-140:]))
    if not voucher(p): p.issue('route', 'voucher: no note from Nathaniel')
    else: p.log('  the voucher: %s' % voucher(p)[0])

GATE, GATE_OPEN = 181, (706, 499)         # Olympus' gate: event 6 moves the one at (707,499) here, frame 3 (converse.md)
TALK_ROUND = ((51, 'Segal', ['name', 'job', 'righ', 'Marc', 'Hell', 'cana', 'iron', 'ore', 'Elys']),
              (57, 'Edison', ['name', 'job', 'powe', 'towe', 'lens']),
              (55, 'Curie', ['name', 'job', 'rese', 'radi', 'prot', 'worm', 'mine']),
              (59, 'Legrande', ['name', 'job', 'brot', 'jean', 'mine']),
              (53, 'Trippet', ['name', 'job', 'cana', 'barg', 'fix']),
              (56, 'Roosevelt', ['name', 'job', 'caps', 'expe', 'sabo', 'powe']),
              (61, 'Peary', ['name', 'job', 'powe', 'buil', 'expl', 'ice', 'lens']),
              (62, 'Bernhardt', ['name', 'job']),
              (52, 'Hearst', ['name']))

def seg_olympus(p, kw):
    """Olympus Mons (md_walkthrough.md §1 olympus): Nathaniel (54) asks for the signed note (Y/N: Y), checks the three
    signatures and opens the gate (event 6); then the talk round (Segal, Edison, Curie, Legrande, Trippet, ...)"""
    arm(p)
    gate = lambda: [o for o in p.g.objects()[0] if o['obj'] == GATE and (o['x'], o['y']) == GATE_OPEN and o['fr'] == 3]
    def guard(why):                                                 # creatures walked past follow the party, and any good person
        for _ in range(3):                                          # is their foe (md_ai.md §2): Nathaniel's or Legrande's death
            if not p.foes(): break                                  # turns Olympus on the party (md_combat.md §3j)
            p.log('  %s: foes %s' % (why, [(a['id'], a['x'], a['y']) for a in p.foes()])); p.fight(); p.idle()
    p.walk(*GATE_OPEN, near=4); p.idle(); guard('at the gate')
    if not gate():
        morning(p, 'olympus by day')                                # (at night he is off his post)
        guard('at the gate by day')
        for _ in range(2):
            out = p.talk_to(NATHANIEL, ['bye'], 'Nathaniel', yes=True)
            p.log('  Nathaniel: %s' % [(k, t[-240:]) for k, t in (out or [])])
            p.idle()
            if gate() or not out or 'cannot admit you' not in ' '.join(t for _, t in out): break
            out = p.talk_to(NATHANIEL, ['proo'], 'Nathaniel')       # met, but he never gave the note (flag 3): ask again
            p.log('  Nathaniel again: %r' % (out and out[-1][1][-140:]))
    if not gate(): p.issue('route', 'olympus: the gate is shut (%s)' % [(o['obj'], o['fr'], o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] == GATE]); return
    def watch(when):                                                # Legrande's flag 0x02: actor 54 or 59 died, Olympus turns on
        f = p.g.flags().get(59, (0, 0))[0]                          # the party (md_combat.md §6 the story)
        who = {a['id']: (a['hp'], a['x'], a['y']) for a in p.g.actors() if a['id'] in (54, 59)}
        if f & 0x02 or os.environ.get('MD_WATCH'): p.log('  %s: Legrande flags 0x%02x, 54/59 %s, msg %r' % (when, f, who, p.g.state['msg'][-120:]))
    watch('after Nathaniel')
    p.nav.refresh()                                                 # (the pass map still had the gate shut)
    watch('after the refresh')
    p.log('  the gate is open; the voucher kept: %s' % (not voucher(p)))
    guard('inside the gate')
    for who, name, words in TALK_ROUND:
        guard('before %s' % name)
        out = p.talk_to(who, words + ['bye'], name)
        p.log('  %s: %s' % (name, [(k, t[-100:]) for k, t in (out or [])]))
        watch('after %s' % name)

YELLIN, SHERMAN, DUPREY = 26, 5, 25
WRENCH, DRILL, DRILL_CART, DRILL_HEAD, CAVE_IN = 135, 440, 439, 441, 213
SYRTIS = (199, 468)                     # outside the Syrtis Major mine: Yellin by the shack, the drill (194,470) and cart (194,468)
SYRTIS_EXIT = (195, 113)                # the mine's way up (163, level 1) to (203,466)

def asleep(p, aid):
    a = p.actor(aid)
    return bool(a) and (bool(a.get('sl')) or a.get('wt') in (0x07, 0x91))   # (MD's sleep: no answer, converse.md "Talking in MD" 5)

def wake_up(p, why, aid=None):
    """someone asleep (no response to T)alk): the night rested away (the tent, md_rest), then turns until aid is awake
    (or 08:05)"""
    h = p.g.state['min'] // 60
    if h >= 20 or h < 6: md_rest(p, 1.0, why + ': the night', force=True)
    for i in range(2000):                                               # (400 turns ended at 04:50, 2026-12-16)
        if aid is not None and i % 10 == 0 and not asleep(p, aid): break
        if aid is None and 8 * 60 + 5 <= p.g.state['min'] < 20 * 60: break
        if p.g.state.get('foes'): p.fight()
        p.key('space', why + ': waiting for the morning')
    p.idle()

def fresh_day(p, why, by=12):
    """a long surface walk starts in the morning: after `by` o'clock, turns pass to 17:00 and the tent is pitched for
    the night (morning); the cold and the dark (cacti unseen till beside them) are the night's"""
    if p.g.state['L'] != 0 or getattr(p, 'tough', False): return
    h = p.g.state['min'] // 60
    if 7 <= h < by: return
    for _ in range(400):
        h = p.g.state['min'] // 60
        if h >= 17 or h < 7 or p.g.state['foes']: break
        p.key('space', 'wait for the evening')
    h = p.g.state['min'] // 60
    if h >= 17 or h < 6: md_rest(p, 1.01, why + ': the night', force=True)   # ('Rest until sunrise?' from 17:00, md_rest.md §5)
    morning(p, why + ': a fresh day')

def morning(p, why):
    """rest in the tent until sunrise when it is night (md_rest.md: 'Rest until sunrise?' before 7 or after 16), then
    pass turns to 08:00, when the day's people are about"""
    for k in range(4):
        h = p.g.state['min'] // 60
        if 8 <= h < 18: break
        if h >= 17 or h < 6: md_rest(p, 1.01, why, force=True)
        for _ in range(120):
            if 8 <= p.g.state['min'] // 60 < 18: break
            h = p.g.state['min'] // 60
            if h >= 17 or h < 6: break                                # still night: the tent again
            p.key('space', 'wait for the morning')
    p.log('  %s: %02d:%02d' % (why, p.g.state['min'] // 60, p.g.state['min'] % 60))

def seg_syrtis(p, kw):
    """Syrtis Major (md_walkthrough.md §1 syrtis): Yellin outside, his friends behind a cave-in in the mine. The drill
    (440) out of its crate onto the drill cart (439), the wrench On it makes the drill's head (441: md_use.md §3w);
    pushed straight (md_vehicles.md §1b, §2) onto the tile north of the mine entrance it goes down with the party
    (md_levels.md §4), and in the mine it is pushed north up the track to the cave-in (213), which it drills away
    (rule 39, md_use.md §3ai) a piece at a time. Sherman and Duprey, freed, and Yellin sign the voucher"""
    arm(p)
    if p.g.state['L'] == 0 and not drill_at(p):                     # (a restored game may be in the mine already)
        p.walk(*SYRTIS); p.idle()
        if p.foes(): p.fight(); p.idle()
        morning(p, 'syrtis at dawn')
        out = p.talk_to(YELLIN, ['cave', 'mine', 'dril', 'tool'], 'Yellin'); p.log('  Yellin: %s' % [(k, t[-90:]) for k, t in (out or [])])
    if p.g.state['L'] == 0 and not drill_down(p): return
    if not drill_through(p): return
    p.nav.refresh()                                                 # (the cave in is gone: the route map is stale)
    for who, name in ((SHERMAN, 'Sherman'), (DUPREY, 'Duprey')):
        if p.g.state['L'] != 1: break
        out = p.talk_to(who, ['name', 'sign'], name); p.log('  %s: %s' % (name, [(k, t[-90:]) for k, t in (out or [])]))
    p.log('  party: %s' % [m['id'] for m in p.g.state['party']])
    if p.g.state['L'] == 1 and not go_level(p, *SYRTIS_EXIT, 0, 'up out of the mine'): p.issue('route', 'syrtis: not out of the mine'); return
    out = p.talk_to(YELLIN, ['sign'], 'Yellin'); p.log('  Yellin: %s' % [(k, t[-120:]) for k, t in (out or [])])
    v = voucher(p); p.log('  the voucher: %s' % v)

CAVE_COL = 188                          # the cave-in tunnel (x 187-189) north of the crossing (188,99) on level 1
CAVE_TOP = 81                           # the cave-in fills y 82-86; Sherman (187,77) and Duprey (189,78) beyond

def drill_through(p):
    """the drill's head pushed from (195,111) north to the hall (y 98), west to the cave-in tunnel (x 188) and north
    up it; a step refused means a cave in (213) in front: U)se the head (rule 39, md_use.md §3ai) drills it away"""
    def step(d):
        st = p.key(d, 'push'); p.log('  step %s: at %s, the drill %s %r' % (d, p.nav.pos(), drill_at(p), st['msg'][-50:])); return st
    d = drill_at(p)
    if not d: p.issue('route', 'syrtis: no drill in the mine'); return False
    if d[0] == 195:
        p.walk(195, d[1] + 1); p.idle()
        while drill_at(p) and drill_at(p)[1] > 98:
            y0 = drill_at(p)[1]; step('up')
            if drill_at(p)[1] == y0: p.issue('route', 'syrtis: the drill stuck at %s' % (drill_at(p),)); return False
        p.walk(196, 99); p.walk(196, 98); p.idle()
        while drill_at(p) and drill_at(p)[0] > CAVE_COL:
            x0 = drill_at(p)[0]; step('left')
            if drill_at(p)[0] == x0: p.issue('route', 'syrtis: the drill stuck at %s' % (drill_at(p),)); return False
    d = drill_at(p)
    if d[0] != CAVE_COL: p.issue('route', 'syrtis: the drill not in the cave-in tunnel: %s' % (d,)); return False
    if p.nav.pos() == (CAVE_COL + 1, d[1]):                          # just pushed it west: round it by hand (a walk
        p.key('down', 'round the drill'); p.key('left', 'below it')  # would push it on)
    elif p.nav.pos() != (CAVE_COL, d[1] + 1): p.walk(CAVE_COL, d[1] + 1); p.idle()
    reach = lambda d: {(d[0] + i, d[1] - 1 + j) for i in (0, 1) for j in (0, 1)}   # a cave in is 2x2: its parts reach west and north
    ahead = lambda d: [o for o in p.g.objects()[0] if o['obj'] == CAVE_IN and (o['x'], o['y']) in reach(d)]
    for _ in range(40):
        d = drill_at(p)
        if d[1] <= CAVE_TOP: break
        step('up')
        if drill_at(p) != d: continue
        if not ahead(d): p.issue('route', 'syrtis: the drill stuck at %s' % (d,)); return False
        st = p.act('u', 'up', 'the drill'); p.log('  drill at %s: %r' % (d, st['msg'][-60:])); p.idle()
    p.log('  the cave-in: %s left' % sorted((o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] == CAVE_IN))
    return drill_at(p)[1] <= CAVE_TOP

def drill_at(p):
    """(x, y, frame) of the drill's head in view, or None"""
    d = [o for o in p.g.objects()[0] if o['obj'] == DRILL_HEAD]
    return (d[0]['x'], d[0]['y'], d[0]['fr']) if d else None

ODIR = {(1, 0): 'right', (-1, 0): 'left', (0, 1): 'down', (0, -1): 'up'}

def drill_to(p, goal, tries=40):
    """M)ove the drill's head (441) a tile at a time to goal, by a path round the people standing about (md_move.md:
    M)ove takes a thing beside the mover one tile in any direction; md_vehicles.md §1c says where the head may stand):
    the path is planned over the tiles a person may walk on, and a tile the head is refused is kept out of the next
    plan"""
    bad = set()
    for _ in range(tries):
        d = drill_at(p)
        if not d or d[:2] == goal: return d
        people = {(a['x'], a['y']) for a in p.g.actors()} | {p.nav.pos()}
        ok = lambda t: t == goal or (t not in bad and t not in people and p.nav.cost(*t) is not None)
        prev = {d[:2]: None}; q = [d[:2]]
        while q and goal not in prev:
            c = q.pop(0)
            for v in ODIR:
                t = (c[0] + v[0], c[1] + v[1])
                if t not in prev and abs(t[0] - goal[0]) + abs(t[1] - goal[1]) <= 16 and ok(t): prev[t] = c; q.append(t)
        if goal not in prev: p.log('  drill to %s: no way from %s (refused %s)' % (goal, d[:2], sorted(bad))); return d
        t = goal
        while prev[t] != d[:2]: t = prev[t]
        v = (t[0] - d[0], t[1] - d[1]); px, py = p.nav.pos()
        spots = [(d[0] + a, d[1] + b) for (a, b) in VDIR if (d[0] + a, d[1] + b) not in (t,) and (d[0] + a, d[1] + b) not in people | {(px, py)}]
        spots = [s_ for s_ in spots if p.nav.cost(*s_) is not None]
        if max(abs(px - d[0]), abs(py - d[1])) != 1 or (px, py) == t:
            spots.sort(key=lambda s_: max(abs(s_[0] - px), abs(s_[1] - py)))
            for s_ in spots:
                try: p.walk(*s_); break
                except NavError: continue
            p.idle(); px, py = p.nav.pos()
        if (d[0] - px, d[1] - py) not in VDIR: p.log('  drill: not beside it (%d,%d), it at %s' % (px, py, d[:2])); bad.add(t); continue
        st = p.act('m', VDIR[(d[0] - px, d[1] - py)], 'the drill'); st = p.key(ODIR[v], 'to'); p.idle()
        d1 = drill_at(p)
        p.log('  drill %s -> %s: %s %r' % (d[:2], ODIR[v], d1 and d1[:2], st['msg'][-40:]))
        if not d1 or d1[:2] == d[:2]: bad.add(t)
    return drill_at(p)

def drill_down(p):
    """the drill built and taken into the Syrtis mine (md_use.md §3a, §3w; md_vehicles.md §1c, §2; md_levels.md §4):
    the party waits off the way while the Avatar alone takes the oil off the drill's crate (194,470), opens it (the
    drill comes out), moves the drill north onto the cart (194,468) and turns the wrench on it. The head is moved
    out of the shack (its door is (198,469)) with M)ove, walked east to the track and north up it; in party mode
    the last step north onto the entrance (203,465) pushes it onto (203,464) and takes it down to (195,111)"""
    def act(v, d, d2=None, what=''):
        st = p.act(v, d, what or v); st = p.key(d2, 'to') if d2 else st
        p.log('  %s %s%s: at %s %r' % (v, d, (' ' + d2) if d2 else '', p.nav.pos(), st['msg'][-60:])); p.idle(); return st
    def step(d):
        d0 = drill_at(p); st = p.key(d, 'push'); d1 = drill_at(p)
        p.log('  step %s: at %s, the drill %s %r' % (d, p.nav.pos(), d1, st['msg'][-40:]))
        for w in range(12):
            if not (d0 and d1 and d0[:2] == d1[:2]): break                # refused: what stands where it would go
            dx, dy = {'right': (1, 0), 'left': (-1, 0), 'up': (0, -1), 'down': (0, 1)}[d]; t = (d0[0] + dx, d0[1] + dy)
            who = [(a['id'], a.get('obj'), a['hp']) for a in p.g.actors() if (a['x'], a['y']) == t]
            if w == 0: p.log('    ahead %s: things %s, people %s' % (t, [(o['obj'], o['fr'], o.get('name', '')) for o in p.g.objects()[0] if (o['x'], o['y']) == t], who))
            if not who: break                                       # (a person walks on: Yellin about his post; wait a turn)
            p.key('space', 'wait for %s to step aside' % (who,)); st = p.key(d, 'push'); d1 = drill_at(p)
            if d1 and d1[:2] != d0[:2]: p.log('  step %s after %d waits: at %s, the drill %s' % (d, w + 1, p.nav.pos(), d1))
        return st
    p.walk(207, 472); p.idle()
    if not se.gather(p): se.fetch(p, p.walk)                         # all by the door first: the hole wants party mode, and one left 16
    p.key('1', 'the Avatar alone'); p.walk(195, 469); p.idle()          # tiles back made it 'Not everyone is here.' (2026-12-15)
    if not drill_at(p):
        pile = lambda: [o['obj'] for o in p.g.objects()[0] if (o['x'], o['y']) == (194, 470)]
        for _ in range(3):
            if not pile() or pile()[-1] in (284, DRILL): break
            act('g', 'downleft', what='take what lies on the crate')
        if DRILL not in pile() and not any(o['obj'] == DRILL for o in p.g.objects()[0]): act('u', 'downleft', what='open the crate')
        act('m', 'downleft', 'up', 'the drill north'); act('m', 'left', 'up', 'the drill onto the cart')
        take_out(p, WRENCH, 'the wrench out of its bag')
        st = tool_on(p, WRENCH, 194, 468, 'the wrench on the drill')
        if not drill_at(p): p.issue('route', 'syrtis: no drill head (%r)' % (st and st['msg'][-60:])); return False
    for o, xy in ((273, (196, 468)), (327, (197, 468))):             # the hammer and the pick lie on its way out: taken
        if on_tile(p, *xy, o): take(p, *xy, o)
    p.walk(195, 469); p.idle()
    act('m', 'upleft', 'right'); act('m', 'up', 'right'); p.key('right', 'beside it'); act('m', 'up', 'right'); act('m', 'upright', 'down')
    drill_to(p, (203, 467))                                         # out of the door, round whoever stands about (Yellin at his post)
    d = drill_at(p)
    if d and d[:2] == (203, 467):
        p.walk(203, 468); p.idle()
        st = p.key('0', 'party mode'); p.log('  party: %r' % st['msg'][-30:])
        if 'Not everyone' in st['msg']:                                 # one wandered off meanwhile: fetched (each alone to beside the
            se.fetch(p, p.walk, r=6); p.walk(203, 468); p.idle()       # Avatar), then back south of the drill
            st = p.key('0', 'party mode'); p.log('  party: %r' % st['msg'][-30:])
        for _ in range(3):
            if p.g.state['L'] == 1: break
            step('up')
    d = drill_at(p); ok = p.g.state['L'] == 1 and d and d[:2] == (195, 111)
    if not ok: p.issue('route', 'syrtis: the drill did not go down: L%d at %s, the drill %s' % (p.g.state['L'], p.nav.pos(), d))
    return ok

# ---- the power plant (md_walkthrough.md §1 power; md_power.md) ------------------------------------
PLANT_DOWN, PLANT_UP = (952, 451), (11, 96)            # the plant's west stairs (180 q19 at (952,452) -> (10,96) L5; up by the 178 at (11,97)):
TOWERS_DOWN, TOWERS_UP = (989, 476), (93, 176)         # the upper row of the stairs' four tiles moves the party (md_levels.md §1); the east
                                                       # stairs, by the towers (180 q21 at (989,477) / 178 q22 at (93,177))
TORN_BELT, BELT, ROLLERS, FURNACE, COAL_PILE, SPOOL, TOWER_TOP, PLIERS = 143, 144, 192, 233, 444, 199, 201, 53
TRIPPET, COKER, STOKER = 53, 112, 113
TORN_AT, ROLLER_AT, SPOOL_AT, BELT_MIDDLE = (38, 99), (30, 99), (78, 97), (45, 97)
FURNACES = ((58, 88), (60, 88), (62, 88), (64, 88))
OXIUM_BINS = ((74, 89), (77, 89), (74, 92))             # the oxium vault east of Stoker's chamber (rule 50)
TOWER_TOPS = ((982, 476), (994, 476), (982, 472))       # tower top (201) tiles with no cable on them, by the plant's east stairs

def walk_to(p, x, y, what, **kw):
    """p.walk, and when there is no route, the nearest tile the party can reach is told (and an issue): True if it got there"""
    near = 1 if kw.get('adj') else kw.get('near', 0)
    try:
        for _ in range(4):                                             # a walk broken off (foes came into view: MD's cacti, one
            p.walk(x, y, **kw); p.idle()                               # after another) is taken up again from where it stopped
            if cheb(p.nav.pos(), (x, y)) <= near + 1 or p.g.state['L'] != kw.get('L', p.g.state['L']): return True
            p.log('  %s: stopped at %s, %d off: on again' % (what, p.nav.pos(), cheb(p.nav.pos(), (x, y))))
        return cheb(p.nav.pos(), (x, y)) <= near + 1
    except NavError as e: p.issue('route', '%s: %s; %s' % (what, e, reach_report(p, x, y))); return False

def reach_png(p):
    """(dev) MD_PNG=file: the level as the nav sees it, reached from the party with its diagonals: green reached, grey
    open but not reached, black shut, red doors, blue level changes, yellow the party"""
    from PIL import Image
    from nav import DIRV, DBIT
    S = p.nav.span; sx, sy = p.nav.pos(); seen = {(sx, sy)}; q = [(sx, sy)]
    dirs = list(DIRV.values()) + (list(DBIT) if p.nav.diag else [])
    for cx, cy in q:
        for dx, dy in dirs:
            n = ((cx + dx) % S, (cy + dy) % S)
            if n not in seen and p.nav.cost(*n) is not None and p.nav.step_ok(cx, cy, n[0], n[1]): seen.add(n); q.append(n)
    im = Image.new('RGB', (S, S)); px = im.load(); lv = p.nav.level
    for y in range(S):
        for x in range(S):
            v = p.nav.pm[y * S + x]
            px[x, y] = (40, 200, 40) if (x, y) in seen else (150, 150, 150) if v & 1 else (0, 0, 0)
    for (x, y) in p.nav.doors: px[x, y] = (230, 30, 30)
    for (z, x, y) in p.nav.avoid:
        if z == lv and x < S and y < S: px[x, y] = (40, 80, 255)
    px[sx, sy] = (255, 255, 0)
    im.save(os.environ.get('MD_PNG', '/var/tmp/claude-1000/md_reach.png')); p.log('  reach png: %d tiles reached' % len(seen))

def dev_tp(p):
    """(dev) MD_TP='x,y': step onto the dream teleporter at (x,y), then the reach picture where it lands (MD_PNG)"""
    x, y = (int(v) for v in os.environ.get('MD_TP', '').split(','))
    p.log('  shot before: %s' % p.g.shot('tp_before.png'))
    p.nav.diag = 20; p.walk(x, y); p.idle(); p.nav.refresh()
    p.log('  shot after: %s' % p.g.shot('tp_after.png'))
    p.log('  through (%d,%d): L%d %s; msg %r' % (x, y, p.g.state['L'], p.nav.pos(), p.g.state['msg'][-120:]))
    reach_png(p)

def dev_stack(p):
    """(dev) MD_AT='x,y': the objects there in the dump's order, then again after a save and a restore"""
    x, y = (int(v) for v in os.environ.get('MD_AT', '').split(','))
    pile = lambda: [(o['obj'], o['fr'], o.get('q')) for o in p.g.objects()[0] if (o['x'], o['y']) == (x, y)]
    p.log('  at (%d,%d): %s' % (x, y, pile()))
    on = int(os.environ.get('MD_OBJ', '0'))
    if on:
        p.log('  %d on the map: %s' % (on, [(o['x'], o['y'], o['fr'], o.get('qty'), o.get('q')) for o in p.g.objects()[0] if o['obj'] == on]))
        p.log('  %d carried: %s' % (on, [(r.get('own'), r.get('in'), r.get('qty'), r.get('q')) for r in p.g.objects()[1] if r['obj'] == on]))

def dev_steps(p):
    """(dev) MD_STEPS='x,y:key,key,...': walk to (x,y), then each key, logging where the Avatar stands and the line"""
    at, keys = os.environ.get('MD_STEPS', '').split(':')
    x, y = (int(v) for v in at.split(','))
    if p.nav.pos() != (x, y): p.walk(x, y); p.idle()
    p.log('  at %s' % (p.nav.pos(),))
    for k in keys.split(','):
        st = p.key(k, k); p.log('  %s: at %s %r; objects here %s' % (k, p.nav.pos(), st['msg'][-50:],
              [(o['obj'], o['fr']) for o in p.g.objects()[0] if (o['x'], o['y']) == p.nav.pos()]))

def door_test(p):
    """(dev) the vault's south door (76,100): come up to it, pass a turn, step on"""
    at = lambda: [(o['obj'], o['fr'], o.get('q')) for o in p.g.objects()[0] if (o['x'], o['y']) == (76, 100)]
    p.walk(76, 102); p.idle(); p.log('  at %s: door %s, 115 %s' % (p.nav.pos(), at(), p.g.flags().get(115)))
    st = p.key('up', 'to beside the door'); p.log('  at %s: door %s msg %r' % (p.nav.pos(), at(), st['msg'][-40:]))
    st = p.key('space', 'a turn'); p.log('  at %s: door %s msg %r' % (p.nav.pos(), at(), st['msg'][-40:]))
    st = p.key('up', 'onto the door'); p.log('  at %s: door %s msg %r' % (p.nav.pos(), at(), st['msg'][-40:]))
    st = p.key('up', 'through'); p.log('  at %s: door %s msg %r' % (p.nav.pos(), at(), st['msg'][-40:]))

def area_map(p, x0, y0, x1, y1):
    """(dev) the nav's view of an area: # shut, D a door object, @ the party, A an actor, o a thing, . open; reached tiles lower case"""
    from nav import DIRV
    sx, sy = p.nav.pos(); seen = {(sx, sy)}; q = [(sx, sy)]; S = p.nav.span
    for cx, cy in q:
        if len(q) > 20000: break
        for dx, dy in DIRV.values():
            n = ((cx + dx) % S, (cy + dy) % S)
            if n not in seen and p.nav.cost(*n) is not None and p.nav.step_ok(cx, cy, *n): seen.add(n); q.append(n)
    objs = {}
    for o in p.g.objects()[0]: objs.setdefault((o['x'], o['y']), []).append(o['obj'])
    acts = {(a['x'], a['y']) for a in p.g.actors()}
    rows = []
    for yy in range(y0, y1 + 1):
        r = ''
        for xx in range(x0, x1 + 1):
            t = (xx, yy); ob = objs.get(t, [])
            c = '@' if t == (sx, sy) else 'A' if t in acts else 'D' if any(o in (179, 227, 152, 222, 421) for o in ob) else '#' if p.nav.cost(*t) is None else 'o' if ob else '.'
            r += c if t not in seen or c in '@AD#' else ('r' if c == '.' else c.lower())
        rows.append('%3d %s' % (yy, r))
    p.log('  area %d-%d x %d-%d (. open, r reached, # shut, D door, A actor, o thing):\n%s' % (x0, x1, y0, y1, '\n'.join(rows)))
    if os.environ.get('MD_PM'): p.log('  pm: %s' % [(t, p.nav.pm[t[1] * p.nav.span + t[0]], p.nav.cost(*t), (p.nav.level,) + t in p.nav.avoid) for t in (tuple(int(v) for v in q.split(',')) for q in os.environ['MD_PM'].split(';'))])
    if os.environ.get('MD_ROUTE'):
        p.nav.diag = 20; px, py = p.nav.pos()
        for q in os.environ['MD_ROUTE'].split(';'):
            t = tuple(int(v) for v in q.split(',')); r = p.nav.route(px, py, {t})
            p.log('  route to %s: %s' % (t, r and (len(r), r[:6])))
    p.log('  the nav\'s doors there: %s' % sorted((t, fr, p.nav.cost(*t), p.nav.pm[t[1] * p.nav.span + t[0]]) for t, fr in p.nav.doors.items() if x0 <= t[0] <= x1 and y0 <= t[1] <= y1))
    for t, ob in sorted(objs.items()):
        if x0 <= t[0] <= x1 and y0 <= t[1] <= y1 and any(o in (179, 227, 434, 226) for o in ob):
            p.log('  door at %s: %s' % (t, [(o['obj'], o['fr'], o.get('q')) for o in p.g.objects()[0] if (o['x'], o['y']) == t]))

def reach_report(p, x, y):
    """(no route) how many tiles the party reaches, the one nearest (x,y), and the things about it"""
    from nav import DIRV
    sx, sy = p.nav.pos(); seen = {(sx, sy)}; q = [(sx, sy)]; S = p.nav.span
    for cx, cy in q:
        if len(q) > 20000: break
        for dx, dy in DIRV.values():
            n = ((cx + dx) % S, (cy + dy) % S)
            if n not in seen and p.nav.cost(*n) is not None and p.nav.step_ok(cx, cy, *n): seen.add(n); q.append(n)
    b = min(seen, key=lambda t: abs(t[0] - x) + abs(t[1] - y))
    objs = [(o['obj'], o['fr'], o['x'], o['y']) for o in p.g.objects()[0] if abs(o['x'] - b[0]) <= 2 and abs(o['y'] - b[1]) <= 2]
    return '%d tiles reached, the nearest %s, things there %s' % (len(seen), b, objs)

def flag(p, a, b):
    """talk flag bits b (flags 0-7) of actor a: MD keeps the world's state there (md_power.md §1)"""
    return bool(p.g.flags().get(a, (0, 0))[0] & b)

def power_for_good(p): return flag(p, 115, 0x04) and not flag(p, 113, 0x08)

def plant(p, down=PLANT_DOWN):
    """down the plant's stairs (walked to first: the level change is stepped on from beside it), when on the
    surface; an issue when it fails"""
    if p.g.state['L'] == 5: return True
    try: p.walk(down[0], down[1] + 3, near=2); p.idle()
    except NavError as e: p.log('  to the plant: %s' % e)
    ok = go_level(p, *down, 5, 'down into the power plant')
    if not ok: p.issue('route', 'power: not down into the plant at %s' % (down,))
    return ok

def surface(p, up=PLANT_UP):
    if p.g.state['L'] == 0: return True
    try: p.walk(up[0], up[1] + 3, near=2); p.idle()
    except NavError as e: p.log('  to the stairs up: %s; %s; shut by the moving %s' % (e, reach_report(p, up[0], up[1] + 3),
                                  [(a['id'], a.get('obj'), a.get('name', ''), a['x'], a['y'], a.get('hostile'), a.get('wt')) for a in p.g.actors() if (a['x'], a['y']) in p.nav.moving]))
    ok = go_level(p, *up, 0, 'up out of the power plant')
    if not ok: p.issue('route', 'power: not up out of the plant at %s' % (up,))
    return ok

def pile_to_furnace(p, tries=24):                                      # (8 ran out two hops short with the fourth pile, 13 tiles off, 2026-12-23)
    """a pile of coal shovelled into a furnace (rule 16, md_use.md §3ab): U)se's targets must be beside the shoveller
    (md_use.md §2a), so the pile is first moved up beside a furnace, a hop at a time (rule 12: the pile to a free tile
    beside the shoveller, up to two tiles on); True when the furnace took it"""
    def free(t, objs, people): return t not in people and not any((o['x'], o['y']) == t for o in objs) and p.nav.cost(*t) is not None
    for _ in range(tries):
        objs, _ = p.g.objects(); people = {(a['x'], a['y']) for a in p.g.actors() if a['id'] != 1} 
        furn = {(o['x'], o['y']) for o in objs if o['obj'] == FURNACE} or set(FURNACES)
        piles = sorted(((o['x'], o['y']) for o in objs if o['obj'] == COAL_PILE), key=lambda t: min(max(abs(t[0] - f[0]), abs(t[1] - f[1])) for f in furn))
        if not piles: p.log('  coal: no pile in view at %s' % (p.nav.pos(),)); return False
        if all(t in people for t in piles): p.key('space', 'wait: someone on every pile'); continue   # (U)se's crosshair names who stands there)
        near = lambda a, b: max(abs(a[0] - b[0]), abs(a[1] - b[1])) == 1
        end = None
        for P in (t for t in piles if t not in people):         # nearest first; one walled in (57,96) is passed over
            prev = {P: None}; q = [P]                          # hops of the pile: P -> Q with a free stand S beside both
            while q and not end:
                c = q.pop(0)
                for S in ((c[0] + a, c[1] + b) for (a, b) in VDIR):
                    if not free(S, objs, people) and S != p.nav.pos(): continue
                    F = next((f for f in furn if near(S, f)), None)
                    if F: end = (c, S, F); break
                    for Q in ((S[0] + a, S[1] + b) for (a, b) in VDIR):
                        if Q in prev or Q == S or not free(Q, objs, people) or not near(S, Q): continue
                        if max(abs(Q[0] - P[0]), abs(Q[1] - P[1])) > 12: continue
                        prev[Q] = (c, S); q.append(Q)
            if end: break
        if not end and any(t in people for t in piles):        # a worker on the near pile (Coker, Stoker): a turn, and again
            p.key('space', 'wait: someone on a pile'); continue
        if not end:
            rows = []
            for yy in range(87, 98):
                rows.append(''.join('F' if (xx, yy) in furn else 'P' if (xx, yy) in piles else 'p' if (xx, yy) in people else '@' if (xx, yy) == p.nav.pos()
                                    else '#' if p.nav.cost(xx, yy) is None else 'o' if any((o['x'], o['y']) == (xx, yy) for o in objs) else '.' for xx in range(54, 69)))
            p.log('  coal: no way from %s to a furnace %s; x 54-68, y 87-97 (F furnace P pile p person # shut o thing):\n      %s' % (P, sorted(furn), '\n      '.join(rows)))
            return False
        c, S, F = end; hops = []
        while prev[c]: hops.append((prev[c][0], prev[c][1], c)); c = prev[c][0]
        hops.reverse()
        frm, S, to = (hops[0] if hops else (end[0], end[1], end[2]))
        try: p.walk(*S)
        except NavError as e: p.log('  coal: no walk to %s: %s' % (S, e)); return False
        p.idle(); px, py = p.nav.pos()
        if (frm[0] - px, frm[1] - py) not in VDIR or (to[0] - px, to[1] - py) not in VDIR: p.log('  coal: at %s, not beside %s and %s' % ((px, py), frm, to)); continue
        occ = {(a['x'], a['y']) for a in p.g.actors() if a['id'] != 1}        # the plant's workers walk about: again, just before
        if frm in occ or (to in occ and to not in furn): p.key('space', 'wait: someone on the pile or where it goes'); continue
        st = p.use_pack(SHOVEL)
        if not st or not asks_on(st): p.log('  coal: the shovel %r' % (st and st['msg'][-60:])); p.idle(); return False
        st = p.at(VDIR[(frm[0] - px, frm[1] - py)], 'on the coal')
        if st.get('verb') == 'X': st = p.at(VDIR[(to[0] - px, to[1] - py)], 'to')
        p.log('  coal %s -> %s from %s: %r' % (frm, to, (px, py), st['msg'][-70:])); p.idle()
        if not hops: return flag(p, 115, 0x04)
    return False

COAL_PARK = (66, 90)                                    # the furnace corridor's east end: off the 2-tile gap at (60-61, 92) between
                                                        # the piles below and the furnaces (Coker works the pile at (59,92))

def coal_alone(p):
    """the party parked at the corridor's east end, then the Avatar alone (solo: the others stand where they are,
    out of the gap a pile must pass) shovels a pile into a furnace; party mode again after"""
    try: p.walk(*COAL_PARK, near=1); p.idle()
    except NavError as e: p.log('  coal: to the corridor end: %s' % e)
    st = p.key('1', 'the Avatar alone'); p.solo = 'Solo' in st['msg']; p.log('  coal: solo %r' % st['msg'][-30:])
    try: return pile_to_furnace(p)
    finally:
        st = p.key('0', 'party mode'); p.solo = 'Party' not in st['msg']
        if p.solo: p.issue('party', 'party mode refused after the coal: %r' % st['msg'][-40:])
        p.nav.refresh()

def oxium_bins(p, want=60):
    """oxium from the bins of the vault east of Stoker's chamber (rule 50: twenty blobs a use), shared out"""
    for x, y in OXIUM_BINS:
        for _ in range(3):
            if count(p, OXIUM) >= want: break
            try: p.walk(x, y, adj=True)
            except NavError as e: p.log('  oxium bin (%d,%d): %s; %s' % (x, y, e, reach_report(p, x, y))); break
            px, py = p.nav.pos(); d = VDIR.get((x - px, y - py))
            if not d: break
            st = p.act('u', d, 'the oxium bin'); p.log('  oxium bin: %r' % st['msg'][-60:]); p.idle()
            if 'handfuls' not in st['msg']: break
    p.log('  oxium carried: %d' % count(p, OXIUM)); share(p, OXIUM, 10, 'oxium')

SOUTH_WAY = ((945, 505), (880, 507), (820, 507), (760, 505), (712, 503))   # the plant <-> Olympus's south gate, ~30 tiles south of
                                                       # the egg field at (817-839, 420-473) (md_eggs.md §2: eggs hatch in a 40x40
                                                       # window round the party; jumping beans box a party in that cannot be hurt)

def by_the_south(p, to_olympus=True):
    """walk between the plant and Olympus round the south of the egg field (a leg that fails is logged and skipped)"""
    for w in (SOUTH_WAY if to_olympus else SOUTH_WAY[::-1]):
        x, y = p.nav.pos()
        if to_olympus and x <= w[0] or not to_olympus and x >= w[0]: continue      # already past it
        if not walk_to(p, w[0], w[1], 'the south way to %s' % (w,), near=3): p.log('  the south way: %s skipped' % (w,))

def seg_power(p, kw):
    """the power plant (md_walkthrough.md §1 power): the torn belt (143) from the plant to Trippet at Olympus, who
    mends it (144); laid on the bare rollers (rule 46) it makes Coker's coal reach Stoker. A pile of coal shovelled into
    a cold furnace (rule 16) runs the power on the coal only (it stops 1 turn in 7: md_power.md §2f), and the first
    coal Stoker stokes from the repaired belt puts the underground power on for good (md_ai.md §11d). Then the cable
    spool (199) to the towers: the Avatar, in rubber gloves, U)ses the pliers On it To a tower top (rule 8, §3z):
    the surface power"""
    if not power_for_good(p) and p.g.state['L'] == 0 and not on_island(p):   # the plant's bushrats (24 hit points, in threes) took the
        restock(p, rifle=80)                            # rifle's last rounds and two companions on the A1200 (2026-12-21): Olympus'
    arm(p)                                              # houses first, as for the summit and the mine (arm: rounds_home)
    lh = next((r['id'] for r in p.g.ready if r['obj'] in (LANTERN, LIT_LANTERN)), None)       # by day: all the lamp oil to the lantern's
    if lh and count(p, LAMP_OIL) > count(p, LAMP_OIL, lh): give_to(p, LAMP_OIL, lh); p.idle()   # holder, for every relighting below
    if not flag(p, 114, 0x04) and not count(p, BELT):
        if not count(p, TORN_BELT):
            if not plant(p) or not walk_to(p, *TORN_AT, 'power: to the torn belt', adj=True): return
            take(p, *TORN_AT, TORN_BELT)
            if not count(p, TORN_BELT): p.issue('route', 'power: no torn belt at %s' % (TORN_AT,)); return
        if not surface(p): return
        by_the_south(p)
        morning(p, 'Trippet by day')
        together(p); p.idle(); make_room(p, 1, spare=(TORN_BELT,)); shed(p, obj_wt(BELT) + 5, keep=SHED_KEEP + (TORN_BELT,))   # a script's NEW onto a full pack is made at the
        out = p.talk_to(TRIPPET, ['fix', 'bye'], 'Trippet'); p.log('  Trippet: %s' % [(k, t[-160:]) for k, t in (out or [])]); p.idle()   # feet (§6c)
        if not count(p, BELT): ground_take(p, BELT, 'the mended belt')
        if not count(p, BELT): p.issue('route', 'power: Trippet did not mend the belt'); return
    if power_for_good(p) and count(p, SPOOL): return towers(p)       # (from a checkpoint on: the plant is done)
    if not plant(p): return
    if not flag(p, 114, 0x04):
        st = tool_on(p, BELT, *ROLLER_AT, 'the belt on the rollers'); p.idle()
        if not flag(p, 114, 0x04): p.issue('route', 'power: the belt not laid (%r)' % (st and st['msg'][-60:])); return
        checkpoint(p, p.g.hd, p.g.out, 'powerbelt')                                  # (dev: --from powerbelt power goes on from here)
    for k in range(12):
        if power_for_good(p): break
        if not flag(p, 115, 0x04) and not coal_alone(p): p.issue('route', 'power: no coal into a furnace'); return
        for t in range(60):                                     # by the furnaces the belt to Stoker (y 99, x 40-61) is in the conveyor's
            if power_for_good(p) or not flag(p, 115, 0x04): break   # 40x40 area (md_power.md §2f): pass while it runs (1 turn in 7 it stops)
            p.key('space', 'the coal along the belt')
        lumps = sorted((o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] == 447)
        st = next(((a['x'], a['y'], a.get('wt')) for a in p.g.actors() if a['id'] == STOKER), None)
        p.log('  coal run %d: on %s, coal only %s, after %d turns; lumps %s, Stoker %s' % (k + 1, flag(p, 115, 0x04), flag(p, 113, 0x08), t, lumps, st))
    if not power_for_good(p): p.issue('route', 'power: never on for good'); return
    p.log('  the underground power is on for good'); p.idle()
    if not os.path.isdir(ckpt_dir(p.g.out, 'poweron')): checkpoint(p, p.g.hd, p.g.out, 'poweron')   # (dev)
    oxium_bins(p)                                                   # the vault's automatic door (227 at (76,96)) opens with the power
    if not count(p, SPOOL):
        take(p, *SPOOL_AT, SPOOL)
        if not count(p, SPOOL): p.issue('route', 'power: no cable spool'); return
        if not os.path.isdir(ckpt_dir(p.g.out, 'powerspool')): checkpoint(p, p.g.hd, p.g.out, 'powerspool')   # (dev)
    towers(p)

def towers(p):
    """the cable spool up the east stairs to the towers (rule 8, md_use.md §3z): the surface power"""
    gloved = lambda: any(r['obj'] == RUBBER_GLOVES for r in p.g.ready if r['id'] == 1)
    def glove():
        if gloved(): return
        together(p); p.idle()                                       # (a hand-over needs the holder in view: at night on the
        unready(p, 1, range(33, 40), 'other gloves off')            # surface, unlit, "That person isn't here!")
        ready(p, RUBBER_GLOVES, 1)                                   # they fill the hands slot (md_combat.md §1)
    if p.g.state['L'] != 0: glove()                                 # in the plant, by the lantern's light
    if not surface(p, TOWERS_UP): return
    if not os.path.isdir(ckpt_dir(p.g.out, 'powertowers')): checkpoint(p, p.g.hd, p.g.out, 'powertowers')   # (dev)
    glove()
    if not gloved():                                                 # bare hands on the cable: a shock each time (§3z)
        p.issue('route', 'power: no rubber gloves on the Avatar (%s)' % [(r['id'], r['obj']) for r in p.g.ready if r['obj'] == RUBBER_GLOVES]); return
    if count(p, PLIERS) and not any(r['obj'] == PLIERS and not r.get('in', 0) for r in p.g.objects()[1]): take_out(p, PLIERS, 'the pliers out of the bag')
    spooled = lambda: any(r['obj'] == SPOOL and r.get('own', 1) == 1 and not r.get('in', 0) for r in p.g.objects()[1])
    if not spooled():                                                # room on him first: 16 things or his strength's weight
        together(p); p.idle(); make_room(p, 1, spare=(SPOOL, PLIERS, RUBBER_GLOVES)); shed(p, obj_wt(SPOOL) + 5, keep=SHED_KEEP + (SPOOL, PLIERS))
        give_to(p, SPOOL, 1)                                         # (the A1200, 2026-12-21: a companion had picked it up in the
    if not spooled():                                                # plant and the Avatar was "carrying too much already")
        p.issue('route', 'power: the cable spool not on the Avatar'); return
    px, py = p.nav.pos()                                            # rule 8's target: a tower top (201) or a live cable (215, the
    near = sorted({(o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] in (TOWER_TOP, 215)},   # stoke turns the compound's
                  key=lambda t: max(abs(t[0] - px), abs(t[1] - py)))                              # 214 into 215: md_ai.md §11d)
    p.log('  tower tops and live cables near: %s' % near[:8])
    for x, y in near + [t for t in TOWER_TOPS if t not in near]:   # the Avatar acts (another member only talks: §3z)
        if flag(p, 115, 0x10): break
        try: p.walk(x, y, adj=True)
        except NavError as e: p.log('  tower (%d,%d): %s' % (x, y, e)); continue
        p.idle(); px, py = p.nav.pos(); d = VDIR.get((x - px, y - py))
        if not d: p.log('  tower (%d,%d): at %s, not beside it' % (x, y, (px, py))); continue
        st = p.use_pack(PLIERS)
        if not st or not asks_on(st): p.log('  the pliers: %r' % (st and st['msg'][-60:])); p.idle(); continue
        row = next((r for r in p.g.objects()[1] if r['obj'] == SPOOL and r.get('own', 1) == 1 and not r.get('in', 0)), None)
        st = p.display_pick(row) if row else None
        if st and st.get('verb') == 'X': st = p.at(d, 'to the tower top')
        p.log('  the pliers on the spool to the tower (%d,%d): %r' % (x, y, st and st['msg'][-90:])); p.idle()
    if not flag(p, 115, 0x10): p.issue('route', 'power: no surface power'); return
    p.log('  the surface power is on')

LEAD_BOX, TONGS, PANEL, RADIUM, HEADGEAR, POWER_UNIT, CABINET, DREAM_SEAT, LEVER = 139, 136, 458, 448, 296, 290, 457, 289, 196
EDISON, LEGRANDE, JEAN, SPECTOR = 57, 59, 60, 2
MINE_RIFLE = 80                                     # rifle rounds into the mine: its cave worms and rockworms took 94 in some
                                                    # 200 turns on the A1200 (2026-12-22); below it, Olympus' houses and the east cache
COLONY_STAIRS, TUNNEL_EAST = (691, 460), (155, 65)  # the canal service tunnel: the colony's stairs (to (154,64) L4) and its
TUNNEL_WEST, ISLAND_STAIRS = (116, 65), (670, 462)  # east stairs back up; its west stairs up onto Olympus Mons' island
MINE_IN, MINE_OUT = (635, 497), (179, 226)          # (to (669,462)) and the island's stairs down (to (115,64) L4); the mine:
TUNNEL_PANEL, LAB_BOX = (146, 66), (710, 494)       # 175 q9 to (179,225) L4, 163 q10 back (md_levels.md §2's list)
JEAN_AT, RADIUM_AT = (132, 229), ((125, 229), (127, 227), (126, 234))
HEADGEAR_AT, BRIDGE5_LEVER, LEGRANDE_DOOR = (708, 474), (191, 641), (711, 476) # Hellas' drawbridge 5: its east lever; it slides out west over rows 642-645
HELLAS_UNIT, HELLAS_CABINET, HELLAS_SEAT = (171, 609), (173, 609), (171, 611)

def change_level(p, near, lv, what):
    """step onto the level change of this level nearest `near` (a tile level_changes() keeps off the routes): True when the
    party is on level lv"""
    z = p.g.state['L']
    ts = sorted((t for t in p.nav.avoid if t[0] == z and max(abs(t[1] - near[0]), abs(t[2] - near[1])) <= 2),
                key=lambda t: max(abs(t[1] - near[0]), abs(t[2] - near[1])))
    if not ts: p.issue('route', '%s: no level change by %s on L%d' % (what, near, z)); return False
    x, y = ts[0][1], ts[0][2]
    try: p.walk(x, y, near=2); p.idle()
    except NavError as e: p.log('  %s: %s; %s' % (what, e, reach_report(p, x, y)))
    ok = go_level(p, x, y, lv, what)
    if not ok: p.issue('route', '%s: still on L%d at %s' % (what, p.g.state['L'], p.nav.pos()))
    return ok

def drop_at(p, obj_n, x, y, what, n=1, own=None):
    """D)rop n of the carried obj_n (own: that member's) onto (x,y) beside the leader: D, the thing, how many, the
    Location crosshair moved there, Enter"""
    p.walk(x, y, adj=True); p.idle(); px, py = p.nav.pos()
    rows = [r for r in p.g.objects()[1] if r['obj'] == obj_n and not r.get('in', 0) and (own is None or r.get('own', 1) == own)]
    if not rows or max(abs(x - px), abs(y - py)) != 1: p.log('  %s: %s at %s' % (what, 'none loose' if not rows else 'not beside', (px, py))); return False
    p.key('d', 'drop'); st = p.display_pick(rows[0])
    if st is None: p.idle(); return False
    if 'How many' in st['msg']: p.g.type(str(n)); st = p.g.state
    loc = 'Location' in st['msg']
    if loc:
        if x != px: p.key('right' if x > px else 'left')
        if y != py: p.key('down' if y > py else 'up')
        st = p.key('ret', 'there')
    p.log('  %s: %r (asked for the place: %s; cursor %s,%s)' % (what, st['msg'][-60:], loc, st.get('cx'), st.get('cy'))); p.idle()
    return any(o['obj'] == obj_n and (o['x'], o['y']) == (x, y) for o in p.g.objects()[0])

def tongs_on(p, on=True):
    """the Avatar's tongs readied for radium (rules 47 and 61 burn a member without them: md_use.md §3aj), its gun and blade off
    first (a rifle fills both hands); on=False: the tongs off and the weapons back (arm)"""
    if not on:
        unready(p, 1, (TONGS,), 'the tongs off'); arm(p); return True
    if any(r['obj'] == TONGS for r in p.g.ready if r['id'] == 1): return True
    if not count(p, TONGS): p.issue('item', 'radium: no tongs'); return False
    if any(r['obj'] == TONGS and r.get('in', 0) for r in p.g.objects()[1]) and not any(r['obj'] == TONGS and not r.get('in', 0) for r in p.g.objects()[1]):
        take_out(p, TONGS, 'the tongs out of the bag')
    unready(p, 1, tuple(range(41, 49)) + MELEE, 'the weapons off for the tongs')
    ready(p, TONGS, 1)
    ok = any(r['obj'] == TONGS for r in p.g.ready if r['id'] == 1)
    p.log('  the tongs readied: %s' % ok)
    return ok

def panel_ready(p):
    return any(r['obj'] == PANEL and (r['qty'] or 0) == 4 and not (r.get('q', 0) & 2) for r in p.g.objects()[1])

def off_stairs(p, keys, what):
    """walk off a level change's arrival through its own trigger tiles: in solo mode a level change only says `You must
    be in party mode to enter.` (md_levels.md §1), so the Avatar alone takes those steps; then party mode"""
    p.key('1', 'the Avatar alone')
    for k in keys: st = p.key(k, what)
    p.key('0', 'party mode'); p.idle(); p.nav.refresh()
    p.log('  %s: L%d %s %r' % (what, p.g.state['L'], p.nav.pos(), p.g.state['msg'][-60:]))
    return p.g.state['L']

def hm_ck(p, name):
    checkpoint(p, p.g.hd, p.g.out, name)                         # (always fresh: a full run restarted inside the chapter took a
                                                                 # stale one, saved by an earlier try whose party had died, 2026-12-15)

def hm_tunnel_panel(p):
    """the lead box from Curie's lab, then the canal service tunnel under the colony: its broken panel"""
    if not count(p, LEAD_BOX):
        if walk_to(p, *LAB_BOX, 'Curie\'s lab', adj=True): take(p, *LAB_BOX, LEAD_BOX)
        if not count(p, LEAD_BOX): p.issue('item', 'hellas: no lead box'); return False
    if count(p, PANEL): return True
    if p.g.state['L'] == 0 and not change_level(p, COLONY_STAIRS, 4, 'down into the canal tunnel'): return False
    take(p, *TUNNEL_PANEL, PANEL)
    if not count(p, PANEL): p.issue('item', 'hellas: no panel from the tunnel'); return False
    hm_ck(p, 'hm_panel'); return True

AMMO_NEST = (120, 143, 152, 159)                        # the ammonoids' cave north of the mine's tunnel (y 162-164): those inside are left be,
                                                        # those that come out fought (the party went in after them and Dibbs died, 2026-12-23)
JEAN_PARK = (131, 216)                                  # north of the corridor to Jean, (139-141,220-228), where the rockworms sit

def jean_alone(p, fns):
    """the way to Jean and the radium by the Avatar alone, the others waiting at JEAN_PARK: in the corridor the rockworms
    struck whoever came behind him and hardly him (Spector's 92 hit points gone in 25 turns, his own untouched: the A1200's
    tries of 2026-12-22 and the A500's of -23). The tongs and a torch in his hands, no stop to strike; then back to the
    others. False when he could not go alone (no torch): the whole party goes, as before"""
    if p.nav.pos()[1] < 150 or not count(p, TORCH): return False
    p.walk(*JEAN_PARK, near=1); p.idle()
    def about():
        x, y = p.nav.pos()
        return [a for a in p.g.actors() if a['id'] != 1 and a.get('hostile') and a['hp'] > 0 and max(abs(a['x'] - x), abs(a['y'] - y)) <= 9]
    for _ in range(6):                                  # those who wait in solo mode strike no blow: no foe may be left near them, nor one
        if not about(): se.gather(p); p.idle()          # `walked past` before (two cave worms ate Spector so, 2026-12-23)
        if not about(): break
        p.unhurt.clear(); p.fight(); p.idle()
    if about(): raise Danger('cave worms about the waiting place: %s' % [(a['id'], a['x'], a['y'], a['hp']) for a in about()][:4])
    if not tongs_on(p): return False
    if not any(r['id'] == 1 and r['obj'] in (LIT_TORCH, LIT_LANTERN) for r in p.g.ready) and not md_torch(p, first=1): tongs_on(p, False); return False
    alone(p, True, 'to Jean alone')
    if not p.solo: return False
    sn = getattr(p, 'sneak', False); p.sneak = True
    try:
        for f in fns: f()
    finally:
        try: p.walk(*JEAN_PARK, near=2); p.idle()
        except NavError as e: p.log('  back from Jean: %s' % e)
        p.sneak = sn; rejoin(p, 'back from Jean'); p.nav.refresh()
        if any(r['obj'] == RADIUM and not r.get('in', 0) for r in p.g.objects()[1]): se.put_in(p, RADIUM, LEAD_BOX, 'the radium into the lead box')
        tongs_on(p, False)                              # his weapons back, whatever became of the errand
    return True

def hm_mine(p):
    """through the tunnel onto Olympus Mons' island, into the mine: Jean (event 2) and a block of radium into the lead box"""
    def boxed(): return any(r['obj'] == RADIUM and r.get('in', 0) for r in p.g.objects()[1])
    if boxed(): return True
    if count(p, 59) + count(p, 57) < 40 or count(p, 59) < MINE_RIFLE:  # the mine's rockworms sit in the rock, where no blade
        if p.g.state['L'] == 0 and on_island(p): off_island(p)          # reaches: with the guns dry the whole party died there
        elif p.g.state['L'] == 4 and p.nav.pos()[1] < 150: change_level(p, TUNNEL_EAST, 0, 'up into the colony to restock')   # (2026-12-15)
        if p.g.state['L'] == 0 and not on_island(p): restock(p, rifle=MINE_RIFLE)
    else: arm(p)                                                         # (arm: the rifle's rounds onto the Avatar, rounds_home)
    lv, (x, y) = p.g.state['L'], p.nav.pos()
    if lv == 4 and y < 150 and not change_level(p, TUNNEL_WEST, 0, 'up onto the island'): return False
    if p.g.state['L'] == 0:
        if x > 680 and not change_level(p, COLONY_STAIRS, 4, 'down into the canal tunnel'): return False
        if p.g.state['L'] == 4 and not change_level(p, TUNNEL_WEST, 0, 'up onto the island'): return False
        if p.nav.pos() == (ISLAND_STAIRS[0] - 1, ISLAND_STAIRS[1]):           # the arrival's alcove opens only north, through the
            off_stairs(p, ('up', 'up'), 'off the island\'s stairs')            # stairs' upper row (their trigger)
        hm_ck(p, 'hm_island')
        if any(r['obj'] == TONGS and r.get('in', 0) for r in p.g.objects()[1]): take_out(p, TONGS, 'the tongs out of the bag')
        give_to(p, TONGS, 1)                                          # in the lit day: below, in the dark, no one is `here` to pass to
        if not change_level(p, MINE_IN, 4, 'into the Olympus mine'): return False
    def grab():
        for t in RADIUM_AT:
            if count(p, RADIUM): break
            if any(o['obj'] == RADIUM and (o['x'], o['y']) == t for o in p.g.objects()[0]): take(p, *t, RADIUM)
        return count(p, RADIUM)
    met = []
    def jean():
        if met: return met
        md_light(p)
        def talk():
            met.extend(p.talk_to(JEAN, ['name', 'job', 'bye'], 'Jean') or [])
            if met: get_symbol(p)
        if jean_alone(p, (talk, grab)): return met
        talk(); return met
    morning(p, 'Jean')
    out = mine_try(p, jean); p.log('  Jean: %s' % [(k, t[-100:]) for k, t in (out or [])])
    get_symbol(p)
    hm_ck(p, 'hm_jean')
    if boxed(): hm_ck(p, 'hm_radium'); return True      # (fetched on the same errand)
    if not tongs_on(p): p.issue('item', 'hellas: the tongs not readied: %s' % [(r['obj'], r.get('own', 1), r.get('in', 0)) for r in p.g.objects()[1] if r['obj'] == TONGS]); return False
    if not mine_try(p, grab): p.issue('item', 'hellas: no radium'); return False
    se.put_in(p, RADIUM, LEAD_BOX, 'the radium into the lead box')
    tongs_on(p, False)
    if not boxed(): p.issue('item', 'hellas: the radium is not in the lead box'); return False
    hm_ck(p, 'hm_radium'); return True

def mine_try(p, fn, tries=6):
    """fn in the Olympus mine; a member near death there with the tent refused (rockworms in the rock, never in reach,
    keep every spot within 39 tiles of a foe, md_rest.md §2; Spector at 24/106 after the cave worms, 2026-12-15): up out
    of the mine to sleep on the island, then back in and again"""
    for k in range(tries):
        p.in_mine = True
        try: return fn()
        except Danger as e:
            p.in_mine = False
            if k == tries - 1: raise
            p.log('  the mine: %s: out to sleep on the island' % e)
            fl = getattr(p, 'flee', False); p.flee = True                 # (wounds don't stop the walk out)
            try: ok = p.g.state['L'] == 0 or change_level(p, MINE_OUT, 0, 'out of the mine to sleep')
            finally: p.flee = fl
            if not ok: raise
            md_rest(p, 0.9, 'out of the mine', force=True)
            if not change_level(p, MINE_IN, 4, 'back into the mine'): raise
        finally: p.in_mine = False

SYMBOL = 92                                             # the Masonic symbol: Jean presses it into a hand, or drops it at the feet

def get_symbol(p):
    """Jean's Masonic symbol, Legrande's proof (`You cannot produce the evidence.` without it): picked up where it lies"""
    if count(p, SYMBOL): return True
    px, py = p.nav.pos()
    lying = sorted(((o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] == SYMBOL), key=lambda t: max(abs(t[0] - px), abs(t[1] - py)))
    p.log('  the Masonic symbol: lying at %s' % lying[:3])
    for t in lying[:2]:
        if take(p, *t, SYMBOL): break
    if not count(p, SYMBOL): p.issue('item', 'hellas: no Masonic symbol for Legrande'); return False
    return True

def hm_back(p):
    """out of the mine, back through the tunnel to the colony"""
    if p.g.state['L'] == 4 and p.nav.pos()[1] > 150: get_symbol(p)
    if p.g.state['L'] == 4 and p.nav.pos()[1] > 150:
        fl, sn = getattr(p, 'flee', False), getattr(p, 'sneak', False)
        p.flee = p.in_mine = p.sneak = True                             # on the way out nothing stops the walk, no foe either: the tent is refused
        try: ok = change_level(p, MINE_OUT, 0, 'out of the mine')       # in the mine (its rockworms), outside it is not (2026-12-15)
        finally: p.flee, p.sneak = fl, sn; p.in_mine = False                         # (in_mine: the ammonoids' cave left alone on the way out too)
        if not ok: return False
        p.rest_if_hurt()
    x, y = p.nav.pos()
    if p.g.state['L'] == 0 and 567 <= x <= 680 and 375 <= y <= 512 and not change_level(p, ISLAND_STAIRS, 4, 'down off the island'): return False
    if p.g.state['L'] == 4 and p.nav.pos()[1] < 150 and not change_level(p, TUNNEL_EAST, 0, 'up into the colony'): return False
    return True

def hm_olympus(p):
    """Edison rewires the panel (event 1); Legrande opens his door for the headgear (event 7)"""
    if not panel_ready(p):
        morning(p, 'Edison')
        for k in range(4):                                          # he is hard of hearing: he may ask again
            out = p.talk_to(EDISON, ['cont', 'y'], 'Edison', yes=True)
            p.log('  Edison: %s' % [(w, t[-100:]) for w, t in (out or [])])
            if panel_ready(p): break
        if not panel_ready(p): p.issue('talk', 'hellas: Edison did not rewire the panel'); return False
    p.nav.refresh(); door = p.nav.doors.get(LEGRANDE_DOOR)
    if not count(p, HEADGEAR) and not (door is not None and door < 4):  # his door shut: the news of Jean (the symbol), then `drea`
        if not count(p, SYMBOL): p.issue('item', 'hellas: no Masonic symbol for Legrande'); return False
        morning(p, 'Legrande')
        out = p.talk_to(LEGRANDE, ['jean', 'y'], 'Legrande', yes=True); p.log('  Legrande: %s' % [(w, t[-100:]) for w, t in (out or [])])
        out = p.talk_to(LEGRANDE, ['drea', 'y'], 'Legrande', yes=True)   # the proof given (his flag 0x10): `drea` opens his door (event 7)
        p.log('  Legrande, the dream machine: %s' % [(w, t[-120:]) for w, t in (out or [])])
        p.idle(); p.nav.refresh(); hm_ck(p, 'hm_legrande')
    if not count(p, HEADGEAR):
        try: take(p, *HEADGEAR_AT, HEADGEAR)
        except NavError as e: p.log('  the headgear: %s' % e); area_map(p, 702, 468, 718, 482)
        if not count(p, HEADGEAR): p.issue('item', 'hellas: no headgear'); return False
    hm_ck(p, 'hm_olympus'); return True

def hm_machine(p):
    """over drawbridge 5 into Hellas; at the dream machine: the radium in the power unit, the panel fastened on the cabinet,
    the headgear; the Avatar in the seat and Spector, solo, U)ses the panel (md_use.md §3ak case 4): the first dream"""
    if not any(o['obj'] == 195 and o['x'] in range(185, 191) and o['y'] == 643 for o in p.g.objects()[0]):
        p.walk(*BRIDGE5_LEVER, adj=True); p.idle(); hm_ck(p, 'hm_bridge')
        st = use_at(p, *BRIDGE5_LEVER); p.log('  drawbridge 5: %r' % st['msg'][-70:]); p.idle(); p.nav.refresh()
    if not walk_to(p, HELLAS_CABINET[0] + 1, HELLAS_CABINET[1] + 2, 'the Hellas dream machine'): return False
    hm_ck(p, 'hm_hellas')
    unit = [o for o in p.g.objects()[0] if o['obj'] == POWER_UNIT and (o['x'], o['y']) == HELLAS_UNIT]
    if unit and unit[0]['fr'] == 0:
        if tongs_on(p):                                            # held without tongs, radium burns (md_use.md §3aj)
            take_out(p, RADIUM, 'the radium out of the lead box')
            tool_on(p, RADIUM, *HELLAS_UNIT, 'the radium on the power unit')
        tongs_on(p, False)
    if not any(o['obj'] == PANEL and (o['x'], o['y']) == HELLAS_CABINET for o in p.g.objects()[0]):
        drop_at(p, PANEL, *HELLAS_CABINET, 'the panel onto the cabinet')
    if any(o['obj'] == PANEL and (o['x'], o['y']) == HELLAS_CABINET and o.get('q', 0) & 1 for o in p.g.objects()[0]):
        if not any(r['obj'] == WRENCH and not r.get('in', 0) for r in p.g.objects()[1]): take_out(p, WRENCH, 'the wrench out of the bag')
        tool_on(p, WRENCH, *HELLAS_CABINET, 'the wrench on the panel')
    if count(p, HEADGEAR): tool_on(p, HEADGEAR, *HELLAS_SEAT, 'the headgear on the dream machine')
    p.log('  the machine: %s' % sorted((o['obj'], o['fr'], o.get('q'), o['x'], o['y']) for o in p.g.objects()[0]
                                        if (o['x'], o['y']) in (HELLAS_UNIT, HELLAS_CABINET, HELLAS_SEAT)))
    return dream_enter(p, 'hm_dream1')

def dream_enter(p, ck=None, seat=None, cabinet=None, lv=2):
    """at a dream machine (Hellas', or seat/cabinet given: Elysium's, Argyre's): the Avatar in the seat (289), Spector, solo,
    U)ses the panel (md_use.md §3ak case 4, md_dream.md §2): the first dream, actor 0 at (100,59) L2 (Elysium's: (147,52));
    Argyre's (lv 3): the second, (53,38) L3"""
    HELLAS_SEAT, HELLAS_CABINET = seat or globals()['HELLAS_SEAT'], cabinet or globals()['HELLAS_CABINET']
    def where(): return [(a['id'], a['x'], a['y']) for a in p.g.actors() if a['id'] in [m['id'] for m in p.g.state['party']]]
    if cheb(p.nav.pos(), HELLAS_SEAT) > 2:                             # the walk there with the party (alone, the others standing
        if getattr(p, 'solo', False):                                  # in the gate shut the way: `no route`, Elysium, 2026-12-15)
            st = p.key('0', 'party mode'); p.solo = 'Party' not in st['msg']
        try: p.walk(*HELLAS_SEAT, near=2)
        except NavError as e:                                          # a map dumped before a gate or door changed (Elysium's, from
            p.log('  to the seat: %s; the map again' % e)              # Tekapesh: `no route` till a restore took a fresh one, 2026-12-16
            p.nav.refresh(); p.walk(*HELLAS_SEAT, near=2)              # and 2026-12-19)
        p.idle()
    st = p.key('1', 'the Avatar alone'); p.log('  solo 1: %r' % st['msg'][-40:])
    p.walk(*HELLAS_SEAT); p.idle(); p.log('  the Avatar in the seat: %s %s' % (p.nav.pos(), where()))
    st = p.key('2', 'Spector alone'); p.log('  solo 2: %r at %s' % (st['msg'][-40:], p.nav.pos()))
    p.log('  at the seat: %s' % [(a['id'], a.get('name', '')) for a in p.g.actors() if (a['x'], a['y']) == HELLAS_SEAT])
    st = use_at(p, *HELLAS_CABINET); m = st['msg']; p.log('  the panel: %r' % m[m.rfind('Use-'):][:240])
    p.log('  after the panel: L%d %s %s' % (p.g.state['L'], p.nav.pos(), where()))
    for _ in range(40):
        if p.g.state['L'] == lv: break
        p.key('space', 'the dream begins')
    ok = p.g.state['L'] == lv
    p.log('  the dream: L%d %s' % (p.g.state['L'], p.nav.pos()))
    if not ok: p.issue('dream', 'no dream (L%d at %s)' % (p.g.state['L'], p.nav.pos()))
    else:
        p.idle(); p.nav.refresh()
        if ck: hm_ck(p, ck)
    return ok

def seg_hellasmachine(p, kw):
    """the Hellas dream machine (md_walkthrough.md): the lead box, the tunnel's panel, Jean and the radium in the Olympus
    mine, Edison's rewiring, Legrande's headgear, then the machine and the first dream"""
    if p.g.state['L'] == 5: surface(p, TOWERS_UP)
    if not hm_tunnel_panel(p): return
    if not hm_mine(p): return
    if not hm_back(p): return
    if not hm_olympus(p): return
    hm_machine(p)

# ---- the first dream (md_walkthrough.md hellasdreams; md_dream.md) ----
DREAM_HUB = (100, 59)
LENIN, RUBLES, AZURITE, CANDLE = 85, 132, 425, 112
LENIN_TP, LENIN_ROOM = (97, 62), (73, 74, 81, 81)

def tflag(p, aid):
    f = p.g.flags().get(aid); return f[0] if f else 0

def dream_tp(p, x, y, what, sneak=False):
    """step onto the dream teleporter at (x,y) (md_dream.md §4a, §5); True when it moved the party. sneak: walk on past
    foes, never stopping to strike (the belt's mother steps south after you and hurts only when her step is blocked)"""
    if p.g.state['L'] != getattr(p, 'dream_l', 2): p.issue('route', 'dream: awake before %s (L%d %s)' % (what, p.g.state['L'], p.nav.pos())); return False
    s0 = getattr(p, 'sneak', False); p.sneak = sneak
    try:
        p.walk(x, y, adj=True); p.idle(); px, py = p.nav.pos(); d = VDIR.get((x - px, y - py))   # beside it, then one step:
        if d: p.key(d, 'onto the teleporter'); p.idle()                                           # no walk goes on past the jump
        else: p.walk(x, y); p.idle()
        p.nav.refresh()
    finally: p.sneak = s0
    p.log('  %s: through (%d,%d) to L%d %s' % (what, x, y, p.g.state['L'], p.nav.pos()))
    return p.nav.pos() != (x, y)

def in_box(pos, box): return box[0] <= pos[0] <= box[2] and box[1] <= pos[1] <= box[3]

def hd_lenin(p):
    """Lenin (85): the rubles in 25 piles of 10, the 3 extra and the gem (the azurite, 425) given to him (event 56, his
    script); his rescue wakes the party (md_dream.md §8, §11)"""
    if tflag(p, LENIN) & 0x80: return True
    if not in_box(p.nav.pos(), (66, 44, 92, 86)) and not dream_tp(p, *LENIN_TP, 'to Lenin'): return False
    out = p.talk_to(LENIN, ['rubl', 'extr', 'gem'], 'Lenin', yes=False)
    p.log('  Lenin: %s' % [(w, t[-90:]) for w, t in (out or [])])
    x0, y0, x1, y1 = LENIN_ROOM
    room = lambda: [o for o in p.g.objects()[0] if x0 <= o['x'] <= x1 and y0 <= o['y'] <= y1]
    rub = [o for o in room() if o['obj'] == RUBLES]
    if len(rub) != 25 or any((o['qty'] or 1) != 10 for o in rub):
        for o in sorted(rub, key=lambda o: (o['y'], o['x'])): take(p, o['x'], o['y'], RUBLES)
        have = sum(r['qty'] or 1 for r in p.g.objects()[1] if r['obj'] == RUBLES)
        p.log('  rubles carried: %d' % have)
        lx, ly = next(((a['x'], a['y']) for a in p.g.actors() if a['id'] == LENIN), (78, 77))
        busy = {(o['x'], o['y']) for o in room()} | {(lx, ly)}
        spots = [(x, y) for y in range(y0, y1 + 1) for x in range(x0, x1 + 1) if (x, y) not in busy and p.nav.cost(x, y) is not None]
        piles = 0
        for x, y in spots:
            if piles == 25: break
            if drop_at(p, RUBLES, x, y, 'ten rubles at (%d,%d)' % (x, y), 10): piles += 1
        left = sum(r['qty'] or 1 for r in p.g.objects()[1] if r['obj'] == RUBLES)
        p.log('  %d piles of 10 dropped; %d rubles kept' % (piles, left))
        hm_ck(p, 'hd_lenin_piles')
    for o in [o for o in room() if o['obj'] == AZURITE]: take(p, o['x'], o['y'], AZURITE)       # the gem, for the state
    p.log('  carried: %d rubles, the gem %d' % (sum(r['qty'] or 1 for r in p.g.objects()[1] if r['obj'] == RUBLES), count(p, AZURITE)))
    out = p.talk_to(LENIN, [], 'Lenin', yes=True)
    p.log('  Lenin, done: %s' % [(w, t[-160:]) for w, t in (out or [])])
    for _ in range(40):
        if p.g.state['L'] != 2: break
        p.key('space', 'the waking')
    p.log('  after Lenin: L%d %s, his flags 0x%02x' % (p.g.state['L'], p.nav.pos(), tflag(p, LENIN)))
    if not tflag(p, LENIN) & 0x80: p.issue('route', 'dream: Lenin not rescued (flags 0x%02x)' % tflag(p, LENIN)); return False
    return True

TIFFANY, RUG, CAPE, BULL = 84, 161, 162, 398
BELT_TP, CLIFF_TP, SHOP_TP = (102, 62), (57, 10), (60, 26)
SHOP_SWITCH, SHOP_DOOR, SHOP_BOX = (55, 56), (57, 56), (30, 48, 64, 70)
BELT_BOX = (50, 16, 70, 31)                             # the belt below the cliff (terrain 0x6f)
CLOSET_STAND, CAPE_SPOT = (56, 52), (58, 52)            # north of the shop door: the bull at x>=55, y<=55 beside the cape

def wake_out(p, n=40):
    """after a rescue: a conversation that opens by itself is answered to its end, then the waking"""
    for _ in range(n):
        if p.g.state['L'] != 2: break
        st = p.key('space', 'the waking')
        if st.get('talk'): p._converse(st['talk'], st, [], 'the rescued', True)

def hd_tiffany(p):
    """Tiffany (84): the belt (102,62), the cliff (57,10), the china shop (60,26); the red throw rug readied becomes a red
    cape (md_combat.md); the switch (55,56) opens the shop's door (md_use.md §3u, kind 2); the cape dropped north of it
    draws the minotaur out to x 55 or more, y 55 or less: Tiffany is freed and the party wakes (md_dream.md §9)"""
    if tflag(p, TIFFANY) & 0x80: return True
    if in_box(p.nav.pos(), (94, 54, 110, 66)) and not dream_tp(p, *BELT_TP, 'the belt'): return False
    if in_box(p.nav.pos(), (50, 0, 64, 12)) and not dream_tp(p, *CLIFF_TP, 'off the cliff', sneak=True): return False
    if p.g.state['L'] != 2: p.issue('route', 'dream: awake on the way to the china shop (L%d %s)' % (p.g.state['L'], p.nav.pos())); return False
    for _ in range(12):                                 # the belt (60,16)-(60,31): the dream self steps only south on it
        if not in_box(p.nav.pos(), BELT_BOX): break     # (movement_turns.md §4 "The belt"), onto the china shop's teleporter
        p.key('down', 'down the belt'); p.idle(); p.nav.refresh()
    p.log('  the belt walked: L%d %s' % (p.g.state['L'], p.nav.pos()))
    if not in_box(p.nav.pos(), SHOP_BOX) and not dream_tp(p, *SHOP_TP, 'into the china shop'): return False
    if not in_box(p.nav.pos(), SHOP_BOX): p.issue('route', 'dream: not in the china shop: %s' % (p.nav.pos(),)); return False
    hm_ck(p, 'hd_shop')
    if not count(p, CAPE) and not count(p, RUG): take(p, 36, 54, RUG)   # a rug draws nothing: the bull wanders (§9)
    door = lambda: [(o['obj'], o['fr'], o.get('q')) for o in p.g.objects()[0] if (o['x'], o['y']) == SHOP_DOOR]
    st = use_at(p, *SHOP_SWITCH); p.log('  the switch: %r; the door %s' % (st['msg'][-80:], door())); p.idle(); p.nav.refresh()
    if not walk_to(p, *CLOSET_STAND, 'through the shop door'): return False   # the closet north of it, x 56-58, y 52-54
    if not count(p, CAPE):                              # the cape made only here: carried, it draws the bull at the carrier
        ready(p, RUG, 1); p.g.objects()
        p.log('  the rug readied: rug %d, cape %d, readied %s' % (count(p, RUG), count(p, CAPE), [r['obj'] for r in p.g.ready if r['id'] == 1]))
        unready(p, 1, (CAPE, RUG), 'the cape off')
    if not drop_at(p, CAPE, *CAPE_SPOT, 'the cape at (%d,%d)' % CAPE_SPOT): p.issue('item', 'dream: the cape not dropped'); return False
    walk_to(p, *CLOSET_STAND, 'aside from the minotaur\'s way')   # off its line from the door (57,56) to the cape
    for k in range(120):
        if p.g.state['L'] != 2 or tflag(p, TIFFANY) & 0x80: break
        st = p.key('space', 'the minotaur comes')
        if st.get('talk'): p.log('  the talk opens: %d' % st['talk']); p._converse(st['talk'], st, [], 'the rescued', True); break
        if k % 10 == 0: p.log('  %d: the minotaur %s; %r' % (k, [(a['x'], a['y']) for a in p.g.actors() if a.get('on') == BULL], st['msg'][-60:]))
    wake_out(p)
    p.log('  after Tiffany: L%d %s, her flags 0x%02x' % (p.g.state['L'], p.nav.pos(), tflag(p, TIFFANY)))
    if not tflag(p, TIFFANY) & 0x80: p.issue('route', 'dream: Tiffany not freed (flags 0x%02x)' % tflag(p, TIFFANY)); return False
    return True

CARVER, CARVER_TP, CARVER_BOX, GARDEN = 86, (97, 57), (0, 66, 45, 122), (25, 111)
WSEED, WPLANT, BUCKET, PODKNIFE, COVERED, WORM = 158, 157, 160, 242, 251, 366
# the pod sits in sand inside a ring of rock where nothing grows; a blooming wormsbane keeps a cave worm off the 3 x 3
# about it (md_dream.md §10), and these eight blooms four tiles out close every way in (wbring.py over the map):
# north and west first, where the worm groups (10,111) and (25,96) come from (event 55, md_dream.md §11)
WB_RING = ((24, 107), (27, 107), (21, 109), (21, 112), (29, 110), (29, 113), (26, 115), (23, 115))

def plant_at(p, x, y, what):
    """U)se a wormsbane seed (rule 59): `Location: ` and the crosshair (verb X armed) onto (x,y) beside the leader,
    Enter (md_use.md §3am)"""
    p.walk(x, y, adj=True); p.idle(); px, py = p.nav.pos()
    if max(abs(x - px), abs(y - py)) != 1: p.log('  %s: not beside (%d,%d), at %s' % (what, x, y, (px, py))); return False
    st = p.use_pack(WSEED)
    if not st or not asks_on(st): p.log('  %s: %r verb %r' % (what, st and st['msg'][-60:], st and st.get('verb'))); p.idle(); return False
    if x != px: p.key('right' if x > px else 'left')
    if y != py: p.key('down' if y > py else 'up')
    st = p.key('ret', 'there'); p.log('  %s: %r' % (what, st['msg'][-70:])); p.idle()
    return any(o['obj'] in (WSEED, WPLANT) and (o['x'], o['y']) == (x, y) for o in p.g.objects()[0])

def wb_at(p, x, y):
    return next((o for o in p.g.objects()[0] if (o['x'], o['y']) == (x, y) and o['obj'] in (WSEED, WPLANT)), None)

def wb_tend(p, x, y, low=3):
    """one step of care for the spot: plant a seed, water a seed or a faded plant (frame 0), and a bloom near its end
    (quality low or less) harvested for a seed and watered again (rules 58, 59, the bucket: md_use.md §3ae, §3am);
    True if it did something"""
    o = wb_at(p, x, y); where = '(%d,%d)' % (x, y)
    if o is None:
        return bool(count(p, WSEED)) and plant_at(p, x, y, 'wormsbane at ' + where)
    if o['obj'] == WSEED or o['fr'] == 0:
        tool_on(p, BUCKET, x, y, 'water on %s %d/%d' % (where, o['obj'], o['fr'])); return True
    if o.get('q', 99) <= low:
        st = use_at(p, x, y); p.log('  harvest %s: %r' % (where, st['msg'][-60:])); p.idle()
        tool_on(p, BUCKET, x, y, 'water on %s again' % where); return True
    return False

def on_pod(p, tool, what):
    """U)se a carried tool on the seedling from where the dream self stands, a diagonal included (tool_on's walk would
    step to a side first, and a step lets the worms move); farther off, tool_on"""
    x, y = p.nav.pos(); d = VDIR.get((GARDEN[0] - x, GARDEN[1] - y))
    if not d: return tool_on(p, tool, *GARDEN, what)
    st = p.use_pack(tool)
    if not st or not asks_on(st): p.log('  %s: %r verb %r' % (what, st and st['msg'][-60:], st and st.get('verb'))); p.idle(); return None
    st = p.at(d, what); p.log('  %s: %r' % (what, st['msg'][-80:]))
    if not st.get('talk') and st.get('verb') != 'X': p.idle()
    return st

BODY = 337                                                          # a creature's body (frame by kind: 5 a cave worm)

def body_aside(p, x, y):
    """a creature killed on (x,y) leaves its body there, the pile's top: U)se and the tools' "On" then reach it, not what lies
    under it (2026-12-19: a cave worm killed on Carver's pod took the last bloom's pick and the pod knife). M)oved aside,
    as take() moves a thing above the one it wants; True if no body is on top any more"""
    for _ in range(3):
        pile = [o for o in p.g.objects()[0] if (o['x'], o['y']) == (x, y) and o['obj'] not in ROOFS]
        if not pile or pile[-1]['obj'] != BODY: return True
        px, py = p.nav.pos(); d = VDIR.get((x - px, y - py))
        if not d: p.log('  body at (%d,%d): not beside it' % (x, y)); return False
        st = p.g.state
        for dd, (dx, dy) in sorted(((k, v) for k, v in ((VDIR[t], t) for t in VDIR)), key=lambda kv: (x + kv[1][0], y + kv[1][1]) == (px, py)):
            p.act('m', d, 'move the body aside'); st = p.key(dd, 'where')
            if 'Blocked' not in st['msg'] and 'nowhere' not in st['msg'] and 'not possible' not in st['msg']: break
            p.idle()
        p.log('  %s aside from (%d,%d): %r' % (pile[-1].get('name', 'body'), x, y, st['msg'][-40:])); p.idle()
    return False

def hd_carver(p):
    """Carver (86): his talk (event 55) leaves 4 wormsbane seeds, the pod knife and a bucket that never empties in a
    dream, a seedling at (25,111) and 12 cave worms; blooming wormsbane keeps the worms off until the pod is ripe
    (frame 3); the knife on it puts Carver there and runs his talk: the rescue (md_use.md §3ab, §3am; md_dream.md §10,
    §11). The seedling's own tile is sand, so one bloom there bars every tile beside it; the worms then circle two
    tiles off and are beaten from inside the ring until each runs at critical (they never strike back). A planted seed
    lies over the pod (DOS links a new thing in ahead of the tile's run) and weighs nothing, so the knife would find the
    plant: with the pod ripe and the worms gone, the last bloom is picked and left to die, then the pod is opened"""
    if tflag(p, CARVER) & 0x80: return True
    if not in_box(p.nav.pos(), CARVER_BOX) and not dream_tp(p, *CARVER_TP, 'to Carver'): return False
    if not count(p, PODKNIFE):
        out = p.talk_to(CARVER, [], 'Carver', yes=True)
        p.log('  Carver: %s' % [(w, t[-120:]) for w, t in (out or [])])
        p.log('  given: seeds %d, knife %d, bucket %s' % (count(p, WSEED), count(p, PODKNIFE), [r['fr'] for r in p.g.objects()[1] if r['obj'] == BUCKET]))
    if not count(p, PODKNIFE): p.issue('route', 'dream: Carver gave no pod knife'); return False
    sneak0 = getattr(p, 'sneak', False); p.sneak = True
    cheb = lambda a, b: max(abs(a[0] - b[0]), abs(a[1] - b[1]))
    try:
        eaten = False; blows = 0; dropped = False; last_min = None; still = 0
        for k in range(5000):
            if p.g.state['L'] != 2 or tflag(p, CARVER) & 0x80: break
            pod = next((o for o in p.g.objects()[0] if o['obj'] == COVERED and (o['x'], o['y']) == GARDEN), None)
            if not pod: eaten = True; break
            if cheb(p.nav.pos(), GARDEN) <= 1 and not body_aside(p, *GARDEN): p.issue('route', 'dream: a body on the pod stays'); break
            wb = wb_at(p, *GARDEN)
            if pod['fr'] >= 3 and wb is None:                                 # ripe, and nothing over it: the knife reaches it
                st = on_pod(p, PODKNIFE, 'the pod knife on the pod')
                if st and st.get('talk'): p._converse(st['talk'], st, [], 'Carver rescued', True)
                break
            worms = [a for a in p.g.actors() if a.get('on') == WORM and a['hp'] > 0]
            hunters = [a for a in worms if a.get('wt') != 7]                  # 7 = FLEE: struck to critical, it runs (md_combat.md §3e)
            clear = pod['fr'] >= 3 and not any(cheb((a['x'], a['y']), GARDEN) <= 8 for a in worms) \
                    and not any(cheb((a['x'], a['y']), GARDEN) <= 20 for a in hunters)   # (one fled within 7 heals and comes back)
            if p.g.state.get('min') != last_min: last_min, still = p.g.state.get('min'), 0
            else: still += 1
            did = False
            if still >= 12: p.key('space', 'nothing moved: the turn passed'); still = 0; did = True
            elif not clear:                                                   # a bloom on the seedling's own tile (sand, 0x21) bars every
                if wb is None: did = wb_tend(p, GARDEN[0], GARDEN[1], 0)      # tile beside it (md_dream.md §10); kept up, a faded one watered,
                elif wb['obj'] == WSEED or wb['fr'] == 0: on_pod(p, BUCKET, 'water on the seedling\'s wormsbane %d/%d' % (wb['obj'], wb['fr'])); did = True
                elif wb.get('q', 99) <= 2:                                    # near its end: no blows (a debt lets the worms move first),
                    p.key('space', 'the bloom fades at the turn'); did = True     # the minute passed; it fades in the sweep and the dream
                                                                              # self, at its dexterity, acts first then: the water (combat.md §8b)
            elif wb is not None and wb['obj'] == WPLANT and wb['fr'] >= 1 and not dropped:   # ripe and the worms gone: the bloom picked and
                st = use_at(p, *GARDEN); p.log('  the last bloom picked: %r' % st['msg'][-60:]); p.idle(); dropped = did = True   # left to die
            if not did:                                                       # the worms near the seedling beaten from inside the ring, the
                x, y = p.nav.pos()                                            # weakest first: struck to critical one runs, and one that ran
                tgt = sorted((a for a in worms if cheb((a['x'], a['y']), GARDEN) <= 2),   # but stays near heals and hunts again, so
                             key=lambda a: (a['hp'], cheb((a['x'], a['y']), (x, y))))     # those are finished off
                adj = [a for a in tgt if cheb((a['x'], a['y']), (x, y)) <= 1]
                if adj:
                    w = adj[0]; p.key('a', 'attack'); p.aim_fire(w['x'] - x, w['y'] - y, 'the worm %d' % w['id']); blows += 1; did = True
                elif tgt:
                    occ = {(a['x'], a['y']) for a in p.g.actors() if a['hp'] > 0}
                    for w in tgt:                                             # a free tile beside the seedling, one step off, beside it
                        opts = [(x + dx, y + dy) for dx in (-1, 0, 1) for dy in (-1, 0, 1) if (dx or dy)
                                and cheb((x + dx, y + dy), GARDEN) == 1 and (x + dx, y + dy) not in occ
                                and p.nav.cost(x + dx, y + dy) is not None and cheb((x + dx, y + dy), (w['x'], w['y'])) <= 1]
                        if opts: p.key(VDIR[(opts[0][0] - x, opts[0][1] - y)], 'to the worm %d' % w['id']); did = True; break
            if not did:
                x, y = p.nav.pos()
                if cheb((x, y), GARDEN) > 1: p.walk(GARDEN[0], GARDEN[1], adj=True)    # back beside the seedling
                else: p.key('space', 'the seedling grows')
            if os.environ.get('MD_CARVER_DBG'):
                p.log('  dbg %d: min %s at %s did %s; wb %s; within 2: %s; msg %r' % (k, p.g.state.get('min'), p.nav.pos(), did, wb and (wb['obj'], wb['fr'], wb.get('q')),
                      sorted((a['id'], a['x'], a['y'], a['hp'], a.get('wt')) for a in worms if cheb((a['x'], a['y']), GARDEN) <= 2), p.g.state['msg'][-50:]))
            if k % 20 == 0:
                p.log('  %d: min %s; the pod frame %d; blows %d; wormsbane on it %s; seeds %d; worms %s' % (k, p.g.state.get('min'), pod['fr'], blows,
                      wb and (wb['obj'], wb['fr'], wb.get('q')), count(p, WSEED),
                      sorted((a['x'], a['y'], a['hp'], a.get('wt')) for a in worms)))
        if eaten: p.issue('dream', 'Carver: the seedling is gone (a worm ate it?): %r' % p.g.state['msg'][-80:])
    finally:
        p.sneak = sneak0
    wake_out(p)
    p.log('  after Carver: L%d %s, his flags 0x%02x' % (p.g.state['L'], p.nav.pos(), tflag(p, CARVER)))
    if not tflag(p, CARVER) & 0x80: p.issue('route', 'dream: Carver not rescued (flags 0x%02x)' % tflag(p, CARVER)); return False
    return True

WELLS, WELLS_TP, WELLS_BOX = 82, (103, 57), (86, 6, 128, 47)
DSTUFF, BERRY, PAINT, SPRAYER, EGUN, EROUNDS, REVOLVER, PROUNDS = 331, 73, 119, 129, 46, 60, 42, 57
WELLS_KIT = (EGUN, EROUNDS, SPRAYER, PAINT, REVOLVER, PROUNDS, 55)        # (55 machete: UHS)

def far_verb(p, verb, x, y, what):
    """a verb on (x,y) through the crosshair, from where the dream self stands (the far-reaching power: md_use.md §2a,
    md_look.md §5.1): the verb, the crosshair walked there, Enter"""
    px, py = p.nav.pos(); p.idle(); st = p.key(verb)
    for _ in range(16):                                              # (the crosshair g_tcur: cx, cy)
        cx, cy = int(st.get('cx', 0)), int(st.get('cy', 0))
        if (cx, cy) == (x - px, y - py): break
        st = p.key('right' if cx < x - px else 'left' if cx > x - px else 'down' if cy < y - py else 'up')
    at = (st.get('cx'), st.get('cy'))
    st = p.key('ret', what); p.log('  %s: %r (crosshair %s, wanted %s)' % (what, st['msg'][-80:], at, (x - px, y - py))); p.idle(); return st

def reach_spot(p, x, y, r):
    """a tile the party can walk to within r of (x,y), the nearest first; None"""
    px, py = p.nav.pos()
    goal = {(x + dx, y + dy) for dx in range(-r, r + 1) for dy in range(-r, r + 1) if (dx or dy) and p.nav.cost(x + dx, y + dy) is not None}
    path = p.nav.route(px, py, goal, limit=40000) if goal else None
    if path is None: return None
    return path[-1] if path else (px, py)

def hd_wells(p):
    """Wells (82): his maze (114,32) holds dreamstuff, each a thing once U)sed (md_use.md §3an), a berry 73 (the
    far-reaching power, §3af) and the green paint; dizzy tiles 465 turn the keys (md_dream.md §4c); UHS: everything
    from the dreamstuff, the paint into the weed sprayer, the sprayer on the invisible ones (monster footprints 145
    become proto martians 364: md_use.md §3al), the elephant gun on the rest; then Wells' talk (events 53, 54)"""
    if tflag(p, WELLS) & 0x80: return True
    if not in_box(p.nav.pos(), WELLS_BOX) and not dream_tp(p, *WELLS_TP, 'to Wells'): return False
    def stuff(): return sorted((o for o in p.g.objects()[0] if o['obj'] == DSTUFF and in_box((o['x'], o['y']), WELLS_BOX)),
                               key=lambda o: abs(o['x'] - p.nav.pos()[0]) + abs(o['y'] - p.nav.pos()[1]))
    tried = set(); sneak0 = getattr(p, 'sneak', False); p.sneak = True    # (the creepers 374 are walked past)
    def beside(x, y, what):
        for _ in range(3):
            p.walk(x, y, adj=True); px, py = p.nav.pos()
            if (x - px, y - py) in VDIR: return VDIR[(x - px, y - py)]
        p.log('  %s: not beside (%d,%d), at %s' % (what, x, y, p.nav.pos())); return None
    for _ in range(30):                                              # every dreamstuff the dream self can stand beside
        todo = [o for o in stuff() if (o['x'], o['y']) not in tried and reach_spot(p, o['x'], o['y'], 1)]
        if not todo: break
        o = todo[0]; tried.add((o['x'], o['y'])); d = beside(o['x'], o['y'], 'dreamstuff')
        if d: st = p.act('u', d, 'dreamstuff'); p.log('  dreamstuff (%d,%d): %r' % (o['x'], o['y'], st['msg'][-60:])); p.idle()
    b = next((o for o in p.g.objects()[0] if o['obj'] == BERRY and in_box((o['x'], o['y']), WELLS_BOX)), None)
    if b and reach_spot(p, b['x'], b['y'], 1):
        d = beside(b['x'], b['y'], 'the berry')
        if d: st = p.act('u', d, 'the berry'); p.log('  the berry: %r' % st['msg'][-90:]); p.idle()
    for o in stuff():                                                # the rest from afar
        if abs(o['x'] - 89) <= 2 and abs(o['y'] - 31) <= 2: continue  # (the pocket's: below)
        spot = reach_spot(p, o['x'], o['y'], 2)
        if not spot: p.log('  dreamstuff (%d,%d): out of reach' % (o['x'], o['y'])); continue
        p.walk(*spot); far_verb(p, 'u', o['x'], o['y'], 'dreamstuff from afar (%d,%d)' % (o['x'], o['y']))
    p.log('  turn %s; the maze now: %s' % (p.g.state.get('mturn', 0), sorted((o['x'], o['y'], o['obj'], o.get('name', '')) for o in p.g.objects()[0]
          if in_box((o['x'], o['y']), WELLS_BOX) and o['obj'] not in (424, 465, 462, 452, 453, 172))))
    p.log('  carried: %s' % sorted((r['obj'], r.get('name'), r['qty']) for r in p.g.objects()[1]))
    me = p.g.state['party'][0]['id']
    def mine(on): return [r for r in p.g.objects()[1] if r['obj'] == on and r.get('own', 1) == me]
    def lying(on): return [o for o in p.g.objects()[0] if o['obj'] == on and in_box((o['x'], o['y']), WELLS_BOX)]
    for on in (SPRAYER, PAINT, REVOLVER, PROUNDS, 49):              # the gear the dreamstuff made, and the paint
        for o in lying(on)[:1]:
            if not mine(on) and reach_spot(p, o['x'], o['y'], 1): take(p, o['x'], o['y'], on)
    r = min(8, p.g.state['party'][0].get('lvl', 1) + 1)              # the far reach: 1 + the level (md_use.md §1; G)et: in sight within 8)
    def far(verb, x, y, what):
        spot = reach_spot(p, x, y, 1) or reach_spot(p, x, y, r)
        if not spot: p.log('  %s: no spot within %d of (%d,%d)' % (what, r, x, y)); return None
        p.walk(*spot); return far_verb(p, verb, x, y, what)
    spot = reach_spot(p, 89, 32, r)                                  # the bag and barrel lie in a pocket walled off (88-91, 30-33)
    if spot: p.walk(*spot); p.idle()                                 # (and the view lists only what is near)
    for o in lying(DSTUFF):
        if abs(o['x'] - 89) <= 2 and abs(o['y'] - 31) <= 2: far('u', o['x'], o['y'], 'the pocket\'s dreamstuff (%d,%d)' % (o['x'], o['y']))
    for o in lying(104)[:1]:                                         # the barrel: opened, its rounds out (md_use.md §3a)
        if o['fr'] == 1: far('u', o['x'], o['y'], 'the barrel')
    for o in lying(EROUNDS)[:1]:
        if not mine(EROUNDS): far('g', o['x'], o['y'], 'the elephant gun rounds')
    for o in lying(89)[:1]:                                          # the carpet bag with the elephant gun
        if not mine(EGUN): far('g', o['x'], o['y'], 'the carpet bag')
    p.log('  the pocket now: %s' % sorted((o['x'], o['y'], o['obj'], o['fr'], o.get('name', '')) for o in p.g.objects()[0] if 87 <= o['x'] <= 92 and 29 <= o['y'] <= 34))
    p.sneak = sneak0
    p.log('  the dream self carries: %s' % sorted((r['obj'], r.get('name'), r['qty'], r.get('in', 0)) for r in p.g.objects()[1] if r.get('own', 1) == me))
    if not mine(SPRAYER) or not mine(PAINT) and not any(r.get('q') for r in mine(SPRAYER)):
        p.issue('item', 'Wells: no sprayer or paint'); return False
    if mine(PAINT):                                                  # rule 48: the paint into the sprayer (the dream self's, not a sleeper's)
        se.to_top(p); st = p.use_pack(PAINT)
        if st and asks_on(st) and se.rows_of(p, SPRAYER, own=me, inside=0): st = p.display_pick(se.rows_of(p, SPRAYER, own=me, inside=0)[0])
        p.log('  the paint On the sprayer: %r' % (st and st['msg'][-80:])); se.to_top(p); p.idle()
    gun = EGUN if mine(EGUN) and mine(EROUNDS) else REVOLVER if mine(REVOLVER) and mine(PROUNDS) else None   # (the bag lies past the reach)
    if not gun: p.issue('item', 'Wells: no gun with rounds'); return False
    p.log('  the gun: %d' % gun)
    ready(p, SPRAYER, 1)
    if not p.talk_to(WELLS, ['invi'], 'Wells'): p.issue('route', 'Wells: not reached'); return False
    def foes(): return [a for a in p.g.actors() if a.get('on') in (145, 364) and a['hp'] > 0 and in_box((a['x'], a['y']), WELLS_BOX)]
    held = SPRAYER; shots = 0; sneak0 = getattr(p, 'sneak', False); p.sneak = True   # (this loop picks the weapon: no general fight on the way)
    for k in range(400):
        fs = foes()
        if not fs: break
        x, y = p.nav.pos(); prints = [a for a in fs if a['on'] == 145]
        want = SPRAYER if prints else gun
        if want != held:                                             # one weapon at a time: the others off first (two hands)
            p.g.objects(); unready(p, me, {SPRAYER, EGUN, REVOLVER, 49} - {want}, 'the hands free'); ready(p, want, 1); held = want
        rng = 2 if held == SPRAYER else 9 if held == EGUN else 5 if held == REVOLVER else 1
        tgt = sorted((a for a in (prints or fs)), key=lambda a: max(abs(a['x'] - x), abs(a['y'] - y)))[0]
        if max(abs(tgt['x'] - x), abs(tgt['y'] - y)) > rng:
            p.walk(tgt['x'], tgt['y'], adj=True); continue
        st0 = p.key('a', 'attack'); st = p.aim_fire(tgt['x'] - x, tgt['y'] - y, '%s at %d (%s)' % ('spray' if held == SPRAYER else 'shoot', tgt['id'], tgt['on'])); shots += 1
        if 'Out of ammunition' in st['msg'] and held == gun and gun != 49: p.log('  %d is out of rounds: the hatchet' % held); gun = 49
        if k % 10 == 5: p.log('  shot %d: %r' % (k, st['msg'][-70:]))
        if k < 3 or os.environ.get('MD_WELLS_DBG'): p.log('  shot %d at (%d,%d) from (%d,%d): after a: verb %r talk %s msg %r; after: verb %r cx %s cy %s msg %r' % (k, tgt['x'], tgt['y'], x, y, st0.get('verb'), st0.get('talk'), st0['msg'][-60:], st.get('verb'), st.get('cx'), st.get('cy'), st['msg'][-80:]))
        if k % 10 == 0: p.log('  %d: %d shots; foes %s; hp %s' % (k, shots, [(a['id'], a['on'], a['x'], a['y'], a['hp']) for a in fs], p.g.state['party'][0]['hp']))
    p.sneak = sneak0
    if foes(): p.issue('fight', 'Wells: foes left %s' % [(a['id'], a['on'], a['hp']) for a in foes()]); return False
    p.log('  the fight: %d shots, the dream self at %s HP' % (shots, p.g.state['party'][0]['hp']))
    p.talk_to(WELLS, [], 'Wells'); wake_out(p)
    p.log('  after Wells: L%d %s, his flags 0x%02x' % (p.g.state['L'], p.nav.pos(), tflag(p, WELLS)))
    return bool(tflag(p, WELLS) & 0x80)

CITY_TP = (106, 61)

def wake_self(p):
    """leave a dream at will: T)alk to yourself (`You try to wake yourself up.`, converse.md "Talking in MD" 3; the
    cluebook: "you simply had to talk to yourself"); not on level 3"""
    p.idle(); p.key('t', 'talk'); st = p.key('ret', 'to yourself')
    p.log('  talk to yourself: %r' % st['msg'][-60:])
    wake_out(p)
    return st['L'] != 2
CITY = ((97, 'Prektesh', ['plag', 'aid', 'forg']), (100, 'Plashef', ['grow']), (101, 'Xaktsesh', ['plag']),
        (98, 'Pukchep', ['plag']), (99, 'Chsheket', ['elys', 'argy']))

def hd_city(p):
    """the Martian city of the first dream (from the hub's teleporter (106,61) to (53,172)): its five Martians, each
    talked to with the walkthrough's words; then a waking teleporter (st 0x24, md_dream.md §5) near (59,99)"""
    p.log('  actor 96 flags 0x%02x (0x10 once 82, 84, 85, 86 are rescued: md_dream.md §8)' % tflag(p, 96))
    if not in_box(p.nav.pos(), (25, 150, 70, 215)) and not dream_tp(p, *CITY_TP, 'to the city'): return False
    for aid, who, words in CITY:
        f0 = tflag(p, aid); r = p.talk_to(aid, words, who)
        p.log('  %s (%d): flags 0x%02x -> 0x%02x; %s' % (who, aid, f0, tflag(p, aid), [(w, (t or '')[:60]) for w, t in (r or [])]))
        if r is None: p.issue('route', 'city: %s not reached' % who)
    wake_self(p)
    p.log('  after the city: L%d %s' % (p.g.state['L'], p.nav.pos()))
    return p.g.state['L'] != 2

def seg_hellasdreams(p, kw):
    """the first dream's rescues (md_walkthrough.md hellasdreams): each wakes the party; the machine again for the next"""
    for who, fn in (('Lenin', hd_lenin), ('Tiffany', hd_tiffany), ('Carver', hd_carver), ('Wells', hd_wells), ('City', hd_city)):
        if p.g.state['L'] != 2 and not dream_enter(p): return
        if not fn(p): return
        p.idle(); p.nav.refresh(); hm_ck(p, 'hd_' + who.lower())

# ---- growing a Martian (md_walkthrough.md pod; md_use.md §3ab, §3ae, §3j, §3ak; the cluebook's "Growing a Martian") ----
CACHE_DOOR, CACHE_SEEDS = (220, 620), ((218, 618), (221, 618), (218, 619), (221, 619))
FERT_AT = ((213, 615), (210, 617))        # the greenhouse: potash 235 in frame 3 nitrogen, 1 phosphorous, 0 potash mixture
POD_BUCKET, FOUNTAIN, POD_SCYTHE, GREENHOUSE_IN = (213, 611), (177, 610), (206, 625), (212, 613)
POD_NEAR = (CACHE_DOOR[0], CACHE_DOOR[1] + 3)                            # where the pod is planted, near the seed cache
OIL, POTASH, SEED, COVERED, BUCKET, UNCON = 124, 235, 252, 251, 160, 291
POD_BLADES = (242, 54, 264, 55, 50, 71, 72)
PREKTESH = 97

def pod_rows(p, obj_n, fr=None):
    return [r for r in p.g.objects()[1] if r['obj'] == obj_n and (fr is None or r.get('fr') == fr) and not r.get('in', 0)]

def use_on(p, row, x, y, what):
    """U)se the carried row (picked in the display) On the tile (x,y) beside the leader; the state after, or None"""
    p.walk(x, y, adj=True); px, py = p.nav.pos(); d = VDIR.get((x - px, y - py))
    if not d: p.log('  %s: not beside (%d,%d), at (%d,%d)' % (what, x, y, px, py)); return None
    p.idle(); p.key('u'); st = p.display_pick(row)
    if not st or not asks_on(st): p.log('  %s: %r verb %r' % (what, st and st['msg'][-60:], st and st.get('verb'))); p.idle(); return None
    st = p.at(d, what); p.log('  %s: %r' % (what, st['msg'][-80:]))
    if st.get('verb') != 'X': p.idle()
    return st

def pod_gear(p):
    """the bucket (213,611), the greenhouse's three mixtures, a blade for the pod, the oil out of the backpack (inside
    the greenhouse first: under its roof nothing is in view from outside)"""
    p.walk(*GREENHOUSE_IN); p.idle()
    if not count(p, BUCKET): take(p, *POD_BUCKET, BUCKET)
    for x, y in FERT_AT:
        for _ in range(3):
            if not on_tile(p, x, y, POTASH): break
            if not take(p, x, y, POTASH): break
    if rows_of(p, OIL) and not pod_rows(p, OIL): take_out(p, OIL, 'the oil out of the backpack')
    if not any(count(p, b) for b in POD_BLADES): take(p, *POD_SCYTHE, 264)
    p.log('  pod gear: %s' % [(r['obj'], r.get('fr'), r.get('name'), r.get('own')) for r in p.g.objects()[1]
                              if r['obj'] in (BUCKET, POTASH, OIL, SHOVEL, 267) + POD_BLADES])
    return count(p, BUCKET) and count(p, SHOVEL) + count(p, 267) and pod_rows(p, OIL) and all(pod_rows(p, POTASH, f) for f in (3, 1, 0))

def pod_seed(p):
    """the seed cache's door (220,620) is rusted shut: the oil on it (md_use.md §3j), the door opened, a healthy seed
    (frame 0) taken"""
    st = use_on(p, pod_rows(p, OIL)[0], *CACHE_DOOR, 'the oil on the cache door') if pod_rows(p, OIL) else None
    p.idle(); p.nav.refresh()                                      # (an automatic door: it opens as you come, not by hand)
    p.walk(CACHE_DOOR[0], CACHE_DOOR[1] + 1); p.idle()
    for _ in range(3):
        if p.nav.pos()[1] <= CACHE_DOOR[1]: break
        p.key('up', 'through the cache door'); p.idle()
    p.nav.refresh(); p.log('  at the cache: %s' % (p.nav.pos(),))
    for x, y in CACHE_SEEDS:
        if pod_rows(p, SEED, 0): break
        if any(o['obj'] == SEED and o['fr'] == 0 for o in p.g.objects()[0] if (o['x'], o['y']) == (x, y)): take(p, x, y, SEED)
    return bool(pod_rows(p, SEED, 0))

def pod_plant(p):
    """dig a hole in dirt (rule 11: map tiles 12, 13, 32-36, 40-63), the seed dropped on it, the dirt pile shovelled onto
    it (rule 15: `You planted the Martian seed.`): the covered seed's place, or None"""
    shovel = SHOVEL if count(p, SHOVEL) else 267
    px0, py0 = p.nav.pos()
    for r in range(2, 14):
        for dx in range(-r, r + 1):
            for dy in (-r, r) if abs(dx) != r else range(-r, r + 1):
                x, y = px0 + dx, py0 + dy
                if p.nav.cost(x, y) is None or any((o['x'], o['y']) == (x, y) for o in p.g.objects()[0]): continue
                lead = p.g.state['party'][0]['id']
                if any(max(abs(a['x'] - x), abs(a['y'] - y)) <= 2 for a in p.g.actors() if a['id'] != lead and a.get('z', p.g.state['L']) == p.g.state['L']): continue
                st = tool_on(p, shovel, x, y, 'dig at (%d,%d)' % (x, y))
                if not st or not on_tile(p, x, y, HOLE): continue
                piles = [(o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] == DIRT and max(abs(o['x'] - x), abs(o['y'] - y)) <= 2]
                drop_at(p, SEED, x, y, 'the seed onto the hole')
                p.log('  the hole %s holds %s; piles %s; seeds in view %s, carried %d; at %s' % ((x, y), [o.get('name') for o in p.g.objects()[0] if (o['x'], o['y']) == (x, y)], piles,
                      [(o['x'], o['y'], o['fr']) for o in p.g.objects()[0] if o['obj'] == SEED and max(abs(o['x'] - x), abs(o['y'] - y)) <= 3], count(p, SEED), p.nav.pos()))
                for qx, qy in piles:
                    spots = [(qx + a, qy + b) for a in (-1, 0, 1) for b in (-1, 0, 1) if (a, b) != (0, 0)
                             and max(abs(qx + a - x), abs(qy + b - y)) == 1 and (qx + a, qy + b) != (x, y) and p.nav.cost(qx + a, qy + b) is not None]
                    if not spots: continue
                    p.walk(*spots[0]); p.idle(); px, py = p.nav.pos()
                    dp, dh = VDIR.get((qx - px, qy - py)), VDIR.get((x - px, y - py))
                    if not dp or not dh: continue
                    st = p.use_pack(shovel)
                    if st and asks_on(st): st = p.at(dp, 'the shovel on the pile')
                    if st and st.get('verb') == 'X': st = p.at(dh, 'the pile onto the seed')
                    p.log('  bury from %s: %r; people near %s' % ((px, py), st and st['msg'][-80:],
                          [(a['id'], a['x'], a['y']) for a in p.g.actors() if max(abs(a['x'] - x), abs(a['y'] - y)) <= 2])); p.idle()
                    if on_tile(p, x, y, COVERED): return (x, y)
                p.issue('route', 'pod: the seed not covered at (%d,%d)' % (x, y)); return None
    p.issue('route', 'pod: nowhere to dig near %s' % ((px0, py0),)); return None

def pod_feed(p, x, y):
    """the three mixtures (rule 37) and the water (rule 42: the bucket filled at the fountain (177,610))"""
    for f, word in ((3, 'nitrogen'), (1, 'phosphorous'), (0, 'potash mixture')):
        rows = pod_rows(p, POTASH, f)
        if rows: use_on(p, rows[0], x, y, 'the %s on the mound' % word)
    for _ in range(2):
        b = pod_rows(p, BUCKET)
        if b and b[0].get('fr') != 1: use_on(p, b[0], *FOUNTAIN, 'the bucket at the fountain')
        b = pod_rows(p, BUCKET)
        if b and b[0].get('fr') == 1: st = use_on(p, b[0], x, y, 'the water on the mound'); break
    c = [o for o in p.g.objects()[0] if o['obj'] == COVERED and (o['x'], o['y']) == (x, y)]
    p.log('  the mound: %s' % [(o['fr'], o.get('q')) for o in c])
    return c and c[0].get('q') == 0x0f

def pod_wait(p, x, y, days=14):
    """the growth (md_use.md §3ab: a frame every 3 days and more): rest in the tent beside it until it is ripe (frame 3)"""
    for k in range(days * 3):
        c = [o for o in p.g.objects()[0] if o['obj'] == COVERED and (o['x'], o['y']) == (x, y)]
        if not c: p.walk(x, y, adj=True); continue
        if c[0]['fr'] >= 3: p.log('  ripe after %d rests: day %s' % (k, p.g.state.get('day'))); return True
        if k % 3 == 0: p.log('  the mound frame %d q 0x%02x, day %s %s' % (c[0]['fr'], c[0].get('q', 0), p.g.state.get('day'), p.g.state.get('time')))
        if max(abs(x - p.nav.pos()[0]), abs(y - p.nav.pos()[1])) > 6: p.walk(x, y, adj=True)
        md_rest(p, force=True)
    p.issue('route', 'pod: not ripe after %d days' % days); return False

def seg_pod(p, kw):
    """grow a Martian body (md_walkthrough.md pod): the seed from the rusted cache, planted, fed and watered, ripe in
    nine days or so; the pod cut; Prektesh told in the dream (`bodi`: his flag 0x10); the body onto the machine's seat
    and the panel: Prektesh in it (actor 33). From a later checkpoint it goes on where that left off"""
    objs = p.g.objects()[0]
    if any(o['obj'] == UNCON for o in objs) or tflag(p, PREKTESH) & 0x08: pod_body(p); return
    ripe = [(o['x'], o['y']) for o in objs if o['obj'] == COVERED and o['fr'] >= 3]
    if ripe:
        if pod_cut(p, *ripe[0]): hm_ck(p, 'pod_cut'); pod_body(p)
        return
    if not pod_gear(p): p.issue('route', 'pod: gear missing'); return
    if not pod_seed(p): p.issue('route', 'pod: no healthy seed'); return
    p.walk(CACHE_DOOR[0], CACHE_DOOR[1] + 2); p.idle()                  # out of the cache: dig in the open nearby
    st = p.key('1', 'the Avatar alone'); p.solo = 'Solo' in st['msg']; p.log('  plant: solo %r' % st['msg'][-30:])
    try: at = pod_plant(p)                                             # (alone: no follower steps onto the pile or the hole)
    finally:
        st = p.key('0', 'party mode'); p.solo = 'Party' not in st['msg']
        if p.solo: p.issue('party', 'party mode refused after planting: %r' % st['msg'][-40:])
        p.nav.refresh()
    if not at: return
    p.log('  the mound tile before the save: %s' % [(o['i'], o['obj']) for o in p.g.objects()[0] if (o['x'], o['y']) == at])
    hm_ck(p, 'pod_planted')
    if not pod_feed(p, *at): p.issue('route', 'pod: the mound not fed and watered at %s' % (at,)); return
    if not pod_wait(p, *at): return
    hm_ck(p, 'pod_ripe')
    if not pod_cut(p, *at): return
    hm_ck(p, 'pod_cut')
    pod_body(p)

def pod_cut(p, x, y):
    """the ripe pod cut (rule 20): the party led a few tiles off, then the Avatar alone beside it (no follower on the pod)"""
    p.walk(x, y + 5, near=2); p.idle()
    loose = lambda b: any(r['obj'] == b and not r.get('in', 0) for r in p.g.objects()[1])   # (use_pack works from a pack: one machete was in
    if not any(loose(b) for b in POD_BLADES):                          # Nellie's bag, the other in the Avatar's hand, 2026-12-23)
        bag = next((b for b in POD_BLADES if count(p, b)), None)
        if bag: take_out(p, bag, 'the blade for the pod out of its bag'); p.idle()
        if not any(loose(b) for b in POD_BLADES): unready(p, 1, POD_BLADES, 'the blade for the pod'); p.idle()
    st = p.key('1', 'the Avatar alone'); p.solo = 'Solo' in st['msg']
    try:
        blade = next((b for b in POD_BLADES if loose(b)), None) or next(b for b in POD_BLADES if count(p, b))
        st = tool_on(p, blade, x, y, 'the blade on the pod')
    finally:
        st2 = p.key('0', 'party mode'); p.solo = 'Party' not in st2['msg']; p.nav.refresh()
    body = [(o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] == UNCON]
    p.log('  the pod: %r; Prektesh flags 0x%02x; a body at %s' % (st and st['msg'][-70:], tflag(p, PREKTESH), body))
    if not body: p.issue('route', 'pod: no unconscious Martian after the cut'); return False
    return True

BODY_WT = 250                                                         # the unconscious Martian (TILEFLAG), tenths of a stone
TILE_WT = {}
def obj_wt(on):
    """a kind's weight in tenths of a stone, from the user's TILEFLAG (bytes 0x1000 on: one per kind)"""
    if not TILE_WT:
        d = open(os.path.join(REF, 'TILEFLAG'), 'rb').read()
        TILE_WT.update({i: d[0x1000 + i] for i in range(1024)})
    return TILE_WT.get(on, 0)

def pod_unload(p, aid, need, bx, by):
    """member aid sets its heaviest loose things down beside (bx,by) until it has room for `need` more; the
    [((x,y), obj_n)] set down"""
    m = next(q for q in p.g.state['party'] if q['id'] == aid)
    room = m.get('lim', 0) - m.get('wt', 0); out = []
    if room >= need: return out
    rows = sorted((r for r in p.g.objects()[1] if r.get('own', 1) == aid and not r.get('in')),
                  key=lambda r: -obj_wt(r['obj']) * (r.get('qty') or 1))
    spots = [(bx + dx, by + dy) for dy in (1, 2, -1) for dx in (-1, 0, 1)
             if (dx, dy) != (0, 0) and p.nav.cost(bx + dx, by + dy) is not None and not any((o['x'], o['y']) == (bx + dx, by + dy) for o in p.g.objects()[0])]
    for r in rows:
        if room >= need or not spots: break
        if r['obj'] in (UNCON, LEAD_BOX) + HOLDERS: continue           # (what is put down on a box goes inside it: the rifle, the tongs and
        n = r.get('qty') or 1; x, y = spots[0]                         # the gloves did, and were left there, the A500 2026-12-23)
        if drop_at(p, r['obj'], x, y, 'set down %s' % r.get('name'), n, own=aid): out.append(((x, y), r['obj'])); room += obj_wt(r['obj']) * n
    p.log('  member %d set down %s, room now %d' % (aid, out, room))
    return out

def pod_box(p):
    """the lead box lying near, with what went into it when it was set down with the rest: taken, and its things out"""
    x, y = p.nav.pos()
    lie = [o for o in p.g.objects()[0] if o['obj'] == LEAD_BOX and max(abs(o['x'] - x), abs(o['y'] - y)) <= 8]
    if count(p, LEAD_BOX) or not lie: return
    try: got_it = take(p, lie[0]['x'], lie[0]['y'], LEAD_BOX, tries=4)
    except NavError as e: p.log('  the lead box: %s' % e); return
    p.log('  the lead box back: %s' % got_it)
    for o, what in ((44, 'the rifle'), (TONGS, 'the tongs'), (38, 'the work gloves'), (TORCH, 'the torches')):
        if any(r['obj'] == o and r.get('in') for r in p.g.objects()[1]): take_out(p, o, '%s out of the lead box' % what)
    arm(p)

def pod_body(p):
    """Prektesh told in the dream (`bodi`: his flag 0x10, md_use.md §3ak case 4), the party woken; the body onto the
    machine's seat (289 at (171,611)) and the panel used: Prektesh's body (scene 5, actor 33's talk)"""
    if not tflag(p, PREKTESH) & 0x10:
        if not dream_enter(p): return False
        if not in_box(p.nav.pos(), (25, 150, 70, 215)) and not dream_tp(p, *CITY_TP, 'to the city'): return False
        r = p.talk_to(PREKTESH, ['bodi'], 'Prektesh')
        p.log('  Prektesh: %s; flags 0x%02x' % ([(w, (t or '')[:70]) for w, t in (r or [])], tflag(p, PREKTESH)))
        if not wake_self(p): p.issue('dream', 'pod: still dreaming after telling Prektesh'); return False
        p.idle(); p.nav.refresh(); hm_ck(p, 'pod_told')
    if not tflag(p, PREKTESH) & 0x10: p.issue('route', 'pod: Prektesh not told (flags 0x%02x)' % tflag(p, PREKTESH)); return False
    bx, by = next(((o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] == UNCON), (None, None))
    if bx is None:                                                     # (woken at the machine: the pod's place is out of view)
        p.walk(*POD_NEAR, near=3); p.idle()
        bx, by = next(((o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] == UNCON), (None, None))
    if bx is None: p.issue('route', 'pod: the body is not in view'); return False
    party = p.g.state['party']
    p.log('  loads: %s' % [(m['id'], m.get('wt'), m.get('lim')) for m in party])
    k, m = max(enumerate(party, 1), key=lambda e: e[1].get('lim', 0) - e[1].get('wt', 0))
    stash = pod_unload(p, m['id'], BODY_WT, bx, by)                       # (the member with most room sets spare things down)
    st = p.key(str(k), 'member %d alone' % k); p.solo = 'Solo' in st['msg']
    take(p, bx, by, UNCON, tries=2)
    p.log('  member %d (%d) alone: %r; the body carried %d' % (k, m['id'], st['msg'][-30:], count(p, UNCON)))
    if not count(p, UNCON):
        st = p.key('0', 'party mode'); p.solo = 'Party' not in st['msg']; p.nav.refresh()
        p.issue('route', 'pod: nobody can lift the body (%s)' % [(q['id'], q.get('wt'), q.get('lim')) for q in p.g.state['party']]); return False
    try:
        if not drop_at(p, UNCON, *HELLAS_SEAT, 'the body onto the seat'): p.issue('route', 'pod: the body not onto the seat'); return False
        st = use_at(p, *HELLAS_CABINET); m = st['msg']; p.log('  the panel: %r' % m[m.rfind('Use-'):][:240])
        for _ in range(40):
            if st.get('talk'):
                out = p._converse(st['talk'], st, ['bye', 'bye', 'job', 'dyin', 'soil', 'alte'], 'Prektesh in his body', True)   # (he falls ill at the first bye; then job)
                for w, t in out[:3] + out[-3:]: p.log('  his talk: %r -> %r' % (w, (t or '')[-160:]))
                break
            if not (st.get('scene') or st.get('cwait')): break
            st = p.key('space', 'the scene')
        st = p.g.state
        for _ in range(12):                                            # (his talk ends in questions of his own: answered to its end)
            if not st.get('talk'): break
            p.log('  the talk goes on: ask=%s askc=%r conv %r' % (st.get('ask'), st.get('askc'), st.get('conv', '')[-200:]))
            st = p.say('bye') if st.get('ask') and not st.get('askc') else p.key('y' if st.get('askc') else 'space', 'his talk')
    finally:
        st2 = p.key('0', 'party mode'); p.solo = 'Party' not in st2['msg']; p.nav.refresh()
    p.idle()
    rejoin(p, 'pod: after the panel')                                  # (`Not everyone is here.`: the carrier walks back to the others first;
                                                                       # the game's solo=, not the list's order: the list began with the
                                                                       # Avatar while the carrier was still alone, the save put her alone
                                                                       # again and the chamber to Elysium refused, the ST and A1200 2026-12-22)
    p.nav.refresh()
    for (x, y), on in stash:                                           # the spare things back
        take(p, x, y, on)
    pod_box(p)
    p33 = p.g.where(33)
    p.log('  after the panel: actor 33 at %s; Prektesh at %s; party %s' % (p33, p.g.where(PREKTESH), [m['id'] for m in p.g.state['party']]))
    if not p33 or p33[2] != 0: p.issue('route', 'pod: Prektesh\'s body (actor 33) not on the surface'); return False
    hm_ck(p, 'pod_done')
    return True

def seg_wellsmap(p, kw):
    """(dev) into the dream, through to Wells' maze: its map and its things"""
    if p.g.state['L'] != 2 and not dream_enter(p): return
    if not in_box(p.nav.pos(), (88, 8, 127, 46)) and not dream_tp(p, 103, 57, 'to Wells'): return
    p.log('  at %s turn %s' % (p.nav.pos(), p.g.state.get('mturn', 0)))
    area_map(p, 86, 6, 128, 47)
    p.log('  things: %s' % sorted((o['x'], o['y'], o['obj'], o['fr'], o.get('q'), o.get('name', '')) for o in p.g.objects()[0] if 86 <= o['x'] <= 128 and 6 <= o['y'] <= 47))
    p.log('  actors: %s' % [(a['id'], a['x'], a['y'], a.get('on'), a['hp']) for a in p.g.actors() if 86 <= a['x'] <= 128 and 6 <= a['y'] <= 47])

def seg_wellsprobe(p, kw):
    """(dev) Wells' maze: can the pocket (88-91, 30-33) be stepped into? each way from its edge tiles"""
    if p.g.state['L'] != 2 and not dream_enter(p): return
    if not in_box(p.nav.pos(), (88, 8, 127, 46)) and not dream_tp(p, 103, 57, 'to Wells'): return
    for sx, sy in ((91, 33), (91, 34)):
        for d in ('up', 'left', 'upleft', 'upright', 'downleft'):
            p.walk(sx, sy); p.idle(); st = p.key(d, 'probe')
            p.log('  from (%d,%d) %s: at %s turn %s msg %r' % (sx, sy, d, p.nav.pos(), st.get('mturn', 0), st['msg'][-50:]))

def seg_citymap(p, kw):
    """(dev) the first dream's Martian city: what can be walked to from its arrival"""
    if p.g.state['L'] != 2 and not dream_enter(p): return
    if not in_box(p.nav.pos(), (25, 150, 70, 215)) and not dream_tp(p, *CITY_TP, 'to the city'): return
    area_map(p, 20, 88, 80, 212)
    p.log('  things: %s' % sorted((o['x'], o['y'], o['obj'], o['fr'], o.get('name', '')) for o in p.g.objects()[0] if o['obj'] in (461, 462, 292, 152, 222, 421, 465, 219)))

def seg_gatecheck(p, kw):
    """dev: Olympus' gate before and after a save and a load (does the save keep event 6's move?)"""
    def gates(when):
        p.walk(708, 498, near=1); p.idle()
        p.log('  %s: gates %s' % (when, [(o['obj'], o['fr'], o['x'], o['y'], o['q']) for o in p.g.objects()[0] if o['obj'] == GATE]))
    gates('before the save')
    se.checkpoint(p, p.g.hd, p.g.out, 'gatetmp'); p.g.key('r', ctrl=True); p.key('1', 'slot 1'); st = p.key('ret', 'restore'); p.nav.refresh()
    p.log('  restored: %r' % st['msg'][-40:]); gates('after the load')

HELLAS_CHAMBER, ELYSIUM_PLACE = (202, 658), (314, 378)    # the chamber piece with q 3 by Hellas, and where it leads (md_levels.md §2)
TEKAPESH, ELYSIUM_DOOR, POWER_UP = 32, (319, 404), 0x10   # (the surface power: actor 115's flag 0x10, md_power.md)
ELYSIUM_GATE = (315, 387)                                 # the city's north gate, two halves (frames 1 and 5): U)se slides the west one aside (md_use.md §3d)

def open_gate(p, at, what):
    """U)se the gate half at `at` from the north (md_use.md §3d: frame 1 becomes 3 and moves a tile west; a locked one
    says so): True once its tile is open to the route"""
    for half in (at, (at[0] + 1, at[1])):                              # (a half drawn two tiles wide covers its neighbour too)
        if p.nav.cost(*at) is not None: return True
        try: p.walk(half[0], half[1] - 1); p.idle()
        except NavError as e: p.log('  %s: %s' % (what, e)); return False
        st = p.act('u', VDIR[(0, 1)], what); p.idle(); p.nav.refresh()
        p.log('  %s: %r; gates %s' % (what, st['msg'][-60:], [(o['fr'], o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] == GATE]))
    return p.nav.cost(*at) is not None

def by(p, at, d=3):
    x, y = p.nav.pos(); return p.g.state['L'] == 0 and max(abs(x - at[0]), abs(y - at[1])) <= d

def seg_elysium(p, kw):
    """Tekapesh's leave for the Elysium machine: the alien chamber by Hellas (q 3; the surface power on) to Elysium, then
    `bett` and Y to Tekapesh (32), who asks only Prektesh's flag 0x04 (the panel set it; Prektesh stays at Hellas): his
    flag 0x04 and the door to the machine (319,404) open (event 11, converse.md)"""
    pod_box(p)                                                         # (left behind by the pod: a run saved before 2026-12-23)
    if flag(p, TEKAPESH, 0x04): p.log('  Tekapesh has agreed already'); return
    if not flag(p, 115, POWER_UP): p.issue('route', 'elysium: the surface power is off'); return
    if not flag(p, 33, 0x04): p.issue('route', 'elysium: Prektesh has no body yet'); return
    if not by(p, ELYSIUM_PLACE, 40):
        if p.g.state['L']: p.issue('route', 'elysium: not on the surface (L%d)' % p.g.state['L']); return
        if not go_level(p, *HELLAS_CHAMBER, 0, 'the chamber to Elysium', there=lambda: by(p, ELYSIUM_PLACE)):
            p.issue('route', 'elysium: the chamber did not lead to Elysium (%s)' % (p.nav.pos(),)); return
    if not open_gate(p, ELYSIUM_GATE, 'the Elysium gate'): p.issue('route', 'elysium: the gate stays shut'); return
    out = p.talk_to(TEKAPESH, ['bett', 'y'], 'Tekapesh', yes=True) or []
    for w, t in out[1:]: p.log('  Tekapesh: %r -> %r' % (w, (t or '')[-200:]))
    door = [(o['fr'], o.get('q')) for o in p.g.objects()[0] if o['obj'] == 152 and (o['x'], o['y']) == ELYSIUM_DOOR]
    p.log('  Tekapesh 0x04 %s; the door at %s: %s' % (flag(p, TEKAPESH, 0x04), ELYSIUM_DOOR, door))
    if not flag(p, TEKAPESH, 0x04): p.issue('talk', 'elysium: Tekapesh did not agree')

# ---- the Elysium dreams (md_walkthrough.md elysiumdreams; md_dream.md §5-§8; the cluebook's Elysium Dream Hall) ----
ELY_SEAT, ELY_CABINET, ELY_HUB = (315, 403), (317, 401), (147, 52)
ELY_TP = dict(earp=(145, 49), clemens=(148, 49), melies=(145, 55), lowell=(148, 55))   # the hall's four teleporters
DREAMERS = dict(lowell=80, melies=81, earp=83, clemens=87)    # (82, 84, 85, 86: the Hellas dreams); all eight: Tekapesh 0x10
MELIES, MELIES_BOX, DSTUFF, FILM_DOOR = 81, (48, 80, 63, 103), 331, 8

# ---- the polar lens towers (md_walkthrough.md towers; md_use.md §3ai rule 38, §3al rules 48-49, §3ak case 6) ----
TIFFANY_P, CARVER_P, CANALS_HOLDER = 46, 48, 118       # the lens, the motor (Edison 57) and the vines (Carver 48): flag 0x80 each;
BROKEN_LENS, TIFF_LENS, MOTOR, VINE, WKILLER, WSPRAYER = 204, 206, 314, 205, 128, 129   # aligned: actor 118's 0x20
LENS_HOLDER, MOTOR_HOLDER, VINE_TOWER = (670, 277), (282, 273), (958, 258)   # the holder each goes on: frame 0 lens, frame 1 motor
BROKEN_LENS_AT, BROKEN_MOTOR_AT, LENS_CABINET = (669, 278), (286, 277), (958, 265)

def pack_rows(p, obj_n): return [r for r in p.g.objects()[1] if r['obj'] == obj_n]

def tw_fetch(p, obj_n, at, what):
    """the broken thing from beside its tower (carried already: nothing to do)"""
    if pack_rows(p, obj_n): return True
    if not walk_to(p, at[0], at[1], what, adj=True): return False
    if not take(p, at[0], at[1], obj_n): p.issue('get', 'towers: no %s at %s' % (what, at)); return False
    p.log('  %s carried: %s' % (what, [(r['own'], r['q']) for r in pack_rows(p, obj_n)])); return True

STACKS = {24, 132, 57, 58, 59, 60, 63, 64, 107, 109, 131, 73, 74, 75, 76, 77, 78}   # (counted as one loose thing)
def loose(p, m):
    """member m's loose things as the pack counts them (converse.md §6c: a script's NEW refuses past 16): a stack one,
    any other kind one each"""
    return sum(1 if (r['obj'] in STACKS or r['qty'] <= 1) else r['qty'] for r in p.g.objects()[1] if r.get('own', 1) == m and not r.get('in', 0))

def to_roomy(p, obj_n, what, near=False, new=None):
    """what a script swaps (DELETE then NEW, onto the carrier) goes to the member with the most room first; near: only
    to one in view, as a script's OBJINPARTY sees (vm_seen: 5 tiles from the leader). new: the kind the script makes,
    whose weight the carrier must also have room for (2026-12-22: the camera went to no one, Sherman `carrying too much
    already`, and Hearst's plate onto the Avatar's full pack came to nothing)"""
    r = [x for x in pack_rows(p, obj_n) if not x.get('in', 0)]
    if not r: return
    ids = [m['id'] for m in p.g.state['party']]
    if near:
        x, y = p.nav.pos(); pos = {a['id']: (a['x'], a['y']) for a in p.g.actors()}
        ids = [m for m in ids if m == 1 or (m in pos and max(abs(pos[m][0] - x), abs(pos[m][1] - y)) <= 4)]
    have = {m: loose(p, m) for m in ids}
    ld = {m['id']: (m.get('wt', 0), m.get('lim', 0)) for m in p.g.state['party']}
    holder = r[0]['own']; w = obj_wt(obj_n); need = max(0, obj_wt(new) - w) if new else 0
    fits = lambda m: ld.get(m, (0, 0))[1] - ld.get(m, (0, 0))[0] >= need + (0 if m == holder else w)
    p.log('  loose things: %s; loads %s; %s on %d' % (have, {m: ld.get(m) for m in ids}, what, holder))
    if holder in have and have[holder] < 14 and fits(holder): return
    for m in sorted((m for m in ids if m != holder and have[m] < 14 and fits(m)), key=lambda m: (have[m], m)):
        give_to(p, obj_n, m); p.idle()
        if any(x['own'] == m for x in pack_rows(p, obj_n)): return
    p.log('  %s: no one in view has room for it and what it becomes' % what)

def tw_edison(p):
    """Edison (57) mends the broken motor (quality 0x02): `moto`, Y; a full pack and he keeps it until asked again"""
    r = pack_rows(p, MOTOR)
    if r and not (r[0]['q'] & 0x02): return True
    e = p.g.where(EDISON)
    if not e or e[2] != 0: p.issue('route', 'towers: Edison not on the surface (%s)' % (e,)); return False
    if not walk_to(p, e[0], e[1], 'to Edison', adj=True): return False
    to_roomy(p, MOTOR, 'the broken motor')
    for words in (['moto', 'y'], ['moto'], ['name']):
        out = p.talk_to(EDISON, words, 'Edison', yes=True) or []
        for w, t in out[1:]: p.log('  Edison: %r -> %r' % (w, (t or '')[-160:]))
        r = pack_rows(p, MOTOR); p.log('  the motor after Edison: %s' % [(x['own'], x['q']) for x in r])
        if r and not r[0]['q'] & 0x02: return True
    p.issue('talk', 'towers: Edison did not mend the motor'); return False

def tw_tiffany(p):
    """Tiffany (46) makes a new lens from the broken one, by day only: `brok` (or `lens`), Y"""
    if pack_rows(p, TIFF_LENS): return True
    if not pack_rows(p, BROKEN_LENS): p.issue('item', 'towers: no broken lens for Tiffany'); return False
    h = p.g.state['min'] // 60
    if not 7 <= h < 17: morning(p, 'Tiffany works by day')
    t = p.g.where(TIFFANY_P)
    if not t or t[2] != 0: p.issue('route', 'towers: Tiffany not on the surface (%s)' % (t,)); return False
    if not walk_to(p, t[0], t[1], 'to Tiffany', adj=True): return False
    to_roomy(p, BROKEN_LENS, 'the broken lens')
    for words in (['brok', 'y'], ['lens', 'y'], ['fix', 'lens', 'y']):
        out = p.talk_to(TIFFANY_P, words, 'Tiffany', yes=True) or []
        for w, x in out[1:]: p.log('  Tiffany: %r -> %r' % (w, (x or '')[-160:]))
        if pack_rows(p, TIFF_LENS): return True
    p.issue('talk', 'towers: Tiffany made no lens'); return False

def tw_install(p, obj_n, at, aid, what):
    """U)se the tool On its lens holder (rule 38): flag 0x80 of aid"""
    if flag(p, aid, 0x80): return True
    rows = [r for r in pack_rows(p, obj_n) if not r.get('in', 0)]
    if not rows: p.issue('item', 'towers: no %s to install' % what); return False
    for _ in range(3):
        if not walk_to(p, at[0], at[1], what, adj=True): return False
        rows = [r for r in pack_rows(p, obj_n) if not r.get('in', 0)]  # (looked up again: a fight on the way deals the packs anew)
        st = use_on(p, rows[0], at[0], at[1], what) if rows else None
        if flag(p, aid, 0x80): break
        p.log('  %s: with %s, %r' % (what, [(r['own'], r['q']) for r in rows], st and st['msg'][-60:])); p.idle(); se.gather(p)
    if not flag(p, aid, 0x80): p.issue('use', 'towers: %s not installed: %r' % (what, st and st['msg'][-100:])); return False
    return True

def tw_vines(p):
    """the weed sprayer, filled with weed killer (rule 48), On a vine at the vine tower (rule 49): Carver's flag 0x80"""
    if flag(p, CARVER_P, 0x80): return True
    if not walk_to(p, VINE_TOWER[0], VINE_TOWER[1], 'the vine tower', adj=True): return False
    for _ in range(6):
        if flag(p, CARVER_P, 0x80): break
        gun = [r for r in pack_rows(p, WSPRAYER) if not r.get('in', 0)]
        if not gun: p.issue('item', 'towers: no weed sprayer'); return False
        if not gun[0]['qty'] or gun[0]['q'] != 0:
            killer = [r for r in pack_rows(p, WKILLER) if not r.get('in', 0)]
            if not killer: p.issue('item', 'towers: no weed killer'); return False
            p.key('u'); st = p.display_pick(killer[0])
            if st and asks_on(st): st = p.display_pick(gun[0])
            p.log('  weed killer into the sprayer: %r' % (st and st['msg'][-80:])); p.idle(); continue
        px, py = p.nav.pos()
        vines = sorted(((o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] == VINE), key=lambda t: max(abs(t[0] - px), abs(t[1] - py)))
        if not vines: p.issue('use', 'towers: no vine near %s' % ((px, py),)); return False
        x, y = vines[0]
        use_on(p, gun[0], x, y, 'the sprayer on the vine (%d,%d)' % (x, y))
    p.log('  Carver 0x80: %s' % flag(p, CARVER_P, 0x80))
    if not flag(p, CARVER_P, 0x80): p.issue('use', 'towers: the vines stay'); return False
    return True

def tw_align(p):
    """the lenses' panel (a cabinet of quality 6, md_use.md §3ak case 6): the time of day as hhmm aligns them (Lowell:
    `entering the approximate time of day`): actor 118's flag 0x20, the scene (ice melts), a talk with actor 5"""
    if flag(p, CANALS_HOLDER, 0x20): return True
    x, y = LENS_CABINET
    if not walk_to(p, x, y, 'the lenses\' panel', adj=True): return False
    px, py = p.nav.pos(); d = VDIR.get((x - px, y - py))
    st = p.act('u', d, 'the lenses\' panel'); p.log('  the panel: %r' % st['msg'][-80:])
    if not st.get('mantra'): p.issue('use', 'towers: no Alignment coordinate: prompt (%r)' % st['msg'][-80:]); p.idle(); return False
    m = p.g.state['min']; st = p.g.type('%d%02d' % (m // 60, m % 60)); p.log('  aligned at %02d:%02d: %r' % (m // 60, m % 60, st['msg'][-120:]))
    for _ in range(40):                                                # the scene (MIDGAME6), then actor 5's talk
        st = p.g.state
        if st.get('scene') or st.get('cwait'): p.key('space', 'the scene'); continue
        if st.get('talk'): p.key('esc', 'the talk'); continue
        break
    p.idle()
    if not flag(p, CANALS_HOLDER, 0x20): p.issue('use', 'towers: the lenses are not aligned'); return False
    return True

def seg_towers(p, kw):
    """the three polar lens towers mended (Peary, Lowell): the broken motor from (286,277) to Edison, the broken lens
    from (669,278) to Tiffany, each installed on its holder; the vines killed; the lenses' panel set to the time of day"""
    if flag(p, CANALS_HOLDER, 0x20): p.log('  the lenses are aligned already'); return
    if p.g.state['L'] == 0 and (count(p, 59) + count(p, 60) < 30 or not any(r['id'] == 1 and (r['obj'] in AMMO or r['obj'] in MELEE) for r in p.g.ready)):
        restock(p)                                                      # (the mine took the last rounds and the dreams the gun out of his hand:
        if not flag(p, EDISON, 0x80) and not pack_rows(p, MOTOR): via_chamber(p, ELYSIUM_PLACE, 'back to Elysium for the motor')   # he boxed the
    if not flag(p, EDISON, 0x80) and not tw_fetch(p, MOTOR, BROKEN_MOTOR_AT, 'the broken motor'): return
    if not flag(p, TIFFANY_P, 0x80) and not pack_rows(p, TIFF_LENS) and not tw_fetch(p, BROKEN_LENS, BROKEN_LENS_AT, 'the broken lens'): return
    hm_ck(p, 'tw_parts')
    if not flag(p, EDISON, 0x80) and not tw_edison(p): return
    if not flag(p, TIFFANY_P, 0x80) and not tw_tiffany(p): return
    hm_ck(p, 'tw_mended')
    if not tw_install(p, MOTOR, MOTOR_HOLDER, EDISON, 'the motor'): return
    if not tw_install(p, TIFF_LENS, LENS_HOLDER, TIFFANY_P, 'the lens'): return
    if not tw_vines(p): return
    hm_ck(p, 'tw_fixed')
    if not tw_align(p): return
    hm_ck(p, 'tw_done')
    p.log('  the ruby lenses are aligned: the ice melts')

# ---- the metal woman (md_walkthrough.md metalwoman; md_use.md §3ao rules 65, 73, §3ak case 4) ----
CAMERA, PLATE, PHOTO, AZURITE, HEARTSTONE, METALWOMAN, RCHIPS = 184, 32, 185, 425, 426, 287, 449
HEARST, MELIES_P, CUTTER, CHSHEKET, SHERMAN = 52, 43, 117, 6, 5
CAMERA_AT, ICE_HOLE, CHIP_BODY, MWOMAN_AT, CUTTER_AT = (613, 472), (318, 280), (132, 26), (122, 20), (134, 25)

def together(p):
    """every member within reach of a hand-over (3): passed turns, else the far ones fetched in solo mode (a follower
    can stop short of a corridor: Carnegie's yard, 2026-12-19, where the cannonballs' room was made by hand-overs
    that all said `Out of range!`)"""
    if se.gather(p): return True
    if getattr(p, 'solo', False): return False
    return se.fetch(p, p.walk, r=3)

def make_room(p, who=1, keep=13, spare=()):
    """member who's pack under 16 loose things (converse.md §6c: a script's NEW onto a full pack refuses; Hearst gives
    the azurite to the Avatar himself): loose things of his but the tools the route needs go to the roomiest member in
    view, one kind at a time"""
    x, y = p.nav.pos(); pos = {a['id']: (a['x'], a['y']) for a in p.g.actors()}
    near = [m['id'] for m in p.g.state['party'] if m['id'] != who and m['id'] in pos and max(abs(pos[m['id']][0] - x), abs(pos[m['id']][1] - y)) <= 4]
    full = set()                                         # members who refused (`carrying too much already`: 16 things with what
    for _ in range(24):                                  # their bags hold, or strength x 20, md_move.md §4) (the Avatar held 30
        if loose(p, who) <= keep or not near: break      # things on the ST run, 2026-12-19; the same saber offered to Sherman
        rows = [r for r in p.g.objects()[1] if r.get('own', 1) == who and not r.get('in', 0) and r['obj'] not in spare]
        if not rows: break                               # 24 times on the A1200, 2026-12-22)
        ok = [m for m in near if m not in full]
        if not ok: p.log('  make room: everyone near refused'); break
        to = min(ok, key=lambda m: loose(p, m))
        if loose(p, to) >= 14: p.log('  make room: no one near has room'); break
        r = rows[-1]; n0 = loose(p, who)
        se.give_one(p, r['obj'], who, to); p.idle()
        if loose(p, who) >= n0:
            if 'carrying too much' in p.g.state['msg'][-50:]: full.add(to)
            else: spare = tuple(spare) + (r['obj'],)
    bags = [r for r in p.g.objects()[1] if r.get('own', 1) == who and not r.get('in', 0) and r['obj'] in (80, 89)]
    for _ in range(8):                                   # no one has room: spare things into the member's own backpack or carpet bag
        if loose(p, who) <= keep or not bags: break      # (a script's NEW counts loose things only, under 16: se_vm_new; the
        rows = [r for r in p.g.objects()[1] if r.get('own', 1) == who and not r.get('in', 0)   # A1200 2026-12-22: Hearst kept the
                and r['obj'] not in spare + HOLDERS + DONE_WITH]           # azurite from 17 loose things)
        if not rows: break
        r = rows[-1]; n0 = loose(p, who)
        st = se.move_pick(p, r, 'into the bag: %s' % r.get('name'))
        if st is not None: st = p.display_pick(bags[0]); se.to_top(p)
        p.log('  into the %s: %s: %r' % ('backpack' if bags[0]['obj'] == 80 else 'carpet bag', r.get('name'), st and st['msg'][-50:]))
        p.idle()
        if loose(p, who) >= n0: spare = tuple(spare) + (r['obj'],)
    floor = max(keep, 15)                                # (a script's NEW takes up to 15 loose things: no more is left behind)
    if loose(p, who) > floor:                            # no one has room (`carrying too much already`): the pod chapter's tools,
        x, y = p.nav.pos()                               # done with, are left on the ground (the A1200 2026-12-22: Hearst kept
        taken = {(a['x'], a['y']) for a in p.g.actors()} | {(o['x'], o['y']) for o in p.g.objects()[0]}   # the azurite, every pack full)
        spots = [(x + dx, y + dy) for dx, dy in VDIR if p.nav.cost(x + dx, y + dy) is not None and (x + dx, y + dy) not in taken]
        p.log('  make room: setting down on %s' % spots[:3])           # (a tile a member stands on: `That is not possible.`)
        mine = [r for r in p.g.objects()[1] if r.get('own', 1) == who and not r.get('in', 0)]
        for r in [r for r in mine if r['obj'] not in STACKS and (r.get('qty') or 1) > 2 and r['obj'] not in spare]:
            n = min((r.get('qty') or 1) - 2, loose(p, who) - floor)     # first a pile counted one by one (the ship's 8 wool overcoats
            if n > 0 and spots:                                         # on the Avatar: 8 of his 20 loose things), two kept
                drop_at(p, r['obj'], *spots[0], 'left behind: %d %s' % (n, r.get('name')), n, own=who); p.idle()
        mine = [r for r in p.g.objects()[1] if r.get('own', 1) == who and not r.get('in', 0)]
        blades = [r for r in mine if r['obj'] in MELEE]                 # then a spare blade, one kept (`for when the rounds run out`)
        for r in [r for r in mine if r['obj'] in DONE_WITH] + sorted(blades, key=lambda r: MELEE.index(r['obj']))[1:]:
            if loose(p, who) <= floor or not spots: break
            drop_at(p, r['obj'], *spots[0], 'left behind: %s' % r.get('name'), r.get('qty') or 1, own=who); p.idle()
    p.log('  make room: %d has %d loose things' % (who, loose(p, who)))

DONE_WITH = (160, 264, 242)                              # the pod chapter's bucket, scythe and knife: no later chapter uses them

def ground_take(p, obj_n, what, r=2):
    """a thing a script made at the feet (its NEW onto a full pack: converse.md §6c) picked up, room made first"""
    x, y = p.nav.pos(); L = p.g.state['L']
    o = next((o for o in p.g.objects()[0] if o['obj'] == obj_n and o.get('z', L) == L and max(abs(o['x'] - x), abs(o['y'] - y)) <= r), None)
    if not o: return False
    p.log('  %s lies at %s: making room to take it' % (what, (o['x'], o['y'])))
    make_room(p, 1); shed(p, obj_wt(obj_n) + 5)
    take(p, o['x'], o['y'], obj_n); p.idle()
    return bool(count(p, obj_n))

def talk_where(p, aid, words, name, hand=None, first=None):
    """walk to actor aid wherever it stands (this level) and talk; the replies. hand: (obj_n, what) the script takes,
    given first to a member in view with room"""
    a = p.g.where(aid)
    if not a or a[2] != p.g.state['L']: p.issue('route', '%s not on L%d (%s)' % (name, p.g.state['L'], a)); return None
    if not walk_to(p, a[0], a[1], 'to ' + name, adj=True): return None
    together(p); p.idle()                                             # a script's OBJINPARTY sees only members in view (vm_seen, 5 tiles)
    if hand: to_roomy(p, hand[0], hand[1], near=True, new=hand[2] if len(hand) > 2 else None); p.idle()
    if first: first()
    out = p.talk_to(aid, words, name, yes=True) or []
    for w, t in out[1:]: p.log('  %s: %r -> %r' % (name, w, (t or '')[-170:]))
    return out

def on_island(p):
    x, y = p.nav.pos(); return p.g.state['L'] == 0 and x < 682 and 420 < y < 514

def to_island(p):
    """onto Olympus Mons' island (Hearst's house, the summit), walled off from the colony: down the colony's stairs
    into the canal tunnel, up its west stairs (the radium's way, seg_hellasmachine)"""
    if on_island(p): return True
    if p.g.state['L'] == 0: via_chamber(p, COLONY_STAIRS, 'to the colony')
    if p.g.state['L'] == 0 and not change_level(p, COLONY_STAIRS, 4, 'down into the canal tunnel'): return False
    if p.g.state['L'] == 4 and not change_level(p, TUNNEL_WEST, 0, 'up onto the island'): return False
    if p.nav.pos() == (ISLAND_STAIRS[0] - 1, ISLAND_STAIRS[1]): off_stairs(p, ('up', 'up'), 'off the island\'s stairs')
    ok = on_island(p)
    if not ok: p.issue('route', 'not on Olympus Mons\' island: L%d %s' % (p.g.state['L'], p.nav.pos()))
    return ok

def off_island(p):
    """back off the island to the colony: its stairs down, the tunnel's east stairs up"""
    if not on_island(p): return True
    if not change_level(p, ISLAND_STAIRS, 4, 'down off the island'): return False
    return change_level(p, TUNNEL_EAST, 0, 'up into the colony')

EAST_AMMO = ((890, 634, CRATE), (891, 634, CRATE), (891, 637, CRATE), (897, 635, TRUNK))   # by the east chamber (845,661): rifle and pistol rounds
COLONY_AMMO = ((717, 450, None), (733, 459, 83), (733, 461, 87), (707, 469, None))   # Olympus' houses: rifle rounds in a
        # backpack and a brass chest (83), pistol rounds in a steamer trunk (87) and a small pouch (mksave); the chest and the
        # trunk are shut (frame 1): U)se opens them and what they hold comes out (md_use.md §3a)

CH_AT = {1: (202, 661), 2: (845, 661), 3: (314, 378), 4: (717, 506)}  # where a chamber piece of quality q leads (md_levels.md §2)
CH_PIECE = {1: {3: (202, 658), 4: (205, 658), 2: (205, 661)},          # each chamber's pieces by the chamber they lead to (mksave)
            2: {3: (842, 658), 4: (845, 658), 1: (842, 661)},
            3: {4: (317, 378), 1: (314, 381), 2: (317, 381)},
            4: {3: (714, 506), 1: (714, 509), 2: (717, 509)}}

def cheb(a, b): return max(abs(a[0] - b[0]), abs(a[1] - b[1]))

SUMMIT_FOOT = (624, 487)                                  # open ground below the summit, where the whole party can fight

def draw_out(p, at, what, quiet=12, turns=80):
    """wait on open ground at `at` and fight what comes: the summit's egg hatches its proto martians as the party nears
    (md_eggs.md §2; damage 10, reach 3, so they strike over the cliffs at a lone climber); fought here, by everyone"""
    if not walk_to(p, at[0], at[1], what): return False
    still = 0
    for _ in range(turns):
        if p.foes(): p.fight(); p.heal_up(); still = 0; continue
        still += 1
        if still >= quiet: break
        p.key('space', 'wait for ' + what)
    p.rest_if_hurt()
    p.log('  %s: drawn out at %s; party %s' % (what, p.nav.pos(), ' '.join('%d:%d/%d' % (m['id'], m['hp'], m['max']) for m in p.g.state['party'])))
    return True

def via_chamber(p, goal, what):
    """through the alien chambers (md_levels.md §2; the surface power on) when that saves a long walk to goal: from the
    chamber nearest the party, the piece for the chamber nearest goal; True when it took the party there"""
    if p.g.state['L'] != 0 or on_island(p) or not flag(p, 115, POWER_UP): return False
    pos = p.nav.pos()
    src = min(CH_AT, key=lambda c: cheb(pos, CH_AT[c])); dst = min(CH_AT, key=lambda c: cheb(goal, CH_AT[c]))
    if src == dst or cheb(pos, CH_AT[src]) + cheb(CH_AT[dst], goal) + 40 >= cheb(pos, goal): return False
    h = p.g.state['min'] // 60
    if not getattr(p, 'tough', False) and not 7 <= h < 17: morning(p, what + ': by day')   # (the night's cold wounds the walkers, md_rest.md §10a)
    ok = go_level(p, *CH_PIECE[src][dst], 0, '%s: the chamber %d to %d' % (what, src, dst), there=lambda: by(p, CH_AT[dst]))
    if not ok: p.log('  %s: the chamber %d did not lead to %d (%s)' % (what, src, dst, p.nav.pos()))
    return ok

def restock(p, want=40, rifle=30):
    """rounds from Olympus' houses (MD has no theft rule) for the guns, when the party carries fewer than want rounds
    or fewer than `rifle` rifle rounds: opened or searched out onto the tile, taken, then each gun readied (arm)"""
    if count(p, 59) + count(p, 57) >= want and count(p, 59) >= rifle: arm(p); return True   # (the rifle's rounds: the Avatar's gun)
    if not on_island(p) and p.g.state['L'] == 0: via_chamber(p, COLONY_STAIRS, 'restock')
    if on_island(p) or p.g.state['L'] != 0: p.log('  restock: not in the colony'); return False
    for x, y, holder in COLONY_AMMO:
        try:
            box = holder and on_tile(p, x, y, holder)
            if box and box[0].get('fr') == 1: open_at(p, x, y, holder)
            elif not holder: search_at(p, x, y)
        except NavError as e: p.log('  restock: %s' % e); continue
        for a in (59, 57):
            while any(o['obj'] == a and (o['x'], o['y']) == (x, y) for o in p.g.objects()[0]):
                if not take(p, x, y, a): break
    if count(p, 59) + count(p, 57) < want or count(p, 59) < rifle:     # Olympus' boxes emptied: the cache by the east chamber
        via_chamber(p, EAST_AMMO[0][:2], 'restock east')               # (four boxes, some 250 rounds; one crate nailed: the pry bar)
        if cheb(p.nav.pos(), EAST_AMMO[0][:2]) < 60:
            try: walk_to(p, EAST_AMMO[0][0], EAST_AMMO[0][1], 'to the east cache', adj=True)   # (the boxes listed only near: the 40 x 40 window)
            except NavError as e: p.log('  restock east: %s' % e)
            p.log('  restock east: at %s, the boxes %s' % (p.nav.pos(), [(o['x'], o['y'], o['obj'], o.get('fr')) for o in p.g.objects()[0]
                                                                     if any(cheb((o['x'], o['y']), b[:2]) == 0 for b in EAST_AMMO)]))
            for x, y, holder in EAST_AMMO:
                try:
                    box = on_tile(p, x, y, holder)
                    if box and box[0].get('fr') == 2 and holder == CRATE and count(p, PRYBAR): tool_on(p, PRYBAR, x, y, 'pry the crate at (%d,%d)' % (x, y))
                    box = on_tile(p, x, y, holder)
                    if box and box[0].get('fr') == 1: open_at(p, x, y, holder)
                    elif box and box[0].get('fr') == 0 and not any((o['x'], o['y']) == (x, y) and o['obj'] in (57, 58, 59) for o in p.g.objects()[0]):
                        search_at(p, x, y)                                 # open already: what it held may be inside again (a save
                except NavError as e: p.log('  restock east: %s' % e); continue   # before 2026-12-19 wrote searched-out things back in)
                for a in (59, 57, 58):                                             # (58: the shells, for Nellie's Belgian combine)
                    while any(o['obj'] == a and (o['x'], o['y']) == (x, y) for o in p.g.objects()[0]):
                        if not take(p, x, y, a): break
        else: p.log('  restock east: not there (%s)' % (p.nav.pos(),))
    if count(p, TORCH) < 6 and not count(p, LAMP_OIL) and p.g.state['L'] == 0 and cheb(p.nav.pos(), COLONY_TORCHES) < 40:
        try:
            box = on_tile(p, *COLONY_TORCHES, CRATE)
            if box and box[0].get('fr') == 1: open_at(p, *COLONY_TORCHES, CRATE)
            for _ in range(2):
                if not any(o['obj'] == TORCH and (o['x'], o['y']) == COLONY_TORCHES for o in p.g.objects()[0]): break
                if not take(p, *COLONY_TORCHES, TORCH): break
        except NavError as e: p.log('  restock torches: %s' % e)
    p.log('  restock: rifle rounds %d, pistol rounds %d, torches %d' % (count(p, 59), count(p, 57), count(p, TORCH)))
    arm(p)
    return count(p, 59) + count(p, 57) > 0

def mw_hearted(p):
    """the heart stone is in the metal woman already (her quality bit 1, rule 65): carried, or lying with it (a run
    resumed from mw_carried went back for the azurite, the A1200 2026-12-22)"""
    return any(r['obj'] == METALWOMAN for r in p.g.objects()[1]) or any(o['obj'] == METALWOMAN and o.get('q', 0) & 1 for o in p.g.objects()[0])

def mw_gem(p):
    """the azurite from Hearst (52): the camera from the Olympus summit for the plate (`came`), the plate developed by
    Melies (43, `deve`) into the photograph, the photograph for the gem (`phot`)"""
    if pack_rows(p, AZURITE) or pack_rows(p, HEARTSTONE) or mw_hearted(p): return True
    if not pack_rows(p, PLATE) and not pack_rows(p, PHOTO):
        if not pack_rows(p, CAMERA):
            restock(p)                                                 # the summit's proto martians strike from 3 tiles, over its cliffs
            if not to_island(p): return False
            draw_out(p, SUMMIT_FOOT, 'the summit\'s proto martians')
            if not tw_fetch(p, CAMERA, CAMERA_AT, 'the camera'): return False
            hm_ck(p, 'mw_camera')
        h = p.g.state['min'] // 60
        if not 8 <= h < 18: morning(p, 'Hearst by day')
        if not to_island(p): return False
        talk_where(p, HEARST, ['came', 'y'], 'Hearst', hand=(CAMERA, 'the camera', PLATE))
        if not pack_rows(p, PLATE): ground_take(p, PLATE, 'the plate')        # (onto a full pack: at the feet, converse.md §6c)
        if not pack_rows(p, PLATE): p.issue('talk', 'metal woman: Hearst gave no plate'); return False
        hm_ck(p, 'mw_plate')
    if not pack_rows(p, PHOTO):
        if not off_island(p): return False
        via_chamber(p, ELYSIUM_PLACE, 'to Melies')                     # (the walk there crosses cactus, planthers and the night's cold)
        h = p.g.state['min'] // 60
        if not 8 <= h < 18: morning(p, 'Melies by day')
        if by(p, ELYSIUM_PLACE, 40) and not open_gate(p, ELYSIUM_GATE, 'the Elysium gate'): p.issue('route', 'metal woman: the Elysium gate stays shut'); return False
        talk_where(p, MELIES_P, ['deve', 'y'], 'Melies', hand=(PLATE, 'the plate', PHOTO))
        if not pack_rows(p, PHOTO): ground_take(p, PHOTO, 'the photograph')
        if not pack_rows(p, PHOTO): p.issue('talk', 'metal woman: Melies developed no photograph'); return False
    hm_ck(p, 'mw_photo')
    h = p.g.state['min'] // 60
    if not 8 <= h < 18: morning(p, 'Hearst by day')
    if not to_island(p): return False
    keep = (TINDER, LANTERN, LIT_LANTERN, TORCH, LIT_TORCH, PRYBAR, TONGS, PHOTO, 59, 57)
    talk_where(p, HEARST, ['phot', 'y'], 'Hearst', hand=(PHOTO, 'the photograph', AZURITE), first=lambda: make_room(p, 1, spare=keep))
    if not pack_rows(p, AZURITE):                                      # (`I'll just keep it here`: the Avatar's pack full; room, then ask again)
        make_room(p, 1, keep=10, spare=keep); shed(p, obj_wt(AZURITE) + 5)
        talk_where(p, HEARST, ['phot', 'y'], 'Hearst again')
    if not pack_rows(p, AZURITE): ground_take(p, AZURITE, 'the azurite')
    if not pack_rows(p, AZURITE): p.issue('talk', 'metal woman: Hearst gave no azurite'); return False
    return True

def mw_heartstone(p):
    """down the hole in the ice to the polar lab; the radium chips from the body by Cutter (the tongs) On Cutter (rule
    73: his flag 0x08); `fash`: he cuts the azurite into a heart stone"""
    if pack_rows(p, HEARTSTONE) or mw_hearted(p): return True
    if not off_island(p): return False
    if p.g.state['L'] == 0: via_chamber(p, ICE_HOLE, 'to the hole in the ice')
    if p.g.state['L'] != 4 and not go_level(p, ICE_HOLE[0], ICE_HOLE[1], 4, 'the hole in the ice'): p.issue('route', 'metal woman: not down the hole in the ice'); return False
    if not flag(p, CUTTER, 0x08):
        if not pack_rows(p, RCHIPS):
            if not tongs_on(p): return False
            search_at(p, *CHIP_BODY)
            take(p, CHIP_BODY[0], CHIP_BODY[1], RCHIPS)
        rows = [r for r in pack_rows(p, RCHIPS) if not r.get('in', 0)]
        if not rows: p.issue('item', 'metal woman: no radium chips'); return False
        c = p.g.where(CUTTER) or (CUTTER_AT[0], CUTTER_AT[1], 4)
        use_on(p, rows[0], c[0], c[1], 'the radium chips on Cutter')
        tongs_on(p, False)
        stow_radium(p)                                                 # (he takes one chip of the three)
        if not flag(p, CUTTER, 0x08): p.issue('use', 'metal woman: Cutter has no radium'); return False
    to_roomy(p, AZURITE, 'the azurite')
    talk_where(p, CUTTER, ['fash', 'azur'], 'Cutter')
    if not pack_rows(p, HEARTSTONE): p.issue('talk', 'metal woman: Cutter cut no heart stone'); return False
    return True

def carry_heavy(p, x, y, obj_n, need, what):
    """G)et a thing heavier than the leader can take (md_look.md §3: the leader's room is strength x 20; the metal woman
    weighs 250): the member with the most room, in solo, D)rops loose things of his beside it until `need` is free (a
    hand-over by M)ove needs both members here, on a lit tile within 4 of the leader, se_move.md §5: in a dark lab with
    one torch, seldom), takes it himself; in party mode again the Avatar picks up what was dropped"""
    load = lambda: {m['id']: (m.get('wt') or 0, m.get('lim') or 0) for m in p.g.state['party']}
    if p.g.state['L']: md_light(p)
    ld = load(); porter_ = max(ld, key=lambda m: ld[m][1] - ld[m][0])
    p.log('  %s: loads %s; %d carries' % (what, ' '.join('%d:%d/%d' % (m, w, l) for m, (w, l) in ld.items()), porter_))
    slot = [m['id'] for m in p.g.state['party']].index(porter_)
    dropped = []
    if porter_ != 1:
        st = p.key(str(slot + 1), 'solo'); p.solo = True; p.log('  %d solo: %r' % (porter_, st['msg'][-30:]))
    try:
        p.walk(x, y, adj=True); p.idle()
        px, py = p.nav.pos()
        spot = next(((px + dx, py + dy) for dx, dy in VDIR if (px + dx, py + dy) != (x, y) and p.nav.cost(px + dx, py + dy) is not None), None)
        tried = set()
        for _ in range(12):
            ld = load()
            if ld[porter_][1] - ld[porter_][0] >= need or not spot: break
            rows = [r for r in p.g.objects()[1] if r.get('own', 1) == porter_ and not r.get('in', 0) and (r['qty'] or 1) <= 1
                    and r['row'] not in tried and r['obj'] not in (TINDER, LIT_TORCH, LIT_LANTERN, TORCH, LANTERN, LAMP_OIL) + BAGS]
                                                               # (no bag: what is dropped after it goes inside it, and the
                                                               # bag is then too heavy to lift: the small pouch, the A1200
                                                               # 2026-12-22, swallowed the rifle, the pick and the shovel)
            if not rows: break
            r = rows[-1]; tried.add(r['row'])
            drop_at(p, r['obj'], spot[0], spot[1], '%s: %s down' % (what, r.get('name', r['obj'])), own=porter_)
            dropped.append(r['obj'])                                   # (every one put down: drop_at's own answer missed the rifle,
                                                                       # the pick and the shovel, the A1200 2026-12-22)
        ld = load()
        if ld[porter_][1] - ld[porter_][0] < need: p.issue('room', '%s: %d has no room (%s)' % (what, porter_, ld[porter_]))
        ok = take(p, x, y, obj_n)
    finally:
        if porter_ != 1: st = p.key('0', 'party mode'); p.solo = 'Party' not in st['msg']; p.idle(); p.nav.refresh()
    for o in dropped:                                                  # the Avatar, the leader again, takes them back: from the
        if not spot: break                                             # spot, or the tile beside it a take pushed it aside to
        near = [(spot[0] + dx, spot[1] + dy) for dx, dy in ((0, 0),) + tuple(VDIR)]
        at = [t for t in near if any(ob['obj'] == o and (ob['x'], ob['y']) == t for ob in p.g.objects()[0])]
        if not any(take(p, t[0], t[1], o) for t in at): p.log('  %s: left %d near %s (%s)' % (what, o, spot, at))
    p.log('  %s carried by %s' % (what, [r.get('own', 1) for r in pack_rows(p, obj_n)]))
    return ok and bool(pack_rows(p, obj_n))

BAGS = (80, 81, 82, 83, 85, 89, 285)                     # what holds things in a pack (md_names: sacks, pouches, bags, chests)
QUEST_TOOLS = (WRENCH, SHOVEL, PRYBAR, PLIERS, TONGS, 96, KILLER, SPRAYER, TINDER, LAMP_OIL)   # what later chapters use

def keep_tools(p, aid, why):
    """the quest's tools that member aid carries (loose or in its bags) to the others before it leaves the party: each
    taken out of its bag, then M)oved to whoever has room for it, the next tried when one is `carrying too much`"""
    if not in_party(p, aid): return
    together(p); p.idle()
    for on in QUEST_TOOLS + (23,):                                     # (and the parkas, for the voyages' cold)
        full = set()
        for _ in range(6):
            rows = [r for r in p.g.objects()[1] if r['obj'] == on and r.get('own', 1) == aid]
            if not rows: break
            if rows[0].get('in', 0): take_out(p, on, '%s: %s out of its bag' % (why, rows[0].get('name', on))); p.idle()
            ld = {m['id']: (m.get('wt') or 0, m.get('lim') or 0) for m in p.g.state['party']}
            wt = obj_wt(on)
            to = sorted((m for m in ld if m != aid and m not in full and loose(p, m) < 15 and ld[m][1] - ld[m][0] >= wt),
                        key=lambda m: ld[m][0] - ld[m][1])
            if not to: p.issue('room', '%s: no one has room for %s' % (why, rows[0].get('name', on))); break
            n0 = count(p, on, aid)
            se.give_one(p, on, aid, to[0]); p.idle()
            if count(p, on, aid) >= n0: full.add(to[0])
    left = sorted({r.get('name', r['obj']) for r in p.g.objects()[1] if r['obj'] in QUEST_TOOLS and r.get('own', 1) == aid})
    p.log('  %s: tools still with %d: %s' % (why, aid, left))

def mw_woman(p):
    """the heart stone On the metal woman (rule 65), she carried up to the Elysium dream machine, laid in its seat and
    the panel used (§3ak case 4): Sherman makes room, Chsheket (6) joins"""
    if in_party(p, CHSHEKET): return True
    if not pack_rows(p, METALWOMAN):
        mw = [o for o in p.g.objects()[0] if o['obj'] == METALWOMAN]
        if p.g.state['L'] != 4 or not mw: p.issue('route', 'metal woman: not by her (L%d)' % p.g.state['L']); return False
        x, y = mw[0]['x'], mw[0]['y']
        if not mw[0].get('q', 0) & 1:
            rows = [r for r in pack_rows(p, HEARTSTONE) if not r.get('in', 0)]
            if not rows: p.issue('item', 'metal woman: no heart stone'); return False
            use_on(p, rows[0], x, y, 'the heart stone in the metal woman')
        if not carry_heavy(p, x, y, METALWOMAN, 260, 'the metal woman'): return False
        hm_ck(p, 'mw_carried')
    if p.g.state['L'] != 0 and not change_level(p, (124, 40), 0, 'up from the polar lab'): return False
    if not by(p, ELY_SEAT, 30):
        if not walk_to(p, ELY_SEAT[0] - 2, ELY_SEAT[1], 'to the Elysium dream machine'): return False
    if not any(o['obj'] == METALWOMAN and (o['x'], o['y']) == ELY_SEAT for o in p.g.objects()[0]):
        own = pack_rows(p, METALWOMAN)[0]['own']
        drop_at(p, METALWOMAN, ELY_SEAT[0], ELY_SEAT[1], 'the metal woman into the seat', own=own)
    keep_tools(p, SHERMAN, 'before Sherman leaves')                    # (he leaves with his pack: the wrench and the shovel the
    st = use_at(p, *ELY_CABINET); m = st['msg']; p.log('  the panel: %r' % m[m.rfind('Use-'):][:240])   # iron chapter needs went
    for _ in range(60):                                                # the scene, Sherman's farewell, Chsheket's talk   with him, the A1200 2026-12-22)
        st = p.g.state
        if st.get('scene') or st.get('cwait'): p.key('space', 'the scene'); continue
        if st.get('askc'): p.key('y', 'yes'); continue
        if st.get('talk'): p.key('esc', 'the talk'); continue
        break
    p.idle(); p.log('  party: %s' % [m['id'] for m in p.g.state['party']])
    if not in_party(p, CHSHEKET): p.issue('talk', 'metal woman: Chsheket did not join'); return False
    return True

def after_falls(p, step, what, n=3):
    """step(p), again after a fall: the party wakes at the capsule a week on, its things kept (md_combat.md §3m)"""
    for k in range(n):
        d0 = len([i for i in p.issues if i['kind'] == 'death'])
        if step(p): return True
        if len([i for i in p.issues if i['kind'] == 'death']) == d0: return False
        p.log('  %s: the Avatar fell; again from %s' % (what, p.nav.pos()))
    return False

def seg_metalwoman(p, kw):
    """the metal woman becomes Chsheket (6): the azurite from Hearst, the heart stone from Cutter, the dream machine"""
    if in_party(p, CHSHEKET): p.log('  Chsheket is with the party already'); return
    if not after_falls(p, mw_gem, 'metal woman'): return
    hm_ck(p, 'mw_azurite')
    if not after_falls(p, mw_heartstone, 'metal woman'): return
    hm_ck(p, 'mw_heart')
    if not mw_woman(p): return
    hm_ck(p, 'mw_joined')
    p.log('  Chsheket joins')

# ---- the canals (md_walkthrough.md canals; md_use.md §3r rule 72; md_power.md §2g the steam jets) ----
PUMP_STAIRS, PUMP_FOOT, VALVE_AT, VALVE_SIDE = (552, 427), (94, 41), (18, 44), (19, 45)   # (the stairs down 180 at (552,428) in frame 3: only their upper
                                                                    # row takes the party down, md_levels.md §1; the way up lands on (551,427))

def through_scene(p, n=60):
    """page through a scene and the talks after it"""
    for _ in range(n):
        st = p.g.state
        if st.get('scene') or st.get('cwait'): p.key('space', 'the scene'); continue
        if st.get('askc'): p.key('y', 'yes'); continue
        if st.get('talk'): p.key('esc', 'the talk'); continue
        break
    p.idle()

EIGHTHS = ((0, -1), (1, -1), (1, 0), (1, 1), (0, 1), (-1, 1), (-1, 0), (-1, -1))   # 0 north, clockwise (DS:0xae, DS:0xb6)

JETS = (((20, 43), 5, 3), ((34, 45), 2, 3))   # the boiler's two steam jets (464) on level 4: place, eighth (quantity bits 5-7), length
                                                # (quality's high nibble), from the new game's object list (md_power.md §2g)

def jet_tiles(p):
    """the tiles the boiler's steam jets blast (10-50 to each actor reached, 1 turn in 3 or 4: md_power.md §2g). The
    first's line, (19,44) (18,45) (17,46), takes two of the valve's sides. Chsheket is spared the steam leaks (209), not
    the jets (2026-12-19: she turned the valve from the jet's line on the ST and died; on the Falcon the Avatar came
    away with 4 hit points). The map's own jets when the party sees them, else the new game's"""
    seen = [(o['x'], o['y'], (o.get('qty', 0) >> 5) & 7, o.get('q', 0) >> 4) for o in p.g.objects()[0] if o['obj'] == 464]
    out = set()
    for x, y, e, n in seen or [(x, y, e, n) for (x, y), e, n in JETS]:
        dx, dy = EIGHTHS[e]
        for k in range(1, n + 1): out.add((x + dx * k, y + dy * k))
    return out

def rejoin(p, why, tries=3):
    """party mode again after a member worked alone: `Not everyone is here.` while the soloist stands far from the others,
    so it walks back beside the Avatar first (2026-12-19: Chsheket stayed alone by the pumping station's boiler after
    the valve, the steam jets on her, and died). True in party mode (the game's own word, @S solo=)"""
    for _ in range(tries):
        st = p.key('0', 'party mode'); p.nav.refresh()
        if not p.solo: return True
        av, fm = p.g.where(1), se.far_members(p, 6)
        if p.g.state.get('solo') == 1 and fm:                        # (the Avatar is the one alone: back to the farthest of the others)
            x, y = p.nav.pos(); f = max(fm, key=lambda m: max(abs(m[1] - x), abs(m[2] - y))); av = (f[1], f[2], p.g.state['L'])
        p.log('  %s: party mode refused (%r); back to the others at %s' % (why, st['msg'][-40:], av))
        if av and av[2] == p.g.state['L']:
            try: p.walk(av[0], av[1], near=2)
            except NavError as e: p.log('  %s: back to the Avatar: %s' % (why, e))
        p.idle()
    p.issue('party', '%s: still alone (%s)' % (why, p.g.state.get('solo'))); return False

def seg_canals(p, kw):
    """down the pumping station's stairs; Chsheket alone (metal: the steam jets by the boiler hurt the living) to the
    control valve, U)sed: the canals work (actor 118's flag 0x40, the canals' scene)"""
    if flag(p, CANALS_HOLDER, 0x40): p.log('  the canals work already'); return
    if not in_party(p, CHSHEKET): p.issue('party', 'canals: Chsheket is not in the party'); return
    if not flag(p, CANALS_HOLDER, 0x20): p.issue('flag', 'canals: no water pressure (the lenses not aligned)'); return
    if p.g.state['L'] != 4:
        if p.g.state['L'] != 0: p.issue('route', 'canals: on L%d' % p.g.state['L']); return
        if count(p, 59) + count(p, 57) < 40 or count(p, 59) < 30: restock(p)   # (the rifle ran dry among the cacti on the way)
        fresh_day(p, 'to the pumping station')                         # (165 tiles from Olympus' chamber past cactus fields: by day)
        via_chamber(p, PUMP_STAIRS, 'to the pumping station')
        hm_ck(p, 'cn_set_out')
        if not by(p, PUMP_STAIRS, 12) and not walk_to(p, PUMP_STAIRS[0], PUMP_STAIRS[1] + 3, 'to the pumping station', adj=True): return
        if not go_level(p, PUMP_STAIRS[0], PUMP_STAIRS[1], 4, 'down to the pumping station'): p.issue('route', 'canals: not down the stairs'); return
    hm_ck(p, 'cn_below')
    p.g.objects()                                                      # (refreshes the readied things)
    if not any(r['obj'] in (LIT_TORCH, LIT_LANTERN) and r['id'] == CHSHEKET for r in p.g.ready):
        md_torch(p, first=CHSHEKET)                                    # her own light: alone, the others' torch is left behind
    ids = [m['id'] for m in p.g.state['party']]
    who = ids.index(CHSHEKET) + 1 if CHSHEKET in ids else 1
    jets = jet_tiles(p); p.nav.avoid |= {(4, x, y) for x, y in jets}
    p.log('  the steam jets\' lines: %s' % sorted(jets))
    st = p.key(str(who), 'one alone'); p.solo = 'Solo' in st['msg']; p.log('  solo %d: %r' % (who, st['msg'][-40:]))
    try:
        sides = sorted(((VALVE_AT[0] + dx, VALVE_AT[1] + dy) for dx, dy in EIGHTHS if (VALVE_AT[0] + dx, VALVE_AT[1] + dy) not in jets),
                       key=lambda t: abs(t[0] - VALVE_SIDE[0]) + abs(t[1] - VALVE_SIDE[1]))   # (the walk's `beside` is the four straight
        for t in sides:                                                                   # sides, two of them in the jet's line: a
            try: p.walk(*t); p.idle(); break                                              # diagonal one, (19,45), off it)
            except NavError as e: p.log('  the valve from %s: %s' % (t, e))
        if cheb(p.nav.pos(), VALVE_AT) > 1: p.issue('route', 'canals: not beside the valve (%s)' % (p.nav.pos(),)); return
        st = use_at(p, *VALVE_AT); m = st['msg']; p.log('  the valve: %r from %s' % (m[m.rfind('Use-'):][:160], p.nav.pos()))
        through_scene(p)
    finally:
        rejoin(p, 'after the valve')
    p.log('  hp: %s' % ' '.join('%d:%s/%s' % (m['id'], m.get('hp'), m.get('maxhp')) for m in p.g.state['party']))
    if not flag(p, CANALS_HOLDER, 0x40): p.issue('use', 'canals: the valve did not start the canals'); return
    hm_ck(p, 'cn_done')
    p.log('  the canals work')

def ely_dream(p, who):
    """into the Elysium machine's dream and through the hall's teleporter to `who`'s dream: True there"""
    if p.g.state['L'] != 2:
        if not by(p, ELY_SEAT, 40): p.issue('route', 'elysium dreams: not at Elysium (%s)' % (p.nav.pos(),)); return False
        if not dream_enter(p, seat=ELY_SEAT, cabinet=ELY_CABINET): return False
    return dream_tp(p, *ELY_TP[who], 'to %s' % who)

def room_of(x, y): return (x & ~7, y & ~7)

def melies_target(x, y, door):
    """the room's dreamstuff (its top wall) or its door (map tile 8, the bottom wall): x 4 into the room, in the last
    room (56,96) the top or bottom of the party's column (md_dream.md §6 the rooms)"""
    rx, ry = room_of(x, y)
    tx = (57 if x <= 58 else 61) if (rx, ry) == (56, 96) else rx + 4
    return tx, ry + (7 if door else 0)

def melies_plan(p, door):
    """the fewest steps to a tile beside the door, by a tile beside the dreamstuff first unless door (the oil carried):
    a step onto a teleporter (461) goes on to its (quality, quantity), the next room, narrower (a (0,0) one crushes);
    figures and walls block. [(the tile stepped onto, where it leads)], a (None, pos) entry where the oil is taken"""
    tp = {(o['x'], o['y']): (o['q'], o['qty']) for o in p.g.objects()[0] if o['obj'] == 461 and in_box((o['x'], o['y']), MELIES_BOX)}
    ids = {m['id'] for m in p.g.state['party']}
    busy = {(a['x'], a['y']) for a in p.g.actors() if a['id'] not in ids}
    S = p.nav.span; floor = lambda x, y: bool(p.nav.pm[y * S + x] & 1)
    beside = lambda c, d: max(abs(c[0] - melies_target(*c, d)[0]), abs(c[1] - melies_target(*c, d)[1])) == 1
    start = (p.nav.pos(), door); prev = {start: None}; q = [start]
    for st in q:
        c, h = st
        if h and beside(c, True):
            path = []
            while prev[st]: s0, n = prev[st]; path.append((n, st[0])); st = s0
            return path[::-1]
        if not h and beside(c, False) and (c, True) not in prev: prev[(c, True)] = (st, None); q.append((c, True))
        for dx, dy in VDIR:
            n = (c[0] + dx, c[1] + dy)
            if not in_box(n, MELIES_BOX) or n in busy or not floor(*n): continue
            if dx and dy and not p.nav.step_ok(c[0], c[1], *n): continue
            to = tp.get(n, n)
            if to == (0, 0) or (to, h) in prev: continue
            prev[(to, h)] = (st, n); q.append((to, h))
    return None

# (oil: the dream self's own only. Spector's, left from the pod's feeding, made the bot skip imagining it: the A500, 2026-12-23)
def melies_oil(p):
    """U)se the dreamstuff beside (`You imagine` the oil: md_use.md §3an) and take the oil"""
    px, py = p.nav.pos(); tx, ty = melies_target(px, py, False); d = VDIR[(tx - px, ty - py)]
    st = p.act('u', d, 'the dreamstuff'); p.log('  the dreamstuff: %r' % st['msg'][-60:]); p.idle()
    st = p.act('g', d, 'the oil'); p.log('  the oil: %r; carried %d' % (st['msg'][-60:], count(p, POTASH, 1))); p.idle()
    if not count(p, POTASH, 1): p.issue('item', 'melies: no oil (%s)' % [(o['obj'], o['fr'], o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] in (DSTUFF, POTASH)])
    return count(p, POTASH, 1) > 0

def melies_go(p):
    """walk the plan key by key, the oil taken on the way, planning again whenever the party is not where the plan
    says: True beside the door with the oil"""
    for _ in range(4):
        path = melies_plan(p, count(p, POTASH, 1) > 0)
        if path is None: p.issue('route', 'melies: no way to the door from %s (oil %d)' % (p.nav.pos(), count(p, POTASH, 1))); return False
        p.log('  melies: %s' % [n if n == to else (n, to) for n, to in path])
        for n, to in path:
            if n is None:
                if not melies_oil(p): return False
                continue
            px, py = p.nav.pos(); st = p.key(VDIR[(n[0] - px, n[1] - py)], 'a step'); p.idle()
            if p.nav.pos() != to: p.log('  melies: at %s, not %s (%r)' % (p.nav.pos(), to, st['msg'][-60:])); p.nav.refresh(); break
        else: return True
    return False

def ed_melies(p):
    """Melies (81): six rooms, each narrower; a step onto one of the hidden teleporters closes the walls in (the next
    room), and the dreamstuff and the rusted door are in each. U)se the dreamstuff (`You imagine` the oil, potash
    frame 4: md_use.md §3an), take it, and pour it on the door (map tile 8: §3j rule 60): his talk, his rescue, you wake"""
    if tflag(p, MELIES) & 0x80: return True
    if not in_box(p.nav.pos(), MELIES_BOX) and not ely_dream(p, 'melies'): return False
    if not melies_go(p): return False
    px, py = p.nav.pos(); tx, ty = melies_target(px, py, True)
    row = next(r for r in p.g.objects()[1] if r['obj'] == POTASH and r.get('own', 1) == 1)
    st = use_on(p, row, tx, ty, 'the oil on the door')
    if st and st.get('talk'): p._converse(st['talk'], st, [], 'Melies', True)
    wake_out(p)
    p.log('  after Melies: L%d %s, his flags 0x%02x' % (p.g.state['L'], p.nav.pos(), tflag(p, MELIES)))
    if not tflag(p, MELIES) & 0x80: p.issue('route', 'dream: Melies not rescued (flags 0x%02x)' % tflag(p, MELIES)); return False
    return True

LOWELL, LOWELL_BOX, SHOES, CUPID, MIRROR, CANAL_WORM = 80, (116, 150, 207, 206), 15, 40, 147, 379
NEPTUNE = (155, 158, 164, 168)               # the canal worm 379's planet (it starts at (160,163), md_dream.md §6)
NINTH = (119, 202)                  # the ninth planet: the mirror signals Lowell from x 118-120, y 202-204 (md_use.md §3n rule 69)

def ed_lowell(p):
    """Lowell (80): the solar system as islands in the void, joined by hidden paths (146, forced passable). The arrival
    island is cut off: the winged shoes taken from afar (the arrival gives the far reach: berry count 2) and readied
    put the path back (md_combat.md §1); Cupid's bow and the hand mirror from the third island; the bow charms
    Neptune's canal worm; from the ninth planet the mirror signals Lowell (rule 69): his talk, his rescue, you wake"""
    if tflag(p, LOWELL) & 0x80: return True
    if not in_box(p.nav.pos(), LOWELL_BOX) and not ely_dream(p, 'lowell'): return False
    me = p.g.state['party'][0]['id']; p.log('  the dream self: %s at %s' % (p.g.state['party'][0], p.nav.pos()))
    p.log('  creatures here: %s' % [(a['id'], a.get('obj'), a['x'], a['y'], a['hp'], a.get('hostile')) for a in p.g.actors() if in_box((a['x'], a['y']), LOWELL_BOX) and a['id'] != me])
    lying = lambda on: next((o for o in p.g.objects()[0] if o['obj'] == on and in_box((o['x'], o['y']), LOWELL_BOX)), None)
    def worn(on): p.g.objects(); return any(r['obj'] == on for r in p.g.ready if r['id'] == me)   # (objects() reads the readied list)
    if not worn(SHOES):
        o = lying(SHOES)
        if o and not count(p, SHOES): far_verb(p, 'g', o['x'], o['y'], 'the winged shoes from afar')
        if not count(p, SHOES): p.issue('item', 'lowell: the winged shoes not taken (%s)' % (o,)); return False
        ready(p, SHOES, 1); p.idle(); p.nav.refresh()
        if not worn(SHOES): p.issue('item', 'lowell: the winged shoes not readied'); return False
    if os.environ.get('MD_PROBE'):                                     # (dev) each step west, one key at a time
        for t in ((202, 155), (201, 155), (200, 155), (199, 155), (198, 155), (197, 155), (196, 155), (195, 156), (194, 156)):
            px, py = p.nav.pos(); d = VDIR.get((t[0] - px, t[1] - py))
            if not d: p.log('  probe: at %s, %s not beside' % ((px, py), t)); break
            st = p.key(d, 'step to %s' % (t,)); p.idle(); p.log('  probe: %s -> %s %r' % (t, p.nav.pos(), st['msg'][-40:]))
        p.nav.refresh(); S = p.nav.span
        for y in range(153, 159): p.log('  pass %d: %s' % (y, ' '.join('%02x' % p.nav.pm[y * S + x] for x in range(192, 206))))
        if p.nav.edges is not None:
            for y in range(153, 159): p.log('  edge %d: %s' % (y, ' '.join('%02x' % p.nav.edges[y * S + x] for x in range(192, 206))))
        return False
    for on, what in ((CUPID, "Cupid's bow"), (MIRROR, 'the hand mirror')):
        o = lying(on)
        if not count(p, on) and not worn(on) and o: take(p, o['x'], o['y'], on)
        if not count(p, on) and not worn(on): p.issue('item', 'lowell: no %s' % what); return False
    if not worn(CUPID): ready(p, CUPID, 1); p.idle()
    p.log('  carried %s, readied %s' % (sorted(r['obj'] for r in p.g.objects()[1]), [r['obj'] for r in p.g.ready if r['id'] == me]))
    s0 = getattr(p, 'sneak', False); p.sneak = True                    # past Jupiter's spot of fire (403, 255 HP): never fought
    try:
        for _ in range(8):                                             # to the ninth planet; Neptune's worm shot until it moves off
            if in_box(p.nav.pos(), (118, 202, 120, 204)): break
            try: p.walk(*NINTH); p.idle(); p.log('  to the ninth planet: at %s' % (p.nav.pos(),))
            except NavError as e:
                w = next((a for a in p.g.actors() if a.get('hostile') and a['hp'] > 0 and in_box((a['x'], a['y']), NEPTUNE)), None)
                p.log('  to the ninth planet: %s; the worm %s' % (e, w))
                if not w: p.log('  %s' % reach_report(p, *NINTH)); break
                at = (w['x'], w['y'])
                p.walk(w['x'], w['y'], adj=True)
                for k in range(12):                                    # "After several shots, the worm retreated" (the cluebook)
                    w = next((a for a in p.g.actors() if a['id'] == w['id']), None)
                    if not w or w['hp'] <= 0 or (w['x'], w['y']) != at: break
                    px, py = p.nav.pos(); d = VDIR.get((w['x'] - px, w['y'] - py))
                    if not d: break
                    st = p.act('a', d, 'the bow on the worm'); p.idle()
                    p.log('  the bow on the worm (%d): %r; worm %s' % (k, st['msg'][-60:], w and (w['x'], w['y'], w['hp'])))
                p.nav.refresh()
    finally: p.sneak = s0
    if not in_box(p.nav.pos(), (118, 202, 120, 204)): p.issue('route', 'lowell: the ninth planet not reached (%s)' % (p.nav.pos(),)); return False
    st = p.use_pack(MIRROR); p.log('  the mirror: %r' % (st and st['msg'][-80:]))
    if st and st.get('talk'): p._converse(st['talk'], st, [], 'Lowell', True)
    wake_out(p)
    p.log('  after Lowell: L%d %s, his flags 0x%02x' % (p.g.state['L'], p.nav.pos(), tflag(p, LOWELL)))
    if not tflag(p, LOWELL) & 0x80: p.issue('route', 'dream: Lowell not rescued (flags 0x%02x)' % tflag(p, LOWELL)); return False
    return True

CLEMENS, CLEM_BOX, PAGE, MANUSCRIPT, BARGE_CTL, BARGE_PART, MAILBOX = 87, (134, 6, 232, 72), 122, 88, 418, 417, (219, 68)
LEVER_KEY = {(0, -1): 'up', (1, 0): 'right', (0, 1): 'down', (-1, 0): 'left'}
RING = [(i, j) for i in range(-2, 3) for j in range(-2, 3) if (abs(i) == 2 and abs(j) <= 1) or (abs(j) == 2 and abs(i) <= 1)]   # hull centres with
                                                                   # a tile straight beside one of its edge tiles
POST_ISLAND = [(217, y) for y in range(66, 70)]                    # the post box's island, its west column (x 217-220, y 66-69)

def sandbars():
    """{(x, y)} of the sandbar markers (120) in Clemens' river: unseen (status 0x02 once the dream begins, md_dream.md
    §6 the barge), they never move, and each stops the barge (md_vehicles.md §4: any thing below 461)"""
    out = subprocess.run([os.path.join(ROOT, 'build', 'objfind'), REF, '120'], check=True, capture_output=True, text=True).stdout
    return {(int(f[4]), int(f[5])) for f in (l.split() for l in out.splitlines())
            if len(f) >= 8 and f[6] == '2' and f[7] == '-1' and in_box((int(f[4]), int(f[5])), CLEM_BOX)}

def edge_of(i, j):
    """the hull's edge tile (from its centre) straight beside a tile at (i, j) of RING from the centre"""
    return ((1 if i > 0 else -1), j) if abs(i) == 2 else (i, (1 if j > 0 else -1))

def barge_obj(p):
    """the barge's controller (418): the one numbered p.barge_q (md_vehicles.md §4: a barge's parts share its quality)
    when that is set, else the one in Clemens' river"""
    q = getattr(p, 'barge_q', None)
    return next((o for o in p.g.objects()[0] if o['obj'] == BARGE_CTL and
                 (o.get('q') == q if q is not None else in_box((o['x'], o['y']), CLEM_BOX))), None)

def barge_ctl(p):
    o = barge_obj(p); return (o['x'], o['y']) if o else None

def barge_frame(p):
    o = barge_obj(p); return o['fr'] if o else None

def barge_plan(p, goal):
    """the fewest one-tile moves of the barge (its 3x3 hull about the controller, md_dream.md §6 the barge) to a centre
    in goal: each hull tile canal (the pass dump's bit 6: the dream's void counts) with nothing below 461 on it but the barge's own parts
    (md_vehicles.md §4: a sandbar, a page, dreamstuff stop it); a list of centres, or None"""
    S = p.nav.span
    bars = {(o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] < 461 and o['obj'] not in (BARGE_PART, BARGE_CTL) and in_box((o['x'], o['y']), CLEM_BOX)}
    if not hasattr(p, 'sandbars'): p.sandbars = sandbars()
    bars |= p.sandbars
    ok = lambda cx, cy: all(p.nav.pm[(cy + j) * S + cx + i] & 0x40 and (cx + i, cy + j) not in bars for i in (-1, 0, 1) for j in (-1, 0, 1))
    start = barge_ctl(p); prev = {start: None}; q = [start]
    for c in q:
        if c in goal:
            path = []
            while c != start: path.append(c); c = prev[c]
            return path[::-1]
        for d in LEVER_KEY:
            n = (c[0] + d[0], c[1] + d[1])
            if n not in prev and in_box(n, CLEM_BOX) and ok(*n): prev[n] = c; q.append(n)
    return None

def barge_lever(p, key):
    """U)se the controller from the hull and push its lever (md_use.md §3ae): a direction, or any other key: centre"""
    c = barge_ctl(p); px, py = p.nav.pos(); d = VDIR.get((c[0] - px, c[1] - py))
    if not d: p.log('  the barge lever: not beside %s at %s' % (c, (px, py))); return False
    st0 = p.act('u', d, 'the barge lever'); st = p.key(key, 'push the lever'); p.idle()
    p.log('  the lever %s: %r then %r (verb %r); the barge at %s, its frame %s' % (key, st0['msg'][-50:], st['msg'][-40:], st0.get('verb'),
          barge_ctl(p), barge_frame(p)))
    return True

def barge_go(p, path, until_h=None):
    """the hull along path, a straight run at a time: the lever that way, turns passed until the controller is at the
    run's end (it moves a tile each turn: md_vehicles.md §4), then the lever to centre. until_h: no run started from
    that hour on ('night': the party camps ashore)"""
    runs, c = [], barge_ctl(p)
    for n in path:
        d = (n[0] - c[0], n[1] - c[1])
        if runs and runs[-1][0] == d: runs[-1][1] = n
        else: runs.append([d, n])
        c = n
    for d, end in runs:
        if until_h is not None and p.g.state['min'] // 60 >= until_h: return 'night'
        if not barge_lever(p, LEVER_KEY[d]): return False
        still = 0
        for _ in range(3 * cheb(barge_ctl(p), end) + 30):               # it moves on the turns a minute passes (md_vehicles.md §4)
            c = barge_ctl(p)
            if c == end: break
            p.key('space', 'a turn aboard'); p.idle()
            if barge_ctl(p) != c: still = 0; continue
            still += 1
            if barge_frame(p) == 4 or still >= 8: p.log('  the barge stopped at %s (for %s), its frame %s' % (c, end, barge_frame(p))); break
        if not barge_lever(p, 'space'): return False
        if barge_ctl(p) != end: p.log('  the barge at %s, not %s' % (barge_ctl(p), end)); return False
    return True

def barge_beside(p, tiles):
    """the hull moved so one of its edge tiles is beside one of tiles (none of them under it): True there"""
    goal = {(t[0] + i, t[1] + j) for t in tiles for i, j in RING}
    path = barge_plan(p, goal)
    if path is None:
        S = p.nav.span; c = barge_ctl(p)
        bars = sorted((o['x'], o['y'], o['obj']) for o in p.g.objects()[0] if o['obj'] < 461 and o['obj'] not in (BARGE_PART, BARGE_CTL) and in_box((o['x'], o['y']), CLEM_BOX))
        p.log('  the barge: no way from %s to beside %s; %d stops: %s' % (c, tiles[:3], len(bars), [b for b in bars if abs(b[0] - c[0]) < 8 and abs(b[1] - c[1]) < 8]))
        for y in range(c[1] - 3, c[1] + 4): p.log('  canal %d: %s' % (y, ''.join('~' if p.nav.pm[y * S + x] & 0x40 else '#' for x in range(c[0] - 8, c[0] + 9))))
        return False
    return barge_go(p, path)

# ---- the iron ore (md_walkthrough.md iron; md_vehicles.md §1, §4; md_use.md §3ab rule 13, §3v, §3ae, §3ai) -----------
CARGO_Q, CARGO_C = 7, (-1, 1)                          # the cargo barge's number; its 5x5 hull's centre from its controller
BRIDGE12_LEVER = (170, 633)                            # drawbridge 12 (rule 10) shuts the cargo barge's slip at Hellas
BRIDGE12 = {(x, y) for x in (180, 181, 182) for y in range(626, 632)}   # its pieces (195 q12, frames 1-3) across the canal
CARGO_HOME = {(x, y) for x in range(175, 180) for y in range(627, 632)} # where the hull and all it carries lay at the start
SYRTIS_DOCK, OLYMPUS_DOCK = (203, 483), (635, 515)     # hull centres where the hull's own track (its centre column, rows -2..+1
                                                       # from the centre) meets the dock's track ending at (203,480) / (635,512)
SYRTIS_CAR = (203, 474)                                # an empty rail car on the Syrtis dock's middle track
RAIL_CAR, SWITCH_BAR, TURNTABLE, ORE_PILE = 410, 411, 413, 443
SYRTIS_SWITCH = (196, 100)                             # L1: the bar beside the turntable (195,99) where x 195 (to the exit) meets row 99
ORE_HEAD, ORE_CAR, ORE_STAND = (202, 98), (202, 99), (203, 99)   # below the vein (202,97): quality 0, it never runs out
YARD_SWITCH, YARD_CAR = (180, 196), (166, 195)         # L4: Carnegie's turntable (179,195); the car's place in his box (x 154-170)
CARNEGIE, CARNEGIE_AT, ORE_CAME = 58, (158, 193), 0x04  # his flag 0x04: the ore came (event 8, converse.md §6e)
DV = {'up': (0, -1), 'down': (0, 1), 'left': (-1, 0), 'right': (1, 0)}
YARD_BOX, MINE1_BOX = (150, 170, 186, 230), (170, 14, 226, 120)
MINE_PARK = (194, 75)                                  # L1: the corridor east of the cave-in tunnel, off the drill's and the car's ways

def alone(p, on, why):
    """the Avatar alone (the others stay where they stand: a follower in a narrow tunnel stops a pushed thing, the free
    test refusing a tile a person stands on, md_vehicles.md §1c), or party mode again"""
    st = p.key('1' if on else '0', why); p.solo = ('Solo' in st['msg']) if on else ('Party' not in st['msg'])
    p.log('  %s: %r' % (why, st['msg'][-40:])); p.nav.refresh()

def cars(p, near=None):
    """the rail cars in view: [(x, y, frame, quality, quantity)], the nearest to near first"""
    cs = [(o['x'], o['y'], o['fr'], o.get('q', 0), o.get('qty', 0)) for o in p.g.objects()[0] if o['obj'] == RAIL_CAR]
    if near: cs.sort(key=lambda c: cheb(c[:2], near))
    return cs

def car_on(p, t):
    return next((c for c in cars(p) if c[:2] == t), None)

def ore_car(p):
    """the rail car carrying iron ore (quality 3), or None"""
    return next((c for c in cars(p) if c[3] == 3), None)

class off_cars:
    """walks kept off the rail cars in view (one walked into is pushed: md_vehicles.md §1): their tiles in the nav's
    avoid set while the block runs; and the drill's pieces (2026-12-16: a walk back to the car pushed the drill's head
    off the vein, and its U)se found nothing)"""
    def __init__(self, p): self.p = p
    def __enter__(self):
        lv = self.p.g.state['L']; self.add = {(lv, c[0], c[1]) for c in cars(self.p)} - self.p.nav.avoid
        self.add |= {(lv, o['x'], o['y']) for o in self.p.g.objects()[0] if o['obj'] in (DRILL, DRILL_CART, DRILL_HEAD)} - self.p.nav.avoid
        self.p.nav.avoid |= self.add; return self
    def __exit__(self, *a): self.p.nav.avoid -= self.add

def place_member(p, slot, tiles):
    """the member in party slot `slot` alone walked onto the first of tiles it reaches, then the mode as it was"""
    prev = getattr(p, 'solo', False) and getattr(p, 'solo_key', None)
    st = p.key(str(slot), 'one alone to its place')
    if 'Solo' not in st['msg'][-30:]: p.log('  place: no solo for %d: %r' % (slot, st['msg'][-30:])); return False
    ok = False
    try:
        for t in tiles:
            try: p.walk(*t); p.idle()
            except NavError: continue
            if p.nav.pos() == t: ok = True; break
        p.log('  place: the one in slot %d at %s' % (slot, p.nav.pos()))
    finally:
        st = p.key(prev or '0', 'the mode as it was'); p.idle(); p.nav.refresh()
        p.solo = bool(prev) and 'Solo' in st['msg'][-30:]
    return ok

def step_aside(p, slot, at, dv):
    """the member in party slot `slot`, standing at `at` in the car's way (dv its direction), alone walked two tiles off the
    track to a side, then the mode as it was (the Avatar alone, or party mode); True if it moved"""
    prev = getattr(p, 'solo', False) and getattr(p, 'solo_key', None)
    st = p.key(str(slot), 'the one in the way alone')
    if 'Solo' not in st['msg'][-30:]: p.log('  aside: no solo for %d: %r' % (slot, st['msg'][-30:])); return False
    moved = False
    try:
        for side in ((dv[1] * 2, dv[0] * 2), (-dv[1] * 2, -dv[0] * 2), (dv[1], dv[0]), (-dv[1], -dv[0])):
            t = (at[0] + side[0], at[1] + side[1])
            if p.nav.cost(*t) is None: continue
            try:
                with off_cars(p): p.walk(*t); p.idle()
            except NavError: continue
            moved = p.nav.pos() != at; break
        p.log('  aside: the one in slot %d at %s' % (slot, p.nav.pos()))
    finally:
        st = p.key(prev or '0', 'the mode as it was'); p.idle(); p.nav.refresh()
        p.solo = bool(prev) and 'Solo' in st['msg'][-30:]
    return moved

def push_car(p, at, d, n, what):
    """the leader, behind the car at `at`, walks into it n times (the walking push: md_vehicles.md §1 decides each step);
    one held up by a person ahead waits a turn or two. The car's place after, or 'level' when the push took the party
    through a level change (a mine's entrance or exit), or None when the leader could not get behind it"""
    dx, dy = DV[d]; lv = p.g.state['L']; x, y = at; behind = (x - dx, y - dy)
    if p.nav.pos() != behind:
        try:
            with off_cars(p): p.walk(*behind); p.idle()
        except NavError as e: p.log('  %s: no way behind the car at %s: %s' % (what, at, e)); return None
        if p.nav.pos() != behind: p.log('  %s: not behind the car at %s (at %s)' % (what, at, p.nav.pos())); return None
    k = waits = 0; moved = False
    while k < n:
        st = p.key(d, 'push the car'); p.idle()
        if p.g.state['L'] != lv: p.log('  %s: L%d at %s after %d pushes' % (what, p.g.state['L'], p.nav.pos(), k + 1)); return 'level'
        if car_on(p, (x + dx, y + dy)): x, y = x + dx, y + dy; k += 1; waits = 0; continue
        ahead = (x + dx, y + dy); who = [a['id'] for a in p.g.actors() if (a['x'], a['y']) == ahead]
        ids = [m['id'] for m in p.g.state['party']]
        if who and waits == 2 and who[0] in ids and who[0] != 1 and not moved:   # a member stays where it is, beside the leader
            moved = step_aside(p, ids.index(who[0]) + 1, ahead, (dx, dy)); waits += 1; continue   # (Olympus, 2026-12-16)
        if who and waits < 4: waits += 1; p.key('space', 'wait: %s ahead of the car' % who); p.idle(); continue
        p.log('  %s: the car stays at %s after %d pushes (%r); ahead %s: %s, people %s' % (what, (x, y), k, st['msg'][-50:], ahead,
              [(o['obj'], o['fr']) for o in p.g.objects()[0] if (o['x'], o['y']) == ahead], who))
        break
    return (x, y)

def turntable(p, switch, want, what):
    """the turntable north-west of the switch bar to frame want (0 east-west, 1 north-south), and any car on it with it:
    a loose bar (quality 1) is fastened with the wrench first (rule 4, md_use.md §3v), then the bar used turns the
    table (rule 31, §3ae); True when the table is in that frame"""
    sx, sy = switch
    def tt(): return next((o['fr'] for o in p.g.objects()[0] if o['obj'] == TURNTABLE and (o['x'], o['y']) == (sx - 1, sy - 1)), None)
    bar = next((o for o in p.g.objects()[0] if o['obj'] == SWITCH_BAR and (o['x'], o['y']) == switch), None)
    if not bar: p.issue('use', '%s: no switch bar at %s' % (what, switch)); return False
    if bar.get('q', 0) & 1:
        if not any(r['obj'] == WRENCH and not r.get('in', 0) for r in p.g.objects()[1]): take_out(p, WRENCH, 'the wrench out of its bag')
        with off_cars(p): st = tool_on(p, WRENCH, sx, sy, what + ': the wrench on the switch bar')
        p.log('  %s: fastened %r' % (what, st and st['msg'][-60:]))
    for _ in range(2):
        if tt() == want: break
        with off_cars(p): st = use_at(p, sx, sy)
        p.log('  %s: the bar used %r; the table now %s, the cars %s' % (what, st['msg'][-60:], tt(), cars(p, (sx - 1, sy - 1))[:1])); p.idle()
    return tt() == want

def cargo_static(p):
    """the surface's things that stop a barge (md_vehicles.md §4: anything below 461 not of its own), from the map's
    start (objfind), less what has moved since: the cargo barge and all it carried, drawbridge 12's pieces"""
    if not hasattr(p, 'cargo_stops'):
        out = subprocess.run([os.path.join(ROOT, 'build', 'objfind'), REF] + [str(n) for n in range(1, 461)], check=True, capture_output=True, text=True).stdout
        st = set()
        for f in (l.split() for l in out.splitlines()):
            if len(f) < 8 or f[6] != '0' or f[7] != '-1': continue
            t = (int(f[4]), int(f[5]))
            if t in CARGO_HOME or t in BRIDGE12: continue
            st.add(t)
        p.cargo_stops = st
    return p.cargo_stops

def cargo_plan(p, goal):
    """the fewest one-tile moves of the cargo barge's 5x5 hull to the centre goal: every hull tile canal (the pass dump's
    bit 0x40) and no stop on it (the map's start, and what is in view now, less what stands on the hull: it goes too).
    A list of controller places, or None"""
    c = barge_ctl(p)
    if not c: return None
    S = p.nav.span; cx, cy = c[0] + CARGO_C[0], c[1] + CARGO_C[1]
    hull = lambda x, y: [(x + i, y + j) for i in range(-2, 3) for j in range(-2, 3)]
    aboard = set(hull(cx, cy))
    stops = (cargo_static(p) | {(o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] < 461 and
                                not (o['obj'] in (BARGE_PART, BARGE_CTL) and o.get('q') == CARGO_Q)}) - aboard
    ok = lambda x, y: all(0 <= tx < S and 0 <= ty < S and p.nav.pm[ty * S + tx] & 0x40 and (tx, ty) not in stops for tx, ty in hull(x, y))
    start = (cx, cy); prev = {start: None}; q = [start]
    for n in q:
        if n == goal:
            path = []
            while n != start: path.append((n[0] - CARGO_C[0], n[1] - CARGO_C[1])); n = prev[n]
            return path[::-1]
        for d in LEVER_KEY:
            m = (n[0] + d[0], n[1] + d[1])
            if m not in prev and ok(*m): prev[m] = n; q.append(m)
    p.log('  the cargo barge: no way from %s to %s (%d places reached)' % (start, goal, len(prev)))
    return None

def cargo_hull(p):
    c = barge_ctl(p)
    if not c: return set()
    cx, cy = c[0] + CARGO_C[0], c[1] + CARGO_C[1]
    return {(cx + i, cy + j) for i in range(-2, 3) for j in range(-2, 3)}

def cargo_board(p):
    """every member onto the cargo barge (md_vehicles.md §4 step 5: in party mode it goes only with all aboard): the leader
    across the hull to the deck beside the controller, the others following; turns passed, the leader walked again,
    until all stand on it. True then"""
    c = barge_ctl(p)
    if not c: p.issue('route', 'iron: no cargo barge in view at %s' % (p.nav.pos(),)); return False
    spot = (c[0], c[1] + 1)                                            # the deck below the controller: the lever is beside it
    ids = {m['id'] for m in p.g.state['party']}
    for k in range(8):
        hull = cargo_hull(p)
        off = [(a['id'], a['x'], a['y']) for a in p.g.actors() if a['id'] in ids and (a['x'], a['y']) not in hull]
        if p.nav.pos() == spot and not off: return True
        if p.nav.pos() != spot or k % 3 == 2:
            far = max(hull, key=lambda t: cheb(t, p.nav.pos()) * 10 - cheb(t, spot)) if k % 3 == 2 else spot
            try: p.walk(*far); p.idle()
            except NavError as e: p.log('  aboard: no way to %s: %s' % (far, e))
            if far != spot:
                try: p.walk(*spot); p.idle()
                except NavError as e: p.log('  aboard: no way back to %s: %s' % (spot, e))
        else: p.key('space', 'wait for %s to come aboard' % off); p.idle()
    p.issue('route', 'iron: not all aboard the barge: %s' % off); return False

def cargo_sail(p, goal, what, until_h=None):
    """the cargo barge to the hull centre goal (all aboard), planned again from where it stops short; True there.
    until_h: a long sail stops at that hour and the party camps ashore (the tent walks off the deck to a clear spot,
    md_rest), out of the night's cold and dark, and sails on in the morning"""
    for _ in range(8):
        c = barge_ctl(p)
        if c and (c[0] + CARGO_C[0], c[1] + CARGO_C[1]) == goal: return True
        if not cargo_board(p): return False
        path = cargo_plan(p, goal)
        if not path: p.issue('route', '%s: no canal way for the barge from %s' % (what, c)); return False
        p.log('  %s: %d moves from %s at %02d:%02d' % (what, len(path), c, p.g.state['min'] // 60, p.g.state['min'] % 60))
        if barge_go(p, path, until_h) == 'night':
            hm_ck(p, 'ir_night')
            for _ in range(12):                                        # no ground clear for the tent near this stop: a run on
                p.log('  %s: the night ashore, the barge at %s' % (what, barge_ctl(p)))
                fresh_day(p, what + ': ashore', by=8)
                if p.g.state['min'] // 60 < 12: break
                c = barge_ctl(p)
                if c and (c[0] + CARGO_C[0], c[1] + CARGO_C[1]) == goal: break
                path = cargo_plan(p, goal)
                if not path: break
                k = 1
                while k < len(path) and (path[k][0] - path[k - 1][0], path[k][1] - path[k - 1][1]) == (path[0][0] - c[0], path[0][1] - c[1]): k += 1
                barge_go(p, path[:k])
    c = barge_ctl(p); ok = bool(c) and (c[0] + CARGO_C[0], c[1] + CARGO_C[1]) == goal
    if not ok: p.issue('route', '%s: the barge at %s, not %s' % (what, c, goal))
    return ok

def ore_drill_ready(p):
    """the drill's head (left by the Syrtis chapter in the cave-in tunnel, x 188) to the tile below the vein, facing it:
    pushed south down the tunnel to the hall (y 98) and east along it by the Avatar alone (a follower in the way stops
    it: md_vehicles.md §1c), then pushed north into the vein, which refuses it and turns it to face north (§1b step 2)"""
    d = drill_at(p)
    for look in ((CAVE_COL + 1, 92), (CAVE_COL + 1, 72), (CAVE_COL + 1, 52)):   # (left up the cave-in tunnel: out of the dump's view)
        if d: break
        try: p.walk(*look); p.idle()
        except NavError as e: p.log('  drill: no way to %s: %s' % (look, e))
        d = drill_at(p)
    if not d: p.issue('route', 'iron: no drill in view at %s' % (p.nav.pos(),)); return False
    p.log('  the drill at %s' % (d,))
    if d[:2] == ORE_HEAD and d[2] == 3: return True
    def push(dd, until):
        dx, dy = DV[dd]
        for _ in range(40):
            d0 = drill_at(p)
            if until(d0): return True
            st = p.key(dd, 'push the drill'); p.idle(); d1 = drill_at(p)
            p.log('  drill %s: at %s, the drill %s %r' % (dd, p.nav.pos(), d1, st['msg'][-40:]))
            if d1[:2] == d0[:2]:
                who = [a['id'] for a in p.g.actors() if (a['x'], a['y']) == (d0[0] + dx, d0[1] + dy)]
                p.issue('route', 'iron: the drill stuck at %s going %s (people ahead %s)' % (d0, dd, who)); return False
        return until(drill_at(p))
    if d[0] == CAVE_COL and d[1] < 98:                                # down the tunnel, the Avatar above it
        try: p.walk(CAVE_COL, d[1] - 1); p.idle()
        except NavError as e: p.log('  drill: no way above it: %s' % e)
        if not push('down', lambda d: d[1] >= 98): return False
    d = drill_at(p)
    if d[1] == 98 and d[0] < ORE_HEAD[0]:                             # east along the hall, the Avatar west of it
        try: p.walk(d[0], 97); p.walk(d[0] - 1, 97); p.walk(d[0] - 1, 98); p.idle()
        except NavError as e: p.log('  drill: no way west of it: %s' % e)
        if not push('right', lambda d: d[0] >= ORE_HEAD[0]): return False
    if drill_at(p)[:2] != ORE_HEAD: p.issue('route', 'iron: the drill at %s, not %s' % (drill_at(p), ORE_HEAD)); return False
    try: p.walk(ORE_HEAD[0], ORE_HEAD[1] + 1); p.idle()
    except NavError as e: p.log('  drill: no way below it: %s' % e)
    st = p.key('up', 'the drill into the vein'); p.idle()               # refused: it turns to face north
    p.log('  the drill into the vein: %r; the drill %s' % (st['msg'][-50:], drill_at(p)))
    return drill_at(p)[2] == 3

def ore_load(p, want=7):
    """from the tile east of the car: the drill's head U)sed makes a pile of iron ore beside it (rule 39), the shovel puts
    the pile into the car (rule 13: U)se the shovel On the pile To the car); until the car holds want loads"""
    for _ in range(4 * want):
        c = car_on(p, ORE_CAR)
        if not c: p.issue('route', 'iron: no car at %s' % (ORE_CAR,)); return False
        if c[4] >= want: return True
        if p.nav.pos() != ORE_STAND:
            try:
                with off_cars(p): p.walk(*ORE_STAND); p.idle()
            except NavError as e: p.issue('route', 'iron: no way to %s: %s' % (ORE_STAND, e)); return False
        px, py = p.nav.pos()
        piles = [(o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] == ORE_PILE and cheb((o['x'], o['y']), (px, py)) == 1]
        if not piles:
            d = VDIR[(ORE_HEAD[0] - px, ORE_HEAD[1] - py)]
            p.key('u', 'use'); st = p.key(d, 'the drill')
            p.log('  drill: from %s %s: verb %r cross (%s,%s) %r' % ((px, py), d, st.get('verb'), st.get('cx'), st.get('cy'), st['msg'][-40:]))
            if st.get('verb') == 'U': st = p.key('ret', 'the drill')
            p.log('  drill: %r' % st['msg'][-60:]); p.idle()
            if 'nothing' in st['msg'] and not getattr(p, 'dbg_ore', 0):
                p.dbg_ore = 1
                for o in p.g.objects()[0]:
                    if cheb((o['x'], o['y']), ORE_HEAD) <= 1: p.log('    dbg obj %s' % o)
                for a in p.g.actors():
                    if cheb((a['x'], a['y']), ORE_HEAD) <= 2: p.log('    dbg actor %s' % a)
                p.g.shot('ore_nothing.png')
            continue
        t = piles[0]
        if any((m['x'], m['y']) == t for m in p.g.actors()): p.key('space', 'wait: someone on the ore'); p.idle(); continue   # (U)se names who stands there)
        st = p.use_pack(SHOVEL)
        if not st or not asks_on(st): p.log('  load: the shovel %r' % (st and st['msg'][-60:])); p.idle(); return False
        st = p.at(VDIR[(t[0] - px, t[1] - py)], 'on the ore')
        if st.get('verb') == 'X': st = p.at(VDIR[(ORE_CAR[0] - px, ORE_CAR[1] - py)], 'to the car')
        p.log('  load %s: %r; the car %s' % (t, st['msg'][-60:], car_on(p, ORE_CAR))); p.idle()
    return bool(car_on(p, ORE_CAR)) and car_on(p, ORE_CAR)[4] >= want

def own_light(p, why):
    """a lit torch in the Avatar's own hand, lit up top: a car pushed down a mine skips go_level's light (md_light), the
    mines are dark, and the Avatar works alone below (in the dark the crosshair finds no one to hand a torch to)"""
    p.g.objects()
    if any(r['obj'] in (LIT_TORCH, LIT_LANTERN) and r['id'] == 1 for r in p.g.ready): return True
    unready(p, 1, (44,), 'the rifle off for a torch')                # (the rifle fills both hands: `Your hands are full.`)
    ok = md_torch(p, first=1)
    if not ok: p.issue('light', '%s: no light for the Avatar' % why)   # (a warning, not FATAL: the ST run went on in the dark)
    return ok

WARMTH = {1: 1, 6: 1, 7: 1, 9: 1, 10: 1, 31: 1, 33: 1, 34: 1, 35: 1, 38: 1,          # md_rest.md §10a step 2 (100b:15c)
          2: 2, 5: 2, 8: 2, 11: 2, 17: 2, 25: 2, 26: 2, 27: 2, 36: 2,
          3: 3, 4: 3, 13: 3, 18: 3, 19: 3, 22: 3, 28: 3, 29: 3, 30: 3, 37: 3, 39: 3,
          14: 4, 20: 4, 21: 4, 23: 5, 90: 12}
WARM = ((1, 23, 21), (1, 14, None), (3, 23, None),      # (member id, what it readies, what comes off first): the parka and
        (1, 36, 38), (3, 21, None), (3, 36, 35))        # (no parka: Sherman left with both, and Nellie froze off Olympus with a
                                                        # wool overcoat loose in her pack, the A500 2026-12-23)
                                                        # member 4's hip boots on the Avatar, a parka on Nellie

def warmth(p):
    p.g.objects(); w = {}
    for r in p.g.ready: w[r['id']] = w.get(r['id'], 0) + WARMTH.get(r['obj'], 0)
    return {m['id']: w.get(m['id'], 0) for m in p.g.state['party']}

def give_one(p, obj_n, who):
    """M)ove one of obj_n that someone else carries loose to member who: se.give_one from its holder (this one aimed by
    the report's cx/cy, which stay 0,0 during M)ove's `Where?`: every give went to `Nobody.`, so the Avatar never got
    the parka or the hip boots, on the ST and the A1200 alike, 2026-12-22)"""
    rows = [r for r in p.g.objects()[1] if r['obj'] == obj_n and r.get('own', 1) != who and not r.get('in', 0)]
    if not rows: return False
    apart(p, who)
    return se.give_one(p, obj_n, rows[0].get('own', 1), who)

def dress_warm(p, why):
    """warmth 10 or more on everyone but actor 6 (who feels no cold): the cold from 18:00 is 1 under 10, else 0, until
    22:00 (md_rest.md §10a step 3)"""
    ids = [m['id'] for m in p.g.state['party']]
    for who, on, off in WARM:
        if who not in ids or any(r['id'] == who and r['obj'] == on for r in p.g.ready): continue
        if warmth(p).get(who, 0) >= 10: continue
        holder = next((r.get('own', 1) for r in p.g.objects()[1] if r['obj'] == on), None)
        if holder is None:
            wm = warmth(p)                                             # (not off someone who would then be cold)
            src = next((r['id'] for r in p.g.ready if r['obj'] == on and r['id'] != who and (r['id'] == 6 or wm.get(r['id'], 0) - WARMTH.get(on, 0) >= 10)), None)
            if src is None: p.log('  %s: no %d to wear' % (why, on)); continue
            unready(p, src, (on,), '%d off %d for %d' % (on, src, who))
        has = lambda: any(r['obj'] == on and r.get('own', 1) == who and not r.get('in', 0) for r in p.g.objects()[1])
        if not any(r['obj'] == on and not r.get('in', 0) for r in p.g.objects()[1]): take_out(p, on, '%s: %d out of its bag' % (why, on))
        if not has():
            give_one(p, on, who)
            if not has():                                              # 16 things or the weight (`carrying too much`): room made
                together(p)                                            # first (the A1200 2026-12-22: the Avatar took neither parka
                nr = sum(1 for r in p.g.ready if r['id'] == who)       # nor boots); the 16 count his readied things too (se_things)
                make_room(p, who, keep=max(4, 14 - nr), spare=SHED_KEEP + (on,))
                shed(p, obj_wt(on) + 5, who=who); give_one(p, on, who)
        if not has(): p.log('  %s: %d took no %d' % (why, who, on)); continue   # (his own coat kept on: unreadied, he froze)
        if off: unready(p, who, (off,), '%d off %d' % (off, who))
        ready(p, on, ids.index(who) + 1)
    p.idle()
    for _ in range(3):                                                 # (a display left open takes the arrows: no step walks)
        st = p.g.state
        if not (st.get('inv') or st.get('pf')): break
        p.key('f10', 'shut the display'); p.idle()
    p.log('  %s: display inv=%s pf=%s' % (why, p.g.state.get('inv'), p.g.state.get('pf')))
    w = warmth(p); p.log('  %s: warmth %s' % (why, w))
    cold = [i for i, v in w.items() if v < 10 and i != 6]
    if cold: p.issue('cold', '%s: under warmth 10: %s' % (why, cold))   # (a warning: the cold strikes only at night)

def voyage_prep(p, why):
    """the 13-hour sail to Olympus (a minute a canal tile) in one day, the party whole and warm: the canals' banks give
    the tent no ground away from the docks, and warmth 10 keeps the cold off only till 22:00 (md_rest.md §10a step 3).
    Nights in the tent at the dock (two if someone is still under 90%), away at sunrise, landing about 19:00"""
    dress_warm(p, why)
    for _ in range(3):
        st = p.g.state; h = st['min'] // 60
        hurt = [m['id'] for m in st['party'] if m['max'] and m['hp'] < m['max'] * 0.9]
        if 5 <= h < 8 and not hurt: break
        if p.nav.pos() in cargo_hull(p):
            try: p.walk(SYRTIS_DOCK[0] + 1, SYRTIS_DOCK[1] - 3); p.idle()
            except NavError as e: p.log('  %s: no way ashore: %s' % (why, e))
        for _ in range(720):
            h = p.g.state['min'] // 60
            if h >= 17 or h < 5 or p.g.state['foes']: break
            p.key('space', 'wait for the evening')
        md_rest(p, 1.01, why + ': the night (hurt %s)' % hurt, force=True)
    p.log('  %s: away at %02d:%02d' % (why, p.g.state['min'] // 60, p.g.state['min'] % 60))

def iron_stage(p):
    L, pos = p.g.state['L'], p.nav.pos()
    if L == 4 and in_box(pos, YARD_BOX): return 'yard'
    if L == 4: return 'pump'
    if L == 1 and in_box(pos, MINE1_BOX): return 'mine'
    if L != 0: return '?'
    c = barge_ctl(p); hull = cargo_hull(p)
    full = ore_car(p)
    if c and pos in hull: return 'aboard-full' if full and full[:2] in hull else 'aboard'
    if cheb(pos, OLYMPUS_DOCK) <= 25: return 'olympus'
    if cheb(pos, SYRTIS_DOCK) <= 25: return 'syrtis-full' if full else 'syrtis'
    return 'surface'

def seg_iron(p, kw):
    """Carnegie's iron (md_walkthrough.md iron): the cargo barge from Hellas (drawbridge 12 drawn back) to the Syrtis dock;
    the dock's empty rail car pushed into the mine; there the turntable turns it onto the hall's track, the drill on the
    vein above it and the shovel fill it (7 loads), the turntable turns it back and it is pushed up and out, onto the
    barge's own track; the barge to Olympus, the car pushed into that mine, along to Carnegie's turntable and into his
    box (x 154-170): his talk then runs event 8 (his flag 0x04)"""
    if flag(p, CARNEGIE, ORE_CAME): p.log('  the ore came already'); return
    p.barge_q = CARGO_Q
    try: iron_steps(p)
    finally: p.barge_q = None

def iron_steps(p):
    waited = False
    for _ in range(16):
        stage = iron_stage(p); p.log('  iron: %s, L%d at %s' % (stage, p.g.state['L'], p.nav.pos()))
        if stage == 'pump':
            if not go_level(p, 94, 40, 0, 'up from the pumping station'): p.issue('route', 'iron: not up the stairs'); return
        elif stage == 'surface':
            c = barge_ctl(p)
            if c and cheb(p.nav.pos(), c) <= 30:
                if any(o['obj'] == 195 and o.get('q') == 12 and o['fr'] for o in p.g.objects()[0]):   # (the barge drifts west once the
                                                                                                       #  canals work: its lever was left so)
                    st = use_at(p, *BRIDGE12_LEVER); p.log('  the drawbridge: %r' % st['msg'][-80:]); p.idle()
                    if any(o['obj'] == 195 and o.get('q') == 12 and o['fr'] for o in p.g.objects()[0]): p.issue('use', 'iron: the drawbridge stays'); return
                h = p.g.state['min'] // 60
                if not waited and not 7 <= h < 11:                     # the six-hour sail to Syrtis in daylight: away after 11 it
                    waited = True                                       # lands in the night's cold (2026-12-22: Nellie froze aboard
                    dress_warm(p, 'the barge to Syrtis')                # on the A1200; on the ST the Avatar landed with 7 HP)
                    fresh_day(p, 'the barge to Syrtis', by=11); continue
                hm_ck(p, 'ir_hellas')
                if not cargo_sail(p, SYRTIS_DOCK if not ore_car(p) else OLYMPUS_DOCK, 'the cargo barge'): return
                continue
            fresh_day(p, 'to Hellas')
            via_chamber(p, BRIDGE12_LEVER, 'to Hellas')
            if not walk_to(p, BRIDGE12_LEVER[0], BRIDGE12_LEVER[1], 'to the drawbridge lever', adj=True): return
        elif stage in ('aboard', 'aboard-full'):
            c = barge_ctl(p)
            if stage == 'aboard-full' and c and cheb(c, SYRTIS_DOCK) <= 3: voyage_prep(p, 'to Olympus')
            if not cargo_sail(p, OLYMPUS_DOCK if stage == 'aboard-full' else SYRTIS_DOCK, 'the cargo barge'): return
            hm_ck(p, 'ir_olympus' if stage == 'aboard-full' else 'ir_syrtis')
            p.idle(); p.nav.refresh()                                  # (the hull's tiles where it lay are water in the old map:
                                                                       # "no route" off the deck, 2026-12-16)
            if stage == 'aboard':
                if not walk_to(p, SYRTIS_DOCK[0] + 1, SYRTIS_DOCK[1] - 3, 'off the barge'): return
            else:                                                      # straight down into the mine: no camp out here in the
                rest0, heal0 = p.rest_if_hurt, p.heal_up               # dusk (a tent hunt split the party among the foes);
                p.rest_if_hurt = lambda *a, **k: False; p.heal_up = lambda *a, **k: 1   # wounds and the night camp
                p.camping = True                                                        # (md_night) wait for the mine below
                try:
                    own_light(p, 'iron: Olympus')
                    car = ore_car(p)
                    r = push_car(p, car[:2], 'up', 30, 'the ore into the Olympus mine') if car else None
                finally: p.rest_if_hurt, p.heal_up, p.camping = rest0, heal0, False
                if r != 'level': p.issue('route', 'iron: the car not down at Olympus (%s)' % (r,)); return
                hm_ck(p, 'ir_yard')
        elif stage == 'syrtis':
            car = car_on(p, SYRTIS_CAR) or next((c for c in cars(p, SYRTIS_CAR) if c[0] == SYRTIS_CAR[0] and c[1] < 481), None)
            if not car: p.issue('route', 'iron: no rail car on the dock track at %s' % (SYRTIS_CAR,)); return
            own_light(p, 'iron: Syrtis')
            r = push_car(p, car[:2], 'up', 20, 'the car into the Syrtis mine')
            if r != 'level': p.issue('route', 'iron: the car not down at Syrtis (%s)' % (r,)); return
            hm_ck(p, 'ir_mine')
        elif stage == 'syrtis-full':
            car = ore_car(p)
            if car[1] < SYRTIS_DOCK[1]:
                if p.nav.pos()[1] >= car[1]: p.walk(car[0], car[1] - 1); p.idle()
                r = push_car(p, car[:2], 'down', SYRTIS_DOCK[1] - car[1], 'the ore onto the barge')
                if r != SYRTIS_DOCK: p.issue('route', 'iron: the ore car at %s, not on the barge' % (r,)); return
            hm_ck(p, 'ir_aboard')
            voyage_prep(p, 'to Olympus')
            if not cargo_sail(p, OLYMPUS_DOCK, 'the cargo barge to Olympus'): return
        elif stage == 'mine':
            if not iron_mine(p): return
            hm_ck(p, 'ir_up')
        elif stage == 'yard':
            iron_yard(p); return
        else: p.issue('route', 'iron: where? L%d at %s' % (p.g.state['L'], p.nav.pos())); return
    p.issue('route', 'iron: no end after 16 stages')

def iron_mine(p):
    """in the Syrtis mine: the drill to the vein; the car from below the entrance north up x 195 to the turntable (turned
    north-south for it), the table turned east-west with it, the car east to the vein; filled; back west onto the
    table, turned north-south, pushed south down x 195 over the exit (the leader on the exit takes it up with the party)"""
    full = ore_car(p)
    if not full or full[4] < 7:
        car = full or next((c for c in cars(p) if c[0] == 195 and 99 <= c[1] <= 113), None) or car_on(p, ORE_CAR)
        if not car:                                                    # (a checkpoint taken at the park: the hall out of view)
            try:
                with off_cars(p): p.walk(197, 105, near=2); p.idle()
            except NavError as e: p.log('  no way to the hall: %s' % e)
            car = next((c for c in cars(p) if c[0] == 195 and 99 <= c[1] <= 113), None) or car_on(p, ORE_CAR)
        if not car: p.issue('route', 'iron: no car in the Syrtis hall: %s' % cars(p)); return False
        p.log('  the car %s; the drill %s' % (car, drill_at(p)))
        if not getattr(p, 'solo', False):
            if not walk_to(p, *MINE_PARK, 'the party aside'): return False
            se.gather(p)
            on_track = lambda: [a['id'] for a in p.g.actors() if a['id'] != 1 and a['id'] in {m['id'] for m in p.g.state['party']}
                                and a['x'] == 195 and 100 <= a['y'] <= 113]
            for _ in range(8):                                         # (a follower still on the way up x 195 stays there in
                if not on_track(): break                               # solo mode, in the car's way: 2026-12-16)
                p.key('space', 'the party closes up')
            if on_track(): p.log('  still on the track: %s' % on_track())
            alone(p, True, 'the Avatar alone')
        if not ore_drill_ready(p): return False
        hm_ck(p, 'ir_vein')
        car0 = car
        car = full or next((c for c in cars(p) if c[0] == 195 and 99 <= c[1] <= 113), None) or car_on(p, ORE_CAR)
        if not car:                                                    # out of view from the vein: back to where it stood
            try:
                with off_cars(p): p.walk(car0[0] + 1, car0[1] - 1); p.idle()
            except NavError as e: p.log('  no way back to the car: %s' % e)
            car = next((c for c in cars(p) if c[0] == 195 and 99 <= c[1] <= 113), None) or car_on(p, ORE_CAR)
            if not car: p.issue('route', 'iron: the car lost: %s' % cars(p)); return False
        if car[0] == 195 and car[1] > 100:
            r = push_car(p, car[:2], 'up', car[1] - 100, 'the car up to the switch')
            if r != (195, 100): p.issue('route', 'iron: the car at %s, not at the switch' % (r,)); return False
            car = car_on(p, (195, 100))
        if car[:2] == (195, 100):
            if not turntable(p, SYRTIS_SWITCH, 1, 'the turntable north-south'): p.issue('use', 'iron: the turntable did not turn'); return False
            r = push_car(p, (195, 100), 'up', 1, 'the car onto the turntable')
            if r != (195, 99): p.issue('route', 'iron: the car at %s, not on the turntable' % (r,)); return False
            car = car_on(p, (195, 99))
        if car[:2] == (195, 99) and car[2] & 1:
            if not turntable(p, SYRTIS_SWITCH, 0, 'the turntable east-west'): p.issue('use', 'iron: the turntable did not turn'); return False
            car = car_on(p, (195, 99))
            if not car or car[2] & 1: p.issue('use', 'iron: the car did not turn with the table: %s' % (car,)); return False
        if car[1] == 99 and car[0] < ORE_CAR[0]:
            r = push_car(p, car[:2], 'right', ORE_CAR[0] - car[0], 'the car to the vein')
            if r != ORE_CAR: p.issue('route', 'iron: the car at %s, not below the vein' % (r,)); return False
        if not ore_load(p): p.issue('use', 'iron: the car not filled: %s' % (car_on(p, ORE_CAR),)); return False
        hm_ck(p, 'ir_loaded')
    car = ore_car(p); p.log('  the ore car: %s' % (car,))
    if car[1] == 99 and car[0] > 195:
        r = push_car(p, car[:2], 'left', car[0] - 195, 'the ore back to the turntable')
        if r != (195, 99): p.issue('route', 'iron: the ore car at %s, not on the turntable' % (r,)); return False
        car = ore_car(p)
    if car[:2] == (195, 99) and not car[2] & 1:
        if not turntable(p, SYRTIS_SWITCH, 1, 'the turntable north-south'): p.issue('use', 'iron: the turntable did not turn back'); return False
        car = ore_car(p)
    if getattr(p, 'solo', False): alone(p, False, 'party mode: all up together')
    if getattr(p, 'solo', False):                                      # 'Not everyone is here.': the others at the park, out of
        se.fetch(p, p.walk, r=4)                                       # reach of party mode (2026-12-16); each walked over
        p.solo = 'Party' not in p.g.state['msg'][-30:] and bool(far_members(p, 8))
    r = push_car(p, car[:2], 'down', 20, 'the ore out of the mine')
    if r != 'level': p.issue('route', 'iron: the ore car not up out of the mine (%s)' % (r,)); return False
    return True

def iron_yard(p):
    """L4, the Olympus mine: the ore car north up x 179 to Carnegie's turntable (turned north-south for it), turned
    east-west with it and pushed west into his box; then his talk (event 8)"""
    car = ore_car(p)
    if not car: p.issue('route', 'iron: no ore car in the Olympus mine: %s' % cars(p)); return
    if car[0] == 179 and car[1] > 196:
        r = push_car(p, car[:2], 'up', car[1] - 196, 'the ore up to the yard switch')
        if r != (179, 196): p.issue('route', 'iron: the ore car at %s, not at the yard switch' % (r,)); return
        car = ore_car(p)
    if car[:2] == (179, 196):
        if not turntable(p, YARD_SWITCH, 1, 'the yard turntable north-south'): p.issue('use', 'iron: the yard turntable did not turn'); return
        r = push_car(p, (179, 196), 'up', 1, 'the ore onto the yard turntable')
        if r != (179, 195): p.issue('route', 'iron: the ore car at %s, not on the yard turntable' % (r,)); return
        car = ore_car(p)
    if car[:2] == (179, 195) and car[2] & 1:
        if not turntable(p, YARD_SWITCH, 0, 'the yard turntable east-west'): p.issue('use', 'iron: the yard turntable did not turn'); return
        car = ore_car(p)
    if car[1] == 195 and car[0] > YARD_CAR[0]:
        r = push_car(p, car[:2], 'left', car[0] - YARD_CAR[0], 'the ore into Carnegie\'s box')
        p.log('  the ore car at %s' % (r,))
    p.log('  the ore car: %s' % (ore_car(p),))
    for _ in range(2):
        if asleep(p, CARNEGIE): wake_up(p, 'Carnegie asleep', CARNEGIE)   # (the ore came at 22:00 on a run from a new game, 2026-12-16)
        out = p.talk_to(CARNEGIE, ['ore', 'iron', 'ball'], 'Carnegie'); p.log('  Carnegie: %s' % [(k, t[-100:]) for k, t in (out or [])])
        if out is not None or 'no response' not in p.g.state['msg'].lower(): break
        wake_up(p, 'Carnegie asleep', CARNEGIE)
    if not flag(p, CARNEGIE, ORE_CAME): p.issue('flag', 'iron: Carnegie has no ore (flag 58 0x04); the car %s' % (ore_car(p),)); return
    if far_members(p, 8): exit_fetch(p, (179, 226))
    hm_ck(p, 'ir_done'); p.log('  the ore came: Carnegie has his iron')


def exit_fetch(p, ext):
    """members left at a mine's foot after a car took the party down: the arrival stacks the party on one tile of the
    one-tile track (md_levels.md §3) and a follower blocked ahead takes the best tile left, even one away from its place
    (movement_turns.md §3c), so one walks south over the mine exit and the next stops on it. Each in solo, nearest the
    exit first: stepped north over the exit by hand (the bot's map takes the exit for a wall), then walked to the Avatar"""
    home = p.nav.pos(); party = p.g.state['party']; ex, ey = ext
    far = sorted(far_members(p, 8), key=lambda t: abs(t[2] - ey))
    p.log('  members at the foot of the mine: %s' % (far,)); p.idle(); peace(p)
    try:
        for aid, mx, my in far:
            k = next((n for n, m in enumerate(party) if m['id'] == aid), None)
            if k is None: continue
            st = p.key(str(k + 1), 'solo'); p.solo = True
            if 'Solo' not in st['msg']: p.log('  solo %d: %r' % (aid, st['msg'][-40:])); continue
            for _ in range(4):
                if p.nav.pos()[1] < ey: break
                st = p.key('up', 'over the mine exit'); p.idle()
            p.log('  %d at %s (%r)' % (aid, p.nav.pos(), st['msg'][-50:]))
            for wx, wy, nr in ((180, 205, 1), (179, 197, 1), (home[0], home[1], 2)):   # up the track, then the yard
                p.nav.refresh()
                try: p.walk(wx, wy, near=nr); p.idle()
                except NavError as e: p.log('  %d to %s: %s (route %s)' % (aid, (wx, wy), e, p.nav.route(*p.nav.pos(), {(wx, wy)}) is not None))
    finally:
        st = p.key('0', 'party mode'); p.solo = 'Party' not in st['msg']
        if p.solo: p.issue('party', 'party mode refused after the mine fetch: %r' % st['msg'][-40:])
    p.log('  after the mine fetch: %s' % (far_members(p, 6),))

# ---- the theft (md_walkthrough.md theft; md_look.md §2 the strap, md_use.md §3ag the cannon, md_vehicles.md §4) -----
MICROSCOPE, MICRO_AT, STRAP, STRAP_AT = 97, (210, 620), 460, (579, 634)  # the Hellas lab's microscope; the strap the canals'
                                                       # scene left by the 1893 capsule (md_scenes.md routine 7)
ROOSEVELT, PEARY, BALLS, CANNON = 56, 61, 138, 333
REACH_BERRY, BERRY_AT = 73, (743, 521)                   # the far-reaching power (md_use.md §1, §3af); an egg of them by the colony
OLY_MINE, YARD_EXIT = (635, 497), (179, 226)           # Olympus' mine entrance (175 q 9, on the island) and its exit in the yard (L4)

def th_up(p):
    """out of Carnegie's yard (L4) by the mine exit, and off Olympus Mons' island to the colony"""
    if p.g.state['L'] == 4 and in_box(p.nav.pos(), YARD_BOX):
        if not go_level(p, YARD_EXIT[0], YARD_EXIT[1], 0, 'up out of the yard'): p.issue('route', 'theft: not up out of the yard'); return False
    if p.g.state['L'] != 0: p.issue('route', 'theft: on L%d at %s' % (p.g.state['L'], p.nav.pos())); return False
    return off_island(p)

def th_microscope(p):
    if pack_rows(p, MICROSCOPE) or flag(p, ROOSEVELT, 0x04): return True   # (Roosevelt keeps the microscope and the strap)
    if not th_up(p): return False
    fresh_day(p, 'to the Hellas lab')
    via_chamber(p, MICRO_AT, 'to the Hellas lab')
    if not walk_to(p, MICRO_AT[0], MICRO_AT[1], 'to the microscope', adj=True): return False
    if not take(p, MICRO_AT[0], MICRO_AT[1], MICROSCOPE): p.issue('get', 'theft: no microscope at %s' % (MICRO_AT,)); return False
    hm_ck(p, 'th_scope'); return True

def th_strap(p):
    """L)ook at the strap: Spector's talk (actor 2's flag 0x40, md_look.md §2), then it is taken"""
    if pack_rows(p, STRAP) or flag(p, ROOSEVELT, 0x04): return True
    if not th_up(p): return False
    fresh_day(p, 'to the 1893 capsule')
    via_chamber(p, STRAP_AT, 'to the 1893 capsule')
    if not walk_to(p, STRAP_AT[0], STRAP_AT[1], 'to the strap', adj=True): return False
    if True:
        px, py = p.nav.pos(); d = VDIR.get((STRAP_AT[0] - px, STRAP_AT[1] - py))
        if d:
            st = p.act('l', d, 'look at the strap'); p.log('  the strap: %r' % st['msg'][-120:])
            out = p._converse(st['talk'], st, ['bye'], 'Spector', True) if st.get('talk') else None
            p.log('  Spector: %r' % (out and out[0][1][-140:])); p.idle()
            if not out or 'stolen' not in out[0][1]: p.issue('look', 'theft: the strap started no talk with Spector')   # (his script clears the 0x40 once said)
    if not take(p, STRAP_AT[0], STRAP_AT[1], STRAP): p.issue('get', 'theft: no strap at %s' % (STRAP_AT,)); return False
    hm_ck(p, 'th_strap'); return True

def th_colony(p):
    """Roosevelt (the strap and the microscope carried: his flag 0x04, Rasputin named) and Peary (`ball`: his 0x04)"""
    if flag(p, ROOSEVELT, 0x04) and flag(p, PEARY, 0x04): return True
    if not th_up(p): return False
    if not flag(p, ROOSEVELT, 0x04):
        via_chamber(p, COLONY_STAIRS, 'to Roosevelt')
        talk_where(p, ROOSEVELT, ['clue', 'bye'], 'Roosevelt')
        if not flag(p, ROOSEVELT, 0x04): p.issue('talk', 'theft: Roosevelt did not name the thief (flag 56 0x04)'); return False
    if not flag(p, PEARY, 0x04):
        talk_where(p, PEARY, ['argy', 'gate', 'ball', 'bye'], 'Peary')
        if not flag(p, PEARY, 0x04): p.issue('talk', 'theft: Peary said nothing of cannonballs (flag 61 0x04)'); return False
    hm_ck(p, 'th_colony'); return True

def th_torches(p, want=4):
    """torches from the colony's crate (no lamp oil left: below ground the lantern stays dark, and in the dark no member
    is `here` to hand a thing to, se_move.md §5)"""
    if count(p, TORCH) >= want or count(p, LAMP_OIL) or p.g.state['L'] != 0 or on_island(p): return
    via_chamber(p, COLONY_TORCHES, 'to the colony\'s torches')
    if cheb(p.nav.pos(), COLONY_TORCHES) > 40: p.log('  torches: not by the colony (%s)' % (p.nav.pos(),)); return
    try:
        box = on_tile(p, *COLONY_TORCHES, CRATE)
        if box and box[0].get('fr') == 1: open_at(p, *COLONY_TORCHES, CRATE)
        for _ in range(3):
            if not any(o['obj'] == TORCH and (o['x'], o['y']) == COLONY_TORCHES for o in p.g.objects()[0]): break
            if not take(p, *COLONY_TORCHES, TORCH): break
    except NavError as e: p.log('  torches: %s' % e)
    p.log('  torches: %d' % count(p, TORCH))

SHED_KEEP = (TINDER, LANTERN, LIT_LANTERN, TORCH, LIT_TORCH, LAMP_OIL, TONGS, REACH_BERRY)

def shed(p, need, who=1, keep=SHED_KEEP):
    """member who's load lightened until `need` tenths of a stone more fit (a script's NEW onto a pack refuses what
    is too heavy: Carnegie's cannonballs, 15 stones): its heaviest loose things to the member with the most room"""
    together(p); p.idle()                                             # (a hand-over needs the taker within 4, se_move.md §5)
    tried = set()
    for _ in range(16):
        ld = {m['id']: (m.get('wt') or 0, m.get('lim') or 0) for m in p.g.state['party']}
        if who not in ld or ld[who][1] - ld[who][0] >= need: return True
        rows = sorted((r for r in p.g.objects()[1] if r.get('own', 1) == who and not r.get('in', 0) and r['obj'] not in keep
                       and r['obj'] not in tried), key=lambda r: -obj_wt(r['obj']) * max(1, r.get('qty') or 1))
        gave = False
        for r in rows:                                   # the heaviest that someone has room for (a big stack no one can take
            wt = obj_wt(r['obj']) * max(1, r.get('qty') or 1)   # gives way to the next: Carnegie's cannonballs, 2026-12-19)
            if wt <= 0: continue
            for to in sorted((m for m in ld if m != who and ld[m][1] - ld[m][0] >= wt), key=lambda m: ld[m][0] - ld[m][1]):
                p.log('  shed: %s (%d) from %d to %d; loads %s' % (r.get('name'), r['obj'], who, to, ld))
                give_to(p, r['obj'], to); p.idle()
                w1 = next((m.get('wt') or 0 for m in p.g.state['party'] if m['id'] == who), 0)
                if w1 < ld[who][0]: gave = True; break
            tried.add(r['obj'])
            if gave: break
        if not gave: break
    ld = {m['id']: (m.get('wt') or 0, m.get('lim') or 0) for m in p.g.state['party']}
    p.issue('item', 'shed: %d has no room for %d (loads %s)' % (who, need, ld)); return False

def th_balls(p):
    """Carnegie in his yard: `ball`, Y: the steel cannonballs (138, 15 stones) into a pack with room"""
    if pack_rows(p, BALLS) or any(o['obj'] == CANNON and o.get('q') for o in p.g.objects()[0]): return True
    if p.g.state['L'] != 4:
        th_torches(p)
        shed(p, obj_wt(BALLS) + 5)                                     # (on the surface, lit and together)
        if not to_island(p): return False
        if not walk_to(p, OLY_MINE[0], OLY_MINE[1] + 2, 'to the Olympus mine', adj=True): return False
        if not go_level(p, OLY_MINE[0], OLY_MINE[1], 4, 'down the Olympus mine'): p.issue('route', 'theft: not down the Olympus mine'); return False
    talk_where(p, CARNEGIE, ['ball', 'bye'], 'Carnegie', first=lambda: (make_room(p, 1), shed(p, obj_wt(BALLS) + 5)))
    if not pack_rows(p, BALLS): p.issue('talk', 'theft: Carnegie made no cannonballs'); return False
    p.log('  the cannonballs carried by %s' % [r.get('own', 1) for r in pack_rows(p, BALLS)])
    hm_ck(p, 'th_balls'); return True

def elephant(p, want=40):
    """the elephant gun's rounds left at the east cache (its crate's 25, the 45 lift_off put down, 25 more pushed aside), and
    the pistol rounds with them, when someone carries such a gun and the party is short of rounds: Sherman left with his
    gun and every spare round, and the Avatar boxed the sextellegers by the 1893 capsule (the A500, 2026-12-23)"""
    if p.g.state['L'] != 0 or not count(p, 46) or count(p, 59) + count(p, 60) >= want: return
    via_chamber(p, EAST_AMMO[0][:2], 'the elephant rounds')
    if cheb(p.nav.pos(), EAST_AMMO[0][:2]) >= 60: p.log('  the elephant rounds: the east cache is too far from %s' % (p.nav.pos(),)); return
    try:
        walk_to(p, EAST_AMMO[0][0], EAST_AMMO[0][1], 'to the east cache', adj=True)
        for a in (60, 57):
            for x, y in sorted({(o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] == a and cheb((o['x'], o['y']), (893, 636)) <= 8}):
                take(p, x, y, a, tries=4)
    except NavError as e: p.log('  the elephant rounds: %s' % e)
    p.log('  the elephant rounds: %d, pistol rounds %d; loads %s' % (count(p, 60), count(p, 57), {m['id']: (m.get('wt'), m.get('lim')) for m in p.g.state['party']}))

def seg_theft(p, kw):
    """the phlogistonite stolen (md_walkthrough.md theft): the microscope from the Hellas lab, the strap by the 1893
    capsule (looked at: Spector), Roosevelt names Rasputin, Peary asks for steel balls, Carnegie makes them; then the
    gun barge's cannon at Argyre's gate (th_gate)"""
    if flag(p, 65, 0x04): p.log('  the gate is down already'); return
    armed = False
    for step in (th_microscope, th_strap, th_colony, th_balls):
        if not armed and p.g.state['L'] == 0: elephant(p); arm(p); armed = True   # the guns loaded (room for the rounds made) on the surface,
        if not step(p): return                                        # before the sextellegers' land by the 1893 capsule: three
                                                                      # members died there with a saber (2026-12-19)
    th_gate(p)

GUN_Q, GUN_HOME = 5, (1000, 532)                         # the small gun barge: 12 parts about its controller, the cannon (333,
GUN_OFF = [(i, j) for i in (-1, 0, 1, 2) for j in (-1, 0, 1)]   # frame 3: west) on its west edge; it lies a canal row off both banks
GUN_START = {(GUN_HOME[0] + i, GUN_HOME[1] + j) for i, j in GUN_OFF}   # its start (the map's own list: the barge has left it)
GUN_AT, GATE_AT = (942, 651), (937, 651)                 # the controller where the cannon (941,651) has the gate 4 tiles west

def gun_hull(p, c=None):
    c = c or barge_ctl(p)
    return {(c[0] + i, c[1] + j) for i, j in GUN_OFF} if c else set()

def gun_plan(p, goal):
    """the fewest one-tile moves of the gun barge's hull (4 x 3) to the controller place goal: every hull tile canal (the
    pass dump's 0x40) with no stop on it (the map's start and what is in view now: things below 461, actors, other
    barges; md_vehicles.md §4). A list of controller places, or None"""
    c = barge_ctl(p)
    if not c: return None
    S = p.nav.span; aboard = gun_hull(p, c)
    stops = (cargo_static(p) | {(o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] < 461 and
             not (o['obj'] in (BARGE_PART, BARGE_CTL) and o.get('q') == GUN_Q)}
             | {(a['x'], a['y']) for a in p.g.actors() if a['id'] not in {m['id'] for m in p.g.state['party']}}) - aboard - GUN_START
    ok = lambda x, y: all(0 <= tx < S and 0 <= ty < S and p.nav.pm[ty * S + tx] & 0x40 and (tx, ty) not in stops for tx, ty in gun_hull(p, (x, y)))
    prev = {c: None}; q = [c]
    for n in q:
        if n == goal:
            path = []
            while n != c: path.append(n); n = prev[n]
            return path[::-1]
        for d in LEVER_KEY:
            m = (n[0] + d[0], n[1] + d[1])
            if m not in prev and ok(*m): prev[m] = n; q.append(m)
    p.log('  the gun barge: no way from %s to %s (%d places reached)' % (c, goal, len(prev)))
    return None

def gun_board(p):
    """every member onto the gun barge's deck (in party mode it goes only with all aboard): the leader to the deck below
    the controller (the lever beside it), the others following; True when all stand on it"""
    ids = {m['id'] for m in p.g.state['party']}
    for k in range(10):
        c = barge_ctl(p)
        if not c: return False
        hull = gun_hull(p, c); spot = (c[0], c[1] + 1)
        off = [(a['id'], a['x'], a['y']) for a in p.g.actors() if a['id'] in ids and (a['x'], a['y']) not in hull]
        if p.nav.pos() == spot and not off: return True
        if p.nav.pos() != spot:
            try: p.nav.refresh(); p.walk(*spot); p.idle()
            except NavError as e: p.log('  aboard the gun barge: no way to %s: %s' % (spot, e))
        elif k >= 4:                                                   # a follower beside the leader stays put (2026-12-16:
            slots = [m['id'] for m in p.g.state['party']]              # Chsheket on the bank by the deck): each walked aboard
            for aid, _, _ in off:
                taken = {(a['x'], a['y']) for a in p.g.actors()}
                free = sorted((t for t in hull if t not in taken and p.nav.cost(*t) is not None), key=lambda t: cheb(t, spot))
                place_member(p, slots.index(aid) + 1, free)
        else: p.key('space', 'wait for %s to come aboard' % off); p.idle()
    p.issue('route', 'theft: not all aboard the gun barge: %s' % off); return False

def th_berries(p):
    """the far-reaching berries (73) from their egg by the colony, carried (the power wears off on the way: eaten at the barge)"""
    if count(p, REACH_BERRY) >= 2: return True
    if not th_up(p): return False
    fresh_day(p, 'to the berries')
    via_chamber(p, BERRY_AT, 'to the berries')
    for k in range(8):                                                 # two eggs of 40% (md_eggs.md §1, §3): a miss spends the egg
        if k and not walk_to(p, BERRY_AT[0], BERRY_AT[1] - 46, 'away from the berry eggs'): return False   # until the party is 20 off
        if not walk_to(p, BERRY_AT[0], BERRY_AT[1] - 12, 'near the berries'): return False   # (an egg hatches over 8 tiles off, md_eggs.md §2)
        p.key('space', 'a turn'); p.idle()
        bs = [o for o in p.g.objects()[0] if o['obj'] == REACH_BERRY and cheb((o['x'], o['y']), BERRY_AT) <= 6]
        p.log('  berries: %s' % [(o['x'], o['y'], o.get('qty')) for o in bs])
        for o in bs: take(p, o['x'], o['y'], REACH_BERRY)
        if count(p, REACH_BERRY) >= 2: return True
    p.issue('get', 'theft: %d far-reaching berries' % count(p, REACH_BERRY)); return count(p, REACH_BERRY) > 0

def th_aboard(p):
    """onto the gun barge: from its south bank, a berry eaten and its lever pushed south from afar (U)se's reach 1 + the
    level with the power, md_use.md §1): the hull goes a row south and stops against the bank (md_vehicles.md §4)"""
    c = barge_ctl(p)
    if c and p.nav.pos() in gun_hull(p, c): return gun_board(p)
    if not th_berries(p) or not th_up(p): return False
    fresh_day(p, 'to the gun barge')
    via_chamber(p, GUN_HOME, 'to the gun barge')
    if not walk_to(p, GUN_HOME[0], GUN_HOME[1] + 3, 'to the gun barge\'s bank'): return False
    hm_ck(p, 'th_bank')
    c = barge_ctl(p); p.log('  the gun barge at %s, its frame %s' % (c, barge_frame(p)))
    if not c: p.issue('route', 'theft: no gun barge in view at %s' % (p.nav.pos(),)); return False
    if not any(p.nav.cost(t[0] + dx, t[1] + dy) is not None for t in gun_hull(p, c) for dx, dy in VDIR):
        rows = [r for r in pack_rows(p, REACH_BERRY) if not r.get('in', 0)]
        if rows:
            p.idle(); p.key('u'); st = p.display_pick(rows[0]); p.log('  a berry eaten: %r' % (st and st['msg'][-90:])); p.idle()
        bank = (c[0], c[1] + 3)
        if p.nav.pos() != bank and not walk_to(p, bank[0], bank[1], 'below the controller'): return False
        far_verb(p, 'u', c[0], c[1], 'the gun barge lever from the bank'); st = p.key('down', 'the lever south'); p.idle()
        p.log('  the lever: %r; frame %s' % (st['msg'][-60:], barge_frame(p)))
        for _ in range(6):
            p.key('space', 'the barge moves'); p.idle()
            if barge_frame(p) == 4: break
        p.log('  the gun barge now at %s, frame %s' % (barge_ctl(p), barge_frame(p)))
    p.nav.refresh()
    return gun_board(p)

def clear_cannon(p, cn):
    """a member standing on the gun barge's cannon walked to another deck tile (the cannon's U)se and On take whoever stands
    on it first)"""
    t = (cn['x'], cn['y']); slots = [m['id'] for m in p.g.state['party']]
    for a in p.g.actors():
        if (a['x'], a['y']) != t or a['id'] not in slots or a['id'] == 1: continue
        taken = {(b['x'], b['y']) for b in p.g.actors()}; c = barge_ctl(p)
        free = sorted((h for h in gun_hull(p) if h not in taken and h != t and (not c or h != (c[0], c[1] + 1))
                       and p.nav.cost(*h) is not None), key=lambda h: -cheb(h, t))
        place_member(p, slots.index(a['id']) + 1, free)

def th_gate(p):
    """the steel balls On the cannon (rule 41), the gun barge down the canals to Argyre's east gate, the cannon fired
    (rule 25) until `Kaboom!` (actor 65's flag 0x04)"""
    p.barge_q = GUN_Q
    try:
        if not th_aboard(p): return
        hm_ck(p, 'th_aboard')
        cn = next((o for o in p.g.objects()[0] if o['obj'] == CANNON and (o['x'], o['y']) in gun_hull(p)), None)
        if not cn: p.issue('route', 'theft: no cannon on the gun barge'); return
        if not cn.get('q'):
            rows = [r for r in pack_rows(p, BALLS) if not r.get('in', 0)]
            if not rows: p.issue('item', 'theft: no cannonballs carried'); return
            clear_cannon(p, cn)                                        # (one standing on it takes the On: 'has no effect on a metal
            use_on(p, rows[0], cn['x'], cn['y'], 'the cannonballs on the cannon')   # woman.', 2026-12-16)
            cn = next((o for o in p.g.objects()[0] if o['obj'] == CANNON and (o['x'], o['y']) in gun_hull(p)), cn)
            if not cn.get('q'): p.issue('use', 'theft: the cannon not loaded: %r' % p.g.state['msg'][-60:]); return
            gun_board(p)
        for _ in range(6):
            if barge_ctl(p) == GUN_AT: break
            if not gun_board(p): return
            path = gun_plan(p, GUN_AT)
            if not path: p.issue('route', 'theft: no canal way for the gun barge from %s' % (barge_ctl(p),)); return
            p.log('  the gun barge: %d moves from %s at %02d:%02d' % (len(path), barge_ctl(p), p.g.state['min'] // 60, p.g.state['min'] % 60))
            barge_go(p, path)
        if barge_ctl(p) != GUN_AT: p.issue('route', 'theft: the gun barge stopped at %s' % (barge_ctl(p),)); return
        hm_ck(p, 'th_gate')
        for k in range(4):
            cn = next((o for o in p.g.objects()[0] if o['obj'] == CANNON and (o['x'], o['y']) in gun_hull(p)), None)
            px, py = p.nav.pos(); d = cn and VDIR.get((cn['x'] - px, cn['y'] - py))
            if not d:
                try: p.walk(cn['x'] + 1, cn['y'] + 1); p.idle()
                except NavError as e: p.log('  to the cannon: %s' % e)
                px, py = p.nav.pos(); d = VDIR.get((cn['x'] - px, cn['y'] - py))
            if not d: p.issue('route', 'theft: not beside the cannon at %s' % (p.nav.pos(),)); return
            clear_cannon(p, cn)
            p.log('  before the shot: the cannon %s frame %s q %s; the gate %s; in the line %s' % ((cn['x'], cn['y']), cn.get('fr'), cn.get('q'),
                  sorted((o['x'], o['y'], o.get('fr')) for o in p.g.objects()[0] if o['obj'] == 173 and cheb((o['x'], o['y']), GATE_AT) <= 3),
                  sorted((a['id'], a['x'], a['y'], a.get('hp')) for a in p.g.actors() if cheb((a['x'], a['y']), (cn['x'] - 4, cn['y'])) <= 4)))
            st = p.act('u', d, 'fire the cannon'); p.log('  the cannon: %r' % st['msg'][-120:]); p.idle()
            if flag(p, 65, 0x04): break
        if not flag(p, 65, 0x04): p.issue('use', 'theft: the gate stands (flag 65 0x04 unset)'); return
        p.idle(); p.nav.refresh()                                       # (the deck's tiles where it lay were water in the old map)
        hm_ck(p, 'th_done'); p.log('  the gate of Argyre is down')
    finally: p.barge_q = None

# ---- Argyre (md_walkthrough.md argyre; md_use.md §3ak case 5, §3al rule 51; Bernhardt's script 62) ----
ROUGE, PIGMENT, RUBBER, BERNHARDT, LADY = 78, 123, 332, 62, 354
ROUGE_AT = [(901, 663), (884, 629), (877, 631), (872, 646)]   # the clumps lying in Argyre (loose: G)et)
SPRAY_AT, SPRAY_PANEL, SPRAY_CRATE = (73, 58), (76, 58), (77, 59)   # L4, the pumping station's west room (door (72,60)):
                                                                    # the sprayer system 276 (walkable), its cabinet 457 q 5
                                                                    # with the panel, the open crate holding two rubbers
def treated(p): return any(a['id'] == CHSHEKET and 1456 <= (a.get('tile') or 0) < 1472 for a in p.g.actors())   # (the lady 354's tiles)

def ar_berries(p, want=2):
    """the rouge berries lying in Argyre (its east gate blown down)"""
    if count(p, ROUGE) >= want or count(p, PIGMENT) or treated(p): return True
    if p.g.state['L'] != 0: p.issue('route', 'argyre: on L%d for the berries' % p.g.state['L']); return False
    for x, y in ROUGE_AT:
        if count(p, ROUGE) >= want: break
        try:
            if not walk_to(p, x, y, 'to the rouge berries', adj=True): continue
            if on_tile(p, x, y, ROUGE): take(p, x, y, ROUGE)
        except NavError as e: p.log('  berries at (%d,%d): %s' % (x, y, e))
        if p.foes(): p.fight(); p.idle()
    p.log('  rouge berries: %d' % count(p, ROUGE))
    if not count(p, ROUGE): p.issue('route', 'argyre: no rouge berries'); return False
    hm_ck(p, 'ar_berries'); return True

def ar_dye(p):
    """Bernhardt with the metal woman beside her (her greeting's NPCNEARBY 6 sets her 0x08), `disg` (0x20), `roug`
    (0x40), `roug` again with the berries carried: they become a pigment jar (123)"""
    if count(p, PIGMENT) or treated(p): return True
    if p.g.state['L'] != 0: p.issue('route', 'argyre: on L%d for Bernhardt' % p.g.state['L']); return False
    if on_island(p): p.issue('route', 'argyre: on the island'); return False
    via_chamber(p, COLONY_STAIRS, 'to Bernhardt')
    out = talk_where(p, BERNHARDT, ['disg', 'roug', 'roug', 'bye'], 'Bernhardt')
    if not count(p, PIGMENT):
        p.issue('talk', 'argyre: Bernhardt made no pigment (her flags %02x): %r' % (p.g.flags().get(BERNHARDT, [0])[0], [(w, (t or '')[-80:]) for w, t in (out or [])]))
        return False
    hm_ck(p, 'ar_dye'); return True

def ar_spray(p):
    """down to the pumping station; a rubber from the crate and the pigment On the sprayer system (rule 51); Chsheket
    alone onto the sprayer's tile, the Avatar alone to the panel: U)sed (case 5) she is treated (her shape 354, scene 8)"""
    if treated(p): return True
    if p.g.state['L'] != 4:
        if p.g.state['L'] != 0: p.issue('route', 'argyre: on L%d for the pumping station' % p.g.state['L']); return False
        fresh_day(p, 'to the pumping station')
        via_chamber(p, PUMP_STAIRS, 'to the pumping station')
        if not by(p, PUMP_STAIRS, 12) and not walk_to(p, PUMP_STAIRS[0], PUMP_STAIRS[1] + 3, 'to the pumping station', adj=True): return False
        if not go_level(p, PUMP_STAIRS[0], PUMP_STAIRS[1], 4, 'down to the pumping station'):
            p.issue('route', 'argyre: not down the stairs'); return False
        hm_ck(p, 'ar_below')
    md_torch(p)
    if not count(p, RUBBER):
        for _ in range(2):
            if take(p, *SPRAY_CRATE, RUBBER): break
            open_at(p, *SPRAY_CRATE, 284)
    for obj_n, what in ((RUBBER, 'the rubber'), (PIGMENT, 'the pigment')):
        rows = pod_rows(p, obj_n)
        if not rows: p.issue('item', 'argyre: no %s for the sprayer' % what); return False
        st = use_on(p, rows[0], SPRAY_AT[0], SPRAY_AT[1], what + ' on the sprayer')
        p.log('  %s: %r' % (what, st and st['msg'][-90:]))
    ids = [m['id'] for m in p.g.state['party']]
    if CHSHEKET not in ids: p.issue('party', 'argyre: Chsheket is not in the party'); return False
    try:
        def members(): return [(a['id'], a['x'], a['y'], a.get('tile')) for a in p.g.actors() if a['id'] in ids]
        st = p.key(str(ids.index(CHSHEKET) + 1), 'Chsheket alone'); p.solo = 'Solo' in st['msg']
        p.log('  solo Chsheket: %r; members %s' % (st['msg'][-40:], members()))
        walk_to(p, SPRAY_AT[0], SPRAY_AT[1], 'Chsheket under the sprayer')
        p.log('  walked: at %s; members %s' % (p.nav.pos(), members()))
        st = p.key('1', 'the Avatar alone'); p.solo = 'Solo' in st['msg']
        p.log('  solo Avatar: %r; members %s' % (st['msg'][-40:], members()))
        walk_to(p, SPRAY_PANEL[0], SPRAY_PANEL[1], 'to the panel', adj=True)
        p.log('  by the panel: at %s; members %s' % (p.nav.pos(), members()))
        st = use_at(p, *SPRAY_PANEL); m = st['msg']; p.log('  the panel: %r' % m[m.rfind('Use-'):][:200])
        through_scene(p)
    finally:
        st = p.key('0', 'party mode'); p.solo = 'Party' not in st['msg']; p.nav.refresh()
    p.log('  Chsheket: %s' % [(a['id'], a.get('tile'), a['x'], a['y']) for a in p.g.actors() if a['id'] == CHSHEKET])
    if not treated(p): p.issue('use', 'argyre: Chsheket not treated'); return False
    hm_ck(p, 'ar_done'); return True

def seg_argyre(p, kw):
    """Chsheket disguised (md_walkthrough.md argyre): the rouge berries from Argyre, Bernhardt's pigment, the rubber and
    the pigment in the pumping station's sprayer, Chsheket under it, its panel U)sed"""
    if treated(p): p.log('  Chsheket is treated already'); return
    for step in (ar_berries, ar_dye, ar_spray):
        if not step(p): p.issue('route', 'argyre: %s did not finish, at L%d %s' % (step.__name__, p.g.state['L'], p.nav.pos())); return
    p.log('  Chsheket is treated')

def ed_clemens(p):
    """Clemens (87): the Mississippi in the dream; the barge (its lever: the controller 418) between the sandbars
    (120: invisible but those with pages), 25 of the 33 pages (122) gathered, Clemens' talk makes them a book (88),
    the book into the post box (84) at (219,68) on its island at the river's end: he is rescued and you wake"""
    if tflag(p, CLEMENS) & 0x80: return True
    if not in_box(p.nav.pos(), CLEM_BOX) and not ely_dream(p, 'clemens'): return False
    p.nav.refresh(); c = barge_ctl(p)
    p.log('  on the barge: controller %s, party at %s, pass bits there %s' % (c, p.nav.pos(), c and '%02x' % p.nav.pm[c[1] * p.nav.span + c[0]]))
    if not c: p.issue('route', 'clemens: no barge'); return False
    for _ in range(40):                                                # the pages, the nearest first (by the barge's way)
        if count(p, PAGE) >= 25 or count(p, MANUSCRIPT): break
        pages = [o for o in p.g.objects()[0] if o['obj'] == PAGE and in_box((o['x'], o['y']), CLEM_BOX)]
        if not pages: break
        best = None; cl = p.actor(CLEMENS); c = barge_ctl(p)
        rider = (cl['x'] - c[0], cl['y'] - c[1]) if cl else None          # Clemens rides a corner of the hull: not walked through
        for o in pages:
            P = (o['x'], o['y']); path = barge_plan(p, {(P[0] - i, P[1] - j) for i, j in RING if edge_of(i, j) != rider})
            if path is not None and (best is None or len(path) < len(best[1])): best = (o, path)
        if not best: p.issue('route', 'clemens: no page within the barge\'s reach (%d carried, %d lying)' % (count(p, PAGE), len(pages))); return False
        o, path = best; n0 = count(p, PAGE); c0 = barge_ctl(p)
        if not barge_go(p, path):
            if barge_ctl(p) == c0: p.issue('route', 'clemens: the barge does not move from %s' % (c0,)); return False
            continue
        p.nav.refresh(); take(p, o['x'], o['y'], PAGE)
        p.log('  page at (%d,%d): %d carried' % (o['x'], o['y'], count(p, PAGE)))
        if count(p, PAGE) == n0: p.issue('item', 'clemens: the page at (%d,%d) not taken' % (o['x'], o['y'])); return False
    if count(p, PAGE) < 25 and not count(p, MANUSCRIPT): p.issue('item', 'clemens: %d pages' % count(p, PAGE)); return False
    if not count(p, MANUSCRIPT):
        out = p.talk_to(CLEMENS, ['page', 'page'], 'Clemens'); p.idle()     # (his first meeting's `Where have you been?` takes any first word)
        p.log('  Clemens: book %d, pages %d' % (count(p, MANUSCRIPT), count(p, PAGE)))
        if not count(p, MANUSCRIPT): p.issue('talk', 'clemens: no book'); return False
        if os.environ.get('MD_CLEM_CK'): checkpoint(p, p.g.hd, p.g.out, 'ed_clem_book')   # (dev) the barge's last leg again from here
    if not barge_beside(p, POST_ISLAND): p.issue('route', 'clemens: the post box island not reached (%s)' % (barge_ctl(p),)); return False
    p.nav.refresh()
    row = next((r for r in p.g.objects()[1] if r['obj'] == MANUSCRIPT), None)
    st = use_on(p, row, *MAILBOX, 'the book into the post box')
    if st and st.get('talk'): p._converse(st['talk'], st, [], 'Clemens', True)
    wake_out(p)
    p.log('  after Clemens: L%d %s, his flags 0x%02x' % (p.g.state['L'], p.nav.pos(), tflag(p, CLEMENS)))
    if not tflag(p, CLEMENS) & 0x80: p.issue('route', 'dream: Clemens not rescued (flags 0x%02x)' % tflag(p, CLEMENS)); return False
    return True

EARP, WEST_BOX, AUCTIONEER, MARSHALL, DOLLARS, SABER, BODY = 83, (8, 16, 40, 58), 90, 92, 24, 56, 341

def ed_earp(p):
    """Earp (83): the Wild West. Arriving in the corral, the dream self carries dreamstuff holding a saber, and proto
    martians (364) come (md_dream.md §6 the Wild West): the saber imagined (rule 53) and readied, the fight; the last
    one down, the party's bodies lie in town holding dollars (§7 the Wild West's end): searched and the dollars taken;
    the auctioneer (90) sells the grey (Marshall, 92) to a bid of 35 or more (Clanton gives up: the script's 0x0917);
    Marshall told he is free: event 52, Earp rescued, you wake"""
    if tflag(p, EARP) & 0x80: return True
    if not in_box(p.nav.pos(), WEST_BOX) and not ely_dream(p, 'earp'): return False
    me = p.g.state['party'][0]['id']
    def worn(on): p.g.objects(); return any(r['obj'] == on for r in p.g.ready if r['id'] == me)
    bodies = lambda: [o for o in p.g.objects()[0] if o['obj'] == BODY and in_box((o['x'], o['y']), WEST_BOX)]
    p.log('  the Wild West: at %s, carried %s; creatures %s' % (p.nav.pos(), sorted(r['obj'] for r in p.g.objects()[1]),
          [(a['id'], a.get('tile'), a['x'], a['y'], a['hp'], a.get('hostile')) for a in p.g.actors() if in_box((a['x'], a['y']), WEST_BOX) and a['id'] != me]))
    rows = p.g.objects()[1]
    p.log('  pack owners %s; dreamstuff, saber, dollars: %s' % (sorted({r.get('own') for r in rows}),
          [(r['obj'], r.get('own'), r.get('in'), r['qty']) for r in rows if r['obj'] in (DSTUFF, SABER, DOLLARS)]))
    loose = lambda on: any(r['obj'] == on and r.get('own', 1) == me and not r.get('in', 0) for r in p.g.objects()[1])
    if not bodies() and not count(p, DOLLARS, me):
        if not loose(SABER) and not worn(SABER) and loose(DSTUFF):
            st = p.use_pack(DSTUFF); p.log('  the dreamstuff: %r' % (st and st['msg'][-60:])); p.idle()
        if loose(SABER) and not worn(SABER): ready(p, SABER, 1); p.idle()
        p.log('  readied %s' % [r['obj'] for r in p.g.ready if r['id'] == me])
        ms0 = p.mark_stale; p.mark_stale = False; p.unhurt = {}          # these are fought to the last (the Wild West's end needs it)
        try:
            for _ in range(6):
                if not p.foes(): break
                p.fight(loot=False); p.idle()
        finally: p.mark_stale = ms0
        for _ in range(20):                                            # the fade, `You wake up!`, `All your friends have been killed!`
            if bodies(): break
            p.key('space', 'the Wild West\'s end'); p.idle()
        p.log('  after the fight: at %s; bodies %s' % (p.nav.pos(), [(o['x'], o['y']) for o in bodies()]))
        if not bodies(): p.issue('combat', 'earp: no bodies after the fight (foes %s)' % [(a['id'], a['x'], a['y'], a['hp']) for a in p.foes()]); return False
    for o in bodies():                                                 # each body searched (md_look.md §3), its dollars taken
        if count(p, DOLLARS, me) >= 40: break
        search_at(p, o['x'], o['y'])
        for _ in range(3):
            if not any(d['obj'] == DOLLARS and (d['x'], d['y']) == (o['x'], o['y']) for d in p.g.objects()[0]): break
            take(p, o['x'], o['y'], DOLLARS)
        p.log('  body at (%d,%d): %d dollars carried' % (o['x'], o['y'], count(p, DOLLARS, me)))
    money = count(p, DOLLARS, me)
    if money < 35: p.issue('item', 'earp: %d dollars, the grey needs 35' % money); return False
    out = p.talk_to(AUCTIONEER, ['bid', 'grey', str(min(money, 36))], 'the auctioneer'); p.idle()
    p.log('  the auction: %r; dollars left %d, Marshall\'s flags 0x%02x' % (out and out[-1][1][-120:], count(p, DOLLARS, me), tflag(p, MARSHALL)))
    out = p.talk_to(MARSHALL, ['free'], 'Marshall'); p.idle()
    p.log('  Marshall: %r' % (out and out[-1][1][-100:]))
    wake_out(p)
    p.log('  after Earp: L%d %s, his flags 0x%02x' % (p.g.state['L'], p.nav.pos(), tflag(p, EARP)))
    if not tflag(p, EARP) & 0x80: p.issue('route', 'dream: Earp not rescued (flags 0x%02x)' % tflag(p, EARP)); return False
    return True

# ---- the second dream (md_walkthrough.md argyredream; md_dream.md §2.4, §5, §11) ----
RASPUTIN, RASPUTIN_AT = 70, (915, 642)                  # freed in Argyre's scene 8; his `name` sets 0x01 (the machine's q 3)
ARGYRE_SEAT, ARGYRE_CABINET = (915, 675), (917, 673)
ASTAROTH, FAULINEI, NOSFENTOR, TARPCH, SHARTEK, DOUBLE = 106, 107, 108, 104, 103, 109
ELIXIR, SABER = 121, 56
AD_START, AD_MAZE, AD_HATE, AD_TARPCH, AD_COWARD, AD_DESERT, AD_RAX = (53, 38), (52, 11), (18, 36), (27, 26), (106, 44), (83, 40), (124, 22)
FAULINEI_TP, ASTAROTH_TP, NOSFENTOR_TP = (52, 33), (18, 35), (106, 43)    # the teleporters events 101, 102, 104 make
MAZE_DOORS = {(59, 12): (59, 17), (43, 15): (40, 15)}  # Shartek's event 105 opens one door (219); the teleporter behind it
ELIXIR_STUFF, RAX_TP = (27, 19), (83, 13)               # the dreamstuff holding the elixir; the desert's way on (st 0xc0)
MAZE_BOX, HATE_BOX, TARPCH_BOX = (40, 8, 62, 24), (14, 30, 24, 40), (18, 10, 32, 28)
COWARD_BOX, DESERT_BOX, RAX_BOX = (104, 40, 110, 47), (80, 8, 88, 48), (100, 8, 140, 30)

def dream_hp(p): return (p.g.state.get('party') or [{}])[0].get('hp')   # (the dream self, reported in slot 1)

def ad_box(p):
    """which part of the second dream the party is in"""
    if p.g.state['L'] != 3: return None
    pos = p.nav.pos()
    for name, box in (('maze', MAZE_BOX), ('hate', HATE_BOX), ('tarpch', TARPCH_BOX), ('coward', COWARD_BOX),
                      ('desert', DESERT_BOX), ('rax', RAX_BOX)):
        if in_box(pos, box): return name
    return 'start'

def close_talk(p, n=8):
    """a talk that ended on its own still shows its last page ('Talk-' up): a key closes it, and only then do its
    deferred actions run (converse.md §6e: the Shadowlords' obelisks)"""
    for _ in range(n):
        if not p.g.state.get('talk'): break
        p.key('space', 'close the talk')
    p.idle(); p.nav.refresh()

def end_talk(p, st, who):
    """a talk a U)se opened answered to its end (its events run when it closes), then any scene after it"""
    if st and st.get('talk'): p._converse(st['talk'], st, [], who, True)
    through_scene(p)

def ad_rasputin(p):
    """up from the pumping station, to Argyre: Rasputin (70) `name` (his flag 0x01: Argyre's machine works)"""
    if flag(p, RASPUTIN, 0x01): return True
    if p.g.state['L'] == 4 and not go_level(p, 94, 40, 0, 'up from the pumping station'):
        p.issue('route', 'argyre dream: not up the stairs'); return False
    if p.g.state['L'] != 0: p.issue('route', 'argyre dream: on L%d for Rasputin' % p.g.state['L']); return False
    if not via_chamber(p, RASPUTIN_AT, 'to Argyre') and cheb(p.nav.pos(), RASPUTIN_AT) > 120:    # (the pumping station's stairs lie in
        go_level(p, *CH_PIECE[4][2], 0, 'to Argyre: the chamber 4 to 2', there=lambda: by(p, CH_AT[2]))   # on_island's rough box)
    out = talk_where(p, RASPUTIN, ['name', 'bye'], 'Rasputin')
    if not flag(p, RASPUTIN, 0x01):
        p.issue('talk', 'argyre dream: Rasputin\'s 0x01 not set (flags %02x): %r' % (tflag(p, RASPUTIN), [(w, (t or '')[-80:]) for w, t in (out or [])]))
        return False
    hm_ck(p, 'ad_rasputin'); return True

def ad_enter(p):
    """the Avatar in Argyre's seat, Spector at its panel (q 3): MIDGAMEB, the second dream at (53,38) L3"""
    if p.g.state['L'] == 3: return True
    if not by(p, ARGYRE_SEAT, 40) and not walk_to(p, ARGYRE_SEAT[0], ARGYRE_SEAT[1], 'to Argyre\'s machine', adj=True): return False
    if not dream_enter(p, seat=ARGYRE_SEAT, cabinet=ARGYRE_CABINET, lv=3): return False
    p.log('  in the second dream: %s, hp %s, area tiles %s' % (p.nav.pos(), dream_hp(p), ad_box(p)))
    hm_ck(p, 'ad_in'); return True

def ad_faulinei(p):
    """Falsehood (107) `test` (event 101): the obelisk (52,32) and its teleporter (52,33) to Shartek's maze (52,11)"""
    if ad_box(p) != 'start': return True
    out = talk_where(p, FAULINEI, ['test'], 'Faulinei'); close_talk(p)
    if not any(o['obj'] == 461 and (o['x'], o['y']) == FAULINEI_TP for o in p.g.objects()[0]):
        p.issue('talk', 'argyre dream: no teleporter after Faulinei\'s test: %r' % [(w, (t or '')[-80:]) for w, t in (out or [])]); return False
    if not dream_tp(p, *FAULINEI_TP, 'into the maze'): return False
    return ad_box(p) == 'maze' or p.issue('route', 'argyre dream: not in the maze (%s)' % (p.nav.pos(),))

def ad_maze(p):
    """the maze: Shartek (103) and Spector's image (109), one of them a lie; the surface (54,9) shows which (md_look.md
    §2a: a Martian, frame 2, above Shartek). Shartek `liar` (event 105) opens a door; its teleporter to Hatred (18,36)"""
    if ad_box(p) != 'maze': return True
    sh = p.g.where(SHARTEK); db = p.g.where(DOUBLE)
    mir = [(o['x'], o['y'], o['fr']) for o in p.g.objects()[0] if o['obj'] == 301]
    p.log('  the maze: Shartek %s, the image %s, the surface %s' % (sh, db, mir))
    out = talk_where(p, SHARTEK, ['liar'], 'Shartek'); close_talk(p)
    doors = {(o['x'], o['y']): o['fr'] for o in p.g.objects()[0] if o['obj'] == 219 and (o['x'], o['y']) in MAZE_DOORS}
    p.log('  after liar: doors %s; Shartek %s' % (doors, [(a['id'], a.get('obj'), a.get('tile')) for a in p.g.actors() if a['id'] == SHARTEK]))
    opened = [d for d, fr in doors.items() if fr in (3, 7)]
    if not opened: p.issue('talk', 'argyre dream: no maze door open: %r' % [(w, (t or '')[-80:]) for w, t in (out or [])]); return False
    tp = MAZE_DOORS[opened[0]]
    if not dream_tp(p, *tp, 'out of the maze'): return False
    return ad_box(p) == 'hate' or p.issue('route', 'argyre dream: not at Hatred (%s)' % (p.nav.pos(),))

def ad_hate(p):
    """Hatred (106) `test` (event 102): the obelisk (18,34) and its teleporter (18,35) to Tarpch (27,26)"""
    if ad_box(p) != 'hate': return True
    out = talk_where(p, ASTAROTH, ['test'], 'Astaroth'); close_talk(p)
    if not any(o['obj'] == 461 and (o['x'], o['y']) == ASTAROTH_TP for o in p.g.objects()[0]):
        p.issue('talk', 'argyre dream: no teleporter after Astaroth\'s test: %r' % [(w, (t or '')[-80:]) for w, t in (out or [])]); return False
    if not dream_tp(p, *ASTAROTH_TP, 'to Tarpch'): return False
    return ad_box(p) == 'tarpch' or p.issue('route', 'argyre dream: not at Tarpch (%s)' % (p.nav.pos(),))

def ad_tarpch(p):
    """Tarpch (104), wounded: never talked to (each talk kills a friend's figure, event 103). The dreamstuff (27,19)
    imagined (rule 53) gives the healing elixir; it On Tarpch (rule 55) sets his 0x40 and his talk: event 107, the party
    to Cowardice (106,44)"""
    if ad_box(p) != 'tarpch': return True
    if not count(p, ELIXIR):
        if not on_tile(p, *ELIXIR_STUFF, ELIXIR):
            st = use_at(p, *ELIXIR_STUFF); p.log('  the dreamstuff: %r' % st['msg'][-80:]); p.idle()
        if not take(p, *ELIXIR_STUFF, ELIXIR): p.issue('item', 'argyre dream: no elixir from the dreamstuff'); return False
    t = p.g.where(TARPCH)
    if not t: p.issue('route', 'argyre dream: Tarpch not here'); return False
    st = tool_on(p, ELIXIR, t[0], t[1], 'the elixir on Tarpch')
    end_talk(p, st, 'Tarpch'); p.idle(); p.nav.refresh()
    p.log('  after the elixir: %s, Tarpch\'s flags %02x, hp %s' % (p.nav.pos(), tflag(p, TARPCH), dream_hp(p)))
    return ad_box(p) == 'coward' or p.issue('use', 'argyre dream: the elixir did not take the party on (%s)' % (p.nav.pos(),))

def ad_coward(p):
    """Cowardice (108) `test` (event 104; again after a failure): the obelisk (106,42), its teleporter (106,43) to the
    desert (83,40)"""
    if ad_box(p) != 'coward': return True
    out = talk_where(p, NOSFENTOR, ['test'], 'Nosfentor'); close_talk(p)
    if not any(o['obj'] == 461 and (o['x'], o['y']) == NOSFENTOR_TP for o in p.g.objects()[0]):
        p.issue('talk', 'argyre dream: no teleporter after Nosfentor\'s test: %r' % [(w, (t or '')[-80:]) for w, t in (out or [])]); return False
    if not dream_tp(p, *NOSFENTOR_TP, 'to the desert'): return False
    return ad_box(p) == 'desert' or p.issue('route', 'argyre dream: not in the desert (%s)' % (p.nav.pos(),))

def ad_desert(p, tries=3):
    """the desert crossing, again from Nosfentor when the dream self dies on the way (it wakes at his room's respawn,
    (106,44): 2026-12-16, 3 hit points left, the walk stopped to strike at the maw by the teleporter)"""
    for t in range(tries):
        if ad_box(p) == 'coward':
            if t: p.log('  back at Nosfentor (%s, hp %s): his test again' % (p.nav.pos(), dream_hp(p)))
            if not ad_coward(p): return False
        if ad_desert_once(p): return True
        if ad_box(p) != 'coward': return False
    p.issue('route', 'argyre dream: the desert not crossed in %d tries' % tries); return False

def ad_desert_once(p, loops=16):
    """the desert x 82-84 wraps: the teleporters (0xa5) at y 24 send a walker north back to y 41, unless the dream self
    has 4 hit points or fewer (md_levels.md §6); its traps (463, rows 27 and 36) take 1 to (hit points - 2) a step
    (md_combat.md §6). So: north again and again till the loop lets the party through, then on to the teleporter (83,13)
    to Raxachk's hall (124,22), hit points made whole (st 0xc0)"""
    if ad_box(p) != 'desert': return True
    through = lambda: p.nav.pos()[1] <= 24 and (dream_hp(p) or 99) <= 4    # on the loop's row, let stay
    for i in range(loops):
        if through(): break
        hp0 = dream_hp(p)
        try: walk_to(p, 83, 25, 'north up the desert')
        except NavError as e: p.log('  the desert: %s' % e)
        p.idle(); p.nav.refresh()
        st = p.key('up', 'north into the loop'); p.idle(); p.nav.refresh()
        p.log('  desert pass %d: hp %s -> %s, at %s; %r' % (i, hp0, dream_hp(p), p.nav.pos(), st['msg'][-90:]))
        if ad_box(p) != 'desert': break
    if ad_box(p) != 'desert' or p.nav.pos()[1] > 24:
        p.issue('route', 'argyre dream: the desert never let the party north (%s, hp %s)' % (p.nav.pos(), dream_hp(p))); return False
    try: moved = dream_tp(p, *RAX_TP, 'past the maw', sneak=True)    # (on 4 hit points or fewer: never stop to strike)
    except NavError as e: p.log('  past the maw: %s' % e); moved = False
    p.log('  through: %s, hp %s, area %s' % (p.nav.pos(), dream_hp(p), ad_box(p)))
    if ad_box(p) == 'coward': return False
    return ad_box(p) == 'rax' or p.issue('route', 'argyre dream: not in Raxachk\'s hall (%s)' % (p.nav.pos(),))

def seg_argyretrip(p, kw):
    """to the second dream: up from the pumping station, Rasputin's `name`, Argyre's machine. The way crosses the
    sextellegers' ground by Olympus' chamber: run tough until 2026-12-15, when the losses there turned out to be the
    Avatar's rifle left in his pack (a torch held a while) and the bot's flights mid-fight; armed, it runs without"""
    for step in (ad_rasputin, ad_enter):
        if not step(p): return

def seg_argyredream(p, kw):
    """the second dream (md_walkthrough.md argyredream): Rasputin's `name`, Argyre's machine; Faulinei's maze (Shartek the
    liar), Astaroth (to Tarpch), the elixir on Tarpch, Nosfentor's desert, on to Raxachk's hall"""
    p.dream_l = 3
    if p.g.state['L'] != 3: together(p); arm(p)                        # (each one's rounds in his own pack: the way to Rasputin leads by the
    for step, ck in ((ad_rasputin, None), (ad_enter, None), (ad_faulinei, 'ad_maze'), (ad_maze, 'ad_hate'), (ad_hate, 'ad_tarpch'),
                     (ad_tarpch, 'ad_coward'), (ad_coward, 'ad_desert'), (ad_desert, 'ad_done')):
        if not step(p): return
        if ck and p.g.state['L'] == 3: p.idle(); p.nav.refresh(); hm_ck(p, ck)
    p.log('  in Raxachk\'s hall: %s, hp %s' % (p.nav.pos(), dream_hp(p)))

# ---- Raxachk (md_walkthrough.md raxachk; md_dream.md §7, §11; md_levels.md §2 step 6; md_use.md §3an; md_combat.md §3l) ----
RAXACHK, RAX_RESPAWN, M60, MACHETE, BROWN_BERRY, CANISTER = 102, (124, 22), 313, 55, 74, 239
MACHETE_STUFF, BERRY_STUFF, WEST_OUT_TP = (112, 22), (110, 19), (112, 23)   # the west room's dreamstuff (machete, 4 berries 74)
NORTH_WAY, HOARD = (122, 12), (121, 25)
HOARD_SWITCH, HOARD_DOOR = (120, 26), (122, 26)        # the switch (312, kind 1, number 1) unlocks the door (179, quality 0x81)          # the north room's ground (q 3) down to the ammonoids' room (118,242); the hoard (455)

def ra_where(p):
    """which of Raxachk's rooms (level 3): his hall (118-125), the west room and its corridor (104-115), the north room
    (y 9-16), the east room (128-140), the ammonoids' room (y 232-247)"""
    if p.g.state['L'] != 3: return None
    x, y = p.nav.pos()
    if 230 <= y <= 248: return 'ammo'
    if not (8 <= y <= 30 and 100 <= x <= 141): return None
    if y <= 16 and 117 <= x <= 127: return 'north'
    return 'west' if x <= 116 else 'east' if x >= 127 else 'hall'

def ra_talk(p, words, yes, what):
    """talk to Raxachk (from his hall: he stands walled in at (121,22), 3 tiles off), close the talk, and log it"""
    out = p.talk_to(RAXACHK, words, 'Raxachk', yes=yes) or []; close_talk(p)
    for w, t in out: p.log('  Raxachk (%s): %r -> %r' % (what, w, (t or '')[-150:]))
    p.log('  %s: at %s (%s), his flags %02x' % (what, p.nav.pos(), ra_where(p), tflag(p, RAXACHK)))
    return out

def ra_answer(p, yes, what):
    """his talk opened by the death routine (md_dream.md §7: the last foe of a fight killed, or the dream self's death):
    answered (a y/n: y or n), closed"""
    for _ in range(6):
        st = p.g.state
        if st.get('talk') == RAXACHK: break
        if st.get('scene') or st.get('cwait'): p.key('space', 'the scene'); continue
        p.idle(); p.nav.refresh()
        if p.g.state.get('talk') != RAXACHK: break
    st = p.g.state
    if st.get('talk') != RAXACHK: p.log('  %s: no talk from Raxachk (talk=%s)' % (what, st.get('talk'))); return False
    out = p._converse(RAXACHK, st, [], 'Raxachk', yes) or []; close_talk(p)
    for w, t in out: p.log('  Raxachk (%s): %r -> %r' % (what, w, (t or '')[-150:]))
    p.log('  %s: at %s (%s), his flags %02x' % (what, p.nav.pos(), ra_where(p), tflag(p, RAXACHK)))
    return True

def ra_dstuff(p, at, obj_n, what):
    """a thing held by dreamstuff: U)se the dreamstuff (rule 53, the thing takes its place), G)et it (own=1: the report lists
    the dream self's things as the Avatar's, and the members waiting outside the dream with theirs)"""
    if count(p, obj_n, own=1): return True
    if not on_tile(p, *at, obj_n):
        st = use_at(p, *at); p.log('  %s: %r' % (what, st['msg'][-80:])); p.idle()
    return take(p, *at, obj_n) or p.issue('item', 'raxachk: no %s from the dreamstuff at %s' % (what, at))

def ra_grab(p, at, obj_n, what):
    """a thing from the dreamstuff at `at` with foes about: step by step beside it (no walk that stops to fight), U)se the
    dreamstuff (rule 53), G)et the thing, ready it"""
    if not count(p, obj_n, own=1):
        goal = {(at[0] + dx, at[1] + dy) for dx in (-1, 0, 1) for dy in (-1, 0, 1) if dx or dy}
        for _ in range(16):
            x, y = p.nav.pos()
            if (x, y) in goal: break
            path = p.nav.route(x, y, {t for t in goal if p.nav.cost(*t) is not None}, limit=4000)
            step = (path[0][0] - x, path[0][1] - y) if path else None
            p.key(VDIR[step] if step in VDIR else 'space', 'toward the %s' % what); p.nav.refresh()
        x, y = p.nav.pos(); d = VDIR.get((at[0] - x, at[1] - y))
        if not d: p.log('  not beside the %s\'s dreamstuff %s (at %s): the fight without it' % (what, at, (x, y))); return False
        if not on_tile(p, *at, obj_n):                                 # (its dreamstuff is used once: after a fall the thing is gone
            if not on_tile(p, *at, 331): p.log('  the %s\'s dreamstuff %s is used up: the fight without it' % (what, at)); return False
            st = p.act('u', d, 'the dreamstuff'); p.log('  the %s: %r' % (what, st['msg'][-60:]))   # with the dream self's pack)
        st = p.act('g', d, 'get the %s' % what); p.log('  get the %s: %r' % (what, st['msg'][-60:]))
        if not count(p, obj_n, own=1): p.log('  no %s from the dreamstuff %s: the fight without it' % (what, at)); return False
    p.g.objects()
    if not any(r['obj'] == obj_n for r in p.g.ready): ready(p, obj_n, 1)
    return True

def ra_melee(p, what, turns=300):
    """a dream's fight (no rest, no healing there): A)ttack a foe beside the dream self, else close in on the nearest,
    else pass; till his talk opens, the dream self is moved off (fallen: back at the respawn, the hall) or no foe is left"""
    room, hp0, msgs = ra_where(p), dream_hp(p), []
    if not p.g.state['combat']: p.key('b', 'combat on')
    n = 0
    for n in range(turns):
        if p.g.state.get('talk') or ra_where(p) != room: break
        x, y = p.nav.pos()
        fs = sorted((a for a in p.g.actors() if a['id'] != 1 and a.get('hostile') and a['hp'] > 0 and max(abs(a['x'] - x), abs(a['y'] - y)) <= 12),
                    key=lambda a: max(abs(a['x'] - x), abs(a['y'] - y)))
        if not fs: break
        f = fs[0]; dx, dy = f['x'] - x, f['y'] - y
        if max(abs(dx), abs(dy)) <= 1:
            p.key('a', 'attack')
            if p.g.state['verb'] != 'A': p.key('esc', 'no attack'); continue
            p.aim_fire(dx, dy, 'attack %d' % f['id'])
        else:
            path = p.approach_path(f); step = (path[0][0] - x, path[0][1] - y) if path else None
            p.key(VDIR[step] if step in VDIR else 'space', 'close in')
        m = p.g.state['msg'].strip()
        if m and (not msgs or msgs[-1] != m): msgs.append(m)
    p.log('  %s: %d turns, hp %s -> %s, at %s (%s), talk %s; %s' % (what, n, hp0, dream_hp(p), p.nav.pos(), ra_where(p), p.g.state.get('talk'),
          ' | '.join(msgs)[-600:]))

AMMO_NECK = (118, 242)     # the way's arrival: walls east and west, so only the three tiles north of it touch it (the tile
                           # south of it, (118,243), is the way back up to the north room, 2026-12-19)

def ra_hold(p, at, what, turns=300, idle=40):
    """a dream's fight from a neck: the dream self stands on `at` and strikes whatever steps beside him, else passes;
    after `idle` passes with foes left and none coming, the open fight (ra_melee) instead. Bare hands against six
    ammonoids in the open lost three times on the ST run (2026-12-19)"""
    room, hp0, msgs = ra_where(p), dream_hp(p), []
    if p.nav.pos() != at:
        x, y = p.nav.pos(); d = VDIR.get((at[0] - x, at[1] - y))
        if d: p.key(d, 'into the neck'); p.nav.refresh()
    if p.nav.pos() != at: p.log('  %s: not into the neck %s (at %s): the open fight' % (what, at, p.nav.pos())); return ra_melee(p, what, turns)
    if not p.g.state['combat']: p.key('b', 'combat on')
    n = waited = 0
    for n in range(turns):
        if p.g.state.get('talk') or ra_where(p) != room: break
        x, y = p.nav.pos()
        fs = [a for a in p.g.actors() if a['id'] != 1 and a.get('hostile') and a['hp'] > 0]
        if not fs: break
        near = [a for a in fs if max(abs(a['x'] - x), abs(a['y'] - y)) <= 1]
        if near:
            waited = 0; f = min(near, key=lambda a: a['hp']); p.key('a', 'attack')
            if p.g.state['verb'] != 'A': p.key('esc', 'no attack'); continue
            p.aim_fire(f['x'] - x, f['y'] - y, 'attack %d' % f['id'])
        else:
            waited += 1
            if waited > idle: p.log('  %s: none came to the neck in %d turns: the open fight' % (what, idle)); break
            p.key('space', 'hold the neck')
        m = p.g.state['msg'].strip()
        if m and (not msgs or msgs[-1] != m): msgs.append(m)
    p.log('  %s (held at %s): %d turns, hp %s -> %s, at %s (%s), talk %s; %s' % (what, at, n, hp0, dream_hp(p), p.nav.pos(), ra_where(p),
          p.g.state.get('talk'), ' | '.join(msgs)[-600:]))
    if not p.g.state.get('talk') and ra_where(p) == room and any(a.get('hostile') and a['hp'] > 0 for a in p.g.actors() if a['id'] != 1):
        ra_melee(p, what, turns)

def ra_beans(p):
    """his `ente`, Y: event 108, the party to his west room (110,23); the six jumping beans hatch (DS:0x13f0) and the foe
    count is 6. The machete from the dreamstuff (112,22); the last bean killed: his flags |= 0x0a and his talk (`more
    interesting? Y or N`): N (`Sun-bleached worm!`, 0x04) to stay for the brown berry (74, the hoard's mental power:
    md_use.md §3an) in the dreamstuff (110,19), one eaten; out by the teleporter (112,23) to (115,23), back to the hall"""
    if flag(p, RAXACHK, 0x08): return True
    for attempt in range(3):
        if ra_where(p) == 'hall':                                  # (again after a fall: `You have returned to entertain me?`)
            ra_talk(p, ['ente'], True, 'the first challenge')
            if ra_where(p) != 'west': return p.issue('talk', 'raxachk: `ente`, Y did not start the first fight (%s)' % (p.nav.pos(),))
        if ra_where(p) != 'west': return p.issue('route', 'raxachk: not in his west room (%s %s)' % (ra_where(p), p.nav.pos()))
        p.log('  the beans: %s' % [(a['id'], a['x'], a['y'], a['hp']) for a in p.g.actors() if a.get('on') == 385 and a['hp'] > 0])
        ra_grab(p, MACHETE_STUFF, MACHETE, 'machete')
        ra_melee(p, 'the beans')
        if p.g.state.get('talk') == RAXACHK: break
        if ra_where(p) == 'hall': p.log('  the dream self fell to the beans (attempt %d): back in the hall' % attempt); continue
        break
    if not ra_answer(p, False, 'after the beans'): return p.issue('combat', 'raxachk: the beans fought, no talk (hp %s)' % dream_hp(p))
    if not flag(p, RAXACHK, 0x08): return p.issue('talk', 'raxachk: the beans killed, his flag 0x08 clear (%02x)' % tflag(p, RAXACHK))
    return True

def ra_berry(p):
    """the brown berry (74) from the west room's dreamstuff, one eaten (`sensitivity to the feelings of objects`: the
    second count, md_use.md §3af); out by the teleporter (112,23), back to the hall by the bridge (117,23)"""
    if flag(p, RAXACHK, 0x10): return True                         # (the ammonoids beaten already: a resume from the east room)
    if ra_where(p) == 'west':
        ra_grab(p, MACHETE_STUFF, MACHETE, 'machete')             # (the beans gone, its dreamstuff is in reach: the machete for the
                                                                  # ammonoids, when a fall to the beans lost it)
        if ra_dstuff(p, BERRY_STUFF, BROWN_BERRY, 'the brown berries') and not getattr(p, 'ate_brown', False):
            st = p.use_pack(BROWN_BERRY); p.log('  a brown berry eaten: %r' % (st and st['msg'][-120:])); p.idle()
            p.ate_brown = bool(st and 'feelings of objects' in st['msg'])
        if not dream_tp(p, *WEST_OUT_TP, 'out of the west room'): return False
    try: walk_to(p, *RAX_RESPAWN, 'back to the hall')
    except NavError as e: return p.issue('route', 'raxachk: no way back to his hall from %s: %s' % (p.nav.pos(), e))
    return ra_where(p) == 'hall' or p.issue('route', 'raxachk: not back in the hall (%s)' % (p.nav.pos(),))

def ra_ammonoids(p):
    """his talk again (`Ready to accept my challenge yet?`), Y: event 109, the party to his north room (122,13); its ground
    (122,12) leads down to (118,242), where the way sets the foe count 6 and the arrival hatches the six ammonoids (the
    egg (115,236): md_levels.md §2 step 6). The last one killed: his flags |= 0x12, his talk: `a REAL monster!`, event
    110, the party to the east room (130,24)"""
    if flag(p, RAXACHK, 0x10): return True
    for attempt in range(5):                                       # (the first try comes straight from the beans, hurt: a fall
                                                                   # gives the dream self his full hit points again)
        if ra_where(p) == 'hall':                                  # his Y (0x04 set: he asks); after a fall (0x09: `not yet
            if flag(p, RAXACHK, 0x04) or not attempt: ra_talk(p, [], True, 'the second challenge')   # done!`) the bridge north
            if ra_where(p) == 'hall':
                try: walk_to(p, NORTH_WAY[0], NORTH_WAY[1] + 1, 'over the bridge to the north room')
                except NavError as e: return p.issue('route', 'raxachk: no way to his north room: %s' % e)
        if ra_where(p) == 'north':
            try: walk_to(p, NORTH_WAY[0], NORTH_WAY[1] + 1, 'to the way down')
            except NavError as e: return p.issue('route', 'raxachk: not beside the way down: %s' % e)
            p.key('up', 'down the way'); p.idle(); p.nav.refresh()
            p.log('  down the way: %s (%s), the ammonoids %s' % (p.nav.pos(), ra_where(p),
                  [(a['id'], a['x'], a['y'], a['hp']) for a in p.g.actors() if a.get('on') == 363 and a['hp'] > 0]))
        if ra_where(p) != 'ammo': return p.issue('route', 'raxachk: not in the ammonoids\' room (%s)' % (p.nav.pos(),))
        if not any(a.get('on') == 363 and a['hp'] > 0 for a in p.g.actors()): return p.issue('combat', 'raxachk: no ammonoids hatched at %s' % (p.nav.pos(),))
        ra_hold(p, AMMO_NECK, 'the ammonoids')
        if p.g.state.get('talk') == RAXACHK: break
        if ra_where(p) == 'hall': p.log('  the dream self fell to the ammonoids (attempt %d): back in the hall' % attempt); continue
        break
    if flag(p, RAXACHK, 0x10) and ra_where(p) == 'east':          # his talk came and went during the fight's last keys (it sends
        p.log('  the ammonoids beaten: his flags %02x, in the east room' % tflag(p, RAXACHK)); return True   # the party east)
    if not ra_answer(p, True, 'after the ammonoids'): return p.issue('combat', 'raxachk: the ammonoids fought, no talk (hp %s)' % dream_hp(p))
    return ra_where(p) == 'east' or p.issue('talk', 'raxachk: not sent to the east room (%s, flags %02x)' % (p.nav.pos(), tflag(p, RAXACHK)))

def ra_bridge(p):
    """the bridge (224) at (127,24) to the east room: made when the maw ends the dream self (his flag 0x80, which his talk
    then clears again: the script's `What an inept worm!` page)"""
    return any(o['obj'] == 224 and (o['x'], o['y']) == (127, 24) for o in p.g.objects()[0])

def ra_maw(p, turns=300):
    """`The terror of the deep desert`: the giant maw (135,23) is the fight to lose. The dream self beside it, passing,
    dies; with a respawn (the hall, (124,22)) and his flags & 0x3c = 0x18 the maw dies and goes, a bridge (127,24), his
    flag 0x80, his talk (`What an inept worm!`: md_dream.md §7)"""
    if ra_where(p) != 'east' and ra_bridge(p): return True
    if ra_where(p) != 'east': return p.issue('route', 'raxachk: not in the east room for the maw (%s)' % (p.nav.pos(),))
    hp0 = dream_hp(p)
    for i in range(turns):
        st = p.g.state
        if st.get('talk') or ra_where(p) != 'east': break
        m = [a for a in p.g.actors() if a.get('on') in MAWS]
        x, y = p.nav.pos()
        near = min(m, key=lambda a: max(abs(a['x'] - x), abs(a['y'] - y))) if m else None
        if near and max(abs(near['x'] - x), abs(near['y'] - y)) > 1:
            path = p.approach_path(near); step = (path[0][0] - x, path[0][1] - y) if path else None
            p.key(VDIR[step] if step in VDIR else 'space', 'to the maw')
        else: p.key('space', 'wait by the maw')
    p.log('  the maw: hp %s -> %s, at %s (%s), msg %r' % (hp0, dream_hp(p), p.nav.pos(), ra_where(p), p.g.state['msg'][-120:]))
    if not ra_answer(p, True, 'after the maw'): return p.issue('combat', 'raxachk: the maw did not end the dream self (%s)' % (p.nav.pos(),))
    maw = [(a['id'], a['x'], a['y']) for a in p.g.actors() if a.get('on') == 373 and a['hp'] > 0 and (a['x'], a['y']) == (135, 23)]
    p.log('  after the maw: the bridge (127,24) %s, the maw %s, at %s' % (ra_bridge(p), maw, p.nav.pos()))
    return ra_bridge(p) or p.issue('talk', 'raxachk: after the maw no bridge at (127,24) (his flags %02x)' % tflag(p, RAXACHK))

def ra_loose(p, obj_n):
    """the dream self carries obj_n loose (not inside the dreamstuff that holds it)"""
    return any(r['obj'] == obj_n and r.get('own', 1) == 1 and not r.get('in') for r in p.g.objects()[1])

def ra_hoard_door(p):
    """the hoard's nook (121,25)-(121,26) is shut by a locked door (122,26): its switch (120,26) unlocks it (a door's lever,
    kind 1: md_use.md §3u), U)se opens it"""
    x, y = p.nav.pos()
    if p.nav.route(x, y, {(HOARD[0], HOARD[1] + 1)}, limit=4000) is not None: return True
    st = use_at(p, *HOARD_SWITCH); p.log('  the hoard\'s switch: %r' % st['msg'][-80:]); p.idle()
    st = use_at(p, *HOARD_DOOR); p.log('  the hoard\'s door: %r' % st['msg'][-80:]); p.idle(); p.nav.refresh()
    x, y = p.nav.pos()
    return p.nav.route(x, y, {(HOARD[0], HOARD[1] + 1)}, limit=4000) is not None or \
        p.issue('route', 'raxachk: the hoard\'s door (122,26) did not open')

def ra_m60(p):
    """the hoard (455, quality 1) with the mental power gives dreamstuff holding the M60 (md_use.md §3an); imagined, readied
    and fired at Raxachk (md_combat.md §3l): he flashes, scene 9, you wake (actor 70's flag 0x08)"""
    if ra_where(p) is None: return True
    if ra_where(p) != 'hall':
        try: walk_to(p, *RAX_RESPAWN, 'to the hall')
        except NavError as e: return p.issue('route', 'raxachk: not back in the hall: %s' % e)
    if not count(p, DSTUFF, own=1) and not ra_loose(p, M60) and not ra_hoard_door(p): return False
    for _ in range(3):
        if ra_loose(p, M60) or count(p, DSTUFF, own=1): break
        st = use_at(p, *HOARD); p.log('  the hoard: %r' % st['msg'][-100:]); p.idle()
        if 'lack the mental power' in st['msg'] and count(p, BROWN_BERRY, own=1):
            st = p.use_pack(BROWN_BERRY); p.log('  a brown berry eaten: %r' % (st and st['msg'][-100:])); p.idle()
    if not ra_loose(p, M60):
        if not count(p, DSTUFF, own=1): return p.issue('use', 'raxachk: no dreamstuff from the hoard')
        st = p.use_pack(DSTUFF); p.log('  the hoard\'s dreamstuff: %r' % (st and st['msg'][-100:])); p.idle()
    if not ra_loose(p, M60): return p.issue('use', 'raxachk: no M60 imagined (%s)' %
                                              [(r['obj'], r.get('own'), r.get('in')) for r in p.g.objects()[1] if r['obj'] in (M60, DSTUFF)])
    try: walk_to(p, *RAX_RESPAWN, 'back to the hall to aim')
    except NavError as e: return p.issue('route', 'raxachk: not back in the hall: %s' % e)
    me = p.g.state['party'][0]['id']
    unready(p, me, (MACHETE,), 'the machete off for the gun'); ready(p, M60, 1); p.g.objects()
    if not any(r['obj'] == M60 for r in p.g.ready): p.log('  the M60 not readied: %s' % [(r['id'], r['obj']) for r in p.g.ready])
    for shot in range(4):
        r = p.g.where(RAXACHK)
        if not r or p.g.state['L'] != 3: break
        x, y = p.nav.pos()
        p.key('a', 'attack')
        if p.g.state['verb'] != 'A': p.issue('combat', 'raxachk: A did not arm Attack- (%r)' % p.g.state['verb']); break
        st = p.aim_fire(r[0] - x, r[1] - y, 'the M60 at Raxachk'); p.log('  shot %d: %r' % (shot, st['msg'][-120:]))
        through_scene(p); p.idle(); p.nav.refresh()
        if p.g.state['L'] != 3: break
    p.log('  awake: L%d %s, Rasputin\'s flags %02x, canisters near: %s' % (p.g.state['L'], p.nav.pos(), tflag(p, RASPUTIN),
          [(o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] == CANISTER and cheb((o['x'], o['y']), p.nav.pos()) <= 4]))
    if p.g.state['L'] == 3: return p.issue('combat', 'raxachk: the M60 did not end the dream')
    return flag(p, RASPUTIN, 0x08) or p.issue('talk', 'raxachk: awake, Rasputin\'s flag 0x08 clear')

def seg_raxachk(p, kw):
    """Raxachk's three fights (md_walkthrough.md raxachk): the beans, the ammonoids, the maw lost; the brown berry and the
    hoard's M60 on him: scene 9, awake with the canisters"""
    p.dream_l = 3
    p.heal_up = p.rest_if_hurt = lambda *a, **k: False                   # (a dream has no rest and no healing: a fall is the way back)
    p.fall_free = True                                                 # (to the hall, at full health: no `near death` gives the try up there; the
                                                                       # A500 won the beans with 44 HP and lost all three tries to it, 2026-12-23)
    for step, ck in ((ra_beans, None), (ra_berry, 'ra_second'), (ra_ammonoids, None), (ra_maw, 'ra_hoard'), (ra_m60, 'ra_done')):
        if not step(p): return
        if ck: p.idle(); p.nav.refresh(); hm_ck(p, ck)

def en_canisters(p):
    """the three canisters (239, 10 stones each) scene 9 left two tiles west of the Avatar (md_scenes.md §3 routine 9):
    G)et fills the leader's pack, so each is handed on to the member with the most room before the next"""
    def loads(): return {m['id']: (m.get('wt') or 0, m.get('lim') or 0) for m in p.g.state['party']}
    wt = obj_wt(CANISTER)
    if count(p, CANISTER) >= 3: return True
    x0, y0 = p.nav.pos()
    cans = sorted((o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] == CANISTER and cheb((o['x'], o['y']), (x0, y0)) <= 8)
    p.log('  the canisters: %s, carried %d; loads %s' % (cans, count(p, CANISTER), loads()))
    me = p.g.state['party'][0]['id']
    for c in cans:
        if count(p, CANISTER) >= 3: break
        if not shed(p, wt + 5): return False
        if not take(p, c[0], c[1], CANISTER): return False
        ld = loads(); to = max((m for m in ld if m != me), key=lambda m: ld[m][1] - ld[m][0], default=None)
        if to is not None and ld[to][1] - ld[to][0] >= wt: give_to(p, CANISTER, to); p.idle()
    p.log('  carried: %d canisters, by %s; loads %s' % (count(p, CANISTER), [r.get('own', 1) for r in pack_rows(p, CANISTER)], loads()))
    return count(p, CANISTER) >= 3 or p.issue('item', 'ending: %d canisters carried' % count(p, CANISTER))

def en_carnegie(p):
    """down the Olympus mine to Carnegie (158,193) L4: with actor 70's flag 0x08 and the three canisters his greeting runs
    event 9 (deferred: the ending, md_front_end.md §5h)"""
    if p.g.state['L'] != 4:
        th_torches(p)
        if not to_island(p): return False
        if not walk_to(p, OLY_MINE[0], OLY_MINE[1] + 2, 'to the Olympus mine', adj=True): return False
        if not go_level(p, OLY_MINE[0], OLY_MINE[1], 4, 'down the Olympus mine'): return p.issue('route', 'ending: not down the Olympus mine')
    if count(p, CANISTER) < 3: return p.issue('item', 'ending: in the mine with %d canisters' % count(p, CANISTER))
    p.expect_over = True                                                # the talk's close ends the game: not an issue
    try: talk_where(p, CARNEGIE, ['bye'], 'Carnegie')
    except TimeoutError as e: p.log('  Carnegie: no report (%s): the ending' % e)
    return True

def seg_ending(p, kw):
    """the end (md_walkthrough.md ending): the canisters from beside the Avatar to Carnegie in the Olympus mine; his
    greeting ends the game; the ending's pictures are shot as they play (no keys), then About"""
    if not flag(p, RASPUTIN, 0x08): return p.issue('flag', 'ending: actor 70\'s flag 0x08 clear (Raxachk not beaten)')
    if not en_canisters(p): return
    hm_ck(p, 'en_canisters')
    if not en_carnegie(p): return
    p.g.shot('md_ending_talk.png')                                     # his last page stays up till a key: the ending after it
    p.g.cmd('hatari-option --fast-forward off')                         # (at its own pace, for the shots)
    p.g.cmd('hatari-event keypress 0x39'); time.sleep(2)
    for k in range(48):                                                # the ending as it plays, a shot each 5 s; About after
        p.g.shot('md_ending%02d.png' % k); time.sleep(5)
    for k in range(6): p.g.cmd('hatari-event keypress 0x39'); time.sleep(3)
    p.ended = True                                                     # GAME.EXE ends after About: no more reports
    p.log('  ending: shots md_ending*.png')

def seg_elysiumdreams(p, kw):
    """the four Elysium dreams (the Elysium machine, quality 2, to the dream hall (147,52)): Melies, Lowell, Clemens, Earp;
    all eight dreamers rescued sets Tekapesh's flag 0x10 (md_dream.md §8)"""
    only = os.environ.get('MD_DREAM')
    for who, fn in (('melies', ed_melies), ('lowell', ed_lowell), ('clemens', ed_clemens), ('earp', ed_earp)):
        if only and who != only: continue
        if not fn(p): return
        p.idle(); p.nav.refresh(); hm_ck(p, 'ed_' + who)
    if only: return
    left = [a for a in range(80, 88) if not flag(p, a, 0x80)]
    if left: p.issue('talk', 'elysium dreams: dreamers %s not rescued' % left); return
    if not flag(p, TEKAPESH, 0x10): p.issue('talk', 'elysium dreams: all eight rescued, Tekapesh\'s flag 0x10 not set'); return
    out = p.talk_to(TEKAPESH, ['bett', 'y'], 'Tekapesh', yes=True) or []     # `We will now go to the Dream Machines`: event 10
    for w, t in out[1:]: p.log('  Tekapesh: %r -> %r' % (w, (t or '')[-160:]))
    for _ in range(40):                                                # MIDGAMEA (md_scenes.md §3 A), deferred after the talk
        st = p.g.state
        if not (st.get('scene') or st.get('cwait')): break
        p.key('space', 'the scene')
    t = None
    for _ in range(30):                                                # (the scene starts when the talk has closed: a check
        p.idle(); t = p.g.where(TEKAPESH)                              # at once found him still there, 2026-12-16; the
        if t and t[2] == 6: break                                      # move came after)
        st = p.g.state
        if st.get('talk') and st.get('ask') and not st.get('cwait'): p.g.type('bye')   # (his pages end at the keyword
                                                                        # prompt: the scene waits for the talk to close)
        elif st.get('scene') or st.get('cwait'): p.key('space', 'the scene')
        else: p.key('space', 'a turn for the scene')
    p.nav.refresh()                                                    # taken out to (32,32,6); the humans 42-49 back
    p.log('  after event 10: Tekapesh %s, Lowell %s; at %s L%d' % (t, p.g.where(42), p.nav.pos(), p.g.state['L']))
    if not t or t[2] != 6: p.issue('talk', 'elysium dreams: Tekapesh not taken out after his talk (event 10 not run?)'); return
    hm_ck(p, 'ed_tekapesh')

SEGS = dict(stack=lambda p, kw: dev_stack(p), tflags=lambda p, kw: p.log('  talk flags: %s' % {a: '%02x' % v[0] for a, v in sorted(p.g.flags().items()) if v[0]}), wellsmap=seg_wellsmap, citymap=seg_citymap, pod=seg_pod, elysium=seg_elysium, elysiumdreams=seg_elysiumdreams, towers=seg_towers, metalwoman=seg_metalwoman, canals=seg_canals, iron=seg_iron, theft=seg_theft, argyre=seg_argyre, argyretrip=seg_argyretrip, argyredream=seg_argyredream, raxachk=seg_raxachk, ending=seg_ending, wellsprobe=seg_wellsprobe, hellasdreams=seg_hellasdreams, dreamtp=lambda p, kw: dev_tp(p), smoke=smoke, talk=talk, where=seg_where, navgrid=seg_navgrid, start=seg_start, site1893=seg_site1893, tradingpost=seg_tradingpost,
            cooter=seg_cooter, voucher=seg_voucher, syrtis=seg_syrtis, olympus=seg_olympus, power=seg_power, hellasmachine=seg_hellasmachine, minemap=lambda p, kw: (change_level(p, MINE_IN, 4, 'into the mine'), p.log('  party: %s' % [(a['id'], a['x'], a['y']) for a in p.g.actors() if a['id'] in [m['id'] for m in p.g.state['party']]]), area_map(p, 168, 212, 192, 236)), gatecheck=seg_gatecheck, flags=lambda p, kw: p.log('  flags: %s' % {a: v for a, v in sorted(p.g.flags().items()) if a in (int(x) for x in os.environ.get('MD_FLAGS', '54,59').split(','))}), oxium=lambda p, kw: get_oxium(p), reachpng=lambda p, kw: reach_png(p), steps=lambda p, kw: dev_steps(p), doortest=lambda p, kw: door_test(p), areamap=lambda p, kw: area_map(p, *[int(v) for v in os.environ.get('MD_AREA', '60,84,82,100').split(',')]), coalinfo=lambda p, kw: p.log('  coal info: actors %s; lumps/coal %s; belts %s; flags 113 %s 114 %s 115 %s' % ([(a['id'], a['x'], a['y'], a.get('wt')) for a in p.g.actors() if a['id'] in (112, 113)], [(o['obj'], o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] in (447, 189, 446)], sorted((o['obj'], o['fr'], o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] in (188, 191, 192, 144)), p.g.flags().get(113), p.g.flags().get(114), p.g.flags().get(115))), ammo=lambda p, kw: p.log('  ammo: %s; ready %s' % ([(r['obj'], r.get('own', 1), r.get('in', 0), r['qty'], r.get('name')) for r in p.g.objects()[1] if r['obj'] in range(40, 65)], sorted((r['id'], r['obj']) for r in p.g.ready if r['obj'] in range(40, 65)))), rest=lambda p, kw: md_rest(p, 1.01, 'asked'),
            reach=se.seg_reach, passmap=se.seg_passmap, gear=se.seg_gear, objs=se.seg_objs, go=lambda p, kw: seg_go(p, kw))       # dev: SE_TO / SE_BOX, SE_FLOOD, SE_FROM (se.py)

RING8 = [(0, -1), (1, -1), (1, 0), (1, 1), (0, 1), (-1, 1), (-1, 0), (-1, -1)]   # N first, clockwise (md_dream.md §4c)

def unturned(g):
    """a dream's turn (a 465 tile: `You feel dizzy...`) turns every direction key by eighths, walking, a verb's direction
    and the crosshair alike (md_dream.md §4c), but not the display's cursor nor a talk: the key for the way wanted is
    sent turned back, so the rest of the bot keeps meaning the way it says"""
    orig = g.press
    def press(code, *a, **k):
        st = g.state or {}; t = st.get('mturn', 0)
        if t and isinstance(code, str) and code in VDIR.values() and not st.get('pf') and not st.get('talk'):
            v = {n: d for d, n in VDIR.items()}[code]
            code = VDIR[RING8[(RING8.index(v) - t) & 7]]
        return orig(code, *a, **k)
    g.press = press

TRIES = 3                                               # a chapter's tries while a companion dies in it

SOFT = ('light', 'cold', 'room')                        # warnings: a chapter goes on (the ST run went into the Syrtis mine unlit)
FATAL = ('route', 'crash', 'item', 'talk')               # a chapter's issues that end it: its checkpoint is not saved (`hellas:
                                                        # no radium` named its chapter by another name, and a broken save went on,
                                                        # the A1200 2026-12-22)
PartyDied = se.PartyDied                                # the party fell: the try ends at once (everyone wakes at the capsule a week on,
                                                        # md_combat.md; the walk back from there only to be reloaded took many minutes;
                                                        # BaseException: the walks' and rests' `except Exception` let it through)

def main():
    args = sys.argv[1:]; ck = None
    if '--from' in args: i = args.index('--from'); ck = args[i + 1]; del args[i:i + 2]
    out = os.path.abspath(args[0]); segs = args[1:] or ['smoke']
    hd = os.path.abspath(os.environ.get('BOT_MD_HD', os.path.join(ROOT, 'build', 'md-bot')))
    os.makedirs(out, exist_ok=True)
    prepare(hd, tough='talk' in segs or bool(os.environ.get('MD_TOUGH')), start=os.environ.get('MD_START'))   # MD_TOUGH=1: the quests, not the fights
    if ck:
        for f in CKPT_FILES: shutil.copyfile(os.path.join(ckpt_dir(out, ck), f), os.path.join(hd, f))
    logf = open(os.path.join(out, 'run.log'), 'a')
    def log(s):
        line = '%s %s' % (time.strftime('%H:%M:%S'), s); print(line, flush=True); logf.write(line + '\n'); logf.flush()
    def stop(sig, frame): raise SystemExit('signal %d' % sig)
    signal.signal(signal.SIGTERM, stop); signal.signal(signal.SIGHUP, stop)
    kw = keywords(REF)
    g = Game(hd, out, machine=MACHINE, timeout=900 if MACHINE == 'st' else 120); p = Player(g, out, REF, log)
    unturned(g)
    p.tough = os.path.exists(os.path.join(hd, 'BOTTOUGH.TXT'))           # no member hurt: no rests or flights for wounds
    if p.tough: p.rest_if_hurt = lambda *a, **k: False
    if os.environ.get('MD_WATCH_ACTOR'):                            # dev: report the key on which an actor disappears
        wa = int(os.environ['MD_WATCH_ACTOR']); key0 = p.key; seen = [False]
        def key_w(k, what=''):
            st = key0(k, what); here = any(a['id'] == wa for a in p.g.actors())
            if seen[0] and not here:
                p.log('  WATCH: actor %d gone after %r (%s) at %s: msg %r; near %s' % (wa, k, what, p.nav.pos(), st['msg'][-200:],
                      [(a['id'], a['x'], a['y'], a['hp']) for a in p.g.actors() if max(abs(a['x'] - p.nav.pos()[0]), abs(a['y'] - p.nav.pos()[1])) <= 6]))
            seen[0] = here; return st
        p.key = key_w; p.nav.keyfn = lambda k: p.key(k, 'walk')
    if os.environ.get('MD_WATCH_FLAG'):                             # dev: report the key on which a talk flag comes on (e.g. 59:2)
        fa, fb = (int(x, 0) for x in os.environ['MD_WATCH_FLAG'].split(':')); key1 = p.key; was = [None]
        def key_f(k, what=''):
            st = key1(k, what); on = bool(p.g.flags().get(fa, (0, 0))[0] & fb)
            if was[0] is False and on:
                p.log('  WATCH: flag %d&0x%02x on after %r (%s) at %s L%d %s: msg %r; actors 54/59 %s' % (fa, fb, k, what, p.nav.pos(), p.g.state['L'], p.g.state.get('time'),
                      st['msg'][-300:], [(a['id'], a['x'], a['y'], a['hp']) for a in p.g.actors() if a['id'] in (54, 59)]))
            was[0] = on; return st
        p.key = key_f; p.nav.keyfn = lambda k: p.key(k, 'walk')
    def protect():                                                  # Nathaniel (54) or Legrande (59) killed by anyone turns Olympus on the
        x, y = p.nav.pos(); acts = p.g.actors()                     # party (md_combat.md §3j): foes within reach of them are fought, tough or not
        if any(a['id'] in (54, 59) and a['hp'] > 0 and max(abs(a['x'] - x), abs(a['y'] - y)) <= 12 for a in acts): return True
        few = getattr(p, 'in_mine', False) and 0 < sum(1 for a in acts if a.get('hostile') and a['hp'] > 0 and max(abs(a['x'] - x), abs(a['y'] - y)) <= 9) <= 2
                                                                    # (out of the mine at a run: one ammonoid at Sherman's heels for fifty
                                                                    # steps took his last 28 hit points, 2026-12-23: one or two are turned on)
        if (few or getattr(p, 'healing', False)) and not p.tough:   # the walk back to Dr. Blood: a foe at a weak member's heels is fought, not
            weak = {m['id'] for m in p.g.state['party'] if m['id'] != 1 and m['max'] and m['hp'] < m['max'] * 0.5}   # walked from (2026-12-21,
            ms = [a for a in acts if a['id'] in weak]                # the A1200: one wore Spector's 80 hit points down in 15 steps)
            return any(a.get('hostile') and a['hp'] > 0 and any(max(abs(a['x'] - m['x']), abs(a['y'] - m['y'])) <= 2 for m in ms) for a in acts)
        return False
    p.protect_fn = protect
    p.pass_unhurt = True; p.unhurt = {}; p.nav.hazard_fn = lambda: (md_hazards(p) if p.g.state.get('foes') else set()) | cactus_dear(p)
    in_nest = lambda a: getattr(p, 'in_mine', False) and p.g.state['L'] == 4 and AMMO_NEST[0] <= a['x'] <= AMMO_NEST[2] and AMMO_NEST[1] <= a['y'] <= AMMO_NEST[3]
    p.shun = lambda a: a.get('on') == CACTUS or a.get('on') in MAWS or in_nest(a)   # (maws: walked around too) the sextellegers are fought: walked around, they still attack (Nellie at the trading post's door);
                                                        # a cactus, slow and 25 a blow: walked around (the way to the pumping station)
    p.loot_ok = False                                   # MD's beasts carry nothing worth having, and the loot walk has no eye for foes (the summit)
    p.nav.moving_fn = lambda: walking_trees(p) | cactus_ring(p)
    p.walk_stop = (lambda s: False) if p.tough else (lambda s: md_night(p, s))   # tough: the night's cold hurts no one
    keep_party(p); p.mark_stale = True; p.nav.lazy = True; p.nav.avoid |= level_changes()
    p.nav.diag = 20                                     # diagonals, dear: the way out of the towers' stairs house is one (987,476)
    p.pass_adjacent = True
    p.fetch_fights = True                                             # se.fetch: foes beside a far member are fought, not walked past                              # a foe no blow has hurt in 40 turns is walked past even beside the party: the
                                                        # mine's rockworms in the way to the radium held the party there for ten fights
                                                        # until Spector fell (the A1200, 2026-12-22)
    p.stale_shot_limit = 10                             # foes only shot at, behind rock (the mine's ammonoids in their pocket): walked
                                                        # past after 10 unhurt turns, not 40 (40 rifle rounds a fight, the A1200 2026-12-22)
    p.guard_weak = True                                 # the foe at a failing companion's heels first (play.fight)
    p.heal_up = lambda frac=0.6, tries=8: md_heal(p, frac, tries)
    fight0 = p.fight
    def fighting(*a, **k):
        f0 = getattr(p, 'fighting', False); p.fighting = True
        if not hasattr(p.g, 'ready'): p.g.objects()                                                       # (fresh from a restore)
        if not f0 and not any(r['id'] == 1 and (r['obj'] in AMMO or r['obj'] in MELEE) for r in p.g.ready):   # empty hands: a light
            arm(p)                                                                                         # held a while (a rifle fills both)
        elif not f0 and any(r['id'] == 1 and r['obj'] in AMMO for r in p.g.ready) and not loaded(p, 1):   # `Out of ammunition!`: rounds
            supply(p)                                                                                      # from the others, else a blade
            if not loaded(p, 1): blade(p, 1)
        if not f0: p.shoot_range = 5 if loaded(p, 1) else 1          # bare hands or a blade strike beside him only (the Avatar 'shot'
                                                                       # the ground at the sextellegers with his rifle packed, 2026-12-15)
        try: r = fight0(*a, **k)
        finally: p.fighting = f0
        if not f0 and getattr(p, 'in_mine', False) and not p.g.state['foes'] and count(p, 59, 1) < 20 and count(p, 59) > count(p, 59, 1):
            if se.gather(p): arm(p)                                    # the mine: the others' rifle rounds now, not when the rifle is dry
                                                                       # and they are out of reach (44 left so, 2026-12-23)
        return r
    p.fight = fighting
    def out_of_ammo():
        p.log('  the Avatar is out of rounds mid-fight'); supply(p)
        if not loaded(p, 1) and not blade(p, 1): p.issue('combat', 'the Avatar has no rounds and no blade')
    p.out_of_ammo = out_of_ammo
    if not p.tough: p.rest_if_hurt = lambda frac=0.5, hours=8: md_rest(p, frac)
    if p.tough: p.heal_up = lambda *a, **k: 1
    p.remap = True                                      # (a walk with no route takes the map again once: play.walk)
    p.shoot_range = 5                                   # the rifle reaches 9 (md_combat.md §2): shoot what is on screen
    if p.tough:                                          # tough: no foe can hurt, so walk on past them; the tiles they stand on stay shut
        p.nav.hazard_fn = None; p.sneak = True               # (a creeping cactus field: they never move, so walking into them loops for ever)
        p.nav.moving_fn = lambda: walking_trees(p) | {(a['x'], a['y']) for a in p.g.actors() if a.get('hostile') and a['hp'] > 0}
    t0 = time.time()
    try:
        try: g.state = g.wait(lambda l: l.startswith('@S'), 8)       # the first report once play begins
        except TimeoutError: pass
        if ck: restore(p, ck)
        failed = ''
        for s in segs:
            if s.startswith('save:'):
                if failed and os.environ.get('BOT_STOP'): log('== stopped: the chapter before %s failed (%s)' % (s[5:], failed)); break   # (a full run: what follows would
                if failed: log('== no checkpoint %s: the chapter before it failed (%s)' % (s[5:], failed)); continue                     # only fail in its wake)
                checkpoint(p, hd, out, s[5:]); continue
            log('== segment %s' % s); ts = time.time(); n0 = len(p.issues)
            pre = 'pre-' + s; checkpoint(p, hd, out, pre)              # a companion's death reloads the chapter, as a player would
            for t in range(TRIES):                                      # (SE's retried; the A1200, 2026-12-21: Nellie died in the
                ids = {m['id'] for m in g.state['party']}               # power plant with the lantern and the tent, and the canal
                danger = None                                           # tunnel failed in the dark two chapters on); a walk that
                issue0 = p.issue                                        # gives up near death or stuck is reloaded too (the mine's
                def issue_t(kind, detail, shot=True, t=t):              # ammonoids, no clear spot to rest, 2026-12-21)
                    issue0(kind, detail, shot)
                    if t < TRIES - 1 and (kind == 'death' or kind == 'combat' and re.match(r'party member \d+ died', detail)):
                        raise PartyDied(detail)                     # (a companion's death is reloaded anyway: at once, not after
                                                                    # the chapter's walk in the dark with the lantern on his body)
                p.issue = issue_t
                try: SEGS[s](p, kw)
                except PartyDied as e: danger = e
                except (Danger, NavError) as e:
                    if t == TRIES - 1: p.issue('crash', '%s: %s: %s' % (s, type(e).__name__, e)); raise
                    danger = e
                except Exception as e: p.issue('crash', '%s: %s: %s' % (s, type(e).__name__, e)); raise
                finally: p.issue = issue0
                if getattr(p, 'ended', False): break
                here = {m['id'] for m in g.state['party']}
                lost = sorted(i for i in ids - here for d in (str(x.get('detail', '')) for x in p.issues[n0:]) if 'party member %d died' % i in d)
                if any(x['kind'] == 'death' for x in p.issues[n0:]): lost = sorted(set(lost) | {1})   # the party's death: everyone wakes
                                                                # at the capsule a week on (md_combat.md), so the party looks whole
                bad = [x['detail'] for x in p.issues[n0:] if x['kind'] in FATAL   # a step that gave up (`hellas: no radium`): again too
                       or str(x.get('detail', '')).startswith(s + ':') and x['kind'] not in SOFT]   # (the same test as the stop's)
                if (not lost and not danger and not bad) or t == TRIES - 1: break
                log('  %s try %d lost %s%s%s: back to the save' % (s, t + 1, lost, ' (%s: %s)' % (type(danger).__name__, danger) if danger else '',
                                                                   ' (%s)' % '; '.join(bad)[:160] if bad else '')); del p.issues[n0:]
                for _ in range(3):                                      # (a death's wake-up scene swallowed the keys once and the
                    p.idle(); p.key('esc', 'clear')                     # last try began at the capsule a week on, the A1200 2026-12-22)
                    restore(p, pre)
                    if 'restored' in g.state['msg'].lower(): break
                se.wait_turns(p, 5 * (t + 1))   # the save replays the same dice: a wait so the next try differs
            if getattr(p, 'ended', False): log('== %s: the game has ended (%.0fs)' % (s, time.time() - ts)); break
            far = far_members(p, 8) if s not in ('where',) else []
            if far and not getattr(p, 'solo', False): p.issue('party', 'members left behind at the end of %s: %s' % (s, far))
            failed = ', '.join(i['kind'] for i in p.issues[n0:] if i['kind'] in FATAL   # a chapter's own failure: its kind, or
                               or str(i.get('detail', '')).startswith(s + ':') and i['kind'] not in SOFT)   # it names it (`raxachk: the ammonoids fought, no talk`: its
                                                                                    # checkpoint, saved anyway, lost the hatched maw, 2026-12-19)
            st = g.state
            log('== %s done in %.0fs: L%d (%d,%d) keys %d issues %d' % (s, time.time() - ts, st['L'], st['X'], st['Y'], st['k'], len(p.issues)))
    finally:
        try:
            json.dump({str(k): v for k, v in p.transcripts.items()}, open(os.path.join(out, 'transcripts.json'), 'w'), indent=1)
            if not getattr(p, 'ended', False): g.shot('final.png')
        finally: g.quit()
        log('run %.0fs, %d issues' % (time.time() - t0, len(p.issues)))
    return 1 if p.issues else 0

if __name__ == '__main__':
    sys.exit(main())
