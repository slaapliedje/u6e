// SPDX-License-Identifier: GPL-2.0-or-later
/* platinput_amiga.c — keyboard and mouse on the Amiga: the twin of platform/platinput.c
 * (docs/design/amiga_port.md). Adapted from the user's OpenUA (platform/amiga/input_amiga.c,
 * GPL-2.0-or-later, same author).
 *
 * An input.device handler at priority 100 (OpenDevice -444 "input.device", DoIO -456 with
 * IND_ADDHANDLER / IND_REMHANDLER) sees every key and mouse event before Intuition and consumes
 * them, so nothing reaches the Workbench behind the game. Not the CIA-A serial interrupt:
 * keyboard.device owns it while the OS runs, and the OS stays up for dos.library.
 *   - IECLASS_RAWKEY: each key-down becomes the Atari IKBD scancode the game already reads, with the
 *     TOS US keytable's character (Shift, Caps Lock, Ctrl-letter = 1..26), into a ring that
 *     plat_input_raw drains; Alt or Amiga held sets PLAT_KEY_ALT as Alternate does on the Atari.
 *     input.device's own key repeat comes through as repeated key-downs.
 *   - IECLASS_RAWMOUSE: the relative movement and the two buttons, summed into the pointer position
 *     in the physical pixels the renderer declared (plat_mouse_hook_init).
 * plat_input_map is the Atari file's mapping, scancode for scancode (keep the two the same). */
#include "platinput.h"
#include "platfile.h"
#include "plattime.h"
#include "amiga_sys.h"

#include <exec/interrupts.h>
#include <exec/io.h>
#include <exec/ports.h>
#include <devices/input.h>
#include <devices/inputevent.h>
#include <proto/exec.h>
#include <stdint.h>
#include <stdlib.h>

