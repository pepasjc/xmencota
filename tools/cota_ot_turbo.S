/* Turbo inlined BG1 (8x8), BG2 (16x16), and SprOT (16x16 + H-flip) GPU OT builders for X-Men: COTA PS1.
 *
 * Linked at ADDR_TURBO = 0x8001FBC0..0x80020360 (1,952 B free cave right after Row-2 portraits).
 *
 * Key optimizations over Probe's GCC -O0 & previous per-tile jal emitters:
 *   1. ZERO per-tile jal calls (inlines tile-ID -> (u, v, tpage) + SPRT_8/SPRT_16/POLY_FT4 emission).
 *   2. Keeps prim_ptr ($s3), prev_tail ($s6), prev_cnt_hi ($t6), cur_tp ($t7), mask 0x00ffffff ($t8),
 *      and CLUT table base ($a3) live in registers across the entire pass!
 *   3. ZERO DRAM read-modify-write on prev_tail (caches prev_cnt_hi in $t6 -> links in 3 cycles!).
 *   4. In SprOT: skips Probe's 10-register stack frame (0x80012a9c) + jump table for all 16x16
 *      fighter tiles (0x0210, ~95% of all sprites), inlining both unflipped SPRT_16 AND H-flipped POLY_FT4!
 *   5. Scratchpad 0x1f800110..0x1f80013f holds loop constants (never touches $k0/$k1 or dsm RB @ 0x1f800100).
 */
        .set    noreorder
        .set    noat
        .globl  turbo_bg1_loop, turbo_bg2_loop, turbo_bg2_rs, turbo_bg3_loop, turbo_sprot, dq_idle_loop

/* Scratchpad layout (safe: cota_dsm uses 0x1f800100..0x1f800107 & 0x1f8001e0..0x1f8001e4; stack >= 0x1f800400) */
#define SP_BASE     0x1f80
#define SP_RSTART   0x0110
#define SP_YSTART   0x0114
#define SP_RCNT     0x0118
#define SP_TBOFF    0x011c
#define SP_COLIDX   0x0120
#define SP_COLCNT   0x0124
#define SP_LIMIT    0x0128
#define SP_EMITTED  0x012c
#define SP_RS_MAP   0x0130
#define SP_RS_TBL   0x0134
#define SP_RS_SX    0x0138
#define SP_RS_Y     0x013c
#define SP_RS_Y0HI  0x0140
#define SP_RS_Y2HI  0x0144
#define SP_RS_TPW   0x0148
#define SP_BG3_META 0x014c
#define SP_BG3_MPTR 0x0150
#define SP_BG3_ATTR 0x0154
#define SP_BG3_Q    0x0158

/* COTA OT globals (relative to 0x800d0000):
 *   0x800caa40 = -0x55c0 : prim_ptr
 *   0x800caa14 = -0x55ec : prev_tail
 *   0x800caa20 = -0x55e0 : OT_NONZERO
 *   0x800ca96c = -0x5694 : cur_tpage_idx
 *   0x800ca968 = -0x5698 : cur_tpage_word
 *   0x800ca95c = -0x56a4 : bg1_tile_base
 *   0x800ca960 = -0x56a0 : bg2_tile_base
 */

        .section .t_bg1, "ax"

/* Helper macro: load OT state into $s3 (prim_ptr), $s6 (prev_tail), $t6 (prev_cnt_hi), $t7 (cur_tp), $t8 (0x00ffffff) */
.macro OT_ENTER limit_val
        lui     $at, 0x800d
        lw      $s3, -0x55c0($at)       /* prim_ptr */
        lw      $s6, -0x55ec($at)       /* prev_tail */
        lw      $t7, -0x5694($at)       /* cur_tpage_idx */
        lui     $t8, 0x00ff
        ori     $t8, $t8, 0xffff        /* 0x00ffffff */
        lw      $t6, 0($s6)             /* read prev_tail tag word ONCE */
        lui     $v0, 0x1f80
        sw      $s3, SP_EMITTED($v0)    /* save initial prim_ptr (no per-tile store needed!) */
        lw      $v1, 0x0160($v0)        /* dynamic SP_OT_LIMIT (OT_A=0x800dc6c0 / OT_B=0x8059fc00) */
        lui     $at, 0xff00
        sw      $v1, SP_LIMIT($v0)
        and     $t6, $t6, $at           /* prev_cnt_hi = tag & 0xff000000 */
.endm

/* Helper macro: flush OT state back to globals and terminate prev_tail with 0x00ffffff */
.macro OT_LEAVE
        or      $at, $t6, $t8
        sw      $at, 0($s6)             /* terminate last emitted packet */
        lui     $at, 0x800d
        sw      $s3, -0x55c0($at)       /* prim_ptr */
        sw      $s6, -0x55ec($at)       /* prev_tail */
        sw      $t7, -0x5694($at)       /* cur_tpage_idx */
        lui     $v0, 0x1f80
        lw      $v1, SP_EMITTED($v0)
        nop
        beq     $s3, $v1, 98f
        nop
        sw      $s6, -0x55e0($at)       /* OT_NONZERO = prev_tail */
98:
.endm

/* ================================================================ 1. TURBO BG1 (8x8)
 * Hooked at 0x80010044 (exits via j 0x8001010c).
 * Input: $s5 = map_base (loaded at 0x80010030). */
turbo_bg1_loop:
        /* Branchless scroll & grid counts into scratchpad */
        lui     $t0, 0x8003
        lh      $s0, -0x3bc8($t0)       /* scroll_x */
        lh      $s1, -0x3bc6($t0)       /* scroll_y */
        lui     $a2, SP_BASE
        addiu   $t2, $s0, 0x50
        sra     $t2, $t2, 3             /* col_idx */
        sw      $t2, SP_COLIDX($a2)
        andi    $t1, $s0, 7
        sltu    $t3, $zero, $t1
        addiu   $t3, $t3, 44
        subu    $s0, $zero, $t1
        addiu   $s0, $s0, 0x50
        sw      $t3, SP_COLCNT($a2)
        andi    $t1, $s1, 7
        sltu    $t3, $zero, $t1
        addiu   $t3, $t3, 28
        subu    $t4, $zero, $t1
        addiu   $t4, $t4, 0x10
        sw      $t3, SP_RCNT($a2)
        sw      $t4, SP_YSTART($a2)
        addiu   $t2, $s1, 0x10
        sra     $t2, $t2, 3
        sw      $t2, SP_RSTART($a2)

        /* Precompute bg1_off = (bg1_base == -1) ? -1 : (bg1_base + 0xba00) */
        lui     $at, 0x800d
        lw      $v0, -0x56a4($at)       /* bg1_tile_base */
        addiu   $v1, $zero, -1
        beq     $v0, $v1, 5f
        ori     $at, $zero, 0xba00
        addu    $v1, $v0, $at
5:      sw      $v1, SP_TBOFF($a2)

        OT_ENTER 0x800dc6f0
        lui     $a3, 0x800b
        ori     $a3, $a3, 0x5c58        /* BG1 CLUT table 0x800b5c58 */
        lui     $t9, 0x7500             /* SPRT_8 raw cmd */

bg1_col:
        lw      $t2, SP_COLIDX($a2)
        lw      $s4, SP_RSTART($a2)
        lw      $s2, SP_YSTART($a2)
        lw      $s7, SP_RCNT($a2)
        andi    $s1, $t2, 0x3f
        sll     $s1, $s1, 7
        addu    $s1, $s5, $s1           /* col_base */
        andi    $t1, $s4, 0x1f
        andi    $t2, $s4, 0x20
        sll     $t1, $t1, 2
        sll     $t2, $t2, 8
        addu    $t0, $s1, $t1
        addu    $t0, $t0, $t2           /* map_ptr */

