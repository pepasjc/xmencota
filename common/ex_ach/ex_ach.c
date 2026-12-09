/* ex_ach.c: Native COTA OT EX Options + Achievements + Popups + Dedicated Memory Card (60 FPS).
 * Matches COTA's original OPTIONS MENU & XvSF/MSH arcade aesthetic using COTA's
 * own XFONT.DAT shaded 8x8 bitmap font and native GPU OT primitives.
 */
#include "ex_ach.h"
#if defined(POPS_CARD) || defined(POPS_OSD) || defined(POPS_ACH)
/* safe_host(): 1 on PS2 POPS (COP0 PRid 0x200) or a PS2 / PS3 PS1-mode ROM (BIOS date word >= 0x20010000), where the
 * gates below take the no-card / no-OSD / no-achievement path.  One check for every gate: tools/cota_host.S
 * cota_safe_host (also behind the asm stubs in asm/cota_pops.c; tools/cota_patch_exe.py pops_gates).
 * PSX_HOST_FORCE_POPS (COTA_FORCE_POPS test variant): every host is safe. */
#ifdef PSX_HOST_FORCE_POPS
static inline int safe_host(void) { return 1; }
#else
extern int cota_safe_host(void);
#define safe_host() cota_safe_host()
#endif
#endif

/* POPS_ACH: on PS2 / PS3 no achievements at all: port_tick / modes_tick get ach_en = 0 (every ex_ach_unlock caller
 * checks it, so nothing unlocks and no popup is queued) and the ACHIEVEMENTS page says so */
static inline int ach_off(void) {
#ifdef POPS_ACH
    return safe_host();
#else
    return 0;
#endif
}

#define BGR_TOP_OPAQUE  0x480656u  /* COTA OPTIONS MENU deep crimson-purple top */
#define BGR_BOT_OPAQUE  0x54041Eu  /* COTA OPTIONS MENU deep royal indigo bottom */
#define BGR_TOP_SEMI    0x34043Eu
#define BGR_BOT_SEMI    0x3C0416u
#define BGR_CYAN_LINE   0xF0C040u  /* BGR: bright ice cyan rule */
#define BGR_GOLD_LINE   0x38C8F8u  /* BGR: bright arcade gold rule */

#define POP_FRAMES 210u            /* 3.5 seconds at 60 FPS */
#define MAX_ACHS   64u
#define POP_QSIZE  8u

#define OPT_ARCFRAMES 0u
#define OPT_HIDDEN    1u
#define OPT_FAIR_AI   2u
#define OPT_INFSUPER  3u
#define OPT_POPUPS    4u
#define OPT_FPS       5u

volatile uint8_t ex_rec_hide_popups __attribute__((section(".data.ex_rec"))) = 0u;

/* Contiguous state struct (single base-register access on MIPS -G0 saves ~600 B of .text!) */
static struct {
    uint32_t last_vb;
    uint32_t ach_lo;
    uint32_t ach_hi;
    uint16_t pad_prev;
    uint16_t pop_timer;
    uint16_t fps_frames;
    uint16_t surv_best;
    uint8_t  init;
    uint8_t  opts[6];              /* 0:arcframes, 1:hidden, 2:fair_ai, 3:infsuper(0), 4:popups, 5:fps */
    uint8_t  ui_mode;              /* 0=closed, 1=EX OPTIONS, 2=ACHIEVEMENTS */
    uint8_t  ach_direct;
    uint8_t  ex_sel;
    uint8_t  ach_sel;
    uint8_t  ach_scroll;
    uint8_t  rep_cnt;
    uint8_t  clut_done;
    uint8_t  pop_q[POP_QSIZE];
    uint8_t  pop_head, pop_tail, pop_active, pop_idx, fps_val;
    uint8_t  mc_wait, mc_recheck, mc_idle_seen;
} g_st;

/* ================================================================ Compact Achievement Strings */

static char *str_cat(char *dst, const char *src) {
    while (*src) *dst++ = *src++;
    *dst = 0;
    return dst;
}

