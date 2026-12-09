# The patch, feature by feature

This page follows each feature of the Restored patch from the build to what runs on the console. How the
code is hooked in and where it lives is in [architecture.md](architecture.md); the stock engine it
changes is in [engine.md](engine.md). Measured speed is in [performance.md](performance.md), the
achievements in [achievements.md](achievements.md), the CPU AI in [ai.md](ai.md), and how all of it is
tested in [testing.md](testing.md).

The C and assembly sources cited are in this repository. Python tools (`tools/*.py`) are named so the
build steps can be followed; they are not part of this repository.

## Contents

- [Restored frames](#restored-frames)
- [ARCADE FRAMES OFF](#arcade-frames-off)
- [Sentinel](#sentinel)
- [The DSM1 codec](#the-dsm1-codec)
- [Tile cache and uploads](#tile-cache-and-uploads)
- [60 FPS](#60-fps)
- [Chase the DMA](#chase-the-dma)
- [Loading](#loading)
- [Upgraded voices](#upgraded-voices)
- [The arcade opening](#the-arcade-opening)
- [Title screen](#title-screen)
- [Hidden characters](#hidden-characters)
- [EX OPTIONS](#ex-options)
- [Achievements and the memory card](#achievements-and-the-memory-card)
- [Survival](#survival)
- [Group Battle](#group-battle)
- [ARCADE AI](#arcade-ai)
- [8 MB mode](#8-mb-mode)
- [Boot card](#boot-card)
- [PS2 and PS3](#ps2-and-ps3)
- [The black-screen race](#the-black-screen-race)
- [Bugs worth knowing](#bugs-worth-knowing)

## Restored frames

Probe kept two fighters in 2 MB by cutting frames from every animation: 4,423 arcade frames of the 12
regular fighters have no PlayStation counterpart. The patch puts back as many as each RAM slot can hold.

### Matching the animations

`tools/restore_all.py` pairs every PlayStation frame with the arcade frame it stands for:

1. **The trees.** Both games keep two-level animation trees: categories, each a list of sequences of
   frames. The PlayStation's are reached through `0x800A8EA0[ch]`, the arcade's through `0x0C14EA[ch]`.
   For each character the category counts must match; arcade pointers are 24-bit (the top byte holds
   flags and is masked off).
2. **The arcade's tile bank.** Each character's sprite lists point into one 64K-tile bank of the graphics
   ROMs; the bank is chosen by a vote over `0x00000`, `0x10000`, `0x20000` and `0x30000`.
3. **The frame table.** The PlayStation file's own frame table (6-byte entries whose descriptor pointers
   fall inside the file's descriptor area) is found by scanning.
4. **Sequences.** Inside a sequence, the PlayStation frames are matched to arcade frames by their tiles,
   keeping order: the longest monotonic chain of matches is kept, and the arcade frames between two
   matched ones are the cut frames of that gap.

### Choosing what goes back

Every cut frame gets a tier:

| Tier | Animations | Rule |
|---:|---|---|
| 1 | idle, crouch, walks | must all fit; the build fails otherwise |
| 2 | jumps, guard, normal attacks | |
| 3 | specials, Hyper X moves | |
| 4 | throws, hit reactions, the rest | |

Frames are added tier by tier until the slot is full. Each restored frame costs its descriptor and the
tiles not already in the bank.

| Slot | Address | Limit for the restored file |
|---|---|---:|
| player 1 | `0x800E0600` | 560 KB (`0x8C000`), 2 KB below player 2's slot |
| player 2 | `0x8016CE00` | 504 KB (`0x7E000`), up to `0x801EAE00` (`B\DEMO.BIN`); a fighter whose stock file is already longer keeps its stock size |

The restored player 1 files are about 571 KB (Colossus goes from 487,108 to 571,584 bytes), player 2
files about 514 KB.

### Rebuilding the file

The fighter file is then rebuilt:

- **One tile bank** with every tile the kept and restored frames use, from the arcade graphics, without
  duplicates, plus the PlayStation-only tiles (portraits, projectiles, Metamorphosis).
- **Compact descriptors** for the restored frames, written into the old descriptor area first.
- **The frame tables** point each restored frame where the arcade's animation has it.
- **The tail stays put.** The hitbox and script data after the bank (`0x800A8FC0[ch]` gives where it
  starts) keeps its address, because the executable points into it; new data goes around it.
- **Bank tables.** The executable's per-character bank tables (`0x800B63E4`, `0x800B644C`, `0x800B64B4`,
  `0x800B64E8`) get the new bank and descriptor addresses.

### Result

Cut = arcade frames the 1998 port dropped. Restored = put back for player 1 / player 2. Tier 1 = frames of
tier 1 among the restored ones. Fast rows = share of tiles stored in the row-delta mode (below).

| Fighter | Cut | P1 | P2 | Stock tiles | P1 tiles | P2 tiles | Tier 1 | Fast rows P1 / P2 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Wolverine | 431 | 159 | 117 | 7,999 | 11,624 | 10,395 | 25 | 29.2% / 23.8% |
| Psylocke | 268 | 268 | 209 | 7,897 | 11,629 | 10,760 | 3 | 34.8% / 24.3% |
| Colossus | 420 | 204 | 164 | 6,254 | 10,846 | 9,713 | 24 | 18.3% / 14.3% |
| Cyclops | 399 | 311 | 195 | 7,254 | 10,936 | 9,904 | 11 | 23.5% / 16.0% |
| Storm | 455 | 215 | 126 | 8,146 | 11,330 | 10,293 | 34 | 31.0% / 18.5% |
| Iceman | 407 | 292 | 134 | 7,356 | 10,284 | 8,958 | 16 | 29.4% / 28.6% |
| Spiral | 347 | 211 | 129 | 6,897 | 10,468 | 9,369 | 17 | 18.6% / 16.0% |
| Silver Samurai | 360 | 131 | 78 | 6,645 | 9,879 | 8,814 | 32 | 23.9% / 21.1% |
| Omega Red | 413 | 227 | 129 | 7,803 | 11,302 | 10,408 | 5 | 28.6% / 17.9% |
| Juggernaut | 333 | 105 | 84 | 7,738 | 13,260 | 11,854 | 29 | 17.1% / 14.7% |
| Magneto | 553 | 241 | 162 | 8,350 | 11,436 | 10,374 | 21 | 25.2% / 15.2% |
| Akuma | 37 | 37 | 37 | 4,216 | 4,216 | 4,216 | 0 | 97.8% / 97.8% |
| **Total** | **4,423** | **2,401** | **1,564** | **86,555** | **127,210** | | | |

Akuma's file is small (339,500 bytes stock), so all his cut frames go back in both slots. Player 2 gets
fewer frames because its slot is 56 KB smaller.

## ARCADE FRAMES OFF

With the EX option off, each fighter plays its 1998 frames from the restored file. The stock frame table
of each fighter is rebuilt in RAM from a compact remap stored in `.fdx` (`0x800164E0..0x80018950`), by
`apply_stock_frames_slot` (`asm/cota_port.c`) right after the fighter loads (`cota_on_char_load`). The
player 1 and player 2 files of a fighter have different layouts, so each slot has its own remap.

```
header[13]   u16 ent_off, u16 n_rec, u16 ftbl_base, u8 seg_idx, u8 n_seg
segment      u16 rel_start, s16 drift
record       u8 b, u16 rel
             b & 0x7F == 0x7F: skip 127 frame-table entries
             otherwise: advance (b & 0x7F) 6-byte entries, write slot base + rel there (unaligned);
             bit 7 set: the record applies to player 2 as well
```

Segments carry the offset by which player 2's layout drifts from player 1's, so most records are shared.

## Sentinel

Sentinel keeps the port's frames, but his tiles are re-encoded: `tools/restore_sentinel.py` writes his 9,901 tiles in DSM1 inside the original file's 574,888
bytes. The 40,916-byte AI and data tail at `0x825D4` is kept byte for byte; his bank address is stored at
`0x80105EA4`; his 1,208 chunk opacity masks are compacted into 2,114 bytes after his 1,437-entry part
table. In the tile hash table his tiles use the key `0x8000 | id`.

## The DSM1 codec

Fighter tiles are stored in DSM1 (`tools/cota_codec.py`, decoder `tools/cota_dsm.S`), decoded one 16x16
tile at a time straight into the PlayStation's 4bpp nibble order, 128 bytes per tile. The decoder was
first written for the pepasoft X-Men vs. Street Fighter patch and adapted to this game's fixed 16x16
tiles.

```
+0x00  u32  base tile id         (little-endian, as stock)
+0x04  u32  tile count           (big-endian, as stock)
+0x08  u32  'DSM1' (0x314D5344)
+0x0C  u32  idx_off              offset from +0x08 to the index
       ...  model: 48 code tables, each with a 64-entry fast lookup
idx:   ceil(count / 8) records of { u32 stream offset, u8 len[8] }
       ...  tile streams, then 4 zero bytes
```

`len[i]` says how tile `i` of the group is stored:

| `len` | Mode |
|---|---|
| `0x01..0x7F` | entropy-coded stream of that many bytes |
| `0x80` | raw: 128 bytes |
| `0x81..0xFF` | row delta ("fast rows"): a `u16` mask of changed rows, then for each changed row a byte mask and the literal bytes (a row not in the mask is zero) |

The entropy model is contextual: each byte is coded with one of 48 tables picked from the high nibble of
the previous byte and the byte above it in the previous row (8 bytes back). A table has a 64-entry fast
lookup (at `model + 4172 + (table << 7)`) and sub-tables for longer codes. A code is a literal, an escaped
raw byte, a run of the previous byte, or a run copied from the row above. The decoder keeps its row ring
in the scratchpad (`0x1F800100`).

Row-delta tiles decode several times faster than entropy-coded ones but are larger. Once the restored
frames fit, the leftover bytes of the slot are spent converting tiles to row delta, the most used first
(by tier weight 90 / 55 / 30 / 3).

A bank with another magic falls through to the port's own decoder (`0x8002726C`), which still decodes
the common banks `CMN0` and `CMN1`. A denser codec, DSX (`'DSH1'`, `tools/cota_dsx.S`), was used during
development for fighters that did not fit in DSM1; in 1.0 every bank is DSM1, the build fails instead of
falling back, and the DSX decoder's space holds other code (only a `jr ra` stub is left).

## Tile cache and uploads

- **Hash table** (`tools/cota_ht.S`): 2,048 buckets of `u32` (`slot << 16 | tile id`, empty =
  `0xFFFFFFFF`) at `0x80014360..0x80016360`, hash `(id ^ (id >> 9)) & 0x7FF`, linear probing,
  backward-shift deletion, at most 768 live tiles (37.5% load). The reverse table at `0x80013D3C`
  (768 `u16`) stays. Lookups are also inlined into the sprite list loops (`tools/cota_sprlist.S`).
- **Slot wrap.** The `divu` by 768 (36 cycles) at `0x80026F64` and `0x8002719C` becomes a compare,
  subtract and mask.
- **Upload.** `pio_upload_tile` (at `0x800B9884`) sends a tile with GP0 `0xA0` and 32 data words from the
  CPU, interrupts masked, polling only GPUSTAT bit 26, instead of `LoadImage`'s queued DMA.
- **Staging.** With CPU/GPU overlap on, tiles decoded while the GPU still draws are staged (up to 120 per
  frame, in Sentinel's old buffer at `0x8001C360`, descriptors at `0x8001FF60..0x80020320`) and sent once
  the GPU is done (`tools/cota_overlap.S`).
- **Descriptor fix.** The three `lb` size loads (`0x800263BC`, `0x80026534`, `0x8002654C`) become `lbu`:
  some restored arcade frames have parts more than 8 tiles tall.

## 60 FPS

The 1998 disc runs Silver Samurai vs Sentinel at about 27.5 FPS and Wolverine vs Storm at 37
([performance.md](performance.md)). The restored build reaches 57.8 and 59.5 on 2 MB. It got there in
two steps: first the codec and drawing changes below, after which most fights ran near 60 but Sentinel
fights still ran at about 41; then, on 2 MB, the deferred uploads and the chase. The profile of that
second step, heavy Sentinel scene, ms per logic frame:

| | 2 MB before | 2 MB after | 8 MB |
|---|---:|---:|---:|
| sprites (decode + VRAM and palette uploads) | 11.68 | 2.76 | 2.02 |
| OT build | 7.63 | 10.99 (overlaps the GPU) | 8.00 |
| waiting for the GPU | 8.34 | 0.32 | 0.44 |
| menus, banners + VSync | 3.33 | 2.35 | 5.68 |
| DSM1 decode (part of sprites) | 1.06 | 0.82 | 0.15 |
| whole frame | 24.08 | 17.31 | 16.96 |

- **Decode.** DSM1 decodes one tile instead of a chunk, already in the PlayStation's pixel order.
- **Palettes.** `fast_palconv` (`tools/cota_speed.S`) compares the 128 live palettes with a 4 KB shadow
  copy at `0x8001A000` and converts only the changed ones; `fast_palup` uploads only the dirty blocks of
  32 palettes.
- **Primitives.** The sprite and background emitters (`tools/cota_ot_turbo.S`, `tools/cota_ot_fast.S`)
  keep their state in registers, write `SPRT_8`, `SPRT_16` or `POLY_FT4` (for flipped tiles) inline and
  skip the port's per-tile calls. They are written over the stock emitters in place.
- **CPU/GPU overlap.** The `DrawSync` before the sprite decode (`0x800203D0`) goes; the one in the render
  routine is deferred (`0x800B49B0`) until after the sprite list and decode, which run while the GPU still
  draws the previous frame; the VBlank flip happens only when DMA2 and the GPU are idle (`0x800B99FC`).
  The sprite scratch buffers move to the unused top of the OT buffer so the decode does not touch what the
  GPU reads.
- **OT.** On 8 MB the OT is double-buffered; on 2 MB the next OT chases the DMA (below).

## Chase the DMA

2 MB has no room for a second OT, so `tools/cota_ot_chase.S` builds the next frame's OT in the same
buffer while DMA2 still sends the current one. It works because every emitter appends at the primitive
pointer, so a frame's OT is a list in strictly increasing addresses (no back-link in 1,104 checked
frames): everything below DMA2's current address has already been sent.

For each of the frame's 11 OT builder calls (`0x800B47B0`, `0x800B47D0`, `0x800B47F0`, `0x800B4810`):

1. **Predict.** Wait until DMA2 has passed the number of bytes this call wrote last frame plus 1 KB, or
   until DMA2 is idle.
2. **Limit.** Set the OT limit (scratchpad `0x1F800160`) to DMA2's address minus 128 bytes. Every emitter
   refuses a primitive past it.
3. **Save.** Save the OT state (primitive pointer, previous tail and its tag, the OT-not-empty flag, the
   texture page index and word): 80 bytes.
4. **Build**, then check: if the call ended within 64 bytes of the limit, it may have refused a
   primitive. Wait for DMA2 to go idle, restore the saved state and run the call again with the whole
   buffer. Emitters are pure functions of the game state, so the redo writes the same primitives. This
   happens 7 to 41 times in 1,500 frames.

`chase_final` (`0x800B4A3C`) waits for DMA2 to go idle before the HUD, the menus and the flush. The chase
is on only for 2 MB battle frames (scratchpad `0x1F800168` = 2). Its pictures are pixel-identical to the
single-buffer order at every checkpoint of the test scenes. It took the Sentinel scene from 41.5 to 58.0
FPS.

## Loading

- **One directory search per file.** The loader's `CdSearchFile` (`0x800B7A98`) is pointed at
  `CdReadFile`'s own `CdlFILE` (`0x800CCFC0`), and its `CdReadFile(path)` (`0x800B7AC4`) becomes
  `CdReadFile(NULL)`, which reads that file without searching again ([architecture.md](architecture.md#patched-sites)).
  The loader's `VSync(3)` and `VSync(0)` waits are kept.
- **Sound banks by DMA.** `spu_write_fast` (`tools/cota_spu_dma.S`) replaces the `jal SpuWrite` at
  `0x800B92C4`. The 64-byte-aligned body of each bank goes by DMA4, driven directly (DPCR, transfer
  address, SPUCNT DMA write, `MADR`, `BCR` in blocks of 16 words, `CHCR = 0x01000201`, wait for idle,
  libspu's delay so the SPU drains its FIFO). The tail under 64 bytes goes by the stock I/O path, because
  DMA moves whole blocks and would overwrite the start of the next bank. libspu's own DMA path cannot be
  used from this I/O-mode game: its end-of-DMA bookkeeping lives in an interrupt handler the game never
  installs. A bank now takes about one frame, against 54 to 101 by I/O.
- **8 MB.** The cache and preload archive ([8 MB mode](#8-mb-mode)).

Wolverine vs Storm, picked to fight, 2 MB: 985 frames on the 1998 disc, 1,071 with the restored files and
the stock loader, 904 with these changes. Title to select screen: 452, 511, 437.

## Upgraded voices

`tools/upgrade_audio.py` replaces PlayStation voices and effects with the arcade's QSound samples:

1. **Match.** For each PlayStation sample, the arcade sample is found by normalised cross-correlation of
   the loudest 2,048-sample window (minimum 0.60), after calibrating the arcade's sample keys to rates.
   The matches are recorded decisions.
2. **Resample** to at most 22,050 Hz (the PlayStation samples are 11,025 Hz).
3. **Encode** to SPU ADPCM with a beam search.
4. **Fit.** Banks are capped so `MISC.AVF`, a stage bank and two fighter banks always fit together in
   sound RAM: fighter banks 120 KB, `SEL.AVF` 144 KB, `MISC.AVF` 250 KB.

94 of 276 samples are replaced:

| Bank | Upgraded / samples | Bank | Upgraded / samples |
|---|---:|---|---:|
| `WOL` | 9 / 14 | `RED` | 6 / 12 |
| `PSY` | 8 / 16 | `SEN` | 0 / 24 |
| `COL` | 13 / 15 | `JUG` | 7 / 10 |
| `CYC` | 7 / 13 | `MAG` | 0 / 26 |
| `STO` | 7 / 20 | `SEL` | 8 / 12 |
| `ICE` | 8 / 13 | `MISC` | 2 / 75 |
| `SPR` | 11 / 11 | | |
| `SIL` | 8 / 15 | | |

Banks grow accordingly (Colossus 92,368 → 120,960 bytes, `SEL.AVF` 64,344 → 94,408).

## The arcade opening

The 1998 opening is an MDEC movie. The patch replaces it with the arcade's attract opening, rendered
natively frame by frame by the PlayStation GPU from the arcade's own graphics, with the original CD-XA
music.

**What is stored.** The build ships only the structure of each arcade frame, recorded once from an
emulator: tilemap cells, scroll values, sprite lists, layer order, and for each palette row the offsets
of its colours in the program ROM. `tools/cps2_scene.py` draws them with the user's graphics ROMs and
program ROM colours. The result is `OPENING.PAK` (magic `OPNK`, 399,732 bytes), stored in the sectors of
`DEMO2.STR` (an attract movie the restored image never plays), and a tile stream carried in `DEMO1.STR`'s
video sectors (7 of every 8; the music sectors are untouched).

**Playback.** `XMOVIE_N.EXE`'s call at `0x800F146C` goes to `cota_opening_main` (`asm/cota_opening.c`,
linked at `0x80116000` in the movie program's BSS):

1. load the pack to `0x80140000` (up to `0x801EAE00`),
2. upload the first tiles and start `DEMO1.STR`'s music,
3. receive the rest of the tiles and draw data from the stream sectors through libcd's ready callback
   while the music plays (a stream sector is `u16 'OS'`, `u16 sequence`, 2,044 bytes of data; 150
   sectors a second), planned by the build so every chunk is complete 12 frames before the frame that
   needs it, and a ring buffer area is reused only 6 frames after its last use,
4. draw one arcade frame per VBlank: the CPS2 palette rows as CLUTs (VRAM y = 480), the three scroll
   layers from tilemaps (`0x8011E000`), the objects as sprite runs, with VRAM texture pages alternated
   between blocks.

1,227 frames, about 20.5 seconds at 59.83 Hz, in 17 scenes (8 fight and clip tracks, 2 splashes, 2
parallax scenes, 3 clashes, the X emblem, the finale). The arcade holds some frames longer (at frames 203,
528 and 1,189); the player reproduces them. Against a recording of the arcade, 1,016 of 1,228 frames are
pixel-exact and the rest close ([testing.md](testing.md)). START, X or O stops the music and returns to
the game. The CPS2 program ROM is never decrypted: the palette colours are plain data.

## Title screen

`B\INIT.BIN` is patched in RAM when it loads ([architecture.md](architecture.md#overlays-patched-at-load-time)):

- a seven-entry menu (ARCADE MODE, VERSUS MODE, SURVIVAL MODE, GROUP BATTLE, ACHIEVEMENTS, EX OPTIONS,
  OPTIONS) drawn
  as OT primitives in the game's `XFONT.DAT` font, with the pad handled by `cota_title_pad_hook`;
- the X-MEN logo moved up 9 pixels to make room;
- a CHILDREN OF THE ATOM subtitle drawn by the build and the MARVEL COMICS badge taken from the disc's
  `VIDEO\MARVEL.TIM` (title art at `0x800EA620`);
- `8MB RAM` shown when the expansion is found;
- 15 seconds idle (900 frames) before the attract demo.

While the title is live, `port_tick` moves the loader's `NOW LOADING` text below the menu (y = `0xE2`),
because a load started from the title keeps the title's last frame on screen. The Acclaim, Probe and
legal screens and the cold-boot intro demo are skipped; the Capcom logo stays.

## Hidden characters

Juggernaut, Magneto and Akuma get a third row on the select screen (HIDDEN CHARACTERS on, the default).
`cota_sel_nav_hook` (at `0x801BB9C4` in `B\SEL.BIN`) handles three-row navigation; the cursor positions of
the new slots are written at `0x801BC26A`. Their portraits are built from the disc
(`tools/cota_portraits.py`) and stored in `B\SEL.BIN` at `0x801C0F50`: Juggernaut and Magneto from
`D\FA.DAT` and `D\FB.DAT` with the executable's palettes, Akuma from bust tiles 84..119 of `P1\YAB.BIN`
(28x28 face and 64x48 bust). With the option off, a cursor that lands on a hidden slot is moved back.

## EX OPTIONS

`common/ex_ach/ex_ach.c` draws the EX OPTIONS page from the title:

| Option | Default | Effect |
|---|---|---|
| ARCADE FRAMES | ON | OFF plays the 1998 frames ([above](#arcade-frames-off)) |
| HIDDEN CHARACTERS | ON | third select row |
| ARCADE AI | FAIR | FAIR or ARCADE ([below](#arcade-ai)) |
| INFINITE X-POWER | OFF | holds both X-Power gauges at 142 in battle; disables achievements; never saved |
| ACHIEVEMENT POPUP | ON | unlock banners |
| FPS METER | OFF | logic frames per 60 VBlanks, top of screen |
| EXIT | | |

Options are saved on the memory card with the achievements.

## Achievements and the memory card

40 achievements, 600 points; the list and exact conditions are in [achievements.md](achievements.md).

- **Checks.** `port_tick` and `modes_tick` test the conditions every frame from the game state, player 1
  side only, in ARCADE or VERSUS (and the modes built on Arcade). They are off in the attract demo, while
  INFINITE X-POWER is on, and on PS2 / PS3.
- **Strings.** Names and descriptions are compressed with a dictionary of up to 64 entries (tokens
  `0x80` and up) in `asm/cota_ach_data.h`; points are stored as nibbles in units of 5.
- **Banners.** An unlock shows a banner for 210 frames; up to 8 wait in a queue. Without a card the head
  reads UNLOCKED (NOT SAVED).
- **Memory card.** A separate one-block save, `BASLUS-00044ACH` ([architecture.md](architecture.md#memory-card-save)),
  written one 128-byte sector at a time in the background.

## Survival

SURVIVAL on the title starts the Arcade flow with a mode request (`asm/cota_modes.c`):

- Each fight is one round (rounds per match forced to 1).
- After a win: wins + 1, best saved; player 1's life is refilled by 32 + remaining timer / 4 (up to 143;
  none if already full); the next opponent starts full.
- Opponents: after 9 wins Juggernaut, after 10 Magneto, after 11 Akuma; otherwise random from the 10
  regular fighters (all 13 after 12 wins), no repeat until the pool is used. The random generator is a
  xorshift seeded from the VBlank counter.
- HUD: `SURVIVAL W: n BEST: n`. Screens: STAGE CLEAR / NEXT, and SURVIVAL OVER with RETRY or TITLE and
  who scored the KO.
- Hooks: round-start life (`0x800487C8`) and end of match (`0x8004ED6C`).

## Group Battle

GROUP BATTLE on the title opens a setup screen (in `.init_ovl`): 1P VS CPU or 1P VS 2P, team sizes 1 to 5
(default 3), AUTO or MANUAL picks. MANUAL opens a draft (X picks, O undoes, START fills the rest, TRIANGLE
goes back) from a pool of 10, or 13 with hidden characters on.

Matches are launched directly, skipping the select screen (the select overlay's entry at `0x800E16B8`
returns at once). The winner carries over with +36 life; the loser's next fighter comes in; a draw
advances both teams. HUD boxes show both teams. The result and victory screens (in `CAVE_LOW2`) offer
REMATCH or TITLE.

## ARCADE AI

The stock AI on the USA disc is already the arcade's mildest table, yet its first stages are hard: even
at rank 0 or 1 some checks fire 16, 18 or 31 times out of 32 on stage 1 ([ai.md](ai.md)). ARCADE AI FAIR (the default) eases
the early Arcade stages and leaves the late ones alone. It applies in Arcade mode (and Survival and
Group vs CPU, which run on the Arcade flow) on difficulties 1 to 6; on difficulties 7 and 8 and with
ARCADE AI: ARCADE the AI is Capcom's, unchanged. The flag is `0x80019FF0`.

| Stage | Reaction probability | Rank cap | Extra delay |
|---|---:|---|---:|
| 1 | 25% | 0 | +18 frames |
| 2 | 37.5% | half | +12 |
| 3 | 50% | half | +8 |
| 4 | 50% | half | +5 |
| 5 | 75% | stock − ¼ | +3 |
| 6 | 75% | stock − ¼ | 0 |
| 7 | 87.5% | stock − ¼ | 0 |
| 8+ and bosses | 87.5% | stock | 0 |

- **Probability**: `fair_ai_roll` (`tools/cota_fair_ai.S`, at `0x80060B68`) scales the character's
  probability (out of 32) before the roll.
- **Rank cap**: `cota_fair_ai_cap` (at `0x80072EA8`) lowers the cap from the arcade table.
- **Delay**: `cota_fair_ai_delay` (at `0x80060C0C`) adds frames to the AI's action delay.

## 8 MB mode

On a console or emulator with 8 MB of RAM, the patch uses the extra 6 MB
([architecture.md](architecture.md#8-mb-memory-layout) has the layout):

- **Preload.** At boot every menu, screen, stage and shared sound bank (93 files) is read from one LZ4
  archive into RAM, with a progress bar; holding SELECT skips it. The boot takes longer (46 s to the title
  instead of 36 s) and later loads of those files come from RAM.
- **Fighter cache.** Fighters and their sound banks stay in RAM between fights, least recently used out
  first; the fighters of the current match are pinned.
- **RAW128 pools.** A tile decoded once is kept uncompressed (2,560 per player), so most frames decode
  nothing; the pools survive rematches.
- **Double-buffered OT** (`OT_B`).
- **No NOW LOADING** splash: loads are short.

The probe never writes above 2 MB on a 2 MB console, so one image serves both.

## Boot cards

`tools/cota_bootcards.py` appends two cards to `SLUS_000.44`, after the end of the executable at
`0x800E0800`: two 320x240 15-bit pictures (153,600 bytes each), then two small stubs from pepa's
`bootsplash` (entry `0x8012B800`, end `0x8012BD18`).

1. **The pepasoft logo**: 156 frames (2.6 s); START or X skips it after 30.
2. **The X-Men card**: six slanted portrait panels (Wolverine, Cyclops, Storm on blue; Omega Red,
   Juggernaut, Magneto on crimson), the title, RESTORED, the free fan-patch notice, `www.pepasoft.com` and
   `youtube.com/@pepasjc`. 270 frames (4.5 s); START or X skips it after 60. The portraits are decoded
   at build time from the user's own disc (`D\F0/F3/F4/F8/FA/FB.DAT`, the stock palettes in
   `SLUS_000.44`). The text and panel outlines are rendered once into `tools/cota_bootcard2_layer.zlib`
   (our own text only, no game pixels), so the build needs no fonts and the browser page makes the same
   card.

The second stub clears both cards' code and pictures back to zero and jumps to the game's entry
`0x800B9C4C`. The cards add 301 frames (5.0 s) to a hands-off boot.

## PS2 and PS3

On PS2 POPS (POPStarter / OPL), on a PS2 playing the disc in its PS1 mode and on a PS3, the patch keeps
the restored frames, codecs, modes, voices, menus and FAIR AI, and gates the parts these hosts handle
badly (CPU/GPU overlap, CPU tile uploads, memory card, achievements, native opening) back to the stock
code ([architecture.md](architecture.md#ps2-and-ps3)). The original opening movie plays instead.

One check decides it, `cota_safe_host` (`tools/cota_host.S`): COP0 PRid `0x200` is PS2 POPS, and a BIOS
date word at `0xBFC00100` of 2001 or later is a PS2 or PS3 PS1-mode ROM (every PS1 BIOS is dated 2000 or
earlier; the PS3's is `0x20030623`; POPS itself reports a 1995 date, which is why both tests are needed).
RC3 checked the PRid only, so a PS3 (webMAN, PSX ISO) took the PS1 paths; RC4 added the date test. (The
black screen the PS3 showed with both turned out to be the race below.) A PSP or PS Vita (Adrenaline, a
PS1 EBOOT) matches neither test and runs the full PS1 profile: achievements, saves and the restored
opening all work there.

## The black-screen race

Up to RC4, PS2 POPS needed a `CHEATS.TXT` with `$SAFEMODE` and `$COMPATIBILITY_0x04`: without it the title
menu was black and the picture blinked. A PS3 showed the same. The cause turned out to be in the 1998 port's
own frame end, not in the patch ([engine.md](engine.md#the-frame-end-race)): `DrawOTag` on the list head
followed at once by `ClearOTag` of that head. When the GPU is still busy, libgpu queues the `DrawOTag` and
keeps only the pointer, and by the time the DMA reads the head it has been cleared, so the whole frame is
dropped.

How it was found:

- **What `$COMPATIBILITY_0x04` does.** A disassembly of POPStarter's `POPS.ELF` showed that the option
  turns one instruction at `0x21AF70`, `addiu v0, zero, 100`, into 0. That value scales the emulated GPU's
  fill-time factors (the polygon cost at GPU state `+0x22F4` and the sprite / rectangle fill cost at
  `+0x22F0`). Without it POPS charges realistic, or slower, GPU time, so DMA channel 2 is often still busy at
  the frame end (the VBlank flip clears the whole screen as it sets the next draw environment).
- **Why the 1998 disc works on POPS.** POPStarter has a built-in per-disc table, keyed on the disc's ISO
  volume descriptor (volume space size and PVD creation date), that applies `$COMPATIBILITY_0x04` to the
  stock disc by itself. The restored disc is larger and does not match it. A copy of the stock disc with one
  digit of its PVD date changed no longer matches the table either, and shows the same black screen: the
  race is in the original game.
- **Reproduced in an emulator.** Emulators draw fast, so the race never shows there. The scenario test
  `tests/test_scenario_ot_race.py` puts a "burner" in front of `DrawOTag` (in dead libgpu code at
  `0x800BA354`) that prepends two full-VRAM VRAM-to-VRAM copies (GP0 `0x80`, source = destination, nothing changes on screen) to every list. The GPU
  then reaches the head word late, as on POPS, and Beetle PSX and SwanStation show the black title, select
  screen and fight. The stock disc goes black on the same burner too.

The fix, `ot_draw_copy` (`tools/cota_ot_copy.S`, 6 instructions and a copy word in libgpu's `SetDrawMode` at
`0x800BA19C`, which nothing calls), copies the head word into its own word `ot_head_copy` (`0x800BA1B4`) and
calls `DrawOTag` on the copy. Nothing clears that word, and the next frame end rewrites it only after its
`DrawSync`, so a deferred `DrawOTag` still finds the frame's list. The three frame-end `jal DrawOTag` go
through it: `ovl_flush_ot` (`0x80019E54`, `tools/cota_speed.S`) and the stock frame ends at `0x800B9920`
and `0x800B99AC`. It costs 4 instructions per frame and is on every host, without a gate.

With it PS2 OPL plays without any `CHEATS.TXT` (the release zip still has one, as an option), and the PS3
plays with no black lines in fights. On PS2 POPS occasional black lines in fights remain, as in the 1998
disc there. The prototype that was tested on the PS2 and PS3 is byte-identical to the release image.

## Bugs worth knowing

Found and fixed during development; each has a test now.

- **ARCADE FRAMES OFF froze VERSUS on ROUND 1.** Player 2 got player 1's remap table, its frame table
  pointed into the middle of descriptors, and the game took an address error at `0x80020E64` every frame.
- **NOW LOADING over the title menu.** A load started from the title keeps the title's last frame on
  screen, and the loader drew its text over the EX OPTIONS and OPTIONS rows.
- **X-Power one step past its maximum.** INFINITE X-POWER wrote 143; the game's maximum is 142, so the
  level never read MAX, Hyper X moves were refused and Magneto's aura spawned objects until the game ran
  out of them.
- **Branch in a delay slot.** `turbo_sprot`'s "OT full" exit had a branch in another branch's delay slot
  (`0x8001C0AC`/`0x8001C0B0`); when the OT filled up with a flipped sprite next, the CPU ran into data
  (reserved instruction exception at `0x8001C344`). A test scans every `tools/*.S` for this pattern.
- **The title text record.** The stock text writer reads 3 header bytes before checking for the `@`
  terminator, so a bare `"@"` record printed program data into RAM: 29 words on every title load in one
  build, 2,321 in another link layout (a black title in one emulator; first suspected for the black title
  on PS2, which turned out to be [the frame-end race](#the-black-screen-race)). The record is now
  `"\x00\x00\x00@"`.
