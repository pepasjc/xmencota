/* Fast GPU OT submission patches for X-Men: COTA PS1 (SLUS_000.44).
 *
 * All tile emitters and BG loops live strictly IN-PLACE inside SLUS_000.44's
 * bloated GCC -O0 functions (zero extra RAM!), except fast_sprot at 0x80019e00:
 *   - fast_sprt8, fast_tp_s8                 (Spr 8x8)
 *   - fast_sprt16, fast_tp_s16, fast_flip16  (Spr 16x16 + H/V/HV flip)
 *   - fast_sprot                             (8-bit priority-mask SprOT fast-skip)
 *   - fast_bg1_loop, fast_tp_bg1, fast_bg1_sprt8, fast_bg1_flip8   (BG1 8x8)
 *   - fast_bg2_loop, fast_tp_bg2, fast_bg2_sprt16, fast_bg2_flip16 (BG2 16x16)
 *   - fast_tp_bg3, fast_bg3_sprt16, fast_bg3_flip16                (BG3 16x16)
 */
        .set    noreorder
        .set    noat
        .globl  fast_sprt8, fast_sprt16, fast_sprot
        .globl  fast_bg1_sprt8, fast_bg2_sprt16, fast_bg3_sprt16
        .globl  fast_tp_bg1, fast_tp_bg2, fast_tp_bg3, fast_tp_s8, fast_tp_s16
        .globl  fast_bg1_loop, fast_bg2_loop
        .globl  fast_flip16, fast_bg1_flip8, fast_bg2_flip16, fast_bg3_flip16

/* Macro: emit 8-byte DR_TPAGE (0xe1000000 | tpage_tbl[tp_reg]), update 0x800ca96c/68,
 * then jump to sprt_target! Clobbers $a0-$a3, $v0-$v1, $at. Preserves $t0-$t9, $s0-$s7. */
.macro EMIT_TPAGE tp_reg, end_hi, end_lo, sprt_target
        lui     $a1, 0x800d
        lw      $a2, -0x55c0($a1)       /* prim_ptr */
        lui     $v0, 0x1f80
        lw      $v0, 0x0160($v0)        /* dynamic SP_OT_LIMIT */
        addiu   $a0, $a2, 8
        sltu    $at, $v0, $a0
        bnez    $at, 99f
        sll     $v1, \tp_reg, 2
        sw      $a0, -0x55c0($a1)
        lui     $at, 0x800e
        addu    $at, $at, $v1
        lw      $v0, -0x18b8($at)       /* tpage = 0x800de748[tp_reg] */
        lw      $a3, -0x55ec($a1)       /* prev_tail */
        sw      \tp_reg, -0x5694($a1)   /* cur_tpage_idx */
        sw      $v0, -0x5698($a1)       /* cur_tpage_word */
        sw      $a2, -0x55ec($a1)       /* new tail */
        lui     $v1, 0x01ff
        ori     $v1, $v1, 0xffff
        sw      $v1, 0($a2)
        lui     $v1, 0xe100
        or      $v0, $v0, $v1
        sw      $v0, 4($a2)
        lw      $v0, 0($a3)
        lui     $at, 0x00ff
        ori     $at, $at, 0xffff
        and     $a2, $a2, $at
        lui     $v1, 0xff00
        and     $v0, $v0, $v1
        or      $v0, $v0, $a2
        b       \sprt_target
        sw      $v0, 0($a3)
99:     jr      $ra
        nop
.endm

/* Macro: emit 40-byte flipped POLY_FT4 (H/V/HV flip in $a3=1,2,3).
 * Preserves $t0, $t7-$t9, $s0-$s7 so BG1/BG2 outer loops need ZERO scratchpad spills! */
.macro EMIT_FLIP x_reg, y_reg, u_reg, v_reg, tp_reg, clut_reg, clut_off, end_hi, end_lo, sz, szm1, mask_hi
        lui     $a1, 0x800d
        lw      $a2, -0x55c0($a1)       /* prim_ptr */
        lui     $v0, 0x1f80
        lw      $v0, 0x0160($v0)        /* dynamic SP_OT_LIMIT */
        addiu   $a0, $a2, 40
        sltu    $at, $v0, $a0
        bnez    $at, 99f
        lw      $v1, -0x5694($a1)       /* cur_tpage_idx */
        sw      $a0, -0x55c0($a1)
        beq     $v1, \tp_reg, 11f
        lw      $a0, -0x5698($a1)       /* cur_tpage_word */
        sll     $v0, \tp_reg, 2
        lui     $at, 0x800e
        addu    $at, $at, $v0
        lw      $a0, -0x18b8($at)
        sw      \tp_reg, -0x5694($a1)
        sw      $a0, -0x5698($a1)
