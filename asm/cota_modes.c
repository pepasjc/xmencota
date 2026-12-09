/* cota_modes.c: Saturn-accurate Title Screen, Attract Mode, Survival Mode, and Group Battle Mode.
 * Compiled as its own translation unit and linked across Sentinel-safe dead caves
 * (CAVE_LOW1..CAVE_LOW5), keeping CAVE_MAIN lean with >1 KB free.
 */
#include "ex_ach.h"
#include "cota_modes.h"

#define SEC_INIT __attribute__((section(".text.init_ovl"), noinline))
#define SEC_BG1  __attribute__((section(".text.bg1"), noinline))
#define SEC_LOW2 __attribute__((section(".text.low2"), noinline))

#define U32(a)           (*(volatile uint32_t *)(a))
#define U16(a)           (*(volatile uint16_t *)(a))
#define U8(a)            (*(volatile uint8_t  *)(a))

#define MAX_HP           143u
#define VSYNC_CNT_ADDR   0x800C8B88u
#define PAD1_ADDR        0x800CAA08u
#define PAD2_ADDR        0x800CAA0Au
#define GAME_MODE_ADDR   0x8003D49Eu
#define GAME_STATE_ADDR  0x8003BDDCu
#define GAME_SUB_ADDR    0x8003BDDEu
#define MAX_ROUND_ADDR   0x8003D216u
#define STAGE_ID_ADDR    0x8003BDE7u
#define MATCH_WIN_ADDR   0x8003BD5Du
#define ROUND_TMR_ADDR   0x8003BD60u
#define P1_HP_ADDR       0x8003B6E8u
#define P2_HP_ADDR       0x8003BAE8u
#define P1_CHID2_ADDR    0x8003B5ACu
#define P2_CHID2_ADDR    0x8003B9ACu
#define P1_HUMAN_ADDR    0x8003B55Bu
#define P2_HUMAN_ADDR    0x8003B95Bu
#define P_MASK_ADDR      0x8003BDD9u
#define TITLE_EXIT_FLAG  0x800CAA28u
#define INIT_CUR_ADDR    0x800E8580u
#define INIT_TMR_ADDR    0x800E858Eu

#define UI_NONE          0u
#define UI_GRP_SETUP     1u
#define UI_GRP_DRAFT     2u
#define UI_SURV_NEXT     3u
#define UI_SURV_OVER     4u
#define UI_GRP_NEXT      5u
#define UI_GRP_VICTORY   6u

#define GRP_MAX_TEAM     5u
#define BG_TOP_DARK      0x440652u
#define BG_BOT_DARK      0x4C041Cu
#define LINE_CYAN        0xF0C040u

static const char *const s_char_names[13] = {
    "WOLVERINE", "PSYLOCKE",  "COLOSSUS",  "CYCLOPS",
    "STORM",     "ICEMAN",    "SPIRAL",    "S.SAMURAI",
    "OMEGA RED", "SENTINEL",  "JUGGERNAUT","MAGNETO",
    "AKUMA"
};

static const char *const s_title_items[7] __attribute__((section(".rodata.init_ovl"))) = {
    "ARCADE MODE",
    "VERSUS MODE",
    "SURVIVAL MODE",
    "GROUP BATTLE",
    "ACHIEVEMENTS",
    "EX OPTIONS",
    "OPTIONS"
};

volatile uint8_t cota_title_force_launch;
volatile uint8_t cota_mode_req;
volatile uint8_t cota_ex_active_mode;
volatile uint8_t cota_grp_skip_sel;
volatile uint8_t cota_post_match_req;
volatile uint8_t cota_init_hp1 = MAX_HP;
volatile uint8_t cota_init_hp2 = MAX_HP;

static struct {
    uint32_t rng;
    uint16_t pad1_prev, pad2_prev;
    uint16_t surv_wins, surv_seen;
    uint16_t ui_timer;
    uint8_t  ex_mode;
    uint8_t  ui;
    uint8_t  ui_sel;
    uint8_t  rep_cnt;
    uint8_t  saved_max_round;
    uint8_t  max_round_saved;
    uint8_t  title_art_up;
    uint8_t  post_active;
    uint8_t  ach_en;
    uint8_t  hidden_en;
    uint8_t  surv_inited;
    uint8_t  surv_p1_ch;
    uint8_t  surv_next_opp;
    uint8_t  surv_hp;
    uint8_t  surv_last_rec;
    uint8_t  surv_new_rec;
    uint8_t  surv_defeated_by;
    uint8_t  grp_vs_cpu;
    uint8_t  grp_n1, grp_n2;
    uint8_t  grp_auto;
    uint8_t  grp_team1[GRP_MAX_TEAM];
    uint8_t  grp_team2[GRP_MAX_TEAM];
    uint8_t  grp_idx1, grp_idx2;
    uint8_t  grp_hp1, grp_hp2;
    uint8_t  grp_last_rec;
    uint8_t  grp_last_winner;
    uint8_t  grp_p1_streak;
    uint8_t  grp_draft_side;
    uint8_t  grp_draft_cnt;
    uint8_t  grp_draft_cur;
    uint8_t  grp_launch_direct;
    uint8_t  seen_active_gm;
} m_st = {
    .grp_vs_cpu = 1u,
    .grp_n1 = 3u,
    .grp_n2 = 3u,
    .surv_hp = MAX_HP,
    .grp_hp1 = MAX_HP,
    .grp_hp2 = MAX_HP,
};

