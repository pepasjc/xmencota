/* psx_osd.c: Native COTA GPU OT + XFONT.DAT (tpage 0x0E) arcade renderer.
 * Appends hardware GPU primitives directly to COTA's active OT tail (0x800CAA14)
 * using COTA's primitive arena (0x800CAA40, end 0x800DC700) right before DrawOTag.
 */
#include "psx_osd.h"

#define COTA_PRIM_PTR   (*(volatile uint32_t *)0x800CAA40u)
#define COTA_PREV_TAIL  (*(volatile uint32_t *)0x800CAA14u)
#define COTA_OT_NONZERO (*(volatile uint32_t *)0x800CAA20u)
#define COTA_CUR_TP_IDX (*(volatile int32_t  *)0x800CA96Cu)
#define COTA_PRIM_LIMIT (*(volatile uint32_t *)0x1F800160u)

/* COTA DRAWENV.ofs is (-80, -16) on buf 0 and (376-80, -16) on buf 1,
 * so screen coords (0..351, 0..223) map to OT coords (x + 80, y + 16). */
#define OX(x) ((uint32_t)(((x) + 80) & 0xFFFF))
#define OY(y) ((uint32_t)(((y) + 16) & 0xFFFF))
#define XY(x, y) ((OY(y) << 16) | OX(x))

/* PsyQ LoadImage(RECT *rect, u_long *p) in SLUS_000.44 */
typedef struct { int16_t x, y, w, h; } cota_rect_t;
#define COTA_LOADIMAGE ((int (*)(const cota_rect_t *, const void *))0x800BACE4u)

/* 7 authentic Capcom COTA XFONT.DAT 16-color RGB555 CLUTs (indices 3,6,7,10,11,14,15 = vertical gradient, 13 = drop shadow).
 * Exact palettes extracted from COTA's OPTIONS MENU (BG1[1..6]) + a clean muted gray for OFF/LOCKED. */
static const uint16_t s_font_cluts[7][16] = {
    /* 0: CYAN (OPTIONS MENU BG1[3]) */
    { 0x0000, 0xDEF7, 0xEDCA, 0xFF2E, 0xF7BD, 0xD6B5, 0xEE6A, 0xFFB1,
      0xEF7B, 0xCE73, 0xF6A8, 0xFFF9, 0xE739, 0x8842, 0xFEEA, 0xFFFF },
    /* 1: GOLD (TITLE SCREEN / OPTIONS BG1[4]) */
    { 0x0000, 0xDEF7, 0x9B3F, 0xD77F, 0xF7BD, 0xD6B5, 0xA2FF, 0xDFBF,
      0xEF7B, 0xCE73, 0xB33F, 0xEFBF, 0xE739, 0x9042, 0xC77F, 0xFFFF },
    /* 2: WHITE (OPTIONS BG1[1]) */
    { 0x0000, 0xDEF7, 0xC631, 0xE739, 0xF7BD, 0xD6B5, 0xCE73, 0xEF7B,
      0xEF7B, 0xCE73, 0xD6B5, 0xF7BD, 0xE739, 0x8842, 0xDEF7, 0xFFFF },
    /* 3: GREEN (OPTIONS BG1[5]) */
    { 0x0000, 0xDEF7, 0xAAA4, 0xCF71, 0xF7BD, 0xD6B5, 0xBAE4, 0xCFB5,
      0xEF7B, 0xCE73, 0xC728, 0xD7F9, 0xE739, 0x8842, 0xCF2C, 0xFFFF },
    /* 4: RED / ORANGE (OPTIONS BG1[2]) */
    { 0x0000, 0xDEF7, 0xA0DB, 0xCE7D, 0xF7BD, 0xD6B5, 0x909F, 0xDEFF,
      0xEF7B, 0xCE73, 0xB19F, 0xEF7F, 0xE739, 0x8842, 0xBA3F, 0xFFFF },
    /* 5: PURPLE / MAGENTA (OPTIONS BG1[6]) */
    { 0x0000, 0xDEF7, 0xDC93, 0xEEBB, 0xF7BD, 0xD6B5, 0xED57, 0xF6FD,
      0xEF7B, 0xCE73, 0xED99, 0xF77D, 0xE739, 0x8842, 0xEE3B, 0xFFFF },
    /* 6: GRAY (muted slate for OFF / LOCKED) */
    { 0x0000, 0xB18C, 0xA529, 0xBDAD, 0xBDAD, 0xAD6B, 0xA94A, 0xC1CE,
      0xB9CE, 0xA529, 0xAD6B, 0xC5EF, 0xB5AD, 0x8421, 0xB5AD, 0xCE73 },
};

/* VRAM CLUT slot: x=16, y=224..230 (unused gap between SPR CLUTs x=0..15 and BG1 CLUTs x=64..79) */
#define CLUT_VRAM_X 16
#define CLUT_VRAM_Y 224
#define CLUT_WORD(idx) ((uint32_t)(((CLUT_VRAM_Y + (idx)) << 6) | (CLUT_VRAM_X >> 4)))

