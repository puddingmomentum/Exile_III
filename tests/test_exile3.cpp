#include "engine.hpp"
#include "ne_resources.hpp"
#include "specials.hpp"
#include "world_data.hpp"

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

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
    check(sg.spec_items[0] == 1 && sg.spec_items[2] == 1, "exile3.sav spec_items[0,2] set");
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

    std::cout << "[4] Headless Engine Init & Render\n";
    e3::Engine engine;
    e3::Config cfg;
    cfg.data_dir = data_dir;
    cfg.save_file = data_dir / "exile3.sav";
    cfg.headless_check = true;
    check(engine.init(cfg, err), "Headless Engine::init on exile3.sav");
    check(engine.mage_spell_count() == 62, "Full 62 Mage spells loaded");
    check(engine.priest_spell_count() == 62, "Full 62 Priest spells loaded");
    check(engine.plague_stage(0) == 0 && engine.plague_stage(4) == 0, "Early-day plague stages start at 0");
    engine.complete_plague(0);
    check(engine.plague_stage(0) == 0, "Defeated plague stays restored at stage 0");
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
