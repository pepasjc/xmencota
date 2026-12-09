/* VBlank-ISR-Safe CPU/GPU Overlap + Staged Tile Decode Pipeline for X-Men: COTA PS1 (SLUS_000.44).
 *
 * Lives in freed u_bg1loop cave @ 0x8001011C..0x800102FC (480 B — ZERO extra RAM!).
 *
 * Architecture:
 *   1. ovl_b49b0 (hooked at 0x800B49B0):
 *      During active battle (0x800CAA04 != 0 && 7050($s8) == 0), sets swap_pending = 1 immediately
 *      and DEFERS fast_palup() + DrawSync(0) so BOTH SprListBuild AND SprDec run 100% IN PARALLEL
 *      with GPU DrawOTag(Frame N-1)! On non-battle/pause screens, runs stock fast_palup + DrawSync(0).
 *   2. ovl_vblank (hooked at 0x800B99FC — VBlank callback):
 *      Only flips PutDrawEnv/PutDispEnv when swap_pending != 0 AND DMA2/GPU/libgpu are 100% idle!
 *      Prevents tearing AND prevents missed VBlanks when GPU finishes mid-SprListBuild/SprDec.
 *   3. ovl_e7c_init (hooked at 0x80026E7C inside 0x80026E4C):
 *      Resets staged tile count (SP_STG_CNT = 0) & synced flag (SP_SYNCED = 0) without blocking!
 *   4. ovl_stage_tile (called from cota_dsm.S with $a0 = vram_slot<<4, $a1 = 128B tile ptr):
 *      - If already synced (SP_SYNCED != 0): uploads directly via 0x800B9884.
 *      - Else if $a1 >= 0x80200000 (8MB RAW128 hit): records ($a0, $a1) with ZERO copy!
 *      - Else if cnt < 120: copies 128B into staging slot 0x800D8000 + cnt*128, records ($a0, dst)!
 *      - Else (freak >120 misses/frame): flushes staged batch (DrawSync + uploads), then uploads directly!
 *   5. ovl_e4c_finish (hooked at 0x80026EF0 — epilogue of 0x80026E4C):
 *      Runs ovl_flush_staged() (DrawSync(0) + fast_palup() + uploads all staged tiles via 0x800B9884),
 *      then restores 0x80026E4C's saved registers and returns!
 *
 * Staging buffer: 0x800D8000..0x800DC000 (16 KB unused tail of OT buffer during 0x80026E4C;
 *   100% drained BEFORE SprOT/BG1/BG2/BG3 start writing OT!).
 *   - 0x800D8000..0x800DBC00: 120 x 128B tile staging slots
 *   - 0x800DBC00..0x800DC000: 128 x 8B (u32 slot_shl4, u32 tile_ptr) upload descriptors
 * Scratchpad slots:
 *   - 0x1F8001EC: SP_STG_CNT  (staged tile count, 0..120)
 *   - 0x1F8001F0: SP_SYNCED   (0 = pre-DrawSync staging active, 1 = already synced/flushed)
 */
        .set    noreorder
        .set    noat
        .text
        .globl  ovl_b49b0, ovl_vblank, ovl_e7c_init, ovl_e4c_finish, ovl_flush_core, ovl_b49b0_stock

#define SP_LAST_PRIM 0x015c
#define SP_OT_LIMIT  0x0160
#define SP_OT_HEAD   0x0164
#define SP_DBOT_ACT  0x0168
#define SP_STG_CNT   0x01ec
#define SP_SYNCED    0x01f0
#define STG_DATA_HI  0x8002
#define STG_DATA_LO -0x3ca0             /* 0x8001c360 (120 x 128B in freed Sentinel LZ buf, outside OT_A!) */
#define STG_LIST_LO -0x00a0             /* 0x8001ff60 (120 x 8B descriptors up to 0x80020320) */

/* 1. Main loop hook at 0x800B49B0 (replaces fast_palup + DrawSync(0) + swap_pending = 1) */
ovl_b49b0:
        addiu   $sp, $sp, -8
        sw      $ra, 4($sp)
        lui     $t0, 0x1f80
        lw      $t1, SP_OT_LIMIT($t0)
        lui     $v0, 0x800d
        bnez    $t1, 0f
        lui     $at, 0x800e
        addiu   $at, $at, -0x3940       /* init SP_OT_LIMIT = 0x800dc6c0 on boot frame 0 */
        sw      $at, SP_OT_LIMIT($t0)
0:      lw      $v1, -22012($v0)        /* *(0x800caa04): battle_spr_flag */
        lbu     $at, 7050($s8)          /* pause/skip flag */
        beqz    $v1, 1f
        lw      $t1, SP_LAST_PRIM($t0)  /* prev frame's BG3 end prim_ptr */
        bnez    $at, 1f
        lui     $at, 0x800d
        ori     $at, $at, 0xa800        /* guard ONLY if OT_prev in [0x800da800, 0x804ea800) (>54.8KB OT_A)! */
        subu    $t1, $t1, $at
        lui     $at, 0x0041
        sltu    $at, $t1, $at
        bnez    $at, 1f                 /* freak >54.8KB OT_A -> safe DrawSync fallback! */
        lui     $at, 0x8002
        lw      $t1, -0x60a0($at)       /* *(0x80019f60): RAM8_RAW_P1_CTL.blob_hdr */
        ori     $v1, $zero, 1
        sltiu   $t1, $t1, 1             /* 0 = 8MB RAW128 armed, 1 = 2MB */
        addiu   $t1, $t1, 1             /* SP_DBOT_ACT: 1 = 8MB DBOT (OT_B), 2 = 2MB chase-the-DMA (cota_ot_chase.S) */
        sw      $t1, SP_DBOT_ACT($t0)
        sw      $zero, SP_STG_CNT($t0)  /* fresh frame: 0 staged tiles */
        sw      $zero, SP_SYNCED($t0)   /* deferred DrawSync+PalUp -> unsynced until ovl_flush_core! */
        sw      $v1, -21940($v0)        /* swap_pending = 1 */
        lw      $ra, 4($sp)
        addiu   $sp, $sp, 8
        jr      $ra
        nop
