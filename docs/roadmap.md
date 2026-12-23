# Exile III: Ruined World — Completion Roadmap

This roadmap tracks the remaining work to reach full 1:1 behavioral parity with
`EXILE3.EXE`, building on the porting ledger in [`docs/specials.md`](specials.md).

---

## Phase 1 — Core Engine Parity & Persistence Foundations ✅ Complete
*Fix the remaining structural gaps that other ported handlers depend on.*

1. **Unified 63-byte item builder (`FUN_1068_0045`) & carry weight (`FUN_1070_01d1`)** — Done
   - `PcItem::weight` (byte 19) decoded in `decode_item_record`; 16-byte `traits` (`0x70c..0x71b`, including Frail).
   - `item_weight` (`FUN_1070_094b`), `pc_max_weight` (`FUN_1070_082e`), `pc_carry_weight` (`FUN_1070_08aa`), and `pc_give_item` (`FUN_1070_01d1`, incl. auto-equip cursed ability `129`) wired into shops, alchemy, and item transfer.
2. **`creature_save` persistence (`party + 0x29a6`)** — Done
   - `remember_current_town()` copies the town's creature block into `party + 0x1416 + slot * 0x1594` (EXE layout, monster records from `FUN_1090_0000`, town number at `+ 0x1590`, hostile flag at `+ 0x1592`); `enter_town` restores it for remembered towns (`FUN_10d8_0107`).
3. **Outdoor 96×96 rolling viewport (`party + 0x12e2`)** — Done
   - `update_outdoor_view_corner()` shifts `(base_out_c_x_, base_out_c_y_)` by `FUN_1010_7169`'s rules (west x < 6 and 0 < cx < 7, east x > 90 and cx < 5, north y < 6, south y > 90 and cy < 8) and keeps `party_rec_[0x12e2..0x12e3]` in sync.
4. **Shared special helpers** — Done
   - Party split/rejoin (`FUN_10e0_0806` / `FUN_10e0_0907`, `party + 0xc64..0xc67`, `main_status += 10`).
   - Explosion (`FUN_1018_99f2`): 3×3 Data32 pattern, obscurity masking, `get_ran(n, 1, 6)` fire damage, through the shared `FUN_1018_9a2b` port (`Engine::pattern_effect`).
   - Town wandering monster spawner (`FUN_1090_03f3` town branch, `TOWN.DAT` header `+0x04/+0x14`) wired into Keep of Rentar-Ihrno special 26.
   - Traps (`FUN_10e0_03ae`): disarm adds `2 × (Dex bonus + 2 with an equipped ability-61 item)`; case 10 is `FUN_10b0_16e6(pc, 2)` with its resistance roll.
- **Exit Gate:** All Phase 1 headless CTests passing in `tests/test_exile3.cpp`.

---

## Phase 2 — Shops, Loot & World Economy Parity ✅ Complete
*Finish the remaining non-combat world systems.*

1. **Post-combat item drops (`FUN_1070_3afb`)** — Done
   - Loaded `Data39 + 0x0ed8` (`monst_treasure`) and all 5 `Data48` treasure tables (`0x1a98`, `0x1ad4`, `0x1b10`, `0x1b3a`, `0x1b9e`).
   - Ported `drop_monster_treasure()` (`FUN_1070_3afb`) on top of `Engine::random_item` (`FUN_1070_4025`), including Luck/level gold scaling, 1-in-1001 jackpot roll, magic/cursed filters, and Item Lore (`skills[13]`) auto-ID.
2. **Healer shop (Type 3, `Data48 + 0xa7e`)** — Done
   - Ported `FUN_1020_0ebe` case 3 and `FUN_1020_06d9` case 7 (`700..708`) into `Engine::exe_shop` and `Engine::buy_shop_item` with verbatim EXE service names, `Data48 + 0xa7e` prices, plague markup, per-PC `Tab` switching, and automatic stock rebuild.
3. **Summoned-creature tracking (`FUN_10c0_5051`)** — Done
   - Added `TownCreature::summoned` (`creature_data_type + 0x4c`, persisted in `.SAV` & `creature_save`); temporary summons (`1..99`) expire over turns and skip slay jobs, XP, town kill counts, and treasure drops.
4. **Help tip 54 (`FUN_1008_38d6`)** — Done
   - Ported `show_help_tip()` (`RT_STRING 3000 + tip`, `party + 0x7d1a + tip`, respects `party + 0x0c7c`) and invoked tip 54 before scripted town and outdoor specials.
- **Exit Gate:** All Phase 2 headless CTests passing in `tests/test_exile3.cpp`.

---