11:     lui     $v0, 0x09ff
        sll     \tp_reg, $a0, 16        /* tpage << 16 (after 1-cycle load delay!) */
        ori     $v0, $v0, 0xffff
        sw      $v0, 0($a2)
        lui     $v0, 0x2d00
        sw      $v0, 4($a2)
        andi    \x_reg, \x_reg, 0xffff
        addiu   $v0, \x_reg, \sz
        andi    $v0, $v0, 0xffff        /* x + sz */
        addiu   $v1, \y_reg, \sz
        sll     $v1, $v1, 16            /* (y + sz) << 16 */
        sll     \y_reg, \y_reg, 16      /* y << 16 */
        or      $at, \y_reg, \x_reg
        sw      $at, 8($a2)             /* x0,y0 */
        or      $at, \y_reg, $v0
        sw      $at, 16($a2)            /* x1,y1 */
        or      $at, $v1, \x_reg
        sw      $at, 24($a2)            /* x2,y2 */
        or      $at, $v1, $v0
        sw      $at, 32($a2)            /* x3,y3 */
        sll     $v0, \clut_reg, 1
        lui     $at, 0x800b
        addu    $at, $at, $v0
        lhu     \clut_reg, \clut_off($at)
        addiu   $at, $a3, -1
        bnez    $at, 20f
        sll     \clut_reg, \clut_reg, 16
        /* H-flip ($a3 == 1) */
        addiu   $v0, \u_reg, -1
        bgez    $v0, 12f
        addiu   $v1, \u_reg, \szm1
        move    $v0, $zero
12:     addiu   $a0, \v_reg, \sz
        andi    $at, $a0, \mask_hi
        bnez    $at, 13f
        nop
        ori     $a0, $zero, 0xff
13:     sll     \v_reg, \v_reg, 8
        sll     $a0, $a0, 8
        or      $at, \clut_reg, \v_reg
        or      $at, $at, $v1
        sw      $at, 12($a2)
        or      $at, \tp_reg, \v_reg
        or      $at, $at, $v0
        sw      $at, 20($a2)
        or      $at, $a0, $v1
        sw      $at, 28($a2)
        or      $at, $a0, $v0
        b       90f
        sw      $at, 36($a2)
20:     addiu   $at, $a3, -2
        bnez    $at, 30f
        /* V-flip ($a3 == 2) */
        addiu   $v0, \v_reg, -1
        bgez    $v0, 22f
        addiu   $v1, \v_reg, \szm1
        move    $v0, $zero
22:     addiu   $a0, \u_reg, \sz
        andi    $at, $a0, \mask_hi
        bnez    $at, 23f
        nop
        ori     $a0, $zero, 0xff
23:     sll     $v0, $v0, 8
        sll     $v1, $v1, 8
        or      $at, \clut_reg, $v1
        or      $at, $at, \u_reg
        sw      $at, 12($a2)
        or      $at, \tp_reg, $v1
        or      $at, $at, $a0
        sw      $at, 20($a2)
        or      $at, $v0, \u_reg
        sw      $at, 28($a2)
        or      $at, $v0, $a0
        b       90f
        sw      $at, 36($a2)
30:     /* HV-flip ($a3 == 3) */
        addiu   $v0, \u_reg, -1
        bgez    $v0, 32f
        addiu   $v1, \u_reg, \szm1
        move    $v0, $zero
32:     addiu   $a0, \v_reg, -1
        bgez    $a0, 33f
        addiu   \v_reg, \v_reg, \szm1
        move    $a0, $zero
33:     sll     $a0, $a0, 8
        sll     \v_reg, \v_reg, 8
        or      $at, \clut_reg, \v_reg
        or      $at, $at, $v1
        sw      $at, 12($a2)
        or      $at, \tp_reg, \v_reg
        or      $at, $at, $v0
        sw      $at, 20($a2)
        or      $at, $a0, $v1
        sw      $at, 28($a2)
        or      $at, $a0, $v0
        sw      $at, 36($a2)
