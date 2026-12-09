/* cota_port.c: X-Men: Children of the Atom (PS1, SLUS_000.44)
 * - Native GPU OT + XFONT.DAT rendering (hooked at 0x800B4A3C before DrawOTag -> 60 FPS, zero blink!)
 * - Integrated Title Screen Main Menu: ARCADE / VERSUS / SURVIVAL / GROUP / ACHIEVEMENTS / EX OPTIONS / OPTIONS
 *   (screen rows 139..205; the loader's NOW LOADING moves below it while the Title is live, see port_tick)
 * - Fast Boot (Acclaim/Probe/Legal splash & cold-boot intro demo skipped)
 * - Visible Hidden Characters (Juggernaut, Magneto, Akuma) directly on Character Select Row 2 (P1 & P2!)
 * - Live ARCADE FRAMES: ON / OFF toggle (restored +1,577 CPS2 frames vs stock PS1 frames!)
 * - 40 RetroAchievements-Grade Built-in Achievements (600 pts) + Infinite X-Power + Hardware VSync FPS Meter
 */
#include "ex_ach.h"
#include "psx_ram8.h"
#include "lz4_dec.h"

/* ARCADE FRAMES=OFF stock-frame remap tables, packed by cota_patch_exe.pack_fdx() into freed LUT RAM
 * 0x800164E0..0x80018950 (apply_stock_frames_slot itself lives in .fdx at 0x80016360..0x800164E0).
 * P1 and P2 BINs have different descriptor layouts, so each slot has its own remap (P2 = P1 subset + drift). */
typedef struct { uint16_t ent_off, n_rec, ftbl_base; uint8_t seg_idx, n_seg; } fdx_hdr_t;
typedef struct { uint16_t rel; int16_t drift; } fdx_seg_t;
#define FDX_DATA_VA       0x800164E0u  /* == cota_patch_exe.ADDR_FDX_DATA */
#define FDX_HDR           ((const fdx_hdr_t *)FDX_DATA_VA)
#define FDX_SEG           ((const fdx_seg_t *)(FDX_DATA_VA + 13u * 8u))
#define FAIR_AI_FLAG_ADDR 0x80019FF0u  /* u8: 1=FAIR (default), 0=ARCADE (read by cota_fair_ai.S) */
#define LIBPAD_EN_ADDR    0x800CA9ACu  /* SLUS_000.44 libpad VBlank SIO0 polling enable flag */
#define LIBPAD_CARD_ADDR  0x800CA9B8u  /* SLUS_000.44 libpad VBlank B0:16 (PAD_dr) call enable */

#define ORIG_FLUSH_OT     0x800B9970u
#define ORIG_LOAD_OVL     0x800B84A0u
#define ORIG_LOAD_CHAR    0x800B8178u
#define ORIG_CD_STAT      0x800B79B0u
#define ORIG_CD_LOAD_FILE 0x800B7A44u
#define CDL_FILE_POS_ADDR 0x800CCFC0u  /* PsyQ CdReadFile static CdlFILE.pos (mutated by CdReadFile) */
#define CDL_FILE_SZ_ADDR  0x800CCFC4u  /* PsyQ CdReadFile static CdlFILE.size (mutated by CdReadFile) */
#define CD_EXACT_POS_ADDR 0x80019F40u  /* Exact CdlFILE.pos captured by h2 before CdReadFile runs */
#define CD_EXACT_SZ_ADDR  0x80019F44u  /* Exact CdlFILE.size captured by h2 before CdReadFile runs */
#define CD_ABORT_FLAG     0x800CAA04u  /* Cleared at entry of ORIG_CD_LOAD_FILE */
/* Stock loader's VSync-callback text record {u16 x, u16 y, u16, "NOW LOADING"} at 0x800B4370 (0x800B44A0).
 * Loads started from the Title freeze its last frame (7-item menu, rows 139..205) on screen, so the
 * text moves below the menu while the Title is live and returns to its stock row everywhere else. */
#define NOWLOAD_Y_ADDR    0x800B4372u
#define NOWLOAD_Y_STOCK   0x00D0u      /* screen rows 192..199: over EX OPTIONS / OPTIONS */
#define NOWLOAD_Y_TITLE   0x00E2u      /* screen rows 210..217: clear of the menu */

/* 8 MB RAM Expansion Layout (0x80200000..0x807E0000 = 6,016 KB; 128 KB safe below 8 MB BIOS stack):
 *   0x80200000..0x80201000 (   4 KB): ram8_cache_t header (64 LRU entries + archive metadata)
 *   0x80201000..0x80209000 (  32 KB): P1 RAW128 tile->slot LUT (u16[16384], 0xFFFF = uncached)
 *   0x80209000..0x80211000 (  32 KB): P2 RAW128 tile->slot LUT (u16[16384], 0xFFFF = uncached)
 *   0x80211000..pin_head   (~3918 KB): Zone A — Preloaded R8LZ Archive (ALL Menus, CharSel, Continue,
 *                                      Game Over, Win, HUD, MISC/SEL.AVF & ALL 12 Stages! NEVER evicted)
 *   pin_head  ..0x80730000 (~1326 KB): Zone B — Dynamic Fighter/AVF LRU (fits BOTH P1 + P2 + AVFs!)
 *   0x80730000..0x80780000 ( 320 KB): P1 RAW128 uncompressed tile pool (2,560 tiles, zero decode)
 *   0x80780000..0x807D0000 ( 320 KB): P2 RAW128 uncompressed tile pool (2,560 tiles, zero decode)
 *   0x807D0000..0x807E0000 (  64 KB): Double-Buffered OT_B (moved from 0x804F0000)
 */
#define RAM8_BASE         0x80200000u
#define RAM8_RAW_P1_LUT   0x80201000u
#define RAM8_RAW_P2_LUT   0x80209000u
#define RAM8_PIN_START    0x80211000u
#define RAM8_ARC_BASE     RAM8_PIN_START
#define RAM8_PIN_END      0x80630000u  /* Max 4,220 KB for R8LZ archive (or fallback pinned files) */
#define RAM8_LRU_END      0x80730000u  /* Leaves >= 1,024..1,326 KB for P1+P2 fighter LRU! */
#define RAM8_POOL_START   RAM8_PIN_START
#define RAM8_POOL_END     RAM8_LRU_END
#define RAM8_RAW_P1_BASE  0x80730000u
#define RAM8_RAW_P2_BASE  0x80780000u
#define RAM8_RAW_SLOTS    2560u        /* 2,560 * 128 B = 320 KB per fighter; OT_B @ 0x807D0000 */
#define RAM8_RAW_P1_CTL   0x80019F60u  /* Lower-RAM control struct read by cota_dsm.S */
#define RAM8_RAW_P2_CTL   0x80019F80u
#define R8_PRE_INFO_VA    0x80019FB0u  /* { u32 lba, u32 nsectors, u32 fingerprint } set by mkcotadisc.py */
#define CD_SET_DATA_FN    0x800B7670u
#define CD_CONTROL_FN     0x800BE71Cu
#define CD_READ_FN        0x800C118Cu
#define CD_READ_SYNC_FN   0x800C1294u
#define RAM8_HDR_MAGIC    0x434F5438u  /* "COT8" */
#define RAM8_ENT_MAGIC    0x454E5438u  /* "ENT8" */
#define RAM8_MAX_ENTRIES  64u
#define RAM8_MAX_FILE_SZ  0x00180000u  /* 1.5 MB cap (largest non-STR file B/SEL.BIN = 898 KB) */
#define P1_BL_TBL_VA      0x800B64B4u  /* 13 x P1 blob_va */
#define P2_BL_TBL_VA      0x800B64E8u  /* 13 x P2 blob_va */
#define VSYNC_CNT_ADDR    0x800C8B88u  /* Hardware VSync interrupt counter (same word as VSync(-1)) */
#define PAD1_ADDR         0x800CAA08u  /* Active-high P1 pad state */
#define GAME_MODE_ADDR    0x8003D49Eu  /* 0=Attract/Demo, 1=Title, 2=Arcade, 3=Versus */
#define GAME_STATE_ADDR   0x8003BDDCu  /* 0x0884(s8): 8=Battle, 20=Continue/GameOver */
#define ROUND_STATE_ADDR  0x8003BD58u  /* 0x0800(s8): 2=Intro, 4=Live Fight, 6=Round KO */
#define P1_RWIN_ADDR      0x8003BD5Au  /* 0x0802(s8): P1 rounds won in current match (0..2) */
#define P1_WINS_ADDR      0x8003BDA6u  /* 0x084E(s8): P1 total match wins */
#define CREDITS_REM_ADDR  0x8003C131u  /* 0x0BD9(s8): remaining credits (decrements on Continue) */
#define P1_COMBO_ADDR     0x8003B668u  /* 0x0110(P1): live combo hit counter */
#define P1_LCOMBO_ADDR    0x8003B669u  /* 0x0111(P1): last completed combo hit counter */
#define P1_CFLAGS_ADDR    0x8003B66Bu  /* 0x0113(P1): combo flags (bit 0x10 = Hyper X / Super) */
#define P1_HP_ADDR        0x8003B6E8u  /* Max HP = 143 (0x8F) */
#define P2_HP_ADDR        0x8003BAE8u  /* Max HP = 143 (0x8F) */
#define P1_SUP_ADDR       0x8003B6ECu  /* Max X-Power = 142 (0x8E; SLUS_000.44 0x8005AE88 requires exact == 0x8E for Level MAX!) */
#define P2_SUP_ADDR       0x8003BAECu
#define P1_CHID2_ADDR     0x8003B5ACu  /* P1 ch_id * 2 (0=WOL..9=SEN, 10=JUG, 11=MAG, 12=AKUMA) */
#define P2_CHID2_ADDR     0x8003B9ACu  /* P2 ch_id * 2 */
#define P1_SLOT_ADDR      0x8003BE58u  /* 0x900(s8): P1 Character Select grid slot (0..12) */
#define P1_SEL_ON_ADDR    0x8003BE59u  /* 0x901(s8): P1 active on Character Select */
#define P2_SLOT_ADDR      0x8003BE5Au  /* 0x902(s8): P2 Character Select grid slot (0..12) */
#define P2_SEL_ON_ADDR    0x8003BE5Bu  /* 0x903(s8): P2 active on Character Select */
#define SEL_DONE_ADDR     0x8003BE6Fu  /* 0x917(s8): Character Select finished / VS transition */