## Phase 3 — Main Campaign Town Handlers (Wave 1: ~19 handlers)
*Make the entire start-to-finish main plot 100% EXE-faithful.*

1. **Remaining 4 Plague Cities (Code16):** Shayder (`4–7`), Sharimik (`8–11`), Lorelei (`12–15`), Gale (`16–19`).
2. **Remaining Main-Plot Dungeons & Fortresses (Code16 / Code18):**
   - Slime Pit L1 (`22`), Filth Factory L1 (`26`)
   - Castle Troglo (`28`), Caves of the Giants (`30`)
   - Tower of Shifting Floors L1/L2/Basement (`32`, `33`, `108`)
   - Blackcrag Fortress (`34`), Keep of Tinraya (`35`, `36`), Great Walls (`37`)
   - Portal Fortress (`40`), New Cotra (`42`), New Formello (`43`)
3. **Interactive Dial Puzzle Dialogs (`0xcdf`, `0xcf4`, `0xd39`)** — clickable dial UI for puzzle towns.
4. **Endgame Victory Sequence (`FUN_1098_0e09`)** — full ending screen on Keep of Rentar-Ihrno special 26.
- **Exit Gate:** End-to-end headless campaign playthrough test covering all 5 plagues, Barrier Cavern, and Rentar-Ihrno finale.

---

## Phase 4 — Side Towns & Dungeons (Wave 2: ~50 handlers)
*Port all remaining standard `TOWN.DAT` handlers in manageable batches.*

1. **Code18 batch (`46–59`, `61–62`, `65`, `70–79`):** Agate Tower, Erika's Tower, Spiders, Cult of the Sacred Item, Golddale Mines, Ursagi, Tomb of Vahkohs, Troglo Temple, Concealed Tunnel, Giant's Forge, Woodsy Tower, Sulfras, Chasm of Screams, Defiled Crypt, Guarded Tunnel, Great Circle, Tower of Zkal, Rakshasa/Drakos/Wyrm/Monastery dungeons.
2. **Code24 standard batch (`80–102`, `104–107`, `109–111`):** Wolf Pit, Unicorn Grotto, Wolfrider Warren, Anama Temple L2, Lighthouses, Shayder Sewers, Subterranean Dock, Dryad Grove, Hawke's Manse, Athron/Khoth/Drake Aeries, Vahnatai Home/Crypt, House on the Hill.
- **Exit Gate:** Every town `0–111` in `docs/specials.md` marked **Ported**, with headless tests covering key triggers and flags in each batch.

---

## Phase 5 — Non-Standard Towns `121–177` (Wave 3: 16 shared handlers)

1. **Reverse-engineer storage** — identify where towns `> 119` are loaded from (outside `TOWN.DAT`'s 120 standard towns) and add loader support to `WorldData`.
2. **Port the 16 Code24 shared handlers** (`121–126`, `128/156–158`, `133/137/147–149`, `138–141`, `146`, `150–155`, `159–162`, `163/171`, `164–166`, `173`, `174–177`, plus shared entries in `92/127/...` and `98/142–145`).
- **Exit Gate:** `101/101` town handlers ported and verified in CTest.

---

## Phase 6 — Combat, Spells & Item Abilities Audit
*Bring the core RPG math to 1:1 EXE fidelity.*

1. **Item special abilities (`ability` byte 10):** Audit and port all active/passive item abilities (usable wands/scrolls/potions, weapon procs, armor resistances).
2. **Combat & Monster AI formulas:** Match EXE hit/damage/armor calculations (PC melee `FUN_1018_0edd`, missiles `FUN_1018_38ba`, creature damage `FUN_10c0_4af4`, kill experience `FUN_10c0_5051` and levelling `FUN_10b0_20b5` are ported), caster AI (the monster turn `FUN_1018_4929` / `FUN_1090_0b24` with statuses `FUN_1018_5d0b`, spells `FUN_1018_7a51` / `888e`, missiles, rays and breath `FUN_1018_6e1a` / `78ca` and the step rules `FUN_1090_2e2b` are ported; barriers, crates and barrels aren't kept), morale/fleeing, and status resistance rolls (`FUN_10b0_183a` disease), and routing monster attacks and hazards through the ported typed PC damage (`FUN_10b0_9676`, `Engine::damage_pc`).
3. **Spell targeting & shapes:** Add per-PC targeting for single-target buffs/heals, exact wall/ring AoE patterns, and remaining spell edge cases.
4. **Optional polish:** EXE debug keys (`FUN_1010_4890`) behind a flag.
- **Exit Gate:** Regression test suite covering combat math, item abilities, status resistances, and cross-loading saves between original `EXILE3.EXE` and the C++ port.
