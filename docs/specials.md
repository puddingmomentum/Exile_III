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
| Running an EXE dialog (`FUN_1070_31cd`) | `Engine::run_exe_dialog` | Done for 1- and 2-button dialogs |
| Per-town scripted handlers | `src/engine_specials.cpp` | Krizsan (towns 0–3) ported; 100 to go |
| Per-sector outdoor handlers | (none yet) | Not started |

Scripted ids with no ported handler currently do nothing. The older bespoke
handlers in `Engine::run_town_special` (Ghikra, Goblin Lair, Bandit Hideout and
the plague lairs) were written for this project, not taken from the game. Replace
each one when its town's real handler is ported.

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
| `FUN_10e0_00ec(item, flag*, dialog)` | 99 | One-time treasure dialog. `item` 1000–1999 = food + (item − 1000), 2000–2999 = gold + (item − 2000), 300–399 = special item (item − 300), else a normal item. Sets `*flag = 20` | high |
| `FUN_10e0_03ae(who, flag*, dialog, trap)` | 36 | Trap dialog (Flee/Onward), then a disarm roll and trap effect by type (1 dmg, 2/3 status, 4 party dmg, 7 disease, 8 wake town, …). `who == 7` asks which PC | likely (arguments partly lost) |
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
| `FUN_1008_386f` | 34 | Message with picture 14 | unknown |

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
| 21 | `FUN_1078_0b66` | Code16 |  |
| 22 | `FUN_1078_155e` | Code16 |  |
| 23 | `FUN_1078_19df` | Code16 |  |
| 24 | `FUN_1078_1e05` | Code16 |  |
| 25 | `FUN_1078_222d` | Code16 |  |
| 26 | `FUN_1078_259e` | Code16 |  |
| 27 | `FUN_1078_294f` | Code16 |  |
| 28 | `FUN_1078_3303` | Code16 |  |
| 29 | `FUN_1078_37c4` | Code16 |  |
| 30 | `FUN_1078_3c6f` | Code16 |  |
| 31 | `FUN_1078_4089` | Code16 |  |
| 32 | `FUN_1078_4491` | Code16 |  |
| 33 | `FUN_1078_45b8` | Code16 |  |
| 34 | `FUN_1078_4918` | Code16 |  |
| 35 | `FUN_1078_4a82` | Code16 |  |
| 36 | `FUN_1078_4cde` | Code16 |  |
| 37 | `FUN_1078_52ae` | Code16 |  |
| 38 | `FUN_1078_55ff` | Code16 |  |
| 40 | `FUN_1088_0000` | Code18 |  |
| 41 | `FUN_1088_0586` | Code18 |  |
| 42 | `FUN_1088_08c7` | Code18 |  |
| 43 | `FUN_1088_0ab5` | Code18 |  |
| 44 | `FUN_1088_0305` | Code18 |  |
| 45 | `FUN_1088_040d` | Code18 |  |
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
| 60 | `FUN_1088_4745` | Code18 |  |
| 61 | `FUN_1088_4f13` | Code18 |  |
| 62 | `FUN_1088_5233` | Code18 |  |
| 63 | `FUN_1088_5402` | Code18 |  |
| 64 | `FUN_1088_56f5` | Code18 |  |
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
| 103 | `FUN_10b8_2def` | Code24 |  |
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

## Known approximations in ported code

* Krizsan specials 3/4 (trapped warehouse floor): the trap type passed to
  `FUN_10e0_03ae` isn't recovered, so the engine's own trap check
  (`check_and_disarm_trap`) stands in.
* Krizsan special 6 gives special item 22 (`item 322`). The EXE indexes special
  items as 16-bit values from `DS:0x0c` (`item * 2 − 0x24c`), but the save loader
  reads them as 55 bytes. Check the layout before relying on indices above ~27.
* Erased one-shot specials are remembered for the session only. They aren't yet
  written to `.SAV`, and town ones reset when you re-enter the town.