90:     lw      $a3, -0x55ec($a1)
        sw      $a2, -0x55ec($a1)
        lw      $v0, 0($a3)
        lui     $at, 0x00ff
        ori     $at, $at, 0xffff
        and     $a2, $a2, $at
        lui     $v1, 0xff00
        and     $v0, $v0, $v1
        or      $v0, $v0, $a2
        sw      $v0, 0($a3)
        sw      $a2, -0x55e0($a1)
99:     jr      $ra
        nop
.endm

/* ================================================================ Sprite 8x8 & 16x16 */
        .section .u_sprt8, "ax"
fast_sprt8:
        lui     $a1, 0x800d
        lw      $a2, -0x55c0($a1)
        lui     $v0, 0x1f80
        lw      $v0, 0x0160($v0)
        addiu   $a0, $a2, 16
        sltu    $at, $v0, $a0
        bnez    $at, 1f
        sll     $v1, $t5, 1
        sw      $a0, -0x55c0($a1)
        lw      $a3, -0x55ec($a1)
        lui     $at, 0x800b
        addu    $at, $at, $v1
        lhu     $v0, 0x5c18($at)
        sw      $a2, -0x55ec($a1)
        lui     $v1, 0x03ff
        ori     $v1, $v1, 0xffff
        sw      $v1, 0($a2)
        lui     $v1, 0x7500
        sw      $v1, 4($a2)
        sll     $t4, $t4, 16
        andi    $t3, $t3, 0xffff
        or      $t4, $t4, $t3
        sw      $t4, 8($a2)
        sll     $v0, $v0, 16
        sll     $t2, $t2, 8
        or      $v0, $v0, $t2
        or      $v0, $v0, $t1
        sw      $v0, 12($a2)
        lw      $v0, 0($a3)
        lui     $at, 0x00ff
        ori     $at, $at, 0xffff
        and     $a2, $a2, $at
        lui     $v1, 0xff00
        and     $v0, $v0, $v1
        or      $v0, $v0, $a2
        sw      $v0, 0($a3)
        sw      $a2, -0x55e0($a1)
1:      jr      $ra
        nop

        .section .u_sprt16, "ax"
fast_sprt16:
        lui     $a1, 0x800d
        lw      $a2, -0x55c0($a1)
        lui     $v0, 0x1f80
        lw      $v0, 0x0160($v0)
        addiu   $a0, $a2, 16
        sltu    $at, $v0, $a0
        bnez    $at, 1f
        sll     $v1, $t6, 1
        sw      $a0, -0x55c0($a1)
        lw      $a3, -0x55ec($a1)
        lui     $at, 0x800b
        addu    $at, $at, $v1
        lhu     $v0, 0x5c18($at)
        sw      $a2, -0x55ec($a1)
        lui     $v1, 0x03ff
        ori     $v1, $v1, 0xffff
        sw      $v1, 0($a2)
        lui     $v1, 0x7d00
        sw      $v1, 4($a2)
        sll     $t3, $t3, 16
        or      $t3, $t3, $t2
        sw      $t3, 8($a2)
        sll     $v0, $v0, 16
        sll     $t5, $t5, 8
        or      $v0, $v0, $t5
        or      $v0, $v0, $t4
        sw      $v0, 12($a2)
        lw      $v0, 0($a3)
        lui     $at, 0x00ff
        ori     $at, $at, 0xffff
        and     $a2, $a2, $at
        lui     $v1, 0xff00
        and     $v0, $v0, $v1
        or      $v0, $v0, $a2
        sw      $v0, 0($a3)
        sw      $a2, -0x55e0($a1)
1:      jr      $ra
        nop

        .section .u_sprot, "ax"
fast_sprot:
        bnez    $s0, 2f
        srl     $t0, $s0, 13
        lui     $t1, 0x8003
        addiu   $t1, $t1, -0x5830
        move    $t2, $zero
        ori     $t3, $zero, 1
1:      lhu     $v0, 8($t1)
        nop
        andi    $v1, $v0, 0x0c00
        xori    $at, $v1, 0x0c00
        beqz    $at, 11f
        srl     $v0, $v0, 13
        sllv    $at, $t3, $v0
        or      $t2, $t2, $at
        xori    $at, $v1, 0x0800
        beqz    $at, 1b
        addiu   $t1, $t1, 12
        b       1b
        addiu   $t1, $t1, -2
11:     lui     $at, 0x8002
        sw      $t2, -0x6008($at)
        b       3f
        nop
2:      lui     $at, 0x8002
        lw      $t2, -0x6008($at)
        nop
3:      srlv    $t2, $t2, $t0
        andi    $t2, $t2, 1
        bnez    $t2, 4f
        nop
        jr      $ra
        nop
