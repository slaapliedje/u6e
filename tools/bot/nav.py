#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""nav.py: routes over the game's own passability dump (BOTPASS.BIN + BOTDOOR.TXT) and walks them
key by key: closed doors are opened with U)se, a tile someone stands on is waited out, then routed
around. Every step is a real arrow key; nothing is teleported."""
import heapq, time

DIRV = {'up': (0, -1), 'down': (0, 1), 'left': (-1, 0), 'right': (1, 0)}
EBIT = {(0, -1): 1, (1, 0): 2, (0, 1): 4, (-1, 0): 8}     # BOTEDGE.BIN's bits (SE's open edges: the step decides, not the tile)
DIAG = {'upright': (1, -1), 'downright': (1, 1), 'downleft': (-1, 1), 'upleft': (-1, -1)}
DBIT = {(1, -1): 16, (1, 1): 32, (-1, 1): 64, (-1, -1): 128}   # BOTEDGE.BIN's bits 4-7: the diagonals (SE only)
VDIR = {v: k for k, v in list(DIRV.items()) + list(DIAG.items())}

class NavError(Exception): pass

class Nav:
    def __init__(self, game, log=print):
        self.g, self.log = game, log
        self.level = None; self.temp = {}; self.denied = set(); self.told = set(); self.avoid = set(); self.goal_tile = None
        self.moving = set(); self.moving_fn = None                  # things that walk and block (MD's walking trees): shut, read again each plan
        self.hazard = set(); self.hazard_fn = None                  # tiles near a foe to keep away from (costly, not shut)    # tiles a guard refuses ("Passage denied!") stay shut
        self.keyfn = game.key                                  # Player routes it through its checks
        self.diag = 0                                          # (MD) a diagonal step's extra cost, 0 = none: U6's corner rule

    def refresh_if_stale(self, secs=60):
        """refresh unless the last dump is under secs old on this level, in a game that asks for it (SE's and MD's bots:
        their surface dumps take a minute or more); U6's bot always takes it again, as its baseline does"""
        if getattr(self, 'lazy', False) and self.level == self.g.state['L'] and time.time() - getattr(self, 't_refresh', 0) < secs: return
        self.refresh()

    def refresh(self):
        self.t_refresh = time.time()
        self.span, self.pm, doors = self.g.passmap()
        if getattr(self.g, 'pm_secs', 0) > 60: self.log('  the pass dump took %.0fs (L%d): %s' % (self.g.pm_secs, self.g.state['L'], getattr(self.g, 'pm_line', '')))
        self.doors = {(x, y): fr for x, y, fr in doors}
        self.edges = getattr(self.g, 'edges', None)
        self.level = self.g.state['L']; self.temp = {}; self.origin = self.pos()
        self.doors.update({k: v for k, v in getattr(self, 'locked', {}).items()})

    WIN = 160      # the engine's full step test (SE's edges) reaches this far from the party at the dump (bot_dump_pass)

    def ensure(self, tx=None, ty=None):
        """a fresh pass map on a new level, or (SE's surface) when the party or the goal is past the window around
        where the last one was taken: beyond it the dump reads only plain passability, so banks look shut"""
        if self.level != self.g.state['L']: self.refresh(); return
        if self.edges is None or self.level != 0: return
        ox, oy = getattr(self, 'origin', self.pos()); S = self.span
        far = lambda x, y: max(abs((x - ox + S // 2) % S - S // 2), abs((y - oy + S // 2) % S - S // 2)) > self.WIN - 20
        if far(*self.pos()) or (tx is not None and far(tx, ty)): self.refresh()

    def toward(self, x, y, tx, ty, keys=False):
        """(SE's surface) no way to a goal past the near window on this map: the reachable tile nearest it, to walk to and
        read the map there again (bot_dump_pass reads far banks shut: the river crossing below Disquiqui, from the lab)"""
        if self.edges is None or self.level != 0: return None
        S = self.span; d = lambda a, b: max(abs(a[0] - b[0]), abs(a[1] - b[1]))   # (no wrap: SE's valley is walled in; the wrapped
                                                                                  # distance sent a hop across the map, 2026-12-15)
        if d((x, y), (tx, ty)) <= self.WIN - 20: return None
        seen = {(x, y)}; q = [(x, y)]; ways = list(DIRV.values()) + list(DBIT)
        for cx, cy in q:
            for dx, dy in ways:
                n = ((cx + dx) % S, (cy + dy) % S)
                if n not in seen and self.cost(n[0], n[1], keys) is not None and self.step_ok(cx, cy, n[0], n[1]): seen.add(n); q.append(n)
        b = min(seen, key=lambda t: d(t, (tx, ty)))
        return b if d(b, (tx, ty)) < d((x, y), (tx, ty)) - 10 else None

    def cost(self, x, y, keys=False):
        if (x, y) in self.temp or (self.level, x, y) in self.denied: return None
        if (x, y) in self.moving and (x, y) != self.goal_tile: return None
        fr = self.doors.get((x, y))
        if fr is not None:
            if fr < 4: return 1
            if fr < 8: return 3
            if fr < 12 and keys: return 4
            return None
        try: v = self.pm[y * self.span + x]
        except IndexError: raise NavError('(%d,%d) off the map: span %d, %d bytes, L%s (game L%d)' % (x, y, self.span, len(self.pm), self.level, self.g.state['L']))
        if v & 0x10 and (x, y) != self.goal_tile: return None
        if (self.level, x, y) in self.avoid and (x, y) != self.goal_tile: return None   # a floor plate (SE): only when it is the goal          # a cave mouth or hole changes the level: only when it is the goal
        if self.edges is not None and not v & 1:                    # an edge tile (a bank): the step's bit decides
            e = 0
            for (dx, dy), b in list(EBIT.items()) + list(DBIT.items()):   # walkable when some neighbour may step onto it
                if self.edges[((y - dy) % self.span) * self.span + (x - dx) % self.span] & b: e = 1; break
            c = (25 if v & 4 else 1) if e else None
        else: c = (25 if v & 4 else 1) if v & 1 else None
        if c is not None and (x, y) in self.hazard and (x, y) != self.goal_tile:
            c += self.hazard[(x, y)] if isinstance(self.hazard, dict) else 60    # (a dict: dearer the nearer the foe)
        return c              # ground that hurts (lava, fire, swamp): only when there's no other way

    def step_ok(self, x, y, nx, ny):
        """the step's own test (SE's open edges); a door is the door's matter"""
        d = ((nx - x + self.span // 2) % self.span - self.span // 2, (ny - y + self.span // 2) % self.span - self.span // 2)
        if d in DBIT:                                               # a diagonal (SE): never through a door
            if self.edges is None and self.diag:                    # (MD) U6's rule: one of the two tiles beside it open (movement_turns.md §4)
                S = self.span; a, b = (nx, y), (x, ny)
                op = lambda t: (self.doors[t] < 4) if t in self.doors else bool(self.pm[t[1] * S + t[0]] & 1)
                return (nx, ny) not in self.doors and (x, y) not in self.doors and (op(a) or op(b))
            return self.edges is not None and (nx, ny) not in self.doors and (x, y) not in self.doors and bool(self.edges[y * self.span + x] & DBIT[d])
        if self.edges is None or (nx, ny) in self.doors: return True
        return bool(self.edges[y * self.span + x] & EBIT[d])

    def route(self, sx, sy, goal, keys=False, limit=400000):
        """A* from (sx,sy) to any tile in the set goal; returns the tile list (excluding the start)"""
        S = self.span
        gl = list(goal)
        if not gl: return None                                     # nowhere to go (a body walled in)
        def h(x, y): return min(abs(x - gx) + abs(y - gy) for gx, gy in gl) if len(gl) < 9 else \
                            abs(x - gl[0][0]) + abs(y - gl[0][1])
        openq = [(h(sx, sy), 0, sx, sy)]; came = {(sx, sy): None}; best = {(sx, sy): 0}; n = 0
        while openq:
            f, gc, x, y = heapq.heappop(openq)
            if (x, y) in goal:
                path = []; c = (x, y)
                while c != (sx, sy): path.append(c); c = came[c]
                return path[::-1]
            n += 1
            if n > limit: break
            if gc > best.get((x, y), 1 << 30): continue
            for dx, dy in (list(DIRV.values()) + list(DBIT) if self.edges is not None or self.diag else DIRV.values()):
                nx, ny = (x + dx) % S, (y + dy) % S
                c = self.cost(nx, ny, keys)
                if c is None or not self.step_ok(x, y, nx, ny): continue
                if dx and dy: c += self.diag or 3                   # a diagonal (SE's stepping stones; MD's, only where nothing straight goes)
                ng = gc + (c or 1)
                if ng < best.get((nx, ny), 1 << 30):
                    best[(nx, ny)] = ng; came[(nx, ny)] = (x, y)
                    heapq.heappush(openq, (ng + h(nx, ny), ng, nx, ny))
        return None

    def pos(self): return self.g.state['X'], self.g.state['Y']

    def open_door(self, x, y, d):
        st = self.keyfn('u'); st = self.keyfn(d)                   # U)se acts at once on a direction (usecode_use.md)
        self.log('  door (%d,%d): %s' % (x, y, st['msg']))
        if getattr(self, 'on_door', None): st = self.on_door(x, y, d, st)   # (SE: a thing lying on the door's tile is used first)
        if 'locked' in st['msg'].lower() and getattr(self, 'unlock', None) and self.unlock(x, y, 'magic' in st['msg'].lower()):
            st = self.keyfn('u'); st = self.keyfn(d); self.log('  door (%d,%d) unlocked: %s' % (x, y, st['msg']))
        fr = self.doors.get((x, y))
        m = st['msg'].lower()
        if fr is not None and 4 <= fr < 8 and 'nothing' not in m and 'lock' not in m and 'not' not in m:
            self.doors[(x, y)] = fr - 4
        elif fr is not None and fr >= 4:
            self.doors[(x, y)] = max(fr, 8)                    # treat as locked: route elsewhere
        return st

    def dismiss(self):
        """end a conversation someone else began"""
        for _ in range(8):
            st = self.g.state
            if not st['ask']: return
            if st.get('cwait'): self.g.state = self.g.press('space'); continue        # a page that waits for a key (MD's closing page too)
            self.g.type('n', enter=False) if st.get('askc') else self.g.type('bye')

    def goto(self, tx, ty, adj=False, keys=False, on_step=None, max_steps=3000, near=0, on_block=None):
        """walk to (tx,ty); adj=True stops orthogonally next to it (to use / get); near=r stops anywhere
        within r tiles of it (to talk through the crosshair)"""
        st = self.g.state
        self.goal_tile = (tx, ty)
        self.dismiss()
        if st['ask'] or st['cast'] or st['mantra'] or st['verb']:
            raise NavError('cannot walk: in a prompt (ask=%s cast=%s mantra=%s verb=%r)' % (st['ask'], st['cast'], st['mantra'], st['verb']))
        self.ensure(tx, ty)
        if near:
            goal = {((tx + dx) % self.span, (ty + dy) % self.span) for dx in range(-near, near + 1)
                    for dy in range(-near, near + 1) if dx or dy}
        else:
            goal = {((tx + dx) % self.span, (ty + dy) % self.span) for dx, dy in DIRV.values()} if adj else {(tx, ty)}
        goal = {t for t in goal if self.cost(t[0], t[1], keys) is not None}
        if not goal: raise NavError('no walkable tile at/next to (%d,%d)' % (tx, ty))
        steps = fails = replans = hops = 0; refreshed = False; was = None
        if near and self.pos() in goal: return self.g.state
        while self.pos() not in goal:
            if steps >= max_steps: raise NavError('too many steps to (%d,%d)' % (tx, ty))
            x, y = self.pos()
            if was is not None and (x, y) != was: replans = 0           # a replan after progress (foes moving by the way) is not a failure
            was = (x, y); replans += 1
            if replans > 60: raise NavError('cannot get to (%d,%d): replanned 60 times' % (tx, ty))
            if self.hazard_fn: self.hazard = self.hazard_fn()
            if self.moving_fn: self.moving = self.moving_fn()
            path = self.route(x, y, goal, keys)
            if not path:
                if self.temp:                                           # the only way is held (someone stands in a gate): a few turns for them to move on
                    self.temp = {}; goal = {t for t in goal if self.cost(t[0], t[1], keys) is not None} or goal
                    for _ in range(3): self.keyfn('space')
                    continue
                hop = self.toward(x, y, tx, ty, keys) if hops < 6 else None
                if hop:                                                 # first as near as this map goes, then the map read there
                    hops += 1; self.log('  no way to (%d,%d) on the map from (%d,%d): first to %s' % (tx, ty, x, y, hop))
                    st = self.goto(hop[0], hop[1], keys=keys, on_step=on_step, max_steps=max_steps, on_block=on_block)
                    self.goal_tile = (tx, ty)
                    if self.pos() != hop or self.g.state['L'] != self.level: return st   # the caller takes over (foes, a level change)
                    self.refresh(); continue
                raise NavError('no route from (%d,%d) to (%d,%d) L%d' % (x, y, tx, ty, self.g.state['L']))
            for i, (nx, ny) in enumerate(path):
                d = VDIR[((nx - x + self.span // 2) % self.span - self.span // 2,
                          (ny - y + self.span // 2) % self.span - self.span // 2)]
                fr = self.doors.get((nx, ny))
                if fr is not None and fr >= 4: self.open_door(nx, ny, d)
                st = self.keyfn(d); steps += 1
                if st['ask']: self.dismiss(); st = self.g.state          # someone came up and spoke (worktype 0x96)
                if self.g.state['L'] != self.level: return st          # a level change ends the walk
                jx = (st['X'] - x + self.span // 2) % self.span - self.span // 2
                jy = (st['Y'] - y + self.span // 2) % self.span - self.span // 2
                if abs(jx) > 2 or abs(jy) > 2: return st                 # so does a jump (a moongate, a trap door)
                if (st['X'], st['Y']) == (nx, ny):
                    x, y = nx, ny; fails = 0
                    if on_step and on_step(st): return st              # the caller takes over (foes near)
                    if self.hazard_fn:                                  # the foe to shun moved: replan if it now stands by the way
                        h = self.hazard_fn()
                        if h != self.hazard and any(t in h for t in path[i + 1:]): self.hazard = h; break
                    continue
                fails += 1                                              # someone stood there, or it is shut
                if on_step and on_step(st): return st                  # under fire: the caller heals or fights
                if on_block and on_block(nx, ny): return self.g.state  # a foe in the way: the caller fights it
                if 'denied' in st['msg'].lower():                       # the Codex's way, before the Sacred Quest
                    self.denied.add((self.level, nx, ny)); self.log('  (%d,%d): %r, keeping off it' % (nx, ny, st['msg'][-40:])); break
                self.log('  step %s (%d,%d)->(%d,%d) failed: at (%d,%d) pm=%d door=%s msg=%r' % (d, x, y, nx, ny, st['X'], st['Y'],
                         self.pm[ny * self.span + nx], self.doors.get((nx, ny)), st['msg'][:60]))
                if fails == 3 and (nx, ny) not in self.told:              # what stands there (once a tile): the map says passable
                    self.told.add((nx, ny))
                    self.log('    on (%d,%d): things %s, people %s' % (nx, ny,
                             [(o['obj'], o['fr'], o.get('name', '')) for o in self.g.objects()[0] if (o['x'], o['y']) == (nx, ny)],
                             [(a['id'], a.get('obj', a.get('on')), a.get('fr'), a.get('hostile'), a.get('hp')) for a in self.g.actors() if (a['x'], a['y']) == (nx, ny)]))
                if not refreshed and any((a['x'], a['y']) == (nx, ny) for a in self.g.actors()):
                    refreshed = None                                    # someone stands there: wait, then go round (a fresh pass map, minutes on SE's surface, would not help)
                    if fails <= 2: self.keyfn('space'); break
                    self.temp[(nx, ny)] = 1; fails = 0; break
                if not refreshed:                                       # the map may have changed under us
                    refreshed = True; keep = self.temp; self.refresh(); self.temp = keep; break
                if fails <= 2: self.keyfn('space'); break
                self.temp[(nx, ny)] = 1; fails = 0; break
        return self.g.state
