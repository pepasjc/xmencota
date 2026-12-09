/* cota_opening.c: the arcade opening attract replayed on the PS1 GPU ("OPNK" v2).
 *
 * Linked standalone at 0x80116000 inside XMOVIE_N.EXE's free BSS slack (0x80114000..0x8013D000).
 * Invoked from XMOVIE_N.EXE @ 0x800F146C right after VIDEO\CAPCOM.TIM:
 *   1. Loads OPENING.PAK (stored in \VIDEO\DEMO2.STR) into 0x80140000.
 *   2. Uploads the first blocks' tiles, starts the CD-XA music of \VIDEO\DEMO1.STR (file 1, channel 1) and,
 *      through libcd's ready callback, receives the data sectors interleaved with the music (7 of every 8
 *      sectors of DEMO1.STR: the later blocks' tiles and draw data, tools/opening_stream.py).
 *   3. Replays the 1,227 arcade frames, one per VBlank (tools/opening_replay.py): the CPS2 palette as CLUTs,
 *      the three scroll layers from their tilemaps and scroll values, the object list as sprite runs.
 *   4. Skippable via START/X/O -> stops CD-XA and returns to SLUS_000.44 -> Title.
 */
#include <stdint.h>

/* ---- XMOVIE_N.EXE PsyQ entry points ---- */
typedef int  (*fn_load_file_t)(const char *path, void *dst);
typedef int  (*fn_pad_skip_t)(void);
typedef int  (*fn_vsync_t)(int mode);
typedef void (*fn_disp_mask_t)(int mask);
typedef int  (*fn_draw_sync_t)(int mode);
typedef void (*fn_load_image_t)(const void *rect, const void *data);
typedef void (*fn_clear_image_t)(const void *rect, uint8_t r, uint8_t g, uint8_t b);
typedef void *(*fn_cd_search_t)(void *fp, const char *name);
typedef int  (*fn_cd_ctrl_b_t)(uint8_t cmd, const void *param, void *res);
typedef void (*fn_spu_attr_t)(const void *attr);
typedef void *(*fn_cd_ready_cb_t)(void *func);

#define xm_load_file    ((fn_load_file_t)  0x800F0F98u)
#define xm_pad_skip     ((fn_pad_skip_t)   0x800F0134u)
#define xm_vsync        ((fn_vsync_t)      0x800F6754u)
#define xm_disp_mask    ((fn_disp_mask_t)  0x800F2558u)
#define xm_draw_sync    ((fn_draw_sync_t)  0x800F25F4u)
#define xm_load_image   ((fn_load_image_t) 0x800F28B8u)
#define xm_clear_image  ((fn_clear_image_t)0x800F2788u)
#define xm_cd_search    ((fn_cd_search_t)  0x800F9664u)
#define xm_cd_ctrl_b    ((fn_cd_ctrl_b_t)  0x800F7C40u)
#define xm_spu_attr     ((fn_spu_attr_t)   0x800FB85Cu)
#define xm_cd_ready_cb  ((fn_cd_ready_cb_t)0x800F79C4u)   /* CdReadyCallback (CD_cbready @ 0x8010010C) */

#define GP0 (*(volatile uint32_t *)0x1F801810u)
#define GP1 (*(volatile uint32_t *)0x1F801814u)
#define CD_IDX  (*(volatile uint8_t *)0x1F801800u)
#define CD_REG3 (*(volatile uint8_t *)0x1F801803u)
#define D3_MADR (*(volatile uint32_t *)0x1F8010B0u)
#define D3_BCR  (*(volatile uint32_t *)0x1F8010B4u)
#define D3_CHCR (*(volatile uint32_t *)0x1F8010B8u)
#define DPCR    (*(volatile uint32_t *)0x1F8010F0u)

/* Memory: OPENING.PAK above XMOVIE_N.EXE's BSS up to B/DEMO.BIN (0x801EAE00, resident when the attract cycle
 * replays the opening); the stream ring is the pack's tail.  Work RAM inside XMOVIE_N's own BSS after this code:
 * 0x8011E000..0x80135000 belongs to XMOVIE_N's movie player, which the opening replaces (a trap-fill run of the
 * whole opening saw only the PadInitDirect buffers @ 0x80135B48..0x80135B8E change). */
