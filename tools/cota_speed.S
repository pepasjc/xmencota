/* Fast dirty-palette converter & selective palette uploader for X-Men: COTA PS1 (SLUS_000.44).
 *
 * Linked at 0x8001b000 (inside SLUS_000.44's freed LUT space 0x8001b000..0x8001b400;
 * 0x8001b400..0x8001c358 stays free for cota_port.c restored frame VA shadow arrays!).
 *
 * 1. fast_palconv (hooked at 0x800b5d28):
 *    Compares all 128 palettes against 4 KB shadow at 0x8001a000; only converts
 *    changed palettes and stores a 4-bit block dirty mask at PAL_DIRTY (0x80019ffc).
 *
 * 2. fast_palup (hooked at 0x800b5df0):
 *    First call runs stock 0x800b5df8 (populates static 0x800b5c18 CLUT table +
 *    all 128 palettes + static 0x800b5bb8 at VRAM x=256,y=224,w=16,h=3).
 *    Subsequent calls return immediately in 4 insns if PAL_DIRTY == 0, else
 *    upload ONLY the dirty 32-palette blocks!
 */
        .set    noreorder
        .set    noat
        .globl  fast_palconv, fast_palup, ovl_flush_ot

#define SRC_HI      0x8004
#define SRC_LO     -0x7bb8      /* 0x80038448 */
#define DST_HI      0x800b
#define DST_LO      0x4bb8      /* 0x800b4bb8 */
#define LUT_HI      0x800b
#define LUT_LO      0x4aa8      /* 0x800b4aa8 */
#define IDX_LO      0x4ba8      /* 0x800b4ba8 */
#define SHADOW_HI   0x8002
#define SHADOW_LO  -0x6000      /* 0x8001a000 (4 KB shadow inside freed LUT space) */
#define DIRTY_LO   -0x6004      /* 0x80019ffc (4-bit dirty block mask) */
#define PINIT_LO   -0x600c      /* 0x80019ff4 (0x5a5a0000 after first full pal_upload) */

        .text
fast_palconv:
        lui     $s0, SRC_HI
        addiu   $s0, $s0, SRC_LO        /* src = 0x80038448 */
        lui     $s1, DST_HI
        addiu   $a3, $s1, LUT_LO        /* lut = 0x800b4aa8 (shares DST_HI!) */
        addiu   $s1, $s1, DST_LO        /* dst = 0x800b4bb8 */
        lui     $t7, SHADOW_HI
        addiu   $t7, $t7, SHADOW_LO     /* shd = 0x8001a000 */
        move    $s2, $zero              /* pal_idx = 0..127 */
        move    $t8, $zero              /* dirty_mask = 0 (bits 0..3) */

pal_loop:
        lw      $t0, 0($s0)
        lw      $t1, 0($t7)
        lw      $t2, 4($s0)
        lw      $t3, 4($t7)
        bne     $t0, $t1, pal_dirty
        lw      $t0, 8($s0)
        bne     $t2, $t3, pal_dirty
        lw      $t1, 8($t7)
        lw      $t2, 12($s0)
        lw      $t3, 12($t7)
        bne     $t0, $t1, pal_dirty
        lw      $t0, 16($s0)
        bne     $t2, $t3, pal_dirty
        lw      $t1, 16($t7)
        lw      $t2, 20($s0)
        lw      $t3, 20($t7)
        bne     $t0, $t1, pal_dirty
        lw      $t0, 24($s0)
        bne     $t2, $t3, pal_dirty
        lw      $t1, 24($t7)
        lw      $t2, 28($s0)
        lw      $t3, 28($t7)
        bne     $t0, $t1, pal_dirty
        nop
        bne     $t2, $t3, pal_dirty
        nop

pal_next:
        addiu   $s0, $s0, 32
        addiu   $s1, $s1, 32
        addiu   $s2, $s2, 1
        sltiu   $at, $s2, 128
        bnez    $at, pal_loop
        addiu   $t7, $t7, 32

        lui     $at, SHADOW_HI
        jr      $ra
        sw      $t8, DIRTY_LO($at)

