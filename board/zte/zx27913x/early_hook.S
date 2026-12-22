/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Early Entry Trampoline (`save_boot_params` strong override) for g7615av5 ZX279133:
 *   1. Invoked at `reset:` in `arch/arm/cpu/armv8/start.S` before `_start` overwrites VBAR.
 *   2. Snapshots `CurrentEL`, `vbar_el3`, `scr_el3`, and `vbar_el2` into `.data`.
 *   3. Scans `argv[0..5]` for exact `"wps"`, `"httpd"`, or `"boot"` tokens
 *      (`bootm go` & `go 81000000` compatible).
 *   4. Defers `"wps"` physical key sampling (`g_boot_mode = 4`) to `board_late_init`
 *      after live factory FDT / GPIO 25 key setup (GPIO 0 shares active-low SR_OE per zx279133-zte-g7615av5.dts:108).
 *   5. Flushes D-cache and disables `{M, C, I}` + invalidates TLB/ICache for EL3/EL2.
 */

#include <asm/macro.h>

.globl save_boot_params
.globl zwrt_early_entry_hook
.globl g_boot_mode
.globl g_entry_el
.globl g_orig_vbar_el3
.globl g_orig_scr_el3
.globl g_orig_vbar_el2

/* Non-zero initializers guarantee placement in `.data` (survives `_main` `.bss` clear) */
.section .data
.align 3
g_orig_vbar_el3:
	.quad 0xffffffffffffffff
g_orig_scr_el3:
	.quad 0xffffffffffffffff
g_orig_vbar_el2:
	.quad 0xffffffffffffffff
g_boot_mode:
	.word 0xffffffff
g_entry_el:
	.word 0xffffffff

.section .text.early_hook, "ax"
.align 2
.type save_boot_params, %function
.type zwrt_early_entry_hook, %function
save_boot_params:
zwrt_early_entry_hook:
	msr	daifset, #0xf
	mov	x12, x0			/* preserve argc */
	mov	x13, x1			/* preserve argv */

	/* Snapshot entry EL and original vector base BEFORE U-Boot start.S overwrites VBAR */
	mrs	x11, CurrentEL
	lsr	x11, x11, #2
	adrp	x9, g_entry_el
	add	x9, x9, :lo12:g_entry_el
	str	w11, [x9]

	cmp	x11, #3
	b.ne	0f
	mrs	x4, vbar_el3
	adrp	x9, g_orig_vbar_el3
	add	x9, x9, :lo12:g_orig_vbar_el3
	str	x4, [x9]
	mrs	x4, scr_el3
	adrp	x9, g_orig_scr_el3
	add	x9, x9, :lo12:g_orig_scr_el3
	str	x4, [x9]
	b	100f
0:
	adrp	x9, g_orig_vbar_el3
	add	x9, x9, :lo12:g_orig_vbar_el3
	str	xzr, [x9]
	cmp	x11, #2
	b.ne	100f
	mrs	x4, vbar_el2
	adrp	x9, g_orig_vbar_el2
	add	x9, x9, :lo12:g_orig_vbar_el2
	str	x4, [x9]

100:
	/* Scan `argv[0 .. min(argc, 6)-1]` for exact `"httpd"`, `"boot"`, or `"wps"` */
	mov	w10, #0			/* 0 = manual shell */
	cbz	x13, 2f
	cmp	x12, #1
	b.lt	2f
	cmp	x12, #6
	mov	x14, #6
	csel	x12, x12, x14, lt
	mov	x14, #0

20:
	cmp	x14, x12
	b.ge	2f
	ldr	x2, [x13, x14, lsl #3]
	add	x14, x14, #1
	cbz	x2, 20b

	/* Match exact "httpd\0" */
	ldrb	w3, [x2, #0]
	cmp	w3, #'h'
	b.ne	21f
	ldrb	w3, [x2, #1]
	cmp	w3, #'t'
	b.ne	20b
	ldrb	w3, [x2, #2]
	cmp	w3, #'t'
	b.ne	20b
	ldrb	w3, [x2, #3]
	cmp	w3, #'p'
	b.ne	20b
	ldrb	w3, [x2, #4]
	cmp	w3, #'d'
	b.ne	20b
	ldrb	w3, [x2, #5]
	cbnz	w3, 20b
	mov	w10, #2
	b	2f

21:
	/* Match exact "boot\0" */
	cmp	w3, #'b'
	b.ne	22f
	ldrb	w3, [x2, #1]
	cmp	w3, #'o'
	b.ne	20b
	ldrb	w3, [x2, #2]
	cmp	w3, #'o'
	b.ne	20b
	ldrb	w3, [x2, #3]
	cmp	w3, #'t'
	b.ne	20b
	ldrb	w3, [x2, #4]
	cbnz	w3, 20b
	mov	w10, #3
	b	2f

22:
	/* Match exact "wps\0" -> defer PCB-aware key check (`mode = 4`) to `board_late_init` */
	cmp	w3, #'w'
	b.ne	20b
	ldrb	w3, [x2, #1]
	cmp	w3, #'p'
	b.ne	20b
	ldrb	w3, [x2, #2]
	cmp	w3, #'s'
	b.ne	20b
	ldrb	w3, [x2, #3]
	cbnz	w3, 20b
	mov	w10, #4
	b	2f

2:
	adrp	x9, g_boot_mode
	add	x9, x9, :lo12:g_boot_mode
	str	w10, [x9]

	/* Cleanly turn off EL3 or EL2 MMU/DCache/ICache inherited from stock Stage 2 */
	mrs	x0, CurrentEL
	lsr	x0, x0, #2
	cmp	x0, #3
	b.ne	14f

	mrs	x0, sctlr_el3
	mov	x1, #5
	tst	x0, x1
	b.eq	13f
	bl	__asm_flush_dcache_all
13:
	mrs	x0, sctlr_el3
	bic	x0, x0, #(1 << 0)
	bic	x0, x0, #(1 << 2)
	bic	x0, x0, #(1 << 12)
	msr	sctlr_el3, x0
	dsb	sy
	isb
	tlbi	alle3
	ic	iallu
	dsb	sy
	isb
	b	12f

14:
	cmp	x0, #2
	b.ne	12f
	mrs	x0, sctlr_el2
	mov	x1, #5
	tst	x0, x1
	b.eq	15f
	bl	__asm_flush_dcache_all
15:
	mrs	x0, sctlr_el2
	bic	x0, x0, #(1 << 0)
	bic	x0, x0, #(1 << 2)
	bic	x0, x0, #(1 << 12)
	msr	sctlr_el2, x0
	dsb	sy
	isb
	tlbi	alle2
	ic	iallu
	dsb	sy
	isb

12:
	b	save_boot_params_ret
.size save_boot_params, . - save_boot_params
.size zwrt_early_entry_hook, . - zwrt_early_entry_hook