uint8_t modes_ui_active(void) { return (m_st.ui != UI_NONE) ? 1u : 0u; }
uint8_t modes_ex_mode(void)   { return m_st.ex_mode; }
void    modes_on_title_load(void) { m_st.title_art_up = 0u; }

/* ================================================================ Resident Helpers (.text.bg1 -> CAVE_BG1) */

static SEC_BG1 uint32_t m_rand(void) {
    uint32_t x = m_st.rng;
    if (!x) x = U32(VSYNC_CNT_ADDR) ^ 0x5A3C961Du;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    m_st.rng = x;
    return x;
}

static SEC_BG1 char *m_cat(char *d, const char *s) {
    while (*s) *d++ = *s++;
    *d = 0;
    return d;
}

static SEC_BG1 void m_text_center(int y, const char *s, uint8_t pal) {
    int n = 0;
    while (s[n]) n++;
    int x = (352 - n * 8) >> 1;
    if (x < 8) x = 8;
    osd_text(x, y, s, pal);
}

static SEC_BG1 void m_save_force_1round(void) {
    if (!m_st.max_round_saved) {
        m_st.saved_max_round = U8(MAX_ROUND_ADDR);
        m_st.max_round_saved = 1u;
    }
    U8(MAX_ROUND_ADDR) = 0u;
}

static SEC_BG1 void m_restore_max_round(void) {
    if (m_st.max_round_saved) {
        U8(MAX_ROUND_ADDR) = m_st.saved_max_round;
        m_st.max_round_saved = 0u;
    }
}

static SEC_BG1 void m_return_to_title(void) {
    m_restore_max_round();
    m_st.ex_mode = EXMODE_NONE;
    cota_ex_active_mode = EXMODE_NONE;
    m_st.ui = UI_NONE;
    m_st.post_active = 0u;
    m_st.grp_launch_direct = 0u;
    cota_grp_skip_sel = 0u;
    U8(GAME_MODE_ADDR) = 0u;
    U32(TITLE_EXIT_FLAG) = 1u;
}

static SEC_BG1 void m_start_battle_direct(uint8_t p1_ch, uint8_t p2_ch, uint8_t p2_human) {
    U16(P1_CHID2_ADDR) = (uint16_t)(p1_ch << 1);
    U16(P2_CHID2_ADDR) = (uint16_t)(p2_ch << 1);
    U8(STAGE_ID_ADDR)  = (p2_ch < 12u) ? p2_ch : (uint8_t)(m_rand() % 12u);
    U8(P1_HUMAN_ADDR)  = 1u;
    U8(P2_HUMAN_ADDR)  = p2_human ? 1u : 0u;
    U8(P_MASK_ADDR)    = p2_human ? 3u : 1u;
    U8(0x8003BDD8u)    = 1u;
    U8(MAX_ROUND_ADDR) = 0u;
    U16(GAME_STATE_ADDR) = 8u;
    U16(GAME_SUB_ADDR)   = 0u;
    U16(0x8003BDE0u)     = 0u;
    U16(0x8003BDE2u)     = 0u;
    m_st.post_active = 0u;
    m_st.ui = UI_NONE;
}

static SEC_BG1 uint8_t m_pick_surv_opp(void) {
    if (m_st.surv_wins == 9u)  return 10u; /* Juggernaut */
    if (m_st.surv_wins == 10u) return 11u; /* Magneto */
    if (m_st.surv_wins == 11u) return 12u; /* Akuma */

    uint8_t pool = (m_st.surv_wins >= 12u) ? 13u : 10u;
    uint16_t full_mask = (uint16_t)((1u << pool) - 1u);
    if ((m_st.surv_seen & full_mask) == full_mask) m_st.surv_seen = 0u;

    uint8_t avail[13];
    uint8_t n = 0u;
    for (uint8_t i = 0u; i < pool; i++) {
        if (!(m_st.surv_seen & (1u << i))) avail[n++] = i;
    }
    uint8_t pick = n ? avail[m_rand() % n] : (uint8_t)(m_rand() % pool);
    m_st.surv_seen |= (uint16_t)(1u << pick);
    return pick;
}

static SEC_BG1 void m_surv_reset(void) {
    m_st.ex_mode = EXMODE_SURVIVAL;
    cota_ex_active_mode = EXMODE_SURVIVAL;
    m_st.surv_inited = 0u;
    m_st.surv_wins = 0u;
    m_st.surv_seen = 0u;
    m_st.surv_hp = MAX_HP;
    cota_init_hp1 = MAX_HP;
    cota_init_hp2 = MAX_HP;
    m_st.surv_last_rec = 0u;
    m_st.surv_new_rec = 0u;
    m_st.post_active = 0u;
    cota_post_match_req = 0u;
    m_st.seen_active_gm = 0u;
    m_st.ui = UI_NONE;
    m_save_force_1round();
}

