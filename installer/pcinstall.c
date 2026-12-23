// SPDX-License-Identifier: GPL-2.0-or-later
/* pcinstall.c: the PC installer (docs/design/pc_installer.md). Runs on the player's PC, finds their DOS
 * games, converts them there with the converter's own code (mksave, nuviesave, mkworld: the packs are
 * CONVERT.TOS's byte for byte) and copies what the Atari needs onto a mounted card.
 *
 *   u6e-install                       asks everything
 *   u6e-install --game u6|se|md --from DIR --to DIR --machine st|tt|card|all [--programs DIR] [--yes]
 *
 * It holds no game data and none of the Atari programs: those lie beside it, in the release zip's folders
 * ULTIMA6, SAVAGE and MARTIAN. The DOS files are only read. On the card it writes only the files it lists
 * (the program, the packs, SAVE.000 and so on), never the player's saves or settings.
 *
 * Each conversion runs in a process of its own (this program again, with --convert): the tools are written
 * to run once and call exit() on an error. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <dirent.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <windows.h>
#include <process.h>
#include <direct.h>
#define SEP '\\'
#define MKDIR(p) _mkdir(p)
#define CHDIR(p) _chdir(p)
#else
#include <unistd.h>
#include <sys/wait.h>
#include <sys/statvfs.h>
#ifdef __APPLE__
#include <sys/param.h>
#include <sys/mount.h>
#include <mach-o/dyld.h>
#else
#include <sys/vfs.h>
#endif
#define SEP '/'
#define MKDIR(p) mkdir(p, 0755)
#define CHDIR(p) chdir(p)
#endif

int mksave_main(int, char **);
int nuviesave_main(int, char **);
int mkworld_main(int, char **);
void cv_step(const char *label) { printf("== %s\n", label); }   /* (into CONVERT.LOG) */
void cv_tick(void) {}

#define PATHMAX 1024
enum { U6, SE, MD, NGAMES };
static const struct {
    const char *key, *name, *folder, *env; long out_kb;
    const char *core[24];                       /* what a conversion cannot do without (firstrun.h's lists) */
} GAME[NGAMES] = {
    { "u6", "Ultima VI", "ULTIMA6", NULL, 4400,
      { "MAP", "CHUNKS", "LZOBJBLK", "LZDNGBLK", "MAPTILES.VGA", "OBJTILES.VGA", "TILEINDX.VGA", "MASKTYPE.VGA", "TILEFLAG",
        "BASETILE", "ANIMDATA", "SCHEDULE", "U6PAL", "LOOK.LZD", "U6.CH", "PAPER.BMP", "PALETTES.INT",
        "CONVERSE.A", "CONVERSE.B", "PORTRAIT.A", "PORTRAIT.B", 0 } },
    { "se", "Savage Empire", "SAVAGE", "savage", 4400,
      { "SAVAGE.EXE", "MAP", "CHUNKS", "LZOBJBLK", "LZDNGBLK", "MAPTILES.VGA", "OBJTILES.VGA", "TILEINDX.VGA", "MASKTYPE.VGA", "TILEFLAG",
        "BASETILE", "ANIMDATA", "SCHEDULE", "SEPAL", "LOOK.LZC", "SAVAGE.FNT", "TALK.LZC", 0 } },
    { "md", "Martian Dreams", "MARTIAN", "martian", 6200,
      { "MARTIAN.EXE", "MAP", "CHUNKS", "LZOBJBLK", "LZDNGBLK", "MAPTILES.VGA", "OBJTILES.VGA", "TILEINDX.VGA", "MASKTYPE.VGA", "TILEFLAG",
        "BASETILE", "ANIMDATA", "SCHEDULE", "MDPAL", "LOOK.LZC", "FONTS.LZC", "TALK.LZC", 0 } } };
static const struct { const char *key, *prg, *name; } MACHINE[] = {
    { "st",   "GAMEST.PRG", "ST, STE, Mega ST or Mega STE (4 MB)" },
    { "tt",   "GAME.PRG",   "TT, Falcon, or a 68020+ with a graphics card" },
    { "card", "GAMEVC.PRG", "graphics card on a 68000" },
    { "all",  NULL,         "not sure: copy all three programs" } };
