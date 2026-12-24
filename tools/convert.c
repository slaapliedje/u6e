// SPDX-License-Identifier: GPL-2.0-or-later
/* convert.c — CONVERT.TOS: builds the game's data on the Atari from the player's own DOS files, the
 * same packs the PC build makes (docs/design/first_boot_convert.md). The Amiga build (CONVERT, with
 * U6E_AMIGA) is the same program on AmigaDOS: see "The Amiga" below. It runs mksave, nuviesave and
 * mkworld in turn (linked in, their main()s renamed) on whichever game's files are in the folder.
 *
 *   CONVERT.TOS                 convert the files in the current folder, then wait for a key
 *   CONVERT.TOS D:\U6\GAME.PRG  (from the game, via shel_write) convert in that program's folder,
 *                               then start it again
 *   CONVERT.TOS -c              (from the game, via Pexec) convert here and return to the caller
 *
 * Output: SAVE.000, U6.PAK (every game's core pack has this name; the game knows which game it is from
 * the pack's magic) and, for Ultima VI, U6FE.PAK. U6.PAK is written as U6.TMP and renamed last, so a
 * reset part-way leaves no U6.PAK and the game asks to convert again. The tools' own messages go to
 * CONVERT.LOG; the screen shows a 40-column progress display.
 *
 * TOS calls used (named for verification):
 *   Bconout 3 (BIOS) — the screen, device 2 (console), with VT-52 codes, never redirected;
 *   Bconin 2 / Bconstat 1 (BIOS) — wait for a key;
 *   Dsetdrv 0x0E, Dsetpath 0x3B, Dfree 0x36, Fdelete 0x41, Frename 0x56, Malloc 0x48,
 *   Fdup 0x45 / Fforce 0x46 / Fclose 0x3E — put handle 1 back after CONVERT.LOG (GEMDOS);
 *   Supexec 38 (XBIOS) — _hz_200; AES appl_init 10, shel_write 121, appl_exit 19 (firstrun.h).
 *
 * The Amiga (docs/design/amiga_port.md, step 6): the game runs CONVERT -c itself (SystemTagList) and
 * waits, so only that form and the plain one are used. dos.library calls in place of the TOS ones:
 *   Write -48 to the console (Output() as the program started, before stdout became CONVERT.LOG; libnix
 *   never closes the handles it was given), in the console's ANSI codes (CSI row;col H, CSI K, form
 *   feed); SetMode -426 / WaitForChar -204 / Read -42 on Input() for a key;
 *   Lock -84 / Info -114 for the free space, DeleteFile -72, Rename -78, Examine -102 / ExNext -108 to
 *   empty STTMP, Open -30 / Close -36 for MENU.REQ; exec AvailMem -216 for the memory check.
 * The tools join paths as "./NAME", which AmigaDOS does not read: cv_amiga.h (forced into every file
 * of this build) sends their fopen through cv_fopen, which drops the "./". mkworld also writes the
 * ECS's 32 colours here (U6.TMP.ecs, renamed U6ECS.PAK); the Atari's CONVERT.TOS does not. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef U6E_AMIGA
#include <osbind.h>
#else
#include <exec/memory.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#endif
#include "firstrun.h"

int mksave_main(int, char **);
int nuviesave_main(int, char **);
int mkworld_main(int, char **);
int st2dos_main(int, char **);

/* ---- screen: BIOS console output, VT-52 positioning, 40 columns (ST low resolution) ---- */
#ifndef U6E_AMIGA
static void put(const char *s) { while (*s) Bconout(2, (unsigned char)*s++); }
static void at(int row, int col) { Bconout(2, 27); Bconout(2, 'Y'); Bconout(2, 32 + row); Bconout(2, 32 + col); }
static void clear_eol(void) { Bconout(2, 27); Bconout(2, 'K'); }
#else
/* The Amiga: a small buffer written to the console (Write, dos.library -48) at each flush; the ANSI
 * codes of the AmigaDOS console */
