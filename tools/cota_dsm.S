/* COTA PS1 (SLUS_000.44) fast single-tile DSM1 sprite decoder + GP0 A0h PIO tile uploader.
 * Reuses the exact DSM1 decoding loop from common/dsp/dsmdec.S (xvsf-ps1-tag-hack),
 * adapted for COTA's fixed 16x16 4bpp tiles (W=8, n=128) in native PS1 nibble order.
 *
 * Hook at 0x80027260:
 *   j  cota_dsm_hook
 *   lw $v1, 0xc($t4)
 *
 * Hook at 0x800b417c:
 *   j  pio_upload_tile
 *   nop
 *   (Replaces 11-reg save/restore + LoadImage DMA2 with direct GP0 A0h PIO upload.
 *    Safe on real PS1 & MiSTer FPGA: DrawSync(0) already ran right before Phase 4
 *    0x80062800, and we poll ONLY GPUSTAT bit 26 0x04000000 — NEVER bit 28!)
 *
 * Scratchpad 0x1f800100..0x1f800107: 8-byte row ring (COTA stack starts at 0x1f800400).
 * Output tile buffer: 0x80012d3c (128 bytes; clears chunk-cache tag at 0x8001433c).
 */
        .set    noreorder
        .set    noat
        .globl  cota_dsm_hook, dsm_dec, dsm_decode_to, sent_raw_hook, sent_post_swap, ovl_stage_tile, pio_upload_tile

#define RB 0x0100
#define RAW_CTL_SAVE 0x01e0
#define RAW_TID_SAVE 0x01e4
#define RAW_DST_SAVE 0x01e8
#define SP_STG_CNT   0x01ec
#define SP_SYNCED    0x01f0
#define TILE_BUF_HI 0x8001
#define TILE_BUF_LO 0x2d3c
#ifndef DSX_DEC
#define DSX_DEC 0x80019ac0
#endif

        .text
cota_dsm_hook:
        lw      $a3, 8($t4)             /* blob_va + 8 */
        /* 8MB RAW128 arena fast check (2MB mode: blob_hdr == 0 -> skips in 5 cycles) */
        lui     $t9, 0x8002
        addiu   $t9, $t9, -24736        /* &RAM8_RAW_P1_CTL (0x80019f60) */
        lw      $t0, 0($t9)             /* p1.blob_hdr */
        lw      $t1, 32($t9)            /* p2.blob_hdr */
        beq     $a3, $t0, raw_chk
        nop
        bne     $a3, $t1, no_raw
        addiu   $t9, $t9, 32            /* &RAM8_RAW_P2_CTL (0x80019f80) */
raw_chk:
        sltiu   $at, $v1, 16384
        beqz    $at, no_raw
        lw      $t0, 4($t9)             /* ctl->slot_tbl */
        sll     $t1, $v1, 1
        addu    $t0, $t0, $t1
        lhu     $t2, 0($t0)             /* slot = slot_tbl[tid] */
        lw      $a0, 8($t9)             /* ctl->raw_base (fills load delay) */
        addiu   $t3, $t2, 1
        andi    $t3, $t3, 0xffff
        beqz    $t3, raw_miss           /* 0xFFFF = not yet cached */
        sll     $t2, $t2, 7             /* slot * 128 */
        /* RAW128 HIT: zero decompression AND zero 128B copy! Stage upper-RAM ptr for post-DrawSync upload! */
        lw      $t5, 20($t9)
        addu    $a1, $a0, $t2           /* $a1 = direct upper-RAM 128B tile ptr */
        addiu   $t5, $t5, 1
        sw      $t5, 20($t9)            /* ctl->hits++ */
        lh      $a0, 4($s2)             /* $a0 = vram_slot << 4 */
        lw      $ra, 0($sp)
        j       ovl_stage_tile
        addiu   $sp, $sp, 4

raw_miss:
        lui     $t6, 0x1f80
        sw      $t9, RAW_CTL_SAVE($t6)
        b       norm_dec
        sw      $v1, RAW_TID_SAVE($t6)

no_raw:
        lui     $t6, 0x1f80
        sw      $zero, RAW_CTL_SAVE($t6)

