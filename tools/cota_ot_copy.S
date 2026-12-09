/* cota_ot_copy.S: ot_draw_copy, the frame-end OT race fix (docs/patch.md, the black-screen race), on every host.
 *
 * Stock COTA calls DrawOTag(head) and then empties that same head word right away (ClearOTag at 0x800B9930 /
 * 0x800B99BC, ovl_flush_ot's terminator write).  libgpu's queue (0x800BC8B8) defers a DrawOTag while DMA2 is busy
 * and keeps only the pointer, and DMA2 reads the head word only when it gets there: on a slow GPU (PS2 POPS without
 * POPStarter's $COMPATIBILITY_0x04, PS3) that is after the clear, and the whole frame is lost (black title, flashing).
 *
 * ot_draw_copy(a0 = OT head) copies the head word (next pointer, length 0) into ot_head_copy and calls
 * DrawOTag(&ot_head_copy).  Nothing else writes that word, and the next frame end rewrites it only after its
 * DrawSync, so a deferred DrawOTag still finds the frame's list.  Cost: 4 instructions per frame.
 *
 * Placed at ADDR_OT_COPY = 0x800BA19C (libgpu SetDrawMode, never called: tools/cota_patch_exe.py); callers:
 * ovl_flush_ot (tools/cota_speed.S) and the stock frame ends' `jal DrawOTag` at 0x800B9920 / 0x800B99AC.
 * Same words as the hardware-tested prototype (an RC4 image with this fix patched in).
 */
        .set    noreorder
        .set    noat
        .globl  ot_draw_copy, ot_head_copy
        .text

ot_draw_copy:
        lw      $t1, 0($a0)             /* head word: next | len 0 */
        lui     $t0, %hi(ot_head_copy)  /* (fills the load delay) */
        addiu   $t0, $t0, %lo(ot_head_copy)
        sw      $t1, 0($t0)
        j       0x800bb020              /* DrawOTag(&ot_head_copy) */
        addu    $a0, $t0, $zero         /* move (the prototype's encoding) */
ot_head_copy:
        .word   0x00ffffff              /* terminator until the first frame */