enum { NMACH = 4 };
/* Ultima VI's own files that the game reads as they are */
static const char *const U6_KEEP[] = { "CONVERSE.A", "CONVERSE.B", "PORTRAIT.A", "PORTRAIT.B", "MIDI.DAT", 0 };

static int g_yes;                               /* --yes: no questions */
static char g_self[PATHMAX], g_pkg[PATHMAX];    /* this program; the folder with ULTIMA6, SAVAGE, MARTIAN */

/* ---- paths and files ---------------------------------------------------------------------------- */
static void join(char *out, const char *a, const char *b)
{
    size_t n = strlen(a);
    int bar = n && (a[n - 1] == '/' || a[n - 1] == '\\');
    if (snprintf(out, PATHMAX, "%s%s%s", a, bar || !n ? "" : (char[2]){ SEP, 0 }, b) >= PATHMAX) {
        fprintf(stderr, "A folder's name is too long: %s\n", a); exit(1); }
}
static int is_dir(const char *p)  { struct stat s; return stat(p, &s) == 0 && S_ISDIR(s.st_mode); }
static int is_file(const char *p) { struct stat s; return stat(p, &s) == 0 && S_ISREG(s.st_mode); }
static int same_name(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) if (toupper((unsigned char)*a) != toupper((unsigned char)*b)) return 0;
    return *a == *b;
}
/* dir's file of this name in any case (a copy on Linux or a Mac may have small letters); 1 = found */
static int find_file(const char *dir, const char *name, char *out)
{
    char p[PATHMAX]; join(p, dir, name);
    if (is_file(p)) { strcpy(out, p); return 1; }
    DIR *d = opendir(dir); struct dirent *e; int ok = 0;
    if (!d) return 0;
    while (!ok && (e = readdir(d))) if (same_name(e->d_name, name)) { join(p, dir, e->d_name); if (is_file(p)) { strcpy(out, p); ok = 1; } }
    closedir(d);
    return ok;
}
/* copy, then read both back and compare: a worn card or a full one shows here, not on the Atari. The
 * copy gets its name last, so a card pulled out early holds no half file under it */
static int copy_file(const char *from, const char *to)
{
    static unsigned char a[65536], b[65536];
    char tmp[PATHMAX]; size_t n, m; int ok = 1;
    snprintf(tmp, sizeof tmp, "%s", to);
    char *dot = strrchr(tmp, '.'), *bar = strrchr(tmp, SEP);
    if (dot && dot > bar) strcpy(dot, ".$$$"); else if (strlen(tmp) + 5 < sizeof tmp) strcat(tmp, ".$$$");
    FILE *i = fopen(from, "rb"), *o = i ? fopen(tmp, "wb") : NULL;
    if (!i || !o) { printf("\n  Cannot %s %s: %s\n", i ? "write" : "read", i ? to : from, strerror(errno)); if (i) fclose(i); return 0; }
    while (ok && (n = fread(a, 1, sizeof a, i)) > 0) ok = fwrite(a, 1, n, o) == n;
    if (ferror(i)) ok = 0;
    if (fclose(o) != 0) ok = 0;
    rewind(i);
    if (ok) {
        o = fopen(tmp, "rb");
        do { n = fread(a, 1, sizeof a, i); m = o ? fread(b, 1, sizeof b, o) : 0; if (n != m || memcmp(a, b, n)) ok = 0; } while (ok && n);
        if (o) fclose(o);
    }
    fclose(i);
    if (ok) { remove(to); ok = rename(tmp, to) == 0; }
    if (!ok) { printf("\n  %s was not written properly (is the card full?)\n", to); remove(tmp); }
    return ok;
}
static void empty_dir(const char *dir)          /* our own temporary folder: its files, then itself */
{
    DIR *d = opendir(dir); struct dirent *e; char p[PATHMAX];
    if (!d) return;
    while ((e = readdir(d))) { join(p, dir, e->d_name); if (is_file(p)) remove(p); }
    closedir(d);
#ifdef _WIN32
    _rmdir(dir);
#else
    rmdir(dir);
#endif
}
static int make_temp(char *out)
{
#ifdef _WIN32
    char t[MAX_PATH]; if (!GetTempPathA(sizeof t, t)) return 0;
    snprintf(out, PATHMAX, "%su6e-%lu", t, (unsigned long)GetCurrentProcessId());
    return MKDIR(out) == 0;
#else
    const char *t = getenv("TMPDIR"); snprintf(out, PATHMAX, "%s/u6e-XXXXXX", t && *t ? t : "/tmp");
    return mkdtemp(out) != NULL;
#endif
}

