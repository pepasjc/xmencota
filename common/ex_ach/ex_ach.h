/* ex_ach.h: Native OT EX Options + Built-in Achievements + Hidden Chars + Arcade Frames runtime. */
#pragma once
#include "psx_osd.h"

/* Standard PS1 controller bitmask (active HIGH) */
#define PAD_SELECT 0x0001u
#define PAD_START  0x0008u
#define PAD_UP     0x0010u
#define PAD_RIGHT  0x0020u
#define PAD_DOWN   0x0040u
#define PAD_LEFT   0x0080u
#define PAD_L2     0x0100u
#define PAD_R2     0x0200u
#define PAD_L1     0x0400u
#define PAD_R1     0x0800u
#define PAD_TRI    0x1000u
#define PAD_CIR    0x2000u
#define PAD_CROSS  0x4000u
#define PAD_SQ     0x8000u

#define SFX_MOVE    0u
#define SFX_CONFIRM 1u
#define SFX_BACK    2u

/* Per-game compact achievement data (in asm/cota_ach_data.h) */
extern const uint8_t   port_ach_pts5[];
extern const uint8_t   port_ach_text[];
extern const uint8_t   port_ach_dict[];
extern const uint8_t   port_ach_count;

/* Per-game hooks implemented in asm/cota_port.c */
void     port_orig_flush_ot(int a0);
uint16_t port_read_pad(void);
uint32_t port_vblank_count(void);
uint8_t  port_is_title(void);
void     port_play_sfx(uint8_t sfx);
void     port_on_options_changed(uint8_t arc_frames, uint8_t hidden_on, uint8_t fair_ai);
void     port_tick(uint8_t arc_frames, uint8_t hidden_on, uint8_t inf_super_on,
                   uint8_t ach_enabled, uint8_t fair_ai);
void     port_draw_extra(uint8_t hidden_on);

/* Dedicated PS1 Memory Card slot saving (BASLUS-00044ACH) */
extern const char     port_card_title[];      /* uppercase ASCII expanded to Shift-JIS */
extern const uint8_t  port_card_icon_2bpp[64];
extern const uint16_t port_card_pal4[4];
uint8_t  port_card_mode(void);                /* 0=unsafe, 1=safe for _card_write, 2=idle (title/menu) */
void     port_card_bios_init(void);           /* InitCARD2(0) + StartCARD2 + libpad B0:16 + _bu_init */
int      bios_open(const char *name, int mode);
int      bios_read(int fd, void *buf, int n);
int      bios_write(int fd, const void *buf, int n);
int      bios_close(int fd);
void    *bios_firstfile(const char *name, void *d);
int      bios_card_write(int port, int sector, const void *buf);
void     ex_zero(void *dst, uint32_t n);

/* Video-recording switch: non-zero = no achievement popups (unlocks are still tracked and saved).
 * Never set by the game (0 for players); a recorder pokes it in RAM. The address is in
 * build/cota_restored.symbols.json ("ex_rec_hide_popups"). Lives in .data, so it is 0 from the EXE image. */
extern volatile uint8_t ex_rec_hide_popups;

/* Runtime queries & controls */
void     ex_ach_unlock(uint8_t idx);
void     ex_ach_open(uint8_t mode);
uint8_t  ex_ach_is_open(void);
uint8_t  ex_opt_arcade_frames(void);
uint8_t  ex_opt_hidden_chars(void);
uint8_t  ex_opt_fair_ai(void);
uint8_t  ex_mc_state(void);                   /* 0=init, 1=saved, 2=no card, 3=card full */
const char *ex_mc_text(void);
uint16_t ex_surv_best_get(void);
void     ex_surv_best_set(uint16_t best);
void     ex_clut_invalidate(void);

/* Main-thread OT hook entry point (replaces jal 0x800B9970 at 0x800B4A3C) */
void     ex_ach_render_hook(int a0);
