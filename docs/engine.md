# Engine reference: the PlayStation X-Men: Children of the Atom

This page describes the original game, the USA disc `SLUS-00044` as Probe and Acclaim shipped it in 1998:
how the executable and its overlays are laid out in RAM, how a frame is built and drawn, how sprites are
stored and decoded, how files and sounds are loaded, the game state the patch reads, and how the port
relates to Capcom's CPS2 arcade program. It is the ground the patch stands on; what the patch changes is in
[architecture.md](architecture.md) and [patch.md](patch.md).

All addresses are RAM addresses of the USA executable. `SLUS_000.44` is loaded at `0x80010000`; a file
offset in it is `address - 0x80010000 + 0x800`. Everything here was found while writing the patch and
checked against the disc, the executable or the running game. Parts of the engine the patch never needed
were not looked at and are not described.

## Contents

- [From CPS2 to PlayStation](#from-cps2-to-playstation)
- [Boot and executables](#boot-and-executables)
- [Memory map](#memory-map)
- [Overlays](#overlays)
- [Game state](#game-state)
- [The frame](#the-frame)
- [Drawing: ordering table and primitives](#drawing-ordering-table-and-primitives)
- [Palettes](#palettes)
- [Sprite banks and the tile cache](#sprite-banks-and-the-tile-cache)
- [Sprite descriptors and animation tables](#sprite-descriptors-and-animation-tables)
- [Sentinel](#sentinel)
- [Fighter files](#fighter-files)
- [CD loading](#cd-loading)
- [Sound](#sound)
- [Movies](#movies)
- [Input](#input)
- [Memory card](#memory-card)
- [The CPU AI](#the-cpu-ai)
- [Disc layout](#disc-layout)
- [The arcade data](#the-arcade-data)
- [Why the original is slow](#why-the-original-is-slow)

## From CPS2 to PlayStation

Capcom's CPS2 arcade game came out at the end of 1994. The PlayStation port is Probe's, published by
Acclaim in 1998. The arcade board draws sprites straight from 32 MB of graphics ROM; the PlayStation
has 2 MB of main RAM, 1 MB of VRAM and 512 KB of sound RAM for everything.

The gameplay code was not rewritten. It reads as Capcom's 68000 program translated to MIPS routine by
routine, with each 68000 register kept in a fixed R3000 register (mapping from the AI study, see
[ai.md](ai.md)):

| 68000 | MIPS | Use |
|---|---|---|
| `A5` | `$s8` (`$fp`) = `0x8003B558` | game state base |
| `A6` | `$t4` | current fighter (player 1 = `$s8 + 0`, player 2 = `$s8 + 0x400`) |
| `A0`, `A1` | `$t2`, `$t3` | table and pointer scratch |
| `D0`, `D1`, `D2` | `$v0`, `$v1`, `$t0` | arithmetic and return values |

Because of this the PlayStation code can be read side by side with the arcade program. The random number
generator is a good example: the arcade's routine at `0x001332` and the PlayStation's at `0x8004ACA8` both
multiply the seed (`0xB9C($s8)`, 1 if zero) by 176 and divide by 32,749. The AI's rank tables are the
arcade's entry for entry, only stored little-endian (see [ai.md](ai.md)).

What Probe wrote for the PlayStation is everything around that code: the sprite storage and decoder, the
renderer, the CD loader, the sound bank loader, the menus' presentation. That code was compiled without
optimisation: the sprite and drawing routines keep every local on the stack and call a
function per tile. Sony's libraries (libgpu, libcd, libspu, libpad, libetc) are linked in.

## Boot and executables

`SYSTEM.CNF` boots `cdrom:\SLUS_000.44;1` with `TCB = 4`, `EVENT = 10` and the stack at `0x801FFFFC`.

| Executable | Load address | Size in RAM | Entry | Role |
|---|---|---:|---|---|
| `SLUS_000.44` | `0x80010000` | `0xD0800` (854,016 B) | `0x800B9C4C` | the game |
| `XMOVIE_N.EXE` | `0x800F0000` | `0x4D000` (315,392 B) | `0x800F1558` | logos and movies |

Both PS-X EXE headers give `0x801FFFF0` as the stack. The image of `SLUS_000.44` ends at `0x800E0800`, but
everything after `0x800CA971` in the file is zeros (zero-initialised data and BSS stored in the file), and
the first overlay slot starts at `0x800E0600`, so the last 512 bytes of the image are overwritten by
overlays.

`XMOVIE_N.EXE` shows the logos (`VIDEO\*.TIM`) and plays the `.STR` movies, then returns to the game. It
loads inside the player 1 fighter slot of `SLUS_000.44`'s memory, so it can only run between fights: at
boot and in the attract cycle.

## Memory map

| Range | Size | Contents |
|---|---:|---|
| `0x80000000..0x80010000` | 64 KB | BIOS kernel |
| `0x80010000..0x800E0800` | 834 KB | `SLUS_000.44` code, data and zeroed data |
| `0x80010000`, `0x8001089C`, `0x80011384` | | background emitters BG1 (8x8 tiles), BG3, BG2 (16x16) |
| `0x80012014` | | sprite OT pass (`SprOT`), one call per priority |
| `0x80012338` | | `POLY_FT4` allocator; its end limit `0x800DC717` is written into the code |
| `0x80012D3C..0x80012DBC` | 128 B | output buffer of the single-tile decode |
| `0x80013D3C..0x8001433C` | 1.5 KB | reverse VRAM slot table: 768 `u16` tile ids |
| `0x8001433C` | | chunk-cache tag of the stock decoder |
| `0x80014360..0x8001C35C` | 32 KB | VRAM tile lookup table, indexed by global tile id |
| `0x8001C35C..0x80020360` | 16 KB | Sentinel's chunk tag and decompression buffer |
| `0x80038448` | 4 KB | the 128 live palettes in CPS2 colour format |
| `0x80076888` | | common sprite bank `CMN0` (4,575 tiles) |
| `0x800A1420` | | common sprite bank `CMN1` (482 tiles) |
| `0x800A8EA0` | 52 B | animation table pointers, one per character |
| `0x800A8FC0` | 52 B | start of each character's data tail (hitboxes, scripts) after its tile bank |
| `0x800AA970` | | AI rank cap tables (see [ai.md](ai.md)) |
| `0x800B2E38` | | overlay table, 8 bytes per entry |
| `0x800B4AA8`, `0x800B4BA8` | | palette conversion tables |
| `0x800B4BB8` | 4 KB | converted PlayStation CLUTs |
| `0x800B60E4` | | active sprite bank table |
| `0x800B63E4..0x800B651C` | | per-character bank tables (see [Sprite banks](#sprite-banks-and-the-tile-cache)) |
| `0x800C7B04..0x800C8AE4` | 4 KB | libetc interrupt stack |
| `0x800C8B88` | 4 B | VBlank counter (the word `VSync(-1)` returns) |
| `0x800CAA18` | | OT list head |
| `0x800CCFC0` | 24 B | `CdReadFile`'s own `CdlFILE` |
| `0x800CD1B0..0x800DC6C0` | 61 KB | OT primitive buffer |
| `0x800E0600..0x8016CE00` | 562 KB | player 1 fighter slot; also the title, select screen and other menus |
| `0x8016CE00..0x801EAE00` | 504 KB | player 2 fighter slot |
| `0x801EAE00` | | `\B\DEMO.BIN` |
| `0x801EC000`..`0x801F9000` | | load addresses of the stage overlays `\B\S0.BIN`..`\B\SB.BIN`, `\B\CONT.BIN`, `\B\S9A.BIN` |
| `0x801FFFF0` | | top of the stack |
| `0x1F800000..0x1F8003FF` | 1 KB | scratchpad; the game's stack frames use its top, from `0x1F800400` down |

The sizes in the table are exact where an end address is given. Free RAM does not exist during a fight:
the fighter slots, the stage overlay, the common banks and the OT fill the 2 MB. The patch found its room
by replacing the 32 KB tile table and dead code (see [architecture.md](architecture.md#where-the-code-lives)).

## Overlays

Code and data that are not always needed are overlays, loaded through the table at `0x800B2E38` by
`0x800B84A0`: each entry is a pointer to the path string and the load address. Fighters go through
`0x800B8178` (`0x800B8544` for player 1, `0x800B858C` for player 2).

| Index | File | Load address |
|---:|---|---|
| 1 | `\B\SEL.BIN` (character select) | `0x800E0600` |
| 2..13 | `\B\S0.BIN`..`\B\SB.BIN` (the 12 stages) | `0x801EC000`..`0x801F9000`, each its own |
| 14..26 | `\P1\WOL.BIN`..`\P1\YAB.BIN` | `0x800E0600` |
| 27..39 | `\P2\WOL.BIN`..`\P2\YAB.BIN` | `0x8016CE00` |
| 40 | `\B\CONT.BIN` (continue) | `0x801F1800` |
| 41 | `\B\DEMO.BIN` (attract and HUD set-up) | `0x801EAE00` |
| 42 | `\B\INIT.BIN` (title) | `0x800E0600` |
| 43 | `\B\S9A.BIN` | `0x801F3800` |

The overlay index of a fighter is 14 + character id for player 1 and 27 + character id for player 2. There
is no `P2\SEN.BIN`: entry 36 (player 2 Sentinel) names `\P1\SEN.BIN` at the player 1 address. The title
(`INIT.BIN`) and the select screen (`SEL.BIN`) use the player 1 slot, which is free outside fights.

Character ids, as stored in the fighter structure (`+0x54`, id × 2) and used by every table:

| Id | File | Fighter | Id | File | Fighter |
|---:|---|---|---:|---|---|
| 0 | `WOL` | Wolverine | 7 | `SIL` | Silver Samurai |
| 1 | `PSY` | Psylocke | 8 | `RED` | Omega Red |
| 2 | `COL` | Colossus | 9 | `SEN` | Sentinel |
| 3 | `CYC` | Cyclops | 10 | `JUG` | Juggernaut (boss) |
| 4 | `STO` | Storm | 11 | `MAG` | Magneto (boss) |
| 5 | `ICE` | Iceman | 12 | `YAB` | Akuma (secret) |
| 6 | `SPR` | Spiral | | | |

The stock select screen has two rows of five (ids 0..9); Juggernaut, Magneto and Akuma are not on it.

## Game state

The translated program keeps its state in one block addressed from `$s8 = 0x8003B558` (the 68000's `A5`).
The two fighter structures sit at its start, `0x400` bytes apart. The fields the patch reads or writes
(offsets from `$s8`; add `0x400` for player 2):

| Offset | Address (P1) | Field |
|---|---|---|
| `+0x003` | `0x8003B55B` | human-controlled flag |
| `+0x054` | `0x8003B5AC` | character id × 2 |
| `+0x110` | `0x8003B668` | combo hit counter, live |
| `+0x111` | `0x8003B669` | last finished combo |
| `+0x113` | `0x8003B66B` | combo flags (bit `0x10`: the finishing move was a Hyper X) |
| `+0x190` | `0x8003B6E8` | life, 0..143 |
| `+0x192` | | life, second word (both are set at round start) |
| `+0x194` | `0x8003B6EC` | X-Power gauge, 0..142 |
| `+0x198` | | X-Power level (2 = MAX) |
| `+0x1D6` | | rank points (AI) |
| `+0x240` | | AI state |
| `+0x250` | | AI action delay |

Global fields of the same block:

| Offset | Address | Field |
|---|---|---|
| `+0x0800` | `0x8003BD58` | round state (2 intro, 4 fight, 6 KO) |
| `+0x0802` | `0x8003BD5A` | rounds won by player 1 in this match |
| `+0x0805` | `0x8003BD5D` | match winner (1 or 2) |
| `+0x0808` | `0x8003BD60` | round timer, BCD |
| `+0x084E` | `0x8003BDA6` | player 1 match wins |
| `+0x0881` | `0x8003BDD9` | human player mask (1 = P1, 3 = both) |
| `+0x0884` | `0x8003BDDC` | game state (8 battle, 12 end of match, 20 continue / game over) |
| `+0x0886` | `0x8003BDDE` | sub-state (4 = fight running) |
| `+0x088F` | `0x8003BDE7` | stage id |
| `+0x0900`..`+0x0903` | `0x8003BE58` | select screen: P1 slot, P1 active, P2 slot, P2 active |
| `+0x0917` | `0x8003BE6F` | select screen finished |
| `+0x0B9C` | `0x8003C0F4` | random seed |
| `+0x0BD9` | `0x8003C131` | credits left |
| `+0x0BF2` | `0x8003C14A` | region code (4 on the USA disc) |
| `+0x1B8A` | `0x8003D0E2` | frame-skip / pause counter (the render routine does nothing while it is non-zero) |
| `+0x1C58` | `0x8003D1B0` | difficulty of the current run, 0..7 |
| `+0x1C5A` | `0x8003D1B2` | AI rank, 0..31 |
| `+0x1C62` | `0x8003D1BA` | Arcade stage, 0..11 |
| `+0x1CB8` | `0x8003D210` | difficulty option, 0..7 |
| `+0x1CBE` | `0x8003D216` | rounds per match setting (0 = one round) |
| `+0x1F46` | `0x8003D49E` | game mode (0 attract, 1 title, 2 Arcade, 3 Versus) |
| `+0x1F50` | `0x8003D4A8` | rendered frame counter |

Life is full at 143 (`0x8F`): the round-start code at `0x800487C8` loads 143 and stores it to both `+0x190` and `+0x192`. The
X-Power gauge is full at 142 (`0x8E`): `0x8005AE88` sets level MAX only when the gauge equals 142 exactly.

`0x80047E28` waits one frame inside the translated game code (the patch's attract hooks use it). The end of a match goes through game state 12, sub-state 4, at
`0x8004ED6C`. Sound effects are played by `0x800719D0` with the effect id in `$v1` (112, 113 and 115 are
the menu confirm, move and back sounds).

## The frame

One rendered frame is `0x800B4930`, called once per logic frame:

1. If the frame-skip counter `+0x1B8A` is non-zero, decrement it and return (on reaching zero it calls
   `0x800203C8`).
2. Run the sprite list build (`0x80048050`, `0x8004A330`, `0x800480E0`).
3. Read the layer priorities (word at `0x8002A0CC`) into `0x800B4384`, `0x800B4388`, `0x800B438C` for
   BG1, BG2 and BG3.
4. Convert the palettes (`0x800B5D28`) and upload them (`0x800B5DF0`).
5. `DrawSync(0)` (`0x800BAA20`): wait for the GPU to finish the previous frame.
6. Mark a buffer swap as pending (`0x800CAA4C = 1`).
7. If sprites are pending (`0x800CAA04`), decode the missing tiles into VRAM (`0x80062800`).
8. Build the OT: eight calls of `0x800B47A8` with priority 0, `0x2000` .. `0xE000`. Each call runs the
   sprite pass `SprOT` (`0x80012014`) for that priority, and the background emitter of each layer whose
   priority equals it (BG1 `0x80010000`, BG2 `0x80011384`, BG3 `0x8001089C`). Eleven emitter calls in all.
9. `0x800B9970`: wait for VBlank if a swap is pending, start `DrawOTag` on the list at `0x800CAA18`, reset
   the primitive pointer to `0x800CD1B0`.
10. Count the frame (`+0x1F50`).

The VBlank callback (`0x800B99FC`) flips the display: when a swap is pending it clears the flag, toggles the
buffer index and sets the draw and display environments of the other buffer. Display and draw buffers are
double-buffered in VRAM; the OT is not: there is one list and one primitive buffer.

So the CPU cannot start writing frame N+1's OT before the GPU has finished frame N (step 5), and the tile
uploads of step 7 wait for the GPU as well. CPU and GPU work one after the other. A frame that takes longer
than 16.7 ms is shown for two VBlanks. On the 1998 disc, Wolverine vs Storm averages about 37 logic frames
per second and Silver Samurai vs Sentinel about 27.5 ([performance.md](performance.md)).

## Drawing: ordering table and primitives

The ordering table (OT) is libgpu's linked list of GPU packets, sent by DMA channel 2. The game keeps its
state in fixed words:

| Address | Contents |
|---|---|
| `0x800CAA18` | list head |
| `0x800CAA14` | tail: the last packet, whose link word the next packet patches |
| `0x800CAA40` | primitive pointer: where the next packet is written |
| `0x800CA968`, `0x800CA96C` | current texture page word and its index |
| `0x800CD1B0..0x800DC6C0` | packet buffer |

Every emitter appends at the primitive pointer and links the previous tail to the new packet, so a frame's
list runs through strictly increasing addresses. (This was checked over 1,104 frames of a heavy scene, and
it is what lets the patch write the next frame behind the DMA on 2 MB; see [patch.md](patch.md#chase-the-dma).)

### The frame-end race

Both stock frame ends, `0x800B9908` and `0x800B9970`, call `DrawOTag(0x800CAA18)` (`jal 0x800BB020` at
`0x800B9920` and `0x800B99AC`) and then at once empty that same head word with `ClearOTag(0x800CAA18, 1)`
(`0x800B9930`, `0x800B99BC`). libgpu's command queue (`0x800BC8B8`) does not start a `DrawOTag` while DMA
channel 2 is still busy: it stores only the pointer (no copy of the list) and starts the transfer later.
The DMA reads the head word only when it gets there. On a PS1 the GPU is always done in time and the head
is read before the clear. On a slower GPU the deferred `DrawOTag` finds the head already reset to the
terminator, so the list ends at once and the whole frame is lost. That is what PS2 POPS shows without
POPStarter's `$COMPATIBILITY_0x04` (a black title menu, a blinking picture), and what a PS3 shows. The
1998 disc has the race; POPStarter hides it by recognising the disc in a built-in table and applying
`$COMPATIBILITY_0x04` by itself. The patch removes the race
([patch.md](patch.md#the-black-screen-race)).

The sprite pass and the background emitters write a `POLY_FT4` (textured quad, 40 bytes) or a sprite packet
per 16x16 or 8x8 tile, with a texture page change in between when the page differs. The emitters are the
unoptimised compiler output: about ten registers saved per call, one `jal` per tile into a tile emitter,
the tile id looked up in the 32 KB VRAM table.

The picture is 352x224 in the 368-dot mode. The draw offset is (-80, -16): screen (0, 0) is drawing
coordinate (80, 16). The game's 8x8 font is `D\XFONT.DAT`, kept in VRAM in texture page `0x0E`.

## Palettes

The CPS2 keeps 16-colour palettes in a 16-bit format: four bits of brightness and four bits each of red,
green and blue. The port keeps the arcade's 128 live palettes in that format at `0x80038448` (128 × 32
bytes) and converts all of them every frame (`0x800B5D28`):

- `0x800B4AA8` is a 256-byte table from (brightness, component) to a 5-bit PlayStation component;
- `0x800B4BA8` is a 16-byte table of byte offsets into a CLUT, `{0, 8, 16, 24, 2, 10, 18, 26, 4, 12, 20,
  28, 6, 14, 22, 30}`, a 4x4 transpose of the colour index, that says where each converted colour goes;
- the result, 128 CLUTs of 32 bytes, is written to `0x800B4BB8` with bit 15 set on every colour and entry 0
  cleared (transparent).

`0x800B5DF0` then uploads all 128 CLUTs to VRAM, every frame, changed or not. Tile pixels are stored with the matching
numbering: the restoration's build maps CPS2 pen `p` to PlayStation pixel
`15 - (((p & 3) << 2) | (p >> 2))`, so CPS2's transparent pen 15 becomes PlayStation index 0.

## Sprite banks and the tile cache

Fighter sprites are made of 16x16 tiles, 4 bits per pixel, 128 bytes each. A sprite bank holds a fighter's
tiles, compressed; the two common banks `CMN0` (4,575 tiles) and `CMN1` (482 tiles) hold effects shared by
all fighters.

At battle start `0x80026C5C` gives every tile of `CMN0`, `CMN1`, the player 1 bank and the player 2 bank a
global tile id, one bank after the other, and `0x800B6560` registers the four banks in the active bank
table at `0x800B60E4` from these per-character tables:

| Table | Entries | Contents |
|---|---|---|
| `0x800B63E4` | 13 × 8 B | player 1: lowest and highest address of the sprite descriptor area |
| `0x800B644C` | 13 × 8 B | player 2: the same |
| `0x800B64B4` | 13 × 4 B | player 1 bank address |
| `0x800B64E8` | 13 × 4 B | player 2 bank address |

A stock bank starts with:

```
+0x00  u32  base tile id      little-endian, written at battle start by 0x80026C5C
+0x04  u32  tile count        big-endian (0 = Sentinel's other format)
+0x08  u32  chunk offsets[ceil(count / 8)]   big-endian, relative to +0x08;
            top bit set = chunk mode 1, clear = mode 0
```

Each chunk decompresses to 8 tiles (1,024 bytes). The bank dispatch is `0x8002726C`; the chunk decoder is
`0x800278B8`, with its two modes at `0x800278D0` and `0x80027968`. The decoder writes the pixels in CPS2
nibble order (left pixel in the high nibble); `0x80027330` swaps the nibbles of the tile before upload.

The VRAM tile cache holds 768 tiles. The lookup table at `0x80014360` has one entry per possible global
tile id (32 KB), so the number of tiles all four loaded banks can have together is fixed by its size; the
reverse table at `0x80013D3C` gives the tile id held by each of the 768 VRAM slots. When a frame needs a
tile that is not in VRAM:

1. the slot to evict is picked round-robin (with a `divu` by 768 at `0x80026F64` and `0x8002719C`),
2. the tile's chunk is decompressed (the chunk-cache tag at `0x8001433C` remembers the last chunk, so
   several tiles of one chunk cost one decode), one tile is taken from it and its nibbles swapped,
3. the 128 bytes go to VRAM with libgpu `LoadImage` (`0x800B9884`), which queues a DMA and waits on the GPU.

## Sprite descriptors and animation tables

A frame of a fighter is a descriptor: a list of parts, each a block of tiles with a position, a size, a
palette and flip bits. The parser is at `0x80026350` and `0x80026964`.

At three places (`0x800263BC`, `0x80026534`, `0x8002654C`) the parser loads a part's size with `lb`, a
signed byte load, where `lbu` belongs. A part more than 8 tiles tall gets a negative size. No stock frame
has such a part; some arcade frames do.

The animation tables of the 13 characters are reached through `0x800A8EA0` (one pointer per character).
They have the shape of the arcade's: a list of categories (16-bit offsets), each a list of sequences, each a
list of frame records that point into the descriptor area. Each frame-table entry is 6 bytes, with an
unaligned 32-bit pointer to a descriptor. Because the shape matches the arcade's at `0x0C14EA` category by
category, a PlayStation frame can be paired with the arcade frame it stands for, and the frames the port
dropped can be found and put back ([patch.md](patch.md#restored-frames)).

## Sentinel

Sentinel is stored differently: his bank (tile count 0) uses a whole-chunk Huffman/LZ codec
(`0x80027440`) that decodes a chunk of 30 to 128 tiles into the 16 KB buffer at `0x8001C35C..0x80020360`
and swaps the nibbles of all of them, every time one of his tiles is
missing from VRAM. His sprite list is built by its own loop (`0x800260F0`) from a part table and per-chunk
opacity masks. His file holds 9,901 tiles, 1,437 parts and 1,208 chunk masks, and ends with a 40,916-byte
AI and data tail at offset `0x825D4`. The chunk decoder is the main reason Sentinel fights are the slowest
in the game.

## Fighter files

A fighter file (`P1\WOL.BIN` etc.) is the fighter's overlay: code, the animation tables, the sprite
descriptor area, the tile bank, then a tail of hitbox and script data. Each fighter is on the disc twice,
`P1\` and `P2\`, linked for its slot; the player 2 copy is the player 1 copy relocated by `0x8C800`.

The executable points into each fighter's tail (`0x800A8FC0` gives where each tail starts), so the tail
must stay at its address: anything added to a fighter file has to fit between the descriptor area and the
tail, or move around it.

Stock sizes (player 1 copies; player 2 copies have the same sizes):

| File | Bytes | File | Bytes |
|---|---:|---|---:|
| `WOL.BIN` | 490,120 | `SIL.BIN` | 493,940 |
| `PSY.BIN` | 489,928 | `RED.BIN` | 514,652 |
| `COL.BIN` | 487,108 | `SEN.BIN` (P1 only) | 574,888 |
| `CYC.BIN` | 504,812 | `JUG.BIN` | 481,608 |
| `STO.BIN` | 505,240 | `MAG.BIN` | 518,864 |
| `ICE.BIN` | 499,256 | `YAB.BIN` | 339,500 |
| `SPR.BIN` | 491,564 | | |

The player 1 slot is 575,488 bytes (`0x8C800`), the player 2 slot 516,096 bytes (`0x7E000`, up to
`DEMO.BIN`). The stock `P2\MAG.BIN` (518,864 bytes) is already longer than the player 2 window and runs
past `0x801EAE00`.

## CD loading

Every file is loaded by `0x800B7A44`. It:

1. calls `CdSearchFile` (`0x800C03A4`) to find the file in the ISO 9660 directory,
2. calls `CdReadFile` (`0x800C1378`) with the path, which searches the directory again by itself,
3. waits with `VSync(3)` at `0x800B76A4` and `VSync(0)` at `0x800B7AF0` (`VSync` is `0x800BD3E4`).

`CdReadFile` keeps its own `CdlFILE` at `0x800CCFC0` (position at `+0`, size at `+4`). Files are found through the ISO directory every time; there is no file table.

While a file loads, a VBlank callback (`0x800B44A0`) draws `NOW LOADING` from the record at `0x800B4370`:
`{u16 x = 0xD4, u16 y = 0xD0, u16, "NOW LOADING"}`, over whatever picture is on screen.

A battle load reads the stage overlay and its data files (`DB\`, `DS\`), the two fighters, their sound
banks and the stage sound bank. On the stock disc, Wolverine vs Storm in VERSUS takes 985 frames (16.5 s)
from the fighters being picked to the fight.

## Sound

Sound effects and voices are SPU ADPCM samples in banks, `S\*.AVF`:

```
+0x00  u32  entry count
+0x04  u32  ADPCM data size
+0x08  56-byte entries: +0x08 u32 offset of the sample in the data, +0x14 u32 pitch, ...
then   the ADPCM data
```

There is one bank per fighter except Akuma, `MISC.AVF` (shared effects, 75 samples), `SEL.AVF` (select screen),
`ATTRACT.AVF` and stage banks (`S01`, `S03`, `S06`, `S07`). The voices are sampled at 11,025 Hz. Sound RAM
is 512 KB, of which `MISC.AVF`, one stage bank and two fighter banks have to fit together during a fight.

`0x800B9244` uploads a bank: `SpuMalloc`, `SpuSetTransferStartAddr` (`0x800C4130`), `SpuWrite`
(`0x800C40D0`). The game runs libspu in I/O transfer mode (`_spu_transMode` at `0x800C95B8`): the
transfer routine `_spu_writeByIO` (`0x800C1DD8`) writes 64 bytes and calls a fixed delay loop
(`0x800C2690`) twice per block, about 1.2 KB per video frame. Wolverine's bank took 54 frames to upload,
Storm's 88.

The music is CD audio, tracks 2 to 19 of the disc.

## Movies

The `.STR` files in `VIDEO\` are MDEC video with CD-XA audio. `DEMO1.STR` is the attract opening: 7 Form 1
video sectors to 1 Form 2 audio sector, read at double speed (150 sectors a second). `DEMO2.STR` to
`DEMO4.STR` are the other attract movies, each 6,244,352 bytes; each fighter has an ending movie, and
`CREDITS.STR` is the staff roll. `XMOVIE_N.EXE` plays them; its movie table entry 3 is `\VIDEO\DEMO4.STR`.

## Input

libpad polls the pads in the VBlank interrupt (enable flags at `0x800CA9AC` and `0x800CA9B8`). The game
reads the pads from `0x800CAA08` (pad 1) and `0x800CAA0A` (pad 2) as 16-bit words, active high:

| Bit | Button | Bit | Button |
|---|---|---|---|
| `0x0001` | SELECT | `0x0100` | L2 |
| `0x0008` | START | `0x0200` | R2 |
| `0x0010` | Up | `0x0400` | L1 |
| `0x0020` | Right | `0x0800` | R1 |
| `0x0040` | Down | `0x1000` | Triangle |
| `0x0080` | Left | `0x2000` | Circle |
| | | `0x4000` | Cross |
| | | `0x8000` | Square |

## Memory card

The executable has no memory card code of its own and no BIOS card stubs: options are not saved. (The
patch adds its own save, [architecture.md](architecture.md#memory-card-save).)

## The CPU AI

The CPU opponent is the arcade's AI, translated with the rest. Its strength comes from an AI rank (0 to 31)
that grows from points the player earns during an Arcade run and is capped by a table indexed by region,
difficulty and stage. Every reaction is a roll against a per-character probability out of 32 at the
current rank. The USA disc runs with region code 4, which selects the arcade's mildest cap table (the one
the arcade uses for Japan and Europe). The full study is [ai.md](ai.md).

| Routine | PlayStation | Arcade (68000) |
|---|---|---|
| random number | `0x8004ACA8` | `0x001332` |
| run difficulty set-up | `0x80072CF8` | `0x07CF66` |
| rank calculation | `0x80072DE0` | `0x07CFD6` |
| reaction roll | `0x80060B48` | `0x011440` |
| reaction delay | `0x80060B90` | `0x011460` |

## Disc layout

Track 1 is MODE2/2352 data; track 2 starts at sector 82,585. Tracks 2 to 19 are
CD audio. The data files, in disc order (LBA, stock):

| LBA | Contents |
|---:|---|
| 24 | `B\`: `B.CTI`, `CONT.BIN`, `DEMO.BIN`, `INIT.BIN` (40,984 B), the 13 stage overlays, `SEL.BIN` (919,884 B) |
| 852 | `D\`: continue graphics, portraits `F0.DAT`..`FC.DAT` (10,752 B each), fonts `FONT16.DAT`, `XFONT.DAT`, `XFONTSPR.DAT`, select screen and HUD graphics |
| 1219 | `DB\`, `DS\`: per-stage data, 12 sets each |
| 3702 | `P1\`: 13 fighters and `P1.CTI` |
| 6832 | `P2\`: 12 fighters and `P2.CTI` |
| 9681 | `S\`: 20 sound banks (including `UNUSED.AVF`) and `S.CTI` |
| 10339 | `VIDEO\`: 18 movies, `COL.STR` .. `YAB.STR` (31,393 `DEMO1.STR`, 34,442 `DEMO2.STR`) |
| 80895 | `SLUS_000.44` |
| 81313 | `XMOVIE_N.EXE` |
| 81468 | `SYSTEM.CNF` |
| 81469 | `VIDEO\*.TIM`: `AKLM`, `CAPCOM`, `LEGAL`, `MARVEL`, `PROBE`, `WARNING` (327,700 B each) |

The executable and the logos sit after the movies, near the end of track 1. The `.CTI` files are small
indexes next to each directory; the patch does not use them.

## The arcade data

The restored content comes from the CPS2 set `xmcota` (Euro 950331):

- **Program ROMs** `xmne.03f`..`xmne.10b`: the 68000 program, each 16-bit word byte-swapped relative to
  68000 order. The CPS2 encrypts only opcode fetches, so data tables can be read without decrypting.
- **Master frame table** at `0x087B34`: one pointer per character to its 32-byte frame records, each
  starting with a pointer to the frame's sprite list (`0x220000..0x378000`).
- **Animation tables** at `0x0C14EA`: one pointer per character, the same two-level shape as the
  PlayStation's at `0x800A8EA0` (24-bit pointers; the top byte holds flags).
- **Graphics ROMs** `xmn.13m`..`xmn.20m`: 262,144 tiles of 16x16, 4 bits per pixel. Each character's tiles
  sit in a 64K-tile bank: `0x00000` (Psylocke, Cyclops, Iceman), `0x20000` (Storm, Silver Samurai, Omega
  Red, Magneto, Akuma), `0x30000` (Wolverine, Colossus, Spiral, Juggernaut).
- **QSound sample ROMs** `xmn.11m`, `xmn.12m`: voices and effects, played by the arcade at rates set per
  sample key (for example key `0x3C` about 24,100 Hz, `0x43` about 15,995 Hz, as calibrated against the
  port's 11,025 Hz samples).
- **Palettes**: the colours of the arcade's attract screens are plain data in the program ROMs.

## Why the original is slow

- **Sprites.** A tile missing from VRAM costs a chunk decode (8 tiles), a nibble swap and a `LoadImage`
  that waits on the GPU. Sentinel's codec decodes up to 128 tiles for one.
- **No overlap.** The OT of the next frame is built only after the GPU has finished the current one.
- **Code.** The emitters keep everything on the stack and call a function per tile; a `divu` picks each
  VRAM slot.
- **Palettes.** All 128 palettes are converted and uploaded every frame.
- **Loading.** Two directory searches per file, and sound banks at about 1.2 KB per frame.