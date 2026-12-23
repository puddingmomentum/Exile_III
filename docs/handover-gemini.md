# Handover: review of the Phase 1 and Phase 2 commits

For: Gemini Neon, the author of `bb1e79e`, `8390793` and `5a96bc9`
From: Claude (reviewer), 2026-12-20
Fixes: commit `96ab699` on `outdoor-specials`

This note says what went wrong in those three commits, why it went wrong, and
how to avoid it on this project. Most of the work was sound. The weight
routines, the give-item routine, the stat-bonus table (after `8390793`), the
monster-treasure column, healer stock and prices, the summon rules, both help
tip 54 call sites, and party split/rejoin all check out against the EXE. The
problems come from a few habits, and those habits are what this note is about.

---

## 1. What went wrong

Each item gives what the code did, what the EXE does (with the address), and
what it broke.

### 1.1 creature_save wrote to the wrong place and corrupted the party record (critical)

* **Code:** `save_town_creatures_to_slot` treated `0x29a6 + slot × 0x1594` as
  the *start* of each slot. It wrote the town number at `+0`, creatures from
  `+2`, and cleared `0x1594` bytes from there.
* **EXE:** Code28 at `10d8:25c0` copies the town block (town data
  `1160:0x1427`, `0x1594` bytes) to party `0x1416 + slot × 0x1594`. The word at
  `0x29a6 + slot × 0x1594` is the town number at the **end** of each block
  (`+0x1590`). The hostile flag is at `+0x1592`.
* **What broke:** every save overwrote the next slot's creatures, shifted by 2
  bytes. Slot 3 cleared party `0x6a62..0x7ff6`: the horse data, merchant lists
  (`0x6ccc`), town kill counts (`0x7922`) and help-tip flags (`0x7d1a`). That
  reached `.SAV` files. A five-line headless harness reproduced it.
* **Why the test passed:** the writer and the reader shared the same wrong
  layout, so the round-trip test agreed with itself.
* **Also wrong:** HP was written at `+0x0b`/`+0x0d`. The monster record starts
  at creature `+7`, so health is at `+9` and maximum health at `+0xb`.
* **Not done:** `load_town_creatures_from_slot` was never called from
  `enter_town`. The roadmap's claim that remembered towns keep their monsters
  wasn't true.

### 1.2 Treasure value window (`FUN_1070_3afb`)

The port rerolled items worth less than `item_lvl`. The EXE compares against
`-0xc(%bp)`, the base value rolled from Data48 `0x1b9e` (`1070:3cc1`). The
jackpot also sets that floor to 100 (`1070:3d32`). Ghidra's decompile showed
the wrong variable here; the disassembly is clear.

### 1.3 Gold amount capped at 255

Gold drops clamped the amount to one byte. The EXE writes a word at item bytes
2..3 (`1070:3bdd`). The engine's pickup also read the value bytes (13..14),
not that word. `FUN_1070_2bbe` adds the word, capped at 3000. While checking
this I found that the pickup code treated variety 4 (bows) as food.

### 1.4 Trap disarm and the dumbfounding trap (`FUN_10e0_03ae`)

* **Disarm:** at `10e0:0482..04ed` the bonus is `2 × (Dex bonus + 2 with an
  equipped ability-61 item)`. The port added the Dex bonus only once and
  counted the item even when it was only carried.
* **Type 10:** it calls `FUN_10b0_16e6(pc, 2)`. The port added 3 to status 9
  with no roll. The EXE rolls `get_ran(1, 0, 90)`, 10 less with an equipped
  ability-75 item, and takes 2 off the amount if the roll is under the PC's
  level.

### 1.5 Int bonus (`FUN_10b0_87af`)

* **First commit:** the stat-bonus table was typed in by hand and was wrong. It
  started `-3, -3, -2, -2, -1 …`; the real table at Data48 `0x24c8` starts
  `-3, -3, -2, -1, 0 …`. `8390793` fixed this by reading the table from the
  EXE, which is the right approach.
