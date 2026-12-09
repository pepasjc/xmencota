/* In-place Turbo SprListBuild inner loops for X-Men: COTA PS1 (SLUS_000.44).
 *
 * Replaces Probe's bloated GCC -O0 tile loops with register-cached loops + inlined 4096-bucket HT probes:
 *   1. .sl_sent @ 0x800260F0 (limit 440 B -> 0x800262A8): Sentinel sprite grid (eliminates 12B stack push/pop
 *      per tile, hoists column X-clip check, eliminates 5x per-tile ($s4) reloads, inlines HT probe!).
 *   2. .sl_norm @ 0x80026B00 (limit 276 B -> 0x80026C14): Standard 12-fighter sprite rows (keeps x, dx, y,
 *      attr, limit, HT_BASE, vram_used in registers, eliminates per-tile ($s4) RMW, inlines HT probe!).
 *
 * ZERO extra RAM used — lives 100% in-place!
 */
        .set    noreorder
        .set    noat

#define HT_BASE_HI  0x8001
#define HT_BASE_LO  0x4360

/* ================================================================ 1. TURBO SENTINEL SPRLISTBUILD
 * In-place at 0x800260F0..0x800262A8 (440 B).
 * Entry: $s2 = draw_ptr, $s4 = sent_state, $t6 = x, $t7 = y, 0($sp) = saved $ra. */
        .section .sl_sent, "ax"
        .globl  turbo_sl_sent
turbo_sl_sent:
        addiu   $sp, $sp, -32
        sw      $s3, 28($sp)
        sw      $s5, 24($sp)
        sw      $s7, 20($sp)
        sw      $t1, 16($sp)
        sw      $t3, 12($sp)
        sw      $t4,  8($sp)
        sw      $t8,  4($sp)
        sw      $a0,  0($sp)

        lw      $s0, 12($s4)            /* mask_ptr (scratchpad 0x1f800040) */
        lui     $s1, HT_BASE_HI
        addiu   $s1, $s1, HT_BASE_LO    /* HT_BASE = 0x80014360 */
        lui     $s3, 0x8003
        addiu   $s3, $s3, -15576        /* draw_limit = 0x8003c328 */
        lhu     $s5, 28($s4)            /* sent_tid */
        lhu     $s6, 30($s4)            /* chunk_tid */
        lw      $s7, 52($s4)            /* attr */
        lh      $t0,  4($s4)            /* dy_step */
        lui     $t1, 0x800e
        addiu   $t1, $t1, -0x5500       /* vram_used = 0x800dab00 (outside live OT!) */
        lw      $t2, 56($s4)            /* nx (cols) */
        lw      $t3, 60($s4)            /* ny_init (rows) */
        move    $t4, $t7                /* y_init */
        ori     $t8, $zero, 0x0210      /* tile size word */
        ori     $s5, $s5, 0x8000        /* key = 0x8000 | sent_tid */

sls_col:
        move    $t7, $t4                /* y = y_init */
        move    $t9, $t3                /* y_cnt = ny_init */
        andi    $a0, $t6, 0x3ff         /* x_masked */
        addiu   $at, $a0, -64
        sltiu   $at, $at, 368
        beqz    $at, sls_offcol         /* entire column offscreen! */
        nop

sls_row:
        slt     $at, $s2, $s3
        beqz    $at, sls_colend
        lb      $v0, 0($s0)             /* mask byte (0 = opaque) */
        addiu   $s0, $s0, 1             /* fills load delay for $v0! */
        bnez    $v0, sls_next
        addiu   $s6, $s6, 1             /* chunk_tid++ (always!) */

        andi    $v0, $t7, 0x3ff         /* y_masked */
        sltiu   $at, $v0, 240
        beqz    $at, sls_clip
        /* Inline 2048-bucket HT probe on $s5: h = (((k << 5) - k) ^ (k >> 6)) & 0x7ff */
        sll     $v1, $s5, 5
        subu    $v1, $v1, $s5
        srl     $at, $s5, 6
        xor     $v1, $v1, $at
        andi    $v1, $v1, 0x7ff