pal_dirty:
        srl     $at, $s2, 5
        ori     $t4, $zero, 1
        sllv    $t4, $t4, $at
        or      $t8, $t8, $t4

        lw      $t0, 0($s0);  lw $t1, 4($s0);  lw $t2, 8($s0);  lw $t3, 12($s0)
        sw      $t0, 0($t7);  sw $t1, 4($t7);  sw $t2, 8($t7);  sw $t3, 12($t7)
        lw      $t0, 16($s0); lw $t1, 20($s0); lw $t2, 24($s0); lw $t3, 28($s0)
        sw      $t0, 16($t7); sw $t1, 20($t7); sw $t2, 24($t7); sw $t3, 28($t7)

        addiu   $t5, $zero, 15
        sh      $zero, 0($s1)
        move    $t9, $s0
1:      addu    $at, $a3, $t5           /* 0x800b4aa8 + idx; IDX_LO = 0x800b4ba8 = +0x100 */
        lb      $t6, 0x100($at)
        lhu     $t0, 0($t9)
        addiu   $t9, $t9, 2
        addu    $t6, $t6, $s1
        andi    $t1, $t0, 0xf00
        andi    $t2, $t0, 0x0f0
        andi    $t3, $t0, 0x00f
        andi    $t0, $t0, 0xf000
        srl     $t0, $t0, 8
        srl     $t1, $t1, 8
        addu    $t4, $t0, $t1
        addu    $t4, $t4, $a3
        lbu     $t1, 0($t4)
        srl     $t2, $t2, 4
        addu    $t4, $t0, $t2
        addu    $t4, $t4, $a3
        lbu     $t2, 0($t4)
        addu    $t4, $t0, $t3
        addu    $t4, $t4, $a3
        lbu     $t3, 0($t4)
        sll     $t2, $t2, 5
        sll     $t3, $t3, 10
        or      $t1, $t1, $t2
        or      $t1, $t1, $t3
        ori     $t1, $t1, 0x8000
        addiu   $t5, $t5, -1
        bnez    $t5, 1b
        sh      $t1, 0($t6)

        b       pal_next
        nop

/* ================================================================ fast_palup */
fast_palup:
        lui     $at, SHADOW_HI
        lw      $v0, PINIT_LO($at)
        lw      $v1, DIRTY_LO($at)
        lui     $t0, 0x5a5a
        bne     $v0, $t0, palup_first
        nop
        beqz    $v1, palup_ret
        nop

        addiu   $sp, $sp, -36
        sw      $ra, 32($sp)
        sw      $s7, 28($sp)
        sw      $s6, 24($sp)
        sw      $s3, 20($sp)
        sw      $s2, 16($sp)
        move    $s2, $v1
        lui     $s7, DST_HI
        addiu   $s6, $s7, 0x5d20
        addiu   $s7, $s7, DST_LO
        ori     $v0, $zero, 224
        sh      $v0, 2($s6)
        ori     $v0, $zero, 16
        sh      $v0, 4($s6)
        ori     $v0, $zero, 32
        sh      $v0, 6($s6)
        move    $s3, $zero

palup_blk:
        andi    $v0, $s2, 1
        beqz    $v0, palup_skip
        srl     $s2, $s2, 1
        sh      $s3, 0($s6)
        move    $a0, $s6
        jal     0x800bace4
        move    $a1, $s7
palup_skip:
        addiu   $s3, $s3, 64
        bnez    $s2, palup_blk
        addiu   $s7, $s7, 1024

        lw      $s2, 16($sp)
        lw      $s3, 20($sp)
        lw      $s6, 24($sp)
        lw      $s7, 28($sp)
        lw      $ra, 32($sp)
        addiu   $sp, $sp, 36
palup_ret:
        jr      $ra
        nop