/* ---- the card ----------------------------------------------------------------------------------- */
/* free space in KB (-1 unknown), and whether plain TOS can read its file system: it knows FAT12 and
 * FAT16 only (FAT32 needs MagiC or MiNT). FAT16 is told from FAT32 by its cluster count, under 65525 */
enum { FS_UNKNOWN, FS_FAT16, FS_FAT32, FS_EXFAT, FS_OTHER };
static long card_info(const char *dir, int *fs)
{
    *fs = FS_UNKNOWN;
#ifdef _WIN32
    char root[MAX_PATH], full[MAX_PATH], type[32] = ""; ULARGE_INTEGER fr;
    if (!GetFullPathNameA(dir, sizeof full, full, NULL) || !GetVolumePathNameA(full, root, sizeof root)) return -1;
    if (GetVolumeInformationA(root, NULL, 0, NULL, NULL, NULL, type, sizeof type))
        *fs = !strcmp(type, "FAT") || !strcmp(type, "FAT16") || !strcmp(type, "FAT12") ? FS_FAT16 : !strcmp(type, "FAT32") ? FS_FAT32 : !strcmp(type, "exFAT") ? FS_EXFAT : FS_OTHER;
    return GetDiskFreeSpaceExA(root, &fr, NULL, NULL) ? (long)(fr.QuadPart / 1024 > 0x7fffffff ? 0x7fffffff : fr.QuadPart / 1024) : -1;
#else
    struct statfs s; if (statfs(dir, &s) != 0) return -1;
#ifdef __APPLE__
    *fs = !strcmp(s.f_fstypename, "msdos") ? (s.f_blocks < 65525 ? FS_FAT16 : FS_FAT32) : !strcmp(s.f_fstypename, "exfat") ? FS_EXFAT : FS_OTHER;
#else
    unsigned long t = (unsigned long)s.f_type & 0xffffffffUL;
    *fs = t == 0x4d44 ? (s.f_blocks < 65525 ? FS_FAT16 : FS_FAT32) : t == 0x2011bab0UL ? FS_EXFAT : FS_OTHER;
#endif
    unsigned long long kb = (unsigned long long)s.f_bavail * (unsigned long long)s.f_bsize / 1024;
    return (long)(kb > 0x7fffffff ? 0x7fffffff : kb);
#endif
}
static const char *fs_name(int fs) { return fs == FS_FAT16 ? "FAT16" : fs == FS_FAT32 ? "FAT32" : fs == FS_EXFAT ? "exFAT" : fs == FS_OTHER ? "not FAT" : "?"; }