static BPTR g_con;
static char g_cbuf[160];
static int  g_cn;
static void con_flush(void) { if (g_cn && g_con) Write(g_con, g_cbuf, g_cn); g_cn = 0; }
static void Bconout_(int c) { g_cbuf[g_cn++] = (char)c; if (g_cn == (int)sizeof g_cbuf) con_flush(); }
#define Bconout(dev, c) Bconout_(c)
static void put(const char *s) { while (*s) Bconout(2, (unsigned char)*s++); }
static void at(int row, int col)                 /* CSI row;col H, 1-based */
{
    char b[12]; int n = 0;
    b[n++] = 27; b[n++] = '[';
    if (row + 1 >= 10) b[n++] = (char)('0' + (row + 1) / 10);
    b[n++] = (char)('0' + (row + 1) % 10); b[n++] = ';';
    if (col + 1 >= 10) b[n++] = (char)('0' + (col + 1) / 10);
    b[n++] = (char)('0' + (col + 1) % 10); b[n++] = 'H';
    for (int i = 0; i < n; i++) Bconout(2, b[i]);
}
static void clear_eol(void) { Bconout(2, 27); Bconout(2, '['); Bconout(2, 'K'); }
#endif
static void put_num(long v, int width)
{
    char b[12]; int n = 0;
    if (v < 0) v = 0;
    do { b[n++] = (char)('0' + v % 10); v /= 10; } while (v && n < 11);
    while (width-- > n) Bconout(2, ' ');
    while (n) Bconout(2, b[--n]);
}
static void put_time(long s)                  /* m:ss */
{
    put_num(s / 60, 0); Bconout(2, ':'); Bconout(2, (char)('0' + s % 60 / 10)); Bconout(2, (char)('0' + s % 10));
}
#ifndef U6E_AMIGA
static void wait_key(void)
{
    while (Bconstat(2)) (void)Bconin(2);      /* drop keys pressed during the run */
    (void)Bconin(2);
}
#else
static void wait_key(void)                    /* raw mode: one key, no Return (SetMode -426) */
{
    con_flush();
    BPTR in = Input();
    if (!in) return;
    char c;
    SetMode(in, 1);
    while (WaitForChar(in, 0)) if (Read(in, &c, 1) != 1) break;   /* drop keys pressed during the run */
    (void)Read(in, &c, 1);
    SetMode(in, 0);
}
#endif

/* ---- progress: each stage's share of the run, as its time in tenths of a second on an 8 MHz ST
 *      (measured 2026-12-10 in Hatari, a 4 MB ST from the DOS files; "ST files" from the floppies earlier) ---- */
typedef struct { const char *label; int weight; } stage_t;
static const stage_t STAGES_U6[] = {
    { "ST files", 150 }, { "Save template", 79 }, { "Object lists", 5 }, { "Map and objects", 22 }, { "Tiles", 131 },
    { "Indoor map", 189 }, { "World tables", 79 }, { "Main menu", 22 }, { "Intro scenes", 152 },
    { "Scroll", 2 }, { "Intro: TV", 43 }, { "Intro: moongate", 25 }, { "Portraits", 16 },
    { "Intro text", 200 }, { "Gypsy", 63 }, { "Woods", 28 }, { "Storm", 68 }, { "Stones", 30 },
    { "Into the gate", 71 }, { "Gargoyles", 43 }, { "Vellum", 23 }, { "Font", 5 }, { "Logos", 61 },
    { "Ending", 57 }, { "Pointer", 1 }, { "Portrait lines", 2912 }, { "Colour tables", 1 },
    { "Portrait palettes", 630 }, { "Books", 6 }, { "ST tiles", 116 }, { 0, 0 } };
static const stage_t STAGES_SE[] = {
    { "Save template", 30 }, { "Object lists", 5 }, { "Map and objects", 27 }, { "Tiles", 119 }, { "Indoor map", 37 },
    { "World tables", 81 }, { "Colour tables", 1 }, { "Portrait palettes", 1 }, { "Books", 1 }, { "Portraits", 108 },
    { "Conversation art", 845 }, { "ST tiles", 115 }, { 0, 0 } };