#define PAK_BASE     ((uint8_t *)0x80140000u)
#define PAK_END      0x801EAE00u
#define SCRATCH_BUF  ((uint8_t *)0x8011E000u)   /* boot only: LZ4 output of the resident pages (<= 64 KB) */
#define MAPS         ((uint16_t *)0x8011E000u)  /* after boot: 3 tilemaps x 4096 cells (24 KB) */
#define CLUT_SHADOW  ((uint16_t *)0x80124000u)  /* 128 CPS2 rows x 16 colours (4 KB) */
#define SEC_BUF      ((uint32_t *)0x80125000u)  /* one data sector (2 KB) */
#define GOT          ((uint8_t *)0x80125800u)   /* received flag per stream sector (<= 6 KB) */
#define STV          ((volatile uint32_t *)0x80127000u)   /* stream counters, see ST_* */
#define ST_NRECV  0
#define ST_FIRST  1     /* VBlank count when the first stream sector arrived (0 = none yet) */
#define ST_SEQ0   2     /* sequence number of that sector */
#define ST_LAST   3
#define ST_BAD    4
#define ST_FRAME  5     /* opening frame being drawn (tests: frame pacing) */
#define ST_LATE   6     /* frames drawn after their VBlank (the picture is shown a frame late) */

#define OPNK_MAGIC   0x4B4E504Fu
#define SEC_MAGIC    0x534Fu
#define SEC_PAYLOAD  2044u

typedef struct { int16_t x, y, w, h; } PsxRect;

typedef struct {
    uint32_t magic;
    uint16_t version, n_blocks;
    uint32_t total_frames;
    uint16_t n_chunks, n_seq;
    uint32_t chunks_off, blocks_off, ring_off, ring_slots;
    uint32_t spf_x1000;          /* CD sectors per video frame x 1000 */
} OpnkHdr;

typedef struct {
    uint32_t src;                /* resident: pak offset; stream: 0x80000000 | first sequence number */
    uint32_t len, raw_len;       /* raw_len != 0: LZ4 (resident only) */
    uint16_t vram_x, vram_y, vram_w, vram_h;   /* vram_w == 0: data (draw blob), not uploaded */
    uint16_t n_seq, pad;
} OpnkChunk;

typedef struct {
    uint16_t f0, f1;
    uint16_t blob, page0;        /* chunk ids: draw blob, first page */
    uint8_t  n_pages, pad[3];
} OpnkBlock;

typedef struct {
    uint16_t n_frames, n_celldefs;
    uint32_t recs_off, celldefs_off, runs_off, rtiles_off, items_off, cells_off, pal_off, rs_off, paldict_off;
} RpHdr;

typedef struct {
    uint16_t item_first, item_n, cell_first, cell_n, pal_first, pal_n, rs_first, rs_n;
    uint8_t  order, mask;
    int16_t  sx[3], sy[3];
    uint16_t pad;
} RpRec;

typedef struct { uint16_t slot, clut; } RpCell;
typedef struct { uint16_t first, n, clut, pad; } RpRun;
typedef struct { uint16_t slot; uint8_t dx, dy; } RpTile;
typedef struct { uint16_t run; int16_t x, y; uint16_t pad; } RpItem;
typedef struct { uint16_t a, cd; } RpCellD;
typedef struct { uint8_t row, pad; uint16_t di; } RpPal;
typedef struct { uint8_t y0, y1; int16_t dx; } RpRs;

/* ---- GPU helpers ---- */
static inline void gpu_wait_cmd(void) { while ((GP1 & 0x04000000u) == 0u) {} }
static inline void gpu_wait_ready(void) { while ((GP1 & 0x10000000u) == 0u) {} }
static inline uint32_t pack_xy(int x, int y) {
    return ((uint32_t)(uint16_t)(int16_t)x) | (((uint32_t)(uint16_t)(int16_t)y) << 16);
}

/* GP0 words (direct writes; DMA2 block transfers of prebuilt packets measured no faster on SwanStation) */
static inline void pk_room(void) { gpu_wait_cmd(); }
static inline void pk(uint32_t w) { GP0 = w; }
static void pk_finish(void) { gpu_wait_ready(); }

static void gp0_clip(int draw_y, int y0, int y1) {
    pk_room();
    pk(0xE3000000u | ((uint32_t)(draw_y + y0) << 10));
    pk(0xE4000000u | 351u | ((uint32_t)(draw_y + y1 - 1) << 10));
}