/* a card's name, to tell it by: Windows lists only drive letters (elsewhere the name is in the folder's) */
static const char *card_label(const char *dir)
{
#ifdef _WIN32
    static char l[80]; l[0] = ' '; l[1] = 0;
    if (GetVolumeInformationA(dir, l + 1, sizeof l - 1, NULL, NULL, NULL, NULL, 0) && l[1]) return l;
#endif
    (void)dir; return "";
}
/* mounted cards to offer: Windows' removable drives, what Linux and macOS mount for the user */
static int list_cards(char out[][PATHMAX], int cap)
{
    int n = 0;
#ifdef _WIN32
    DWORD m = GetLogicalDrives();
    for (int i = 2; i < 26 && n < cap; i++) {
        char r[4] = { (char)('A' + i), ':', '\\', 0 };
        if ((m >> i & 1) && GetDriveTypeA(r) == DRIVE_REMOVABLE && is_dir(r)) strcpy(out[n++], r); }
#else
    char base[3][PATHMAX]; int nb = 0;
#ifdef __APPLE__
    strcpy(base[nb++], "/Volumes");
#else
    const char *u = getenv("USER");
    if (u) { snprintf(base[nb++], PATHMAX, "/run/media/%s", u); snprintf(base[nb++], PATHMAX, "/media/%s", u); }
#endif
    for (int b = 0; b < nb; b++) {
        DIR *d = opendir(base[b]); struct dirent *e;
        if (!d) continue;
        while (n < cap && (e = readdir(d))) {
            int fs; if (e->d_name[0] == '.') continue;
            join(out[n], base[b], e->d_name);
            if (!is_dir(out[n]) || access(out[n], W_OK) != 0) continue;
            card_info(out[n], &fs);
            if (fs == FS_FAT16 || fs == FS_FAT32 || fs == FS_EXFAT) n++; }   /* (not the PC's own disks) */
        closedir(d); }
#endif
    return n;
}

/* ---- the DOS games ------------------------------------------------------------------------------ */
static int missing_core(int g, const char *dir, int say)
{
    char p[PATHMAX]; int n = 0;
    for (int i = 0; GAME[g].core[i]; i++) if (!find_file(dir, GAME[g].core[i], p)) { if (say) printf("    %s\n", GAME[g].core[i]); n++; }
    return n;
}
static int game_in(const char *dir)             /* which game's DOS files lie here, or -1 */
{
    char p[PATHMAX];
    if (!find_file(dir, "MAP", p) || !find_file(dir, "CHUNKS", p)) return -1;
    if (find_file(dir, "SAVAGE.EXE", p))  return SE;
    if (find_file(dir, "MARTIAN.EXE", p)) return MD;
    return find_file(dir, "U6.CH", p) ? U6 : -1;
}
static int g_seen;
static void search(const char *dir, int depth, char found[NGAMES][PATHMAX])
{
    int g = game_in(dir);
    if (g >= 0) { if (!found[g][0] && !missing_core(g, dir, 0)) strcpy(found[g], dir); return; }
    if (depth <= 0) return;
    DIR *d = opendir(dir); struct dirent *e;
    if (!d) return;
    while ((e = readdir(d)) && g_seen < 20000) {
        char p[PATHMAX];
        if (e->d_name[0] == '.' || strlen(dir) + strlen(e->d_name) + 2 >= PATHMAX) continue;
        join(p, dir, e->d_name);
        if (is_dir(p)) { g_seen++; search(p, depth - 1, found); } }
    closedir(d);
}
static void search_usual(char found[NGAMES][PATHMAX])   /* where GOG, Galaxy and Heroic put them */
{
    char p[PATHMAX];
#ifdef _WIN32
    static const char *const AT[] = { "C:\\GOG Games", "D:\\GOG Games", "E:\\GOG Games", "C:\\Program Files (x86)\\GOG Galaxy\\Games",
        "C:\\Program Files\\GOG Galaxy\\Games", "D:\\GOG Galaxy\\Games", "C:\\GOG", "D:\\GOG", "C:\\Games", "D:\\Games", 0 };
    for (int i = 0; AT[i]; i++) { g_seen = 0; search(AT[i], 3, found); }
    const char *h = getenv("USERPROFILE"); static const char *const HOMES[] = { "Games", "GOG Games", 0 };
#else
    const char *h = getenv("HOME");
    static const char *const HOMES[] = { "Games", "GOG Games", ".wine/drive_c/GOG Games", "Applications", 0 };
#ifdef __APPLE__
    g_seen = 0; search("/Applications", 6, found);
#endif
#endif
    for (int i = 0; h && HOMES[i]; i++) { join(p, h, HOMES[i]); g_seen = 0; search(p, 4, found); }
}