static SEC_INIT void m_grp_roll_team(uint8_t *dst, uint8_t n, uint8_t hidden_on) {
    uint8_t pool = hidden_on ? 13u : 10u;
    uint16_t used = 0u;
    for (uint8_t i = 0u; i < n; i++) {
        uint8_t c;
        uint32_t tries = 0u;
        do {
            c = (uint8_t)(m_rand() % pool);
            tries++;
        } while ((used & (1u << c)) && tries < 32u);
        used |= (uint16_t)(1u << c);
        dst[i] = c;
    }
}

static SEC_INIT void m_grp_begin_run(void) {
    m_st.ex_mode = EXMODE_GROUP;
    cota_ex_active_mode = EXMODE_GROUP;
    m_st.grp_idx1 = 0u;
    m_st.grp_idx2 = 0u;
    m_st.grp_hp1 = MAX_HP;
    m_st.grp_hp2 = MAX_HP;
    cota_init_hp1 = MAX_HP;
    cota_init_hp2 = MAX_HP;
    m_st.grp_p1_streak = 0u;
    m_st.grp_last_rec = 0u;
    m_st.grp_last_winner = 0u;
    m_st.post_active = 0u;
    cota_post_match_req = 0u;
    m_st.seen_active_gm = 0u;
    m_st.ui = UI_NONE;
    m_save_force_1round();
    m_st.grp_launch_direct = 1u;
    cota_grp_skip_sel = 1u;
    cota_title_force_launch = m_st.grp_vs_cpu ? 1u : 2u;
}

void SEC_BG1 cota_do_grp_skip_sel(void) {
    m_st.grp_launch_direct = 0u;
    cota_grp_skip_sel = 0u;
    cota_init_hp1 = m_st.grp_hp1;
    cota_init_hp2 = m_st.grp_hp2;
    m_start_battle_direct(m_st.grp_team1[0], m_st.grp_team2[0], (uint8_t)(!m_st.grp_vs_cpu));
}

/* ================================================================ Post-Battle State Machine (.main) */

static __attribute__((noinline)) void cota_ex_post_battle_tick(void) {
    if (m_st.post_active) return;
    m_st.post_active = 1u;

    int8_t w = (int8_t)U8(MATCH_WIN_ADDR);
    uint16_t hp1 = U16(P1_HP_ADDR);
    uint16_t hp2 = U16(P2_HP_ADDR);
    if (hp1 > MAX_HP) hp1 = 0u;
    if (hp2 > MAX_HP) hp2 = 0u;
    uint8_t tbcd = U8(ROUND_TMR_ADDR);
    uint8_t tbin = (uint8_t)(((tbcd >> 4) * 10u) + (tbcd & 0xFu));
    if (tbin > 99u) tbin = 0u;

    if (m_st.ex_mode == EXMODE_SURVIVAL) {
        if (w == 1) {
            m_st.surv_wins++;
            if (m_st.surv_wins > ex_surv_best_get()) {
                ex_surv_best_set(m_st.surv_wins);
                m_st.surv_new_rec = 1u;
            }
            if (m_st.ach_en) {
                if (m_st.surv_wins >= 3u)  ex_ach_unlock(32u);
                if (m_st.surv_wins >= 6u)  ex_ach_unlock(33u);
                if (m_st.surv_wins >= 10u) ex_ach_unlock(34u);
                if (hp1 >= MAX_HP)         ex_ach_unlock(35u);
            }
            uint32_t rec = (hp1 >= MAX_HP) ? 0u : (32u + (uint32_t)(tbin >> 2));
            uint32_t nhp = (uint32_t)hp1 + rec;
            if (nhp > MAX_HP) { rec = MAX_HP - hp1; nhp = MAX_HP; }
            m_st.surv_hp = (uint8_t)nhp;
            cota_init_hp1 = (uint8_t)nhp;
            cota_init_hp2 = MAX_HP;
            m_st.surv_last_rec = (uint8_t)rec;
            m_st.surv_next_opp = m_pick_surv_opp();
            m_st.ui = UI_SURV_NEXT;
            m_st.ui_timer = 150u;
        } else {
            m_st.surv_defeated_by = (uint8_t)(U16(P2_CHID2_ADDR) >> 1);
            m_st.ui = UI_SURV_OVER;
            m_st.ui_sel = 0u;
        }
        return;
    }

    if (m_st.ex_mode == EXMODE_GROUP) {
        if (w == 1) {
            uint32_t rec = (hp1 >= MAX_HP) ? 0u : 36u;
            uint32_t nhp = (uint32_t)hp1 + rec;
            if (nhp > MAX_HP) { rec = MAX_HP - hp1; nhp = MAX_HP; }
            m_st.grp_hp1 = (uint8_t)nhp;
            m_st.grp_hp2 = MAX_HP;
            cota_init_hp1 = (uint8_t)nhp;
            cota_init_hp2 = MAX_HP;
            m_st.grp_last_rec = (uint8_t)rec;
            m_st.grp_last_winner = 1u;
            m_st.grp_idx2++;
            m_st.grp_p1_streak++;
            if (m_st.grp_vs_cpu && m_st.ach_en && m_st.grp_p1_streak >= 3u) ex_ach_unlock(38u);
        } else if (w == 2) {
            uint32_t rec = (hp2 >= MAX_HP) ? 0u : 36u;
            uint32_t nhp = (uint32_t)hp2 + rec;
            if (nhp > MAX_HP) { rec = MAX_HP - hp2; nhp = MAX_HP; }
            m_st.grp_hp2 = (uint8_t)nhp;
            m_st.grp_hp1 = MAX_HP;
            cota_init_hp1 = MAX_HP;
            cota_init_hp2 = (uint8_t)nhp;
            m_st.grp_last_rec = (uint8_t)rec;
            m_st.grp_last_winner = 2u;
            m_st.grp_idx1++;
            m_st.grp_p1_streak = 0u;
        } else {
            m_st.grp_last_winner = 0u;
            m_st.grp_last_rec = 0u;
            m_st.grp_p1_streak = 0u;
            if (m_st.grp_idx1 + 1u < m_st.grp_n1 || m_st.grp_idx2 + 1u < m_st.grp_n2) {
                if (m_st.grp_idx1 + 1u < m_st.grp_n1) { m_st.grp_idx1++; m_st.grp_hp1 = MAX_HP; }
                else m_st.grp_idx1 = m_st.grp_n1;
                if (m_st.grp_idx2 + 1u < m_st.grp_n2) { m_st.grp_idx2++; m_st.grp_hp2 = MAX_HP; }
                else m_st.grp_idx2 = m_st.grp_n2;
            } else {
                m_st.grp_hp1 = MAX_HP;
                m_st.grp_hp2 = MAX_HP;
            }
            cota_init_hp1 = m_st.grp_hp1;
            cota_init_hp2 = m_st.grp_hp2;
        }

        if (m_st.grp_idx1 >= m_st.grp_n1 || m_st.grp_idx2 >= m_st.grp_n2) {
            if (m_st.grp_idx2 >= m_st.grp_n2 && m_st.grp_idx1 < m_st.grp_n1 && m_st.grp_vs_cpu && m_st.ach_en) {
                ex_ach_unlock(36u);
                if (m_st.grp_n1 == 5u && m_st.grp_n2 == 5u) ex_ach_unlock(37u);
                if (m_st.grp_n1 >= 3u && m_st.grp_n2 >= 3u && m_st.grp_idx1 == 0u) ex_ach_unlock(39u);
            }
            m_st.ui = UI_GRP_VICTORY;
            m_st.ui_sel = 0u;
        } else {
            m_st.ui = UI_GRP_NEXT;
            m_st.ui_timer = 150u;
        }
    }
}