#define P1_BASE_VA        0x800E0600u
#define P2_BASE_VA        0x8016CE00u
#define P1_LO_TBL_VA      0x800B63E4u  /* 13 x (lo_va, hi_va) */
#define P2_LO_TBL_VA      0x800B644Cu  /* 13 x (lo_va, hi_va) */
#define ACTIVE_P1_BL      0x800B610Cu  /* Current active P1 blob_va in battle */
#define ACTIVE_P2_BL      0x800B611Cu  /* Current active P2 blob_va in battle */

/* External local BIOS stubs defined below */
extern void bios_init_card(int pad_en);
extern void bios_start_card(void);
extern void bios_bu_init(void);

#define MAX_HP            143u
#define U32(a)            (*(volatile uint32_t *)(a))
#define U16(a)            (*(volatile uint16_t *)(a))
#define U8(a)             (*(volatile uint8_t  *)(a))
#define J_INSN(t)         (0x08000000u | (((uint32_t)(t) >> 2) & 0x03FFFFFFu))
#define JAL_INSN(t)       (0x0C000000u | (((uint32_t)(t) >> 2) & 0x03FFFFFFu))

#include "cota_ach_data.h"
#include "cota_modes.h"

/* Empty Title Screen BG1 menu for the stock text writer (SLUS 0x8004A9C4), which reads a record header
 * [x][y][attr] BEFORE looking for the '@' end mark: a bare "@" made it take '@' + NUL + the next .rodata byte
 * as the header and then print whatever .rodata followed into the BG1 map at 0x8002C448 until a 0x40 byte,
 * a layout-dependent stray write (29 u32 in the release, 2321 in other layouts: black title on PS2 POPS).
 * x = y = attr = 0, then '@': zero characters stored.  The 7-item menu is drawn via the native OT. */
static const char cota_title_menu[] = "\x00\x00\x00@";

/* 13-slot Character Select navigation table (4-bit nibble-packed: 0..12 = slot, 15 = no move).
 * mode 0 = stock 10-slot (0..9), mode 1 = 13-slot with Row 2 (10=JUG, 11=MAG, 12=AKU). */
#define NP(a,b) ((uint8_t)(((a)&15u)|(((b)&15u)<<4)))
const int8_t cota_sel_dir[16] __attribute__((used)) = {
    -1, 0, 1, -1, 2, 3, 4, -1, 5, 6, 7, -1, -1, -1, -1, -1
};
const uint8_t cota_sel_nav[2][8][7] __attribute__((used)) = {
    /* mode 0: Stock 2x5 (slots 0..9) */
    {
        /* 0: R   */ { NP(1,2),  NP(3,4),  NP(5,6),  NP(7,8),  NP(9,0),   NP(15,15), NP(15,15) },
        /* 1: L   */ { NP(9,0),  NP(1,2),  NP(3,4),  NP(5,6),  NP(7,8),   NP(15,15), NP(15,15) },
        /* 2: D   */ { NP(5,6),  NP(7,8),  NP(9,15), NP(15,15),NP(15,15), NP(15,15), NP(15,15) },
        /* 3: D+R */ { NP(6,7),  NP(8,9),  NP(15,15),NP(15,15),NP(15,15), NP(15,15), NP(15,15) },
        /* 4: D+L */ { NP(15,5), NP(6,7),  NP(8,15), NP(15,15),NP(15,15), NP(15,15), NP(15,15) },
        /* 5: U   */ { NP(15,15),NP(15,15),NP(15,0), NP(1,2),  NP(3,4),   NP(15,15), NP(15,15) },
        /* 6: U+R */ { NP(15,15),NP(15,15),NP(15,1), NP(2,3),  NP(4,15),  NP(15,15), NP(15,15) },
        /* 7: U+L */ { NP(15,15),NP(15,15),NP(15,15),NP(0,1),  NP(2,3),   NP(15,15), NP(15,15) },
    },
    /* mode 1: Expanded 13-slot with Row 2 (10=JUG, 11=MAG, 12=AKU under cols 1,2,3) */
    {
        /* 0: R   */ { NP(1,2),  NP(3,4),  NP(5,6),  NP(7,8),  NP(9,10),  NP(11,12), NP(0,15)  },
        /* 1: L   */ { NP(12,0), NP(1,2),  NP(3,4),  NP(5,6),  NP(7,8),   NP(9,10),  NP(11,15) },
        /* 2: D   */ { NP(5,6),  NP(7,8),  NP(9,10), NP(10,11),NP(12,12), NP(1,2),   NP(3,15)  },
        /* 3: D+R */ { NP(6,7),  NP(8,9),  NP(15,10),NP(11,12),NP(12,15), NP(2,3),   NP(4,15)  },
        /* 4: D+L */ { NP(15,5), NP(6,7),  NP(8,15), NP(10,10),NP(11,12), NP(0,1),   NP(2,15)  },
        /* 5: U   */ { NP(10,10),NP(11,12),NP(12,0), NP(1,2),  NP(3,4),   NP(6,7),   NP(8,15)  },
        /* 6: U+R */ { NP(10,11),NP(12,12),NP(15,1), NP(2,3),  NP(4,15),  NP(7,8),   NP(9,15)  },
        /* 7: U+L */ { NP(15,10),NP(10,11),NP(12,15),NP(0,1),  NP(2,3),   NP(5,6),   NP(7,15)  },
    },
};
#undef NP

volatile uint8_t cota_menu_block;
volatile uint8_t cota_open_req;
volatile uint8_t cota_hidden_on = 1u;
volatile uint8_t cota_title_alive;

/* 8 MB RAM probe & boot-reset invalidation flags (packed into s_st below 2 MB) */
static volatile uint32_t s_ram8_probe_word;

typedef struct {
    uint32_t magic;
    uint32_t pos_bcd;
    uint32_t dst_va;
    uint32_t size;
    uint32_t data_va;
    uint32_t cksum;
    uint32_t lru;
    char     path[24];
} ram8_ent_t;

typedef struct {
    uint32_t   magic;
    uint32_t   head_va;     /* Zone B (LRU ring) write cursor */
    uint32_t   seq;
    uint32_t   hits;
    uint32_t   misses;
    uint32_t   evicts;
    uint32_t   ck_fail;
    uint32_t   pin_head;    /* Zone A (pinned common) write cursor */
    ram8_ent_t ent[RAM8_MAX_ENTRIES];
} ram8_cache_t;

typedef struct {
    uint32_t blob_hdr;      /* +0x00: blob_va + 8 when active, 0 when inactive */
    uint32_t slot_tbl;      /* +0x04: upper-RAM u16[16384] tile->slot LUT */
    uint32_t raw_base;      /* +0x08: upper-RAM 128B raw tile arena base */
    uint32_t next_slot;     /* +0x0C: next bump slot */
    uint32_t max_slots;     /* +0x10: RAM8_RAW_SLOTS */
    uint32_t hits;          /* +0x14: zero-decompression RAW128 hits */
    uint32_t fills;         /* +0x18: first-use tiles cached into RAW128 */
    uint32_t overflows;     /* +0x1C: overflow decodes past max_slots */
} ram8_raw_ctl_t;

/* Contiguous combat/UI/RAM8 state struct (single base-register access on MIPS -G0 saves ~550 B!) */
static struct {
    uint32_t raw_p1_hdr, raw_p2_hdr;
    uint16_t prev_p2_hp, prev_p1_sup, prev_mwins;
    uint8_t  prev_rwin1, super_window, in_round, match_awarded;
    uint8_t  round_streak, match_perfects, match_used_super, start_credits, used_continue;
    uint8_t  was_open, close_cooldown, cold_boot_done, sel_patched, init_patched;
    uint8_t  p1_ch, p2_ch, portraits_uploaded;
    uint8_t  ram8_state, ram8_inited, ram8_pre_tried, ram8_arc_ready;
    uint8_t  raw_p1_ch, raw_p2_ch;
} s_st = { .start_credits = 0xFFu, .p1_ch = 0xFFu, .p2_ch = 0xFFu, .raw_p1_ch = 0xFFu, .raw_p2_ch = 0xFFu };

#define s_raw_p1_hdr         s_st.raw_p1_hdr
#define s_raw_p2_hdr         s_st.raw_p2_hdr
#define s_ram8_state         s_st.ram8_state
#define s_ram8_inited        s_st.ram8_inited
#define s_ram8_pre_tried     s_st.ram8_pre_tried
#define s_ram8_arc_ready     s_st.ram8_arc_ready
#define s_raw_p1_ch          s_st.raw_p1_ch
#define s_raw_p2_ch          s_st.raw_p2_ch

#define s_prev_p2_hp         s_st.prev_p2_hp
#define s_prev_p1_sup        s_st.prev_p1_sup
#define s_prev_mwins         s_st.prev_mwins
#define s_prev_rwin1         s_st.prev_rwin1
#define s_super_window       s_st.super_window
#define s_in_round           s_st.in_round
#define s_match_awarded      s_st.match_awarded
#define s_round_streak       s_st.round_streak
#define s_match_perfects     s_st.match_perfects
#define s_match_used_super   s_st.match_used_super
#define s_start_credits      s_st.start_credits
#define s_used_continue      s_st.used_continue
#define s_was_open           s_st.was_open
#define s_close_cooldown     s_st.close_cooldown
#define s_cold_boot_done     s_st.cold_boot_done
#define s_sel_patched        s_st.sel_patched
#define s_init_patched       s_st.init_patched
#define s_p1_ch              s_st.p1_ch
#define s_p2_ch              s_st.p2_ch
#define s_portraits_uploaded s_st.portraits_uploaded

extern void cota_title_pad_hook(void);
extern void cota_sel_nav_hook(void);
extern void cota_hp_init_hook(void);
extern void cota_post_match_hook(void);
extern void cota_fair_ai_cap(void);
extern void cota_fair_ai_delay(void);

/* Balanced Arcade AI rank cap (hooked at 0x80072EA8, placed in CAVE_LOW2):
 *   Stage 1: cap = 0 | Stages 2-4: 50% | Stages 5-7: 75% | Stage 8+/Bosses: 100% stock. */