/* ---- questions ---------------------------------------------------------------------------------- */
static void ask(const char *what, char *out, int cap)
{
    printf("%s", what); fflush(stdout);
#ifdef _WIN32
    /* typed at a console: as Unicode, then into the code page the file calls use (fgets gives the console's own
     * older one, and a folder with an accent in its name is not found) */
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE); DWORD mode, n = 0; WCHAR w[1024];
    if (GetConsoleMode(in, &mode)) {
        if (!ReadConsoleW(in, w, 1023, &n, NULL) || !n) { printf("\n"); exit(1); }
        out[WideCharToMultiByte(CP_ACP, 0, w, (int)n, out, cap - 1, NULL, NULL)] = 0;
    } else
#endif
    if (!fgets(out, cap, stdin)) { printf("\n"); exit(1); }
    char *s = out, *e = out + strlen(out);
    while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
    while (isspace((unsigned char)*s)) s++;
    if (e - s >= 2 && (*s == '"' || *s == '\'') && e[-1] == *s) { e[-1] = 0; s++; }   /* a folder dropped on the window comes quoted */
    memmove(out, s, strlen(s) + 1);
}
static int yes(const char *what)
{
    char a[64]; if (g_yes) return 1;
    for (;;) { ask(what, a, sizeof a); if (!a[0] || tolower((unsigned char)a[0]) == 'y') return 1; if (tolower((unsigned char)a[0]) == 'n') return 0; }
}

/* ---- the conversion, in a process of its own ---------------------------------------------------- */
static int convert_here(const char *dir, int g)
{
    if (CHDIR(dir) != 0 || !freopen("CONVERT.LOG", "w", stdout)) return 3;
    setvbuf(stdout, NULL, _IOFBF, 4096);
#ifdef _WIN32
    _putenv_s("MKWORLD_GAME", GAME[g].env ? GAME[g].env : "");
#else
    if (GAME[g].env) setenv("MKWORLD_GAME", GAME[g].env, 1); else unsetenv("MKWORLD_GAME");
#endif
    int rc;
    { char *a[] = { "mksave", ".", "SAVE.000", 0 }; if ((rc = mksave_main(3, a))) return rc; }
    { char *a[] = { "nuviesave", "SAVE.000", "CV_OBB.TMP", "CV_OBL.TMP", "CV_INV.TMP", 0 }; if ((rc = nuviesave_main(5, a))) return rc; }
    if (g == U6) { char *a[] = { "mkworld", ".", "U6.TMP", "0", "0", "CV_OBB.TMP", "CV_OBL.TMP", "CV_INV.TMP", 0 }; rc = mkworld_main(8, a); }
    else         { char *a[] = { "mkworld", ".", "U6.TMP", "0", "0", "CV_OBL.TMP", 0 }; rc = mkworld_main(6, a); }
    fflush(stdout);
    return rc ? rc : rename("U6.TMP", "U6.PAK") ? 2 : 0;
}
static int run_convert(const char *dir, int g)
{
#ifdef _WIN32
    char qs[PATHMAX + 2], qd[PATHMAX + 2]; snprintf(qs, sizeof qs, "\"%s\"", g_self); snprintf(qd, sizeof qd, "\"%s\"", dir);
    return (int)_spawnl(_P_WAIT, g_self, qs, "--convert", qd, GAME[g].key, NULL);
#else
    fflush(stdout);
    pid_t p = fork(); int st = 0;
    if (p == 0) { int rc = convert_here(dir, g); fflush(stdout); _exit(rc); }
    if (p < 0 || waitpid(p, &st, 0) != p) return -1;
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
#endif
}

