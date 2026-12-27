| SPDX-License-Identifier: GPL-2.0-or-later
| ppresent_st.s — hand-written +8px-shifted planar present for ST-low (4 INTERLEAVED
| bitplanes). The ST sibling of c2p_st.s; the sanctioned asm hot path for the native-
| planar present (docs/design/performance.md). 68000-class instructions only.
|
| void ppresent_st_asm(const uint16_t *src, uint8_t *dst,
|                      long src_stride_b, long dst_stride_b, long nrows);
|   For each of nrows rows, copy 10 source GROUPS (4 interleaved plane words each) from
|   src to dst, shifted RIGHT by 8 px (the +8px MAP_INSET), over 11 dst groups.
|   BYTE-IDENTICAL to the C reference ppresent_cpu() in rdr_st.c (rdr_ppresent_asm_selftest).
|
| Eight pixels are one byte of each plane, so nothing need be shifted: the high bytes of a
| source group's four words (its left 8 px) are the low bytes of the same dst group, and its
| low bytes the high bytes of the next one. movep reads and writes just such every-other bytes:
|     dst[g*8 + 1,3,5,7]     = src[g*8 + 0,2,4,6]
|     dst[g*8 + 8,10,12,14]  = src[g*8 + 1,3,5,7]
| and the border's bytes (dst group 0's high ones, group 10's low ones) are never touched.
| 96 cycles a group; merging words with shifts took 300 (2026-12-26: 82 -> 22 ms a map).

	.text
	.globl	_ppresent_st_asm
_ppresent_st_asm:
	movem.l	%d2-%d4,-(%sp)		| 12 bytes: the arguments are at 16(sp)
	move.l	16(%sp),%a0		| src row
	move.l	20(%sp),%a1		| dst row
	move.l	24(%sp),%d2		| the strides
	move.l	28(%sp),%d3
	move.l	32(%sp),%d4		| nrows
	subq.l	#1,%d4
	bmi	9f			| nrows <= 0: nothing
1:
	.set	i,0
	.rept	10
	movep.l	i(%a0),%d0
	movep.l	%d0,i+1(%a1)
	movep.l	i+1(%a0),%d1
	movep.l	%d1,i+8(%a1)
	.set	i,i+8
	.endr
	add.l	%d2,%a0
	add.l	%d3,%a1
	dbra	%d4,1b			| nrows <= 65536 (160 here): a word count is exact
9:	movem.l	(%sp)+,%d2-%d4
	rts