static void gp0_setup(int draw_y) {
    pk_room();
    pk(0xE1000400u);
    pk(0xE2000000u);
    gp0_clip(draw_y, 0, 224);
    pk(0xE5000000u | ((uint32_t)draw_y << 11));
    pk(0xE6000000u);
}

static void gp0_tile(int x, int y, int w, int h, uint32_t bgr) {
    pk_room();
    pk(0x60000000u | (bgr & 0x00FFFFFFu));
    pk(pack_xy(x, y));
    pk(((uint32_t)(uint16_t)w) | (((uint32_t)(uint16_t)h) << 16));
}

/* ---- PRESS START (5x7 font, no VRAM) ---- */
static const uint8_t s_ps_glyphs[7][5] = {
    { 0x7F, 0x09, 0x09, 0x09, 0x06 }, { 0x7F, 0x09, 0x19, 0x29, 0x46 }, { 0x7F, 0x49, 0x49, 0x49, 0x41 },
    { 0x46, 0x49, 0x49, 0x49, 0x31 }, { 0x01, 0x01, 0x7F, 0x01, 0x01 }, { 0x7E, 0x11, 0x11, 0x11, 0x7E },
    { 0x00, 0x00, 0x00, 0x00, 0x00 },
};
static const uint8_t s_ps_str[11] = { 0, 1, 2, 3, 3, 6, 3, 4, 5, 1, 4 };

static void draw_press_start(int tick) {
    if ((tick & 31) >= 20) return;
    for (int pass = 0; pass < 2; pass++) {
        uint32_t col = pass ? 0x0028D8FFu : 0x00080808u;
        int o = pass ? 0 : 1;
        for (int i = 0; i < 11; i++) {
            uint8_t gi = s_ps_str[i];
            if (gi == 6u) continue;
            for (int c = 0; c < 5; c++) {
                uint8_t bits = s_ps_glyphs[gi][c];
                for (int r = 0; r < 7; r++) {
                    if (bits & (1u << r)) gp0_tile(132 + i * 8 + c + o, 166 + r + o, 1, 1, col);
                }
            }
        }
    }
}

/* ---- LZ4 block decompressor (pepa.systems.ps1.lz4.compress_block) ---- */
static void lz4_decomp(const uint8_t *src, uint32_t comp_len, uint8_t *dst) {
    const uint8_t *end = src + comp_len;
    uint8_t *op = dst;
    while (src < end) {
        uint32_t tok = *src++;
        uint32_t ll = tok >> 4;
        if (ll == 15u) { uint8_t b; do { b = *src++; ll += b; } while (b == 255u); }
        while (ll--) *op++ = *src++;
        if (src >= end) break;
        uint32_t off = (uint32_t)src[0] | ((uint32_t)src[1] << 8);
        src += 2;
        uint32_t ml = (tok & 0x0Fu) + 4u;
        if ((tok & 0x0Fu) == 15u) { uint8_t b; do { b = *src++; ml += b; } while (b == 255u); }
        const uint8_t *ref = op - off;
        while (ml--) *op++ = *ref++;
    }
}

/* ---- stream: data sectors of DEMO1.STR -> ring (libcd ready callback, interrupt context) ---- */
static uint8_t *s_ring;
static uint32_t s_ring_slots, s_nseq;

static void cd_ready(uint8_t intr, uint8_t *result) {
    (void)result;
    if (intr != 1u) return;                                  /* CdlDataReady */
    CD_IDX = 0u;
    CD_REG3 = 0u;
    CD_REG3 = 0x80u;                                         /* want data */
    D3_MADR = (uint32_t)SEC_BUF;
    D3_BCR = 0x00010200u;                                    /* 512 words */
    D3_CHCR = 0x11000000u;
    while (D3_CHCR & 0x01000000u) {}
    uint32_t h = SEC_BUF[0];
    if ((h & 0xFFFFu) != SEC_MAGIC) { STV[ST_BAD]++; return; }
    uint32_t seq = h >> 16;
    if (seq >= s_nseq) return;                               /* padding */
    if (STV[ST_FIRST] == 0u) {
        STV[ST_FIRST] = (uint32_t)xm_vsync(-1) | 0x80000000u;
        STV[ST_SEQ0] = seq;
    }
    uint32_t *d = (uint32_t *)(s_ring + (seq % s_ring_slots) * SEC_PAYLOAD);
    for (uint32_t i = 0u; i < 511u; i++) d[i] = SEC_BUF[1u + i];
    GOT[seq] = 1u;
    STV[ST_NRECV]++;
    STV[ST_LAST] = seq;
}