norm_dec:
        lui     $t0, 0x314d
        ori     $t0, $t0, 0x5344        /* 'DSM1' */
        lw      $t1, 0($a3)
        lui     $t8, 0x3148
        ori     $t8, $t8, 0x5344        /* 'DSH1' */
        beq     $t1, $t0, 1f            /* $t7 = 0 for DSM1 */
        move    $t7, $zero
        beq     $t1, $t8, 1f            /* $t7 = 1 for DSH1/DSX */
        ori     $t7, $zero, 1
        /* Neither DSM1 nor DSH1: fall back to Probe's 0x8002726c (whose 0x800273c8 hooks into ovl_stage_tile!) */
        j       0x8002726c
        andi    $t0, $v1, 0x1f

1:      /* DSM1 or DSH1 bank! Decode directly into 8MB RAW128 slot if armed & space available! */
        lui     $t6, 0x1f80
        lw      $t9, RAW_CTL_SAVE($t6)
        nop
        beqz    $t9, 12f
        nop
        lw      $t2, 12($t9)            /* next_slot */
        lw      $t3, 16($t9)            /* max_slots */
        nop
        sltu    $at, $t2, $t3
        beqz    $at, 11f
        lw      $a1, 8($t9)             /* raw_base */
        sll     $t3, $t2, 7
        addu    $a1, $a1, $t3           /* dst = upper-RAM raw slot (ZERO copy!) */
        bal     dsm_decode_to
        sw      $a1, RAW_DST_SAVE($t6)
        /* Publish into slot_tbl & increment next_slot + fills */
        lui     $t6, 0x1f80
        lw      $t9, RAW_CTL_SAVE($t6)
        lw      $v1, RAW_TID_SAVE($t6)
        lw      $a1, RAW_DST_SAVE($t6)
        lw      $t2, 12($t9)            /* next_slot */
        lw      $t0, 4($t9)             /* slot_tbl */
        lw      $t5, 24($t9)            /* fills */
        addiu   $t3, $t2, 1
        sw      $t3, 12($t9)
        addiu   $t5, $t5, 1
        sw      $t5, 24($t9)
        sll     $v1, $v1, 1
        addu    $t0, $t0, $v1
        sh      $t2, 0($t0)             /* slot_tbl[tid] = slot */
        lh      $a0, 4($s2)             /* slot << 4 */
        lw      $ra, 0($sp)
        j       ovl_stage_tile          /* $a1 >= 0x80200000 -> ZERO copy in ovl_stage_tile too! */
        addiu   $sp, $sp, 4

11:     lw      $t5, 28($t9)            /* ctl->overflows++ */
        nop
        addiu   $t5, $t5, 1
        sw      $t5, 28($t9)
12:     /* 2MB mode (or RAW128 full): decode into 0x80012d3c & invalidate chunk tag 0x8001433c */
        lui     $t5, TILE_BUF_HI
        sw      $zero, 0x433c($t5)
        bal     dsm_decode_to
        addiu   $a1, $t5, TILE_BUF_LO
        lh      $a0, 4($s2)
        lui     $a1, TILE_BUF_HI
        addiu   $a1, $a1, TILE_BUF_LO
        lw      $ra, 0($sp)
        j       ovl_stage_tile
        addiu   $sp, $sp, 4

/* Callable single-tile decoder: $a3=blob_hdr, $v1=tid, $a1=128B dst, $t7=(0:DSM1, 1:DSH1).
 * Preserves $s0-$s7, $a3, $sp, $gp. Clobbers $a0-$a2, $v0-$v1, $t0-$t9, $at. */
dsm_decode_to:
        addiu   $sp, $sp, -4
        sw      $ra, 0($sp)
        lw      $t1, 4($a3)             /* index table offset from $a3 */
        srl     $t2, $v1, 3             /* blk = tid >> 3 */
        andi    $t3, $v1, 7             /* rem = tid & 7 */
        sll     $t5, $t2, 2
        sll     $t6, $t2, 3
        addu    $t2, $t5, $t6           /* blk * 12 */
        addu    $t2, $t2, $t1
        addu    $t2, $t2, $a3           /* rec = $a3 + idx_off + blk * 12 */
        lw      $a0, 0($t2)             /* base_stream_offset */
        addiu   $t2, $t2, 4
        addu    $a0, $a0, $a3
        beqz    $t3, 3f
        nop