__asm__(
"   .section .text.low2,\"ax\",@progbits\n"
"   .balign 4\n"
"   .set push\n"
"   .set noreorder\n"
"   .set noat\n"
"   .globl cota_fair_ai_cap\n"
"cota_fair_ai_cap:\n"
"   lui   $at, 0x8002\n"
"   lbu   $s7, -0x6010($at)\n"      /* 0x80019FF0: FAIR_AI_FLAG */
"   nop\n"
"   beqz  $s7, 9f\n"
"   lbu   $s7, 8006($s8)\n"         /* GAME_MODE == 2 */
"   addiu $at, $zero, 2\n"
"   bne   $s7, $at, 9f\n"
"   lbu   $s7, 7256($s8)\n"         /* cur_diff < 6 */
"   nop\n"
"   sltiu $at, $s7, 6\n"
"   beqz  $at, 9f\n"
"   sltiu $at, $v1, 4\n"            /* $v1 = stage (0..11) */
"   bnez  $at, 1f\n"
"   sltiu $at, $v1, 7\n"
"   beqz  $at, 9f\n"
"   srl   $at, $v0, 2\n"            /* Stages 5-7: cap -= cap >> 2 */
"   b     9f\n"
"   subu  $v0, $v0, $at\n"
"1: bnez  $v1, 2f\n"                /* Stage 1 (v1=0) -> cap = 0 */
"   nop\n"
"   b     9f\n"
"   move  $v0, $zero\n"
"2: srl   $v0, $v0, 1\n"            /* Stages 2-4: cap >>= 1 */
"9: j     0x80072EB0\n"
"   lhu   $s7, 7258($s8)\n"
"   .set pop\n"
"   .text\n"
);

/* Balanced Arcade AI action cooldown bonus (hooked at 0x80060C0C, placed in CAVE_BG1):
 *   Adds human-paced breathing frames between CPU moves on early stages:
 *   Stage 1: +18f | Stage 2: +12f | Stage 3: +8f | Stage 4: +5f | Stage 5: +3f | Stage 6+: +0f.
 *   Note: caller 0x8005E394 stores $v0 (sh $v0, 592($t4)), so we add to $v0 and sync $s6 = $v0! */
__asm__(
"   .section .text.bg1,\"ax\",@progbits\n"
"   .balign 4\n"
"   .set push\n"
"   .set noreorder\n"
"   .set noat\n"
"   .globl cota_fair_ai_delay\n"
"cota_fair_ai_delay:\n"
"   lui   $at, 0x8002\n"
"   lbu   $t0, -0x6010($at)\n"      /* 0x80019FF0: FAIR_AI_FLAG */
"   nop\n"
"   beqz  $t0, 9f\n"
"   lbu   $t0, 8006($s8)\n"         /* GAME_MODE == 2 */
"   addiu $at, $zero, 2\n"
"   bne   $t0, $at, 9f\n"
"   lbu   $t0, 7256($s8)\n"         /* cur_diff < 6 */
"   nop\n"
"   sltiu $at, $t0, 6\n"
"   beqz  $at, 9f\n"
"   lbu   $t0, 7266($s8)\n"         /* stage: 0..11 */
"   nop\n"
"   beqz  $t0, 1f\n"
"   addiu $t0, $t0, -1\n"
"   beqz  $t0, 2f\n"
"   addiu $t0, $t0, -1\n"
"   beqz  $t0, 3f\n"
"   addiu $t0, $t0, -1\n"
"   beqz  $t0, 4f\n"
"   addiu $t0, $t0, -1\n"
"   bnez  $t0, 9f\n"
"   nop\n"
"   b     9f\n"
"   addiu $v0, $v0, 3\n"            /* Stage 5: +3f */
"4: b     9f\n"
"   addiu $v0, $v0, 5\n"            /* Stage 4: +5f */
"3: b     9f\n"
"   addiu $v0, $v0, 8\n"            /* Stage 3: +8f */
"2: b     9f\n"
"   addiu $v0, $v0, 12\n"           /* Stage 2: +12f */
"1: addiu $v0, $v0, 18\n"           /* Stage 1: +18f (+0.30s breathing room!) */
"9: jr    $ra\n"
"   move  $s6, $v0\n"               /* sync $s6 = $v0 (stock 0x80060C10 contract) */
"   .set pop\n"
"   .text\n"
);

/* Title Screen pad wrapper (hooked at B/INIT.BIN 0x800E7F28).
 * Menu order (7 items):
 *   0=ARCADE MODE, 1=VERSUS MODE, 2=SURVIVAL MODE, 3=GROUP BATTLE,
 *   4=ACHIEVEMENTS, 5=EX OPTIONS, 6=OPTIONS. */
__asm__(
"   .set push\n"
"   .set noreorder\n"
"   .set noat\n"
"   .globl cota_title_pad_hook\n"
"cota_title_pad_hook:\n"
"   lui   $at, %hi(cota_title_alive)\n"
"   li    $s6, 3\n"
"   sb    $s6, %lo(cota_title_alive)($at)\n"
"   /* Programmatic launch request (from Group Battle Setup/Draft -> native 1P/2P init) */\n"
"   lui   $at, %hi(cota_title_force_launch)\n"
"   lbu   $s6, %lo(cota_title_force_launch)($at)\n"
"   nop\n"
"   beqz  $s6, 0f\n"
"   nop\n"
"   sb    $zero, %lo(cota_title_force_launch)($at)\n"
"   addiu $s6, $s6, -1\n"
"   sb    $s6, 0($t4)\n"
"   sh    $zero, 14($t4)\n"
"   jr    $ra\n"
"   li    $t9, 0x4008\n"
"0:\n"
"   lui   $at, %hi(cota_menu_block)\n"
"   lbu   $at, %lo(cota_menu_block)($at)\n"
"   nop\n"
"   bnez  $at, 1f\n"
"   nop\n"
"   addiu $sp, $sp, -8\n"
"   sw    $ra, 4($sp)\n"
"   jal   0x800E60D8\n"
"   nop\n"
"   andi  $at, $t9, 0x4008\n"
"   beqz  $at, 2f\n"
"   nop\n"
"   lbu   $at, 0($t4)\n"
"   nop\n"
"   sltiu $s6, $at, 2\n"
"   bnez  $s6, 2f\n"
"   nop\n"
"   /* Cursor 2: SURVIVAL MODE -> cota_mode_req=1, remap to native cursor 0 (1P Arcade flow) */\n"
"   addiu $s6, $at, -2\n"
"   bnez  $s6, 4f\n"
"   nop\n"
"   li    $s6, 1\n"
"   lui   $at, %hi(cota_mode_req)\n"
"   sb    $s6, %lo(cota_mode_req)($at)\n"
"   sb    $zero, 0($t4)\n"
"   b     2f\n"
"   andi  $t9, $t9, 0x4008\n"
"4:\n"
"   /* Cursor 3: GROUP BATTLE -> cota_mode_req=2, open Setup overlay */\n"
"   addiu $s6, $at, -3\n"
"   bnez  $s6, 5f\n"
"   nop\n"
"   li    $s6, 2\n"
"   lui   $at, %hi(cota_mode_req)\n"
"   sb    $s6, %lo(cota_mode_req)($at)\n"
"   b     6f\n"
"   nop\n"
"5:\n"
"   /* Cursor 6: OPTIONS -> remap to native cursor 2 */\n"
"   addiu $s6, $at, -6\n"
"   beqz  $s6, 3f\n"
"   nop\n"
"   /* Cursor 4 (ACHIEVEMENTS -> req=2) or 5 (EX OPTIONS -> req=1): req = 6 - cursor */\n"
"   subu  $s6, $zero, $s6\n"
"   lui   $at, %hi(cota_open_req)\n"
"   sb    $s6, %lo(cota_open_req)($at)\n"
"6:\n"
"   li    $at, 1\n"
"   lui   $s6, %hi(cota_menu_block)\n"
"   sb    $at, %lo(cota_menu_block)($s6)\n"
"   jal   0x800E8184\n"
"   sh    $zero, 14($t4)\n"
"   move  $t9, $zero\n"
"   b     2f\n"
"   nop\n"
"3:\n"
"   li    $at, 2\n"
"   sb    $at, 0($t4)\n"
"   andi  $t9, $t9, 0x4008\n"
"2:\n"
"   lw    $ra, 4($sp)\n"
"   addiu $sp, $sp, 8\n"
"   jr    $ra\n"
"   nop\n"
"1:\n"
"   sh    $zero, 14($t4)\n"
"   jr    $ra\n"
"   move  $t9, $zero\n"
"   .set pop\n"
);

/* Round-start HP init hook (replaces SLUS_000.44 0x800487C8 via `j`).
 * ZERO stack usage (coroutine stack at 0x800474xx is tiny!) and preserves caller leaf $ra! */
__asm__(
"   .set push\n"
"   .set noreorder\n"
"   .set noat\n"
"   .globl cota_hp_init_hook\n"
"cota_hp_init_hook:\n"
"   lui   $at, %hi(cota_ex_active_mode)\n"
"   lbu   $at, %lo(cota_ex_active_mode)($at)\n"
"   nop\n"
"   beqz  $at, 2f\n"
"   li    $v0, 143\n"
"   subu  $at, $t4, $s8\n"
"   bnez  $at, 1f\n"
"   lui   $at, %hi(cota_init_hp2)\n"
"   lui   $at, %hi(cota_init_hp1)\n"
"   lbu   $v0, %lo(cota_init_hp1)($at)\n"
"   b     2f\n"
"   nop\n"
"1:\n"
"   lbu   $v0, %lo(cota_init_hp2)($at)\n"
"   nop\n"
"2:\n"
"   sh    $v0, 400($t4)\n"
"   j     0x800487D4\n"
"   sh    $v0, 402($t4)\n"
"   .set pop\n"
);

/* Post-battle GAME_STATE=12 substate=4 hook (replaces SLUS_000.44 0x8004ED6C: `lb $s6,2053($s8); nop`).
 * ZERO stack usage: simply flags cota_post_match_req for main-thread modes_tick()! */
__asm__(
"   .set push\n"
"   .set noreorder\n"
"   .set noat\n"
"   .globl cota_post_match_hook\n"
"cota_post_match_hook:\n"
"   lui   $at, %hi(cota_ex_active_mode)\n"
"   lbu   $at, %lo(cota_ex_active_mode)($at)\n"
"   nop\n"
"   bnez  $at, 1f\n"
"   nop\n"
"   lb    $s6, 2053($s8)\n"
"   j     0x8004ED74\n"
"   nop\n"
"1:\n"
"   lui   $at, %hi(cota_post_match_req)\n"
"   li    $s6, 1\n"
"   jr    $ra\n"
"   sb    $s6, %lo(cota_post_match_req)($at)\n"
"   .set pop\n"
);

/* Character Select cursor navigation hook (replaces B/SEL.BIN 0x801BB9C4).
 * Inputs: $v0 = newly pressed pad bits, $s1 = ptr to slot byte (0x900(s8) or 0x902(s8)).
 * Clobbers only $v0, $v1, $s6, $t2, $at (exact same registers as stock 0x801BB9C4..0x801BBA1C).
 * On valid move: stores new slot into 0($s1) and jumps to 0x801BBAD4 (plays cursor SFX). */
