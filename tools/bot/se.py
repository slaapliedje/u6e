#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""se.py: Savage Empire bot runs (docs/design/bot_harness.md), on the same Game/Player as U6's run.py.

  se.py OUT [--from CKPT] [segment | save:CKPT ...]   segments: smoke, talk, and the route's chapters
                                                     (docs/design/se_walkthrough.md; default: smoke talk)

SE_START=x,y starts the party there (a pack built with that start). The drive folder (BOT_SE_HD, default build/se-bot) is rebuilt from build/SE.PAK and build/gamef.prg
each run: `make world-se build/gamef.prg` first. smoke boots SE and checks that walking, looking,
talking and save/restore answer; talk speaks every keyword of every scripted actor it can walk to
(BOTTOUGH.TXT: the party takes no damage, so the jungle does not end the sweep)."""
import json, os, shutil, signal, subprocess, sys, time
from u6bot import Game
from play import Player, keywords, SKIP_WORDS
from nav import NavError
from run import checkpoint, restore, ckpt_dir, CKPT_FILES, ready

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
REF = os.path.join(ROOT, os.environ.get('SE_REFDATA', 'refdata/dos/savage/SAVAGE'))
VM_ERRORS = ('unknown command', 'control char', 'error')        # the interpreter's own complaints (converse.md §6c)

MACHINE = os.environ.get('BOT_MACHINE', 'falcon')    # st / tt / falcon

def prepare(hd, tough, start=None):
    """the drive: build/SE.PAK, or with start='x,y' a pack whose party starts there (mkworld's start, as
    make world-se SE_X= SE_Y=)"""
    if os.path.isdir(hd): shutil.rmtree(hd)
    os.makedirs(hd)
    b = os.path.join(ROOT, 'build')
    prg = {'st': ('gamest.prg', 'GAMEST.PRG'), 'tt': ('game.prg', 'GAME.PRG')}.get(MACHINE, ('gamef.prg', 'GAMEF.PRG'))
    for src, dst in (('SE.PAK', 'U6.PAK'), ('SAVE.SE', 'SAVE.000'), prg, ('NEWDESK.INF', 'NEWDESK.INF')):
        shutil.copyfile(os.path.join(b, src), os.path.join(hd, dst))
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

def seg_start(p, kw):
    """Aloron, Kurak's chief: his daughter Aiela, taken by Darden (the route's first lead)"""
    r = say(p, 16, ['aiel', 'dard'])
    if 'Darden' not in r and 'DARDEN' not in r: p.issue('route', 'Aloron said nothing of Darden: %r' % r[-200:])

def seg_rafkin(p, kw):
    """Rafkin in Yolaru joins"""
    say(p, 7, ['join'], yes=True)
    if not in_party(p, 7): p.issue('route', 'Rafkin did not join (party %s)' % [m['id'] for m in p.g.state['party']])

CLOSE, RANGE = 8, 4                                       # combat modes (se_ai.md §1)
RANGED = (31, 32, 39, 40, 50)                             # bow, blowgun, boomerang, rifle, flintlock: worth RANGE
ARMS = ((44, 1), (31, 2))                                 # the start's knife on the Avatar, Triolo's bow on Triolo (roster order)

def arm(p):
    """ready what the start carries unreadied (DOS starts so too: E:0 on both): a player readies the knife and the bow"""
    p.g.objects(); have = {(r['id'], r['obj']) for r in p.g.ready}
    party = [m['id'] for m in p.g.state['party']]
    for obj, member in ARMS:
        if member <= len(party) and (party[member - 1], obj) not in have: ready(p, obj, member)

def set_close(p):
    """every companion in RANGE goes to CLOSE, as a player would at the inventory's mode button: RANGE without a
    ranged weapon only steps back and says it has none (se_ai.md §3: Triolo died that way to a jaguar). Keys:
    Tab (the crosshair in the display), + / - to the member, down to the button row, Enter steps the mode"""
    p.g.objects(); shooters = {r['id'] for r in p.g.ready if r['obj'] in RANGED}
    todo = [m['id'] for m in p.g.state['party'] if m['id'] != 1 and m.get('cm') == RANGE and m['id'] not in shooters]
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
            if cm == CLOSE: break
            st = p.key('ret', 'the next mode')
        cm = next((m.get('cm') for m in st['party'] if m['id'] == aid), None)
        p.log('  %d combat mode %s' % (aid, cm))
        if cm != CLOSE: p.issue('route', 'could not set %d to CLOSE (mode %s)' % (aid, cm))
        if st.get('pfy', 0) >= 0x66: st = p.key('up', 'off the buttons')
    if st.get('pf'): st = p.key('tab', 'back to the map')
    p.key('f10', 'party view'); p.idle()

JIMMY_DOOR = (388, 565)                                   # his cell's shut door in Disquiqui (se_use.md §4); opened from the north

def seg_jimmy(p, kw):
    """Disquiqui: over the stepping stones below the village (the ladder and the stump: movement_turns.md §4),
    to Jimmy's cell door; opening it wakes him, he joins and his talk opens"""
    dx, dy = JIMMY_DOOR
    arm(p); set_close(p)
    st = p.walk(dx, dy - 1)
    if p.nav.pos() != (dx, dy - 1): p.issue('route', 'did not reach Jimmy\'s door: at %s' % (p.nav.pos(),)); return
    st = p.act('u', 'down', 'open Jimmy\'s door')
    p.log('  door: %r ask=%s' % (st['msg'][-120:], st['ask']))
    if st['ask']: p.nav.dismiss()
    if not in_party(p, 4): p.issue('route', 'Jimmy did not join (party %s)' % [m['id'] for m in p.g.state['party']])
    set_close(p)