static SEC_INIT void modes_tick_init_ui(uint8_t hidden_on, uint16_t nw1, uint16_t nw, uint16_t act) {
    if (m_st.ui == UI_GRP_SETUP) {
        U16(INIT_TMR_ADDR) = 0u;
        if (nw1 & (PAD_TRI | PAD_CIR)) { m_st.ui = UI_NONE; port_play_sfx(SFX_BACK); return; }
        uint8_t old = m_st.ui_sel;
        if (act & PAD_UP)   m_st.ui_sel = (m_st.ui_sel == 0u) ? 4u : (uint8_t)(m_st.ui_sel - 1u);
        if (act & PAD_DOWN) m_st.ui_sel = (m_st.ui_sel >= 4u) ? 0u : (uint8_t)(m_st.ui_sel + 1u);
        if (m_st.ui_sel != old) port_play_sfx(SFX_MOVE);

        int chg = (act & PAD_RIGHT) ? 1 : ((act & PAD_LEFT) ? -1 : 0);
        if (nw1 & (PAD_CROSS | PAD_START)) {
            if (m_st.ui_sel < 4u) chg = 1;
            else {
                port_play_sfx(SFX_CONFIRM);
                if (m_st.grp_auto) {
                    m_grp_roll_team(m_st.grp_team1, m_st.grp_n1, hidden_on);
                    m_grp_roll_team(m_st.grp_team2, m_st.grp_n2, hidden_on);
                    m_grp_begin_run();
                } else {
                    m_st.ui = UI_GRP_DRAFT;
                    m_st.grp_draft_side = 0u;
                    m_st.grp_draft_cnt = 0u;
                    m_st.grp_draft_cur = 0u;
                }
                return;
            }
        }
        if (chg) {
            port_play_sfx(SFX_MOVE);
            if (m_st.ui_sel == 0u) m_st.grp_vs_cpu ^= 1u;
            else if (m_st.ui_sel == 1u || m_st.ui_sel == 2u) {
                uint8_t *szp = (m_st.ui_sel == 1u) ? &m_st.grp_n1 : &m_st.grp_n2;
                int v = (int)*szp + chg;
                *szp = (uint8_t)((v < 1) ? 5 : ((v > 5) ? 1 : v));
            } else if (m_st.ui_sel == 3u) m_st.grp_auto ^= 1u;
        }
    } else if (m_st.ui == UI_GRP_DRAFT) {
        U16(INIT_TMR_ADDR) = 0u;
        uint8_t max_c = hidden_on ? 13u : 10u;
        if (m_st.grp_draft_cur >= max_c) m_st.grp_draft_cur = 0u;

        if (nw & PAD_TRI) { m_st.ui = UI_GRP_SETUP; m_st.ui_sel = 4u; port_play_sfx(SFX_BACK); return; }
        if (nw & PAD_CIR) {
            port_play_sfx(SFX_BACK);
            if (m_st.grp_draft_cnt > 0u) m_st.grp_draft_cnt--;
            else if (m_st.grp_draft_side == 1u) { m_st.grp_draft_side = 0u; m_st.grp_draft_cnt = (uint8_t)(m_st.grp_n1 - 1u); }
            else m_st.ui = UI_GRP_SETUP;
            return;
        }
        uint8_t old = m_st.grp_draft_cur;
        if (act & PAD_UP)    m_st.grp_draft_cur = (m_st.grp_draft_cur == 0u) ? (uint8_t)(max_c - 1u) : (uint8_t)(m_st.grp_draft_cur - 1u);
        if (act & PAD_DOWN)  m_st.grp_draft_cur = (uint8_t)((m_st.grp_draft_cur + 1u) % max_c);
        if (act & PAD_LEFT)  m_st.grp_draft_cur = (m_st.grp_draft_cur >= 5u) ? (uint8_t)(m_st.grp_draft_cur - 5u) : 0u;
        if (act & PAD_RIGHT) {
            uint8_t nc = (uint8_t)(m_st.grp_draft_cur + 5u);
            m_st.grp_draft_cur = (nc < max_c) ? nc : (uint8_t)(max_c - 1u);
        }
        if (m_st.grp_draft_cur != old) port_play_sfx(SFX_MOVE);

        if (nw & (PAD_START | PAD_CROSS)) {
            uint8_t *dst = m_st.grp_draft_side ? m_st.grp_team2 : m_st.grp_team1;
            uint8_t need = m_st.grp_draft_side ? m_st.grp_n2 : m_st.grp_n1;
            if (nw & PAD_START) {
                while (m_st.grp_draft_cnt < need) dst[m_st.grp_draft_cnt++] = (uint8_t)(m_rand() % max_c);
            } else {
                dst[m_st.grp_draft_cnt++] = m_st.grp_draft_cur;
            }
            port_play_sfx(SFX_CONFIRM);
            if (m_st.grp_draft_cnt >= need) {
                if (m_st.grp_draft_side == 0u) { m_st.grp_draft_side = 1u; m_st.grp_draft_cnt = 0u; }
                else m_grp_begin_run();
            }
        }
    }
}

