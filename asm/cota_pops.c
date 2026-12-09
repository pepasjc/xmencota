/* cota_pops.c: PS2 / PS3 safe paths for COTA's custom GPU timing hooks (PS2 POPS = POPStarter / OPL, PS2 hardware
 * PS1 mode, PS3 ps1_netemu).
 *
 * Built when COTA_POPS names at least one gate (tools/cota_patch_exe.py pops_gates()).  The release build has the
 * POPS profile (COTA_POPS unset = flip, sync, pio, card, ach); COTA_POPS=none leaves these hooks out.  On a PS1 /
 * MiSTer / emulator with a PS1 BIOS every stub takes the custom hook, so the game behaves as without them.
 * Each stub sits in front of one custom hook and, on a safe host (tools/cota_host.S cota_safe_host: COP0 PRid 0x200 =
 * PS2 POPS, or BIOS date word 0xBFC00100 >= 0x20010000 = PS2 / PS3 PS1-mode ROM), takes the stock SLUS_000.44 path
 * instead; otherwise it tail-jumps to the custom hook.
 * COTA_FORCE_POPS (test variant) takes the safe path on every host, so Beetle scenario tests run it.
 *
 *   POPS_FLIP  0x800B99FC  VBlank flip: stock "flip when swap_pending" instead of ovl_vblank's
 *                          D2_CHCR idle + GPUSTAT bit 26 + DrawSync(1) guard (tools/cota_overlap.S).
 *   POPS_SYNC  0x800B49B0  stock fast_palup + DrawSync(0) + swap_pending every frame (ovl_b49b0's own
 *                          non-battle path): no deferred DrawSync, no staged tiles, no 2 MB chase-the-DMA
 *                          (SP_DBOT_ACT = 0), no 8 MB OT_B.
 *              0x800203D0  the stock DrawSync(0) before the sprite decode, removed for the CPU/GPU overlap.
 *   POPS_PIO   0x800B9884  stock LoadImage (DMA2) tile upload instead of pio_upload_tile (GP0 0xA0 by the CPU
 *                          with IRQs masked, GP1(04h) = 0).
 *   POPS_CARD / POPS_OSD / POPS_ACH   C gates in common/ex_ach/ex_ach.c (no memory card I/O / no OSD draw at all /
 *                          no achievements: no checks, no unlocks, no popups, the ACHIEVEMENTS page says not available).
 */
#include <stdint.h>

#ifdef PSX_HOST_FORCE_POPS
/* every host takes the safe path */
#define SAFE_HOST_TEST_NOT(lbl) ""
#else
/* branch to lbl when NOT on a safe host (cota_safe_host returns $v0 = 0).  Same size as the old PRid-only test
 * (5 words: .main and .fdx are nearly full).  $ra rides in $t9 across the call; clobbers $v0, $v1, $t9, all dead
 * at every hooked entry (function entries / call sites); $a0..$a3 are kept. */
#define SAFE_HOST_TEST_NOT(lbl) \
    "   move  $t9, $ra\n" \
    "   jal   cota_safe_host\n" \
    "   nop\n" \
    "   beqz  $v0, " lbl "\n" \
    "   move  $ra, $t9\n"
#endif

#define XSTR(x) #x
#define STR(x) XSTR(x)

__asm__(
"   .section .text.pops, \"ax\"\n"
"   .set push\n"
"   .set noreorder\n"
"   .set noat\n"
#ifdef POPS_FLIP
/* 0x800B99FC: j pops_vblank (VBlank callback; $ra = libetc's, nothing saved yet) */
"   .globl pops_vblank\n"
"pops_vblank:\n"
SAFE_HOST_TEST_NOT("1f")
"   lw    $v0, 260($gp)\n"          /* stock 0x800B99FC: swap_pending */
"   j     0x800b9a04\n"             /* stock: beqz $v0 -> no flip; sw $ra in its delay slot; flip */
"   addiu $sp, $sp, -24\n"          /* stock 0x800B9A00 */
"1: j     " STR(OVL_VBLANK) "\n"
"   nop\n"
#endif
#ifdef POPS_SYNC
/* 0x800B49B0: jal pops_b49b0 (in the .fdx cave's spare bytes: .main is nearly full) */
"   .section .text.fdx_pops, \"ax\"\n"
"   .globl pops_b49b0\n"
"pops_b49b0:\n"
SAFE_HOST_TEST_NOT("2f")
"   lui   $t0, 0x1f80\n"
"   lw    $t1, 0x160($t0)\n"        /* SP_OT_LIMIT, set on frame 0 as ovl_b49b0 does */
"   nop\n"
"   bnez  $t1, 1f\n"
"   lui   $at, 0x800e\n"
"   addiu $at, $at, -0x3940\n"
"   sw    $at, 0x160($t0)\n"
"1: addiu $sp, $sp, -8\n"
"   j     " STR(OVL_B49B0_STOCK) "\n"  /* ovl_b49b0's stock path: SP_DBOT_ACT = 0, synced, palup, DrawSync(0) */
"   sw    $ra, 4($sp)\n"
"2: j     " STR(OVL_B49B0) "\n"
"   nop\n"
"   .section .text.pops, \"ax\"\n"
/* 0x800203D0: jal pops_drawsync (stock: jal DrawSync; li $a0, 0) */
"   .globl pops_drawsync\n"
"pops_drawsync:\n"
SAFE_HOST_TEST_NOT("1f")
"   j     0x800baa20\n"
"   move  $a0, $zero\n"
"1: jr    $ra\n"
"   nop\n"
#endif
#ifdef POPS_PIO
/* 0x800B9884: j pops_tile ($a0 = vram_slot << 4, $a1 = 128 B tile) */
"   .globl pops_tile\n"
"pops_tile:\n"
SAFE_HOST_TEST_NOT("1f")
"   addiu $sp, $sp, -0x20\n"        /* stock 0x800B9884 */
"   j     0x800b988c\n"             /* stock LoadImage path */
"   sw    $ra, 0x18($sp)\n"         /* stock 0x800B9888 */
"1: j     " STR(PIO_UPLOAD) "\n"
"   nop\n"
#endif
"   .set pop\n"
"   .text\n"
);