palup_first:
        sw      $t0, PINIT_LO($at)
        addiu   $sp, $sp, -20
        j       0x800b5df8
        sw      $ra, 16($sp)

/* ================================================================ 8MB Double-Buffered OT Flush */
        .section .ovl_spd, "ax"
ovl_flush_ot:
        bnez    $a0, fl_abort_a
        lw      $v0, 260($gp)           /* swap_pending */
        nop
        beqz    $v0, fl_novsync
        move    $a0, $zero
        jal     DQ_IDLE                 /* 8MB: warm RAW128 during idle VSync time; 2MB: -> VSync(0) */
        nop
fl_novsync:
        jal     OVL_FLUSH               /* 2MB: 3-insn no-op (if already synced); 8MB DBOT: DrawSync(0)+PalUp+TileUp! */
        nop
        lw      $v0, 216($gp)           /* OT_NONZERO */
        lui     $t0, 0x1f80
        beqz    $v0, fl_pick_next
        sw      $zero, 0x015c($t0)      /* no OT submitted -> SP_LAST_PRIM = 0 */
        lw      $t1, 248($gp)           /* TRUE final prim_ptr after BG3+BG2+SprOT+BG1+HUD+OSD! */
        lw      $a0, 0x0164($t0)        /* SP_OT_HEAD */
        sw      $t1, 0x015c($t0)        /* SP_LAST_PRIM = exact submitted OT end (fills lw $a0 delay slot!) */
        bnez    $a0, 1f
        nop
        lui     $a0, 0x800d
        addiu   $a0, $a0, -21992        /* default OT_A head 0x800caa18 */
1:      jal     OT_DRAW_COPY            /* DrawOTag(copy of cur_head): tools/cota_ot_copy.S */
        nop
fl_pick_next:
        lui     $t0, 0x1f80
        lw      $v0, 0x0168($t0)        /* SP_DBOT_ACT: 1 = 8MB OT_B ping-pong, 0/2 = OT_A (2 = 2MB chase) */
        lw      $v1, 0x0164($t0)        /* SP_OT_HEAD */
        addiu   $v0, $v0, -1
        bnez    $v0, fl_reset_a
        lui     $at, 0x807d             /* OT_B head = 0x807d0000 (64 KB, strictly < 0x807e0000) */
        beq     $v1, $at, fl_reset_a
        move    $v0, $at                /* head = 0x807d0000 */
        addiu   $v1, $at, 4             /* prim = 0x807d0004 */
        b       fl_store_ot
        ori     $t1, $at, 0xfc00        /* limit = 0x807dfc00 */
fl_abort_a:
        lui     $t0, 0x1f80
        sw      $zero, 0x015c($t0)      /* aborted OT -> SP_LAST_PRIM = 0 */
fl_reset_a:
        lui     $v0, 0x800d
        addiu   $v1, $v0, -11856        /* prim = 0x800cd1b0 (shares lui $v0!) */
        addiu   $v0, $v0, -21992        /* head = 0x800caa18 */
        lui     $t1, 0x800e
        addiu   $t1, $t1, -0x3940       /* limit = 0x800dc6c0 */
fl_store_ot:
        lui     $at, 0x00ff
        ori     $at, $at, 0xffff
        sw      $at, 0($v0)             /* *next_head = 0x00ffffff */
        sw      $v0, 0x0164($t0)        /* SP_OT_HEAD */
        sw      $t1, 0x0160($t0)        /* SP_OT_LIMIT */
        sw      $v0, 204($gp)           /* prev_tail */
        sw      $v1, 248($gp)           /* prim_ptr */
        addiu   $v0, $zero, -1
        sw      $zero, 216($gp)         /* OT_NONZERO = 0 */
        sw      $v0, 32($gp)            /* cur_tpage_word = -1 */
        sw      $v0, 36($gp)            /* cur_tpage_idx = -1 */
        lw      $ra, 16($sp)
        addiu   $sp, $sp, 24
        jr      $ra
        nop