/* ---- one game ----------------------------------------------------------------------------------- */
static int install(int g, const char *from, const char *to, int mach)
{
    char tmp[PATHMAX], dst[PATHMAX], a[PATHMAX], b[PATHMAX]; int ok = 1, nfiles = 0;
    printf("\n%s\n  from %s\n", GAME[g].name, from);
    if (missing_core(g, from, 0)) { printf("  These files are missing there:\n"); missing_core(g, from, 1); return 0; }
    join(dst, to, GAME[g].folder); printf("  to   %s\n", dst);
    if (game_in(dst) >= 0) printf("  (your DOS files are in that folder already: they stay as they are)\n");
    int fs; long kb = card_info(to, &fs); join(a, dst, "U6.PAK");
    if (kb >= 0 && kb < GAME[g].out_kb && !is_file(a)) { printf("  Not enough room: it needs %ld KB, %ld KB are free.\n", GAME[g].out_kb, kb); return 0; }

    if (!make_temp(tmp)) { printf("  Cannot make a temporary folder.\n"); return 0; }
    printf("  Converting..."); fflush(stdout);
    /* the DOS files under their DOS names (capitals), in a folder of ours: theirs is only read */
    DIR *d = opendir(from); struct dirent *e;
    while (d && ok && (e = readdir(d))) {
        char up[32]; size_t n = strlen(e->d_name);
        join(a, from, e->d_name);
        if (n > 12 || !is_file(a)) continue;
        const char *x = strrchr(e->d_name, '.');
        if (same_name(e->d_name, "U6.PAK") || same_name(e->d_name, "U6FE.PAK") || same_name(e->d_name, "SAVE.000")
            || (x && (same_name(x, ".PRG") || same_name(x, ".TOS") || same_name(x, ".PCM")))) continue;   /* an earlier install's, not DOS's */
        for (size_t i = 0; i <= n; i++) up[i] = (char)toupper((unsigned char)e->d_name[i]);
        join(b, tmp, up); ok = copy_file(a, b); }
    if (d) closedir(d);
    int rc = ok ? run_convert(tmp, g) : -1;
    if (rc != 0) {
        join(a, tmp, "CONVERT.LOG"); join(b, g_pkg, "CONVERT.LOG");
        printf(" failed (%d).", rc); if (is_file(a) && copy_file(a, b)) printf(" Please send us %s", b);
        printf("\n"); empty_dir(tmp); return 0; }
    printf(" done.\n  Copying..."); fflush(stdout);

    if (!is_dir(dst) && MKDIR(dst) != 0) { printf("\n  Cannot make %s: %s\n", dst, strerror(errno)); empty_dir(tmp); return 0; }
    for (int m = 0; ok && m < NMACH; m++) if (MACHINE[m].prg && (mach == m || mach == NMACH - 1)) {
        join(a, g_pkg, GAME[g].folder); join(b, a, MACHINE[m].prg); join(a, dst, MACHINE[m].prg); ok = copy_file(b, a); nfiles++; }
    if (g == U6) {
        for (int i = 0; ok && U6_KEEP[i]; i++) { join(a, tmp, U6_KEEP[i]); if (!is_file(a)) continue; join(b, dst, U6_KEEP[i]); ok = copy_file(a, b); nfiles++; }
        d = opendir(tmp);
        while (d && ok && (e = readdir(d))) { const char *x = strrchr(e->d_name, '.');       /* the songs */
            if (x && !strcmp(x, ".M")) { join(a, tmp, e->d_name); join(b, dst, e->d_name); ok = copy_file(a, b); nfiles++; } }
        if (d) closedir(d);
        if (ok) { join(a, tmp, "U6FE.PAK"); join(b, dst, "U6FE.PAK"); ok = copy_file(a, b); nfiles++; } }
    if (ok) { join(a, tmp, "SAVE.000"); join(b, dst, "SAVE.000"); ok = copy_file(a, b); nfiles++; }
    if (ok) { join(a, tmp, "MENU.REQ"); FILE *f = fopen(a, "wb"); if (f) { fputc('1', f); fclose(f); }     /* the intro and the title menu */
              join(b, dst, "MENU.REQ"); ok = copy_file(a, b); nfiles++; }
    if (ok) { join(a, tmp, "U6.PAK"); join(b, dst, "U6.PAK"); ok = copy_file(a, b); nfiles++; }            /* last: the game starts by it */
    empty_dir(tmp);
    if (ok) printf(" %d files, checked.\n", nfiles);
    return ok;
}