static const uint8_t *nth_str(const uint8_t *p, uint32_t n) {
    while (n--) {
        while (*p++) ;
    }
    return p;
}

static uint8_t ach_pts(uint8_t i) {
    return (uint8_t)(((port_ach_pts5[i >> 1] >> ((i & 1u) << 2)) & 15u) * 5u);
}

static __attribute__((noinline)) char *ach_unpack(char *dst, uint8_t idx, uint8_t is_desc) {
    const uint8_t *s = nth_str(port_ach_text, (uint32_t)idx * 2u + is_desc);
    for (; *s; s++) {
        if (*s >= 0x80u) {
            dst = str_cat(dst, (const char *)nth_str(port_ach_dict, (uint32_t)(*s - 0x80u)));
        } else {
            *dst++ = (char)*s;
        }
    }
    *dst = 0;
    return dst;
}

/* ================================================================ Dedicated PS1 Memory Card Slot */
#define MC_BLK_MAGIC 0x56484341u   /* "ACHV" */
#define MC_BLK_OFF   0x200u        /* 5th sector (offset 512) of dedicated 1-block save */

typedef struct {
    uint32_t magic;
    uint16_t n;
    uint16_t version;
    uint8_t  bits[8];
    uint8_t  opts[6];              /* 0:arcframes, 1:hidden, 2:fair_ai, 3:infsuper(0), 4:popups, 5:fps */
    uint8_t  opts_valid;
    uint8_t  pad[1];
    uint32_t sum;
} mc_block_t;

struct ps_dirent {
    char  name[20];
    int   attr;
    int   size;
    void *next;
    int   head;
    char  sys[4];
};

typedef struct {
    int16_t  port;                 /* -1 unlocated, -2 no card/full, 0x00 slot 1, 0x10 slot 2 */
    int16_t  sector;               /* physical sector (d.head + 4) */
    int16_t  last_res;             /* last bios_card_write return value */
    uint8_t  state;                /* 0=init, 1=saved, 2=no card, 3=card full */
    uint8_t  loaded;
    uint8_t  pending;
    uint8_t  tries;
    uint8_t  inited;               /* 1 after InitCARD2(0)/StartCARD2/_bu_init */
    uint8_t  pad;
} mc_dbg_t;

/* Exported for emulator diagnostics / automated persistence tests */
mc_dbg_t g_mc_dbg;

/* Static MC I/O buffer (640 B) + dirent (40 B) in BSS — NEVER on COTA's 1 KB scratchpad stack! */
#define MC_BUF_SZ               (MC_BLK_OFF + 0x80u)
#define g_mc_buf                ((uint8_t *)0x801C0000u) /* Title-screen-only 640 B MC I/O scratch */
#define g_mc_tick_blk           ((uint8_t *)0x80018AA0u) /* 128 B static MC sector buf after fdeltas/lz4 (0x80018AA0..0x80018B20 < 0x80018B40) */
static struct ps_dirent g_mc_dir;
static char             g_mc_file[] = "bu00:BASLUS-00044ACH";

static char *mc_path(int slot) {
    g_mc_file[2] = slot ? '1' : '0';
    return g_mc_file;
}

static uint32_t mc_block_sum(const mc_block_t *b) {
    const uint8_t *p = (const uint8_t *)b;
    uint32_t s = 0x01234567u;
    for (uint32_t i = 0u; i < sizeof(*b) - 4u; i++) {
        s = ((s << 5) | (s >> 27)) + p[i];
    }
    return s;
}

static void mc_make_block(void *buf) {
    mc_block_t *b = (mc_block_t *)buf;
    ex_zero(buf, 0x80u);
    b->magic = MC_BLK_MAGIC;
    b->n = port_ach_count;
    b->version = 1u;
    ((uint32_t *)b->bits)[0] = g_st.ach_lo;
    ((uint32_t *)b->bits)[1] = g_st.ach_hi;
    for (uint32_t i = 0u; i < 6u; i++) b->opts[i] = g_st.opts[i];
    b->opts[OPT_INFSUPER] = 0u; /* never persist INFINITE X-POWER across boots */
    b->opts_valid = 1u;
    b->sum = mc_block_sum(b);
    /* Extension record at offset 0x40 of the 128-byte MC sector: Survival Best Streak */
    uint32_t *ext = (uint32_t *)((uint8_t *)buf + 0x40u);
    ext[0] = 0x31565253u; /* "SRV1" */
    ext[1] = (uint32_t)g_st.surv_best;
    ext[2] = ext[0] ^ (ext[1] + 0xA55AA55Au);
}

