# Special encounters: porting reference

Exile III has **no special-node scripts in its data files**. `TOWN.DAT` and
`OUTDOOR.DAT` store only `(location, id)` pairs (40 per town, 18 per outdoor
sector). What an id does is compiled into `EXILE3.EXE`. This document maps that
code so it can be ported handler by handler.

Function names (`FUN_seg_off`) and segment files (`CodeN`) refer to the Ghidra
export in `ghidra/export/decompiled/`. That folder isn't in git; regenerate it
from your own `EXILE3.EXE`.

## What the engine does today

| Piece | Where | Status |
|---|---|---|
| Generic dispatch rules (below) | `src/specials.{hpp,cpp}` | Done, used for all towns and sectors |
| Text-only specials (583 in the maps: 490 town, 93 outdoor) | `Engine::check_special_encounter` | Done |
| EXE dialog templates + button captions | `NeResources::read_dialog`, `load_button_labels` | Done (624/624 parse) |
| Running an EXE dialog (`FUN_1070_31cd`) | `Engine::run_exe_dialog` | Done for 1-, 2- and 3-button dialogs (3 buttons as two chained choices) |
| Per-town scripted handlers | `src/engine_specials.cpp` | 16 handlers ported (towns 0–3, 21, 23–25, 27, 29, 31, 38, 41, 44, 45, 60, 63, 64, 103); 85 to go |
| Per-sector outdoor handlers | `src/engine_outdoor.cpp` | All four ported (sectors 0–89), as coroutines (`src/exe_task.hpp`) |

Scripted ids with no ported handler do nothing. Every bespoke town special that
was written for this project has now been replaced by its EXE handler.

The plague and quest systems that were invented for this project are gone too;
the sections below describe what replaced them.

## Plagues

Town entry (`FUN_10d8_0107`, Code28) redirects towns 0, 4, 8, 12 and 16 to
`town + stage`, where stage counts the plague's stage days D (table below) for
which `FUN_10d0_54b8(D, plague)` holds: `today >= D + 20` and the plague's stop
day `>= D + 20`. Stop days are 16-bit at party `+ 0x84fd + 2 × plague`, 30000
for a new party (Code23), so a plague worsens until it is stopped and then stays
at the stage it had reached. Horses kept in the town move to the version shown.
Entering town 12 also sets `stuff_done[12][9]` to 1 while it is below 2.

| Plague | Town | Stage days |
|---|---|---|
| 0 | 0 Krizsan | 10, 25, 55 |
| 1 | 4 | 50, 70, 105 |
| 2 | 8 | 95, 130, 170 |
| 3 | 12 | 120, 165, 210 |
| 4 | 16 | 140, 200, 250 |

What stops each plague: plague 0 the slime creator's death (kill flag 201),
plague 1 Filth Factory special 2, plague 2 Barrier Cavern (town 103) special 1,
plague 3 the golem controller's death (kill flag 9, group 60), plague 4 Tower of
Magi upper special 2.

## Special deaths (`FUN_10c0_5051`)

After setting a creature's kill flag, the death routine jumps on creature byte 9
through the table at CS:57e2: 8 and 9 check byte 8 (dialogs, XP, plot bytes; group
60 with flag 9 stops plague 3); 200..210 are one-off events (201 stops plague 0,
206 kills the party, 207 rouses the town, 209/210 empty the level after three
deaths). Ported in `Engine::special_death`.

## Talk specials (`FUN_1020_2eb0`)

