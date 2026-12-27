# SPDX-License-Identifier: GPL-2.0-or-later
# ===========================================================================
# u6e — top-level build (m68k-atari-mint cross-toolchain)
# ===========================================================================
# Toolchain + rationale: docs/design/toolchain.md
#
#   make                  build the M0 self-test .PRG for base ST (68000)
#   make ARCH=tt          build the -m68020-60 variant (TT/Falcon)
#   make run              build (EmuTOS) + launch under Hatari, ST machine
#   make run-st|ste|tt|falcon   launch under the matching emulated machine
#   make shot             headless: run N VBLs, save a screenshot, quit
#   make clean
# ===========================================================================

CROSS  := m68k-atari-mint-
CC     := $(CROSS)gcc

# ---- target architecture -------------------------------------------------
# Base ST 68000 is the floor; TT/Falcon use the 68020-60 multilib.
ARCH ?= st
ifneq (,$(filter $(ARCH),tt falcon))
  ARCHFLAGS := -m68020-60
  SUFFIX    := _020
else
  ARCHFLAGS := -m68000
  SUFFIX    :=
endif

# The code writes short guarded statements on one line ("if(c) a; b;"). GCC's misleading-indentation
# warning flags every such line; an audit (2026-11-01) found each of them deliberate, so it is off.
WSTYLE := -Wno-misleading-indentation
CFLAGS := $(ARCHFLAGS) -std=gnu11 -Os -Wall $(WSTYLE) -Wextra -Iplatform
LDFLAGS :=

BUILD := build

# ---- self-test (M0 detect + M1 mem/file/timing) --------------------------
SELFTEST_SRC := platform/detect.c platform/platmem.c platform/platfile.c \
                platform/plattime.c platform/selftest.c
# Objects live in a PER-ARCH dir (obj_self / obj_self_020): the 68000 and -m68020-60 selftests
# used to share build/platform/*.o, so switching ARCH linked stale wrong-CPU objects — and with
# no header deps, a struct change in platform.h left detect.o and platmem.o disagreeing about
# platform_caps_t (audit 2026-09-20: "mxalloc: no" then a fatal Mxalloc call on TOS 1.04).
SELFTEST_OBJ := $(patsubst %.c,$(BUILD)/obj_self$(SUFFIX)/%.o,$(SELFTEST_SRC))
SELFTEST_PRG := $(BUILD)/selftest$(SUFFIX).prg

# ---- emulator (Hatari) ---------------------------------------------------
HATARI   ?= hatari
# Automated test/capture targets (bench*, shot*, check*, m*, read, status, trace, sbench, music-dma …)
# invoke Hatari as `$(HL) $(HATARI)`: a DUMMY SDL video driver on NO display, so the emulator renders
# fully offscreen — no window appears on your desktop, nothing steals mouse/keyboard focus, and a stray
# window can't perturb a captured run. AVI recording + BENCH.BIN + --conout all work headless (the AVI
# captures Hatari's emulated Atari screen, not the host window). Interactive run-* / music-st|tt keep a
# real window. Force a visible window for one target with `make <target> HL=`.
HL       ?= env -u WAYLAND_DISPLAY -u DISPLAY SDL_VIDEODRIVER=dummy
TOS_DIR  ?= /usr/share/hatari
# Real per-machine TOS for authentic testing (the ROMs the games shipped against).
# Override on the command line if your paths differ.
TOS_ST   ?= $(TOS_DIR)/TOS v1.04 (1989)(Atari)(US)[Rainbow TOS][Mega ST].img
TOS_STE  ?= $(TOS_DIR)/TOS v2.06 (1991)(Atari Corp)(Mega-STE)(US).img
TOS_TT   ?= $(TOS_DIR)/TOS v3.06 (1991)(Atari)(GB)[TT].img
TOS_FALC ?= $(TOS_DIR)/TOSv4.04.img
# EmuTOS (updated 1.4) for the portable cross-machine dev path.
EMUTOS   ?= $(HOME)/Downloads/emutos-512k-1.4/etos512us.img
# Atari path to the autostarted program on the GEMDOS-emulated drive C:.
AUTO_PRG := c:\\$(notdir $(SELFTEST_PRG))

# common Hatari invocation: mount build/ as C:, autostart the .PRG
HATARI_COMMON = --harddrive $(BUILD) --auto '$(AUTO_PRG)'

.PHONY: check-se-scripts check-md-scripts check-md-use check-se-use all clean run run-st run-ste run-tt run-falcon shot check check-st check-tt trace dftest mapdump objrender convspike convtest enginetest savetest wtrun pack rdemo run-rdemo bench bench-intro m3 world world-svm gamedata game run-game m5 m5-svm uipreview portdump bmpdump npcsheet convvm cvmtest npcsched convkw refshot save-roundtrip save-check save-engine m6-anim m6-npc convert check-se-talk objfind bot-smoke

all: $(SELFTEST_PRG)

# -MMD -MP: emit + include header dependencies, so a platform.h change rebuilds every object.
$(BUILD)/obj_self$(SUFFIX)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@
-include $(SELFTEST_OBJ:.o=.d)

# Link the DEFAULT 68000 soft-float libc (no checkcpu FPU gate). The objects keep their
# per-ARCH codegen — so the TT/Falcon (-m68020-60) selftest is hybrid 020/no-FPU like
# game.prg, and the ST (-m68000) build is unchanged. See docs/design/toolchain.md.
$(SELFTEST_PRG): $(SELFTEST_OBJ)
	$(CC) $(LDFLAGS) -o $@ $^
	@echo "built $@"

# ---- MIDITEST.PRG: stand-alone MIDI port/cable check (plain 68000, runs on any Atari) ----
# OUT: GM reset + a piano scale/chord on channel 1; IN: decodes what the instrument sends;
# T = thru; Esc quits. See platform/miditest.c. Copy build/MIDITEST.PRG next to the game.
miditest: $(BUILD)/MIDITEST.PRG
$(BUILD)/MIDITEST.PRG: platform/miditest.c
	@mkdir -p $(BUILD)
	$(CC) -m68000 -std=gnu11 -Os -Wall $(WSTYLE) -Wextra -o $@ $<
	@echo "built $@"

# --- run targets: EmuTOS works on every machine; real TOS for accuracy ---
run: run-st

run-st: all
	$(HATARI) --machine st     --tos '$(TOS_ST)' $(HATARI_COMMON)

run-ste: all
	$(HATARI) --machine ste    --tos '$(TOS_STE)' $(HATARI_COMMON)

# TT/Falcon: 32-bit addressing + TT-RAM so the Alt-RAM allocator path is live.
TT_FLAGS := --ttram 4 --addr24 off

run-tt: $(BUILD)/selftest_020.prg
	$(HATARI) --machine tt     --tos '$(TOS_TT)' $(TT_FLAGS) --harddrive $(BUILD) --auto 'c:\selftest_020.prg'

run-falcon: $(BUILD)/selftest_020.prg
	$(HATARI) --machine falcon --tos '$(EMUTOS)' --harddrive $(BUILD) --auto 'c:\selftest_020.prg'

# ---- M8 vcard: VDI / graphics-card capability probe (GEM app) -------------
# Detects EdDI + queries vq_extnd for the current screen format. Pure 68000 + libgem16 (the "68000
# ST + 256c card" path is a target). Run under ARAnyM/fVDI for a real card, or Hatari for a built-in
# VDI smoke test. ARANYM overridable; set it to your aranym-mmu/aranym binary.
ARANYM ?= aranym
$(BUILD)/vcardtest.prg: render/vcardtest.c
	@mkdir -p $(BUILD)
	$(CC) -m68000 -std=gnu11 -Os -Wall $(WSTYLE) -o $@ $< -lgem16
	@echo "built $@ (GEM VDI probe, 68000 + libgem16)"
vcardtest: $(BUILD)/vcardtest.prg
# M8 vcard RENDERER test: rdr_vcard.c (VDI card backend) + a test-pattern harness. GEM app, pure
# 68000 + libgem16 + the portable C c2p (no 68020 asm). Validate under ARAnyM+fVDI+AFROS.
$(BUILD)/vcardrender.prg: render/vcardrender.c render/render.c render/rdr_vcard.c platform/detect.c platform/platmem.c
	@mkdir -p $(BUILD)
	$(CC) -m68000 -std=gnu11 -Os -Wall $(WSTYLE) -DHAVE_RDR_VCARD -Irender -Iplatform -o $@ $^ -lgem16
	@echo "built $@ (rdr_vcard VDI backend via render.c dispatch + test pattern, 68000 + libgem16)"
vcardrender: $(BUILD)/vcardrender.prg
# Hatari smoke test (built-in TT VDI: no EdDI, but exercises the vq_extnd path + reports the mode).
vcardtest-tt: $(BUILD)/vcardtest.prg
	$(HL) $(HATARI) --machine tt --tos '$(TOS_TT)' $(TT_FLAGS) --harddrive $(BUILD) --auto 'c:\vcardtest.prg' \
	          --conout 2 --fast-forward on --run-vbls 1500 2>/dev/null || true
# ARAnyM + fVDI (real graphics-card driver). Mounts build/ as C:; you provide fVDI + the card mode
# in your ARAnyM config. Prints the probe via --emutos console or the mounted output.
vcardtest-aranym: $(BUILD)/vcardtest.prg
	$(ARANYM) -d C:$(BUILD) --autorun C:\\vcardtest.prg 2>/dev/null || \
	  echo "adjust the ARANYM invocation to your aranym/fVDI config (see the target)"

# headless TEXT self-verify (unattended): autostart, mirror the VT-52 console to
# host stdout, fast-forward, quit. `check` runs both the ST (fallback) and TT
# (Alt-RAM) paths so M1's chip-vs-fast acceptance is covered.
check: check-st check-tt

check-st: all
	@echo "### self-test: ST (ST-RAM fallback path) ###"
	$(HL) $(HATARI) --machine st --tos '$(TOS_ST)' $(HATARI_COMMON) \
	          --conout 2 --fast-forward on --run-vbls 2500 2>/dev/null

# check-tt builds its own -m68020-60 selftest via ONE recursive ARCH=tt make (SUFFIX/_020 and the
# per-arch object dir come from that invocation) — `make check` is self-contained from clean. The
# recursive rule exists only in non-020 invocations, so the sub-make links via the normal rule.
ifneq ($(SUFFIX),_020)
$(BUILD)/selftest_020.prg: selftest-020-force
	@$(MAKE) --no-print-directory ARCH=tt all
.PHONY: selftest-020-force
selftest-020-force: ;
endif

check-tt: $(BUILD)/selftest_020.prg
	@echo "### self-test: TT (Alt-RAM path) ###"
	$(HL) $(HATARI) --machine tt --tos '$(EMUTOS)' $(TT_FLAGS) \
	          --harddrive $(BUILD) --auto 'c:\selftest_020.prg' \
	          --conout 2 --fast-forward on --run-vbls 4000 2>/dev/null

# headless VIDEO capture (for golden-image/video comparison later). Plain
# --screenshot-dir needs an interactive trigger, so we record an AVI instead.
shot: all
	$(HL) $(HATARI) --machine st --tos '$(EMUTOS)' $(HATARI_COMMON) \
	          --fast-forward on --run-vbls 2000 \
	          --avirecord --avi-vcodec png --avi-file $(BUILD)/selftest.avi

# ---- host-side tools (run on the DEV PC, not the ST) ---------------------
# Portable /dataformats decoders compiled with the HOST compiler for fast
# validation against real data in /refdata (decode-correctness before hardware).
HOSTCC     ?= cc
HOSTCFLAGS ?= -O2 -std=gnu11 -Wall $(WSTYLE) -Wextra -Idataformats
DF_SRC     := dataformats/u6lzw.c dataformats/u6lib.c
REFDATA    ?= refdata/dos/u6

$(BUILD)/dftest: tools/dftest.c $(DF_SRC)
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $^

# validate the data-format decoders against real U6 files
dftest: $(BUILD)/dftest
	$(BUILD)/dftest $(REFDATA)

# M9: validate the SE/MD ".LZC" flagged-library container (docs/formats/lzc.md)
# against the user's real Savage/Martian files, decoding with our own u6lzw.
LZC_SRC := dataformats/u6lzc.c dataformats/u6lzw.c
SE_REFDATA ?= refdata/dos/savage/SAVAGE
MD_REFDATA ?= refdata/dos/martian/MARTIAN
$(BUILD)/lzctest: tools/lzctest.c $(LZC_SRC)
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $^

# M9 obj_n survey: map each SE/MD object number to its LOOK name (host-side, clean-room; no data
# shipped) to identify the well-known objects (avatar/gold/key/container/door/food) for GameDef.wko
# + per-game USE. `make objsurvey-se` / `objsurvey-md` dump obj_n -> name to stdout.
$(BUILD)/objsurvey: tools/objsurvey.c $(LZC_SRC)
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $^
objsurvey-se: $(BUILD)/objsurvey
	$(BUILD)/objsurvey $(SE_REFDATA) se
objsurvey-md: $(BUILD)/objsurvey
	$(BUILD)/objsurvey $(MD_REFDATA) md
# M9 dungeon-transition probe: dump U6 ladders/holes across levels + test vertical alignment
# (feeds docs/rules/map_levels.md). Clean-room; ships nothing.
$(BUILD)/dungobj: tools/dungobj.c dataformats/u6lzw.c dataformats/u6obj.c
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $^
dungobj: $(BUILD)/dungobj
	$(BUILD)/dungobj refdata/dos/u6

lzctest: $(BUILD)/lzctest
	$(BUILD)/lzctest $(SE_REFDATA) se
	@echo
	$(BUILD)/lzctest $(MD_REFDATA) md

# decode the world + tiles and render PNGs (visual proof of M2 decode)
MAPDUMP_SRC := dataformats/u6lzw.c dataformats/u6pal.c dataformats/u6map.c \
               dataformats/u6tile.c tools/png.c
$(BUILD)/mapdump: tools/mapdump.c $(MAPDUMP_SRC)
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $^

mapdump: $(BUILD)/mapdump
	$(BUILD)/mapdump $(REFDATA) $(BUILD)

# M7 low-colour quantiser: 256-colour VGA art -> optimised 16-colour ST/STE palette (snapped to
# the 512/4096 hardware gamut), with a side-by-side QA PNG + RMS error vs a naive EGA-16 baseline.
# splitcheck: HOST experiment — does the right PANEL (parchment / conversation portrait) want a
# different 16 than the MAP's tileset palette? (i.e. is a mid-line palette split worth it?) Prints
# RMS + writes build/splitcheck.png (portrait: VGA | via terrain-16 | via a portrait-16).
SPLITCHECK_SRC := dataformats/u6lzw.c dataformats/u6lib.c tools/png.c
$(BUILD)/splitcheck: tools/splitcheck.c $(SPLITCHECK_SRC)
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -Itools -o $@ $^ -lm
splitcheck: $(BUILD)/splitcheck world
	$(BUILD)/splitcheck $(REFDATA) $(BUILD)/U6.PAK $(BUILD)/splitcheck.png

QUANTIZE_SRC := dataformats/u6lzw.c dataformats/u6pal.c dataformats/u6map.c dataformats/u6tile.c tools/png.c
$(BUILD)/quantize: tools/quantize.c $(QUANTIZE_SRC)
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $^ -lm
quantize: $(BUILD)/quantize
	$(BUILD)/quantize $(REFDATA) $(BUILD)

# M6 object render validation: decode objects + draw a region with objects
OBJR_SRC := dataformats/u6lzw.c dataformats/u6pal.c dataformats/u6map.c \
            dataformats/u6tile.c dataformats/u6obj.c tools/png.c
$(BUILD)/objrender: tools/objrender.c $(OBJR_SRC)
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $^
objrender: $(BUILD)/objrender
	$(BUILD)/objrender $(REFDATA) $(BUILD)/objrender.png