static void mc_mark_dirty(void) {
    g_mc_dbg.pending = 1u;
    g_mc_dbg.tries = 0u;
}

static void mc_locate(void) {
    g_mc_dbg.port = -1;
    for (int k = 0; k < 2; k++) {
        char *p = mc_path(k);
        ex_zero(&g_mc_dir, sizeof(g_mc_dir));
        bios_firstfile(p, &g_mc_dir);
        const char *fn = p + 5;
        int i = 0;
        while (fn[i] && g_mc_dir.name[i] == fn[i]) i++;
        if (fn[i] || g_mc_dir.name[i] || ((uint32_t)g_mc_dir.head - 64u) >= 960u || (g_mc_dir.head & 63)) continue;
        g_mc_dbg.port = (int16_t)(k ? 0x10 : 0x00);
        g_mc_dbg.sector = (int16_t)(g_mc_dir.head + (int)(MC_BLK_OFF / 0x80u));
        return;
    }
}

__attribute__((noinline))
static void mc_create(void) {
    char *p = 0;
    int fd = -1;
    for (int k = 0; k < 2 && fd < 0; k++) {
        p = mc_path(k);
        fd = bios_open(p, (1 << 16) | 0x200); /* create, 1 block (8 KB) */
    }
    if (fd < 0) return;
    bios_close(fd);

    ex_zero(g_mc_buf, MC_BUF_SZ);
    *(uint32_t *)g_mc_buf = 0x01114353u; /* 'S','C', 0x11 (1 icon frame), 0x01 (1 block) */
    uint8_t *tp = g_mc_buf + 4u;
    for (const char *s = port_card_title; *s; s++) {
        uint8_t c = (uint8_t)*s;
        *tp++ = (c == ' ') ? 0x81u : 0x82u;
        *tp++ = (c == ' ') ? 0x40u : (uint8_t)(c + 0x1Fu);
    }
    for (uint32_t i = 0u; i < 4u; i++) ((uint16_t *)(g_mc_buf + 0x60u))[i] = port_card_pal4[i];
    uint8_t *ic = g_mc_buf + 0x80u;
    for (uint32_t i = 0u; i < 64u; i++) {
        uint8_t b = port_card_icon_2bpp[i];
        *ic++ = (uint8_t)((b & 3u) | ((b & 0x0Cu) << 2));
        *ic++ = (uint8_t)(((b >> 4) & 3u) | ((b & 0xC0u) >> 2));
    }
    mc_make_block(g_mc_buf + MC_BLK_OFF);

    fd = bios_open(p, 2);
    if (fd >= 0) {
        bios_write(fd, g_mc_buf, (int)MC_BUF_SZ);
        bios_close(fd);
    }
}

static void mc_status_update(void) {
    if (g_mc_dbg.port >= 0) { g_mc_dbg.state = 1u; return; }
    g_mc_dbg.state = 2u;
    for (int k = 0; k < 2; k++) {
        ex_zero(&g_mc_dir, sizeof(g_mc_dir));
        if (bios_firstfile(k ? "bu10:*" : "bu00:*", &g_mc_dir)) g_mc_dbg.state = 3u;
    }
    if (g_st.ach_lo || g_st.ach_hi || g_st.surv_best) g_mc_dbg.pending = 1u;
}

static void mc_ensure_bios(void) {
    if (g_mc_dbg.inited) return;
    port_card_bios_init();
    g_mc_dbg.inited = 1u;
}