def seg_gear(p, kw):
    """dev: what each member carries and has readied"""
    p.log('  talk flags of 33 (a game begun = bit 0): %s' % (p.g.flags().get(33),))
    _, inv = p.g.objects()
    for m in p.g.state['party']:
        p.log('  %d cm=%s ready=%s pack=%s' % (m['id'], m.get('cm'), [(r['slot'], r['obj']) for r in p.g.ready if r['id'] == m['id']],
              [(r['obj'], r.get('name')) for r in inv if r.get('own') == m['id']]))

def seg_state(p, kw):
    """dev: the state as the game reports it"""
    st = p.g.state; p.log('  state: talk=%s ask=%s askc=%r conv=%r' % (st.get('talk'), st.get('ask'), st.get('askc'), st.get('conv', '')[-300:]))

def seg_keys(p, kw):
    """dev: press the keys in SE_KEYS (space separated), a shot after each (keyNN.png)"""
    for i, k in enumerate(os.environ.get('SE_KEYS', '').split()):
        st = p.key(k, 'key'); p.log('  key %s: L%d (%d,%d) msg=%r' % (k, st['L'], st['X'], st['Y'], st['msg'][-80:])); p.g.shot('key%02d.png' % i)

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

SEGS = dict(smoke=smoke, talk=talk, start=seg_start, rafkin=seg_rafkin, jimmy=seg_jimmy, gear=seg_gear, state=seg_state, keys=seg_keys)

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
    t0 = time.time()
    try:
        wake(p)                                                       # the fresh boot's talk first: keys sent into it would answer him
        if ck: restore(p, ck); wake(p)                                # a save from before his talk opens it again
        for s in segs:
            if s.startswith('save:'): checkpoint(p, hd, out, s[5:]); continue
            log('== segment %s' % s); ts = time.time()
            try: SEGS[s](p, kw)
            except Exception as e: p.issue('crash', '%s: %s: %s' % (s, type(e).__name__, e)); raise
            st = g.state
            log('== %s done in %.0fs: L%d (%d,%d) keys %d issues %d chiefs %s' % (s, time.time() - ts, st['L'], st['X'], st['Y'], st['k'],
                len(p.issues), [CHIEFS[c] for c in chiefs(p)] if s not in ('smoke', 'talk') else '-'))
    finally:
        try:
            json.dump({str(k): v for k, v in p.transcripts.items()}, open(os.path.join(out, 'transcripts.json'), 'w'), indent=1)
            g.shot('final.png')
        finally: g.quit()
        log('run %.0fs, %d issues' % (time.time() - t0, len(p.issues)))
    return 1 if p.issues else 0

if __name__ == '__main__': sys.exit(main())