1:      /* Non-battle / paused / freak OT: run stock fast_palup + DrawSync(0) + swap_pending = 1
         * (ovl_b49b0_stock: entered here with $t0 = 0x1f80 and the 8-byte frame by asm/cota_pops.c on PS2 POPS) */
ovl_b49b0_stock:
        sw      $zero, SP_DBOT_ACT($t0)
        sw      $zero, SP_STG_CNT($t0)
        ori     $v1, $zero, 1
        sw      $v1, SP_SYNCED($t0)
        jal     0x800b5df0
        nop
        jal     0x800baa20
        move    $a0, $zero
        lui     $v0, 0x800d
        ori     $v1, $zero, 1
        sw      $v1, -21940($v0)
        lw      $ra, 4($sp)
        addiu   $sp, $sp, 8
        jr      $ra
        nop

/* 2. VBlank callback hook at 0x800B99FC */
ovl_vblank:
        lw      $v0, 260($gp)           /* swap_pending */
        nop
        beqz    $v0, vb_skip
        lui     $at, 0x1f80
        lw      $v1, 0x10a8($at)        /* D2_CHCR */
        lui     $a0, 0x0100
        and     $v1, $v1, $a0
        bnez    $v1, vb_skip            /* DMA2 still active -> wait next VBlank */
        lw      $v1, 0x1814($at)        /* GPUSTAT */
        lui     $a0, 0x0400
        and     $v1, $v1, $a0
        beqz    $v1, vb_skip            /* GPU busy -> wait next VBlank */
        nop
        addiu   $sp, $sp, -24
        sw      $ra, 16($sp)
        jal     0x800baa20              /* DrawSync(1): check libgpu queue empty */
        ori     $a0, $zero, 1
        bnez    $v0, vb_busy
        nop
        j       0x800b9a0c              /* 100% idle -> flip PutDrawEnv/PutDispEnv! */
        nop
vb_busy:
        j       0x800b9ae0
        nop
vb_skip:
        addiu   $sp, $sp, -24
        j       0x800b9ae0
        sw      $ra, 16($sp)

/* 3. Hook at 0x80026E7C (start of 0x80026E4C miss loop)
 *    Preserve SP_SYNCED set by ovl_b49b0 (1 on safe DrawSync fallback -> direct upload, 0 on overlap -> stage!) */
ovl_e7c_init:
        lui     $v0, 0x1f80
        jr      $ra
        sw      $zero, SP_STG_CNT($v0)

/* 4. Epilogue hook at 0x80026EF0 (end of 0x80026E4C) */
ovl_e4c_finish:
        lui     $t6, 0x1f80
        lw      $t0, SP_DBOT_ACT($t6)
        nop
        bnez    $t0, 1f                 /* 8MB DBOT / 2MB chase: defer DrawSync+TileUp until after SprOT+BG1+BG2+BG3! */
        nop
        bal     ovl_flush_core
        nop
1:      lw      $ra,  8($sp)
        j       0x80026ef8
        lw      $t7, 12($sp)

/* Internal: DrawSync(0) + fast_palup() + upload all staged tiles via 0x800B9884 (idempotent!) */
ovl_flush_core:
        lui     $t6, 0x1f80
        lw      $t0, SP_SYNCED($t6)
        ori     $t1, $zero, 1
        bnez    $t0, flush_ret
        sw      $t1, SP_SYNCED($t6)
        addiu   $sp, $sp, -28
        sw      $ra, 24($sp)
        sw      $s0, 20($sp)
        sw      $s1, 16($sp)
        jal     0x800b5df0              /* fast_palup() BEFORE DrawSync so LoadImage DMA2 fully drains! */
        nop
        jal     0x800baa20              /* DrawSync(0): waits for DrawOTag(Frame N-1) + fast_palup DMA2 */
        move    $a0, $zero
        lui     $t6, 0x1f80
        lw      $s1, SP_STG_CNT($t6)
        sw      $zero, SP_STG_CNT($t6)
        beqz    $s1, flush_done
        lui     $s0, STG_DATA_HI
        addiu   $s0, $s0, STG_LIST_LO   /* 0x800da800 */
flush_lp:
        lw      $a0, 0($s0)
        lw      $a1, 4($s0)
        addiu   $s1, $s1, -1
        jal     0x800b9884
        addiu   $s0, $s0, 8
        bnez    $s1, flush_lp
        nop
flush_done:
        lw      $s1, 16($sp)
        lw      $s0, 20($sp)
        lw      $ra, 24($sp)
        addiu   $sp, $sp, 28
flush_ret:
        jr      $ra
        nop