static void mc_refresh(void) {
    mc_ensure_bios();
    mc_locate();
    if (g_mc_dbg.port < 0 && (g_mc_dbg.pending || g_st.ui_mode != 0u)) {
        mc_create();
        mc_locate();
    }
    mc_status_update();
    g_mc_dbg.tries = 0u;
}

__attribute__((noinline))
static void mc_load(void) {
    int found = 0, got_opts = 0;

    mc_ensure_bios();
    for (int k = 0; k < 2; k++) {
        int fd = bios_open(mc_path(k), 1);
        if (fd < 0) continue;
        found++;
        if (bios_read(fd, g_mc_buf, (int)MC_BUF_SZ) == (int)MC_BUF_SZ) {
            const mc_block_t *b = (const mc_block_t *)(g_mc_buf + MC_BLK_OFF);
            if (b->magic == MC_BLK_MAGIC && b->sum == mc_block_sum(b) &&
                b->n <= port_ach_count && b->version == 1u) {
                g_st.ach_lo |= ((const uint32_t *)b->bits)[0];
                g_st.ach_hi |= ((const uint32_t *)b->bits)[1];
                if (b->n < port_ach_count) g_mc_dbg.pending = 1u; /* upgrade old 32-ach save cleanly */
                if (!got_opts && b->opts_valid == 1u) {
                    for (uint32_t i = 0u; i < 6u; i++) g_st.opts[i] = b->opts[i] & 1u;
                    g_st.opts[OPT_INFSUPER] = 0u;
                    got_opts = 1;
                }
                const uint32_t *ext = (const uint32_t *)(g_mc_buf + MC_BLK_OFF + 0x40u);
                if (ext[0] == 0x31565253u && ext[2] == (ext[0] ^ (ext[1] + 0xA55AA55Au))) {
                    uint16_t sb = (uint16_t)ext[1];
                    if (sb > g_st.surv_best) g_st.surv_best = sb;
                }
            }
        }
        bios_close(fd);
    }
    if (!found) mc_create();
    mc_locate();
    if (g_mc_dbg.port < 0) g_mc_dbg.port = -2;
    else if (found > 1) g_mc_dbg.pending = 1u; /* flush merged bits back to primary slot */
    mc_status_update();

    if (got_opts) {
        port_on_options_changed(g_st.opts[OPT_ARCFRAMES], g_st.opts[OPT_HIDDEN], g_st.opts[OPT_FAIR_AI]);
    }
    g_mc_dbg.loaded = 1u;
    g_mc_dbg.tries = 0u;
}

static __attribute__((noinline)) void mc_card_tick(void) {
#ifdef POPS_CARD
    if (safe_host()) return;       /* PS2 / PS3: no memory card I/O (open/read/firstfile/_card_write) */
#endif
    uint8_t mode = port_card_mode();
    if (mode >= 2u) {
        if (!g_st.mc_idle_seen) {
            g_st.mc_idle_seen = 1u;
            if (!g_mc_dbg.loaded) mc_load();
            else mc_refresh();
        } else if (g_mc_dbg.loaded && ++g_st.mc_recheck >= 240u) {
            g_st.mc_recheck = 0u;
            mc_refresh();
        }
    } else {
        g_st.mc_idle_seen = 0u;
    }

    if (g_st.mc_wait) { g_st.mc_wait--; return; }
    if (!g_mc_dbg.pending || g_mc_dbg.port < 0 || g_mc_dbg.tries >= 3u || !mode) return;
    mc_make_block(g_mc_tick_blk);
    g_mc_dbg.last_res = (int16_t)bios_card_write(g_mc_dbg.port, g_mc_dbg.sector, g_mc_tick_blk);
    if (g_mc_dbg.last_res == 1) { g_mc_dbg.pending = 0u; g_st.mc_wait = 120u; }
    else { g_st.mc_wait = 60u; g_mc_dbg.tries++; }
}

uint8_t ex_mc_state(void) {
    return g_mc_dbg.state;
}