void modes_tick(uint8_t hidden_on, uint8_t ach_en) {
    m_st.hidden_en = hidden_on;
    m_st.ach_en = ach_en;

    if (cota_mode_req) {
        uint8_t req = cota_mode_req;
        cota_mode_req = 0u;
        if (req == 1u) m_surv_reset();
        else if (req == 2u && port_is_title()) {
            m_st.ui = UI_GRP_SETUP;
            m_st.ui_sel = 0u;
            m_st.pad1_prev = U16(PAD1_ADDR);
            m_st.pad2_prev = U16(PAD2_ADDR);
            return;
        }
    }

    uint8_t gm = U8(GAME_MODE_ADDR);
    if (gm >= 2u && m_st.ex_mode != EXMODE_NONE) m_st.seen_active_gm = 1u;
    if (m_st.ex_mode == EXMODE_SURVIVAL && !m_st.surv_inited && U16(GAME_STATE_ADDR) == 8u && U16(P1_HP_ADDR) > 0u && U16(P1_HP_ADDR) <= MAX_HP) {
        m_st.surv_inited = 1u;
        m_st.surv_p1_ch = (uint8_t)(U16(P1_CHID2_ADDR) >> 1);
        uint8_t opp = (uint8_t)(U16(P2_CHID2_ADDR) >> 1);
        if (opp < 13u) m_st.surv_seen |= (uint16_t)(1u << opp);
    }
    if (cota_post_match_req) {
        cota_post_match_req = 0u;
        cota_ex_post_battle_tick();
    }
    if (gm <= 1u && m_st.ex_mode != EXMODE_NONE && m_st.seen_active_gm && !m_st.grp_launch_direct && cota_title_force_launch == 0u) {
        m_restore_max_round();
        m_st.ex_mode = EXMODE_NONE;
        cota_ex_active_mode = EXMODE_NONE;
        m_st.post_active = 0u;
        cota_post_match_req = 0u;
        m_st.seen_active_gm = 0u;
        if (m_st.ui >= UI_SURV_NEXT) m_st.ui = UI_NONE;
    }

    uint16_t p1 = U16(PAD1_ADDR);
    uint16_t p2 = U16(PAD2_ADDR);
    uint16_t nw1 = (uint16_t)(p1 & ~m_st.pad1_prev);
    uint16_t nw2 = (uint16_t)(p2 & ~m_st.pad2_prev);
    m_st.pad1_prev = p1;
    m_st.pad2_prev = p2;

    if (m_st.ui == UI_NONE) return;

    int use_p2 = (m_st.ui == UI_GRP_DRAFT && m_st.grp_draft_side == 1u && !m_st.grp_vs_cpu);
    uint16_t active_pad = use_p2 ? p2 : p1;
    uint16_t nw         = use_p2 ? nw2 : nw1;
    uint16_t dir = active_pad & (PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT);
    uint16_t act = nw;
    if (dir && !(nw & dir)) {
        if (++m_st.rep_cnt >= 16u) { m_st.rep_cnt = 11u; act |= dir; }
    } else {
        m_st.rep_cnt = 0u;
    }

    if (m_st.ui == UI_GRP_SETUP || m_st.ui == UI_GRP_DRAFT) {
        if (port_is_title()) modes_tick_init_ui(hidden_on, nw1, nw, act);
        else m_st.ui = UI_NONE;
    } else if (m_st.ui == UI_SURV_NEXT || m_st.ui == UI_GRP_NEXT) {
        if (m_st.ui_timer > 0u) m_st.ui_timer--;
        if (m_st.ui_timer == 0u || (((nw1 | nw2) & (PAD_CROSS | PAD_START)) && m_st.ui_timer < 125u)) {
            port_play_sfx(SFX_CONFIRM);
            if (m_st.ui == UI_SURV_NEXT) {
                m_start_battle_direct(m_st.surv_p1_ch, m_st.surv_next_opp, 0u);
            } else {
                m_start_battle_direct(m_st.grp_team1[m_st.grp_idx1], m_st.grp_team2[m_st.grp_idx2], (uint8_t)(!m_st.grp_vs_cpu));
            }
        }
    } else if (m_st.ui == UI_SURV_OVER || m_st.ui == UI_GRP_VICTORY) {
        uint8_t old = m_st.ui_sel;
        if (act & (PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT)) m_st.ui_sel ^= 1u;
        if (m_st.ui_sel != old) port_play_sfx(SFX_MOVE);
        if ((nw1 | nw2) & (PAD_CROSS | PAD_START)) {
            port_play_sfx(SFX_CONFIRM);
            if (m_st.ui_sel == 1u) {
                m_return_to_title();
            } else if (m_st.ui == UI_SURV_OVER) {
                uint8_t ch = m_st.surv_p1_ch;
                m_surv_reset();
                m_st.surv_inited = 1u;
                m_st.surv_p1_ch = ch;
                m_start_battle_direct(ch, m_pick_surv_opp(), 0u);
            } else {
                m_st.grp_idx1 = 0u; m_st.grp_idx2 = 0u;
                m_st.grp_hp1 = MAX_HP; m_st.grp_hp2 = MAX_HP;
                cota_init_hp1 = MAX_HP; cota_init_hp2 = MAX_HP;
                m_st.grp_p1_streak = 0u;
                m_start_battle_direct(m_st.grp_team1[0], m_st.grp_team2[0], (uint8_t)(!m_st.grp_vs_cpu));
            }
        }
    }
}

