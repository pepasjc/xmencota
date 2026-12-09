/* psx_osd.h: Native COTA GPU OT + XFONT.DAT (8x8 shaded arcade font) renderer.
 * Emits DMA OT primitives directly into COTA's active OT right before DrawOTag:
 * ZERO DrawSync(0), ZERO PutDrawEnv, ZERO GP0 PIO loops, ZERO blinking, locked 60 FPS!
 */
#pragma once
#include <stdint.h>

/* Authentic Capcom COTA arcade gradient palette indices (uploaded to VRAM (16, 224..230)) */
#define OSD_PAL_CYAN   0u   /* COTA OPTIONS MENU cyan/ice-blue gradient */
#define OSD_PAL_GOLD   1u   /* COTA TITLE SCREEN gold/orange gradient */
#define OSD_PAL_WHITE  2u   /* Crisp silver/white highlight gradient */
#define OSD_PAL_GREEN  3u   /* Vibrant arcade green (ON / UNLOCKED) */
#define OSD_PAL_RED    4u   /* Fiery crimson/red (AKUMA / BOSS / ALERT) */
#define OSD_PAL_PURPLE 5u   /* Royal violet/magenta */
#define OSD_PAL_GRAY   6u   /* Muted slate gray (OFF / LOCKED / DIM) */

/* Upload our 7 static XFONT.DAT CLUTs to unused VRAM (16, 224..230) */
void osd_upload_cluts(void);

/* Upload Row-2 portraits (JUG, MAG, AKU 28x28) & Akuma 64x48 bust to unused VRAM tpage 0x1D */
void osd_upload_portraits(const void *blob);

/* Upload Saturn-style Title Screen art (CHILDREN OF THE ATOM subtitle + MARVEL badge) to tpage 0x1D */
void osd_upload_title_art(const void *blob);

/* Draw Saturn-style Title Screen art (MARVEL badge top-left + CHILDREN OF THE ATOM subtitle) */
void osd_draw_title_art(void);

/* Draw 28x28 Row-2 portrait idx (0=JUG, 1=MAG, 2=AKU) at screen (x, y) */
void osd_portrait_small(int x, int y, int idx);

/* Draw Akuma 64x48 bust scaled to (w, h) at screen (x, y), hflip=1 to face right (P1) */
void osd_portrait_akuma_bust(int x, int y, int w, int h, int hflip);

/* Filled rectangle (screen coords 0..351, 0..223): semi=1 50% blend (0x62), semi=0 opaque (0x60) */
void osd_rect(int x, int y, int w, int h, uint32_t bgr24, int semi);

/* Smooth vertical gradient quad (POLY_G4: 0x38 opaque, 0x3A 50% translucent) */
void osd_grad(int x, int y, int w, int h, uint32_t top_bgr, uint32_t bot_bgr, int semi);

/* Framed box with 1px crisp border + fill */
void osd_box(int x, int y, int w, int h, uint32_t fill_bgr, uint32_t border_bgr, int semi);

/* 1px hollow outline rectangle (for Character Select cursor / portrait borders) */
void osd_outline(int x, int y, int w, int h, uint32_t border_bgr);

/* Emit DR_TPAGE(0x0E) once before calling osd_text / osd_text_spaced */
void osd_begin_text(void);

/* Native COTA XFONT.DAT 8x8 shaded arcade font (8px advance, built-in drop shadow) */
void osd_text(int x, int y, const char *s, uint8_t pal);

/* Spaced 16px-pitch arcade header matching COTA's "O P T I O N S   M E N U" */
void osd_text_spaced(int x, int y, const char *s, uint8_t pal);

/* Format unsigned integer into buf, return end pointer */
char *osd_u32(char *dst, uint32_t v);
