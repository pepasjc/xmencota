/* 2 MB "chase the DMA" OT build for X-Men: COTA PS1 (SLUS_000.44).
 *
 * Lives at ADDR_CHASE = 0x80019940 (the retired DSX decoder's 824 B; DSX/DSH1 banks are never built:
 * restore_all.py fails instead of falling back to DSX, and tests/test_build.py asserts every bank is DSM1).
 *
 * Problem (docs/perf_2mb.md): on 2 MB there is one OT buffer (OT_A prims 0x800CD1B0..0x800DC6C0), so the
 * OT of frame N+1 could only be built after DrawSync(frame N): GPU draw (~11 ms) + OT build (~7.6 ms) ran
 * back to back and heavy scenes (Sentinel) dropped to ~41 FPS.  8 MB double-buffers the OT (OT_B).
 *
 * Fix: frame N's OT is a linked list in strictly increasing addresses (every emitter appends at prim_ptr),
 * so while DMA2 streams it to the GPU, everything below D2_MADR has already been copied out.  The 11 OT
 * builder calls of a frame (8 SprOT priority passes + BG1/BG2/BG3, called from 0x800B47A8) are wrapped:
 *   1. wait until DMA2 has consumed enough of frame N for this call (prediction = bytes the same call
 *      emitted last frame + 1 KB), or until DMA2 is idle (then the whole OT_A is free);
 *   2. set SP_OT_LIMIT = D2_MADR - 128 (all emitters already check SP_OT_LIMIT and refuse past it);
 *   3. call the emitter; if it may have refused a primitive (prim_ptr within 64 B of the limit),
 *      wait for DMA2 idle, restore the OT state saved before the call, and run the call again with the
 *      full limit (emitter calls are pure functions of game state -> identical primitives).
 * chase_final (at the ex_ach render hook call) waits for DMA2 idle before the OSD/HUD prims and the flush.
 *
 * Active only when SP_DBOT_ACT == 2 (set by ovl_b49b0 for 2 MB battle frames, which also defers
 * DrawSync + palette/tile uploads to the flush like 8 MB DBOT); otherwise every wrapper tail-jumps to its
 * emitter unchanged (8 MB OT_B frames, menus, pauses, the >54.8 KB OT DrawSync fallback).
 */
        .set    noreorder
        .set    noat
        .text
        .globl  dsx_absent, chase_sprot, chase_bg1, chase_bg2, chase_bg3, chase_final

#ifndef EX_ENTRY
#define EX_ENTRY 0x80021c64
#endif
#define SP_OT_LIMIT  0x0160
#define SP_DBOT_ACT  0x0168
#define D2_MADR      0x10a0
#define D2_CHCR      0x10a8
#define A_LIMIT_HI   0x800e
#define A_LIMIT_LO   -0x3940            /* 0x800dc6c0 */
#define MARGIN       1024               /* extra room over last frame's bytes for this call */
#define SAFE         128                /* never write within 128 B below D2_MADR */
/* chase_data offsets */
#define D_PRED   0                      /* u32[11] bytes emitted last frame per call */
#define D_RA     44
#define D_TGT    48
#define D_SLOT   52
#define D_P0     56
#define D_TAIL   60
#define D_TAILW  64
#define D_NZ     68
#define D_TPI    72
#define D_TPW    76

/* Must stay first: DSX_DEC (=ADDR_CHASE) for cota_dsm.S's dead DSH1 path. */
dsx_absent:
        jr      $ra
        nop

chase_sprot:                            /* SprOT pass, priority $s0 = 0..0xE000 -> slot 0..7 */
        lui     $t0, 0x8001
        ori     $t0, $t0, 0x2014
        b       chase_common
        srl     $t1, $s0, 13
chase_bg1:
        lui     $t0, 0x8001
        b       chase_common
        ori     $t1, $zero, 8
chase_bg2:
        lui     $t0, 0x8001
        ori     $t0, $t0, 0x1384
        b       chase_common
        ori     $t1, $zero, 9
chase_bg3:
        lui     $t0, 0x8001
        ori     $t0, $t0, 0x089c
        b       chase_common
        ori     $t1, $zero, 10

/* $t0 = emitter, $t1 = slot. Emitters read only $s0 + globals; $s*, $fp, $gp, $sp are never touched here. */
chase_common:
        lui     $at, 0x1f80
        lw      $v0, SP_DBOT_ACT($at)
        addiu   $v1, $zero, 2
        bne     $v0, $v1, pass
        lui     $t9, %hi(chase_data)
        addiu   $t9, $t9, %lo(chase_data)
        sw      $ra, D_RA($t9)
        sw      $t0, D_TGT($t9)
        sll     $t1, $t1, 2
        sw      $t1, D_SLOT($t9)
        addu    $t2, $t9, $t1
        lw      $t2, D_PRED($t2)
        lui     $t3, 0x800d
        lw      $t4, -0x55c0($t3)       /* prim_ptr */
        addiu   $t2, $t2, MARGIN
        addu    $t5, $t4, $t2           /* need room up to here */
        lui     $t6, A_LIMIT_HI
        addiu   $t6, $t6, A_LIMIT_LO    /* default: whole OT_A */
