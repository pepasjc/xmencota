/* Fast SPU sound-bank upload for X-Men: COTA PS1 (SLUS_000.44): replaces `jal SpuWrite` at 0x800B92C4.
 *
 * Every S/*.AVF bank goes through 0x800B9244 (SpuMalloc, SpuSetTransferStartAddr, SpuWrite).  Stock libspu
 * runs in SPU_TRANSFER_BY_IO mode (_spu_transMode 0x800C95B8 = 1): _spu_writeByIO (0x800C1DD8) pushes 64 B
 * per block and calls the fixed delay loop 0x800C2690 twice per block -> ~1.2 KB per video frame, so a
 * 87 KB fighter bank takes ~70 frames of every battle load (docs/perf_2mb.md, "Load times").
 *
 * Here the 64-byte-aligned body goes by DMA4, driven directly: DPCR DMA4 enable, transfer address,
 * SPUCNT transfer mode DMA write (waiting for SPUSTAT to mirror it), MADR/BCR/CHCR, wait for DMA4 idle,
 * libspu's delay so the SPU drains its FIFO (stopping at once loses the last block's ~54 B), mode Stop.  (libspu's own DMA path is not usable from this I/O-mode game:
 * the end-of-DMA bookkeeping lives in an interrupt handler it never installs, and the second bank's DMA
 * never completed.)  The < 64 B tail goes by the stock I/O SpuWrite: DMA moves whole 64 B blocks and
 * would write up to 63 B past the bank's SpuMalloc block, into the next bank.  libspu's state is
 * untouched (_spu_transMode stays I/O), so every other SpuWrite caller is unchanged.
 *
 * In:  $a0 = data, $a1 = size; the caller keeps the bank's SPU address in $s3 (SpuMalloc result).
 */
        .set    noreorder
        .set    noat
        .text
        .globl  spu_write_fast

#define SPU_WRITE       0x800c40d0
#define SPU_SET_ADDR    0x800c4130
#define SPU_DELAY       0x800c2690      /* libspu's fixed wait (_spu_writeByIO calls it after each block) */

spu_write_fast:
        addiu   $sp, $sp, -32           /* 0..15: callee arg area (libspu stores $a0-$a3 there) */
        sw      $ra, 16($sp)
        addiu   $t0, $zero, -64
        and     $t1, $a1, $t0           /* body = size & ~63 */
        beqz    $t1, tail
        lui     $at, 0x1f80
        lhu     $t0, 0x1daa($at)        /* SPUCNT */
        lw      $t2, 0x10f0($at)        /* DPCR: DMA4 (SPU) is disabled again by the time of the 2nd bank */
        lui     $t3, 0x0008
        or      $t2, $t2, $t3
        sw      $t2, 0x10f0($at)
        srl     $t2, $s3, 3
        sh      $t2, 0x1da6($at)        /* transfer address (8-byte units), then mode, as libspu orders them */
        andi    $t0, $t0, 0xffcf
        ori     $t0, $t0, 0x20
        sh      $t0, 0x1daa($at)        /* transfer mode DMA write */
2:      lhu     $t2, 0x1dae($at)
        nop
        andi    $t2, $t2, 0x30
        xori    $t2, $t2, 0x20
        bnez    $t2, 2b
        sll     $t2, $t1, 10            /* (body / 64) << 16 */
        sw      $a0, 0x10c0($at)        /* D4_MADR */
        ori     $t2, $t2, 0x10          /* D4_BCR: body/64 blocks of 16 words */
        sw      $t2, 0x10c4($at)
        lui     $t2, 0x0100
        ori     $t3, $t2, 0x0201        /* D4_CHCR: start, sync mode 1, from RAM */
        sw      $t3, 0x10c8($at)
3:      lw      $t3, 0x10c8($at)
        nop
        and     $t3, $t3, $t2
        bnez    $t3, 3b
        andi    $t0, $t0, 0xffcf
        jal     SPU_DELAY               /* let the SPU drain its FIFO (the last 64 B block) into SPU RAM */
        nop
        sh      $t0, 0x1daa($at)        /* transfer mode Stop (the next DMA / I/O write waits or sets its own) */
tail:
        andi    $a1, $a1, 63
        beqz    $a1, done
        addu    $a0, $a0, $t1
        sw      $a0, 20($sp)
        sw      $a1, 24($sp)
        jal     SPU_SET_ADDR            /* tail address = bank + body */
        addu    $a0, $s3, $t1
        lw      $a0, 20($sp)
        lw      $a1, 24($sp)
        jal     SPU_WRITE               /* stock I/O path: the last < 64 B */
        nop
done:
        lw      $ra, 16($sp)
        nop
        jr      $ra
        addiu   $sp, $sp, 32
