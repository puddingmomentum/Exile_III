# Exile III: Ruined World — C++20 / SDL2 Engine (v1.0)

A clean-room **C++20 / SDL2** re-implementation of Spiderweb Software's *Exile III: Ruined World* (1997, Win16), loading all original game data, graphics, fonts, strings, and sound effects directly from an existing `EXILE3/` installation at runtime.

> **Note:** No copyrighted game assets or binaries are embedded in the C++ source. You must supply your own `EXILE3/` directory containing `EXILE3.EXE`, `OUTDOOR.DAT`, `TOWN.DAT`, `MAIDWORD.TTF`, and the `.BMP` sheets.

---

## Features

- **Authentic Runtime Data Loading**
  - Direct Win16 NE resource reader (`src/ne_resources.cpp`) loading all `12,472` `RT_STRING` entries, all `624` dialog templates, `100` `TYPE_100` WAV SFX, and `Data33`/`Data38`/`Data39`/`Data48` game tables (`terrain_pic`, `terrain_blocked`, `415` master items, `200` monster definitions including attack dice, caster levels, poison, and breath weapons).
  - Full `OUTDOOR.DAT` (`9×10` = `90` sectors, `95` town entrances, road signs, wandering monster tables) and `TOWN.DAT` (`120` playable towns: 40 large 64×64, 40 medium 48×48, 40 small 32×32, preset items, signs, specials, lighting bitmaps).
  - **Lossless `.SAV` compatibility** (`210,745` bytes exact): reads and writes party gold/food/age, `stuff_done[300][10]`, `spec_items[55]`, `boats[30]`, `horses[30]`, `out_c[10]`, `out_explored` (`96×96`), all 6 PCs (stats, skills, statuses, 24 items, equipment/identified/cursed/bonus flags, 62 Mage & 62 Priest spells), and active town monsters/items — plus fresh `.SAV` synthesis for brand-new parties.
- **Overworld & Town Exploration**
  - Authentic 9×9 viewport with `TER1–5.BMP`, animated `TERANIM.BMP`, line-of-sight (`can_see`), town lighting (`pt_in_light`), outdoor Day/Night cycle (`Dawn` / `Day` / `Dusk` / `Night`), and persistent fog-of-war automap (`M`).
  - Roving outdoor monster groups launching 32×32 tactical ambush arenas, boardable Boats & Horses (`MIXED.BMP`), shoreline boat-to-town entry, directional town-border exits, and outdoor road signs.
  - Doors, locked doors (Lockpicking rolls), portcullises, levers, secret passages, searchable containers (`[NY]` property theft → Town Hostility), trapped chests/doors (Disarm Traps), floor hazards (lava/swamp/pits), magic barriers, and portals.
