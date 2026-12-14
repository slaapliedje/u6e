#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""md.py: Martian Dreams bot runs (docs/design/bot_harness.md), on the same Game/Player as U6's run.py and the
game-neutral parts of se.py.

  md.py OUT [--from CKPT] [segment | save:CKPT ...]   segments: smoke, talk, where, and the route's chapters
                                                     (docs/design/md_walkthrough.md; default: smoke)

MD_START=x,y starts the party there (a pack built with that start). The drive folder (BOT_MD_HD, default build/md-bot)
is rebuilt from build/MD.PAK, build/SAVE.MD and the bot's MD program build/bot-md/gamef.prg each run:
`make world-md bot-prg` first."""
import json, os, shutil, signal, subprocess, sys, time
from u6bot import Game
from play import Player, keywords
from run import ckpt_dir, CKPT_FILES
import se
from se import restore, checkpoint, smoke, talk, keep_party, far_members, hazards, asks_on, peace, take_out, rows_of
from run import get_at, count, use_at, give_to, ready
from nav import VDIR, NavError

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
REF = os.path.join(ROOT, os.environ.get('MD_REFDATA', 'refdata/dos/martian/MARTIAN'))
MACHINE = os.environ.get('BOT_MACHINE', 'falcon')


def prepare(hd, tough, start=None):
    """the drive: build/MD.PAK and SAVE.MD, or with start='x,y' a pack whose party starts there (make world-md MD_X= MD_Y=)"""
    if os.path.isdir(hd): shutil.rmtree(hd)
    os.makedirs(hd)
    b = os.path.join(ROOT, 'build')
    for src, dst in (('MD.PAK', 'U6.PAK'), ('SAVE.MD', 'SAVE.000'), ('bot-md/gamef.prg', 'GAMEF.PRG'), ('NEWDESK.INF', 'NEWDESK.INF')):
        shutil.copyfile(os.path.join(b, src), os.path.join(hd, dst))
    if start:
        x, y = start.split(',')
        subprocess.run([os.path.join(b, 'mkworld'), REF, os.path.join(hd, 'U6.PAK'), x, y] +
                       [os.path.join(b, f) for f in ('md.objblk', 'md.objlist', 'md.inv')],
                       env=dict(os.environ, MKWORLD_GAME='martian'), check=True, capture_output=True)
    if tough: open(os.path.join(hd, 'BOTTOUGH.TXT'), 'w').write('1')

def seg_where(p, kw):
    """where the party and every scripted actor stand (SE_WHO=a,b,...: only those)"""
    st = p.g.state; who = os.environ.get('MD_WHO')
    p.log('  party at L%d (%d,%d) day %s %02d:%02d: %s' % (st['L'], st['X'], st['Y'], st.get('day'), st['min'] // 60, st['min'] % 60,
          ' '.join('%d:%d/%d' % (m['id'], m['hp'], m['max']) for m in st['party'])))
    want = {int(a) for a in who.split(',')} if who else set(kw)
    for a in sorted(p.g.actors(), key=lambda a: a['id']):
        if a['id'] in want: p.log('  %d %s at L%s (%d,%d)' % (a['id'], kw.get(a['id'], ('?',))[0], a.get('z', '?'), a['x'], a['y']))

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

def take(p, x, y, obj_n, tries=10):
    """G)et obj_n from the pile at (x,y): G)et takes the pile's top (objblk.md "Stacks"), so a thing above it that is not
    wanted is pushed aside with M)ove first (onto a neighbouring tile, or into a container there: md_move.md §3a); True
    if one more obj_n is carried"""
    c0 = count(p, obj_n)
    for _ in range(tries):
        p.walk(x, y, adj=True); px, py = p.nav.pos(); d = VDIR.get((x - px, y - py))
        if not d: p.log('  take %d: not beside (%d,%d)' % (obj_n, x, y)); continue
        pile = [o for o in p.g.objects()[0] if (o['x'], o['y']) == (x, y)]
        if not any(o['obj'] == obj_n for o in pile): p.log('  take %d: none at (%d,%d)' % (obj_n, x, y)); return False
        top = pile[-1]
        if top['obj'] == obj_n or top['obj'] in HOLDERS:
            st = p.act('g', d, 'get at (%d,%d)' % (x, y)); p.log('  get at (%d,%d): %r' % (x, y, st['msg'][-80:]))
            if count(p, obj_n) > c0: return True
            if 'too heavy' in st['msg']: p.log('  loads: %s' % ' '.join('%d:%s/%s' % (m['id'], m.get('wt'), m.get('lim')) for m in p.g.state['party'])); return False
            continue
        for dd, (dx, dy) in sorted(((k, v) for k, v in ((VDIR[t], t) for t in VDIR)), key=lambda kv: (x + kv[1][0], y + kv[1][1]) == (px, py)):
            p.act('m', d, 'move %s aside' % top.get('name', ''))
            st = p.key(dd, 'where')
            if 'Blocked' not in st['msg'] and 'nowhere' not in st['msg'] and 'not possible' not in st['msg']: break
            p.idle()
        p.log('  %s aside: %r' % (top.get('name', ''), st['msg'][-40:])); p.idle()
    p.issue('get', 'no obj %d from (%d,%d): %r' % (obj_n, x, y, p.g.state['msg'][-120:])); return False

GUNS = ((44, 1), (42, 2), (45, 3), (42, 4), (21, 1), (36, 1))    # rifle on the Avatar, revolver on Spector, the Belgian combine on Nellie (roster order);
                                                        # the wool overcoat and work gloves worn against the cold (md_rest.md: freezing)

def arm(p):
    """ready each member's gun, its rounds in the same pack (md_combat.md §3: a gun fires only with its rounds; a
    companion in RANGE with none only says it has no ranged weapon)"""
    p.g.objects(); have = {(r['id'], r['obj']) for r in p.g.ready}
    party = [m['id'] for m in p.g.state['party']]
    for obj, member in GUNS:
        if member > len(party) or (party[member - 1], obj) in have or not count(p, obj): continue
        ready(p, obj, member)
    p.g.objects(); p.log('  readied: %s' % sorted((r['id'], r['obj']) for r in p.g.ready))
    supply(p); md_modes(p)

AMMO = {41: (57,), 42: (57,), 43: (58,), 44: (59,), 45: (59, 58), 46: (60,), 47: (63,), 48: (64,)}   # md_combat.md §3: what each gun fires
RANGE_MODE, ATTK_MODE = 4, 8                            # MD's modes CMND 2, RANGE 4, WILD 6, FLEE 7, ATTK 8 (MD_CMODE)

def loaded(p, who):
    """member who has a readied gun and its rounds in its own pack (md_combat.md §3: looked for there, not readied)"""
    rows = p.g.objects()[1]                             # one dump: it also fills p.g.ready
    guns = [r['obj'] for r in p.g.ready if r['id'] == who and r['obj'] in AMMO]
    return any(r['obj'] in AMMO[g] and r.get('own', 1) == who for g in guns for r in rows)

def supply(p, keep=10):
    """each member with a readied gun and no rounds for it gets half of the most anyone else carries (M)ove asks how
    many of a counted kind, md_move.md §3b): a companion in RANGE without rounds only says it has no ranged weapon"""
    p.g.objects()
    for m in p.g.state['party']:
        who = m['id']
        if who == 1 or loaded(p, who): continue
        for g in [r['obj'] for r in p.g.ready if r['id'] == who and r['obj'] in AMMO]:
            for a in AMMO[g]:
                rows = sorted((r for r in p.g.objects()[1] if r['obj'] == a and r.get('own', 1) != who and not r.get('in', 0)
                               and (r['qty'] or 1) > keep), key=lambda r: -(r['qty'] or 1))
                if not rows: continue
                n = (rows[0]['qty'] or 1) // 2
                p.idle(); p.key('m', 'move'); st = p.display_pick(rows[0])
                if st is None: p.idle(); continue
                if 'How many' in st['msg']: p.g.type(str(n))
                st = p.aim_at(who, 'to %d' % who); p.idle()
                p.log('  %d rounds (%d) to %d: %r' % (n, a, who, st['msg'][-40:]))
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

def tent_spot(p, r=12):
    """the nearest reachable party place (x, y) whose tent box x-1..x+1, y-2..y holds no thing and no actor and whose
    ground is open (md_use.md §3m; the bot reads 'no thing at all', a little stricter than DOS's exceptions)"""
    p.nav.refresh_if_stale(); x, y = p.nav.pos(); S = p.nav.span
    taken = {(o['x'], o['y']) for o in p.g.objects()[0]}
    taken |= {(a['x'], a['y']) for a in p.g.actors() if a['id'] not in {m['id'] for m in p.g.state['party']}}
    cand = sorted(((x + dx) % S, (y + dy) % S) for dx in range(-r, r + 1) for dy in range(-r, r + 1))
    cand.sort(key=lambda t: abs(t[0] - x) + abs(t[1] - y))
    for cx, cy in cand:
        box = [((cx + a) % S, (cy + b) % S) for a in (-1, 0, 1) for b in (-2, -1, 0)]
        if any(t in taken for t in box) or any(p.nav.cost(*t) is None for t in box): continue
        if p.nav.route(x, y, {(cx, cy)}, limit=5000) is not None: return cx, cy
    return None

SHUN = (359, 360)          # sextellegers: a 35-point blow against members of 50-80 HP, and chaotic (md_combat.md §6's table)

def shun_md(a): return a.get('on') in SHUN

def md_hazards(p, r=6):
    """the tiles within r of a living sextelleger: dear to walk through, not shut"""
    return {((a['x'] + dx) % 1024, (a['y'] + dy) % 1024) for a in p.g.actors() if a['hp'] > 0 and shun_md(a)
            for dx in range(-r, r + 1) for dy in range(-r, r + 1)}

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
        f0, s0 = getattr(p, 'flee', False), getattr(p, 'sneak', False); p.flee = p.sneak = True
        try: p.walk(t[0], t[1], near=2); p.idle()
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

def md_rest(p, frac=0.5, why='hurt', force=False):
    """sleep in the folded tent (md_rest.md: MD has no R)est key; U)se the tent, refused with foes within 39 tiles or
    combat mode on); the tent comes out of the backpack first; the obelisks' dream answered (Player.rest_out).
    True if the party slept"""
    st = p.g.state
    hurt = [m for m in st['party'] if m['max'] and m['hp'] < m['max'] * frac]
    if (not hurt and not force) or p.g.state['L'] < 0: return False
    hurt = hurt or st['party']
    if st['foes'] and close_foes(p, 2):                                # a flight with foes at the heels loses the trailing members:
        if getattr(p, 'fighting', False): return False                 # those striking are fought first (every retreat re-arms the eggs it leaves,
        p.fight(); st = p.g.state                                      # md_eggs.md §2); the rest are walked away from
    if st['foes'] and not retreat(p): return False
    if not rows_of(p, TENT): p.log('  rest: no tent'); return False
    peace(p)
    if not rows_of(p, TENT, inside=0): take_out(p, TENT, 'the tent out of the backpack')
    hp0 = ' '.join('%d:%d/%d' % (m['id'], m['hp'], m['max']) for m in hurt)
    for _ in range(4):
        st = p.use_pack(TENT)
        p.log('  tent: %r' % (st and st['msg'][-80:]))
        if not st: p.idle(); return False
        tail = st['msg'][-60:]
        if 'in the way' in tail or 'not flat' in tail.lower() or 'level' in tail.lower():   # the tent's box (md_use.md §3m): a clear spot
            p.idle(); spot = tent_spot(p)
            if not spot: p.log('  rest: no clear spot'); return False
            try: p.nav.goto(*spot, max_steps=300)
            except Exception as e: p.log('  rest: to %s: %s' % (spot, e)); return False
            p.log('  rest: to %s' % (spot,)); continue
        if 'foes are near' in tail:                                   # within 39 tiles, if not in view
            p.idle()
            if retreat(p, 60): continue
            return False
        if 'Not while' in tail or "can't" in tail or 'No ' in tail: p.idle(); return False
        break
    else: return False
    if 'Rest until' in st['msg'][-30:]: st = p.key('y', 'rest until')      # (md_rest.md §5: until sunrise or sunset)
    st = p.rest_out(); p.idle()
    p.log('  rested (%s): %s -> %s' % (why, hp0, ' '.join('%d:%d/%d' % (m['id'], m['hp'], m['max']) for m in p.g.state['party'])))
    return True

def md_heal(p, frac=0.6, tries=8):
    """MD has no healing spell: Dr. Blood (18) heals the party at the capsule (`heal`: "You are now well."), so a
    hurt party on the surface within 120 tiles of him walks back; the number of heals (0: none to be had)"""
    hurt = [m for m in p.g.state['party'] if m['max'] and 0 < m['hp'] < m['max'] * frac]
    if not hurt or getattr(p, 'healing', False): return 0
    if close_foes(p, 2):                                # a foe striking: the fight goes on (outside a fight, one starts: a flight
        if getattr(p, 'fighting', False): return 0      # with it at the heels kills the trailing members)
        for _ in range(3):                              # one on the rear beyond the Avatar's reach (fight() sees 8 tiles round
            cf = close_foes(p, 2)                       # him): toward it until it is in reach, then the fight
            if not cf: break
            if not p.foes():
                x, y = p.nav.pos(); f = min(cf, key=lambda a: max(abs(a['x'] - x), abs(a['y'] - y)))
                try: p.nav.goto(f['x'], f['y'], near=1, max_steps=16, on_step=lambda s: bool(p.foes()))
                except NavError as e: p.log('  to the foe on the rear (%d,%d): %s' % (f['x'], f['y'], e))
            p.fight()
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
    if not count(p, ELEPHANT_GUN) and take(p, 604, 634, ELEPHANT_GUN): give_to(p, ELEPHANT_GUN, porter_)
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
    walk unless one is the goal. The stairs' four tiles (the upper row leads) all count"""
    exe = os.path.join(ROOT, 'build', 'objfind')
    if not os.path.exists(exe): subprocess.run(['make', '-C', ROOT, 'objfind'], check=True, capture_output=True)
    out = subprocess.run([exe, REF] + [str(o) for o in STEP_LEVEL], check=True, capture_output=True, text=True).stdout
    tiles = set()
    for f in (l.split() for l in out.splitlines()):
        if len(f) < 8 or f[7] != '-1': continue
        on, x, y, z = int(f[0]), int(f[4]), int(f[5]), int(f[6])
        tiles |= {(z, x - dx, y - dy) for dx in (0, 1) for dy in (0, 1)} if on in (178, 180) else {(z, x, y)}
    return tiles

def go_level(p, x, y, lv, what):
    """walk onto the level change at (x,y), in party mode (md_levels.md §1): True when the party is on level lv"""
    for k in range(3):
        if p.g.state['L'] == lv: break
        se.gather(p)
        p.nav.refresh_if_stale(); px, py = p.nav.pos()                 # to a tile beside it the route reaches (the level changes are kept
        side = [(x - dx, y - dy) for (dx, dy) in VDIR if p.nav.cost(x - dx, y - dy) is not None]   # off every route), then the step on
        side.sort(key=lambda t: max(abs(t[0] - px), abs(t[1] - py)))
        for t in side:
            if max(abs(t[0] - px), abs(t[1] - py)) > 1 and p.nav.route(px, py, {t}) is None: continue
            try:
                if (px, py) != t: p.walk(*t)
                p.idle(); se.gather(p); p.idle()
                if p.nav.pos() != t: p.walk(*t); p.idle()
                p.key(VDIR[(x - t[0], y - t[1])], what)
            except NavError as e: p.log('  %s: by %s: %s' % (what, t, e)); continue
            break
        else: p.log('  %s: no tile beside (%d,%d) is reached' % (what, x, y))
        p.idle()
    ok = p.g.state['L'] == lv
    p.log('  %s: L%d %s' % (what, p.g.state['L'], p.nav.pos()))
    if ok: p.nav.refresh()
    if ok and lv: md_light(p)                                       # below ground: unseen things can't be moved or fought
    return ok

TINDER, LANTERN, LIT_LANTERN, LAMP_OIL = 108, 117, 118, 124

def md_light(p):
    """a lit lantern in someone's hand (md_use.md §3e rule 29: a lighter On an unlit light; the light goes into a free
    hand of its carrier, and the lantern burns 180 minutes on a can of lamp oil in that carrier's pack). The mines are
    dark: M)ove answers `nothing!` for a crate it cannot see. A member holding a two-handed gun has no hand free, so
    the lantern and a can of oil go to the next companion until one can hold it lit"""
    p.g.objects()
    if any(r['obj'] == LIT_LANTERN for r in p.g.ready): return True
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
            oil = owner(LAMP_OIL)
            if oil is not None and oil != who and not count(p, LAMP_OIL, who): se.give_one(p, LAMP_OIL, oil, who); p.idle()
            if owner(LANTERN) != who: continue
        st = se.use_on_pack(p, TINDER, LANTERN, 'the tinder box On the lantern (held by %d)' % who); p.idle()
        if p.g.state.get('pf'): p.key('f10', 'shut the display')
        p.g.objects()
        if any(r['obj'] == LIT_LANTERN for r in p.g.ready) or not st or 'hands are full' not in st['msg']: break
    ok = any(r['obj'] == LIT_LANTERN for r in p.g.ready)
    p.log('  lantern: %r lit=%s (tried %s, oil %d)' % (st and st['msg'][-60:], ok, tried, count(p, LAMP_OIL)))
    if not ok: p.issue('route', 'no light below ground')
    return ok

COOTER, SHOVEL, DIRT, MAP, NOTE = 24, 66, 258, 150, 151
COPRATES_IN, COPRATES_OUT, COOTER_AT = (844, 602), (92, 242), (93, 202)   # the entrance q15 -> (92,241) L1, its exit q16 back
STASH = (800, 587)                                                      # a dirt pile on a hole holding the map 150

def uncover(p, x, y):
    """a hole under a dirt pile (Cooter's stash, the oxium holes): the shovel moves the pile off it (U)se On the pile
    To an empty tile beside the digger: rule 15, md_use.md §3ab), which searches the hole: its things come out"""
    for _ in range(3):
        if not on_tile(p, x, y, DIRT): break
        st = tool_on(p, SHOVEL, x, y, 'the shovel on the dirt pile')
        if st and st.get('verb') == 'X':                                # "To -": a free tile beside the digger
            px, py = p.nav.pos(); objs = p.g.objects()[0]; aim = None
            for (dx, dy), d in VDIR.items():
                t = (px + dx, py + dy)
                if t != (x, y) and not any((o['x'], o['y']) == t for o in objs) and p.nav.cost(*t) is not None: aim = d; break
            if aim: st = p.at(aim, 'the pile to'); p.log('  the pile to %s: %r' % (aim, st['msg'][-80:]))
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
    st = p.key('1', 'the Avatar alone'); p.log('  solo: %r' % st['msg'][-30:])
    steps = [('k', 'upright'), ('m', 'upleft', 'down'), ('m', 'left', 'down'), ('k', 'left'), ('k', 'up'),
             ('m', 'up', 'up'), ('k', 'up'), ('m', 'up', 'upright'), ('k', 'up')]
    for s_ in steps:
        if s_[0] == 'k': st = p.key(s_[1], 'step')
        else: p.act('m', s_[1], 'move'); st = p.key(s_[2], 'to')
        p.log('  %s: at %s %r' % ('/'.join(s_), p.nav.pos(), st['msg'][-40:])); p.idle()
    st = p.key('0', 'party mode'); p.log('  party: %r' % st['msg'][-30:]); p.nav.refresh()
    ok = not at(86, (91, 207)) and not at(83, (91, 206))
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
        if a[0] == 'u':                                                   # 'u:obj_n:dir[:dir2]': U)se a carried thing On, To
            st = p.use_pack(int(a[1]))
            p.log('  keys u %s: %r verb %r' % (a[1], st and st['msg'][-60:], st and st.get('verb')))
            for i, d in enumerate(a[2:]):
                p.key(d, 'aim'); p.g.shot('go_u%d.png' % i); st = p.key('ret', 'pick')
                p.log('  keys u %s %s: at %s %r verb %r' % (a[1], d, p.nav.pos(), st['msg'][-60:], st.get('verb')))
            p.idle(); continue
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

SEGS = dict(smoke=smoke, talk=talk, where=seg_where, start=seg_start, site1893=seg_site1893, tradingpost=seg_tradingpost,
            cooter=seg_cooter, voucher=seg_voucher, oxium=lambda p, kw: get_oxium(p), rest=lambda p, kw: md_rest(p, 1.01, 'asked'),
            reach=se.seg_reach, passmap=se.seg_passmap, gear=se.seg_gear, objs=se.seg_objs, go=lambda p, kw: seg_go(p, kw))       # dev: SE_TO / SE_BOX, SE_FLOOD, SE_FROM (se.py)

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
    p.tough = os.path.exists(os.path.join(hd, 'BOTTOUGH.TXT'))           # no member hurt: no rests or flights for wounds
    if p.tough: p.rest_if_hurt = lambda *a, **k: False
    p.pass_unhurt = True; p.unhurt = {}; p.nav.hazard_fn = lambda: md_hazards(p) if p.g.state.get('foes') else set()
    p.shun = None                                       # the sextellegers are fought: walked around, they still attack (Nellie at the trading post's door)
    p.nav.moving_fn = lambda: walking_trees(p)
    p.walk_stop = (lambda s: False) if p.tough else (lambda s: md_night(p, s))   # tough: the night's cold hurts no one
    keep_party(p); p.mark_stale = True; p.nav.lazy = True; p.nav.avoid |= level_changes()
    p.heal_up = lambda frac=0.6, tries=8: md_heal(p, frac, tries)
    fight0 = p.fight
    def fighting(*a, **k):
        f0 = getattr(p, 'fighting', False); p.fighting = True
        try: return fight0(*a, **k)
        finally: p.fighting = f0
    p.fight = fighting
    if not p.tough: p.rest_if_hurt = lambda frac=0.5, hours=8: md_rest(p, frac)
    if p.tough: p.heal_up = lambda *a, **k: 1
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
                if failed: log('== no checkpoint %s: the chapter before it failed (%s)' % (s[5:], failed)); continue
                checkpoint(p, hd, out, s[5:]); continue
            log('== segment %s' % s); ts = time.time(); n0 = len(p.issues)
            try: SEGS[s](p, kw)
            except Exception as e: p.issue('crash', '%s: %s: %s' % (s, type(e).__name__, e)); raise
            far = far_members(p, 8) if s not in ('where',) else []
            if far and not getattr(p, 'solo', False): p.issue('party', 'members left behind at the end of %s: %s' % (s, far))
            failed = ', '.join(i['kind'] for i in p.issues[n0:] if i['kind'] in ('route', 'crash'))
            st = g.state
            log('== %s done in %.0fs: L%d (%d,%d) keys %d issues %d' % (s, time.time() - ts, st['L'], st['X'], st['Y'], st['k'], len(p.issues)))
    finally:
        try:
            json.dump({str(k): v for k, v in p.transcripts.items()}, open(os.path.join(out, 'transcripts.json'), 'w'), indent=1)
            g.shot('final.png')
        finally: g.quit()
        log('run %.0fs, %d issues' % (time.time() - t0, len(p.issues)))
    return 1 if p.issues else 0

if __name__ == '__main__':
    sys.exit(main())
