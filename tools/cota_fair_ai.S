/* Balanced Arcade AI reaction probability hook (EX Option: ARCADE AI = FAIR / ARCADE).
 *
 * Placed in unused freed-LUT gap 0x80019C78..0x80019D38 (192 B, right after cota_dsx.S).
 * Controlled by *(uint8_t *)0x80019FF0 (1 = FAIR default, 0 = ARCADE 100% stock CPS2 AI).
 * Paired with cota_fair_ai_cap (CAVE_LOW2 @ 0x80072EA8) and cota_fair_ai_delay (CAVE_BG1 @ 0x80060C0C).
 *
 * Only active in Arcade/Survival Mode (GAME_MODE == 2) on difficulties 1..6 (cur_diff < 6):
 *   - 7 HARD & 8 HARDEST stay 100% stock even in FAIR mode.
 *   - ARCADE mode (0x80019FF0 == 0) stays 100% stock CPS2 AI everywhere.
 *   - fair_ai_roll (0x80060B68) reaction/block/counter probability:
 *       Stage 1: 25%   | Stage 2: 37.5% | Stages 3-4: 50% | Stages 5-6: 75% | Stage 7+/Bosses: 87.5%
 */
        .set    noreorder
        .set    noat
        .globl  fair_ai_roll

#define FAIR_FLAG_HI  0x8002
#define FAIR_FLAG_LO -0x6010    /* 0x80019FF0 (1 = FAIR, 0 = ARCADE) */

        .text

/* fair_ai_roll: hooked at 0x80060b68 (j fair_ai_roll; lbu $v1, 0($s6) in delay slot).
 * Input:  $v1 = raw probability (0..32), $s8 = 0x8003B558.
 * Output: $v1 = scaled probability -> jumps to 0x80060b70 (addiu $sp, $sp, -4 in delay slot).
 * Clobbers ONLY $v0, $at (both immediately clobbered by jal 0x8004aca8 at 0x80060b74). */
fair_ai_roll:
        lui     $at, FAIR_FLAG_HI
        lbu     $v0, FAIR_FLAG_LO($at)
        nop
        beqz    $v0, 9f
        lbu     $v0, 8006($s8)          /* 0x8003D49E: GAME_MODE (2 = Arcade/Survival) */
        addiu   $at, $zero, 2
        bne     $v0, $at, 9f
        lbu     $v0, 7256($s8)          /* cur_diff: 0..7 (0=1 EASIEST .. 7=8 HARDEST) */
        nop
        sltiu   $at, $v0, 6             /* 7 HARD (6) and 8 HARDEST (7) stay 100% stock */
        beqz    $at, 9f
        lbu     $v0, 7266($s8)          /* stage: 0=Stage 1, 1=Stage 2, ... */
        nop
        beqz    $v0, 1f                 /* Stage 1: 25% (prob >> 2) */
        addiu   $v0, $v0, -1
        beqz    $v0, 2f                 /* Stage 2: 37.5% ((prob >> 2) + (prob >> 3)) */
        sltiu   $at, $v0, 3             /* Stages 3-4 (v0=1..2): 50% (prob >> 1) */
        bnez    $at, 3f
        sltiu   $at, $v0, 5             /* Stages 5-6 (v0=3..4): 75% (prob - (prob >> 2)) */
        bnez    $at, 4f
        srl     $at, $v1, 3             /* Stage 7+ / Bosses: 87.5% (prob - (prob >> 3)) */
        b       9f
        subu    $v1, $v1, $at
4:      srl     $at, $v1, 2
        b       9f
        subu    $v1, $v1, $at
3:      b       9f
        srl     $v1, $v1, 1
2:      srl     $at, $v1, 3
        srl     $v1, $v1, 2
        b       9f
        addu    $v1, $v1, $at
1:      srl     $v1, $v1, 2
9:      j       0x80060b70
        addiu   $sp, $sp, -4