static const uint8_t *chunk_data(const OpnkChunk *c) {
    if (c->src & 0x80000000u) return s_ring + ((c->src & 0xFFFFu) % s_ring_slots) * SEC_PAYLOAD;
    return PAK_BASE + c->src;
}

static int chunk_ready(const OpnkChunk *c) {
    if (!(c->src & 0x80000000u)) return 1;
    uint32_t s = c->src & 0xFFFFu;
    for (uint32_t i = 0u; i < c->n_seq; i++) if (!GOT[s + i]) return 0;
    return 1;
}

static void upload_chunk(const OpnkChunk *c) {
    const uint8_t *src = chunk_data(c);
    if (c->raw_len) { lz4_decomp(src, c->len, SCRATCH_BUF); src = SCRATCH_BUF; }
    PsxRect r = { (int16_t)c->vram_x, (int16_t)c->vram_y, (int16_t)c->vram_w, (int16_t)c->vram_h };
    xm_load_image(&r, src);
    xm_draw_sync(0);
}

/* ---- XA music ---- */
static void xa_start_opening_audio(void) {
    uint8_t fp[24];
    if (!xm_cd_search(fp, "\\VIDEO\\DEMO1.STR;1")) return;
    uint8_t attr[48];
    for (int i = 0; i < 48; i++) attr[i] = 0;
    *(uint32_t *)(attr + 0) = 0xC3u;
    *(uint16_t *)(attr + 4) = 0x3FFFu;
    *(uint16_t *)(attr + 6) = 0x3FFFu;
    *(uint16_t *)(attr + 16) = 0x3FFFu;
    *(uint16_t *)(attr + 18) = 0x3FFFu;
    xm_spu_attr(attr);
    uint8_t flt[4] = { 1u, 1u, 0u, 0u };
    xm_cd_ctrl_b(0x0Du /* CdlSetfilter */, flt, 0);
    uint8_t mode = 0xC8u;                         /* double speed, XA-ADPCM to SPU, filter */
    xm_cd_ctrl_b(0x0Eu /* CdlSetmode */, &mode, 0);
    xm_cd_ctrl_b(0x02u /* CdlSetloc */, fp, 0);
    xm_cd_ctrl_b(0x1Bu /* CdlReadS */, 0, 0);
}

static void xa_stop_audio(void) {
    xm_cd_ctrl_b(0x09u /* CdlPause */, 0, 0);
    uint8_t mode = 0x80u;
    xm_cd_ctrl_b(0x0Eu /* CdlSetmode */, &mode, 0);
}

/* ---- replay ---- */
static void apply_rec(const uint8_t *dd, const RpRec *r) {
    const RpHdr *h = (const RpHdr *)dd;
    const RpCellD *cd = (const RpCellD *)(dd + h->cells_off) + r->cell_first;
    for (uint32_t i = 0u; i < r->cell_n; i++) MAPS[((cd[i].a >> 12) - 1u) * 4096u + (cd[i].a & 0xFFFu)] = cd[i].cd;
    const RpPal *p = (const RpPal *)(dd + h->pal_off) + r->pal_first;
    for (uint32_t i = 0u; i < r->pal_n; i++) {
        uint16_t *d = CLUT_SHADOW + (uint32_t)p[i].row * 16u;
        const uint16_t *w = (const uint16_t *)(dd + h->paldict_off) + (uint32_t)p[i].di * 16u;
        for (uint32_t j = 0u; j < 16u; j++) d[j] = w[j];
    }
}

static void upload_cluts(void) {
    PsxRect r = { 0, 480, 256, 8 };
    xm_load_image(&r, CLUT_SHADOW);
    xm_draw_sync(0);
}

static uint32_t s_page;

static inline void use_page(uint32_t page) {
    if (page == s_page) return;
    s_page = page;
    pk_room();
    pk(0xE1000400u | (6u + page % 10u) | ((page / 10u) << 4));
}