bg1_row:
        lw      $t5, 0($t0)
        addiu   $s4, $s4, 1             /* fills lw $t5 load delay! */
        andi    $at, $t5, 0x3fdf        /* catches BOTH tid==0 AND tid==0x20 in 1 insn! */
        beqz    $at, bg1_rnext
        andi    $v0, $t5, 0x3fff
        sltiu   $at, $v0, 128
        bnez    $at, bg1_lo128
        sll     $v0, $v0, 2
        lw      $v1, SP_TBOFF($a2)
        srl     $at, $t5, 14            /* fills load delay for $v1 */
        bltz    $v1, bg1_rnext
        addu    $v0, $v0, $v1
        b       bg1_gotcode
        srl     $v1, $t5, 21
bg1_lo128:
        ori     $v1, $zero, 0xec00
        addu    $v0, $v0, $v1
        srl     $at, $t5, 14
        srl     $v1, $t5, 21

bg1_gotcode:
        /* Check flip bits: ((t5 >> 21) ^ (t5 >> 14)) & 3 */
        xor     $v1, $v1, $at
        andi    $v1, $v1, 3
        bnez    $v1, bg1_flip_slow
        srl     $t2, $v0, 12            /* $t2 = tp_idx */

        /* Limit check */
        lw      $at, SP_LIMIT($a2)
        andi    $t2, $t2, 0xff
        sltu    $at, $s3, $at
        beqz    $at, bg1_rnext
        sll     $v1, $t2, 2

        /* TPAGE check */
        beq     $t2, $t7, bg1_tp_ok
        andi    $t1, $v0, 4             /* precompute u lo bit in delay slot! */
        /* Emit 8-byte DR_TPAGE inline! */
        lui     $at, 0x800e
        addu    $at, $at, $v1
        lw      $v1, -0x18b8($at)       /* tpage_word = 0x800de748[tp] */
        and     $at, $s3, $t8
        or      $at, $at, $t6
        sw      $at, 0($s6)             /* link prev_tail -> DR_TPAGE */
        lui     $at, 0x800d
        sw      $v1, -0x5698($at)       /* keep cur_tpage_word in sync */
        move    $s6, $s3
        lui     $t6, 0x0100             /* prev_cnt_hi = 0x01000000 */
        lui     $at, 0xe100
        or      $v1, $v1, $at
        sw      $v1, 4($s3)
        move    $t7, $t2
        addiu   $s3, $s3, 8

bg1_tp_ok:
        /* Unpack u, v, clut, xy and emit 16-byte SPRT_8! ($t1 = $v0 & 4 already!) */
        andi    $at, $v0, 0xf00
        sll     $t1, $t1, 1
        srl     $at, $at, 4
        or      $t1, $t1, $at           /* u */
        andi    $t3, $v0, 0xf8          /* v */
        srl     $v1, $t5, 15
        andi    $v1, $v1, 0x3e          /* pal * 2 */
        addu    $at, $a3, $v1
        lhu     $v1, 0($at)             /* clut */
        and     $at, $s3, $t8
        or      $at, $at, $t6
        sw      $at, 0($s6)             /* link prev_tail -> SPRT_8 */
        move    $s6, $s3
        lui     $t6, 0x0300             /* prev_cnt_hi = 0x03000000 */
        sw      $t9, 4($s3)             /* 0x75000000 */
        sll     $at, $s2, 16
        or      $at, $at, $s0
        sw      $at, 8($s3)             /* xy ($s0 always in 0x49..0x1b8) */
        sll     $v1, $v1, 16
        sll     $t3, $t3, 8
        or      $v1, $v1, $t3
        or      $v1, $v1, $t1
        sw      $v1, 12($s3)            /* clut|v|u */
        addiu   $s3, $s3, 16

bg1_rnext:
        addiu   $s2, $s2, 8
        addiu   $s7, $s7, -1
        beqz    $s7, bg1_cnext
        andi    $at, $s4, 0x1f
        bnez    $at, bg1_row
        addiu   $t0, $t0, 4
        andi    $t2, $s4, 0x20
        sll     $t2, $t2, 8
        b       bg1_row
        addu    $t0, $s1, $t2

bg1_cnext:
        lw      $t2, SP_COLIDX($a2)
        lw      $t3, SP_COLCNT($a2)
        addiu   $s0, $s0, 8
        addiu   $t2, $t2, 1
        addiu   $t3, $t3, -1
        sw      $t2, SP_COLIDX($a2)
        bnez    $t3, bg1_col
        sw      $t3, SP_COLCNT($a2)

        OT_LEAVE
        j       0x8001010c
        nop

bg1_flip_slow:
        /* Inline 40-byte POLY_FT4 for flipped 8x8 BG1 tiles (flip = 1, 2, 3) — branchless UV math! */
        lw      $at, SP_LIMIT($a2)
        andi    $t2, $t2, 0xff          /* tp_idx */
        sltu    $at, $s3, $at
        beqz    $at, bg1_rnext
        lui     $at, 0x800d
        beq     $t2, $t7, 1f
        lw      $t4, -0x5698($at)       /* cached cur_tpage_word */
        sll     $t3, $t2, 2
        lui     $t4, 0x800e
        addu    $t4, $t4, $t3
        lw      $t4, -0x18b8($t4)       /* 0x800de748[tp_idx] */
        move    $t7, $t2
        sw      $t4, -0x5698($at)
1:      and     $at, $s3, $t8
        or      $at, $at, $t6
        sw      $at, 0($s6)
        move    $s6, $s3
        lui     $t6, 0x0900
        lui     $at, 0x2d00
        sw      $at, 4($s3)             /* POLY_FT4 raw cmd */
        addiu   $a1, $s0, 8             /* x1 ($s0 always in 0x49..0x1b8) */
        sll     $t1, $s2, 16            /* y0 << 16 */
        addiu   $t3, $s2, 8
        sll     $t3, $t3, 16            /* y1 << 16 */
        or      $at, $t1, $s0
        sw      $at,  8($s3)
        or      $at, $t1, $a1
        sw      $at, 16($s3)
        or      $at, $t3, $s0
        sw      $at, 24($s3)
        or      $at, $t3, $a1
        sw      $at, 32($s3)
        andi    $a0, $v0, 4
        andi    $at, $v0, 0xf00
        sll     $a0, $a0, 1
        srl     $at, $at, 4
        or      $a0, $a0, $at           /* u (0..248) */
        andi    $t3, $v0, 0xf8          /* v (0..248) */
        srl     $t1, $t5, 15
        andi    $t1, $t1, 0x3e          /* pal * 2 */
        addu    $at, $a3, $t1
        lhu     $t1, 0($at)             /* clut */
        sll     $t4, $t4, 16            /* tpage << 16 (fills lhu $t1 load delay) */
        sll     $t1, $t1, 16            /* clut << 16 */
        /* H-flip ($v1 & 1): u_l=u+7, u_r=u-(u>0) | unflipped: u_l=u, u_r=u+8-(u==248) */
        andi    $at, $v1, 1
        beqz    $at, 2f
        sltu    $at, $zero, $a0
        subu    $a1, $a0, $at
        b       3f
        addiu   $a0, $a0, 7
2:      addiu   $at, $a0, -248
        sltiu   $at, $at, 1
        addiu   $a1, $a0, 8
        subu    $a1, $a1, $at
3:      /* V-flip ($v1 & 2): v_t=v+7, v_b=v-(v>0) | unflipped: v_t=v, v_b=v+8-(v==248) */
        andi    $at, $v1, 2
        beqz    $at, 4f
        sltu    $at, $zero, $t3
        subu    $v0, $t3, $at
        b       5f
        addiu   $t3, $t3, 7
4:      addiu   $at, $t3, -248
        sltiu   $at, $at, 1
        addiu   $v0, $t3, 8
        subu    $v0, $v0, $at
5:      sll     $t3, $t3, 8
        sll     $v0, $v0, 8
        or      $at, $t1, $t3
        or      $at, $at, $a0
        sw      $at, 12($s3)            /* clut | v_t | u_l */
        or      $at, $t4, $t3
        or      $at, $at, $a1
        sw      $at, 20($s3)            /* tpage | v_t | u_r */
        or      $at, $v0, $a0
        sw      $at, 28($s3)            /* v_b | u_l */
        or      $at, $v0, $a1
        sw      $at, 36($s3)            /* v_b | u_r */
        b       bg1_rnext
        addiu   $s3, $s3, 40