4:      addiu   $sp, $sp, -12
        j       0x8001201c
        sw      $ra, 8($sp)

/* ================================================================ BG1 8x8 */
        .section .u_bg1s8, "ax"
fast_bg1_sprt8:
        lui     $a1, 0x800d
        lw      $a2, -0x55c0($a1)
        lui     $v0, 0x1f80
        lw      $v0, 0x0160($v0)
        addiu   $a0, $a2, 16
        sltu    $at, $v0, $a0
        bnez    $at, 1f
        sll     $v1, $t6, 1
        sw      $a0, -0x55c0($a1)
        lw      $a3, -0x55ec($a1)
        lui     $at, 0x800b
        addu    $at, $at, $v1
        lhu     $v0, 0x5c58($at)
        sw      $a2, -0x55ec($a1)
        lui     $v1, 0x03ff
        ori     $v1, $v1, 0xffff
        sw      $v1, 0($a2)
        lui     $v1, 0x7500
        sw      $v1, 4($a2)
        sll     $t5, $t5, 16
        andi    $t4, $t4, 0xffff
        or      $t5, $t5, $t4
        sw      $t5, 8($a2)
        sll     $v0, $v0, 16
        sll     $t3, $t3, 8
        or      $v0, $v0, $t3
        or      $v0, $v0, $t1
        sw      $v0, 12($a2)
        lw      $v0, 0($a3)
        lui     $at, 0x00ff
        ori     $at, $at, 0xffff
        and     $a2, $a2, $at
        lui     $v1, 0xff00
        and     $v0, $v0, $v1
        or      $v0, $v0, $a2
        sw      $v0, 0($a3)
        sw      $a2, -0x55e0($a1)
1:      jr      $ra
        nop

/* ================================================================ BG2 16x16 */
        .section .u_bg2s16, "ax"
fast_bg2_sprt16:
        lui     $a1, 0x800d
        lw      $a2, -0x55c0($a1)
        lui     $v0, 0x1f80
        lw      $v0, 0x0160($v0)
        addiu   $a0, $a2, 16
        sltu    $at, $v0, $a0
        bnez    $at, 1f
        sll     $v1, $t6, 1
        sw      $a0, -0x55c0($a1)
        lw      $a3, -0x55ec($a1)
        lui     $at, 0x800b
        addu    $at, $at, $v1
        lhu     $v0, 0x5c98($at)
        sw      $a2, -0x55ec($a1)
        lui     $v1, 0x03ff
        ori     $v1, $v1, 0xffff
        sw      $v1, 0($a2)
        lui     $v1, 0x7d00
        sw      $v1, 4($a2)
        sll     $t5, $t5, 16
        andi    $t4, $t4, 0xffff
        or      $t5, $t5, $t4
        sw      $t5, 8($a2)
        sll     $v0, $v0, 16
        sll     $t3, $t3, 8
        or      $v0, $v0, $t3
        or      $v0, $v0, $t2
        sw      $v0, 12($a2)
        lw      $v0, 0($a3)
        lui     $at, 0x00ff
        ori     $at, $at, 0xffff
        and     $a2, $a2, $at
        lui     $v1, 0xff00
        and     $v0, $v0, $v1
        or      $v0, $v0, $a2
        sw      $v0, 0($a3)
        sw      $a2, -0x55e0($a1)
1:      jr      $ra
        nop

/* ================================================================ BG3 16x16 */
        .section .u_bg3s16, "ax"
fast_bg3_sprt16:
        lui     $a1, 0x800d
        lw      $a2, -0x55c0($a1)
        lui     $v0, 0x1f80
        lw      $v0, 0x0160($v0)
        addiu   $a0, $a2, 16
        sltu    $at, $v0, $a0
        bnez    $at, 1f
        sll     $v1, $t6, 1
        sw      $a0, -0x55c0($a1)
        lw      $a3, -0x55ec($a1)
        lui     $at, 0x800b
        addu    $at, $at, $v1
        lhu     $v0, 0x5cd8($at)
        sw      $a2, -0x55ec($a1)
        lui     $v1, 0x03ff
        ori     $v1, $v1, 0xffff
        sw      $v1, 0($a2)
        lui     $v1, 0x7d00
        sw      $v1, 4($a2)
        sll     $t5, $t5, 16
        andi    $t4, $t4, 0xffff
        or      $t5, $t5, $t4
        sw      $t5, 8($a2)
        sll     $v0, $v0, 16
        sll     $t3, $t3, 8
        or      $v0, $v0, $t3
        or      $v0, $v0, $t2
        sw      $v0, 12($a2)
        lw      $v0, 0($a3)
        lui     $at, 0x00ff
        ori     $at, $at, 0xffff
        and     $a2, $a2, $at
        lui     $v1, 0xff00
        and     $v0, $v0, $v1
        or      $v0, $v0, $a2
        sw      $v0, 0($a3)
        sw      $a2, -0x55e0($a1)