Talk nodes of type 100..170 run a switch compiled into the EXE: each case picks
one or two responses from string list 15 (`4500 + n`) and may pay gold, sell
horses (sets a horse's property byte to 0), teach spells, take items by class
(byte 10 of the item record, `FUN_1070_079e`), give master items, add jobs and
move the plot bytes. Ported in `Engine::talk_special`. The Jobs window lists
party `+ 0x7bb2` (job n is string list 17 `5100 + n`, its day at `+ 0x7c2a`).

The real plot lives in the party bytes `0xc82..0xc9f`: events elsewhere set a byte
to 1, Anaximander's briefing (`FUN_1078_0ee6`) moves it to 2, and talk node 101
rewards it (3).

## Generic rules (both dispatchers)

Town dispatcher `FUN_10c0_0000` and outdoor dispatcher `FUN_10c0_0c97` (both in Code25):

| Special id | Effect |
|---|---|
| 0, 50–59 | Nothing |
| 1–49, 60–99 | Per-map scripted handler |
| 100–199 | Show text `(list, id − 100)` |
| ≥ 200 | Show text `(list, id − 200)` then `(list, id − 199)` |

* A text special is erased after it fires (one-shot), unless the party is in
  combat or the special sits on special terrain (town terrain ≥ 237, outdoor ≥ 209).
* Town ids 0–9 are skipped while `stuff_done[town][id] == 20`.
* Before calling a scripted handler the game shows help tip 54 once (`FUN_1008_38d6`).
  The engine doesn't do this yet.

**Text lists.** EXE string list `L`, index `I` is `RT_STRING` id `L * 300 + I`.

* Town list: towns 0–19 → `(t − t % 4) / 5 + 52`; towns 20–39 → `t / 5 + 52`;
  towns 40 and up → `(t − 40) / 10 + 60`.
* Outdoor list: `sector / 10 + 80`, where `sector = sector_y * 9 + sector_x`.

## Reading the decompiled handlers

**Data segment layout.** The party record starts at `DS:0`:

| DS offset | Meaning |
|---|---|
| `0x0004` | gold (long) |
| `0x0008` | food (long) |
| `0x000c` | special items |
| `0x0084`–`0x0c3b` | `stuff_done[300][10]`: `cRam1158XXXX` is `stuff_done[(X − 0x84) / 10][(X − 0x84) % 10]` |
| `DAT_1160_0000` | current town number |

So `cRam11580085 = 0x14` means `stuff_done[0][1] = 20`, and the pointer argument
`DAT_1160_0000 * 10 + param_2 + 0x84` is `&stuff_done[town][special_id]`.
Writing 20 into a flag is the game's standard "done / disabled" marker.

**Dropped arguments.** When Ghidra drops a call's arguments, disassemble the raw
segment: `objdump -D -b binary -m i8086 --start-address=<seg file offset + func offset>`
on `EXILE3.EXE` (segment file offsets are in each decompiled file's header). Borland
pushes arguments right to left, so the pushes before each `lcall` read backwards.

**Town level.** `DS 1160:0002` is the town's level, `atoi` of RT_STRING
`30002 + 20 × town` (the string after the town's name), clamped to 0..150.

**Creature starts.** Bytes 8 and 9 of each 14-byte creature start (record
+ 0x56/0x57 in a save): group 200..204 waits hidden until `FUN_1090_4053`; otherwise,
if byte 8 or 9 is set and byte 9 < 10, killing the creature sets
`stuff_done[b8][b9] = 1`, and it stays dead on later visits (Code28, Code5).

**Time flags.** When a town loads fresh, creature start byte 5 decides whether
each creature is there. With `T` = bytes 10..11 and the event
`FUN_10d0_54b8(T % 1000, T / 1000)`: 1 = only once the event has happened, 2 = gone
once it has, 3 = turns hostile and becomes species byte 6 once it has, 4/5/6 = only
while `(age / 1000) % 3 + 4` equals the flag, 7 = absent while today < stop day
`[T / 1000]`, 8 = absent once today > it, 9 = only once the town is "chopped" (town
header + 0/+2, none of the 120 standard towns uses it). A town then empties of
everyone not kept (hostiles once chopped, flag-9 creatures) when it is chopped, when
its kill count (party + 0x7922 + 2 × town, counted per death) passes its limit
(header + 0x34e, e.g. 100 in the Goblin Lair), or when a plot flag for towns 22, 23,
36, 46, 50, 52 or 90 is set. `Engine::apply_creature_start_rules`.

**Special items** are 16-bit counts, item k at party + `0x0c + 2k`.

**Calling convention.** Ghidra mis-reads Win16 far calls: the first argument
it shows is usually the caller's code segment (`0x1078`, `0x10e0`, …), and
near-pointer + `0x1158` pairs are one far pointer into DS. Some stack arguments
are dropped altogether (for example `FUN_10e0_0097`'s dialog id and the trap
type passed to `FUN_10e0_03ae`); check the disassembly for those.

**Dialogs.** Exile's dialog resources are Win16 `DLGTEMPLATE`s whose control
text is either display text or a code `A_B`:

* `0_B` / `1_B`: a button with caption `B` (`1_` is the default button).
  Captions are the NUL-separated table at the start of code segment 6
  (9 = Leave, 51 = Take, 63 = OK, 70 = Flee, 71 = Onward, 88 = Pull, …).
* `5_N`: a picture.

`FUN_1070_31cd(id)` returns the control id of the pressed button. In two-button
dialogs control 1 is the refusal ("Leave"/"Flee") and control 2 the action.

## Helper catalogue

Confidence: **high** = body read and matches its uses; **likely** = inferred from uses.

| Function | Uses* | Meaning | Confidence |
|---|---|---|---|
| `FUN_1008_37de(list, idx, pic)` | 553 | Show one text block | high |
| `FUN_1008_3812(list, i1, list, i2, pic)` | 57 | Show two text blocks | high |
| `FUN_1070_31cd(dialog_id)` | 145 | Run dialog resource, return button control id | high |
| `FUN_10e0_0097(dialog_id)` | 348 | Yes/No dialog: true if button > 1 | high |
| `FUN_10e0_0044(i1, i2, list, pic, flag*)` | 66 | One-time message: if `*flag == 0`, set 20 and show | high |
| `FUN_10e0_00ec(item, flag*, dialog, code)` | 99 | One-time treasure dialog. `item` is a master item (given unless `code` is 300–999); `code` 1000–1999 adds food, 2000–2999 gold, 300–399 special item `code − 300` (refused if already held). Sets `*flag = 20` | high |
| `FUN_10e0_03ae(who, flag*, dialog, type)` | 36 | Trap dialog (Flee/Onward), sets `*flag = 20`, then a disarm roll and the effect. See "Traps" below. `who == 7` asks which PC | high |
| `FUN_1070_05e6(amount)` | – | Give gold | high |
| `FUN_1070_0623(amount)` | – | Take gold if the party has enough, returns success | high |
| `FUN_10b0_958e(amount, type)` | 34 | Damage every living PC | high |
| `FUN_10b0_9676(pc, amount, type)` | – | Damage one PC | likely |
| `FUN_1080_1b76(x, y, terrain)` | 180 | Set terrain at (x, y) | high |
| `FUN_10e0_07b7(id)` | 102 | Location of special `id` in the current town | high |
| `FUN_10c0_4a61(town, x, y)` | 138 | Move the party to another town at (x, y) | likely |
| `FUN_10c0_46a4(x, y, mode)` | 46 | Move the party within the current town | likely |
| `FUN_10c0_443a(…, flag*, group)` | 122 | Outdoor: one-time fight with wandering group | likely |
| `FUN_10d0_4c8d(str)` | 69 | Add a line to the message log | likely |
| `FUN_1008_386f(i1, i2)` | 34 | Anaximander's briefing: text `(14, i1)` then `(14, i2)` if `i2 > 0` | high |
| `FUN_1008_3780(job)` | – | Add a job: first free byte of party + 0x7bb2[120], day at + 0x7c2a + 2i | high |
| `FUN_1008_40cb(board)` / `FUN_1008_3e97(item)` | – | Job board dialog 0x3bf / its button handler (take an offer); see Shops → The job boards | high |
| `FUN_10d0_2540(job, buf, &pay, active)` | – | Text and pay of a 12-byte job board record | high |
| `FUN_10e0_09e5(loc)` | 6 | Lever dialog 1020; flips terrain 243 ↔ 244 at loc; returns 0 (left alone), 1 (now 243) or 2 | high |
| `FUN_1090_4053(group, attitude)` | 10 | Creatures with start byte 8 == group appear (group cleared, attitude set) | high |
| `FUN_1080_1b1f(x, y, a, b)` | 10 | Swap terrain a ↔ b at (x, y) | high |
| `FUN_10b0_302f()` | 5 | Party total of skill 11 (Mage Lore) | high |
| `FUN_10b0_366a(code)` | 6 | Whole party learns a spell: 0..61 mage (PC + 0x6bc), 100..161 priest (PC + 0x67e) | high |
| `FUN_10b0_1509(n)` / `FUN_10b0_1fb3(n)` | – | Heal / restore SP of each living PC, capped at max | high |
| `FUN_10b0_1ff2(n)` | – | Award experience to each living PC (`FUN_10b0_20b5`) | likely |
| `FUN_10b0_95db(status)` | – | Set every living PC's main status (2 = dead) | high |
| `FUN_1040_2c2d(cx, cy, x, y)` | 4 | Set the outdoor position (sector cx, cy, offset x, y) | high |
| `FUN_10e0_0806` / `FUN_10e0_0907` | – | Send one PC on alone (party + 0xc64..0xc67) / bring the party back together | likely |
| `FUN_1018_99f2(loc, n)` | 3 | Explosion at loc: `FUN_1018_9a2b` with the 3×3 pattern at Data32 `0x736` and effect `n + 50` (`get_ran(n, 1, 6)` fire damage) | high |

\* Call counts across the special handlers (Code16/18/21/22/24).

## Outdoor handlers

`FUN_10c0_0c97` picks the handler by sector index:

| Sectors | Handler | File |
|---|---|---|
| 0–20 | `FUN_10a0_0062` | Code21 |
| 21–44 | `FUN_10a0_1595` | Code21 |
| 45–79 | `FUN_10a8_0100` | Code22 |
| 80–89 | `FUN_10a8_2acc` | Code22 |

Each one switches on sector, then on special id.

Each returns 1 to let the party onto the square and 0 to refuse it; the engine
has already moved the party, so refusing steps it back (`block_outdoor_move`),
or sets where it returns to if a fight has started. A ferry or other move
(`FUN_10c0_4652`) followed by a 0 keeps the new position.

Notes from porting them:

* `FUN_10c0_443a` called several times by one special (sectors 10, 51, 66, 67,
  88) adds each group to the same fight.
* Sector 86's handler is a jump table at `10a8:3ac3` that Ghidra doesn't
  decompile (ids 1, 2, 14, 15, 20, 21); it was read from the disassembly.
* `FUN_10b0_a3e3` / `FUN_10b0_a395` count living PCs with trait byte 6 / 5.
  `FUN_10b0_183a` raises disease (status 7) and `FUN_10b0_16e6` dumbfounding
  (status 9), each capped at 8. `Engine::dumbfound_pc` ports `16e6`: a roll
  `get_ran(1, 0, 90)` (10 less with an equipped ability-75 item, "Ring of Will
  glows.") under the PC's level takes 2 off the amount; nothing left means
  "saved". The disease roll isn't ported.
* Terrain changes and moves use coordinates in the EXE's 96×96 view (two by two
  sectors, corner (cx, cy) at party `+ 0x12e2`). After each outdoor move
  (`FUN_1010_7169`, 1010:7232) the view shifts by one sector, judged from the
  new view-local position: west if x < 6 and 0 < cx < 7, east if x > 90 and
  cx < 5, north if y < 6 and cy > 0, south if y > 90 and cy < 8. The shareware
  EXE refuses to go north while cy < 6 unless registered (`DAT_1178_3d3c`: "You
  need to be registered to go farther north."); the engine plays the
  registered game. `Engine::update_outdoor_view_corner` follows these rules.
  Outdoor terrain changes last until the game closes (they aren't saved).
* Shops (`FUN_1020_0082`) use the EXE's stock; see "Shops" below.

## Town handlers

From the switch in `FUN_10c0_0000`. Towns above 119 aren't in `TOWN.DAT`'s
120 standard towns; where they come from is still to be worked out.

| Towns | Handler | File | Status |
|---|---|---|---|
| 0, 1, 2, 3 | `FUN_1078_0000` | Code16 | Ported |
| 4, 5, 6, 7 | `FUN_1078_01af` | Code16 |  |
| 8, 9, 10, 11 | `FUN_1078_2f0c` | Code16 |  |
| 12, 13, 14, 15 | `FUN_1078_0561` | Code16 |  |
| 16, 17, 18, 19 | `FUN_1078_07f1` | Code16 |  |
| 21 | `FUN_1078_0b66` | Code16 | Ported (Fort Emergence) |
| 22 | `FUN_1078_155e` | Code16 |  |
| 23 | `FUN_1078_19df` | Code16 | Ported (Slime Pit L2) |
| 24 | `FUN_1078_1e05` | Code16 | Ported (Tower of Magi) |
| 25 | `FUN_1078_222d` | Code16 | Ported (Tower of Magi (upper)) |
| 26 | `FUN_1078_259e` | Code16 |  |
| 27 | `FUN_1078_294f` | Code16 | Ported (Filth Factory L2) |
| 28 | `FUN_1078_3303` | Code16 |  |
| 29 | `FUN_1078_37c4` | Code16 | Ported (Under Castle Troglo) |
| 30 | `FUN_1078_3c6f` | Code16 |  |
| 31 | `FUN_1078_4089` | Code16 | Ported (Lower Caves of the Giants) |
| 32 | `FUN_1078_4491` | Code16 |  |
| 33 | `FUN_1078_45b8` | Code16 |  |
| 34 | `FUN_1078_4918` | Code16 |  |
| 35 | `FUN_1078_4a82` | Code16 |  |
| 36 | `FUN_1078_4cde` | Code16 |  |
| 37 | `FUN_1078_52ae` | Code16 |  |
| 38 | `FUN_1078_55ff` | Code16 | Ported (Keep of Rentar-Ihrno) |
| 40 | `FUN_1088_0000` | Code18 |  |
| 41 | `FUN_1088_0586` | Code18 | Ported (Ghikra) |
| 42 | `FUN_1088_08c7` | Code18 |  |
| 43 | `FUN_1088_0ab5` | Code18 |  |
| 44 | `FUN_1088_0305` | Code18 | Ported (Goblin Lair) |
| 45 | `FUN_1088_040d` | Code18 | Ported (Bandit Hideout) |
| 46 | `FUN_1088_0c28` | Code18 |  |
| 47 | `FUN_1088_0f24` | Code18 |  |
| 48 | `FUN_1088_1231` | Code18 |  |
| 49, 97 | `FUN_1088_1362` | Code18 |  |
| 50 | `FUN_1088_1807` | Code18 |  |
| 51 | `FUN_1088_1959` | Code18 |  |
| 52 | `FUN_1088_1b0d` | Code18 |  |
| 53 | `FUN_1088_1e4d` | Code18 |  |
| 54 | `FUN_1088_2248` | Code18 |  |
| 55 | `FUN_1088_1fe8` | Code18 |  |
| 56 | `FUN_1088_2f08` | Code18 |  |
| 57 | `FUN_1088_325a` | Code18 |  |
| 58 | `FUN_1088_2a45` | Code18 |  |
| 59 | `FUN_1088_2c12` | Code18 |  |
| 60 | `FUN_1088_4745` | Code18 | Ported (Tower of Shifting Floors L3) |
| 61 | `FUN_1088_4f13` | Code18 |  |
| 62 | `FUN_1088_5233` | Code18 |  |
| 63 | `FUN_1088_5402` | Code18 | Ported (New Factory) |
| 64 | `FUN_1088_56f5` | Code18 | Ported (Keep of Rentar-Ihrno L2) |
| 65 | `FUN_1088_58a1` | Code18 |  |
| 70 | `FUN_1088_3b05` | Code18 |  |
| 71 | `FUN_1088_3d98` | Code18 |  |
| 72 | `FUN_1088_488c` | Code18 |  |
| 73 | `FUN_1088_4ceb` | Code18 |  |
| 74 | `FUN_1088_34c3` | Code18 |  |
| 75 | `FUN_1088_3993` | Code18 |  |
| 76 | `FUN_1088_4188` | Code18 |  |
| 77 | `FUN_1088_4336` | Code18 |  |
| 78 | `FUN_1088_251e` | Code18 |  |
| 79 | `FUN_1088_2822` | Code18 |  |
| 80 | `FUN_10b8_0000` | Code24 |  |
| 81 | `FUN_10b8_02e2` | Code24 |  |
| 82 | `FUN_10b8_1169` | Code24 |  |
| 85 | `FUN_10b8_039c` | Code24 |  |
| 86 | `FUN_10b8_0117` | Code24 |  |
| 87 | `FUN_10b8_1097` | Code24 |  |
| 88 | `FUN_10b8_0608` | Code24 |  |
| 89 | `FUN_10b8_0856` | Code24 |  |
| 90 | `FUN_10b8_0b0c` | Code24 |  |
| 91 | `FUN_10b8_18cc` | Code24 |  |
| 92, 127, 129, 131, 132, 135 | `FUN_10b8_153b` | Code24 |  |
| 93 | `FUN_10b8_1bfa` | Code24 |  |
| 94 | `FUN_10b8_1d23` | Code24 |  |
| 96 | `FUN_10b8_1ae1` | Code24 |  |
| 98, 142, 143, 144, 145 | `FUN_10b8_1f49` | Code24 |  |
| 99 | `FUN_10b8_2220` | Code24 |  |
| 101 | `FUN_10b8_2848` | Code24 |  |
| 102 | `FUN_10b8_2a00` | Code24 |  |
| 103 | `FUN_10b8_2def` | Code24 | Ported (Barrier Cavern) |
| 104 | `FUN_10b8_3288` | Code24 |  |
| 105 | `FUN_10b8_3477` | Code24 |  |
| 106, 107 | `FUN_10b8_3941` | Code24 |  |
| 108 | `FUN_10b8_3e9d` | Code24 |  |
| 109 | `FUN_10b8_44ed` | Code24 |  |
| 110 | `FUN_10b8_4437` | Code24 |  |
| 111 | `FUN_10b8_46db` | Code24 |  |
| 121 | `FUN_10b8_0dc4` | Code24 |  |
| 122 | `FUN_10b8_0e93` | Code24 |  |
| 123 | `FUN_10b8_10eb` | Code24 |  |
| 124 | `FUN_10b8_0f46` | Code24 |  |
| 125 | `FUN_10b8_0ff1` | Code24 |  |
| 126 | `FUN_10b8_1341` | Code24 |  |
| 128, 156, 157, 158 | `FUN_10b8_3077` | Code24 |  |
| 133, 137, 147, 148, 149 | `FUN_10b8_2549` | Code24 |  |
| 138, 139, 140, 141 | `FUN_10b8_1dbe` | Code24 |  |
| 146 | `FUN_10b8_2761` | Code24 |  |
| 150, 151, 152, 153, 154, 155 | `FUN_10b8_2bf3` | Code24 |  |
| 159, 160, 161, 162 | `FUN_10b8_382d` | Code24 |  |
| 163, 171 | `FUN_10b8_3b6e` | Code24 |  |
| 164, 165, 166 | `FUN_10b8_3a04` | Code24 |  |
| 173 | `FUN_10b8_41f4` | Code24 |  |
| 174, 175, 176, 177 | `FUN_10b8_3fc5` | Code24 |  |

## Porting checklist (per handler)

1. Read the handler in the decompiled file. Turn `cRam1158XXXX` and pointer
   arguments into `sdf(row, col)` using the table above.
2. Dump the dialogs it uses (`NeResources::read_dialog`) to confirm which button
   control means "act".
3. Add `town_special_<name>(int sid)` to `src/engine_specials.cpp`, with a comment
   naming the EXE function, and route its towns in `run_ported_town_special`.
4. Delete any bespoke stand-in for that town in `Engine::run_town_special`.
5. Note anything approximated (unrecovered arguments) in a code comment.

## PC damage (`FUN_10b0_9676`) and death (`FUN_10b0_9e2d`)

`FUN_10b0_9676(pc, amount, type)` (`Engine::damage_pc`); `FUN_10b0_958e(amount,
type)` runs it on every living PC (`Engine::damage_party`). `type % 100` is the
kind; 30 and up is the same kind without the "takes" message.

| Kind | Meaning | Extra handling |
|---|---|---|
| 0 | weapon | armour (below) |
| 1 | fire | halved by status 5, an ability-`0x10` item, an ability-`0x7f` item; × 3/4 while party word `0x4c` > 0 |
| 2 | poison | halved by an ability-`0x7f` item |
| 3 | magic | halved by status 5 or an ability-2 item, and by an ability-`0x7f` item |
| 4 | (e.g. Slime Pit water) | none |
| 5 | cold | halved by status 5, an ability-`0x42` item, an ability-`0x7f` item |
| 6 / 7 | undead / demon | armour; halved by an ability-`0x30` / `0x32` item |
| 10 | unblockable | skips the reductions below |

Items count only when equipped (`FUN_1070_0681`). `chance[s]` is the table at
Data32 `+ 0` (20, 30, 40, 45, 50, 55, 60, 65, 69, 73, 77, 81, 84, 87, 90, 92,
94, 96, 97, 98, 99).

* Kinds 0, 6, 7: minus status 1 (clamped to −5..5). For each equipped armour
  piece (variety 12..17): minus `get_ran(1, 1, word at bytes 2..3)`; with
  protection p = byte 5, minus `get_ran(1, 1, p) + p / 2` if p > 0, or plus |p|
  if p < 0; minus 1 if `get_ran(1, 0, 100) < chance[Defence] − 20`. For every
  equipped item, minus `get_ran(1, 1, byte 6)` (plus `get_ran(1, 1, −byte 6)`
  when negative).
* Every kind but 10: −3 with party byte `0xc7f`, −1 with trait 1, −1 if
  `get_ran(1, 0, 100) < (chance[Luck] − 20) × 2`.
* Status 4 makes it 0. Nothing left: "No damage." (a miss sound for kinds 0, 6,
  7).
* A hit takes 1 off status 11, adds to the long at party `0x8316`, and lowers
  health. Damage beyond the PC's health leaves it at 0; damage to a PC already
  at 0 kills: "%s is killed." (`FUN_10b0_9e2d(pc, 2)`) or, over 25, "%s is
  obliterated." (3).

`FUN_10b0_9e2d(pc, how)` (`Engine::kill_pc`): 2 dead, 3 dust, 4 stone; +10
means no luck save. A PC with Luck survives at 0 if `get_ran(1, 0, 100) <
chance[Luck]` ("But you luck out!"). Otherwise an equipped ability-9 item (not
against stone) is used up: "Life saved!", +200 health. Otherwise the PC's items
are unequipped and, in town or combat, all of them drop where the PC stands
(with a blood or ash field), and `main_status = how`.

## Traps (`FUN_10e0_03ae`)

Type ≥ 20 is type − 20 at triple strength; type 0 picks 1..4 at random; 5 and 6
do nothing. Disarm (10e0:0482): `Disarm Traps + Luck / 2 + 3 − level / 10 +
2 × b`, where b is the Dex bonus (`FUN_10b0_87af(pc, 1)`, table Data48 `0x24c8`)
plus 2 with an equipped ability-61 item (`FUN_1070_0681`), clamped to 0..20,
indexes the table at DS 1178:3cd8
(5, 30, 35, 42, 48, 55, 63, 69, 75, 77, 78, 80, 82, 84, 86, 88, 90, 92, 94, 96, 98);
the trap is disarmed if that beats a 0..100 roll (−6 without PC trait 4, +10 for
types 8 and 11). Effects: 1 = (level/14 + 2)d10 to the PC, 2 = poison the PC
(level/14 + 3), 3 = poison everyone (level/14 + 2), 4 = (level/13 + 3)d8 to
everyone, 7 = −40 XP, 8 = wake the town, 9 = 15d8 to everyone, 10 =
`FUN_10b0_16e6(pc, 2)` (dumbfounding) on everyone, 11 = town turns hostile.

## Known approximations in ported code

* Traps: the EXE asks which PC springs a `who == 7` trap; the active PC does.
* `FUN_1018_99f2` (`Engine::area_blast`) and the monster spells' areas go
  through `FUN_1018_9a2b` (`Engine::pattern_effect`): cells are masked when the
  obscurity summed along the line from the centre is exactly 5
  (`FUN_1080_0459` mode 0) and effects land only on cells of obscurity < 5,
  but the line walk is the engine's own. Creature damage there, in
  Shockwave and everywhere else goes through `FUN_10c0_4af4` (see PC melee);
  creature web, curse and sleep go through the EXE's status routines (see
  the monster turn).
* `FUN_10b0_9676` (`Engine::damage_pc`) leaves out the combat parry word
  (DS `0x4972 + 2 × pc`) and the accumulate-only mode (DS `0x3d59`) used while
  a spell's area is drawn.
* Monster attacks go through `damage_pc` with the EXE's kinds: melee is kind 0,
  6 for undead (m_type 7, Data39 `0xa28`) or 7 for demons (m_type 8), + 30
  (`FUN_1018_60ff` at 1018:638b). Missiles, rays, breath and spells are the
  EXE's (below).
* Monster ranged attacks (`FUN_1018_4929`, the monster's turn). With the
  target in sight both ways (`FUN_1080_1187` / `12c9`: obscurity sum < 5),
  in this order, the first that happens is the monster's action:
  1. Breath (monster record `+ 0x19`, Data39 `0xd48`) if
     `get_ran(1, 1, 8) < 4` within distance 7 (`FUN_1080_0000`, whole-number
     Euclidean): `FUN_1018_78ca` (`Engine::monster_breathe`). The value b
     gives the type b / 10 (Data48 `0x86c`: kind 1 fire, 5 cold, 3 magic;
     missile graphic at `0x872`) and the strength `get_ran(n + 2, 1, 8)`,
     n = Data48 `0x878`[b % 10] (0, 1, 2, 3, 4, 5, 7, 10, 17, 23). Outside
     combat (game mode < 10) it does a third. It lands on the target square
     (`FUN_1018_a7f9`) as `FUN_10b0_9676` of that kind. "<monster> breathes."
  2. Mage spells (Data39 `0xbb8` > 0) when `get_ran(1, 1, 10) <` 9 (6 if
     also a priest), then priest spells (`0xc80` > 0) when
     `get_ran(1, 1, 8) < 7`. Next to the target, 1 in 3
     (`get_ran(1, 0, 2) == 2`) the monster doesn't cast unless its level is
     over 9 (a mage also if its species is `0xa0` or more). It casts within
     distance 10: `FUN_1018_7a51` / `888e` (`Engine::monster_cast`; see
     "Monster spells" below). Trying is the monster's action, whatever happens.
  3. The special ability a (record `+ 0x1b`) if Data32 `0x66`[a] (range) > 0,
     `get_ran(1, 1, 8) <` Data32 `0xb6`[a], within range, and either not next
     to the target or a > 7 other than `0x14` and `0x21`:
     `FUN_1018_6e1a` (`Engine::monster_ranged`).
  4. Melee (`FUN_1018_60ff`) next to the target.

  | Ability | Range / chance | `FUN_1018_6e1a` effect |
  |---|---|---|
  | 1, 2, `0x14` | 6, 8, 10 / 5, 7, 8 in 8 | "Shoots at %s." missile |
  | 3 | 8 / 6 | "Throws spear at %s." missile |
  | 4, 5, 6 | 10 / 6, 5, 5 | "Throws rock at %s." missile |
  | 7 | 8 / 6 | "Throws razordisk at %s." missile |
  | `0x22` | 9 / 6 | "Fires spines at %s." missile |
  | 8 | 6 / 6 | "Gazes at %s.": `get_ran(1, 0, 20)` + level / 4 + status 1 (20 with an equipped ability-25 item); over 14 "%s resists.", else "%s is turned to stone." (`FUN_10b0_9e2d(pc, 4)`) |
  | 9 | 8 / 6 | a PC with under 4 spell points gives way to the first of 8 picks `get_ran(1, 0, 5)` alive with over 4, in sight and within 8; "Drains %s.", spell points / 2 |
  | 10 | 6 / 6 | "Hits %s with heat ray.": `get_ran(7, 1, 6)` fire |
  | `0x0e` | 6 / 4 | "Breathes on %s.": stinking cloud on the target (`FUN_1018_d1e1`): PCs on it cursed by `get_ran(1, 1, 2)` (`FUN_10b0_1606`, status 1 down to −8) |
  | `0x13` | 4 / 4 | "Throws web at %s.": web (`FUN_1018_d2d2`), webs + 3 |
  | `0x20` | 8 / 7 | "Gorgon breathes.": the 9×9 pattern at Data32 `0x7da` (a 5×5 with the corners cut), centred on the target and masked as blasts are (`FUN_1018_9a2b` code 12), makes sleep fields (`FUN_1018_d396`): `FUN_10b0_19dd(pc, 3, sleep, 0)` |
  | `0x21` | 6 / 5 | "Spits acid on %s.": acid 6 |

  The field routines hit, in combat, each living PC on that square, and
  outside combat every living PC if the party stands on it. A missile
  doesn't hit a PC with status 8 ("Can't find target!" if
  chance[a] < `get_ran(1, 0, 100)`). Otherwise, with dice n = Data48
  `0x81c`[a] (1, 2, 3, 4, 6, 8, 7 for 1..7; 8 for `0x14`; 6 for `0x22`):
  roll = `get_ran(1, 0, 100)` − 5 × min(10, monster bless) + 5 × PC status 1
  − 5 × obscurity between them; damage = `get_ran(n, 1, 7)` + min(10, bless).
  It hits if chance[n × 2] ≥ roll, as `FUN_10b0_9676` type 1300 (kind 0, with
  the "takes" line), else "Misses %s.". chance[] is Data32 + 0; its words
  21..40 are all 99. Bless is the monster's status 1. Not ported: the combat
  parry word, and breath, spells and missiles at creatures (targets ≥ 100;
  creatures do fight each other in melee). The engine's fields from these
  attacks are drawn but have no effect on later turns. When and in what order
  these happen is the monster turn below.
* Monster melee is `FUN_1018_60ff` (`Engine::monster_melee`): a PC with
  status 8 can't be found (nothing happens; "Can't find target!" unless
  `get_ran(1, 0, 100) ≤ chance[level / 2]`). Otherwise each of the monster's
  3 attacks a > 0 (Data39 `0x3e8` / `0x578` / `0x708`, monster record `+ 0xc`
  .. `+ 0x10`) rolls `get_ran(1, 0, 100) + 5 × PC status 1 + 5 × Dex bonus −
  15` against `chance[(skill + 4) / 2]` (skill: Data39 `0x320`) and does
  `get_ran(a / 100 + 1, 1, a % 100) − PC status 1 + 1`; a sleeping or
  paralysed PC (status 11 / 12) gets −80 on the roll and double damage. A hit
  that takes health is shared back by Martyr's Shield (status 10), and the
  first attack poisons by the monster's poison (Data39 `0xe10`,
  `FUN_10b0_933f`: an equipped ability-1 item takes off its word + 1, abilities
  `0x4d` and `0x7f` 1 each, trait 13 adds 1). Monster bless (status 1) takes
  5 × min(8, bless) off the roll and adds min(8, bless) to the damage; its
  webs (status 6) add 5 × (webs / 3) to the roll. The combat parry word is 0
  in the engine. Every hit that takes health then runs
  the monster's special ability (monster record `+ 0x1b`, Data39 `0xfa0`;
  `Engine::monster_touch_effect`, 1018:64a4):

  | Ability | Effect |
  |---|---|
  | `0x15` | 2 in 3: "Steals food!", food − (`get_ran(1, 0, 10)` + 10) |
  | `0x19` / `0x1e` | 2 in 3: "Causes disease!", disease 6 / 2 (`FUN_10b0_183a`) |
  | `0x10` / `0x11` | unless an equipped ability-`0x30` item: "Drains life!", experience − level × 3 / 2 (`FUN_10b0_24b3`) |
  | `0x12` | 6 in 9, unless `0x30`: "Stuns!", slow 2 (`FUN_10b0_1bec`; the Anama ring or membership turn it aside 1 in 3) |
  | `0x1b` | "Webs!", webs + 5 (`FUN_10b0_1d03`) |
  | `0x1c` | "Sleeps!", `FUN_10b0_19dd(pc, 6, sleep, −15)` |
  | `0x1d` | "Paralysis touch!", `FUN_10b0_19dd(pc, 500, paralysis, −5)` |
  | `0x1f` | "Acid touch!", acid + 4 above level 5, else + 2 (`FUN_10b0_1de3`) |
  | `0x0f` / `0x11` | 6 in 9, unless `0x30`: "Freezing touch!", `get_ran(3, 1, 10)` cold damage |

  Disease: a roll under twice the PC's level takes 2 off; an ability-`0x4d`
  item 1; trait 13 as for poison. Sleep and paralysis are resisted if
  `get_ran(1, 0, 100) + mod < level × 2 + 30`; an ability-`0x76` item prevents
  sleep and `0x78` or `0x7f` takes 2 off it; an ability-`0x78` item prevents
  paralysis; trait 8 or a negative status 11 prevents sleep. An ability-`0x7a`
  item prevents acid.
  Until this port the engine read the attacks 200 bytes too
  far (Data39 1200/1600/2000), so every monster had another species' attacks.
* Monster spells (`FUN_1018_7a51` mage, `FUN_1018_888e` priest;
  `engine_monster_spells.cpp`). Spell points are monster record `+ 6` /
  `+ 8` (creature `+ 0xd` / `+ 0xf`): level × 8 (× 16 from species `0xb1`)
  for a caster, full at the start; `FUN_1018_5d0b` adds 2 every 4th turn
  (party age) while below the maximum and steps dumbfounding (status 9)
  toward 0, and on even turns steps bless, haste/slow and webs (1, 3, 6).
  Monster statuses are the record's 15 words at `+ 0x22` (as a PC's).

  A cast does nothing in antimagic or at a dead PC. The level row is
  max(1, level − status 9) − 1 (7 rows). The area square (`FUN_1018_965c`)
  is the best-scoring square within distance 8, in sight of the caster, not
  obscured and more than 1 away; the score is `FUN_1018_97f6`(square, 1):
  each creature within 1 (Chebyshev) adds its level, or takes it away if
  hostile (odd attitude); each living PC within 1 adds 10 in combat, and
  outside combat the party adds 20 if within 1 and in sight. It must beat
  10 (ties go to a coin flip, scanning x then y). The spell:

  1. health × 4 < maximum and `get_ran(1, 0, 10) < 9`: the row's "hurt" spell;
  2. mage: slowed (status 3 < 0) and `get_ran(1, 0, 10) < 7`, or status 3
     = 0 and `< 5`: the "slowed" spell if any; priest: only when slowed;
  3. `97f6`(caster, 3), negated for a hostile caster, ≤ −10 and
     `get_ran(1, 0, 10) < 7`: the "outnumbered" spell if any;
  4. mage: area score > 50 and `get_ran(1, 0, 10) < 7`: the "many foes" spell
     if any (the priest's version of this test can never pass);
  5. the row's `get_ran(1, 0, 17)` pick (priest `get_ran(1, 0, 9)`).

  A hasted mage (status 3 > 0) turns Minor / Major Haste into the "hurt"
  spell. An area spell (Data48 `0x678` / `0x6e2`) with no area square is
  picked again from the row's first 10, and if it is still one, nothing
  happens. Area spells land on the area square, the rest on the target (the
  party outside combat); either square in antimagic stops it. Mage
  Shockwave becomes Major Summoning for an even-attitude caster or when
  `97f6`(caster, 10) < 45; priest Major Heal / Heal All at full health
  becomes Bless All / Summon Host. Short of the cost (Data48 `0x642` /
  `0x6ae`), the caster gains 1 SP and casts nothing. Otherwise it pays and
  logs "%s casts:" / "  %s" (names: DS `0x3368` / `0x33d4`, strings at the
  start of Code27).

  Tables (Data32): mage picks `0x3f6` (7 × 18), mage specials `0x4f2`
  (7 × slowed, outnumbered, many foes, hurt), priest picks `0x52a` (7 × 10),
  priest specials `0x5b6`. Summon lists (Data48): Summon Beast `0x770` (5),
  Weak Summoning `0x775` (20), Summoning `0x789` (16), Major Summoning
  `0x799` (16).

  | Mage | Effect |
  |---|---|
  | 1 Spark | `get_ran(2, 1, 4)` fire |
  | 2 Minor Haste / 3 Strength | caster status 3 + 2 / status 1 + 3 |
  | 4 Flame Cloud | `9a2b` single square, code 5 (fire wall; 1d6+1 fire) on the target |
  | 5 Flame | `get_ran(level, 1, 4)` fire |
  | 6 Minor Poison / 15 Poison / 22 Major Poison | poison `get_ran(1, 0, 1)` + 2 / `get_ran(1, 0, 3)` + 4 / `get_ran(1, 1, 2)` + 6 |
  | 7 Slow / 8 Dumbfound | slow level / 2 + 2 / dumbfound 2 |
  | 9 Stinking Cloud | 3×3 (Data32 `0x736`) code 7 at the area square |
  | 10 Summon Beast | one from `0x770` for `get_ran(3, 1, 4)` turns |
  | 11 Conflagration | 5×5 (Data32 `0x7da`) code 5 |
  | 12 Fireball / 19 Firestorm | 3×3 / 5×5, `get_ran(min(29, level × 3 / 4 + 1 / + 4), 1, 6)` fire |
  | 13 / 20 / 26 Summoning | weak `get_ran(2, 1, 3)` + 1, normal `get_ran(2, 1, 2)` + 1, major `get_ran(1, 2, 3)` creatures for `get_ran(4, 1, 4)` turns; a failure says "  Summon failed." and stops |
  | 14 Web | 5×5 code 1 (webs 3) |
  | 16 Ice Bolt | `get_ran(level / 5 + 5, 1, 8)` cold |
  | 17 Slow Group | PCs within 8 (a hostile caster) and the other side's creatures within 7: slow level / 4 + 2 |
  | 18 Major Haste | same-attitude creatures within 8: status 3 + 3 |
  | 21 Shockstorm | 5×5 code 4 (force wall; 2d6 kind 3) |
  | 23 Kill | `get_ran(3, 1, 10)` + 35 kind 3 |
  | 24 Daemon | species `0x55` for `get_ran(3, 1, 4)` turns |
  | 25 Major Blessing | same-attitude creatures within 8: health + `get_ran(2, 1, 10)` (no cap), bless + `get_ran(3, 1, 4)` (≤ 8), webs 0, slow cleared; morale isn't kept |
  | 27 Shockwave | `FUN_1018_a624`: everyone 1..10 away, `get_ran(d / 2 + 2, 1, 6)` kind 4 (creatures only in sight) |

  | Priest | Effect |
  |---|---|
  | 1 Minor Bless / 5 Bless | status 1 = min(8, (bless + (spell = 1)) ≠ 0 ? 3 : 5), as compiled: Bless gives 5 only from 0 |
  | 2 / 10 / 17 / 20 heals | the caster: `get_ran(2, 1, 4)` + 2 / `get_ran(3, 1, 6)` / `get_ran(5, 1, 6)` + 3 / 50, up to the maximum |
  | 3 Wrack / 7 Wound / 12 Smite | `get_ran(2, 1, 4)` kind 4 / `get_ran(2, 1, 6)` + 2 kind 3 / `get_ran(4, 1, 6)` + 2 cold |
  | 4 Stumble | single square code 1 (web) on the target |
  | 6 Curse / 9 Disease | curse `get_ran(1, 0, 1)` + 2 / disease `get_ran(1, 0, 2)` + 2 |
  | 8 / 22 Summon Spirit / Guardian | species `0x7d` / `0x7a` for `get_ran(3, 1, 4)` turns |
  | 11 Holy Scourge | slow `get_ran(1, 0, 2)` + 2, curse `get_ran(1, 0, 2)` + 3 |
  | 13 Curse All / 23 Pestilence | PCs within 8 and the other side within 7: curse `get_ran(2, 0, 2)` + 2 / disease `get_ran(1, 0, 2)` + 2 |
  | 14 Sticks to Snakes | `get_ran(1, 1, 4)` + 2 snakes (species 100 1 in 8, else 99) |
  | 15 Martyr's Shield | caster status 10 = min(10, + 5) |
  | 16 Bless All / 24 Revive All | same-attitude creatures within 8: bless + `get_ran(2, 1, 4)` (≤ 8) / health + the same roll |
  | 18 Flamestrike | 3×3, `get_ran(level / 2 + 4, 1, 6)` fire |
  | 19 Summon Host | species `0x7e`, then up to 4 of `0x7d`, for `get_ran(3, 1, 4)` + 1 turns |
  | 21 Unholy Ravaging | `get_ran(4, 1, 8)` kind 3, slow 6, poison `get_ran(1, 0, 2)` + 5 |
  | 25 Avatar | "  %s is an avatar!": full health, bless 8, haste 8, Martyr's Shield 8, poison / webs / disease / dumbfounding 0 |
  | 26 Divine Thud | 5×5, `get_ran(min(29, level × 3 / 4 + 5), 1, 6)` magic |

  A hostile caster's summons keep time + 100 and leave when it reaches 101.
  Not ported: a monster's Martyr's Shield doesn't hurt attackers; summoned
  creatures go on the nearest free square within 3 (not `FUN_1090_2612`'s
  search); only PCs are targets.
* The monster turn (`engine_monster_ai.cpp`). Outside combat in town,
  `FUN_1090_0b24` moves creatures first, then `FUN_1018_4929` lets them act; in
  combat `FUN_1018_4929` does both. `FUN_1018_5d0b` ticks statuses last.

  Waking (creature `+ 0`: 1 waiting, 2 roused). Outside combat a waiting
  hostile creature within 8 of the party is roused when
  `get_ran(1, 1, 100)` (+ 46 while the party is hidden) + 10 × obscurity
  between them < 50 ("Monster saw you!"), or when a roused creature is within
  5. In combat the same roll (+ 45) against the nearest PC, or a roused
  creature within 5 (Chebyshev). A waiting hostile creature is also roused by
  a creature of even attitude within 6 in sight, and a waiting friendly one
  (attitude 2) by a hostile one (and made mobile).

  Action points (record `+ 0x16`): a roused creature gets its speed (Data39
  `0xaf0`), max(1, speed / 3) outside combat; 0 on even turns while slowed;
  less webs / 2 (if that leaves 0, webs − 2); doubled while hasted; 0 while
  asleep or paralysed. A summoned creature whose time % 100 is 1 "disappears.";
  the time steps toward 0 each turn.

  Targets (DS `0x6e2c`: 0..5 PC, 6 none, 100 + i creature). `FUN_1090_11d9`
  drops a creature target on its own side or gone, and a dead PC; in combat a
  hostile creature keeps a PC it can see. Otherwise it weighs a PC
  (`FUN_1090_175d`: `get_ran(1, 0, 5)` until a living PC in sight, then
  rerolled for one within 4) against the nearest creature of the other side in
  sight (`FUN_1090_15f5`): with only one, that; in combat the PC unless both
  are equally far (then the creature 3 times in 7); outside combat the
  creature if nearer than the party. `FUN_1090_1a10` then prefers something
  next to it: the target, a PC whose equipment awkwardness (`FUN_1090_41c3`,
  item byte 4 of the first 16 equipped slots, eased by skill 8) is under 2, a
  creature of even attitude (2 in 3 each), or a random PC next to it.
  Outside combat a target of 0 (the party) becomes a random living PC within
  8, and only hostile creatures keep PC targets.

  Each action, while points last and the creature has had fewer than 2 idle
  tries (DS `0x48d0`):
  1. Keeping away: a caster within 4 of the nearest PC but not next to it, or a
     thrower (ability 1..3, `0x14`) within 5 of its target but not next to it,
     or a creature out of morale (≤ 0; not ability `0xd` or m_type 8) gains
     morale (+ 1 below 0, + 1 above 50 health, + 1 on `get_ran(1, 1, 6) == 3`)
     and, if mobile, steps away (`FUN_1090_2244`, 1 point).
  2. With the target in sight both ways and not docile: breath (4 points),
     mage (5), priest (4), ranged ability (2 for `0xb`, 7, `0x14`; 1 for `0xa`;
     else 3), then melee next to the target (4). A creature next to a creature
     target fights it (`FUN_1018_67f7`, 4): rolls as `FUN_1018_60ff` with the
     target's bless, damage by m_type, poison on the first hit, abilities
     `0x12` slow, `0x1b` webs, `0x1c` sleep, `0x1d` paralysis, `0x1f` acid,
     `0x0f`/`0x11` cold.
  3. In combat, if it hasn't acted: mobile, it leaves a bad field
     (`FUN_1090_107f` / `2612`), else steps toward its target or the nearest PC
     (`FUN_1090_2005`: the diagonal toward it, then straight, else one random
     step and an idle try); a docile creature wanders (`FUN_1090_1d48`: toward
     a wander square, a random one within 12 in sight, or one of the town's 4
     wandering spots). 1 point either way. Outside combat 1 point and an idle
     try.
  4. In sight of its target: `FUN_1018_5a9c`: ability `0x16` / `0x17` leave
     fire / cold in the ring round it (Data32 `0x788`), `0x18` antimagic
     (3×3); ability `0x23`, species `0x88`, `0xa8`, `0x62` / `0xb1` may summon
     aid (time 130).

  Outside combat (`FUN_1090_0b24`), a roused creature (or any of even
  attitude) that is docile or has no target, the town calm and it mobile,
  steps toward the party (hostile, 1 in 2) or wanders; then a hostile one with
  a target steps away below 0 morale (+ 1 morale when
  `get_ran(1, 0, 10) < 6`), leaves a bad field, stays put if a caster with the
  target in sight (obscurity sum < 4), or steps toward the target.

  Statuses (`FUN_1018_5d0b`): acid `get_ran(acid, 1, 6)` kind 3 and − 1;
  asleep at 1 "wakes up."; sleep and paralysis step toward 0; on even turns
  bless, haste/slow and webs step toward 0, poison does `get_ran(poison, 1, 6)`
  kind 2 and − 1, disease (`get_ran(1, 1, 5)`: poison 2, slow 2, curse 2 or
  scare 10; 1 off on `get_ran(1, 1, 6) < 4`); every 4th turn SP + 2 and
  dumbfounding toward 0. The status routines (`FUN_1090_36f7` .. `39f6`,
  `Engine::monster_affect`) halve an amount for magic resistance 1 and stop it
  at 2 (poison: poison resistance), ability `0x1a` turns it into + 3 health;
  sleep and paralysis (`FUN_1090_3a64`, `Engine::monster_sleep`) are resisted
  when `get_ran(1, 0, 100)` (× 2 / 200 for magic resistance) + mod − 25
  (sleep) or − 15 (paralysis) beats Data48 `0x1dd0`[level / 2].

  Stepping (`Engine::monster_step`): in combat the squares are checked first
  (`FUN_1080_0fee` / `0cff`: on the map, inside the area, not impassable, in
  combat not terrain `0xed`..`0xf2` or `0x4e`, no PC or other creature), then
  the step rules (`FUN_1090_2e2b`); outside combat the rules come first, so
  a door opens even when the square behind it is taken. The rules: a one-way
  square (terrain `0xf7`..`0xfa`) only lets the creature off in its
  direction; willingness w = `get_ran(1, 1, level / 2)` (20 for ability
  `0xd`) + health / 20, halved for a caster and for a docile creature; a
  caster won't enter antimagic; a fire wall needs w ≥ 3 (ability `0x16`
  ignores it), a force wall 4, an ice wall 5 (ability `0x17` ignores it), a
  sleep cloud, blade wall or quickfire 8, a stinking cloud 4, a web 3 (m_type
  12 ignores it). Terrain 7, 10, 13, 16, 78, 101, 118, 133, 151, 153, 187,
  200 and 237..242 blocks; lava (75, 76) only takes creatures fire can't
  hurt; an unlocked door (103, 120, 135) blocks, and a creature that isn't
  docile (or friendly outside combat) opens it (+ 4, sound 58); 172 blocks
  docile creatures; 86 in an outdoor fight lets the creature leave ("Monster
  escaped!"). Barriers, crates and barrels come before the terrain: see
  "Barriers, crates and barrels" below. Not ported: the damage on entering
  the other fields (`FUN_1090_29b3`), which the engine's field tick covers
  its own way.
  In combat a PC a hostile creature steps away from (and not hidden, status
  8) gets one free melee attack (`FUN_1018_0edd`). The free attack a parrying
  PC (DS `0x4972` > 99) gets when a creature steps next to it isn't ported
  (there is no parry action). In combat a hostile creature first goes for the
  last PC to cast a spell (DS `0x6ea4`, when `get_ran(1, 1, 5) < 5`) and then
  the last to shoot (`0x6ea6`, `< 3`), if alive and in sight; both reset when
  combat starts. The engine's own spells still set
  poison, slow, sleep and fear; each turn these are handed to the EXE
  statuses (fear lowers morale).
* PC melee is `FUN_1018_0edd` (`Engine::pc_melee`). Nothing happens if the
  PC is asleep or paralysed. Its weapons are the first two equipped items of
  variety 1 or 2 in inventory order. With bless b (status 1) and the
  creature's bless mb, each kept to −8..8:

  | | to hit (lower is better) | damage |
  |---|---|---|
  | base | −5 b + 5 mb − 5 × Dex bonus + 5 × awkwardness (`FUN_1090_41c3`) | b − mb + Str bonus (`FUN_10b0_87af`) |
  | creature asleep or paralysed | − 80 | + 10 |
  | ability-`0x65` item (word w) | + (w + 1) × 5 | + w |
  | ability `0x60` / `0x61` | + 1 / + 5 | + 2 / + 3 |
  | webs of the PC whose turn it is | + (webs / 3) × 5 | |

  A hidden PC (status 8) becomes visible. With no weapon: "%s punches.",
  `get_ran(1, 0, 100)` + base − 20 against chance[skill 1] for
  `get_ran(1, 1, 4)` + base. Weapon 1: "%s swings.", skill = item type (byte
  8) + 2, type 0 counting as edged (3); roll `get_ran(1, 0, 100)` + base − 5
  − 5 × item bonus (byte 5), + 25 with a second weapon unless ambidextrous
  (trait 3), − 10 for a Slithzerikai with a pole weapon; damage
  `get_ran(1, 1, item word)` + base + bonus + 2. It hits if chance[skill] ≥
  roll: plus the slayer bonus (`FUN_1018_1915`: ability `0x21` 8..13 unless
  undead, `0x22` / `0x32` 25..35 to undead, `0x23` 5..15 to demons, `0x33`
  20..31 to m_type 9, `0x80` acid 3, `0x83` 50 to m_type 1, `0x86` 30 to
  species `0xa6` / `0xa7`), and the damage again ("  You assassinate.") when
  the PC's level ≥ the creature's − 1, skill 16 ≥ its level / 2 (not ability
  `0xc`) and chance[max(0, skill 16 − level)] > `get_ran(1, 0, 100)`. Edged
  weapons hit as type 100 (200 from item word 8), bashing 400, pole 300; other
  types do no damage. A poisoned blade (status 0, slot at PC `+ 0x6fc`)
  poisons by status 0 (+ 2 with an ability-`0x31` item) and status 0 drops;
  ability `0x20` "  Blade drips venom." 1 in 2 (poison 2). A miss: "  %s
  misses." (sound `0x13` for pole weapons). Weapon 2, while the creature
  stands, rolls the same without the − 5, + 25 unless ambidextrous, for
  damage + bonus − 1, with no assassination or poisoned blade (an edged second
  weapon takes its type from weapon 1's word). Status 0 then drops by 1. A
  creature with Martyr's Shield (status 10) that lost health "  Shares
  damage!": that much to the PC (kind 3). It costs 4 action points
  (`FUN_10b0_a346`).

  Damage to a creature is `FUN_10c0_4af4` (`Engine::monster_take_damage`):
  kind = type % 100 (less 10 from 10); resistance halves or stops magic (3),
  fire (1), cold (5) and poison (2); ability `0x1a` turns fire, magic and cold
  into health ("  Magic absorbed."); fire and cold are halved when
  `get_ran(1, 0, 20)` ≤ level, magic when `get_ran(1, 0, 24)` ≤ level; ability
  `0x24` takes a tenth; `get_ran(1, 0, armour × 5 / 4)` is taken off kind 0.
  A hit takes amount + extra, rouses the creature, splits a living ability-`0xc`
  creature ("  %s splits!"), kills it below 0 health ("  %s dies.") and
  otherwise costs morale (1, + 1 over 5, + 1 over 10, + 2 over 20). A PC
  hurting a creature of even attitude: "Damaged an innocent.", it and the
  town turn hostile. No damage: "  %s undamaged." in combat.

  Kill experience (`FUN_10c0_5051`, `Engine::monster_dies`): unless the
  creature was summoned for under 100 turns, x = level × 2 goes to the
  killing PC (or x / 6 + 1 to each PC for a party kill), and max(1, x / 6) to
  each PC for any PC or party kill.
* Experience (`FUN_10b0_20b5`, `Engine::award_pc_xp`; `FUN_10b0_1ff2` gives it
  to each living PC): nothing at level 50 or for a PC who isn't alive; an
  amount over 200 or below 0 is refused ("Oops! Too much xp!"). From level 8
  an amount loses 1 when `get_ran(1, 0, 100)` < Data48 `0x300c`[level / 2];
  the PC keeps amount × that table / 100 (150, 120, 100, 90, 80, 70, 60, 50,
  ... down to 15; 15 from level 40), at most 15000 in all. It goes up a level
  while experience ≥ `FUN_10d0_284b` × level, where `FUN_10d0_284b` = (100 +
  race %) × (100 + the traits' %) / 100 (Data48 `0x367c`: 0, 12, 20;
  `0x3682` for traits 1..15: 10, 20, 8, 10, 4, 6, 10, 7, 12, 15, −10, −8, −8,
  −20, −8): sound 7, "  %s is level %d!", 5 skill points (4 from level 20),
  and health `get_ran(1, 2, 6)` + the Strength bonus (Data48 `0x24c8`) up to
  level 25, after that the bonus alone if positive; health stops at 250.
  Spell points don't rise with levels. Trait bytes (PC `+ 0x70c`) are numbered from
  1: 1 Toughness, 2 Magically Apt, 3 Ambidextrous, 4 Nimble Fingers, 5 Cave
  Lore, 6 Woodsman, 10 Recuperation, 13 Frail, 14 Chronic Disease;
  character creation and the engine's own checks use the same numbers.
* PC missiles are `FUN_1018_3566` / `38ba` (`Engine::pc_fire`). A thrown
  weapon (variety 6) is thrown; else a bow (4) with arrows (5) or a crossbow
  (`0x17`) with bolts (`0x18`) fires ("Fire: Wrong ammunition.", "Fire: Equip
  some arrows.", "Fire: Equip a missile." otherwise). Firing uses Archery
  (skill 7) and range 12; throwing reads skill 8 (the EXE's choice; Defense
  in the skill list) and range 8. To-hit bonus = the bow's bonus (byte 5) +
  Dex bonus − obscurity to the square + bless, + (word + 1) with an
  ability-`0x46` item, + 2 for a Nephilim; damage = `get_ran(1, 1, missile
  word)` + bless + missile bonus (+ word + 1 with `0x46`). A missile is used
  (`0x41` missiles stay at 1; one more with an ability-`0x5d` item) before the
  range ("  Out of range.") and sight ("  Can't see target.") checks. An
  exploding missile (`0x5c`): "  The arrow explodes!", the 5×5 at Data32
  `0x7da` with code `0x36` (4d6 fire). Otherwise 3 action points (2 thrown),
  the PC becomes visible and is remembered as the last to shoot (DS
  `0x6ea6`), "%s fires.", roll `get_ran(1, 0, 100)` − 5 × bonus − 10 + (webs
  / 3) × 5 against chance[skill]: "  Missed." or a hit with the slayer bonus
  as type 1300; a poisoned missile (status 0, its slot at PC `+ 0x6fc`)
  poisons by status 0 (+ 1 with an ability-`0x31` item). Status 0 drops by 1.
  A shot with no creature on the square goes to `FUN_1018_a7f9`
  (`Engine::square_damage`): a PC standing there in combat, or the party
  outside it, takes it; else "  Missed.". Not ported: the exploding
  missile's kill credit.
* PC spells (`engine_pc_spells.cpp`), ported in phases. Phase 1: mage spell
  points come from Data48 `0x256e` (Light 1, Identify 50, Daemon 12, Major
  Summoning 14, ...), and the mage spells that act at once are
  `FUN_10b0_3a72`'s (sound `0x19`; "int" is the Intelligence bonus):

  | Spell | Effect |
  |---|---|
  | 0 / 23 Light / Long Light | light + 50 / 200 (`FUN_10b0_1eaa`) |
  | 6 Identify | "All of your items are identified." |
  | 9 | town squares within 2 of the party are marked seen |
  | 16 Summon Beast | one of Data48 `0x3072` (5) for `get_ran(3, 1, 4)` + int turns |
  | 26 / 43 / 58 Weak / – / Major Summoning | clamp(int / 3 + level / 5, 7, 10 + `get_ran(1, 0, 2 / 1 / 1)`, 1, 7 / 6 / 5) of one kind from `0x3077` / `0x308b` / `0x309b`, `get_ran(4 / 5 / 7, 1, 4)` + int turns |
  | 50 Daemon | species `0x55`, `get_ran(5, 1, 4)` + 2 × int turns; no points spent if it fails |
  | 33 Magic Map | needs an ability-`0x11` item (a sapphire, one charge used); fails in towns `0x1d`, `0x23`, `0x24`, `0x26`, `0x36`, `0x40`, `0x48`..`0x4a`; reveals the map |
  | 38 Stealth | hiding (party `+ 0xc6e`) + max(6, level × 2) |
  | 53 Flight | not while flying, in a boat or on a horse; flying = 3 |
  | 29 Resist Magic | magic resistance + int + `get_ran(2, 1, 2)` + 2 ("  %s protected.") |
  | 57 Protection | that much invulnerability, and every PC magic resistance + int + level / 3 + 4 ("  Party protected.") |

  Phase 2: priest spell points come from Data48 `0x25ea` (Ritual - Sanctify
  50, Raise Dead 25, ...), and the priest spells that act at once are
  `FUN_10b0_4937`'s (sound `0x18`):

  | Spell | Effect |
  |---|---|
  | 4 Location | the party's position ("  Spell fails, somehow." in town 200) |
  | 7 / 25 Minor Manna / Manna | max(0, int × 2 + level / 3 + `get_ran(4, 1, 2)`) food (a third for Minor) |
  | 13 Light | light + 210 |
  | 15 / 50 Summon Spirit / Guardian | species `0x7d` / `0x7a`, `get_ran(2 / 6, 1, 4)` + int turns; no points if it fails |
  | 34 Sticks to Snakes | int / 3 + level / 6 + `get_ran(1, 0, 1)` snakes (100 1 in 8, else 99) |
  | 43 Summon Host | `0x7e` and 4 of `0x7d` |
  | 23 Detect Life / 37 Firewalk | detect + `get_ran(1, 0, 6)` + 6 / firewalk + level / 12 + 2 |
  | 44 Shatter | walls of Data48 `0x30b0` round the party crumble ("  Barrier crumbles.") |
  | 60 Word of Recall | outdoors, not in a boat or on a horse: outdoor (7, 8) / (84, 84), then town 21 |
  | 1 / 20 / 39 heals | `get_ran(spell / 6 × 2 + 2, 1, 4)` on one PC |
  | 2 / 11 poison cures | poison − (`get_ran(1, 0, 2)` + 1 / 3 + int / 2) |
  | 19 Awaken / 24 Cure Paralysis | sleep / paralysis to 0 |
  | 27 / 28 | disease / dumbfounding − (`get_ran(1, 0, 2)` + int / 2 + 2 / 1) |
  | 36 Cleanse | webs and disease to 0 |
  | 5 Sanctuary / 35 Martyr's Shield | hiding + level / 4 + int / shield + max(1, `get_ran((level + 5) / 5, 1, 3)` + int) |
  | 6 Symbiosis | moves health from the caster, each point costing 1 when `get_ran(1, 0, 100)` + level / 2 + int × 3 < 100 and 1 more under 50 |
  | 47 Revive / 49 Destone / 33 Remove Curse | heal 250 and cure poison / stone to normal / each curse off when `get_ran(1, 0, 200)` − int × 10 < 60 |
  | 40 Raise Dead / 56 Resurrect | need a resurrection balm (ability `0xd`, used up); Raise Dead turns the dead to dust 1 in level / 2, else raises at 1 health with Str, Dex and Int over 1 each − 1; Resurrect raises any fallen PC at 1 health, each of those stats − 1 half the time |
  | 21 / 46 / 54 party heals | `get_ran(spell / 7 + int, 1, 4)` each; Revive All twice that and poison − int − 3 |
  | 30 Cure All Poison | poison − int − 3 for everyone |
  | 42 / 48 / 61 | everyone: hiding + level / 6 + int / sleep − int × 2 − 6 and slowing off / webs and disease off |

  The one-PC spells ask which PC (the PC buttons of `FUN_10b0_827a`'s spell
  dialog, DS `0x3de4`). Data31 `0xf8` (mage n) / `0x174` (priest n) says
  which spells: 1 a living PC (main status 1: mage 2, 3, 14, 21, 29, 57;
  priest 0, 1, 2, 5, 6, 10, 11, 19, 20, 24, 27, 28, 33, 35, 36, 39, 47),
  2 any PC not gone (main status > 0: priest 40, 49, 56), as `FUN_10b0_7460`
  enables the buttons. The engine asks after the spell is chosen ("  Cast
  on whom? (1-6, Esc cancels)": a number key or a click on a PC row; an
  unoffered PC gets the engine's "  Can't cast on that PC."), and the
  choice lasts for that cast only (the EXE keeps it for Repeat cast,
  `FUN_10b0_3486`, which the engine doesn't have). Called directly, as the
  tests do, the spell routines still pick the PC who needs it most. Shatter always leaves floor 0x4f (the EXE uses
  0x61 when DS `0x3dd2` ≥ 2). The spells that pick a square are phase 3b
  below; Scry Monster and Capture Soul are in the last table of phase 3a.

  Phase 3b: those spells put the game in DS `0x3d50` = 3 (`FUN_10b0_8837`
  keeps the spell, mage n / priest 100 + n, and the caster); a click goes to
  `FUN_10b0_6032`. Out of combat that is mage Dispel Fields, Unlock, Dispel
  Barrier, the barriers, Quickfire, Antimagic Cloud and priest Sanctify, Move
  Mountains, Dispel Field; in combat the mage spells of Data31 type 2 go to
  `FUN_1018_1f82` (phase 3a-ii), leaving Unlock, Dispel Barrier, Sanctify and
  Move Mountains here. Off the town's area: "  Can't target outside town."
  and nothing is paid; otherwise the points go, and a square over 4
  obscurity from the party says "  Can't see target.".

  | Spell | Effect |
  |---|---|
  | 18 / priest 45 Dispel Fields | "  You attempt to dispel.", dispel (area code 11) on the square / the Data32 `0x7da` area |
  | priest 16 Move Mountains | "  You blast the area.", a Data48 `0x30b0` wall crumbles (`FUN_10b0_6d91`, as Shatter) |
  | 42 / 59 Fire / Force Barrier | a wall or a creature there: "  Target space obstructed."; in antimagic it fails 3 in 4 / 2 in 3 ("  Failed."); else "  You create the barrier." |
  | 60 Quickfire | not on a solid wall or a barrier, 1 in 2 in antimagic; clears the square's other fields ("  You create quickfire." / "  Failed.") |
  | 51 Antimagic Cloud | antimagic on every square within 2 and in sight of it, but the far corners |
  | 20 Unlock | by door terrain (0x67, 0x78, 0x87 families): unlocked "  Door already unlocked."; locked / magic-locked (+1, +2) open (− 1 / − 2) when 135 − Data48 `0x298a`[min(level, 19)] > get_ran(1, 0, 100) − 5 × int + town level / 10 × 5 ("  Door unlocked.", else "  Didn't work."); +3 "  Didn't work."; +4 "  It's open, silly!"; +5 "  Doesn't work on portculli."; else "  Wrong terrain type." |
  | 41 Dispel Barrier | a barrier: broken ("  Barrier broken.") when 120 − the same table > the same roll (− 8 for fire); else a magic lock (0x69, 0x7a, 0x89) breaks (− 2, "The magic lock breaks!"); in town 32 the Data41 `0x190` barriers give dialog 0xcf9, 6 experience each, a flag (party + 0xc0a + i, 0xbf6 + i from the 10th) and terrain 0; else "  No barrier there." |
  | priest 8 Sanctify | `FUN_10b0_682f`: the holy places by town and square (texts from list 0x3c, 0x34, 0x3d, 0x42, 0x39, 0x3f; flags 0x253, 0x26c, 0x47b..0x47f, 0x19d, 0x1a8, 0x2f1 / 0x867; experience; groups 200 / 201; in towns 4..7 at (20, 14) the party is struck down; in town 62 dialog 0xe27 takes every magic item); else "  Nothing happens." |

  The barriers are the objects of "Barriers, crates and barrels" below: one
  also fails on a crate, barrel, barrier or quickfire. Not done: town 62's
  extra byte (party − 0x7b3d) and clearing its chop time, the refresh of
  erased specials (`FUN_10d8_43ab`; the engine checks the flags as it goes),
  and the town-32 barriers' removal when the town is entered again.

  Phase 3a-i: in combat, mage casting is `FUN_1018_b234`, which reads a type
  for each spell (Data31: 0 acts at once through `FUN_10b0_3a72`, 1 is
  handled here, 2 / 3 pick a target through `FUN_1018_c3d1` / `c5b3`). It
  refuses in antimagic ("  Not in antimagic field.") or with awkwardness over
  1 ("Cast: Too encumbered."), and a cast takes the PC's turn (6 action
  points; outside combat a cast passes a turn). The type-1 spells:

  | Spell | Effect |
  |---|---|
  | 2 / 21 Minor Haste / Haste | haste + 2 / max(2, level / 2 + int), at most 8 ("  %s hasted.") |
  | 3 Strength | bless + 3 |
  | 14 Envenom | the first equipped blade or missile is poisoned with int + 3 (`FUN_10b0_30f4`) |
  | 29 Resist Magic | magic resistance + int + 5 (outside combat it is `FUN_10b0_3a72`'s) |
  | 39 Major Haste | every PC haste + level / 8 + int + 1 |
  | 55 Major Blessing | every PC haste + int + 3, blade poison 2, bless + 4 |
  | 32 Slow Group / 47 Group Fear / 56 Mass Paralysis | each hostile creature within range (Data32 `0x1fe`) and in sight: slow int + 5 / scare `get_ran(level / 3, 1, 8)` / paralysis (`FUN_1090_3a64(m, 15, 12, 1000)`) |
  | 54 Shockwave | "  The ground shakes.", `FUN_1018_a624` from the caster |

  Minor Bless and Bless go to the PC chosen in the spell dialog (see phase
  2). Outside combat the type-1 spells are still the engine's own.

  Phase 3a-ii: in combat, spells of type 2 (one target, `FUN_1018_c3d1`) and
  type 3 (several, `FUN_1018_c5b3`; each click adds a square or takes it back,
  "  Target added." / "  Target removed.", `FUN_1018_1ae6`; space casts at
  once) are resolved by `FUN_1018_1f82`. The priest combat cast is its twin
  (Data31 + 0x7c), and the EXE keys priest spells as 100 + n. The picker shows
  a pattern (Data32 `0x640` one square, `0x692` a cross for Spray Fields,
  `0x6e4` 2x2 for Sleep Cloud, `0x736` 3x3, `0x7da` large, `0x82c` a disc;
  walls `0x87e` + r x `0x51`, turned with space). Several-target counts are
  clamps of Int bonus / 2 + level / d (see `Engine::begin_exe_target`).

  The spell points go with the first square, whatever happens there. Each
  square is then checked: in sight ("  Can't see target."), in town, in
  range (Data32 `0x1fe` mage, `0x1d6` priest; "  Target out of range."), not
  a wall but for Dispel Barrier ("  Target space obstructed."), not in
  antimagic. The first good square takes 5 action points. lv is level / 2 + 1
  and int the Int bonus below.

  | Spells | Effect at each square |
  |---|---|
  | Goo, Web (8, 28) | webs (area code 1) |
  | Flame Cloud, Conflagration (5, 17) | fire walls (5) |
  | Stinking Cloud (15) | stinking cloud (7) |
  | Wall of Force, Shockstorm, priest Forcefield (25, 44, 126) | force walls (4) |
  | Wall of Ice (37) | ice (8) |
  | Antimagic Cloud (51) | antimagic (6) |
  | Sleep Cloud (19) | sleep cloud (12) |
  | Dispel Fields (18, 145) | dispel (11, `FUN_10b0_7174`: fire and force walls and stinking clouds always; webs 1 in 6, ice 5 in 6, sleep clouds 4 in 6, quickfire 1 in 8, blades 4 in 7) |
  | Wall of Blades (159) | blades (9) |
  | Spray Fields (45) | a code from DS `0x7da` (1 1 1 4 4 5 5 5 6 6 7 7 8 8 9) |
  | Quickfire (60) | quickfire (`FUN_1038_0788`) |
  | Fire / Force Barrier (42, 59) | get_ran(3 / 7, 2, 7) fire to all there, then the barrier ("  You create the barrier.") |
  | Spark, Ice Bolt (1, 31) | get_ran(2, 1, 4) kind 3 / get_ran(min(20, lv + int), 1, 4) kind 5 |
  | Flame (11) | get_ran(min(10, lv / 3 + int + 1), 1, 6) fire |
  | priest Wound (114) | get_ran(min(7, lv / 2 + int + 2), 1, 4) kind 4 |
  | Kill (48) | get_ran(3, 0, 10) + 2 x level + 40 kind 3 |
  | Flame Arrows, Smite, Death Arrows (27, 129, 61) | get_ran(2, 1, 4) fire / get_ran(2, 1, 5) cold / get_ran(3, 0, 10) + level + 3 x int magic, after all are aimed |
  | Fireball, Flamestrike (22, 141) | 3x3 fire of n = min(9, lv x 2 / 3 + int + 1) + 1 dice (Flamestrike x 1.4, else over 10 x 0.8) |
  | Fire Storm (40) | large fire of min(12, lv x 2 / 3 + int + 1) + 2 dice (over 20 x 0.8) |
  | Divine Thud (157) | large magic of min(18, lv x 7 / 10 + 2 x int) dice |
  | Summons (16, 26, 43, 58, 50, 63, 115, 134, 143, 150) | a friendly creature (`FUN_1090_3f2c`) for get_ran(...) + int turns ("  Summon failed.") |
  | Scare, Fear (4, 24) | morale - get_ran(int + 2, 1, 6) / get_ran(min(20, level / 2 + int), 1, 8) |
  | Poisons (10 / 36, 30, 46) | int / 2 + 2 / 4 / 8 |
  | Slow, Dumbfound (12, 13) | slow get_ran(1, 0, 1) + int + 2 / dumbfound int / 3 + 1 |
  | Paralyze (49) | `FUN_1090_3a64(m, -10, 12, 1000)` |
  | priest Stumble, Curse, Holy Scourge (109, 112, 122) | curse int + 4 / int + 2 / level / 2 + 2 |
  | priest Charm Foe (117) | `FUN_1090_3a64(m, -(level / 8 + int), 0, 0)` |
  | priest Disease (118) | disease get_ran(1, 0, 1) + int + 2 |
  | Turn / Dispel Undead (103, 132) | undead only (m_type 8): over Data32 `0x0`[clamp(int x 2 + lv x 4 - level / 2 + 3)] of get_ran(1, 0, 90) resists, else get_ran(2 / 6, 1, 14) (+ 10 for Anama) kind 4 |
  | Ravage Spirit (155) | demons only (m_type 7): the same with lv x 4 - level + 10 and get_ran(1, 0, 100), get_ran(int x 2 + 8, 1, 11) (+ 25 for Anama) |

  A creature spell with nobody there says "  Nobody there"; casting at a
  creature that isn't hostile turns the town (the engine's
  `trigger_town_hostility` stands in for `FUN_1070_23b9`). Approximations:
  the Divine Thud scorch mark (`FUN_1038_1185`) is not drawn.
  The item-cast spells (1000 + n) are still the engine's own: they come
  from the item-use routine `FUN_10c0_2c92`, which is not ported.

  **Barriers, crates and barrels** (`src/engine_objects.cpp`). The EXE keeps
  one byte per square at 1160 − `0x19e4` + x × 0x40 + y: 2 a live special, 4
  web, 8 crate, 0x10 barrel, 0x20 fire barrier, 0x40 force barrier, 0x80
  quickfire. The engine holds webs and quickfire as floor fields and the
  other four in `objects_`.

  - *Placing.* `TOWN.DAT` header + `0x352` holds 50 presets (x, y, int16
    kind 1..8) that set bit kind − 1 (3 web, 4 crate, 5 barrel, 6 / 7 fire /
    force barrier, 8 quickfire). A remembered town brings back its saved
    bits except crates and barrels, which start over
    (`(grid & 0x18) | (saved & 0xe7)`). Doors and portcullises (Data48
    `0x3c88`: 102..106, 119..123, 134..138) and the arrival square are
    cleared. The grid is written to the save (misc_i and setup[4]).
  - *Making.* Barriers (`FUN_1038_0554` / `066e`) need a square with no
    crate, barrel, barrier or quickfire, and clear its web and fields.
    Quickfire (`FUN_1038_0788`) burns up a crate or barrel (its contents are
    lost). Every other field refuses barriers and quickfire; fire, force and
    ice walls also a crate or barrel, fire and ice walls a web, a fire wall a
    live special. A force wall takes the web. Blood and scorch marks
    (`FUN_1038_1185`) need open terrain that hides nothing. Dispel Fields leaves barriers alone; Dispel
    Barrier breaks them.
  - *Sight* (`FUN_1080_0917`): terrain, + 1 for a live special (in town, out
    of combat), + 2 for a web, + 1 for a crate or barrel; a barrier is 5
    (opaque); terrain `0xed`..`0xf2` is always 1.
  - *Pushing* (`FUN_1080_1986`): one square on, if that square is clear.
    Terrain 50..64, 71, 74..78 and 86 swallows the object; otherwise it
    trades places with the pusher. What it holds (items with the contained
    byte) goes along.
  - *The party* (`FUN_10c0:0ee0`, `19b2`): a force barrier stops it ("  Magic
    barrier!"); a fire barrier does get_ran(2, 1, 10) kind 3 to everyone (in
    combat, to the PC); webs web everyone get_ran(1, 2, 3) and go; crates
    and barrels are pushed. All of it comes before the terrain is looked at,
    and the fields again on a wait. The other fields say their name and hurt only in
    combat (fire wall get_ran(1, 1, 6) + 1, force and ice walls get_ran(2,
    1, 6), blades get_ran(4, 1, 8), quickfire get_ran(2, 1, 8)); a stinking
    cloud curses and a sleep cloud puts to sleep in both. Force *walls* no
    longer block the way.
  - *Creatures* (`FUN_1090_2e2b`, `29b3`): a hostile one breaks a barrier
    ("Monster breaks barrier.") when get_ran(1, 0, 100) < mage × 10 + priest
    × 4, a force barrier only in towns 20 and up and never in combat (where
    `FUN_1080_0cff` stops it first). An unbroken fire barrier takes w ≥ 6,
    get_ran(1, 0, 10) ≥ 8 and a creature that isn't timid (docile, or
    friendly outside combat), and burns it get_ran(2, 1, 10), again every turn it stays
    (`FUN_1018_c979`). Crates and
    barrels are pushed, but stop the timid; any left under a creature are
    smashed and their contents freed. A creature moves off (`FUN_1090_107f`)
    a barrier, quickfire, force or blade wall, stinking or sleep cloud, but
    not a fire or ice wall or a web.
  - *Drawing* (`FIELDS.BMP`): marks, loose items, crate (row 0, column 6),
    barrel (0, 7), barriers (row 2, four frames), web (0, 5), quickfire (1,
    7), then force, fire, antimagic, stink, ice, blades, sleep (row 1,
    columns 0..6).
  - *Opening.* The engine's search and operate keys open a crate or barrel
    next to the party (`FUN_1080_0a87`), and operate clears a web
    (`FUN_10c0_3ece`). Not ported: pushing by "Use" without a step, conveyor
    floors moving objects, and the barrel puzzle of `FUN_1088_2248`.

  The last mage spells, through `FUN_1018_1f82`'s creature handlers in
  combat and `FUN_10b0_6032` out of it (Scry and Capture Soul only; the
  other two are combat spells, and the engine's own "  Can only cast in
  combat." stands in for the EXE's spell list leaving them out). Neither
  Scry nor Capture Soul angers the creature.

  | Spell | Effect |
  |---|---|
  | 7 Scry Monster | sound 0x34, the species marked seen (party + 0x7ab2 + species), its record shown (`FUN_1008_1cd3`; the engine's own summary popup); out of combat with nobody there "  No monster there." |
  | 34 Capture Soul | `FUN_1090_3bf8`: "  %s resists." (sound 0x44) when Data48 `0x1dd0`[level / 2] < get_ran(1, 0, 100) x 7 / 10, for ability 12, species 123 and species from 177; else without the soul crystal (special item 25) "Capture Soul: No soul crystal.", a creature over one square "Capture Soul: Monster is too big."; else "  %s is recorded.", the species in slot get_ran(1, 0, 3) of party + 0x791a (drawn again once if full), "Capture Soul: Success!", "  Caught in slot %d.", sound 0x35 |
  | 52 Mindduel | no spell points; a creature with no mage or priest levels "  Can't duel: no magic."; it uses up a charge of a smoky crystal (ability 0x44; none: "  You need a smoky crystal."); `FUN_10b0_6ea7`: the creature turns hostile, "Mindduel!", then up to ten rounds while both stand: get_ran(1, 0, 100) + (level + int) / 2 − its level x 2 (+ 20 with an ability 0x4b item equipped) + (its dumbfounding − the caster's) x 5 + the score x 5, d = get_ran(1, 1, 6). Under 30: "  %s is drained %d.", it gains d, score + 1, and the caster loses d, or with no points left is dumbfounded + 2 ("  %s is dumbfounded."), killed past 7 ("  %s is killed!"). Over 70: "  %s drains %d.", the caster gains d, score − 1, and the creature loses d or is dumbfounded + 2, dying past 7 |
  | 35 Simulacrum | before targeting, a stored soul is chosen (`FUN_10b0_91df`, dialog 0x3dc; here one question per stored soul, "  No souls stored." when none); it costs its level ("Cast: Not enough spell points."), paid at the square; it is summoned for get_ran(3, 1, 4) + int turns ("  Summon failed.") |

  The priest type-1 combat spells (the priest twin of `FUN_1018_b234`, which
  refuses in antimagic but has no encumbrance test). One-PC spells go to the
  PC chosen in the spell dialog (DS `0x3de4`, see phase 2):

  | Spell | Effect |
  |---|---|
  | 0 / 10 Minor Bless / Bless | bless + 2 / max(2, level x 3 / 4 + int + 1) ("  %s blessed.") |
  | 38 Bless Party | each living PC bless + level / 3 ("  Party blessed.") |
  | 58 Avatar | 200 health, poison - 8 (`FUN_10b0_1548`), bless, haste, magic resistance and status 10 at 8, invulnerable 3, webs, disease and dumbfounding cleared ("  %s is an avatar! ") |
  | 31 / 51 / 53 Curse All / Mass Charm / Pestilence | each hostile creature within range (Data32 `0x29e`; no sight test): curse int + 3 / charm `FUN_1090_3a64(m, 28 - int, 0, 0)` / disease int + 3 |
  | 52 Protective Circle | "  Protective field created.", the Data48 `0x8a6` rings round the caster: force walls, ice, blades, antimagic in the middle (`FUN_1018_9a2b` with code 0 keeps each cell's code) |
* The engine follows the EXE's model: a PC is alive while `main_status` is 1,
  whatever its health. A PC at 0 health still acts and can be targeted, and the
  next hit kills it (`FUN_10b0_9e2d`). The party is defeated only when no PC
  has `main_status` 1. Raise Dead brings back dead PCs (2) and Resurrect also
  dust (3); the engine's own "revive at Krizsan" option after a defeat
  revives them too. Lava, pits and the engine's door traps also go through
  `damage_pc` (fire, weapon, weapon), with the engine's own amounts. The
  engine's own Symbiosis spell and starvation still stop at 1 health.
* PC statuses each turn. Outside combat (`FUN_1010_5889`): invulnerability,
  magic resistance, sanctuary, Martyr's Shield, sleep and paralysis (4, 5, 8,
  10, 11, 12) step toward 0 every turn, the poisoned blade (0) every 40th;
  poison (`FUN_1018_aa1e`) every 50th turn outdoors and 20th in town, disease
  (`FUN_1018_abab`) every 100th / 25th, acid (`FUN_1018_ad72`) every turn;
  health + 1 every 50th turn in town (+ 2 every 100th outdoors), spell points
  + 1 every 40th (+ 2 every 80th); Recuperation (trait 10) heals 2 on
  `get_ran(1, 0, 10) == 1`, Chronic Disease (trait 14) diseases 4 on
  `get_ran(1, 0, 110) == 1`; every 4th turn bless and haste/slow step toward
  0, and an ability-`0x2e` item heals `get_ran(1, 0, word + 1)` (× 4 outdoors,
  where it also needs `get_ran(1, 0, 10) == 5`). In combat, at the end of
  each round (`FUN_1018_43f2`): every 4th round bless, haste/slow and the
  party's hiding step down and the `0x2e` item heals; every round statuses 4,
  5, 8, 10, 11, 12 step toward 0, and 1 in 11 an ability-`0x2a` item hastes
  ("Helm of speed glows."), `0x2f` blesses ("Necklace glows." / "Gauntlets
  glow."), `0x5f` takes 2 bless ("%s starts dancing!"), and 1 in 13 `0x62`
  poisons 2 ("%s feels ill."); poison every 2nd round, disease every 3rd,
  acid every round. Poison does `get_ran(poison, 1, 6)` poison damage and
  drops 1 on `get_ran(1, 0, 8) < 6` (again with trait 7); disease rolls
  `get_ran(1, 1, 10)`: poison 2, slow 2, drain 5 experience, curse 3,
  dumbfound 3 or "  %s unaffected.", dropping 1 on a `get_ran(1, 0, 7)` of 0
  (always with an ability-`0x43` item); acid does `get_ran(acid, 1, 6)`
  magic damage and drops 1. All three go through `FUN_10b0_9676`, so they
  can kill. Not ported: food (every 1000 turns in the EXE) is still the
  engine's own.
* Keep of Rentar-Ihrno 26: the ending screen (`FUN_1098_0e09`) is a log line.
* `FUN_1090_03f3`'s spot search loops until a wandering location is more than
  4 squares from the party or outside the town rectangle; the EXE would hang if
  none is, the engine gives up after 1000 tries.
* Dial dialogs 0xcdf, 0xcf4 and 0xd39 are shown as information only; their
  clickable dials aren't modelled.
* Talk specials and special deaths that change creatures use the creature's slot
  in the town record (`start_idx`); talk node 140 moves creature 5 directly.
* Outdoor erased specials are remembered for the session. The EXE clears the id
  in its loaded sector data, which is never saved and is reloaded from
  `OUTDOOR.DAT` when the sector scrolls out, so the engine remembers them longer.
* A remembered town's creatures (below) are written with the EXE's record
  layout, but the engine fills only what it models; status words, spell points
  and byte `+ 0x47` (facing) are 0.
* The fresh-load branch of `FUN_10d8_0107` also drops any creature whose start
  square is outside the town rectangle (`FUN_1080_02e9`), and a few other
  checks (`FUN_1080_0fee` for wide creatures, start species `M`/`{`); the
  engine doesn't do those yet.

## Erased specials and remembered towns

Each town tile has a flag byte (`misc_i`, 64×64 at DS 1160:e61c, read with
`FUN_1038_01d3`). Bit `0x02` marks a live special. The town loader sets it for
every non-zero special id (Code9), and `FUN_1038_0282` clears it when a one-shot
special fires.

On leaving a town (Code28), `misc_i` is copied into one of four slots,
`setup[4][64][64]` (DS 1160:a61c), tagged with the town number at
`creature_save[i].which_town` (party + `0x29a6 + i × 0x1594`). A town that
already has a slot reuses it; otherwise slot `party + 0x831c` is taken and that
index advances mod 4. On entry, a town with a slot gets
`misc_i = (misc_i & 0x18) | (setup[i] & 0xe7)`. Any other town starts fresh, so
its one-shot specials fire again. Unused slots hold town 200.

The same slot also keeps the town's creatures (`creature_save`). On leaving,
Code28 (10d8:25c0) copies the town's whole creature block (town data
`1160:0x1427`, `0x1594` bytes) to party `+ 0x1416 + i × 0x1594`: 60 records of
`0x5c` bytes, then the town number at `+ 0x1590` (that is the
`0x29a6 + i × 0x1594` word above) and the town-hostile flag at `+ 0x1592`
(set by `FUN_1070_23b9`). A record is `+ 0` active, `+ 2` attitude, `+ 4`
species, `+ 5/6` location, `+ 7` the `0x44`-byte monster record built by
`FUN_1090_0000` from the Data39 columns (`+ 9` health, `+ 0xb` maximum, ...),
`+ 0x4b` mobile, `+ 0x4c` summoned, `+ 0x4e` the 14-byte creature start record.
On entering a town that holds a slot (Code28.c:138-176) the slot's block comes
back instead of the start list: creatures whose saved square is outside the
town rectangle and summoned ones are dropped, the rest go back to their start
squares with full health, and time flags 4..6 are checked again; the emptying
rules then apply as for a fresh town. So a remembered town keeps its dead dead
and stays hostile. The engine does this in `Engine::save_town_creatures_to_slot`
and `Engine::restore_town_creatures`; its monster records match the EXE's in
`exile3.sav` byte for byte (health, spell points, statuses and facing aside).

Where these live in `.SAV`: `setup` comes right after the party record, and the
current town's `misc_i` is at byte 183609, after the stored items and the
`0x9100 + 0x6540` and DS:5cb1 blocks. The engine reads both in
`WorldData::load_save` and turns them into `spent_specials_`
(`specials::erased_from_misc`); saving writes them back.

## Shops (`FUN_1020_0082`, stock built by `FUN_1020_0ebe`, Code5)

`FUN_1020_0082(type, first, last, level, title)`. There is no list per shop: the
stock is a range of a shared table, picked by type.

| Type | Stock | Item code |
|---|---|---|
| 0, 1, 2 | Master items `Data33 + 0x2a0` (249 words), entries `first..last` | master item |
| 3 | Healer: services by the PC's state, prices at `Data48 + 0xa7e` | 700..708 |
| 4 | Food records `Data33 + 0x1652` (63 bytes each; byte 2 = food added) | 600 + i |
| 5..9 | The party's lists at party `+ 0x6ccc + (type − 5) × 0x276`, ten 63-byte items each, filled at random by `FUN_1070_41a4` / `FUN_1070_4025` (the loot generator) | 1000 × (type − 4) + i |
| 10, 11 | Mage / priest spells: shop index i sells spell `Data48 + 0x2049`[i] / `0x21e2`[i] at cost `0x2070`[i] / `0x2194`[i] (38 / 39 entries) | 800 / 900 + i |
| 12 | Alchemy recipe i at cost `Data48 + 0x22e6`[i] (17 recipes, names at Code20 `0x93b0`) | 500 + i |

* Cost: an item's value, times its charges (item byte 7) if it has any; food uses
  its value. Price = cost × `Data48 + 0xa90`[level] / 10 (5, 7, 10, 13, 16, 20,
  25 for levels 0..6).
* In a town numbered below 20 (the plague towns) the level rises by `town % 4`,
  except for types 5..9; the level is then capped at 6.
* Town shops are talk nodes (`%d^%4s^%4s^%d^%d^%d^%d^%d^%d`: personality, two
  keys, type, then numbers a, b, …). `first` and `last` are the shopkeeper's
  creature start bytes 6 and 7. Node 5 → type 1, 7 → 0, 11 → 4, 12 → 2, 14..16 →
  10..12 (all at level a), 17 → type a + 5 at level b + 1, 18 → healer.
* Item byte 6 is the metal tier (1 bronze, 2 iron, 3 steel), not charges.
* Item flag bytes (63-byte item records): 15 identified, 16 property (TOWN.DAT
  preset byte 8), 17 magic (the enchanter skips weapons that have it), 18
  contained (preset byte 9). There is no cursed flag: an item is cursed while its
  ability (byte 10) is 14 or 95, and Remove Curse sets the ability to 0. Saves
  written by the engine before this was fixed have byte 17 set on most items.
* Every item the engine creates from a master item (`Engine::make_pc_item`) is
  the record `FUN_1068_0045` builds, so weight (byte 19) and the flag bytes come
  from the master item. Shop purchases are then marked identified (byte 15 = 1,
  as `FUN_1020_06d9` does); items given by specials or found in towns are not,
  so 224 master items, all body armour among them, start unidentified.

The engine (`Engine::exe_shop`) does types 0..2, 4, 5..9 and 10..12; only the
healer (type 3) is still its own. Talk nodes 14..16 open types 10..12.

* Spells (`FUN_1020_06d9` cases 8, 9): no skill check; the selected PC learns
  the spell unless it knows it ("You already have this spell."). Mage spells are
  PC `+ 0x6bc`, priest spells `+ 0x67e` (`FUN_10b0_7259` checks skill 9 against
  `0x6bc` and skill 10 against `0x67e`). An Anama member (party byte `0xac` == 3)
  buying a mage spell is asked to leave (dialogs `0xbe9`, `0xbea`): `0xac` = 1,
  special item 39 = 0, and each PC loses 6 maximum SP, 2 Priest Spells and each
  priest spell 30..61 with chance 2 in 3.
* Recipes (case 5): party `+ 0x831e`[17] marks the recipes known; a known one
  isn't sold again. The brewing screen (below) offers only known recipes.

### Alchemy (`FUN_10b0_88f4`, dialog `FUN_10b0_8d45`, Code23)

Menu command 1000 in `FUN_1010_10b7` calls `FUN_10b0_88f4` only in town mode
(mode 1); otherwise "Alchemy: Only in town." (so not outdoors and not in
combat). The engine: `Engine::open_alchemy`, `alchemy_can_brew`, `brew_recipe`;
its screen (`Y`) shows the same 17 rows, picked with a..q or the mouse, for
the selected PC.

1. Pick a PC (`FUN_1070_3479`), then a recipe. The dialog lists all 17 recipes
   as "name (skill n)" (names at Code20 `0x93b0`); a recipe's button is disabled
   unless party `+ 0x831e`[r] is set and the PC's Alchemy (skill 12) is at
   least the skill needed.
2. No free slot (`FUN_1070_0a5f`): "Alchemy: Can't carry another item."
3. Each herb is the first item whose byte 10 (ability) equals the recipe's
   ingredient (`FUN_1070_06f4`). Either missing: "Alchemy: Don't have
   ingredients." Herbs: 52 Holly, 53 Comfrey Root, 54 Glowing Nettle, 55
   Wormgrass (and Asp Fangs), 56 Mandrake Root, 57 Ember Flowers, 58 Graymold.
4. Sound 8, then one charge comes off each herb (`FUN_1070_0ceb`; at 0 charges
   the item is removed). Both slots are found before either is used, so if the
   first herb is used up and sat before the second, the charge comes off the
   item that moved into the second herb's old slot. The engine does the same.
5. Roll `get_ran(1, 0, 100)`. If `fail[skill − needed]` is greater:
   "Alchemy: Failed.", a thrown-away `get_ran(1, 0, 1)`, sound 41. The herbs
   are gone either way.
6. Otherwise the product is `FUN_1068_0045(product)` with byte 15
   (identified) = 1, one more charge (byte 7) at 5 or more over the skill needed
   and another at 11 or more, and for a potion (variety 7) the graphic (byte 9)
   + `get_ran(1, 0, 2)`. `FUN_1070_01d1` gives it to the PC ("No room in
   inventory." if refused, else "Alchemy: Successful."). `FUN_1070_01d1` also
   checks the weight the PC can carry; the engine has no weights, so it only
   checks that the PC is alive and has a slot.

Data48 tables, one word per recipe (`fail` is indexed by skill − needed):

| r | Recipe | Herbs | Skill | Product (master item) |
|---|---|---|---|---|
| 0 | Weak Curing Potion | 52 | 1 | 272 Weak Curing P. |
| 1 | Weak Healing Potion | 53 | 1 | 273 Weak Healing P. |
| 2 | Weak Poison | 52 | 1 | 176 Weak Poison |
| 3 | Weak Speed Potion | 53 + 55 | 3 | 276 Weak Speed P. |
| 4 | Medium Poison | 55 | 3 | 177 Medium Poison |
| 5 | Medium Healing Potion | 54 | 4 | 265 Medium Healing P. |
| 6 | Strong Curing Potion | 54 | 5 | 256 Strong Curing P. |
| 7 | Medium Speed Potion | 55 + 54 | 5 | 268 Medium Speed P. |
| 8 | Graymold Salve | 58 | 7 | 350 Graymold Salve |
| 9 | Weak Energy Potion | 55 + 54 | 9 | 274 Weak Energy P. |
| 10 | Potion of Clarity | 58 + 52 | 9 | 285 Potion of Clarity |
| 11 | Strong Poison | 52 + 55 | 10 | 178 Strong Poison |
| 12 | Strong Healing Potion | 58 + 53 | 12 | 257 Strong Healing P. |
| 13 | Killer Poison | 56 | 12 | 179 Killer Poison |
| 14 | Resurrection Balm | 57 | 9 | 351 Ressurection Balm |
| 15 | Medium Energy Potion | 56 + 55 | 14 | 266 Medium Energy P. |
| 16 | Knowledge Brew | 56 + 57 | 19 | 217 Brew of Knowledge |

Offsets: first herb `0x30ba`, second herb `0x30dc` (0 = none), skill needed
`0x30fe` (the dialog reads its copy at `0x316a`), failure chance `0x3120` (20
words: 50, 40, 30, 20, 10, 8, 6, 4, 2, then 0), product `0x3148`.

### Merchant lists and the random item generator

The five lists for types 5..9 are refilled by `FUN_1070_41a4`
(`Engine::restock_merchants`). Slot `i` of every list gets
`FUN_1070_4025(level)` (`Engine::random_item`) with level `Data48 + 0x1c62`[i]
= 1, 1, 1, 1, 2, 2, 2, 3, 3, 4. Gold (variety 3) and food (variety 11) become the
blank record, and byte 15 (identified) is set to 1 in every slot.

`FUN_1070_4025` takes a roll `get_ran(1, 0, 41)`, adds 3 at level ≥ 3 and 3 more
at level 4, and looks up the picker in `Data48 + 0x1c02` (48 words). If the
result has variety 0 its value (bytes 13..14) is cleared. `get_ran(n, lo, hi)`
(`FUN_1048_004f`) adds up `n` rolls of `lo + rand() % (hi − lo + 1)`. `l` is the
level:

| Picker | Code14 | Master item | Adjustments |
|---|---|---|---|
| 1 | `00cb` | 1 (food) | graphic + 0..2, bytes 2..3 = 5..10, variety 0 unless `get_ran(0..2)` = 1 |
| 2 | `014a` | 1 in 51: `0x18a + 0..7`; otherwise `(l − 1) × 16 + 35 .. 98`. Blank at level 0 | |
| 3 | `01e3` | `(l − 1) × 5 + 0x7c .. 0x8e`. Blank at level 0 | |
| 4 | `0395` | `0x8f..0x9d` if `get_ran(0..100) < (4 − l) × 20`, else `0xf7..0xff` | |
| 5 | `0258` | `Data48 + 0x1852`[2l .. 15] | |
| 6 | `055f` | `100..0x79` if the roll above passes, else `0x11e..0x127` | charges + `get_ran(0..l)` − 1, except variety 4 or 0x17, or ability 0x41 |
| 7 | `03f7` | `Data48 + 0x18b0`[0..16] if `get_ran(0..80) < (4 − l) × 20`, else `0x100..0x11d` | charges +1 if `get_ran(0..6) ≤ l`, +1 if `get_ran(0..10) ≤ l`; graphic + 0..2 |
| 8 | `04d6` | `0xb4..0xd8`, or `Data48 + 0x18d2`[0..22] if `get_ran(0..80) < (4 − l) × 20` | |
| 9 | `069c` | 1 in 13: `0x176 + 0..1`; otherwise `0x128..0x132` | charges + `get_ran(−1..l)` |
| 10 | `072c` | `Data48 + 0x1900`[0..14] if `get_ran(0..85) < (4 − l) × 20`, else `0x141..0x14c`. Below `0x147` it drops by 7 if `get_ran(0..7) ≤ l`, and again if `get_ran(0..8) ≤ l` | graphic + 0..2 |
| 11 | `0817` | `Data48 + 0x191e`[0..23] | |
| 12 | `0600` | `0xb0 + get_ran(0..3)`, +1 if below 3 at level ≥ 3, and +1 again if still below 3 at level 4 | charges as picker 7 |
| 13 | `02b9` | `Data48 + 0x1872`[2l .. 11 + l] | |
| 14 | `0327` | `Data48 + 0x1892`[2l .. 10 + l] | |

Item byte 7 is charges, byte 9 is the graphic and byte 2 is the item level.
`FUN_1068_0045(id)` turns master item `id` (Data38, 59 bytes) into a 63-byte
record with `FUN_1068_0886`. Ids outside 0..414 give the all-zero record at
DS:0x1812. Bytes 0..15 are copied. Bytes 16 and 18 are 0. Bytes 17, 19 and 20
come from master bytes 16, 17 and 18. Bytes 21..22 are the word at DS:0x194e
(0). The names move from master bytes 19 and 44 to 23 and 48. The EXE copies the
names with `strcpy` over stack memory, so in its saves the bytes after each
name's terminator are garbage. (`Engine::make_pc_item` still uses its own,
older layout.)

When the lists are refilled (the engine does all of these):

* New party: `FUN_10b0_053c` (Code23) clears the lists, then calls `FUN_1070_41a4`
  and `FUN_1008_3c91`.
* Every 4000 turns: in `FUN_1010_5889` (the per-turn step), when the party's age
  is a multiple of 4000 it calls `FUN_1070_41a4` and `FUN_1008_3c91`, then clears
  party bytes `0xc50..0xc59` (once-per-restock treasure flags; sector 88 uses
  `0xc50`). The same routine also moves the age outdoors to the next multiple of
  10, or 5 on horseback, which keeps the check in step.
* Debug keys in `FUN_1010_4890`: `=` (with debug mode on) and `W`. The engine has
  no debug keys.

`FUN_1008_3c91` (`Engine::generate_job_offers`) posts new job board offers with
every restock. Six boards (sectors at `Data48 + 0x2ae`) have four 12-byte slots
each at party `+ 0x835f + board × 0x30 + slot × 0xc`:

| Offset | Value |
|---|---|
| +0 | Job type, `get_ran(0..5)`; 0 (no job) if the destination has no town or is in the board's own sector |
| +4 | Type 2: 0..9. Type 3: 58..88 or 115..137. Types 4, 5: 10..15 |
| +6 | Days allowed. With d = whole-number distance in sectors: type 1 `0..3 + 3(d+1)`, 2 `0..4 + 3(d+1)`, 3 `2d6 + 5(d+1) + 10`, 4–5 `0..1 + d` |
| +8 | Destination 0..39: town at `Data33 + 0x0` (−1 = none), sector at `Data33 + 0x50` |
| +10 | The board |

All 120 offers in the shipped saves fit these rules.

#### The job boards

**Opening a board.** Talk node type 25 (case 25 of the talk-node switch in
`FUN_1020_1d1d`, Code5 `0x2c0a`) opens board `extra 1`. If the board's
probation byte (party `+ 0x847f + board`) is set, the node's own reply is shown
instead ("You're on probation..."). Otherwise the reply is cleared, sound 0x33
plays, `FUN_1008_40cb(board)` runs, and the reply becomes "You conclude your
business." Five nodes use type 25:

| Board | Sector | Person (personality) | Towns |
|---|---|---|---|
| 0 | 0x902 | Valoda (94) | Krizsan (towns 0..3) |
| 1 | 0x600 | Grunders (147) | Shayder (4..7) |
| 2 | 0x603 | Levin (235) | Sharimik (8..11) |
| 3 | 0x403 | Lyle (280) | Lorelei (12..15) |
| 4 | 0x206 | Alzon (351) | none: no creature in TOWN.DAT has personality 351 |
| 5 | 0x000 | no node | |

So boards 4 and 5 get offers but nobody in the shipped scenario shows them.

**The dialog** (`FUN_1008_40cb`, resource 0x3bf; the engine draws it with
`Engine::render_job_board_panel`). Item 13 is today's day. Items 4, 6, 8, 10 are
the offers' text (`FUN_10d0_2540`); an empty offer (type ≤ 0) gets blank text
and its Take button (5, 7, 9, 11) is hidden. If all four of the party's job
slots are in use, all four Take buttons are hidden and item 14 says "You have
four jobs." Item 1 closes the dialog.

**Taking a job** (`FUN_1008_3e97`, buttons 5/7/9/11 = offer `(button − 5) / 2`):
the 12-byte offer is copied into the first free job slot at party `+ 0x832f +
i × 0xc` (free = type 0), `FUN_10d0_548b()` (today) is added to `+6`, turning
the days allowed into a deadline, and the offer's type is set to 0.
(`Engine::take_job_offer`.)

**Text and pay** (`FUN_10d0_2540(record, buf, &pay, active)`, Code27;
`Engine::job_text`). The person is string list 19, index `dest + 1`; d is the
distance from the board's sector (`Data48 + 0x2ae`) to the destination's
(`Data33 + 0x50`). The time reads "within N days" on an offer and "by Day N" on
a job taken; the lead-in is "We need someone to" / "You must". Pay depends only
on the type and d:

| Type | Pay | Text |
|---|---|---|
| 1 | 60d + 60 | Message: ... convey an important message to *person* *time*. |
| 2 | 70d + 75 | Delivery: ... deliver *cargo* (list 19, `40 + value`) to ... |
| 3 | 150d + 400 | Magical Supplies: ... slay a *monster* (list 2, `value`) and take its body to ...; once slain (`value` < 0): ... deliver monster parts to ... |
| 4 | 140d + 200 | Rush Delivery: ... deliver *cargo* to ... Time is of the essence. |
| 5 | 120d + 150 | Rush Message: ... an incredibly urgent message to ... Time is of the essence. |

Each ends "Pay is N gold." The status area's "Your current jobs:" list
(Code27 `0x1081`) shows the party's jobs with the "by Day" wording; the engine
adds them to its Jobs window.

**Slaying the monster.** When a creature dies (`FUN_10c0_5051`, for creatures
that aren't summoned), every type 3 job whose `+4` equals the creature's
species shows text 19:72 and gets `+4 = −1`. (`Engine::on_monster_killed`; the
engine doesn't track summons, so it doesn't make that exception.)

**Finishing a job.** When a conversation starts (`FUN_1020_1484`, Code5
`0x16a8`), with `p` the personality (20 counts as 19 if any of plot bytes
0xc85, 0xc87, 0xc8a is set), every job with type > 0 whose destination person
`Data33 + dest × 2` is `p` is finished: a type 3 job with `+4 > 0` (monster not
yet slain) only shows text 19:71; any other shows text 19:(60 + type), pays the
job's reward (`FUN_1070_05e6(pay, 1)`, computed as above with the board in
`+10`) and clears the slot. (`Engine::complete_jobs_for`, from `start_talk`.)

**Deadlines.** In `FUN_1010_5889`, when the day has changed during the turn
(before the restock check): for each of the six boards, `get_ran(1, 0, 50) ==
25` clears its probation byte; then every job with `+6 <` today shows text
19:70, sets the probation byte of its board (`+10`) and is cleared. The engine
runs this (`Engine::check_new_day`) after each turn's time step in town,
outdoors and in combat.
Buying from a list (`FUN_1020_06d9`, item code `(list + 1) × 1000 + slot`)
zeroes that slot's variety, so the item stays gone until the next restock.
`Engine::buy_shop_item` does the same.

`FUN_1070_4025` is also the monster treasure roll: `FUN_1070_3afb`
(`Engine::drop_monster_treasure`) calls it for loot when a creature that wasn't
summoned dies (`FUN_10c0_5051`, treasure class = creature `+ 0x21`, Data39
`0xed8`; level = creature level / 2).

* Gold: class 1 `get_ran(2, 1, 7) + 1`, else `(get_ran(1, 0, 6 × class +
  2 × level + 10) + 5) × class`; +1 if the party's levels total ≤ 12, +2 more
  if they total ≤ 60 and the gold is over 2. Over 3 gold, master item 0 gets
  the amount as the word at bytes 2..3 and is placed on some rolls.
* Five item rolls i: skipped unless `get_ran(1, 0, 100) ≤ party Luck +
  chance[class][i]` (`0x1ad4`) and level[class][i] (`0x1a98`) ≥ 0. The item's
  value must lie between `min = base[level][get_ran(0..9)]` (`0x1b9e`) and
  `max = (Luck / 3 + 2 × (class − 1) + level + min) × mult[level][get_ran(0..9)]`
  (`0x1b3a`); 1 time in 1001 the window is 100..10000. Up to three items are
  rolled; the third is dropped only if over the maximum.
* Picking up gold adds that word (capped at 3000), food (variety 11) adds it to
  the food (`FUN_1070_2bbe`). Gold and food presets in `TOWN.DAT` put preset
  `+ 4` there. Variety 4 is a bow, not food.