1:      sll     $at, $v1, 2
        addu    $at, $s1, $at
        lw      $t5, 0($at)
        nop
        andi    $at, $t5, 0xffff
        beq     $at, $s5, sls_hit
        xori    $at, $at, 0xffff
        beqz    $at, sls_go_miss
        addiu   $v1, $v1, 1
        b       1b
        andi    $v1, $v1, 0x7ff

sls_go_miss:
        j       sls_miss_cold
        nop

sls_hit:
        srl     $t5, $t5, 16            /* vram_slot */
        addu    $at, $t1, $t5
        ori     $v1, $zero, 1
        sb      $v1, 0($at)             /* vram_used[slot] = 1 */
        sh      $a0, 0($s2)
        sh      $v0, 2($s2)
        sh      $t8, 6($s2)
        sh      $s7, 8($s2)
        sll     $t5, $t5, 4
        sh      $t5, 4($s2)
        addiu   $s2, $s2, 10

sls_clip:
        addiu   $s5, $s5, 1             /* sent_tid++ */
sls_next:
        addiu   $t9, $t9, -1
        bnez    $t9, sls_row
        addu    $t7, $t7, $t0           /* y += dy_step */

sls_colend:
        lh      $v0, 0($s4)             /* dx_step */
        addiu   $t2, $t2, -1
        bnez    $t2, sls_col
        addu    $t6, $t6, $v0           /* x += dx_step */

        lw      $a0,  0($sp)
        lw      $t8,  4($sp)
        lw      $t4,  8($sp)
        lw      $t3, 12($sp)
        lw      $t1, 16($sp)
        lw      $s7, 20($sp)
        lw      $s5, 24($sp)
        lw      $s3, 28($sp)
        lw      $ra, 32($sp)
        addiu   $sp, $sp, 36            /* pops our 32B + caller's 4B ($ra)! */
        jr      $ra
        nop

sls_offcol:
        /* Offscreen X column: advance mask_ptr, chunk_tid (+ny), sent_tid (+count of zero bytes)! */
        slt     $at, $s2, $s3
        beqz    $at, sls_colend
        lb      $v0, 0($s0)
        addiu   $s0, $s0, 1
        sltiu   $v0, $v0, 1             /* 1 if mask==0, else 0 */
        addu    $s5, $s5, $v0
        addiu   $t9, $t9, -1
        bnez    $t9, sls_offcol
        addiu   $s6, $s6, 1
        b       sls_colend
        nop


/* ================================================================ 2. TURBO NORMAL FIGHTER SPRLISTBUILD
 * In-place at 0x80026B00..0x80026C14 (276 B).
 * Entry (from 0x80026afc): $t5 = x_start, $t8 = nx, $t9 = ny, $v1 = row_start_tid, $s2 = draw_ptr, $s4 = state.
 * Exits directly to 0x80026C14 (restoring $t8, $t9 from stack). */
        .section .sl_norm, "ax"
        .globl  turbo_sl_norm
turbo_sl_norm:
        addiu   $sp, $sp, -8
        sw      $t8, 4($sp)
        sw      $t9, 0($sp)

        move    $t0, $t5                /* x = x_start */
        lw      $t1, 24($s4)            /* dx */
        lw      $t2, 12($s4)            /* y */
        lw      $t3, 36($s4)            /* attr */
        lui     $s0, HT_BASE_HI
        addiu   $s0, $s0, HT_BASE_LO    /* HT_BASE = 0x80014360 */
        lui     $s1, 0x800e
        addiu   $s1, $s1, -0x5500       /* vram_used = 0x800dab00 (outside live OT!) */
        lui     $t6, 0x8003
        addiu   $t6, $t6, -15576        /* draw_limit = 0x8003c328 */
        ori     $t7, $zero, 0x0210

sln_lp:
        slt     $at, $s2, $t6
        beqz    $at, sln_end
        andi    $v0, $t0, 0x3ff
        addiu   $v0, $v0, -64
        sltiu   $at, $v0, 368
        beqz    $at, sln_next
        andi    $t9, $v1, 0xffff        /* key = tid & 0xffff */
        /* Inline 2048-bucket HT probe: h = (((k << 5) - k) ^ (k >> 6)) & 0x7ff */
        sll     $v0, $t9, 5
        subu    $v0, $v0, $t9
        srl     $at, $t9, 6
        xor     $v0, $v0, $at
        andi    $v0, $v0, 0x7ff