const char *ex_mc_text(void) {
#ifdef POPS_CARD
    static const char pops_mc[] __attribute__((section(".rodata.init_ovl.pops"))) = "NOT SAVED ON PS2/PS3";
    if (safe_host()) return pops_mc;
#endif
    static char saved[] = "SAVED: MEMORY CARD 1";
    static const char *const err[2] = { "NO MEMORY CARD", "MEMORY CARD FULL" };
    if (g_mc_dbg.state == 1u) {
        saved[19] = g_mc_dbg.port ? '2' : '1';
        return saved;
    }
    return (g_mc_dbg.state >= 2u) ? err[g_mc_dbg.state - 2u] : "";
}

uint16_t ex_surv_best_get(void) {
    return g_st.surv_best;
}

void ex_surv_best_set(uint16_t best) {
    if (best > g_st.surv_best) {
        g_st.surv_best = best;
        mc_mark_dirty();
    }
}

/* ================================================================ Achievements & UI */

static int ach_is_unlocked(uint8_t i) {
    if (i < 32u) return (int)((g_st.ach_lo >> i) & 1u);
    return (int)((g_st.ach_hi >> (i - 32u)) & 1u);
}

void ex_clut_invalidate(void) { g_st.clut_done = 0u; }

void ex_ach_unlock(uint8_t idx) {
    if (idx >= port_ach_count || idx >= MAX_ACHS) return;
    if (idx < 32u) {
        uint32_t mask = 1u << idx;
        if (g_st.ach_lo & mask) return;
        g_st.ach_lo |= mask;
    } else {
        uint32_t mask = 1u << (idx - 32u);
        if (g_st.ach_hi & mask) return;
        g_st.ach_hi |= mask;
    }
    mc_mark_dirty();
    if (g_st.opts[OPT_POPUPS] && !ex_rec_hide_popups) {
        uint8_t next = (uint8_t)((g_st.pop_tail + 1u) % POP_QSIZE);
        if (next != g_st.pop_head) {
            g_st.pop_q[g_st.pop_tail] = idx;
            g_st.pop_tail = next;
        }
    }
}

void ex_ach_open(uint8_t mode) {
    g_st.ui_mode = mode;
    if (mode == 1u) { g_st.ex_sel = 0u; g_st.ach_direct = 0u; }
    if (mode == 2u) { g_st.ach_sel = 0u; g_st.ach_scroll = 0u; g_st.ach_direct = 1u; }
}

uint8_t ex_ach_is_open(void)        { return g_st.ui_mode; }
uint8_t ex_opt_arcade_frames(void)  { return g_st.init ? g_st.opts[OPT_ARCFRAMES] : 1u; }
uint8_t ex_opt_hidden_chars(void)   { return g_st.init ? g_st.opts[OPT_HIDDEN]    : 1u; }
uint8_t ex_opt_fair_ai(void)        { return g_st.init ? g_st.opts[OPT_FAIR_AI]   : 1u; }

