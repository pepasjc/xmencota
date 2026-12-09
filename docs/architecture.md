# How the PlayStation X-Men: Children of the Atom works

This page describes the parts of the original game that the Restored patch depends on: memory layout,
executable and overlays, the sprite banks, drawing, the CD and sound loading paths, the disc files, and
the arcade data the restored frames come from. Everything here was found while writing the patch; file
paths are given so you can check each point (the C and assembly sources are in this repository, the
Python tools will be published with pepa-tools). Addresses are for the USA executable `SLUS_000.44`, the
only version the patch supports.

For how the patch changes all of this, see [patch.md](patch.md).

## An arcade game on 2 MB

Capcom's CPS2 arcade game (1994) was ported to the PlayStation by Probe and published by Acclaim in 1998.
The fighting logic follows the arcade's 68000 program closely: the CPU AI's rank system, its random
number generator, its reaction rolls and its per-character probability tables match the arcade ROM
entry for entry (they were compared routine by routine during this work; see [the CPU AI](#the-cpu-ai)).
What changed is everything around it: the CPS2 draws sprites from 32 MB of graphics ROM, and the
PlayStation has 2 MB of main RAM and 1 MB of VRAM for everything.

So the port keeps only one fighter per player in RAM at a time, in fixed overlay slots, with its sprite
tiles compressed, and decodes a 16x16 tile into VRAM when a frame needs one that is not there. To make
two fighters fit, Probe cut frames from every animation: 4,423 frames of the 12 regular fighters'
arcade animations have no PlayStation counterpart.

The executable was compiled with GCC without optimisation (`-O0`). The sprite and drawing code keeps
every local variable on the stack and calls a function per tile; the patch replaces most of it in place,
in the same bytes (see [patch.md](patch.md#the-executable)).

## Memory map

| Range | Size | Contents |
|---|---:|---|
| `0x80010000..0x800E0600` | 853.5 KB | `SLUS_000.44` (PS-X EXE, header 0x800 bytes) |
| `0x80010000`, `0x8001089C`, `0x80011384` | | background tile emitters BG1 (8x8), BG3, BG2 (16x16) |
| `0x80012014` | | sprite ordering-table builder (`SprOT`), run once per priority level |
| `0x80012D3C..0x80012DBC` | 128 B | single-tile decode output buffer |
| `0x80013D3C..0x8001433C` | 1.5 KB | reverse VRAM slot table: 768 `u16` tile ids |
| `0x80014360..0x8001C358` | 32 KB | VRAM tile lookup table, indexed directly by tile id |
| `0x8001C35C..0x80020360` | 16 KB | Sentinel's decompression buffer |
| `0x80076888`, `0x800A1420` | ~204 KB | common sprite banks `CMN0` (4,575 tiles) and `CMN1` (482 tiles) |
| `0x800E0600..0x8016CE00` | 575.5 KB | player 1 fighter slot (`\P1\*.BIN`) |
| `0x8016CE00..0x801EAE00` | 504 KB | player 2 fighter slot (`\P2\*.BIN`) |
| `0x801EAE00` | | `\B\DEMO.BIN` |
| `0x801EC000..0x801F9000` | | stage overlays `\B\S0.BIN`..`\B\SB.BIN` |
| `0x1F800000..0x1F8003FF` | 1 KB | scratchpad; the stack starts at `0x1F800400` and grows down into it |

The player 1 slot is not only for the fighter: during a battle load the stage's `.AVF` and other scratch
data use the RAM past the end of the loaded `P1` file, so the patch keeps each `P1` file at its
original length (`tools/restore_all.py`).

Game state the patch reads (`asm/cota_modes.c`, `asm/cota_port.c`):

| Address | Contents |
|---|---|
| `0x8003D49E` | game mode (2 = Arcade) |
| `0x8003BDDC`, `0x8003BDDE` | game state and sub-state |
| `0x8003BDE7` | stage id |
| `0x8003B6E8`, `0x8003BAE8` | player 1 / player 2 life (maximum 143) |
| `0x8003B5AC`, `0x8003B9AC` | player 1 / player 2 fighter id |
| `0x800CAA08`, `0x800CAA0A` | pads 1 and 2, active high |
| `0x800C8B88` | VBlank counter (the word `VSync(-1)` returns) |

The fighter structures sit at `$s8 = 0x8003B558`; the region code at `3058($s8)` is 4 on the USA disc.

## Executable and overlays

`SLUS_000.44` is the game. Its entry point is `0x800B9C4C`. A second executable, `XMOVIE_N.EXE`, plays
the boot logos and the FMVs (Capcom logo `VIDEO\CAPCOM.TIM`, then the attract movies) and hands back to
the game.

Overlays are loaded through a table at `0x800B2E38` (8 bytes per entry: path, load address) by
`0x800B84A0`. Fighters are loaded by `0x800B8178`, with `0x800B8544` for player 1 and `0x800B858C` for
player 2. The title, menus and select screen are overlays in `\B\` (`INIT.BIN`, `SEL.BIN`, `CONT.BIN`);
the 12 stages are `\B\S0.BIN`..`\B\SB.BIN`.

## Sprite banks

Each fighter file holds the fighter's code and data, a sprite descriptor area and a compressed tile
bank. The banks of the loaded fighters and the two common banks are registered in an active bank table
at `0x800B60E4` by `0x800B6560`, from per-fighter tables:

| Table | Contents |
|---|---|
| `0x800B63E4` | 13 × (player 1 low, high address) |
| `0x800B644C` | 13 × (player 2 low, high address) |
| `0x800B64B4` | 13 × player 1 bank address |
| `0x800B64E8` | 13 × player 2 bank address |
| `0x800AADA4` | 13 × start of the hitbox and script data after the bank (player 2 copy at `0x800AAE0C`) |

The data after a fighter's tile bank (hitboxes, scripts) is referenced by 598 pointers for player 1 and
534 for player 2 in the executable. Anything the patch puts in a fighter file has to end before that
data, so those pointers stay valid.

A bank starts with an 8-byte header: the first global tile id (little-endian, written at battle init by
`0x80026C5C`, which numbers `CMN0`, `CMN1`, `P1` and `P2` one after the other) and the tile count
(big-endian, read by the same routine). The port's decoder at `0x8002726C` unpacks a chunk of tiles; the
arcade's pen numbers are mapped to PlayStation 4bpp pixels through the table at `0x800B4BA8`:
`[15, 11, 7, 3, 14, 10, 6, 2, 13, 9, 5, 1, 12, 8, 4, 0]`. Sentinel's bank uses another codec
(`0x80027440`): a whole-chunk Huffman/LZ stream that decodes 30 to 128 tiles and swaps their nibbles
every time a single tile is missing from VRAM. That is the main reason Sentinel fights are the slowest
in the game.

Sprite descriptors list the parts of a frame (tile id, position, size, flip). The parser is at
`0x80026350` and `0x80026964`. At `0x8002654C` it loads a part's height with `lb`, a signed byte load,
where `lbu` belongs, so a part more than 8 tiles tall comes out wrong; the patch fixes it.

The animation tables of the 13 characters start at `0x800A8EA0` and have the same two-level shape as the
arcade's (see [the arcade data](#the-arcade-data)), which is what makes a frame-by-frame comparison
possible.

## Drawing

The game builds a GPU ordering table (OT), a linked list of drawing commands, each frame and sends it by
DMA. On 2 MB there is one OT buffer: list head `0x800CAA18`, primitives in
`0x800CD1B0..0x800DC6C0`, the primitive pointer at `0x800CAA40` and the previous tail at `0x800CAA14`.
A frame:

1. waits for the GPU to finish the previous frame (`DrawSync`),
2. converts all 128 palettes from the arcade's colour format (`0x800B5D28`) and uploads them
   (`0x800B5DF0`),
3. builds the sprite list and decodes every tile that is not in VRAM, uploading each with `LoadImage`
   (`0x800B9884`),
4. builds the OT: eight `SprOT` passes (`0x80012014`, one per priority) and the three background layers,
   called from `0x800B47A8`,
5. flips the display in the VBlank callback (`0x800B99FC`).

Because the OT of the next frame can only be built after the GPU has finished the current one, the GPU's
drawing and the CPU's work run one after the other. In a Silver Samurai vs Sentinel fight a logic frame
took 24.1 ms: 11.7 ms for sprites (decoding and uploads), 7.6 ms for the OT build, 8.3 ms waiting for the
GPU. At 16.7 ms per video frame, 44% of the logic frames took two video frames (41.5 FPS on average).
The primitive allocator for `POLY_FT4` at `0x80012338` has its end address `0x800DC717` written into the
code.

The picture is 352x224 in the 368-dot mode; the draw environment's offset is (-80, -16), so screen
coordinate (0, 0) is OT coordinate (80, 16) (`common/ex_ach/psx_osd.c`). The game's 8x8 font is
`D\XFONT.DAT`, kept in VRAM in texture page `0x0E`.

## The CD loading path

Every file is read by `0x800B7A44`, which calls `CdSearchFile` and then `CdReadFile`. `CdReadFile`
searches the directory again by itself, so every load pays two directory searches. The loader also waits
for VBlank with `VSync(3)` at `0x800B76A4` and `VSync(0)` at `0x800B7AF0`. `CdReadFile`'s own `CdlFILE`
is at `0x800CCFC0`.

While a file loads, a VBlank callback (`0x800B44A0`) draws `NOW LOADING` from the record at `0x800B4370`
(`{u16 x = 0xD4, u16 y = 0xD0, u16, "NOW LOADING"}`) over whatever frame is on screen.

## Sound

Fighters, stages and menus have their own sample banks (`S\*.AVF`). `0x800B9244` uploads each one:
`SpuMalloc`, `SpuSetTransferStartAddr`, `SpuWrite`. The game runs libspu in I/O transfer mode
(`_spu_transMode` at `0x800C95B8` = 1): `_spu_writeByIO` (`0x800C1DD8`) writes 64 bytes and calls a fixed
delay loop (`0x800C2690`) twice per block, about 1.2 KB per video frame. Wolverine's bank took 54 frames
to upload, Storm's 88. Sound RAM is 512 KB; `MISC.AVF`, a stage bank and two fighter banks have to fit at
the same time. The music is CD audio, tracks 2 to 19 of the disc.

## Disc files

Track 1 (data) holds, besides `SYSTEM.CNF`, `SLUS_000.44` and `XMOVIE_N.EXE`:

| Directory | Contents |
|---|---|
| `P1\`, `P2\` | the fighters, one file per character and slot (`WOL`, `PSY`, `COL`, `CYC`, `STO`, `ICE`, `SPR`, `SIL`, `RED`, `JUG`, `MAG`, `YAB` for Akuma; `SEN` for Sentinel in `P1\` only, 574,888 bytes) |
| `B\` | title (`INIT.BIN`), select screen (`SEL.BIN`, 919,884 bytes), continue (`CONT.BIN`), demo, the 12 stages |
| `D\` | fonts (`XFONT.DAT`, `FONT16.DAT`), portraits (`F0.DAT`..`FC.DAT`), select-screen and in-game graphics |
| `DB\`, `DS\` | per-stage data, 12 sets each |
| `S\` | sample banks: one per fighter, `MISC`, `SEL`, `ATTRACT`, four stage banks |
| `VIDEO\` | logos (`.TIM`), one movie per fighter, `CREDITS.STR`, and four attract movies `DEMO1.STR`..`DEMO4.STR` |

`DEMO1.STR` is the attract opening: MDEC video sectors interleaved with CD-XA music (7 video sectors to
1 audio sector at double speed). The fighters' banks are at the start of the disc and the movies after
them; `SLUS_000.44` and `XMOVIE_N.EXE` sit after the movies, near the end of track 1 (LBA 80,895).

## The CPU AI

The AI rank (0 to 31) grows during an Arcade run from points the player earns, and is clamped by a
table indexed by difficulty and stage. The cap tables are selected by the region code: the USA disc
uses region 4, the mildest table, which the arcade also uses for Japan and Europe (the USA arcade board,
region 2, is two difficulty levels harder). The reaction probabilities are high even at rank 0 or 1: some
checks fire 16, 18 or 31 times out of 32 on stage 1. On the default difficulty the rank cap goes from 1
on stage 1 to 8 on stage 2 and 16 on stage 3, which is why the early Arcade stages feel hard on both the
arcade and the PlayStation. The reaction roll the patch hooks for ARCADE AI FAIR is at `0x80060B68`.

## The arcade data

The restored frames come from the CPS2 set `xmcota` (Euro 950331):

- The 68000 program ROMs (`xmne.03f`..`xmne.10b`) are stored with each 16-bit word byte-swapped. The
  CPS2 encrypts only opcode fetches, so the data tables can be read without decrypting the program.
- The master frame table (13 characters, 32-byte records) is at `0x087B34`; the animation sequence
  tables at `0x0C14EA`.
- The graphics ROMs (`xmn.13m`..`xmn.20m`) hold 262,144 16x16 4bpp tiles. Each character's tiles are in
  a 64K-tile bank: `0x00000` (Psylocke, Cyclops, Iceman), `0x20000` (Storm, Silver Samurai, Omega Red,
  Magneto, Akuma), `0x30000` (Wolverine, Colossus, Spiral, Juggernaut).
- The QSound sample ROMs (`xmn.11m`, `xmn.12m`) hold the voices and effects.

## Why the original is slow

- **Sprites.** Every tile missing from VRAM is decoded by the slow chunk decoder and uploaded with
  `LoadImage`, which waits for the GPU. Sentinel's codec decodes a whole chunk per missing tile.
- **No overlap between CPU and GPU.** The next frame's drawing list waits for the GPU to finish the
  current one.
- **Unoptimised code.** The per-tile emitters keep everything on the stack and call a function per tile.
- **Palettes.** All 128 palettes are converted and uploaded every frame, changed or not.
- **Loading.** Two directory searches per file, forced VBlank waits, and sound banks uploaded about 1.2 KB
  per frame. A fight takes 16.5 s to load (Wolverine vs Storm, VERSUS).
