| SPDX-License-Identifier: GPL-2.0-or-later
| c2p_st.s — hand-written chunky->planar for ST-low (4 INTERLEAVED bitplanes),
| with a 256->16 colour LUT applied per pixel on the way. The ST sibling of the
| TT's c2p_span_asm (render/c2p_asm.s); the sanctioned asm hot path
| (docs/design/performance.md). 68000-class instructions only.
|
| void c2p4_lut_asm(const uint8_t *src, const uint8_t *lut, uint16_t *dst, long ngroups);
|   Convert `ngroups` consecutive 16-pixel groups (src, chunky 8bpp) to plane
|   words (dst, 4 x u16 per group, contiguous), remapping each index through the
|   256-entry `lut` (8bpp -> 4bpp) first. Pixel 0 -> bit 15 of each plane word —
|   BYTE-IDENTICAL to the C reference c2p4_lut() in rdr_st.c.
|
| Method (same carry chain as the TT path): per pixel, LUT the index to a nibble,
| then lsr.b #1 shifts the next plane bit into X and roxl.w #1 rotates it into that
| plane's 16-bit accumulator (so pixel 0 lands at bit 15). Only the low 4 bits of
| the LUT byte are consumed (4 planes), so any high bits are ignored exactly as the
| C's `& 0x0F` — no mask needed. Planes 0-3 accumulate in d1-d4.

| Fast method (2026-11-21; about 62 cycles a pixel against the carry chain's ~102, so a whole-screen
| present on an 8 MHz ST went from ~0.8 s to ~0.5 s): the LUT nibble indexes c2p_spread, which puts its
| four bits at bit 0 of the long's four bytes (plane 0 in the top byte). Eight pixels shift left into one
| long, which then holds the four planes' bytes for those pixels, and movep.l scatters them to the high
| (pixels 0-7) or low (8-15) bytes of the group's four plane words. movep is not on the 68060 (it
| traps there), so g_c2p_slow = 1 (set at start-up from the _CPU cookie) keeps the carry chain below.

	.data
	.even
	.globl	_c2p_spread
_c2p_spread:
c2p_spread:
	.set	cv,0
	.rept	256
	.long	((cv&1)<<24)+(((cv>>1)&1)<<16)+(((cv>>2)&1)<<8)+((cv>>3)&1)
	.set	cv,cv+1
	.endr
	.globl	_g_c2p_slow
_g_c2p_slow:
	.word	0

	.text
	.macro	C2PPIX
	moveq	#0,%d0
	move.b	(%a0)+,%d0		| raw pixel
	move.b	(%a1,%d0.w),%d0		| LUT byte (high bits ignored by the table)
	add.w	%d0,%d0
	add.w	%d0,%d0			| x4: a long index
	add.l	%d1,%d1			| the earlier pixels one bit up
	or.l	(%a3,%d0.w),%d1		| this pixel at bit 0 of each plane byte
	.endm

	.globl	_c2p4_lut_asm
_c2p4_lut_asm:
	tst.w	_g_c2p_slow
	bne.w	c2p4_slow
	movem.l	%d2-%d4/%a2-%a4,-(%sp)
	move.l	28(%sp),%a0		| a0 = src
	move.l	32(%sp),%a1		| a1 = lut
	move.l	36(%sp),%a2		| a2 = dst
	move.l	40(%sp),%d4		| d4 = ngroups
	ble.w	8f
	lea	c2p_spread,%a3
0:	moveq	#0,%d1
	.rept	8
	C2PPIX
	.endr
	movep.l	%d1,0(%a2)		| pixels 0-7: the high bytes of planes 0..3
	moveq	#0,%d1
	.rept	8
	C2PPIX
	.endr
	movep.l	%d1,1(%a2)		| pixels 8-15: the low bytes
	addq.l	#8,%a2
	subq.l	#1,%d4
	bne.w	0b
8:	movem.l	(%sp)+,%d2-%d4/%a2-%a4
	rts