static const stage_t STAGES_MD[] = {
    { "Save template", 44 }, { "Object lists", 5 }, { "Map and objects", 38 }, { "Tiles", 119 }, { "Indoor map", 56 },
    { "World tables", 79 }, { "Colour tables", 1 }, { "Portrait palettes", 1 }, { "Books", 8 }, { "Portraits", 116 },
    { "Conversation art", 318 }, { "ST tiles", 115 }, { 0, 0 } };   /* (2026-12-11: with the scenes, 13h) */

static const stage_t *g_stages;
static int  g_total, g_done_w, g_cur = -1, g_finished;
#ifndef U6E_AMIGA
static long g_stdout = -1;                     /* handle 1 before it was pointed at CONVERT.LOG */
#endif
static long g_t0, g_last_draw, g_est_s;
static const char *g_label = "";

static long elapsed_s(void) { return (fr_ticks() - g_t0) / 200; }

static void draw_status(void)
{
    long el = elapsed_s();
    int pct = g_total ? (int)((long)g_done_w * 100 / g_total) : 0;
    at(5, 1); put(g_label); clear_eol();
    at(7, 1); Bconout(2, '[');
    for (int i = 0; i < 30; i++) Bconout(2, i < pct * 30 / 100 ? '#' : '.');
    put("] "); put_num(pct, 3); Bconout(2, '%');
    at(9, 1); put("Elapsed "); put_time(el); clear_eol();
    at(10, 1);
    long left = -1;
    if (pct >= 10) left = el * (100 - pct) / pct;     /* from the run so far */
    else if (g_est_s > 0) left = g_est_s - el;        /* from the speed probe until then */
    if (left >= 0) { put("About "); put_time(left < 0 ? 0 : left); put(" left"); }
    clear_eol();
#ifdef U6E_AMIGA
    con_flush();
#endif
    g_last_draw = fr_ticks();
}

void cv_step(const char *label)
{
    if (g_cur >= 0) g_done_w += g_stages[g_cur].weight;
    g_cur = -1;
    for (int i = 0; g_stages[i].label; i++)
        if (!strcmp(g_stages[i].label, label)) { g_cur = i; break; }
    g_label = label;
    printf("== %s at %ld.%02ld s\n", label, (fr_ticks() - g_t0) / 200, (fr_ticks() - g_t0) % 200 / 2);
    fflush(stdout);
    draw_status();
}

void cv_tick(void) { if (fr_ticks() - g_last_draw >= 200) draw_status(); }

/* point handle 1 back where it was (Fforce 0x46): under MiNT a program started with shel_write
 * inherits our handles, and the game's console lines would go on into CONVERT.LOG */
static void restore_stdout(void)
{
    fflush(stdout);
#ifndef U6E_AMIGA
    if (g_stdout >= 0) { Fforce(1, (short)g_stdout); Fclose((short)g_stdout); g_stdout = -1; }
#endif
}

/* the screen when something stopped the run (a tool failed or called exit()) */
static void on_exit_screen(void)
{
    restore_stdout();
    if (g_finished) return;
#ifndef U6E_AMIGA
    Fdelete("U6.TMP");
#else
    DeleteFile((CONST_STRPTR)"U6.TMP"); DeleteFile((CONST_STRPTR)"U6.TMP.ecs");
#endif
    at(12, 1); put("Conversion stopped at:"); clear_eol();
    at(13, 1); put(g_label); clear_eol();
    at(15, 1); put("See CONVERT.LOG for why."); clear_eol();
    at(17, 1); put("Press a key."); clear_eol();
    wait_key();
}

static int fail(const char *a, const char *b)
{
    put("\r\n "); put(a); if (b) put(b); put("\r\n\r\n Press a key.\r\n");
    g_finished = 1; wait_key(); return 1;
}