static __attribute__((noinline)) void handle_ui_input(uint16_t pad, uint16_t nw) {
    if (g_st.ui_mode == 0u) return;

    uint16_t dir = pad & (PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT);
    uint16_t act = nw;
    if (dir && !(nw & dir)) {
        if (++g_st.rep_cnt >= 16u) {
            g_st.rep_cnt = 11u;
            act |= dir;
        }
    } else {
        g_st.rep_cnt = 0u;
    }

    if (g_st.ui_mode == 1u) {
        uint8_t old_sel = g_st.ex_sel;
        if (act & PAD_UP)   g_st.ex_sel = (g_st.ex_sel == 0u) ? 6u : (uint8_t)(g_st.ex_sel - 1u);
        if (act & PAD_DOWN) g_st.ex_sel = (g_st.ex_sel >= 6u) ? 0u : (uint8_t)(g_st.ex_sel + 1u);
        if (g_st.ex_sel != old_sel) port_play_sfx(SFX_MOVE);

        if (nw & (PAD_TRI | PAD_CIR)) {
            g_st.ui_mode = 0u;
            port_play_sfx(SFX_BACK);
            return;
        }
        if (nw & (PAD_LEFT | PAD_RIGHT | PAD_CROSS | PAD_START)) {
            uint8_t sel = g_st.ex_sel;
            if (sel >= 6u) {
                g_st.ui_mode = 0u;
                port_play_sfx(SFX_BACK);
            } else {
                g_st.opts[sel] ^= 1u;
                if (sel != OPT_INFSUPER) mc_mark_dirty();
                port_play_sfx(SFX_MOVE);
                if (sel <= OPT_FAIR_AI) {
                    port_on_options_changed(g_st.opts[OPT_ARCFRAMES], g_st.opts[OPT_HIDDEN], g_st.opts[OPT_FAIR_AI]);
                }
            }
        }
    } else if (g_st.ui_mode == 2u) {
        if (nw & (PAD_TRI | PAD_CIR)) {
            g_st.ui_mode = g_st.ach_direct ? 0u : 1u;
            port_play_sfx(SFX_BACK);
            return;
        }
        uint8_t cnt = port_ach_count;
        if (cnt == 0u) return;
        uint8_t old_sel = g_st.ach_sel;
        if (act & PAD_UP)    g_st.ach_sel = (g_st.ach_sel == 0u) ? (uint8_t)(cnt - 1u) : (uint8_t)(g_st.ach_sel - 1u);
        if (act & PAD_DOWN)  g_st.ach_sel = (uint8_t)((g_st.ach_sel + 1u) % cnt);
        if (act & PAD_LEFT)  g_st.ach_sel = (g_st.ach_sel >= 8u) ? (uint8_t)(g_st.ach_sel - 8u) : 0u;
        if (act & PAD_RIGHT) {
            g_st.ach_sel = (uint8_t)(g_st.ach_sel + 8u);
            if (g_st.ach_sel >= cnt) g_st.ach_sel = (uint8_t)(cnt - 1u);
        }
        if (g_st.ach_sel != old_sel) port_play_sfx(SFX_MOVE);
        if (g_st.ach_sel < g_st.ach_scroll) g_st.ach_scroll = g_st.ach_sel;
        if (g_st.ach_sel >= g_st.ach_scroll + 8u) g_st.ach_scroll = (uint8_t)(g_st.ach_sel - 7u);
    }
}

static void draw_mc_status(int y) {
    const char *mc = ex_mc_text();
    int n = 0;
    while (mc[n]) n++;
    if (!n) return;
    int tx = (352 - n * 8) >> 1;
    if (tx < 8) tx = 8;
    osd_text(tx, y, mc, (g_mc_dbg.state == 1u) ? OSD_PAL_GREEN : OSD_PAL_GOLD);
}

static __attribute__((noinline)) void draw_ex_options(void) {
    osd_grad(0, 0, 352, 224, BGR_TOP_OPAQUE, BGR_BOT_OPAQUE, 0);
    osd_rect(24, 34, 304, 1, BGR_CYAN_LINE, 0);
    osd_rect(24, 186, 304, 1, BGR_CYAN_LINE, 0);
    osd_begin_text();

    osd_text_spaced(92, 18, "EX OPTIONS", OSD_PAL_CYAN);

    static const char *const labels[7] = {
        "ARCADE FRAMES",
        "HIDDEN CHARACTERS",
        "ARCADE AI",
        "INFINITE X-POWER",
        "ACHIEVEMENT POPUP",
        "FPS METER",
        "EXIT"
    };

    for (int i = 0; i < 7; i++) {
        int ry = 42 + i * 18;
        int sel = (g_st.ex_sel == (uint8_t)i);
        if (sel) osd_text(30, ry, ">", OSD_PAL_GOLD);
        osd_text(44, ry, labels[i], sel ? OSD_PAL_GOLD : OSD_PAL_CYAN);

        int vx = 216;
        if (i == (int)OPT_FAIR_AI) {
            uint8_t v = g_st.opts[OPT_FAIR_AI];
            osd_text(vx,      ry, "FAIR",   v ? OSD_PAL_GREEN : OSD_PAL_GRAY);
            osd_text(vx + 48, ry, "ARCADE", v ? OSD_PAL_GRAY  : OSD_PAL_GOLD);
        } else if (i < 6) {
            uint8_t v = g_st.opts[i];
            osd_text(vx,      ry, "ON",  v ? ((i == (int)OPT_INFSUPER) ? OSD_PAL_GOLD : OSD_PAL_GREEN) : OSD_PAL_GRAY);
            osd_text(vx + 32, ry, "OFF", v ? OSD_PAL_GRAY : OSD_PAL_WHITE);
        }
    }

    draw_mc_status(171);

    osd_text(28, 193, "SELECT = UP or DOWN", OSD_PAL_CYAN);
    osd_text(196, 193, "CHANGE = X / L-R", OSD_PAL_CYAN);
    osd_text(104, 205, "EXIT = TRIANGLE", OSD_PAL_GRAY);
}