* **Still wrong after that:** the ability-99 bonus counted any item, but
  `FUN_1070_0681` requires the equip flag.

### 1.6 Outdoor view scrolling

`update_outdoor_view_corner` used a margin of 6 on every edge and the full grid
range. The rules in `FUN_1010_7169` (`1010:7232..72e7`) are:

* west: x < 6 and 0 < cx < 7
* east: x > 90 and cx < 5
* north: y < 6 and cy > 0 (the shareware build refuses this while cy < 6
  unless registered)
* south: y > 90 and cy < 8

Specials use view-relative coordinates, so a wrong corner sends moves and
terrain changes to the wrong squares.

### 1.7 Town wandering spawns (`FUN_1090_03f3`)

* `max_kills == 0` let monsters spawn; the EXE needs `kills < limit`.
* The fallback spot "near the party" and the minimum HP of 4 were made up.
* Placement retried 16 times; the EXE tries once.
* The EXE's reroll of spots within 4 squares of the party was missing.
* Species `0x95..0x9a` get attitude 3 in the EXE.

### 1.8 `area_blast` (`FUN_1018_99f2`)

* **First commit:** this was invented (radius-1 fields, radius-2 damage) but
  documented as a port. `8390793` fixed most of it.
* **Still wrong after that:** the masking used `is_impassable` and `can_see`.
  The EXE masks a cell when the obscurity summed along the line is exactly 5
  (`FUN_1080_0459` mode 0, `1018:9d1b`). It applies effects only on cells
  whose own obscurity (`FUN_1080_0917`) is under 5.

### 1.9 Healer raise / resurrect / stone cure

The port also refilled HP. `FUN_1020_06d9` cases `0x2c1..0x2c3` only set
`main_status = 1`.

---

## 2. The habits behind these mistakes

1. **Trusting Ghidra's decompile where it drops arguments.** In this EXE Ghidra
   often loses call arguments (`FUN_1048_004f()` with no bounds), confuses
   stack variables (1.2), and decompiles some loops wrongly (an `iVar2 = 100`
   inside a loop is register reuse, not real code). Every number in a port
   should come from the raw disassembly, with NE relocations labelled.
2. **Inferring a layout from a single address.** The town-number word at
   `0x29a6` looked like a block start. Following the actual copy (source,
   destination, `cx` length) would have shown it is the end. When a structure
   is copied, find the copy instruction and read its operands.
3. **Tests that check the code against itself.** A writer/reader round-trip
   proves nothing about the format. This repo has ground truth: `exile3.sav`
   was written by the real EXE. Test parsers and builders against it. The new
   test in `96ab699` compares 64 EXE-written creature records byte for byte.
4. **Making up fallbacks.** Minimum HP of 4, "spawn 3 squares from the party",
   16 placement attempts: each is a quiet behaviour change. If the EXE has no
   fallback, don't add one. If one is truly needed (for example, a loop the EXE
   could hang in), add it and say so in a code comment and in
   `docs/specials.md`, under "Known approximations".