/* ================================================================ 2. TURBO BG2 (16x16)
 * Hooked at 0x800113C0 (exits via j 0x80011480).
 * Input: $k1 = map_base (loaded at 0x80011398). */
        .section .t_bg2, "ax"
turbo_bg2_loop:
        move    $s5, $k1
        lui     $at, 0x800d
        lw      $v0, -0x56a0($at)       /* bg2_tile_base */
        addiu   $v1, $zero, -1
        bne     $v0, $v1, 1f
        lui     $a2, SP_BASE
        j       0x80011480
        nop
1:      ori     $at, $zero, 0xbb10      /* (-15 << 4) + 0xbc00 = 0xbb10 */
        addu    $v0, $v0, $at
        sw      $v0, SP_TBOFF($a2)

        lui     $t0, 0x8003
        lh      $s0, -0x3bc4($t0)       /* scroll_x */
        lh      $s1, -0x3bc2($t0)       /* scroll_y */
        addiu   $t2, $s0, 0x50
        sra     $t2, $t2, 4
        sw      $t2, SP_COLIDX($a2)
        andi    $t1, $s0, 0xf
        subu    $s0, $zero, $t1
        addiu   $s0, $s0, 0x50
        sltu    $t3, $zero, $t1
        addiu   $t3, $t3, 22
        sw      $t3, SP_COLCNT($a2)
        andi    $t1, $s1, 0xf
        subu    $t4, $zero, $t1
        addiu   $t4, $t4, 0x10
        sltu    $t3, $zero, $t1
        addiu   $t3, $t3, 14
        sw      $t3, SP_RCNT($a2)
        sw      $t4, SP_YSTART($a2)
        addiu   $t2, $s1, 0x10
        sra     $t2, $t2, 4
        sw      $t2, SP_RSTART($a2)

        OT_ENTER 0x800dc6d0
        lui     $a3, 0x800b
        ori     $a3, $a3, 0x5c98        /* BG2 CLUT table 0x800b5c98 */
        lui     $t9, 0x7d00             /* SPRT_16 raw cmd */

bg2_col:
        lw      $t2, SP_COLIDX($a2)
        lw      $s4, SP_RSTART($a2)
        lw      $s2, SP_YSTART($a2)
        lw      $s7, SP_RCNT($a2)
        andi    $s1, $t2, 0x3f
        sll     $s1, $s1, 6
        addu    $s1, $s5, $s1
        andi    $t1, $s4, 0xf
        andi    $t2, $s4, 0x30
        sll     $t1, $t1, 2
        sll     $t2, $t2, 8
        addu    $t0, $s1, $t1
        addu    $t0, $t0, $t2

bg2_row:
        lw      $t5, 0($t0)
        nop
        andi    $v0, $t5, 0x3fff
        beqz    $v0, bg2_rnext
        srl     $v1, $t5, 21
        srl     $at, $t5, 14
        xor     $v1, $v1, $at
        andi    $v1, $v1, 3
        bnez    $v1, bg2_flip_slow
        lw      $v1, SP_TBOFF($a2)
        sll     $v0, $v0, 4
        addu    $v0, $v0, $v1           /* code = (id << 4) + bg2_off */
        lw      $at, SP_LIMIT($a2)
        srl     $t2, $v0, 12
        sltu    $at, $s3, $at
        beqz    $at, bg2_rnext
        andi    $t2, $t2, 0xff          /* tp_idx */

        beq     $t2, $t7, bg2_tp_ok
        andi    $t1, $v0, 0xf00
        sll     $v1, $t2, 2
        lui     $at, 0x800e
        addu    $at, $at, $v1
        lw      $v1, -0x18b8($at)
        and     $at, $s3, $t8
        or      $at, $at, $t6
        sw      $at, 0($s6)
        lui     $at, 0x800d
        sw      $v1, -0x5698($at)       /* keep cur_tpage_word in sync */
        move    $s6, $s3
        lui     $t6, 0x0100
        lui     $at, 0xe100
        or      $v1, $v1, $at
        sw      $v1, 4($s3)
        move    $t7, $t2
        addiu   $s3, $s3, 8

bg2_tp_ok:
        srl     $t1, $t1, 4             /* u */
        andi    $t3, $v0, 0xf0          /* v */
        srl     $v1, $t5, 15
        andi    $v1, $v1, 0x3e          /* pal * 2 */
        addu    $at, $a3, $v1
        lhu     $v1, 0($at)             /* clut */
        and     $at, $s3, $t8
        or      $at, $at, $t6
        sw      $at, 0($s6)
        move    $s6, $s3
        lui     $t6, 0x0300
        sw      $t9, 4($s3)             /* 0x7d000000 */
        sll     $at, $s2, 16
        or      $at, $at, $s0
        sw      $at, 8($s3)             /* xy ($s0 always in 0x49..0x1b8) */
        sll     $v1, $v1, 16
        sll     $t3, $t3, 8
        or      $v1, $v1, $t3
        or      $v1, $v1, $t1
        sw      $v1, 12($s3)            /* clut|v|u */
        addiu   $s3, $s3, 16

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
        lw      $t2, SP_COLIDX($a2)
        lw      $t3, SP_COLCNT($a2)
        addiu   $s0, $s0, 16
        addiu   $t2, $t2, 1
        addiu   $t3, $t3, -1
        sw      $t2, SP_COLIDX($a2)
        bnez    $t3, bg2_col
        sw      $t3, SP_COLCNT($a2)

        OT_LEAVE
        j       0x80011480
        nop

bg2_flip_slow:
        or      $at, $t6, $t8
        sw      $at, 0($s6)
        lui     $at, 0x800d
        sw      $s3, -0x55c0($at)
        sw      $s6, -0x55ec($at)
        sw      $t7, -0x5694($at)
        andi    $a2, $t5, 0x3fff
        andi    $v0, $t5, 0xc000
        srl     $a3, $t5, 16
        srl     $v0, $v0, 9
        xor     $a3, $a3, $v0
        move    $a0, $s0
        jal     0x80011848
        move    $a1, $s2
        lui     $at, 0x800d
        lw      $s3, -0x55c0($at)
        lw      $s6, -0x55ec($at)
        lw      $t7, -0x5694($at)
        lui     $a2, SP_BASE
        lw      $t6, 0($s6)
        lui     $a3, 0x800b
        ori     $a3, $a3, 0x5c98
        lui     $at, 0xff00
        b       bg2_rnext
        and     $t6, $t6, $at


/* ================================================================ 2B. TURBO BG2 ROWSCROLL + FLOOR SHEAR
 * Hooked at 0x800113C8 (exits via j 0x80011480).
 * Input: $k1 = map_base (loaded at 0x80011398).
 * Inlines BOTH flat rowscroll rows (24x SPRT_16) AND perspective-sheared floor rows (27x POLY_FT4, all 4 flips)!
 * Saves ~1.2-1.3 ms/frame on Danger Room, Savage Land, and all rowscroll stages! */
        .section .t_main, "ax"
turbo_bg2_rs:
        lui     $a2, SP_BASE
        sw      $k1, SP_RS_MAP($a2)
        lui     $at, 0x800d
        lw      $v0, -0x56a0($at)       /* bg2_tile_base */
        addiu   $v1, $zero, -1
        bne     $v0, $v1, 1f
        lw      $t0, -0x5698($at)       /* cur_tpage_word */
        j       0x80011480
        nop
1:      ori     $at, $zero, 0xbb10      /* (-15 << 4) + 0xbc00 */
        addu    $v0, $v0, $at
        sw      $v0, SP_TBOFF($a2)
        sw      $t0, SP_RS_TPW($a2)

        /* Scroll parameters (matches 0x80011658..0x800116b4) */
        lui     $t0, 0x8003
        lh      $v0, -0x3bc4($t0)       /* scroll_x */
        lh      $s1, -0x3bc2($t0)       /* scroll_y */
        lh      $v1, -0x3bbc($t0)       /* rowscroll_y */
        lw      $t1, -0x3bcc($t0)       /* rs_tbl_base */
        addiu   $v0, $v0, 80            /* sx = scroll_x + 80 */
        addiu   $s1, $s1, 16            /* sy = scroll_y + 16 */
        addiu   $v1, $v1, 16            /* rs_y = rowscroll_y + 16 */
        sw      $v0, SP_RS_SX($a2)
        sw      $t1, SP_RS_TBL($a2)
        andi    $s2, $s1, 0xf           /* sy_frac */
        beqz    $s2, 2f
        addiu   $t2, $zero, 14
        addiu   $t2, $zero, 15
        subu    $v1, $v1, $s2