/* ================================================================ Title (.text.init_ovl) & HUD (resident) */

void SEC_INIT modes_draw_title(int has_8mb, int show_menu) {
    if (!m_st.title_art_up) {
        osd_upload_title_art((const void *)TITLE_ART_VA);
        m_st.title_art_up = 1u;
    }
    osd_draw_title_art();

    uint8_t cur = U8(INIT_CUR_ADDR);
    if (cur >= 7u) cur = 0u;

    osd_begin_text();
    if (show_menu) {
        for (int i = 0; i < 7; i++) {
            const char *lbl = s_title_items[i];
            int n = 0;
            while (lbl[n]) n++;
            int x = (352 - n * 8) >> 1;
            int y = 139 + i * 10;
            osd_text(x, y, lbl, (i == (int)cur) ? OSD_PAL_GOLD : OSD_PAL_CYAN);
        }
    }

    if (has_8mb) osd_text(284, 208, "8MB RAM", OSD_PAL_CYAN);
}

void modes_draw_battle_hud(void) {
    char buf[36], *p;
    if (m_st.ex_mode == EXMODE_SURVIVAL) {
        osd_box(4, 210, 188, 12, 0x240C18u, 0xF0C040u, 1);
        osd_begin_text();
        p = m_cat(buf, "SURVIVAL W:");
        p = osd_u32(p, m_st.surv_wins);
        p = m_cat(p, " BEST:");
        osd_u32(p, ex_surv_best_get());
        osd_text(8, 212, buf, OSD_PAL_GOLD);
    } else if (m_st.ex_mode == EXMODE_GROUP) {
        for (uint8_t i = 0u; i < m_st.grp_n1; i++) {
            uint32_t col = (i < m_st.grp_idx1) ? 0x303030u : ((i == m_st.grp_idx1) ? 0x40E8FFu : 0xF0A030u);
            osd_box(10 + (int)i * 12, 211, 9, 7, col, 0xF8F8F8u, 0);
        }
        for (uint8_t i = 0u; i < m_st.grp_n2; i++) {
            uint32_t col = (i < m_st.grp_idx2) ? 0x303030u : ((i == m_st.grp_idx2) ? 0x4050FFu : 0xD040C0u);
            osd_box(333 - (int)i * 12, 211, 9, 7, col, 0xF8F8F8u, 0);
        }
    }
}

