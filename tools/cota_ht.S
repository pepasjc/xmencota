/* 8 KB Open-Addressed Hash Table for COTA PS1 VRAM Tile Cache (replaces 32 KB 0x80014360 LUT).
 *
 * Supports up to 65,535+ global tile IDs (standard 0..0xffffffff, Sentinel bit31/bit15 safe!)
 * while freeing 21 KB of contiguous RAM inside SLUS_000.44 (0x80016f60..0x8001c358)!
 *
 * Memory layout (inside old 0x80014360..0x8001c358):
 *   0x80014360..0x80016360 (8 KB): 2048 entries x 4 bytes:
 *       bits 0..15  = global_tile_id (u16, 0x0000..0xfffe; 0xffff = empty slot)
 *       bits 16..31 = vram_slot (u16, 0..0x2ff)
 *       empty word  = 0xffffffff
 *   0x80013d3c..0x8001433c (1.5 KB): 768 x u16 reverse table (stock slot, reused):
 *       stores global_tile_id (or -1 if empty; bit 31 set if Sentinel alt-bank)
 *
 * Hash function: idx = (tid ^ (tid >> 9)) & 0x7ff  (2048 buckets, <= 768 live -> 37.5% max load).
 * Deletion uses backward-shift deletion (no tombstones ever).
 */
        .set    noreorder
        .set    noat
        .globl  ht_reset, ht_lookup_miss, ht_evict_insert, ht_evict_sentinel, ht_lookup_sent_miss

#define HT_BASE_HI  0x8001
#define HT_BASE_LO  0x4360      /* 0x80014360: 2048 x u32 = 8 KB (37.5% max load!) */
#define REV_BASE_LO 0x3d3c      /* 0x80013d3c: 768 x u16 = 1.5 KB (stock rev table slot!) */

        .text

/* 1. ht_reset: called from 0x80026d54 (replaces 0x80026d54..0x80026d90).
 *    Fills 2048 hash buckets (0x80014360..0x80016360) + 768 u16 reverse entries (0x80013d3c..0x8001433c) with 0xff. */
ht_reset:
        lui     $v1, HT_BASE_HI
        addiu   $v1, $v1, HT_BASE_LO
        addiu   $t0, $zero, 2048
        addiu   $v0, $zero, -1
1:      sw      $v0, 0($v1)
        addiu   $t0, $t0, -1
        bnez    $t0, 1b
        addiu   $v1, $v1, 4
        lui     $v1, HT_BASE_HI
        addiu   $v1, $v1, REV_BASE_LO
        addiu   $t0, $zero, 384
2:      sw      $v0, 0($v1)
        addiu   $t0, $t0, -1
        bnez    $t0, 2b
        addiu   $v1, $v1, 4
        j       0x80026d90
        nop

/* 2. ht_lookup_miss: hooked at 0x8002713c (top of miss handler).
 *    Input:  $v1 = global_tile_id
 *    Output: $t5 = vram_slot or -1 -> jumps to 0x80027150 (bltz $t5, alloc)! */
ht_lookup_miss:
        andi    $s0, $v1, 0xffff
        sll     $v0, $s0, 5
        subu    $v0, $v0, $s0
        srl     $at, $s0, 6
        xor     $v0, $v0, $at
        andi    $v0, $v0, 0x7ff
        lui     $s6, HT_BASE_HI
        addiu   $s6, $s6, HT_BASE_LO
1:      sll     $at, $v0, 2
        addu    $at, $s6, $at
        lw      $t5, 0($at)
        nop
        andi    $at, $t5, 0xffff
        beq     $at, $s0, 2f
        xori    $at, $at, 0xffff
        beqz    $at, 3f
        addiu   $v0, $v0, 1
        b       1b
        andi    $v0, $v0, 0x7ff
2:      j       0x80027150
        srl     $t5, $t5, 16
3:      j       0x80027150
        addiu   $t5, $zero, -1

/* 3. ht_lookup_sent_miss: hooked at 0x80026f24 (Sentinel miss handler, delay slot: andi $s0, $v1, 0xffff).
 *    Input:  $s0 = $v1 & 0xffff (0x8000 | sent_tid)
 *    Output: $t5 = vram_slot or -1 -> jumps to 0x80026f44 (bgez $t5, 0x80027158)! */
ht_lookup_sent_miss:
        sll     $v0, $s0, 5
        subu    $v0, $v0, $s0
        srl     $at, $s0, 6
        xor     $v0, $v0, $at
        andi    $v0, $v0, 0x7ff
        lui     $s6, HT_BASE_HI
        addiu   $s6, $s6, HT_BASE_LO
1:      sll     $at, $v0, 2
        addu    $at, $s6, $at
        lw      $t5, 0($at)
        nop
        andi    $at, $t5, 0xffff
        beq     $at, $s0, 2f
        xori    $at, $at, 0xffff
        beqz    $at, 3f
        addiu   $v0, $v0, 1
        b       1b
        andi    $v0, $v0, 0x7ff
2:      j       0x80026f44
        srl     $t5, $t5, 16