2:      lbu     $t5, 0($t2)
        addiu   $t2, $t2, 1
        andi    $t5, $t5, 0x7f
        sltiu   $at, $t5, 1             /* 0x80 -> 0 -> 128-byte raw tile! */
        sll     $at, $at, 7
        or      $t5, $t5, $at
        addiu   $t3, $t3, -1
        bnez    $t3, 2b
        addu    $a0, $a0, $t5
3:      lbu     $t8, 0($t2)
        ori     $a2, $zero, 128
        andi    $t9, $t8, 0x80
        bnez    $t9, 34f
        nop
        bnez    $t7, 35f
        nop
        bal     dsm_dec
        nop
        b       355f
        nop
34:     andi    $t8, $t8, 0x7f
        beqz    $t8, 345f
        nop
        bal     cota_fast_rd
        nop
        b       355f
        nop
345:    addiu   $t4, $a1, 128           /* unaligned-safe 128-byte raw copy */
346:    lwl     $t2, 3($a0)
        lwr     $t2, 0($a0)
        addiu   $a0, $a0, 4
        sw      $t2, 0($a1)
        addiu   $a1, $a1, 4
        bne     $a1, $t4, 346b
        nop
        b       355f
        nop
35:     jal     DSX_DEC
        nop
355:    lw      $ra, 0($sp)
        addiu   $sp, $sp, 4
        jr      $ra
        nop

/* ================================================================ Sentinel 8MB RAW128 + Fast Upload
 * 1. sent_raw_hook (hooked at 0x80027030):
 *    NOTE: $v1 arrives from ht_evict_sentinel as (0xFFFF8000 | sent_tid) -> MUST mask & 0x7fff!
 *    HIT  -> zero LZ decompress, zero nibble-swap, direct 0x800b9884 upload from upper RAM!
 *    MISS -> saves ctl/tid in scratchpad and runs stock 0x80027038 LZ + nibble-swap.
 * 2. sent_post_swap (hooked at 0x80027120 with lh $a0, 4($s2) in delay slot):
 *    On 8MB miss, caches the 128B nibble-swapped tile at $a1 into upper RAM, then jumps to 0x800b9884! */
sent_raw_hook:
        lui     $t9, 0x8002
        addiu   $t9, $t9, -24736        /* &RAM8_RAW_P1_CTL (0x80019f60) */
        lui     $a3, 0x5345
        ori     $a3, $a3, 0x4e54        /* 'SENT' */
        lw      $t0, 0($t9)
        lw      $t1, 32($t9)
        beq     $t0, $a3, sent_chk
        andi    $v1, $v1, 0x7fff        /* strip Sentinel 0x8000 sign/flag bits! */
        bne     $t1, $a3, sent_no_raw
        addiu   $t9, $t9, 32
sent_chk:
        sltiu   $at, $v1, 16384
        beqz    $at, sent_no_raw
        lw      $t0, 4($t9)             /* ctl->slot_tbl */
        sll     $t1, $v1, 1
        addu    $t0, $t0, $t1
        lhu     $t2, 0($t0)             /* slot = slot_tbl[tid] */
        lw      $a0, 8($t9)             /* ctl->raw_base */
        addiu   $t3, $t2, 1
        andi    $t3, $t3, 0xffff
        beqz    $t3, sent_miss
        sll     $t2, $t2, 7             /* slot * 128 */
        /* Sentinel RAW128 HIT! */
        lw      $t5, 20($t9)
        addu    $a1, $a0, $t2
        addiu   $t5, $t5, 1
        sw      $t5, 20($t9)            /* ctl->hits++ */
        lh      $a0, 4($s2)
        lw      $ra, 0($sp)
        j       ovl_stage_tile
        addiu   $sp, $sp, 4
sent_miss:
        lui     $t6, 0x1f80
        sw      $t9, RAW_CTL_SAVE($t6)
        b       sent_check_dsm
        sw      $v1, RAW_TID_SAVE($t6)
sent_no_raw:
        lui     $t6, 0x1f80
        sw      $zero, RAW_CTL_SAVE($t6)