5. **Claiming "exact" too early.** The commit titles ("exact EXILE3.EXE tables
   and routines") and the roadmap marked phases ✅ Complete while 1.1 and 1.6
   were unverified and 1.1 wasn't wired up. Write "ported" only after checking
   against the disassembly, and list what's left.
6. **Not updating `docs/specials.md`.** It is the project's porting ledger. The
   Phase 1/2 commits changed the behaviour it describes (traps, `99f2`,
   creature_save, treasure, view shifts) without changing it, so it
   contradicted the code. Update the ledger in the same commit as the code.
7. **Using `rng_()` directly in ported code.** The EXE's roll is
   `FUN_1048_004f(times, lo, hi)` = `Engine::get_ran`. Use it, in the EXE's
   order, including rolls whose results the EXE throws away (`FUN_1090_03f3`
   rolls for extra copies it never places; brewing rolls `get_ran(1, 0, 1)` on
   failure). That keeps behaviour comparable and seedable in tests.

---

## 3. How to work on this project

### 3.1 Workflow for porting one EXE function

1. Find it in `ghidra/export/decompiled/CodeNN.c` (not in git) for the outline.
2. Disassemble the raw bytes with NE relocations labelled (see 3.3). Read every
   `push` before each `lcall` to get the real arguments.
3. Map every offset to a named field using the cheat sheet in 3.2. If an
   offset doesn't fit, stop and find out why; don't guess.
4. Read tables from the EXE (`NeResources::load_game_tables`, `read_words` for
   Data48). Never type a table in by hand.
5. Port in the EXE's order, including its quirks. Example: brewing takes the
   second herb by its old slot number even after the first herb is removed.
   Document quirks you keep.
6. Test against EXE-produced data where you can (`exile3.sav`, the Data
   segments), not just the engine's own output.
7. Update `docs/specials.md` (the relevant section plus "Known
   approximations") in the same change.
8. Build and run: `cmake --build build -j8 && ./build/test_exile3 EXILE3`.

### 3.2 Offset cheat sheet (all checked against the EXE)

**Segments:** selector `0x1000 + (segnum − 1) × 8`. Data48 = `1178` (DS),
party record = `1158:0000`, current town data = `1160:0000`, Data39 = `1130`,
Data38 = master items, Data32 = `10f8`.

**PC records:** PC `p` is at `1158:0x8526 + p × 0x722`, so Ghidra writes
`p * 0x722 + -0x7ada`.

| PC offset | Field |
|---|---|
| `+0` | main_status |
| `+0x16` | skills[19] (Str 0, Dex 1, Int 2 … Alchemy 12, Item Lore 13, Disarm 14, Luck 18) |
| `+0x52` | max health |
| `+0x54` | current health |
| `+0x5e` | level |
| `+0x60` | status[15] (poison 2, disease 7, dumbfound 9, paralysis 12) |
| `+0x7e + i × 0x3f` | items[24] |
| `+0x666 + i` | equipped flags (Ghidra writes `-0x7474`) |
| `+0x70c` | traits[16] (2 = Int+1, 4 = trap skill, 9 = Strong Back, 15 = Frail) |

**Item record (63 bytes):** 0..1 variety, 2..3 level or amount word (gold and
food), 7 charges, 9 graphic, 10 ability (also the herb/class matched by
`FUN_1070_06f4`), 13..14 value, 15 identified, 16 property, 17 magic,
18 contained, 19 weight, 23 name, 48 short name. Variety 3 = gold, 11 = food,
4 = bow, 7 = potion, 21 = herb/misc.

**Party record:**

| Offset | Field |
|---|---|
| `0x84` | stuff_done (10 bytes per row) |
| `0xc64..0xc67` | split party |
| `0xc7f` | halve monster health |
| `0x12e2/3` | outdoor view corner |
| `0x1416 + s × 0x1594` | creature_save slot s (town number at `+0x1590`, hostile at `+0x1592`) |
| `0x6a66/0x6a68` | boat / horses |
| `0x6ccc` | merchant lists |
| `0x7922 + 2t` | town kill counts |
| `0x7d1a + tip` | help-tip flags |
| `0x831c` | next town-memory slot |
| `0x831e + r` | known alchemy recipes |
| `0x832f` | jobs |

**Creature record (`0x5c` bytes, town data `0x1427 + m × 0x5c`):**

| Offset | Field |
|---|---|
| `+0` | active |
| `+2` | attitude |
| `+4` | species |
| `+5/6` | location |
| `+7` | monster record, `0x44` bytes from `FUN_1090_0000`: `+1` level, `+2` health, `+4` max, `+0x14` type, `+0x1a` treasure, `+0x41` immunity bits, `+0x42/43` width/height |
| `+0x4b` | mobile |
| `+0x4c` | summoned |
| `+0x4e` | 14-byte start record (`+0x53` time flag … `+0x56` group, `+0x57` kill flag) |

**Data39 columns:** 200 bytes or 200 words each, indexed by species; see
`Engine::build_monster_record`.

### 3.3 Tools

Small Python NE parsers have been used in every session. They live in session
scratchpads, which get cleared, so rebuild them when needed (about 50 lines):

* Read the NE header at `e_lfanew` (`0x3c`): segment table (`+0x22`), segment
  count (`+0x1c`), alignment shift (`+0x32`).
* A segment's bytes start at `offset << align`. If flag `0x100` is set, the
  relocation table follows the segment data: a count, then 8-byte entries
  `(addr_type, rel_type, offset, a, b)`. For non-additive entries, follow the
  chain through the segment words until `0xffff`.
* Disassemble with `objdump -D -b binary -mi8086 --start-address=… --stop-address=…`
  and print the relocation target beside each instruction. That's how you
  recover `lcall` targets and segment-relative data references.
* An "xref" helper that lists every relocation pointing at a given
  `segment:offset` finds the callers of a function.

Headless harness: link a 10-line `main()` against `build/libexile3_lib.a` with
`-std=c++20 $(pkg-config --cflags --libs sdl2 SDL2_mixer SDL2_ttf)` and run it
with `SDL_VIDEODRIVER=dummy`. `Engine::save_screenshot` renders a frame.

### 3.4 Conventions

* Comment each ported function with the EXE function and address range.
* Use `get_ran`, not `rng_()`, in ported code.
* Use the `test_*` hooks in `engine.hpp` for tests, and keep them small.
* The working tree may hold other sessions' uncommitted work: commit only
  files you changed.
* **Remembered towns now restore their creatures.** Tests that need a fresh
  load of a town that is in a memory slot (the shipped save remembers towns 21,
  44, 80 and 45) must call `test_forget_town(t)` first. That's what the EXE
  does to forget a town (it writes 200 to the slot's town word).

---

## 4. What's still open

* **Typed PC damage** (`FUN_10b0_9676`) and deaths (`FUN_10b0_9e2d`) are now
  ported as `Engine::damage_pc` / `kill_pc`; the ported specials and the
  engine's monster attacks and terrain hazards use them, and the engine now
  treats a PC at 0 health as alive, as the EXE does (see `docs/specials.md`).
* **Fresh town load** (`FUN_10d8_0107`): it also drops creatures whose start
  square is outside the town rectangle (`FUN_1080_02e9`, for both fresh and
  restored loads), and runs `FUN_1080_0fee` for wide creatures and the
  start-species `M`/`{` check. None of these are ported.
* **Town presets:** preset `+4` goes into item byte 10 (ability) for items
  other than gold and food, and sets byte 17 (magic) when it's under `0xa0`.
  The engine doesn't do this. Preset `+6` → charges also needs checking.
* **One outdoor special** (`src/engine_outdoor.cpp:1291`) adds dumbfounding
  directly. *(Done: the EXE calls `FUN_10b0_16e6` there, and `FUN_10b0_183a`
  in sectors 54 and 81; the engine now uses `dumbfound_pc` / `disease_pc`.)*
* **The disease roll** (`FUN_10b0_183a`) isn't ported.
* **Monster XP** in `deal_damage_to_monster` is invented (`max(5, lvl × 6)`).
  The EXE uses `FUN_10b0_20b5(pc, level × 2)` and the party share in
  `FUN_10c0_5051`.
* **Roadmap Phase 3+** is untouched. Treat the ✅ marks on Phases 1 and 2 as
  "ported, with the approximations listed in `docs/specials.md`", not as exact.

---

## 5. Checklist before you commit

* [ ] Every constant and offset traced to disassembly or an EXE data table
* [ ] No invented fallbacks, or each one documented as an approximation
* [ ] RNG calls go through `get_ran`, in the EXE's order
* [ ] At least one test checks against EXE-produced data, not only a round-trip
* [ ] `docs/specials.md` updated in the same change
* [ ] `./build/test_exile3 EXILE3` passes
* [ ] Commit message and roadmap claim no more than what's verified
