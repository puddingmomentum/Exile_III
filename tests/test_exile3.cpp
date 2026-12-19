#include "engine.hpp"
#include "ne_resources.hpp"
#include "specials.hpp"
#include "world_data.hpp"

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
    check(sg.pcs[3].mage_spells[26] != 0, "Ariadne knows Weak Summoning (26) in exile3.sav");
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
        eng.test_enter_town(44, 30, 9);
        eng.test_close_all_popups();
        check(eng.test_count_active() == 0, "Goblin Lair empties once its kill count passes its limit of 100");
        eng.test_set_pword(0x7922 + 44 * 2, 0);
        eng.test_enter_town(44, 30, 9);
        eng.test_close_all_popups();
        eng.test_kill_creature(1);
        check(eng.test_pword(0x7922 + 44 * 2) == 1, "Each kill in a town adds to its kill count");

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