2:      sll     $v1, $v1, 1             /* rs_y <<= 1 */
        sw      $v1, SP_RS_Y($a2)
        sw      $t2, SP_RCNT($a2)
        sra     $t3, $s1, 4             /* row_idx = sy >> 4 */
        sw      $t3, SP_RSTART($a2)
        subu    $s2, $zero, $s2
        addiu   $s2, $s2, 16            /* $s2 = y_pix */

        OT_ENTER 0x800dc6d0
        lui     $a3, 0x800b
        ori     $a3, $a3, 0x5c98        /* BG2 CLUT table 0x800b5c98 */
        lui     $a2, SP_BASE

bg2rs_row:
        lw      $t1, SP_RS_Y($a2)
        lw      $t2, SP_RS_TBL($a2)
        lw      $t3, SP_RS_SX($a2)
        andi    $t1, $t1, 0x7ff
        addu    $t0, $t1, $t2           /* rs_ptr = rs_tbl + (rs_y & 0x7ff) */
        lh      $s4, 0($t0)             /* top rowscroll */
        lh      $t1, 30($t0)            /* bottom rowscroll (15 lines down) */
        lw      $v0, SP_RSTART($a2)     /* row_idx (fills load delay for $t1!) */
        addu    $s4, $s4, $t3           /* s4 = top + sx */
        addu    $t1, $t1, $t3           /* t1 = bot + sx */

        /* Compute row_map_base ONCE per row -> $s1! */
        lw      $s1, SP_RS_MAP($a2)
        andi    $v1, $v0, 0xf
        andi    $t2, $v0, 0x30
        sll     $v1, $v1, 2
        sll     $t2, $t2, 8
        addu    $s1, $s1, $v1
        addu    $s1, $s1, $t2           /* $s1 = map_base + row_off */

        /* Decide flat vs sheared (matches 0x800116d0 + 0x80011768..0x800117b4) */
        bne     $s4, $t1, bg2rs_chk_shear
        andi    $s0, $s4, 0xf           /* s5_frac = s4 & 0xf */

bg2rs_flat:
        sra     $s4, $s4, 4             /* col_idx */
        subu    $s0, $zero, $s0
        addiu   $s0, $s0, 80            /* x_pix = 80 - frac */
        addiu   $s7, $zero, 24          /* 24 tiles */
        lui     $t9, 0x7d00             /* SPRT_16 raw cmd */
        andi    $t2, $s4, 0x3f
        sll     $t2, $t2, 6
        addu    $t0, $s1, $t2           /* map_ptr */

bg2rs_fcol:
        lw      $t5, 0($t0)
        nop
        andi    $v0, $t5, 0x3fff
        beqz    $v0, bg2rs_fnext
        srl     $v1, $t5, 21
        srl     $at, $t5, 14
        xor     $v1, $v1, $at
        andi    $v1, $v1, 3
        bnez    $v1, bg2rs_fflip
        lw      $v1, SP_TBOFF($a2)
        sll     $v0, $v0, 4
        addu    $v0, $v0, $v1
        lw      $at, SP_LIMIT($a2)
        srl     $t2, $v0, 12
        sltu    $at, $s3, $at
        beqz    $at, bg2rs_fnext
        andi    $t2, $t2, 0xff          /* tp_idx */

        beq     $t2, $t7, bg2rs_ftp_ok
        nop
        sll     $v1, $t2, 2
        lui     $at, 0x800e
        addu    $at, $at, $v1
        lw      $v1, -0x18b8($at)
        and     $at, $s3, $t8
        or      $at, $at, $t6
        sw      $at, 0($s6)
        lui     $at, 0x800d
        sw      $v1, -0x5698($at)
        sw      $v1, SP_RS_TPW($a2)
        move    $s6, $s3
        lui     $t6, 0x0100
        lui     $at, 0xe100
        or      $v1, $v1, $at
        sw      $v1, 4($s3)
        move    $t7, $t2
        addiu   $s3, $s3, 8

bg2rs_ftp_ok:
        andi    $t1, $v0, 0xf00
        srl     $t1, $t1, 4             /* u */
        andi    $t3, $v0, 0xf0          /* v */
        srl     $v1, $t5, 15
        andi    $v1, $v1, 0x3e
        addu    $at, $a3, $v1
        lhu     $v1, 0($at)             /* clut */
        and     $at, $s3, $t8
        or      $at, $at, $t6
        sw      $at, 0($s6)
        move    $s6, $s3
        lui     $t6, 0x0300
        sw      $t9, 4($s3)             /* 0x7d000000 */
        sll     $at, $s2, 16
        or      $at, $at, $s0
        sw      $at, 8($s3)             /* xy ($s0 always in 0x49..0x1b8) */
        sll     $v1, $v1, 16
        sll     $t3, $t3, 8
        or      $v1, $v1, $t3
        or      $v1, $v1, $t1
        sw      $v1, 12($s3)            /* clut|v|u */
        addiu   $s3, $s3, 16

bg2rs_fnext:
        addiu   $s4, $s4, 1
        addiu   $s7, $s7, -1
        beqz    $s7, bg2rs_rnext
        addiu   $s0, $s0, 16
        andi    $at, $s4, 0x3f
        bnez    $at, bg2rs_fcol
        addiu   $t0, $t0, 64
        b       bg2rs_fcol
        move    $t0, $s1

bg2rs_fflip:
        or      $at, $t6, $t8
        sw      $at, 0($s6)
        lui     $at, 0x800d
        sw      $s3, -0x55c0($at)
        sw      $s6, -0x55ec($at)
        sw      $t7, -0x5694($at)
        andi    $a2, $t5, 0x3fff
        andi    $v0, $t5, 0xc000
        srl     $a3, $t5, 16
        srl     $v0, $v0, 9
        xor     $a3, $a3, $v0
        move    $a0, $s0
        jal     0x80011848
        move    $a1, $s2
        lui     $at, 0x800d
        lw      $s3, -0x55c0($at)
        lw      $s6, -0x55ec($at)
        lw      $t7, -0x5694($at)
        lw      $v1, -0x5698($at)
        lui     $a2, SP_BASE
        lw      $t6, 0($s6)
        sw      $v1, SP_RS_TPW($a2)
        lui     $a3, 0x800b
        ori     $a3, $a3, 0x5c98
        lui     $at, 0xff00
        b       bg2rs_fnext
        and     $t6, $t6, $at

bg2rs_chk_shear:
        subu    $s5, $s4, $t1           /* $s5 = shear = s4 - t1 */
        slti    $at, $s5, 65
        beqz    $at, bg2rs_flat         /* shear > 64 -> flat */
        slti    $at, $s5, -64
        bnez    $at, bg2rs_flat         /* shear < -64 -> flat */
        lw      $v0, SP_RCNT($a2)
        addiu   $at, $zero, 1
        bne     $v0, $at, bg2rs_shear
        addiu   $v1, $zero, 239
        subu    $v1, $v1, $s2
        sll     $v1, $v1, 1
        addu    $v1, $v1, $t0
        lh      $v1, 0($v1)
        nop
        addu    $v1, $v1, $t3
        beq     $v1, $s4, bg2rs_flat
        nop