sent_check_dsm:
        /* Fast Sentinel DSM1 v3 + fast_rd v3 bank: VA stored at 0x80105EA4 (P1/SEN.BIN +0x258A4) */
        lui     $t0, 0x8010
        lw      $a3, 0x5ea4($t0)
        nop
        andi    $t1, $a3, 3
        bnez    $t1, sent_stock
        srl     $t1, $a3, 16
        ori     $at, $zero, 0x8010
        subu    $t1, $t1, $at
        sltiu   $at, $t1, 7             /* valid P1/SEN.BIN range 0x80100000..0x8016FFFF */
        beqz    $at, sent_stock
        addiu   $a3, $a3, 8             /* skip 8-byte header -> 'DSM1' magic */
        lui     $t0, 0x314d
        ori     $t0, $t0, 0x5344        /* 'DSM1' */
        lw      $t1, 0($a3)
        nop
        beq     $t1, $t0, 1b            /* jump directly into unified DSM1/fast_rd/RAW128 decoder ($t7=0)! */
        move    $t7, $zero
sent_stock:
        lui     $t2, 0x8002
        j       0x80027038
        addiu   $t2, $t2, -15524

sent_post_swap:
        /* $a0 = lh(4($s2)) (from hook delay slot), $a1 = 128B nibble-swapped tile ptr */
        lui     $t6, 0x1f80
        lw      $t9, RAW_CTL_SAVE($t6)
        nop
        beqz    $t9, sent_do_up
        nop
        lw      $t2, 12($t9)            /* next_slot */
        lw      $t3, 16($t9)            /* max_slots */
        nop
        sltu    $at, $t2, $t3
        beqz    $at, sent_ovf
        addiu   $t5, $t2, 1
        sw      $t5, 12($t9)
        lw      $t5, 24($t9)
        lw      $t8, 8($t9)             /* raw_base */
        addiu   $t5, $t5, 1
        sw      $t5, 24($t9)            /* fills++ */
        sll     $t7, $t2, 7
        addu    $t8, $t8, $t7           /* dst in upper RAM */
        move    $t0, $a1                /* keep $a1 intact for 0x800b9884! */
        addiu   $t4, $a1, 128
sent_cp:
        lw      $v0,  0($t0)
        lw      $v1,  4($t0)
        lw      $t1,  8($t0)
        lw      $t3, 12($t0)
        addiu   $t0, $t0, 16
        sw      $v0,  0($t8)
        sw      $v1,  4($t8)
        sw      $t1,  8($t8)
        sw      $t3, 12($t8)
        bne     $t0, $t4, sent_cp
        addiu   $t8, $t8, 16
        lw      $t0, 4($t9)
        lw      $v1, RAW_TID_SAVE($t6)
        nop
        sll     $v1, $v1, 1
        addu    $t0, $t0, $v1
        b       sent_do_up
        sh      $t2, 0($t0)
sent_ovf:
        lw      $t5, 28($t9)
        nop
        addiu   $t5, $t5, 1
        sw      $t5, 28($t9)
sent_do_up:
        lw      $ra, 0($sp)
        addiu   $sp, $sp, 4

/* ================================================================ Staged Tile Upload Helpers
 * Stage decoded 128B tile ($a0 = slot<<4, $a1 = tile_ptr) into 0x800D8000..0x800DC000
 * so ALL tile decoding overlaps with GPU DrawOTag(Frame N-1) BEFORE DrawSync(0)! */
ovl_stage_tile:
        lui     $t6, 0x1f80
        lw      $t0, SP_SYNCED($t6)
        lw      $t1, SP_STG_CNT($t6)
        bnez    $t0, stg_direct
        sltiu   $at, $t1, 120
        beqz    $at, stg_ovf
        lui     $t2, 0x8020
        sltu    $at, $a1, $t2           /* >= 0x80200000 (8MB RAW128) -> ZERO copy! */
        beqz    $at, stg_rec
        move    $t3, $a1
        sll     $t2, $t1, 7
        lui     $t3, 0x8002
        addiu   $t3, $t3, -0x3ca0       /* 0x8001c360 (120 x 128B in freed Sentinel LZ buf, outside OT_A!) */
        addu    $t3, $t3, $t2
        move    $t5, $t3
        addiu   $t4, $a1, 128
stg_cp:
        lw      $v0,  0($a1)
        lw      $v1,  4($a1)
        lw      $t7,  8($a1)
        lw      $t8, 12($a1)
        addiu   $a1, $a1, 16
        sw      $v0,  0($t5)
        sw      $v1,  4($t5)
        sw      $t7,  8($t5)
        sw      $t8, 12($t5)
        bne     $a1, $t4, stg_cp
        addiu   $t5, $t5, 16