/* one cell row of a layer: cells at xs = x0, x0 + S, ... (S = 8, 16 or 32) */
static void draw_cells(const RpCell *defs, const uint16_t *map, uint32_t L, uint32_t row, uint32_t tx0, int ys) {
    uint32_t lg = (L == 1u) ? 3u : ((L == 2u) ? 4u : 5u);
    int S = 1 << lg;
    uint32_t rbase, cshift;
    if (L == 1u) { rbase = (row & 0x1Fu) + ((row & 0x20u) << 6); cshift = 5u; }
    else if (L == 2u) { rbase = (row & 0x0Fu) + ((row & 0x30u) << 6); cshift = 4u; }
    else { rbase = (row & 0x07u) + ((row & 0x38u) << 6); cshift = 3u; }
    uint32_t tx = tx0 & ~(uint32_t)(S - 1);            /* the layers wrap at 1024 pixels (cps2_scene) */
    uint32_t yw = (uint32_t)(uint16_t)(int16_t)ys << 16;
    for (int xs = -(int)(tx0 & (uint32_t)(S - 1)); xs < 352; xs += S, tx = (tx + (uint32_t)S) & 0x3FFu) {
        uint32_t c = map[rbase + (((tx >> lg) & 0x3Fu) << cshift)];
        if (!c) continue;
        uint32_t sl = defs[c].slot;
        uint32_t clut = (uint32_t)defs[c].clut << 16;
        uint32_t xy = (uint32_t)(uint16_t)(int16_t)xs | yw;
        if (L == 2u) {
            use_page(sl >> 8);
            pk_room();
            pk(0x7D000000u);
            pk(xy);
            pk(((sl & 15u) << 4) | (((sl >> 4) & 15u) << 12) | clut);
        } else if (L == 1u) {
            uint32_t q = sl & 3u;
            sl >>= 2;
            use_page(sl >> 8);
            pk_room();
            pk(0x75000000u);
            pk(xy);
            pk((((sl & 15u) << 4) + ((q & 1u) << 3)) | (((((sl >> 4) & 15u) << 4) + ((q >> 1) << 3)) << 8) | clut);
        } else {
            /* 32x32: the four 16x16 slots form a square in the page (opening_replay.TileSet.add4) */
            use_page(sl >> 8);
            pk_room();
            pk(0x65000000u);
            pk(xy);
            pk(((sl & 15u) << 4) | (((sl >> 4) & 15u) << 12) | clut);
            pk(32u | (32u << 16));
        }
    }
}

static void draw_layer(const uint8_t *dd, const RpRec *r, uint32_t L, int draw_y) {
    const RpHdr *h = (const RpHdr *)dd;
    const RpCell *defs = (const RpCell *)(dd + h->celldefs_off);
    const uint16_t *map = MAPS + (L - 1u) * 4096u;
    uint32_t lg = (L == 1u) ? 3u : ((L == 2u) ? 4u : 5u);
    int S = 1 << lg;
    const RpRs *rs = (const RpRs *)(dd + h->rs_off) + r->rs_first;
    uint32_t nruns = (L == 2u && r->rs_n) ? r->rs_n : 1u;
    uint32_t ty0 = (uint32_t)(16 + r->sy[L - 1u]) & 0x3FFu;
    int ys0 = -(int)(ty0 & (uint32_t)(S - 1));
    pk_room();
    pk(0xE6000000u | ((r->mask >> (L - 1u)) & 1u));
    for (uint32_t ri = 0u; ri < nruns; ri++) {
        int y_lo = 0, y_hi = 224, dx = 0;
        if (L == 2u && r->rs_n) {
            y_lo = rs[ri].y0; y_hi = rs[ri].y1; dx = rs[ri].dx;
            if (y_hi == 255) y_hi = 224;
            gp0_clip(draw_y, y_lo, y_hi);
        }
        uint32_t tx0 = (uint32_t)(80 + r->sx[L - 1u] + dx) & 0x3FFu;
        /* only the cell rows the run's lines cross */
        int ys = ys0 + (((y_lo - ys0) >> lg) << lg);
        for (; ys < y_hi; ys += S)
            draw_cells(defs, map, L, ((ty0 + (uint32_t)ys) & 0x3FFu) >> lg, tx0, ys);
    }
    if (L == 2u && r->rs_n) gp0_clip(draw_y, 0, 224);
}

