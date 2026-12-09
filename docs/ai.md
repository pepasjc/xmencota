# The CPU AI

This page explains how the CPU opponent of X-Men: Children of the Atom decides what to do, why the first
Arcade stages feel hard on both the arcade and the PlayStation, and what the patch's ARCADE AI: FAIR
option changes.

Sources: the PlayStation executable (`SLUS_000.44`) and the arcade's 68000 program (CPS2 set `xmcota`),
compared during development. Where a statement comes from that comparison study and was not re-checked
for this page, it says so.

## Contents

- [Same AI as the arcade](#same-ai-as-the-arcade)
- [The AI rank](#the-ai-rank)
- [Rank caps by region, difficulty and stage](#rank-caps-by-region-difficulty-and-stage)
- [Reaction rolls](#reaction-rolls)
- [The random number generator](#the-random-number-generator)
- [Why stage 1 is hard](#why-stage-1-is-hard)
- [ARCADE AI: FAIR](#arcade-ai-fair)

## Same AI as the arcade

The PlayStation code keeps the arcade program's structure: each 68000 register lives in a fixed MIPS
register (`A5` → `$s8 = 0x8003B558`, the game state; `A6` → `$t4`, the current fighter), so the AI
routines can be read side by side.

| Routine | Arcade (68000) | PlayStation |
|---|---|---|
| `rng_next` | `0x001332` | `0x8004ACA8` |
| `diff_init` (start of a run) | `0x07CF66` | `0x80072CF8` |
| `rank_timer` | `0x07CF8E` | `0x80072D40` |
| `rank_calc` | `0x07CFD6` | `0x80072DE0` |
| `win_hp_bonus` | `0x07D05E` | `0x80072ED8` |
| `continue_penalty` | `0x07D0B0` | `0x80072F7C` |
| `ai_roll` (reaction roll) | `0x011440` | `0x80060B48` |
| `ai_delay` (reaction delay) | `0x011460` | `0x80060B90` |
| `ai_rank_cmp` | `0x0101A6` | `0x8005E948` |

The AI data tables were compared entry by entry; the arcade stores 16-bit values big-endian, the
PlayStation little-endian, and the values are the same:

| Table | Arcade | PlayStation | Checked for this page |
|---|---|---|---|
| rank caps by region, difficulty and stage | `0x0C2E54` | `0x800AA970` | yes |
| rank point thresholds (32 × `u16`) | `0x0C2F80` | `0x800AAA9C` | yes |
| rank points per 5 seconds (38 bytes) | `0x0C2FC0` | `0x800AAADC` | yes |
| round-win life bonus (4 × `u16`) | `0x0C2FE6` | `0x800AAB02` | from the study |
| continue penalty (17 × `u16`) | `0x0C2FEE` | `0x800AAB0A` | from the study |
| fighter range widths (13 × `u16`) | `0x100524` | `0x800AAD22` | yes |
| per-character reaction probabilities (18 checks × 13 characters × 32 ranks) | `0x10060E..0x1011DA` | in the fighter files | from the study (234 tables, no difference) |

The study also compared the routines instruction by instruction and found them equivalent; that part was
not repeated for this page. The PlayStation's reaction rolls (`0x80060B48`), random generator
(`0x8004ACA8`) and run set-up (`0x80072CF8`) were re-read for it and behave as described below.

## The AI rank

The difficulty option (1 to 8) does not feed the AI directly. Every AI table is indexed by an AI rank,
0 to 31 (`0x1C5A($s8)`, `0x8003D1B2`), recalculated from the player's performance and clamped by a table.

**Rank points** (`0x1D6` in player 1's fighter structure) accumulate during an Arcade run:

1. **Time.** Every 5 seconds of play, `rank_timer` adds 2 × `inc[idx]`, where `idx` steps every 5 seconds
   (up to 160 s) through the 38-byte table: five 4s, five 5s, five 6s, four 7s, four 8s, then 9s. So +8
   points every 5 s at the start and +18 after about two minutes.
2. **Round wins** (from the study). Winning a round with full life adds 80 points (one rank), with 90% or
   more 50, with 80% or more 40.
3. **Continues** (from the study). Continuing takes points away, more for each consecutive loss, and
   resets the timer.

**Points to rank.** `rank_calc` scans 32 thresholds, `80 × (r + 1) − 1` (79, 159, ..., 2559): every 80
points is one rank.

**Clamp.** `rank = min(rank, cap[region][difficulty][stage])`.

**Start of a run.** `diff_init` clears the run's state, copies the difficulty option (`0x1CB8`) to the
run's difficulty (`0x1C58`), and then, if `rng & 0x7F == 0`, sets the run's difficulty to 0 (the
easiest): one run in 128 is silently played on difficulty 1.

## Rank caps by region, difficulty and stage

The cap table starts with six 16-bit offsets indexed by region / 2, `{0x0C, 0x6C, 0x0C, 0xCC, 0x6C,
0x6C}`, followed by three subtables of 8 difficulties × 12 stages (stages 1 to 8, then the four boss and
final stages). The region code lives at `0xBF2($s8)`:

| Region code | Subtable |
|---:|---|
| 0, 4 | mildest |
| 2, 8, 10 | USA arcade |
| 6 | hardest |

**The USA PlayStation disc runs with region code 4**, so it uses the mildest table, the one the arcade
uses for Japan and Europe. A USA arcade board (region 2) is harder.

Mildest (PlayStation, arcade Japan and Europe):

| Difficulty | St 1 | St 2 | St 3 | St 4 | St 5 | St 6 | St 7 | St 8 | Bosses |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | 0 | 2 | 3 | 5 | 7 | 9 | 11 | 13 | 31 |
| 2 | 1 | 4 | 6 | 8 | 10 | 12 | 14 | 16 | 31 |
| 3 | 1 | 4 | 10 | 12 | 14 | 16 | 18 | 20 | 31 |
| 4 | 1 | 8 | 16 | 18 | 20 | 22 | 24 | 26 | 31 |
| 5 | 2 | 12 | 24 | 28 | 30 | 31 | 31 | 31 | 31 |
| 6 | 3 | 18 | 26 | 30 | 31 | 31 | 31 | 31 | 31 |
| 7 | 4 | 22 | 31 | 31 | 31 | 31 | 31 | 31 | 31 |
| 8 | 6 | 9 | 31 | 31 | 31 | 31 | 31 | 31 | 31 |

Difficulty 8, stage 2 is 9 in both the arcade and the PlayStation, where the pattern suggests 29: likely
a typo in Capcom's data, carried over unchanged.

The USA arcade subtable is the mildest one shifted by two difficulty levels (its difficulty 1 is the
mildest's 3, its 4 is the mildest's 6, and its 8 starts at 12), and the hardest subtable by three (its
difficulty 1 is the mildest's 4; its 8 starts at 16 and is 31 from stage 2 on).

## Reaction rolls

Every reactive decision of the AI calls `ai_roll`:

```c
uint8_t prob = char_prob_table[check][ai_rank];   /* 0..31, out of 32 */
uint8_t roll = rng_next() & 0x1F;                 /* 0..31 */
/* the reaction happens when prob > roll: a prob / 32 chance */
```

On the PlayStation the routine loads the probability byte for the current rank and subtracts the roll;
the callers branch on the sign. According to the study, `ai_delay` adds a signed random byte and a signed per-rank byte, clamped
at 0, to decide how many frames the AI waits.

The study lists 18 reactive checks. Their probabilities for Wolverine, by rank (from the study):

| Check | Rank 0 | Rank 1 | Rank 8 | Rank 16 | Rank 31 |
|---:|---:|---:|---:|---:|---:|
| 0 neutral timer | 8 | 9 | 16 | 18 | 21 |
| 1 | 4 | 5 | 13 | 21 | 31 |
| 2 | 16 | 16 | 22 | 25 | 25 |
| 3 | 4 | 4 | 16 | 16 | 16 |
| 4 | 4 | 4 | 22 | 31 | 31 |
| 5 | 4 | 4 | 16 | 16 | 16 |
| 6 | 4 | 4 | 22 | 31 | 31 |
| 7 | 4 | 4 | 16 | 28 | 31 |
| 8 | 31 | 31 | 31 | 31 | 31 |
| 9 | 31 | 31 | 31 | 31 | 31 |
| 10 | 1 | 2 | 7 | 10 | 16 |
| 11 | 16 | 16 | 18 | 21 | 26 |
| 12 | 16 | 16 | 18 | 21 | 26 |
| 13 | 11 | 14 | 26 | 31 | 31 |
| 14 script roll A | 16 | 18 | 24 | 24 | 24 |
| 15 script roll B | 8 | 9 | 16 | 16 | 16 |
| 16 script roll C | 8 | 9 | 16 | 24 | 31 |
| 17 base | 11 | 12 | 16 | 24 | 31 |

All values out of 32. According to the study, these rolls are made every frame the situation that
triggers them lasts (for example while the player attacks in range), not once per situation.

## The random number generator

`rng_next` (`0x8004ACA8`): the seed (`0xB9C($s8)`, set to 1 if zero) is multiplied by 176 and divided by
32,749; the routine returns the quotient in the high half and the remainder in the low half, and the
remainder (`seed × 176 mod 32749`) is the next seed. The AI uses the low bits of the result.

## Why stage 1 is hard

- Capcom's own probabilities are already high at rank 0 and 1: on stage 1, some checks fire 16, 18 or
  31 times out of 32.
- On the default difficulty (4) the cap goes from 1 on stage 1 to 8 on stage 2 and 16 on stage 3. By
  stage 3 several checks are at 31 out of 32, the same as against the bosses.

So the stock PlayStation AI is not a port bug: it is the arcade's, on the arcade's mildest table.

## ARCADE AI: FAIR

The EX option ARCADE AI has two values. ARCADE runs the AI exactly as above. FAIR (the default) softens
the early stages through three hooks, controlled by the flag byte `0x80019FF0` (1 = FAIR, saved on the
memory card). They act only when:

- the game mode is Arcade (`0x1F46($s8) == 2`; Survival and Group Battle vs CPU run on the Arcade flow),
- the run's difficulty is 1 to 6 (`0x1C58($s8) < 6`). Difficulties 7 and 8 stay stock.

| Stage | Reaction probability | Rank cap | Extra action delay |
|---|---|---|---:|
| 1 | × 1/4 (`p >> 2`) | 0 | 18 frames |
| 2 | × 3/8 (`(p >> 2) + (p >> 3)`) | × 1/2 | 12 |
| 3 | × 1/2 | × 1/2 | 8 |
| 4 | × 1/2 | × 1/2 | 5 |
| 5 | × 3/4 (`p - (p >> 2)`) | × 3/4 | 3 |
| 6 | × 3/4 | × 3/4 | 0 |
| 7 | × 7/8 (`p - (p >> 3)`) | × 3/4 | 0 |
| 8 and bosses | × 7/8 | stock | 0 |

- `fair_ai_roll` (`tools/cota_fair_ai.S`, `j` at `0x80060B68`): scales the probability byte loaded for
  the current rank before the roll, then returns to `0x80060B70`.
- `cota_fair_ai_cap` (`asm/cota_port.c`, at `0x80072EA8` in `rank_calc`): lowers the cap read from the
  table.
- `cota_fair_ai_delay` (`asm/cota_port.c`, at `0x80060C0C`): adds frames to the delay the AI stores at
  `+0x250` of its fighter.

The bosses and the late stages keep the arcade's full rank cap; only their reaction rolls are slightly
softened. With ARCADE, or on difficulties 7 and 8, each hook takes its first branch back to the stock
code and the AI is Capcom's, unchanged.