stg_rec:
        sll     $t2, $t1, 3
        lui     $t5, 0x8002
        addiu   $t5, $t5, -0x00a0       /* 0x8001ff60 (120 x 8B descriptors up to 0x80020320!) */
        addu    $t5, $t5, $t2
        sw      $a0, 0($t5)
        sw      $t3, 4($t5)
        addiu   $t1, $t1, 1
        jr      $ra
        sw      $t1, SP_STG_CNT($t6)

stg_ovf:
        addiu   $sp, $sp, -16
        sw      $ra, 12($sp)
        sw      $a0,  8($sp)
        sw      $a1,  4($sp)
        jal     OVL_FLUSH
        nop
        lw      $a1,  4($sp)
        lw      $a0,  8($sp)
        lw      $ra, 12($sp)
        addiu   $sp, $sp, 16
stg_direct:
        j       0x800b9884
        nop

/* ================================================================ Ultra-fast scratchpad row-delta decoder v3
 * a0 src: u16 LE rmask (bits 15..0 = rows 0..15) + per-set-row (u8 bmask, literal bytes)
 *         bmask == 0x00 -> instant all-zero row shortcut!
 *         bmask == 0xFF -> instant 8-byte lwl/lwr word-load (zero bit tests)!
 *         else          -> 4-bit nibble skip + unrolled cols 0..7!
 * a1 dst: 4-byte aligned 128-byte tile buffer (16 rows x 8 bytes)
 */
cota_fast_rd:
        lbu     $t0, 0($a0)             /* rmask lo */
        lbu     $t1, 1($a0)             /* rmask hi */
        lui     $t6, 0x1f80
        ori     $t6, $t6, RB            /* scratchpad row buf 0x1f800100 */
        sll     $t1, $t1, 8
        or      $t0, $t0, $t1           /* $t0 = rmask */
        sll     $t0, $t0, 16            /* bit 31 = row 0 */
        sw      $zero, 0($t6)
        sw      $zero, 4($t6)
        move    $t2, $zero
        move    $t3, $zero
        addiu   $a0, $a0, 2
        addiu   $t5, $a1, 128           /* dst_end */
        ori     $t8, $zero, 0xff
fr_row: bgez    $t0, fr_same            /* bit 31 == 0 -> row unchanged! */
        sll     $t0, $t0, 1
        lbu     $t4, 0($a0)             /* bmask */
        addiu   $a0, $a0, 1
        beqz    $t4, fr_zero
        nop
        beq     $t4, $t8, fr_full
        andi    $at, $t4, 0xf0          /* hi nibble: cols 0..3 */
        beqz    $at, fr_lo
        andi    $at, $t4, 0x80
        beqz    $at, 1f
        andi    $at, $t4, 0x40
        lbu     $v1, 0($a0); addiu $a0, $a0, 1; sb $v1, 0($t6)
1:      beqz    $at, 2f
        andi    $at, $t4, 0x20
        lbu     $v1, 0($a0); addiu $a0, $a0, 1; sb $v1, 1($t6)
2:      beqz    $at, 3f
        andi    $at, $t4, 0x10
        lbu     $v1, 0($a0); addiu $a0, $a0, 1; sb $v1, 2($t6)
3:      beqz    $at, 4f
        nop
        lbu     $v1, 0($a0); addiu $a0, $a0, 1; sb $v1, 3($t6)
4:      lw      $t2, 0($t6)
fr_lo:  andi    $at, $t4, 0x0f          /* lo nibble: cols 4..7 */
        beqz    $at, fr_same
        andi    $at, $t4, 0x08
        beqz    $at, 5f
        andi    $at, $t4, 0x04
        lbu     $v1, 0($a0); addiu $a0, $a0, 1; sb $v1, 4($t6)
5:      beqz    $at, 6f
        andi    $at, $t4, 0x02
        lbu     $v1, 0($a0); addiu $a0, $a0, 1; sb $v1, 5($t6)
6:      beqz    $at, 7f
        andi    $at, $t4, 0x01
        lbu     $v1, 0($a0); addiu $a0, $a0, 1; sb $v1, 6($t6)