__asm__(
"   .set push\n"
"   .set noreorder\n"
"   .set noat\n"
"   .globl cota_sel_nav_hook\n"
"cota_sel_nav_hook:\n"
"   lui   $at, %hi(cota_menu_block)\n"
"   lbu   $at, %lo(cota_menu_block)($at)\n"
"   andi  $v0, $v0, 0x000F\n"
"   bnez  $at, 9f\n"
"   nop\n"
"   lui   $t2, %hi(cota_sel_dir)\n"
"   addiu $t2, $t2, %lo(cota_sel_dir)\n"
"   addu  $t2, $t2, $v0\n"
"   lb    $v0, 0($t2)\n"
"   nop\n"
"   bltz  $v0, 9f\n"
"   nop\n"
"   /* $t2 = &cota_sel_nav[cota_hidden_on != 0][dir_idx][cur >> 1] */\n"
"   lui   $t2, %hi(cota_sel_nav)\n"
"   addiu $t2, $t2, %lo(cota_sel_nav)\n"
"   lui   $at, %hi(cota_hidden_on)\n"
"   lbu   $at, %lo(cota_hidden_on)($at)\n"
"   sll   $s6, $v0, 3\n"
"   beqz  $at, 1f\n"
"   subu  $s6, $s6, $v0\n"
"   addiu $t2, $t2, 56\n"
"1:\n"
"   lbu   $v0, 0($s1)\n"
"   addu  $t2, $t2, $s6\n"
"   sltiu $at, $v0, 13\n"
"   beqz  $at, 9f\n"
"   srl   $v1, $v0, 1\n"
"   addu  $t2, $t2, $v1\n"
"   lbu   $v1, 0($t2)\n"
"   andi  $at, $v0, 1\n"
"   sll   $at, $at, 2\n"
"   srlv  $v1, $v1, $at\n"
"   andi  $v1, $v1, 15\n"
"   addiu $at, $v1, -15\n"
"   beqz  $at, 9f\n"
"   nop\n"
"   j     0x801BBAD4\n"
"   sb    $v1, 0($s1)\n"
"9:\n"
"   jr    $ra\n"
"   nop\n"
"   .set pop\n"
);

/* Minimal PS1 BIOS B-table / A-table stubs for Memory Card (SLUS_000.44 ships zero MC BIOS stubs). */
__asm__(
"   .set push\n"
"   .set noreorder\n"
"   .globl bios_init_card\n"
"bios_init_card:\n"
"   addiu $t2, $zero, 0xB0\n"
"   jr    $t2\n"
"   addiu $t1, $zero, 0x4A\n"
"   .globl bios_start_card\n"
"bios_start_card:\n"
"   addiu $t2, $zero, 0xB0\n"
"   jr    $t2\n"
"   addiu $t1, $zero, 0x4B\n"
"   .globl bios_bu_init\n"
"bios_bu_init:\n"
"   addiu $t2, $zero, 0xA0\n"
"   jr    $t2\n"
"   addiu $t1, $zero, 0x70\n"
"   .globl bios_open\n"
"bios_open:\n"
"   addiu $t2, $zero, 0xB0\n"
"   jr    $t2\n"
"   addiu $t1, $zero, 0x32\n"
"   .globl bios_read\n"
"bios_read:\n"
"   addiu $t2, $zero, 0xB0\n"
"   jr    $t2\n"
"   addiu $t1, $zero, 0x34\n"
"   .globl bios_write\n"
"bios_write:\n"
"   addiu $t2, $zero, 0xB0\n"
"   jr    $t2\n"
"   addiu $t1, $zero, 0x35\n"
"   .globl bios_close\n"
"bios_close:\n"
"   addiu $t2, $zero, 0xB0\n"
"   jr    $t2\n"
"   addiu $t1, $zero, 0x36\n"
"   .globl bios_firstfile\n"
"bios_firstfile:\n"
"   addiu $t2, $zero, 0xB0\n"
"   jr    $t2\n"
"   addiu $t1, $zero, 0x42\n"
"   .globl bios_card_write\n"
"bios_card_write:\n"
"   addiu $t2, $zero, 0xB0\n"
"   jr    $t2\n"
"   addiu $t1, $zero, 0x4E\n"
"   .globl ex_zero\n"
"ex_zero:\n"
"   addiu $t2, $zero, 0xA0\n"
"   jr    $t2\n"
"   addiu $t1, $zero, 0x28\n"
"   .set pop\n"
);

static void bios_flush_cache(void) {
    __asm__ volatile (
        ".set push\n"
        ".set noreorder\n"
        "addiu $sp, $sp, -16\n"
        "sw    $ra, 12($sp)\n"
        "li    $t0, 0xA0\n"
        "jalr  $t0\n"
        "li    $t1, 0x44\n"
        "lw    $ra, 12($sp)\n"
        "addiu $sp, $sp, 16\n"
        "nop\n"
        ".set pop\n"
        ::: "$t0", "$t1", "$v0", "$v1", "$a0", "$a1", "$a2", "$a3",
            "$t2", "$t3", "$t4", "$t5", "$t6", "$t7", "$t8", "$t9", "memory"
    );
}

/* Non-invasive real-hardware-safe 8 MB RAM probe (probed ONCE per boot, cached below 2 MB). */
static uint8_t psx_has_8mb(void) {
    if (s_ram8_state) return (s_ram8_state == 2u) ? 1u : 0u;
    int ok = psx_probe_8mb_default(&s_ram8_probe_word);
    s_ram8_state = ok ? 2u : 1u;
    return ok ? 1u : 0u;
}

static ram8_cache_t *ram8_cache_get(void) {
    ram8_cache_t *c = (ram8_cache_t *)RAM8_BASE;
    if (!s_ram8_inited) {
        uint32_t *p = (uint32_t *)RAM8_BASE;
        for (uint32_t i = 0; i < (sizeof(ram8_cache_t) + 3u) >> 2; i++) p[i] = 0u;
        c->magic    = RAM8_HDR_MAGIC;
        c->pin_head = RAM8_PIN_START;
        c->head_va  = RAM8_PIN_START;
        ((volatile ram8_raw_ctl_t *)RAM8_RAW_P1_CTL)->blob_hdr = 0u;
        ((volatile ram8_raw_ctl_t *)RAM8_RAW_P2_CTL)->blob_hdr = 0u;
        s_raw_p1_ch = 0xFFu;
        s_raw_p2_ch = 0xFFu;
        s_ram8_inited = 1u;
    }
    return c;
}

static void ram8_raw_disarm_all(void) {
    ((volatile ram8_raw_ctl_t *)RAM8_RAW_P1_CTL)->blob_hdr = 0u;
    ((volatile ram8_raw_ctl_t *)RAM8_RAW_P2_CTL)->blob_hdr = 0u;
}

static void ram8_raw_arm(uint8_t is_p2, uint8_t ch) {
    volatile ram8_raw_ctl_t *ctl = (volatile ram8_raw_ctl_t *)(is_p2 ? RAM8_RAW_P2_CTL : RAM8_RAW_P1_CTL);
    ctl->blob_hdr = 0u;
    if (!psx_has_8mb() || ch >= 13u) return;
    (void)ram8_cache_get();
    uint32_t hdr_va;
    if (ch == 9u) {
        hdr_va = 0x53454E54u; /* 'SENT': Sentinel 8MB RAW128 cache! */
    } else {
        uint32_t blob_va = U32((is_p2 ? P2_BL_TBL_VA : P1_BL_TBL_VA) + (uint32_t)ch * 4u);
        hdr_va = blob_va + 8u;
        uint32_t magic = U32(hdr_va);
        if (magic != 0x314D5344u && magic != 0x31485344u) return;
    }

    uint8_t  *cached_ch  = is_p2 ? &s_raw_p2_ch  : &s_raw_p1_ch;
    uint32_t *cached_hdr = is_p2 ? &s_raw_p2_hdr : &s_raw_p1_hdr;
    uint32_t lut_va      = is_p2 ? RAM8_RAW_P2_LUT  : RAM8_RAW_P1_LUT;
    uint32_t raw_va      = is_p2 ? RAM8_RAW_P2_BASE : RAM8_RAW_P1_BASE;

    if (*cached_ch != ch || *cached_hdr != hdr_va) {
        /* New fighter: clear 32 KB u16 slot LUT to 0xFFFF (< 0.4 ms) and reset bump cursor */
        uint32_t *lp = (uint32_t *)lut_va;
        for (uint32_t i = 0; i < 8192u; i++) lp[i] = 0xFFFFFFFFu;
        ctl->slot_tbl  = lut_va;
        ctl->raw_base  = raw_va;
        ctl->next_slot = 0u;
        ctl->max_slots = RAM8_RAW_SLOTS;
        ctl->hits      = 0u;
        ctl->fills     = 0u;
        ctl->overflows = 0u;
        *cached_ch     = ch;
        *cached_hdr    = hdr_va;
    }
    /* Arm RAW128 arena (on rematch / same Arcade P1, preserves 100% of already-decoded tiles!) */
    ctl->blob_hdr = hdr_va;
}

static __attribute__((noinline)) int ram8_streq(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (*a == *b);
}

static __attribute__((noinline)) uint32_t ram8_wcopy_cksum(uint32_t *dst, const uint32_t *src, uint32_t nwords) {
    uint32_t ck = 0x811C9DC5u;
    while (nwords--) {
        uint32_t w = *src++;
        *dst++ = w;
        ck = ((ck << 1) | (ck >> 31)) ^ w;
    }
    return ck;
}

static __attribute__((noinline)) uint32_t ram8_cksum_bytes(const uint8_t *p, uint32_t size) {
    uint32_t ck = 0x811C9DC5u;
    const uint32_t *w = (const uint32_t *)p;
    uint32_t nw = size >> 2;
    while (nw--) {
        ck = ((ck << 1) | (ck >> 31)) ^ *w++;
    }
    uint32_t rem = size & 3u;
    if (rem) {
        uint32_t last = 0u;
        const uint8_t *b = (const uint8_t *)w;
        for (uint32_t i = 0; i < rem; i++) last |= ((uint32_t)b[i]) << (i * 8u);
        ck = ((ck << 1) | (ck >> 31)) ^ last;
    }
    return ck;
}