bg2rs_shear:
        /* Sheared perspective floor row: 27x POLY_FT4 (replaces 0x800117b4 + 0x80011d44!) */
        addiu   $s4, $s4, -32
        sra     $s4, $s4, 4             /* col_idx */
        subu    $s0, $zero, $s0
        addiu   $s0, $s0, 48            /* x_pix = 48 - frac */
        addiu   $s7, $zero, 27          /* 27 tiles */
        lui     $t9, 0x2d00             /* POLY_FT4 raw cmd */
        sll     $v0, $s2, 16
        sw      $v0, SP_RS_Y0HI($a2)    /* y0 << 16 */
        addiu   $v1, $s2, 16
        sll     $v1, $v1, 16
        sw      $v1, SP_RS_Y2HI($a2)    /* (y0 + 16) << 16 */
        andi    $t2, $s4, 0x3f
        sll     $t2, $t2, 6
        addu    $t0, $s1, $t2           /* map_ptr */

bg2rs_scol:
        lw      $t5, 0($t0)
        nop
        andi    $v0, $t5, 0x3fff
        beqz    $v0, bg2rs_snext
        srl     $v1, $t5, 21
        srl     $at, $t5, 14
        xor     $v1, $v1, $at
        andi    $a1, $v1, 3             /* flip (0..3) */
        lw      $v1, SP_TBOFF($a2)
        sll     $v0, $v0, 4
        addu    $v0, $v0, $v1           /* code */
        lw      $at, SP_LIMIT($a2)
        srl     $t2, $v0, 12
        sltu    $at, $s3, $at
        beqz    $at, bg2rs_snext
        andi    $t2, $t2, 0xff          /* tp_idx */

        /* TPAGE lookup (POLY_FT4 sets tpage in packet, no DR_TPAGE needed) */
        beq     $t2, $t7, bg2rs_stp_ok
        lw      $t4, SP_RS_TPW($a2)     /* cached tpage_word */
        sll     $v1, $t2, 2
        lui     $at, 0x800e
        addu    $at, $at, $v1
        lw      $t4, -0x18b8($at)
        lui     $at, 0x800d
        sw      $t4, -0x5698($at)
        sw      $t4, SP_RS_TPW($a2)
        move    $t7, $t2

bg2rs_stp_ok:
        andi    $t1, $v0, 0xf00
        srl     $t1, $t1, 4             /* u */
        andi    $t3, $v0, 0xf0          /* v */
        srl     $v1, $t5, 15
        andi    $v1, $v1, 0x3e
        addu    $at, $a3, $v1
        lhu     $v1, 0($at)             /* clut */
        /* Link prev_tail -> POLY_FT4 (40 bytes, cnt=9) */
        and     $at, $s3, $t8
        or      $at, $at, $t6
        sw      $at, 0($s6)
        move    $s6, $s3
        lui     $t6, 0x0900
        sw      $t9, 4($s3)             /* 0x2d000000 */
        /* Sheared vertices: top (x, x+16) @ y0; bottom (x+shear, x+shear+16) @ y0+16 */
        lw      $a0, SP_RS_Y0HI($a2)
        andi    $v0, $s0, 0xffff        /* x0 */
        or      $at, $a0, $v0
        sw      $at, 8($s3)
        addiu   $v0, $s0, 16
        andi    $v0, $v0, 0xffff        /* x1 */
        or      $at, $a0, $v0
        sw      $at, 16($s3)
        lw      $a0, SP_RS_Y2HI($a2)
        addu    $v0, $s0, $s5           /* x2 = x + shear */
        andi    $at, $v0, 0xffff
        or      $at, $a0, $at
        sw      $at, 24($s3)
        addiu   $v0, $v0, 16
        andi    $v0, $v0, 0xffff        /* x3 = x + shear + 16 */
        or      $at, $a0, $v0
        sw      $at, 32($s3)
        /* UVs for all 4 flips (bit-exact to 0x80011d44!) */
        sltiu   $at, $a1, 2
        beqz    $at, 65f                /* flip 2 or 3 (V-flip / HV-flip) */
        addiu   $a0, $t1, 15            /* u_r = u + 15 */
        beqz    $a1, 61f
        addiu   $v0, $t3, 16            /* v + 16 */
        /* flip 1 (H-flip): swap u_l ($t1) and u_r ($a0) */
        move    $at, $t1
        move    $t1, $a0
        move    $a0, $at
61:     andi    $at, $v0, 0xf0
        bnez    $at, 62f
        sll     $v1, $v1, 16            /* clut << 16 */
        b       62f
        ori     $v0, $zero, 0xff
65:     /* flip 2 (V-flip) or flip 3 (HV-flip) */
        addiu   $v0, $t3, -1
        andi    $v0, $v0, 0xff          /* v_b = (v - 1) & 0xff */
        addiu   $t3, $t3, 15            /* v_t = v + 15 */
        andi    $at, $a1, 1
        bnez    $at, 66f
        sll     $v1, $v1, 16            /* clut << 16 */
        /* flip 2: u_l = u, u_r = ((u+16)&0xf0) ? u+16 : 255 */
        addiu   $a0, $t1, 16
        andi    $at, $a0, 0xf0
        bnez    $at, 62f
        nop
        b       62f
        ori     $a0, $zero, 0xff
66:     /* flip 3: u_l = u + 15, u_r = u */
        move    $at, $t1
        move    $t1, $a0
        move    $a0, $at
62:     sll     $t3, $t3, 8             /* v_t << 8 */
        sll     $v0, $v0, 8             /* v_b << 8 */
        sll     $t4, $t4, 16            /* tpage << 16 */
        or      $at, $v1, $t3
        or      $at, $at, $t1
        sw      $at, 12($s3)            /* clut | v_t | u_l */
        or      $at, $t4, $t3
        or      $at, $at, $a0
        sw      $at, 20($s3)            /* tpage | v_t | u_r */
        or      $at, $v0, $t1
        sw      $at, 28($s3)            /* v_b | u_l */
        or      $at, $v0, $a0
        sw      $at, 36($s3)            /* v_b | u_r */
        addiu   $s3, $s3, 40

bg2rs_snext:
        addiu   $s4, $s4, 1
        addiu   $s7, $s7, -1
        beqz    $s7, bg2rs_rnext
        addiu   $s0, $s0, 16
        andi    $at, $s4, 0x3f
        bnez    $at, bg2rs_scol
        addiu   $t0, $t0, 64
        b       bg2rs_scol
        move    $t0, $s1

bg2rs_rnext:
        lw      $v0, SP_RS_Y($a2)
        lw      $v1, SP_RSTART($a2)
        lw      $t1, SP_RCNT($a2)
        addiu   $s2, $s2, 16
        addiu   $v0, $v0, 32
        addiu   $v1, $v1, 1
        addiu   $t1, $t1, -1
        sw      $v0, SP_RS_Y($a2)
        sw      $v1, SP_RSTART($a2)
        bnez    $t1, bg2rs_row
        sw      $t1, SP_RCNT($a2)

        OT_LEAVE
        j       0x80011480
        nop


/* ================================================================ 2C. TURBO BG3 (32x32 -> 4x 16x16)
 * Placed IN-PLACE at 0x800109B0..0x80010E78 (1,224 B free, keeps 0x800109A0 epilogue intact!).
 * Hooked at 0x800108F8 (exits via j 0x800109A0).
 * Input: $k1 = map_base, 24($sp) = meta_tbl (0x80010860[stage] - 8). */
        .section .t_bg3, "ax"
turbo_bg3_loop:
        move    $s5, $k1
        lui     $at, 0x800d
        lw      $v0, -0x56a0($at)       /* bg2_tile_base (shared with BG3) */
        addiu   $v1, $zero, -1
        bne     $v0, $v1, 1f
        lui     $a2, SP_BASE
        j       0x800109a0
        nop