#ifndef U6E_AMIGA
/* change to the folder of path "D:\DIR\FILE" (Dsetdrv 0x0E, Dsetpath 0x3B) */
static void chdir_to_file(const char *path)
{
    char dir[128]; int cut = -1, n = (int)strlen(path);
    if (n >= (int)sizeof dir) return;
    for (int i = 0; i < n; i++) if (path[i] == '\\' || path[i] == ':') cut = i;
    if (cut < 0) return;
    if (path[1] == ':') Dsetdrv((path[0] & ~0x20) - 'A');
    if (path[cut] == ':') return;
    memcpy(dir, path, (size_t)cut); dir[cut] = 0;
    Dsetpath(dir[1] == ':' ? dir + 2 : dir);
}
#else
/* ---- the Amiga's file and memory calls ---- */
static void chdir_to_file(const char *path) { (void)path; }   /* the game runs us in its folder */
static void Fdelete(const char *f) { DeleteFile((CONST_STRPTR)f); }
static long Frename(int z, const char *from, const char *to) { (void)z; return Rename((CONST_STRPTR)from, (CONST_STRPTR)to) ? 0 : -1; }
static long free_kb(void)                     /* the current folder's volume (Lock -84, Info -114), or -1 */
{
    long kb = -1;
    BPTR l = Lock((CONST_STRPTR)"", ACCESS_READ);
    struct InfoData *id = (struct InfoData *)AllocVec(sizeof *id, MEMF_ANY | MEMF_CLEAR);
    if (l && id && Info(l, id)) {
        unsigned long bpb = (unsigned long)id->id_BytesPerBlock, fb = (unsigned long)(id->id_NumBlocks - id->id_NumBlocksUsed);
        kb = (long)(bpb >= 1024 ? fb * (bpb / 1024) : fb / (1024 / (bpb ? bpb : 1)));
    }
    if (id) FreeVec(id);
    if (l) UnLock(l);
    return kb;
}
static long file_kb(const char *name)
{
    FILE *f = fopen(name, "rb"); if (!f) return 0;
    fseek(f, 0, SEEK_END); long n = ftell(f); fclose(f);
    return n > 0 ? n / 1024 : 0;
}
static void empty_sttmp(void)                 /* delete STTMP's files, then the folder (Examine -102, ExNext -108) */
{
    struct FileInfoBlock *fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL);
    for (int guard = 0; fib && guard < 1000; guard++) {
        char f[160]; f[0] = 0;
        BPTR l = Lock((CONST_STRPTR)"STTMP", ACCESS_READ);
        if (!l) break;
        if (Examine(l, fib) && ExNext(l, fib)) { strcpy(f, "STTMP/"); strcat(f, (const char *)fib->fib_FileName); }   /* a name is under 108 */
        UnLock(l);
        if (!f[0] || !DeleteFile((CONST_STRPTR)f)) break;
    }
    if (fib) FreeDosObject(DOS_FIB, fib);
    DeleteFile((CONST_STRPTR)"STTMP");
}
#endif

#ifdef U6E_AMIGA
/* the tools' recursion and big locals need more than a Shell's 4 KB stack: libnix's stack swap */
extern void __stkinit(void);
void *__stkinit_ref = __stkinit;
unsigned long __stack = 128UL * 1024UL;
/* started from the Workbench: libnix opens this console window (AUTO: only once written to) */
char const *__stdiowin = "CON:0/12/360/180/u6e: converting/AUTO/CLOSE";   /* (fits a 200-line NTSC Workbench) */
#endif