static __attribute__((noinline)) uint8_t r8_to_bcd(uint32_t v) {
    uint32_t hi = 0u;
    while (v >= 10u) { v -= 10u; hi += 16u; }
    return (uint8_t)(hi | v);
}

static __attribute__((noinline)) void r8_gp0_fill(uint32_t bgr, uint32_t xy, uint32_t wh) {
    volatile uint32_t *gp0 = (volatile uint32_t *)0x1F801810u;
    volatile uint32_t *gp1 = (volatile uint32_t *)0x1F801814u;
    while ((*gp1 & 0x04000000u) == 0u) {}
    *gp1 = 0x04000000u;
    *gp0 = 0x02000000u | bgr;
    *gp0 = xy;
    *gp0 = wh;
}

/* Boot-time sequential 2x CD-ROM preload of R8LZ archive (Menus, CharSel, Continue, Win & ALL 12 Stages).
 * Runs ONCE on 8 MB consoles before first file load; 0.0s instant skip on soft reset!
 * Hardware-safe: ALWAYS streams through < 2 MB bounce buffer (0x80180000) and CPU-copies to upper RAM. */
static int r8_arc_valid(const r8_arc_hdr_t *hdr, uint32_t arc_fp, uint32_t arc_sz) {
    return (hdr->magic == R8_ARC_MAGIC && hdr->fingerprint == arc_fp &&
            hdr->total_bytes == arc_sz && hdr->n_entries > 0u && hdr->n_entries <= 256u);
}

static __attribute__((noinline)) void cota_ram8_preload(ram8_cache_t *c) {
    if (s_ram8_pre_tried) return;
    s_ram8_pre_tried = 1u;

    uint32_t arc_lba  = U32(R8_PRE_INFO_VA + 0u);
    uint32_t arc_secs = U32(R8_PRE_INFO_VA + 4u);
    uint32_t arc_fp   = U32(R8_PRE_INFO_VA + 8u);
    uint32_t arc_sz   = arc_secs << 11;
    if (arc_lba == 0u || arc_secs == 0u || arc_sz > (RAM8_PIN_END - RAM8_ARC_BASE)) return;

    const r8_arc_hdr_t *hdr = (const r8_arc_hdr_t *)RAM8_ARC_BASE;
    if (r8_arc_valid(hdr, arc_fp, arc_sz)) goto ready;

    /* Stream in 128 KB (64-sector) sequential 2x chunks via < 2 MB bounce buffer @ 0x80180000 */
    ((void (*)(void))CD_SET_DATA_FN)();
    uint32_t done = 0u;
    while (done < arc_secs) {
        if (done >= 64u && (U16(PAD1_ADDR) & PAD_SELECT)) return;
        uint32_t chunk = arc_secs - done;
        if (chunk > 64u) chunk = 64u;
        uint32_t t = arc_lba + done + 150u;
        uint32_t mm = 0u, ss = 0u;
        while (t >= 4500u) { t -= 4500u; mm++; }
        while (t >= 75u)   { t -= 75u;   ss++; }
        uint8_t loc[4];
        loc[0] = r8_to_bcd(mm);
        loc[1] = r8_to_bcd(ss);
        loc[2] = r8_to_bcd(t);
        loc[3] = 0u;
        if (!((int (*)(int, void *, void *))CD_CONTROL_FN)(2, loc, (void *)0)) return;
        if (!((int (*)(int, void *, int))CD_READ_FN)((int)chunk, (void *)0x80180000u, 0x80)) return;
        while (((int (*)(int, void *))CD_READ_SYNC_FN)(0, (void *)0) > 0) {}
        (void)ram8_wcopy_cksum((uint32_t *)(RAM8_ARC_BASE + (done << 11)), (const uint32_t *)0x80180000u, chunk << 9);
        done += chunk;
        uint32_t w = 0u;
        for (uint32_t acc = done * 236u; acc >= arc_secs; acc -= arc_secs) w++;
        r8_gp0_fill(0x00241810u, (212u << 16) | 40u, (10u << 16) | 240u);
        r8_gp0_fill(0x00FFE030u, (214u << 16) | 42u, (6u << 16) | w);
    }

    if (!r8_arc_valid(hdr, arc_fp, arc_sz)) return;
ready:
    s_ram8_arc_ready = 1u;
    c->pin_head = RAM8_ARC_BASE + arc_sz;
    c->head_va  = c->pin_head;
}

static __attribute__((noinline)) const r8_arc_ent_t *ram8_arc_find(const char *path) {
    if (!s_ram8_arc_ready || !path) return 0;
    const r8_arc_hdr_t *hdr = (const r8_arc_hdr_t *)RAM8_ARC_BASE;
    if (hdr->magic != R8_ARC_MAGIC) return 0;
    const r8_arc_ent_t *ents = (const r8_arc_ent_t *)(RAM8_ARC_BASE + sizeof(r8_arc_hdr_t));
    uint32_t n = hdr->n_entries;
    for (uint32_t i = 0u; i < n; i++) {
        if (ram8_streq(ents[i].path, path)) return &ents[i];
    }
    return 0;
}

static __attribute__((noinline)) ram8_ent_t *ram8_find(ram8_cache_t *c, const char *path) {
    if (!path || c->magic != RAM8_HDR_MAGIC) return 0;
    for (uint32_t i = 0; i < RAM8_MAX_ENTRIES; i++) {
        ram8_ent_t *e = &c->ent[i];
        if (e->magic == RAM8_ENT_MAGIC && ram8_streq(e->path, path)) {
            uint32_t alloc = (e->size + 15u) & ~15u;
            if (e->size > 0u && e->data_va >= RAM8_POOL_START && e->data_va + alloc <= RAM8_POOL_END) {
                return e;
            }
            e->magic = 0u;
        }
    }
    return 0;
}

static __attribute__((noinline)) void ram8_store(ram8_cache_t *c, const char *path, uint32_t pos_bcd, uint32_t dst_va, uint32_t size) {
    if (!path || size == 0u || size > RAM8_MAX_FILE_SZ) return;
    uint32_t alloc = (size + 15u) & ~15u;
    if ((dst_va & 3u) || dst_va < 0x80010000u || dst_va + alloc > 0x80200000u) return;

    uint32_t lru_base = s_ram8_arc_ready ? c->pin_head : RAM8_PIN_START;
    uint32_t slot_start = lru_base;
    if (path[1] == 'P') {
        if (path[2] == '2') slot_start += 0x0008E000u; /* +568 KB: P2 never evicts P1! */
    } else {
        uint32_t ring_lo = lru_base + 0x0010E000u;
        if (ring_lo + alloc > RAM8_LRU_END) ring_lo = lru_base;
        if (c->head_va < ring_lo || c->head_va + alloc > RAM8_LRU_END) c->head_va = ring_lo;
        slot_start = c->head_va;
        c->head_va = slot_start + alloc;
    }
    uint32_t slot_end = slot_start + alloc;
    if (slot_end > RAM8_LRU_END) return;

    ram8_ent_t *free_ent = 0, *oldest = &c->ent[0];
    for (uint32_t i = 0; i < RAM8_MAX_ENTRIES; i++) {
        ram8_ent_t *e = &c->ent[i];
        if (e->magic == RAM8_ENT_MAGIC) {
            uint32_t e_end = e->data_va + ((e->size + 15u) & ~15u);
            if (ram8_streq(e->path, path) || (e->data_va < slot_end && e_end > slot_start)) {
                e->magic = 0u;
                c->evicts++;
            } else if (e->lru < oldest->lru) {
                oldest = e;
            }
        }
        if (e->magic != RAM8_ENT_MAGIC && !free_ent) free_ent = e;
    }
    if (!free_ent) { free_ent = oldest; c->evicts++; }

    uint32_t i = 0;
    while (i < 23u && path[i]) { free_ent->path[i] = path[i]; i++; }
    if (i == 0u || path[i]) return;
    free_ent->path[i] = 0;

    free_ent->cksum   = ram8_wcopy_cksum((uint32_t *)slot_start, (const uint32_t *)dst_va, (size + 3u) >> 2);
    free_ent->pos_bcd = pos_bcd;
    free_ent->dst_va  = dst_va;
    free_ent->size    = size;
    free_ent->data_va = slot_start;
    free_ent->lru     = ++c->seq;
    free_ent->magic   = RAM8_ENT_MAGIC;
}

/* Hooked at SLUS_000.44 0x800B802C (replaces jal 0x800B79B0) */
int cota_cd_stat(uint32_t *out, const char *path) {
    if (psx_has_8mb() && out && path) {
        ram8_cache_t *c = ram8_cache_get();
        cota_ram8_preload(c);
        const r8_arc_ent_t *ae = ram8_arc_find(path);
        if (ae) {
            out[0] = ae->key_b;
            out[1] = ae->raw_size;
            return 0;
        }
        ram8_ent_t *e = ram8_find(c, path);
        if (e) {
            out[0] = e->pos_bcd;
            out[1] = e->size;
            return 0;
        }
    }
    return ((int (*)(uint32_t *, const char *))ORIG_CD_STAT)(out, path);
}

/* Hooked at SLUS_000.44 0x800B6E34, 0x800B70A8, 0x800B8090, 0x800B81B4 (replaces jal 0x800B7A44).
 * 1) Checks permanently-pinned R8LZ archive (Menus, CharSel, Continue, Win & ALL 12 Stages -> ~0.04s!)
 * 2) Checks Dynamic LRU Fighter/AVF cache (1,326 KB -> fits P1 + P2 + both AVFs simultaneously!)
 * 3) On miss, lets ORIG_CD_LOAD_FILE DMA strictly into < 2 MB dst, then stores into Dynamic LRU. */