7:      beqz    $at, 8f
        nop
        lbu     $v1, 0($a0); addiu $a0, $a0, 1; sb $v1, 7($t6)
8:      lw      $t3, 4($t6)
fr_same:
        sw      $t2, 0($a1)             /* fills load delay of lw $t3 when falling through from 8:! */
        sw      $t3, 4($a1)
        addiu   $a1, $a1, 8
        bne     $a1, $t5, fr_row
        nop
        jr      $ra
        nop
fr_full:
        lwl     $t2, 3($a0)
        lwr     $t2, 0($a0)
        lwl     $t3, 7($a0)
        lwr     $t3, 4($a0)
        addiu   $a0, $a0, 8
        sw      $t2, 0($t6)
        b       fr_same
        sw      $t3, 4($t6)
fr_zero:
        sw      $zero, 0($t6)
        sw      $zero, 4($t6)
        move    $t2, $zero
        b       fr_same
        move    $t3, $zero

/* ================================================================ DSM1 v3 single-tile decoder
 * - Row-buffered 0-wait Scratchpad RB[0..7] -> aligned 8-byte sw flush once per row (0 per-byte DRAM writes!)
 * - Zero-copy prev-row runs (RB already holds previous row!)
 * - Inline 1-step 4-entry-aligned xvm_sub mlong when K & 0x8000 (0 loops!), plus canonical fallback
 * a0 src (starts with W byte = 8, then MSB-first bitstream)
 * a1 dst (4-byte aligned 128 bytes)
 * a2 nbytes (128)
 * a3 model
 * Clobbers: a0-a2, v0-v1, t0-t9, at. Preserves: s0-s7, sp, fp, gp, ra.
 */
dsm_dec:
        lbu     $t3, 0($a0)             /* W bytes (8) */
        lbu     $v0, 1($a0)             /* first 32 stream bits, big endian */
        lbu     $v1, 2($a0)
        lbu     $t8, 3($a0)
        lbu     $t9, 4($a0)
        sll     $v0, $v0, 24
        sll     $v1, $v1, 16
        sll     $t8, $t8, 8
        or      $v0, $v0, $v1
        or      $t8, $t8, $t9
        lhu     $t9, 8($a3)             /* sub_off / fallback records offset */
        or      $t0, $v0, $t8
        addiu   $a0, $a0, 5
        addu    $t5, $a1, $a2           /* end of output (dst + 128) */
        addu    $a2, $t9, $a3           /* $a2 = model + sub_off */
        lui     $t2, 0x1f80
        ori     $t2, $t2, RB
        addu    $t6, $t2, $t3           /* &rb[8] */
        addiu   $v0, $zero, -1
        sw      $v0, 0($t2)             /* row 0 prev = 0xff..0xff */
        sw      $v0, 4($t2)
        ori     $t1, $zero, 16
        ori     $t4, $zero, 0xff
        b       msym
        addiu   $t3, $a3, 0xf00

mesc:   srl     $v0, $t0, 24
        sll     $t0, $t0, 8
        addiu   $t1, $t1, -8
        b       mgot + 4
        sll     $v0, $v0, 4

msym:   lbu     $v0, 0($t2)
msym1:  srl     $t8, $t0, 25
        addu    $v0, $v0, $t3
        lbu     $t7, 76($v0)
        andi    $t8, $t8, 0x7e
        addu    $t8, $t8, $a3
        sll     $v0, $t7, 7
        addu    $v0, $v0, $t8
        lh      $v0, 4172($v0)
        addiu   $t2, $t2, 1
mgot:   bltz    $v0, mspecial
        andi    $v1, $v0, 15
        srl     $t4, $v0, 4
        sllv    $t0, $t0, $v1
        subu    $t1, $t1, $v1
        andi    $t3, $v0, 0xf00
        sb      $t4, -1($t2)            /* 0-wait Scratchpad write only! */
        bltz    $t1, mrefill
        addu    $t3, $t3, $a3
mchk:   bne     $t2, $t6, msym1
        lbu     $v0, 0($t2)
mrow:   lw      $v0, -8($t6)            /* Flush completed 8-byte row from Scratchpad -> DRAM! */
        lw      $t7, -4($t6)
        addiu   $t2, $t6, -8
        sw      $v0, 0($a1)
        sw      $t7, 4($a1)
        addiu   $a1, $a1, 8
        bne     $a1, $t5, msym
        nop
