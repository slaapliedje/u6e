// SPDX-License-Identifier: GPL-2.0-or-later
/* platos_amiga.c — the Amiga's startup and the game shell's few OS services: the twin of
 * platform/platos.h's TOS calls (docs/design/amiga_port.md).
 *
 * The game's main() is compiled as u6e_main (-Dmain=u6e_main for render/gamedemo.c); main() here
 *   - opens graphics.library (OpenLibrary -552, v36) and timer.device's E-clock unit (OpenDevice -444,
 *     UNIT_ECLOCK) for ReadEClock;
 *   - adds the VERTB interrupt server (AddIntServer -168, INTB_VERTB) that counts frames and runs the
 *     per-frame hooks of the other platform files;
 *   - makes the program's own folder current (GetProgramDir -600, DupLock -96, CurrentDir -126): the
 *     game data sits beside the program, as GAME.PRG's does on the Atari;
 *   - runs the game on a 128 KB stack (StackSwap -732): a Shell gives a program about 4 KB.
 * plat_exit leaves through a longjmp back to that stack switch, so every exit undoes it.
 *
 * Console: dos.library PutStr (-948) to Output(); the TOS VT-52 codes the game prints are turned
 * into the AmigaDOS console's own (ESC E clear = form feed; ESC e / ESC f cursor on/off dropped).
 * Test builds also copy every line to CONSOLE.TXT, which the emulator harness reads as Hatari's
 * console mirror is read on the Atari. */
#include "platos.h"
#include "platinput.h"
#include "amiga_sys.h"

#include <exec/memory.h>
#include <exec/interrupts.h>
#include <hardware/intbits.h>
#include <devices/timer.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/timer.h>
#include <workbench/startup.h>
#include <stabs.h>
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>

struct GfxBase *GfxBase;
struct Device  *TimerBase;
volatile ULONG  g_amiga_vbl;
ULONG           g_amiga_eclock_hz = 709379;

/* Started from Workbench, libnix's startup opens this console for the program's text: the first-start notice and
 * the converter's screen when the game runs CONVERT (it shares the console). Its default (the whole screen's width,
 * a few lines, WAIT) cut the converter's lines off and stayed open after the game. 180 lines fit a 200-line NTSC
 * Workbench; AUTO opens it only when something is written, CLOSE lets the player shut it. */
char const *__stdiowin = "CON:0/12/360/180/u6e/AUTO/CLOSE";

/* ---- the VERTB server ---- */
static void (* volatile s_hooks[4])(void);
static struct Interrupt s_vbl;

void amiga_vbl_c(void)
{
    g_amiga_vbl++;
    for (int i = 0; i < 4; i++) { void (*f)(void) = s_hooks[i]; if (f) f(); }
}
/* a VERTB server returns with Z set (d0 = 0) so the chain goes on, and A0 = the custom chips */
extern void amiga_vbl_entry(void);
__asm__(
"	.text\n"
"	.globl	_amiga_vbl_entry\n"
"_amiga_vbl_entry:\n"
"	jsr	_amiga_vbl_c\n"
"	lea	0xdff000,%a0\n"
"	moveq	#0,%d0\n"
"	rts\n");

int amiga_vbl_hook_add(void (*fn)(void))
{
    for (int i = 0; i < 4; i++) if (s_hooks[i] == fn) return 1;
    for (int i = 0; i < 4; i++) if (!s_hooks[i]) { s_hooks[i] = fn; return 1; }
    return 0;
}
void amiga_vbl_hook_remove(void (*fn)(void))
{
    for (int i = 0; i < 4; i++) if (s_hooks[i] == fn) s_hooks[i] = 0;
}

/* ---- console ---- */
#if !defined(U6E_RELEASE) || defined(U6E_BOT)        /* CONSOLE.TXT: the dev build's, and the bot's reports (tools/bot/u6bot.py) */
static BPTR s_conlog;
void amiga_con_mirror(const char *s) { if (s_conlog) Write(s_conlog, (APTR)s, (LONG)strlen(s)); }
#else
void amiga_con_mirror(const char *s) { (void)s; }
#endif