3:      j       0x80026f44
        addiu   $t5, $zero, -1

/* 4. ht_evict_insert (at 0x800271cc) & ht_evict_sentinel (at 0x80026f94).
 *    Input:  $v0 = new vram_slot (0..0x2ff), $v1 = new global_tile_id (0x8000|id if Sentinel), $s2 = draw_entry_ptr
 *    Both normal and Sentinel tiles share the unified 2048-bucket hash table (ZERO 0x80020eb4 writes!).
 *    Preserves: $s2, $t4, $sp, $ra. Clobbers: $v0, $v1, $t0, $t5, $t6, $s0, $s1, $s6, $at. */
ht_evict_sentinel:
        b       evict_common
        ori     $t6, $zero, 1           /* $t6 = 1: Sentinel path -> insert into HT & jump to 0x80027030 */

ht_evict_insert:
        move    $t6, $zero              /* $t6 = 0: Normal path -> insert into HT & jump to 0x80027260 */

evict_common:
        lui     $s0, HT_BASE_HI
        ori     $s0, $s0, REV_BASE_LO
        sll     $at, $v0, 1             /* u16[768] @ 0x80013d3c */
        addu    $s6, $s0, $at           /* &rev[slot] */
        lhu     $t0, 0($s6)             /* old_key (0..0xfffe, or 0xffff if empty) */
        sh      $v1, 0($s6)             /* rev[slot] = new_key (fills load delay for $t0!) */
        xori    $at, $t0, 0xffff
        beqz    $at, do_insert          /* slot was empty -> skip evict */
        sll     $s1, $t0, 5

        /* Delete old_key ($t0) from unified hash table with backward-shift deletion */
        subu    $s1, $s1, $t0
        srl     $at, $t0, 6
        xor     $s1, $s1, $at
        andi    $s1, $s1, 0x7ff         /* i = hash(old_key) */
        lui     $s0, HT_BASE_HI
        addiu   $s0, $s0, HT_BASE_LO
1:      sll     $at, $s1, 2
        addu    $at, $s0, $at
        lw      $t5, 0($at)
        nop
        andi    $at, $t5, 0xffff
        beq     $at, $t0, del_found
        xori    $at, $at, 0xffff
        beqz    $at, do_insert          /* not found (shouldn't happen) */
        addiu   $s1, $s1, 1
        b       1b
        andi    $s1, $s1, 0x7ff

del_found:
        /* Backward-shift deletion starting at hole $s1 */
        move    $t0, $s1                /* hole = i */
2:      addiu   $s1, $s1, 1
        andi    $s1, $s1, 0x7ff         /* j = (j + 1) & 0x7ff */
        sll     $at, $s1, 2
        addu    $at, $s0, $at
        lw      $t5, 0($at)             /* entry = ht[j] */
        nop
        andi    $s6, $t5, 0xffff
        xori    $at, $s6, 0xffff
        beqz    $at, del_done           /* ht[j] is empty -> clear ht[hole] and done! */
        sll     $at, $s6, 5
        subu    $at, $at, $s6
        srl     $s6, $s6, 6
        xor     $s6, $s6, $at
        andi    $s6, $s6, 0x7ff         /* r = hash(entry.key) */
        subu    $at, $t0, $s6
        andi    $at, $at, 0x7ff
        subu    $s6, $s1, $s6
        andi    $s6, $s6, 0x7ff
        sltu    $at, $at, $s6
        beqz    $at, 2b
        nop
        sll     $at, $t0, 2
        addu    $at, $s0, $at
        sw      $t5, 0($at)
        b       2b
        move    $t0, $s1

del_done:
        sll     $at, $t0, 2
        addu    $at, $s0, $at
        addiu   $t5, $zero, -1
        sw      $t5, 0($at)             /* ht[hole] = 0xffffffff */

do_insert:
        /* Insert (key = $v1 & 0xffff, slot = $v0) into unified hash table */
        andi    $t0, $v1, 0xffff
        sll     $s1, $t0, 5
        subu    $s1, $s1, $t0
        srl     $at, $t0, 6
        xor     $s1, $s1, $at
        andi    $s1, $s1, 0x7ff
        lui     $s0, HT_BASE_HI
        addiu   $s0, $s0, HT_BASE_LO
3:      sll     $at, $s1, 2
        addu    $at, $s0, $at
        lw      $t5, 0($at)
        nop
        andi    $s6, $t5, 0xffff
        xori    $s6, $s6, 0xffff
        beqz    $s6, 4f                 /* empty bucket found! */
        nop
        addiu   $s1, $s1, 1
        b       3b
        andi    $s1, $s1, 0x7ff
4:      sll     $t5, $v0, 16
        or      $t5, $t5, $t0
        sw      $t5, 0($at)
        /* Store slot << 4 into 4($s2) and dispatch to normal (0x80027260) or Sentinel (0x80027030) decode! */
        sll     $v0, $v0, 4
        bnez    $t6, 5f
        sh      $v0, 4($s2)
        j       0x80027260
        nop
5:      j       0x80027030
        nop