dret:   jr      $ra
        nop

mrefill:
        lbu     $v0, 0($a0)
        lbu     $v1, 1($a0)
        subu    $t9, $zero, $t1
        sll     $v0, $v0, 8
        or      $v0, $v0, $v1
        sllv    $v0, $v0, $t9
        or      $t0, $t0, $v0
        addiu   $a0, $a0, 2
        bne     $t2, $t6, msym
        addiu   $t1, $t1, 16
        b       mrow
        nop

mspecial:
        sll     $t9, $v0, 17
        bltz    $t9, mlong
        sll     $t9, $v0, 19
        sllv    $t0, $t0, $v1
        bltz    $t9, mesc
        subu    $t1, $t1, $v1
        srl     $t8, $v0, 3
        andi    $t8, $t8, 0x3e
        addu    $t8, $t8, $a3
        lhu     $t8, 12($t8)
        addiu   $t2, $t2, -1
        b       mseg
        andi    $at, $v0, 0x2000

mseg:   subu    $v1, $t6, $t2
        sltu    $v0, $t8, $v1
        beqz    $v0, 1f
        subu    $t9, $t8, $v1
        move    $v1, $t8
        move    $t9, $zero
1:      addu    $t7, $t2, $v1
        beqz    $at, mcopy
        nop
mfill:  sb      $t4, 0($t2)
        addiu   $t2, $t2, 1
        bne     $t2, $t7, mfill
        nop
        b       mwrap
        nop
mcopy:  /* Prev-row copy: RB[$t2..$t7-1] already holds previous row bytes -> ZERO copy! */
        move    $t2, $t7
        lbu     $t4, -1($t2)

mwrap:  bne     $t2, $t6, 6f
        move    $t8, $t9
        lw      $v0, -8($t6)
        lw      $t7, -4($t6)
        addiu   $t2, $t6, -8
        sw      $v0, 0($a1)
        sw      $t7, 4($a1)
        addiu   $a1, $a1, 8
        beq     $a1, $t5, dret
        nop
6:      bnez    $t8, mseg
        andi    $t3, $t4, 0xf0
        sll     $t3, $t3, 4
        bltz    $t1, mrefill
        addu    $t3, $t3, $a3
        b       msym
        nop

/* Inline 1-step 4-entry-aligned xvm_sub mlong (K & 0x8000) + legacy canonical fallback */
mlong:  srl     $t8, $v0, 11
        lhu     $t9, 10($a3)
        andi    $t8, $t8, 7
        andi    $at, $t9, 0x8000
        beqz    $at, mlong_canon
        addiu   $t8, $t8, 24            /* s = (8 - b) + 24 = 32 - b */
        sll     $t9, $t0, 6
        srlv    $t9, $t9, $t8           /* idx = (buf << 6) >> (32 - b) */
        andi    $v0, $v0, 0x7ff         /* j >> 2 */
        sll     $v0, $v0, 2             /* j */
        addu    $v0, $v0, $t9           /* j + idx */
        sll     $v0, $v0, 1
        addu    $v0, $v0, $a2           /* model + sub_off + 2*(j + idx) */
        lh      $v0, 0($v0)
        b       mgot
        nop

mlong_canon:
        sll     $t9, $t7, 5
        addu    $t9, $t9, $a2
        lw      $v0, 0($t9)
        lw      $v1, 4($t9)
        srl     $t8, $t0, 20
        andi    $at, $v0, 0xffff
        sltu    $at, $t8, $at
        bnez    $at, mlf
        ori     $t7, $zero, 5
        andi    $at, $v1, 0xffff
        sltu    $at, $t8, $at
        move    $v0, $v1
        bnez    $at, mlf
        ori     $t7, $zero, 4
1:      lw      $v0, 8($t9)
        addiu   $t9, $t9, 4
        andi    $at, $v0, 0xffff
        sltu    $at, $t8, $at
        beqz    $at, 1b
        addiu   $t7, $t7, -1
mlf:    sra     $v0, $v0, 16
        srlv    $t8, $t8, $t7
        sll     $t8, $t8, 1
        addu    $v0, $v0, $t8
        addu    $v0, $v0, $a3
        lh      $v0, 0($v0)
        b       mgot
        nop