/* Amiga rawkey -> Atari IKBD scancode (US layout; 0 = no equivalent; 0x60-0x67 are the modifiers) */
static const unsigned char k_raw2atari[0x68] = {
    /* 0x00 */ 0x29, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,  /* ` 1-7 */
    /* 0x08 */ 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x2B, 0x00, 0x70,  /* 8 9 0 - = \ . KP0 */
    /* 0x10 */ 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17,  /* QWERTYUI */
    /* 0x18 */ 0x18, 0x19, 0x1A, 0x1B, 0x00, 0x6D, 0x6E, 0x6F,  /* O P [ ] . KP1-3 */
    /* 0x20 */ 0x1E, 0x1F, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25,  /* ASDFGHJK */
    /* 0x28 */ 0x26, 0x27, 0x28, 0x00, 0x00, 0x6A, 0x6B, 0x6C,  /* L ; ' . . KP4-6 */
    /* 0x30 */ 0x00, 0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32,  /* . ZXCVBNM */
    /* 0x38 */ 0x33, 0x34, 0x35, 0x00, 0x71, 0x67, 0x68, 0x69,  /* , . / . KP. KP7-9 */
    /* 0x40 */ 0x39, 0x0E, 0x0F, 0x72, 0x1C, 0x01, 0x53, 0x00,  /* space BS Tab KPEnter Return Esc Del */
    /* 0x48 */ 0x00, 0x00, 0x4A, 0x00, 0x48, 0x50, 0x4D, 0x4B,  /* . . KP- . Up Down Right Left */
    /* 0x50 */ 0x3B, 0x3C, 0x3D, 0x3E, 0x3F, 0x40, 0x41, 0x42,  /* F1-F8 */
    /* 0x58 */ 0x43, 0x44, 0x63, 0x64, 0x65, 0x66, 0x4E, 0x62,  /* F9 F10 KP( KP) KP/ KP* KP+ Help */
    /* 0x60 */ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

/* the TOS US keytables by Atari scancode */
static const unsigned char k_tos_unshift[128] = {
    [0x01] = 27,
    [0x02] = '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=',
    [0x0E] = 8, 9,
    [0x10] = 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', 13,
    [0x1E] = 'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`',
    [0x2B] = '\\', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/',
    [0x39] = ' ',
    [0x4A] = '-', [0x4E] = '+', [0x53] = 127,
    [0x63] = '(', ')', '/', '*',
    [0x67] = '7', '8', '9', '4', '5', '6', '1', '2', '3', '0', '.', 13,
};
static const unsigned char k_tos_shift[128] = {
    [0x01] = 27,
    [0x02] = '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+',
    [0x0E] = 8, 9,
    [0x10] = 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', 13,
    [0x1E] = 'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~',
    [0x2B] = '|', 'Z', 'X', 'C', 'V', 'B', 'N', 'M', '<', '>', '?',
    [0x39] = ' ',
    [0x4A] = '-', [0x4E] = '+', [0x53] = 127,
    [0x63] = '(', ')', '/', '*',
    [0x67] = '7', '8', '9', '4', '5', '6', '1', '2', '3', '0', '.', 13,
};

#define KB_RING 32
static volatile ULONG s_kb_ring[KB_RING];          /* (qualifier << 16) | (atari scancode << 8) */
static volatile UBYTE s_kb_head, s_kb_tail;
static volatile int16_t s_mx, s_my;
static volatile uint8_t s_mb;                      /* bit0 left, bit1 right */
static int16_t s_mw = 320, s_mh = 200;

static struct MsgPort  *s_in_port;
static struct IOStdReq *s_in_io;
static struct Interrupt s_in_handler;
static int s_in_open;

struct InputEvent *amiga_ihandler(struct InputEvent *list, APTR data)
{
    (void)data;
    for (struct InputEvent *ie = list; ie; ie = ie->ie_NextEvent) {
        if (ie->ie_Class == IECLASS_RAWKEY) {
            UWORD code = ie->ie_Code;
            if (!(code & IECODE_UP_PREFIX) && code < 0x68 && k_raw2atari[code]) {
                UBYTE next = (UBYTE)((s_kb_head + 1) % KB_RING);
                if (next != s_kb_tail) {
                    s_kb_ring[s_kb_head] = ((ULONG)ie->ie_Qualifier << 16) | ((ULONG)k_raw2atari[code] << 8);
                    s_kb_head = next;
                }
            }
            ie->ie_Class = IECLASS_NULL;
        } else if (ie->ie_Class == IECLASS_RAWMOUSE) {
            UWORD code = ie->ie_Code;
            if (code == IECODE_LBUTTON) s_mb |= 1;
            else if (code == (IECODE_LBUTTON | IECODE_UP_PREFIX)) s_mb &= (uint8_t)~1;
            else if (code == IECODE_RBUTTON) s_mb |= 2;
            else if (code == (IECODE_RBUTTON | IECODE_UP_PREFIX)) s_mb &= (uint8_t)~2;
            int x = s_mx + ie->ie_X, y = s_my + ie->ie_Y;
            if (x < 0) x = 0;
            if (x >= s_mw) x = s_mw - 1;
            if (y < 0) y = 0;
            if (y >= s_mh) y = s_mh - 1;
            s_mx = (int16_t)x; s_my = (int16_t)y;
            ie->ie_Class = IECLASS_NULL;
        }
    }
    return list;
}
/* input.device calls a handler with A0 = the event list, A1 = is_Data; the new list in D0 */
extern void amiga_ihandler_entry(void);
__asm__(
"	.text\n"
"	.globl	_amiga_ihandler_entry\n"
"_amiga_ihandler_entry:\n"
"	move.l	%a1,-(%sp)\n"
"	move.l	%a0,-(%sp)\n"
"	jsr	_amiga_ihandler\n"
"	addq.l	#8,%sp\n"
"	rts\n");

static void input_shutdown(void)
{
    if (s_in_open) {
        s_in_io->io_Command = IND_REMHANDLER;
        s_in_io->io_Data = (APTR)&s_in_handler;
        DoIO((struct IORequest *)s_in_io);
        CloseDevice((struct IORequest *)s_in_io);
        s_in_open = 0;
    }
    if (s_in_io)   { DeleteIORequest((struct IORequest *)s_in_io); s_in_io = 0; }
    if (s_in_port) { DeleteMsgPort(s_in_port); s_in_port = 0; }
}

void plat_input_init(void)
{
    if (s_in_open) return;
    s_in_port = CreateMsgPort();
    if (!s_in_port) return;
    s_in_io = (struct IOStdReq *)CreateIORequest(s_in_port, sizeof(struct IOStdReq));
    if (!s_in_io) { input_shutdown(); return; }
    if (OpenDevice((CONST_STRPTR)"input.device", 0, (struct IORequest *)s_in_io, 0)) { input_shutdown(); return; }
    s_in_open = 1;
    s_in_handler.is_Node.ln_Type = NT_INTERRUPT;
    s_in_handler.is_Node.ln_Pri = 100;                  /* ahead of Intuition (50) */
    s_in_handler.is_Node.ln_Name = (char *)"u6e input";
    s_in_handler.is_Code = (void (*)())amiga_ihandler_entry;
    s_in_io->io_Command = IND_ADDHANDLER;
    s_in_io->io_Data = (APTR)&s_in_handler;
    DoIO((struct IORequest *)s_in_io);
    atexit(input_shutdown);
}

int amiga_input_installed(void) { return s_in_open; }

int plat_input_raw(void)
{
    if (s_kb_tail == s_kb_head) return 0;
    ULONG e = s_kb_ring[s_kb_tail];
    s_kb_tail = (UBYTE)((s_kb_tail + 1) % KB_RING);
    int sc = (int)((e >> 8) & 0xFF);
    UWORD q = (UWORD)(e >> 16);
    int alt = (q & (IEQUALIFIER_LALT | IEQUALIFIER_RALT | IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND)) != 0;
    int a;
    if (alt) a = 0;                                     /* Alternate gives no character on TOS either */
    else {
        a = (q & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) ? k_tos_shift[sc & 0x7F] : k_tos_unshift[sc & 0x7F];
        if ((q & IEQUALIFIER_CAPSLOCK) && a >= 'a' && a <= 'z') a -= 'a' - 'A';
        if ((q & IEQUALIFIER_CONTROL) && (a & 0x40)) a &= 0x1F;
    }
    return (alt ? PLAT_KEY_ALT : 0) | (sc << 8) | a;
}

/* the same mapping as platform/platinput.c */
plat_input_t plat_input_map(int key)
{
    int sc = (key >> 8) & 0xFF;
    int a  = key & 0xFF;
    if (!key) return IN_NONE;
    switch (sc) {
    case 0x48: return IN_UP;
    case 0x50: return IN_DOWN;
    case 0x4B: return IN_LEFT;
    case 0x4D: return IN_RIGHT;
    case 0x68: return IN_UP;   case 0x6E: return IN_DOWN;  case 0x6A: return IN_LEFT;  case 0x6C: return IN_RIGHT;
    case 0x67: case 0x47: return IN_UPLEFT;  case 0x69: return IN_UPRIGHT;
    case 0x6D: return IN_DOWNLEFT;            case 0x6F: return IN_DOWNRIGHT;
    default: break;
    }
    switch (a) {
    case 't': case 'T': return IN_TALK;
    case 27:            return IN_QUIT;
    default: return IN_NONE;
    }
}

plat_input_t plat_input_poll(void) { return plat_input_map(plat_input_raw()); }

void plat_mouse_hook_init(int phys_w, int phys_h)
{
    if (phys_w <= 0 || phys_h <= 0) return;
    s_mw = (int16_t)phys_w; s_mh = (int16_t)phys_h;
    s_mx = (int16_t)(phys_w / 2); s_my = (int16_t)(phys_h / 2);
}
void plat_mouse_hook_shutdown(void) { }

#ifndef U6E_RELEASE
/* MOUSE.REQ (test builds), as on the Atari: "ticks x y buttons" lines replayed in place of the mouse */
static uint16_t s_ms_t[64]; static int16_t s_ms_x[64], s_ms_y[64]; static uint8_t s_ms_b[64];
static int s_ms_n, s_ms_i, s_ms_state; static uint32_t s_ms_t0;
static int mouse_script(int *x, int *y, int *buttons)
{
    if (s_ms_state == 0) {
        s_ms_state = -1;
        static char buf[2048];
        int32_t n = plat_load_into("MOUSE.REQ", buf, (int32_t)sizeof buf - 1);
        if (n > 0) {
            buf[n] = 0; char *p = buf;
            while (*p && s_ms_n < 64) {
                s_ms_t[s_ms_n] = (uint16_t)strtoul(p, &p, 10);
                s_ms_x[s_ms_n] = (int16_t)strtol(p, &p, 10);
                s_ms_y[s_ms_n] = (int16_t)strtol(p, &p, 10);
                s_ms_b[s_ms_n++] = (uint8_t)strtoul(p, &p, 10);
                while (*p && *p != '\n') p++;
                while (*p == '\n' || *p == '\r') p++;
            }
            if (s_ms_n) { s_ms_state = 1; s_ms_t0 = plat_ticks_200hz(); s_ms_i = -1; }
        }
    }
    if (s_ms_state != 1) return 0;
    uint32_t now = plat_ticks_200hz() - s_ms_t0;
    while (s_ms_i + 1 < s_ms_n && now >= s_ms_t[s_ms_i + 1]) s_ms_i++;
    if (s_ms_i < 0) { if (x) *x = 0; if (y) *y = 0; if (buttons) *buttons = 0; return 1; }
    if (x) *x = s_ms_x[s_ms_i]; if (y) *y = s_ms_y[s_ms_i]; if (buttons) *buttons = s_ms_b[s_ms_i];
    return 1;
}
#endif

void plat_mouse(int *x, int *y, int *buttons)
{
#ifndef U6E_RELEASE
    if (mouse_script(x, y, buttons)) return;
#endif
    if (x) *x = s_mx;
    if (y) *y = s_my;
    if (buttons) *buttons = s_mb;
}

/* the Jaguar pad is the Atari's; a CD32 pad is for later */
void plat_pad_init(int has_ports) { (void)has_ports; }
int  plat_pad_active(void) { return 0; }