cw_wait:
        lw      $v1, D2_CHCR($at)
        lui     $a0, 0x0100
        and     $a0, $v1, $a0
        beqz    $a0, cw_go              /* DMA2 idle: frame N fully consumed */
        srl     $a1, $v1, 9
        andi    $a1, $a1, 3
        xori    $a1, $a1, 2
        bnez    $a1, cw_wait            /* DMA2 busy but not a linked list: wait */
        lw      $v0, D2_MADR($at)
        lui     $a1, 0x8000
        or      $v0, $v0, $a1
        sltu    $a2, $v0, $t6
        beqz    $a2, cw_wait            /* MADR not inside OT_A: wait */
        addiu   $v0, $v0, -SAFE
        sltu    $a2, $v0, $t5
        bnez    $a2, cw_wait            /* not enough consumed yet */
        nop
        move    $t6, $v0
cw_go:
        sw      $t6, SP_OT_LIMIT($at)
        lw      $t7, -0x55ec($t3)       /* prev_tail */
        lw      $t8, -0x55e0($t3)       /* OT_NONZERO */
        lw      $v0, -0x5694($t3)       /* cur_tpage_idx */
        lw      $v1, -0x5698($t3)       /* cur_tpage_word */
        lw      $a0, 0($t7)             /* prev_tail tag word (the call links into it) */
        sw      $t4, D_P0($t9)
        sw      $t7, D_TAIL($t9)
        sw      $t8, D_NZ($t9)
        sw      $v0, D_TPI($t9)
        sw      $v1, D_TPW($t9)
        jalr    $t0
        sw      $a0, D_TAILW($t9)
        lui     $t9, %hi(chase_data)
        addiu   $t9, $t9, %lo(chase_data)
        lui     $at, 0x1f80
        lw      $t6, SP_OT_LIMIT($at)
        lui     $t3, 0x800d
        lw      $t4, -0x55c0($t3)
        lui     $a2, A_LIMIT_HI
        addiu   $a2, $a2, A_LIMIT_LO
        beq     $t6, $a2, cw_done       /* ran with the whole OT_A: nothing to check */
        addiu   $t5, $t4, 64
        sltu    $a3, $t6, $t5
        beqz    $a3, cw_done            /* stayed > 64 B below the limit: nothing refused */
        nop
        /* Possibly refused a primitive: wait for DMA2 idle, restore the OT state, run the call again. */
        lui     $a1, 0x0100
1:      lw      $a0, D2_CHCR($at)
        nop
        and     $a0, $a0, $a1
        bnez    $a0, 1b
        nop
        sw      $a2, SP_OT_LIMIT($at)
        lw      $t4, D_P0($t9)
        lw      $t7, D_TAIL($t9)
        lw      $t8, D_NZ($t9)
        lw      $v0, D_TPI($t9)
        lw      $v1, D_TPW($t9)
        lw      $a0, D_TAILW($t9)
        sw      $t4, -0x55c0($t3)
        sw      $t7, -0x55ec($t3)
        sw      $t8, -0x55e0($t3)
        sw      $v0, -0x5694($t3)
        sw      $v1, -0x5698($t3)
        sw      $a0, 0($t7)
        lw      $t0, D_TGT($t9)
        nop
        jalr    $t0
        nop
        lui     $t9, %hi(chase_data)
        addiu   $t9, $t9, %lo(chase_data)
        lui     $t3, 0x800d
        lw      $t4, -0x55c0($t3)
cw_done:
        lw      $t5, D_P0($t9)
        lw      $t1, D_SLOT($t9)
        subu    $t5, $t4, $t5
        addu    $t1, $t9, $t1
        sw      $t5, D_PRED($t1)
        lw      $ra, D_RA($t9)
        nop
        jr      $ra
        nop
pass:
        jr      $t0                     /* plain tail call: emitter returns straight to 0x800B47A8 */
        nop

/* Replaces `jal ex_ach_render_hook` at 0x800B4A3C ($a0 = 0 set in its delay slot is preserved). */
chase_final:
        lui     $at, 0x1f80
        lw      $v0, SP_DBOT_ACT($at)
        addiu   $v1, $zero, 2
        bne     $v0, $v1, 2f
        lui     $t0, 0x0100
1:      lw      $v0, D2_CHCR($at)
        nop
        and     $v0, $v0, $t0
        bnez    $v0, 1b
        nop
        lui     $v1, A_LIMIT_HI
        addiu   $v1, $v1, A_LIMIT_LO
        sw      $v1, SP_OT_LIMIT($at)   /* OSD/HUD prims + flush get the whole OT_A */
2:      j       EX_ENTRY
        nop

        .align  2
chase_data:
        .space  80