/* ---- main --------------------------------------------------------------------------------------- */
static void find_self(const char *argv0)
{
    g_self[0] = 0;
#ifdef _WIN32
    GetModuleFileNameA(NULL, g_self, sizeof g_self);
#elif defined __APPLE__
    uint32_t n = sizeof g_self; if (_NSGetExecutablePath(g_self, &n) != 0) g_self[0] = 0;
#else
    ssize_t n = readlink("/proc/self/exe", g_self, sizeof g_self - 1); if (n > 0) g_self[n] = 0;
#endif
    if (!g_self[0]) snprintf(g_self, sizeof g_self, "%s", argv0);
    strcpy(g_pkg, g_self); char *b = strrchr(g_pkg, SEP);
    if (b) *b = 0; else strcpy(g_pkg, ".");
}
static int has_programs(int g, int mach)
{
    char a[PATHMAX], b[PATHMAX]; join(a, g_pkg, GAME[g].folder);
    for (int m = 0; m < NMACH; m++) if (MACHINE[m].prg && (mach == m || mach == NMACH - 1)) { join(b, a, MACHINE[m].prg); if (!is_file(b)) return 0; }
    return 1;
}
static int finish(int rc)                        /* a double-clicked window closes at once otherwise */
{
    char a[8]; if (!g_yes) ask("\nPress Enter to close. ", a, sizeof a);
    return rc;
}