static __attribute__((noinline)) void draw_achievements(void) {
    osd_grad(0, 0, 352, 224, BGR_TOP_OPAQUE, BGR_BOT_OPAQUE, 0);
    osd_rect(20, 38, 312, 1, BGR_GOLD_LINE, 0);
    osd_rect(20, 158, 312, 1, BGR_GOLD_LINE, 0);
    osd_begin_text();

    osd_text_spaced(80, 12, "ACHIEVEMENTS", OSD_PAL_GOLD);
    if (ach_off()) {
        static const char na[] __attribute__((section(".rodata.init_ovl.pops"))) = "NOT AVAILABLE ON PS2/PS3";
        osd_text(80, 96, na, OSD_PAL_CYAN);    /* 24 chars x 8 px, centred in 352 */
        static const char back[] __attribute__((section(".rodata.init_ovl.pops"))) = "TRI:BACK";
        osd_text(144, 204, back, OSD_PAL_CYAN);
        return;
    }

    uint32_t cnt = 0, pts = 0, mpts = 0;
    for (uint8_t i = 0; i < port_ach_count; i++) {
        uint8_t ip = ach_pts(i);
        mpts += ip;
        if (ach_is_unlocked(i)) { cnt++; pts += ip; }
    }

    char buf[44], *p;
    p = str_cat(buf, "UNLOCKED ");
    p = osd_u32(p, cnt); p = str_cat(p, "/"); p = osd_u32(p, port_ach_count);
    p = str_cat(p, "   POINTS ");
    p = osd_u32(p, pts); p = str_cat(p, "/"); p = osd_u32(p, mpts);
    osd_text(52, 26, buf, OSD_PAL_CYAN);

    for (uint8_t r = 0; r < 8u; r++) {
        uint8_t idx = (uint8_t)(g_st.ach_scroll + r);
        if (idx >= port_ach_count) break;
        int ry = 44 + (int)r * 14;
        int unl = ach_is_unlocked(idx);
        int sel = (idx == g_st.ach_sel);

        if (sel) osd_text(22, ry, ">", OSD_PAL_GOLD);
        osd_text(34, ry, unl ? "+" : "-", unl ? OSD_PAL_GREEN : OSD_PAL_GRAY);
        ach_unpack(buf, idx, 0u);
        osd_text(48, ry, buf, sel ? OSD_PAL_GOLD : (unl ? OSD_PAL_WHITE : OSD_PAL_CYAN));

        p = osd_u32(buf, ach_pts(idx)); str_cat(p, "P");
        osd_text(296, ry, buf, unl ? OSD_PAL_GREEN : OSD_PAL_GRAY);
    }

    if (g_st.ach_sel < port_ach_count) {
        int unl = ach_is_unlocked(g_st.ach_sel);
        ach_unpack(buf, g_st.ach_sel, 0u);
        osd_text(26, 163, buf, OSD_PAL_GOLD);
        osd_text(260, 163, unl ? "UNLOCKED" : "LOCKED", unl ? OSD_PAL_GREEN : OSD_PAL_GRAY);
        ach_unpack(buf, g_st.ach_sel, 1u);
        osd_text(26, 176, buf, OSD_PAL_WHITE);
    }

    draw_mc_status(190);
    osd_text(40, 204, "U/D:MOVE   L/R:PAGE   TRI:BACK", OSD_PAL_CYAN);
}

