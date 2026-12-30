#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""play.py: game actions on top of u6bot.Game + nav.Nav, with an issue log.

Player.talk_to(id, words) walks next to an NPC, T)alks in its direction and types the words; the
replies are collected. Player.issue() records anything suspicious with a screenshot; check() runs
the generic checks after every action. Esc is never sent outside text entry: in u6e it asks whether to quit."""
import json, os, re, subprocess, time
from nav import Nav, NavError, DIRV, VDIR

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
SKIP_WORDS = {'join', 'leav', 'bye'}          # the sweep must not reshape the party; bye ends it

def got(msg):
    """did G)et take it? (the echo alone, usecode_use.md)"""
    return 'Get-' in msg and not any(w in msg for w in ('Get-nothing', 'Not possible', 'Out of range', 'too heavy'))

def keywords(refdir):
    exe = os.path.join(ROOT, 'build', 'convkw')
    if not os.path.exists(exe): subprocess.run(['make', '-C', ROOT, 'convkw'], check=True, capture_output=True)
    out = {}
    for ln in subprocess.run([exe, refdir], check=True, capture_output=True, text=True).stdout.splitlines():
        f = ln.split(' ', 2)
        if len(f) >= 2: out[int(f[0])] = (f[1].replace('_', ' '), [w for w in (f[2].split(',') if len(f) > 2 else [])
                                                                   if w and all(c.isalnum() for c in w)])
    return out

def sections(refdir, npc):
    """[(text before, [keywords])] of an NPC's keyword sections (convkw <dir> <npc>)"""
    exe = os.path.join(ROOT, 'build', 'convkw')
    r = subprocess.run([exe, refdir, str(npc)], capture_output=True, text=True, errors='replace')
    out = []
    for ln in r.stdout.splitlines():
        if '\t' in ln:
            q, k = ln.rsplit('\t', 1); out.append((q.strip(), [w for w in k.split(',') if w and w != '*']))
    return out

class Danger(Exception): pass                  # a member is near death with foes about: stop what you are doing