int cota_cd_load_file(const char *path, void *dst, int show_loading) {
    if (!psx_has_8mb()) {
        return ((int (*)(const char *, void *, int))ORIG_CD_LOAD_FILE)(path, dst, show_loading);
    }

    uint32_t dst_va = (uint32_t)dst;
    ram8_cache_t *c = ram8_cache_get();
    cota_ram8_preload(c);

    if (path && (dst_va & 3u) == 0u && dst_va >= 0x80010000u && dst_va < 0x80200000u) {
        uint32_t hit_pos = 0u, hit_sz = 0u;
        /* Tier 1: Permanently resident R8LZ Archive (zero CD, ~10-15 MB/s LZ4 decode!) */
        const r8_arc_ent_t *ae = ram8_arc_find(path);
        if (ae && dst_va + ((ae->raw_size + 3u) & ~3u) <= 0x80200000u) {
            U32(CD_ABORT_FLAG) = 0u;
            const uint8_t *src = (const uint8_t *)(RAM8_ARC_BASE + ae->data_off);
            uint32_t got;
            if (ae->cmp_size == ae->raw_size) {
                (void)ram8_wcopy_cksum((uint32_t *)dst_va, (const uint32_t *)src, (ae->raw_size + 3u) >> 2);
                got = ae->raw_size;
            } else {
                got = ((uint32_t (*)(uint8_t *, const uint8_t *, uint32_t))0x80018950u)(
                    (uint8_t *)dst_va, src, ae->cmp_size
                );
            }
            if (got == ae->raw_size && ram8_cksum_bytes((const uint8_t *)dst_va, ae->raw_size) == ae->raw_cksum) {
                c->seq++;
                hit_pos = ae->key_b;
                hit_sz  = ae->raw_size;
                goto hit_ok;
            }
            c->ck_fail++;
        }

        /* Tier 2: Dynamic Fighter/AVF LRU cache */
        ram8_ent_t *e = ram8_find(c, path);
        if (e && dst_va + ((e->size + 3u) & ~3u) <= 0x80200000u) {
            U32(CD_ABORT_FLAG) = 0u;
            if (ram8_wcopy_cksum((uint32_t *)dst_va, (const uint32_t *)e->data_va, (e->size + 3u) >> 2) == e->cksum) {
                e->lru  = ++c->seq;
                hit_pos = e->pos_bcd;
                hit_sz  = e->size;
                goto hit_ok;
            }
            c->ck_fail++;
            e->magic = 0u;
        }
        if (0) {
hit_ok:
            c->hits++;
            U32(CDL_FILE_POS_ADDR) = hit_pos;
            U32(CDL_FILE_SZ_ADDR)  = hit_sz;
            bios_flush_cache();
            return 1;
        }
    }

    U32(CD_EXACT_SZ_ADDR) = 0u;
    /* 8 MB mode: suppress "NOW LOADING" splash even on first-encounter cold fighter reads (2 MB stays stock) */
    if (!((int (*)(const char *, void *, int))ORIG_CD_LOAD_FILE)(path, dst, 0)) return 0;
    c->misses++;
    ram8_store(c, path, U32(CD_EXACT_POS_ADDR), dst_va, U32(CD_EXACT_SZ_ADDR));
    return 1;
}

static inline void write_u32_unaligned(uint32_t addr, uint32_t val) {
    U8(addr)      = (uint8_t)(val & 0xFFu);
    U8(addr + 1u) = (uint8_t)((val >> 8) & 0xFFu);
    U8(addr + 2u) = (uint8_t)((val >> 16) & 0xFFu);
    U8(addr + 3u) = (uint8_t)((val >> 24) & 0xFFu);
}

/* Twin: cota_patch_exe.unpack_fdx(). Records {u8 b, u16 rel}: (b&0x7F)==0x7F skips 127 ftbl entries,
 * else advance (b&0x7F) 6-byte entries; bit 7 = entry also remapped in the P2 slot (rel + segment drift). */
__attribute__((noinline, section(".text.fdx")))
static void apply_stock_frames_slot(uint32_t ch, uint32_t base_va, uint32_t lo_tbl_va, uint32_t p2) {
    if (ch >= 13u) return;
    const fdx_hdr_t *h = &FDX_HDR[ch];
    const uint8_t *e = (const uint8_t *)FDX_DATA_VA + h->ent_off;
    const fdx_seg_t *sg = FDX_SEG + h->seg_idx;
    uint32_t ns = h->n_seg;
    uint32_t lo_va = U32(lo_tbl_va + ch * 8u);
    uint32_t at = base_va + h->ftbl_base;
    for (uint32_t k = h->n_rec; k != 0u; k--, e += 3) {
        uint32_t b = e[0];
        uint32_t rel = (uint32_t)e[1] | ((uint32_t)e[2] << 8);
        uint32_t d = b & 0x7Fu;
        if (d == 0x7Fu) { at += 0x7Fu * 6u; continue; }
        at += d * 6u;
        if (p2) {
            if (!(b & 0x80u)) continue;
            int32_t drift = 0;
            for (uint32_t j = 0; j < ns; j++) if (sg[j].rel <= rel) drift = sg[j].drift;
            rel = (uint32_t)((int32_t)rel + drift);
        }
        write_u32_unaligned(at, lo_va + rel);
    }
}

/* Hooked at SLUS_000.44 0x800B8570 (P1) and 0x800B85B8 (P2).
 * Restored P1/P2 BINs already load with CPS2 frames; if ARCADE FRAMES=OFF, remap to stock PS1 frames. */
void cota_on_char_load(uint32_t ovl_idx, uint32_t a1) {
    ((void (*)(uint32_t, uint32_t))ORIG_LOAD_CHAR)(ovl_idx, a1);
    if (ovl_idx >= 14u && ovl_idx <= 26u) {
        s_init_patched = 0u;
        s_sel_patched = 0u;
        s_p1_ch = (uint8_t)(ovl_idx - 14u);
        if (!ex_opt_arcade_frames()) apply_stock_frames_slot(s_p1_ch, P1_BASE_VA, P1_LO_TBL_VA, 0u);
        ram8_raw_arm(0u, s_p1_ch);
    } else if (ovl_idx >= 27u && ovl_idx <= 39u) {
        s_p2_ch = (uint8_t)(ovl_idx - 27u);
        if (!ex_opt_arcade_frames()) apply_stock_frames_slot(s_p2_ch, P2_BASE_VA, P2_LO_TBL_VA, 1u);
        ram8_raw_arm(1u, s_p2_ch);
    }
}

static void patch_loaded_overlay(void) {
    /* Case A: B/INIT.BIN loaded at 0x800E0600 */
    volatile uint32_t *ib = (volatile uint32_t *)0x800E7E60u;
    __asm__("" : "+r"(ib));
    if (ib[0x84u >> 2] == 0x254A8554u) {
        s_p1_ch = 0xFFu;
        s_p2_ch = 0xFFu;
        ram8_raw_disarm_all();
        s_sel_patched = 0u;
        s_init_patched = 1u;
        modes_on_title_load();
        ex_clut_invalidate();

        /* 1. Keep 0x800E25D0 enabled -> patched XMOVIE_N.EXE displays ONLY the native CAPCOM logo! */
        /* 2. Nudge X-MEN logo up 9px (BG2 scroll Y 32 -> 41) for clean framing above 7 fixed menu options */
        if (U32(0x800E8290u) == 0x24170020u) U32(0x800E8290u) = 0x24170029u;
        /* 3. Suppress stock BG1 menu text + '>' tile draw (Saturn-style 7-item rolling menu drawn via OT!) */
        uint32_t m = (uint32_t)cota_title_menu;
        ib[0x80u >> 2] = 0x3C0A0000u | (((m + 0x8000u) >> 16) & 0xFFFFu);
        ib[0x84u >> 2] = 0x254A0000u | (m & 0xFFFFu);
        ib[0x20u >> 2] = 0x03E00008u; /* 0x800E7E80: jr $ra (skip '>' BG1 tile write) */
        ib[0x24u >> 2] = 0u;          /* 0x800E7E84: nop */
        /* 4. Expand cursor range 0..2 -> 0..6 (7 items) & Saturn-snappy 15s (900f) Attract idle timeout */
        ib[0xB4u >> 2] = 0x24170384u; /* 0x800E7F14: li $s7, 900 (15s idle -> Attract Mode!) */
        ib[0xF0u >> 2] = 0x24170007u; /* 0x800E7F50: li $s7, 7 */
        ib[0x12Cu >> 2] = 0x24170006u;/* 0x800E7F8C: li $s7, 6 */
        /* 5. Gate Title Screen input & dispatch all 7 menu entries */
        ib[0xC8u >> 2] = JAL_INSN(cota_title_pad_hook);

        bios_flush_cache();
        return;
    }

    /* Case B: B/SEL.BIN (Character Select) loaded at 0x800E0600 */
    volatile uint32_t *sb = (volatile uint32_t *)0x801BB9C4u;
    __asm__("" : "+r"(sb));
    if (sb[0] == 0x3042000Fu && sb[1] == 0x10400014u) {
        s_p1_ch = 0xFFu;
        s_p2_ch = 0xFFu;
        ram8_raw_disarm_all();
        s_init_patched = 0u;
        s_sel_patched = 1u;
        s_portraits_uploaded = 0u;

        sb[0] = J_INSN(cota_sel_nav_hook);
        sb[1] = 0u;

        /* Set cursor XY for Row 2: Slot 10 (JUG), Slot 11 (MAG), Slot 12 (AKU) */
        volatile uint16_t *xy = (volatile uint16_t *)0x801BC26Au;
        __asm__("" : "+r"(xy));
        xy[0] = 0x00E0u; xy[1] = 0x0070u;
        xy[2] = 0x0100u; xy[3] = 0x0070u;
        xy[4] = 0x0120u; xy[5] = 0x0070u;

        /* Group Battle direct-launch bypass vs normal Character Select restore */
        volatile uint32_t *se = (volatile uint32_t *)0x800E16B8u;
        __asm__("" : "+r"(se));
        if (cota_grp_skip_sel) {
            cota_do_grp_skip_sel();
            se[0] = 0x03E00008u; /* jr $ra */
            se[1] = 0u;
        } else {
            se[0] = 0x93D60893u; /* stock: lbu $s6, 2195($s8) */
            se[1] = 0u;
        }

        bios_flush_cache();
        return;
    }
    /* Handle cached B/SEL.BIN re-entry (already patched with cota_sel_nav_hook) */
    if (sb[0] == J_INSN(cota_sel_nav_hook)) {
        volatile uint32_t *se = (volatile uint32_t *)0x800E16B8u;
        __asm__("" : "+r"(se));
        if (cota_grp_skip_sel) {
            cota_do_grp_skip_sel();
            se[0] = 0x03E00008u;
            se[1] = 0u;
            bios_flush_cache();
            return;
        } else if (se[0] == 0x03E00008u) {
            se[0] = 0x93D60893u;
            se[1] = 0u;
            bios_flush_cache();
            return;
        }
    }

    /* Case C: B/DEMO.BIN loaded at 0x801EAE00 -> Capcom-style Alternating 100% Native Attract Cycle!
     *   IMPORTANT: NEVER patch 0x801EAF14..0x801EAF30 (`jal 0x80020364` & `jal 0x80020384`), which load
     *   S/MISC.AVF (all HUD life bars, timer, KO/POW, portraits) on cold boot & after XMOVIE_N.EXE!
     *   s_attract_phase state machine:
     *     0 (Cold boot, right after Capcom + Native Opening Attract): HUD init -> Title Screen (next: 1).
     *     1 (Odd Title standby idle):  skip XMOVIE_N -> B/DEMO.BIN CPU vs CPU + Ranking + Roster -> Title (next: 2).
     *     2 (Even Title standby idle): run XMOVIE_N case 1..4 (Native 60 FPS Opening Attract, no Capcom logo!)
     *                                  -> HUD re-init -> Title Screen (next: 1). */
    static uint8_t s_attract_phase = 0u;
    volatile uint32_t *db = (volatile uint32_t *)0x801EAF08u;
    __asm__("" : "+r"(db));
    /* db[0] == 0x00010001u is ONLY true immediately after a fresh B/DEMO.BIN load (we overwrite db[0]
     * to 0x00010000u or 0x00000000u), so subsequent overlay loads while gm==0 NEVER advance phase! */
    if (U8(GAME_MODE_ADDR) == 0u && db[0] == 0x00010001u && db[1] == 0x0C02D031u && U32(0x801EAE94u) == 0x24170063u) {
        if (s_attract_phase == 1u) {
            s_attract_phase = 2u;
            db[0] = 0x00010000u;        /* hi16=skip_first=1: skip XMOVIE_N, run CPU vs CPU DEMO.BIN! */
            db[11] = 0x0C0129D0u;       /* 0x801EAF34: jal   0x8004A740 */
            db[12] = 0u;
            db[13] = 0x0C0137B8u;       /* 0x801EAF3C: jal   0x8004DEE0 */
            db[14] = 0u;
            db[15] = 0x0C01371Bu;       /* 0x801EAF44: jal   0x8004DC6C */
            db[16] = 0u;
            db[17] = 0x0C0136F8u;       /* 0x801EAF4C: jal   0x8004DBE0 */
            volatile uint32_t *de = (volatile uint32_t *)0x801EAF90u;
            __asm__("" : "+r"(de));
            de[0] = 0x3C16800Du;        /* 0x801EAF90: lui   $s6, 0x800D */
            de[1] = 0x24170001u;        /* 0x801EAF94: li    $s7, 1 */
            de[2] = 0xAED7AA28u;        /* 0x801EAF98: sw    $s7, -21976($s6) [0x800CAA28 = 1 -> Title!] */
            de[3] = 0x0C011F8Au;        /* 0x801EAF9C: jal   0x80047E28 (yield 1 frame -> exits to Title!) */
            de[4] = 0x24020001u;        /* 0x801EAFA0: li    $v0, 1 */
            de[5] = J_INSN(0x801EAF9Cu);/* 0x801EAFA4: j     0x801EAF9C (0x801EAFA8 untouched!) */
        } else {
            /* Phase 0 (cold boot): skip_first=1 -> HUD init -> Title.
             * Phase 2 (even standby idle): skip_first=0 -> XMOVIE_N Native Opening -> HUD re-init -> Title! */
            db[0] = (s_attract_phase == 0u) ? 0x00010000u : 0x00000000u;
            s_attract_phase = 1u;
            db[11] = 0x3C16800Du;       /* 0x801EAF34: lui   $s6, 0x800D */
            db[12] = 0x24170001u;       /* 0x801EAF38: li    $s7, 1 */
            db[13] = 0xAED7AA28u;       /* 0x801EAF3C: sw    $s7, -21976($s6) [0x800CAA28 = 1 -> Title!] */
            db[14] = 0x0C011F8Au;       /* 0x801EAF40: jal   0x80047E28 (yield 1 frame) */
            db[15] = 0x24020001u;       /* 0x801EAF44: li    $v0, 1 */
            db[16] = J_INSN(0x801EAF40u);/* 0x801EAF48: j    0x801EAF40 */
            db[17] = 0u;                /* 0x801EAF4C: nop */
        }
        bios_flush_cache();
    }
}