/* ================================================================ Direct GP0 0xA0 PIO 16x16 4bpp Tile Upload
 * Hooked at 0x800B9884 (replaces slow PsyQ LoadImage DMA2 setup per 128B tile — ~10x faster!).
 * Input:  $a0 = vram_slot << 4, $a1 = 4-byte-aligned 128B tile ptr.
 * Clobbers ONLY: $v0, $v1, $a0, $a1, $a2, $t0, $t1, $t2, $t3, $at. Preserves $s0-$s7, $t4-$t9, $gp, $sp, $ra.
 * 100% Real-PS1 / PSIO / MiSTer FPGA safe: waits DMA2 idle + polls ONLY GPUSTAT bit 26 (NEVER bit 28!). */
pio_upload_tile:
        ori     $v0, $zero, 0xbc00
        addu    $a0, $a0, $v0
        srl     $v0, $a0, 12
        andi    $v1, $v0, 0xff
        sltiu   $at, $v1, 32
        beqz    $at, 9f
        andi    $v0, $a0, 0xf00
        srl     $a2, $v0, 6             /* dx = slot_x_nib * 4 halfwords */
        andi    $a0, $a0, 0xf0          /* dy = slot_y_nib * 16 rows */
        sll     $v1, $v1, 1
        lui     $at, 0x800c
        addu    $at, $at, $v1
        lhu     $v0, 0x78c4($at)        /* page_x */
        lhu     $v1, 0x7904($at)        /* page_y */
        lui     $t0, 0x1f80
        addu    $v0, $v0, $a2           /* x */
        addu    $v1, $v1, $a0           /* y */
        sll     $v1, $v1, 16
        or      $v1, $v1, $v0           /* (y << 16) | x */
        lui     $t2, 0x0100             /* D2_CHCR bit 24: DMA2 busy */
0:      lw      $t1, 0x10a8($t0)
        nop
        and     $t1, $t1, $t2
        bnez    $t1, 0b
        nop
        lui     $t2, 0x0400             /* GPUSTAT bit 26: ready for cmd */
        lw      $t1, 0x1814($t0)
        nop
        and     $t1, $t1, $t2
        beqz    $t1, 0b
        lui     $t2, 0x0100             /* reload D2_CHCR mask for retry/recheck */
        /* Mask IRQs atomically (~4 us) so VBlank/DMA2 IRQ cannot interleave GP0 commands! */
        mfc0    $a2, $12
        addiu   $t3, $zero, -2
        and     $t3, $a2, $t3
        mtc0    $t3, $12
        nop
        nop
        /* Re-verify DMA2 idle & GPUSTAT bit 26 in case an IRQ fired right before mtc0! */
        lw      $t1, 0x10a8($t0)
        nop
        and     $t1, $t1, $t2
        bnez    $t1, 3f
        lui     $t2, 0x0400
        lw      $t1, 0x1814($t0)
        nop
        and     $t1, $t1, $t2
        beqz    $t1, 3f
        lui     $t3, 0x0400             /* GP1(04h)=0: DMA direction OFF (PIO mode) */
        sw      $t3, 0x1814($t0)
        lui     $t3, 0xa000             /* GP0 0xA0000000: CPU->VRAM blit */
        sw      $t3, 0x1810($t0)
        sw      $v1, 0x1810($t0)        /* (y << 16) | x */
        lui     $t3, 0x0010
        ori     $t3, $t3, 4             /* h=16, w=4 halfwords (16x16 4bpp = 32 words) */
        sw      $t3, 0x1810($t0)
        addiu   $t2, $a1, 128
2:      lw      $v0,  0($a1)
        lw      $v1,  4($a1)
        lw      $t1,  8($a1)
        lw      $t3, 12($a1)
        addiu   $a1, $a1, 16
        sw      $v0, 0x1810($t0)
        sw      $v1, 0x1810($t0)
        sw      $t1, 0x1810($t0)
        bne     $a1, $t2, 2b
        sw      $t3, 0x1810($t0)
        mtc0    $a2, $12                /* restore SR immediately! */
        nop
9:      jr      $ra
        nop
3:      mtc0    $a2, $12                /* IRQ snuck in -> restore SR and retry poll! */
        b       0b
        lui     $t2, 0x0100