1:      jr      $ra
        nop

/* ================================================================ TPAGE emitters */
        .section .u_tp_bg1, "ax"
fast_tp_bg1:
        EMIT_TPAGE $t2, 0x800e, -0x38b9, fast_bg1_sprt8

        .section .u_tp_bg2, "ax"
fast_tp_bg2:
        EMIT_TPAGE $t1, 0x800e, -0x38e9, fast_bg2_sprt16

        .section .u_tp_bg3, "ax"
fast_tp_bg3:
        EMIT_TPAGE $t1, 0x800e, -0x38e9, fast_bg3_sprt16

        .section .u_tp_s8, "ax"
fast_tp_s8:
        EMIT_TPAGE $t0, 0x800e, -0x38e9, fast_sprt8

        .section .u_tp_s16, "ax"
fast_tp_s16:
        EMIT_TPAGE $t1, 0x800e, -0x38e9, fast_sprt16

/* ================================================================ Flipped POLY_FT4 emitters */
        .section .u_flip16, "ax"
fast_flip16:
        EMIT_FLIP $t2, $t3, $t4, $t5, $t1, $t6, 0x5c18, 0x800e, -0x38e9, 16, 15, 0xf0

        .section .u_bg1flip8, "ax"
fast_bg1_flip8:
        EMIT_FLIP $t4, $t5, $t1, $t3, $t2, $t6, 0x5c58, 0x800e, -0x38b9, 8, 7, 0xf8

        .section .u_bg2flip16, "ax"
fast_bg2_flip16:
        EMIT_FLIP $t4, $t5, $t2, $t3, $t1, $t6, 0x5c98, 0x800e, -0x38e9, 16, 15, 0xf0

        .section .u_bg3flip16, "ax"
fast_bg3_flip16:
        EMIT_FLIP $t4, $t5, $t2, $t3, $t1, $t6, 0x5cd8, 0x800e, -0x38e9, 16, 15, 0xf0

/* ================================================================ Fast BG1 outer loop
 * In-place at 0x80010044 (limit 696 B).
 * Uses contiguous +4 row pointer (only recomputes on 32-row wrap!) and ZERO scratchpad spills
 * because 0x80010348 + fast_tp_bg1 + fast_bg1_sprt8 + fast_bg1_flip8 all preserve $t0, $t7-$t9, $s0-$s7!
 */
        .section .u_bg1loop, "ax"
fast_bg1_loop:
        lui     $t0, 0x8003
        lh      $s0, -0x3bc8($t0)       /* scroll_x */
        lh      $s1, -0x3bc6($t0)       /* scroll_y */
        addiu   $s3, $s0, 0x50
        sra     $s3, $s3, 3             /* col_idx */
        andi    $t1, $s0, 7
        beqz    $t1, 1f
        addiu   $s6, $zero, 44
        subu    $s0, $zero, $t1
        addiu   $s6, $zero, 45
        b       2f
        addiu   $s0, $s0, 0x50
1:      addiu   $s0, $zero, 0x50
2:      andi    $t1, $s1, 7
        beqz    $t1, 3f
        addiu   $t7, $zero, 28
        subu    $t8, $zero, $t1
        addiu   $t7, $zero, 29
        b       4f
        addiu   $t8, $t8, 0x10
3:      addiu   $t8, $zero, 0x10
4:      addiu   $t9, $s1, 0x10
        sra     $t9, $t9, 3             /* row_start */

bg1_col:
        andi    $s1, $s3, 0x3f
        sll     $s1, $s1, 7
        addu    $s1, $s5, $s1           /* col_base = map + ((col & 0x3f) << 7) */
        move    $s4, $t9                /* row = row_start */
        move    $s2, $t8                /* y = y_start */
        move    $s7, $t7                /* row_cnt */
        andi    $t1, $s4, 0x1f
        andi    $t2, $s4, 0x20
        sll     $t1, $t1, 2
        sll     $t2, $t2, 8
        addu    $t0, $s1, $t1
        addu    $t0, $t0, $t2           /* ptr = col_base + ((row&31)<<2) + ((row&32)<<8) */