void osd_upload_cluts(void) {
    static const cota_rect_t r = { CLUT_VRAM_X, CLUT_VRAM_Y, 16, 7 };
    COTA_LOADIMAGE(&r, s_font_cluts);
}

/* Row-2 portraits & Akuma bust live in unused VRAM quadrant tpage 0x001D (x_hw=832, y=256, 4bpp):
 *   CLUTs 0..2 (JUG, MAG, AKU): (832, 496..498), 16x3 halfwords
 *   Small 28x28 (32x28 stride): (832 + idx*8, 448), u = idx*32, v = 192
 *   Akuma 64x48 bust:           (864, 448),         u = 128,    v = 192 */
#define PORT_TPAGE       0x001Du
#define PORT_CLUT(idx)   ((uint32_t)(((496 + (idx)) << 6) | (832 >> 4)))

void osd_upload_portraits(const void *blob) {
    static const cota_rect_t rects[5] = {
        { 832, 496, 16,  3 }, /* CLUTs 0..2 */
        { 832, 448,  8, 28 }, /* JUG 32x28 */
        { 840, 448,  8, 28 }, /* MAG 32x28 */
        { 848, 448,  8, 28 }, /* AKU 32x28 */
        { 864, 448, 16, 48 }, /* AKU 64x48 bust */
    };
    static const uint16_t offs[5] = { 0, 96, 96 + 448, 96 + 896, 96 + 1344 };
    const uint8_t *b = (const uint8_t *)blob;
    for (int i = 0; i < 5; i++) {
        COTA_LOADIMAGE(&rects[i], b + offs[i]);
    }
}

void osd_upload_title_art(const void *blob) {
    const uint32_t *hdr = (const uint32_t *)blob;
    if (hdr[0] != 0x54415443u) return; /* "CTAT" magic guard */
    static const cota_rect_t rects[4] = {
        { 832, 496, 16,  2 }, /* CLUT 0=Subtitle chrome, 1=Marvel badge */
        { 832, 256, 40, 28 }, /* Subtitle left  160x28 (u=0..159, v=0..27) */
        { 832, 288, 40, 28 }, /* Subtitle right 160x28 (u=0..159, v=32..59) */
        { 832, 320, 12, 30 }, /* Marvel badge    48x30 (u=0..47,  v=64..93) */
    };
    static const uint16_t offs[4] = { 16, 80, 80 + 2240, 80 + 4480 };
    const uint8_t *b = (const uint8_t *)blob;
    for (int i = 0; i < 4; i++) {
        COTA_LOADIMAGE(&rects[i], b + offs[i]);
    }
}

static void emit_tpage(uint32_t tp_bits);
static inline uint32_t *ot_alloc(uint32_t nwords);

void osd_draw_title_art(void) {
    emit_tpage(PORT_TPAGE);
    /* 1. MARVEL COMICS corner badge at (14, 8), 48x30, u=0, v=64, CLUT 1 */
    uint32_t *p = ot_alloc(4u);
    if (p) {
        p[1] = 0x65000000u;
        p[2] = XY(14, 8);
        p[3] = (PORT_CLUT(1) << 16) | (64u << 8) | 0u;
        p[4] = (30u << 16) | 48u;
    }
    /* 2. CHILDREN OF THE ATOM left half at (16, 107), 160x28, u=0, v=0, CLUT 0 */
    p = ot_alloc(4u);
    if (p) {
        p[1] = 0x65000000u;
        p[2] = XY(16, 107);
        p[3] = (PORT_CLUT(0) << 16) | (0u << 8) | 0u;
        p[4] = (28u << 16) | 160u;
    }
    /* 3. CHILDREN OF THE ATOM right half at (176, 107), 160x28, u=0, v=32, CLUT 0 */
    p = ot_alloc(4u);
    if (p) {
        p[1] = 0x65000000u;
        p[2] = XY(176, 107);
        p[3] = (PORT_CLUT(0) << 16) | (32u << 8) | 0u;
        p[4] = (28u << 16) | 160u;
    }
}

static inline uint32_t *ot_alloc(uint32_t nwords) {
    uint32_t ptr = COTA_PRIM_PTR;
    uint32_t bytes = (nwords + 1u) * 4u;
    if (ptr + bytes >= COTA_PRIM_LIMIT) return 0;
    COTA_PRIM_PTR = ptr + bytes;

    uint32_t *p = (uint32_t *)ptr;
    p[0] = (nwords << 24) | 0x00FFFFFFu;

    uint32_t *prev = (uint32_t *)COTA_PREV_TAIL;
    *prev = (*prev & 0xFF000000u) | (ptr & 0x00FFFFFFu);
    COTA_PREV_TAIL = ptr;
    COTA_OT_NONZERO = ptr;
    return p;
}

static void emit_tpage(uint32_t tp_bits) {
    uint32_t *p = ot_alloc(1u);
    if (!p) return;
    p[1] = 0xE1000000u | (tp_bits & 0x00FFFFFFu);
    COTA_CUR_TP_IDX = -1;
}