static SEC_LOW2 void modes_draw_team_list(int x, int y, const char *hdr, const uint8_t *team, uint8_t n, uint8_t cur_idx, uint8_t hdr_pal) {
    osd_text(x, y, hdr, hdr_pal);
    for (uint8_t i = 0u; i < n; i++) {
        uint8_t pal = (i < cur_idx) ? OSD_PAL_GRAY : ((i == cur_idx) ? OSD_PAL_GOLD : OSD_PAL_CYAN);
        osd_text(x, y + 14 + (int)i * 13, s_char_names[team[i]], pal);
    }
}

/* ================================================================ Mode Overlays (.text.init_ovl + .text.low2) */

static SEC_LOW2 void m_draw_stat(int y, const char *pfx, uint32_t v, uint8_t pal) {
    char buf[36];
    osd_u32(m_cat(buf, pfx), v);
    m_text_center(y, buf, pal);
}

static SEC_LOW2 void m_draw_choices(int y0, const char *c0) {
    int s = (m_st.ui_sel == 0u);
    m_text_center(y0,      c0,      s ? OSD_PAL_GOLD : OSD_PAL_CYAN);
    m_text_center(y0 + 18, "TITLE", s ? OSD_PAL_CYAN : OSD_PAL_GOLD);
    osd_text(124, s ? y0 : (y0 + 18), ">", OSD_PAL_GOLD);
    m_text_center(202, "U/D:SELECT  X/START:OK", OSD_PAL_CYAN);
}

static SEC_INIT void modes_draw_grp_ui(void) {
    char buf[24];
    osd_text_spaced(76, 14, "GROUP BATTLE", OSD_PAL_GOLD);
    if (m_st.ui == UI_GRP_SETUP) {
        static const char *const lbl[5] __attribute__((section(".rodata.init_ovl"))) = {
            "BATTLE MODE", "1P TEAM SIZE", "2P TEAM SIZE", "TEAM SELECT", "START BATTLE"
        };
        for (int i = 0; i < 5; i++) {
            int ry = 52 + i * 24;
            int sel = (m_st.ui_sel == (uint8_t)i);
            if (sel) osd_text(34, ry, ">", OSD_PAL_GOLD);
            osd_text(48, ry, lbl[i], sel ? OSD_PAL_GOLD : OSD_PAL_CYAN);
            uint8_t vp = sel ? OSD_PAL_WHITE : OSD_PAL_GREEN;
            if (i == 0) osd_text(204, ry, m_st.grp_vs_cpu ? "1P VS CPU" : "1P VS 2P", vp);
            else if (i == 1 || i == 2) {
                uint8_t sz = (i == 1) ? m_st.grp_n1 : m_st.grp_n2;
                m_cat(osd_u32(buf, sz), (sz == 1u) ? " FIGHTER" : " FIGHTERS");
                osd_text(204, ry, buf, vp);
            } else if (i == 3) osd_text(204, ry, m_st.grp_auto ? "AUTO" : "MANUAL", vp);
        }
        m_text_center(202, "L/R:CHANGE   X:CONFIRM   TRI:BACK", OSD_PAL_CYAN);
        return;
    }
    const char *sub = (m_st.grp_draft_side == 0u) ? "SELECT 1P TEAM" :
                      (m_st.grp_vs_cpu ? "SELECT CPU TEAM" : "SELECT 2P TEAM");
    m_text_center(40, sub, m_st.grp_draft_side ? OSD_PAL_RED : OSD_PAL_GOLD);
    osd_text(14, 56, "1P TEAM", OSD_PAL_GOLD);
    osd_text(248, 56, m_st.grp_vs_cpu ? "CPU TEAM" : "2P TEAM", OSD_PAL_RED);
    for (uint8_t s = 0u; s < 2u; s++) {
        uint8_t n = s ? m_st.grp_n2 : m_st.grp_n1;
        const uint8_t *t = s ? m_st.grp_team2 : m_st.grp_team1;
        for (uint8_t i = 0u; i < n; i++) {
            int picked = s ? (m_st.grp_draft_side == 1u && i < m_st.grp_draft_cnt)
                           : (m_st.grp_draft_side > 0u || i < m_st.grp_draft_cnt);
            osd_text(s ? 248 : 14, 70 + (int)i * 15, picked ? s_char_names[t[i]] : "--------",
                     picked ? OSD_PAL_WHITE : OSD_PAL_GRAY);
        }
    }
    uint8_t max_c = m_st.hidden_en ? 13u : 10u;
    for (uint8_t i = 0u; i < max_c; i++) {
        int ry = 56 + (int)i * 10;
        int sel = (i == m_st.grp_draft_cur);
        if (sel) osd_text(118, ry, ">", OSD_PAL_GOLD);
        osd_text(130, ry, s_char_names[i], sel ? OSD_PAL_GOLD : (i >= 10u ? OSD_PAL_RED : OSD_PAL_CYAN));
    }
    m_text_center(202, "X:PICK  O:UNDO  START:AUTO  TRI:BACK", OSD_PAL_CYAN);
}

