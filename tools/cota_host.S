/* cota_host.S: cota_safe_host, the one host check behind every PS2 / PS3 gate (docs/architecture.md, PS2 and PS3).
 *
 * Called by the asm stubs in asm/cota_pops.c (SAFE_HOST_TEST_NOT) and the C gates in common/ex_ach/ex_ach.c
 * (safe_host()).  Placed after cota_fair_ai.S in the FAIR_AI cave (tools/cota_patch_exe.py), linked into cota_ex as
 * the absolute symbol cota_safe_host.  XMOVIE_N.EXE has its own copy of the same test (tools/cota_opening.py
 * pops_stub_words).
 *
 * Returns $v0 = 1 on a safe host, where the gates take the stock / no-card / no-achievement path:
 *   - PS2 POPS (POPStarter / OPL): COP0 PRid == 0x200 (pepa psx_host.h psx_on_pops);
 *   - PS2 hardware PS1 mode / PS3 ps1_netemu: BCD BIOS date word at 0xBFC00100 >= 0x20010000 (pepa psx_host.h
 *     psx_on_ps23_rom; every PS1 BIOS is dated 2000 or earlier, the PS3's ps1_rom.bin 0x20030623).
 * $v0 = 0 on a PS1 / MiSTer / emulator with a PS1 BIOS.
 * Clobbers only $v0 and $v1: no stack, no stores (callable from the VBlank callback; the asm stubs keep their $ra in
 * $t9 and their arguments in $a0..$a3 across the call).  One mfc0 and one BIOS ROM read: no side effects, cannot hang.
 */
        .set    noreorder
        .set    noat
        .globl  cota_safe_host
        .text

cota_safe_host:
        lui     $v0, 0xbfc0
        lw      $v0, 0x100($v0)         /* BCD BIOS date, e.g. 0x19951204 (PS1, PS2 POPS) / 0x20030623 (PS3) */
        mfc0    $v1, $15                /* COP0 PRid (fills the load delay) */
        srl     $v0, $v0, 16            /* BCD year */
        sltiu   $v0, $v0, 0x2001        /* 1: PS1 BIOS date (2000 or earlier) */
        xori    $v1, $v1, 0x200         /* 0 on PS2 POPS (mfc0 result used 3 instructions later) */
        sltiu   $v1, $v1, 1             /* 1: PS2 POPS */
        sltu    $v0, $v1, $v0           /* 1: PS1 (not POPS and a PS1 date) */
        jr      $ra
        xori    $v0, $v0, 1             /* 1: safe host (POPS, or a PS2 / PS3 ROM date) */