bg1_row:
        lw      $t5, 0($t0)
        nop
        andi    $a2, $t5, 0x3fff
        beqz    $a2, bg1_rnext
        addiu   $at, $a2, -0x20
        beqz    $at, bg1_rnext
        andi    $v0, $t5, 0xc000
        srl     $a3, $t5, 16
        srl     $v0, $v0, 9
        xor     $a3, $a3, $v0
        move    $a0, $s0
        jal     0x80010348
        move    $a1, $s2

bg1_rnext:
        addiu   $s4, $s4, 1
        addiu   $s2, $s2, 8
        addiu   $s7, $s7, -1
        beqz    $s7, bg1_cnext
        andi    $at, $s4, 0x1f
        bnez    $at, bg1_row
        addiu   $t0, $t0, 4             /* contiguous next row! */
        /* Rare 32-row wrap: recompute ptr = col_base + ((row & 0x20) << 8) */
        andi    $t2, $s4, 0x20
        sll     $t2, $t2, 8
        b       bg1_row
        addu    $t0, $s1, $t2

bg1_cnext:
        addiu   $s0, $s0, 8
        addiu   $s6, $s6, -1
        bnez    $s6, bg1_col
        addiu   $s3, $s3, 1

        j       0x8001010c
        nop

/* ================================================================ Fast BG2 outer loop
 * In-place at 0x800113c0 (limit 664 B; exits to 0x80011480).
 * Input: $k1 = map_base (loaded at 0x80011398). Uses $s5 = map_base, contiguous +4 row ptr!
 */
        .section .u_bg2loop, "ax"
fast_bg2_loop:
        move    $s5, $k1
        lui     $t0, 0x8003
        lh      $s0, -0x3bc4($t0)       /* scroll_x = 0x8002c43c */
        lh      $s1, -0x3bc2($t0)       /* scroll_y = 0x8002c43e */
        addiu   $s3, $s0, 0x50
        sra     $s3, $s3, 4             /* col_idx */
        andi    $t1, $s0, 0xf
        beqz    $t1, 1f
        addiu   $s6, $zero, 22
        subu    $s0, $zero, $t1
        addiu   $s6, $zero, 23
        b       2f
        addiu   $s0, $s0, 0x50
1:      addiu   $s0, $zero, 0x50
2:      andi    $t1, $s1, 0xf
        beqz    $t1, 3f
        addiu   $t7, $zero, 14
        subu    $t8, $zero, $t1
        addiu   $t7, $zero, 15
        b       4f
        addiu   $t8, $t8, 0x10
3:      addiu   $t8, $zero, 0x10
4:      addiu   $t9, $s1, 0x10
        sra     $t9, $t9, 4             /* row_start */

bg2_col:
        andi    $s1, $s3, 0x3f
        sll     $s1, $s1, 6
        addu    $s1, $s5, $s1           /* col_base = map + ((col & 0x3f) << 6) */
        move    $s4, $t9
        move    $s2, $t8
        move    $s7, $t7
        andi    $t1, $s4, 0xf
        andi    $t2, $s4, 0x30
        sll     $t1, $t1, 2
        sll     $t2, $t2, 8
        addu    $t0, $s1, $t1
        addu    $t0, $t0, $t2

bg2_row:
        lw      $t5, 0($t0)
        nop
        andi    $a2, $t5, 0x3fff
        beqz    $a2, bg2_rnext
        andi    $v0, $t5, 0xc000
        srl     $a3, $t5, 16
        srl     $v0, $v0, 9
        xor     $a3, $a3, $v0
        move    $a0, $s0
        jal     0x80011848
        move    $a1, $s2

bg2_rnext:
        addiu   $s4, $s4, 1
        addiu   $s2, $s2, 16
        addiu   $s7, $s7, -1
        beqz    $s7, bg2_cnext
        andi    $at, $s4, 0xf
        bnez    $at, bg2_row
        addiu   $t0, $t0, 4
        andi    $t2, $s4, 0x30
        sll     $t2, $t2, 8
        b       bg2_row
        addu    $t0, $s1, $t2

bg2_cnext:
        addiu   $s0, $s0, 16
        addiu   $s6, $s6, -1
        bnez    $s6, bg2_col
        addiu   $s3, $s3, 1

        j       0x80011480
        nop