void SEC_LOW2 modes_draw_overlay(void) {
    char buf[44], *p;

    osd_grad(0, 0, 352, 224, BG_TOP_DARK, BG_BOT_DARK, 0);
    osd_rect(20, 34, 312, 1, LINE_CYAN, 0);
    osd_rect(20, 192, 312, 1, LINE_CYAN, 0);
    osd_begin_text();

    if (m_st.ui == UI_GRP_SETUP || m_st.ui == UI_GRP_DRAFT) {
        if (port_is_title()) modes_draw_grp_ui();
        return;
    }

    if (m_st.ui == UI_SURV_NEXT) {
        osd_text_spaced(88, 14, "SURVIVAL", OSD_PAL_GOLD);
        m_draw_stat(58, "STAGE CLEAR! WINS: ", m_st.surv_wins, OSD_PAL_GREEN);
        p = m_cat(buf, "HP +"); p = osd_u32(p, m_st.surv_last_rec);
        p = m_cat(p, " ("); p = osd_u32(p, m_st.surv_hp); m_cat(p, "/143)");
        m_text_center(86, buf, OSD_PAL_WHITE);
        m_cat(m_cat(buf, "NEXT: "), s_char_names[m_st.surv_next_opp]);
        m_text_center(124, buf, (m_st.surv_next_opp >= 10u) ? OSD_PAL_RED : OSD_PAL_GOLD);
        m_draw_stat(156, "BEST RECORD: ", ex_surv_best_get(), OSD_PAL_CYAN);
        m_text_center(202, "PRESS START OR X", OSD_PAL_GRAY);
    } else if (m_st.ui == UI_SURV_OVER) {
        osd_text_spaced(64, 14, "SURVIVAL OVER", OSD_PAL_RED);
        m_draw_stat(56, "TOTAL WINS: ", m_st.surv_wins, OSD_PAL_GOLD);
        m_draw_stat(76, "BEST RECORD: ", ex_surv_best_get(), OSD_PAL_CYAN);
        if (m_st.surv_new_rec) m_text_center(96, "NEW RECORD!", OSD_PAL_GREEN);
        m_cat(m_cat(buf, "KO BY: "), s_char_names[(m_st.surv_defeated_by < 13u) ? m_st.surv_defeated_by : 0u]);
        m_text_center(118, buf, OSD_PAL_WHITE);
        m_draw_choices(148, "RETRY");
    } else {
        static const char s_res_grp[]  __attribute__((section(".rodata.resgrp"))) = "GROUP BATTLE";
        static const char s_res_1p[]   __attribute__((section(".rodata.resgrp"))) = "1P TEAM";
        static const char s_res_cpu[]  __attribute__((section(".rodata.resgrp"))) = "CPU TEAM";
        static const char s_res_2p[]   __attribute__((section(".rodata.resgrp"))) = "2P TEAM";
        osd_text_spaced(76, 14, s_res_grp, OSD_PAL_GOLD);
        int is_vic = (m_st.ui == UI_GRP_VICTORY);
        if (is_vic) {
            int p1w = (m_st.grp_idx2 >= m_st.grp_n2 && m_st.grp_idx1 < m_st.grp_n1);
            m_text_center(44, p1w ? "1P TEAM WINS!" : (m_st.grp_vs_cpu ? "CPU TEAM WINS!" : "2P TEAM WINS!"),
                          p1w ? OSD_PAL_GREEN : OSD_PAL_RED);
        }
        int ty = is_vic ? 64 : 52;
        modes_draw_team_list(28,  ty, s_res_1p, m_st.grp_team1, m_st.grp_n1, m_st.grp_idx1, OSD_PAL_GOLD);
        modes_draw_team_list(220, ty, m_st.grp_vs_cpu ? s_res_cpu : s_res_2p, m_st.grp_team2, m_st.grp_n2, m_st.grp_idx2, OSD_PAL_RED);
        if (is_vic) {
            m_draw_choices(152, "REMATCH");
        } else {
            if (m_st.grp_last_winner) {
                p = m_cat(buf, (m_st.grp_last_winner == 1u) ? "1P +" : (m_st.grp_vs_cpu ? "CPU +" : "2P +"));
                m_cat(osd_u32(p, m_st.grp_last_rec), " HP");
                m_text_center(142, buf, OSD_PAL_GREEN);
            }
            p = m_cat(buf, "NEXT: "); p = m_cat(p, s_char_names[m_st.grp_team1[m_st.grp_idx1]]);
            m_cat(m_cat(p, " VS "), s_char_names[m_st.grp_team2[m_st.grp_idx2]]);
            m_text_center(164, buf, OSD_PAL_WHITE);
            m_text_center(202, "PRESS START OR X", OSD_PAL_GRAY);
        }
    }
}