/* Hooked at SLUS_000.44 0x800B3EE0 (replaces jal 0x800B84A0) */
void cota_on_overlay_load(uint32_t a0, uint32_t a1) {
    ((void (*)(uint32_t, uint32_t))ORIG_LOAD_OVL)(a0, a1);
    patch_loaded_overlay();
}

void port_orig_flush_ot(int a0) {
    /* Keep overlay/char/CD/mode hook symbols alive under --gc-sections */
    if (a0 == 0x7FFF) {
        cota_on_overlay_load(0u, 0u);
        cota_on_char_load(0u, 0u);
        (void)cota_cd_load_file(0, 0, 0);
        (void)cota_cd_stat(0, 0);
        cota_hp_init_hook();
        cota_post_match_hook();
        cota_fair_ai_cap();
        cota_fair_ai_delay();
    }
    ((void (*)(int))ORIG_FLUSH_OT)(a0);
}

uint32_t port_vblank_count(void) {
    return U32(VSYNC_CNT_ADDR);
}

uint16_t port_read_pad(void) {
    return *(volatile uint16_t *)PAD1_ADDR;
}

uint8_t port_is_title(void) {
    return (s_init_patched && U8(GAME_MODE_ADDR) == 1u && U32(TITLE_ART_VA) == 0x54415443u) ? 1u : 0u;
}

void port_card_bios_init(void) {
    /* Retail SLUS_000.44 uses libpad (SysEnqIntRP prio 1) and never called InitCARD2.
     * InitCARD2(0) disables BIOS pad polling; StartCARD2 enqueues BIOS card IRQ on prio 2;
     * _bu_init (A0:70) mounts bu00:/bu10: cleanly alongside libpad! */
    bios_init_card(0);
    bios_start_card();
    bios_bu_init();
}

void port_play_sfx(uint8_t sfx) {
    uint32_t id = (sfx == SFX_CONFIRM) ? 112u : (sfx == SFX_BACK) ? 115u : 113u;
    __asm__ volatile (
        ".set push\n"
        ".set noreorder\n"
        "addiu $sp, $sp, -40\n"
        "sw    $ra, 36($sp)\n"
        "sw    $s6, 32($sp)\n"
        "sw    $s7, 28($sp)\n"
        "sw    $s8, 24($sp)\n"
        "sw    $t0, 20($sp)\n"
        "sw    $t1, 16($sp)\n"
        "sw    $t2, 12($sp)\n"
        "sw    $t5,  8($sp)\n"
        "sw    $t6,  4($sp)\n"
        "sw    $t7,  0($sp)\n"
        "lui   $s8, 0x8004\n"
        "addiu $s8, $s8, -19112\n"   /* 0x8003B558 */
        "move  $v1, %0\n"
        "jal   0x800719D0\n"
        "nop\n"
        "lw    $t7,  0($sp)\n"
        "lw    $t6,  4($sp)\n"
        "lw    $t5,  8($sp)\n"
        "lw    $t2, 12($sp)\n"
        "lw    $t1, 16($sp)\n"
        "lw    $t0, 20($sp)\n"
        "lw    $s8, 24($sp)\n"
        "lw    $s7, 28($sp)\n"
        "lw    $s6, 32($sp)\n"
        "lw    $ra, 36($sp)\n"
        "addiu $sp, $sp, 40\n"
        ".set pop\n"
        :: "r"(id)
        : "$v0", "$v1", "$a0", "$a1", "$a2", "$a3", "$t3", "$t4", "$t8", "$t9", "memory"
    );
}

static int is_charsel_active(void) {
    if (!s_sel_patched) return 0;
    if (U32(0x801BB9C4u) != J_INSN(cota_sel_nav_hook)) return 0;
    uint8_t mode = U8(GAME_MODE_ADDR);
    if (mode != 2u && mode != 3u) return 0;
    if (U8(SEL_DONE_ADDR) != 0u) return 0;
    return (U8(P1_SEL_ON_ADDR) != 0u || U8(P2_SEL_ON_ADDR) != 0u);
}

uint8_t port_card_mode(void) {
    /* 2 = idle (safe for InitCARD2/load/create/refresh + _card_write): Title Screen or EX/Ach menu (B/INIT.BIN resident!) */
    if (port_is_title() && (ex_ach_is_open() != 0u || cota_title_alive > 0u)) return 2u;
    /* 1 = safe for async _card_write only during live battle (zero CD reads in flight) */
    uint8_t mode = U8(GAME_MODE_ADDR);
    if ((mode == 2u || mode == 3u) && !is_charsel_active() && U16(GAME_STATE_ADDR) == 8u) {
        uint16_t hp1 = U16(P1_HP_ADDR);
        uint16_t hp2 = U16(P2_HP_ADDR);
        if (hp1 <= MAX_HP && hp2 <= MAX_HP && (hp1 > 0u || hp2 > 0u)) return 1u;
    }
    return 0u;
}

void port_on_options_changed(uint8_t arc_frames, uint8_t hidden_on, uint8_t fair_ai) {
    (void)arc_frames;
    cota_hidden_on = hidden_on;
    U8(FAIR_AI_FLAG_ADDR) = fair_ai;
    if (!hidden_on && is_charsel_active()) {
        if (U8(P1_SLOT_ADDR) >= 10u) U8(P1_SLOT_ADDR) = 2u;
        if (U8(P2_SLOT_ADDR) >= 10u) U8(P2_SLOT_ADDR) = 7u;
    }
}

