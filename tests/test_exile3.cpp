#include "engine.hpp"
#include "ne_resources.hpp"
#include "specials.hpp"
#include "world_data.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <unordered_set>

namespace {

int g_failures = 0;

void check(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg << "\n";
        ++g_failures;
    } else {
        std::cout << "  PASS: " << msg << "\n";
    }
}

} // namespace

int main(int argc, char** argv) {
    setenv("SDL_AUDIODRIVER", "dummy", 0);
    const std::filesystem::path data_dir = (argc > 1) ? argv[1] : "EXILE3";
    std::string err;

    std::cout << "[1] NE Resources & GameTables\n";
    e3::NeResources ne;
    check(ne.load(data_dir / "EXILE3.EXE", err), "Load EXILE3.EXE NE resources");
    check(ne.string_count() == 12472, "RT_STRING count == 12472");
    check(ne.wave_count() == 100, "TYPE_100 WAV count == 100");
    check(ne.get_string_or(30001) == "Krizsan", "Town 0 name == Krizsan");
    check(ne.get_string_or(600 + 115) == "Wolf", "Monster 115 == Wolf");
    check(ne.get_string_or(600 + 65) == "Spirit", "Monster 65 == Spirit");
    check(ne.get_string_or(1801) == "Map of Krizsan Province ", "Spec item 0 name");
    check(!ne.get_string_or(1802).empty(), "Spec item 0 description present");
    check(ne.get_string_or(1813) == "Orb of Thralni", "Spec item 6 == Orb of Thralni");
    check(ne.get_string_or(1815) == "Amulet of Rapid Returning", "Spec item 7 == Amulet of Rapid Returning");

    e3::GameTables tables;
    check(ne.load_game_tables(tables, err), "Load GameTables (Data33/38/39/48)");
    check(tables.master_items.size() == 415, "Data38 master_items == 415");
    check(tables.monst_health[45] > 0 && tables.monst_level[45] > 0, "Data39 Ogre stats valid");
    check(tables.monst_mu[28] > 0 && tables.monst_cl[22] > 0, "Data39 caster stats valid");
    check(tables.monst_poison[35] > 0, "Data39 poison stats valid");
    check(tables.monst_breath[73] > 0 && tables.monst_breath[74] > 0, "Data39 breath weapon stats valid");
    check(tables.monst_fire_res[73] == 2 && tables.monst_cold_res[74] == 2 && tables.monst_poison_res[61] == 2,
          "Data39 elemental immunities (FireLiz/IceLiz/Ghost) valid");
    check(tables.stat_bonus[0] == -3 && tables.stat_bonus[4] == 0 && tables.stat_bonus[19] == 5 && tables.stat_bonus[20] == 5,
          "Data48 + 0x24c8 stat bonus table loaded from EXILE3.EXE");
    check(tables.blast_pattern[4 * 9 + 4] == 1 && tables.blast_pattern[0] == 0 &&
              tables.slime_craters[0].first == 13 && tables.slime_craters[0].second == 2,
          "Data32 + 0x0736 blast pattern and Data48 + 0x089c slime craters loaded from EXILE3.EXE");
    check(tables.healer_prices[0] == 50 && tables.healer_prices[1] == 30 && tables.healer_prices[6] == 1000 &&
              tables.healer_prices[7] == 3000 && tables.healer_prices[8] == 100,
          "Data48 + 0x0a7e healer prices loaded from EXILE3.EXE");
    check(tables.treasure_item_level[4 * 6 + 0] == 4 && tables.treasure_item_chance[3 * 6 + 0] == 100 &&
              tables.id_odds[0] == 0 && tables.id_odds[20] == 81 && tables.monst_treasure[38] == 1,
          "Data48 treasure tables (0x1a98..0x1b9e) and Data39 + 0x0ed8 monster treasure loaded");

    std::cout << "[2] WorldData (OUTDOOR.DAT & TOWN.DAT)\n";
    e3::WorldData world;
    check(world.load_outdoors(data_dir / "OUTDOOR.DAT", err), "Load OUTDOOR.DAT");
    check(world.load_towns(data_dir / "TOWN.DAT", err), "Load TOWN.DAT");
    check(world.sector_count() == 90, "90 outdoor sectors");
    check(world.town_count() == 120, "120 standard towns");
    check(world.total_outdoor_exits() == 95, "95 outdoor town entrances");
    const auto* sec89 = world.sector(8, 9);
    check(sec89 != nullptr && (sec89->sign_locs[0].first != 0 || sec89->sign_locs[0].second != 0),
          "Near Fort Emergence sector has road signs");
    const auto* krizsan = world.town(0);
    check(krizsan != nullptr && krizsan->size == 64 && krizsan->preset_items.size() == 62,
          "Krizsan 64x64 with 62 preset items");

    std::cout << "[3] Lossless .SAV Round-Trip & New-Party Synthesis\n";
    e3::SaveGame sg;
    check(world.load_save(data_dir / "exile3.sav", sg, err), "Load exile3.sav");
    check(sg.in_town && sg.town_num == 41, "exile3.sav in Ghikra (#41)");
    check(sg.spec_items[0] == 1 && sg.spec_items[1] == 1 && sg.spec_items[2] == 0,
          "exile3.sav special items 0 and 1 (16-bit counts) set");
    check(sg.pcs[3].priest_spells[26] != 0 && sg.pcs[3].mage_spells[26] == 0,
          "Ariadne knows priest spell 26 (PC + 0x67e) in exile3.sav");
    check(sg.pcs[3].traits[2] == 1, "Ariadne has Magically Apt trait (traits[2]) in exile3.sav");

    const std::filesystem::path rt_path = "/tmp/e3_ctest_rt.sav";
    check(world.write_save(sg, rt_path, err), "Write round-trip save");
    check(std::filesystem::file_size(rt_path) == e3::SaveGame::kExpectedBytes,
          "Round-trip save exact 210745 bytes");
    e3::SaveGame sg2;
    check(world.load_save(rt_path, sg2, err), "Reload round-trip save");
    check(sg2.gold == sg.gold && sg2.food == sg.food && sg2.age == sg.age &&
              sg2.spec_items == sg.spec_items && sg2.stuff_done == sg.stuff_done &&
              sg2.out_explored == sg.out_explored,
          "Round-trip fields match identically");
    {
        // Item flag bytes: 15 identified, 16 property, 17 magic, 18 contained.
        bool crystal = false, gauntlets_unid = false, items_same = true;
        for (const auto& it : sg.town_items) {
            if (it.full_name == "Crystal" && it.x == 38 && it.y == 6) crystal = it.property && it.contained;
        }
        for (const auto& it : sg.pcs[5].items) {
            if (it.full_name == "Steel Gauntlets") gauntlets_unid = !it.identified && !it.cursed;
        }
        for (size_t p = 0; p < 6; ++p) {
            for (size_t k = 0; k < sg.pcs[p].items.size() && k < sg2.pcs[p].items.size(); ++k) {
                items_same = items_same && sg.pcs[p].items[k].raw == sg2.pcs[p].items[k].raw;
            }
        }
        for (size_t k = 0; k < sg.town_items.size() && k < sg2.town_items.size(); ++k) {
            items_same = items_same && sg.town_items[k].raw == sg2.town_items[k].raw;
        }
        check(crystal, "Ghikra's chest crystals are property and contained (item bytes 16, 18)");
        check(gauntlets_unid, "Unidentified +1 Steel Gauntlets read from item byte 15");
        check(items_same, "PC and town item records survive a save round trip byte for byte");
        e3::SaveGame s3;
        bool household = false;
        if (world.load_save(data_dir / "EXILE3_3.SAV", s3, err)) {
            for (const auto& it : s3.town_items) {
                if (it.full_name == "Shirt" && it.x == 18 && it.y == 22) household = it.contained && !it.property;
            }
        }
        check(household, "Household goods in EXILE3_3.SAV are contained, not property");
    }

    e3::SaveGame fresh;
    fresh.in_town = true;
    fresh.town_num = 0;
    fresh.gold = 350;
    fresh.food = 120;
    fresh.spec_items[0] = 1;
    fresh.pcs[0].main_status = 1;
    fresh.pcs[0].name = "Alaric";
    fresh.pcs[0].max_health = fresh.pcs[0].cur_health = 32;
    const std::filesystem::path fresh_path = "/tmp/e3_ctest_fresh.sav";
    check(world.write_save(fresh, fresh_path, err), "Synthesize fresh new-party .SAV");
    e3::SaveGame fresh2;
    check(world.load_save(fresh_path, fresh2, err) && fresh2.pcs[0].name == "Alaric" && fresh2.gold == 350,
          "Reload synthesized new-party .SAV");
    std::filesystem::remove(rt_path);
    std::filesystem::remove(fresh_path);

    std::cout << "[3b] Special encounters (EXE dispatch rules)\n";
    {
        namespace sp = e3::specials;
        check(sp::town_text_list(0) == 52 && sp::town_text_list(27) == 57 && sp::town_text_list(45) == 60,
              "Town special text lists follow FUN_10c0_0000");
        check(sp::outdoor_text_list(0) == 80 && sp::outdoor_text_list(89) == 88, "Outdoor special text lists");
        check(sp::resolve(52, 55).kind == sp::Kind::None, "Special ids 50..59 do nothing");
        const auto msg = sp::resolve(52, 102);
        check(msg.kind == sp::Kind::Message && msg.idx1 == 2, "Special id 102 -> single text index 2");
        const auto dbl = sp::resolve(80, 205);
        check(dbl.kind == sp::Kind::DoubleMessage && dbl.idx1 == 5 && dbl.idx2 == 6,
              "Special id 205 -> text indices 5 and 6");
        check(sp::resolve(52, 7).kind == sp::Kind::Scripted, "Special id 7 is scripted");
        std::array<uint8_t, 3000> sdf{};
        sdf[0 * 10 + 5] = sp::kDisabledFlag;
        check(sp::resolve_town(0, 5, sdf).kind == sp::Kind::Disabled, "stuff_done == 20 disables a town special");
        check(sp::is_one_shot(true, false, 100) && !sp::is_one_shot(true, false, 240) &&
              !sp::is_one_shot(false, true, 10), "One-shot rule honours terrain and combat");

        // Every text special in the maps resolves to an existing EXE string.
        int texts = 0, found = 0;
        for (int t = 0; t < 120; ++t) {
            const auto* town = world.town(t);
            for (size_t i = 0; i < town->special_locs.size(); ++i) {
                const auto loc = town->special_locs[i];
                if (loc.first == 0 && loc.second == 0) continue;
                const auto r = sp::resolve_town(t, town->special_ids[i], sdf);
                if (r.kind != sp::Kind::Message && r.kind != sp::Kind::DoubleMessage) continue;
                ++texts;
                if (ne.get_string(static_cast<uint16_t>(sp::text_id(r.list, r.idx1)))) ++found;
            }
        }
        check(texts == 490 && found == texts, "All 490 town text specials resolve to EXE strings");
        check(ne.get_string_or(static_cast<uint16_t>(sp::text_id(sp::town_text_list(0), 2))).rfind(
                  "This is the inn's common room", 0) == 0,
              "Krizsan special 102 text");
        check(ne.get_string_or(static_cast<uint16_t>(sp::text_id(sp::outdoor_text_list(0), 1))) ==
                  "The wormgrass hasn't grown back yet.",
              "Outdoor sector 0 text index 1");

        int parsed = 0;
        for (const auto& d : ne.entries_of_type(e3::NeResources::kRtDialog)) {
            e3::DialogTemplate t;
            if (ne.read_dialog(static_cast<uint16_t>(d.res_id & 0x7fff), t)) ++parsed;
        }
        check(parsed == 624, "All 624 EXE dialog templates parse");
        e3::DialogTemplate dresser;
        check(ne.read_dialog(3001, dresser) && dresser.items.size() == 4 && dresser.items[0].is_code &&
                  dresser.items[0].code_a == 1 && dresser.items[0].code_b == 9 &&
                  dresser.body().rfind("Odd. You start to open", 0) == 0,
              "Dialog 3001 (Krizsan dresser) buttons and text");
        std::vector<std::string> labels;
        check(ne.load_button_labels(labels) && labels[9] == "Leave" && labels[51] == "Take" &&
                  labels[63] == "OK" && labels[88] == "Pull" && labels[104] == "Touch",
              "Dialog button captions from code segment 6");
    }

    std::cout << "[3c] Remembered towns (erased specials in .SAV)\n";
    {
        namespace sp = e3::specials;
        sp::TownMemory mem;
        check(mem.remember(5) == -1 && mem.remember(6) == -1 && mem.remember(5) == -1 && mem.next == 2,
              "Re-leaving a remembered town keeps its slot");
        mem.remember(7);
        mem.remember(8);
        check(mem.remember(9) == 5 && mem.slot_of(5) < 0 && mem.slot_of(9) == 0 && mem.next == 1,
              "A fifth town takes the oldest slot round-robin");

        const auto* t41 = world.town(41);
        std::array<uint8_t, sp::kMiscBytes> misc{};
        std::unordered_set<uint32_t> spent{sp::spent_key(true, 41, 23, 28), sp::spent_key(true, 3, 23, 28)};
        sp::erased_to_misc(41, t41->special_locs, t41->special_ids, spent, misc.data());
        check((misc[23 * 64 + 28] & sp::kMiscSpecialBit) == 0 && (misc[7 * 64 + 9] & sp::kMiscSpecialBit) != 0,
              "Erased special clears bit 0x02, live one sets it");
        std::unordered_set<uint32_t> back;
        sp::erased_from_misc(41, t41->special_locs, t41->special_ids, misc.data(), back);
        check(back.size() == 1 && back.count(sp::spent_key(true, 41, 23, 28)), "misc_i bit 0x02 reads back");
        sp::forget_town(41, spent);
        check(spent.size() == 1 && spent.count(sp::spent_key(true, 3, 23, 28)), "forget_town drops one town only");

        e3::SaveGame orig;
        check(world.load_save(data_dir / "exile3.sav", orig, err) && orig.town_num == 41 &&
                  orig.remembered_towns == std::array<int16_t, 4>{21, 44, 80, 45} && orig.remembered_next == 0,
              "exile3.sav remembered towns 21/44/80/45");

        e3::Engine eng;
        e3::Config ecfg;
        ecfg.data_dir = data_dir;
        ecfg.save_file = data_dir / "exile3.sav";
        ecfg.headless_check = true;
        check(eng.init(ecfg, err), "Engine loads exile3.sav for erased-special test");
        check(eng.town_special_spent(41, 23, 28) && eng.town_special_spent(41, 35, 24) &&
                  !eng.town_special_spent(41, 7, 9),
              "Current town's erased specials load from misc_i");
        const auto* t44 = world.town(44);
        int usable44 = 0, erased44 = 0, matched44 = 0;
        for (size_t i = 0; i < t44->special_locs.size(); ++i) {
            const auto [x, y] = t44->special_locs[i];
            if ((x == 0 && y == 0) || t44->special_ids[i] == 0 || t44->special_ids[i] == 255) continue;
            const bool erased = (orig.town_setup[1 * sp::kMiscBytes + x * 64 + y] & sp::kMiscSpecialBit) == 0;
            ++usable44;
            erased44 += erased ? 1 : 0;
            matched44 += (erased == eng.town_special_spent(44, x, y)) ? 1 : 0;
        }
        check(erased44 > 0 && matched44 == usable44, "Remembered town's erased specials load from setup[]");

        const std::filesystem::path out = "/tmp/e3_ctest_erased.sav";
        check(eng.save_current_game(out, err), "Save game with erased specials");
        e3::SaveGame rt;
        check(world.load_save(out, rt, err) && rt.town_setup == orig.town_setup && rt.town_misc == orig.town_misc &&
                  rt.remembered_towns == orig.remembered_towns && rt.remembered_next == orig.remembered_next,
              "Erased-special state round-trips byte for byte");
        std::filesystem::remove(out);
        eng.shutdown();
    }

    std::cout << "[3d] Ported town specials (EXE handlers)\n";
    {
        e3::Engine eng;
        e3::Config ecfg;
        ecfg.data_dir = data_dir;
        ecfg.save_file = data_dir / "exile3.sav";
        ecfg.headless_check = true;
        check(eng.init(ecfg, err), "Engine loads exile3.sav for town special tests");
        eng.test_close_all_popups();

        // Slime Pit L2: group 200 waits hidden until special 5 drops the barrier.
        eng.test_enter_town(23, 26, 24);
        eng.test_close_all_popups();
        check(!eng.test_creature_active(34) && !eng.test_creature_active(42) && eng.test_count_group(200) == 7,
              "Group 200 creatures start hidden");
        eng.test_run_special(5);
        eng.test_close_all_popups();
        check(eng.test_creature_active(34) && eng.test_count_group(200) == 0 && eng.test_pbyte(0x16f) == 20,
              "Slime Pit special 5 releases group 200 and sets stuff_done[23][5]");

        // Goblin Lair: kill flags, treasure, a dialog-gated move between towns.
        check(eng.test_pbyte(0x84 + 448) == 1, "exile3.sav already has Goblin Lair kill flag [44][8] set");
        eng.test_set_pbyte(0x84 + 448, 0);
        eng.test_forget_town(44); // the save remembers town 44 with creature 0 dead
        eng.test_enter_town(44, 30, 9);
        eng.test_close_all_popups();
        check(eng.test_creature_active(0), "Goblin Lair creature 0 present");
        eng.test_kill_creature(0);
        check(eng.test_pbyte(0x84 + 44 * 10 + 8) == 1, "Killing it sets its kill flag stuff_done[44][8]");
        eng.test_enter_town(44, 30, 9);
        eng.test_close_all_popups();
        check(!eng.test_creature_active(0), "A creature with its kill flag set stays dead on re-entry");
        eng.test_set_pbyte(0x84 + 441, 0);
        const size_t items_before = eng.test_pc(0).items.size();
        eng.test_run_special(1);
        check(eng.test_popup_is_choice(), "Goblin Lair treasure shows its Take/Leave dialog");
        eng.test_answer(true);
        eng.test_close_all_popups();
        check(eng.test_pbyte(0x84 + 441) == 20 && eng.test_pc(0).items.size() == items_before + 1,
              "Taking the treasure gives master item 208 and sets stuff_done[44][1]");
        eng.test_run_special(11);
        eng.test_answer(true);
        eng.test_close_all_popups();
        check(eng.test_town() == 80 && eng.test_party_pos() == std::make_pair(30, 28),
              "Goblin Lair special 11 leads to the Wolf Pit at (30, 28)");

        // Bandit Hideout: trap flag, lever terrain swap.
        eng.test_enter_town(45, 17, 12);
        eng.test_close_all_popups();
        eng.test_run_special(1);
        eng.test_answer(true); // Onward
        eng.test_close_all_popups();
        check(eng.test_pbyte(0x84 + 451) == 20, "Walking on past a trap sets its flag");
        const uint8_t lever = eng.test_tile(10, 9), door = eng.test_tile(9, 6);
        eng.test_run_special(11);
        eng.test_answer(true);
        eng.test_close_all_popups();
        check((lever == 243 || lever == 244) && eng.test_tile(10, 9) == (lever == 243 ? 244 : 243) &&
                  eng.test_tile(9, 6) == (door == 0x6c ? 0x6d : 0x6c),
              "Pulling the lever flips it and swaps the gate tiles");

        // Keep of Rentar-Ihrno L2: crystals must be lit in the EXE's order.
        eng.test_enter_town(64, 7, 2);
        eng.test_close_all_popups();
        for (int i = 0; i < 10; ++i) eng.test_set_pbyte(0x304 + i, 0);
        eng.test_run_special(21);
        eng.test_answer(true);
        eng.test_close_all_popups();
        check(eng.test_pbyte(0x305) == 0, "Crystal 1 won't light before crystal 0");
        eng.test_run_special(20);
        eng.test_answer(true);
        eng.test_close_all_popups();
        eng.test_run_special(21);
        eng.test_answer(true);
        eng.test_close_all_popups();
        check(eng.test_pbyte(0x304) == 1 && eng.test_pbyte(0x305) == 1, "Crystal 0 then crystal 1 light");

        // Tower of Magi: three-button fortune-teller dialog, third button.
        eng.test_enter_town(24, 10, 10);
        eng.test_close_all_popups();
        eng.test_set_pbyte(0x178, 0);
        eng.test_set_pbyte(0x17c, 0);
        eng.test_run_special(4);
        eng.test_answer(false); // More...
        eng.test_answer(true);  // third button
        eng.test_close_all_popups();
        check(eng.test_pbyte(0x178) == 20 && eng.test_pbyte(0x17c) == 2,
              "Fortune teller's third button sets stuff_done[24][4] and the fortune state");

        // Fort Emergence: Anaximander's briefing walks the plot bytes.
        eng.test_enter_town(21, 5, 8);
        eng.test_close_all_popups();
        for (int off = 0xc82; off <= 0xc9f; ++off) eng.test_set_pbyte(off, 0);
        eng.test_set_pbyte(0x7bb2, 0);
        eng.test_set_pbyte(0x1a, 0);
        eng.test_set_pbyte(0xc83, 1);
        eng.test_run_special(1);
        eng.test_close_all_popups();
        check(eng.test_pbyte(0xc82) == 2 && eng.test_pbyte(0xc83) == 2 && eng.test_pbyte(0x7bb2) == 2,
              "First briefing records the visit, hears report 0xc83 and adds job 2");
        eng.test_set_pbyte(0xc87, 1);
        eng.test_run_special(1);
        eng.test_close_all_popups();
        check(eng.test_spec_item(7) == 1 && eng.test_pbyte(0xc9c) == 0,
              "Report 0xc87 earns the Amulet of Rapid Returning (special item 7)");

        // Plagues: stage days + 20, frozen at the stop day (party + 0x84fd).
        check(eng.test_pword(0x84fd) == 30000 && eng.test_pword(0x8505) == 30000, "Saves start plague stop days at 30000");
        eng.test_set_day(80);
        check(eng.plague_stage(0) == 3 && eng.plague_stage(1) == 1 && eng.plague_stage(4) == 0,
              "Day 80: Krizsan's plague at stage 3, Shayder's at 1, Gale's not started");
        eng.test_set_pword(0x84fd, 40);
        check(eng.plague_stage(0) == 1, "Stopped on day 40, Krizsan's plague stays at stage 1");
        eng.test_enter_town(0, 10, 10);
        eng.test_close_all_popups();
        check(eng.test_town() == 1, "Entering Krizsan shows its stage-1 version (town 1)");
        eng.test_set_pword(0x84fd, 30000);
        eng.test_set_day(3);

        // The slime creator's death (kill flag 201) stops plague 0.
        eng.test_enter_town(23, 26, 24);
        eng.test_close_all_popups();
        eng.test_set_pbyte(0xc85, 0);
        eng.test_kill_creature(41);
        eng.test_close_all_popups();
        check(eng.test_pword(0x84fd) == 3 && eng.test_pbyte(0xc85) == 1 && eng.test_count_active() == 0,
              "Killing the slime creator stops plague 0 on day 3, flags the report and empties the pit");

        // Barrier Cavern special 1 stops plague 2.
        eng.test_enter_town(103, 4, 26);
        eng.test_close_all_popups();
        eng.test_set_pbyte(0x48b, 0);
        eng.test_set_pword(0x8501, 30000);
        eng.test_run_special(1);
        eng.test_answer(true);
        eng.test_close_all_popups();
        check(eng.test_pword(0x8501) == 3 && eng.test_pbyte(0x48b) == 1 && eng.test_pbyte(0xc8a) == 1,
              "Breaking the barrier in town 103 stops plague 2 and sets plot byte 0xc8a");

        // A popup no longer calms a hostile town.
        eng.test_make_town_hostile();
        eng.test_run_special(2);
        eng.test_close_all_popups();
        check(eng.test_town_hostile(), "Town stays hostile after a popup");

        // Creature time flags (creature-start byte 5).
        eng.test_set_day(3);
        eng.test_forget_town(21); // time flags 7/8 apply when a town is loaded fresh
        eng.test_enter_town(21, 5, 8);
        eng.test_close_all_popups();
        check(!eng.test_creature_active(11) && eng.test_creature_active(15),
              "Fort Emergence day 3: flag-7 soldiers (T 4000) absent, flag-2 creature (T 8055) present");
        eng.test_set_pword(0x84fd + 4 * 2, 3);
        eng.test_set_day(80);
        eng.test_enter_town(21, 5, 8);
        eng.test_close_all_popups();
        check(eng.test_creature_active(11) && eng.test_creature_active(16) && !eng.test_creature_active(15),
              "Once plague 4's stop day has passed the soldiers come; by day 80 the flag-2 creature is gone");
        eng.test_set_pword(0x84fd + 4 * 2, 30000);
        eng.test_set_pword(0x84fd, 30000); // plague 0 not stopped (an earlier test stopped it)
        eng.test_set_day(100);
        eng.test_enter_town(3, 10, 10);
        eng.test_close_all_popups();
        const bool day100 = eng.test_creature_active(25);
        eng.test_set_day(3);
        eng.test_enter_town(3, 10, 10);
        eng.test_close_all_popups();
        check(day100 && !eng.test_creature_active(25), "Krizsan (town 3) flag-1 creature (T 75) appears only from day 95");
        eng.test_set_pword(0x84fd, 3);
        eng.test_set_day(100);
        eng.test_enter_town(3, 10, 10);
        eng.test_close_all_popups();
        check(!eng.test_creature_active(25), "...and never if plague 0 was stopped before then");
        eng.test_set_day(3);
        eng.test_set_age(0);
        eng.test_enter_town(5, 10, 10);
        eng.test_close_all_popups();
        const bool slot4 = eng.test_creature_active(18) && !eng.test_creature_active(20);
        eng.test_set_age(1000);
        eng.test_enter_town(5, 10, 10);
        eng.test_close_all_popups();
        check(slot4 && !eng.test_creature_active(18) && eng.test_creature_active(20),
              "Town 5: flag-4 creature present while (age / 1000) % 3 == 0, flag-5 while it is 1");
        eng.test_set_day(3);
        eng.test_set_pword(0x7922 + 44 * 2, 101);
        eng.test_forget_town(44); // left earlier, so it would come back from its slot
        eng.test_enter_town(44, 30, 9);
        eng.test_close_all_popups();
        check(eng.test_count_active() == 0, "Goblin Lair empties once its kill count passes its limit of 100");
        eng.test_set_pword(0x7922 + 44 * 2, 0);
        eng.test_enter_town(44, 30, 9);
        eng.test_close_all_popups();
        eng.test_kill_creature(1);
        check(eng.test_pword(0x7922 + 44 * 2) == 1, "Each kill in a town adds to its kill count");

        // Outdoor specials (coroutine handlers). Sector 2 (x 2, y 0).
        eng.test_go_outdoors(2 * 48 + 10, 10);
        eng.test_set_pbyte(0x854 + 2 * 10 + 1, 0);
        eng.test_run_outdoor_special(2, 1);
        check(eng.test_popup_is_choice(), "Outdoor sector 2 special 1 asks first (dialog 0x139c)");
        eng.test_answer(false);
        eng.test_close_all_popups();
        check(!eng.test_in_encounter() && eng.test_out_pos() == std::make_pair(2 * 48 + 9, 10),
              "Declining steps the party back off the square");
        eng.test_go_outdoors(2 * 48 + 10, 10);
        eng.test_run_outdoor_special(2, 1);
        eng.test_answer(true);
        eng.test_close_all_popups();
        check(eng.test_in_encounter() && eng.test_pbyte(0x854 + 2 * 10 + 1) == 20,
              "Accepting starts the sector's special fight once (flag set)");
        eng.test_end_encounter();

        // Sector 51 special 2: four waves that join one fight.
        eng.test_go_outdoors(6 * 48 + 19, 5 * 48 + 35);
        eng.test_set_pbyte(0x854 + 51 * 10 + 2, 0);
        eng.test_run_outdoor_special(51, 2);
        eng.test_close_all_popups();
        check(eng.test_in_encounter() && eng.test_fight_size() > 4,
              "Sector 51 special 2 starts one fight with all its waves");
        eng.test_end_encounter();

        // Sector 86 ferries (jump table at 10a8:3ac3): 10 gold, or stay put.
        const auto dock = std::make_pair(5 * 48 + 15, 9 * 48 + 27);
        eng.test_set_gold(100);
        eng.test_go_outdoors(dock.first, dock.second);
        eng.test_run_outdoor_special(86, 20);
        check(eng.test_popup_is_choice(), "Sector 86 ferry asks first (dialog 0x16e4)");
        eng.test_answer(true);
        eng.test_close_all_popups();
        check(eng.test_gold() == 90 && eng.test_out_pos() != dock &&
                  eng.test_out_pos() != std::make_pair(dock.first - 1, dock.second),
              "Paying the ferry takes 10 gold and moves the party");
        eng.test_set_gold(5);
        eng.test_go_outdoors(dock.first, dock.second);
        eng.test_run_outdoor_special(86, 20);
        eng.test_answer(true);
        eng.test_close_all_popups();
        check(eng.test_gold() == 5 && eng.test_out_pos() == std::make_pair(dock.first - 1, dock.second),
              "Without the fare the party stays off the dock");

        // Sector 78: every scripted square refuses the move.
        eng.test_go_outdoors(6 * 48 + 33, 8 * 48 + 20);
        eng.test_run_outdoor_special(78, 14);
        eng.test_close_all_popups();
        check(eng.test_out_pos() == std::make_pair(6 * 48 + 32, 8 * 48 + 20), "Sector 78 special 14 is never entered");

        // Shop stock from EXILE3.EXE (FUN_1020_0ebe).
        eng.test_go_outdoors(4 * 48 + 20, 8 * 48 + 20);
        eng.test_exe_shop(0, 0x3f, 0x46, 3); // sector 76 "Steel Weaponry"
        check(eng.test_shop_size() == 8 && eng.test_shop_name(0) == "Steel Knife" && eng.test_shop_price(0) == 91,
              "Item shops sell Data33 + 0x2a0 entries at value * mult[level] / 10");
        {
            // Bought items carry the EXE's record (FUN_1068_0045), marked identified.
            eng.test_set_gold(1000);
            const size_t n = eng.test_pc(0).items.size();
            eng.test_buy(0); // Steel Knife, master item 68
            auto want = eng.test_master_item_record(68);
            want[15] = 1;
            const bool got = eng.test_pc(0).items.size() == n + 1;
            const auto& it = eng.test_pc(0).items.back();
            check(got && it.raw == want && it.identified && it.raw[19] != 10,
                  "A bought item is the EXE's 63-byte record (real weight), identified");
        }
        eng.test_exe_shop(4, 0, 9, 0); // sector 39 "Farmer's Market"
        const uint32_t food0 = eng.test_food();
        eng.test_set_gold(1000);
        eng.test_buy(0);
        check(eng.test_shop_size() == 10 && eng.test_food() == food0 + 10 && eng.test_gold() == 1000 - 12,
              "Food shops add the record's food (Crude Rations: 10 for 24 x 5 / 10 gold)");
        {
            eng.test_enter_town(8, 10, 10);
            bool arrows = false;
            eng.test_each_town_shop([&](size_t, int) {
                for (size_t i = 0; i < eng.test_shop_size(); ++i) {
                    if (eng.test_shop_name(i) != "Arrows") continue;
                    arrows = eng.test_shop_price(i) == 12;
                    eng.test_set_gold(1000);
                    const size_t n = eng.test_pc(0).items.size();
                    eng.test_buy(i);
                    arrows = arrows && eng.test_pc(0).items.size() == n + 1 && eng.test_pc(0).items.back().charges == 12;
                }
            });
            check(arrows, "Town shop stock comes from the shopkeeper's start bytes; a stack of 12 arrows costs 12 x value");
        }
        {
            // Spell and alchemy shops (FUN_1020_0ebe types 10..12, buying in FUN_1020_06d9).
            eng.test_enter_town(4, 10, 10);
            bool mage = false, again = false, anama = false;
            eng.test_each_town_shop([&](size_t, int nt) {
                if (nt != 14 || eng.test_spell_shop_size() != 4) return;
                const int id = eng.test_spell_shop_id(0), price = eng.test_spell_shop_price(0);
                eng.test_select_pc(0);
                eng.test_set_gold(1000);
                const bool had = eng.test_pc(0).mage_spells[static_cast<size_t>(id)] != 0;
                eng.test_buy_spell(0);
                mage = !had && id == 30 && price == 150 && eng.test_gold() == 850 &&
                       eng.test_pc(0).mage_spells[30] == 1 && eng.test_pc(0).priest_spells[30] == 0;
                eng.test_buy_spell(0);
                again = eng.test_gold() == 850;
                // An Anama member must leave the order to buy a mage spell.
                eng.test_set_pbyte(0xac, 3);
                const int pskill = eng.test_pc(1).skills[10];
                eng.test_select_pc(1);
                eng.test_buy_spell(1);
                const bool asked = eng.test_popup_is_choice();
                eng.test_answer(true);
                eng.test_close_all_popups();
                anama = asked && eng.test_pbyte(0xac) == 1 && eng.test_pc(1).skills[10] == std::max(0, pskill - 2) &&
                        eng.test_pc(1).mage_spells[static_cast<size_t>(eng.test_spell_shop_id(1))] == 1;
            });
            check(mage, "Mage shops sell the Data48 list at cost * mult / 10; the spell goes to PC + 0x6bc");
            check(again, "A known spell isn't sold twice");
            check(anama, "Buying a mage spell asks an Anama member to leave the order (0xac 3 -> 1, -2 Priest Spells)");
            eng.test_enter_town(8, 10, 10);
            bool recipe = false;
            eng.test_each_town_shop([&](size_t, int nt) {
                if (nt != 16) return;
                eng.test_set_gold(1000);
                eng.test_set_pbyte(0x831e + 5, 0);
                const bool named = eng.test_shop_name(0) == "Recipe: Medium Healing Potion" && eng.test_shop_price(0) == 150;
                eng.test_buy(0);
                eng.test_buy(0);
                recipe = named && eng.test_alchemy_known(5) && eng.test_gold() == 850;
            });
            check(recipe, "Alchemy shops sell recipes (party + 0x831e) at the Data48 price, once");
            eng.test_select_pc(0);
            eng.test_set_pbyte(0xac, 0);
        }
        {
            // Brewing (FUN_10b0_88f4, recipe dialog FUN_10b0_8d45).
            const auto& t = eng.test_tables();
            check(t.alchemy_ingredient1[0] == 52 && t.alchemy_ingredient2[3] == 55 && t.alchemy_skill[16] == 19 &&
                      t.alchemy_fail[0] == 50 && t.alchemy_fail[9] == 0 && t.alchemy_product[0] == 272 && t.alchemy_product[16] == 217,
                  "Alchemy tables come from Data48 + 0x30ba..0x3148");
            auto herb = [&](int id, int charges) {
                e3::PcItem it = e3::decode_item_record(eng.test_master_item_record(id).data());
                if (charges >= 0) { it.raw[7] = static_cast<uint8_t>(charges); it.charges = it.raw[7]; }
                return it;
            };
            auto& items = eng.test_pc_mut(0).items;
            const auto saved = items;
            eng.test_select_pc(0);
            eng.test_set_skill(0, 12, 20);
            for (int r = 0; r < 17; ++r) eng.test_set_pbyte(0x831e + r, 0);

            eng.test_go_outdoors(eng.test_out_pos().first, eng.test_out_pos().second);
            eng.test_open_alchemy();
            const bool closed_out = !eng.test_alchemy_open();
            eng.test_enter_town(4, 10, 10);
            eng.test_open_alchemy();
            check(closed_out && eng.test_alchemy_open(), "Alchemy opens in town only");
            eng.test_close_all_popups();

            items.clear();
            items.push_back(herb(384, -1)); // Holly, 3 charges
            eng.test_brew(0);
            check(!eng.test_alchemy_can_brew(0) && items.size() == 1 && items[0].charges == 3, "An unknown recipe can't be brewed");
            eng.test_set_pbyte(0x831e + 0, 1);
            eng.test_set_pbyte(0x831e + 16, 1);
            eng.test_set_skill(0, 12, 18);
            const bool too_hard = !eng.test_alchemy_can_brew(16) && eng.test_alchemy_can_brew(0);
            eng.test_set_skill(0, 12, 19);
            check(too_hard && eng.test_alchemy_can_brew(16), "A known recipe needs Alchemy >= Data48 + 0x316a[r]");

            eng.test_set_skill(0, 12, 20); // 19 over: never fails, +2 charges
            eng.test_brew(0);
            const bool brewed = items.size() == 2 && items[0].charges == 2 && items[0].raw[7] == 2 &&
                                items[1].variety == 7 && items[1].full_name == "Weak Curing P." && items[1].raw[15] == 1 &&
                                items[1].identified && items[1].charges == 3 && items[1].raw[9] >= 30 && items[1].raw[9] <= 32;
            check(brewed, "Weak Curing Potion uses a charge of Holly and makes master item 272, identified, +1 charge per 5 and 11 over");

            items.clear();
            eng.test_brew(0);
            check(items.empty(), "No herb, no potion");

            // Two herbs: Weak Speed Potion = Comfrey Root (53) + Wormgrass (55).
            eng.test_set_pbyte(0x831e + 3, 1);
            items.push_back(herb(385, -1));
            items.push_back(herb(387, -1));
            eng.test_brew(3);
            check(items.size() == 3 && items[0].charges == 2 && items[1].charges == 2 && items[2].full_name == "Weak Speed P.",
                  "Two-herb recipes take a charge of each herb");
            // A spent first herb shifts the slots; the EXE then takes the charge
            // from whatever moved into the second herb's old slot.
            items.clear();
            items.push_back(herb(385, 1));
            items.push_back(herb(387, 3));
            items.push_back(herb(384, 3));
            eng.test_brew(3);
            check(items.size() == 3 && items[0].full_name == "Wormgrass" && items[0].charges == 3 && items[1].charges == 2,
                  "The second herb is taken by its old slot number, as in the EXE");

            // Full pack: nothing used.
            items.clear();
            items.push_back(herb(384, -1));
            while (items.size() < 24) items.push_back(herb(1, -1));
            eng.test_brew(0);
            check(items.size() == 24 && items[0].charges == 3, "A full pack stops brewing before the herbs are used");

            // At the skill needed the roll fails 50 times in 100, and the potion has one charge.
            eng.test_set_skill(0, 12, 1);
            eng.test_seed(1234);
            int ok = 0, fail = 0;
            bool one_charge = true;
            for (int k = 0; k < 200; ++k) {
                items.clear();
                items.push_back(herb(384, 1));
                eng.test_brew(0);
                if (!items.empty() && items[0].variety == 7) { ++ok; one_charge = one_charge && items[0].charges == 1; }
                else if (items.empty()) ++fail;
            }
            check(ok > 60 && fail > 60 && ok + fail == 200 && one_charge, "At skill = needed, Data48 + 0x3120[0] = 50% fails; the herb is used either way");
            items = saved;
            eng.test_set_skill(0, 12, 0);
            eng.test_close_all_popups();
        }
        eng.test_enter_town(0, 10, 10);
        {
            std::string first;
            eng.test_each_town_shop([&](size_t, int nt) {
                if (nt == 7 && first.empty()) first = eng.test_shop_name(0);
            });
            check(first == "Stone Knife", "Krizsan's weaponsmith sells stone weapons");
        }

        // Random item generator (FUN_1070_4025) and merchant restocks (FUN_1070_41a4).
        {
            auto variety = [](const uint8_t* r) { return static_cast<int16_t>(r[0] | (r[1] << 8)); };
            std::vector<std::array<uint8_t, 63>> masters;
            for (int id = 0; id < 415; ++id) masters.push_back(eng.test_master_item_record(id));
            // A record matches master item m apart from the bytes the pickers adjust
            // (2..3 food amount, 7 charges, 9 graphic) and 15 (identified). The
            // names are compared as strings: the EXE strcpy()s them over stack
            // garbage, so the bytes after the terminator differ in its saves.
            auto cstr = [](const uint8_t* p, size_t n) {
                size_t len = 0;
                while (len < n && p[len] != 0) ++len;
                return std::string(reinterpret_cast<const char*>(p), len);
            };
            auto matches_master = [&](const uint8_t* r) {
                for (const auto& m : masters) {
                    bool same = true;
                    for (size_t k = 0; k < 23 && same; ++k) {
                        if (k == 2 || k == 3 || k == 7 || k == 9 || k == 15) continue;
                        same = r[k] == m[k];
                    }
                    if (same && cstr(r + 23, 25) == cstr(m.data() + 23, 25) && cstr(r + 48, 15) == cstr(m.data() + 48, 15)) return true;
                }
                return false;
            };
            // The stock the EXE generated in the shipped saves converts master items the same way.
            int seen = 0, matched = 0;
            for (const char* f : {"EXILE3_1.SAV", "EXILE3_2.SAV", "EXILE3_3.SAV", "exile3.sav"}) {
                e3::SaveGame sv;
                if (!world.load_save(data_dir / f, sv, err)) continue;
                for (int k = 0; k < 50; ++k) {
                    const uint8_t* r = sv.party_record.data() + 0x6ccc + (k / 10) * 0x276 + (k % 10) * 63;
                    if (variety(r) == 0) continue;
                    ++seen;
                    if (matches_master(r) && r[15] == 1) ++matched;
                }
            }
            check(seen > 100 && matched == seen, "Merchant stock in the shipped saves is master items converted by FUN_1068_0886");

            eng.test_seed(1234);
            int empty = 0, bad = 0;
            for (int i = 0; i < 4000; ++i) {
                const auto r = eng.test_random_item(1 + i % 4);
                if (variety(r.data()) == 0) {
                    ++empty;
                    if (r[13] != 0 || r[14] != 0) ++bad;
                } else if (!matches_master(r.data())) {
                    ++bad;
                }
            }
            check(bad == 0 && empty > 100 && empty < 2000, "Random items are master items (or empty with no value)");

            eng.test_restock_merchants();
            int stocked = 0, ok = 1;
            for (int k = 0; k < 50; ++k) {
                const uint8_t* r = eng.test_party_rec(0x6ccc + (k / 10) * 0x276 + (k % 10) * 63);
                if (r[15] != 1 || variety(r) == 3 || variety(r) == 11) ok = 0;
                if (variety(r) != 0) ++stocked;
            }
            check(ok && stocked > 25, "Restock fills the five merchant lists, identified, without gold or food");

            const uint8_t* list2 = eng.test_party_rec(0x6ccc + 2 * 0x276);
            size_t in_list = 0;
            for (int i = 0; i < 10; ++i) in_list += variety(list2 + i * 63) != 0;
            eng.test_exe_shop(7, 0, 0, 3);
            const size_t shown = eng.test_shop_size();
            const std::string first = eng.test_shop_name(0);
            eng.test_set_gold(100000);
            eng.test_buy(0);
            size_t left = 0;
            for (int i = 0; i < 10; ++i) left += variety(list2 + i * 63) != 0;
            check(shown == in_list && shown > 0 && eng.test_shop_size() == shown - 1 && left == in_list - 1 &&
                      eng.test_pc(0).items.back().full_name == first,
                  "Type 7 merchants sell list 2; a bought item leaves the list");

            // Every 4000 turns of party age (FUN_1010_5889) the lists refill and 0xc50..0xc59 clear.
            for (int i = 0; i < 10; ++i) eng.test_set_pbyte(0x6ccc + i * 63, 0), eng.test_set_pbyte(0x6ccc + i * 63 + 1, 0);
            eng.test_set_pbyte(0xc50, 1);
            eng.test_set_age(3998);
            eng.test_advance_turn();
            bool none = true;
            for (int i = 0; i < 10; ++i) none = none && variety(eng.test_party_rec(0x6ccc + i * 63)) == 0;
            check(none && eng.test_pbyte(0xc50) == 1, "No restock before the 4000th turn");
            eng.test_advance_turn();
            bool some = false;
            for (int i = 0; i < 10; ++i) some = some || variety(eng.test_party_rec(0x6ccc + i * 63)) != 0;
            check(eng.test_age() == 4000 && some && eng.test_pbyte(0xc50) == 0, "Turn 4000 in town restocks the merchants");
            eng.test_go_outdoors(4 * 48 + 20, 8 * 48 + 20);
            eng.test_set_pbyte(0xc50, 1);
            eng.test_set_age(7993);
            eng.test_advance_turn();
            check(eng.test_age() == 8000 && eng.test_pbyte(0xc50) == 0,
                  "Outdoors the age steps to the next multiple of 10 and restocks at 8000");

            // Job board offers (FUN_1008_3c91) are regenerated with each restock.
            auto offers_ok = [&] {
                bool ok = true;
                for (int b = 0; b < 6; ++b) {
                    for (int k = 0; k < 4; ++k) {
                        const int o = 0x835f + b * 0x30 + k * 0xc;
                        const int type = eng.test_pword(o), dest = eng.test_pword(o + 8);
                        ok = ok && eng.test_pword(o + 10) == b && dest >= 0 && dest < 40 && type >= 0 && type <= 5;
                        if (dest >= 37) ok = ok && type == 0; // Data33 lists no town for 37..39
                        if (type == 4 || type == 5) ok = ok && eng.test_pword(o + 4) >= 10 && eng.test_pword(o + 4) <= 15;
                    }
                }
                return ok;
            };
            for (int b = 0; b < 6; ++b) eng.test_set_pword(0x835f + b * 0x30 + 10, -1);
            eng.test_set_age(11999);
            eng.test_advance_turn();
            check(eng.test_age() == 12000 && offers_ok(), "Each restock posts new job board offers");

            // The job board (FUN_1008_40cb / FUN_1008_3e97 / FUN_10d0_2540) and finishing jobs.
            eng.test_close_all_popups();
            for (int b = 0; b < 0x30 + 6; ++b) eng.test_set_pbyte(0x832f + b, 0); // active jobs
            for (int b = 0; b < 6; ++b) eng.test_set_pbyte(0x847f + b, 0);       // probation
            auto put_offer = [&](int slot, int type, int value, int time, int dest) {
                const int o = 0x835f + slot * 0xc; // board 0
                eng.test_set_pword(o, static_cast<int16_t>(type));
                eng.test_set_pword(o + 4, static_cast<int16_t>(value));
                eng.test_set_pword(o + 6, static_cast<int16_t>(time));
                eng.test_set_pword(o + 8, static_cast<int16_t>(dest));
                eng.test_set_pword(o + 10, 0);
            };
            // Dest 9 is Johanna (personality 191, sector 0x502), 4 sectors from board 0 (0x902).
            put_offer(0, 1, 0, 7, 9);
            put_offer(1, 3, 58, 20, 9);
            put_offer(2, 0, 0, 0, 0);
            put_offer(3, 2, 3, 9, 9);
            eng.test_set_day(30);
            int pay = 0;
            const std::string offer = eng.test_job_text(0x835f, false, &pay);
            check(pay == 300 && offer == "Message: We need someone to convey an important message to Johanna, in Fenris "
                                         "Port at the north end of the Isle of Bigail within 7 days. Pay is 300 gold.",
                  "Offer text and pay (type 1: 60 per sector + 60) follow FUN_10d0_2540");
            eng.test_job_text(0x835f + 0xc, false, &pay);
            const std::string slay = eng.test_job_text(0x835f + 0xc, false);
            check(pay == 1000 && slay.find("slay a Skeleton and take its body to Johanna") != std::string::npos,
                  "Type 3 offers name the monster (string list 2) and pay 150 per sector + 400");
            check(eng.test_job_text(0x835f + 0x24, false).rfind("Delivery: We need someone to deliver a bolt of silk", 0) == 0,
                  "Type 2 offers name the cargo (string list 19, 40 + value)");

            eng.test_talk_node(25, 0);
            check(eng.test_job_board_open() && eng.test_talk_body() == "You conclude your business.",
                  "Talk node 25 opens job board extra 1");
            check(!eng.test_take_job(2), "An empty offer can't be taken");
            check(eng.test_take_job(0) && eng.test_pword(0x832f) == 1 && eng.test_pword(0x832f + 6) == 37 &&
                      eng.test_pword(0x832f + 8) == 9 && eng.test_pword(0x835f) == 0,
                  "Taking an offer copies it to the first job slot with deadline day + time and clears it");
            check(eng.test_job_text(0x832f, true).rfind("Message: You must convey", 0) == 0 &&
                      eng.test_job_text(0x832f, true).find("by Day 37. Pay is 300 gold.") != std::string::npos,
                  "A job taken reads 'You must ... by Day N'");
            check(eng.test_take_job(1) && eng.test_pword(0x832f + 0xc) == 3, "A second offer goes to job slot 2");
            eng.test_close_job_board();

            // Talking to the destination finishes the message job; the slay job waits for its monster.
            eng.test_close_all_popups();
            const uint32_t gold0 = eng.test_gold();
            eng.test_start_talk(191);
            check(eng.test_gold() == gold0 + 300 && eng.test_pword(0x832f) == 0 && eng.test_pword(0x832f + 0xc) == 3 &&
                      eng.test_popup_open() && eng.test_popup_body().rfind("You deliver your message.", 0) == 0,
                  "Talking to the destination pays a finished job with text 19:61 and frees its slot");
            eng.test_close_all_popups();
            eng.test_kill_species(58);
            check(eng.test_pword(0x832f + 0xc + 4) == -1 &&
                      eng.test_job_text(0x832f + 0xc, true).find("deliver monster parts to Johanna") != std::string::npos,
                  "Killing the job's monster marks the parts collected (+4 = -1, text 19:72)");
            eng.test_close_all_popups();
            const uint32_t gold1 = eng.test_gold();
            eng.test_start_talk(191);
            check(eng.test_gold() == gold1 + 1000 && eng.test_pword(0x832f + 0xc) == 0,
                  "The monster parts are delivered for 1000 gold");
            eng.test_close_all_popups();

            // Missing a deadline fails the job and puts the board on probation.
            eng.test_talk_node(25, 0);
            check(eng.test_take_job(3) && eng.test_pword(0x832f + 6) == 39, "Delivery job taken, due Day 39");
            eng.test_close_job_board();
            eng.test_set_day(39);
            eng.test_new_day(38);
            check(eng.test_pword(0x832f) == 2, "A job is not late on its deadline day");
            eng.test_set_day(40);
            eng.test_new_day(39);
            check(eng.test_pword(0x832f) == 0 && eng.test_pbyte(0x847f) == 1 && eng.test_popup_open() &&
                      eng.test_popup_body().rfind("The deadline for one of your missions has expired.", 0) == 0,
                  "A late job is dropped with text 19:70 and its board goes on probation");
            eng.test_close_all_popups();
            put_offer(0, 1, 0, 7, 9);
            eng.test_talk_node(25, 0);
            check(!eng.test_job_board_open() && eng.test_talk_body() == "Probation.",
                  "A board on probation gives the node's reply instead of opening");

            // Four jobs in hand: nothing more can be taken.
            eng.test_set_pbyte(0x847f, 0);
            for (int i = 0; i < 4; ++i) eng.test_set_pword(0x832f + i * 0xc, 2);
            eng.test_talk_node(25, 0);
            check(eng.test_job_board_open() && !eng.test_take_job(0) && eng.test_pword(0x835f) == 1,
                  "With four jobs the board's offers can't be taken");
            eng.test_close_job_board();
            for (int b = 0; b < 0x30; ++b) eng.test_set_pbyte(0x832f + b, 0);
        }

        // Talk special 100: Levy's per diem, once a day.
        eng.test_set_pbyte(0x15d, 0);
        const uint32_t g0 = eng.test_gold();
        eng.test_talk_special(100);
        const std::string paid = eng.test_talk_body();
        eng.test_talk_special(100);
        check(eng.test_gold() == g0 + 25 && paid.rfind("Levy checks some records", 0) == 0 &&
                  eng.test_talk_body().rfind("Levy looks over his records", 0) == 0,
              "Talk node 100 pays 25 gold once a day with responses 15:1 and 15:2");

        // Plot bytes outside stuff_done survive a save.
        eng.test_set_pbyte(0xc90, 3);
        const std::filesystem::path out = "/tmp/e3_ctest_plot.sav";
        check(eng.save_current_game(out, err), "Save game with plot bytes");
        e3::SaveGame rt;
        check(world.load_save(out, rt, err) && rt.party_record[0xc90] == 3 && rt.spec_items[7] == 1 &&
                  rt.party_record[0x0c + 14] == 1,
              "Plot byte 0xc90 and special item 7 (16-bit at 0x1a) round-trip");
        std::filesystem::remove(out);

        // A new party starts with generated merchant stock (FUN_10b0_053c calls FUN_1070_41a4).
        // Its traits use the EXE's numbering (PC + 0x70c, from 1): the default six pick
        // Toughness, Ambidextrous, Cave Lore, Nimble Fingers, Magically Apt, Recuperation.
        eng.test_open_party_create();
        eng.test_start_new_party();
        check(eng.test_pc(0).traits[1] == 1 && eng.test_pc(1).traits[3] == 1 && eng.test_pc(2).traits[5] == 1 &&
                  eng.test_pc(3).traits[4] == 1 && eng.test_pc(4).traits[2] == 1 && eng.test_pc(5).traits[10] == 1 &&
                  eng.test_pc(1).traits[1] == 0 && eng.test_pc(0).traits[0] == 0,
              "New PCs' traits use the EXE numbering (1 Toughness, 2 Magically Apt, 3 Ambidextrous, 4 Nimble Fingers, 5 Cave Lore, 10 Recuperation)");
        {
            int stocked = 0, identified = 0;
            for (int k = 0; k < 50; ++k) {
                const uint8_t* r = eng.test_party_rec(0x6ccc + (k / 10) * 0x276 + (k % 10) * 63);
                stocked += (r[0] | r[1]) != 0;
                identified += r[15] == 1;
            }
            eng.test_exe_shop(5, 0, 0, 3);
            check(stocked > 25 && identified == 50 && eng.test_shop_size() > 0, "A new party's merchants have generated stock");
        }

        // Phase 1 parity tests: carry weight, creature_save, rolling 96x96 viewport,
        // party split/rejoin, stat bonus table, and town wandering spawns.
        {
            const int base_max = eng.test_pc_max_weight(0);
            eng.test_set_pc_trait(0, 9, 1);  // Strong Back (+30)
            eng.test_set_pc_trait(0, 15, 0); // not Frail
            check(eng.test_pc_max_weight(0) == base_max + 30, "Strong Back trait adds +30 carry weight (FUN_1070_082e)");
            eng.test_set_pc_trait(0, 15, 1); // Frail (-50)
            check(eng.test_pc_max_weight(0) == base_max - 20, "Frail trait subtracts 50 carry weight (FUN_1070_082e)");
            eng.test_set_pc_trait(0, 9, 0);
            eng.test_set_pc_trait(0, 15, 0);

            e3::PcItem heavy;
            heavy.variety = 7; // potion (stacked weight = charges * weight)
            heavy.charges = 20;
            heavy.weight = 50; // 1000 weight > max carry
            check(e3::Engine::test_item_weight(heavy) == 1000, "Stacked item weight multiplies charges * weight (FUN_1070_094b)");
            check(!eng.test_pc_give_item(0, heavy), "pc_give_item refuses item exceeding carry weight (FUN_1070_01d1)");

            // creature_save persistence on town exit
            eng.test_enter_town(0, 10, 10);
            eng.test_close_all_popups();
            const size_t live_krizsan = eng.test_active_creature_count();
            eng.test_remember_town();
            const int kslot = eng.town_memory().slot_of(0);
            check(kslot >= 0 && eng.test_restore_creatures(0) == live_krizsan && live_krizsan > 0,
                  "remember_current_town persists live monsters into creature_save[slot] (party + 0x29a6)");
            {
                // EXE slot layout (Code28 at 10d8:25c0): records at party + 0x1416 + slot * 0x1594,
                // the town number at + 0x1590 (= 0x29a6 + slot * 0x1594), hostile flag at + 0x1592.
                const int b = 0x1416 + kslot * 0x1594;
                bool rec_ok = eng.test_pword(0x29a6 + kslot * 0x1594) == 0;
                bool found = false;
                for (int m = 0; m < 60 && !found; ++m) {
                    const int r = b + m * 0x5c;
                    if (eng.test_pword(r) != 1) continue;
                    found = true;
                    const int sp = eng.test_pbyte(r + 4);
                    rec_ok = rec_ok && sp != 0 && eng.test_pbyte(r + 7) == sp && eng.test_pword(r + 0x0b) > 0 &&
                             eng.test_pword(r + 9) == eng.test_pword(r + 0x0b) && eng.test_pbyte(r + 0x4e) == sp;
                }
                check(rec_ok && found, "creature_save uses the EXE layout: party + 0x1416 + slot * 0x1594, town number at + 0x1590");

                // FUN_1090_0000 rebuilds the records the EXE wrote into exile3.sav (all but
                // health, spell points, statuses and the runtime byte + 0x40).
                e3::Engine fresh;
                e3::Config fcfg = ecfg;
                bool built = fresh.init(fcfg, err);
                int records = 0, matching = 0;
                for (int sl = 0; sl < 4 && built; ++sl) {
                    for (int m = 0; m < 60; ++m) {
                        const int r = 0x1416 + sl * 0x1594 + m * 0x5c;
                        const int sp = fresh.test_pbyte(r + 4);
                        if (fresh.test_pword(r) == 0 || sp == 0) continue;
                        ++records;
                        const auto mr = fresh.test_monster_record(static_cast<uint8_t>(sp));
                        bool same = true;
                        for (int i = 0; i < 0x44; ++i) {
                            if ((i >= 2 && i < 10) || (i >= 0x22 && i <= 0x40)) continue;
                            same = same && mr[static_cast<size_t>(i)] == fresh.test_pbyte(r + 7 + i);
                        }
                        matching += same ? 1 : 0;
                    }
                }
                fresh.shutdown();
                check(built && records > 50 && matching == records, "FUN_1090_0000 monster records match the EXE's in exile3.sav");
                {
                    e3::Engine f2;
                    bool ok2 = f2.init(fcfg, err);
                    int checked = 0, same_att = 0;
                    const auto& tt = f2.test_tables();
                    for (int sl = 0; sl < 4 && ok2; ++sl) {
                        for (int m = 0; m < 60; ++m) {
                            const int r = 0x1416 + sl * 0x1594 + m * 0x5c;
                            const int sp = f2.test_pbyte(r + 4);
                            if (f2.test_pword(r) == 0 || sp == 0 || sp >= 200) continue;
                            ++checked;
                            same_att += (static_cast<uint16_t>(f2.test_pword(r + 7 + 0x0c)) == tt.monst_a1[static_cast<size_t>(sp)] &&
                                         static_cast<uint16_t>(f2.test_pword(r + 7 + 0x0e)) == tt.monst_a2[static_cast<size_t>(sp)] &&
                                         static_cast<uint16_t>(f2.test_pword(r + 7 + 0x10)) == tt.monst_a3[static_cast<size_t>(sp)] &&
                                         f2.test_pbyte(r + 7 + 0x0b) == tt.monst_skill[static_cast<size_t>(sp)])
                                            ? 1 : 0;
                        }
                    }
                    f2.shutdown();
                    check(checked > 50 && same_att == checked, "Monster attacks (Data39 + 0x3e8/0x578/0x708) and skill match the EXE's records in exile3.sav");
                }

                // Leaving four towns fills slot 3 without touching what follows the slots.
                eng.test_set_pword(0x7922 + 2 * 5, 7);
                eng.test_set_pbyte(0x6ccc, 9);
                for (int tn : {1, 2, 3, 4, 5}) {
                    eng.test_enter_town(tn, 10, 10);
                    eng.test_close_all_popups();
                    eng.test_remember_town();
                }
                check(eng.test_pword(0x7922 + 2 * 5) == 7 && eng.test_pbyte(0x6ccc) == 9,
                      "Saving creatures into slot 3 leaves the merchant lists and kill counts alone");
                eng.test_set_pword(0x7922 + 2 * 5, 0);

                // Re-entering a remembered town brings back its creatures (FUN_10d8_0107):
                // the dead stay dead, the hostile flag returns.
                eng.test_forget_town(4);
                eng.test_enter_town(4, 10, 10);
                eng.test_close_all_popups();
                const int before = eng.test_count_active();
                int victim = -1;
                for (int m = 0; m < 60 && victim < 0; ++m) if (eng.test_creature_active(m)) victim = m;
                eng.test_kill_creature(victim);
                eng.test_make_town_hostile();
                eng.test_remember_town();
                eng.test_enter_town(4, 10, 10);
                eng.test_close_all_popups();
                check(victim >= 0 && eng.test_count_active() == before - 1 && !eng.test_creature_active(victim) &&
                          eng.test_town_hostile(),
                      "A remembered town keeps its dead dead and stays hostile");
                eng.test_forget_town(4);
                eng.test_enter_town(4, 10, 10);
                eng.test_close_all_popups();
                check(!eng.test_town_hostile() && eng.test_creature_active(victim), "A forgotten town starts fresh");
            }

            // Outdoor 96x96 rolling viewport (party + 0x12e2), FUN_1010_7169 rules.
            auto corner_after = [&](int wx, int wy) {
                eng.test_go_outdoors(wx, wy);
                eng.test_update_outdoor_view();
                return eng.test_outdoor_view_corner();
            };
            const auto c0 = corner_after(3 * 48 + 40, 4 * 48 + 40); // outside the old view: recentres on (3, 4)
            const auto c1 = corner_after(3 * 48 + 3, 4 * 48 + 3);   // within 6 of the top-left edge
            check(c0 == std::make_pair(3, 4) && c1 == std::make_pair(2, 3) &&
                      *eng.test_party_rec(0x12e2) == 2 && *eng.test_party_rec(0x12e3) == 3,
                  "Outdoor 96x96 view corner shifts west/north at local x/y < 6 (party + 0x12e2)");
            corner_after(4 * 48 + 40, 4 * 48 + 40);                 // corner (4, 4)
            const auto c2 = corner_after(4 * 48 + 90, 4 * 48 + 40); // local x 90: no shift
            const auto c3 = corner_after(4 * 48 + 91, 4 * 48 + 40); // local x 91, cx 4 < 5: east
            const auto c4 = corner_after(5 * 48 + 91, 4 * 48 + 40); // cx 5: never further east
            check(c2.first == 4 && c3.first == 5 && c4.first == 5, "The view moves east only past local x 90 and while cx < 5");
            corner_after(7 * 48 + 40, 4 * 48 + 40);                 // corner (7, 4)
            const auto c5 = corner_after(7 * 48 + 3, 4 * 48 + 40);
            check(c5.first == 7, "The view doesn't move west from cx 7");

            // Party split & rejoin (FUN_10e0_0806 / FUN_10e0_0907)
            eng.test_enter_town(41, 15, 15);
            eng.test_close_all_popups();
            eng.test_split_party(40, 37, 0);
            check(eng.test_pbyte(0xc64) == 1 && eng.test_pc(0).main_status == 1 && eng.test_pc(1).main_status == 11,
                  "split_party sets party + 0xc64 and adds +10 to non-solo PCs' main_status");
            eng.test_rejoin_party();
            check(eng.test_pbyte(0xc64) == 0 && eng.test_pc(1).main_status == 1,
                  "rejoin_party clears party + 0xc64 and restores split PCs' main_status");

            // Town wandering spawn (FUN_1090_03f3 town branch)
            eng.test_set_pword(0x7922 + 44 * 2, 0);
            eng.test_enter_town(44, 30, 9); // Goblin Lair (wandering table @ header + 0x04)
            eng.test_close_all_popups();
            const size_t before_w = eng.test_active_creature_count();
            eng.test_spawn_town_wandering();
            check(eng.test_active_creature_count() > before_w,
                  "spawn_town_wandering spawns hostile creatures from town header + 0x04");
            eng.test_set_pword(0x7922 + 44 * 2, 100); // at the limit: the EXE needs kills < limit
            const size_t at_limit = eng.test_active_creature_count();
            for (int k = 0; k < 8; ++k) eng.test_spawn_town_wandering();
            check(eng.test_active_creature_count() == at_limit, "No wandering spawns once the kill count reaches the town's limit");
            eng.test_set_pword(0x7922 + 44 * 2, 0);
        }

        // Phase 2 parity tests: post-combat treasure drops (FUN_1070_3afb),
        // EXE healer shop (type 3, Data48 + 0x0a7e), summoned-creature tracking
        // (FUN_10c0_5051), and Help Tip 54 (FUN_1008_38d6).
        {
            // 1. Post-combat item drops (FUN_1070_3afb)
            eng.test_seed(42);
            eng.test_enter_town(44, 30, 9);
            eng.test_close_all_popups();
            const size_t items_before = eng.test_town_items_count();
            eng.test_drop_treasure(30, 9, 8, 4, 1); // treasure class 4, mode 1 (guaranteed drops)
            check(eng.test_town_items_count() > items_before,
                  "drop_monster_treasure (FUN_1070_3afb) places gold and random items on the ground");

            // 2. Healer shop (Type 3, Data48 + 0x0a7e, FUN_1020_0ebe / FUN_1020_06d9)
            eng.test_enter_town(21, 10, 10); // Fort Emergence (no plague markup)
            eng.test_close_all_popups();
            eng.test_set_gold(5000);
            eng.test_set_pc_hp(0, 5);
            eng.test_set_pc_status(0, 2, 4); // poison
            eng.test_set_pc_status(0, 9, 3); // dumbfounded
            eng.test_exe_shop(3, 0, 0, 2);   // level 2 -> mult 10/10 = 1.0x
            check(eng.test_shop_size() == 3 &&
                      eng.test_shop_name(0) == "Heal Damage" && eng.test_shop_price(0) == 50 &&
                      eng.test_shop_name(1) == "Cure Poison" && eng.test_shop_price(1) == 30 &&
                      eng.test_shop_name(2) == "Cure Dumbfounding" && eng.test_shop_price(2) == 100,
                  "Healer shop (type 3) lists PC services in EXE order at Data48 + 0x0a7e prices");
            eng.test_buy(0); // buy Heal Damage (50g)
            check(eng.test_pc(0).cur_health == eng.test_pc(0).max_health &&
                      eng.test_gold() == 4950 && eng.test_shop_size() == 2,
                  "Buying Heal Damage restores max HP, deducts gold, and rebuilds healer stock");
            eng.test_buy(0); // Cure Poison (now index 0, 30g)
            eng.test_buy(0); // Cure Dumbfounding (now index 0, 100g)
            check(eng.test_pc(0).status[2] == 0 && eng.test_pc(0).status[9] == 0 && eng.test_shop_size() == 0,
                  "Buying Cure Poison and Cure Dumbfounding clears statuses and empties healer list");
            eng.test_set_pc_main_status(0, 2); // dead
            eng.test_set_pc_hp(0, 0);
            eng.test_exe_shop(3, 0, 0, 2);
            for (size_t k = 0; k < eng.test_shop_size(); ++k) {
                if (eng.test_shop_name(k) == "Raise Dead") { eng.test_buy(k); break; }
            }
            check(eng.test_pc(0).main_status == 1 && eng.test_pc(0).cur_health == 0,
                  "Raise Dead only sets main_status 1 (FUN_1020_06d9 case 0x2c2)");
            eng.test_set_pc_hp(0, eng.test_pc(0).max_health);
            eng.test_close_all_popups();

            // Gold and food pickup amounts (FUN_1070_2bbe): the word at item bytes 2..3.
            {
                e3::PcItem g;
                g.variety = 3;
                g.raw[2] = 0x40; g.raw[3] = 0x01; // 320
                e3::PcItem big = g;
                big.raw[2] = 0x88; big.raw[3] = 0x13; // 5000
                e3::PcItem f;
                f.variety = 11;
                f.raw[2] = 12;
                check(e3::Engine::test_gold_food_amount(g) == 320 && e3::Engine::test_gold_food_amount(big) == 3000 &&
                          e3::Engine::test_gold_food_amount(f) == 12,
                      "Gold adds the word at bytes 2..3 (capped at 3000); food adds that word too");
            }

            // FUN_10b0_16e6: a roll (0..90) under the PC's level takes 2 off the amount.
            {
                auto& p0 = eng.test_pc_mut(0);
                const int16_t old_level = p0.level;
                p0.status[9] = 0;
                p0.level = 100; // always under: amount 2 - 2 = 0, saved
                eng.test_dumbfound(0, 2);
                const bool saved = p0.status[9] == 0;
                p0.level = 0;   // never under
                eng.test_dumbfound(0, 2);
                const bool hit = p0.status[9] == 2;
                eng.test_dumbfound(0, 7);
                const bool capped = p0.status[9] == 8;
                p0.level = old_level;
                p0.status[9] = 0;
                eng.test_close_all_popups();
                check(saved && hit && capped, "Dumbfounding (FUN_10b0_16e6): a high level saves; status 9 rises by the amount, at most 8");
            }

            // FUN_10b0_9676 typed PC damage and FUN_10b0_9e2d deaths. Luck 0 and Defence 0
            // make the chance rolls (Data32 + 0: 20, 30, ...) never succeed.
            {
                const auto& sc = eng.test_tables().skill_chance;
                check(sc[0] == 20 && sc[1] == 30 && sc[8] == 69 && sc[20] == 99, "Data32 + 0 skill chance table loaded");
                eng.test_enter_town(21, 10, 10);
                eng.test_close_all_popups();
                auto& p0 = eng.test_pc_mut(0);
                const auto saved = p0;
                p0.skills[18] = 0;
                p0.skills[8] = 0;
                p0.traits[1] = 0;
                p0.status.fill(0);
                p0.items.clear();
                p0.max_health = 100;
                p0.cur_health = 100;
                eng.test_set_pbyte(0xc7f, 0);
                eng.test_damage_pc(0, 7, 10);
                const bool exact = p0.cur_health == 93;
                p0.status[5] = 2;
                eng.test_damage_pc(0, 9, 3);
                const bool halved = p0.cur_health == 89; // magic, status 5: 9 / 2
                p0.status[5] = 0;
                p0.status[4] = 3;
                const bool none = !eng.test_damage_pc(0, 50, 0) && p0.cur_health == 89;
                p0.status[4] = 0;
                e3::PcItem armour;
                armour.variety = 13;
                armour.equipped = true;
                armour.raw[2] = 1; // get_ran(1, 1, 1) = 1
                p0.items.push_back(armour);
                eng.test_damage_pc(0, 10, 0);
                const bool armoured = p0.cur_health == 80;
                eng.test_damage_pc(0, 10, 30); // kind 0 too, without the message
                const bool quiet = p0.cur_health == 71;
                check(exact && halved && none && armoured && quiet,
                      "Typed PC damage: unblockable exact, magic halved by status 5, invulnerable, armour on weapon hits");

                p0.cur_health = 5;
                eng.test_damage_pc(0, 20, 10);
                const bool at_zero = p0.cur_health == 0 && p0.main_status == 1;
                e3::PcItem amulet;
                amulet.variety = 13;
                amulet.equipped = true;
                amulet.ability = 9;
                p0.items.push_back(amulet);
                eng.test_damage_pc(0, 5, 10);
                const bool saved_life = p0.main_status == 1 && p0.cur_health == 100 && p0.items.size() == 1;
                p0.cur_health = 0;
                const size_t ground = eng.test_town_items_count();
                eng.test_damage_pc(0, 5, 10);
                const bool killed = p0.main_status == 2 && p0.items.empty() && eng.test_town_items_count() == ground + 1;
                p0.main_status = 1;
                p0.cur_health = 0;
                eng.test_damage_pc(0, 26, 10);
                const bool dust = p0.main_status == 3;
                // Monster attacks go through damage_pc (FUN_1018_60ff kinds).
                p0.main_status = 1;
                p0.items.clear();
                p0.cur_health = 100;
                const bool types = eng.test_monster_m_type(84) == 7 && eng.test_monster_m_type(58) == 8;
                const int dealt = eng.test_damage_pc_dealt(0, 12, 30); // weapon, no armour: all 12
                e3::PcItem ward;
                ward.variety = 13;
                ward.equipped = true;
                ward.ability = 0x30;
                p0.items.push_back(ward);
                const int undead = eng.test_damage_pc_dealt(0, 12, 36); // kind 6 halved by ability 0x30
                const int vs_demon = eng.test_damage_pc_dealt(0, 12, 37); // not halved
                p0.status[4] = 1;
                const int invuln = eng.test_damage_pc_dealt(0, 12, 31);
                p0.status[4] = 0;
                p0.items.clear();
                // FUN_1018_60ff hit chance and damage. Species 1 has one attack of 6:
                // get_ran(1, 1, 6) + 1, doubled against a sleeping PC, which is always hit.
                {
                    const int hp0 = p0.cur_health;
                    p0.status[8] = 1; // can't be found
                    eng.test_monster_melee(1, 0);
                    const bool hidden = p0.cur_health == hp0;
                    p0.status[8] = 0;
                    bool asleep_hit = true;
                    for (int k = 0; k < 20; ++k) {
                        p0.cur_health = 100;
                        p0.status[11] = 5;
                        eng.test_monster_melee(1, 0);
                        const int lost = 100 - p0.cur_health;
                        asleep_hit = asleep_hit && lost >= 4 && lost <= 14 && p0.status[11] == 4;
                    }
                    p0.status[11] = 0;
                    p0.status[2] = 0;
                    p0.status[12] = 3; // paralysed: also always hit
                    p0.cur_health = 100;
                    eng.test_monster_melee(35, 0); // species 35: attack 12, poison 4
                    const bool poisoned = p0.cur_health < 100 && p0.status[2] == 4;
                    p0.status[12] = 0;
                    p0.status[2] = 0;
                    p0.cur_health = hp0;
                    // Special abilities (Data39 + 0xfa0) on hits that take health; a
                    // paralysed PC is always hit.
                    p0.max_health = p0.cur_health = 30000;
                    p0.status[12] = 5;
                    p0.status[6] = 0;
                    eng.test_monster_melee(130, 0); // webs
                    const bool webbed = p0.status[6] >= 5;
                    p0.experience = 5000;
                    eng.test_monster_melee(66, 0);  // drains life
                    const bool drained = p0.experience < 5000;
                    e3::PcItem ward2;
                    ward2.variety = 13;
                    ward2.equipped = true;
                    ward2.ability = 0x30;
                    p0.items.push_back(ward2);
                    p0.experience = 5000;
                    eng.test_monster_melee(66, 0);
                    const bool warded = p0.experience == 5000;
                    p0.items.clear();
                    p0.status[13] = 0;
                    eng.test_monster_melee(139, 0); // acid
                    const bool acid = p0.status[13] > 0;
                    const int16_t lvl = p0.level;
                    p0.level = 100;                 // level * 2 + 30 beats any roll: resisted
                    p0.status[11] = 0;
                    eng.test_monster_melee(140, 0); // sleeps
                    const bool resisted = p0.status[11] == 0;
                    p0.level = lvl;
                    p0.status.fill(0);
                    p0.max_health = 100;
                    p0.cur_health = hp0;
                    check(webbed && drained && warded && acid && resisted,
                          "Monster touch effects: webs, life drain (blocked by an ability-0x30 item), acid, sleep resisted by level");
                    check(hidden && asleep_hit && poisoned,
                          "Monster melee (FUN_1018_60ff): status 8 hides the PC; sleeping/paralysed PCs are always hit for double; the first hit poisons");
                }
                // FUN_1018_6e1a ranged abilities and FUN_1018_78ca breath, against PC 0.
                {
                    auto party = std::array<e3::PcRecord, 6>{};
                    for (int i = 0; i < 6; ++i) party[static_cast<size_t>(i)] = eng.test_pc(i);
                    for (int i = 0; i < 6; ++i) {
                        auto& pi = eng.test_pc_mut(i);
                        pi.items.clear();
                        pi.status.fill(0);
                        pi.skills[18] = 0;
                        pi.traits[1] = 0;
                    }
                    const auto& tb = eng.test_tables();
                    const bool tables_ok = tb.ranged_range[2] == 8 && tb.ranged_chance[2] == 7 && tb.ranged_range[11] == 0 &&
                                           tb.missile_dice[5] == 6 && tb.missile_dice[0x14] == 8 && tb.breath_kind[1] == 5 &&
                                           tb.breath_dice[9] == 23 && tb.monst_ability[19] == 2 && tb.monst_ability[173] == 0x20 &&
                                           tb.gorgon_pattern[4 * 9 + 4] == 1 && tb.gorgon_pattern[0] == 0;
                    p0.max_health = p0.cur_health = 30000;
                    p0.status[8] = 1;
                    eng.test_monster_ranged(19, 0); // arrows: a PC that can't be found isn't hit
                    const bool unseen = p0.cur_health == 30000;
                    p0.status[8] = 0;
                    bool arrows_ok = true;
                    int arrow_hits = 0;
                    for (int k = 0; k < 60; ++k) {
                        const int h = p0.cur_health;
                        eng.test_monster_ranged(19, 0); // get_ran(2, 1, 7)
                        const int lost = h - p0.cur_health;
                        if (lost > 0) ++arrow_hits;
                        arrows_ok = arrows_ok && (lost == 0 || (lost >= 2 && lost <= 14));
                    }
                    bool heat_ok = true;
                    for (int k = 0; k < 20; ++k) {
                        const int h = p0.cur_health;
                        eng.test_monster_ranged(59, 0); // heat ray: get_ran(7, 1, 6) fire
                        heat_ok = heat_ok && h - p0.cur_health >= 7 && h - p0.cur_health <= 42;
                    }
                    bool breath_ok = true;
                    for (int k = 0; k < 20; ++k) {
                        const int h = p0.cur_health;
                        eng.test_monster_breathe(73, 0); // breath 4: fire, get_ran(6, 1, 8), a third outside combat
                        breath_ok = breath_ok && h - p0.cur_health >= 2 && h - p0.cur_health <= 16;
                    }
                    p0.cur_sp = 20;
                    eng.test_monster_ranged(86, 0); // drains spell points by half
                    const bool drained_sp = p0.cur_sp == 10;
                    eng.test_monster_ranged(133, 0); // spits acid 6
                    const bool spat = p0.status[13] == 6;
                    eng.test_monster_ranged(118, 0); // web on the party's square
                    const bool web_thrown = p0.status[6] == 3;
                    eng.test_monster_ranged(79, 0); // stinking cloud: curse 1..2
                    const bool cursed = p0.status[1] <= -1 && p0.status[1] >= -2;
                    bool slept = false;
                    p0.level = 0;
                    for (int k = 0; k < 30 && !slept; ++k) {
                        eng.test_monster_ranged(173, 0); // gorgon: sleep cloud
                        slept = p0.status[11] == 3;
                    }
                    e3::PcItem amulet;
                    amulet.variety = 13;
                    amulet.equipped = true;
                    amulet.ability = 25;
                    p0.items.push_back(amulet);
                    p0.status[1] = -8;
                    eng.test_monster_ranged(103, 0); // gaze: an ability-25 item resists
                    const bool gaze_resisted = p0.main_status == 1;
                    p0.items.clear();
                    eng.test_monster_ranged(103, 0); // level 0, status 1 -8: always stoned
                    const bool stoned = p0.main_status == 4;
                    for (int i = 0; i < 6; ++i) eng.test_pc_mut(i) = party[static_cast<size_t>(i)];
                    eng.test_close_all_popups();
                    check(tables_ok, "Ranged ability tables: Data32 0x66 range / 0xb6 chance, Data48 0x81c missile dice, 0x86c/0x878 breath, Data32 0x7da pattern");
                    check(unseen && arrows_ok && arrow_hits > 0 && heat_ok && breath_ok,
                          "Monster missiles (FUN_1018_6e1a) roll get_ran(dice, 1, 7) and skip a hidden PC; heat ray 7d6 fire; breath 6d8 / 3 outside combat");
                    check(drained_sp && spat && web_thrown && cursed && slept && gaze_resisted && stoned,
                          "Ranged specials: spell drain halves SP, acid 6, web 3, stinking cloud curses, gorgon sleeps, gaze stones unless ability 25");
                }
                // FUN_1018_7a51 / FUN_1018_888e monster spells, against PC 0.
                {
                    auto party = std::array<e3::PcRecord, 6>{};
                    for (int i = 0; i < 6; ++i) party[static_cast<size_t>(i)] = eng.test_pc(i);
                    for (int i = 0; i < 6; ++i) {
                        auto& pi = eng.test_pc_mut(i);
                        pi.items.clear();
                        pi.status.fill(0);
                        pi.skills[18] = 0;
                        pi.traits[1] = 0;
                        pi.traits[13] = 0;
                    }
                    const size_t n0 = eng.test_creature_count();
                    const auto& tb = eng.test_tables();
                    const bool tables_ok =
                        tb.monster_mage_cost[12] == 4 && tb.monster_mage_area[12] == 1 && tb.monster_mage_area[13] == 0 &&
                        tb.monster_mage_pick[0] == 1 && tb.monster_mage_pick[6 * 18 + 5] == 27 &&
                        tb.monster_mage_special[6 * 4 + 3] == 27 && tb.monster_priest_pick[6 * 10] == 26 &&
                        tb.monster_priest_special[6 * 4 + 3] == 24 && tb.monster_priest_cost[19] == 10 &&
                        tb.monster_priest_area[18] == 1 && tb.monster_priest_area[26] == 1 && tb.summon_beast[0] == 82 &&
                        tb.summon_major[15] == 129 && tb.single_pattern[4 * 9 + 4] == 1 && tb.single_pattern[4 * 9 + 5] == 0 &&
                        tb.monster_mage_names.size() == 28 && tb.monster_mage_names[1] == "Spark" &&
                        tb.monster_mage_names[27] == "Shockwave" && tb.monster_priest_names.size() == 27 &&
                        tb.monster_priest_names[1] == "Minor Bless" && tb.monster_priest_names[26] == "Divine Thud";
                    p0.max_health = p0.cur_health = 30000;
                    // Too few spell points: gains 1, casts nothing.
                    const size_t mage = eng.test_monster_cast(27, 0, false, 0); // level 5, mage 2
                    const bool short_sp = eng.test_creature(mage).sp == 1 && p0.cur_health == 30000;
                    const size_t big = eng.test_monster_cast(29, 0, false, 0);  // level 25, mage 7
                    const bool sp_ok = eng.test_creature(big).max_sp == 200 && eng.test_creature(mage).max_sp == 40;
                    auto lost = [&](int s, bool priest, size_t who = 0) {
                        const int h = p0.cur_health;
                        eng.test_monster_spell_effect(who, 0, priest, s);
                        return h - p0.cur_health;
                    };
                    bool dmg_ok = true;
                    for (int k = 0; k < 20; ++k) {
                        const int spark = lost(1, false, mage);      // get_ran(2, 1, 4) fire
                        const int flame = lost(5, false, mage);      // get_ran(level 5, 1, 4) fire
                        const int kill = lost(23, false, mage);      // get_ran(3, 1, 10) + 35 magic
                        const int ice = lost(16, false, mage);       // get_ran(level / 5 + 5, 1, 8) cold
                        const int fireball = lost(12, false, mage);  // get_ran(min(29, 5 * 3 / 4 + 1), 1, 6) on the square
                        const int shock = lost(27, false, mage);     // 2 away: get_ran(3, 1, 6) kind 4
                        dmg_ok = dmg_ok && spark >= 2 && spark <= 8 && flame >= 5 && flame <= 20 && kill >= 38 &&
                                 kill <= 65 && ice >= 6 && ice <= 48 && fireball >= 4 && fireball <= 24 && shock >= 3 &&
                                 shock <= 18;
                    }
                    eng.test_monster_spell_effect(mage, 0, false, 6); // Minor Poison 2..3
                    const bool poisoned = p0.status[2] >= 2 && p0.status[2] <= 3;
                    eng.test_monster_spell_effect(mage, 0, false, 7); // Slow: level / 2 + 2
                    const bool slowed = p0.status[3] == -4;
                    eng.test_monster_spell_effect(mage, 0, false, 14); // Web: the 5x5 pattern webs 3
                    const bool webbed = p0.status[6] == 3;
                    eng.test_monster_spell_effect(mage, 0, false, 3); // Strength: bless + 3
                    eng.test_monster_spell_effect(mage, 0, false, 2); // Minor Haste: + 2
                    const bool self_ok = eng.test_creature(mage).status[1] == 3 && eng.test_creature(mage).status[3] == 2;
                    const size_t before = eng.test_creature_count();
                    eng.test_monster_spell_effect(mage, 0, false, 10); // Summon Beast
                    bool beast = false;
                    if (eng.test_creature_count() == before + 1) {
                        const auto& b = eng.test_creature(before);
                        beast = std::find(tb.summon_beast.begin(), tb.summon_beast.end(), b.species) != tb.summon_beast.end() &&
                                b.attitude == 1 && b.summoned >= 103 && b.summoned <= 112; // time + 100 for a hostile caster
                    }
                    // Priest: species 21, level 3, priest 2.
                    const size_t pr = eng.test_monster_cast(21, 0, true, 0);
                    auto& prc = eng.test_creature(pr);
                    prc.hp = 1;
                    eng.test_monster_spell_effect(pr, 0, true, 2); // Light Heal: get_ran(2, 1, 4) + 2, up to the maximum
                    const bool healed = prc.hp >= std::min(5, prc.max_hp) && prc.hp <= std::min(11, prc.max_hp);
                    eng.test_monster_spell_effect(pr, 0, true, 5); // Bless from 0: 5
                    const bool bless5 = prc.status[1] == 5;
                    eng.test_monster_spell_effect(pr, 0, true, 5); // Bless again: 3 (as compiled)
                    const bool bless3 = prc.status[1] == 3;
                    eng.test_monster_spell_effect(pr, 0, true, 6); // Curse 2..3
                    const bool cursed = p0.status[1] <= -2 && p0.status[1] >= -3;
                    p0.level = 0;
                    eng.test_monster_spell_effect(pr, 0, true, 9); // Disease 2..4
                    const bool diseased = p0.status[7] >= 2 && p0.status[7] <= 4;
                    eng.test_monster_spell_effect(pr, 0, true, 15); // Martyr's Shield: + 5
                    prc.hp = 1;
                    eng.test_monster_spell_effect(pr, 0, true, 25); // Avatar
                    const bool avatar = prc.hp == prc.max_hp && prc.status[1] == 8 && prc.status[3] == 8 && prc.status[10] == 8;
                    bool wrack_ok = true;
                    for (int k = 0; k < 20; ++k) {
                        const int w = lost(3, true, pr);   // Wrack: get_ran(2, 1, 4) kind 4
                        const int sm = lost(12, true, pr); // Smite: get_ran(4, 1, 6) + 2 cold
                        wrack_ok = wrack_ok && w >= 2 && w <= 8 && sm >= 6 && sm <= 26;
                    }
                    // FUN_1018_5d0b: SP + 2 every 4th turn; bless steps down on even turns.
                    auto& mc = eng.test_creature(mage);
                    mc.sp = 0;
                    mc.status[1] = 3;
                    const uint32_t age0 = eng.test_age();
                    eng.test_set_age(400);
                    eng.test_tick_monster_statuses();
                    const bool ticked = mc.sp == 2 && mc.status[1] == 2;
                    eng.test_set_age(age0);
                    // FUN_1018_9a2b codes 4 / 5 on the party's square.
                    bool pattern_ok = true;
                    for (int k = 0; k < 20; ++k) {
                        int h = p0.cur_health;
                        eng.test_pattern_effect(0, eng.test_party_pos().first, eng.test_party_pos().second, 5); // get_ran(1, 1, 6) + 1 fire
                        const int fire = h - p0.cur_health;
                        h = p0.cur_health;
                        eng.test_pattern_effect(0, eng.test_party_pos().first, eng.test_party_pos().second, 4); // get_ran(2, 1, 6) kind 3
                        const int force = h - p0.cur_health;
                        pattern_ok = pattern_ok && fire >= 2 && fire <= 7 && force >= 2 && force <= 12;
                    }
                    // Whole casts (choice included) by 7th-level casters: some spell is paid for.
                    eng.test_truncate_creatures(n0);
                    bool paid = false;
                    for (int k = 0; k < 40; ++k) {
                        p0.cur_health = 30000;
                        p0.main_status = 1;
                        const size_t ci = eng.test_monster_cast(98, 0, k % 2 == 1); // mage 7, priest 7
                        const auto& cc = eng.test_creature(ci);
                        paid = paid || cc.sp < cc.max_sp;
                        eng.test_truncate_creatures(n0);
                    }
                    eng.test_truncate_creatures(n0);
                    for (int i = 0; i < 6; ++i) eng.test_pc_mut(i) = party[static_cast<size_t>(i)];
                    eng.test_close_all_popups();
                    check(paid, "Monster casts choose and pay for spells (FUN_1018_7a51 / 888e selection)");
                    check(tables_ok && sp_ok && short_sp,
                          "Monster spell tables (Data32 0x3f6/0x4f2/0x52a/0x5b6, Data48 0x642..0x7a9, names); SP level x 8; too few SP gains 1");
                    check(dmg_ok && poisoned && slowed && webbed && self_ok && beast,
                          "Monster mage spells: Spark, Flame, Kill, Ice Bolt, Fireball, Shockwave damage; poison, slow, web; Strength/Haste; Summon Beast");
                    check(healed && bless5 && bless3 && cursed && diseased && avatar && wrack_ok,
                          "Monster priest spells: Light Heal, Bless (3 after the first), Curse, Disease, Avatar, Wrack, Smite");
                    check(ticked && pattern_ok,
                          "Monster SP regain 2 every 4th turn; FUN_1018_9a2b codes 4 (2d6 kind 3) and 5 (1d6+1 fire) hit the party's square");
                }
                // FUN_1018_4929 / FUN_1090_0b24 / FUN_1018_5d0b: the monsters' turn, in town.
                {
                    eng.test_clear_fields(); // earlier tests leave clouds round the party
                    auto party = std::array<e3::PcRecord, 6>{};
                    for (int i = 0; i < 6; ++i) party[static_cast<size_t>(i)] = eng.test_pc(i);
                    for (int i = 0; i < 6; ++i) {
                        auto& pi = eng.test_pc_mut(i);
                        pi.items.clear();
                        pi.status.fill(0);
                        pi.max_health = pi.cur_health = 30000;
                    }
                    const size_t n0 = eng.test_creature_count();
                    const auto [px, py] = eng.test_party_pos();
                    const auto& tb = eng.test_tables();
                    const bool tables_ok = tb.ring_pattern[3 * 9 + 3] == 1 && tb.ring_pattern[4 * 9 + 4] == 0 &&
                                           tb.monster_sleep_chance[0] == 90 && tb.monster_sleep_chance[7] == 60;
                    // Morale: level x 10, + (level - 20) x 10 from 20 (species 29: level 25).
                    const size_t far = eng.test_add_creature(29, 0, 0, 1, 1);
                    const bool morale_ok = eng.test_creature(far).max_morale == 300 && eng.test_creature(far).morale == 300;
                    // FUN_1090_37dd / 36f7 with resistances: species 29 resists magic, 57 poison.
                    const size_t plain = eng.test_add_creature(16, 0, 1, 1, 1);
                    const size_t venomless = eng.test_add_creature(57, 1, 0, 1, 1);
                    eng.test_monster_affect(plain, 3, 3);
                    eng.test_monster_affect(far, 3, 3);
                    eng.test_monster_affect(venomless, 2, 4);
                    eng.test_monster_affect(plain, 2, 4);
                    const bool affect_ok = eng.test_creature(plain).status[3] == -3 && eng.test_creature(far).status[3] == 0 &&
                                           eng.test_creature(venomless).status[2] == 0 && eng.test_creature(plain).status[2] == 4;
                    // FUN_1018_5d0b on an even turn: poison does get_ran(4, 1, 6) kind 2 and drops by 1.
                    const uint32_t age0 = eng.test_age();
                    eng.test_set_age(402);
                    const int hp0 = eng.test_creature(plain).hp;
                    eng.test_tick_monster_statuses();
                    const int pl = hp0 - eng.test_creature(plain).hp;
                    const bool poison_tick = eng.test_creature(plain).status[2] == 3 && pl >= 4 && pl <= 24;
                    eng.test_set_age(age0);
                    eng.test_truncate_creatures(n0);
                    // FUN_1090_2005: from 2 away, one step toward the party.
                    bool toward_ok = false, found_spot = false;
                    for (int dx = -2; dx <= 2 && !found_spot; dx += 2) {
                        for (int dy = -2; dy <= 2 && !found_spot; dy += 2) {
                            if (dx == 0 && dy == 0) continue;
                            const size_t ci = eng.test_add_creature(16, px + dx, py + dy, 1, 2);
                            if (eng.test_monster_can_enter(ci, px + dx, py + dy) &&
                                eng.test_monster_can_enter(ci, px + dx / 2, py + dy / 2)) {
                                found_spot = true;
                                eng.test_monster_toward(ci, px, py);
                                toward_ok = eng.test_creature(ci).x == px + dx / 2 && eng.test_creature(ci).y == py + dy / 2;
                            }
                            eng.test_truncate_creatures(n0);
                        }
                    }
                    // Summon times step toward 0; a creature leaves at 1 or 101.
                    const size_t s1 = eng.test_add_creature(16, 0, 2, 0, 1);
                    const size_t s101 = eng.test_add_creature(16, 0, 3, 0, 1);
                    const size_t s105 = eng.test_add_creature(16, 0, 4, 0, 1);
                    eng.test_creature(s1).summoned = 1;
                    eng.test_creature(s101).summoned = 101;
                    eng.test_creature(s105).summoned = 105;
                    eng.test_creature(s1).mobile = eng.test_creature(s101).mobile = eng.test_creature(s105).mobile = 0;
                    eng.test_step_monsters();
                    const bool summon_ok = !eng.test_creature(s1).active && !eng.test_creature(s101).active &&
                                           eng.test_creature(s105).active && eng.test_creature(s105).summoned == 104;
                    eng.test_truncate_creatures(n0);
                    // A roused hostile creature next to the party attacks it within a few turns.
                    bool hit = false;
                    int placed_x = -1, placed_y = -1;
                    for (int dx = -1; dx <= 1 && placed_x < 0; ++dx) {
                        for (int dy = -1; dy <= 1 && placed_x < 0; ++dy) {
                            if (dx == 0 && dy == 0) continue;
                            const size_t ci = eng.test_add_creature(16, px + dx, py + dy, 1, 2);
                            if (eng.test_monster_can_enter(ci, px + dx, py + dy)) { placed_x = px + dx; placed_y = py + dy; }
                            eng.test_truncate_creatures(n0);
                        }
                    }
                    if (placed_x >= 0) {
                        const size_t ci = eng.test_add_creature(16, placed_x, placed_y, 1, 2);
                        for (int k = 0; k < 12 && !hit; ++k) {
                            int before = 0;
                            for (int i = 0; i < 6; ++i) before += eng.test_pc(i).cur_health;
                            eng.test_creature(ci).x = static_cast<uint8_t>(placed_x);
                            eng.test_creature(ci).y = static_cast<uint8_t>(placed_y);
                            eng.test_step_monsters();
                            int after = 0;
                            for (int i = 0; i < 6; ++i) after += eng.test_pc(i).cur_health;
                            hit = after < before;
                        }
                    }
                    eng.test_truncate_creatures(n0);
                    for (int i = 0; i < 6; ++i) eng.test_pc_mut(i) = party[static_cast<size_t>(i)];
                    eng.test_close_all_popups();
                    check(tables_ok && morale_ok && affect_ok && poison_tick,
                          "Monster statuses: morale from level, FUN_1090_37dd/36f7 resistances, FUN_1018_5d0b poison tick; Data32 0x788 ring, Data48 0x1dd0");
                    check(found_spot && toward_ok && summon_ok && placed_x >= 0 && hit,
                          "Monster turn: FUN_1090_2005 steps toward, summon times count down (gone at 1 / 101), a roused neighbour attacks the party");
                }
                // FUN_1018_0edd PC melee and FUN_10c0_4af4 damage to a creature.
                {
                    auto party = std::array<e3::PcRecord, 6>{};
                    for (int i = 0; i < 6; ++i) party[static_cast<size_t>(i)] = eng.test_pc(i);
                    for (int i = 0; i < 6; ++i) {
                        auto& pi = eng.test_pc_mut(i);
                        pi.items.clear();
                        pi.status.fill(0);
                        pi.max_health = pi.cur_health = 30000;
                    }
                    const size_t n0 = eng.test_creature_count();
                    // Kind 2 (poison) has no armour or level halving: species 16 takes it all.
                    const size_t a = eng.test_add_creature(16, 0, 0, 1, 2);
                    auto& ca = eng.test_creature(a);
                    ca.hp = 100;
                    const int mor = ca.morale;
                    eng.test_monster_take_damage(a, 7, 10, 0, 2);
                    const bool exact = ca.hp == 90 && ca.morale == mor - 2;
                    ca.hp = 5;
                    eng.test_monster_take_damage(a, 7, 5, 0, 2);
                    const bool alive_at_0 = ca.active && ca.hp == 0;
                    eng.test_monster_take_damage(a, 7, 1, 0, 2);
                    const bool dead_below_0 = !eng.test_creature(a).active;
                    // Fire against species 73 (fire resistance 2) does nothing.
                    const size_t f = eng.test_add_creature(73, 0, 1, 1, 2);
                    const int fhp = eng.test_creature(f).hp;
                    const bool fire_none = !eng.test_monster_take_damage(f, 7, 20, 0, 1) && eng.test_creature(f).hp == fhp;
                    // Ability 0xc splits (species 77).
                    const size_t sl = eng.test_add_creature(77, eng.test_party_pos().first + 3, eng.test_party_pos().second, 1, 2);
                    eng.test_creature(sl).hp = 100;
                    const size_t before_split = eng.test_creature_count();
                    eng.test_monster_take_damage(sl, 7, 5, 0, 0); // armour 0: nothing soaked
                    const bool split = eng.test_creature_count() == before_split + 1;
                    // FUN_1018_1915: 0x22 gives 25..35 against undead (species 84), nothing to species 16.
                    const size_t und = eng.test_add_creature(84, 0, 2, 1, 2);
                    const size_t liv = eng.test_add_creature(16, 0, 3, 1, 2);
                    bool slay_ok = true;
                    for (int k = 0; k < 10; ++k) {
                        const int b = eng.test_slay_bonus(0x22, und);
                        slay_ok = slay_ok && b >= 25 && b <= 35 && eng.test_slay_bonus(0x22, liv) == 0;
                    }
                    eng.test_truncate_creatures(n0);
                    // Punches always land on a sleeping creature (-80 to hit); species 181 has no
                    // armour or resistances.
                    const size_t tgt = eng.test_add_creature(181, 0, 0, 1, 2);
                    p0.skills[1] = 20;
                    int punched = 0;
                    for (int k = 0; k < 10; ++k) {
                        auto& ct = eng.test_creature(tgt);
                        ct.hp = 1000;
                        ct.status[11] = 5;
                        eng.test_pc_melee(0, tgt);
                        if (eng.test_creature(tgt).hp < 1000) ++punched;
                    }
                    // A poisoned blade: status 0 poisons the creature and drops (once there, once after).
                    e3::PcItem blade;
                    blade.variety = 1;
                    blade.equipped = true;
                    blade.slot_index = 0;
                    blade.raw[0] = 1;
                    blade.raw[2] = 6; // d6
                    blade.raw[8] = 0; // edged: skill 3
                    p0.items.push_back(blade);
                    p0.skills[3] = 20;
                    p0.weap_poisoned = 0;
                    p0.status[0] = 4;
                    {
                        auto& ct = eng.test_creature(tgt);
                        ct.hp = 1000;
                        ct.status[11] = 5;
                        ct.status[2] = 0;
                    }
                    eng.test_pc_melee(0, tgt);
                    const bool venom = eng.test_creature(tgt).status[2] == 4 && p0.status[0] == 2;
                    // Martyr's Shield on the creature hurts the PC by what it lost.
                    {
                        auto& ct = eng.test_creature(tgt);
                        ct.hp = 1000;
                        ct.status[11] = 5;
                        ct.status[10] = 5;
                    }
                    const int pc_before = p0.cur_health;
                    eng.test_pc_melee(0, tgt);
                    const int creature_lost = 1000 - eng.test_creature(tgt).hp;
                    const bool shared = creature_lost <= 0 || p0.cur_health < pc_before;
                    eng.test_truncate_creatures(n0);
                    for (int i = 0; i < 6; ++i) eng.test_pc_mut(i) = party[static_cast<size_t>(i)];
                    eng.test_close_all_popups();
                    check(exact && alive_at_0 && dead_below_0 && fire_none && split && slay_ok,
                          "FUN_10c0_4af4: poison damage in full, morale loss, dies only below 0, fire resistance 2, ability 0xc splits; FUN_1018_1915 slayers");
                    check(punched == 10 && venom && shared,
                          "FUN_1018_0edd: punches hit a sleeping creature, a poisoned blade poisons and wears off, Martyr's Shield shares damage");
                }
                // FUN_1018_3566 / 38ba PC missiles and FUN_10c0_5051 kill experience.
                {
                    auto party = std::array<e3::PcRecord, 6>{};
                    for (int i = 0; i < 6; ++i) party[static_cast<size_t>(i)] = eng.test_pc(i);
                    for (int i = 0; i < 6; ++i) {
                        auto& pi = eng.test_pc_mut(i);
                        pi.items.clear();
                        pi.status.fill(0);
                        pi.max_health = pi.cur_health = 30000;
                        pi.experience = 0;
                        pi.level = 1;     // FUN_10b0_20b5 keeps 150% at level 1;
                        pi.race = 0;      // 100 experience a level (no race or traits)
                        pi.traits.fill(0);
                    }
                    const size_t n0 = eng.test_creature_count();
                    const auto [px, py] = eng.test_party_pos();
                    auto item = [](int16_t variety, int slot, uint8_t word, uint8_t charges) {
                        e3::PcItem it;
                        it.variety = variety;
                        it.equipped = true;
                        it.slot_index = slot;
                        it.charges = charges;
                        it.raw[0] = static_cast<uint8_t>(variety);
                        it.raw[2] = word;
                        it.raw[7] = charges;
                        return it;
                    };
                    const bool none = eng.test_pc_fire(0, px + 2, py) == 0;
                    p0.items.push_back(item(4, 0, 0, 0)); // a bow, no arrows
                    const bool no_arrows = eng.test_pc_fire(0, px + 2, py) == 0;
                    p0.items.push_back(item(5, 1, 6, 10)); // arrows d6
                    p0.skills[7] = 20;
                    const int far_ap = eng.test_pc_fire(0, px + 13, py); // out of range: 12
                    const bool out_of_range = far_ap == 0 && p0.items.back().charges == 9;
                    const int ap = eng.test_pc_fire(0, px + 2, py);
                    const bool fired = ap == 3 && p0.items.back().charges == 8 && eng.test_last_shooter() == 0;
                    p0.items.clear();
                    p0.items.push_back(item(6, 0, 4, 3)); // a thrown weapon
                    const bool thrown = eng.test_pc_fire(0, px + 2, py) == 2;
                    // Kill experience: level 20 (species 16) gives the killer 40 + 6, the others 6,
                    // each kept at 150% by FUN_10b0_20b5 at level 1: 60 + 9 and 9.
                    const size_t k = eng.test_add_creature(16, 0, 0, 1, 2);
                    eng.test_creature(k).hp = 0;
                    eng.test_monster_take_damage(k, 0, 5, 0, 2);
                    const bool xp_ok = !eng.test_creature(k).active && eng.test_pc(0).experience == 69 &&
                                       eng.test_pc(1).experience == 9;
                    // A creature summoned for under 100 turns gives none.
                    const size_t ks = eng.test_add_creature(16, 0, 1, 1, 2);
                    eng.test_creature(ks).summoned = 5;
                    eng.test_creature(ks).hp = 0;
                    eng.test_monster_take_damage(ks, 0, 5, 0, 2);
                    const bool summon_xp = eng.test_pc(0).experience == 69;
                    // FUN_10d0_284b: (100 + race %) x (100 + trait %) / 100; a Nephilim (12) with
                    // Magically Apt (20) and Frail (-8): 112 x 112 / 100 = 125.
                    p0.race = 1;
                    p0.traits[2] = 1;
                    p0.traits[13] = 1;
                    const bool per_level = eng.test_xp_per_level(0) == 125;
                    // Reaching 125 x level levels up: + 5 skill points, health from get_ran(1, 2, 6) +
                    // the Strength table, capped at 250.
                    p0.race = 0;
                    p0.traits.fill(0);
                    p0.level = 3;
                    p0.experience = 290;
                    p0.skill_pts = 0;
                    p0.max_health = p0.cur_health = 249;
                    p0.skills[0] = 10;
                    eng.test_award_pc_xp(0, 10); // level 3 keeps 120%: + 12, 302 >= 100 x 3
                    const bool levelled = p0.level == 4 && p0.experience == 302 && p0.skill_pts == 5 &&
                                          p0.max_health == 250 && p0.cur_health == 250;
                    p0.level = 50;
                    const int xp50 = p0.experience;
                    eng.test_award_pc_xp(0, 10);
                    const bool capped = p0.experience == xp50;
                    eng.test_truncate_creatures(n0);
                    for (int i = 0; i < 6; ++i) eng.test_pc_mut(i) = party[static_cast<size_t>(i)];
                    eng.test_close_all_popups();
                    check(none && no_arrows && out_of_range && fired && thrown,
                          "FUN_1018_38ba: no missile / no arrows refuse, out of range still uses an arrow, a bow shot costs 3 and is remembered, a throw 2");
                    check(xp_ok && summon_xp,
                          "FUN_10c0_5051: the killer gets level x 2 and everyone max(1, level x 2 / 6); short summons give nothing");
                    check(per_level && levelled && capped,
                          "FUN_10b0_20b5 / FUN_10d0_284b: experience scaled by level, per-level need from race and traits, level-up gains, nothing at 50");
                }
                // FUN_1090_2e2b: the step rules.
                {
                    eng.test_clear_fields();
                    const size_t n0 = eng.test_creature_count();
                    const auto [px, py] = eng.test_party_pos();
                    // A square 2 from the party with a free square beside it, away from the party.
                    int sx = -1, sy = -1, dx = 0;
                    for (int ox = -3; ox <= 3 && sx < 0; ++ox) {
                        for (int oy = -3; oy <= 3 && sx < 0; ++oy) {
                            if (std::abs(ox) < 2 && std::abs(oy) < 2) continue;
                            for (int d : {1, -1}) {
                                const size_t ci = eng.test_add_creature(13, px + ox, py + oy, 1, 2);
                                const bool ok = eng.test_monster_can_enter(ci, px + ox, py + oy) &&
                                                eng.test_monster_can_enter(ci, px + ox + d, py + oy);
                                eng.test_truncate_creatures(n0);
                                if (ok) { sx = px + ox; sy = py + oy; dx = d; break; }
                            }
                        }
                    }
                    bool rules_ok = sx >= 0;
                    if (rules_ok) {
                        const int tx = sx + dx;
                        // Species 13 (level 4): willingness get_ran(1, 1, 2) + health / 20.
                        const size_t weak = eng.test_add_creature(13, sx, sy, 1, 2);
                        eng.test_creature(weak).hp = 0;
                        const bool open_ok = eng.test_monster_step_rules(weak, tx, sy);
                        eng.test_add_field(tx, sy, 0, 0, 10, 2); // fire wall
                        const bool fire_blocks = !eng.test_monster_step_rules(weak, tx, sy);
                        eng.test_creature(weak).hp = 200; // + 10: willing
                        const bool fire_braved = eng.test_monster_step_rules(weak, tx, sy);
                        eng.test_clear_fields();
                        // Antimagic keeps a caster out (species 27, a mage).
                        const size_t mage = eng.test_add_creature(27, sx, sy, 1, 2);
                        eng.test_creature(mage).hp = 200;
                        eng.test_add_field(tx, sy, 0, 3, 12, 6);
                        const bool antimagic = !eng.test_monster_step_rules(mage, tx, sy) && eng.test_monster_step_rules(weak, tx, sy);
                        eng.test_clear_fields();
                        // An unlocked door: a hostile creature opens it (+ 4) and waits; a docile one doesn't.
                        const uint8_t floor = eng.test_tile(tx, sy);
                        eng.test_set_tile(tx, sy, 103);
                        eng.test_creature(weak).attitude = 0;
                        const bool docile_door = !eng.test_monster_step_rules(weak, tx, sy) && eng.test_tile(tx, sy) == 103;
                        eng.test_creature(weak).attitude = 1;
                        const bool opened = !eng.test_monster_step_rules(weak, tx, sy) && eng.test_tile(tx, sy) == 107;
                        // A one-way square (0xf8) won't let it step to smaller x.
                        eng.test_set_tile(tx, sy, floor);
                        const uint8_t here = eng.test_tile(sx, sy);
                        eng.test_set_tile(sx, sy, 0xf8);
                        const bool one_way = eng.test_monster_step_rules(weak, sx + 1, sy) && !eng.test_monster_step_rules(weak, sx - 1, sy);
                        eng.test_set_tile(sx, sy, here);
                        rules_ok = open_ok && fire_blocks && fire_braved && antimagic && docile_door && opened && one_way;
                    }
                    eng.test_truncate_creatures(n0);
                    eng.test_clear_fields();
                    check(rules_ok, "FUN_1090_2e2b: fire walls weighed against willingness, antimagic stops casters, doors opened by the hostile, one-way squares");
                }
                // FUN_1010_5889 PC status ticks in town and FUN_1018_a7f9.
                {
                    auto party = std::array<e3::PcRecord, 6>{};
                    for (int i = 0; i < 6; ++i) party[static_cast<size_t>(i)] = eng.test_pc(i);
                    for (int i = 0; i < 6; ++i) {
                        auto& pi = eng.test_pc_mut(i);
                        pi.items.clear();
                        pi.status.fill(0);
                        pi.traits.fill(0);
                        pi.skills[18] = 0;
                        pi.max_health = pi.cur_health = 1000;
                    }
                    const uint32_t age0 = eng.test_age();
                    // Poison every 20th turn in town: get_ran(3, 1, 6) kind 2, and no floor at 1.
                    p0.status[2] = 3;
                    eng.test_set_age(20);
                    eng.test_tick_statuses();
                    const int lost = 1000 - p0.cur_health;
                    const bool poison_ok = lost >= 3 && lost <= 18 && p0.status[2] >= 2 && p0.status[2] <= 3;
                    p0.cur_health = 1;
                    p0.status[2] = 8;
                    eng.test_tick_statuses();
                    const bool no_floor = p0.cur_health == 0;
                    // Not on other turns.
                    p0.cur_health = 1000;
                    p0.status[2] = 3;
                    eng.test_set_age(21);
                    eng.test_tick_statuses();
                    const bool off_turn = p0.cur_health == 1000 && p0.status[2] == 3;
                    p0.status[2] = 0;
                    // Acid every turn: get_ran(2, 1, 6) magic, acid - 1.
                    p0.status[13] = 2;
                    eng.test_tick_statuses();
                    const int alost = 1000 - p0.cur_health;
                    const bool acid_ok = alost >= 2 && alost <= 12 && p0.status[13] == 1;
                    p0.status[13] = 0;
                    p0.cur_health = 1000;
                    // Sleep steps toward 0 every turn.
                    p0.status[11] = 3;
                    eng.test_tick_statuses();
                    const bool sleep_ok = p0.status[11] == 2;
                    p0.status[11] = 0;
                    // A missile at an empty square hits the party standing there.
                    int before = 0;
                    for (int i = 0; i < 6; ++i) before += eng.test_pc(i).cur_health;
                    eng.test_square_damage(eng.test_party_pos().first, eng.test_party_pos().second, 20, 0, 0);
                    int after = 0;
                    for (int i = 0; i < 6; ++i) after += eng.test_pc(i).cur_health;
                    const bool square_ok = after < before;
                    eng.test_set_age(age0);
                    for (int i = 0; i < 6; ++i) eng.test_pc_mut(i) = party[static_cast<size_t>(i)];
                    eng.test_close_all_popups();
                    check(poison_ok && no_floor && off_turn && acid_ok && sleep_ok && square_ok,
                          "FUN_1010_5889 / FUN_1018_aa1e / ad72: town poison every 20th turn with no floor, acid every turn, sleep wears off; FUN_1018_a7f9 hits the party");
                }
                // FUN_10b0_3a72 mage spells that act at once (phase 1).
                {
                    auto party = std::array<e3::PcRecord, 6>{};
                    for (int i = 0; i < 6; ++i) party[static_cast<size_t>(i)] = eng.test_pc(i);
                    const size_t n0 = eng.test_creature_count();
                    const auto& tb = eng.test_tables();
                    const bool costs = tb.pc_mage_cost[0] == 1 && tb.pc_mage_cost[6] == 50 && tb.pc_mage_cost[50] == 12 &&
                                       tb.pc_mage_cost[58] == 14 && tb.pc_summon_beast[0] == 78 && tb.pc_summon_beast[4] == 143;
                    p0.status.fill(0);
                    p0.cur_sp = p0.max_sp = 200;
                    p0.level = 10;
                    const int light0 = eng.test_light_level();
                    const bool light = eng.test_exe_mage_spell(0, 0) && eng.test_light_level() == light0 + 50 && p0.cur_sp == 199;
                    e3::PcItem it;
                    it.variety = 3;
                    it.identified = false;
                    p0.items.clear();
                    p0.items.push_back(it);
                    eng.test_exe_mage_spell(0, 6);
                    const bool ident = p0.items[0].identified && p0.items[0].raw[15] == 1 && p0.cur_sp == 149;
                    const int st0 = eng.test_stealth();
                    eng.test_exe_mage_spell(0, 38); // + max(6, level 10 x 2)
                    const bool stealth = eng.test_stealth() == std::min(255, st0 + 20);
                    eng.test_exe_mage_spell(0, 29);
                    const bool resist = p0.status[5] >= 4 - 3 && p0.status[5] <= 6 + 5;
                    const int sp_before_map = p0.cur_sp;
                    eng.test_exe_mage_spell(0, 33); // no sapphire
                    const bool no_map = p0.cur_sp == sp_before_map;
                    const size_t c0 = eng.test_creature_count();
                    eng.test_exe_mage_spell(0, 16);
                    bool beast = false;
                    if (eng.test_creature_count() == c0 + 1) {
                        const auto& b = eng.test_creature(c0);
                        beast = std::find(tb.pc_summon_beast.begin(), tb.pc_summon_beast.end(), b.species) != tb.pc_summon_beast.end() &&
                                b.attitude == 2 && b.summoned >= 1 && b.summoned < 100;
                    }
                    const bool not_phase1 = !eng.test_exe_mage_spell(0, 1); // Spark: still the engine's
                    eng.test_truncate_creatures(n0);
                    for (int i = 0; i < 6; ++i) eng.test_pc_mut(i) = party[static_cast<size_t>(i)];
                    eng.test_close_all_popups();
                    check(costs && light && ident && stealth && resist && no_map && beast && not_phase1,
                          "FUN_10b0_3a72: Data48 0x256e costs, Light, Identify, Stealth, Resist Magic, Magic Map needs a sapphire, Summon Beast");
                }
                // FUN_10b0_4937 priest spells that act at once (phase 2).
                {
                    auto party = std::array<e3::PcRecord, 6>{};
                    for (int i = 0; i < 6; ++i) party[static_cast<size_t>(i)] = eng.test_pc(i);
                    for (int i = 0; i < 6; ++i) {
                        auto& pi = eng.test_pc_mut(i);
                        pi.status.fill(0);
                        pi.main_status = 1;
                        pi.max_health = pi.cur_health = 100;
                    }
                    const auto& tb = eng.test_tables();
                    const bool costs = tb.pc_priest_cost[1] == 1 && tb.pc_priest_cost[8] == 50 && tb.pc_priest_cost[40] == 25;
                    p0.cur_sp = p0.max_sp = 300;
                    // Minor Heal on the most hurt PC: get_ran(2, 1, 4).
                    auto& p2 = eng.test_pc_mut(2);
                    p2.cur_health = 50;
                    eng.test_exe_priest_spell(0, 1);
                    const bool heal = p2.cur_health >= 52 && p2.cur_health <= 58 && p0.cur_sp == 299;
                    // Cure Poison on the most poisoned: get_ran(1, 0, 2) + 3 + int / 2.
                    p2.status[2] = 8;
                    eng.test_exe_priest_spell(0, 11);
                    const bool cure = p2.status[2] < 8 && p2.status[2] >= 0;
                    // Awaken / Cleanse.
                    p2.status[11] = 4;
                    eng.test_exe_priest_spell(0, 19);
                    p2.status[6] = 3; p2.status[7] = 3;
                    eng.test_exe_priest_spell(0, 36);
                    const bool awake = p2.status[11] == 0 && p2.status[6] == 0 && p2.status[7] == 0;
                    // Light Heal All: everyone healed the same.
                    for (int i = 0; i < 6; ++i) eng.test_pc_mut(i).cur_health = 10;
                    eng.test_exe_priest_spell(0, 21);
                    const int h = eng.test_pc(1).cur_health;
                    bool all_same = h > 10;
                    for (int i = 0; i < 6; ++i) all_same = all_same && eng.test_pc(i).cur_health == h;
                    // Raise Dead needs a resurrection balm.
                    p2.main_status = 2;
                    p0.items.clear();
                    const int sp0 = p0.cur_sp;
                    eng.test_exe_priest_spell(0, 40);
                    const bool needs_balm = p2.main_status == 2 && p0.cur_sp < sp0;
                    e3::PcItem balm;
                    balm.variety = 7;
                    balm.ability = 0xd;
                    p0.items.push_back(balm);
                    p0.level = 2; // dust 1 in level / 2 = 1: always
                    eng.test_exe_priest_spell(0, 40);
                    const bool dust = p2.main_status == 3 && p0.items.empty();
                    p0.items.push_back(balm);
                    eng.test_exe_priest_spell(0, 56); // Resurrect: dust back at 1 health
                    const bool resurrected = p2.main_status == 1 && p2.cur_health == 1;
                    // Manna adds food; combat spells aren't phase 2.
                    const uint32_t food0 = eng.test_food();
                    eng.test_exe_priest_spell(0, 25);
                    const bool manna = eng.test_food() >= food0;
                    const bool not_phase2 = !eng.test_exe_priest_spell(0, 3);
                    for (int i = 0; i < 6; ++i) eng.test_pc_mut(i) = party[static_cast<size_t>(i)];
                    eng.test_close_all_popups();
                    check(costs && heal && cure && awake && all_same && needs_balm && dust && resurrected && manna && not_phase2,
                          "FUN_10b0_4937: Data48 0x25ea costs, Minor Heal / Cure Poison on the neediest, Awaken, Cleanse, Light Heal All, Raise Dead's balm and dust, Resurrect, Manna");
                }
                // FUN_1018_b234 combat mage spells with no target (phase 3a-i).
                {
                    auto party = std::array<e3::PcRecord, 6>{};
                    for (int i = 0; i < 6; ++i) party[static_cast<size_t>(i)] = eng.test_pc(i);
                    eng.test_clear_fields();
                    const size_t n0 = eng.test_creature_count();
                    for (int i = 0; i < 6; ++i) {
                        auto& pi = eng.test_pc_mut(i);
                        pi.status.fill(0);
                        pi.items.clear();
                        pi.main_status = 1;
                        pi.max_health = pi.cur_health = 1000;
                    }
                    p0.cur_sp = p0.max_sp = 300;
                    p0.level = 10;
                    eng.test_set_combat(true);
                    eng.test_exe_mage_combat_spell(0, 2); // Minor Haste: + 2
                    const bool minor = p0.status[3] == 2;
                    eng.test_exe_mage_combat_spell(0, 3); // Strength: bless + 3
                    const bool strength = p0.status[1] == 3;
                    e3::PcItem blade;
                    blade.variety = 1;
                    blade.equipped = true;
                    blade.slot_index = 4;
                    p0.items.push_back(blade);
                    eng.test_exe_mage_combat_spell(0, 14); // Envenom: the blade, status 0 >= 3
                    const bool venom = p0.weap_poisoned == 4 && p0.status[0] >= 1;
                    eng.test_exe_mage_combat_spell(0, 39); // Major Haste: everyone
                    bool all_haste = true;
                    for (int i = 1; i < 6; ++i) all_haste = all_haste && eng.test_pc(i).status[3] > 0;
                    // Slow Group on a hostile 3 away in sight; Shockwave hurts it.
                    const auto [px, py] = eng.test_party_pos();
                    size_t foe = n0;
                    bool placed = false;
                    for (int dx = -4; dx <= 4 && !placed; ++dx) {
                        for (int dy = -4; dy <= 4 && !placed; ++dy) {
                            if (std::abs(dx) < 2 && std::abs(dy) < 2) continue;
                            foe = eng.test_add_creature(16, px + dx, py + dy, 1, 2);
                            if (eng.test_monster_can_enter(foe, px + dx, py + dy) &&
                                eng.test_monster_sees(foe, px, py)) { placed = true; break; }
                            eng.test_truncate_creatures(n0);
                        }
                    }
                    bool slowed = true, shaken = true;
                    if (placed) {
                        eng.test_creature(foe).hp = 500;
                        eng.test_exe_mage_combat_spell(0, 32);
                        slowed = eng.test_creature(foe).status[3] < 0;
                        eng.test_exe_mage_combat_spell(0, 54);
                        shaken = eng.test_creature(foe).hp < 500 || !eng.test_creature(foe).active;
                    }
                    const bool not_typed = !eng.test_exe_mage_combat_spell(0, 1); // Spark is a targeted spell
                    eng.test_set_combat(false);
                    eng.test_truncate_creatures(n0);
                    for (int i = 0; i < 6; ++i) eng.test_pc_mut(i) = party[static_cast<size_t>(i)];
                    eng.test_close_all_popups();
                    check(minor && strength && venom && all_haste && placed && slowed && shaken && not_typed,
                          "FUN_1018_b234: Minor Haste, Strength, Envenom (FUN_10b0_30f4), Major Haste, Slow Group on visible foes, Shockwave");
                }
                // The priest twin of FUN_1018_b234: the type-1 priest combat spells.
                {
                    auto party = std::array<e3::PcRecord, 6>{};
                    for (int i = 0; i < 6; ++i) party[static_cast<size_t>(i)] = eng.test_pc(i);
                    eng.test_clear_fields();
                    const size_t n0 = eng.test_creature_count();
                    for (int i = 0; i < 6; ++i) {
                        auto& pi = eng.test_pc_mut(i);
                        pi.status.fill(0);
                        pi.items.clear();
                        pi.main_status = 1;
                        pi.max_health = 1000;
                        pi.cur_health = 100;
                    }
                    p0.cur_sp = p0.max_sp = 300;
                    p0.level = 12;
                    eng.test_set_combat(true);
                    eng.test_exe_priest_combat_spell(0, 0); // Minor Bless: + 2
                    const bool minor = p0.status[1] == 2;
                    eng.test_exe_priest_combat_spell(0, 38); // Bless Party: level / 3 each
                    bool party_bless = p0.status[1] == 6;
                    for (int i = 1; i < 6; ++i) party_bless = party_bless && eng.test_pc(i).status[1] == 4;
                    p0.status[7] = 3;
                    eng.test_exe_priest_combat_spell(0, 58); // Avatar
                    const bool avatar = p0.cur_health == 300 && p0.status[3] == 8 && p0.status[4] == 3 && p0.status[7] == 0;
                    const auto [px, py] = eng.test_party_pos();
                    size_t foe = n0;
                    bool placed = false;
                    for (int dx = -3; dx <= 3 && !placed; ++dx) {
                        for (int dy = -3; dy <= 3 && !placed; ++dy) {
                            if (std::abs(dx) < 2 && std::abs(dy) < 2) continue;
                            foe = eng.test_add_creature(181, px + dx, py + dy, 1, 2);
                            if (eng.test_monster_can_enter(foe, px + dx, py + dy)) { placed = true; break; }
                            eng.test_truncate_creatures(n0);
                        }
                    }
                    bool cursed = false, diseased = false;
                    if (placed) {
                        eng.test_exe_priest_combat_spell(0, 31); // Curse All
                        cursed = eng.test_creature(foe).status[1] < 0;
                        eng.test_exe_priest_combat_spell(0, 53); // Pestilence
                        diseased = eng.test_creature(foe).status[7] > 0;
                    }
                    eng.test_clear_fields();
                    eng.test_exe_priest_combat_spell(0, 52); // Protective Circle: antimagic at the centre
                    bool circle = false;
                    for (const auto& f : eng.test_fields()) circle = circle || (f.kind == 6 && f.x == px && f.y == py);
                    const bool not_typed = !eng.test_exe_priest_combat_spell(0, 14); // Wound is a targeted spell
                    eng.test_clear_fields();
                    eng.test_set_combat(false);
                    eng.test_truncate_creatures(n0);
                    for (int i = 0; i < 6; ++i) eng.test_pc_mut(i) = party[static_cast<size_t>(i)];
                    eng.test_close_all_popups();
                    check(minor && party_bless && avatar && placed && cursed && diseased && circle && not_typed,
                          "Priest combat cast: Minor Bless, Bless Party, Avatar, Curse All, Pestilence, Protective Circle");
                }
                // One-PC spells ask which PC (Data31 0xf8 / 0x174, DS 0x3de4).
                {
                    auto party = std::array<e3::PcRecord, 6>{};
                    for (int i = 0; i < 6; ++i) party[static_cast<size_t>(i)] = eng.test_pc(i);
                    eng.test_set_combat(false);
                    for (int i = 0; i < 6; ++i) {
                        auto& pi = eng.test_pc_mut(i);
                        pi.status.fill(0);
                        pi.main_status = 1;
                        pi.max_health = 100;
                        pi.cur_health = 100;
                    }
                    p0.skills[10] = 20;
                    p0.cur_sp = p0.max_sp = 200;
                    eng.test_pc_mut(1).cur_health = 10;  // the most hurt: the old stand-in's pick
                    eng.test_pc_mut(2).cur_health = 50;
                    eng.test_pc_mut(3).main_status = 2;  // dead
                    const bool table = eng.test_exe_spell_target_type(2) == 1 && eng.test_exe_spell_target_type(57) == 1 &&
                                       eng.test_exe_spell_target_type(1) == 0 && eng.test_exe_spell_target_type(101) == 1 &&
                                       eng.test_exe_spell_target_type(140) == 2 && eng.test_exe_spell_target_type(156) == 2;
                    eng.test_cast_spell(true, 1); // Minor Heal
                    const bool asked = eng.test_pc_pick_active();
                    eng.test_pc_pick_choose(3);   // dead: not offered
                    const bool refused = eng.test_pc_pick_active();
                    eng.test_pc_pick_choose(2);
                    const bool healed = !eng.test_pc_pick_active() && eng.test_pc(2).cur_health > 50 && eng.test_pc(1).cur_health == 10;
                    eng.test_cast_spell(true, 1);
                    const bool asks_again = eng.test_pc_pick_active();
                    eng.test_pc_pick_choose(1);
                    const bool second = eng.test_pc(1).cur_health > 10;
                    for (int i = 0; i < 6; ++i) eng.test_pc_mut(i) = party[static_cast<size_t>(i)];
                    eng.test_close_all_popups();
                    check(table && asked && refused && healed && asks_again && second,
                          "One-PC spells: the spell dialog's PC choice (Data31 0xf8 / 0x174, DS 0x3de4)");
                }
                // FUN_10b0_6032 spells cast at a square (phase 3b).
                {
                    auto party = std::array<e3::PcRecord, 6>{};
                    for (int i = 0; i < 6; ++i) party[static_cast<size_t>(i)] = eng.test_pc(i);
                    eng.test_clear_fields();
                    eng.test_set_combat(false);
                    p0.cur_sp = p0.max_sp = 300;
                    p0.level = 19;
                    const auto [px, py] = eng.test_party_pos();
                    // a free floor square next to the party, in sight
                    int fx = -1, fy = -1;
                    for (int dx = -1; dx <= 1 && fx < 0; ++dx)
                        for (int dy = -1; dy <= 1 && fx < 0; ++dy)
                            if ((dx || dy) && eng.test_terrain_blocked(eng.test_tile(px + dx, py + dy)) == 0) { fx = px + dx; fy = py + dy; }
                    bool barrier = false, broken = true, quick = false, anti = false, dispel = false, outside = false, nothing = false;
                    if (fx >= 0) {
                        const uint8_t floor = eng.test_tile(fx, fy);
                        eng.test_exe_square_spell(0, 42, fx, fy); // Fire Barrier
                        barrier = eng.test_object_at(fx, fy, e3::Engine::kFireBarrier);
                        bool gone = false;
                        for (int k = 0; k < 20 && !gone; ++k) { // Dispel Barrier: a roll each try
                            eng.test_exe_square_spell(0, 41, fx, fy);
                            gone = !eng.test_object_at(fx, fy, e3::Engine::kFireBarrier);
                        }
                        broken = gone;
                        eng.test_exe_square_spell(0, 60, fx, fy); // Quickfire
                        for (const auto& f : eng.test_fields()) quick = quick || (f.x == fx && f.y == fy && f.kind == 7);
                        eng.test_clear_fields();
                        eng.test_exe_square_spell(0, 51, fx, fy); // Antimagic Cloud
                        for (const auto& f : eng.test_fields()) anti = anti || (f.x == fx && f.y == fy && f.kind == 6);
                        eng.test_clear_fields();
                        eng.test_add_field(fx, fy, 0, 1, 10, 3); // a force wall
                        eng.test_exe_square_spell(0, 18, fx, fy); // Dispel Fields takes it
                        dispel = true;
                        for (const auto& f : eng.test_fields()) dispel = dispel && !(f.x == fx && f.y == fy && f.kind == 3);
                        // Unlock on a locked door (0x68), then back.
                        eng.test_set_tile(fx, fy, 0x68);
                        bool opened = false;
                        for (int k = 0; k < 20 && !opened; ++k) {
                            eng.test_exe_square_spell(0, 20, fx, fy);
                            opened = eng.test_tile(fx, fy) == 0x67;
                        }
                        eng.test_set_tile(fx, fy, floor);
                        nothing = opened;
                        const int sp0 = p0.cur_sp;
                        eng.test_exe_square_spell(0, 42, -5, -5); // off the town: nothing paid
                        outside = p0.cur_sp == sp0;
                    }
                    eng.test_clear_fields();
                    for (int i = 0; i < 6; ++i) eng.test_pc_mut(i) = party[static_cast<size_t>(i)];
                    eng.test_close_all_popups();
                    check(fx >= 0 && barrier && broken && quick && anti && dispel && nothing && outside,
                          "FUN_10b0_6032: Fire Barrier, Dispel Barrier, Quickfire, Antimagic Cloud, Dispel Fields, Unlock, outside town");
                }
                // Crates, barrels and barriers (DS 1160 - 0x19e4, engine_objects.cpp).
                {
                    using E = e3::Engine;
                    auto party = std::array<e3::PcRecord, 6>{};
                    for (int i = 0; i < 6; ++i) party[static_cast<size_t>(i)] = eng.test_pc(i);
                    const int back_town = eng.test_town();
                    const auto back = eng.test_party_pos();
                    eng.test_set_combat(false);

                    // Every crate and barrel of town 0's header stands on its square.
                    eng.test_forget_town(0);
                    eng.test_enter_town(0, -1, -1);
                    int crates = 0, barrels = 0, want = 0, webs = 0;
                    for (const auto& f : world.town(0)->preset_fields) want += f.kind == 4 || f.kind == 5;
                    for (int x = 0; x < 64; ++x)
                        for (int y = 0; y < 64; ++y) {
                            crates += eng.test_object_at(x, y, E::kCrate);
                            barrels += eng.test_object_at(x, y, E::kBarrel);
                        }
                    for (const auto& f : eng.test_fields()) webs += f.kind == 1;
                    check(want == 33 && crates == 20 && barrels == 13 && webs == 5,
                          "TOWN.DAT header + 0x352: town 0's 20 crates, 13 barrels and 5 webs");

                    // A bare 11 x 11 floor to work on.
                    eng.test_enter_town(24, 30, 30);
                    auto clear = [&]() {
                        eng.test_truncate_creatures(0);
                        eng.test_clear_objects();
                        eng.test_clear_fields();
                        eng.test_town_items().clear();
                        for (int x = 25; x <= 35; ++x) for (int y = 25; y <= 35; ++y) eng.test_set_tile(x, y, 2);
                        for (int i = 0; i < 6; ++i) { auto& p = eng.test_pc_mut(i); p = party[static_cast<size_t>(i)]; p.main_status = 1; p.cur_health = p.max_health = 500; }
                    };
                    clear();
                    const int plain = eng.test_square_obscurity(32, 30);
                    eng.test_set_object(32, 30, E::kCrate);
                    const int crate_obs = eng.test_square_obscurity(32, 30);
                    eng.test_clear_objects();
                    eng.test_add_field(32, 30, 0, 5, -1, 1);
                    const int web_obs = eng.test_square_obscurity(32, 30);
                    eng.test_clear_fields();
                    eng.test_set_object(32, 30, E::kForceBarrier);
                    check(plain == 0 && crate_obs == 1 && web_obs == 2 && eng.test_square_obscurity(32, 30) == 5,
                          "FUN_1080_0917: a crate hides 1, a web 2, a barrier 5");

                    // Walking: pushed with what it holds; stuck, it trades places; water takes it.
                    clear();
                    eng.test_set_object(31, 30, E::kCrate);
                    e3::PcItem loot;
                    loot.variety = 1; loot.x = 31; loot.y = 30; loot.contained = true;
                    eng.test_town_items().push_back(loot);
                    eng.test_step_party(1, 0);
                    const bool pushed = eng.test_party_pos() == std::make_pair(31, 30) && !eng.test_object_at(31, 30, E::kCrate) &&
                                        eng.test_object_at(32, 30, E::kCrate) && eng.test_town_items()[0].x == 32 &&
                                        eng.test_log_contains("You push the crate.");
                    eng.test_set_object(33, 30, E::kBarrel); // something behind it
                    eng.test_step_party(1, 0);
                    const bool swapped = eng.test_party_pos() == std::make_pair(32, 30) && eng.test_object_at(31, 30, E::kCrate) &&
                                         !eng.test_object_at(32, 30, E::kCrate) && eng.test_town_items()[0].x == 31;
                    eng.test_set_tile(34, 30, 0x4b);
                    eng.test_step_party(1, 0); // the barrel goes under
                    const bool sunk = eng.test_party_pos() == std::make_pair(33, 30) && !eng.test_object_at(33, 30, E::kBarrel) &&
                                      !eng.test_object_at(34, 30, E::kBarrel);
                    check(pushed && swapped && sunk, "FUN_1080_1986: a crate is pushed, trades places when stuck, and sinks in lava");

                    // Barriers and the party.
                    clear();
                    eng.test_enter_town(24, 30, 30);
                    clear();
                    eng.test_set_object(31, 30, E::kForceBarrier);
                    eng.test_step_party(1, 0);
                    const bool stopped = eng.test_party_pos() == std::make_pair(30, 30);
                    eng.test_set_object(29, 30, E::kFireBarrier);
                    eng.test_step_party(-1, 0);
                    bool burnt = eng.test_party_pos() == std::make_pair(29, 30);
                    for (int i = 0; i < 6; ++i) burnt = burnt && eng.test_pc(i).cur_health < 500;
                    eng.test_set_combat(false);
                    p0.cur_sp = p0.max_sp = 300;
                    eng.test_exe_square_spell(0, 18, 30, 30); // Dispel Fields next to it
                    eng.test_exe_square_spell(0, 18, 31, 30);
                    const bool stays = eng.test_object_at(31, 30, E::kForceBarrier);
                    eng.test_set_object(28, 29, E::kCrate);
                    eng.test_exe_square_spell(0, 59, 28, 29); // no barrier on a crate
                    const bool refused = !eng.test_object_at(28, 29, E::kForceBarrier) && eng.test_object_at(28, 29, E::kCrate);
                    eng.test_exe_square_spell(0, 60, 28, 29); // quickfire burns it up
                    const bool eaten = !eng.test_object_at(28, 29, E::kCrate);
                    check(stopped && burnt && stays && refused && eaten,
                          "Barriers: force stops the party, fire burns it, Dispel Fields leaves them, none on a crate");

                    // Other fields and quickfire; a creature that stays put keeps burning.
                    clear();
                    eng.test_add_field(28, 28, 0, 7, -1, 7);
                    eng.test_add_field(28, 28, 0, 0, 10, 2); // refused on quickfire
                    eng.test_add_field(29, 28, 0, 5, -1, 1);
                    eng.test_add_field(29, 28, 0, 1, 10, 3); // a force wall takes the web
                    int on_quick = 0, webs_left = 0;
                    for (const auto& f : eng.test_fields()) {
                        on_quick += f.x == 28 && f.y == 28;
                        webs_left += f.kind == 1;
                    }
                    eng.test_clear_fields();
                    const size_t burning = eng.test_add_creature(181, 33, 33, 1, 2);
                    eng.test_creature(burning).hp = eng.test_creature(burning).max_hp = 5000;
                    eng.test_set_object(33, 33, E::kFireBarrier);
                    eng.test_tick_fields();
                    const int hp1 = eng.test_creature(burning).hp;
                    eng.test_tick_fields();
                    check(on_quick == 1 && webs_left == 0 && hp1 < 5000 && eng.test_creature(burning).hp < hp1,
                          "Field makers refuse quickfire, force walls take webs, a fire barrier burns every turn (FUN_1018_c979)");

                    // Webs: everyone, once.
                    clear();
                    eng.test_enter_town(24, 30, 30);
                    clear();
                    for (int i = 0; i < 6; ++i) eng.test_pc_mut(i).status[6] = 0;
                    eng.test_add_field(31, 30, 0, 5, -1, 1);
                    eng.test_step_party(1, 0);
                    bool webbed = eng.test_log_contains("Webs!");
                    for (int i = 0; i < 6; ++i) webbed = webbed && eng.test_pc(i).status[6] > 0;
                    for (const auto& f : eng.test_fields()) webbed = webbed && f.kind != 1;
                    check(webbed, "FUN_10c0:1285: a web catches the whole party and is gone");

                    // Creatures: a strong caster breaks barriers, but force only in towns 20 and up.
                    uint8_t mage = 0, brute = 0;
                    const auto& T = eng.test_tables();
                    for (int sp = 1; sp < 200; ++sp) {
                        if (T.monster_width(static_cast<uint8_t>(sp)) != 1 || T.monster_height(static_cast<uint8_t>(sp)) != 1) continue;
                        if (!mage && T.monst_mu[static_cast<size_t>(sp)] * 10 + T.monst_cl[static_cast<size_t>(sp)] * 4 > 60) mage = static_cast<uint8_t>(sp);
                        if (!brute && T.monst_mu[static_cast<size_t>(sp)] == 0 && T.monst_cl[static_cast<size_t>(sp)] == 0 && T.monst_health[static_cast<size_t>(sp)] > 30) brute = static_cast<uint8_t>(sp);
                    }
                    auto tries = [&](int town, uint8_t sp, uint8_t att, uint8_t bit) {
                        eng.test_enter_town(town, 26, 26);
                        clear();
                        const size_t i = eng.test_add_creature(sp, 32, 32, att, 2);
                        eng.test_set_object(33, 32, bit);
                        for (int k = 0; k < 60 && eng.test_object_at(33, 32, bit) && eng.test_creature(i).x == 32; ++k) eng.test_monster_step(i, 1, 0);
                        return std::make_pair(eng.test_object_at(33, 32, bit), static_cast<int>(eng.test_creature(i).x));
                    };
                    const auto fire = tries(24, mage, 1, E::kFireBarrier), force = tries(24, mage, 1, E::kForceBarrier);
                    const auto low = tries(9, mage, 1, E::kForceBarrier), dull = tries(24, brute, 1, E::kForceBarrier);
                    check(mage && brute && (!fire.first || fire.second == 33) && !force.first && force.second == 33 && low.first && low.second == 32 &&
                              dull.first && dull.second == 32,
                          "FUN_1090_2e2b: hostile casters break barriers, force only from town 20 on");
                    const auto shove = tries(24, brute, 1, E::kCrate), meek = tries(24, brute, 0, E::kCrate);
                    check(!shove.first && shove.second == 33 && meek.first && meek.second == 32,
                          "FUN_1090_2e2b: hostile creatures push crates, docile ones stop");

                    // The grid outlives leaving (barriers, webs) and saving (all of it).
                    eng.test_enter_town(24, 30, 30);
                    clear();
                    eng.test_set_object(32, 32, E::kForceBarrier);
                    eng.test_set_object(33, 33, E::kBarrel);
                    eng.test_add_field(34, 34, 0, 5, -1, 1);
                    const auto sav = std::filesystem::temp_directory_path() / "exile3_objects_test.sav";
                    std::string err2;
                    e3::SaveGame back_sg;
                    bool saved = eng.save_current_game(sav, err2) && world.load_save(sav, back_sg, err2);
                    if (saved) saved = (back_sg.town_misc[32 * 64 + 32] & 0xfc) == 0x40 && (back_sg.town_misc[33 * 64 + 33] & 0xfc) == 0x10 &&
                                       (back_sg.town_misc[34 * 64 + 34] & 0xfc) == 0x04;
                    std::filesystem::remove(sav);
                    eng.test_remember_town();
                    eng.test_enter_town(24, 30, 30);
                    bool web_back = false;
                    for (const auto& f : eng.test_fields()) web_back = web_back || (f.x == 34 && f.y == 34 && f.kind == 1);
                    int again = 0, preset = 0;
                    for (const auto& f : world.town(24)->preset_fields) if (f.kind == 4) { ++preset; again += eng.test_object_at(f.x, f.y, E::kCrate); }
                    check(saved && web_back && eng.test_object_at(32, 32, E::kForceBarrier) && !eng.test_object_at(33, 33, E::kBarrel) &&
                              preset == 11 && again == preset,
                          "The object grid is saved; a remembered town keeps barriers and webs, crates and barrels start over");
                    eng.test_forget_town(24);
                    eng.test_enter_town(back_town, back.first, back.second);
                    for (int i = 0; i < 6; ++i) eng.test_pc_mut(i) = party[static_cast<size_t>(i)];
                    eng.test_close_all_popups();
                }
                // FUN_1018_1f82 combat spells cast at targets (phase 3a-ii).
                {
                    auto party = std::array<e3::PcRecord, 6>{};
                    for (int i = 0; i < 6; ++i) party[static_cast<size_t>(i)] = eng.test_pc(i);
                    eng.test_clear_fields();
                    const size_t n0 = eng.test_creature_count();
                    for (int i = 0; i < 6; ++i) {
                        auto& pi = eng.test_pc_mut(i);
                        pi.status.fill(0);
                        pi.items.clear();
                        pi.main_status = 1;
                        pi.max_health = pi.cur_health = 1000;
                    }
                    p0.cur_sp = p0.max_sp = 500;
                    p0.level = 10;
                    eng.test_set_combat(true);
                    const bool types = eng.test_exe_spell_type(1) == 2 && eng.test_exe_spell_type(27) == 3 &&
                                       eng.test_exe_spell_type(114) == 2 && eng.test_exe_spell_type(129) == 3 &&
                                       eng.test_exe_spell_type(2) == 1;
                    const auto [px, py] = eng.test_party_pos();
                    size_t foe = n0;
                    int fx = 0, fy = 0;
                    bool placed = false;
                    for (int dx = -3; dx <= 3 && !placed; ++dx) {
                        for (int dy = -3; dy <= 3 && !placed; ++dy) {
                            if (std::abs(dx) < 2 && std::abs(dy) < 2) continue;
                            foe = eng.test_add_creature(181, px + dx, py + dy, 1, 2);
                            if (eng.test_monster_can_enter(foe, px + dx, py + dy) &&
                                eng.test_monster_sees(foe, px, py)) { placed = true; fx = px + dx; fy = py + dy; break; }
                            eng.test_truncate_creatures(n0);
                        }
                    }
                    bool spark = false, poisoned = false, far_paid = false, fireball = false, arrows = false,
                         picks = false, cursed = false, not_undead = true, wall = false;
                    if (placed) {
                        auto& m = eng.test_creature(foe);
                        m.hp = 500;
                        const int sp0 = p0.cur_sp;
                        eng.test_exe_resolve_spell(0, 1, {{fx, fy}}); // Spark: get_ran(2, 1, 4) kind 3
                        spark = m.hp < 500 && m.hp >= 492 && p0.cur_sp == sp0 - eng.test_tables().pc_mage_cost[1];
                        eng.test_exe_resolve_spell(0, 10, {{fx, fy}}); // Minor Poison
                        poisoned = m.status[2] > 0;
                        // Out of range: the points go, nothing happens.
                        const int hp1 = m.hp, sp1 = p0.cur_sp;
                        eng.test_exe_resolve_spell(0, 1, {{px + 40, py}});
                        far_paid = m.hp == hp1 && p0.cur_sp < sp1;
                        eng.test_exe_resolve_spell(0, 22, {{fx, fy}}); // Fireball: the 3x3 fire
                        fireball = m.hp < hp1 || !m.active;
                        m.hp = 500;
                        // Flame Arrows: picking a square twice takes it back; space casts.
                        eng.test_begin_exe_target(0, 27);
                        const int left = eng.test_targeting().exe_left;
                        eng.test_exe_target_pick(fx, fy);
                        const bool added = eng.test_targeting().exe_left == left - 1 || !eng.test_targeting().active;
                        if (eng.test_targeting().active) {
                            eng.test_exe_target_pick(fx, fy);
                            picks = added && eng.test_targeting().exe_left == left;
                            eng.test_exe_target_pick(fx, fy);
                            eng.test_targeting_space();
                        } else {
                            picks = added;
                        }
                        arrows = !eng.test_targeting().active && m.hp < 500;
                        const int curse0 = m.status[1];
                        eng.test_exe_resolve_spell(0, 112, {{fx, fy}}); // priest Curse: int + 2
                        cursed = m.status[1] < curse0;
                        if (eng.test_monster_m_type(181) != 8) {
                            const int hp2 = m.hp;
                            eng.test_exe_resolve_spell(0, 103, {{fx, fy}}); // Turn Undead: "  Not undead."
                            not_undead = m.hp == hp2;
                        }
                        eng.test_clear_fields();
                        eng.test_exe_resolve_spell(0, 25, {{fx, fy}}); // Wall of Force: force walls (kind 3)
                        for (const auto& f : eng.test_fields()) wall = wall || f.kind == 3;
                    }
                    eng.test_clear_fields();
                    eng.test_set_combat(false);
                    eng.test_truncate_creatures(n0);
                    for (int i = 0; i < 6; ++i) eng.test_pc_mut(i) = party[static_cast<size_t>(i)];
                    eng.test_close_all_popups();
                    check(types && placed && spark && poisoned && far_paid && fireball && picks && arrows && cursed && not_undead && wall,
                          "FUN_1018_1f82: Spark, Minor Poison, out of range, Fireball, Flame Arrows picks (FUN_1018_1ae6), Curse, Turn Undead, Wall of Force");
                }
                // Scry Monster, Capture Soul, Mindduel, Simulacrum.
                {
                    auto party = std::array<e3::PcRecord, 6>{};
                    for (int i = 0; i < 6; ++i) party[static_cast<size_t>(i)] = eng.test_pc(i);
                    const size_t n0 = eng.test_creature_count();
                    for (int i = 0; i < 6; ++i) {
                        auto& pi = eng.test_pc_mut(i);
                        pi.status.fill(0);
                        pi.items.clear();
                        pi.main_status = 1;
                        pi.max_health = pi.cur_health = 1000;
                    }
                    p0.cur_sp = p0.max_sp = 500;
                    p0.level = 10;
                    eng.test_set_combat(true);
                    const auto [px, py] = eng.test_party_pos();
                    int fx = 0, fy = 0;
                    size_t foe = n0;
                    bool placed = false;
                    for (int dx = -3; dx <= 3 && !placed; ++dx) {
                        for (int dy = -3; dy <= 3 && !placed; ++dy) {
                            if (std::abs(dx) < 2 && std::abs(dy) < 2) continue;
                            foe = eng.test_add_creature(1, px + dx, py + dy, 1, 2);
                            if (eng.test_monster_can_enter(foe, px + dx, py + dy) &&
                                eng.test_monster_sees(foe, px, py)) { placed = true; fx = px + dx; fy = py + dy; break; }
                            eng.test_truncate_creatures(n0);
                        }
                    }
                    const uint8_t crystal = eng.test_pbyte(0x3e);
                    std::array<uint8_t, 8> slots{};
                    for (int k = 0; k < 8; ++k) slots[static_cast<size_t>(k)] = eng.test_pbyte(0x791a + k);
                    bool scry = false, no_crystal = false, caught = false, big_resists = false, no_magic = false,
                         no_crystal_duel = false, dueled = false, summoned = false;
                    if (placed) {
                        eng.test_set_pbyte(0x7ab2 + 1, 0);
                        eng.test_exe_resolve_spell(0, 7, {{fx, fy}}); // Scry: species 1 marked seen
                        scry = eng.test_pbyte(0x7ab2 + 1) == 1;
                        eng.test_close_all_popups();
                        for (int k = 0; k < 8; ++k) eng.test_set_pbyte(0x791a + k, 0);
                        eng.test_set_pbyte(0x3e, 0);
                        eng.test_exe_resolve_spell(0, 34, {{fx, fy}}); // level 0..1: never resists, but no crystal
                        no_crystal = eng.test_log_contains("Capture Soul: No soul crystal.");
                        eng.test_set_pbyte(0x3e, 1);
                        eng.test_capture_soul(static_cast<int>(foe));
                        for (int k = 0; k < 4; ++k) caught = caught || eng.test_pbyte(0x791a + k * 2) == 1;
                        eng.test_creature(foe).species = 181; // species past 176 always resist
                        eng.test_capture_soul(static_cast<int>(foe));
                        big_resists = eng.test_log_contains("  " + eng.test_monster_name(181) + " resists.");
                        eng.test_exe_resolve_spell(0, 52, {{fx, fy}}); // 181 casts nothing
                        no_magic = eng.test_log_contains("  Can't duel: no magic.");
                        eng.test_creature(foe).species = 22; // a caster
                        eng.test_exe_resolve_spell(0, 52, {{fx, fy}});
                        no_crystal_duel = eng.test_log_contains("  You need a smoky crystal.");
                        const int sp_before = p0.cur_sp;
                        eng.test_mindduel(0, static_cast<int>(foe));
                        dueled = eng.test_log_contains("Mindduel!") && (p0.cur_sp != sp_before || eng.test_creature(foe).sp >= 0);
                        eng.test_creature(foe).active = false;
                        // Simulacrum: the chosen soul at the square, its level paid
                        eng.test_set_simulacrum(1, 3);
                        const size_t before = eng.test_creature_count();
                        const int sp1 = p0.cur_sp;
                        eng.test_exe_resolve_spell(0, 35, {{fx, fy}});
                        summoned = eng.test_creature_count() > before && p0.cur_sp == sp1 - 3 &&
                                   eng.test_creature(eng.test_creature_count() - 1).species == 1;
                    }
                    eng.test_set_pbyte(0x3e, crystal);
                    for (int k = 0; k < 8; ++k) eng.test_set_pbyte(0x791a + k, slots[static_cast<size_t>(k)]);
                    eng.test_clear_fields();
                    eng.test_set_combat(false);
                    eng.test_truncate_creatures(n0);
                    for (int i = 0; i < 6; ++i) eng.test_pc_mut(i) = party[static_cast<size_t>(i)];
                    eng.test_close_all_popups();
                    check(placed && scry && no_crystal && caught && big_resists && no_magic && no_crystal_duel && dueled && summoned,
                          "Scry Monster, Capture Soul (FUN_1090_3bf8), Mindduel (FUN_10b0_6ea7), Simulacrum");
                }
                check(types && dealt == 12 && undead == 6 && vs_demon == 12 && invuln == 0 && p0.cur_health == 70,
                      "Monster hits use FUN_10b0_9676: m_type 7/8 give kinds 6/7, ability 0x30 halves undead hits, status 4 blocks");
                p0.cur_health = 0;
                // EXE model: a PC at 0 health is alive; the party falls only when none is.
                {
                    auto party = std::array<e3::PcRecord, 6>{};
                    for (int i = 0; i < 6; ++i) party[static_cast<size_t>(i)] = eng.test_pc(i);
                    eng.test_close_all_popups();
                    for (int i = 0; i < 6; ++i) {
                        auto& pi = eng.test_pc_mut(i);
                        pi.main_status = 1;
                        pi.skills[18] = 0;
                        pi.items.clear();
                        pi.status.fill(0);
                        pi.traits[1] = 0;
                        pi.cur_health = 3;
                        eng.test_damage_pc(i, 10, 10);
                    }
                    const bool standing = !eng.test_popup_is_choice();
                    for (int i = 0; i < 6; ++i) eng.test_damage_pc(i, 10, 10);
                    bool all_dead = true;
                    for (int i = 0; i < 6; ++i) all_dead = all_dead && eng.test_pc(i).main_status == 2;
                    const bool defeated = eng.test_popup_is_choice();
                    eng.test_close_all_popups(); // "Revive" moves the party to Krizsan
                    for (int i = 0; i < 6; ++i) eng.test_pc_mut(i) = party[static_cast<size_t>(i)];
                    eng.test_enter_town(21, 10, 10);
                    eng.test_close_all_popups();
                    check(standing && all_dead && defeated, "A party at 0 health fights on; it is defeated once every PC is dead");
                }
                check(at_zero && saved_life && killed && dust,
                      "Damage past health leaves 0; at 0 it kills (life-saving item first; dust over 25; items drop in town)");
                p0 = saved;
                eng.test_close_all_popups();
            }

            // FUN_10b0_87af: the ability-99 Int bonus needs the item equipped (FUN_1070_0681).
            {
                auto& p0 = eng.test_pc_mut(0);
                const auto saved_items = p0.items;
                const int base = eng.test_pc_stat_bonus(0, 2);
                e3::PcItem amulet;
                amulet.variety = 13;
                amulet.ability = 99;
                p0.items.insert(p0.items.begin(), amulet);
                const int carried = eng.test_pc_stat_bonus(0, 2);
                p0.items.front().equipped = true;
                const int worn = eng.test_pc_stat_bonus(0, 2);
                p0.items = saved_items;
                check(carried == base && worn == base + 1, "The ability-99 Int bonus counts only an equipped item");
            }

            // 3. Summoned-creature tracking (FUN_10c0_5051)
            eng.test_set_pword(0x832f + 0, 3);  // Type 3 slay job in slot 0
            eng.test_set_pword(0x832f + 4, 85); // target species 85 (Demon)
            const int kills0 = eng.test_pword(0x7922 + 21 * 2);
            const size_t t_items0 = eng.test_town_items_count();
            eng.test_kill_species(85, 25); // temporary summoned Demon (1..99)
            check(eng.test_pword(0x832f + 4) == 85 &&
                      eng.test_pword(0x7922 + 21 * 2) == kills0 &&
                      eng.test_town_items_count() == t_items0,
                  "Killing a summoned creature skips slay jobs, town kills, and treasure (FUN_10c0_5051)");
            eng.test_kill_species(85, 0); // real Demon (summoned == 0)
            check(eng.test_pword(0x832f + 4) == -1 &&
                      eng.test_pword(0x7922 + 21 * 2) == kills0 + 1,
                  "Killing a non-summoned creature completes the slay job and increments town kills");
            eng.test_close_all_popups();
            for (int b = 0; b < 0x0c; ++b) eng.test_set_pbyte(0x832f + b, 0);

            // 4. Help Tip 54 (FUN_1008_38d6: party + 0x7d1a + 54, RT_STRING 3054)
            eng.test_set_pbyte(0x0c7c, 0);      // instant help enabled
            eng.test_set_pbyte(0x7d1a + 54, 0); // tip 54 not yet shown
            eng.test_close_all_popups();
            eng.test_show_help_tip(54);
            const bool opened_tip = eng.test_popup_open() && !eng.test_popup_body().empty();
            eng.test_close_all_popups();
            eng.test_show_help_tip(54); // second call must not reopen
            check(opened_tip && eng.test_pbyte(0x7d1a + 54) == 1 && !eng.test_popup_open(),
                  "Help tip 54 (FUN_1008_38d6) shows RT_STRING 3054 once and persists at party + 0x7d1a + 54");
            eng.test_set_pbyte(0x0c7c, 1);      // disable instant help
            eng.test_set_pbyte(0x7d1a + 55, 0);
            eng.test_show_help_tip(55);
            check(!eng.test_popup_open() && eng.test_pbyte(0x7d1a + 55) == 0,
                  "party + 0x0c7c disables non-forced help tips (FUN_1008_38d6)");
            eng.test_set_pbyte(0x0c7c, 0);
        }
        eng.shutdown();
    }

    std::cout << "[4] Headless Engine Init & Render\n";
    e3::Engine engine;
    e3::Config cfg;
    cfg.data_dir = data_dir;
    cfg.save_file = data_dir / "exile3.sav";
    cfg.headless_check = true;
    check(engine.init(cfg, err), "Headless Engine::init on exile3.sav");
    check(engine.mage_spell_count() == 62, "Full 62 Mage spells loaded");
    check(engine.priest_spell_count() == 62, "Full 62 Priest spells loaded");
    check(engine.plague_stage(0) == 0 && engine.plague_stage(4) == 0, "Day-3 plague stages start at 0");
    engine.update(100);
    engine.render();
    const std::filesystem::path shot_path = "/tmp/e3_ctest_shot.bmp";
    check(engine.save_screenshot(shot_path) && std::filesystem::file_size(shot_path) > 100000,
          "Headless Engine::save_screenshot");
    std::filesystem::remove(shot_path);
    engine.shutdown();

    if (g_failures > 0) {
        std::cerr << g_failures << " test(s) FAILED.\n";
        return 1;
    }
    std::cout << "ALL TESTS PASSED.\n";
    return 0;
}
