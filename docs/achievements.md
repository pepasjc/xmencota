# Achievements

The patch adds 40 achievements worth 600 points, checked by the game itself and saved on the memory card.
This page lists each one with its exact condition, and explains how they are detected and stored.

## How they are checked

`port_tick` (`asm/cota_port.c`) and `modes_tick` (`asm/cota_modes.c`) run once per rendered frame from
the render hook and read the game state directly ([engine.md](engine.md#game-state)):

| What | Where |
|---|---|
| game mode | `0x1F46($s8)`: 2 Arcade, 3 Versus |
| game state | `0x884($s8)`: 8 battle, 12 end of match, 20 continue |
| player 1 / player 2 life | `+0x190` of each fighter (full = 143) |
| player 1 X-Power | `+0x194` (full = 142) |
| combo counter (live, last), combo flags | `+0x110`, `+0x111` (the larger counts), `+0x113` (bit `0x10`: Hyper X finish) |
| character | `+0x54` / 2 |
| player 1 rounds won, match wins | `0x802($s8)`, `0x84E($s8)` |
| credits | `0xBD9($s8)` |

Rules common to all of them:

- Only **player 1**'s side counts, and only while a battle is running (game state 8) in Arcade or Versus
  mode (and Survival and Group Battle, which run on them).
- **"In Arcade"** below means game mode 2 with no EX mode active: Survival and Group Battle do not count
  as Arcade.
- They are off in the attract demo, while INFINITE X-POWER is on, and on PS2 / PS3 (POPS and PS1 mode).
- A "perfect" round or "full life" means player 1 still has 143 life.
- A KO win means player 2's life reached 0 while player 1 was still standing; rounds won on time do not
  count as KO wins. A match win is player 1 reaching two rounds won (or the match win counter going up).

## The list

| # | Name | Pts | Condition |
|---:|---|---:|---|
| 0 | FIRST BLOOD | 5 | Damage the opponent (player 2's life drops during a round) |
| 1 | X-POWER OVERDRIVE | 5 | Fill the X-Power gauge to its maximum (142) |
| 2 | UNCANNY COMBO | 10 | Land a combo of 10 hits or more |
| 3 | HYPER X COMBO | 20 | Land a combo of 15 hits or more |
| 4 | HYPER X FINISH | 10 | KO the opponent with a Hyper X move (combo flag `0x10`, or within 150 frames after the gauge fell from 140 or more to under 40) |
| 5 | AGAINST ALL ODDS | 15 | Win a round by KO with less than 25 life left |
| 6 | UNTOUCHABLE MUTANT | 15 | Win a round by KO without taking damage |
| 7 | DOUBLE PERFECT | 25 | In Arcade, win two perfect rounds in one match |
| 8 | UNBEATABLE MUTANT | 15 | In Arcade, win 6 rounds by KO in a row (being KO'd resets the count, as does leaving Arcade) |
| 9 | PURE X-GENE | 15 | In Arcade, win a match without using a Hyper X move |
| 10 | UNSTOPPABLE STOPPED | 15 | In Arcade, beat Juggernaut |
| 11 | BRUTE FORCE DENIED | 20 | In Arcade, win a perfect round against Juggernaut |
| 12 | FALL OF AVALON | 20 | In Arcade, beat Magneto |
| 13 | HYPER X ASCENSION | 20 | In Arcade, KO Magneto with a Hyper X move |
| 14 | FLAWLESS ASCENSION | 25 | In Arcade, win a perfect round against Magneto |
| 15 | UNCANNY MASTER | 50 | In Arcade, beat Magneto without continuing (credits never dropped and the continue screen never came up in the run) |
| 16 | FERAL CLAW | 15 | As Wolverine, land a combo of 15 hits or more |
| 17 | OLD GRUDGES | 10 | In Arcade, as Wolverine, beat Omega Red |
| 18 | BONE CLAW VENGEANCE | 15 | In Arcade, as Wolverine, beat Magneto |
| 19 | OPTIC LEADERSHIP | 10 | As Cyclops, KO with a Hyper X move |
| 20 | HALT! MUTANT! | 10 | In Arcade, as Sentinel, beat Cyclops |
| 21 | PSI-THRUST | 10 | As Psylocke, land a combo of 8 hits or more |
| 22 | ORGANIC STEEL | 10 | In Arcade, as Colossus, beat Juggernaut |
| 23 | OMEGA LEVEL FREEZE | 10 | As Iceman, win a perfect round |
| 24 | HIGH-GROUND STORM | 15 | In Arcade, as Storm, beat Magneto |
| 25 | BODY SHOP SPECIAL | 10 | As Spiral, land a combo of 10 hits or more |
| 26 | TACHYON BLADE | 10 | In Arcade, as Silver Samurai, beat Wolverine |
| 27 | CARBONADIUM DRAIN | 10 | As Omega Red, win a round by KO at full life |
| 28 | DEMON VANQUISHED | 25 | Win a match against Akuma (any mode with a real fight) |
| 29 | NOTHING STOPS ME | 15 | In Arcade, as Juggernaut, beat Magneto |
| 30 | ASTEROID M ASCENDANT | 15 | In Arcade, as Magneto, beat Magneto |
| 31 | MESSATSU MUTANT | 25 | In Arcade, as Akuma, beat Magneto |
| 32 | SURVIVOR | 10 | Win 3 fights in Survival |
| 33 | MUTANT ENDURANCE | 15 | Win 6 fights in Survival |
| 34 | OMEGA SURVIVOR | 25 | Win 10 fights in Survival |
| 35 | UNTOUCHABLE STREAK | 10 | Win a Survival fight at full life |
| 36 | TEAM LEADER | 10 | Win a Group Battle against the CPU |
| 37 | FULL SQUAD VICTORY | 10 | Win a 5-on-5 Group Battle against the CPU |
| 38 | ONE-MAN ARMY | 15 | In Group Battle against the CPU, win 3 fights in a row with player 1's fighters |
| 39 | FLAWLESS TEAM | 5 | Win a Group Battle against the CPU with teams of 3 or more without losing a fighter |

Totals: 40 achievements, 600 points. "Beat X" means win the match against X. Character-specific ones
require player 1 to be that character; JUG, MAG and AKU as player 1 need HIDDEN CHARACTERS on.

Achievements 0 to 31 are the set of the earlier 32-entry build; 32 to 39 were added with Survival and
Group Battle.

## Display

- **Banner.** An unlock shows ACHIEVEMENT UNLOCKED with the name and points for 210 frames (3.5 s); up to
  8 wait in a queue. ACHIEVEMENT POPUP off hides the banners; unlocks still count. When the save cannot be
  written (no card, card full) the head reads UNLOCKED (NOT SAVED).
- **ACHIEVEMENTS page.** From the title: the unlocked count and points out of the total, eight entries
  per page with their points and state, and the selected entry's description and LOCKED / UNLOCKED, plus
  the memory card status. On PS2 POPS and in the PS1 mode of a PS2 or PS3 the page says NOT AVAILABLE ON
  PS2/PS3.

Everything is drawn as GPU primitives in the game's own OT with the game's `XFONT.DAT` font, so it costs
no extra frame.

## Storage

**Strings.** Names and descriptions are stored compressed in `asm/cota_ach_data.h`: a dictionary of up to
64 common words, referenced by tokens `0x80` and up, with plain characters in between. Points are stored
as one nibble each, in units of 5. The strings live in `CAVE_LOW2` (`0x80018B40..0x800196E0`), resident,
because the banners can appear in any fight.

**State in RAM.** Two 32-bit masks, `ach_lo` (0..31) and `ach_hi` (32..39), plus the counters the
conditions need: KO streak, perfect rounds in the match, Hyper X used in the match, the 150-frame Hyper X
window, credits at the start of the run and whether a continue happened, Survival wins, Group Battle
streak.

**Memory card.** A save of its own, `BASLUS-00044ACH` (title `COTA ACHIEVEMENTS`, 1 block), so no other
save is ever touched. The block at file offset `0x200`:

```
+0x00 u32 'ACHV' (0x56484341)
+0x04 u16 count
+0x06 u16 version
+0x08 u8  bits[8]       unlocked achievements, one bit each
+0x10 u8  opts[6]       EX OPTIONS
+0x16 u8  opts_valid
      ...
      u32 checksum
+0x40      Survival best
```

An unlock marks the save dirty; the card is written one 128-byte sector at a time in the background (on
menus, or during a fight while no CD read is in flight), retried after 60 frames up to three times. A save
written by the 32-achievement build is read and upgraded. Details in
[architecture.md](architecture.md#memory-card-save).