| void c2p4_comb_asm(const uint8_t *src, const uint32_t *comb, uint16_t *dst, long ngroups): the same, through a
| table already folded (comb[c] = c2p_spread[lut[c]], built by rdr_st.c): no LUT byte a pixel, 48 cycles not 62.
| Not for the 68060 (movep): rdr_st.c calls it only when g_c2p_slow is 0.
	.macro	C2PCOMB
	moveq	#0,%d0
	move.b	(%a0)+,%d0		| raw pixel
	add.w	%d0,%d0
	add.w	%d0,%d0			| x4: a long index
	add.l	%d1,%d1			| the earlier pixels one bit up
	or.l	(%a3,%d0.w),%d1		| this pixel at bit 0 of each plane byte
	.endm

	.globl	_c2p4_comb_asm
_c2p4_comb_asm:
	movem.l	%d2-%d4/%a2-%a4,-(%sp)
	move.l	28(%sp),%a0		| a0 = src
	move.l	32(%sp),%a3		| a3 = the folded table
	move.l	36(%sp),%a2		| a2 = dst
	move.l	40(%sp),%d4		| d4 = ngroups
	ble.w	8f
0:	moveq	#0,%d1
	.rept	8
	C2PCOMB
	.endr
	movep.l	%d1,0(%a2)		| pixels 0-7: the high bytes of planes 0..3
	moveq	#0,%d1
	.rept	8
	C2PCOMB
	.endr
	movep.l	%d1,1(%a2)		| pixels 8-15: the low bytes
	addq.l	#8,%a2
	subq.l	#1,%d4
	bne.w	0b
8:	movem.l	(%sp)+,%d2-%d4/%a2-%a4
	rts

| long diff_same_asm(const uint8_t *a, const uint8_t *b, long n): how many of the first n 16-byte groups are equal (n = all).
| Even addresses. 122 cycles a group; every full present compares the whole screen (4000 groups), and the C took twice that.
	.globl	_diff_same_asm
_diff_same_asm:
	move.l	4(%sp),%a0
	move.l	8(%sp),%a1
	move.l	12(%sp),%d1
	subq.l	#1,%d1
	bmi.s	9f
0:	.rept	4
	cmpm.l	(%a0)+,(%a1)+
	bne.s	9f
	.endr
	dbra	%d1,0b
9:	move.l	12(%sp),%d0
	subq.l	#1,%d0
	sub.w	%d1,%d0			| n - 1 - (the last group begun, or -1)
	rts

c2p4_slow:
	movem.l	%d2-%d4/%a2-%a4,-(%sp)	| save callee-saved (6 regs = 24 bytes)
	move.l	28(%sp),%a0		| a0 = src
	move.l	32(%sp),%a1		| a1 = lut
	move.l	36(%sp),%a2		| a2 = dst
	move.l	40(%sp),%d0		| d0 = ngroups
	lsl.l	#4,%d0			| ngroups * 16 (pixels)
	lea	(%a0,%d0.l),%a4		| a4 = src end (all groups)
	cmpa.l	%a4,%a0
	beq.s	9f			| ngroups == 0: nothing to do
	moveq	#0,%d0			| keep d0's high bits clear for the LUT index
0:					| ---- per group ----
	moveq	#0,%d1			| plane 0
	moveq	#0,%d2			| plane 1
	moveq	#0,%d3			| plane 2
	moveq	#0,%d4			| plane 3
	lea	16(%a0),%a3		| a3 = end of this 16-pixel group
1:	move.b	(%a0)+,%d0		| raw pixel (d0.w = 0..255, high bits already 0)
	move.b	(%a1,%d0.w),%d0		| LUT: low byte = 4bpp nibble
	lsr.b	#1,%d0
	roxl.w	#1,%d1			| plane 0 bit
	lsr.b	#1,%d0
	roxl.w	#1,%d2			| plane 1 bit
	lsr.b	#1,%d0
	roxl.w	#1,%d3			| plane 2 bit
	lsr.b	#1,%d0
	roxl.w	#1,%d4			| plane 3 bit  (low byte now 0 -> d0 stays clean)
	cmpa.l	%a3,%a0
	bne.s	1b
	move.w	%d1,(%a2)+		| dst[0] = plane 0
	move.w	%d2,(%a2)+		| dst[1] = plane 1
	move.w	%d3,(%a2)+		| dst[2] = plane 2
	move.w	%d4,(%a2)+		| dst[3] = plane 3
	cmpa.l	%a4,%a0
	bne.s	0b
9:	movem.l	(%sp)+,%d2-%d4/%a2-%a4
	rts
