/* COTA PS1 (SLUS_000.44) DSX (DSH1 LUT) single-tile 16x16 4bpp sprite decoder.
 * Adapted from common/dsp/dsxdec.S (xvsf-ps1-tag-hack) for COTA's fixed 16x16 tiles
 * (W=16 pixels, n=128 bytes, no overrun, 0 header bits).
 *
 * Linked at 0x80019700 (inside SLUS_000.44's freed LUT space).
 * Entered via jal/bal from cota_dsm.S with:
 *   $a0 = src (tile bitstream, 0 header bits, MSB-first canonical Huffman codes)
 *   $a1 = dst (0x80012d3c, 128 bytes)
 *   $a2 = 128
 *   $a3 = DSH1/DSX bank header (blob_va + 8)
 *
 * Bank header at $a3:
 *   +0x00 u32 'DSH1' (0x31485344)
 *   +0x04 u32 idx_off (12-byte-per-8-tiles index table offset, relative to $a3)
 *   +0x08 u16 classes | 0x8000 (bit 15 set = DSX LUT model)
 *   +0x0a u16 tables
 *   +0x0c u16 tofs[tables]
 *   then 16 * tables LUT bytes, then map1[4096], then map2[16 * classes], then records.
 *
 * Scratchpad 0x1f800100..0x1f800113: rb[0..19] (16 pixels + 4 padding bytes of 15).
 * Scratchpad 0x1f8001f4: temporary save slot for $s0 (COTA stack starts at 0x1f800400).
 */
        .set    noreorder
        .set    noat
        .text
        .globl  dsx_dec, dsx_end

#define RB      0x0100
#define S0_SAVE 0x01f4
#define O_TOFS  12

dsx_dec:
        lbu     $v0, 0($a0)             /* first 16 code bits, MSB-first */
        lbu     $v1, 1($a0)
        addiu   $a0, $a0, 2
        sll     $v0, $v0, 24
        sll     $v1, $v1, 16
        or      $t0, $v0, $v1
        ori     $t0, $t0, 0x8000        /* sentinel at bit 15 (16 data bits in 31..16) */
        addu    $a2, $a1, $a2           /* end of output (dst + 128) */

        lui     $t6, 0x1f80
        ori     $t1, $t6, RB            /* &rb[0] */
        addiu   $t2, $t1, 16            /* &rb[16] (W = 16 pixels) */
        lui     $v0, 0x0f0f
        ori     $v0, $v0, 0x0f0f
        sw      $v0, 0($t1)             /* rb[0..19] = 15 */
        sw      $v0, 4($t1)
        sw      $v0, 8($t1)
        sw      $v0, 12($t1)
        sw      $v0, 16($t1)

        lhu     $v0, 10($a3)            /* tables (COTA DSH1 banks ALWAYS use DSX 4-bit LUT!) */
        ori     $t3, $zero, 0xf0f       /* L = UL = 15 */
        sll     $v1, $v0, 4
        sll     $v0, $v0, 1
        addu    $v0, $v0, $v1           /* DSX: 18 * tables (tofs + LUT array) */
        addu    $t4, $a3, $v0
        addiu   $t4, $t4, O_TOFS        /* map1 (LUT of table t at map1 - 16*(t + 1)) */

sym:    lbu     $t8, 0($t1)             /* U */
sym1:   lbu     $t9, 1($t1)             /* UR */
        sll     $v0, $t8, 4
        or      $v0, $v0, $t3
        addu    $v0, $v0, $t4
        lbu     $v0, 0($v0)             /* class = map1[L<<8 | U<<4 | UL] */
        addu    $t9, $t9, $t4
        sll     $t6, $t0, 12            /* <= 11 bits before sentinel: refill 16 */
        beqz    $t6, refill
        sll     $v0, $v0, 4
sym2:   addu    $v0, $v0, $t9
        lbu     $v0, 4096($v0)          /* table = map2[class<<4 | UR] */
        srl     $v1, $t0, 28            /* next 4 bits (fills load delay for $v0!) */
        sll     $at, $v0, 4
        subu    $at, $t4, $at
        addu    $at, $at, $v1
        lbu     $at, -16($at)           /* LUT: sym | (len-1)<<6, 0xff = >4 bits */
        andi    $v1, $t1, 1             /* x odd? */
        sltiu   $t7, $at, 0xff
        beqz    $t7, esc
        srl     $t7, $at, 6
        addiu   $t7, $t7, 1
        sllv    $t0, $t0, $t7
        andi    $v0, $at, 63            /* symbol */
found:  sltiu   $at, $v0, 16
        beqz    $at, isrun
        sll     $t3, $v0, 8
        or      $t3, $t3, $t8           /* L = p, UL = U */
        sb      $v0, 0($t1)             /* rb[x] = p */
        beqz    $v1, even
        addiu   $t1, $t1, 1
        sll     $v0, $v0, 4
        or      $v0, $v0, $t5
        sb      $v0, 0($a1)             /* byte = low | (p << 4) */
        beq     $t1, $t2, rowend
        addiu   $a1, $a1, 1
next:   bne     $a1, $a2, sym1
        lbu     $t8, 0($t1)
        jr      $ra
        nop

even:   b       sym
        move    $t5, $v0
rowend: lui     $t1, 0x1f80
        ori     $t1, $t1, RB
        b       next
        ori     $t3, $zero, 0xf0f