1:      ori     $at, $zero, 0xbb10      /* (-15 << 4) + 0xbc00 */
        addu    $v0, $v0, $at
        sw      $v0, SP_TBOFF($a2)
        lw      $v1, 24($sp)            /* meta_tbl */
        nop
        sw      $v1, SP_BG3_META($a2)

        lui     $t0, 0x8003
        lh      $s0, -0x3bc0($t0)       /* scroll_x */
        lh      $s1, -0x3bbe($t0)       /* scroll_y */
        addiu   $s0, $s0, 80
        addiu   $s1, $s1, 16
        sra     $t2, $s0, 5             /* col_idx */
        sw      $t2, SP_COLIDX($a2)
        andi    $t1, $s0, 0x1f
        subu    $s0, $zero, $t1
        addiu   $s0, $s0, 80            /* x_start */
        sltu    $t3, $zero, $t1
        addiu   $t3, $t3, 11            /* col_cnt = 11 or 12 */
        sw      $t3, SP_COLCNT($a2)
        andi    $t1, $s1, 0x1f
        subu    $t4, $zero, $t1
        addiu   $t4, $t4, 16            /* y_start */
        sltu    $t3, $zero, $t1
        addiu   $t3, $t3, 7             /* row_cnt = 7 or 8 */
        sw      $t3, SP_RCNT($a2)
        sw      $t4, SP_YSTART($a2)
        sra     $t2, $s1, 5             /* row_start */
        sw      $t2, SP_RSTART($a2)

        OT_ENTER 0x800dc6d0
        lui     $a3, 0x800b
        ori     $a3, $a3, 0x5cd8        /* BG3 CLUT table 0x800b5cd8 */
        lui     $t9, 0x7d00             /* SPRT_16 raw cmd */

bg3_col:
        lw      $t2, SP_COLIDX($a2)
        lw      $s4, SP_RSTART($a2)
        lw      $s2, SP_YSTART($a2)
        lw      $s7, SP_RCNT($a2)
        andi    $s1, $t2, 0x3f
        sll     $s1, $s1, 5
        addu    $s1, $s5, $s1           /* col_base */
        andi    $t1, $s4, 7
        andi    $t2, $s4, 0x38
        sll     $t1, $t1, 2
        sll     $t2, $t2, 8
        addu    $t0, $s1, $t1
        addu    $t0, $t0, $t2           /* map_ptr */

bg3_row:
        lw      $t5, 0($t0)
        nop
        andi    $v0, $t5, 0xffff        /* meta_id */
        beqz    $v0, bg3_rnext
        srl     $v1, $t5, 16            /* meta_attr */
        lw      $at, SP_BG3_META($a2)
        sll     $v0, $v0, 3
        addu    $v0, $v0, $at           /* meta_ptr = meta_tbl + (meta_id << 3) */
        sw      $v0, SP_BG3_MPTR($a2)
        sw      $v1, SP_BG3_ATTR($a2)
        move    $a0, $zero              /* q = 0..3 */

bg3_quad:
        lw      $v1, SP_BG3_ATTR($a2)
        lw      $t4, SP_BG3_MPTR($a2)
        sw      $a0, SP_BG3_Q($a2)
        srl     $at, $v1, 5
        andi    $at, $at, 3             /* meta_flip */
        xor     $at, $a0, $at           /* sub_idx = q ^ meta_flip! */
        sll     $at, $at, 1
        addu    $at, $t4, $at
        lhu     $t5, 0($at)             /* sub_word */
        andi    $t1, $a0, 1
        andi    $t2, $a0, 2
        sll     $t1, $t1, 4             /* dx = (q & 1) ? 16 : 0 */
        sll     $t2, $t2, 3             /* dy = (q & 2) ? 16 : 0 */
        andi    $v0, $t5, 0x3fff        /* tid */
        beqz    $v0, bg3_qnext
        addu    $t1, $s0, $t1           /* qx */
        addu    $t2, $s2, $t2           /* qy */
        /* Screen bounds: (qx - 65) < 367 && (qy - 1) < 239 */
        addiu   $at, $t1, -65
        sltiu   $at, $at, 367
        beqz    $at, bg3_qnext
        addiu   $a1, $t2, -1
        sltiu   $a1, $a1, 239
        beqz    $a1, bg3_qnext
        andi    $t3, $t5, 0xc000
        srl     $t3, $t3, 9
        xor     $t3, $t3, $v1           /* q_attr */
        andi    $at, $t3, 0x60          /* flip != 0? */
        bnez    $at, bg3_qflip
        sltiu   $at, $v0, 15
        bnez    $at, bg3_lo15
        lw      $v1, SP_TBOFF($a2)
        sll     $v0, $v0, 4
        b       bg3_gotcode
        addu    $v0, $v0, $v1
bg3_lo15:
        addiu   $v0, $v0, -1
        sll     $v0, $v0, 4
        lui     $v1, 0x0001
        ori     $v1, $v1, 0x1cb0
        addu    $v0, $v0, $v1

bg3_gotcode:
        lw      $at, SP_LIMIT($a2)
        srl     $t4, $v0, 12
        sltu    $at, $s3, $at
        beqz    $at, bg3_qnext
        andi    $t4, $t4, 0xff          /* tp_idx */
        beq     $t4, $t7, bg3_tp_ok
        andi    $a0, $v0, 0xf00
        sll     $v1, $t4, 2
        lui     $at, 0x800e
        addu    $at, $at, $v1
        lw      $v1, -0x18b8($at)
        and     $at, $s3, $t8
        or      $at, $at, $t6
        sw      $at, 0($s6)
        lui     $at, 0x800d
        sw      $v1, -0x5698($at)
        move    $s6, $s3
        lui     $t6, 0x0100
        lui     $at, 0xe100
        or      $v1, $v1, $at
        sw      $v1, 4($s3)
        move    $t7, $t4
        addiu   $s3, $s3, 8

bg3_tp_ok:
        srl     $a0, $a0, 4             /* u */
        andi    $t4, $v0, 0xf0          /* v */
        andi    $v1, $t3, 0x1f          /* pal */
        sll     $v1, $v1, 1
        addu    $at, $a3, $v1
        lhu     $v1, 0($at)             /* clut */
        and     $at, $s3, $t8
        or      $at, $at, $t6
        sw      $at, 0($s6)
        move    $s6, $s3
        lui     $t6, 0x0300
        sw      $t9, 4($s3)             /* 0x7d000000 */
        sll     $t2, $t2, 16
        andi    $t1, $t1, 0xffff
        or      $t2, $t2, $t1
        sw      $t2, 8($s3)             /* xy */
        sll     $v1, $v1, 16
        sll     $t4, $t4, 8
        or      $v1, $v1, $t4
        or      $v1, $v1, $a0
        sw      $v1, 12($s3)            /* clut|v|u */
        addiu   $s3, $s3, 16

bg3_qnext:
        lw      $a0, SP_BG3_Q($a2)
        nop
        addiu   $a0, $a0, 1
        sltiu   $at, $a0, 4
        bnez    $at, bg3_quad
        nop

bg3_rnext:
        addiu   $s4, $s4, 1
        addiu   $s2, $s2, 32
        addiu   $s7, $s7, -1
        beqz    $s7, bg3_cnext
        andi    $at, $s4, 7
        bnez    $at, bg3_row
        addiu   $t0, $t0, 4
        andi    $t2, $s4, 0x38
        sll     $t2, $t2, 8
        b       bg3_row
        addu    $t0, $s1, $t2

bg3_cnext:
        lw      $t2, SP_COLIDX($a2)
        lw      $t3, SP_COLCNT($a2)
        addiu   $s0, $s0, 32
        addiu   $t2, $t2, 1
        addiu   $t3, $t3, -1
        sw      $t2, SP_COLIDX($a2)
        bnez    $t3, bg3_col
        sw      $t3, SP_COLCNT($a2)

        OT_LEAVE
        j       0x800109a0
        nop

bg3_qflip:
        or      $at, $t6, $t8
        sw      $at, 0($s6)
        lui     $at, 0x800d
        sw      $s3, -0x55c0($at)
        sw      $s6, -0x55ec($at)
        sw      $t7, -0x5694($at)
        move    $a0, $t1
        move    $a1, $t2
        move    $a2, $v0
        jal     0x80010e78
        move    $a3, $t3
        lui     $at, 0x800d
        lw      $s3, -0x55c0($at)
        lw      $s6, -0x55ec($at)
        lw      $t7, -0x5694($at)
        lui     $a2, SP_BASE
        lw      $t6, 0($s6)
        lui     $a3, 0x800b
        ori     $a3, $a3, 0x5cd8
        lui     $at, 0xff00
        b       bg3_qnext
        and     $t6, $t6, $at

/* ================================================================ 8MB Idle-Time RAW128 Pre-Decoder
 * Lives in spare tail of .t_bg3 (0x800109B0..0x80010E78).
 * Called from ovl_flush_ot when swap_pending (260($gp)) != 0: warms P1 & P2 RAW128 arenas using
 * 100% FREE idle VSync time (Round Intro + spare frame time), exiting the instant VBlank fires!
 * On 2MB consoles or once both arenas are 100% warm, falls through to standard VSync(0). */
dq_idle_loop:
        addiu   $sp, $sp, -28
        sw      $ra, 24($sp)
        sw      $s0, 20($sp)
        sw      $s1, 16($sp)
        sw      $s2, 12($sp)
        sw      $s3,  8($sp)
        sw      $s4,  4($sp)
        sw      $s5,  0($sp)
dqi_top:
        move    $s5, $zero
        lui     $s0, 0x8002
        addiu   $s0, $s0, -0x60a0       /* &RAM8_RAW_P1_CTL (0x80019f60) */
        lui     $s2, 0x8002
        addiu   $s2, $s2, -0x6060       /* &pre_state[0] (0x80019fa0) */
        ori     $s3, $zero, 2
dqi_side:
        lw      $v0, 260($gp)           /* swap_pending */
        nop
        beqz    $v0, dqi_ret            /* VBlank fired -> exit IMMEDIATELY! */
        lw      $a3, 0($s0)             /* ctl->blob_hdr */
        lw      $s1, 12($s0)            /* next_slot */
        bgez    $a3, dqi_next           /* 0 or 'SENT' (bit 31 == 0) -> skip! */
        lw      $t0, 16($s0)            /* max_slots */
        lw      $t1, 0($a3)             /* magic */
        addiu   $t0, $t0, -2368         /* reserve 2368 slots for live on-demand fills (ovf == 0!) */
        sltu    $at, $s1, $t0
        beqz    $at, dqi_next           /* arena warm cap reached */
        lui     $t0, 0x314d
        ori     $t0, $t0, 0x5344        /* 'DSM1' */
        beq     $t1, $t0, 1f
        move    $t7, $zero
        lui     $t0, 0x3148
        ori     $t0, $t0, 0x5344        /* 'DSH1' */
        bne     $t1, $t0, dqi_next
        ori     $t7, $zero, 1
1:      lw      $t2, 0($s2)             /* saved_hdr */
        lw      $v1, 4($s2)             /* pre_tid */
        beqz    $s1, 2f                 /* next_slot == 0 -> freshly armed -> reset! */
        nop
        beq     $t2, $a3, 3f
        nop
2:      sw      $a3, 0($s2)
        move    $v1, $zero
3:      lbu     $t0, -2($a3)            /* ntiles BE u16 */
        lbu     $t1, -1($a3)
        lw      $t4, 4($s0)             /* slot_tbl */
        sll     $t0, $t0, 8
        or      $t0, $t0, $t1
4:      sltu    $at, $v1, $t0
        beqz    $at, dqi_next
        sll     $t1, $v1, 1
        addu    $s4, $t4, $t1
        lhu     $t2, 0($s4)
        nop
        addiu   $t2, $t2, 1
        andi    $t2, $t2, 0xffff
        bnez    $t2, 4b
        addiu   $v1, $v1, 1
        sw      $v1, 4($s2)             /* save next pre_tid = tid + 1 */
        addiu   $v1, $v1, -1
        lw      $a1, 8($s0)             /* raw_base */
        sll     $t2, $s1, 7
        jal     DSM_DEC_TO              /* decode directly into raw_base + next_slot*128! */
        addu    $a1, $a1, $t2
        sh      $s1, 0($s4)             /* publish slot_tbl[tid] = next_slot */
        addiu   $s1, $s1, 1
        sw      $s1, 12($s0)
        ori     $s5, $zero, 1
dqi_next:
        addiu   $s3, $s3, -1
        addiu   $s0, $s0, 32
        bnez    $s3, dqi_side
        addiu   $s2, $s2, 8
        bnez    $s5, dqi_top
        nop
        jal     0x800bd3e4              /* all warm (or 2MB) -> wait VSync(0) */
        move    $a0, $zero
dqi_ret:
        lw      $ra, 24($sp)
        lw      $s5,  0($sp)
        lw      $s4,  4($sp)
        lw      $s3,  8($sp)
        lw      $s2, 12($sp)
        lw      $s1, 16($sp)
        lw      $s0, 20($sp)
        jr      $ra
        addiu   $sp, $sp, 28


/* ================================================================ 3. TURBO SPROT (Inline 16x16 + H-Flip!)
 * Hooked at 0x80012014 (replaces fast_sprot + 0x80012014..0x800120ac).
 * Input: $s0 = priority (0x0000..0xe000 in 0x2000 steps).
 * Preserves: $s0, $s8, $sp, $ra (note: 0x800b47a8 preserves $s0 across 0x80012014 calls!). */
        .section .t_main, "ax"
turbo_sprot:
        bnez    $s0, 2f
        srl     $t0, $s0, 13
        /* Pass 0: build 8-bit priority bitmask (0x80019ff8) + per-prio [first_ptr, end_ptr] in scratchpad 0x1f800200! */
        lui     $t1, 0x8003
        addiu   $t1, $t1, -0x5830       /* 0x8003a7d0 */
        lui     $t4, 0x1f80
        ori     $t4, $t4, 0x0200        /* first_ptr[8] @ 0x1f800200, end_ptr[8] @ 0x1f800220 (0-wait scratchpad!) */
        move    $t2, $zero
        ori     $t3, $zero, 1
1:      lhu     $v0, 8($t1)
        nop
        andi    $v1, $v0, 0x0c00
        xori    $at, $v1, 0x0c00
        beqz    $at, 11f
        srl     $v0, $v0, 13            /* prio 0..7 */
        sllv    $t5, $t3, $v0           /* bit = 1 << prio */
        and     $at, $t2, $t5           /* first time seeing this prio? */
        sll     $v0, $v0, 2
        addu    $t6, $t4, $v0           /* &first_ptr[prio] */
        bnez    $at, 10f
        or      $t2, $t2, $t5
        sw      $t1, 0($t6)             /* first_ptr[prio] = cur */
10:     xori    $at, $v1, 0x0800
        beqz    $at, 12f
        addiu   $t1, $t1, 12
        addiu   $t1, $t1, -2
12:     b       1b
        sw      $t1, 32($t6)            /* end_ptr[prio] = next_entry! */
11:     lui     $at, 0x8002
        b       3f
        sw      $t2, -0x6008($at)
2:      lui     $at, 0x8002
        lw      $t2, -0x6008($at)
        nop
3:      srlv    $t2, $t2, $t0
        andi    $t2, $t2, 1
        bnez    $t2, 4f
        nop
        jr      $ra
        nop

4:      addiu   $sp, $sp, -16
        sw      $ra, 12($sp)
        OT_ENTER 0x800dc6c0
        sll     $at, $t0, 2
        lui     $t4, 0x1f80
        addu    $t4, $t4, $at
        lw      $s1, 0x0200($t4)        /* $s1 = first_ptr[prio] */
        lw      $s5, 0x0220($t4)        /* $s5 = end_ptr[prio] */
        lui     $a3, 0x800b
        ori     $a3, $a3, 0x5c18        /* SPR CLUT table 0x800b5c18 */
        lui     $t9, 0x7d00             /* SPRT_16 raw cmd */
        lui     $a2, SP_BASE

spr_lp:
        beq     $s1, $s5, spr_done
        lhu     $s2, 8($s1)
        nop
        andi    $v1, $s2, 0x0c00
        andi    $t0, $s2, 0xe000        /* entry priority */
        xori    $at, $v1, 0x0800
        beqz    $at, spr_12
        addiu   $s4, $s1, 10            /* next entry (10 B) */
        bne     $t0, $s0, spr_lp
        move    $s1, $s4                /* if skipped, $s1 = $s4! */
        b       spr_match
        addiu   $s1, $s4, -10           /* restore $s1 = current entry */