int main(int argc, char **argv)
{
    char from[NGAMES][PATHMAX] = { "", "", "" }, to[PATHMAX] = "", a[PATHMAX]; int mach = -1, only = -1;
    find_self(argv[0]);
#ifdef _WIN32
    SetConsoleOutputCP(GetACP());               /* names print as they are */
#endif
    if (argc == 4 && !strcmp(argv[1], "--convert")) {
        for (int g = 0; g < NGAMES; g++) if (!strcmp(argv[3], GAME[g].key)) return convert_here(argv[2], g);
        return 3; }
    const char *f = NULL;
    for (int i = 1; i < argc; i++) {
        const char *v = i + 1 < argc ? argv[i + 1] : "";
        if (!strcmp(argv[i], "--yes")) { g_yes = 1; continue; }
        if (!strcmp(argv[i], "--game"))          { for (int g = 0; g < NGAMES; g++) if (!strcmp(v, GAME[g].key)) only = g; if (only < 0) goto usage; }
        else if (!strcmp(argv[i], "--machine"))  { for (int m = 0; m < NMACH; m++) if (!strcmp(v, MACHINE[m].key)) mach = m; if (mach < 0) goto usage; }
        else if (!strcmp(argv[i], "--from"))     f = v;
        else if (!strcmp(argv[i], "--to"))       snprintf(to, sizeof to, "%s", v);
        else if (!strcmp(argv[i], "--programs")) snprintf(g_pkg, sizeof g_pkg, "%s", v);
        else goto usage;
        if (!*v) goto usage;
        i++; }

    printf("u6e installer: Ultima VI, Savage Empire and Martian Dreams for the Atari\n"
           "It reads your own DOS games and puts what the Atari needs on a card.\n\n");
    if (!has_programs(U6, 0) && !has_programs(SE, 0) && !has_programs(MD, 0)) {
        printf("The folders ULTIMA6, SAVAGE and MARTIAN are not beside this program.\nUnpack the whole zip first, then start it from there.\n"); return finish(1); }

    /* 1. the games */
    if (f) { int g = game_in(f); if (g < 0) { printf("No DOS Ultima VI, Savage Empire or Martian Dreams files in %s\n", f); return finish(1); }
             if (only >= 0 && only != g) { printf("%s holds %s.\n", f, GAME[g].name); return finish(1); }
             snprintf(from[g], PATHMAX, "%s", f); only = g; }
    else { printf("Looking for your games...\n"); search_usual(from); }
    for (int g = 0; g < NGAMES; g++) { if (only >= 0 && g != only) from[g][0] = 0; if (from[g][0]) printf("  %-15s %s\n", GAME[g].name, from[g]); }
    while (!g_yes && !f) {
        ask("\nAnother folder with a game's DOS files (Enter: none, go on): ", a, sizeof a);
        if (!a[0]) break;
        char more[NGAMES][PATHMAX] = { "", "", "" }; g_seen = 0; search(a, 4, more); int n = 0;
        for (int g = 0; g < NGAMES; g++) if (more[g][0]) { strcpy(from[g], more[g]); printf("  %-15s %s\n", GAME[g].name, from[g]); n++; }
        if (!n) { int g = game_in(a); if (g >= 0) { printf("  %s, but these files are missing:\n", GAME[g].name); missing_core(g, a, 1); } else printf("  No game's DOS files there.\n"); } }
    int n = 0;
    for (int g = 0; g < NGAMES; g++) if (from[g][0]) {
        if (!f && !g_yes) { snprintf(a, sizeof a, "Install %s? [Y/n] ", GAME[g].name); if (!yes(a)) { from[g][0] = 0; continue; } }
        n++; }
    if (!n) { printf("\nNothing to install.\n"); return finish(1); }

    /* 2. the machine */
    if (mach < 0) {
        if (g_yes) goto usage;
        printf("\nWhich Atari?\n"); for (int m = 0; m < NMACH; m++) printf("  %d  %s\n", m + 1, MACHINE[m].name);
        while (mach < 0) { ask("Number: ", a, sizeof a); int v = atoi(a); if (v >= 1 && v <= NMACH) mach = v - 1; } }
    for (int g = 0; g < NGAMES; g++) if (from[g][0] && !has_programs(g, mach)) { printf("The Atari program for %s is not in %s. Unpack the whole zip first.\n", GAME[g].name, g_pkg); return finish(1); }

    /* 3. the card */
    if (!to[0]) {
        static char card[16][PATHMAX]; int nc = list_cards(card, 16);
        if (g_yes) goto usage;
        printf("\nWhere to? Each game gets a folder of its own there.\n");
        for (int i = 0; i < nc; i++) { int fs; long kb = card_info(card[i], &fs); printf("  %d  %s%s  (%s, %ld MB free)\n", i + 1, card[i], card_label(card[i]), fs_name(fs), kb / 1024); }
        while (!to[0]) {
            ask(nc ? "Number, or a folder: " : "No card found. The card's drive or folder: ", a, sizeof a);
            char *end; long v = strtol(a, &end, 10);
            if (a[0] && !*end && v >= 1 && v <= nc) strcpy(to, card[v - 1]); else if (a[0] && is_dir(a)) strcpy(to, a); else if (a[0]) printf("  There is no folder %s\n", a); } }
    if (!is_dir(to)) { printf("There is no folder %s\n", to); return finish(1); }
    int fs; card_info(to, &fs);
    if (fs == FS_FAT32 || fs == FS_EXFAT) {
        printf("\nThis card is %s. TOS itself reads only FAT16 partitions: %s\n", fs_name(fs),
               fs == FS_FAT32 ? "with a FAT32 card\nthe Atari needs MagiC or MiNT. (Copying the folders on from here to a FAT16\npartition or into a disk image is fine.)"
                              : "the Atari cannot\nread this card. (Copying the folders on from here to a FAT16 partition or into\na disk image is fine.)");
        if (!yes("Go on? [Y/n] ")) return finish(1); }

    int bad = 0;
    for (int g = 0; g < NGAMES; g++) if (from[g][0] && !install(g, from[g], to, mach)) bad++;
#ifndef _WIN32
    sync();
#endif
    if (bad) printf("\n%d of %d not installed: see above.\n", bad, n);
    else printf("\nAll done. Eject the card before you take it out. On the Atari, open the game's\nfolder and start %s.\n", mach == NMACH - 1 ? "the program for your machine (README.TXT says which)" : MACHINE[mach].prg);
    return finish(bad ? 1 : 0);
usage:
    printf("usage: u6e-install [--game u6|se|md] [--from DIR] [--to DIR] [--machine st|tt|card|all] [--programs DIR] [--yes]\n"
           "With --yes, --to and --machine must be given; nothing is asked.\n");
    return 2;
}