class Player:
    def aim_fire(self, dx, dy, why):
        """the armed A)ttack crosshair (it starts where the last one was: combat.md §6c) onto (dx,dy), and fire every readied weapon there"""
        st = self.g.state
        for _ in range(12):
            cx, cy = int(st['cx']), int(st['cy'])
            if (cx, cy) == (dx, dy): break
            k = 'right' if cx < dx else 'left' if cx > dx else 'down' if cy < dy else 'up'
            st = self.key(k)
        st = self.key('ret', why)
        while st['verb'] == 'A' and not st.get('talk'): st = self.key('ret', why)   # (a kill can open a talk: an Enter there is an
        return st                                                                 # empty reply that ends it, Raxachk's, 2026-12-19)

    def __init__(self, game, outdir, refdir, log=print):
        self.g, self.out, self.log, self.ref = game, outdir, log, refdir
        self.nav = Nav(game, log); self.nav.keyfn = lambda k: self.key(k, 'walk')
        self.issues = []; self.nshot = 0; self.transcripts = {}
        self.ilog = open(os.path.join(outdir, 'issues.jsonl'), 'a')
        self.dead_k = -1; self.hp_seen = {}; self.meant = set(); self.looted = set(); game.watch = self.watch   # meant: companions killed on purpose

    @property
    def solo(self):
        """solo mode: the game's own word when its report has one (@S solo=, the one alone; 2026-12-19: a flag set from
        the scroll's lines went stale when a light's line or a talk took the key's "Party mode", and the next save put
        someone alone again), else what the bot last set"""
        st = getattr(getattr(self, 'g', None), 'state', None)
        if st and 'solo' in st: return bool(st['solo'])
        return getattr(self, '_solo', False)

    @solo.setter
    def solo(self, v): self._solo = v

    # ---- issue log ------------------------------------------------------------------------------
    def issue(self, kind, detail, shot=True):
        st = self.g.state or {}
        rec = dict(kind=kind, detail=detail, L=st.get('L'), X=st.get('X'), Y=st.get('Y'), k=st.get('k'),
                   msg=st.get('msg', ''), t=time.strftime('%H:%M:%S'))
        if shot:
            self.nshot += 1; rec['shot'] = self.g.shot('issue%03d.png' % self.nshot)
        self.issues.append(rec); self.ilog.write(json.dumps(rec) + '\n'); self.ilog.flush()
        self.log('ISSUE %s: %s' % (kind, detail))

    def watch(self, st):
        """every report, dumps included: the Avatar's death (Lord British's resurrection, combat.md §3d)"""
        m = st.get('msg', '').lower()
        if ('unending darkness' in m or 'overcome by your wounds' in m) and self.dead_k < 0:   # U6 and SE; MD's fall (md_combat.md §3)
            self.dead_k = st['k']
            self.issue('death', 'the Avatar died; now L%d (%d,%d)' % (st['L'], st['X'], st['Y']))
        elif 'unending darkness' not in m and 'overcome by your wounds' not in m: self.dead_k = -1
        hp = {m['id']: m['hp'] for m in st.get('party', [])}
        for i, h in hp.items():                                      # a companion falls (combat.md §3d), in or out of a fight
            if i != 1 and h == 0 and self.hp_seen.get(i, 0) > 0 and i not in self.meant:
                self.issue('combat', 'party member %d died (L%d (%d,%d), %r)' % (i, st['L'], st['X'], st['Y'], st.get('msg', '')[:80]), shot=False)
        self.hp_seen = hp

    def near_death(self, frac=0.35):
        spare = getattr(self, 'spare_ids', (9,))                        # U6: Sherry's fall stops nothing (Help raises her); a game's own list
        return [m['id'] for m in self.g.state['party'] if m['max'] and 0 < m['hp'] < m['max'] * frac and self.in_view(m['id']) and m['id'] not in spare]

    def in_view(self, aid):
        """is a member inside the 11x11 view? (a spell's crosshair finds 'nothing' beyond it, or in the dark)"""
        if aid == 1: return True
        a = self.actor(aid); x, y = self.nav.pos()
        return a is not None and abs(a['x'] - x) <= 5 and abs(a['y'] - y) <= 5 and (a['x'], a['y']) != (x, y)   # on his tile the crosshair finds the Avatar

    def check(self, what=''):
        st = self.g.state
        for ln in self.g.got:                                  # console output that is not ours
            if ln.startswith(('command FIFO', 'WARN :', 'INFO :')): continue   # Hatari's own
            if not ln.startswith('@') and ln.strip(): self.issue('console', '%s: %s' % (what, ln[:200]), shot=False)
        text = st.get('msg', '') + ' ' + st.get('conv', '')
        for pat in ('not yet implemented', 'not implemented', 'vm error', 'todo'):
            if pat in text.lower(): self.issue('text', '%s: %r' % (what, text[:200]))
        if st.get('over') and not getattr(self, 'expect_over', False): self.issue('game-over', what)   # the ending chapter expects it


    def key(self, k, what=''):
        st = self.g.key(k)
        for _ in range(40):                                              # the scroll's next page takes a key; not while an answer
            if not st.get('more') or st.get('mantra'): break             # is awaited (a dream, a mantra: every key goes to it, and
            st = self.g.key('space')                                     # the page waits until it is answered; MD's dream, 2026-12-19)
        if isinstance(k, str) and k.isdigit() and k != '0' and 'Solo' in st.get('msg', '')[-30:]: self.solo_key = k   # (a save ends
        self.check(what or str(k)); return st                            # solo mode: se.checkpoint puts it back with this key)

    def aim_at(self, aid, what=''):
        """the spell's crosshair onto a party member, and Enter (magic_skills.md §6a)"""
        x, y = self.nav.pos(); a = self.actor(aid) if aid != 1 else None
        if a:
            for _ in range(abs(a['x'] - x)): self.key('right' if a['x'] > x else 'left', what)
            for _ in range(abs(a['y'] - y)): self.key('down' if a['y'] > y else 'up', what)
        return self.key('ret', what)

    def act(self, verb, d, what=''):
        """G)et, U)se or M)ove on the next tile that way: the direction acts at once (DOS: their cursor range is
        0xFF, usecode_use.md), no Enter; with MD's far-reaching power the direction walks a crosshair instead
        (md_combat.md §5a), and Enter picks"""
        self.key(verb); st = self.key(d, what)
        if st.get('verb') == verb.upper() and verb.upper() in 'GUML': st = self.key('ret', what)   # (L: a dream's L)ook walks it too)
        return st

    def at(self, d, what=''):
        """an armed verb's crosshair: a step that way and Enter"""
        self.key(d, what); return self.key('ret', what)

    def idle(self):
        """leave any text entry or armed verb (Esc is safe there; in plain play it arms the quit question)"""
        for _ in range(4):
            st = self.g.state
            if st.get('more'): self.key('space'); continue              # a page waiting for a key (six `has no food.` lines after a
                                                                        # rest, typed through g.type: the next T was taken for it, 2026-12-15)
            if st['ask'] or st['cast'] or st['mantra'] or st['verb']: self.key('esc')
            else: return

    # ---- people ---------------------------------------------------------------------------------
    def actor(self, aid):
        for a in self.g.actors():
            if a['id'] == aid: return a
        return None

    def approach(self, aid, r=3, tries=6):
        """walk until actor aid stands within r tiles (they may walk away meanwhile); returns its offset. A try counts
        when the walk went nowhere (then a turn passes): each fight or fetch ends a walk, and foes walked past end one
        at every step; six of them used the tries up in sight of SE's Inara and MD's Jean (2026-12-22 and -23)"""
        for _ in range(tries * 6):
            a = self.actor(aid)
            if not a: return None
            x, y = self.nav.pos(); d = (a['x'] - x, a['y'] - y)
            if max(abs(d[0]), abs(d[1])) <= r: return d
            try: self.walk(a['x'], a['y'], near=r, max_steps=400)          # fights whatever attacks on the way
            except NavError as e:
                from nav import DIRV
                sx, sy = self.nav.pos(); seen = {(sx, sy)}; q = [(sx, sy)]; S = self.nav.span
                for cx, cy in q:
                    if len(q) > 3000: break
                    for ddx, ddy in DIRV.values():
                        n = ((cx + ddx) % S, (cy + ddy) % S)
                        if n not in seen and self.nav.cost(*n) is not None and self.nav.step_ok(cx, cy, *n): seen.add(n); q.append(n)
                ring = {(sx + ddx, sy + ddy): (self.nav.cost(sx + ddx, sy + ddy) is not None, (sx + ddx, sy + ddy) in self.nav.moving)
                        for ddx in (-1, 0, 1) for ddy in (-1, 0, 1) if ddx or ddy}
                self.log('  approach %d: %s; %d tiles reachable; around us (open, moving) %s; they at %s' % (aid, e, len(seen), ring, (a['x'], a['y'])))
                return None
            if self.nav.pos() != (x, y): continue
            tries -= 1
            if tries <= 0: break
            self.key('space', 'wait for a way to %d' % aid)
        a = self.actor(aid)
        x, y = self.nav.pos()
        hs = [(h['id'], h['x'], h['y'], h['hp'], self.g.state['k'] - getattr(self, 'unhurt', {}).get(h['id'], -999), self.approach_path(h) is not None)
              for h in self.g.actors() if h['id'] != 1 and h.get('hostile') and h['hp'] > 0 and max(abs(h['x'] - x), abs(h['y'] - y)) <= 8]
        self.log('  approach %d: still at %s, they at %s; foes %s; hostiles (id x y hp keys-since-unhurt path) %s' % (aid, (x, y), a and (a['x'], a['y']),
                 [(f['id'], f['x'], f['y'], f['hp']) for f in self.foes()], hs))
        return None

    def say(self, word):
        """answer the open conversation prompt: one key at a y/n prompt, digits at a number prompt"""
        st = self.g.state
        if st.get('askc'):
            c = word[:1].lower() if word[:1].lower() in st['askc'].lower() else ('n' if 'n' in st['askc'].lower() else st['askc'][0].lower())
            return self.g.char(c)
        if st.get('num') and not word.isdigit():
            conv = st.get('conv', '')
            if 'which of you' in conv.lower():                 # a shop: each member in turn, then nobody
                q = conv.rstrip()[-40:]; n = self.numtry.get(q, 0) + 1; self.numtry[q] = n
                word = str(n) if n <= len(st.get('party', [])) else '0'
            else: word = '0'
        return self.g.type(word)

    def answer(self, aid, conv):
        """if the text ends with a question the script itself answers, its first keyword"""
        tail = conv.rstrip(' |\n')                         # (U6 ends with a blank row before "you say:": "||")
        if tail.endswith(':'):                                 # SE's waking questions end "(page N):" (convkw's jump sections)
            norm = lambda t: re.sub(r'[^a-z0-9]', '', t.lower())
            nt = norm(tail[-300:])
            for q, kws in sections(self.ref, aid):
                nq = norm(q)
                if len(nq) > 12 and nt.endswith(nq[-40:]) and kws: return kws[0]
            return None
        if not tail.endswith(('?', '?"')): return None
        if re.search(r"(thy|your) name\?\"?$", tail, re.I): return 'Avatar'          # a child who won't talk to strangers
        for q, kws in sections(self.ref, aid):
            qq = q.strip().strip('"').strip()
            if len(qq) > 12 and qq[-30:] in tail and kws: return kws[0]
        return None

    def talk_at(self, x, y, tid, words=None, name='', yes=False):
        """T)alk to a statue or shrine object at (x,y) whose script is tid (no actor behind it, usecode_use.md)"""
        self.walk(x, y, adj=True); px, py = self.nav.pos()
        st = self.key('t', 'talk')
        for _ in range(abs(x - px)): self.key('right' if x > px else 'left')
        for _ in range(abs(y - py)): self.key('down' if y > py else 'up')
        st = self.key('ret', 'talk %d' % tid)
        if st['talk'] != tid: self.issue('talk', 'T)alk to %s at (%d,%d) gave talk=%s msg=%r' % (name, x, y, st['talk'], st['msg'])); return None
        return self._converse(tid, st, words, name, yes)

    def talk_to(self, aid, words=None, name='', yes=False):
        """talk to actor aid and say each word (a callable word picks one from the transcript so far, None
        ends); returns [(word, reply)] or None if not reached. A y/n prompt pending before a word is
        answered n (yes=True: y)"""
        d = self.approach(aid)
        if not d: self.log('  could not reach %d %s' % (aid, name)); return None
        a = self.actor(aid); x, y = self.nav.pos()                 # T)alk-: walk the crosshair onto them, Enter
        if a: d = (a['x'] - x, a['y'] - y)
        st = self.key('t', 'talk')
        if st['verb'] != 'T': self.issue('talk', 'T did not arm Talk- (verb=%r)' % st['verb'])
        for _ in range(abs(d[0])): self.key('right' if d[0] > 0 else 'left')
        for _ in range(abs(d[1])): self.key('down' if d[1] > 0 else 'up')
        st = self.key('ret', 'talk %d' % aid)
        if st['talk'] != aid:
            a = self.actor(aid)
            if not (a and a.get('wt') == 0x91 and 'No response' in st['msg']):                  # a sleeper doesn't answer (usecode_use.md)
                self.issue('talk', 'T)alk to %d %s (%s) gave talk=%s msg=%r' % (aid, name, d, st['talk'], st['msg']))
            return None
        return self._converse(aid, st, words, name, yes)

    def _converse(self, aid, st, words, name, yes):
        """the conversation once it has begun: the script's questions, each word, the y/n prompts after"""
        out = [('', st['conv'])]; self.numtry = {}
        for _ in range(6):                                      # the script poses questions first
            ans = self.answer(aid, st['conv'])
            if not ans or not st['ask']: break
            st = self.say(ans); self.check('answer %r to %d' % (ans, aid)); out.append((ans, st['conv']))
        for w in (words or []):
            if not self.g.state['ask']: break
            if callable(w):                                        # a word chosen from what was said so far
                w = w(self.g.state['conv'])
                if w is None: break
            for _ in range(16):                                    # a y/n or number prompt is pending (a shop: each member, then 0)
                if not (self.g.state['ask'] and (self.g.state.get('askc') or self.g.state.get('num'))): break
                if self.g.state.get('num') and w.isdigit(): break             # the planned answer to this prompt
                if self.g.state.get('askc') and len(w) == 1 and w in self.g.state['askc'].lower(): break
                a = 'y' if yes and self.g.state.get('askc') else 'n'
                st = self.say(a); out.append((a + '/#', st['conv']))
            if not self.g.state['ask']: break
            st = self.say(w) if (self.g.state.get('askc') and len(w) == 1) else self.g.type(w)
            self.check('say %r to %d' % (w, aid))
            reply = st['conv']
            echo = ('you say:' if 'you say:' in reply else 'You say:') + w    # U6 echoes "you say:", SE "You say:" (both as DOS)
            if echo not in reply: self.issue('talk', '%d %s: no reply to %r' % (aid, name, w), shot=False)
            elif not reply.split(echo, 1)[1].strip(): self.issue('talk', '%d %s: empty reply to %r' % (aid, name, w), shot=False)
            out.append((w, reply))
        yn, prev = ('y' if yes else 'n'), None                # a y/n after bye: 'n' (no purchases) or 'y', the other key if it asks again
        for _ in range(16):
            if not self.g.state['ask']: break
            tail = self.g.state['conv'].rstrip()[-60:]
            if self.g.state.get('askc') and tail == prev: yn = 'n' if yn == 'y' else 'y'
            prev = tail if self.g.state.get('askc') else None
            st = self.say(yn if self.g.state.get('askc') else 'bye'); out.append(('bye/' + yn, st['conv']))
        if self.g.state['ask']:
            self.issue('talk', '%d %s: still asking after bye' % (aid, name)); self.key('esc')
        self.idle()
        self.transcripts.setdefault(aid, []).append(out)
        return out

    def sweep(self, box, kw, done=None, party=()):
        """talk to every actor standing in box=(x0,y0,x1,y1) on this level, all their keywords"""
        done = set() if done is None else done
        for rnd in range(3):                                   # people walk in and out of the box
            todo = [a for a in self.g.actors() if box[0] <= a['x'] <= box[2] and box[1] <= a['y'] <= box[3]
                    and a['id'] not in done and a['id'] != 1 and a['id'] in kw and not a['hostile']
                    and a['id'] not in party]
            if not todo: break
            x, y = self.nav.pos()
            todo.sort(key=lambda a: abs(a['x'] - x) + abs(a['y'] - y))
            for a in todo:
                name, words = kw[a['id']]
                self.log('talk %d %s (%d words)' % (a['id'], name, len(words)))
                out = self.talk_to(a['id'], [w for w in words if w not in SKIP_WORDS and len(w) > 1], name)   # y/n are answers, not topics
                if out is not None: done.add(a['id'])
        return done

    # ---- combat ------------------------------------------------------------------------------
    def long_way(self, f):
        """a foe no walk reaches, or only one of over 12 steps ([] = beside it)"""
        q = self.approach_path(f); return q is None or len(q) > 12

    def foes_why(self):
        """(dev) every hostile within 8 tiles: id, x, y, hp, keys since marked unhurt, shunned, path to it"""
        x, y = self.nav.pos(); shun = getattr(self, 'shun', None)
        return [(h['id'], h['x'], h['y'], h['hp'], self.g.state['k'] - getattr(self, 'unhurt', {}).get(h['id'], -999), bool(shun and shun(h)), self.approach_path(h) is not None)
                for h in self.g.actors() if h['id'] != 1 and h.get('hostile') and h['hp'] > 0 and max(abs(h['x'] - x), abs(h['y'] - y)) <= 8]

    def foes(self):
        """hostile actors alive within 8 tiles that the party can walk up to, nearest first (a foe
        behind rock, or across water, is not a fight)"""
        x, y = self.nav.pos(); self.nav.ensure()
        shun = getattr(self, 'shun', None)                             # a foe no blow can hurt is walked around, not fought
        r = max(1, getattr(self, 'shoot_range', 1))                    # (a gun reaches over a cliff: MD's summit)
        d = lambda a: max(abs(a['x'] - x), abs(a['y'] - y))
        fs = [a for a in self.g.actors() if a['id'] != 1 and a.get('hostile') and a['hp'] > 0
              and d(a) <= 8 and not (shun and shun(a))
              and (d(a) <= r and not getattr(self, 'pass_adjacent', False)   # (walked past for a while; never one in reach, unless
                   or self.g.state['k'] - getattr(self, 'unhurt', {}).get(a['id'], -999) > 300)]   # pass_adjacent: MD's rockworms)
        fs = [a for a in fs if d(a) <= r or self.approach_path(a) is not None]
        return sorted(fs, key=lambda a: max(abs(a['x'] - x), abs(a['y'] - y)))

    def approach_path(self, f):
        self.nav.ensure(); x, y = self.nav.pos()                       # (a death mid-turn wakes the party on another level)
        goal = {(f['x'] + ddx, f['y'] + ddy) for ddx in (-1, 0, 1) for ddy in (-1, 0, 1) if ddx or ddy}
        goal = {t for t in goal if self.nav.cost(t[0], t[1]) is not None or t == (x, y)}
        if (x, y) in goal: return []
        return self.nav.route(x, y, goal, limit=20000) if goal else None

    def fight(self, max_turns=150, loot=True):
        """combat mode on; A)ttack the nearest foe when adjacent, else step toward it; until no foes are
        near, then loot the fallen. Issues: a fight where no foe loses hp for 40 turns, a party member
        dying, game over."""
        loot = loot and getattr(self, 'loot_ok', True)                 # the quest's chapters carry no spoils (bot_walkthrough.md)
        before = {o['i'] for o in self.g.objects()[0]} if loot else None
        if not self.g.state['combat']: self.key('b', 'combat on')
        stale = turns = misses = gone0 = 0; seen = {}; msgs = []; hp0 = {p['id']: p['hp'] for p in self.g.state['party']}
        self._heal_next = 0
        L0 = self.g.state['L']
        self.log('  fight at (%d,%d) L%d: %s' % (self.g.state['X'], self.g.state['Y'], self.g.state['L'],
                 ', '.join('#%d tile %d hp %d/%d' % (a['id'], a['tile'], a['hp'], a['max']) for a in self.foes())))
        while turns < max_turns:
            st = self.g.state
            if st['over']: self.issue('combat', 'game over in a fight'); return False
            if st['L'] != L0:                                          # the Avatar fell and woke elsewhere (SE: Intanya's hut, the
                self.log('  the party is on L%d now: the fight is over' % st['L']); break   # A1200 at Darden's, 2026-12-21)
            if not st['combat'] and not st['veh']: self.key('b', 'combat on')   # the recall ends combat mode, and followers stand aside without it
            fs = self.foes()
            if not fs:
                if not turns:                                          # (why a fight found no foe: who stands near)
                    x, y = self.nav.pos()
                    self.log('  no foe: near %s at %s' % ([(a['id'], a['x'], a['y'], a['hp'], a.get('hostile')) for a in self.g.actors()
                                                           if a['id'] != 1 and max(abs(a['x'] - x), abs(a['y'] - y)) <= 8], (x, y)))
                break
            total = sum(a['hp'] for a in fs)                    # hp of the foes in reach
            prev = sum(seen.get(a['id'], a['hp']) for a in fs)
            gone = len(set(seen) - {a['id'] for a in fs})                 # foes that left the fight (killed): progress too, when
            stale = stale + 1 if total >= prev and gone <= gone0 else 0     # fresh ones keep coming (an egg field's hatchlings)
            gone0 = gone
            for a in fs: seen[a['id']] = a['hp']
            ssl = getattr(self, 'stale_shot_limit', None)                 # (MD) foes the party can only shoot at, none on foot (behind
            if stale >= getattr(self, 'stale_limit', 40) or ssl and stale >= ssl and all(self.long_way(a) for a in fs):   # rock,
                                                                           # or a long way round it: the rounds strike the rock; the
                                                                           # Amiga runs' mine, 2026-12-22 and -23)
                who = ', '.join('%d@%d,%d hp%d' % (a['id'], a['x'], a['y'], a['hp']) for a in fs[:4])
                if misses >= 20: self.log('  the Avatar missed %d times running (%s): too nimble for him (combat.md §2), moving on' % (misses, who))
                elif all(a['max'] and a['hp'] * 3 <= a['max'] for a in fs): self.log('  the foes left are badly hurt and keep away (%s): fleeing, moving on' % who)
                elif getattr(self, 'mark_stale', False):                 # (SE) walked past for a while, not fought over and over
                    self.log('  no foe hurt in %d turns (%s): walking past them' % (stale, who))
                    if not hasattr(self, 'unhurt'): self.unhurt = {}
                    self.unhurt.update({a['id']: self.g.state['k'] for a in fs})
                else: self.issue('combat', 'no foe hurt in %d turns (%s)' % (stale, who))
                break
            f = fs[0]
            if getattr(self, 'guard_weak', False):                         # (MD) the foe at a failing companion's heels first: Sherman
                hs = {m['id']: m['hp'] / m['max'] for m in st['party'] if m['id'] != 1 and m['max'] and 0 < m['hp'] < m['max'] * 0.7}   # fought
                for i in sorted(hs, key=hs.get):                           # five cave worms alone, 130 hit points down to none, the
                    w = self.actor(i)                                      # others unhurt beside him (2026-12-23)
                    near = w and [a for a in fs if max(abs(a['x'] - w['x']), abs(a['y'] - w['y'])) <= 2
                                  and max(abs(a['x'] - st['X']), abs(a['y'] - st['Y'])) <= 5]   # (not chased into a nest)
                    if near: f = min(near, key=lambda a: a['hp']); break
            x, y = self.nav.pos(); dx, dy = f['x'] - x, f['y'] - y
            if not getattr(self, 'tough', False) and turns >= getattr(self, '_heal_next', 0) and any(m['max'] and 0 < m['hp'] < m['max'] * 0.4 for m in st['party']) and self.heal_up(0.4, tries=2):   # mend mid-fight (tough: no one is hurt, and heal_up is a stub)
                self._heal_next = turns + 1 + getattr(self, 'heal_gap', 0)   # (SE: blows between two heals: 22 turns of them lost to four
                turns += 1; continue                                    # drones with the Avatar whole and his axe idle, 2026-12-23)
            if max(abs(dx), abs(dy)) <= 5 and self.attack_cast(f):          # a spell first while the mana and reagents last
                turns += 1; continue
            if max(abs(dx), abs(dy)) <= getattr(self, 'shoot_range', 1):   # (a bot with guns, MD's, shoots from where it stands)
                self.key('a', 'attack')
                if self.g.state['verb'] != 'A': self.issue('combat', 'A did not arm Attack- (verb=%r)' % self.g.state['verb']); break
                st = self.aim_fire(dx, dy, 'attack %d' % f['id'])
                misses = misses + 1 if 'Missed' in st['msg'] else 0
                if 'not' in st['msg'].lower() and 'implemented' in st['msg'].lower(): self.issue('combat', 'attack: %r' % st['msg'])
                if 'Out of ammunition' in st['msg'] and getattr(self, 'out_of_ammo', None): self.out_of_ammo()   # (MD) rounds from the others, else a blade
            else:
                path = self.approach_path(f)
                step = (path[0][0] - x, path[0][1] - y) if path else None
                if step in VDIR: self.key(VDIR[step], 'close in')
                else: self.key('space', 'pass')
            turns += 1
            m = self.g.state['msg'].strip()
            if m and (not msgs or msgs[-1] != m): msgs.append(m)
        if msgs: self.log('  combat log: ' + ' | '.join(msgs)[:1500])
        if self.g.state['combat']: self.key('b', 'combat off')
        self.log('  fight over after %d turns: party %s' % (turns, ' '.join('%d:%d/%d' % (p['id'], p['hp'], p['max']) for p in self.g.state['party'])))
        if loot:
            if self.foes(): self.log('  no loot: foes still near')
            else: self.loot(before)
        return True

    ATTACK = ((34, 'pf', 3, (72, 65)), (17, 'oj', 2, (72, 65)))         # Fireball, Magic Arrow: number, words, mana, reagents (magic_skills.md §5)

    def attack_cast(self, f):
        """C)ast the strongest attack spell the Avatar knows, has the mana and his own reagents for, at foe f; True if cast"""
        st = self.g.state
        if st['party'][0]['id'] != 1 or getattr(self, 'solo', False) or not st.get('book'): return False   # (another played alone: the list
                                                                                                        # still leads with the Avatar)
        known = {int(x) for x in str(st.get('sk', '')).split(',') if x.strip().isdigit()}
        mine = {}
        for r in self.g.objects()[1]:
            if r.get('own', 1) == 1: mine[r['obj']] = mine.get(r['obj'], 0) + (r['qty'] or 1)
        for num, words, mana, rg in self.ATTACK:
            if num in known and st['party'][0]['mp'] >= mana and all(mine.get(o, 0) for o in rg) and st['party'][0]['lvl'] >= num // 16 + 1:
                st = self.cast_open()
                if not st['cast']: self.idle(); return False
                self.g.type(words); st = self.aim_at(f['id'], 'cast at %d' % f['id']); self.idle()
                return True
        return False

    HOLDERS = (98, 168, 211, 339, 340, 341, 347, 350, 354, 369, 372)   # searchable remains and chests (usecode_use.md)

    def clear_chests(self):
        """G)et the chests this party looted that lie beside it (a chest blocks the way, and a slain
        creature's chest can land in a narrow pass); True if one was taken"""
        objs, _ = self.g.objects(); x, y = self.nav.pos(); took = False
        for o in objs:
            if o['obj'] != 98 or o['i'] not in self.looted or abs(o['x'] - x) + abs(o['y'] - y) != 1: continue
            st = self.act('g', VDIR[(o['x'] - x, o['y'] - y)], 'get the chest')
            self.log('  a looted chest in the way at (%d,%d): %r' % (o['x'], o['y'], st['msg']))
            took = took or got(st['msg'])
        if took: self.nav.refresh()
        return took

    KEEP = (88, 77, 275, 90, 128, 129, 133)                             # gold, gems, potions, torches, food
    SELLS = ('sword', 'chain mail', 'iron helm', 'leather armor', 'leather armour', 'plate mail')   # what Max buys

    def wanted(self, o):
        n = o['name'].lower()
        for a in ('the ', 'a ', 'an '):
            if n.startswith(a): n = n[len(a):]
        return o['obj'] in self.KEEP or n in self.SELLS

    def loot(self, before, r=10, tries=24):
        """after a fight: U)se the new bodies and chests (searching spills what they hold, eggs.md §3c)
        and G)et what lies on top of the new things, until nothing new is left to take; returns the
        gold gained"""
        g0 = self.g.state.get('gold', 0); used = set(); skip = set(); took = []
        for _ in range(tries):
            objs, _ = self.g.objects(); x, y = self.nav.pos()
            new = [o for o in objs if o['i'] not in before and o['i'] not in skip
                   and abs(o['x'] - x) <= r and abs(o['y'] - y) <= r]
            tops = {}                                         # each tile's topmost new thing (the highest index)
            for o in new:
                if o['obj'] in (338, 337, 134) or (o['obj'] >= 342 and o['obj'] not in self.HOLDERS): continue   # blood, a trap, a carcass, a beast's own remains
                k = (o['x'], o['y'])
                if k not in tops or o['i'] > tops[k]['i']: tops[k] = o
            todo = [o for o in tops.values() if o['obj'] not in self.HOLDERS or o['i'] not in used]
            if not todo:
                if not took and not used: self.log('  loot: nothing new (%d new; near: %s)' % (len(new), ' '.join('%d:%d@%d,%d' % (o['i'], o['obj'], o['x'], o['y']) for o in objs if abs(o['x'] - x) <= 3 and abs(o['y'] - y) <= 3)))
                break
            o = min(todo, key=lambda o: abs(o['x'] - x) + abs(o['y'] - y))
            if abs(o['x'] - x) + abs(o['y'] - y) != 1:                   # within r tiles: a short search tells (a full one takes 30 s)
                self.nav.refresh_if_stale(); S = self.nav.span
                adj = {((o['x'] + dx) % S, (o['y'] + dy) % S) for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))}
                if self.nav.route(x, y, {t for t in adj if self.nav.cost(*t) is not None}, limit=20000) is None:
                    self.log('  loot at (%d,%d): out of reach' % (o['x'], o['y'])); skip.add(o['i']); continue
            try:
                if abs(o['x'] - x) + abs(o['y'] - y) != 1: self.nav.goto(o['x'], o['y'], adj=True); x, y = self.nav.pos()
            except Exception as e: self.log('  loot at (%d,%d): %s' % (o['x'], o['y'], e)); skip.add(o['i']); continue
            if abs(o['x'] - x) + abs(o['y'] - y) != 1: skip.add(o['i']); continue
            d = VDIR[(o['x'] - x, o['y'] - y)]
            if o['obj'] in self.HOLDERS:
                used.add(o['i']); self.looted.add(o['i']); st = self.act('u', d, 'search %d' % o['obj']) if o['obj'] in (98, 192, 186) else (self.key('l'), self.at(d, 'search %d' % o['obj']))[1]
                if 'nothing' in st['msg'].lower(): skip.add(o['i'])
            elif not self.wanted(o):                          # not worth its weight: leave it, and what lies under it
                skip.add(o['i'])
            else:
                st = self.act('g', d, 'get %d' % o['obj'])
                if got(st['msg']): took.append(st['msg'].split('Get-', 1)[1].split('\n')[0].strip(' .'))
                else: skip.add(o['i']); self.log('  get %s: %r' % (o['name'], st['msg']))
        gained = self.g.state.get('gold', 0) - g0
        if took: self.log('  looted: %s (gold %+d)' % (', '.join(took)[:400], gained))
        return gained

    def heal_up(self, frac=0.6, tries=8):
        """C)ast Heal on the most wounded while a member is below frac of max HP (magic_skills.md §6a);
        stops when a cast does not succeed (mana, reagents)"""
        n = 0
        for _ in range(tries):
            hurt = [m for m in self.g.state['party'] if m['max'] and 0 < m['hp'] < m['max'] * frac and self.in_view(m['id'])]
            if not hurt: break
            mp = self.g.state['party'][0].get('mp', 0)
            if mp <= getattr(self, '_heal_dry', -1): break                # too few magic points last time, and no more since
            self._heal_dry = -1
            worst = min(hurt, key=lambda m: m['hp'] / m['max'])['id']
            st = self.cast_open()
            if not st['cast']: self.idle(); break
            st = self.g.type('im'); self.check('cast heal')
            st = self.aim_at(worst, 'heal') if st.get('verb') else st
            if 'success' not in st['msg'].lower():
                self.log('  heal: %r' % st['msg']); self.idle()
                if 'Not enough magic' in st['msg']: self._heal_dry = mp
                break
            n += 1
        if n: self.log('  healed x%d: party %s' % (n, ' '.join('%d:%d/%d' % (m['id'], m['hp'], m['max']) for m in self.g.state['party'])))
        return n

    def cast_open(self):
        """C)ast; a death or a load leaves the book in the pack (combat.md §3d): ready it again (on_no_book) and retry"""
        st = self.key('c', 'cast')
        if not st['cast'] and 'No spellbook' in st['msg'] and getattr(self, 'on_no_book', None):
            self.idle(); self.on_no_book(); st = self.key('c', 'cast')
        return st

    FOOD = (128, 129, 130, 131, 132, 133)                               # bread, meat, rolls, cake, cheese, ham (eaten in camp, rest.md §7)

    def create_food(self):
        """C)ast Create Food when the pack can't feed everyone in camp (only the fed heal) and the Avatar can spare
        the reagents (garlic, ginseng, mandrake; ginseng is kept for Heal): the message"""
        food = sum(r['qty'] or 1 for r in self.g.objects()[1] if r['obj'] in self.FOOD)
        gin = sum(r['qty'] or 1 for r in self.g.objects()[1] if r['obj'] == 68 and r.get('own', 1) == 1)
        if food >= len(self.g.state['party']) or gin < 4: return None
        st = self.cast_open()
        if not st['cast']: self.idle(); return None
        st = self.g.type('imy'); self.check('cast create food'); self.idle()
        self.log('  create food: %r' % st['msg'][-60:])
        return st['msg']

    def poisoned(self):
        return [m['id'] for m in self.g.state['party'] if m.get('psn') and m['hp'] > 0]

    def cure_up(self):
        """each poisoned member drinks a red potion (a cure, usecode_use.md) while the pack holds one,
        else the Avatar casts Dispel Magic on them (garlic + ginseng, magic_skills.md §5b); returns the
        members still poisoned"""
        for i in self.poisoned():
            idx = [m['id'] for m in self.g.state['party']].index(i)
            st = self.use_pack(275, 'red')
            if st is not None:
                if 'On whom' not in st['msg']: self.log('  red potion: %r' % st['msg']); self.idle(); continue
                st = self.key(str(idx + 1), 'potion on %d' % i)
                self.log('  red potion on %d: %r' % (i, st['msg'][-40:]))
                if i in self.poisoned(): self.issue('cure', 'a red potion left %d poisoned (%r)' % (i, st['msg'][-60:]))
            elif not self.dispel(i): break
        return self.poisoned()

    def dispel(self, i):
        """C)ast Dispel Magic on member i, the crosshair on them (magic_skills.md §6a); True if they are cured"""
        a = self.actor(i) if i != 1 else None; x, y = self.nav.pos()
        if i != 1 and not a: return False
        if a and (max(abs(a['x'] - x), abs(a['y'] - y)) > 5 or (a['x'], a['y']) == (x, y)): return False   # on his tile the crosshair finds the Avatar
        st = self.cast_open()
        if not st['cast']: self.idle(); return False
        st = self.g.type('ajo'); self.check('cast dispel magic')
        if not st.get('verb'): self.log('  dispel magic: %r' % st['msg']); self.idle(); return False
        st = self.aim_at(i, 'dispel on %d' % i)
        if st['verb'] == 'C': self.issue('cure', 'Cast Dispel Magic still armed after aiming (%r)' % st['msg']); self.idle()
        ok = i not in self.poisoned()
        self.log('  dispel magic on %d: %r%s' % (i, st['msg'][-50:], '' if ok else ' (still poisoned)'))
        if 'success' in st['msg'].lower() and not ok: self.issue('cure', 'Dispel Magic succeeded but %d is still poisoned' % i)
        return ok

    def open_spot(self, r=8):
        """the nearest reachable tile within r whose 3x3 block is all passable, or None"""
        self.nav.refresh(); x, y = self.nav.pos(); S = self.nav.span
        cand = sorted(((x + dx) % S, (y + dy) % S) for dx in range(-r, r + 1) for dy in range(-r, r + 1))
        cand.sort(key=lambda t: abs(t[0] - x) + abs(t[1] - y))
        for cx, cy in cand:
            if all(self.nav.cost((cx + a) % S, (cy + b) % S) is not None for a in (-1, 0, 1) for b in (-1, 0, 1)) \
               and self.nav.route(x, y, {(cx, cy)}, limit=5000) is not None:
                return cx, cy
        return None

    def rest_if_hurt(self, frac=0.5, hours=8):
        """R)est when a member is below frac of max HP (wilderness / dungeon, no foes near): the
        hours and no guard; returns the message after the camp, or None if nobody needed it"""
        st = self.g.state
        hurt = [m for m in st['party'] if m['max'] and m['hp'] < m['max'] * frac]
        if not hurt or st['foes']: return None
        if st['combat']: st = self.key('b', 'combat off')                 # (SE: a foe's blow forces it on, se_combat.md §3c; rest refuses it)
        self.create_food(); st = self.g.state
        hp0 = {m['id']: m['hp'] for m in st['party']}; st0 = st
        st = self.key('r', 'rest')
        if 'room' in st['msg'].lower():                                  # the camp needs the 3x3 around the Avatar open
            self.idle(); spot = self.open_spot()
            if spot:
                try: self.nav.goto(*spot, max_steps=200)
                except NavError as e: self.log('  to an open spot %s: %s' % (spot, e))
                st = self.key('r', 'rest')
        if st.get('rest') != 1 and 'Rest until' in st['msg']:           # SE: one question, to sunrise or sunset (se_rest.md §2)
            st = self.g.type('y', enter=False); hours = 0
        elif st.get('rest') != 1:
            self.log('  rest refused: %r' % st['msg']); self.idle(); return st['msg']
        else: st = self.g.type(str(hours), enter=False)                 # one key, no Enter: Enter at "Who will guard?" names the Avatar
        if st.get('rest') == 2:                                          # a guard: unguarded sleepers are slain in their sleep (rest.md §4b)
            alive = [i for i, m in enumerate(st['party']) if m['id'] != 1 and m['hp'] > 0 and i + 1 < len(st['party'])]   # a digit up to the size less one (rest.md §7)
            g_ = max(alive, key=lambda i: st['party'][i]['hp']) + 1 if alive else 0
            st = self.g.type(str(g_), enter=False)
        self.rest_out()
        hp1 = {m['id']: m['hp'] for m in self.g.state['party']}
        if (self.g.state['X'], self.g.state['Y']) == (307, 352) and (st0['X'], st0['Y']) != (307, 352):
            self.issue('death', 'the Avatar died in the camp at (%d,%d): %r' % (st0['X'], st0['Y'], self.g.state['msg'][:100]))
        self.log('  rested %dh: %s -> %s (%s)' % (hours, hp0, hp1, self.g.state['msg'][:120]))
        risen = [i for i in hp1 if hp0.get(i) == 0 and hp1[i] > 0]
        if risen: self.issue('rest', 'dead members %s rose by resting' % risen)
        return self.g.state['msg']

    DREAM = {6: 'b', 8: 's'}    # SE's dream: the bear (B, J or M, then Enter; se_rest.md §6); MD's: the sword (B, H or S, one key; md_rest.md §8)

    def rest_out(self):
        """the camp runs on its own: wait it out; a member's dream (SE, MD) holds the night for its answer (its pages go
        by in key(): cwait), answered for strength"""
        for _ in range(400):
            st = self.g.state
            if st.get('mantra') in self.DREAM:
                self.log('  dream (%d): %s' % (st['mantra'], st['msg'][-60:].replace('\n', '|')))
                if st['mantra'] == 6: self.g.type(self.DREAM[6])
                else: self.key(self.DREAM[8], 'the dream')
                continue
            if not st['busy']: break
            self.key('space', 'resting')
        return self.g.state

    def walk(self, tx, ty, **kw):
        """nav.goto, stopping to fight whenever foes come near; returns the final state"""
        ignore = 0; lv = self.g.state['L']                     # foes in view that cannot be reached
        stop = getattr(self, 'walk_stop', None)                # a game's own reason to break off and go on (MD: night falls, camp)
        broke = []
        prot = getattr(self, 'protect_fn', None); tried = set(); waits = [0]       # a game's people to keep alive (MD: Nathaniel, Legrande): foes near them are fought
        guard = lambda s: bool(prot and s['foes'] and tuple(sorted(a['id'] for a in self.foes())) not in tried and prot())
        def stopped(s):
            if stop is not None and stop(s): broke.append(1); return True
            return False
        for _ in range(30):
            if self.g.state['L'] != lv: return self.g.state          # the walk took us to another level (a heal or a fight there after a cave
                                                                    # mouth walked on with the surface's goal on level 2, 2026-12-15)
            hit = lambda s: s['foes'] or ' hits ' in s['msg'] or ' kills ' in s['msg'] or 'freezing!' in s['msg']   # a foe out of view can still strike the rear; MD's night cold
            sneak = getattr(self, 'sneak', False)
            near = (lambda: [i for i in self.near_death() if i == 1]) if sneak else self.near_death   # sneaking: only the Avatar's own danger stops the walk
            if getattr(self, 'brave', False): near = lambda: [i for i in self.near_death() if i == 1]   # the last fight: only the Avatar's own danger stops the walk; the party fights on
            if getattr(self, 'tough', False): near = lambda: []           # BOTTOUGH.TXT: no member can be hurt, so none is in danger
            if getattr(self, 'flee', False): near = lambda: []             # getting out (up a ladder): wounds don't stop it
            blocker = lambda bx, by: not sneak and any(a.get('hostile') and a['hp'] > 0 and (a['x'], a['y']) == (bx, by) for a in self.g.actors())
            beside = lambda s: bool(ignore and s['foes'] and not sneak) and any(a['id'] != 1 and a.get('hostile') and a['hp'] > 0 and not (getattr(self, 'shun', None) and self.shun(a)) and max(abs(a['x'] - s['X']), abs(a['y'] - s['Y'])) <= 1 for a in self.g.actors())   # one walked past comes up beside
            try: st = self.nav.goto(tx, ty, on_step=lambda s: stopped(s) or (s['foes'] > ignore and not sneak) or guard(s) or (hit(s) and near()) or beside(s), on_block=blocker, **kw)
            except NavError:
                if getattr(self, 'remap', False) and not waits[1:]:     # SE's and MD's: a map dumped before a door or gate changed (Yunapotli's
                    waits.append(1); self.log('  no route to (%d,%d): the map again' % (tx, ty))   # doors, the Elysium gate,
                    self.nav.refresh(); continue                         # 2026-12-19): taken again once (U6's walks keep theirs, as the baseline)
                x0, y0 = self.nav.pos()                                  # boxed in by foes (a sneaking walk keeps their tiles shut): fight
                box = [a for a in self.foes() if max(abs(a['x'] - x0), abs(a['y'] - y0)) <= 2]   # those beside us, once a group
                bs = tuple(sorted(a['id'] for a in box))
                if box and ('box',) + bs not in tried:
                    tried.add(('box',) + bs); self.log('  boxed in at %s: fighting %s' % ((x0, y0), [(a['id'], a['x'], a['y']) for a in box]))
                    self.fight(); self.heal_up(); continue
                near2 = [a for a in self.g.actors() if a['id'] != 1 and a.get('hostile') and a['hp'] > 0 and max(abs(a['x'] - x0), abs(a['y'] - y0)) <= 2
                         and not (getattr(self, 'shun', None) and self.shun(a))]   # (a shunned one is not waited out: MD's cacti only creep closer)
                if near2 and waits[0] < 20:                              # still boxed in (nimble foes, missed; now walked past): they move about, so
                    waits[0] += 1; self.key('space', 'wait for a way'); continue   # a turn at a time until a way opens
                if not self.clear_chests(): raise
                continue
            if os.environ.get('BOT_WALKDBG'): self.log('  walk loop: at %s to (%d,%d) foes %d ignore %d broke %s msg %r' % (self.nav.pos(), tx, ty, self.g.state['foes'], ignore, broke, self.g.state['msg'][-60:]))
            if broke: broke.clear(); continue                            # (the game saw to it: walk on)
            shun = getattr(self, 'shun', None)                           # only shunned foes about (MD's slow cacti): walk on, away
            only_shunned = shun and not any(a['id'] != 1 and a.get('hostile') and a['hp'] > 0 and not shun(a) for a in self.g.actors())
            if hit(self.g.state) and near() and not only_shunned and not getattr(self, 'fall_free', False):   # under fire: heal and go on, or give up the walk
                if sneak and getattr(self, 'veil', None): self.veil()          # (U6: unseen no more, so Mass Invisibility again first)
                if not self.heal_up(): raise Danger('members %s near death, foes %d in view, no heal' % (near(), self.g.state['foes']))
                continue
            g = guard(self.g.state)                                      # (the people to keep alive outrank sneaking)
            if self.g.state['foes'] > ignore and getattr(self, 'sneak', False) and not g:   # unseen (the invisibility ring): walk on, never strike
                ignore = self.g.state['foes']; continue
            if (not getattr(self, 'sneak', False) or g) and (self.g.state['foes'] > ignore or g or (self.g.state['foes'] and any(max(abs(a['x'] - self.nav.pos()[0]), abs(a['y'] - self.nav.pos()[1])) <= 1 for a in self.foes()))):
                fs = self.foes(); sig = sorted((a['id'], a['hp']) for a in fs)
                if g: self.log('  guarding: foes %s' % [(a['id'], a['x'], a['y'], a['hp']) for a in fs])
                tried.add(tuple(sorted(a['id'] for a in fs)))
                if fs:
                    self.fight(); self.heal_up(); self.cure_up(); self.rest_if_hurt()
                    after = sorted((a['id'], a['hp']) for a in self.foes())
                    ignore = self.g.state['foes'] if after and after == sig else 0   # a fight that changed nothing: walk on past them
                    if getattr(self, 'pass_unhurt', False) and not after and all(a['hp'] >= h for i, h in sig for a in self.g.actors() if a['id'] == i):
                        self.unhurt.update({i: self.g.state['k'] for i, _ in sig}); ignore = self.g.state['foes']   # gone out of reach unhurt (a swimmer): walked past from now on
                else:
                    ignore = self.g.state['foes']
                    if os.environ.get('BOT_WALKDBG'): self.log('  walk: foes left be: %s' % self.foes_why())
                if self.g.state['L'] != lv: return self.g.state     # the walk took us to another level
                continue
            if self.g.state['foes'] < ignore: ignore = self.g.state['foes']
            if shun and only_shunned and self.nav.pos() != (tx, ty) and max(abs(self.nav.pos()[0] - tx), abs(self.nav.pos()[1] - ty)) > (1 if kw.get('adj') else kw.get('near', 0)):
                ignore = max(ignore, self.g.state['foes']); continue          # stopped by a shunned one coming into view: on
            return st
        return self.g.state

    def display_pick(self, row):
        """the crosshair in the inventory display onto a carried thing (an @I row, loose in its holder's pack) and
        Enter, as DOS picks one (equipment.md §5): Tab unless D)rop put it there already, + / - to the holder,
        the arrows a cell a step (past the last row the pack scrolls); the state after Enter, or None"""
        own = row.get('own', 1); shown = row.get('in', 0)        # the list it is in: the pack (0), or a container open in the display (SE)
        _, inv = self.g.objects()
        rows = sorted((r for r in inv if r.get('own', 1) == own and r.get('in', 0) == shown), key=lambda r: -r.get('seq', 0))
        k = next((i for i, r in enumerate(rows) if r.get('row') == row.get('row')), -1)
        if k < 0: self.log('  display_pick: %r not in its list (%d rows)' % (row.get('name'), len(rows))); return None
        st = self.g.state
        if not st.get('pf'): st = self.key('tab', 'the display')
        ids = [m['id'] for m in st['party']]
        if own not in ids: self.log('  display_pick: holder %d not in the party %s' % (own, ids)); return None
        for d in ('plus', 'minus'):                                    # one way to the list's end, then the other: in solo mode the
            for _ in range(len(ids)):                                    # display's order is not the roster's (the soloist takes slot 1;
                if st.get('sa') == own: break                            # MD's pod: + and - bounced between 1 and 5, 2026-12-15)
                sa0 = st.get('sa'); st = self.key(d, 'the holder')
                if st.get('sa') == sa0: break                            # (the list's end)
            if st.get('sa') == own: break
        if st.get('sa') != own or st.get('ic', 0) != shown:
            self.log('  display_pick: shows %s (ic %s, pf %s), wanted %d (ic %d)' % (st.get('sa'), st.get('ic'), st.get('pf'), own, shown))
            return None
        nr = st.get('ir', 3)
        for _ in range(80):
            col, vr = (st['pfx'] - 248) // 16, (st['pfy'] - 32) // 16
            tr, tc = k // 4 - st['ifst'] // 4, k % 4
            if not (0 <= col < 4 and 0 <= vr < nr): st = self.key('up' if vr >= nr else 'down' if vr < 0 else 'right' if col < 0 else 'left', 'into the pack')
            elif tr < 0 or vr > tr: st = self.key('up', 'to the cell')
            elif tr >= nr or vr < tr: st = self.key('down', 'to the cell')
            elif col < tc: st = self.key('right', 'to the cell')
            elif col > tc: st = self.key('left', 'to the cell')
            else: return self.key('ret', 'pick %s' % row.get('name', ''))
        self.issue('display', 'the crosshair never reached %r (k %d)' % (row.get('name'), k)); return None

    DOLL = ((0xc8, 0x10), (0xb0, 0x18), (0xe0, 0x18), (0xb0, 0x28), (0xe0, 0x28), (0xb0, 0x38), (0xe0, 0x38), (0xc8, 0x40))   # as DOS since 2026-12-29 (equipment.md §5)
    # the figure's places (@E slot order: head, neck, body, arm, arm2, hand, hand2, foot), SE's 8 px to the right

    MD_DOLL = ((208, 16), (184, 24), (232, 24), (184, 40), (232, 40), (184, 56), (232, 56), (208, 64))
    # MD's places by the engine's slot (md_screen.md §4, GAME.EXE 0x21137): head, neck, body, main hand, off hand, gloves, legs, feet

    def doll_pick(self, who, slot, se=False, md=False):
        """the display's crosshair onto a readied place of member who's figure and Enter (equipment.md §5: a verb armed,
        it acts on the readied thing); the crosshair steps 16 px from the first pack cell (0xf8,0x20) and picks at +4"""
        st = self.g.state
        if not st.get('pf'): st = self.key('tab', 'the display')
        ids = [m['id'] for m in st['party']]
        if who not in ids: self.log('  doll: %d not in %s' % (who, ids)); return None
        for _ in range(10):
            if st.get('sa') == who or st.get('sa') not in ids: break
            st = self.key('plus' if ids.index(who) > ids.index(st['sa']) else 'minus', 'the holder')
        if st.get('sa') != who: self.log('  doll: shows %s, not %d (pf %s inv %s)' % (st.get('sa'), who, st.get('pf'), st.get('inv'))); return None
        sx, sy = self.MD_DOLL[slot] if md else self.DOLL[slot]; sx += 8 if se and not md else 0
        tx = next(x for x in range(0xf8, 0xaf, -16) if sx <= x + 4 < sx + 16)
        ty = next(y for y in range(0x00, 0x60, 16) if sy <= y + 4 < sy + 16)
        for _ in range(20):
            if st['pfx'] == tx and st['pfy'] == ty: return self.key('ret', 'the readied place')
            st = self.key('left' if st['pfx'] > tx else 'right' if st['pfx'] < tx else 'up' if st['pfy'] > ty else 'down', 'to the figure')
        self.issue('display', 'the crosshair never reached slot %d (at %s,%s)' % (slot, st.get('pfx'), st.get('pfy'))); return None

    def use_pack(self, obj_n, name=''):
        """U)se a carried item (whose name holds `name`): U, the crosshair on it in the display, Enter; the state after"""
        _, inv = self.g.objects()
        rows = [r for r in inv if r['obj'] == obj_n and name in r.get('name', '').lower() and not r.get('in', 0)]
        if not rows: self.log('  use_pack %d%s: not loose in the pack (%s)' % (obj_n, ' ' + name if name else '', [(r['obj'], r.get('name'), r.get('in')) for r in inv if r['obj'] == obj_n])); return None
        self.key('u')
        st = self.display_pick(rows[0])
        if st is None:                                          # once more from a fresh display (the verb and the display closed)
            self.idle(); self.key('esc', 'close the display'); self.idle()
            _, inv = self.g.objects()
            rows = [r for r in inv if r['obj'] == obj_n and name in r.get('name', '').lower() and not r.get('in', 0)] or rows
            self.key('u'); st = self.display_pick(rows[0])
        if st is None: self.issue('use', 'the display never picked %r (last %r)' % (rows[0].get('name'), self.g.state['msg'])); self.idle()
        return st