# M10 music format decode: LZW-decompress a .M music file + disassemble the OPL2 command stream
# (docs/formats/music.md). `make mdump` disassembles all 12 U6 .M files in summary mode — a CLEAN
# END on each validates the opcode/operand table. `build/mdump FILE.M` shows the full disassembly.
$(BUILD)/mdump: tools/mdump.c dataformats/u6lzw.c
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $^
.PHONY: mdump
mdump: $(BUILD)/mdump
	@for f in $(REFDATA)/*.M; do $(BUILD)/mdump -q "$$f" | grep SUMMARY; done

# M10 note extraction: .M OPL stream -> Standard MIDI File (host validation of the pitch/timing
# decode BY EAR + the note-extraction logic the MIDI-OUT backend reuses). Exports every .M to
# build/mid/*.mid; if a soundfont is found, renders a few to WAV via fluidsynth so you can listen.
# Outputs derive from the copyrighted score -> build/ (gitignored), never committed.
$(BUILD)/m2mid: tools/m2mid.c dataformats/u6lzw.c
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $^ -lm
SF2 ?= /usr/share/scummvm/Roland_SC-55.sf2
.PHONY: m2mid
m2mid: $(BUILD)/m2mid
	@mkdir -p $(BUILD)/mid
	@for f in $(REFDATA)/*.M; do b=$$(basename "$$f" .M); $(BUILD)/m2mid "$$f" "$(BUILD)/mid/$$b.mid"; done
	@if [ -f "$(SF2)" ] && command -v fluidsynth >/dev/null; then \
	   for m in ULTIMA BRIT STONES INTRO; do fluidsynth -ni -F "$(BUILD)/mid/$$m.wav" "$(SF2)" "$(BUILD)/mid/$$m.mid" >/dev/null 2>&1; done; \
	   echo "rendered $(BUILD)/mid/{ULTIMA,BRIT,STONES,INTRO}.wav (soundfont $(SF2))"; \
	 else echo "no soundfont at $(SF2); play $(BUILD)/mid/*.mid with your own synth"; fi

# M10 OPL2->DMA de-risk: HOST software YM3812 (OPL2) FM synth renders a .M straight to WAV, so we can
# confirm BY EAR that our .M -> OPL-register translation (instrument 0x83 11-byte layout, F-number/
# block, feedback/connection) reproduces the authentic DOS AdLib sound BEFORE porting the synth + 8-bit
# DMA output to the 68000. WAV of the copyrighted score -> build/ (gitignored). M2WAV_SONG picks the .M.
$(BUILD)/m2wav: tools/m2wav.c dataformats/u6lzw.c
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $^ -lm
M2WAV_SONG ?= ULTIMA
M2WAV_SECS ?= 30
.PHONY: m2wav
m2wav: $(BUILD)/m2wav
	@mkdir -p $(BUILD)/wav
	$(BUILD)/m2wav "$(REFDATA)/$(M2WAV_SONG).M" "$(BUILD)/wav/$(M2WAV_SONG).wav" $(M2WAV_SECS)
	@echo "play: aplay $(BUILD)/wav/$(M2WAV_SONG).wav   (or any WAV player)"

# M10 music: HOST unit test for the on-target sequencer (engine/music.c) — runs it through a capture
# backend into an SMF (follows the real loop/branch structure). A clean run over all 12 .M validates it.
$(BUILD)/musictest: tools/musictest.c engine/music.c dataformats/u6lzw.c
	@mkdir -p $(BUILD)/mid
	$(HOSTCC) $(HOSTCFLAGS) -Iengine -o $@ $^ -lm
.PHONY: musictest
musictest: $(BUILD)/musictest
	@for f in $(REFDATA)/*.M; do $(BUILD)/musictest "$$f" $(BUILD)/mid/`basename "$$f" .M`_seq.mid 60; done

# M10 OPL2->DMA: HOST test for the ON-TARGET FM synth (engine/oplsynth.c) — renders a .M to WAV through
# the same integer/no-libm engine code the 68000 runs, to confirm it matches the m2wav de-risk proof
# before wiring it to DMA sound. OPL_SONG picks the .M; OPL_RATE/OPL_OS = DMA rate + oversampling.
$(BUILD)/opltest: tools/opltest.c engine/oplsynth.c dataformats/u6lzw.c
	@mkdir -p $(BUILD)/wav
	$(HOSTCC) $(HOSTCFLAGS) -Iengine -o $@ $^
OPL_SONG ?= ULTIMA
OPL_SECS ?= 30
OPL_RATE ?= 49716
OPL_OS   ?= 4
.PHONY: opltest
opltest: $(BUILD)/opltest
	$(BUILD)/opltest "$(REFDATA)/$(OPL_SONG).M" "$(BUILD)/wav/$(OPL_SONG)_engine.wav" $(OPL_SECS) $(OPL_RATE) $(OPL_OS)
	@echo "play: aplay $(BUILD)/wav/$(OPL_SONG)_engine.wav"

# M10 OPL2->DMA pre-render: host-render every .M to signed-8-bit PCM (engine/oplsynth, 4x oversampled)
# for the Atari to STREAM to DMA sound. Emits build/music/*.PCM (U6PC format; gitignored, derived from
# the copyrighted score). PCM_RATE = DMA rate. m2pcm auto-detects each song's loop and renders intro +
# two loop bodies for a seamless DMA loop; PCM_SECS is only a SAFETY CAP (large so long loops aren't cut).
$(BUILD)/m2pcm: tools/m2pcm.c engine/oplsynth.c dataformats/u6lzw.c
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -Iengine -o $@ $^
PCM_RATE ?= 12517
PCM_SECS ?= 240
.PHONY: m2pcm
m2pcm: $(BUILD)/m2pcm
	@mkdir -p $(BUILD)/music
	@for f in $(REFDATA)/*.M; do b=$$(basename "$$f" .M); $(BUILD)/m2pcm "$$f" "$(BUILD)/music/$$b.PCM" $(PCM_SECS) $(PCM_RATE); done

# SE's songs for DMA sound (the AdLib sound, docs/formats/se_adlib.md): host-rendered from the user's MUSIC.LZC and
# SAVAGE.TIM into build/music/SE00-19.PCM (U6PC format, gitignored); copy them beside the SE pack.
$(BUILD)/se2pcm: tools/se2pcm.c engine/smf.c engine/oplsynth.c engine/sesfx.c dataformats/u6lzc.c dataformats/u6lzw.c
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -Iengine -o $@ $^
# SE's sound effects (docs/rules/se_sound_effects.md): the channel rules on a recorded stream; with the user's SAVAGE.TIM
# each effect through the speaker model as a WAV in build/sfx/ (for listening; gitignored)
$(BUILD)/sesfxtest: tools/sesfxtest.c engine/sesfx.c dataformats/u6lzc.c dataformats/u6lzw.c
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -Iengine -o $@ $^
.PHONY: sesfxtest
sesfxtest: $(BUILD)/sesfxtest
	@mkdir -p $(BUILD)/sfx
	$(BUILD)/sesfxtest $(SE_REFDATA) $(BUILD)/sfx
.PHONY: se-pcm
se-pcm: $(BUILD)/se2pcm
	@mkdir -p $(BUILD)/music
	$(BUILD)/se2pcm $(SE_REFDATA) $(BUILD)/music $(PCM_RATE)

# M10 music ON-TARGET: both targets drive the SAME runtime backend selector (SONG.REQ = a song base
# name; MIDI.CFG byte '1'/'0' sets the toggle) — the game then picks MIDI vs DMA itself.
#
# music-dma: MIDI off => 8-bit DMA sound. Renders the PCM fresh, stages it, boots game.prg on the TT
# (STE-compatible DMA sound), records the emulated audio (Hatari AVI), extracts + checks it is real.
DMA_SONG ?= ULTIMA
.PHONY: music-dma
music-dma: gamedata $(BUILD)/game.prg $(BUILD)/m2pcm
	$(BUILD)/m2pcm "$(REFDATA)/$(DMA_SONG).M" "$(BUILD)/$(DMA_SONG).PCM" 240 12517
	printf '$(DMA_SONG)' > $(BUILD)/SONG.REQ
	printf '0' > $(BUILD)/MIDI.CFG
	rm -f $(BUILD)/dma.avi
	-$(HL) $(HATARI) --machine tt --ttram 4 --addr24 off --monitor vga --tos '$(TOS_TT)' \
	          --sound 50066 --avirecord --avi-vcodec png --avi-file $(BUILD)/dma.avi \
	          --conout 2 --fast-forward on --run-vbls 3500 --harddrive $(BUILD) --auto 'c:\game.prg' 2>&1 | grep -iaE "music backend" || true
	rm -f $(BUILD)/SONG.REQ $(BUILD)/MIDI.CFG
	@if command -v ffmpeg >/dev/null && [ -f $(BUILD)/dma.avi ]; then \
	   ffmpeg -y -i $(BUILD)/dma.avi -vn $(BUILD)/wav/$(DMA_SONG)_dma.wav >/dev/null 2>&1; \
	   echo "extracted audio -> $(BUILD)/wav/$(DMA_SONG)_dma.wav (play it to verify DMA output)"; \
	 else echo "AVI at $(BUILD)/dma.avi (install ffmpeg to auto-extract the audio track)"; fi

# music-tt: MIDI on => MIDI OUT. Stages the .M + MIDI.DAT + MIDI.CFG='1' and launches interactively;
# with your hatari.cfg [Midi] sMidiOutPortName pointing at your MT-32, the ENGINE plays it on the synth.
MUSIC_SONG ?= ULTIMA
.PHONY: music-tt
music-tt: gamedata $(BUILD)/game.prg
	@b=$$(basename '$(MUSIC_SONG)' .M); cp "$(REFDATA)/$$b.M" '$(REFDATA)/MIDI.DAT' $(BUILD)/; printf "$$b" > $(BUILD)/SONG.REQ
	printf '1' > $(BUILD)/MIDI.CFG
	-$(HATARI) --machine tt --ttram 4 --addr24 off --monitor vga --midi on \
	          --tos '$(TOS_TT)' --harddrive $(BUILD) --auto 'c:\game.prg'
	rm -f $(BUILD)/SONG.REQ $(BUILD)/MIDI.CFG
	@echo "played $(MUSIC_SONG) out MIDI (routed by your hatari.cfg [Midi] port)"

# music-st: plain ST => YM2149 PSG (3-voice square). No DMA on the ST, so auto-select picks PSG.
# Stages the .M + SONG.REQ and launches gamest.prg on a 4 MB ST with sound so you hear the chiptune.
PSG_SONG ?= BRIT
.PHONY: music-st
music-st: gamedata-st $(BUILD)/gamest.prg
	@b=$$(basename '$(PSG_SONG)' .M); cp "$(REFDATA)/$$b.M" $(BUILD)/; printf "$$b" > $(BUILD)/SONG.REQ
	-$(HATARI) --machine st --memsize 4 --monitor rgb --sound 44100 \
	          --tos '$(TOS_ST)' --harddrive $(BUILD) --auto 'c:\gamest.prg'
	rm -f $(BUILD)/SONG.REQ $(BUILD)/$(PSG_SONG).M
	@echo "played $(PSG_SONG) on the YM2149 PSG (plain ST)"

# M4 usecode spike: run a real NPC conversation end-to-end (decision gate)
CONVSPIKE_SRC := dataformats/u6lzw.c dataformats/u6conv.c
$(BUILD)/convspike: tools/convspike.c $(CONVSPIKE_SRC)
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $^

convspike: $(BUILD)/convspike
	$(BUILD)/convspike $(REFDATA)/CONVERSE.A

# M6 full conversation VM: drive a real NPC through engine/converse_vm
$(BUILD)/convvm: tools/convvm.c dataformats/u6lzw.c dataformats/u6lzc.c engine/converse_vm.c
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -Iengine -o $@ $^
convvm: $(BUILD)/convvm
	$(BUILD)/convvm $(REFDATA)/CONVERSE.A 5
# the new-game objects by number or tile (the bot's ladders and quest items, docs/design/bot_walkthrough.md)
$(BUILD)/objfind: tools/objfind.c dataformats/u6lzw.c dataformats/u6obj.c dataformats/u6lzc.c
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $^
objfind: $(BUILD)/objfind
$(BUILD)/convkw: tools/convkw.c dataformats/u6lzw.c dataformats/u6lzc.c
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $^
convkw: $(BUILD)/convkw

# conversation-VM unit test (data-block INDEXOF lookup); includes the engine TU
$(BUILD)/cvmtest: tools/cvmtest.c engine/converse_vm.c engine/converse_vm.h
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -Iengine -o $@ tools/cvmtest.c
cvmtest: $(BUILD)/cvmtest
	$(BUILD)/cvmtest

# M6 portrait decode: PORTRAIT.A/.B/.Z (4-byte lib of LZW 56x64) -> contact sheet
PORT_SRC := dataformats/u6lib.c dataformats/u6lzw.c dataformats/u6pal.c tools/png.c
$(BUILD)/portdump: tools/portdump.c $(PORT_SRC)
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $^
portdump: $(BUILD)/portdump
	$(BUILD)/portdump $(REFDATA) $(BUILD)/portraits.png

# M6 background/border decode: PAPER.BMP (whole-file LZW U6Bmp) -> PNG
$(BUILD)/bmpdump: tools/bmpdump.c dataformats/u6lzw.c dataformats/u6pal.c tools/png.c
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $^
bmpdump: $(BUILD)/bmpdump
	$(BUILD)/bmpdump $(REFDATA)/PAPER.BMP $(REFDATA)/U6PAL $(BUILD)/paper.png

# M6 front-end: decode U6 SHAPE files (*.shp) -> PNG (title/menu/intro; shapes.md)
$(BUILD)/shapedump: tools/shapedump.c dataformats/u6lzw.c dataformats/u6pal.c dataformats/u6shape.c tools/png.c
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -Itools -o $@ $^
shapedump: $(BUILD)/shapedump
	$(BUILD)/shapedump $(REFDATA)/MAINMENU.SHP $(REFDATA)/U6PAL $(BUILD)/menu
	$(BUILD)/shapedump $(REFDATA)/TITLES.SHP  $(REFDATA)/U6PAL $(BUILD)/titles

# M6 NPC actors + schedules: place NPCs by game time, render a town, report routines
OBJLIST ?= refdata/st/u6/SAVEGAME/OBJLIST
NPCSCHED_SRC := dataformats/u6actor.c dataformats/u6lzw.c dataformats/u6conv.c \
                dataformats/u6pal.c dataformats/u6map.c engine/world.c engine/rng.c tools/png.c
$(BUILD)/npcsched: tools/npcsched.c $(NPCSCHED_SRC)
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -Iengine -o $@ $^
npcsched: world $(BUILD)/npcsched
	$(BUILD)/npcsched $(REFDATA)/SCHEDULE $(OBJLIST) $(REFDATA)/BASETILE $(REFDATA)/U6PAL \
	    $(REFDATA)/CONVERSE.A $(BUILD)/U6.PAK $(BUILD)/npcs.png 12

# M6 NPC# -> portrait + name mapping: who's-who sheet (real portraits + names)
NPCSHEET_SRC := dataformats/u6lib.c dataformats/u6lzw.c dataformats/u6pal.c dataformats/u6conv.c tools/png.c
$(BUILD)/npcsheet: tools/npcsheet.c $(NPCSHEET_SRC)
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $^
npcsheet: $(BUILD)/npcsheet
	$(BUILD)/npcsheet $(REFDATA) $(BUILD)/npcsheet.png

# M6 conversation transcript test: parse + drive ALL NPCs in CONVERSE.A/.B
$(BUILD)/convtest: tools/convtest.c dataformats/u6lzw.c dataformats/u6conv.c
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $^
check-se-scripts: $(BUILD)/convvm
	sh tools/se_scripts_check.sh $(BUILD)/convvm $(SE_REFDATA)/TALK.LZC
check-md-scripts: $(BUILD)/convvm
	sh tools/md_scripts_check.sh $(BUILD)/convvm $(MD_REFDATA)/TALK.LZC

convtest: $(BUILD)/convtest
	$(BUILD)/convtest $(REFDATA)

# M5 engine logic test (headless): scripted moves -> world-state assertions
ENGINE_SRC := engine/world.c engine/rng.c
ENGINETEST_SRC := dataformats/u6lzw.c dataformats/u6pal.c dataformats/u6map.c \
                  dataformats/u6tile.c $(ENGINE_SRC)
$(BUILD)/enginetest: tools/enginetest.c $(ENGINETEST_SRC)
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -Iengine -Itools -o $@ $^

enginetest: $(BUILD)/enginetest
	$(BUILD)/enginetest $(REFDATA)

# Transfer a Character's parsers (docs/formats/transfer_saves.md)
$(BUILD)/xfertest: tools/xfertest.c engine/transfer.c
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -Iengine -o $@ $^
$(BUILD)/sttest: tools/sttest.c engine/sttune.c engine/sttune.h
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -Iengine -o $@ tools/sttest.c engine/sttune.c
sttest: $(BUILD)/sttest
	$(BUILD)/sttest

xfertest: $(BUILD)/xfertest
	$(BUILD)/xfertest

# combat math unit test (docs/rules/combat.md)
# the conversation face's fast colour matching against its definition (render/portlines.h)
portlinestest: tools/portlinestest.c render/portlines.h dataformats/mul16.h
	@mkdir -p $(BUILD)
	$(HOSTCC) -std=gnu11 -O2 -Wall -Wextra -o $(BUILD)/portlinestest tools/portlinestest.c && $(BUILD)/portlinestest
.PHONY: portlinestest

$(BUILD)/combattest: tools/combattest.c engine/combat.c engine/equip.c engine/monsters.c engine/rng.c
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -Iengine -o $@ $^
combattest: $(BUILD)/combattest
	$(BUILD)/combattest

# save-template shape patchers (record deletion + hull qty): synthetic buffer, no game data
$(BUILD)/savetest: tools/savetest.c engine/save.c
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -Iengine -Iplatform -o $@ $^
savetest: $(BUILD)/savetest
	$(BUILD)/savetest

# run one real U6 conversation through the VM on the host and report its WORKTYPE effects
# (usecode_vm.md §6b): make wtrun NPC=49 KEYWORDS="name job gyps"
$(BUILD)/wtrun: tools/wtrun.c engine/converse_vm.c engine/converse_vm.h dataformats/u6lzw.c
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -Iengine -Idataformats -o $@ tools/wtrun.c dataformats/u6lzw.c
wtrun: $(BUILD)/wtrun
	$(BUILD)/wtrun $(REFDATA) $(NPC) $(KEYWORDS)

# equipment slot-model unit test (docs/rules/equipment.md)
$(BUILD)/equiptest: tools/equiptest.c engine/equip.c engine/combat.c engine/rng.c
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -Iengine -o $@ $^
equiptest: $(BUILD)/equiptest
	$(BUILD)/equiptest

$(BUILD)/magictest: tools/magictest.c engine/magic.c engine/objects.c engine/magic.h engine/objects.h
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -Iengine -o $@ tools/magictest.c engine/magic.c engine/objects.c
magictest: $(BUILD)/magictest
	$(BUILD)/magictest

# ---- M3 render demo: first frame on screen (TT-low 256-color) -------------
OX ?= 336
OY ?= 336

# host: asset pack + golden image + backbuffer->png converter
MKPACK_SRC := dataformats/u6lzw.c dataformats/u6pal.c dataformats/u6map.c \
              dataformats/u6tile.c tools/png.c
$(BUILD)/mkpack: tools/mkpack.c $(MKPACK_SRC)
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $^
$(BUILD)/raw2png: tools/raw2png.c dataformats/u6pal.c tools/png.c
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $^

pack: $(BUILD)/mkpack
	$(BUILD)/mkpack $(REFDATA) $(BUILD)/u6reg.pak $(BUILD)/region_golden.png $(OX) $(OY)

# target: the render-demo .PRG (TT/Falcon arch). Links platform + render.
RDEMO_SRC := platform/detect.c platform/platmem.c platform/platfile.c \
             render/render.c render/rdr_tt.c render/c2p_asm.s render/rdemo.c
# Hybrid 020/no-FPU build (same as game.prg): runs on a stock FPU-less TT/Falcon.
$(BUILD)/rdemo.prg: $(RDEMO_SRC)
	$(call HYBRID_BUILD,$@,$^,obj_rdemo,-DHAVE_RDR_TT)

rdemo: $(BUILD)/rdemo.prg

# ---- performance benchmark: time compose vs c2p present on the TT ------------
BENCH_SRC := platform/detect.c platform/platmem.c platform/platfile.c platform/platinput.c \
             platform/plattime.c platform/platmidi.c platform/platdma.c platform/platpsg.c \
             engine/world.c engine/rng.c engine/converse_vm.c engine/objects.c \
             engine/save.c engine/transfer.c engine/combat.c engine/magic.c engine/music.c engine/smf.c engine/sesfx.c engine/sttune.c engine/oplsynth.c engine/equip.c engine/monsters.c \
             dataformats/u6map.c dataformats/u6actor.c dataformats/u6lzw.c dataformats/u6lzw_68k.s dataformats/u6obj.c dataformats/u6shape.c \
             render/render.c render/rdr_tt.c render/c2p_asm.s render/gamedemo.c
# Hybrid 020/no-FPU build (same as game.prg) + -DBENCH: runs on a stock FPU-less TT.
$(BUILD)/bench.prg: $(BENCH_SRC)
	$(call HYBRID_BUILD,$@,$^,obj_bench,-DBENCH -DHAVE_RDR_TT)

# run the bench headless; BENCH.BIN = 5 big-endian u32 matching gamedemo.c's harness:
# [0]=SCROLL compose (walking), [1]=FULL compose (no cache), [2]=present map-window (c2p+double),
# [3]=unused(0), [4]=N. --conout 2 also prints the per-phase compose split (ph0..ph3).
# --ttram 16 (not 4): the full 256-colour U6.PAK (~2.5 MB) + TPA overflow a 4 MB TT fast pool, so the
# pack load fails and bench.prg aborts with "unknown game magic" (== NULL pak) BEFORE writing BENCH.BIN.
# 8 MB is the threshold; 16 gives margin. (A real 4 MB TT needs a slim/streamed pack — a deployment
# concern, see the fast-pool-tight-on-tt note; the bench measures COMPUTE, so more RAM is fine here.)
bench: world $(BUILD)/bench.prg
	rm -f $(BUILD)/BENCH.BIN
	$(HL) $(HATARI) --machine tt --ttram 16 --addr24 off --monitor vga \
	          --tos '$(TOS_TT)' --harddrive $(BUILD) --auto 'c:\bench.prg' \
	          --fast-forward on --run-vbls 12000 </dev/null >/dev/null 2>&1 || true
	@od -An -tu4 --endian=big -w80 $(BUILD)/BENCH.BIN 2>/dev/null | awk '{n=$$5; if(n>0) printf "TT (32MHz 68030, 256-col)  SCROLL compose: %.1f ms   FULL compose: %.1f ms   present c2p+double: %.1f ms   (per frame, n=%d)\n", $$1*5.0/n, $$2*5.0/n, $$3*5.0/n, n; else print "no BENCH.BIN (TT bench needs --ttram >=8 to fit the full pack)"}' || echo "no BENCH.BIN"

# ---- Falcon frame bench: the SAME harness as `bench`, but the Falcon VIDEL backend (rdr_falcon.c,
# 16-bit truecolor present = NO c2p) on a 68030 @ 16 MHz. Confirms the Falcon frame rate.
BENCH_FALCON_SRC := $(patsubst render/rdr_tt.c,render/rdr_falcon.c,$(BENCH_SRC))
$(BUILD)/benchf.prg: $(BENCH_FALCON_SRC)
	$(call HYBRID_BUILD,$@,$^,obj_benchf,-DBENCH -DHAVE_RDR_FALCON)
bench-falcon: world $(BUILD)/benchf.prg $(BUILD)/NEWDESK.INF
	rm -f $(BUILD)/BENCH.BIN
	-$(HL) $(HATARI) --machine falcon --fast-boot on --monitor vga \
	          --tos '$(TOS_FALC)' --harddrive $(BUILD) --auto 'C:\BENCHF.PRG' \
	          --fast-forward on --run-vbls 12000 </dev/null >/dev/null 2>&1 || true
	@od -An -tu4 --endian=big -w80 $(BUILD)/BENCH.BIN 2>/dev/null | awk '{n=$$5; if(n>0) printf "Falcon (68030) SCROLL compose: %.1f ms   present: %.1f ms   => frame %.1f ms = %.2f fps (n=%d)\n", $$1*5.0/n, $$3*5.0/n, $$1*5.0/n+$$3*5.0/n, 1000.0/($$1*5.0/n+$$3*5.0/n), n; else print "no BENCH.BIN"}' || echo "no BENCH.BIN"

# ---- ST frame bench: the SAME harness as `bench`, but the ST backend (rdr_st.c, 4-plane C c2p)
# on a real 8 MHz 68000 (`--machine st`), so we measure the ACTUAL ST cost the TT bench can't.
# BENCH.BIN is the same 5 u32 [scroll-compose, full-compose, present-c2p, unused, N]. Set
# START_MIN=<0..1439> to force night (exercises the lighting path); stage LIGHTSTY.REQ ('0'/'1'/'2')
# in build/ before running to pick SMOOTH/DITHER/BINARY. Loads the same U6.PAK + U6FE.PAK as the game.
BENCH_ST_SRC := $(filter-out render/rdr_tt.c render/c2p_asm.s,$(BENCH_SRC)) render/rdr_st.c render/c2p_st.s render/ppresent_st.s
# The 68000 builds compile the big game file with -Os (about 250 KB less code: a 4 MB ST must still hold
# the save template with an accessory loaded); its hot code keeps -O2 (OPT_HOT_BEGIN in gamedemo.c).
SMALL_68K = $$(test $$s = render/gamedemo.c && echo -Os)
$(BUILD)/benchst.prg: $(BENCH_ST_SRC)
	@mkdir -p $(BUILD)/obj_benchst
	@for s in $^; do o=$(BUILD)/obj_benchst/`echo $$s | tr / _`.o; \
	  $(CC) -m68000 -std=gnu11 -O2 $(SMALL_68K) -Wall $(WSTYLE) -DBENCH -DHAVE_RDR_ST $(HYBRID_INC) -c $$s -o $$o || exit 1; done
	$(CC) -m68000 -std=gnu11 -O2 -o $@ $(BUILD)/obj_benchst/*.o
	@echo "built $@ (pure 68000, ST-low 16-colour bench)"
# BLIT=1 adds Hatari's --blitter on so a plain-ST run emulates a Blitter-equipped Mega ST (8 MHz +
# Blitter), isolating the Blitter win at the SAME CPU speed as the no-Blitter bench-st baseline.
BLIT ?=
BLIT_FLAG := $(if $(filter 1 on yes,$(BLIT)),--blitter on,)
bench-st: gamedata-st $(BUILD)/benchst.prg
	rm -f $(BUILD)/BENCH.BIN
	$(HL) $(HATARI) --machine st $(BLIT_FLAG) --memsize 4 --monitor rgb \
	          --tos '$(TOS_ST)' --harddrive $(BUILD) --auto 'c:\benchst.prg' \
	          --fast-forward on --run-vbls 20000 </dev/null >/dev/null 2>&1 || true
	@od -An -tu4 --endian=big -w80 $(BUILD)/BENCH.BIN 2>/dev/null | awk '{n=$$5; if(n>0){ printf "ST (8MHz 68000)  SCROLL compose: %.1f ms   FULL compose: %.1f ms   present c2p: %.1f ms   (per frame, n=%d)\n", $$1*5.0/n, $$2*5.0/n, $$3*5.0/n, n; printf "  scroll phases  ph0 static: %.1f  ph1 actors+fg: %.1f  ph2 light+vis: %.1f  ph3 composite: %.1f ms\n", $$6*5.0/n, $$7*5.0/n, $$8*5.0/n, $$9*5.0/n; if($$11>0) printf "  BLITTER  selftest diff: %d   masked blit 11x11 grid: CPU %.1f ms -> Blitter %.1f ms  (%.2fx)\n", $$10, $$12*5.0/n, $$13*5.0/n, ($$13>0?$$12/$$13:0); else print "  BLITTER  absent (CPU blit path; add BLIT=1 to emulate a Mega ST Blitter)"; if($$15>0) printf "  NATIVE-PLANAR INV2 (g_ptmp vs c2p): diff %d over %d frames\n", $$14, $$15; if($$11>0) printf "  PRESENT  selftest diff: %d   present: CPU %.1f ms -> Blitter %.1f ms  (%.2fx)\n", $$16, $$17*5.0/n, $$18*5.0/n, ($$18>0?$$17/$$18:0); } else print "no BENCH.BIN"}' || echo "no BENCH.BIN"

# ---- STE frame bench: same benchst.prg (pure 68000) on an emulated STE, which HAS a Blitter built in.
# This is the real Phase-3 target: 8 MHz 68000 + Blitter. The BENCH harness auto-detects the Blitter
# (rdr_blitter_ok) and reports the CPU-vs-Blitter masked-blit microbench + the byte-identical selftest.
.PHONY: bench-ste
bench-ste: gamedata-st $(BUILD)/benchst.prg
	rm -f $(BUILD)/BENCH.BIN
	$(HL) $(HATARI) --machine ste --memsize 4 --monitor rgb \
	          --tos '$(TOS_STE)' --harddrive $(BUILD) --auto 'c:\benchst.prg' \
	          --fast-forward on --run-vbls 20000 </dev/null >/dev/null 2>&1 || true
	@od -An -tu4 --endian=big -w80 $(BUILD)/BENCH.BIN 2>/dev/null | awk '{n=$$5; if(n>0){ printf "STE (8MHz 68000 + Blitter)  SCROLL compose: %.1f ms   FULL compose: %.1f ms   present: %.1f ms   (per frame, n=%d)\n", $$1*5.0/n, $$2*5.0/n, $$3*5.0/n, n; printf "  scroll phases  ph0 static: %.1f  ph1 actors+fg: %.1f  ph2 light+vis: %.1f  ph3 composite: %.1f ms\n", $$6*5.0/n, $$7*5.0/n, $$8*5.0/n, $$9*5.0/n; if($$11>0) printf "  BLITTER  selftest diff: %d   masked blit 11x11 grid: CPU %.1f ms -> Blitter %.1f ms  (%.2fx)\n", $$10, $$12*5.0/n, $$13*5.0/n, ($$13>0?$$12/$$13:0); else print "  BLITTER  NOT DETECTED (expected on STE!)"; if($$15>0) printf "  NATIVE-PLANAR INV2 (g_ptmp vs c2p): diff %d over %d frames\n", $$14, $$15; if($$11>0) printf "  PRESENT  selftest diff: %d   present: CPU %.1f ms -> Blitter %.1f ms  (%.2fx)\n", $$16, $$17*5.0/n, $$18*5.0/n, ($$18>0?$$17/$$18:0); } else print "no BENCH.BIN"}' || echo "no BENCH.BIN"

# ---- M10 OPL2 synth throughput probe: measure how many mono samples/sec the software FM synth
# can render on each machine (all 9 voices sounding), to decide real-time synth vs host pre-rendered
# PCM per target. Needs no game data. SBENCH_OS = oversampling factor (1 = cheapest). Runs on TT
# (68030) and STE (68000) for both data points. BENCH.BIN = 4 u32: samples, ticks, samples/sec, rate.
SBENCH_OS ?= 1
.PHONY: sbench
sbench: $(BUILD)/bench.prg
	@printf '$(SBENCH_OS)' > $(BUILD)/SBENCH.REQ
	@for m in tt ste; do \
	  rm -f $(BUILD)/BENCH.BIN; \
	  args=""; [ $$m = tt ] && args="--machine tt --ttram 4 --addr24 off --monitor vga --tos '$(TOS_TT)'"; \
	  [ $$m = ste ] && args="--machine ste --tos '$(TOS_STE)'"; \
	  eval $(HL) $(HATARI) $$args --harddrive $(BUILD) --auto 'c:\\bench.prg' \
	       --fast-boot on --fast-forward on --run-vbls 6000 </dev/null >/dev/null 2>&1 || true; \
	  printf "%-4s: " $$m; \
	  od -An -tu4 --endian=big -w80 $(BUILD)/BENCH.BIN 2>/dev/null | awk '{if($$3>0) printf "%d samples/sec (%d samples in %d ticks) vs DMA rate %d => %.1fx realtime headroom\n",$$3,$$1,$$2,$$4,$$3/$$4.0; else print "no BENCH.BIN"}'; \
	done
	@rm -f $(BUILD)/SBENCH.REQ

# ---- INTRO render-cost bench: run the living-room scene (0) through the REAL run_intro and
# report per-frame cost split HOLD vs PAN x compose/c2p+double/output. BENCH.BIN = 8 big-endian
# u32: HOLD{compose,c2p,out,frames} PAN{compose,c2p,out,frames}. (Hatari --run-vbls is flaky at
# self-terminating here, so bound wall-clock with timeout -s KILL; BENCH.BIN is written by the
# program before it returns, so a hard kill after it completes is fine.)
bench-intro: world $(BUILD)/bench.prg
	rm -f $(BUILD)/BENCH.BIN
	printf 1 > $(BUILD)/IBENCH.REQ
	timeout -s KILL 120 env SDL_RENDER_DRIVER=software $(HL) $(HATARI) --machine tt --ttram 4 --addr24 off --monitor vga \
	          --tos '$(TOS_TT)' --harddrive $(BUILD) --auto 'c:\bench.prg' \
	          --fast-boot on --fast-forward on --run-vbls 6000 </dev/null >/dev/null 2>&1 || true
	-pkill -9 hatari 2>/dev/null; rm -f $(BUILD)/IBENCH.REQ
	@od -An -tu4 --endian=big -w80 $(BUILD)/BENCH.BIN 2>/dev/null | awk '{hn=$$4; pn=$$8; \
	  if(hn>0){ printf "HOLD (n=%d): compose %.1f  c2p+dbl %.1f  output %.1f  => %.1f ms/frame (%.1f fps)\n", \
	    hn, $$1*5.0/hn, $$2*5.0/hn, $$3*5.0/hn, ($$1+$$2+$$3)*5.0/hn, 1000.0/(($$1+$$2+$$3)*5.0/hn+0.001) } \
	  if(pn>0){ printf "PAN  (n=%d): compose %.1f  c2p+dbl %.1f  output %.1f  => %.1f ms/frame (%.1f fps)\n", \
	    pn, $$5*5.0/pn, $$6*5.0/pn, $$7*5.0/pn, ($$5+$$6+$$7)*5.0/pn, 1000.0/(($$5+$$6+$$7)*5.0/pn+0.001) } \
	  if(hn==0&&pn==0) print "no BENCH.BIN (intro bench did not complete — raise --run-vbls?)" }' || echo "no BENCH.BIN"

# ---- M5 game demo: a walkable world on the TT --------------------------------
# Default start = the CANONICAL U6 NEW GAME: the pristine OBJLIST puts the Avatar at
# (307,352) — before Lord British's throne (LB sits at 307,348) — with the clock at
# 08:00 (mkworld takes the time of day from the OBJLIST too, so LB is ON the throne).
# The old default (315,367) was LB's NOON dining spot in the great hall, chosen so a
# headless capture could auto-talk him; that scene is still available for the harness:
#   make m5 GX=315 GY=367 START_MIN=720
# (perf figures in docs/design/performance.md were measured on that noon scene).
GX ?= 307
GY ?= 352
MKWORLD_SRC := dataformats/u6lzw.c dataformats/u6lzc.c dataformats/u6lib.c dataformats/u6pal.c dataformats/u6tile.c dataformats/u6obj.c dataformats/u6shape.c dataformats/u6map.c engine/combat.c engine/rng.c
$(BUILD)/mkworld: tools/mkworld.c $(MKWORLD_SRC)
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -Itools -Iengine -o $@ $^ -lm
# Nuvie/ScummVM roof data: indoor/outdoor for lighting comes from roof_map_00.dat,
# extracted host-side from the user's ScummVM install (ultima.dat). NOT shipped — we
# transcode it into our own indoor bitmap; mkworld falls back to floor-tiles if absent.
ULTIMA_DAT ?= /usr/share/scummvm/ultima.dat
.PHONY: roof-extract
roof-extract:
	@mkdir -p $(BUILD)
	@if [ -f "$(ULTIMA_DAT)" ]; then \
	   unzip -o -j "$(ULTIMA_DAT)" "ultima6/maps/u6/roof_map_00.dat" "ultima6/images/roof_tiles.bmp" -d $(BUILD) >/dev/null 2>&1 \
	   && echo "roof: extracted roof_map_00.dat + roof_tiles.bmp from $(ULTIMA_DAT)" \
	   || echo "roof: extract FAILED -> mkworld uses floor-tile fallback, no roofs"; \
	 else echo "roof: $(ULTIMA_DAT) not found -> mkworld uses floor-tile fallback, no roofs"; fi

# `world` writes the PAIR every target loads: U6.PAK (the gameplay core, ~1.1 MB) + U6FE.PAK (the
# sectioned front-end/intro art, ~1.8 MB) — one data set for ST/TT/Falcon; the engine keeps the
# front-end resident or streams it by section group depending on the machine's RAM
# (docs/design/memory_streaming.md). world-st / world-tt are aliases kept for the older targets.
# The pack is built FROM THE PRISTINE NEW-GAME SAVE (mksave synthesizes it from LZOBJBLK +
# LZDNGBLK, the same inputs Nuvie's new game reads): objects, actors, party inventories and
# readied gear, gold, spellbook, reagents all come from that one state, and the SAME file ships
# as the SAVE.000 template the on-target writer patches. GX/GY override the objlist start.
world: $(BUILD)/mkworld $(BUILD)/nuviesave save-template roof-extract
	$(BUILD)/nuviesave $(BUILD)/SAVE.000 $(BUILD)/new.objblk $(BUILD)/new.objlist $(BUILD)/new.inv
	$(BUILD)/mkworld $(REFDATA) $(BUILD)/U6.PAK $(GX) $(GY) $(BUILD)/new.objblk $(BUILD)/new.objlist $(BUILD)/new.inv
world-st world-tt: world
gamedata-st gamedata-tt: world

# M9: the world pack for Savage / Martian, built the way U6's is (same layout, each game's own
# files; SE/MD wrap their compressible files in a one-item .LZC which mkworld unwraps).
# SE_REFDATA / MD_REFDATA are defined with the lzctest target above.
# Start: 0 0 = where the game's own actor list puts the player (as U6); set SE_X/SE_Y or
# MD_X/MD_Y to look somewhere else.
SE_X ?= 0
SE_Y ?= 0
MD_X ?= 0
MD_Y ?= 0
# Objects, actors and party inventories come from each game's own new-game state, as for U6:
# mksave writes the save from LZOBJBLK + LZDNGBLK, nuviesave takes it apart
# (docs/formats/nuvie_save.md "A new game from the original files").
world-se: $(BUILD)/mkworld $(BUILD)/mksave $(BUILD)/nuviesave
	MKWORLD_GAME=savage $(BUILD)/mksave $(SE_REFDATA) $(BUILD)/SAVE.SE
	$(BUILD)/nuviesave $(BUILD)/SAVE.SE $(BUILD)/se.objblk $(BUILD)/se.objlist $(BUILD)/se.inv
	MKWORLD_GAME=savage $(BUILD)/mkworld $(SE_REFDATA) $(BUILD)/SE.PAK $(SE_X) $(SE_Y) $(BUILD)/se.objblk $(BUILD)/se.objlist $(BUILD)/se.inv
world-md: $(BUILD)/mkworld $(BUILD)/mksave $(BUILD)/nuviesave
	MKWORLD_GAME=martian $(BUILD)/mksave $(MD_REFDATA) $(BUILD)/SAVE.MD
	$(BUILD)/nuviesave $(BUILD)/SAVE.MD $(BUILD)/md.objblk $(BUILD)/md.objlist $(BUILD)/md.inv
	MKWORLD_GAME=martian $(BUILD)/mkworld $(MD_REFDATA) $(BUILD)/MD.PAK $(MD_X) $(MD_Y) $(BUILD)/md.objblk $(BUILD)/md.objlist $(BUILD)/md.inv

# SE from a ScummVM save instead (the state that save holds; kept for comparisons).
SE_SCUMMVM_SAVE ?= $(HOME)/.local/share/scummvm/saves/thesavageempire_enh.001
world-se-svm: $(BUILD)/mkworld $(BUILD)/nuviesave
	$(BUILD)/nuviesave "$(SE_SCUMMVM_SAVE)" $(BUILD)/se.objblk $(BUILD)/se.objlist $(BUILD)/se.inv
	MKWORLD_GAME=savage $(BUILD)/mkworld $(SE_REFDATA) $(BUILD)/SE.PAK $(SE_X) $(SE_Y) $(BUILD)/se.objblk $(BUILD)/se.objlist $(BUILD)/se.inv


# host-validate a core pack: render its densest object cluster (terrain+objects)
COREDUMP_SRC := dataformats/u6pal.c dataformats/u6map.c tools/png.c
$(BUILD)/coredump: tools/coredump.c $(COREDUMP_SRC)
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $^
coredump-se: $(BUILD)/coredump world-se
	$(BUILD)/coredump $(BUILD)/SE.PAK $(BUILD)/coredump-se.png
coredump-md: $(BUILD)/coredump world-md
	$(BUILD)/coredump $(BUILD)/MD.PAK $(BUILD)/coredump-md.png

# decode a ScummVM/Nuvie U6 save -> extract surface objects + objlist (host)
$(BUILD)/nuviesave: tools/nuviesave.c
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $^
# synthesize the PRISTINE new-game save (ScummVM layout) from the user's LZOBJBLK + LZDNGBLK:
# the SAVE.000 template the on-target writer patches, and the state the shipped pack is built from
$(BUILD)/mksave: tools/mksave.c dataformats/u6lzw.c dataformats/u6lzc.c
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $^
# Always regenerated (ms): `world-svm` / `save-engine` overwrite build/SAVE.000 with the user's
# ScummVM save, and the pristine pack must never be built from that by accident.
.PHONY: save-template
save-template: $(BUILD)/mksave
	$(BUILD)/mksave $(REFDATA) $(BUILD)/SAVE.000
# dump the objlist's per-actor stat arrays (HP/str/dex/int/party) for verification
$(BUILD)/statprobe: tools/statprobe.c
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $^
# WRITE a ScummVM/Nuvie save (re-serialize surface chunks + actor arrays, preserve rest)
$(BUILD)/nuviewrite: tools/nuviewrite.c
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $^
# analyse the 64 surface super-chunks (partition formula + container/relocation)
$(BUILD)/objprobe: tools/objprobe.c
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -o $@ $^
# build the world from a ScummVM SAVE state (objects+actors+start match ScummVM)
SCUMMVM_SAVE ?= $(HOME)/.local/share/scummvm/saves/ultima6.000
world-svm: $(BUILD)/mkworld $(BUILD)/nuviesave roof-extract
	$(BUILD)/nuviesave "$(SCUMMVM_SAVE)" $(BUILD)/svm.objblk $(BUILD)/svm.objlist $(BUILD)/svm.inv
	$(BUILD)/mkworld $(REFDATA) $(BUILD)/U6.PAK 0 0 $(BUILD)/svm.objblk $(BUILD)/svm.objlist $(BUILD)/svm.inv
	cp '$(SCUMMVM_SAVE)' $(BUILD)/SAVE.000          # the matching save template (pack + template = one state)

# save-WRITE validation: byte-identical round-trip + a move-avatar modification,
# then prove ScummVM loads the written save (swaps it in, captures, restores).
save-roundtrip: $(BUILD)/nuviewrite
	$(BUILD)/nuviewrite "$(SCUMMVM_SAVE)" $(BUILD)/ultima6_rt.000
	cmp "$(SCUMMVM_SAVE)" $(BUILD)/ultima6_rt.000 && echo "round-trip: BYTE-IDENTICAL"
	$(BUILD)/nuviewrite "$(SCUMMVM_SAVE)" $(BUILD)/ultima6_moved.000 --move-avatar 320 360
save-check: save-roundtrip
	sh tools/savecheck.sh $(BUILD)/ultima6_moved.000 $(BUILD)/svm_loaded_moved.png

# Stage the original conversation + portrait libraries onto C: (build/) so the
# game .PRG can load them at runtime (we ship none; these are the user's files).
# GEMDOS 8.3 names: CONVERSE.A / PORTRAIT.A all fit without clipping.
gamedata: world
	cp '$(REFDATA)/CONVERSE.A' '$(REFDATA)/CONVERSE.B' \
	   '$(REFDATA)/PORTRAIT.A' '$(REFDATA)/PORTRAIT.B' $(BUILD)/

# host: render the windowed UI (real font + palette) to a PNG for layout
# iteration against reference screenshots, no emulator needed.
UIPREV_SRC := dataformats/u6pal.c dataformats/u6map.c dataformats/u6lib.c dataformats/u6lzw.c \
              dataformats/u6conv.c engine/world.c engine/rng.c tools/png.c
$(BUILD)/uipreview: tools/uipreview.c $(UIPREV_SRC)
	@mkdir -p $(BUILD)
	$(HOSTCC) $(HOSTCFLAGS) -Iengine -Itools -o $@ $^
uipreview: world $(BUILD)/uipreview
	$(BUILD)/uipreview $(BUILD)/U6.PAK $(REFDATA)/U6PAL $(BUILD)/uipreview.png
	@echo "wrote $(BUILD)/uipreview.png"

GAME_SRC := platform/detect.c platform/platmem.c platform/platfile.c platform/platinput.c \
            platform/plattime.c platform/platmidi.c platform/platdma.c platform/platpsg.c \
            engine/world.c engine/rng.c engine/converse_vm.c engine/objects.c engine/save.c engine/transfer.c \
            engine/combat.c engine/magic.c engine/music.c engine/smf.c engine/sesfx.c engine/sttune.c engine/equip.c engine/monsters.c \
            dataformats/u6map.c dataformats/u6actor.c dataformats/u6lzw.c dataformats/u6lzw_68k.s dataformats/u6obj.c dataformats/u6shape.c \
            render/render.c render/rdr_tt.c render/c2p_asm.s render/gamedemo.c
# 020-OPTIMIZED, FPU-FREE build (resolves the no-FPU vs -m68020-60 conflict).
# Compile each source with -m68020-60 (68020+ integer codegen — bitfield ops, 32-bit
# mul/div, richer addressing; the engine uses NO floats so it emits ZERO FPU ops), but
# LINK against the DEFAULT 68000 soft-float libc. Rationale: the m68020-60 libc's startup
# (checkcpu.o) aborts with "This program requires a 68881..." on an FPU-less machine; the
# 68000 libc has no such gate AND contains no FPU instructions, so it runs everywhere a
# 68000 binary does. Net: 020-fast hot paths (compose/blit) + a libc that runs on a stock
# Falcon030 / FPU-less TT030. (Hand-asm c2p stays 68000.) See docs/design/toolchain.md.
# $(1)=output .prg  $(2)=sources  $(3)=obj subdir  $(4)=extra CFLAGS  $(5)=extra link libs
HYBRID_INC := -Iplatform -Irender -Iengine -Idataformats
# U6E_RELEASE=1 (make release): the player's programs, without the headless test hooks (gamedemo.c TEST_REQ)
# U6E_BOT=1 with it (make bot-prg): the bot's program, a release build that still reads the bot's three files
# U6E_GAME=U6 (or SE, MD): a program that carries only that game (engine/ruleset.h HAS_*; the player's programs)
REL_DEF := $(PROF_X) $(if $(U6E_RELEASE),-DU6E_RELEASE) $(if $(U6E_BOT),-DU6E_BOT) $(if $(U6E_GAME),-DU6E_ONLY_$(U6E_GAME))
define HYBRID_BUILD
	@mkdir -p $(BUILD)/$(3)
	@for s in $(2); do o=$(BUILD)/$(3)/`echo $$s | tr / _`.o; \
	  a=-m68020-60; \
	  case $$s in *plattime.c|*rdr_st.c) a=-m68000;; esac; \
	  $(CC) $$a -std=gnu11 -O2 -Wall $(WSTYLE) $(HYBRID_INC) $(4) $(REL_DEF) -c $$s -o $$o || exit 1; done
	$(CC) -std=gnu11 -O2 -o $(1) $(BUILD)/$(3)/*.o $(5)
	@echo "built $(1) (68020 codegen + 68000 soft-float libc; runs FPU-free)"
endef
# rdr_st.c is forced to -m68000 for the same reason as plattime.c: its Timer-B raster
# interrupt_handler would, under the hard-float -m68020-60 multilib, save FPU regs in its
# prologue (illegal on a stock FPU-less machine). Portable C, so 68000 codegen is fine.
# NOTE: plattime.c is forced to -m68000. Its MFP Timer-A interrupt handler
# (interrupt_handler attribute) would, under the hard-float -m68020-60 multilib,
# emit an FPU register save (fmovem fp0-fp1) in its prologue — an illegal
# instruction on a stock FPU-less TT/Falcon. -m68000 has no FPU so the ISR saves
# only d0-d1/a0-a1. Safe because the whole engine is FPU-free (no FP state to keep).

# UNIFIED flagship (M8): ONE binary that links every backend and picks it at runtime from the
# hardware detection (render.c: EdDI cookie -> vcard/VDI, else _VDO -> Falcon/TT/ST). Covers the whole
# 68020+ tier — TT, Falcon (built-in VIDEL), AND a graphics card / NVDI — from a single .prg. Links
# libgem16 for the VDI/AES path (unused, harmless, on the direct paths). The plain-68000 ST/STE
# (gamest.prg) and the 68000+card (gamevc.prg) stay separate binaries only because a 68020-codegen
# image can't run on a 68000 — the SAME render.c dispatcher drives all of them. See docs/design/renderer-unification.md.
HAVE_ALL := -DHAVE_RDR_ST -DHAVE_RDR_TT -DHAVE_RDR_FALCON -DHAVE_RDR_VCARD
GAME_SRC_UNI := $(GAME_SRC) render/rdr_st.c render/c2p_st.s render/ppresent_st.s render/rdr_falcon.c render/rdr_vcard.c
$(BUILD)/game.prg: $(GAME_SRC_UNI)
	$(call HYBRID_BUILD,$@,$^,obj_tt,$(HAVE_ALL),-lgem16)
game: $(BUILD)/game.prg

# Falcon-only test build (VIDEL 320x240, rdr_falcon.c). Redundant with the unified game.prg (which
# also auto-selects Falcon) but kept as a smaller single-backend image for isolated Falcon testing.
# 8.3 name (gamef.prg) for Hatari GEMDOS-HDD --auto. Same hybrid 020/no-FPU build.
GAME_SRC_FALCON := $(patsubst render/rdr_tt.c,render/rdr_falcon.c,$(GAME_SRC))
$(BUILD)/gamef.prg: $(GAME_SRC_FALCON)
	$(call HYBRID_BUILD,$@,$^,obj_falcon,-DHAVE_RDR_FALCON)
game-falcon: $(BUILD)/gamef.prg

# ST/STE variant (M7): the 16-colour shifter backend (rdr_st.c) + the pack's host-quantised
# palette (U6WW). PURE 68000 (NOT the 020 hybrid) — a plain ST/STE has a 68000, so we compile
# for -m68000 and link the stock 68000 libc. Drops c2p_asm.s (the TT's 8-plane asm); rdr_st uses
# its own 4-plane c2p — hand-asm c2p_st.s (C reference c2p4_lut kept). 8.3 name for Hatari --auto.
GAME_SRC_ST := $(filter-out render/rdr_tt.c render/c2p_asm.s,$(GAME_SRC)) render/rdr_st.c render/c2p_st.s render/ppresent_st.s
# Loads U6.PAK (core) + U6FE.PAK (front-end, streamed by section group on a 4 MB ST) like every target.
$(BUILD)/gamest.prg: $(GAME_SRC_ST)
	@mkdir -p $(BUILD)/obj_st
	@for s in $^; do o=$(BUILD)/obj_st/`echo $$s | tr / _`.o; \
	  $(CC) -m68000 -std=gnu11 -O2 $(SMALL_68K) $(REL_DEF) -Wall $(WSTYLE) -DHAVE_RDR_ST $(HYBRID_INC) -c $$s -o $$o || exit 1; done
	$(CC) -m68000 -std=gnu11 -O2 -o $@ $(BUILD)/obj_st/*.o
	@echo "built $@ (pure 68000, ST-low 16-colour shifter via render.c dispatch)"
game-st: $(BUILD)/gamest.prg

# AMIGA (docs/design/amiga_port.md): the same engine with the Amiga platform layer (platform/amiga/) and
# the AA-chipset backend (render/rdr_aga.c). Cross-compiler: m68k-amigaos-gcc (bebbo amiga-gcc; set
# AMIGA_TC). -m68020 runs on an A1200's 68EC020; -msoft-float keeps it FPU-free like the Atari builds;
# -noixemul links libnix. gamedemo.c's main is renamed (platos_amiga.c's main sets the machine up and
# calls it on a bigger stack). Strip at link (-s): the separate strip tool corrupts hunk files.
AMIGA_TC     ?= $(HOME)/dev/toolchains/amigaos-gcc16/bin
AMIGA_CPU    ?= -m68020                # -m68000 for a plain 68000 Amiga (A500, A600, A2000)
AMIGA_CC     := $(AMIGA_TC)/m68k-amigaos-gcc
AMIGA_SRC    := $(sort $(wildcard platform/amiga/*.c)) $(filter engine/% dataformats/%,$(GAME_SRC)) \
                render/render.c render/rdr_aga.c render/rdr_ecs.c render/c2p_ecs.s render/rdr_rtg.c render/gamedemo.c \
                third_party/c2p-68k/src/c2p_amiga.c
AMIGA_CFLAGS := $(AMIGA_CPU) -msoft-float -noixemul -std=gnu11 -O2 -Wall $(WSTYLE) -DU6E_AMIGA -DHAVE_RDR_AGA -DHAVE_RDR_ECS -DHAVE_RDR_RTG \
                -Iplatform -Iplatform/amiga -Irender -Iengine -Idataformats -Ithird_party/c2p-68k/include
# $(1)=output  $(2)=sources  $(3)=object subdir. The program's main is renamed u6e_main (platos_amiga.c's
# main sets the machine up and calls it on a bigger stack).
define AMIGA_BUILD
	@mkdir -p $(BUILD)/$(3) $(dir $(1))
	@rm -f $(BUILD)/$(3)/*.o
	@for s in $(2); do o=$(BUILD)/$(3)/`echo $$s | tr / _`.o; \
	  m=; case $$s in *gamedemo.c|*selftest.c) m=-Dmain=u6e_main;; esac; \
	  $(AMIGA_CC) $(AMIGA_CFLAGS) $(REL_DEF) $$m -c $$s -o $$o || exit 1; done
	$(AMIGA_CC) $(AMIGA_CPU) -msoft-float -noixemul -s -o $(1) $(BUILD)/$(3)/*.o
	@echo "built $(1) (Amiga, $(patsubst -m%,%,$(strip $(AMIGA_CPU))))"
endef
$(BUILD)/amiga/U6E: $(AMIGA_SRC) $(wildcard platform/amiga/*.h) platform/firstrun.h
	$(call AMIGA_BUILD,$@,$(AMIGA_SRC),obj_amiga)
game-amiga: $(BUILD)/amiga/U6E
.PHONY: game-amiga
# the platform self-test (make check's selftest.prg) on the Amiga: memory pools, files, timing
AMIGA_SELFTEST_SRC := platform/amiga/platos_amiga.c platform/amiga/platmem_amiga.c platform/amiga/platfile_amiga.c \
                      platform/amiga/plattime_amiga.c platform/amiga/detect_amiga.c platform/amiga/platinput_amiga.c \
                      platform/selftest.c
$(BUILD)/amiga/SELFTEST: $(AMIGA_SELFTEST_SRC) $(wildcard platform/amiga/*.h)
	$(call AMIGA_BUILD,$@,$(AMIGA_SELFTEST_SRC),obj_amiga_self)
check-amiga: $(BUILD)/amiga/SELFTEST
	sh tools/amiga/run.sh suite $(BUILD)/selftest-amiga $(BUILD)/amiga/SELFTEST - - - "RESULT:" 300
	@cat $(BUILD)/selftest-amiga/console.txt; grep -q "RESULT: ALL PASS" $(BUILD)/selftest-amiga/console.txt
.PHONY: check-amiga
# (PROF_X: more flags. -DDRVERIFY checks every in-place map redraw against one drawn whole, -DTOPVERIFY the object index)
# KEYPROF: the same ST game with a per-loop timer on the console (--conout 2): every loop pass over
# 50 ms prints its total and the world turn / compose / present / build_blocked split (performance.md).
$(BUILD)/gamestp.prg: $(GAME_SRC_ST)
	@mkdir -p $(BUILD)/obj_stp
	@for s in $^; do o=$(BUILD)/obj_stp/`echo $$s | tr / _`.o; \
	  $(CC) -m68000 -std=gnu11 -O2 $(SMALL_68K) -Wall $(WSTYLE) -DHAVE_RDR_ST -DKEYPROF $(PROF_X) $(HYBRID_INC) -c $$s -o $$o || exit 1; done
	$(CC) -m68000 -std=gnu11 -O2 -o $@ $(BUILD)/obj_stp/*.o
game-st-prof: $(BUILD)/gamestp.prg

# CONVERT.TOS (the first start on the Atari, docs/design/first_boot_convert.md): mksave + nuviesave +
# mkworld linked into one plain-68000 program, their main()s renamed, behind a progress display. The
# game hands over to it when U6.PAK is missing (platform/firstrun.h). Runs on every machine of the line.
CONVERT_TOOLS := mksave nuviesave mkworld st2dos
CONVERT_SRC := tools/convert.c tools/cv_68k.s dataformats/u6lzw.c dataformats/u6lzw_68k.s dataformats/u6lzc.c dataformats/u6lib.c \
               dataformats/u6pal.c dataformats/u6tile.c dataformats/u6obj.c dataformats/u6shape.c dataformats/u6map.c \
               engine/combat.c engine/rng.c
$(BUILD)/CONVERT.TOS: $(CONVERT_SRC) $(foreach t,$(CONVERT_TOOLS),tools/$(t).c) platform/firstrun.h tools/cvhook.h
	@mkdir -p $(BUILD)/obj_cv
	@for t in $(CONVERT_TOOLS); do $(CC) -m68000 -std=gnu11 -O2 -Wall $(WSTYLE) -Idataformats -Itools -Iengine \
	  -Dmain=$${t}_main -c tools/$$t.c -o $(BUILD)/obj_cv/$$t.o || exit 1; done
	$(CC) -m68000 -std=gnu11 -O2 -Wall $(WSTYLE) -Iplatform -Idataformats -Itools -Iengine -o $@ \
	  $(foreach t,$(CONVERT_TOOLS),$(BUILD)/obj_cv/$(t).o) $(CONVERT_SRC) -lm
	@# its static buffers stay small: a big function static is held for the whole run, and on a 4 MB machine
	@# the tileset's block did not fit (first_boot_convert.md §2b, 2026-12-11). Allocate per use instead.
	@b=`$(CROSS)size $@ | awk 'NR==2{print $$3}'`; if [ "$$b" -gt 262144 ]; then \
	  echo "CONVERT.TOS: $$b bytes of static buffers, over 256 KB: make the big statics heap blocks (first_boot_convert.md 2b)"; \
	  rm -f $@; exit 1; fi
convert: $(BUILD)/CONVERT.TOS

# The PC installer (docs/design/pc_installer.md): the converter's tools linked into a program for the player's PC,
# which finds the DOS games, converts them there and copies what the Atari needs onto a card. u6e-install for
# this PC, u6e-install.exe with MinGW (32-bit: it runs on every Windows).
PCI_SRC := installer/pcinstall.c installer/fatimg.c dataformats/u6lzw.c dataformats/u6lzc.c dataformats/u6lib.c dataformats/u6pal.c dataformats/u6tile.c \
           dataformats/u6obj.c dataformats/u6shape.c dataformats/u6map.c engine/combat.c engine/rng.c
PCI_TOOLS := mksave nuviesave mkworld
comma := ,
PCI_CFLAGS := -std=gnu11 -O2 -Wall $(WSTYLE) -Wno-unused-result -DU6E_CV_REAL -D_FILE_OFFSET_BITS=64 -Iinstaller -Iplatform -Idataformats -Itools -Iengine
MINGW_CC ?= i686-w64-mingw32-gcc
PCI_LDFLAGS ?=                          # (the release: -static -s, so it needs no particular glibc)
# $(call PCI_BUILD,compiler,output,object folder,link flags)
define PCI_BUILD
	@mkdir -p $(BUILD)/$(3)
	@for t in $(PCI_TOOLS); do $(1) $(PCI_CFLAGS) -Dmain=$${t}_main -c tools/$$t.c -o $(BUILD)/$(3)/$$t.o || exit 1; done
	$(1) $(PCI_CFLAGS) -o $(2) $(foreach t,$(PCI_TOOLS),$(BUILD)/$(3)/$(t).o) $(PCI_SRC) $(4) -lm
endef
PCI_DEPS := $(PCI_SRC) installer/fatimg.h $(foreach t,$(PCI_TOOLS),tools/$(t).c) tools/cvhook.h
$(BUILD)/u6e-install: $(PCI_DEPS)
	$(call PCI_BUILD,$(HOSTCC),$@,obj_pci,$(PCI_LDFLAGS))
$(BUILD)/u6e-install.exe: $(PCI_DEPS) installer/pcinstall.rc installer/pcinstall.manifest
	@mkdir -p $(BUILD)/obj_pciw
	$(MINGW_CC:gcc=windres) -Iinstaller installer/pcinstall.rc -o $(BUILD)/obj_pciw/pcinstall_rc.o
	$(call PCI_BUILD,$(MINGW_CC) -D__USE_MINGW_ANSI_STDIO=1,$@,obj_pciw,$(BUILD)/obj_pciw/pcinstall_rc.o -static -s -Wl$(comma)--stack$(comma)8388608)
pc-installer: $(BUILD)/u6e-install $(BUILD)/u6e-install.exe
# the disk-image writer (installer/fatimg.c) under the address and undefined-behaviour checkers
pc-installer-test: installer/fatimg.c installer/fatimg.h installer/test/fatimg_drv.c
	@mkdir -p $(BUILD)
	$(HOSTCC) -std=gnu11 -g -Wall -fsanitize=address,undefined -Wl$(comma)--wrap=fwrite -Iinstaller -o $(BUILD)/fatimg_drv installer/test/fatimg_drv.c installer/fatimg.c
	python3 installer/test/fatimg_test.py $(BUILD)/fatimg_drv
.PHONY: pc-installer pc-installer-test

# The Amiga's converter (CONVERT, docs/design/amiga_port.md step 6): the same tools and convert.c with
# U6E_AMIGA; tools/cv_amiga.h is forced into every file so the tools' "./NAME" paths reach AmigaDOS as
# "NAME". For a 68000, so that one converter serves every Amiga. Built with __MINT__ unset, so mkworld also writes the ECS's 32 colours.
AMIGA_CV_CPU   := -m68000
AMIGA_CV_FLAGS := $(AMIGA_CV_CPU) -msoft-float -noixemul -std=gnu11 -O2 -Wall -Wno-format $(WSTYLE) -DU6E_AMIGA -include tools/cv_amiga.h \
                  -Iplatform -Idataformats -Itools -Iengine
$(BUILD)/amiga/CONVERT: $(CONVERT_SRC) tools/cv_amiga.c tools/cv_amiga.h $(foreach t,$(CONVERT_TOOLS),tools/$(t).c) platform/firstrun.h tools/cvhook.h
	@mkdir -p $(BUILD)/obj_amiga_cv $(BUILD)/amiga
	@for t in $(CONVERT_TOOLS); do $(AMIGA_CC) $(AMIGA_CV_FLAGS) -Dmain=$${t}_main -c tools/$$t.c -o $(BUILD)/obj_amiga_cv/$$t.o || exit 1; done
	@for s in $(CONVERT_SRC) tools/cv_amiga.c; do o=$(BUILD)/obj_amiga_cv/`echo $$s | tr / _`.o; \
	  $(AMIGA_CC) $(AMIGA_CV_FLAGS) -c $$s -o $$o || exit 1; done
	$(AMIGA_CC) $(AMIGA_CV_CPU) -msoft-float -noixemul -o $@.dbg $(BUILD)/obj_amiga_cv/*.o
	$(AMIGA_TC)/m68k-amigaos-strip -o $@ $@.dbg
	@chmod 755 $@   # strip -o drops the x bit, and a host folder mounted on the Amiga gives it no 'e' bit without it
convert-amiga: $(BUILD)/amiga/CONVERT
.PHONY: convert-amiga

# ---- TT single-backend build: the 256-colour TT backend (rdr_tt.c, 8-plane c2p) alone (the unified
# game.prg also covers the TT). Same data + memory policy as every target: U6.PAK core + the U6FE.PAK
# front-end, resident or streamed by section group from the machine's free RAM at boot
# (docs/design/memory_streaming.md) — this is what lets a STOCK 4 MB TT boot the whole game.
$(BUILD)/gamett.prg: $(GAME_SRC)
	$(call HYBRID_BUILD,$@,$^,obj_tt_slim,-DHAVE_RDR_TT)
game-tt: $(BUILD)/gamett.prg

# TT shot: prove the 256-colour build renders correctly AND fits at the STOCK --ttram 4.
shot-tt: gamedata-tt $(BUILD)/gamett.prg
	rm -f $(BUILD)/gamett.avi $(BUILD)/gamett_screen.png
	$(HL) $(HATARI) --machine tt --ttram 4 --addr24 off --monitor vga \
	          --tos '$(TOS_TT)' --harddrive $(BUILD) --auto 'c:\gamett.prg' \
	          --fast-forward on --run-vbls 8000 \
	          --avirecord --avi-vcodec png --avi-file $(BUILD)/gamett.avi 2>/dev/null || true
	-ffmpeg -y -i $(BUILD)/gamett.avi -update 1 $(BUILD)/gamett_screen.png 2>/dev/null
	@echo "wrote $(BUILD)/gamett_screen.png (TT 256-colour @ stock 4 MB)"

# GRAPHICS-CARD variant (M8): the VDI card backend (rdr_vcard.c) instead of the direct-hardware
# ST/TT/Falcon ones. Runs as a GEM app (rdr_vcard does appl_init + takes the screen with wind_update)
# and presents the 320x240 frame centred on the card via VDI (c2p -> vr_trnfm -> vro_cpyfm). PURE
# 68000 (a card can sit on any Atari, incl. a plain-68000 ST) + libgem16 (VDI/AES) + rdr_vcard's own
# portable C c2p (drops c2p_asm.s). Full pack (a card machine has the RAM); no ST-stream front-end.
# 256-colour card path is validated; run a truecolour-capable card in a 256-colour mode (see
# docs/design/vcard-aranym-rig.md). Test under ARAnyM+fVDI+AFROS.
GAME_SRC_VCARD := $(filter-out render/rdr_tt.c render/c2p_asm.s,$(GAME_SRC)) render/rdr_vcard.c
$(BUILD)/gamevc.prg: $(GAME_SRC_VCARD)
	@mkdir -p $(BUILD)/obj_vc
	@for s in $^; do o=$(BUILD)/obj_vc/`echo $$s | tr / _`.o; \
	  $(CC) -m68000 -std=gnu11 -O2 $(SMALL_68K) $(REL_DEF) -Wall $(WSTYLE) -DHAVE_RDR_VCARD $(HYBRID_INC) -c $$s -o $$o || exit 1; done
	$(CC) -m68000 -std=gnu11 -O2 -o $@ $(BUILD)/obj_vc/*.o -lgem16
	@echo "built $@ (pure 68000 + card; VDI backend via render.c dispatch, libgem16)"
game-vcard: $(BUILD)/gamevc.prg

# 68000 graphics-card variant (M8): the card backend for a Mega ST/STe + a VDI card (e.g. ATW800/2 with
# NVDI). Same as gamevc.prg — kept as a separate 8.3 image name for the 4 MB Mega install; the memory
# policy (streamed front-end + on-demand libraries on tight RAM) is the same runtime code in every
# build now (docs/design/memory_streaming.md). Gameplay tiles are 8-bit, so the card shows full 256
# colour (or the card's truecolour mode).
GAME_SRC_VCARD_ST := $(filter-out render/rdr_tt.c render/c2p_asm.s,$(GAME_SRC)) render/rdr_vcard.c
$(BUILD)/gamevcs.prg: $(GAME_SRC_VCARD_ST)
	@mkdir -p $(BUILD)/obj_vcs
	@for s in $^; do o=$(BUILD)/obj_vcs/`echo $$s | tr / _`.o; \
	  $(CC) -m68000 -std=gnu11 -O2 $(SMALL_68K) -Wall $(WSTYLE) -DHAVE_RDR_VCARD $(HYBRID_INC) -c $$s -o $$o || exit 1; done
	$(CC) -m68000 -std=gnu11 -O2 -o $@ $(BUILD)/obj_vcs/*.o -lgem16
	@echo "built $@ (pure 68000 + card; libgem16)"
game-vcard-st: $(BUILD)/gamevcs.prg

# (world-st / gamedata-st: aliases of `world`, defined next to it.)

# interactive: walk the U6 world on an emulated TT
run-game: gamedata $(BUILD)/game.prg
	rm -f $(BUILD)/COMBAT.BIN $(BUILD)/NPCWALK.BIN     # ensure no headless scenario
	printf 1 > $(BUILD)/MENU.REQ                       # interactive boot -> title/main menu (must be non-empty)
	$(HATARI) --machine tt --ttram 4 --addr24 off --monitor vga \
	          --tos '$(TOS_TT)' --harddrive $(BUILD) --auto 'c:\game.prg'

# NEWDESK.INF with a "#Z 01 C:\GAMEF.PRG@" auto-run entry: TOS 4.04's desktop
# ignores Hatari --auto, but DOES auto-launch the #Z application named in the
# NEWDESK.INF it finds on the boot drive (C:\). This is how a real Falcon would
# autostart the game too. (Mechanism learned from the falcon-port project.)
$(BUILD)/NEWDESK.INF:
	@mkdir -p $(BUILD)
	@printf '#a000000\r\n#b000000\r\n#c7770007000600070055200505552220770557075055507703111103\r\n#d                                             \r\n#Z 01 C:\\GAMEF.PRG@ \r\n#E 18 01 00 06 00 23 00 00 00 00 \r\n#M 00 01 00 FF C HARD DISK@ @ \r\n#M 00 00 00 FF A FLOPPY DISK@ @ \r\n#T 00 03 02 FF   TRASH@ @ \r\n' > $@

# interactive: walk the U6 world on an emulated stock Falcon (VIDEL 320x240, real
# TOS 4.04, NO FPU). --conout 2 mirrors the game's console to this terminal.
run-game-falcon: gamedata $(BUILD)/gamef.prg $(BUILD)/NEWDESK.INF
	$(HATARI) --machine falcon --fast-boot on --conout 2 \
	          --tos '$(TOS_FALC)' --harddrive $(BUILD) --auto 'C:\GAMEF.PRG'

# headless Falcon capture from the ScummVM SAVE state — the clean native-320x240
# bug-hunt rig (no TT letterbox / 2x doubling). Stock Falcon, no FPU, real TOS 4.04.
m5-svm-falcon: world-svm $(BUILD)/gamef.prg $(BUILD)/NEWDESK.INF
	cp '$(REFDATA)/CONVERSE.A' '$(REFDATA)/CONVERSE.B' '$(REFDATA)/PORTRAIT.A' '$(REFDATA)/PORTRAIT.B' $(BUILD)/
	rm -f $(BUILD)/gamef.avi $(BUILD)/gamef_screen.png $(BUILD)/SAVEDEMO.REQ   # no save demo => static render
	$(HL) $(HATARI) --machine falcon --fast-boot on --conout 2 \
	          --tos '$(TOS_FALC)' --harddrive $(BUILD) --auto 'C:\GAMEF.PRG' \
	          --fast-forward on --run-vbls 3500 \
	          --avirecord --avi-vcodec png --avi-file $(BUILD)/gamef.avi 2>/dev/null || true
	-ffmpeg -y -i $(BUILD)/gamef.avi -update 1 $(BUILD)/gamef_screen.png 2>/dev/null
	@echo "wrote $(BUILD)/gamef_screen.png (Falcon VIDEL 320x240, ScummVM-save state)"

# M8: Falcon 16-bit TRUECOLOR capture. Same rig as m5-svm-falcon but stages VIDEO.CFG='T' so the
# engine calls rdr_prefer_truecolor -> VIDEL BPS16 (0x114). The AVI captures the REAL VIDEL output
# (16-bit direct colour), so this validates the 565 expand-present path (not just the backbuffer).
m5-svm-falcon-tc: world-svm $(BUILD)/gamef.prg $(BUILD)/NEWDESK.INF
	cp '$(REFDATA)/CONVERSE.A' '$(REFDATA)/CONVERSE.B' '$(REFDATA)/PORTRAIT.A' '$(REFDATA)/PORTRAIT.B' $(BUILD)/
	rm -f $(BUILD)/gameftc.avi $(BUILD)/gameftc_screen.png $(BUILD)/SAVEDEMO.REQ   # no save demo => static render
	printf 'T' > $(BUILD)/VIDEO.CFG                                            # request truecolor present
	$(HL) $(HATARI) --machine falcon --fast-boot on --conout 2 \
	          --tos '$(TOS_FALC)' --harddrive $(BUILD) --auto 'C:\GAMEF.PRG' \
	          --fast-forward on --run-vbls 3500 \
	          --avirecord --avi-vcodec png --avi-file $(BUILD)/gameftc.avi 2>/dev/null || true
	@rm -f $(BUILD)/VIDEO.CFG                                                  # un-stage (default = indexed)
	-ffmpeg -y -i $(BUILD)/gameftc.avi -update 1 $(BUILD)/gameftc_screen.png 2>/dev/null
	@echo "wrote $(BUILD)/gameftc_screen.png (Falcon VIDEL 320x240 16-bit TRUECOLOR)"

# PIXEL-PERFECT screenshot: stage SHOT.REQ so the engine dumps its 320x200 chunky
# backbuffer (+palette) to SHOT.DAT, then convert host-side. NO emulator scaling/
# aspect/overscan in the imaging path — image pixel == logical pixel. The clean
# rig for tile-alignment / bug-hunt work. Runs on the stock Falcon (no FPU).
shot-falcon: world-svm $(BUILD)/gamef.prg $(BUILD)/NEWDESK.INF
	cp '$(REFDATA)/CONVERSE.A' '$(REFDATA)/CONVERSE.B' '$(REFDATA)/PORTRAIT.A' '$(REFDATA)/PORTRAIT.B' $(BUILD)/
	rm -f $(BUILD)/SHOT.DAT $(BUILD)/shot.png $(BUILD)/SAVEDEMO.REQ
	printf 'x' > $(BUILD)/SHOT.REQ                         # stage the dump sentinel (non-empty: load_file rejects 0-byte)
	-$(HL) $(HATARI) --machine falcon --fast-boot on --conout 2 \
	          --tos '$(TOS_FALC)' --harddrive $(BUILD) --auto 'C:\GAMEF.PRG' \
	          --fast-forward on --run-vbls 4000 2>/dev/null
	@rm -f $(BUILD)/SHOT.REQ                               # un-stage (normal runs don't dump)
	@test -f $(BUILD)/SHOT.DAT || { echo "FAIL: engine did not write SHOT.DAT"; exit 1; }
	python3 tools/shot2png.py $(BUILD)/SHOT.DAT $(BUILD)/shot.png
	@echo "wrote $(BUILD)/shot.png (pixel-perfect 320x200, 1:1)"

# M9: boot Savage Empire / Martian Dreams from the shared Falcon binary and pixel-dump the screen.
# Each runs from its own folder (build/se-run, build/md-run) holding its pack under the loaded name
# (PACK_NAME = U6.PAK), so the U6 pack in build/ is never overwritten. The engine tells the game by
# the pack's magic (SEWT / MDWT). $(1) = se|md, $(2) = SE|MD, $(3) = the world target.
define SHOT_WOU
shot-$(1): $(3) $(BUILD)/gamef.prg $(BUILD)/NEWDESK.INF
	rm -rf $(BUILD)/$(1)-run && mkdir -p $(BUILD)/$(1)-run
	cp $(BUILD)/$(2).PAK $(BUILD)/$(1)-run/U6.PAK
	cp $(BUILD)/gamef.prg $(BUILD)/NEWDESK.INF $(BUILD)/$(1)-run/
	printf 'x' > $(BUILD)/$(1)-run/SHOT.REQ
	-$$(HL) $$(HATARI) --machine falcon --fast-boot on --conout 2 \
	          --tos '$$(TOS_FALC)' --harddrive $(BUILD)/$(1)-run --auto 'C:\GAMEF.PRG' \
	          --fast-forward on --run-vbls 4000 2>/dev/null
	@test -f $(BUILD)/$(1)-run/SHOT.DAT || { echo "FAIL: engine did not write SHOT.DAT ($(2) boot)"; exit 1; }
	python3 tools/shot2png.py $(BUILD)/$(1)-run/SHOT.DAT $(BUILD)/shot-$(1).png
	@echo "wrote $(BUILD)/shot-$(1).png"
endef
$(eval $(call SHOT_WOU,se,SE,world-se))
$(eval $(call SHOT_WOU,md,MD,world-md))

# The bot's quick check after a change (docs/design/bot_harness.md §5b): U6 castle + bridge against
# the baseline in build/bot-baseline (take it at a good commit: tools/bot/smoke.sh baseline), and
# the Savage Empire smoke run. The SE talk sweep is separate: python3 tools/bot/se.py OUT talk.
bot-smoke: bot-prg convkw $(BUILD)/mksave world-se $(BUILD)/NEWDESK.INF
	tools/bot/smoke.sh

# SE conversations on the VM (converse.md §6c): stage SETALK.BIN in a copy of the SE run folder, talk to
# Kysstaa (name / join / bye, then wait) and check what the engine reports.
check-se-talk: world-se $(BUILD)/gamef.prg $(BUILD)/NEWDESK.INF
	rm -rf $(BUILD)/se-talk && mkdir -p $(BUILD)/se-talk
	cp $(BUILD)/SE.PAK $(BUILD)/se-talk/U6.PAK
	cp $(BUILD)/gamef.prg $(BUILD)/NEWDESK.INF $(BUILD)/se-talk/
	printf 'x' > $(BUILD)/se-talk/SETALK.BIN
	-$(HL) $(HATARI) --machine falcon --fast-boot on --conout 2 \
	          --tos '$(TOS_FALC)' --harddrive $(BUILD)/se-talk --auto 'C:\GAMEF.PRG' \
	          --fast-forward on --run-vbls 4000 </dev/null 2>/dev/null | tr -d '\r' > $(BUILD)/se-talk/console.txt
	@grep -a -A1 SETALK $(BUILD)/se-talk/console.txt
	@for want in 'scripts=1' 'talking=1' 'ask=1' 'kysstaa in party=1' 'met flag=1' 'talking after bye=0' \
	             'kysstaa in party after wait=0' 'flag15 after wait=1'; do \
	    grep -aq "SETALK $$want" $(BUILD)/se-talk/console.txt || { echo "FAIL: SETALK $$want"; exit 1; }; done
	@echo "SE talk: ALL PASS"

# SE U)se (docs/rules/se_use.md): stage SEUSE.BIN; the engine eats, searches a crate, works a sliding door
# (open, shut, blocked), checks the usable list, and gets an item and gold.
# Martian Dreams: the game layer's self-tests on MD.PAK (md_look.md, md_combat.md)
# Ultima VI: a fallen companion's body and the save (DEATH.REQ '2', docs/rules/combat.md section 3d)
check-u6-body: world $(BUILD)/gamef.prg $(BUILD)/NEWDESK.INF
	rm -rf $(BUILD)/u6-body && mkdir -p $(BUILD)/u6-body
	cp $(BUILD)/U6.PAK $(BUILD)/U6FE.PAK $(BUILD)/gamef.prg $(BUILD)/NEWDESK.INF $(BUILD)/u6-body/
	$(BUILD)/mksave refdata/dos/u6 $(BUILD)/u6-body/SAVE.000 >/dev/null; printf '2' > $(BUILD)/u6-body/DEATH.REQ
	-$(HL) $(HATARI) --machine falcon --fast-boot on --conout 2 \
	          --tos '$(TOS_FALC)' --harddrive $(BUILD)/u6-body --auto 'C:\GAMEF.PRG' \
	          --fast-forward on --run-vbls 14000 </dev/null 2>/dev/null | tr -d '\r' > $(BUILD)/u6-body/console.txt
	@grep -a "DE2 " $(BUILD)/u6-body/console.txt
	@for want in 'body in the save (2 = holds something)=2' 'bag as before=1' 'rope from the bag=1' 'sword=1' 'no body left in the save=1' \
	             'again: rope and sword=1' 'what the old body held=1' 'both bodies gone=1' 'at the throne room=1' \
	             'two on a level: rope and sword=1' 'bags=1' 'none left=1'; do \
	    grep -a -F -q "$$want" $(BUILD)/u6-body/console.txt || { echo "FAILED: $$want"; exit 1; }; done; echo "U6 body: ALL PASS"
.PHONY: check-u6-body
# what hatched, its things, bodies and fields through a save and out of the window, as DOS (save_load.md §5b, eggs.md §7b)
check-u6-temps: world $(BUILD)/gamef.prg $(BUILD)/NEWDESK.INF
	rm -rf $(BUILD)/u6-temps && mkdir -p $(BUILD)/u6-temps
	cp $(BUILD)/U6.PAK $(BUILD)/U6FE.PAK $(BUILD)/gamef.prg $(BUILD)/NEWDESK.INF $(BUILD)/u6-temps/
	$(BUILD)/mksave refdata/dos/u6 $(BUILD)/u6-temps/SAVE.000 >/dev/null; printf '5' > $(BUILD)/u6-temps/LOAD.REQ
	-$(HL) $(HATARI) --machine falcon --fast-boot on --conout 2 \
	          --tos '$(TOS_FALC)' --harddrive $(BUILD)/u6-temps --auto 'C:\GAMEF.PRG' \
	          --fast-forward on --run-vbls 14000 </dev/null 2>/dev/null | tr -d '\r' > $(BUILD)/u6-temps/console.txt
	@grep -a "TP " $(BUILD)/u6-temps/console.txt
	@if grep -a "^TP " $(BUILD)/u6-temps/console.txt | grep -v "hatched=\|cycle=" | grep -q "=0"; then echo "FAILED"; exit 1; fi
	@grep -a -q "TP the eggs armed again=1" $(BUILD)/u6-temps/console.txt || { echo "FAILED: it did not finish"; exit 1; }; echo "U6 temporaries: ALL PASS"
.PHONY: check-u6-temps

# The ST's picture (tools/stframes/run.sh): the player's program on a 4 MB Mega STe, every frame of still play, of a standing
# talk and of a talk opening and closing looked at (docs/design/palette_lowcolor.md, "Every frame looked at"). About 4 minutes.
# Needs python3 with numpy and Pillow, and ffmpeg.
check-st-frames: world
	$(MAKE) BUILD=$(BUILD)/rel/u6 U6E_RELEASE=1 U6E_GAME=U6 game-st
	rm -rf $(BUILD)/stframes && mkdir -p $(BUILD)/stframes/hd
	cp $(BUILD)/U6.PAK $(BUILD)/U6FE.PAK refdata/dos/u6/CONVERSE.? refdata/dos/u6/PORTRAIT.? refdata/dos/u6/*.M refdata/dos/u6/MIDI.DAT $(BUILD)/stframes/hd/
	cp $(BUILD)/rel/u6/gamest.prg $(BUILD)/stframes/hd/GAMEST.PRG
	$(BUILD)/mksave refdata/dos/u6 $(BUILD)/stframes/hd/SAVE.000 >/dev/null
	tools/stframes/run.sh $(BUILD)/stframes/hd $(BUILD)/stframes/out
.PHONY: check-st-frames

# The same for an original-chipset Amiga (tools/amiga/talk_frames.sh): a talk opens and closes in one frame each, on a 68000 and on a
# 68020. About 4 minutes, in Amiberry.
check-amiga-talk: world
	$(MAKE) BUILD=$(BUILD)/rel68k/u6 AMIGA_CPU=-m68000 U6E_RELEASE=1 U6E_GAME=U6 game-amiga
	rm -rf $(BUILD)/amitalk && mkdir -p $(BUILD)/amitalk/hd
	cp $(BUILD)/U6.PAK $(BUILD)/U6FE.PAK $(BUILD)/U6ECS.PAK refdata/dos/u6/CONVERSE.? refdata/dos/u6/PORTRAIT.? refdata/dos/u6/*.M refdata/dos/u6/MIDI.DAT $(BUILD)/amitalk/hd/
	cp $(BUILD)/rel68k/u6/amiga/U6E $(BUILD)/amitalk/hd/
	$(BUILD)/mksave refdata/dos/u6 $(BUILD)/amitalk/hd/SAVE.000 >/dev/null
	tools/amiga/talk_frames.sh $(BUILD)/amitalk/hd $(BUILD)/amitalk/out
.PHONY: check-amiga-talk

# The converters against the packs the bots play (tools/converter_check.sh)
check-converter: world world-se world-md pc-installer
	sh tools/converter_check.sh $(BUILD) $(REFDATA) $(SE_REFDATA) $(MD_REFDATA)
.PHONY: check-converter
check-md-use: world-md $(BUILD)/gamef.prg $(BUILD)/NEWDESK.INF
	rm -rf $(BUILD)/md-use && mkdir -p $(BUILD)/md-use
	cp $(BUILD)/MD.PAK $(BUILD)/md-use/U6.PAK && cp $(BUILD)/SAVE.MD $(BUILD)/md-use/SAVE.000
	cp $(BUILD)/gamef.prg $(BUILD)/NEWDESK.INF $(BUILD)/md-use/
	printf 'x' > $(BUILD)/md-use/MDUSE.BIN
	-$(HL) $(HATARI) --machine falcon --fast-boot on --conout 2 \
	          --tos '$(TOS_FALC)' --harddrive $(BUILD)/md-use --auto 'C:\GAMEF.PRG' \
	          --fast-forward on --run-vbls 30000 </dev/null 2>/dev/null | tr -d '\r' > $(BUILD)/md-use/console.txt
	@$(MAKE) -s --no-print-directory md-use-verify
# the pass list, shared by the Atari run above and the Amiga one (check-md-use-amiga)
MDUSE_LOG ?= $(BUILD)/md-use/console.txt
md-use-verify:
	@grep -a "MD " $(MDUSE_LOG)
	@for want in 'game==martian=1' 'ready class gloves=1' 'look lamp fuel=1' 'look lamp empty=1' 'look candle plenty=1' \
	             'look lantern low=1' 'look wheelbarrow=1' 'look rail car empty=1' 'look door rusted=1' 'look door locked=1' \
	             'look ray gun=1' 'look cabinet=1' 'look panel loose=1' 'look panel in pack=1' 'look seed ripe=1' \
	             'look counted=1' 'look strap Spector talks=1' 'solo keys name the list=1' 'solo display steps the list=1' 'Coker waits, a struck worker fights back=1' 'mirror shows who stands south=1' 'join full=1' 'talk runs the script=1' 'event door found=1' 'event 7 opens the door=1' 'get panel won'"'"'t budge=1' 'get ice melts=1' 'get radium burns=1' 'drop bucket takes ice=1' 'save keeps a dropped thing changed after=1' 'save drops part of a stack=1' 'save drops a bag'"'"'s contents once=1' 'save test leaves the save as it was=1' 'save top test holder found=1' 'save puts a new thing on top=1' 'save keeps the contents linked=1' 'drop ice fills the bucket=1' 'drop no pack in a pack=1' 'drop onto a hole lies there=1' 'moved onto a tile on top in the save=1' 'alone lifts with its own strength=1' 'dream winged shoes path=1' 'dream self copies the Avatar=1' 'forced path diagonal=1' 'use barge lever stuck=1' 'use barge lever=1' 'get dollars=1' 'get tracking motor=1' 'talk vars=1' 'move fastened=1' 'move motor needs a surface=1' 'move prompt=1' 'use crate opens=1' 'use crate nailed=1' 'use door opens=1' 'use automatic door=1' 'use gate=1' 'use can'"'"'t be used=1' 'use shovel asks On=1' \
	             'level solo refused=1' 'level ground down=1' 'level party came along=1' 'level beside the hole=1' 'level exit up=1' 'level stairs lower half=1' 'level stairs upper half=1' 'level chamber needs power=1' 'level chamber=1' 'level drill onto the entrance=1' 'level drill goes down=1' 'level 3 way hatches the ammonoids=1' 'clear re-arms the eggs=1' 'event 110 hatches the maw=1' 'egg table=1' 'egg period=1' 'egg by day=1' 'egg gated=1' 'egg creature=1' 'egg heard=1' 'egg bottle=1' 'event 6 opens the gate, kept=1' 'use drill a cave in'"'"'s part=1' 'move to the leader=1' 'move to the leader, a companion'"'"'s=1' \
	             'use nothing to light with=1' 'use torch lit with a match=1' 'use torch burns out=1' 'use lantern no fuel=1' 'use lantern burns oil=1' 'use oil fills the lantern=1' 'use oil already full=1' 'use lantern put out=1' 'use book incinerated=1' 'use flame no effect=1' 'use rubles pyre=1' 'use pyre burns yourself=1' 'use candle went out=1' 'use lantern out of fuel=1' 'use light level=1' 'use readied lantern put out=1' 'use lamp taken off goes out=1' 'use lit torch taken off=1' 'use candle into the hand=1' \
	             'use oil unsticks the door=1' 'use door not rusted=1' 'use potash no effect=1' 'use out of range=1' 'use On the ground=1' \
	             'use read the affidavit=1' 'use read a book=1' 'use can'"'"'t read it=1' 'use rubber gloves readied=1' 'use tongs readied=1' 'use mirror shows yourself=1' 'use manuscript in the mailbox=1' 'use spittoon=1' 'use ruby slippers click=1' 'use bucket pours=1' 'use buckets both empty=1' 'use air bottle revives=1' 'use air bottle readies again=1' 'move counted asks=1' 'mode cycle=1' 'use air bottle beyond help=1' 'use air bottle heals=1' 'use air not needed=1' 'use instruments=1' 'lever locks=1' 'lever opens a door=1' 'lever no door=1' 'lever power on=1' 'lever surface power=1' 'lever coal=1' 'lever lenses and canals=1' 'lever odd and dream=1' 'lever drawbridge=1' 'conveyor carries coal=1' 'power at load=1' 'use switch bar=1' 'use drill=1' 'use panel=1' 'use panel cabinet 4 flags=1' 'paralysis HP colour=1' 'use track=1' 'use cable spool=1' 'use hints=1' 'use dig no effect=1' 'use dig=1' 'use bury plants the seed=1' 'use pod opens=1' 'use unearth=1' 'use fill=1' 'use load rail car=1' 'use unload rail car=1' 'use pile moves=1' 'use wheelbarrow=1' 'use coal into furnace=1' 'use pry and nail=1' 'use geode=1' 'use hatch=1' 'use feed the mound=1' 'use acid=1' 'use sextant=1' 'use spyglass=1' 'use switch bar turns=1' 'use bucket=1' 'use water the seed=1' 'load globals=1' 'load talk flags=1' 'load combat modes=1' 'save round trip=1' 'save keeps the unknown block=1' 'use berries=1' 'use nausea berry=1' 'use cannon loads=1' 'use cannon blows the door down=1' 'save berries and dizziness=1' 'save keeps a kept creature=1' 'save keeps a moved person=1' 'save frees a gone creature'"'"'s slot=1' 'save keeps a hatched one hatched=1' 'save keeps a hidden maw=1' 'save keeps a tentacle linked=1' 'save keeps a hatched thing=1' 'save forgets the gone ones=1' 'use pool table=1' 'use organ=1' 'use lens holder=1' 'use drill ore=1' 'use ray gun setting=1' 'use radium chips charge=1' 'use radium installed=1' 'use panel sprayer=1' 'use panel lenses=1' 'use panel canals=1' 'use belt on rollers=1' 'use spray gun fills=1' 'use spray gun kills plants=1' 'use oxium bin=1' 'use sprayer system=1' 'use elixir heals=1' 'use wormsbane harvest=1' 'use wormsbane plant=1' 'use headgear=1' 'use heartstone=1' 'use mechanical man=1' 'blow out of ammunition=1' 'blow shot=1' 'blow kills=1' 'blow experience=1' 'blow freeze ray=1' 'blow pitcher breaks=1' 'blow spread=1' 'blow unharmed=1' 'blow damaged=1' 'power far get=1' 'power far move=1' 'power radium safe=1' 'power fades=1' 'hazard steam=1' 'hazard cable=1' 'hazard hot=1' 'hazard trap=1' 'hazard trap spares=1' 'M60 breaks the wall and hits=1' 'M60 open target as DOS=1' 'M60 open target fires=1' 'song fades=1' 'song fades out=1' 'dream belt faster=1' 'dream belt south only=1' 'dream light 6=1' 'dream worm eats the pod=1' 'dream worm kept off by a bloom=1' 'dream pod rescues=1' 'use from afar=1' 'dream creatures off the party=1' 'talk to yourself wakes=1' 'talk telepathy=1' 'critical runs=1' 'wound switch=1' 'dream light after waking=1' 'dream Carver on the pod=1' \
	             'invisible thing hidden=1' 'berry C shows it red=1' 'look skips the invisible=1' 'berry B blue=1' 'charmed cyan=1' 'obelisk flash=1' 'time quake=1' 'time zero=1' 'wormsbane wilts=1' 'pod grows=1' 'steam jet=1' 'metal woman alone=1' 'metal woman full party=1' 'horse trader marked=1' 'horse trader saved=1' 'ending shape=1' 'save load clears=1' 'save refused needed=1' 'save refused historical=1' 'save refused combat=1' 'horse trader gear=1' 'door opens as you come=1' 'door locked stays=1' 'door opens on a pass=1' 'sfx ambient=1' 'sfx lever hiss=1' 'sfx bucket splash=1' 'sfx car splash=1' 'sfx car crash=1' \
	             'air spares actor 6 alone=1' 'search keeps on the map=1' 'alone swaps places=1' 'rest combat=1' 'rest foes=1' 'rest too near=1' 'rest poisoned=1' 'rest berries=1' 'rest tent pitched=1' 'rest sunrise=1' 'rest until sunrise=1' 'rest heals=1' \
	             'rest dream=1' 'rest dream keys=1' 'rest night=1' 'rest wake=1' 'rest hours=1' 'rest hours none=1' 'rest feels better=1' 'rest poison hurts=1' \
	             'screen face numbers=1' 'screen face pictures=1' 'screen backdrops=1' 'screen hp colour=1' 'screen dolls=1' 'screen levers=1' 'screen watch ticks=1' 'fe tree=1' 'fe apply=1' 'fe refuses=1' 'tent in the way=1' 'tent not flat=1' 'air gasps=1' 'air oxium hourly=1' 'load max hp=1' 'cold freezing=1' 'cold warm clothes=1' 'ice melts=1' 'radium poisons=1' 'radium in lead=1' \
	             'ai foe chaotic=1' 'ai range away=1' 'ai 0xb airsquid=1' 'ai maw surfaces=1' 'ai leech drains=1' \
	             'ai rockworm grows=1' 'ai rockworm pulls back=1' 'ai rockworm dies=1' 'ai maw takes tentacles=1' 'ai settles=1' 'ai stoker stokes=1' 'scene items=1' 'scene canals=1' 'scene lenses=1' 'scene other level=1' 'scene Raxachk=1' 'scene map=1' 'song day night=1' 'song combat below=1' 'song tide=1' 'dream enter=1' 'dream turn=1' 'dream teleporter area=1' 'dream death respawn=1' 'dream save=1' 'dream death wakes=1' 'dream wake=1' 'dream hoard=1' 'dream dreamstuff=1' 'dream dreamstuff wild=1' 'dream pod=1' 'dream crystal wakes=1' \
	             'vehicle rail along=1' 'vehicle rail across=1' 'vehicle rail no track=1' 'vehicle barrow diagonal=1' 'vehicle walk push=1' 'vehicle walk refused=1' \
	             'vehicle car splash=1' 'vehicle car crash=1' 'vehicle car onto the entrance=1' 'vehicle car goes down=1' 'load on barge track stays afoot=1' 'vehicle barge moves=1' 'vehicle barge blocked=1' 'vehicle barge stays off=1' \
	             'death capsule shut=1' 'death member lies dead=1' 'death wakes at the capsule=1' 'death wakes at the mine=1' 'finale wins=1'; do \
	  grep -aq "MD $$want" $(MDUSE_LOG) || { echo "FAIL: MD $$want"; exit 1; }; done; echo "MD USE: ALL PASS"
# the same suite on the Amiga dev program in Amiberry (tools/amiga/run.sh; docs/design/amiga_port.md)
check-md-use-amiga: world-md $(BUILD)/amiga/U6E
	sh tools/amiga/run.sh suite $(BUILD)/md-use-amiga $(BUILD)/amiga/U6E $(BUILD)/MD.PAK $(BUILD)/SAVE.MD MDUSE.BIN "MD finale wins="
	@$(MAKE) -s --no-print-directory md-use-verify MDUSE_LOG=$(BUILD)/md-use-amiga/console.txt
.PHONY: md-use-verify check-md-use-amiga
check-se-use: world-se $(BUILD)/gamef.prg $(BUILD)/NEWDESK.INF
	rm -rf $(BUILD)/se-use && mkdir -p $(BUILD)/se-use
	cp $(BUILD)/SE.PAK $(BUILD)/se-use/U6.PAK && cp $(BUILD)/SAVE.SE $(BUILD)/se-use/SAVE.000
	cp $(BUILD)/gamef.prg $(BUILD)/NEWDESK.INF $(BUILD)/se-use/
	printf 'x' > $(BUILD)/se-use/SEUSE.BIN
	-$(HL) $(HATARI) --machine falcon --fast-boot on --conout 2 \
	          --tos '$(TOS_FALC)' --harddrive $(BUILD)/se-use --auto 'C:\GAMEF.PRG' \
	          --fast-forward on --run-vbls 24000 </dev/null 2>/dev/null | tr -d '\r' > $(BUILD)/se-use/console.txt
	@$(MAKE) -s --no-print-directory se-use-verify
# the pass list, shared by the Atari run above and the Amiga one (check-se-use-amiga)
SEUSE_LOG ?= $(BUILD)/se-use/console.txt
se-use-verify:
	@grep -a "SE " $(SEUSE_LOG)
	@for want in 'game==savage=1' 'fallen log both ways=1' 'poison wound wakes, no words=1' 'poison death falls=1' 'poison spares actor 25=1' 'search keeps on the map=1' 'alone swaps places=1' 'combat forced=1' 'combat forced song 7=1' 'combat over fades to the place=1' 'combat over place playing=1' 'food qty after 1st eat=1' 'food alive after 2nd eat=0' 'food msg=1' 'cont child spilled=1' \
	             'tree found=1' 'tree branch gained=1' 'tree msg=1' 'fire asks On=1' 'fire pot fired=1' 'fire pot msg=1' \
	             'fire charcoal=10' 'fire basket burnt=1' 'fire burnt msg=1' 'fire nothing msg=1' \
	             'usable crate=1' 'usable basket=0' 'hut door found=1' 'hut door shut blocks=1' 'hut door use msg ok=1' \
	             'hut door opened x=411' 'hut door opened frame=1' 'hut doorway passable=1' 'door shut dx=1' 'door shut frame=5' 'door reopened dx=0' \
	             'door reopened frame=1' 'door blocked dx=0' 'door blocked frame=1' 'door blocked msg=1' \
	             'grenade lit msg=1' 'grenade lit carried=1' 'grenade second refused=1' 'grenade fuse waits=1' 'grenade blew=1' \
	             'grenade hurt the Avatar=1' 'grenade chained=1' 'grenade web gone=1' 'gunpowder blew=1' \
	             'boulder open ground found=1' 'boulder pushed west=1' 'boulder dam falls there=1' \
	             'boulder dam x=292' 'boulder dammed=1' \
	             'gem placed=1' 'gem noon=1' 'gem trap door open=1' 'gem flag=1' 'gem again no scene=1' \
	             'ribbon head found=1' 'ribbon used one=1' 'ribbon whisper=1' 'ribbon head wakes=1' \
	             'knife spot found=1' 'knife asks On=1' 'knife skinned=1' 'knife meat=1' 'knife skin=1' 'knife leftovers=1' \
	             'knife too tough=1' 'knife strips=10' 'knife cloth left=1' \
	             'hammer charcoal=1' 'hammer stacked said=1' 'hammer glances and flakes=1' 'hammer blue stones=1' \
	             'vine asks On=1' 'vine hole there=1' 'vine rope=1' \
	             'notebook avatar=1' 'notebook jimmy is 312=1' 'notebook jimmy=1' \
	             'flintlock no powder=1' 'flintlock loaded=1' 'flintlock already=1' 'flintlock readied loads=1' 'camera pictures=2' 'camera out of film=1' \
	             'move into pouch=1' 'move out of pouch=1' 'move mortar refuses=1' 'mortar gunpowder=2' 'mortar left=3' 'mortar msg=1' \
	             'jar corn meal frame=1' 'jar one kind=1' 'jar emptied frame=0' 'move a member=1' 'move given=3' 'move one paddle=1' 'move knife not on stand=1' 'move onto the stand=1' \
	             'move deep water lost=1' 'move ground kept=1' \
	             'drop spot found=1' 'drop pot squish=1' 'drop into pouch=2' 'drop device blew=1' 'drop lit grenade lands=1' 'drop lit grenade blew=1' 'throw lit grenade bursts=1' 'throw pot spills=1' \
	             'stalk corn=1' 'bones rib=1' 'talk new overflow ground=1' 'talk new pack=1' 'talk vars=1' 'device points=1' 'plachta asks On=1' 'plachta shamap=1' \
	             'skin spot found=1' 'skin unfolded=1' 'skin carried no room=1' 'exting asks On=1' 'exting fire out=1' 'exting bare nothing=1' 'liquor drunk=1' \
	             'dig clay near=1' 'dig clay=1' 'strips asks On=1' 'strips bound=1' 'strips no help=1' \
	             'bucket spot found=1' 'bucket tar=1' 'bucket tar asks On=1' 'bucket tarred strips=1' 'bucket web fire=1' 'bucket web tar used=1' 'bucket water=1' 'bucket fire out=1' 'machine no gems=1' 'machine fruit=1' 'loom asks On=1' 'loom cloth=1' 'sift nothing=1' 'sift sulfur=1' \
	             'look count=1' 'look bucket=1' 'look sundial=1' 'look statue=1' 'look search=1' 'look shut crate=1' 'look map=1' 'outline none=1' 'outline protected cyan=1' 'outline cursed blue=1' 'outline frenzy blue=1' 'get body=1' 'get torch=1' 'get egg=1' 'get diamonds=1' 'rest foes=1' 'rest noise=1' 'rest raft=1' 'save refused raft=1' 'save refused combat=1' 'rest sunrise=1' 'rest hours=1' 'rest blanket=1' 'rest wake=1' 'rest meal=1' 'rest sunrise hours=1' 'rest counter set=1' 'rest counter=1' 'rest dream=1' 'rest dream default=1' 'rest dream night=1' 'get range=1' 'crate shut opens=1' 'crate open refused=1' 'logs lit=1' 'logs cold refused=1' 'brazier unlit refused=1' 'brazier fire=1' 'head statue joins=1' 'tarstrip asks On=1' 'tarstrip torch=1' 'tarstrip need powder=1' 'tarstrip grenade=1' 'clay pot=1' 'powder asks On=1' 'powder loads=1' 'torch lit=1' 'torch hands full=1' 'torch incinerates=1' 'torch burned out=1' 'fish no water=1' 'fish water near=1' 'fish caught some=1' 'crystals nobody=1' 'crystals rafkin=1' 'tarpit asks On=1' 'tarpit strips=1' 'statue no head=1' 'statue joins=1' 'crystal heals=1' 'crystal no help=1' 'fix gem on the hour=1' 'fix mortar keeps=1' 'fix skin north=1' \
	             'combat spot found=1' 'combat out of arrows=1' 'combat arrow spent=1' 'combat flintlock keeps load=1' 'combat flintlock fired unloads=1' 'combat flintlock not loaded=1' 'combat flintlock load to pack=1' 'combat spear lands=1' 'combat staff out of range=1' 'combat web not possible=1' 'combat torch fires web=1' 'combat grenade spare readied=1' 'combat immune unharmed=1' 'combat shamap sure on T-rex=1' 'combat shamap T-rex sleeps=1' 'combat blowgun poisons=1' 'combat shamap kills=1' \
	             'death T-rex sleeps on=1' 'death killed words=1' 'death gorilla remains=1' 'death gorilla exp 95=1' 'death exp stops 9999=1' 'death roast pteranodon=1' 'death allosaurus two pieces=1' 'death named falls=1' 'death actor 23 story flag=1' \
	             'break tree count drops=1' 'break tree felled=1' 'break tree hurts below=1' 'break grenade fells tree=1' 'break bamboo pole=1' 'panel crystals dark=1' 'panel scene once=1' 'panel Yunapotli statue=1' 'panel Johann joins=1' 'panel robots stop=1' 'moonstone ends the game=1' 'queen body goes=1' 'queen stays=1' 'egg map loaded=1' 'egg chance=1' 'egg counts=1' 'egg worktype=1' 'egg orchid heads=1' 'orchid reaches=1' 'orchid leash=1' 'orchid strikes=1' 'orchid head=1' 'orchid root=1' 'egg rearm=1' 'egg bulb=1' 'ai spot found=1' 'ai close strikes=1' 'ai close walks=1' 'ai range steps away=1' 'ai range none=1' 'ai flee runs=1' 'ai dance=1' 'ai modes=1' 'invoke only Triolo=1' 'invoke light=1' 'invoke heals=1' 'invoke protects=1' 'invoke refused=1' 'invoke Motazz needs combat=1' 'invoke wild=1' 'invoke senses=1' 'invoke curses=1' 'bell awake no effect=1' 'bell on the neck=1' 'bell already=1' 'hazard fire=1' 'hazard protected=1' 'hazard lava=1' 'hazard dust=1' 'hazard web=1' 'hazard stalk=1' 'big spot found=1' 'big hatch=1' 'big step=1' 'big turn=1' 'big blocked=1' 'big reach=1' 'big drop=1' 'big ptera=1' 'big gorilla=1' 'big raft frame=1' 'big plesio room=1' 'big sleeps=1' 'big wakes=1' 'big lies=1' 'bell second tile=1' 'big gets up=1' 'death leader at the hut=1' 'death leader restored=1' \
	             'veh spots found=1' 'raft few people=1' 'raft no paddles=1' 'raft boarded=1' 'raft land refused=1' 'raft no diagonal=1' 'raft west=1' 'raft east=1' 'raft saved as actor 0=1' 'raft loaded aboard=1' 'spend out of combat=3' 'spend in combat=5' 'raft landed=1' \
	             'turtle ridden=1' 'turtle view moves=1' 'turtle already=1' 'rider swims=1' 'rider back=1' 'rider landed=1' 'bait turtle=1' 'bait not near water=1' \
	             'ready modern refused=1' 'ready modern avatar=1' 'ready shield after two-hander=1' 'ready necklace=1' \
	             'get: obj taken=1' 'get: inv fruit gained=3' 'gold: pool gained=0' 'load Triolo level=7' 'load Triolo range=1' 'load max hp rule=1' 'save round trip=1' 'save max hp=1' 'dead lies in its slot=1' 'dead slot held=1' 'dead looked at as itself=1' 'dead not taken=1' 'dead saved in its slot=1' 'save keeps a hatched man and his kit=1' 'gold: in the pack=40' 'scene block=1' 'scene first page=1' 'scene pages=6' 'level cave down=1' 'level cave up=1' 'level party came along=1' 'level plate=1' 'level plate back=1' 'edge onto the bank=1' 'edge bank north shut=1' 'edge bank from the shore shut=1' 'edge along the bank=1' 'edge cliff shut=1' 'cross ladder side=1' 'cross stump top=1' 'cross ladder top shut=1' 'bridge lengthwise=1' 'bridge side shut=1' 'follower path up the bank=1' 'door opened keeps its record=1' 'level drum=1' 'level staff lit=1' 'level staff dark=1'; do \
	    grep -aq "SE $$want" $(SEUSE_LOG) || { echo "FAIL: SE $$want"; exit 1; }; done
	@echo "SE use: ALL PASS"
# the same suite on the Amiga dev program in Amiberry (tools/amiga/run.sh; docs/design/amiga_port.md)
check-se-use-amiga: world-se $(BUILD)/amiga/U6E
	sh tools/amiga/run.sh suite $(BUILD)/se-use-amiga $(BUILD)/amiga/U6E $(BUILD)/SE.PAK $(BUILD)/SAVE.SE SEUSE.BIN "SE dead saved in its slot="
	@$(MAKE) -s --no-print-directory se-use-verify SEUSE_LOG=$(BUILD)/se-use-amiga/console.txt
.PHONY: se-use-verify check-se-use-amiga

# M7 headless verify: render the game view on an emulated PLAIN ST (68000, ST-low 16-colour
# shifter) and capture the real 4-plane video output, on a colour (rgb) monitor for ST-low. This
# is the headline "optimised 16 vs the lazy EGA port" shot. Runs on a REAL 4 MB ST: the slim pack
# (U6.PAK core + streamed U6FE.PAK) + libs + buffers leave headroom (see the MEMINFO diagnostic).
shot-st: gamedata-st $(BUILD)/gamest.prg
	rm -f $(BUILD)/gamest.avi $(BUILD)/gamest_screen.png
	-$(HL) $(HATARI) --machine st --memsize 4 --monitor rgb \
	          --tos '$(TOS_ST)' --harddrive $(BUILD) --auto 'c:\gamest.prg' \
	          --fast-forward on --run-vbls 5000 \
	          --avirecord --avi-vcodec png --avi-file $(BUILD)/gamest.avi 2>/dev/null
	-ffmpeg -y -i $(BUILD)/gamest.avi -update 1 $(BUILD)/gamest_screen.png 2>/dev/null
	@echo "wrote $(BUILD)/gamest_screen.png (plain ST, ST-low 16-colour optimised palette)"

# M7 band-raster MECHANISM check: stage RASTER.BIN so the engine installs a 2-band Timer-B split
# whose band 1 (command bar) has R and B swapped. If the raster fires, the bottom band's colours
# are visibly swapped vs the map above — proof the palette split works before real band data.
shot-st-raster: gamedata-st $(BUILD)/gamest.prg
	rm -f $(BUILD)/gamest.avi $(BUILD)/gamest_raster.png
	printf 1 > $(BUILD)/RASTER.BIN
	-$(HL) $(HATARI) --machine st --memsize 4 --monitor rgb --conout 2 \
	          --tos '$(TOS_ST)' --harddrive $(BUILD) --auto 'c:\gamest.prg' \
	          --fast-forward on --run-vbls 5000 \
	          --avirecord --avi-vcodec png --avi-file $(BUILD)/gamest.avi 2>/dev/null
	-ffmpeg -y -i $(BUILD)/gamest.avi -update 1 $(BUILD)/gamest_raster.png 2>/dev/null
	rm -f $(BUILD)/RASTER.BIN
	@echo "wrote $(BUILD)/gamest_raster.png (band-raster mechanism check: bottom band R<->B swapped)"

# M7 CONVERSATION-palette check: open a conversation (nearest NPC = Lord British at the default
# start) so the ST swaps to that portrait's U6WY palette, and capture the frame. The portrait should
# render with true skin/grey tones instead of the muddy brown the terrain-16 gives (splitcheck).
# CONVPAL_ID overrides the NPC id (0 = nearest adjacent).
CONVPAL_ID ?= 0
shot-st-conv: gamedata-st $(BUILD)/gamest.prg
	rm -f $(BUILD)/gamest.avi $(BUILD)/gamest_conv.png
	python3 -c "open('$(BUILD)/CONVPAL.BIN','wb').write(bytes([$(CONVPAL_ID) & 255]))"   # one raw byte = NPC id (0 = nearest)
	-$(HL) $(HATARI) --machine st --memsize 4 --monitor rgb --conout 2 \
	          --tos '$(TOS_ST)' --harddrive $(BUILD) --auto 'c:\gamest.prg' \
	          --fast-forward on --run-vbls 5000 \
	          --avirecord --avi-vcodec png --avi-file $(BUILD)/gamest.avi 2>/dev/null
	-ffmpeg -y -i $(BUILD)/gamest.avi -update 1 $(BUILD)/gamest_conv.png 2>/dev/null
	rm -f $(BUILD)/CONVPAL.BIN
	@echo "wrote $(BUILD)/gamest_conv.png (conversation portrait under its U6WY palette)"

# M7 STE 4096-colour variant: same slim pack + PURE-68000 gamest.prg, but on an emulated STE the
# engine detects VIDEO_STE (cookie _VDO) + the pack's U6WS 4-bit palettes and switches rdr_st to the
# STE colour-register format (4 bits/channel, rotated-LSB). Captures the default map (shot-ste) and a
# conversation portrait (shot-ste-conv), where the finer gamut most reduces skin/gradient banding.
# TOS 2.06 (STE). Compare gamest_ste*.png vs the plain-ST gamest_*.png.
shot-ste: gamedata-st $(BUILD)/gamest.prg
	rm -f $(BUILD)/gamest.avi $(BUILD)/gamest_ste.png
	-$(HL) $(HATARI) --machine ste --memsize 4 --monitor rgb --fast-boot on \
	          --tos '$(TOS_STE)' --harddrive $(BUILD) --auto 'c:\gamest.prg' \
	          --fast-forward on --run-vbls 8000 \
	          --avirecord --avi-vcodec png --avi-file $(BUILD)/gamest.avi 2>/dev/null
	-ffmpeg -y -i $(BUILD)/gamest.avi -update 1 $(BUILD)/gamest_ste.png 2>/dev/null
	@echo "wrote $(BUILD)/gamest_ste.png (emulated STE, 16 colours from the 4096 gamut)"

shot-ste-conv: gamedata-st $(BUILD)/gamest.prg
	rm -f $(BUILD)/gamest.avi $(BUILD)/gamest_ste_conv.png
	python3 -c "open('$(BUILD)/CONVPAL.BIN','wb').write(bytes([$(CONVPAL_ID) & 255]))"
	-$(HL) $(HATARI) --machine ste --memsize 4 --monitor rgb --conout 2 --fast-boot on \
	          --tos '$(TOS_STE)' --harddrive $(BUILD) --auto 'c:\gamest.prg' \
	          --fast-forward on --run-vbls 8000 \
	          --avirecord --avi-vcodec png --avi-file $(BUILD)/gamest.avi 2>/dev/null
	-ffmpeg -y -i $(BUILD)/gamest.avi -update 1 $(BUILD)/gamest_ste_conv.png 2>/dev/null
	rm -f $(BUILD)/CONVPAL.BIN
	@echo "wrote $(BUILD)/gamest_ste_conv.png (STE conversation portrait, 4-bit palette)"

# M7 PER-SCENE palette check (chargen): drive the streamed front-end to a gypsy-parlour chargen
# sub-screen so the ST activates that scene's OWN 16-colour palette (build_scene_lc, quantized from
# PALETTES.INT 5 weighted by the scene's pixels) instead of the terrain-16. GYPSY_REQ picks the
# frame: 'G' clean lead-in (raw scene), 'P' held mid-pour, 'q' a virtue question. The chargen hook
# draws once then blocks on input, so the AVI's final frame holds the scene under its palette.
GYPSY_REQ ?= G
shot-st-gypsy: gamedata-st $(BUILD)/gamest.prg
	rm -f $(BUILD)/gamest.avi $(BUILD)/gamest_gypsy.png
	printf '$(GYPSY_REQ)' > $(BUILD)/CHARGEN.REQ            # one byte selects the gypsy chargen sub-screen
	-$(HL) $(HATARI) --machine st --memsize 4 --monitor rgb --conout 2 \
	          --tos '$(TOS_ST)' --harddrive $(BUILD) --auto 'c:\gamest.prg' \
	          --fast-forward on --run-vbls 6000 \
	          --avirecord --avi-vcodec png --avi-file $(BUILD)/gamest.avi 2>/dev/null
	-ffmpeg -y -i $(BUILD)/gamest.avi -update 1 $(BUILD)/gamest_gypsy.png 2>/dev/null
	rm -f $(BUILD)/CHARGEN.REQ
	@echo "wrote $(BUILD)/gamest_gypsy.png (gypsy chargen scene under its per-scene U6FE palette)"

# M7 COLOUR-CYCLING proof (ST): the throne-room braziers are the ONLY U6PAL 224-231 pixels; on the
# 16-colour shifter their flame pixels map to the reserved cycle slots (U6WZ), which the engine
# rotates each tick via rdr_lowcolor_cycle (no tile redraw). Capture the AVI, extract two frames at
# different cycle phases, and diff — only the brazier flames change colour, proving palette cycling
# works on 16-colour hardware (the ST counterpart of the TT's cyc2_diff). (docs/formats/palette_cycling.md)
# FIRE_START lets you place the avatar AT a brazier if the default start doesn't show one.
FIRE_A ?= 4000
FIRE_B ?= 4030
shot-st-fire: gamedata-st $(BUILD)/gamest.prg
	rm -f $(BUILD)/gamest.avi $(BUILD)/fire_phase_1.png $(BUILD)/fire_phase_2.png $(BUILD)/fire_st.png $(BUILD)/fire_diff.png
	-$(HL) $(HATARI) --machine st --memsize 4 --monitor rgb \
	          --tos '$(TOS_ST)' --harddrive $(BUILD) --auto 'c:\gamest.prg' \
	          --fast-forward on --run-vbls 5000 \
	          --avirecord --avi-vcodec png --avi-file $(BUILD)/gamest.avi 2>/dev/null
	-ffmpeg -y -i $(BUILD)/gamest.avi -vf "select='eq(n\,$(FIRE_A))+eq(n\,$(FIRE_B))'" -vsync 0 $(BUILD)/fire_phase_%d.png 2>/dev/null
	-compare -metric AE $(BUILD)/fire_phase_1.png $(BUILD)/fire_phase_2.png $(BUILD)/fire_diff.png 2>&1 | sed 's/$$/ px differ between two cycle phases (fire)/'
	-montage $(BUILD)/fire_phase_1.png $(BUILD)/fire_phase_2.png $(BUILD)/fire_diff.png -tile 3x1 -geometry +3+3 $(BUILD)/fire_st.png 2>/dev/null
	@echo "wrote $(BUILD)/fire_st.png (fire cycle on ST: phaseA | phaseB | diff)"

# headless M5 verify: auto-walk + capture a frame (avatar on the scrolled map)
m5: gamedata $(BUILD)/game.prg
	rm -f $(BUILD)/game.avi $(BUILD)/game_screen.png
	$(HL) $(HATARI) --machine tt --ttram 4 --addr24 off --monitor vga \
	          --tos '$(TOS_TT)' --harddrive $(BUILD) --auto 'c:\game.prg' \
	          --fast-forward on --run-vbls 5000 \
	          --avirecord --avi-vcodec png --avi-file $(BUILD)/game.avi 2>/dev/null || true
	-ffmpeg -y -i $(BUILD)/game.avi -update 1 $(BUILD)/game_screen.png 2>/dev/null
	@echo "wrote $(BUILD)/game_screen.png"

# NEW-GAME overlay validation (front-end -> gameplay). The DEFAULT non-svm build (gamedata ->
# world) bakes the shipped U6 start — before LB's throne @ (307,352), 08:00, four-member party — into
# U6.PAK; character creation OVERLAYS name/gender/portrait/Str/Dex/Int onto the Avatar. Stage
# CHARGEN.REQ='N' (applies the deterministic 'Milady' sample, no blocking UI) + NEWGAME.BIN (the
# engine prints the assembled new-game state). --conout 2 mirrors the assertions to this terminal.
.PHONY: newgame
newgame: gamedata $(BUILD)/game.prg
	rm -f $(BUILD)/game.avi $(BUILD)/game_screen.png $(BUILD)/SAVEDEMO.REQ
	printf N > $(BUILD)/CHARGEN.REQ                 # apply the 'Milady' sample character (non-blocking)
	printf 1 > $(BUILD)/NEWGAME.BIN                 # non-empty: plat_load_file rejects 0-byte sentinels
	-$(HL) $(HATARI) --machine tt --ttram 4 --addr24 off --monitor vga --conout 2 \
	          --tos '$(TOS_TT)' --harddrive $(BUILD) --auto 'c:\game.prg' \
	          --fast-forward on --run-vbls 5000 \
	          --avirecord --avi-vcodec png --avi-file $(BUILD)/game.avi 2>/dev/null
	-ffmpeg -y -i $(BUILD)/game.avi -update 1 $(BUILD)/game_screen.png 2>/dev/null
	rm -f $(BUILD)/CHARGEN.REQ $(BUILD)/NEWGAME.BIN
	@echo "wrote $(BUILD)/game_screen.png (new game at Lord British's castle, character 'Milady')"

# CHARACTER STATUS VIEW validation (front-end -> in-game): open the Avatar's status panel
# (portrait + gender + Str/Dex/Int + HP/MP + Lev/Exp) over a fresh game. CHARGEN.REQ='N' applies
# the 'Milady' sample character; STATUS.REQ's byte = the actor id to show (1 = the Avatar).
.PHONY: status
status: gamedata $(BUILD)/game.prg
	rm -f $(BUILD)/game.avi $(BUILD)/status_screen.png $(BUILD)/SAVEDEMO.REQ
	printf N > $(BUILD)/CHARGEN.REQ                 # apply the 'Milady' sample character
	printf '\001' > $(BUILD)/STATUS.REQ             # open the status view for actor 1 (the Avatar)
	-$(HL) $(HATARI) --machine tt --ttram 4 --addr24 off --monitor vga \
	          --tos '$(TOS_TT)' --harddrive $(BUILD) --auto 'c:\game.prg' \
	          --fast-boot on --fast-forward on --run-vbls 5000 \
	          --avirecord --avi-vcodec png --avi-file $(BUILD)/game.avi 2>/dev/null
	-ffmpeg -y -i $(BUILD)/game.avi -update 1 $(BUILD)/status_screen.png 2>/dev/null
	rm -f $(BUILD)/CHARGEN.REQ $(BUILD)/STATUS.REQ
	@echo "wrote $(BUILD)/status_screen.png (Avatar status view: portrait + gender + stats)"

# GYPSY POUR CHOREOGRAPHY validation (character_creation.md 3c): the full pixel-faithful port of
# nuvie's gypsy_vial_anim. CHARGEN.REQ byte selects the frame: 'P' = held mid-pour (arm tips a vial
# over the jar), 'q' = 8 vials at distinct drain levels + jar, 'D' = 3 full pours (vial 3->0, jar 0->3).
.PHONY: gypsy-pour
gypsy-pour: gamedata $(BUILD)/game.prg
	rm -f $(BUILD)/game.avi $(BUILD)/pour_frame.png $(BUILD)/SAVEDEMO.REQ
	printf P > $(BUILD)/CHARGEN.REQ                 # held mid-pour frame (P); use q or D for the others
	-$(HL) $(HATARI) --machine tt --ttram 4 --addr24 off --monitor vga \
	          --tos '$(TOS_TT)' --harddrive $(BUILD) --auto 'c:\game.prg' \
	          --fast-boot on --fast-forward on --run-vbls 4000 \
	          --avirecord --avi-vcodec png --avi-file $(BUILD)/game.avi 2>/dev/null
	-ffmpeg -y -i $(BUILD)/game.avi -update 1 $(BUILD)/pour_frame.png 2>/dev/null
	rm -f $(BUILD)/CHARGEN.REQ
	@echo "wrote $(BUILD)/pour_frame.png (gypsy mid-pour: arm tips a vial over the jar)"

# READABLE TEXT validation (docs/formats/strings.md): READ.BIN byte 0 = find the first readable
# world object (sign/book/plaque) and open its BOOK.DAT text; byte>0 = show entry (byte-1) directly.
.PHONY: read
read: gamedata $(BUILD)/game.prg
	rm -f $(BUILD)/game.avi $(BUILD)/read_screen.png $(BUILD)/SAVEDEMO.REQ
	printf '\000' > $(BUILD)/READ.BIN               # 0 = read the first readable object in the world
	-$(HL) $(HATARI) --machine tt --ttram 4 --addr24 off --monitor vga --conout 2 \
	          --tos '$(TOS_TT)' --harddrive $(BUILD) --auto 'c:\game.prg' \
	          --fast-boot on --fast-forward on --run-vbls 4500 \
	          --avirecord --avi-vcodec png --avi-file $(BUILD)/game.avi 2>/dev/null
	-ffmpeg -y -i $(BUILD)/game.avi -update 1 $(BUILD)/read_screen.png 2>/dev/null
	rm -f $(BUILD)/READ.BIN
	@echo "wrote $(BUILD)/read_screen.png (paged BOOK.DAT text over the papyrus page)"

# BOOKS-on-ST validation (M7): the BOOK.DAT text is now a RESIDENT core section (U6BK) instead of the
# front-end block the ST frees — so in-game reading survives on the ST. Stage READ.BIN and capture on
# a 4 MB ST: the book text pages over the papyrus. READ_ENTRY>0 shows entry-1 directly. (strings.md)
READ_ENTRY ?= 1
read-st: gamedata-st $(BUILD)/gamest.prg
	rm -f $(BUILD)/gamest.avi $(BUILD)/read_st.png
	python3 -c "open('$(BUILD)/READ.BIN','wb').write(bytes([$(READ_ENTRY) & 255]))"
	-$(HL) $(HATARI) --machine st --memsize 4 --monitor rgb --conout 2 \
	          --tos '$(TOS_ST)' --harddrive $(BUILD) --auto 'c:\gamest.prg' \
	          --fast-forward on --run-vbls 5000 \
	          --avirecord --avi-vcodec png --avi-file $(BUILD)/gamest.avi 2>/dev/null
	-ffmpeg -y -i $(BUILD)/gamest.avi -update 1 $(BUILD)/read_st.png 2>/dev/null
	rm -f $(BUILD)/READ.BIN
	@echo "wrote $(BUILD)/read_st.png (in-game BOOK.DAT text on the ST — resident U6BK)"

# LOW-COLOUR (M7 U6WW) load check: confirm the pack's host-quantised 16-colour ST palette + 256->16
# LUT parsed to the exact byte (LOWCOL have=1 => the whole front-end section chain was consumed), and
# echo the palette as ST shifter registers (r<<8|g<<4|b). --conout 2 mirrors the assertions here.
.PHONY: lowcol
lowcol: gamedata $(BUILD)/game.prg
	printf 1 > $(BUILD)/LOWCOL.BIN                  # non-empty sentinel (plat_load_file rejects 0-byte)
	-$(HL) $(HATARI) --machine tt --ttram 4 --addr24 off --monitor vga --conout 2 \
	          --tos '$(TOS_TT)' --harddrive $(BUILD) --auto 'c:\game.prg' \
	          --fast-boot on --fast-forward on --run-vbls 3000 2>/dev/null | grep LOWCOL
	rm -f $(BUILD)/LOWCOL.BIN

# same capture, but built from the ScummVM SAVE state (world-svm) for comparison
m5-svm: world-svm $(BUILD)/game.prg
	cp '$(REFDATA)/CONVERSE.A' '$(REFDATA)/CONVERSE.B' '$(REFDATA)/PORTRAIT.A' '$(REFDATA)/PORTRAIT.B' $(BUILD)/
	rm -f $(BUILD)/game.avi $(BUILD)/game_screen.png $(BUILD)/SAVEDEMO.REQ   # no save demo => static render (matches ScummVM)
	$(HL) $(HATARI) --machine tt --ttram 4 --addr24 off --monitor vga \
	          --tos '$(TOS_TT)' --harddrive $(BUILD) --auto 'c:\game.prg' \
	          --fast-forward on --run-vbls 5000 \
	          --avirecord --avi-vcodec png --avi-file $(BUILD)/game.avi 2>/dev/null || true
	-ffmpeg -y -i $(BUILD)/game.avi -update 1 $(BUILD)/game_screen.png 2>/dev/null
	@echo "wrote $(BUILD)/game_screen.png (ScummVM-save state)"

# on-target save writer: stage the user's save as a TEMPLATE on C:, boot the engine
# on the TT (big-endian) — it walks the avatar then writes SAVED.000 (little-endian)
# via GEMDOS — then verify the write is localized + ScummVM LOADS the engine's save.
save-engine: world-svm $(BUILD)/game.prg
	cp '$(REFDATA)/CONVERSE.A' '$(REFDATA)/CONVERSE.B' '$(REFDATA)/PORTRAIT.A' '$(REFDATA)/PORTRAIT.B' $(BUILD)/
	printf '1' > $(BUILD)/SAVEDEMO.REQ              # hook: walk + door + takes, then write SAVED.000
	rm -f $(BUILD)/game.avi $(BUILD)/game_screen.png $(BUILD)/SAVED.000
	$(HL) $(HATARI) --machine tt --ttram 4 --addr24 off --monitor vga \
	          --tos '$(TOS_TT)' --harddrive $(BUILD) --auto 'c:\game.prg' \
	          --fast-forward on --run-vbls 5000 \
	          --avirecord --avi-vcodec png --avi-file $(BUILD)/game.avi 2>/dev/null || true
	-ffmpeg -y -i $(BUILD)/game.avi -update 1 $(BUILD)/game_screen.png 2>/dev/null
	@test -f $(BUILD)/SAVED.000 || { echo "FAIL: engine did not write SAVED.000"; exit 1; }
	@echo "=== engine-written SAVED.000 vs template SAVE.000 (diff should be localized) ==="
	cmp -l $(BUILD)/SAVE.000 $(BUILD)/SAVED.000 | head; \
	  echo "diff bytes: $$(cmp -l $(BUILD)/SAVE.000 $(BUILD)/SAVED.000 | wc -l)"
	@echo "=== does ScummVM load the engine's save? ==="
	sh tools/savecheck.sh $(BUILD)/SAVED.000 $(BUILD)/svm_loaded_engine.png

# tile-animation demo (ANIMDATA): build a world starting in OPEN WATER (animated
# tiles fill the view), capture two frames on the TT, and diff them to prove the
# water/fires/fountains cycle (and that the blank animated slots are now filled,
# fixing the "missing chunks"). (docs/formats/animdata.md)
ANIM_X ?= 64
ANIM_Y ?= 32
m6-anim: $(BUILD)/mkworld $(BUILD)/game.prg
	$(BUILD)/mkworld $(REFDATA) $(BUILD)/U6.PAK $(ANIM_X) $(ANIM_Y) | grep -E "animdata|start\("
	rm -f $(BUILD)/SAVEDEMO.REQ $(BUILD)/game.avi $(BUILD)/anim_phase_1.png $(BUILD)/anim_phase_2.png
	$(HL) $(HATARI) --machine tt --ttram 4 --addr24 off --monitor vga \
	          --tos '$(TOS_TT)' --harddrive $(BUILD) --auto 'c:\game.prg' \
	          --fast-forward on --run-vbls 4000 \
	          --avirecord --avi-vcodec png --avi-file $(BUILD)/game.avi 2>/dev/null || true
	-ffmpeg -y -i $(BUILD)/game.avi -vf "select='eq(n\,3400)+eq(n\,3460)'" -vsync 0 $(BUILD)/anim_phase_%d.png 2>/dev/null
	-compare -metric AE $(BUILD)/anim_phase_1.png $(BUILD)/anim_phase_2.png $(BUILD)/anim_engine_diff.png 2>&1 | sed 's/$$/ px differ between two frames (animation)/'
	-montage $(BUILD)/anim_phase_1.png $(BUILD)/anim_phase_2.png $(BUILD)/anim_engine_diff.png -tile 3x1 -geometry +3+3 $(BUILD)/anim_engine.png 2>/dev/null
	@echo "wrote $(BUILD)/anim_engine.png (water animation: phaseA | phaseB | diff)"

# NPC schedule-WALKING validation. Scene centres on NPC 17's commute ((330,432)->
# (334,437) at hour 0); the engine advances to two consecutive MID-WALK turns (74,76
# via the NPCWALK.BIN sentinel = turn count) so the montage shows the NPC walking with
# its pose changing. (Use a COMMUTER scene — Lord British's castle NPCs are at-post all
# day, so they don't move.) (docs/formats/schedule.md)
NPC_X ?= 332
NPC_Y ?= 434
m6-npc: $(BUILD)/mkworld $(BUILD)/game.prg
	$(BUILD)/mkworld $(REFDATA) $(BUILD)/U6.PAK $(NPC_X) $(NPC_Y) | grep -E "start\("
	cp '$(REFDATA)/CONVERSE.A' '$(REFDATA)/CONVERSE.B' '$(REFDATA)/PORTRAIT.A' '$(REFDATA)/PORTRAIT.B' $(BUILD)/
	rm -f $(BUILD)/SAVEDEMO.REQ
	printf '\112' > $(BUILD)/NPCWALK.BIN            # turn 74 (mid-walk for NPC 17)
	rm -f $(BUILD)/game.avi
	$(HL) $(HATARI) --machine tt --ttram 4 --addr24 off --monitor vga --tos '$(TOS_TT)' \
	          --harddrive $(BUILD) --auto 'c:\game.prg' --fast-forward on --run-vbls 7500 \
	          --avirecord --avi-vcodec png --avi-file $(BUILD)/game.avi 2>/dev/null || true
	-ffmpeg -y -i $(BUILD)/game.avi -update 1 $(BUILD)/npc_t74.png 2>/dev/null
	printf '\114' > $(BUILD)/NPCWALK.BIN            # turn 76 (two steps later)
	rm -f $(BUILD)/game.avi
	$(HL) $(HATARI) --machine tt --ttram 4 --addr24 off --monitor vga --tos '$(TOS_TT)' \
	          --harddrive $(BUILD) --auto 'c:\game.prg' --fast-forward on --run-vbls 7500 \
	          --avirecord --avi-vcodec png --avi-file $(BUILD)/game.avi 2>/dev/null || true
	-ffmpeg -y -i $(BUILD)/game.avi -update 1 $(BUILD)/npc_t76.png 2>/dev/null
	rm -f $(BUILD)/NPCWALK.BIN
	-compare -metric AE $(BUILD)/npc_t74.png $(BUILD)/npc_t76.png $(BUILD)/npc_diff.png 2>&1 | sed 's/$$/ px differ (NPC walk + water + clock)/'
	-montage $(BUILD)/npc_t74.png $(BUILD)/npc_t76.png -tile 2x1 -geometry +3+3 $(BUILD)/npc_walk_montage.png 2>/dev/null
	@echo "wrote $(BUILD)/npc_walk_montage.png (walking NPC: turn 74 | turn 76)"

# interactive: render the frame on an emulated TT (VGA monitor)
run-rdemo: pack $(BUILD)/rdemo.prg
	$(HATARI) --machine tt --ttram 4 --addr24 off --monitor vga \
	          --tos '$(TOS_TT)' --harddrive $(BUILD) --auto 'c:\rdemo.prg'

# headless M3 verify: render, capture screen (AVI->frame) + dump backbuffer->PNG
m3: pack $(BUILD)/rdemo.prg $(BUILD)/raw2png
	rm -f $(BUILD)/rdemo.avi $(BUILD)/OUT.RAW $(BUILD)/screen.png $(BUILD)/backbuffer.png
	$(HL) $(HATARI) --machine tt --ttram 4 --addr24 off --monitor vga \
	          --tos '$(TOS_TT)' --harddrive $(BUILD) --auto 'c:\rdemo.prg' \
	          --fast-forward on --run-vbls 3200 \
	          --avirecord --avi-vcodec png --avi-file $(BUILD)/rdemo.avi 2>/dev/null || true
	# AVI is force-quit (no index), so decode sequentially; -update keeps the
	# LAST frame = the held, rendered map.
	-ffmpeg -y -i $(BUILD)/rdemo.avi -update 1 $(BUILD)/screen.png 2>/dev/null
	-[ -f $(BUILD)/OUT.RAW ] && $(BUILD)/raw2png $(BUILD)/OUT.RAW $(REFDATA)/U6PAL 320 480 $(BUILD)/backbuffer.png
	@echo "m3 outputs: $(BUILD)/region_golden.png (host), $(BUILD)/backbuffer.png (ST composite), $(BUILD)/screen.png (ST screen)"

# ---- U6 reference screenshots from ScummVM (visual debugging aid) -----------
# Boots U6 in ScummVM headless (Xvfb) + captures gameplay/menu to refshots/.
# OBSERVING the reference on the user's data (clean-room OK). 640x400 = 2x native.
.PHONY: refshot
refshot:
	sh tools/refshot.sh $(REFDATA) refshots

# trace which GEMDOS/XBIOS calls we actually issue (verification aid)
trace: all
	$(HL) $(HATARI) --machine st --tos '$(EMUTOS)' $(HATARI_COMMON) \
	          --fast-forward on --run-vbls 2500 \
	          --trace gemdos,xbios --trace-file $(BUILD)/trace.log 2>/dev/null
	@echo "wrote $(BUILD)/trace.log"

# ---- Distribution: Atari .ST floppy images + hard-drive installer -----------
# Build a redistributable floppy set from YOUR OWN game data. The script splits
# the (oversized) packs across 1.44 MB floppies and ships INSTALL.TOS, which
# reassembles them onto a hard drive / CF card on the target machine. Ships no
# data — reads the packs it just built from $(BUILD). Pass extra flags via
# STDISK_ARGS, e.g.:  make st-disks-falcon STDISK_ARGS='--media /path/to/gotek'
.PHONY: st-disks st-disks-falcon st-disks-st st-disks-tt
st-disks: st-disks-falcon
st-disks-falcon:
	scripts/make-st-disks.sh --target falcon $(STDISK_ARGS)
st-disks-st:
	scripts/make-st-disks.sh --target st $(STDISK_ARGS)
st-disks-tt:
	scripts/make-st-disks.sh --target tt $(STDISK_ARGS)

# the player's zip: programs + CONVERT.TOS (RELEASE_AMIGA=1: and the Amiga's U6E, U6E68000 + CONVERT with icons); no game data (needs no refdata to build)
.PHONY: release
# The programs are built apart, in $(BUILD)/rel, with U6E_RELEASE: no test hooks (about 250 KB less
# code; a 4 MB ST needs it). make check keeps using the ordinary builds; the bot uses bot-prg below.
# Each game gets its own programs (U6E_GAME: only that game's code, memory_streaming.md "the diet, step 2"),
# in $(BUILD)/rel/{u6,se,md}; the zip has a folder per game.
RELEASE_AMIGA ?= 0
RELEASE_AMIGA_T := $(if $(filter 1,$(RELEASE_AMIGA)),game-amiga)
release:
	$(MAKE) BUILD=$(BUILD)/rel U6E_RELEASE=1 convert $(if $(filter 1,$(RELEASE_AMIGA)),convert-amiga)
	$(MAKE) BUILD=$(BUILD)/rel/u6 U6E_RELEASE=1 U6E_GAME=U6 game game-st game-vcard $(RELEASE_AMIGA_T)
	$(MAKE) BUILD=$(BUILD)/rel/se U6E_RELEASE=1 U6E_GAME=SE game game-st game-vcard $(RELEASE_AMIGA_T)
	$(MAKE) BUILD=$(BUILD)/rel/md U6E_RELEASE=1 U6E_GAME=MD game game-st game-vcard $(RELEASE_AMIGA_T)
ifeq ($(RELEASE_AMIGA),1)
	$(MAKE) BUILD=$(BUILD)/rel68k/u6 AMIGA_CPU=-m68000 U6E_RELEASE=1 U6E_GAME=U6 game-amiga
	$(MAKE) BUILD=$(BUILD)/rel68k/se AMIGA_CPU=-m68000 U6E_RELEASE=1 U6E_GAME=SE game-amiga
	$(MAKE) BUILD=$(BUILD)/rel68k/md AMIGA_CPU=-m68000 U6E_RELEASE=1 U6E_GAME=MD game-amiga
endif
	$(MAKE) BUILD=$(BUILD)/rel PCI_LDFLAGS='-static -s' pc-installer
	RELEASE_AMIGA=$(RELEASE_AMIGA) PRG_BUILD=$(BUILD)/rel BUILD=$(BUILD) scripts/make-release.sh $(RELEASE_VERSION)

# The bot's program (tools/bot: smoke.sh, se.py), $(BUILD)/bot/gamef.prg: the release Falcon build plus the
# three files the bot stages (BOT.REQ, MAGIC.REQ, BOTTOUGH.TXT). The bot plays what a player runs, in a
# player's memory: the dev build's test scenarios (~280 KB) had left a 4 MB Falcon 16 KB in play
# (memory_streaming.md, 2026-12-08).
.PHONY: bot-prg bot-prg-st bot-prg-amiga bot-prg-amiga-68k
# Like the player's, one program per game: $(BUILD)/bot/gamef.prg plays U6, $(BUILD)/bot-se/gamef.prg SE,
# $(BUILD)/bot-md/gamef.prg MD.
bot-prg:
	$(MAKE) BUILD=$(BUILD)/bot U6E_RELEASE=1 U6E_BOT=1 U6E_GAME=U6 game-falcon
	$(MAKE) BUILD=$(BUILD)/bot-se U6E_RELEASE=1 U6E_BOT=1 U6E_GAME=SE game-falcon
	$(MAKE) BUILD=$(BUILD)/bot-md U6E_RELEASE=1 U6E_BOT=1 U6E_GAME=MD game-falcon

# the same for the plain ST (BOT_MACHINE=st): the release ST programs with the bot's hooks
bot-prg-st:
	$(MAKE) BUILD=$(BUILD)/bot-st U6E_RELEASE=1 U6E_BOT=1 U6E_GAME=U6 game-st
	$(MAKE) BUILD=$(BUILD)/bot-se-st U6E_RELEASE=1 U6E_BOT=1 U6E_GAME=SE game-st
	$(MAKE) BUILD=$(BUILD)/bot-md-st U6E_RELEASE=1 U6E_BOT=1 U6E_GAME=MD game-st

# and for the Amiga (BOT_MACHINE=a1200, ecs or rtg: 68020): $(BUILD)/bot-amiga/amiga/U6E plays U6, bot-se-amiga SE,
# bot-md-amiga MD. The flags are not tracked by make: a stale program is removed first.
bot-prg-amiga:
	rm -f $(BUILD)/bot-amiga/amiga/U6E $(BUILD)/bot-se-amiga/amiga/U6E $(BUILD)/bot-md-amiga/amiga/U6E
	$(MAKE) BUILD=$(BUILD)/bot-amiga U6E_RELEASE=1 U6E_BOT=1 U6E_GAME=U6 game-amiga
	$(MAKE) BUILD=$(BUILD)/bot-se-amiga U6E_RELEASE=1 U6E_BOT=1 U6E_GAME=SE game-amiga
	$(MAKE) BUILD=$(BUILD)/bot-md-amiga U6E_RELEASE=1 U6E_BOT=1 U6E_GAME=MD game-amiga
# the same for a plain 68000 Amiga (BOT_MACHINE=a500), in folders of their own
bot-prg-amiga-68k:
	rm -f $(BUILD)/bot-a68k/amiga/U6E $(BUILD)/bot-se-a68k/amiga/U6E $(BUILD)/bot-md-a68k/amiga/U6E
	$(MAKE) BUILD=$(BUILD)/bot-a68k AMIGA_CPU=-m68000 U6E_RELEASE=1 U6E_BOT=1 U6E_GAME=U6 game-amiga
	$(MAKE) BUILD=$(BUILD)/bot-se-a68k AMIGA_CPU=-m68000 U6E_RELEASE=1 U6E_BOT=1 U6E_GAME=SE game-amiga
	$(MAKE) BUILD=$(BUILD)/bot-md-a68k AMIGA_CPU=-m68000 U6E_RELEASE=1 U6E_BOT=1 U6E_GAME=MD game-amiga

clean:
	rm -rf $(BUILD)
