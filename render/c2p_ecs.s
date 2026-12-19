| SPDX-License-Identifier: GPL-2.0-or-later
| c2p_ecs.s — chunky->planar for the Amiga OCS/ECS display (rdr_ecs.c), 68000 instructions only. The
| counterpart of the ST's c2p4_comb_asm (render/c2p_st.s), for the Amiga's SEPARATE bitplanes: the ST
| scatters a long's four plane bytes into one interleaved group with movep, here they go to four planes.
|
| void c2pe_comb(const uint8_t *src, const uint32_t *comb, uint8_t *dst, long ngroups, const uint8_t *hi);
|   ngroups 16-pixel groups of 8-bit chunky src -> 2 bytes a group in each plane, plane p at dst + p*8000
|   (rdr_ecs.c's planes: 40 bytes a row, 200 rows, one after another). comb[c] = colour c through the row's
|   LUT, its four low bits spread to bit 0 of the long's four bytes (plane 0 in the top byte): the ST's
|   c2p_spread folded with the LUT. hi = 0 for 4 planes; for 5, hi[4*c] = the colour's plane 4 bit (bit 0).
|
| Per pixel the index picks the long and the earlier pixels move one bit up (add.l), so after 8 pixels the
| long holds the four planes' bytes, pixel 0 at bit 7: 48 cycles a pixel, and about 13 more for the stores.

	.set	PB,8000			| one plane's bytes (rdr_ecs.c PLANE_BYTES)

	.macro	PIX4
	moveq	#0,%d0
	move.b	(%a0)+,%d0		| raw pixel
	add.w	%d0,%d0
	add.w	%d0,%d0			| x4: a long index
	add.l	%d1,%d1			| the earlier pixels one bit up
	or.l	(%a3,%d0.w),%d1		| this pixel at bit 0 of each plane byte
	.endm

	.macro	PIX5
	PIX4
	add.b	%d3,%d3
	or.b	(%a4,%d0.w),%d3		| plane 4
	.endm

	.macro	PUT4			| d1 = [p0 p1 p2 p3] -> the four planes' byte at (a2); a2 moves on
	move.b	%d1,3*PB(%a2)		| p3
	ror.w	#8,%d1
	move.b	%d1,2*PB(%a2)		| p2
	swap	%d1
	move.b	%d1,PB(%a2)		| p1
	ror.w	#8,%d1
	move.b	%d1,(%a2)+		| p0
	.endm

	.text
	.globl	_c2pe_comb
_c2pe_comb:
	movem.l	%d3-%d4/%a2-%a4,-(%sp)	| 5 registers = 20 bytes
	move.l	24(%sp),%a0		| src
	move.l	28(%sp),%a3		| comb
	move.l	32(%sp),%a2		| dst
	move.l	36(%sp),%d4		| ngroups
	move.l	40(%sp),%a4		| hi
	tst.l	%d4
	ble.w	9f
	add.l	%d4,%d4			| 8-pixel halves
	move.l	%a4,%d0
	bne.w	2f
1:	moveq	#0,%d1			| ---- 4 planes ----
	.rept	8
	PIX4
	.endr
	PUT4
	subq.l	#1,%d4
	bne.w	1b
	bra.w	9f
2:	moveq	#0,%d1			| ---- 5 planes ----
	moveq	#0,%d3
	.rept	8
	PIX5
	.endr
	move.b	%d3,4*PB(%a2)		| p4
	PUT4
	subq.l	#1,%d4
	bne.w	2b
9:	movem.l	(%sp)+,%d3-%d4/%a2-%a4
	rts