void osd_rect(int x, int y, int w, int h, uint32_t bgr24, int semi) {
    if (w <= 0 || h <= 0) return;
    if (semi) emit_tpage(0x000Eu); /* ensure ABR=0 (50%+50% blend) */
    uint32_t *p = ot_alloc(3u);
    if (!p) return;
    p[1] = (semi ? 0x62000000u : 0x60000000u) | (bgr24 & 0x00FFFFFFu);
    p[2] = XY(x, y);
    p[3] = ((uint32_t)(h & 0xFFFF) << 16) | (uint32_t)(w & 0xFFFF);
}

void osd_grad(int x, int y, int w, int h, uint32_t top_bgr, uint32_t bot_bgr, int semi) {
    if (w <= 0 || h <= 0) return;
    if (semi) emit_tpage(0x000Eu);
    uint32_t *p = ot_alloc(8u);
    if (!p) return;
    uint32_t tb = top_bgr & 0x00FFFFFFu;
    uint32_t bb = bot_bgr & 0x00FFFFFFu;
    p[1] = (semi ? 0x3A000000u : 0x38000000u) | tb;
    p[2] = XY(x, y);
    p[3] = tb;
    p[4] = XY(x + w, y);
    p[5] = bb;
    p[6] = XY(x, y + h);
    p[7] = bb;
    p[8] = XY(x + w, y + h);
}

void osd_outline(int x, int y, int w, int h, uint32_t border_bgr) {
    osd_rect(x, y, w, 1, border_bgr, 0);
    osd_rect(x, y + h - 1, w, 1, border_bgr, 0);
    osd_rect(x, y, 1, h, border_bgr, 0);
    osd_rect(x + w - 1, y, 1, h, border_bgr, 0);
}

void osd_box(int x, int y, int w, int h, uint32_t fill_bgr, uint32_t border_bgr, int semi) {
    osd_rect(x, y, w, h, fill_bgr, semi);
    if (semi) osd_rect(x + 1, y + 1, w - 2, h - 2, fill_bgr, 1);
    osd_outline(x, y, w, h, border_bgr);
}

void osd_begin_text(void) {
    /* tpage 0x0E = VRAM (896, 0), 4bpp, XFONT.DAT at u=192..223, v=0..255 */
    emit_tpage(0x000Eu);
}

static void draw_str_step(int x, int y, const char *s, uint8_t pal, int step) {
    if (pal >= 7u) pal = 0u;
    uint32_t clut_hi = CLUT_WORD(pal) << 16;
    int cx = x;
    while (*s) {
        uint8_t ch = (uint8_t)*s++;
        if (ch > 0x20u && ch < 0x7Fu) {
            uint32_t *p = ot_alloc(3u);
            if (!p) return;
            uint32_t u = ((uint32_t)(ch & 1u) << 3) + ((ch >= 64u) ? 208u : 192u);
            uint32_t v = (uint32_t)(ch & 0x3Eu) << 2;
            p[1] = 0x75000000u;
            p[2] = XY(cx, y);
            p[3] = clut_hi | (v << 8) | u;
        }
        cx += step;
    }
}

void osd_text(int x, int y, const char *s, uint8_t pal) {
    draw_str_step(x, y, s, pal, 8);
}

void osd_text_spaced(int x, int y, const char *s, uint8_t pal) {
    draw_str_step(x, y, s, pal, 16);
}

void osd_portrait_small(int x, int y, int idx) {
    emit_tpage(PORT_TPAGE);
    uint32_t *p = ot_alloc(4u);
    if (!p) return;
    p[1] = 0x65000000u; /* SPRT raw texture */
    p[2] = XY(x, y);
    p[3] = (PORT_CLUT(idx) << 16) | (192u << 8) | ((uint32_t)idx << 5);
    p[4] = (28u << 16) | 28u;
}

void osd_portrait_akuma_bust(int x, int y, int w, int h, int hflip) {
    uint32_t *p = ot_alloc(9u);
    if (!p) return;
    uint32_t u0 = hflip ? 191u : 128u;
    uint32_t u1 = hflip ? 128u : 191u;
    uint32_t v0 = 192u;
    uint32_t v1 = 239u;
    p[1] = 0x2D000000u; /* POLY_FT4 raw texture */
    p[2] = XY(x, y);
    p[3] = (PORT_CLUT(2) << 16) | (v0 << 8) | u0;
    p[4] = XY(x + w, y);
    p[5] = (PORT_TPAGE << 16) | (v0 << 8) | u1;
    p[6] = XY(x, y + h);
    p[7] = (v1 << 8) | u0;
    p[8] = XY(x + w, y + h);
    p[9] = (v1 << 8) | u1;
    COTA_CUR_TP_IDX = -1;
}

char *osd_u32(char *dst, uint32_t v) {
    char tmp[12];
    int n = 0;
    do { tmp[n++] = (char)('0' + (v % 10u)); v /= 10u; } while (v);
    while (n > 0) *dst++ = tmp[--n];
    *dst = 0;
    return dst;
}