static __attribute__((noinline)) void draw_popup(void) {
    if (!g_st.pop_active && g_st.pop_head != g_st.pop_tail) {
        g_st.pop_idx = g_st.pop_q[g_st.pop_head];
        g_st.pop_head = (uint8_t)((g_st.pop_head + 1u) % POP_QSIZE);
        g_st.pop_active = 1u;
        g_st.pop_timer = POP_FRAMES;
    }
    if (!g_st.pop_active) return;

    osd_box(40, 195, 272, 23, 0x200818u, 0x40D8FFu, 0);
    osd_begin_text();
    const char *head = (g_mc_dbg.state >= 2u) ? "UNLOCKED (NOT SAVED)" : "ACHIEVEMENT UNLOCKED";
    osd_text(96, 198, head, OSD_PAL_GOLD);

    char buf[44], *p;
    p = ach_unpack(buf, g_st.pop_idx, 0u);
    p = str_cat(p, " (");
    p = osd_u32(p, ach_pts(g_st.pop_idx));
    p = str_cat(p, ")");
    int tx = (352 - (int)(p - buf) * 8) >> 1;
    if (tx < 8) tx = 8;
    osd_text(tx, 208, buf, OSD_PAL_WHITE);

    if (--g_st.pop_timer == 0u) g_st.pop_active = 0u;
}

void ex_ach_render_hook(int a0) {
    if (!g_st.init) {
        g_st.init = 1u;
        g_st.opts[OPT_ARCFRAMES] = 1u;
        g_st.opts[OPT_HIDDEN]    = 1u;
        g_st.opts[OPT_FAIR_AI]   = 1u;
        g_st.opts[OPT_POPUPS]    = 1u;
        g_st.last_vb = port_vblank_count();
        g_st.fps_val = 60u;
        g_mc_dbg.port = -1;
    }

    g_st.fps_frames++;
    uint32_t vb = port_vblank_count();
    uint32_t dvb = vb - g_st.last_vb;
    if (dvb >= 60u) {
        uint32_t fps = (g_st.fps_frames * 60u + (dvb >> 1)) / dvb;
        g_st.fps_val = (fps > 60u) ? 60u : (uint8_t)fps;
        g_st.fps_frames = 0u;
        g_st.last_vb = vb;
    }

    uint16_t pad = port_read_pad();
    uint16_t nw  = (uint16_t)(pad & ~g_st.pad_prev);
    if (!port_is_title()) g_st.ui_mode = 0u;
    if (g_st.ui_mode != 0u) handle_ui_input(pad, nw);
    g_st.pad_prev = pad;

    port_tick(g_st.opts[OPT_ARCFRAMES], g_st.opts[OPT_HIDDEN], g_st.opts[OPT_INFSUPER],
              (uint8_t)(g_st.opts[OPT_INFSUPER] == 0u && !ach_off()), g_st.opts[OPT_FAIR_AI]);

#ifdef POPS_OSD
    if (safe_host()) {             /* PS2 / PS3: no card I/O and no OSD primitives at all (title menu text too) */
        port_orig_flush_ot(a0);
        return;
    }
#endif
    mc_card_tick();

    if (g_st.clut_done == 0u || (g_st.clut_done == 1u && port_is_title())) {
        g_st.clut_done = port_is_title() ? 2u : 1u;
        osd_upload_cluts();
    }

    if (g_st.ui_mode == 1u && port_is_title()) {
        draw_ex_options();
    } else if (g_st.ui_mode == 2u && port_is_title()) {
        draw_achievements();
    } else {
        port_draw_extra(g_st.opts[OPT_HIDDEN]);
        if (g_st.opts[OPT_POPUPS] && !ex_rec_hide_popups) draw_popup();
        if (g_st.opts[OPT_FPS]) {
            char buf[16], *p = osd_u32(buf, g_st.fps_val);
            str_cat(p, " FPS");
            osd_begin_text();
            osd_text(294, 8, buf, OSD_PAL_GREEN);
        }
    }

    port_orig_flush_ot(a0);
}