void plat_con_puts(const char *s)
{
    char out[256]; int n = 0;
    amiga_con_mirror(s);
    BPTR o = Output();
    if (!o) return;
    for (; *s; s++) {
        if (s[0] == 27 && s[1]) {                       /* VT-52: ESC E clears, the others are dropped */
            if (s[1] == 'E') out[n++] = '\f';
            s++;
        } else out[n++] = *s;
        if (n >= (int)sizeof out - 2) { Write(o, out, n); n = 0; }
    }
    if (n) Write(o, out, n);
}

long plat_con_getc(void)
{
    if (amiga_input_installed()) {                      /* the game owns the keyboard: its key ring */
        for (;;) { int k = plat_input_raw(); if (k) return ((long)((k >> 8) & 0xFF) << 16) | (k & 0xFF); WaitTOF(); }
    }
    BPTR in = Input();
    if (!in) return 27;
    unsigned char c = 27;
    SetMode(in, 1);                                     /* raw: one key, no Return needed */
    if (Read(in, &c, 1) != 1) c = 27;
    SetMode(in, 0);
    return c;
}

void plat_vsync(void)             { WaitTOF(); }
long plat_super(long (*fn)(void)) { return fn(); }       /* the custom chips answer in user mode */
void plat_set_drive(int d)        { (void)d; }

static BPTR s_our_dir;                                   /* a lock we made current, to free on the next change */
void plat_set_path(const char *path)
{
    char p[128]; int i = 0;
    for (; path[i] && i < (int)sizeof p - 1; i++) p[i] = path[i] == '\\' ? '/' : path[i];
    p[i] = 0;
    BPTR l = Lock((CONST_STRPTR)p, ACCESS_READ);
    if (!l) return;
    CurrentDir(l);
    if (s_our_dir) UnLock(s_our_dir);
    s_our_dir = l;
}
void plat_get_path(char *buf)     { if (!GetCurrentDirName((STRPTR)buf, 80)) buf[0] = 0; }
long plat_mem_largest(void)       { return (long)AvailMem(MEMF_ANY | MEMF_LARGEST); }

/* tail is a GEMDOS command tail ([length][text]); SystemTagList (-606) runs "cmd text" and waits */
long plat_exec(const char *cmd, const char *tail)
{
    char line[256]; int n = 0;
    line[n++] = '"';                                     /* quoted: a folder name may hold spaces */
    for (int i = 0; cmd[i] && n < 200; i++) line[n++] = cmd[i] == '\\' ? '/' : cmd[i];
    line[n++] = '"';
    if (tail && tail[0]) {
        line[n++] = ' ';
        for (int i = 0; i < (unsigned char)tail[0] && tail[1 + i] && n < (int)sizeof line - 1; i++) line[n++] = tail[1 + i];
    }
    line[n] = 0;
    return SystemTagList((CONST_STRPTR)line, NULL);
}

/* ---- startup ---- */
#define U6E_STACK (128UL * 1024UL)
static struct StackSwapStruct s_sss;
static jmp_buf s_exit_jb;
static int s_argc, s_result;
static char **s_argv;
extern int u6e_main(int argc, char **argv);

void plat_exit(void) { longjmp(s_exit_jb, 1); }

static void __attribute__((noinline, optimize("no-omit-frame-pointer"))) run_on_big_stack(void)
{
    StackSwap(&s_sss);
    if (!setjmp(s_exit_jb)) s_result = u6e_main(s_argc, s_argv);   /* touches only statics: sp has moved */
    StackSwap(&s_sss);
}

static struct timerequest s_treq;
static int s_timer_open, s_vbl_added;
static BPTR s_old_dir, s_prog_dir;

static void sys_close(void)
{
    if (s_vbl_added) { RemIntServer(INTB_VERTB, &s_vbl); s_vbl_added = 0; }
    if (s_timer_open) { CloseDevice((struct IORequest *)&s_treq); s_timer_open = 0; TimerBase = 0; }
    if (s_prog_dir) { CurrentDir(s_old_dir); UnLock(s_prog_dir); s_prog_dir = 0; }
    if (s_our_dir) { UnLock(s_our_dir); s_our_dir = 0; }
#if !defined(U6E_RELEASE) || defined(U6E_BOT)
    if (s_conlog) { Close(s_conlog); s_conlog = 0; }
#endif
    if (GfxBase) { CloseLibrary((struct Library *)GfxBase); GfxBase = 0; }
}

