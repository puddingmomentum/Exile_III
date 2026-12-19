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
| Per-sector outdoor handlers | (none yet) | Not started |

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
| `FUN_10e0_09e5(loc)` | 6 | Lever dialog 1020; flips terrain 243 ↔ 244 at loc; returns 0 (left alone), 1 (now 243) or 2 | high |
| `FUN_1090_4053(group, attitude)` | 10 | Creatures with start byte 8 == group appear (group cleared, attitude set) | high |
| `FUN_1080_1b1f(x, y, a, b)` | 10 | Swap terrain a ↔ b at (x, y) | high |
| `FUN_10b0_302f()` | 5 | Party total of skill 11 (Mage Lore) | high |
| `FUN_10b0_366a(code)` | 6 | Whole party learns a spell: 0..61 priest, 100..161 mage | high |
| `FUN_10b0_1509(n)` / `FUN_10b0_1fb3(n)` | – | Heal / restore SP of each living PC, capped at max | high |
| `FUN_10b0_1ff2(n)` | – | Award experience to each living PC (`FUN_10b0_20b5`) | likely |
| `FUN_10b0_95db(status)` | – | Set every living PC's main status (2 = dead) | high |
| `FUN_1040_2c2d(cx, cy, x, y)` | 4 | Set the outdoor position (sector cx, cy, offset x, y) | high |
| `FUN_10e0_0806` / `FUN_10e0_0907` | – | Send one PC on alone (party + 0xc64..0xc67) / bring the party back together | likely |
| `FUN_1018_99f2(loc, n)` | 3 | Area-effect routine (spell fields and explosions) at loc | unknown |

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

## Traps (`FUN_10e0_03ae`)

Type ≥ 20 is type − 20 at triple strength; type 0 picks 1..4 at random; 5 and 6
do nothing. Disarm: `Disarm Traps + Luck / 2 + 3 − level / 10` (+2 more with an
ability-61 item), clamped to 0..20, indexes the table at DS 1178:3cd8
(5, 30, 35, 42, 48, 55, 63, 69, 75, 77, 78, 80, 82, 84, 86, 88, 90, 92, 94, 96, 98);
the trap is disarmed if that beats a 0..100 roll (−6 without PC trait 4, +10 for
types 8 and 11). Effects: 1 = (level/14 + 2)d10 to the PC, 2 = poison the PC
(level/14 + 3), 3 = poison everyone (level/14 + 2), 4 = (level/13 + 3)d8 to
everyone, 7 = −40 XP, 8 = wake the town, 9 = 15d8 to everyone, 10 = disease
everyone, 11 = town turns hostile.

## Known approximations in ported code

* Traps: the EXE asks which PC springs a `who == 7` trap; the active PC does.
  The disarm bonus from `FUN_xxxx(pc, 1)` isn't decoded (0 is used), and type 10's
  disease amount is a guess (3).
* `FUN_1018_99f2` (area effect) is approximated as a burst plus n damage to
  every PC (towns 29 and 63).
* Ghikra 14/16 split and rejoin the party; the engine moves the whole party.
* Keep of Rentar-Ihrno 26: the four wandering monsters `FUN_1090_03f3` summons
  aren't created, and the ending screen (`FUN_1098_0e09`) is a log line.
* Dial dialogs 0xcdf, 0xcf4 and 0xd39 are shown as information only; their
  clickable dials aren't modelled.
* Talk specials and special deaths that change creatures use the creature's slot
  in the town record (`start_idx`); talk node 140 moves creature 5 directly.
* Outdoor erased specials are remembered for the session. The EXE clears the id
  in its loaded sector data, which is never saved and is reloaded from
  `OUTDOOR.DAT` when the sector scrolls out, so the engine remembers them longer.
* The engine doesn't keep `creature_save`. When it gives a remembered-town slot
  to a different town, the slot's monster records still belong to the old town,
  so the original EXE would restore the wrong monsters there.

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

Where these live in `.SAV`: `setup` comes right after the party record, and the
current town's `misc_i` is at byte 183609, after the stored items and the
`0x9100 + 0x6540` and DS:5cb1 blocks. The engine reads both in
`WorldData::load_save` and turns them into `spent_specials_`
(`specials::erased_from_misc`); saving writes them back.
