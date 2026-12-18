// SPDX-License-Identifier: GPL-2.0-or-later
/* detect_amiga.c — platform_detect on the Amiga: the twin of platform/detect.c (docs/design/amiga_port.md).
 *
 * Read (named for verification):
 *   SysBase->AttnFlags (exec): AFF_68010/020/030/040 (and bit 7, AFF_68060 in NDK 3.9+) for the CPU,
 *     AFF_68881/AFF_68882/AFF_FPU40 for an FPU (informational: the game uses none);
 *   GfxBase->ChipRevBits0 (graphics.library v39+): any AA bit (GFXF_AA_ALICE, GFXF_AA_LISA, GFXF_AA_MLISA)
 *     = the AA chipset, otherwise OCS/ECS. Kickstart 3.2 in Amiberry reports an A1200 as AA_MLISA without
 *     AA_LISA (ChipRevBits0 = 0x13), as OpenUA found; requiring ALICE and LISA both took it for ECS.
 *   A graphics card (Picasso96 or CyberGraphX): the display database walked with NextDisplayInfo (graphics -732)
 *     and GetDisplayInfoData (-756, DTAG_DIMS), keeping modes that ModeNotAvailable (-798) passes, whose ID is
 *     above the chipset's monitors (those end at DBLPAL, 0x000A9xxx; a card's start at 0x10000000 or so: uaegfx's
 *     are 0x50xx1000) and whose depth is 8 (a card lists each depth as its own mode); the smallest at least
 *     320x200 wins. (DIPF_IS_FOREIGN would be the documented test, but Picasso96's uaegfx modes don't set it:
 *     their properties are 0x00100380.) Then: ECS + card = VIDEO_RTG (256 colours on the card); AGA + card =
 *     VIDEO_AGA unless the file RTG.REQ is beside the game; NATIVE.REQ keeps the chipset's display whatever is fitted.
 * There is no cookie jar: plat_cookie finds nothing. */
#include "platform.h"
#include "platfile.h"
#include "amiga_sys.h"

#include <exec/execbase.h>
#include <graphics/gfxbase.h>
#include <graphics/displayinfo.h>
#include <graphics/modeid.h>
#include <proto/exec.h>
#include <proto/graphics.h>

extern struct ExecBase *SysBase;

int amiga_native_video(void)
{
    return (GfxBase && GfxBase->LibNode.lib_Version >= 39
            && (GfxBase->ChipRevBits0 & (GFXF_AA_ALICE | GFXF_AA_LISA | GFXF_AA_MLISA))) ? VIDEO_AGA : VIDEO_ECS;
}

ULONG amiga_rtg_mode(void)
{
    static int s_done; static ULONG s_mode = INVALID_ID;
    if (s_done) return s_mode;
    s_done = 1;
    if (!GfxBase || GfxBase->LibNode.lib_Version < 39) return s_mode;
    ULONG id = INVALID_ID, best_area = 0xFFFFFFFFUL;
    while ((id = NextDisplayInfo(id)) != (ULONG)INVALID_ID) {
        if (id < 0x00100000UL || ModeNotAvailable(id)) continue;
        struct DimensionInfo dm;
        if (GetDisplayInfoData(NULL, (APTR)&dm, sizeof dm, DTAG_DIMS, id) == 0 || dm.MaxDepth != 8) continue;
        ULONG w = (ULONG)(dm.Nominal.MaxX - dm.Nominal.MinX + 1), h = (ULONG)(dm.Nominal.MaxY - dm.Nominal.MinY + 1);
        if (w < 320 || h < 200 || w * h >= best_area) continue;
        best_area = w * h; s_mode = id;
    }
    return s_mode;
}

void platform_detect(platform_caps_t *caps)
{
    UWORD af = SysBase->AttnFlags;
    caps->machine = MACHINE_AMIGA;
    caps->cpu = (af & 0x80) ? 60 : (af & AFF_68040) ? 40 : (af & AFF_68030) ? 30 : (af & AFF_68020) ? 20 : (af & AFF_68010) ? 10 : 0;
    caps->has_fpu = (af & (AFF_68881 | AFF_68882 | AFF_FPU40)) != 0;
    caps->video = (video_class_t)amiga_native_video();
    if (amiga_rtg_mode() != (ULONG)INVALID_ID && plat_fsize_path("NATIVE.REQ") < 0
        && (caps->video == VIDEO_ECS || plat_fsize_path("RTG.REQ") >= 0))
        caps->video = VIDEO_RTG;
    caps->has_blitter = false;      /* the Atari BLiTTER: the Amiga's blitter is the display backend's business */
    caps->has_cookiejar = false;
    caps->gemdos_version = 0;
    caps->has_mxalloc = false;
}

int plat_cookie(uint32_t tag, uint32_t *val) { (void)tag; (void)val; return 0; }

const char *platform_machine_name(machine_t m) { return m == MACHINE_AMIGA ? "Amiga" : "unknown"; }

const char *platform_video_name(video_class_t v)
{
    return v == VIDEO_AGA ? "AGA (256/16.7M)" : v == VIDEO_ECS ? "OCS/ECS (32/4096)" : v == VIDEO_RTG ? "RTG card" : "unknown";
}
