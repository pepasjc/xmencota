/* cota_modes.h: Public interface for Saturn-accurate Title, Attract, Survival & Group Battle modes. */
#pragma once
#include <stdint.h>

#define TITLE_ART_VA     0x800EA620u   /* Appended to B/INIT.BIN by cota_title_art.py */
#define PORTRAITS_SEL_VA 0x801C0F50u   /* Appended to B/SEL.BIN  by cota_portraits.py */

#define EXMODE_NONE      0u
#define EXMODE_SURVIVAL  1u
#define EXMODE_GROUP     2u

/* Shared flags between asm/cota_port.c hooks and asm/cota_modes.c */
extern volatile uint8_t cota_title_force_launch;
extern volatile uint8_t cota_mode_req;
extern volatile uint8_t cota_ex_active_mode;
extern volatile uint8_t cota_grp_skip_sel;
extern volatile uint8_t cota_post_match_req;
extern volatile uint8_t cota_init_hp1;
extern volatile uint8_t cota_init_hp2;

uint8_t  modes_ui_active(void);
uint8_t  modes_ex_mode(void);
void     modes_on_title_load(void);
void     modes_tick(uint8_t hidden_on, uint8_t ach_en);
void     modes_draw_title(int has_8mb, int show_menu);
void     modes_draw_battle_hud(void);
void     modes_draw_overlay(void);

/* Called from patch_loaded_overlay in asm/cota_port.c */
void     cota_do_grp_skip_sel(void);
