/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * ARM64 NEON-accelerated Adler-32 checksum for lib/zlib_inflate.
 *
 * Caller MUST guard with may_use_simd() and wrap with
 * kernel_neon_begin() / kernel_neon_end().
 *
 * u32 zlib_adler32_neon(u32 adler, const u8 *buf, size_t blocks16)
 *
 * Parameters:
 *   w0 - initial Adler-32 checksum ((s2 << 16) | s1)
 *   x1 - input buffer pointer
 *   x2 - number of 16-byte blocks to process
 * Returns:
 *   w0 - updated Adler-32 checksum
 */

#include <linux/linkage.h>
#include <asm/assembler.h>

#define BASE		65521
#define MAX_BLOCKS	255	/* 255 * 255 = 65025 <= UINT16_MAX */

	.section .rodata
	.p2align 4
.Ladler32_weights:
	.hword	16, 15, 14, 13, 12, 11, 10, 9
	.hword	 8,  7,  6,  5,  4,  3,  2, 1

	.text
SYM_FUNC_START(zlib_adler32_neon)
	cbz	x2, .Ldone

	and	x3, x0, #0xffff			/* x3 = s1 */
	lsr	x4, x0, #16
	and	x4, x4, #0xffff			/* x4 = s2 */

	mov	x8, #BASE
	mov	x9, #MAX_BLOCKS

	adr_l	x7, .Ladler32_weights
	ld1	{v5.8h, v6.8h}, [x7]		/* v5 = {16..9}, v6 = {8..1} */

.Lchunk_loop:
	cmp	x2, x9
	csel	x5, x9, x2, hi			/* x5 = m = min(blocks16, 255) */
	sub	x2, x2, x5

	/* s2 += (16 * m) * s1 */
	lsl	x6, x5, #4
	madd	x4, x6, x3, x4

	/* Clear NEON accumulators */
	movi	v0.4s, #0			/* v_ps (4 x u32) */
	movi	v1.4s, #0			/* v_s1 (4 x u32) */
	movi	v2.8h, #0			/* v_col_lo (8 x u16) */
	movi	v3.8h, #0			/* v_col_hi (8 x u16) */

	.p2align 4
.Lblock16_loop:
	ld1	{v4.16b}, [x1], #16
	add	v0.4s, v0.4s, v1.4s		/* v_ps += v_s1 (prior blocks) */
	uaddw	v2.8h, v2.8h, v4.8b		/* v_col_lo += b[0..7] */
	uaddw2	v3.8h, v3.8h, v4.16b		/* v_col_hi += b[8..15] */
	uaddlp	v7.8h, v4.16b			/* pairwise u8 -> u16 */
	uadalp	v1.4s, v7.8h			/* v_s1 += pairwise u16 -> u32 */
	subs	x5, x5, #1
	b.ne	.Lblock16_loop

	/* Horizontal reduction of v_s1 -> s1 */
	addv	s1, v1.4s
	umov	w6, v1.s[0]
	add	x3, x3, x6

	/* Horizontal reduction of v_ps * 16 -> s2 */
	addv	s0, v0.4s
	umov	w6, v0.s[0]
	add	x4, x4, x6, lsl #4

	/* Weighted column sum: sum_{i=0..15} (16 - i) * col[i] -> s2 */
	umull	v4.4s, v2.4h, v5.4h
	umlal2	v4.4s, v2.8h, v5.8h
	umlal	v4.4s, v3.4h, v6.4h
	umlal2	v4.4s, v3.8h, v6.8h
	addv	s4, v4.4s
	umov	w6, v4.s[0]
	add	x4, x4, x6

	/* Reduce s1 %= BASE, s2 %= BASE */
	udiv	x6, x3, x8
	msub	x3, x6, x8, x3
	udiv	x6, x4, x8
	msub	x4, x6, x8, x4

	cbnz	x2, .Lchunk_loop

	orr	w0, w3, w4, lsl #16
.Ldone:
	ret
SYM_FUNC_END(zlib_adler32_neon)
