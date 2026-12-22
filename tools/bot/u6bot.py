#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""u6bot.py: play u6e through Hatari's keyboard, lock-step with the game's bot reports.

The game, started with BOT.REQ in its folder, prints one '@S' line after each key it has handled
(docs/design/bot_harness.md). Game.key() sends one ST scancode through Hatari's command FIFO and
returns the parsed report whose key count has caught up. Dumps: actors() (F2), objects() (F3),
passmap() (F4, reads BOTPASS.BIN from the drive folder).

On an Amiga (machine a1200 / ecs / a500 / rtg, the tools/amiga/*.uae.in machines) the game runs in Amiberry
on its own hidden X display (tools/amiga/run.sh start / stop; $BOT_AMIGA_DISPLAY, default :158): the drive
folder must hold the Amiga program as U6E, its reports are read from CONSOLE.TXT as it grows, and each key
goes in by xdotool, the ST scancode turned into its X key name. Amiberry has no fast-forward: real time, so a key's
wait is $BOT_AMIGA_TSCALE (3) times the Atari's; AMIGA_CPU_SPEED=max (run.sh) runs the 68020 unthrottled, as on an
accelerated A1200."""
import ctypes, os, re, select, signal, subprocess, time

def _die_with_parent():
    """in the child: SIGKILL it when the harness dies (prctl PR_SET_PDEATHSIG), so no emulator outlives a run"""
    try: ctypes.CDLL(None, use_errno=True).prctl(1, signal.SIGKILL)
    except Exception: pass

# ST scancodes (US layout): letters, digits, and the keys the game uses
SC = {c: v for c, v in zip('qwertyuiop', range(0x10, 0x1a))}
SC.update({c: v for c, v in zip('asdfghjkl', range(0x1e, 0x27))})
SC.update({c: v for c, v in zip('zxcvbnm', range(0x2c, 0x33))})
SC.update({c: v for c, v in zip('1234567890', range(0x02, 0x0c))})
SC.update({' ': 0x39, ',': 0x33, '.': 0x34, '/': 0x35, '-': 0x0c, "'": 0x28, ';': 0x27})
SHIFTED = {'<': ',', '>': '.', '?': '/', '!': '1', '"': "'", ':': ';'}
K = dict(ctrl=0x1d, ret=0x1c, esc=0x01, bksp=0x0e, tab=0x0f, up=0x48, down=0x50, left=0x4b, right=0x4d,
         f1=0x3b, f2=0x3c, f3=0x3d, f4=0x3e, f5=0x3f, f10=0x44, space=0x39, shift=0x2a, plus=0x4e, minus=0x4a, star=0x66,
         upleft=0x67, upright=0x69, downleft=0x6d, downright=0x6f)          # the keypad's 7 9 1 3: the diagonals
_XN = {' ': 'space', ',': 'comma', '.': 'period', '/': 'slash', '-': 'minus', "'": 'apostrophe', ';': 'semicolon'}
XK = {v: _XN.get(c, c) for c, v in SC.items()}                       # ST scancode -> X key name (the Amiga's xdotool)
XK.update({0x1d: 'Control_L', 0x1c: 'Return', 0x01: 'Escape', 0x0e: 'BackSpace', 0x0f: 'Tab', 0x48: 'Up', 0x50: 'Down',
           0x4b: 'Left', 0x4d: 'Right', 0x2a: 'Shift_L', 0x4e: 'KP_Add', 0x4a: 'KP_Subtract', 0x66: 'KP_Multiply',
           0x67: 'KP_7', 0x69: 'KP_9', 0x6d: 'KP_1', 0x6f: 'KP_3'})
XK.update({0x3b + i: 'F%d' % (i + 1) for i in range(10)})
AMIGA = ('a1200', 'ecs', 'a500', 'rtg')
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DIRS = {(0, -1): 'up', (0, 1): 'down', (-1, 0): 'left', (1, 0): 'right'}

def parse_state(line):
    body = line[3:].replace('\x01', '').replace('\x02', '')   # (the talk's colour marks)
    tail = {}
    for tag in (' typed=', ' conv=', ' msg='):            # free-text fields come last, in this order
        i = body.rfind(tag)
        if i >= 0: tail[tag.strip(' =')] = body[i + len(tag):]; body = body[:i]
    st = {}
    for tok in body.split():
        if '=' not in tok: continue
        k, v = tok.split('=', 1)
        if k == 'party':
            st[k] = [dict(zip(('id', 'hp', 'max', 'mp', 'lvl', 'psn', 'exp', 'wt', 'lim', 'cm'), map(int, m.replace('/', ':').split(':')))) for m in v.split(',') if m]
        elif k in ('verb', 'askc'): st[k] = '' if v == '-' else v
        else:
            try: st[k] = int(v)
            except ValueError: st[k] = v
    st.update(tail)
    st.setdefault('msg', ''); st.setdefault('conv', ''); st.setdefault('typed', '')
    return st

def kv(line):
    return {k: (int(v) if re.fullmatch(r'-?\d+', v) else v) for k, v in re.findall(r'(\w+)=(\S*)', line.split(' name=')[0])} | \
           ({'name': line.split(' name=', 1)[1]} if ' name=' in line else {})

class Game:
    def __init__(self, hddir, outdir, machine='falcon', fast=True, avi=False, log=None, timeout=120):
        self.hd, self.out = os.path.abspath(hddir), os.path.abspath(outdir)
        os.makedirs(self.out, exist_ok=True)
        for f in ('BOTPASS.BIN', 'BOTDOOR.TXT'):
            if os.path.exists(os.path.join(self.hd, f)): os.unlink(os.path.join(self.hd, f))
        self.amiga = machine in AMIGA; self.machine = machine
        # 'n': the reports through Hatari's NatFeats; on an Amiga the console ('c'): NatFeats' opcode $7300 is illegal there
        open(os.path.join(self.hd, 'BOT.REQ'), 'w').write('c' if self.amiga else 'n')
        if self.amiga: return self._amiga_start(machine, log, timeout)
        self.fifo = os.path.join(self.out, 'fifo')
        if os.path.exists(self.fifo): os.unlink(self.fifo)
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy')
        env.pop('DISPLAY', None); env.pop('WAYLAND_DISPLAY', None)
        if machine == 'falcon':
            mach = ['--machine', 'falcon', '--memsize', '4', '--ttram', '0', '--dsp', 'none',
                    '--tos', '/usr/share/hatari/TOSv4.04.img', '--auto', 'C:\\GAMEF.PRG']
        elif machine == 'st':
            mach = ['--machine', 'st', '--memsize', '4',
                    '--tos', '/usr/share/hatari/TOS v1.04 (1989)(Atari)(US)[Rainbow TOS][Mega ST].img', '--auto', 'C:\\GAMEST.PRG']
        else:
            mach = ['--machine', 'tt', '--memsize', '4', '--ttram', '0',
                    '--tos', '/usr/share/hatari/TOS v3.06 (1991)(Atari)(GB)[TT].img', '--auto', 'C:\\GAME.PRG']
        args = ['stdbuf', '-oL', 'hatari'] + mach + ['--monitor', 'rgb' if machine == 'st' else 'vga', '--drive-a', 'off', '--drive-b', 'off',
                '--harddrive', self.hd, '--fast-boot', 'on', '--fast-forward', 'on' if fast else 'off',
                '--sound', 'off', '--statusbar', 'off', '--drive-led', 'off', '--confirm-quit', 'off',
                '--natfeats', 'on', '--conout', '2', '--screenshot-dir', self.out, '--cmd-fifo', self.fifo]
        args += os.environ.get('BOT_HATARI_ARGS', '').split()    # e.g. --trace psg_write, into console.log
        if avi: args += ['--avirecord', '--avi-vcodec', 'png', '--avi-file', os.path.join(self.out, 'run.avi')]
        self.log = open(log or os.path.join(self.out, 'console.log'), 'w')
        self.p = subprocess.Popen(args, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, bufsize=0,
                                  preexec_fn=_die_with_parent)
        self.buf = b''; self.keys = 0; self.state = None
        self.watch = None                                  # called with every report (dumps included)
        try:
            t0 = time.time()
            while not os.path.exists(self.fifo):
                if time.time() - t0 > 20: raise RuntimeError('no hatari fifo')
                time.sleep(0.05)
            self.state = self.wait(lambda l: l.startswith('@S'), timeout)
        except BaseException: self.p.kill(); self.p.wait(); raise   # a start that fails leaves no emulator behind
        self.keys = self.state['k']

    def _amiga_start(self, machine, log, timeout):
        self.disp = os.environ.get('BOT_AMIGA_DISPLAY', ':158')
        self.con, self.fpos, self.p, self.win = os.path.join(self.hd, 'CONSOLE.TXT'), 0, None, None
        if os.path.exists(self.con): os.unlink(self.con)
        self.log = open(log or os.path.join(self.out, 'console.log'), 'w')
        self.buf = b''; self.keys = 0; self.state = None; self.watch = None
        self._run_sh('start', self.hd, self.out, machine=machine)
        try:
            self.state = self.wait(lambda l: l.startswith('@S'), max(timeout, 300))
            ids = subprocess.run(['xdotool', 'search', '--name', 'Amiberry'], env=dict(os.environ, DISPLAY=self.disp),
                                 capture_output=True, text=True).stdout.split()
            if not ids: raise RuntimeError('no Amiberry window on ' + self.disp)
            self.win = ids[0]
        except BaseException: self._run_sh('stop'); raise
        self.keys = self.state['k']

    def _run_sh(self, *args, machine=None):
        env = dict(os.environ, AMIGA_DISPLAY=self.disp)
        if machine: env['AMIGA_MACHINE'] = machine
        subprocess.run(['sh', os.path.join(ROOT, 'tools', 'amiga', 'run.sh')] + list(args), env=env, check=True,
                       stdout=subprocess.DEVNULL)

    def _xdo(self, *args):
        r = subprocess.run(['xdotool'] + list(args), env=dict(os.environ, DISPLAY=self.disp), stdout=subprocess.DEVNULL,
                           stderr=subprocess.PIPE, text=True)
        if os.environ.get('BOT_XDO_LOG'):                  # each call, its exit code and its complaint
            with open(os.environ['BOT_XDO_LOG'], 'a') as f: f.write('%.2f %r rc=%d %s\n' % (time.time(), args, r.returncode, r.stderr.strip()[:200]))

    def lines(self, timeout):
        """yield console lines until timeout (seconds without a complete line)"""
        last = time.time()
        while self.amiga:                                  # the Amiga: CONSOLE.TXT as it grows
            while b'\n' in self.buf:
                ln, self.buf = self.buf.split(b'\n', 1)
                s = ln.decode('latin-1').rstrip('\r')
                self.log.write(s + '\n'); self.log.flush()
                yield s
            try:
                with open(self.con, 'rb') as f: f.seek(self.fpos); d = f.read()
            except FileNotFoundError: d = b''
            if d: self.fpos += len(d); self.buf += d; last = time.time(); continue
            if time.time() - last > timeout: return
            time.sleep(0.05)
        while True:
            while b'\n' in self.buf:
                ln, self.buf = self.buf.split(b'\n', 1)
                s = ln.decode('latin-1').rstrip('\r')
                self.log.write(s + '\n'); self.log.flush()
                yield s
            r, _, _ = select.select([self.p.stdout], [], [], timeout)
            if not r: return
            d = os.read(self.p.stdout.fileno(), 65536)
            if not d: raise RuntimeError('hatari exited')
            self.buf += d

    def wait(self, pred, timeout=60):
        for s in self.lines(timeout):
            if pred(s): return parse_state(s) if s.startswith('@S') else s
        raise TimeoutError('no matching console line within %ss' % timeout)

    def cmd(self, s):
        if self.amiga:                                     # (Hatari's commands: only a key press has an Amiga twin)
            m = re.fullmatch(r'hatari-event keypress 0x([0-9a-f]+)', s)
            if m: self._xdo('windowfocus', self.win); self._xdo('key', '--clearmodifiers', XK[int(m.group(1), 16)])
            return
        m = re.fullmatch(r'hatari-event keypress (0x[0-9a-f]+)', s)
        if m and self.hold() > 0:                          # a raw key press (an ending's pages) held as press() holds it
            self.cmd('hatari-event keydown ' + m.group(1)); time.sleep(self.hold()); s = 'hatari-event keyup ' + m.group(1)
        # opened per command: Hatari polls the FIFO non-blocking and prints an error on every empty
        # read while a writer holds it open
        with open(self.fifo, 'w') as f: f.write(s + '\n')

    def hold(self):
        # seconds a key is held (press, wait, release, as a hand does); 0 = both at once. On the ST, both at once (the
        # release ~1 ms after the press) sometimes left TOS 1.04 and 2.06 repeating the key until the next one, 18 Spaces
        # typed into a conversation (2026-12-19: no byte lost, every release read); a 3 ms hold, ~60 ms of ST time at the
        # bot's ~20x fast-forward, never did. $BOT_KEYHOLD overrides.
        return float(os.environ.get('BOT_KEYHOLD', '0.003' if self.machine == 'st' else '0'))

    def key(self, code, timeout=60, shift=False, ctrl=False):
        """press one key and wait for the report that covers it; a conversation's page wait is
        answered with Space (converse.md 6d), the whole reply is in the report anyway"""
        st = self.press(code, timeout, shift, ctrl)
        got = self.got
        while st.get('cwait') or st.get('scene'): st = self.press('space', timeout); got += self.got   # a scene's pages too (rules/se_scenes.md)
        self.got = got
        return st

    def press(self, code, timeout=60, shift=False, ctrl=False):
        """press one key and wait for the report that covers it; the console lines printed in
        between (dumps) are kept in self.got"""
        if isinstance(code, str): code = K[code] if code in K else SC[code]
        if self.amiga:
            self._xdo('windowfocus', self.win)
            self._xdo('key', '--clearmodifiers', ('ctrl+' if ctrl else '') + ('shift+' if shift else '') + XK[code])
        else:
            if shift: self.cmd('hatari-event keydown 0x%02x' % K['shift']); time.sleep(0.02)
            if ctrl: self.cmd('hatari-event keydown 0x%02x' % K['ctrl']); time.sleep(0.02)
            self.cmd('hatari-event keypress 0x%02x' % code)   # (held on the ST: cmd); hex: a lone digit is taken as that character, and '08' is not octal
            if shift: time.sleep(0.02); self.cmd('hatari-event keyup 0x%02x' % K['shift'])
            if ctrl: time.sleep(0.02); self.cmd('hatari-event keyup 0x%02x' % K['ctrl'])
        self.keys += 1
        want, self.got = self.keys, []
        if self.amiga: timeout *= float(os.environ.get('BOT_AMIGA_TSCALE', '3'))   # real time, no fast-forward: a long turn is long
        for s in self.lines(timeout):
            if s.startswith('@S') and int(re.search(r' k=(\d+)', s).group(1)) >= want:
                self.state = parse_state(s); self.keys = self.state['k']
                if self.watch: self.watch(self.state)
                return self.state
            self.got.append(s)
        raise TimeoutError('no report for key %d within %ss' % (code, timeout))

    def char(self, c):
        if c in SHIFTED: return self.key(SC[SHIFTED[c]], shift=True)
        if c.isupper(): return self.key(SC[c.lower()], shift=True)
        return self.key(SC[c])

    def type(self, text, enter=True):
        for c in text: self.char(c)
        return self.key('ret') if enter else self.state

    def dump(self, key, end):
        """press a dump key and collect its lines up to the end marker: a report can arrive first (a key
        that lands as a camp or a walk finishes is counted in that report), so read on until the marker"""
        for _ in range(3):                                   # a key swallowed by a busy spell: press again
            self.key(key)
            if end in self.got: return
            got = self.got
            for s in self.lines(5):
                got.append(s)
                if s.startswith('@S'): self.state = parse_state(s)
                if s == end: self.got = got; return
        raise TimeoutError('dump %s: no %r' % (key, end))

    def actors(self):
        self.dump('f2', '@A end'); out = [kv(l) for l in self.got if l.startswith('@A ') and l != '@A end']
        for a in out:                                        # MD: a neutral beast whose foe is a member strikes the party though
            if a.get('foe'): a['hostile'] = 1                # not "hostile" (md_ai.md §2): a foe here (bushalos killed the party
        return out                                           # walking among them, 2026-12-16)

    def flags(self):
        """SE/MD talk flags from the F2 dump: {id: (flags 0-7, flags 8-15)} for every actor with one set"""
        self.dump('f2', '@A end')
        return {k['id']: (k['lo'], k['hi']) for k in (kv(l) for l in self.got if l.startswith('@T '))}

    def where(self, aid):
        """(x, y, level) of actor aid on any level, or None"""
        self.dump('f2', '@A end')
        for l in self.got:
            if l.startswith(('@A ', '@B ')) and l != '@A end':
                r = kv(l)
                if r.get('id') == aid: return r['x'], r['y'], r.get('z', self.state['L'])
        return None

    def objects(self):
        self.dump('f3', '@O end'); rows = [kv(l) for l in self.got if l.startswith(('@O ', '@I ')) and l != '@O end']
        self.ready = [kv(l) for l in self.got if l.startswith('@E ')]           # readied things: id slot obj
        return [r for r in rows if 'i' in r], [r for r in rows if 'row' in r]

    def passmap(self):
        ep = os.path.join(self.hd, 'BOTEDGE.BIN')
        if os.path.exists(ep): os.remove(ep)                # written only by a game with its own step rule (SE)
        t0 = time.time()
        for _ in range(4):                                   # the report can come before the dump's line (just after a restore): ask again
            self.key('f4', timeout=1200 if self.amiga else 180)   # (an A1200 in real time: ~7 min for U6's surface)
            s = next((l for l in self.got if l.startswith('@P')), '')
            if not s:
                try: s = self.wait(lambda l: l.startswith('@P'), 10)
                except TimeoutError: s = ''
            m = re.search(r'span=(\d+)', s)
            if m and os.path.getsize(os.path.join(self.hd, 'BOTPASS.BIN')) == int(m.group(1)) ** 2: break
            s = ''                                           # a line and a file of two dumps (a level changed between): ask again
        self.pm_line = s
        m = re.search(r'span=(\d+)', s)
        if not m: raise RuntimeError('pass dump failed: ' + s)
        self.pm_secs = time.time() - t0                       # (the caller logs a slow one)
        span = int(m.group(1)); data = open(os.path.join(self.hd, 'BOTPASS.BIN'), 'rb').read()
        doors = [tuple(map(int, l.split())) for l in open(os.path.join(self.hd, 'BOTDOOR.TXT')) if l.strip()]
        self.edges = bytearray(open(ep, 'rb').read()) if os.path.exists(ep) else None   # per tile: bit0..3 = a step up/right/down/left is allowed
        return span, bytearray(data), doors

    def shot(self, name=None):
        import glob
        if self.amiga:
            f = os.path.join(self.out, name or 'shot%d.png' % int(time.time() * 1000))
            subprocess.run(['import', '-window', 'root', f], env=dict(os.environ, DISPLAY=self.disp), stderr=subprocess.DEVNULL)
            return f
        before = set(glob.glob(self.out + '/*.png')); self.cmd('hatari-shortcut screenshot')
        for _ in range(100):
            time.sleep(0.05); new = set(glob.glob(self.out + '/*.png')) - before
            if new:
                f = new.pop(); time.sleep(0.2)
                if name: os.replace(f, os.path.join(self.out, name)); f = os.path.join(self.out, name)
                return f

    def quit(self):
        if self.amiga:
            try: self._run_sh('stop')
            except BaseException: pass
        else:
            try: self.cmd('hatari-shortcut quit'); self.p.wait(timeout=10)
            except BaseException: pass
            if self.p.poll() is None: self.p.kill(); self.p.wait()   # hatari can ignore SIGTERM: kill it outright
        try: os.unlink(os.path.join(self.hd, 'BOT.REQ'))
        except OSError: pass