spr_12:
        addiu   $s4, $s1, 12            /* next entry (12 B) */
        bne     $t0, $s0, spr_lp
        move    $s1, $s4
        addiu   $s1, $s4, -12
        lhu     $v0, 4($s1)             /* 12B entries with tile==0 are skipped */
        nop
        beqz    $v0, spr_next
        nop

spr_match:
        /* Fast path: 16x16 single tile (6($s1) == 0x0210) AND standard 32-pal ((s2 & 4) == 0)! */
        lhu     $v0, 6($s1)
        andi    $at, $s2, 4
        xori    $v0, $v0, 0x0210
        or      $v0, $v0, $at
        bnez    $v0, spr_slow
        lhu     $t2, 0($s1)             /* x */
        lhu     $t3, 2($s1)             /* y */
        lhu     $v0, 4($s1)             /* tile_id */
        /* Screen bounds check: (x - 65) < 367 && (y - 1) < 239 */
        addiu   $at, $t2, -65
        sltiu   $at, $at, 367
        beqz    $at, spr_next
        addiu   $v1, $t3, -1
        sltiu   $v1, $v1, 239
        beqz    $v1, spr_next
        ori     $at, $zero, 0xbc00
        addu    $v0, $v0, $at           /* code = tile_id + 0xbc00 */
        ori     $at, $zero, 0xee00
        beq     $v0, $at, spr_next
        srl     $t1, $v0, 12
        andi    $t1, $t1, 0xff          /* tp_idx */
        sltiu   $at, $t1, 32
        beqz    $at, spr_next
        lw      $at, SP_LIMIT($a2)
        andi    $v1, $s2, 3             /* flip = s2 & 3 */
        sltu    $at, $s3, $at
        beqz    $at, spr_next           /* OT full: skip (was a branch in this branch's delay slot -> crash) */
        nop
        bnez    $v1, spr_flip           /* H/V/HV flip -> inline H-flip or slow! */
        nop

        /* Unflipped 16x16 SPRT_16 fast path! */
        beq     $t1, $t7, spr_tp_ok
        nop
        sll     $v1, $t1, 2
        lui     $at, 0x800e
        addu    $at, $at, $v1
        lw      $v1, -0x18b8($at)
        and     $at, $s3, $t8
        or      $at, $at, $t6
        sw      $at, 0($s6)
        lui     $at, 0x800d
        sw      $v1, -0x5698($at)       /* keep cur_tpage_word in sync */
        move    $s6, $s3
        lui     $t6, 0x0100
        lui     $at, 0xe100
        or      $v1, $v1, $at
        sw      $v1, 4($s3)
        move    $t7, $t1
        addiu   $s3, $s3, 8

spr_tp_ok:
        andi    $t4, $v0, 0xf00
        srl     $t4, $t4, 4             /* u */
        andi    $t5, $v0, 0xf0          /* v */
        srl     $v1, $s2, 3
        andi    $v1, $v1, 0x3e          /* pal * 2 */
        addu    $at, $a3, $v1
        lhu     $v1, 0($at)             /* clut */
        and     $at, $s3, $t8
        or      $at, $at, $t6
        sw      $at, 0($s6)
        move    $s6, $s3
        lui     $t6, 0x0300
        sw      $t9, 4($s3)             /* 0x7d000000 */
        sll     $t3, $t3, 16
        or      $t3, $t3, $t2
        sw      $t3, 8($s3)             /* xy */
        sll     $v1, $v1, 16
        sll     $t5, $t5, 8
        or      $v1, $v1, $t5
        or      $v1, $v1, $t4
        sw      $v1, 12($s3)            /* clut|v|u */
        b       spr_next
        addiu   $s3, $s3, 16

spr_flip:
        /* Inline H-flip ($v1 == 1: 98% of all flipped fighter sprites!); V/HV -> spr_slow */
        addiu   $at, $v1, -1
        bnez    $at, spr_slow
        sll     $v1, $t1, 2
        lui     $at, 0x800e
        addu    $at, $at, $v1
        lw      $t0, -0x18b8($at)       /* tpage_word */
        lui     $at, 0x800d             /* fills lw $t0 load-delay slot! */
        sw      $t0, -0x5698($at)       /* keep cur_tpage_word in sync */
        move    $t7, $t1                /* POLY_FT4 updates GPU active tpage! */
        andi    $t4, $v0, 0xf00
        srl     $t4, $t4, 4             /* u */
        andi    $t5, $v0, 0xf0          /* v */
        srl     $v1, $s2, 3
        andi    $v1, $v1, 0x3e
        addu    $at, $a3, $v1
        lhu     $v1, 0($at)             /* clut */
        /* Link prev_tail -> POLY_FT4 (40 bytes, cnt=9) */
        and     $at, $s3, $t8
        or      $at, $at, $t6
        sw      $at, 0($s6)
        move    $s6, $s3
        lui     $t6, 0x0900             /* prev_cnt_hi = 0x09000000 */
        lui     $at, 0x2d00
        sw      $at, 4($s3)             /* POLY_FT4 raw */
        /* Vertex coords: x0,y0; x1,y0; x0,y1; x1,y1 */
        addiu   $v0, $t2, 16
        andi    $v0, $v0, 0xffff        /* x + 16 */
        addiu   $a0, $t3, 16
        sll     $a0, $a0, 16            /* (y + 16) << 16 */
        sll     $t3, $t3, 16            /* y << 16 */
        or      $at, $t3, $t2
        sw      $at, 8($s3)
        or      $at, $t3, $v0
        sw      $at, 16($s3)
        or      $at, $a0, $t2
        sw      $at, 24($s3)
        or      $at, $a0, $v0
        sw      $at, 32($s3)
        /* H-flip UVs: u_r = u+15, u_l = max(0, u-1), v_b = (v+16==256) ? 255 : v+16 */
        addiu   $a0, $t4, -1
        bgez    $a0, 51f
        addiu   $a1, $t4, 15
        move    $a0, $zero
51:     addiu   $v0, $t5, 16
        andi    $at, $v0, 0xf0
        bnez    $at, 52f
        sll     $v1, $v1, 16            /* clut << 16 */
        ori     $v0, $zero, 0xff
52:     sll     $t5, $t5, 8             /* v0 << 8 */
        sll     $v0, $v0, 8             /* v1 << 8 */
        sll     $t0, $t0, 16            /* tpage << 16 */
        or      $at, $v1, $t5
        or      $at, $at, $a1
        sw      $at, 12($s3)            /* clut | v0 | u_r */
        or      $at, $t0, $t5
        or      $at, $at, $a0
        sw      $at, 20($s3)            /* tpage | v0 | u_l */
        or      $at, $v0, $a1
        sw      $at, 28($s3)            /* v1 | u_r */
        or      $at, $v0, $a0
        sw      $at, 36($s3)            /* v1 | u_l */
        b       spr_next
        addiu   $s3, $s3, 40

spr_slow:
        /* Flush OT state -> call stock 0x80012a9c(entry) -> reload OT state! */
        or      $at, $t6, $t8
        sw      $at, 0($s6)
        lui     $at, 0x800d
        sw      $s3, -0x55c0($at)
        sw      $s6, -0x55ec($at)
        sw      $t7, -0x5694($at)
        /* 0x80012a9c saves/restores $s0..$s8! Reload $t6..$t9,$a2,$a3 after call. */
        jal     0x80012a9c
        move    $a0, $s1
        lui     $at, 0x800d
        lw      $s3, -0x55c0($at)
        lw      $s6, -0x55ec($at)
        lw      $t7, -0x5694($at)
        lui     $t8, 0x00ff
        ori     $t8, $t8, 0xffff
        lw      $t6, 0($s6)
        lui     $a3, 0x800b
        ori     $a3, $a3, 0x5c18
        lui     $t9, 0x7d00
        lui     $a2, SP_BASE
        lui     $at, 0xff00
        and     $t6, $t6, $at

spr_next:
        b       spr_lp
        move    $s1, $s4

spr_done:
        OT_LEAVE
        lw      $ra, 12($sp)
        addiu   $sp, $sp, 16            /* fills lw $ra load-delay slot! */
        jr      $ra
        nop