static void draw_frame(const uint8_t *dd, const RpRec *r, int draw_y) {
    const RpHdr *h = (const RpHdr *)dd;
    s_page = 0xFFFFu;
    for (uint32_t n = 0u; n < 3u; n++) {
        uint32_t L = (r->order >> (2u * n)) & 3u;
        if (L) draw_layer(dd, r, L, draw_y);
    }
    const RpRun *runs = (const RpRun *)(dd + h->runs_off);
    const RpTile *tiles = (const RpTile *)(dd + h->rtiles_off);
    const RpItem *it = (const RpItem *)(dd + h->items_off) + r->item_first;
    uint32_t mode = 0xFFu;
    for (uint32_t i = 0u; i < r->item_n; i++) {
        uint32_t test = it[i].run >> 15;
        if (test != mode) {
            mode = test;
            pk_room();
            pk(0xE6000000u | (test << 1));
        }
        const RpRun *rn = &runs[it[i].run & 0x7FFFu];
        uint32_t clut = (uint32_t)rn->clut << 16;
        for (uint32_t j = 0u; j < rn->n; j++) {
            const RpTile *t = &tiles[rn->first + j];
            uint32_t s = t->slot;
            use_page(s >> 8);
            pk_room();
            pk(0x7D000000u);
            pk(pack_xy(it[i].x + t->dx, it[i].y + t->dy));
            pk(((s & 15u) << 4) | (((s >> 4) & 15u) << 12) | clut);
        }
    }
    pk_room();
    pk(0xE6000000u);
}