/* Escape: code > 4 bits */
esc:    sll     $v0, $v0, 1
        addu    $v0, $v0, $a3
        lhu     $t6, O_TOFS($v0)
        srl     $v1, $t0, 28
        addu    $t6, $t6, $a3
        lbu     $at, -14($t6)           /* K4 */
        lbu     $v0, -13($t6)           /* S4 */
        addiu   $t7, $t6, -5            /* -> cnt[5] */
        subu    $v1, $v1, $at           /* d = prefix - K4 */
        addu    $t6, $t6, $v0           /* sp */
        sll     $t0, $t0, 4
escl:   srl     $v0, $t0, 31
        lbu     $at, 0($t7)
        sll     $t0, $t0, 1
        sll     $v1, $v1, 1
        addu    $v1, $v1, $v0
        addiu   $t7, $t7, -1
        sltu    $v0, $v1, $at
        bnez    $v0, 2f
        addu    $v0, $t6, $v1
        subu    $v1, $v1, $at
        b       escl
        addu    $t6, $t6, $at
2:      lbu     $v0, 0($v0)
        b       found
        andi    $v1, $t1, 1

plain:  sll     $v0, $v0, 1
        addu    $v0, $v0, $a3
        lhu     $t6, O_TOFS($v0)
        move    $v1, $zero
        addu    $t6, $t6, $a3
        b       escl
        addiu   $t7, $t6, -1

refill: lbu     $t6, 0($a0)
        lbu     $t7, 1($a0)
        addiu   $a0, $a0, 2
        sll     $t6, $t6, 9
        sll     $t7, $t7, 1
        or      $t6, $t6, $t7
        ori     $t6, $t6, 1
        subu    $t7, $zero, $t0
        and     $t7, $t7, $t0
        xor     $t0, $t0, $t7
        srl     $t7, $t7, 16
        multu   $t6, $t7
        mflo    $t6
        or      $t0, $t0, $t6
        b       sym2
        nop

/* Copy `run` pixels from row above (rb unchanged) */
isrun:  sltiu   $at, $v0, 32
        bnez    $at, 3f
        addiu   $t9, $v0, -15           /* 16..31 -> 1..16 */
        addiu   $v0, $v0, -32
        sltiu   $t8, $v0, 12
        beqz    $t8, 2f
        srl     $t8, $v0, 1
        andi    $t9, $v0, 1
        addiu   $t9, $t9, 3
        addiu   $t8, $t8, 3
        b       3f
        sllv    $t9, $t9, $t8
2:      ori     $t9, $zero, 1
        addiu   $t8, $v0, -1
        sllv    $t9, $t9, $t8
3:      beqz    $v1, 4f
        nop
        lbu     $v0, 0($t1)             /* x odd: finish pending byte */
        addiu   $t1, $t1, 1
        addiu   $t9, $t9, -1
        sll     $v0, $v0, 4
        or      $v0, $v0, $t5
        sb      $v0, 0($a1)
        bne     $t1, $t2, 4f
        addiu   $a1, $a1, 1
        lui     $t1, 0x1f80
        ori     $t1, $t1, RB
4:      andi    $v0, $t1, 2             /* align x to 4 */
        beqz    $v0, 42f
        sltiu   $v0, $t9, 2
        bnez    $v0, 6f
        nop
        lbu     $v0, 0($t1)
        lbu     $v1, 1($t1)
        addiu   $t1, $t1, 2
        addiu   $t9, $t9, -2
        sll     $v1, $v1, 4
        or      $v0, $v0, $v1
        sb      $v0, 0($a1)
        bne     $t1, $t2, 42f
        addiu   $a1, $a1, 1
        lui     $t1, 0x1f80
        ori     $t1, $t1, RB
42:     sltiu   $v0, $t9, 4
        bnez    $v0, 44f
        nop
        lw      $v0, 0($t1)             /* 4 pixels -> 2 bytes */
        addiu   $t9, $t9, -4
        addiu   $t1, $t1, 4
        srl     $v1, $v0, 4
        or      $v0, $v0, $v1
        sb      $v0, 0($a1)
        srl     $v0, $v0, 16
        sb      $v0, 1($a1)
        bne     $t1, $t2, 42b
        addiu   $a1, $a1, 2
        lui     $t1, 0x1f80
        b       42b
        ori     $t1, $t1, RB
44:     sltiu   $v0, $t9, 2
        bnez    $v0, 6f
        nop
        lbu     $v0, 0($t1)
        lbu     $v1, 1($t1)
        addiu   $t1, $t1, 2
        addiu   $t9, $t9, -2
        sll     $v1, $v1, 4
        or      $v0, $v0, $v1
        sb      $v0, 0($a1)
        bne     $t1, $t2, 6f
        addiu   $a1, $a1, 1
        lui     $t1, 0x1f80
        ori     $t1, $t1, RB
6:      beqz    $t9, 7f
        nop
        lbu     $t5, 0($t1)
        addiu   $t1, $t1, 1
7:      andi    $v0, $t1, 0xff          /* 0x1f800100 & 0xff == 0 at row start! */
        beqz    $v0, 8f
        ori     $t3, $zero, 0xf0f
        lbu     $t3, -1($t1)
        nop
        sll     $v0, $t3, 8
        or      $t3, $t3, $v0
8:      b       next
        nop
dsx_end:
