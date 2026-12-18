// SPDX-License-Identifier: GPL-2.0-or-later
/* platsound_amiga.c — the sound layers on the Amiga, for now silent stand-ins: the twins of
 * platform/platdma.c, platmidi.c and platpsg.c (docs/design/amiga_port.md, step 4: Paula for the
 * DMA-sound and PSG layers, the serial port at 31250 baud for MIDI).
 * "No DMA sound" and no PSG are answers the game already handles: it is how a plain ST without
 * the music files runs. */
#include "platform.h"
#include "platdma.h"
#include "platmidi.h"
#include "platpsg.h"

void plat_psg_init(void) { }
void plat_psg_voice(int v, int midinote, int vol) { (void)v; (void)midinote; (void)vol; }
void plat_psg_voice_off(int v) { (void)v; }
void plat_psg_volume(int v, int vol) { (void)v; (void)vol; }
void plat_psg_tone(int v, int period, int vol) { (void)v; (void)period; (void)vol; }
void plat_psg_silence(void) { }
void plat_psg_write(int reg, int val) { (void)reg; (void)val; }
int  plat_psg_read(int reg) { (void)reg; return 0; }
void plat_psg_fx_begin(void) { }
void plat_psg_fx_write(int reg, int val) { (void)reg; (void)val; }
int  plat_psg_fx_read(int reg) { (void)reg; return 0; }
void plat_psg_fx_end(void) { }

void plat_dma_init(const platform_caps_t *caps) { (void)caps; }
int  plat_dma_available(void) { return 0; }
int  plat_dma_music_start(const char *path) { (void)path; return 0; }
void plat_dma_music_pump(void) { }
void plat_dma_music_stop(void) { }
int  plat_dma_music_playing(void) { return 0; }
uint32_t plat_dma_music_elapsed(void) { return 0; }
int32_t  plat_dma_music_rate(void) { return 0; }
void     plat_dma_music_cache_init(uint32_t bytes, int prefer_fast) { (void)bytes; (void)prefer_fast; }
uint32_t plat_dma_music_cache_size(void) { return 0; }
uint32_t plat_dma_music_cache_used(void) { return 0; }
int      plat_dma_music_cached(void) { return 0; }
int  plat_dma_fx_load(const char *path) { (void)path; return 0; }
int  plat_dma_fx_count(void) { return 0; }
void plat_dma_fx_play(int n, int handle) { (void)n; (void)handle; }
void plat_dma_fx_stop(int handle) { (void)handle; }
void plat_dma_fx_song(int n) { (void)n; }
void plat_dma_fx_isr(void) { }
void plat_dma_music_gain(int g) { (void)g; }
int  plat_dma_fx_sounding(void) { return 0; }

void plat_midi_init(void) { }
void plat_midi_write(const uint8_t *buf, int len) { (void)buf; (void)len; }
void plat_midi_all_off(void) { }
void plat_midi_queue(const uint8_t *buf, int len) { (void)buf; (void)len; }
void plat_midi_drain(int budget) { (void)budget; }
void plat_midi_flush(void) { }
void plat_acia_hook_init(void) { }
void plat_acia_hook_shutdown(void) { }
