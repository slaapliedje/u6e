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
from nav import VDIR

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
    if not st.get('talk'): p.idle()                     # (a talk it opened is left open: Esc there would end it)
    return st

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

GUNS = ((44, 1), (42, 2), (45, 3), (21, 1), (36, 1))    # rifle on the Avatar, revolver on Spector, the Belgian combine on Nellie (roster order);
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

def walking_trees(p):
    """the tiles of the trees in view that walk (408 frame 3, impassable: a walking tree's, md_ai.md 0x17); they move
    with their creature, so the pass map never has them right"""
    if p.g.state['L'] != 0: return set()
    return {(o['x'], o['y']) for o in p.g.objects()[0] if o['obj'] == 408 and o['fr'] == 3}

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
        for on in (RUBBER_GLOVES, PARKA):
            if not count(p, on) and take(p, x, y, on): give_to(p, on, porter(p))
    for on, what in ((RUBBER_GLOVES, 'rubber gloves'), (PARKA, 'arctic parka')):
        if not count(p, on): p.issue('route', 'tradingpost: no %s' % what)
    get_oxium(p)
    p.log('  carried: %s' % ' '.join('%d:%s/%s' % (m['id'], m.get('wt'), m.get('lim')) for m in p.g.state['party']))

SEGS = dict(smoke=smoke, talk=talk, where=seg_where, start=seg_start, site1893=seg_site1893, tradingpost=seg_tradingpost,
            oxium=lambda p, kw: get_oxium(p), rest=lambda p, kw: md_rest(p, 1.01, 'asked'))

def main():
    args = sys.argv[1:]; ck = None
    if '--from' in args: i = args.index('--from'); ck = args[i + 1]; del args[i:i + 2]
    out = os.path.abspath(args[0]); segs = args[1:] or ['smoke']
    hd = os.path.abspath(os.environ.get('BOT_MD_HD', os.path.join(ROOT, 'build', 'md-bot')))
    os.makedirs(out, exist_ok=True)
    prepare(hd, tough='talk' in segs, start=os.environ.get('MD_START'))
    if ck:
        for f in CKPT_FILES: shutil.copyfile(os.path.join(ckpt_dir(out, ck), f), os.path.join(hd, f))
    logf = open(os.path.join(out, 'run.log'), 'a')
    def log(s):
        line = '%s %s' % (time.strftime('%H:%M:%S'), s); print(line, flush=True); logf.write(line + '\n'); logf.flush()
    def stop(sig, frame): raise SystemExit('signal %d' % sig)
    signal.signal(signal.SIGTERM, stop); signal.signal(signal.SIGHUP, stop)
    kw = keywords(REF)
    g = Game(hd, out, machine=MACHINE, timeout=900 if MACHINE == 'st' else 120); p = Player(g, out, REF, log)
    p.pass_unhurt = True; p.unhurt = {}; p.nav.hazard_fn = lambda: hazards(p) if p.g.state.get('foes') else set()
    p.nav.moving_fn = lambda: walking_trees(p)
    p.walk_stop = lambda s: md_night(p, s)
    keep_party(p); p.mark_stale = True; p.nav.lazy = True
    p.heal_up = lambda frac=0.6, tries=8: md_heal(p, frac, tries)
    p.rest_if_hurt = lambda frac=0.5, hours=8: md_rest(p, frac)
    p.shoot_range = 5                                   # the rifle reaches 9 (md_combat.md §2): shoot what is on screen
    t0 = time.time()
    try:
        try: g.state = g.wait(lambda l: l.startswith('@S'), 8)       # the first report once play begins
        except TimeoutError: pass
        if ck: restore(p, ck)
        for s in segs:
            if s.startswith('save:'): checkpoint(p, hd, out, s[5:]); continue
            log('== segment %s' % s); ts = time.time()
            try: SEGS[s](p, kw)
            except Exception as e: p.issue('crash', '%s: %s: %s' % (s, type(e).__name__, e)); raise
            far = far_members(p, 8) if s not in ('where',) else []
            if far and not getattr(p, 'solo', False): p.issue('party', 'members left behind at the end of %s: %s' % (s, far))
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