1:      sll     $at, $v0, 2
        addu    $at, $s0, $at
        lw      $t5, 0($at)
        nop
        andi    $at, $t5, 0xffff
        beq     $at, $t9, sln_hit
        xori    $at, $at, 0xffff
        beqz    $at, sln_go_miss
        addiu   $v0, $v0, 1
        b       1b
        andi    $v0, $v0, 0x7ff

sln_go_miss:
        j       sln_miss_cold
        nop

sln_hit:
        srl     $t5, $t5, 16            /* vram_slot */
        addu    $at, $s1, $t5
        ori     $v0, $zero, 1
        sb      $v0, 0($at)             /* vram_used[slot] = 1 */
        sh      $t0, 0($s2)
        sh      $t2, 2($s2)
        sh      $t7, 6($s2)
        sh      $t3, 8($s2)
        sll     $t5, $t5, 4
        sh      $t5, 4($s2)
        addiu   $s2, $s2, 10

sln_next:
        addu    $t0, $t0, $t1           /* x += dx */
        addiu   $t8, $t8, -1
        bnez    $t8, sln_lp
        addiu   $v1, $v1, 1             /* tid++ */

sln_end:
        lw      $t9, 0($sp)
        lw      $t8, 4($sp)
        j       0x80026c14
        addiu   $sp, $sp, 8


/* ================================================================ 3. COLD MISS HANDLERS
 * Placed in freed ADDR_SPROT cave @ 0x80019E00..0x80019F40 (320 B). */
        .section .sl_cold, "ax"
sls_miss_cold:
        lui     $v1, 0x8002
        lw      $t5, 0x0360($v1)        /* q = *(0x80020360) */
        lui     $at, 0x800e
        addiu   $at, $at, -0x3ac0       /* q_limit = 0x800dc540 (248 x 24B from 0x800dae00) */
        slt     $at, $t5, $at
        beqz    $at, 1f
        nop
        sh      $a0, 0($s2)
        sh      $v0, 2($s2)
        sh      $t8, 6($s2)
        sh      $s7, 8($s2)
        sw      $s2, 0($t5)
        lui     $at, 0xffff
        or      $at, $at, $s5           /* 0xffff8000 | sent_tid */
        sw      $at, 4($t5)
        lw      $at, 20($s4)            /* chunk_src */
        addiu   $v0, $s6, -1            /* pre-increment chunk_tid! (fills load delay) */
        sw      $at, 8($t5)
        lw      $at, 24($s4)            /* base_tid */
        sw      $v0, 20($t5)            /* fills load delay for $at */
        sw      $at, 12($t5)
        lw      $at, 16($s4)            /* chunk_tag */
        addiu   $s2, $s2, 10            /* fills load delay for $at */
        sw      $at, 16($t5)
        addiu   $t5, $t5, 24
        sw      $t5, 0x0360($v1)
1:      j       sls_clip
        nop

sln_miss_cold:
        lui     $t9, 0x8002
        lw      $t5, 0x0360($t9)        /* q = *(0x80020360) */
        lui     $at, 0x800e
        addiu   $at, $at, -0x3ac0       /* q_limit = 0x800dc540 (248 x 24B from 0x800dae00) */
        slt     $at, $t5, $at
        beqz    $at, 2f
        nop
        sh      $t0, 0($s2)
        sh      $t2, 2($s2)
        sh      $t7, 6($s2)
        sh      $t3, 8($s2)
        sw      $s2, 0($t5)
        sw      $v1, 4($t5)
        lw      $s6, 56($s4)            /* bank_ptr */
        lw      $v0, 52($s4)            /* base_tid */
        sw      $s6, 8($t5)
        subu    $v0, $v1, $v0           /* local_tid */
        sw      $v0, 12($t5)
        addiu   $s2, $s2, 10
        addiu   $t5, $t5, 24
        sw      $t5, 0x0360($t9)
2:      j       sln_next
        nop