void port_draw_extra(uint8_t hidden_on) {
    /* Mode overlays (Group Battle Setup/Draft, Survival Clear/Over, Group Intermission/Victory) */
    if (modes_ui_active()) {
        modes_draw_overlay();
        return;
    }

    /* Upgraded Saturn-style Title Screen (MARVEL badge + CHILDREN OF THE ATOM + fixed 7-item menu + 8MB badge) */
    if (s_init_patched && U8(GAME_MODE_ADDR) == 1u && cota_title_alive) {
        modes_draw_title(psx_has_8mb(), (int)(cota_title_alive >= 2u));
        return;
    }

    /* Live Survival / Group Battle HUD during active battle */
    if (modes_ex_mode() != EXMODE_NONE && !is_charsel_active() && U16(GAME_STATE_ADDR) == 8u && U16(0x8003BDDEu) == 4u) {
        modes_draw_battle_hud();
        return;
    }

    if (!hidden_on || !is_charsel_active()) return;

    /* Upload Row-2 portraits (JUG, MAG, AKU) & Akuma bust from B/SEL.BIN @ 0x801C0F50 once per CharSel entry */
    if (!s_portraits_uploaded) {
        osd_upload_portraits((const void *)PORTRAITS_SEL_VA);
        s_portraits_uploaded = 1u;
    }

    /* Draw visible Row 2 portrait boxes directly beneath Colossus (129), Psylocke (161), Silver Samurai (193). */
    uint8_t on[2] = { U8(P1_SEL_ON_ADDR), U8(P2_SEL_ON_ADDR) };
    uint8_t sl[2] = { U8(P1_SLOT_ADDR),   U8(P2_SLOT_ADDR)   };

    for (int p = 0; p < 2; p++) {
        if (on[p] && sl[p] == 12u) osd_portrait_akuma_bust(p ? 256 : 0, 24, 96, 72, p ^ 1);
    }

    for (int i = 0; i < 3; i++) {
        int bx = 129 + i * 32;
        uint8_t slot = (uint8_t)(10 + i);
        int is1 = (on[0] && sl[0] == slot);
        int is2 = (on[1] && sl[1] == slot);
        osd_rect(bx + 1, 82, 28, 28, 0x880040u, 0);
        osd_portrait_small(bx + 1, 82, i);
        osd_outline(bx, 81, 30, 30, is1 ? 0x40F0FFu : 0xF8F8F8u);
        if (is1) osd_outline(bx + 1, 82, 28, 28, 0xFFE840u);
        if (is2) {
            int off = is1 ? 2 : 0;
            int w   = 30 - off * 2;
            osd_outline(bx + off,     81 + off, w,     w,     0x8040FFu);
            osd_outline(bx + off + 1, 82 + off, w - 2, w - 2, 0xC060FFu);
        }
    }

    int any = 0;
    for (int p = 0; p < 2; p++) if (on[p] && sl[p] >= 10u) any = 1;
    if (any) {
        osd_begin_text();
        for (int p = 0; p < 2; p++) {
            if (!on[p]) continue;
            if (sl[p] == 12u) osd_text_spaced(p ? 260 : 12, 10, "AKUMA", OSD_PAL_RED);
            if (sl[p] >= 10u && sl[p] < 13u) {
                int bx = 129 + (int)(sl[p] - 10u) * 32;
                osd_text(bx + (p ? 12 : 3), p ? 100 : 83, p ? "2P" : "1P", p ? OSD_PAL_RED : OSD_PAL_GOLD);
            }
        }
    }
}

void port_tick(uint8_t arc_frames, uint8_t hidden_on, uint8_t inf_super_on,
               uint8_t ach_enabled, uint8_t fair_ai) {
    (void)arc_frames;
    cota_hidden_on = hidden_on;
    U8(FAIR_AI_FLAG_ADDR) = fair_ai;
    if (cota_title_alive > 0u) cota_title_alive--;
    /* Title live (pad hook refreshes alive=3 each frame): the next load keeps this Y until a new screen ticks */
    U16(NOWLOAD_Y_ADDR) = cota_title_alive ? NOWLOAD_Y_TITLE : NOWLOAD_Y_STOCK;

    /* Lazily patch B/SEL.BIN as soon as it finishes loading (covers all overlay load paths!) */
    if (U32(0x801BB9C4u) == 0x3042000Fu && U32(0x801BB9C8u) == 0x10400014u) {
        patch_loaded_overlay();
    }

    /* Honor Title Screen ACHIEVEMENTS / EX OPTIONS selection */
    if (cota_open_req) {
        uint8_t req = cota_open_req;
        cota_open_req = 0u;
        ex_ach_open(req);
    }

    /* Drive Saturn Survival / Group Battle / Title menu mode state machine */
    modes_tick(hidden_on, ach_enabled);

    /* Maintain Title Screen / CharSel input gate + 8-frame close cooldown */
    uint8_t open_now = (uint8_t)(ex_ach_is_open() || modes_ui_active());
    if (open_now) {
        s_was_open = 1u;
        s_close_cooldown = 0u;
        cota_menu_block = 1u;
    } else if (s_was_open) {
        s_was_open = 0u;
        s_close_cooldown = 8u;
        cota_menu_block = 1u;
    } else if (s_close_cooldown > 0u) {
        s_close_cooldown--;
        cota_menu_block = (s_close_cooldown > 0u) ? 1u : 0u;
    } else {
        cota_menu_block = 0u;
    }

    volatile uint8_t *gb = (volatile uint8_t *)0x8003B558u;
    __asm__("" : "+r"(gb));
    uint8_t  mode = gb[0x1F46u];
    uint16_t gs   = *(volatile uint16_t *)(gb + 0x0884u);
    int charsel   = is_charsel_active();

    /* Reset Arcade run state on Title/Versus or fresh Character Select */
    if (mode != 2u || charsel) {
        s_round_streak = 0u;
        s_match_perfects = 0u;
        s_match_used_super = 0u;
        s_start_credits = 0xFFu;
        s_used_continue = 0u;
    } else if (gs == 20u) {
        s_used_continue = 1u;
    }

    volatile uint16_t *p1_sup = (volatile uint16_t *)(gb + 0x0194u);
    volatile uint16_t *p2_sup = (volatile uint16_t *)(gb + 0x0594u);
    uint16_t hp1  = *(volatile uint16_t *)(gb + 0x0190u);
    uint16_t hp2  = *(volatile uint16_t *)(gb + 0x0590u);
    uint16_t sup1 = *p1_sup;

    int in_real_mode = (mode == 2u || mode == 3u);
    int in_battle = in_real_mode && !charsel && (gs == 8u) &&
                    (hp1 <= MAX_HP && hp2 <= MAX_HP && (hp1 > 0u || hp2 > 0u));

    if (inf_super_on && in_battle) {
        *p1_sup = 142u;
        *p2_sup = 142u;
        gb[0x0198u] = 2u;
        gb[0x0598u] = 2u;
    }

    uint8_t  rwin1 = gb[0x0802u];
    uint16_t mwins = *(volatile uint16_t *)(gb + 0x084Eu);

    if (!ach_enabled || !in_battle) {
        s_in_round = 0u;
        s_super_window = 0u;
        if (!in_real_mode || charsel) s_match_awarded = 0u;
        goto save_prev;
    }

    /* Track Arcade credit usage for Uncanny Master (No-Continue Clear) */
    if (mode == 2u) {
        uint8_t cred = gb[0x0BD9u];
        if (s_start_credits == 0xFFu) s_start_credits = cred;
        else if (cred < s_start_credits) s_used_continue = 1u;
    }

    if (rwin1 == 0u) {
        s_match_awarded = 0u;
        if (s_prev_rwin1 != 0u || (!s_in_round && hp1 == MAX_HP && hp2 == MAX_HP)) {
            s_match_perfects = 0u;
            s_match_used_super = 0u;
        }
    }

    /* Track Hyper X activation window (~2.5s after spending full X-Power gauge) */
    if (s_prev_p1_sup >= 140u && sup1 < 40u) {
        s_super_window = 150u;
        s_match_used_super = 1u;
    } else if (s_super_window > 0u) {
        s_super_window--;
    }

    if (hp1 == MAX_HP && hp2 == MAX_HP) s_in_round = 1u;

    uint8_t p1_cid = (uint8_t)(*(volatile uint16_t *)(gb + 0x0054u) >> 1);
    uint8_t p2_cid = (uint8_t)(*(volatile uint16_t *)(gb + 0x0454u) >> 1);
    uint32_t m = 0u;
    uint8_t is_arc = (mode == 2u && modes_ex_mode() == EXMODE_NONE) ? 1u : 0u;

    if (s_in_round) {
        if (hp2 < s_prev_p2_hp && s_prev_p2_hp <= MAX_HP) m |= 1u;
        if (sup1 >= 142u) m |= 2u;

        uint8_t c1 = gb[0x0110u], c2 = gb[0x0111u];
        uint8_t combo = (c1 > c2) ? c1 : c2;
        if (combo >= 8u && p1_cid == 1u) m |= (1u << 21);
        if (combo >= 10u) { m |= 4u; if (p1_cid == 6u) m |= (1u << 25); }
        if (combo >= 15u) { m |= 8u; if (p1_cid == 0u) m |= (1u << 16); }

        if (hp2 == 0u && s_prev_p2_hp > 0u && hp1 > 0u) {
            s_in_round = 0u;
            if (is_arc && ++s_round_streak >= 6u) m |= (1u << 8);
            if ((gb[0x0113u] & 0x10u) != 0u || s_super_window > 0u) {
                s_match_used_super = 1u;
                m |= (1u << 4);
                if (p1_cid == 3u) m |= (1u << 19);
                if (is_arc && p2_cid == 11u) m |= (1u << 13);
            }
            if (hp1 >= MAX_HP) {
                m |= (1u << 6);
                if (p1_cid == 5u) m |= (1u << 23);
                if (p1_cid == 8u) m |= (1u << 27);
                if (is_arc) {
                    if (++s_match_perfects >= 2u) m |= (1u << 7);
                    if (p2_cid == 10u) m |= (1u << 11);
                    if (p2_cid == 11u) m |= (1u << 14);
                }
            } else if (hp1 < 25u) {
                m |= (1u << 5);
            }
        } else if (hp1 == 0u) {
            s_in_round = 0u;
            s_round_streak = 0u;
        }
    }

    if (!s_match_awarded && ((rwin1 >= 2u && s_prev_rwin1 < 2u) || (mwins > s_prev_mwins))) {
        s_match_awarded = 1u;
        if (p2_cid == 12u) m |= (1u << 28);
        if (is_arc) {
            if (!s_match_used_super) m |= (1u << 9);
            if (p2_cid == 10u) m |= (1u << 10);
            if (p2_cid == 11u) {
                m |= (1u << 12);
                if (!s_used_continue) m |= (1u << 15);
                if (p1_cid >= 10u && p1_cid <= 12u) m |= (1u << (19u + p1_cid));
            }
            static const uint8_t riv[] = {
                0u, 8u, 17u,  0u, 11u, 18u,  9u, 3u, 20u,
                2u, 10u, 22u, 4u, 11u, 24u,  7u, 0u, 26u,  0xFFu
            };
            for (const uint8_t *r = riv; *r != 0xFFu; r += 3) {
                if (p1_cid == r[0] && p2_cid == r[1]) m |= (1u << r[2]);
            }
        }
        s_match_perfects = 0u;
        s_match_used_super = 0u;
    }

    for (uint8_t id = 0u; m; id++, m >>= 1) {
        if (m & 1u) ex_ach_unlock(id);
    }

save_prev:
    s_prev_p2_hp  = hp2;
    s_prev_p1_sup = sup1;
    s_prev_rwin1  = rwin1;
    s_prev_mwins  = mwins;
}