- **Tactical Combat, Magic & RPG Systems**
  - Split-party tactical combat (`B`, 6 PCs with AP), exact weapon skill matching (Edged/Pole/Bashing/Thrown/Archery), deferred projectile impact VFX (`MISSILES.BMP`), 8-frame spell bursts & persistent floor fields (`FIELDS.BMP`: webs, fire walls, ice walls, force barriers, blood, scorch), and floating combat numbers.
  - **All 62 Mage & 62 Priest spells** loaded from each PC's learned spell flags, interactive viewport targeting cursor (single-target & 3×3 AoE), allied summoning (`Summon Beast`, `Weak Summoning`, `Major Summoning`, `Summon Spirit`), `Remove Curse`, `Identify`, and `True Sight` / `Magic Map`.
  - Monster AI with ranged/magic attacks, enemy Priest healing, enemy Mage `Web`/`Slow`, `Data39` breath weapons, poison-on-hit, low-HP fleeing, Undead 2× `Turn Undead` vulnerability, and Slime splitting.
  - NPC Dialogue (`TALKPORT.BMP` + `36000+` personality blocks) with SDF-conditional branching, `"Ask About"` keyword search (`A`), the EXE's talk specials (nodes 100–170), Buy/Sell Shops, Inns, Temple Healers, Identifiers, Spell Trainers, and Boat/Horse Vendors.
  - Party Creator (`N`), Save/Load Slot Manager (`F2`/`F9`), Character Sheet (`X`), Alchemy (`Y`), Item Info/Identify/Enchant/Transfer (`I`), interactive Usable Special Quest Items (`Spec`), Jobs list (`Jobs`, from the party's EXE job records), and Settings (`F10`).

---

## Building & Testing

### Requirements (Debian / Ubuntu)
```bash
sudo apt install cmake g++ pkg-config libsdl2-dev libsdl2-ttf-dev libsdl2-mixer-dev
```

### Build
```bash
cmake -S . -B build
cmake --build build -j
```

### Run Automated Test Suite (CTest)
```bash
ctest --test-dir build --output-on-failure -V
```

### Run the Game
```bash
./build/exile3 --data EXILE3
```

### CLI Options
- `--data DIR` — Path to the `EXILE3/` directory (default: `EXILE3`)
- `--save FILE.SAV` — Launch directly into a specific save file
- `--town N` — Start in town `0..119` (e.g., `--town 0` for Krizsan)
- `--new-party` — Launch directly into the Party Creator
- `--combat` / `--spells` / `--talk` / `--charsheet` — Open specific UI/mode on launch
- `--screenshot FILE.bmp` — Render a headless frame and save BMP
- `--test-save FILE.SAV` — Verify lossless `.SAV` write-back
- `--check` — Print loaded asset/data summary and exit

---

## Controls

| Action | Key / Mouse |
| :--- | :--- |
| Move / Bump / Attack / Talk | `Arrows` / `WASD` / `QEZC` / `Numpad` / **Left-Click viewport** |
| Look / Inspect Tile | **Right-Click viewport** |
| Wait / Pass Turn | `.` or `Enter` (or click center tile) |
| Toggle Tactical Combat | `B` (or toolbar sword icon) |
| Fire Ranged at Nearest | `Space` |
| Spellbook (Mage / Priest) | `P` (or toolbar flame / ankh icons; `Tab` switches tab) |
| Talk to Adjacent NPC | `T` (inside dialogue: `A` to type any keyword) |
| Operate Door / Lever / Chest | `O` |
| Search Secrets / Dismount | `U` (or toolbar eye icon) |
| Pick Up Ground Item | `G` (or toolbar hand icon) |
| Camp / Rest (-6 food) | `R` |
| Character Sheet (Spend Skill Pts) | `X` (or click PC portrait) |
| Alchemy Brewing | `Y` |
| Item Info / Identify / Enchant / Give | `I` or `Shift+Click` / `Middle-Click` inventory item |
| Select / Reorder Party Members | `1–6` or Left-Click PC row (**Right-Click** PC row to swap) |
| Automap (Fog of War) | `M` |
| Save / Load Slot Menu | `F2` (Save) / `F9` (Load) / `F5–F8` (Quick Load) |
| Settings / Fullscreen / Help | `F10` (Settings) / `F11` (Fullscreen) / `H` or `?` (Help) |
| Debug Toggles | `L` (Light), `V` (Full Vis), `N` (No-Clip), `K` (Mute SFX) |

---

## Architecture

- `src/ne_resources.{hpp,cpp}` — Win16 NE executable parser (`RT_STRING`, `TYPE_100` WAVs, `Data33/38/39/48` binary tables)
- `src/world_data.{hpp,cpp}` — `OUTDOOR.DAT`, `TOWN.DAT`, and lossless `.SAV` reader/writer
- `src/specials.{hpp,cpp}` — Special-encounter dispatch rules and text lookups recovered from `EXILE3.EXE`
- `src/assets.{hpp,cpp}` — SDL2 BMP texture atlas loader, `MAIDWORD.TTF`, and `SDL2_mixer` WAV audio
- `src/engine.hpp` & `src/engine_internal.hpp` — Core engine state & shared inline helpers
- `src/engine_core.cpp` — Lifecycle, menus, party creator, save/load, settings, input loop
- `src/engine_world.cpp` — Movement, LOS/lighting, Day/Night, fog-of-war, hazards, traps, containers, vehicles, outdoor encounters, alchemy, items
- `src/engine_talk.cpp` — SDF-branching dialogue, `"Ask About"`, shops, spell trainers, town hostility (talk specials 100–170 are in `engine_specials.cpp`)
- `src/engine_combat.cpp` — Tactical combat, AP, spells, targeting, summoning, monster AI, breath weapons, VFX, floating text
- `src/engine_render.cpp` — SDL2 rendering for viewport, HUD, automap, and all overlays
- `src/engine_specials.cpp` — Per-town special handlers ported from `EXILE3.EXE` (see `docs/specials.md`)
- `tests/test_exile3.cpp` — CTest regression suite
- `docs/specials.md` — How Exile III's special encounters are coded in the EXE, and the porting status of each handler
- `ghidra/export/` (untracked) — Recovered Win16 function index, strings, and decompiled reference from `EXILE3.EXE`