int main(int argc, char **argv)
{
    const char *game_prg = NULL; int child = 0;
    if (argc > 1 && !strcmp(argv[1], "-c")) child = 1;
    else if (argc > 1) { game_prg = argv[1]; chdir_to_file(game_prg); }

#ifndef U6E_AMIGA
    Bconout(2, 27); Bconout(2, 'E');                /* clear, home */
    Bconout(2, 27); Bconout(2, 'f');                /* cursor off */
#else
    g_con = Output();
    put("\f\033[0 p");                              /* clear (form feed), cursor off */
#endif
    int g = fr_detect_game();
    if (g == FR_NONE)
        return fail("No game files here. Copy your", "\r\n DOS Ultima VI, Savage Empire or\r\n Martian Dreams files to this folder,\r\n or your ST Ultima VI disks to a\r\n folder named ST here, first.");
    at(1, 1); put(fr_game_name(g)); put(": converting");
    at(2, 1); put("the DOS files. This is done once.");

    const char *miss[24];
    if (fr_missing(g, miss, 24)) {
        at(4, 1); put("These files are missing:\r\n");
        for (int i = 0; miss[i]; i++) { put("  "); put(miss[i]); put("\r\n"); }
        return fail("Copy them here and run again.", NULL);
    }

    /* disk space: what the outputs need, less what an earlier, interrupted run already wrote */
#ifndef U6E_AMIGA
    _DISKINFO di;
    if (Dfree(&di, 0) == 0) {
        unsigned long cl = di.b_secsiz * di.b_clsiz;           /* bytes per cluster; no 32-bit overflow */
        long kb = (long)(cl >= 1024 ? di.b_free * (cl / 1024) : di.b_free / (1024 / (cl ? cl : 1)));
        static const char *const OLD[] = { "SAVE.000", "U6FE.PAK", "U6.TMP", 0 };
        for (int i = 0; OLD[i]; i++) {
            _DTA *o = Fgetdta(), dta; Fsetdta(&dta);
            if (Fsfirst(OLD[i], 0) == 0) kb += dta.dta_size / 1024;
            Fsetdta(o);
        }
        if (kb < fr_need_kb(g)) {
            at(4, 1); put("Not enough disk space: needs ");
            put_num(fr_need_kb(g), 0); put(" KB,"); at(5, 1); put("only "); put_num(kb, 0); put(" KB free.");
            return fail("", NULL);
        }
    }
    if ((long)Malloc(-1L) < 1100L * 1024L)
        return fail("Not enough memory: the conversion", "\r\n needs about 1.2 MB free.");
#else
    {   long kb = free_kb();
        if (kb >= 0) {
            kb += file_kb("SAVE.000") + file_kb("U6FE.PAK") + file_kb("U6.TMP");
            if (kb < fr_need_kb(g)) {
                at(4, 1); put("Not enough disk space: needs ");
                put_num(fr_need_kb(g), 0); put(" KB,"); at(5, 1); put("only "); put_num(kb, 0); put(" KB free.");
                return fail("", NULL);
            }
        }
    }
    if ((long)AvailMem(MEMF_ANY) < 1100L * 1024L)   /* in pieces: the biggest block is the 400 KB tileset */
        return fail("Not enough memory: the conversion", "\r\n needs about 1.2 MB free.");
#endif

    atexit(on_exit_screen);
#ifndef U6E_AMIGA
    g_stdout = Fdup(1);                             /* Fdup 0x45: keep handle 1 to put back */
#endif
    if (!freopen("CONVERT.LOG", "w", stdout)) return fail("Cannot write CONVERT.LOG.", NULL);
    setvbuf(stdout, NULL, _IOFBF, 4096);
    g_stages = g == FR_U6 ? (fr_is_st() ? STAGES_U6 : STAGES_U6 + 1) : g == FR_SE ? STAGES_SE : STAGES_MD;
    for (int i = 0; g_stages[i].label; i++) g_total += g_stages[i].weight;
#ifndef U6E_AMIGA
    g_est_s = fr_estimate_s(g, fr_speed());
#else
    { long sp = fr_speed(); g_est_s = fr_estimate_s(g, sp); printf("speed probe %ld, estimate %ld s\n", sp, g_est_s); }
#endif
    g_t0 = fr_ticks();
    at(15, 1); put("Messages: CONVERT.LOG");
#ifdef U6E_AMIGA
    con_flush();
#endif

    if (g != FR_U6) setenv("MKWORLD_GAME", g == FR_SE ? "savage" : "martian", 1);
    int rc, st = fr_is_st();
    char *src = st ? "STTMP" : ".";
    if (st) { cv_step("ST files"); char *a[] = { "st2dos", "ST", "STTMP", 0 }; rc = st2dos_main(3, a); if (rc) exit(rc); }
    cv_step("Save template");
    { char *a[] = { "mksave", src, "SAVE.000", 0 }; rc = mksave_main(3, a); }
    if (rc) exit(rc);
    cv_step("Object lists");
    { char *a[] = { "nuviesave", "SAVE.000", "CV_OBB.TMP", "CV_OBL.TMP", "CV_INV.TMP", 0 }; rc = nuviesave_main(5, a); }
    if (rc) exit(rc);
    /* every game from its new-game state, as `make world`, `world-se` and `world-md` do. (Until 2026-12-24 SE and MD passed the actor
     * list alone, an old form mkworld no longer took: their packs began at (0,0) at noon with the map's plain objects.) */
    { char *a[] = { "mkworld", src, "U6.TMP", "0", "0", "CV_OBB.TMP", "CV_OBL.TMP", "CV_INV.TMP", 0 }; rc = mkworld_main(8, a); }
    if (rc) exit(rc);
    fflush(stdout);

    Fdelete("U6.PAK");
    if (Frename(0, "U6.TMP", "U6.PAK") != 0) { g_label = "Renaming U6.TMP"; exit(2); }
#ifdef U6E_AMIGA
    Fdelete("U6ECS.PAK"); Frename(0, "U6.TMP.ecs", "U6ECS.PAK");   /* the ECS's 32 colours (mkworld write_ecs32) */
#endif
    Fdelete("CV_OBB.TMP"); Fdelete("CV_OBL.TMP"); Fdelete("CV_INV.TMP");
    if (st) { static const char *const KEEP[] = { "CONVERSE.A", "CONVERSE.B", "PORTRAIT.A", "PORTRAIT.B", 0 };   /* the game reads these itself */
#ifndef U6E_AMIGA
        for (int i = 0; KEEP[i]; i++) { char from[32]; strcpy(from, "STTMP\\"); strcat(from, KEEP[i]); Fdelete(KEEP[i]); Frename(0, from, KEEP[i]); }
        static _DTA d; _DTA *o = Fgetdta(); Fsetdta(&d);                      /* the DOS-shaped files were only for this */
        while (Fsfirst("STTMP\\*.*", 0) == 0) { char f[32]; strcpy(f, "STTMP\\"); strcat(f, d.dta_name); if (Fdelete(f) != 0) break; }
        Fsetdta(o); Ddelete("STTMP"); }
    {   long fh = Fcreate("MENU.REQ", 0);               /* Fcreate 0x3C: boot to the intro and title menu */
        if (fh >= 0) { Fwrite((short)fh, 1, "1"); Fclose((short)fh); } }
#else
        for (int i = 0; KEEP[i]; i++) { char from[32]; strcpy(from, "STTMP/"); strcat(from, KEEP[i]); Fdelete(KEEP[i]); Frename(0, from, KEEP[i]); }
        empty_sttmp(); }
    {   BPTR fh = Open((CONST_STRPTR)"MENU.REQ", MODE_NEWFILE);   /* boot to the intro and title menu */
        if (fh) { Write(fh, (APTR)"1", 1); Close(fh); } }
#endif
    g_finished = 1;
    g_done_w = g_total; g_label = "Done"; draw_status();
    printf("== done in %ld s\n", elapsed_s());
    restore_stdout();

    if (child) return 0;                            /* the game Pexec'd us and carries on booting */
    if (game_prg && fr_appl_init()) {               /* start the game again once we exit */
        char tail[2] = { 0, 0 };
        fr_shel_write(1, game_prg, tail);
        fr_appl_exit();
        at(12, 1); put("Starting the game...");
        return 0;
    }
    at(12, 1); put("Finished. Press a key.");
    wait_key();
    return 0;
}