/* ---- Main Entry Point @ 0x80116000 ---- */
__attribute__((section(".text.entry")))
void cota_opening_main(void) {
    xm_disp_mask(0);
    if (!xm_load_file("\\VIDEO\\DEMO2.STR", PAK_BASE)) return;
    const OpnkHdr *hdr = (const OpnkHdr *)PAK_BASE;
    if (hdr->magic != OPNK_MAGIC || hdr->version != 2u) return;
    const OpnkChunk *chunks = (const OpnkChunk *)(PAK_BASE + hdr->chunks_off);
    const OpnkBlock *blocks = (const OpnkBlock *)(PAK_BASE + hdr->blocks_off);
    s_ring = PAK_BASE + hdr->ring_off;
    s_ring_slots = hdr->ring_slots;
    s_nseq = hdr->n_seq;

    PsxRect clr = { 0, 0, 1024, 512 };
    xm_clear_image(&clr, 0, 0, 0);
    xm_draw_sync(0);

    /* resident pages (the first blocks), uploaded before the music starts */
    uint8_t up_n[64];                                        /* pages of each block already in VRAM */
    for (uint32_t b = 0u; b < 64u; b++) up_n[b] = 0u;
    for (uint32_t b = 0u; b < hdr->n_blocks && b < 2u; b++) {      /* blocks 0 and 1 use disjoint pages */
        const OpnkBlock *bk = &blocks[b];
        while (up_n[b] < bk->n_pages && !(chunks[bk->page0 + up_n[b]].src & 0x80000000u)) {
            upload_chunk(&chunks[bk->page0 + up_n[b]]);
            up_n[b]++;
        }
        if (up_n[b] < bk->n_pages) break;
    }
    /* work RAM (overlaps the boot scratch) */
    for (uint32_t i = 0u; i < 3u * 4096u; i++) MAPS[i] = 0u;
    for (uint32_t i = 0u; i < 128u * 16u; i++) CLUT_SHADOW[i] = 0u;
    for (uint32_t i = 0u; i < hdr->n_seq; i++) GOT[i] = 0u;
    for (uint32_t i = 0u; i < 8u; i++) STV[i] = 0u;
    DPCR |= 0x0000B000u;                                     /* CD-ROM DMA enabled */

    /* frame 0's cell maps and CLUTs before the clock starts, so the first frame is drawn in time */
    uint32_t cur_b = 0xFFFFFFFFu, applied = 0u;          /* frames of the current block applied to MAPS/CLUTs */
    const uint8_t *dd = 0;
    if (hdr->n_blocks && chunk_ready(&chunks[blocks[0].blob])) {
        dd = chunk_data(&chunks[blocks[0].blob]);
        const RpHdr *h0 = (const RpHdr *)dd;
        apply_rec(dd, (const RpRec *)(dd + h0->recs_off));
        upload_cluts();
        cur_b = 0u;
        applied = 1u;
    }

    gpu_wait_ready();
    GP1 = 0x08000040u;                                                /* 368x240 15bpp NTSC */
    GP1 = 0x06000000u | 0x260u | ((0x260u + 352u * 7u) << 12);
    GP1 = 0x07000000u | 0x018u | ((0x018u + 224u) << 10);
    GP1 = 0x05000000u;

    void *old_cb = xm_cd_ready_cb((void *)cd_ready);
    xa_start_opening_audio();
    /* the timeline starts with the stream: wait (up to 3 s) for the first data sector, so the frames, the
     * music and the stream deadlines share one clock */
    uint32_t t0 = (uint32_t)xm_vsync(-1);
    while ((uint32_t)xm_vsync(-1) - t0 < 180u && STV[ST_FIRST] == 0u) xm_vsync(0);
    if (STV[ST_FIRST]) {
        /* frame of sector seq 0 = arrival of the first sector minus its own offset */
        uint32_t seq0 = STV[ST_SEQ0];
        uint32_t pos = seq0 + seq0 / 7u;
        t0 = (STV[ST_FIRST] & 0x7FFFFFFFu) - (pos * 1000u) / hdr->spf_x1000;
    } else {
        t0 = (uint32_t)xm_vsync(-1);
    }
    xm_disp_mask(1);

    int buf = 0;
    /* frame f is shown from VBlank f + 1; a frame drawn too slowly is shown a VBlank late (a held frame) */
    for (uint32_t f = 0u; f < hdr->total_frames; f = (uint32_t)xm_vsync(-1) - t0) {
        if ((int32_t)f < 0) f = 0u;
        if (f >= 18u && xm_pad_skip()) break;
        uint32_t b = (cur_b == 0xFFFFFFFFu) ? 0u : cur_b;
        while (b + 1u < hdr->n_blocks && f >= blocks[b].f1) b++;
        const OpnkBlock *bk = &blocks[b];
        if (b != cur_b) {
            cur_b = b;
            applied = 0u;
            for (uint32_t i = 0u; i < 3u * 4096u; i++) MAPS[i] = 0u;
            dd = 0;
        }
        /* pages not in VRAM yet (normally all are, uploaded while the block before played) and the draw data:
         * only once they arrived; until then the frame stays black (never garbage) */
        while (b < 64u && up_n[b] < bk->n_pages && chunk_ready(&chunks[bk->page0 + up_n[b]])) {
            upload_chunk(&chunks[bk->page0 + up_n[b]]);
            up_n[b]++;
        }
        if (!dd && chunk_ready(&chunks[bk->blob])) dd = chunk_data(&chunks[bk->blob]);
        int draw_y = buf ? 256 : 0;
        const RpRec *rec = 0;
        if (dd && (b >= 64u || up_n[b] >= bk->n_pages)) {
            const RpHdr *h = (const RpHdr *)dd;
            const RpRec *recs = (const RpRec *)(dd + h->recs_off);
            uint32_t k = f - bk->f0;
            if (k >= h->n_frames) k = h->n_frames - 1u;
            uint32_t pal = 0u;
            while (applied <= k) { pal |= recs[applied].pal_n; apply_rec(dd, &recs[applied]); applied++; }
            if (pal) upload_cluts();
            rec = &recs[k];
        }
        gp0_setup(draw_y);
        gp0_tile(0, 0, 352, 224, 0u);
        if (rec) draw_frame(dd, rec, draw_y);
        if (f < hdr->total_frames - 22u) draw_press_start((int)f);

        pk_finish();
        STV[ST_FRAME] = f;
        if ((uint32_t)xm_vsync(-1) - t0 > f) STV[ST_LATE]++;   /* missed VBlank f + 1: shown at the next one */
        xm_vsync(0);
        GP1 = 0x05000000u | ((uint32_t)draw_y << 10);
        buf ^= 1;

        /* the next block's pages, two a frame as they arrive (they never overlap the current block's pages) */
        uint32_t nb = b + 1u;
        for (uint32_t n = 0u; n < 2u && nb < hdr->n_blocks && nb < 64u && up_n[nb] < blocks[nb].n_pages; n++) {
            const OpnkChunk *c = &chunks[blocks[nb].page0 + up_n[nb]];
            if (!chunk_ready(c)) break;
            upload_chunk(c);
            up_n[nb]++;
        }
    }

    xm_cd_ready_cb(old_cb);
    xa_stop_audio();
    xm_disp_mask(0);
    xm_vsync(0);
    xm_clear_image(&clr, 0, 0, 0);
    xm_draw_sync(0);
    xm_vsync(0);
}