/* a line on the console, with calls every Kickstart has (PutStr came with 2.0); from the Workbench, wait so it can be read */
static void refuse(const char *s, int wb)
{
    BPTR o = Output(); LONG n = 0; while (s[n]) n++;
    if (o) { Write(o, (APTR)s, n); if (wb) Delay(400); }
}

#ifdef __mc68020__
/* The 68020 program on a 68000: say which one to start. In place of libnix's check of the same name, which shows an
 * alert with the number 00068020 and exits; it runs in its place in the start list (48), before the start code that
 * needs a 68020, so it opens dos.library itself. */
void __cpucheck(void)
{
    struct ExecBase *SysBase = *(struct ExecBase **)4;
    if (SysBase->AttnFlags & AFF_68020) return;
    struct DosLibrary *DOSBase = (struct DosLibrary *)OpenLibrary((CONST_STRPTR)"dos.library", 0);
    if (DOSBase) {
        static const char msg[] = "This program needs a 68020 or better.\nStart U6E68000 on this Amiga.\n";
        extern struct WBStartup *_WBenchMsg;
        BPTR o = _WBenchMsg ? Open((CONST_STRPTR)"CON:0/12/360/60/u6e", MODE_NEWFILE) : Output();
        if (o) { Write(o, (APTR)msg, sizeof msg - 1); if (_WBenchMsg) { Delay(400); Close(o); } }
        CloseLibrary((struct Library *)DOSBase);
    }
    exit(20);
}
ADD2INIT(__cpucheck, 48 - 128);
#endif
int main(int argc, char **argv)
{
    int wb = argc < 1;
    static char *wb_argv[2] = { (char *)"U6E", 0 };
    if (argc < 1) { argc = 1; argv = wb_argv; }          /* started from the Workbench */
    GfxBase = (struct GfxBase *)OpenLibrary((CONST_STRPTR)"graphics.library", 36);
    if (!GfxBase) { refuse("u6e needs Kickstart 2.0 or later.\n", wb); return 20; }
    atexit(sys_close);                                   /* first in, so it runs LAST: the music timer, input handler,
                                                            Paula and MIDI handlers (atexit too) stop before the timer
                                                            device and graphics.library they use are closed */
    if (OpenDevice((CONST_STRPTR)TIMERNAME, UNIT_ECLOCK, (struct IORequest *)&s_treq, 0) == 0) {
        s_timer_open = 1;
        TimerBase = s_treq.tr_node.io_Device;
        struct EClockVal ev; g_amiga_eclock_hz = ReadEClock(&ev);
    }
    s_vbl.is_Node.ln_Type = NT_INTERRUPT; s_vbl.is_Node.ln_Pri = 0;
    s_vbl.is_Node.ln_Name = (char *)"u6e frame";
    s_vbl.is_Code = (void (*)())amiga_vbl_entry;
    AddIntServer(INTB_VERTB, &s_vbl); s_vbl_added = 1;
    BPTR pd = GetProgramDir();
    if (pd && (s_prog_dir = DupLock(pd)) != 0) s_old_dir = CurrentDir(s_prog_dir);
#if !defined(U6E_RELEASE) || defined(U6E_BOT)
    s_conlog = Open((CONST_STRPTR)"CONSOLE.TXT", MODE_NEWFILE);
#endif
    s_argc = argc; s_argv = argv;
    UBYTE *stk = (UBYTE *)AllocMem(U6E_STACK, MEMF_ANY);
    if (stk) {
        s_sss.stk_Lower = stk; s_sss.stk_Upper = (ULONG)stk + U6E_STACK; s_sss.stk_Pointer = stk + U6E_STACK;
        run_on_big_stack();
        FreeMem(stk, U6E_STACK);
    } else if (!setjmp(s_exit_jb)) s_result = u6e_main(argc, argv);
    return s_result;                                     /* exit() runs the handlers, sys_close last */
}
