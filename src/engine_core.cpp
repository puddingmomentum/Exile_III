#include "engine.hpp"
#include "engine_internal.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <unordered_set>

namespace e3 {

void Engine::init_spellbook() {
    auto mname = [&](int id, const char* fb) {
        return ne_.get_string_or(static_cast<uint16_t>(2101 + id * 2), fb);
    };
    auto pname = [&](int id, const char* fb) {
        return ne_.get_string_or(static_cast<uint16_t>(2401 + id * 2), fb);
    };

    spells_.mage_spells = {
        {0,  false, 1,  1, TargetMode::None,  mname(0,  "Light"),           "Light +80 turns", {}},
        {1,  false, 1,  1, TargetMode::Enemy, mname(1,  "Spark"),           "Bolt 6-12 dmg", {}},
        {2,  false, 2,  1, TargetMode::None,  mname(2,  "Minor Haste"),     "Haste 6 turns", {}},
        {3,  false, 2,  1, TargetMode::None,  mname(3,  "Strength"),        "Bless +dmg 10t", {}},
        {4,  false, 2,  1, TargetMode::Enemy, mname(4,  "Scare"),           "Frighten foe", {}},
        {5,  false, 3,  1, TargetMode::Tile,  mname(5,  "Flame Cloud"),     "Fire wall 10t", {}},
        {6,  false, 2,  1, TargetMode::None,  mname(6,  "Identify"),        "ID all party items", {}},
        {7,  false, 2,  1, TargetMode::Enemy, mname(7,  "Scry Monster"),    "Inspect foe stats", {}},
        {8,  false, 2,  1, TargetMode::Tile,  mname(8,  "Goo"),             "Trap tile in web", {}},
        {9,  false, 3,  1, TargetMode::None,  mname(9,  "True Sight"),      "Reveal full map", {}},
        {10, false, 3,  2, TargetMode::Enemy, mname(10, "Minor Poison"),    "Poison enemy", {}},
        {11, false, 3,  2, TargetMode::Enemy, mname(11, "Flame"),           "Fire 12-24 dmg", {}},
        {12, false, 3,  2, TargetMode::Enemy, mname(12, "Slow"),            "Slow enemy", {}},
        {13, false, 3,  2, TargetMode::Enemy, mname(13, "Dumbfound"),       "Silence & slow foe", {}},
        {14, false, 3,  2, TargetMode::None,  mname(14, "Envenom"),         "Poison active weapon", {}},
        {15, false, 4,  2, TargetMode::AoE3,  mname(15, "Stinking Cloud"),  "Cloud 3x3 foes", {}},
        {16, false, 4,  2, TargetMode::None,  mname(16, "Summon Beast"),    "Summon allied beast", {}},
        {17, false, 4,  2, TargetMode::AoE3,  mname(17, "Conflagration"),   "Ignite 3x3 fire", {}},
        {18, false, 3,  2, TargetMode::AoE3,  mname(18, "Dispel Fields"),   "Clear 3x3 fields", {}},
        {19, false, 4,  2, TargetMode::AoE3,  mname(19, "Sleep Cloud"),     "Sleep 3x3 foes", {}},
        {20, false, 3,  3, TargetMode::None,  mname(20, "Unlock Doors"),    "Open locked doors", {}},
        {21, false, 4,  3, TargetMode::None,  mname(21, "Haste"),           "Party haste 10t", {}},
        {22, false, 5,  3, TargetMode::AoE3,  mname(22, "Fireball"),        "3x3 fire burst!", {}},
        {23, false, 3,  3, TargetMode::None,  mname(23, "Long Light"),      "Light +200 turns", {}},
        {24, false, 4,  3, TargetMode::Enemy, mname(24, "Fear"),            "Make foe flee", {}},
        {25, false, 4,  3, TargetMode::Tile,  mname(25, "Wall of Force"),   "Force field 10t", {}},
        {26, false, 5,  3, TargetMode::None,  mname(26, "Weak Summoning"),  "Summon allied wolf", {}},
        {27, false, 5,  3, TargetMode::Enemy, mname(27, "Flame Arrows"),    "Heavy fire bolt", {}},
        {28, false, 4,  3, TargetMode::AoE3,  mname(28, "Web"),             "3x3 web trap", {}},
        {29, false, 4,  3, TargetMode::None,  mname(29, "Resist Magic"),    "Party magic resist", {}},
        {30, false, 4,  4, TargetMode::Enemy, mname(30, "Poison"),          "Strong poison", {}},
        {31, false, 5,  4, TargetMode::Enemy, mname(31, "Ice Bolt"),        "Cold 22-38 dmg", {}},
        {32, false, 5,  4, TargetMode::AoE3,  mname(32, "Slow Group"),      "Slow 3x3 foes", {}},
        {33, false, 4,  4, TargetMode::None,  mname(33, "Magic Map"),       "Reveal full map", {}},
        {34, false, 5,  4, TargetMode::Enemy, mname(34, "Capture Soul"),    "Store foe in crystal", {}},
        {35, false, 8,  4, TargetMode::None,  mname(35, "Simulacrum"),      "Summon captured soul", {}},
        {36, false, 5,  4, TargetMode::Enemy, mname(36, "Venom Arrows"),    "Poisoned arrow bolt", {}},
        {37, false, 5,  4, TargetMode::Tile,  mname(37, "Wall of Ice"),     "Ice barrier 10t", {}},
        {38, false, 4,  5, TargetMode::None,  mname(38, "Stealth"),         "Hide from foes", {}},
        {39, false, 6,  5, TargetMode::None,  mname(39, "Major Haste"),     "Party haste 14t", {}},
        {40, false, 8,  5, TargetMode::AoE3,  mname(40, "Fire Storm"),      "3x3 fire + walls!", {}},
        {41, false, 5,  5, TargetMode::AoE3,  mname(41, "Dispel Barrier"),  "Break magic barriers", {}},
        {42, false, 6,  5, TargetMode::Tile,  mname(42, "Fire Barrier"),    "Strong fire barrier", {}},
        {43, false, 7,  5, TargetMode::None,  mname(43, "Summoning"),       "Summon strong ally", {}},
        {44, false, 7,  5, TargetMode::AoE3,  mname(44, "Shockstorm"),      "3x3 shock + force!", {}},
        {45, false, 6,  5, TargetMode::AoE3,  mname(45, "Spray Fields"),    "Random 3x3 fields", {}},
        {46, false, 6,  6, TargetMode::Enemy, mname(46, "Major Poison"),    "Deadly poison", {}},
        {47, false, 6,  6, TargetMode::AoE3,  mname(47, "Group Fear"),      "Terrify 3x3 foes", {}},
        {48, false, 9,  6, TargetMode::Enemy, mname(48, "Kill"),            "Massive death bolt", {}},
        {49, false, 7,  6, TargetMode::Enemy, mname(49, "Paralyze"),        "Paralyze enemy", {}},
        {50, false, 10, 6, TargetMode::None,  mname(50, "Daemon"),          "Summon mighty Demon!", {}},
        {51, false, 7,  6, TargetMode::AoE3,  mname(51, "Antimagic Cloud"), "3x3 silence field", {}},
        {52, false, 6,  6, TargetMode::Enemy, mname(52, "Mindduel"),        "Psychic caster duel", {}},
        {53, false, 8,  6, TargetMode::None,  mname(53, "Flight"),          "Fly outdoors!", {}},
        {54, false, 9,  7, TargetMode::None,  mname(54, "Shockwave"),       "Hit all nearby foes!", {}},
        {55, false, 7,  7, TargetMode::None,  mname(55, "Major Blessing"),  "Bless+haste+poison!", {}},
        {56, false, 10, 7, TargetMode::None,  mname(56, "Mass Paralysis"),  "Paralyze nearby foes", {}},
        {57, false, 10, 7, TargetMode::None,  mname(57, "Protection"),      "Invuln + magic res!", {}},
        {58, false, 10, 7, TargetMode::None,  mname(58, "Major Summoning"), "Summon 2 mighty foes", {}},
        {59, false, 8,  7, TargetMode::Tile,  mname(59, "Force Barrier"),   "Impenetrable wall", {}},
        {60, false, 12, 7, TargetMode::Tile,  mname(60, "Quickfire"),       "Spreading inferno!", {}},
        {61, false, 12, 7, TargetMode::Enemy, mname(61, "Death Arrows"),    "Lethal death barrage", {}},
    };
    // Spell points from Data48 0x256e (mage, FUN_10b0_3a72) and 0x25ea (priest,
    // FUN_10b0_4937) are applied after the priest list below.
    spells_.priest_spells = {
        {0,  true, 1,  1, TargetMode::None,  pname(0,  "Minor Bless"),      "Bless party 10t", {}},
        {1,  true, 1,  1, TargetMode::None,  pname(1,  "Minor Heal"),       "Heal 8-16 HP", {}},
        {2,  true, 1,  1, TargetMode::None,  pname(2,  "Weaken Poison"),    "Reduce poison", {}},
        {3,  true, 2,  1, TargetMode::Enemy, pname(3,  "Turn Undead"),      "Smite undead 2x", {}},
        {4,  true, 1,  1, TargetMode::None,  pname(4,  "Location"),         "Show exact coords", {}},
        {5,  true, 3,  1, TargetMode::None,  pname(5,  "Sanctuary"),        "Foes ignore party", {}},
        {6,  true, 2,  1, TargetMode::None,  pname(6,  "Symbiosis"),        "Share HP with ally", {}},
        {7,  true, 2,  1, TargetMode::None,  pname(7,  "Minor Manna"),      "Conjure +15 food", {}},
        {8,  true, 3,  1, TargetMode::None,  pname(8,  "Ritual - Sanctify"),"Sanctify area", {}},
        {9,  true, 2,  1, TargetMode::Enemy, pname(9,  "Stumble"),          "Trip & slow foe", {}},
        {10, true, 3,  2, TargetMode::None,  pname(10, "Bless"),            "Strong party bless", {}},
        {11, true, 3,  2, TargetMode::None,  pname(11, "Cure Poison"),      "Cure all poison", {}},
        {12, true, 3,  2, TargetMode::Enemy, pname(12, "Curse"),            "Slow & weaken foe", {}},
        {13, true, 2,  2, TargetMode::None,  pname(13, "Light"),            "Light +100 turns", {}},
        {14, true, 3,  2, TargetMode::Enemy, pname(14, "Wound"),            "Bolt 12-22 dmg", {}},
        {15, true, 4,  2, TargetMode::None,  pname(15, "Summon Spirit"),    "Summon allied spirit", {}},
        {16, true, 4,  2, TargetMode::Tile,  pname(16, "Move Mountains"),   "Crumble rock wall", {}},
        {17, true, 4,  2, TargetMode::Enemy, pname(17, "Charm Foe"),        "Turn foe into ally", {}},
        {18, true, 3,  2, TargetMode::Enemy, pname(18, "Disease"),          "Inflict disease", {}},
        {19, true, 2,  2, TargetMode::None,  pname(19, "Awaken"),           "Wake sleeping PCs", {}},
        {20, true, 4,  3, TargetMode::None,  pname(20, "Heal"),             "Heal 22-40 HP", {}},
        {21, true, 5,  3, TargetMode::None,  pname(21, "Light Heal All"),   "Party +14-24 HP", {}},
        {22, true, 5,  3, TargetMode::Enemy, pname(22, "Holy Scourge"),     "Heavy holy bolt", {}},
        {23, true, 3,  3, TargetMode::None,  pname(23, "Detect Life"),      "Sense all creatures", {}},
        {24, true, 3,  3, TargetMode::None,  pname(24, "Cure Paralysis"),   "Unparalyze party", {}},
        {25, true, 4,  3, TargetMode::None,  pname(25, "Manna"),            "Conjure +40 food", {}},
        {26, true, 4,  3, TargetMode::Tile,  pname(26, "Forcefield"),       "Force barrier 10t", {}},
        {27, true, 3,  3, TargetMode::None,  pname(27, "Cure Disease"),     "Cure party disease", {}},
        {28, true, 4,  3, TargetMode::None,  pname(28, "Restore Mind"),     "Cure dumbfounding", {}},
        {29, true, 6,  3, TargetMode::AoE3,  pname(29, "Smite"),            "3x3 holy burst!", {}},
        {30, true, 4,  4, TargetMode::None,  pname(30, "Cure All Poison"),  "Cure party poison", {}},
        {31, true, 5,  4, TargetMode::None,  pname(31, "Curse All"),        "Curse nearby foes", {}},
        {32, true, 5,  4, TargetMode::Enemy, pname(32, "Dispel Undead"),    "Lethal vs undead 3x", {}},
        {33, true, 5,  4, TargetMode::None,  pname(33, "Remove Curse"),     "Uncurse party items", {}},
        {34, true, 6,  4, TargetMode::None,  pname(34, "Sticks to Snakes"), "Summon allied asps", {}},
        {35, true, 6,  4, TargetMode::None,  pname(35, "Martyr's Shield"),  "Reflect melee dmg!", {}},
        {36, true, 4,  4, TargetMode::None,  pname(36, "Cleanse"),          "Remove web & disease", {}},
        {37, true, 5,  4, TargetMode::None,  pname(37, "Firewalk"),         "Walk across lava!", {}},
        {38, true, 5,  5, TargetMode::None,  pname(38, "Bless Party"),      "Bless party 16t", {}},
        {39, true, 6,  5, TargetMode::None,  pname(39, "Major Heal"),       "Heal 40-70 HP", {}},
        {40, true, 8,  5, TargetMode::None,  pname(40, "Raise Dead"),       "Revive fallen PC", {}},
        {41, true, 7,  5, TargetMode::AoE3,  pname(41, "Flamestrike"),      "3x3 fire blast!", {}},
        {42, true, 7,  5, TargetMode::None,  pname(42, "Mass Sanctuary"),   "Strong party stealth", {}},
        {43, true, 9,  5, TargetMode::None,  pname(43, "Summon Host"),      "Summon 4 spirits!", {}},
        {44, true, 8,  5, TargetMode::None,  pname(44, "Shatter"),          "Crumble nearby rock", {}},
        {45, true, 6,  5, TargetMode::AoE3,  pname(45, "Dispel Fields"),    "Clear 3x3 fields", {}},
        {46, true, 8,  6, TargetMode::None,  pname(46, "Heal All"),         "Party +28-48 HP", {}},
        {47, true, 7,  6, TargetMode::None,  pname(47, "Revive"),           "Full heal + cure PC", {}},
        {48, true, 7,  6, TargetMode::None,  pname(48, "Hyperactivity"),    "Wake & haste party", {}},
        {49, true, 7,  6, TargetMode::None,  pname(49, "Destone"),          "Unpetrify fallen PC", {}},
        {50, true, 10, 6, TargetMode::None,  pname(50, "Summon Guardian"),  "Summon Guardian!", {}},
        {51, true, 10, 6, TargetMode::None,  pname(51, "Mass Charm"),       "Charm nearby foes!", {}},
        {52, true, 9,  6, TargetMode::None,  pname(52, "Protective Circle"),"Ring of force walls", {}},
        {53, true, 9,  6, TargetMode::None,  pname(53, "Pestilence"),       "Plague nearby foes", {}},
        {54, true, 11, 7, TargetMode::None,  pname(54, "Revive All"),       "Full party heal+cure", {}},
        {55, true, 9,  7, TargetMode::Enemy, pname(55, "Ravage Spirit"),    "Lethal vs demons 3x", {}},
        {56, true, 10, 7, TargetMode::None,  pname(56, "Resurrect"),        "Revive all fallen", {}},
        {57, true, 9,  7, TargetMode::AoE3,  pname(57, "Divine Thud"),      "3x3 heavy holy!", {}},
        {58, true, 14, 7, TargetMode::None,  pname(58, "Avatar"),           "Become divine Avatar!", {}},
        {59, true, 10, 7, TargetMode::Tile,  pname(59, "Wall of Blades"),   "Deadly blade wall!", {}},
        {60, true, 10, 7, TargetMode::None,  pname(60, "Word of Recall"),   "Return to Emergence", {}},
        {61, true, 9,  7, TargetMode::None,  pname(61, "Major Cleansing"),  "Cure all party ills", {}},
    };
    for (auto& sp : spells_.mage_spells) {
        if (sp.id >= 0 && sp.id < 62 && tables_.pc_mage_cost[static_cast<size_t>(sp.id)] > 0)
            sp.sp_cost = tables_.pc_mage_cost[static_cast<size_t>(sp.id)];
    }
    for (auto& sp : spells_.priest_spells) {
        if (sp.id >= 0 && sp.id < 62 && tables_.pc_priest_cost[static_cast<size_t>(sp.id)] > 0)
            sp.sp_cost = tables_.pc_priest_cost[static_cast<size_t>(sp.id)];
    }
}

bool Engine::init(const Config& cfg, std::string& error) {
    data_dir_ = cfg.data_dir;

    const Uint32 sdl_flags = cfg.headless_check
                                 ? SDL_INIT_VIDEO
                                 : (SDL_INIT_VIDEO | SDL_INIT_AUDIO);
    if (SDL_Init(sdl_flags) != 0) {
        if (cfg.headless_check || SDL_Init(SDL_INIT_VIDEO) != 0) {
            error = std::string("SDL_Init failed: ") + SDL_GetError();
            return false;
        }
    } else if (!cfg.headless_check && Mix_OpenAudio(22050, AUDIO_S16SYS, 1, 1024) == 0) {
        audio_ok_ = true;
    }

    if (TTF_Init() != 0) {
        error = std::string("TTF_Init failed: ") + TTF_GetError();
        return false;
    }

    const Uint32 win_flags = cfg.headless_check
                                 ? SDL_WINDOW_HIDDEN
                                 : (SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    window_ = SDL_CreateWindow("Exile III: Ruined World (C++ Re-implementation)",
                               SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               cfg.headless_check ? kLogicalW : 960,
                               cfg.headless_check ? kLogicalH : 720,
                               win_flags);
    if (!window_) {
        error = std::string("SDL_CreateWindow failed: ") + SDL_GetError();
        return false;
    }

    renderer_ = SDL_CreateRenderer(window_, -1,
                                   cfg.headless_check ? SDL_RENDERER_SOFTWARE
                                                      : (SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC));
    if (!renderer_) {
        renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!renderer_) {
        error = std::string("SDL_CreateRenderer failed: ") + SDL_GetError();
        return false;
    }
    SDL_RenderSetLogicalSize(renderer_, kLogicalW, kLogicalH);

    auto exe_path = find_file_ci(cfg.data_dir, "EXILE3.EXE");
    if (exe_path.empty() || !ne_.load(exe_path, error)) {
        if (error.empty()) error = "EXILE3.EXE not found in " + cfg.data_dir.string();
        return false;
    }

    if (!ne_.load_game_tables(tables_, error)) {
        return false;
    }
    if (!ne_.load_button_labels(button_labels_)) {
        std::cerr << "Warning: dialog button captions not found in EXILE3.EXE\n";
    }
    init_spellbook();

    auto out_path = find_file_ci(cfg.data_dir, "OUTDOOR.DAT");
    if (out_path.empty() || !world_.load_outdoors(out_path, error)) {
        if (error.empty()) error = "OUTDOOR.DAT not found in " + cfg.data_dir.string();
        return false;
    }

    auto town_path = find_file_ci(cfg.data_dir, "TOWN.DAT");
    if (town_path.empty() || !world_.load_towns(town_path, error)) {
        if (error.empty()) error = "TOWN.DAT not found in " + cfg.data_dir.string();
        return false;
    }

    if (!assets_.load(renderer_, cfg.data_dir, ne_, audio_ok_, error)) {
        return false;
    }

    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(cfg.data_dir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        auto ext = entry.path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (ext == ".sav") {
            SaveGame sg;
            std::string serr;
            if (world_.load_save(entry.path(), sg, serr)) {
                saves_.push_back(std::move(sg));
            }
        }
    }
    std::sort(saves_.begin(), saves_.end(),
              [](const SaveGame& a, const SaveGame& b) { return a.filename < b.filename; });

    if (!saves_.empty()) {
        party_pcs_ = saves_[0].pcs;
        party_age_ = saves_[0].age;
        party_gold_ = saves_[0].gold;
        party_food_ = saves_[0].food;
        light_level_ = saves_[0].light_level;
        base_save_raw_ = saves_[0].raw_bytes;
        base_out_c_x_ = saves_[0].out_c_x;
        base_out_c_y_ = saves_[0].out_c_y;
    }

    out_x_ = std::clamp(cfg.start_out_x, 0, OutdoorSector::kGridWidth * OutdoorSector::kSize - 1);
    out_y_ = std::clamp(cfg.start_out_y, 0, OutdoorSector::kGridHeight * OutdoorSector::kSize - 1);

    if (!cfg.save_file.empty()) {
        std::error_code eq_ec;
        size_t found = saves_.size();
        for (size_t i = 0; i < saves_.size(); ++i) {
            if (std::filesystem::equivalent(saves_[i].path, cfg.save_file, eq_ec)) {
                found = i;
                break;
            }
        }
        if (found < saves_.size()) {
            load_save_slot(found);
        } else {
            SaveGame sg;
            if (!world_.load_save(cfg.save_file, sg, error)) {
                return false;
            }
            saves_.insert(saves_.begin(), std::move(sg));
            load_save_slot(0);
        }
    } else if (cfg.start_town >= 0 && cfg.start_town < Town::kStandardCount) {
        enter_town(cfg.start_town, 0);
    }

    if (cfg.open_adjacent_talk && mode_ == GameMode::Town) {
        try_talk_nearby();
    }
    if (cfg.open_spellbook && mode_ != GameMode::Title) {
        selected_pc_ = 3; // Ariadne (mage)
        spells_.active = true;
    }
    if (cfg.open_sign_demo && mode_ == GameMode::Town) {
        const std::string stxt = format_exile_text(
            ne_.get_string_or(static_cast<uint16_t>(30005 + town_id_ * 20), "Sign"));
        show_popup(town_name(town_id_) + " — Sign", stxt);
    }
    if (cfg.open_combat && mode_ == GameMode::Town) {
        toggle_combat_mode();
    }
    if (cfg.open_charsheet && mode_ != GameMode::Title) {
        charsheet_.active = true;
    }
    if (cfg.open_shop_demo && mode_ != GameMode::Title) {
        open_shop(7, "Ohar's Weaponry");
    }
    if (cfg.open_new_party) {
        open_party_create();
    }

    log("Exile III C++ (v1.1).");
    log("Use toolbar buttons or keys. B:Combat R:Camp X:Stats");
    return true;
}

void Engine::shutdown() {
    assets_.unload();
    if (renderer_) { SDL_DestroyRenderer(renderer_); renderer_ = nullptr; }
    if (window_) { SDL_DestroyWindow(window_); window_ = nullptr; }
    if (audio_ok_) { Mix_CloseAudio(); audio_ok_ = false; }
    TTF_Quit();
    SDL_Quit();
}

void Engine::print_summary() const {
    int sdf_set = 0;
    for (uint8_t v : stuff_done_) if (v != 0) ++sdf_set;
    int active_boats = 0, active_horses = 0, active_out_c = 0;
    for (size_t i = 1; i < 30; ++i) {
        if (boats_[i].exists) ++active_boats;
        if (horses_[i].exists) ++active_horses;
    }
    for (const auto& oc : out_creatures_) if (oc.exists) ++active_out_c;
    int exp_out = 0;
    for (uint8_t b : out_explored_) if (b != 0) ++exp_out;
    int spec_cnt = 0;
    for (uint8_t v : spec_items_) if (v != 0) ++spec_cnt;
    std::cout << "Exile III C++ Engine (v1.1) Check OK\n"
              << "  NE Strings: " << ne_.string_count() << " | Waves: " << ne_.wave_count()
              << " | Textures: " << assets_.loaded_texture_count() << "\n"
              << "  Master Items: " << tables_.master_items.size()
              << " | Spellbook: " << spells_.mage_spells.size() << " Mage, "
              << spells_.priest_spells.size() << " Priest\n"
              << "  Active Town Items: " << town_items_.size()
              << " | Combat Mode: " << (combat_mode_ ? "ON" : "OFF")
              << " | SDF set: " << sdf_set << " | Spec Items: " << spec_cnt << " | Explored Out: " << exp_out << "\n"
              << "  Vehicles: " << active_boats << " boats, " << active_horses << " horses"
              << " | Wandering Groups: " << active_out_c << "\n"
              << "  Saves: " << saves_.size() << " files\n";
    for (const auto& s : saves_) {
        std::cout << "    - " << s.filename << " | Day " << s.day()
                  << " | Gold " << s.gold << " | Food " << s.food << " | ";
        if (s.in_town) {
            std::cout << town_name(s.town_num) << " (#" << s.town_num << ") ["
                      << s.town_items.size() << " ground items]";
        } else {
            std::cout << "Outdoors @ (" << s.world_out_x() << "," << s.world_out_y() << ")";
        }
        std::cout << "\n";
    }
}

void Engine::log(const std::string& msg) {
    // Word-wrap cleanly at ~34 chars so lines never clip against STATAREA scrollbar
    constexpr size_t kMaxCols = 34;
    size_t pos = 0;
    while (pos < msg.size()) {
        if (msg.size() - pos <= kMaxCols) {
            transcript_.push_back(msg.substr(pos));
            break;
        }
        size_t brk = msg.rfind(' ', pos + kMaxCols);
        if (brk == std::string::npos || brk <= pos) brk = pos + kMaxCols;
        transcript_.push_back(msg.substr(pos, brk - pos));
        pos = brk;
        while (pos < msg.size() && msg[pos] == ' ') ++pos;
    }
    if (msg.empty()) transcript_.push_back("");
    while (transcript_.size() > 50) {
        transcript_.erase(transcript_.begin());
    }
}

// The party's job list (party + 0x7bb2, days at + 0x7c2a), as the EXE's Jobs
// window shows it: job n is string list 17, index n.
void Engine::open_jobs_popup() {
    std::ostringstream oss;
    oss << "Day " << current_day() << "\n\n";
    int shown = 0;
    for (int i = 0; i < 120; ++i) {
        const int job = pbyte(0x7bb2 + i);
        if (job <= 0) continue;
        ++shown;
        oss << "Day " << pword(0x7c2a + i * 2) << ": "
            << format_exile_text(ne_.get_string_or(static_cast<uint16_t>(17 * 300 + job))) << "\n\n";
    }
    if (shown == 0) oss << "No jobs recorded.\n\n";
    // Job board jobs, as the EXE's "Your current jobs:" list draws them
    // (FUN_10d0_2540 with the "by Day N" wording).
    bool header = false;
    for (int i = 0; i < 4; ++i) {
        const int off = 0x832f + i * 0xc;
        if (pword(off) <= 0) continue;
        if (!header) oss << "Your current jobs:\n";
        header = true;
        oss << job_text(off, true) << "\n\n";
    }
    // Not a window in the original: where each plague stands, from the same rule
    // town entry uses (plague_stage / plague_stopped).
    oss << "Plague towns:\n";
    for (int p = 0; p < 5; ++p) {
        oss << town_name(p * 4) << ": stage " << plague_stage(p) << "/3" << (plague_stopped(p) ? " (stopped)" : "")
            << "\n";
    }
    show_popup("Jobs", oss.str());
}

void Engine::open_spec_popup() {
    talk_.active = popup_.active = spells_.active = shop_.active = charsheet_.active = container_.active = alchemy_.active = item_info_.active = spell_shop_.active = false;
    pc_pick_.active = false;
    spec_panel_ = SpecPanelState{};
    spec_panel_.active = true;
    for (int i = 0; i < 55; ++i) {
        if (spec_items_[static_cast<size_t>(i)] != 0) spec_panel_.owned_ids.push_back(i);
    }
}

void Engine::use_spec_item(int spec_id) {
    if (spec_id < 0 || spec_id >= 55 || spec_items_[static_cast<size_t>(spec_id)] == 0) return;
    const std::string nm = ne_.get_string_or(static_cast<uint16_t>(1801 + spec_id * 2), "Special Item #" + std::to_string(spec_id));
    const std::string desc = format_exile_text(ne_.get_string_or(static_cast<uint16_t>(1802 + spec_id * 2)));
    spec_panel_.active = false;

    if ((spec_id >= 0 && spec_id <= 5) || spec_id == 9) { // Regional Maps
        reveal_current_map();
        show_minimap_ = true;
        if (sfx_enabled_) assets_.play_sound(kSfxClick);
        log("Consulted " + nm + " — map revealed!");
        return;
    }
    if (spec_id == 6) { // Orb of Thralni
        flying_turns_ += 20;
        if (sfx_enabled_) assets_.play_sound(kSfxMage);
        if (mode_ == GameMode::Town) spawn_burst(active_x(), active_y(), 14);
        log("The Orb of Thralni lifts you into the air! (20 turns Flight)");
        return;
    }
    if (spec_id == 7) { // Amulet of Rapid Returning
        if (sfx_enabled_) assets_.play_sound(kSfxMage);
        enter_town(0, 0);
        spawn_burst(active_x(), active_y(), 14);
        log("The Amulet of Rapid Returning teleports you to Krizsan!");
        return;
    }
    if (spec_id == 8) { // Wand of Unusual Results
        const int r = static_cast<int>(rng_() % 4);
        if (sfx_enabled_) assets_.play_sound(kSfxMage);
        if (r == 0) { bless_turns_ += 12; log("The Wand glows — party blessed!"); }
        else if (r == 1) { haste_turns_ += 8; log("The Wand hums — party hasted!"); }
        else if (r == 2) { party_food_ += 25; log("The Wand conjures +25 food!"); }
        else { party_gold_ += 40; log("The Wand rains +40 gold!"); }
        return;
    }
    show_popup(nm, desc.empty() ? "A special quest artifact." : desc);
}

void Engine::open_help_popup() {
    show_popup("Controls & Quick Help",
               "Move: Arrows / WASD / QEZC / Left-Click tile\n"
               "Look: Right-Click tile  |  Wait/Pass: . or Enter\n"
               "Combat: B  |  Shoot: Space  |  Spells: P\n"
               "Talk: T (A: Ask)  |  Door/Chest: O  |  Search/Dismount: U\n"
               "Pickup: G  |  Alchemy: Y  |  Stats: X  |  Camp: R\n"
               "Item Info/ID/Give: I or Shift+Click item\n"
               "Reorder PCs: Right-Click PC row  |  Map: M\n"
               "Save/Load: F2 / F9  |  Settings: F10  |  Fullscreen: F11");
}

void Engine::swap_party_members(int a, int b) {
    if (a < 0 || a >= 6 || b < 0 || b >= 6 || a == b) return;
    std::swap(party_pcs_[static_cast<size_t>(a)], party_pcs_[static_cast<size_t>(b)]);
    std::swap(combat_pcs_[static_cast<size_t>(a)], combat_pcs_[static_cast<size_t>(b)]);
    selected_pc_ = b;
    inv_scroll_ = 0;
    if (sfx_enabled_) assets_.play_sound(kSfxClick);
    log("Swapped party slots " + std::to_string(a + 1) + " and " + std::to_string(b + 1) + ".");
}

void Engine::click_toolbar_button(int col, int half_y) {
    if (sfx_enabled_) assets_.play_sound(kSfxClick);
    if (mode_ == GameMode::Outdoors) {
        switch (col) {
            case 0: spells_.active = true; spells_.priest_tab = false; break;
            case 1: spells_.active = true; spells_.priest_tab = true; break;
            case 2: search_nearby(); break;
            case 3: rest_and_camp(); break;
            case 4: show_minimap_ = !show_minimap_; break;
            case 5: open_save_menu(true); break;
            case 6: open_save_menu(false); break;
            default: break;
        }
    } else if (combat_mode_) {
        switch (col) {
            case 0: spells_.active = true; spells_.priest_tab = false; break;
            case 1: spells_.active = true; spells_.priest_tab = true; break;
            case 2: search_nearby(); break;
            case 3: combat_pcs_[static_cast<size_t>(selected_pc_)].ap = 0; next_combat_pc(); break;
            case 4: pickup_nearby_item(); break;
            case 5:
                if (half_y < 18) { combat_pcs_[static_cast<size_t>(selected_pc_)].ap = 0; next_combat_pc(); }
                else fire_ranged_at_nearest();
                break;
            case 6: toggle_combat_mode(); break;
            default: break;
        }
    } else { // Town
        switch (col) {
            case 0: spells_.active = true; spells_.priest_tab = false; break;
            case 1: spells_.active = true; spells_.priest_tab = true; break;
            case 2: search_nearby(); break;
            case 3: try_talk_nearby(); break;
            case 4: pickup_nearby_item(); break;
            case 5:
                if (half_y < 18) operate_nearby_door_or_lever();
                else show_minimap_ = !show_minimap_;
                break;
            case 6: toggle_combat_mode(); break;
            default: break;
        }
    }
}

void Engine::show_popup(const std::string& title, const std::string& body) {
    if (popup_.active) {
        popup_queue_.push_back(PendingPopup{title, body, {}, {}, nullptr});
        return;
    }
    talk_.active = false;
    spells_.active = false;
    shop_.active = false;
    charsheet_.active = false;
    container_.active = false;
    alchemy_.active = false;
    item_info_.active = false;
    save_menu_.active = false;
    spell_shop_.active = false;
    targeting_.active = false;
    popup_.active = true;
    popup_.title = title;
    popup_.body = body;
    popup_.yes_label.clear();
    popup_.no_label.clear();
    popup_.on_choice = nullptr;
}

void Engine::show_choice_popup(const std::string& title, const std::string& body,
                               const std::string& yes_label, const std::string& no_label,
                               std::function<void(bool)> on_choice) {
    if (popup_.active) {
        popup_queue_.push_back(PendingPopup{title, body, yes_label, no_label, std::move(on_choice)});
        return;
    }
    show_popup(title, body);
    popup_.yes_label = yes_label;
    popup_.no_label = no_label;
    popup_.on_choice = std::move(on_choice);
}

void Engine::close_popup() {
    popup_.active = false;
    popup_.on_choice = nullptr;
    if (popup_queue_.empty()) return;
    PendingPopup next = std::move(popup_queue_.front());
    popup_queue_.pop_front();
    if (next.on_choice) {
        show_choice_popup(next.title, next.body, next.yes_label, next.no_label, std::move(next.on_choice));
    } else {
        show_popup(next.title, next.body);
    }
}

void Engine::load_save_slot(size_t idx) {
    if (idx >= saves_.size()) return;
    const auto& sg = saves_[idx];
    talk_.active = false;
    popup_.active = false;
    popup_queue_.clear();
    pending_exit_pos_.reset();
    spells_.active = false;
    shop_.active = false;
    charsheet_.active = false;
    container_.active = false;
    alchemy_.active = false;
    item_info_.active = false;
    save_menu_.active = false;
    spell_shop_.active = false;
    targeting_.active = false;
    town_hostile_ = false;
    alchemy_.active = false;
    item_info_.active = false;
    save_menu_.active = false;
    spell_shop_.active = false;
    targeting_.active = false;
    encounter_.active = false;
    combat_mode_ = false;
    town_hostile_ = false;
    spent_specials_.clear();
    town_memory_.towns = sg.remembered_towns;
    town_memory_.next = sg.remembered_next;
    base_remembered_towns_ = sg.remembered_towns;
    base_town_setup_ = sg.town_setup;
    base_town_misc_ = sg.town_misc;
    base_misc_town_ = sg.in_town ? sg.town_num : -1;
    for (size_t i = 0; i < specials::kTownMemorySlots; ++i) {
        if (const auto* t = world_.town(sg.remembered_towns[i])) {
            specials::erased_from_misc(t->id, t->special_locs, t->special_ids,
                                       sg.town_setup.data() + i * specials::kMiscBytes, spent_specials_);
        }
    }
    if (sg.in_town) {
        if (const auto* t = world_.town(sg.town_num)) {
            specials::forget_town(t->id, spent_specials_);
            specials::erased_from_misc(t->id, t->special_locs, t->special_ids, sg.town_misc.data(),
                                       spent_specials_);
        }
    }
    spec_items_ = sg.spec_items;
    stuff_done_ = sg.stuff_done;
    party_rec_ = sg.party_record;
    boats_ = sg.boats;
    in_boat_ = sg.in_boat;
    horses_ = sg.horses;
    in_horse_ = sg.in_horse;
    out_creatures_ = sg.out_creatures;
    out_explored_ = sg.out_explored;
    disarmed_traps_.clear();
    out_steps_ = 0;
    fields_.clear();
    objects_.fill(0);
    vfx_.clear();
    floats_.clear();
    party_pcs_ = sg.pcs;
    party_age_ = sg.age;
    party_gold_ = sg.gold;
    party_food_ = sg.food;
    light_level_ = sg.light_level;
    bless_turns_ = 0;
    haste_turns_ = 0;
    flying_turns_ = 0;
    stealth_turns_ = 0;
    spec_panel_.active = false;
    job_board_.active = false;
    base_save_raw_ = sg.raw_bytes;
    base_out_c_x_ = sg.out_c_x;
    base_out_c_y_ = sg.out_c_y;
    selected_pc_ = 0;
    inv_scroll_ = 0;

    out_x_ = std::clamp(sg.world_out_x(), 0, OutdoorSector::kGridWidth * OutdoorSector::kSize - 1);
    out_y_ = std::clamp(sg.world_out_y(), 0, OutdoorSector::kGridHeight * OutdoorSector::kSize - 1);

    if (sg.in_town && sg.town_num >= 0 && sg.town_num < Town::kStandardCount) {
        town_id_ = sg.town_num;
        town_x_ = sg.town_x;
        town_y_ = sg.town_y;
        if (const auto* t = world_.town(town_id_)) {
            town_terrain_ = t->terrain;
        }
        read_object_grid(sg.town_misc.data());
        active_creatures_ = sg.town_monsters;
        if (active_creatures_.empty()) {
            if (const auto* t = world_.town(town_id_)) {
                active_creatures_ = t->creatures;
                apply_creature_start_rules(active_creatures_, *t);
            }
        }
        town_items_ = sg.town_items;
        init_creature_hp();
        town_explored_.assign(static_cast<size_t>(town_dim() * town_dim()), 0);
        mode_ = GameMode::Town;
        update_explored();
        log("Loaded " + sg.filename + ": " + town_name(town_id_));
    } else {
        town_items_.clear();
        mode_ = GameMode::Outdoors;
        update_explored();
        const auto* sec = world_.sector(out_x_ / OutdoorSector::kSize, out_y_ / OutdoorSector::kSize);
        log("Loaded " + sg.filename + ": " + (sec ? sec->name : "Outdoors"));
    }
}

bool Engine::save_current_game(const std::filesystem::path& dest_path, std::string& error) {
    SaveGame sg;
    sg.raw_bytes = base_save_raw_;
    sg.in_town = (mode_ == GameMode::Town && !encounter_.active);
    sg.age = party_age_;
    sg.gold = party_gold_;
    sg.food = party_food_;
    sg.light_level = static_cast<int16_t>(light_level_);
    sg.pcs = party_pcs_;
    sg.spec_items = spec_items_;
    sg.party_record = party_rec_;
    sg.stuff_done = stuff_done_;
    sg.boats = boats_;
    sg.in_boat = in_boat_;
    sg.horses = horses_;
    sg.in_horse = in_horse_;
    sg.out_creatures = out_creatures_;
    sg.out_explored = out_explored_;

    // Remembered towns and the current town's special flags (bit 0x02 of misc_i).
    sg.remembered_towns = town_memory_.towns;
    sg.remembered_next = town_memory_.next;
    sg.town_setup = base_town_setup_;
    for (size_t i = 0; i < specials::kTownMemorySlots; ++i) {
        uint8_t* slot = sg.town_setup.data() + i * specials::kMiscBytes;
        if (town_memory_.towns[i] != base_remembered_towns_[i]) std::fill_n(slot, specials::kMiscBytes, 0);
        if (const auto* t = world_.town(town_memory_.towns[i])) {
            specials::erased_to_misc(t->id, t->special_locs, t->special_ids, spent_specials_, slot);
        }
    }
    sg.town_misc = base_town_misc_;
    if (sg.in_town) {
        if (town_id_ != base_misc_town_) sg.town_misc.fill(0);
        if (const auto* t = world_.town(town_id_)) {
            write_object_grid(sg.town_misc.data());
            specials::erased_to_misc(t->id, t->special_locs, t->special_ids, spent_specials_,
                                     sg.town_misc.data());
        }
    }

    const int save_ox = encounter_.active ? encounter_.return_x : out_x_;
    const int save_oy = encounter_.active ? encounter_.return_y : out_y_;
    int ocx = std::clamp(static_cast<int>(base_out_c_x_), 0, OutdoorSector::kGridWidth - 2);
    int ocy = std::clamp(static_cast<int>(base_out_c_y_), 0, OutdoorSector::kGridHeight - 2);
    if (save_ox < ocx * 48 || save_ox >= ocx * 48 + 96) {
        ocx = std::clamp(save_ox / 48, 0, OutdoorSector::kGridWidth - 2);
    }
    if (save_oy < ocy * 48 || save_oy >= ocy * 48 + 96) {
        ocy = std::clamp(save_oy / 48, 0, OutdoorSector::kGridHeight - 2);
    }
    sg.out_c_x = static_cast<uint8_t>(ocx);
    sg.out_c_y = static_cast<uint8_t>(ocy);
    sg.p_loc_x = static_cast<uint8_t>(std::clamp(save_ox - ocx * 48, 0, 95));
    sg.p_loc_y = static_cast<uint8_t>(std::clamp(save_oy - ocy * 48, 0, 95));

    sg.town_num = static_cast<int16_t>(town_id_);
    sg.town_x = static_cast<uint8_t>(town_x_);
    sg.town_y = static_cast<uint8_t>(town_y_);
    sg.town_monsters = active_creatures_;
    sg.town_items = town_items_;

    return world_.write_save(sg, dest_path, error);
}

void Engine::toggle_fullscreen() {
    fullscreen_ = !fullscreen_;
    if (window_) {
        SDL_SetWindowFullscreen(window_, fullscreen_ ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    }
}

void Engine::refresh_save_list() {
    saves_.clear();
    std::error_code ec;
    std::vector<std::filesystem::path> paths;
    for (const auto& entry : std::filesystem::directory_iterator(data_dir_, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        std::string ext = entry.path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (ext == ".sav") paths.push_back(entry.path());
    }
    std::sort(paths.begin(), paths.end());
    for (const auto& p : paths) {
        SaveGame sg;
        std::string err;
        if (world_.load_save(p, sg, err)) saves_.push_back(std::move(sg));
    }
}

void Engine::open_save_menu(bool saving) {
    refresh_save_list();
    talk_.active = popup_.active = spells_.active = shop_.active = charsheet_.active = container_.active = alchemy_.active = item_info_.active = spell_shop_.active = job_board_.active = false;
    pc_pick_.active = false;
    save_menu_.active = true;
    save_menu_.saving = saving;
}

void Engine::open_party_create() {
    save_menu_.active = false;
    create_ = PartyCreateState{};
    create_.pcs = {{
        {"Alaric", 0, 0, 0, 1},
        {"Bryn",   2, 0, 8, 2},
        {"Kael",   1, 1, 16, 5},
        {"Lyra",   0, 2, 4, 4},
        {"Orin",   0, 3, 24, 3},
        {"Sera",   0, 4, 28, 6},
    }};
    mode_ = GameMode::PartyCreate;
    SDL_StartTextInput();
}

void Engine::start_new_party() {
    SDL_StopTextInput();
    party_pcs_.fill(PcRecord{});
    auto give_master = [&](PcRecord& pc, int code, bool eq) {
        if (code > 0 && static_cast<size_t>(code) < tables_.master_items.size()) {
            PcItem it = make_pc_item(code);
            it.equipped = eq;
            it.identified = true;
            pc.items.push_back(std::move(it));
        }
    };
    for (size_t i = 0; i < 6; ++i) {
        const auto& cfg = create_.pcs[i];
        auto& pc = party_pcs_[i];
        pc.main_status = 1;
        pc.name = cfg.name.empty() ? ("Hero " + std::to_string(i + 1)) : cfg.name;
        pc.race = static_cast<int16_t>(cfg.race);
        pc.which_graphic = static_cast<int16_t>(cfg.graphic);
        pc.level = 1;
        pc.skill_pts = 5;
        pc.skills.fill(0);
        pc.traits.fill(0);
        // The EXE's trait bytes (PC + 0x70c) are numbered from 1: 1 Toughness
        // (FUN_10b0_9676), 2 Magically Apt, 3 Ambidextrous (FUN_1018_0edd),
        // 4 Nimble Fingers, 5 Cave Lore, 6 Woodsman, 10 Recuperation, 13 Frail,
        // 14 Chronic Disease; byte 0 is unused.
        if (cfg.trait == 1) pc.traits[1] = 1;       // Toughness
        else if (cfg.trait == 2) pc.traits[3] = 1;  // Ambidextrous
        else if (cfg.trait == 3) pc.traits[2] = 1;  // Magically Apt
        else if (cfg.trait == 4) pc.traits[4] = 1;  // Nimble Fingers
        else if (cfg.trait == 5) pc.traits[5] = 1;  // Cave Lore
        else if (cfg.trait == 6) pc.traits[10] = 1; // Recuperation
        pc.skills[0] = 4; pc.skills[1] = 4; pc.skills[2] = 4; // Str/Dex/Int
        if (cfg.race == 1) { pc.skills[1] += 2; pc.skills[7] += 2; } // Nephilim
        if (cfg.race == 2) { pc.skills[0] += 2; pc.skills[4] += 2; } // Slith
        if (cfg.preset == 0) { // Fighter
            pc.skills[0] += 3; pc.skills[3] = 4; pc.skills[8] = 3;
            pc.max_health = pc.cur_health = 32;
            give_master(pc, 4, true); give_master(pc, 73, true);
        } else if (cfg.preset == 1) { // Archer
            pc.skills[1] += 3; pc.skills[7] = 4; pc.skills[3] = 2;
            pc.max_health = pc.cur_health = 26;
            give_master(pc, 2, true); give_master(pc, 70, true);
        } else if (cfg.preset == 2) { // Rogue
            pc.skills[1] += 3; pc.skills[14] = 3; pc.skills[15] = 4; pc.skills[3] = 3;
            pc.max_health = pc.cur_health = 26;
            give_master(pc, 2, true); give_master(pc, 70, true);
        } else if (cfg.preset == 3) { // Mage
            pc.skills[2] += 3; pc.skills[9] = 3; pc.skills[12] = 2;
            pc.max_health = pc.cur_health = 20;
            pc.max_sp = pc.cur_sp = 28;
            for (int s : {0, 1, 2, 3, 6, 11, 20}) pc.mage_spells[static_cast<size_t>(s)] = 1;
            give_master(pc, 1, true);
        } else { // Priest
            pc.skills[2] += 3; pc.skills[10] = 3; pc.skills[12] = 2;
            pc.max_health = pc.cur_health = 22;
            pc.max_sp = pc.cur_sp = 28;
            for (int s : {0, 1, 2, 3, 4, 7, 11}) pc.priest_spells[static_cast<size_t>(s)] = 1;
            give_master(pc, 1, true);
        }
    }
    base_save_raw_.clear();
    spent_specials_.clear();
    town_memory_ = specials::TownMemory{};
    base_remembered_towns_ = town_memory_.towns;
    base_town_setup_.fill(0);
    base_town_misc_.fill(0);
    base_misc_town_ = -1;
    mode_ = GameMode::Outdoors; // so enter_town below doesn't remember the old game's town
    party_age_ = 0;
    party_gold_ = 350;
    party_food_ = 120;
    light_level_ = 0;
    bless_turns_ = haste_turns_ = flying_turns_ = stealth_turns_ = 0;
    spec_panel_.active = false;
    job_board_.active = false;
    stuff_done_.fill(0);
    party_rec_.fill(0);
    init_party_record_defaults();
    restock_merchants(); // FUN_10b0_053c (Code23) stocks the wandering merchants for a new party
    generate_job_offers(); // and fills the job boards (FUN_1008_3c91)
    pending_exit_pos_.reset();
    spec_items_.fill(0);
    spec_items_[0] = 1; // Map of Krizsan Province
    boats_.fill(VehicleRecord{});
    horses_.fill(VehicleRecord{});
    in_boat_ = in_horse_ = 0;
    out_creatures_.fill(OutdoorCreature{});
    out_explored_.fill(0);
    disarmed_traps_.clear();
    selected_pc_ = 0;
    inv_scroll_ = 0;
    out_x_ = 428;
    out_y_ = 447;
    enter_town(0, 0);
    show_popup("New Adventure",
               "Your new party steps onto the surface of Valorim at Krizsan!\n\n"
               "Use F2 anytime to save to a player slot, X to spend your 5 starting skill points, "
               "and talk to locals for quests, spells, and gear.");
}

void Engine::handle_event(const SDL_Event& ev, bool& running) {
    if (ev.type == SDL_QUIT) {
        running = false;
        return;
    }
    if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_F10 && mode_ != GameMode::PartyCreate) {
        settings_.active = !settings_.active;
        return;
    }
    if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_F11) {
        toggle_fullscreen();
        return;
    }

    if (settings_.active) {
        if (ev.type == SDL_KEYDOWN) {
            const SDL_Keycode key = ev.key.keysym.sym;
            if (key == SDLK_ESCAPE) settings_.active = false;
            else if (key == SDLK_LEFT || key == SDLK_MINUS) {
                settings_.sfx_volume = std::max(0, settings_.sfx_volume - 16);
                assets_.set_sfx_volume(settings_.sfx_volume);
            } else if (key == SDLK_RIGHT || key == SDLK_EQUALS) {
                settings_.sfx_volume = std::min(128, settings_.sfx_volume + 16);
                assets_.set_sfx_volume(settings_.sfx_volume);
            }
        } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
            const int mx = ev.button.x, my = ev.button.y;
            auto hit = [&](const SDL_Rect& r) { return mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h; };
            if (mx >= 210 && mx <= 290 && my >= 352 && my <= 376) { settings_.active = false; return; }
            if (hit(settings_.mute_rect)) { sfx_enabled_ = !sfx_enabled_; return; }
            if (hit(settings_.vol_down_rect)) {
                settings_.sfx_volume = std::max(0, settings_.sfx_volume - 16);
                assets_.set_sfx_volume(settings_.sfx_volume);
                if (sfx_enabled_) assets_.play_sound(kSfxClick);
                return;
            }
            if (hit(settings_.vol_up_rect)) {
                settings_.sfx_volume = std::min(128, settings_.sfx_volume + 16);
                assets_.set_sfx_volume(settings_.sfx_volume);
                if (sfx_enabled_) assets_.play_sound(kSfxClick);
                return;
            }
            if (hit(settings_.fs_rect)) { toggle_fullscreen(); return; }
            if (hit(settings_.los_rect)) { full_bright_ = !full_bright_; return; }
            if (hit(settings_.noclip_rect)) { noclip_ = !noclip_; return; }
            if (hit(settings_.help_rect)) { settings_.active = false; open_help_popup(); return; }
        }
        return;
    }

    if (save_menu_.active) {
        static constexpr const char* kSaveSlots[5] = {
            "exile3_slot1.sav", "exile3_slot2.sav", "exile3_slot3.sav", "exile3_slot4.sav", "exile3_save.sav"
        };
        auto do_slot = [&](size_t idx) {
            if (save_menu_.saving) {
                if (idx >= 5) return;
                std::string err;
                if (save_current_game(data_dir_ / kSaveSlots[idx], err)) {
                    log(std::string("Saved to ") + kSaveSlots[idx]);
                    refresh_save_list();
                } else {
                    log("Save failed: " + err);
                }
                save_menu_.active = false;
            } else {
                if (idx < saves_.size()) {
                    save_menu_.active = false;
                    load_save_slot(idx);
                }
            }
        };
        if (ev.type == SDL_KEYDOWN) {
            const SDL_Keycode key = ev.key.keysym.sym;
            if (key == SDLK_ESCAPE) save_menu_.active = false;
            else if (key >= SDLK_1 && key <= SDLK_8) do_slot(static_cast<size_t>(key - SDLK_1));
        } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
            const int mx = ev.button.x, my = ev.button.y;
            if (mx >= 430 && mx <= 510 && my >= 384 && my <= 408) { save_menu_.active = false; return; }
            for (size_t i = 0; i < save_menu_.hit_rects.size(); ++i) {
                const auto& r = save_menu_.hit_rects[i];
                if (mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h) {
                    do_slot(i);
                    return;
                }
            }
        }
        return;
    }

    if (mode_ == GameMode::PartyCreate) {
        auto& pc = create_.pcs[static_cast<size_t>(create_.selected)];
        if (ev.type == SDL_TEXTINPUT) {
            for (const char* p = ev.text.text; *p; ++p) {
                if (pc.name.size() < 16 && std::isprint(static_cast<unsigned char>(*p))) pc.name.push_back(*p);
            }
            return;
        }
        if (ev.type == SDL_KEYDOWN) {
            const SDL_Keycode key = ev.key.keysym.sym;
            if (key == SDLK_ESCAPE) { SDL_StopTextInput(); mode_ = GameMode::Title; }
            else if (key == SDLK_RETURN) { start_new_party(); }
            else if (key == SDLK_BACKSPACE && !pc.name.empty()) { pc.name.pop_back(); }
            else if (key == SDLK_TAB) { create_.selected = (create_.selected + 1) % 6; }
            else if (key == SDLK_LEFTBRACKET) { pc.graphic = (pc.graphic + 35) % 36; }
            else if (key == SDLK_RIGHTBRACKET) { pc.graphic = (pc.graphic + 1) % 36; }
            else if (key >= SDLK_1 && key <= SDLK_6 && (ev.key.keysym.mod & KMOD_CTRL)) {
                create_.selected = static_cast<int>(key - SDLK_1);
            }
        } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
            const int mx = ev.button.x, my = ev.button.y;
            auto hit = [&](const SDL_Rect& r) { return mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h; };
            for (int i = 0; i < 6; ++i) {
                if (hit(create_.row_rects[static_cast<size_t>(i)])) { create_.selected = i; return; }
            }
            if (hit(create_.race_rect)) { pc.race = (pc.race + 1) % 3; return; }
            if (hit(create_.preset_rect)) { pc.preset = (pc.preset + 1) % 5; return; }
            if (hit(create_.trait_rect)) { pc.trait = (pc.trait + 1) % 7; return; }
            if (hit(create_.prev_pic_rect)) { pc.graphic = (pc.graphic + 35) % 36; return; }
            if (hit(create_.next_pic_rect)) { pc.graphic = (pc.graphic + 1) % 36; return; }
            if (hit(create_.start_rect)) { start_new_party(); return; }
            if (hit(create_.back_rect)) { SDL_StopTextInput(); mode_ = GameMode::Title; return; }
        }
        return;
    }

    if (spell_shop_.active) {
        if (ev.type == SDL_KEYDOWN) {
            const SDL_Keycode key = ev.key.keysym.sym;
            if (key == SDLK_ESCAPE) spell_shop_.active = false;
            else if (key == SDLK_TAB) { selected_pc_ = (selected_pc_ + 1) % 6; inv_scroll_ = 0; }
            else if (key == SDLK_UP || key == SDLK_PAGEUP) spell_shop_.scroll = std::max(0, spell_shop_.scroll - 1);
            else if (key == SDLK_DOWN || key == SDLK_PAGEDOWN) spell_shop_.scroll += 1;
            else if (key >= SDLK_1 && key <= SDLK_7) buy_spell(static_cast<size_t>(spell_shop_.scroll + (key - SDLK_1)));
        } else if (ev.type == SDL_MOUSEWHEEL) {
            spell_shop_.scroll = std::max(0, spell_shop_.scroll - ev.wheel.y);
        } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
            const int mx = ev.button.x, my = ev.button.y;
            if (mx >= kStatX && mx <= kStatX + 270 && my >= kStatY + 17 && my < kStatY + 95) {
                const int row = (my - (kStatY + 17)) / 13;
                if (row >= 0 && row < 6) { selected_pc_ = row; inv_scroll_ = 0; }
                return;
            }
            if (mx >= 140 && mx <= 168 && my >= 352 && my <= 376) { spell_shop_.scroll = std::max(0, spell_shop_.scroll - 3); return; }
            if (mx >= 172 && mx <= 200 && my >= 352 && my <= 376) { spell_shop_.scroll += 3; return; }
            if (mx >= 210 && mx <= 290 && my >= 352 && my <= 376) { spell_shop_.active = false; return; }
            for (size_t i = 0; i < spell_shop_.hit_rects.size(); ++i) {
                const auto& r = spell_shop_.hit_rects[i];
                if (mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h) {
                    buy_spell(static_cast<size_t>(spell_shop_.scroll) + i);
                    return;
                }
            }
        }
        return;
    }

    if (popup_.active) {
        if (popup_.on_choice) {
            if (ev.type == SDL_KEYDOWN) {
                const SDL_Keycode key = ev.key.keysym.sym;
                if (key == SDLK_y || key == SDLK_RETURN) {
                    auto cb = std::move(popup_.on_choice);
                    popup_.active = false;
                    cb(true);
                    if (!popup_.active) close_popup();
                } else if (key == SDLK_n || key == SDLK_ESCAPE) {
                    auto cb = std::move(popup_.on_choice);
                    popup_.active = false;
                    cb(false);
                    if (!popup_.active) close_popup();
                }
            } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
                const int mx = ev.button.x, my = ev.button.y;
                if (my >= 276 && my <= 298) {
                    if (mx >= 52 && mx <= 144) {
                        auto cb = std::move(popup_.on_choice);
                        popup_.active = false;
                        cb(true);
                        if (!popup_.active) close_popup();
                    } else if (mx >= 166 && mx <= 258) {
                        auto cb = std::move(popup_.on_choice);
                        popup_.active = false;
                        cb(false);
                        if (!popup_.active) close_popup();
                    }
                }
            }
            return;
        }
        if ((ev.type == SDL_KEYDOWN &&
             (ev.key.keysym.sym == SDLK_ESCAPE || ev.key.keysym.sym == SDLK_RETURN || ev.key.keysym.sym == SDLK_SPACE)) ||
            ev.type == SDL_MOUSEBUTTONDOWN) {
            close_popup();
        }
        return;
    }

    if (container_.active) {
        if (ev.type == SDL_KEYDOWN) {
            const SDL_Keycode key = ev.key.keysym.sym;
            if (key == SDLK_ESCAPE || key == SDLK_RETURN || key == SDLK_SPACE) container_.active = false;
            else if (key == SDLK_a) take_all_container_items();
            else if (key >= SDLK_1 && key <= SDLK_9) take_container_item(static_cast<size_t>(key - SDLK_1));
        } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
            const int mx = ev.button.x, my = ev.button.y;
            if (mx >= 210 && mx <= 290 && my >= 352 && my <= 376) { container_.active = false; return; }
            if (mx >= 22 && mx <= 122 && my >= 352 && my <= 376) { take_all_container_items(); return; }
            for (size_t i = 0; i < container_.hit_rects.size(); ++i) {
                const auto& r = container_.hit_rects[i];
                if (mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h) {
                    take_container_item(i);
                    return;
                }
            }
        }
        return;
    }

    if (pc_pick_.active) {
        if (ev.type == SDL_KEYDOWN) {
            const SDL_Keycode key = ev.key.keysym.sym;
            if (key == SDLK_ESCAPE) { pc_pick_.active = false; log("  Spell cancelled."); }
            else if (key >= SDLK_1 && key <= SDLK_6) pc_pick_choose(static_cast<int>(key - SDLK_1));
        } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
            const int mx = ev.button.x, my = ev.button.y;
            if (ev.button.button == SDL_BUTTON_RIGHT) { pc_pick_.active = false; log("  Spell cancelled."); }
            else if (mx >= kStatX && mx <= kStatX + 270 && my >= kStatY + 17 && my < kStatY + 95)
                pc_pick_choose((my - (kStatY + 17)) / 13);
        }
        return;
    }

    if (targeting_.active) {
        const int dim = town_dim();
        if (ev.type == SDL_MOUSEMOTION) {
            const int rx = ev.motion.x - kViewX, ry = ev.motion.y - kViewY;
            if (rx >= 0 && ry >= 0 && rx < kViewTiles * Assets::kTileW && ry < kViewTiles * Assets::kTileH) {
                targeting_.x = std::clamp(active_x() + rx / Assets::kTileW - 4, 0, dim - 1);
                targeting_.y = std::clamp(active_y() + ry / Assets::kTileH - 4, 0, dim - 1);
            }
        } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
            if (ev.button.button == SDL_BUTTON_RIGHT) {
                targeting_.active = false;
                log("Targeting cancelled.");
            } else {
                const int rx = ev.button.x - kViewX, ry = ev.button.y - kViewY;
                if (rx >= 0 && ry >= 0 && rx < kViewTiles * Assets::kTileW && ry < kViewTiles * Assets::kTileH) {
                    targeting_.x = std::clamp(active_x() + rx / Assets::kTileW - 4, 0, dim - 1);
                    targeting_.y = std::clamp(active_y() + ry / Assets::kTileH - 4, 0, dim - 1);
                    execute_targeted_spell(targeting_.pending_spell, targeting_.x, targeting_.y);
                }
            }
        } else if (ev.type == SDL_KEYDOWN) {
            const SDL_Keycode key = ev.key.keysym.sym;
            if (key == SDLK_ESCAPE) { targeting_.active = false; log("Targeting cancelled."); }
            else if (key == SDLK_SPACE && targeting_.exe) exe_target_space();
            else if (key == SDLK_RETURN || key == SDLK_SPACE) execute_targeted_spell(targeting_.pending_spell, targeting_.x, targeting_.y);
            else if (key == SDLK_UP || key == SDLK_w) targeting_.y = std::max(0, targeting_.y - 1);
            else if (key == SDLK_DOWN || key == SDLK_s) targeting_.y = std::min(dim - 1, targeting_.y + 1);
            else if (key == SDLK_LEFT || key == SDLK_a) targeting_.x = std::max(0, targeting_.x - 1);
            else if (key == SDLK_RIGHT || key == SDLK_d) targeting_.x = std::min(dim - 1, targeting_.x + 1);
        }
        return;
    }

    if (job_board_.active) { // FUN_1008_3e97: Take buttons 5/7/9/11, Done (item 1)
        if (ev.type == SDL_KEYDOWN) {
            const SDL_Keycode key = ev.key.keysym.sym;
            if (key == SDLK_ESCAPE || key == SDLK_RETURN || key == SDLK_SPACE) job_board_.active = false;
            else if (key >= SDLK_1 && key <= SDLK_4) take_job_offer(static_cast<int>(key - SDLK_1));
        } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
            const int mx = ev.button.x, my = ev.button.y;
            if (mx >= 210 && mx <= 290 && my >= 352 && my <= 376) { job_board_.active = false; return; }
            for (int i = 0; i < 4; ++i) {
                const auto& r = job_board_.take_rects[static_cast<size_t>(i)];
                if (r.w > 0 && mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h) {
                    take_job_offer(i);
                    return;
                }
            }
        }
        return;
    }

    if (spec_panel_.active) {
        if (ev.type == SDL_KEYDOWN) {
            const SDL_Keycode key = ev.key.keysym.sym;
            if (key == SDLK_ESCAPE) spec_panel_.active = false;
            else if (key == SDLK_UP || key == SDLK_PAGEUP) spec_panel_.scroll = std::max(0, spec_panel_.scroll - 1);
            else if (key == SDLK_DOWN || key == SDLK_PAGEDOWN) spec_panel_.scroll += 1;
            else if (key >= SDLK_1 && key <= SDLK_7) {
                const size_t idx = static_cast<size_t>(spec_panel_.scroll + (key - SDLK_1));
                if (idx < spec_panel_.owned_ids.size()) use_spec_item(spec_panel_.owned_ids[idx]);
            }
        } else if (ev.type == SDL_MOUSEWHEEL) {
            spec_panel_.scroll = std::max(0, spec_panel_.scroll - ev.wheel.y);
        } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
            const int mx = ev.button.x, my = ev.button.y;
            if (mx >= 140 && mx <= 168 && my >= 352 && my <= 376) { spec_panel_.scroll = std::max(0, spec_panel_.scroll - 3); return; }
            if (mx >= 172 && mx <= 200 && my >= 352 && my <= 376) { spec_panel_.scroll += 3; return; }
            if (mx >= 210 && mx <= 290 && my >= 352 && my <= 376) { spec_panel_.active = false; return; }
            for (size_t i = 0; i < spec_panel_.hit_rects.size(); ++i) {
                const auto& r = spec_panel_.hit_rects[i];
                if (mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h) {
                    const size_t idx = static_cast<size_t>(spec_panel_.scroll) + i;
                    if (idx < spec_panel_.owned_ids.size()) use_spec_item(spec_panel_.owned_ids[idx]);
                    return;
                }
            }
        }
        return;
    }

    if (alchemy_.active) {
        if (ev.type == SDL_KEYDOWN) {
            const SDL_Keycode key = ev.key.keysym.sym;
            if (key == SDLK_ESCAPE || key == SDLK_y) alchemy_.active = false;
            else if (key >= SDLK_a && key < SDLK_a + 17) brew_recipe(static_cast<int>(key - SDLK_a));
        } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
            const int mx = ev.button.x, my = ev.button.y;
            if (mx >= 210 && mx <= 290 && my >= 352 && my <= 376) { alchemy_.active = false; return; }
            for (size_t i = 0; i < alchemy_.hit_rects.size(); ++i) {
                const auto& r = alchemy_.hit_rects[i];
                if (mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h) {
                    brew_recipe(static_cast<int>(i));
                    return;
                }
            }
        }
        return;
    }

    if (item_info_.active) {
        if (ev.type == SDL_KEYDOWN) {
            const SDL_Keycode key = ev.key.keysym.sym;
            if (key == SDLK_ESCAPE || key == SDLK_i) item_info_.active = false;
            else if (key == SDLK_u) { item_info_.active = false; use_or_equip_item(item_info_.item_idx); }
            else if (key == SDLK_d) { item_info_.active = false; drop_item(item_info_.item_idx); }
            else if (key == SDLK_e) { enchant_item(item_info_.item_idx); }
            else if (key >= SDLK_1 && key <= SDLK_6) give_item_to_pc(item_info_.item_idx, static_cast<int>(key - SDLK_1));
        } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
            const int mx = ev.button.x, my = ev.button.y;
            auto hit = [&](const SDL_Rect& r) { return r.w > 0 && mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h; };
            if (mx >= 210 && mx <= 290 && my >= 352 && my <= 376) { item_info_.active = false; return; }
            if (hit(item_info_.use_rect)) { item_info_.active = false; use_or_equip_item(item_info_.item_idx); return; }
            if (hit(item_info_.id_rect)) { identify_item(item_info_.item_idx, 25); return; }
            if (hit(item_info_.enchant_rect)) { enchant_item(item_info_.item_idx); return; }
            if (hit(item_info_.drop_rect)) { item_info_.active = false; drop_item(item_info_.item_idx); return; }
            for (int i = 0; i < 6; ++i) {
                if (hit(item_info_.give_rects[static_cast<size_t>(i)])) {
                    give_item_to_pc(item_info_.item_idx, i);
                    return;
                }
            }
        }
        return;
    }

    if (spells_.active) {
        if (ev.type == SDL_KEYDOWN) {
            const SDL_Keycode key = ev.key.keysym.sym;
            if (key == SDLK_ESCAPE || key == SDLK_p) {
                spells_.active = false;
            } else if (key == SDLK_TAB) {
                spells_.priest_tab = !spells_.priest_tab;
                spells_.scroll = 0;
            } else if (key == SDLK_UP || key == SDLK_PAGEUP) {
                spells_.scroll = std::max(0, spells_.scroll - 1);
            } else if (key == SDLK_DOWN || key == SDLK_PAGEDOWN) {
                spells_.scroll += 1;
            } else if (key >= SDLK_1 && key <= SDLK_7) {
                const size_t idx = static_cast<size_t>(spells_.scroll + (key - SDLK_1));
                if (idx < spells_.shown_spells.size()) cast_spell(spells_.shown_spells[idx]);
            }
        } else if (ev.type == SDL_MOUSEWHEEL) {
            spells_.scroll = std::max(0, spells_.scroll - ev.wheel.y);
        } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
            const int mx = ev.button.x, my = ev.button.y;
            if (mx >= 22 && mx <= 130 && my >= 46 && my <= 68) { spells_.priest_tab = false; spells_.scroll = 0; return; }
            if (mx >= 136 && mx <= 244 && my >= 46 && my <= 68) { spells_.priest_tab = true; spells_.scroll = 0; return; }
            if (mx >= 140 && mx <= 168 && my >= 352 && my <= 376) { spells_.scroll = std::max(0, spells_.scroll - 3); return; }
            if (mx >= 172 && mx <= 200 && my >= 352 && my <= 376) { spells_.scroll += 3; return; }
            if (mx >= 210 && mx <= 290 && my >= 352 && my <= 376) { spells_.active = false; return; }
            for (const auto& sp : spells_.shown_spells) {
                if (sp.hit_rect.w > 0 && mx >= sp.hit_rect.x && mx < sp.hit_rect.x + sp.hit_rect.w &&
                    my >= sp.hit_rect.y && my < sp.hit_rect.y + sp.hit_rect.h) {
                    cast_spell(sp);
                    return;
                }
            }
        }
        return;
    }

    if (shop_.active) {
        if (ev.type == SDL_KEYDOWN) {
            const SDL_Keycode key = ev.key.keysym.sym;
            if (key == SDLK_ESCAPE) shop_.active = false;
            else if (key == SDLK_TAB) {
                selected_pc_ = (selected_pc_ + 1) % 6;
                if (shop_.exe_type == 3) exe_shop(3, 0, 0, shop_.exe_level, shop_.title);
            }
            else if (key == SDLK_PAGEUP || key == SDLK_UP) shop_.scroll = std::max(0, shop_.scroll - 1);
            else if (key == SDLK_PAGEDOWN || key == SDLK_DOWN) shop_.scroll += 1;
            else if (key >= SDLK_1 && key <= SDLK_7) {
                const size_t idx = static_cast<size_t>(shop_.scroll + (key - SDLK_1));
                if (shop_.selling) sell_pc_item(idx); else buy_shop_item(idx);
            }
        } else if (ev.type == SDL_MOUSEWHEEL) {
            shop_.scroll = std::max(0, shop_.scroll - ev.wheel.y);
        } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
            const int mx = ev.button.x, my = ev.button.y;
            if (mx >= 140 && mx <= 168 && my >= 352 && my <= 376) { shop_.scroll = std::max(0, shop_.scroll - 3); return; }
            if (mx >= 172 && mx <= 200 && my >= 352 && my <= 376) { shop_.scroll += 3; return; }
            if (mx >= 210 && mx <= 290 && my >= 352 && my <= 376) { shop_.active = false; return; }
            for (size_t i = 0; i < shop_.hit_rects.size(); ++i) {
                const auto& r = shop_.hit_rects[i];
                if (mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h) {
                    const size_t idx = static_cast<size_t>(shop_.scroll) + i;
                    if (shop_.selling) sell_pc_item(idx); else buy_shop_item(idx);
                    return;
                }
            }
        }
        return;
    }

    if (charsheet_.active) {
        if (ev.type == SDL_KEYDOWN) {
            const SDL_Keycode key = ev.key.keysym.sym;
            if (key == SDLK_ESCAPE || key == SDLK_x) charsheet_.active = false;
            else if (key >= SDLK_1 && key <= SDLK_6) selected_pc_ = static_cast<int>(key - SDLK_1);
        } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
            const int mx = ev.button.x, my = ev.button.y;
            if (mx >= 210 && mx <= 290 && my >= 352 && my <= 376) { charsheet_.active = false; return; }
            auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
            if (pc.skill_pts > 0) {
                for (size_t s = 0; s < 19; ++s) {
                    const auto& r = charsheet_.plus_rects[s];
                    if (mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h) {
                        ++pc.skills[s];
                        --pc.skill_pts;
                        if (sfx_enabled_) assets_.play_sound(1);
                        log(pc.name + " increased skill #" + std::to_string(s) + ".");
                        return;
                    }
                }
            }
        }
        return;
    }

    if (talk_.active) {
        if (talk_.ask_mode) {
            if (ev.type == SDL_TEXTINPUT) {
                for (const char* p = ev.text.text; *p; ++p) {
                    if (talk_.ask_input.size() < 16 && std::isprint(static_cast<unsigned char>(*p))) talk_.ask_input.push_back(*p);
                }
                return;
            }
            if (ev.type == SDL_KEYDOWN) {
                const SDL_Keycode key = ev.key.keysym.sym;
                if (key == SDLK_ESCAPE) { talk_.ask_mode = false; SDL_StopTextInput(); }
                else if (key == SDLK_BACKSPACE && !talk_.ask_input.empty()) talk_.ask_input.pop_back();
                else if (key == SDLK_RETURN) {
                    const std::string q = talk_.ask_input;
                    talk_.ask_mode = false;
                    talk_.ask_input.clear();
                    SDL_StopTextInput();
                    submit_talk_ask(q);
                }
                return;
            }
        }
        if (ev.type == SDL_KEYDOWN) {
            const SDL_Keycode key = ev.key.keysym.sym;
            if (key == SDLK_ESCAPE || key == SDLK_RETURN || key == SDLK_SPACE) {
                talk_.active = false;
            } else if (key == SDLK_a) {
                talk_.ask_mode = true;
                talk_.ask_input.clear();
                SDL_StartTextInput();
            } else if (key >= SDLK_1 && key <= SDLK_9) {
                const size_t idx = static_cast<size_t>(key - SDLK_1);
                if (idx < talk_.topics.size()) activate_talk_topic(talk_.topics[idx]);
            }
        } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
            const int mx = ev.button.x, my = ev.button.y;
            if (mx >= talk_.ask_rect.x && mx < talk_.ask_rect.x + talk_.ask_rect.w &&
                my >= talk_.ask_rect.y && my < talk_.ask_rect.y + talk_.ask_rect.h) {
                talk_.ask_mode = true;
                talk_.ask_input.clear();
                SDL_StartTextInput();
                return;
            }
            for (const auto& tp : talk_.topics) {
                if (mx >= tp.hit_rect.x && mx < tp.hit_rect.x + tp.hit_rect.w &&
                    my >= tp.hit_rect.y && my < tp.hit_rect.y + tp.hit_rect.h) {
                    activate_talk_topic(tp);
                    return;
                }
            }
            if (mx >= 210 && mx <= 290 && my >= 352 && my <= 376) {
                talk_.ask_mode = false;
                SDL_StopTextInput();
                talk_.active = false;
            }
        }
        return;
    }

    if (ev.type == SDL_MOUSEMOTION && mode_ != GameMode::Title) {
        const int rx = ev.motion.x - kViewX;
        const int ry = ev.motion.y - kViewY;
        if (rx >= 0 && ry >= 0 && rx < kViewTiles * Assets::kTileW && ry < kViewTiles * Assets::kTileH) {
            hover_tx_ = rx / Assets::kTileW;
            hover_ty_ = ry / Assets::kTileH;
        }
        return;
    }

    if (ev.type == SDL_MOUSEWHEEL && mode_ != GameMode::Title) {
        inv_scroll_ = std::max(0, inv_scroll_ - ev.wheel.y);
        return;
    }

    if (ev.type == SDL_MOUSEBUTTONDOWN) {
        const int mx = ev.button.x, my = ev.button.y;
        if (mode_ == GameMode::Title) {
            if (mx >= 48 && mx <= 168 && my >= 442 && my <= 462) { open_party_create(); return; }
            if (mx >= 178 && mx <= 298 && my >= 442 && my <= 462) { open_save_menu(false); return; }
            if (!saves_.empty()) load_save_slot(0);
            else open_party_create();
            return;
        }
        // Click on BUTTONS.BMP toolbar under viewport
        if (mx >= 12 && mx < 12 + 259 && my >= 389 && my < 389 + 37) {
            click_toolbar_button((mx - 12) / 37, my - 389);
            return;
        }
        // Click on 9x9 viewport: right-click Look, left-click talk/attack NPC or step toward tile!
        if (mx >= kViewX && my >= kViewY &&
            mx < kViewX + kViewTiles * Assets::kTileW && my < kViewY + kViewTiles * Assets::kTileH) {
            const int vx = (mx - kViewX) / Assets::kTileW;
            const int vy = (my - kViewY) / Assets::kTileH;
            const int cx = (mode_ == GameMode::Outdoors) ? out_x_ : active_x();
            const int cy = (mode_ == GameMode::Outdoors) ? out_y_ : active_y();
            const int tx = cx + vx - 4;
            const int ty = cy + vy - 4;
            if (ev.button.button == SDL_BUTTON_RIGHT) {
                inspect_tile(tx, ty);
                return;
            }
            if (mode_ == GameMode::Town) {
                if (auto* m = monster_at_mut(tx, ty)) {
                    const int d = std::max(std::abs(tx - cx), std::abs(ty - cy));
                    if (m->attitude != 1 && d <= 2) {
                        start_talk(*m);
                        return;
                    } else if (m->attitude == 1 && d <= 12 && is_tile_visible(tx, ty)) {
                        last_ranged_ap_ = 0;
                        attack_monster(*m, d > 1);
                        const int cost = d > 1 ? last_ranged_ap_ : 4; // FUN_10b0_a346
                        if (mode_ == GameMode::Town && cost > 0) consume_ap(cost);
                        return;
                    }
                }
            }
            const int sx = (vx > 4) ? 1 : (vx < 4 ? -1 : 0);
            const int sy = (vy > 4) ? 1 : (vy < 4 ? -1 : 0);
            if (sx == 0 && sy == 0) {
                party_enter_fields(active_x(), active_y()); // FUN_10c0_19b2
                if (combat_mode_) { combat_pcs_[static_cast<size_t>(selected_pc_)].ap = 0; next_combat_pc(); }
                else if (mode_ == GameMode::Town || mode_ == GameMode::Outdoors) { advance_turn(); log("Wait."); }
            } else {
                move_player(sx, sy);
            }
            return;
        }
        // Click on STATAREA PC rows (left = select, right = swap with selected PC)
        if (mx >= kStatX && mx <= kStatX + 270 && my >= kStatY + 17 && my < kStatY + 95) {
            const int row = (my - (kStatY + 17)) / 13;
            if (row >= 0 && row < 6) {
                if (ev.button.button == SDL_BUTTON_RIGHT) {
                    swap_party_members(selected_pc_, row);
                } else {
                    selected_pc_ = row;
                    inv_scroll_ = 0;
                }
            }
            return;
        }
        // Click on STATAREA top '?' Help button (next to Day)
        if (mx >= kStatX + 248 && mx <= kStatX + 270 && my >= kStatY + 97 && my <= kStatY + 115) {
            if (sfx_enabled_) assets_.play_sound(kSfxClick);
            open_help_popup();
            return;
        }
        // Click on STATAREA Inventory scrollbar (right edge of inventory)
        if (mx >= kStatX + 253 && mx <= kStatX + 270 && my >= kStatY + 134 && my < kStatY + 234) {
            if (my < kStatY + 184) inv_scroll_ = std::max(0, inv_scroll_ - 3);
            else inv_scroll_ += 3;
            if (sfx_enabled_) assets_.play_sound(kSfxClick);
            return;
        }
        // Click on STATAREA Inventory rows (left = use/equip, Shift+click / middle = info & transfer, right = drop)
        if (mx >= kStatX + 4 && mx <= kStatX + 216 && my >= kStatY + 136 && my < kStatY + 234) {
            const int row = (my - (kStatY + 136)) / 14;
            const size_t idx = static_cast<size_t>(inv_scroll_ + row);
            if (ev.button.button == SDL_BUTTON_RIGHT) {
                drop_item(idx);
            } else if (ev.button.button == SDL_BUTTON_MIDDLE || (SDL_GetModState() & KMOD_SHIFT)) {
                open_item_info(idx);
            } else {
                use_or_equip_item(idx);
            }
            return;
        }
        // Click on STATAREA PC portrait -> open Character Sheet
        if (mx >= kStatX + 218 && mx <= kStatX + 252 && my >= kStatY + 136 && my <= kStatY + 178) {
            talk_.active = popup_.active = spells_.active = shop_.active = false;
            charsheet_.active = true;
            return;
        }
        // Click on STATAREA "1 2 3 4 5 6" selector bar
        if (mx >= kStatX && mx < kStatX + 168 && my >= kStatY + 239 && my <= kStatY + 257) {
            const int idx = (mx - kStatX) / 28;
            if (idx >= 0 && idx < 6) {
                selected_pc_ = idx;
                inv_scroll_ = 0;
            }
            return;
        }
        // Click on STATAREA Spec & Jobs buttons
        if (mx >= kStatX + 174 && mx <= kStatX + 210 && my >= kStatY + 239 && my <= kStatY + 257) {
            if (sfx_enabled_) assets_.play_sound(kSfxClick);
            open_spec_popup();
            return;
        }
        if (mx >= kStatX + 212 && mx <= kStatX + 248 && my >= kStatY + 239 && my <= kStatY + 257) {
            if (sfx_enabled_) assets_.play_sound(kSfxClick);
            open_jobs_popup();
            return;
        }
        // Click on STATAREA bottom '?' Help button (right of Jobs)
        if (mx >= kStatX + 250 && mx <= kStatX + 270 && my >= kStatY + 239 && my <= kStatY + 257) {
            if (sfx_enabled_) assets_.play_sound(kSfxClick);
            open_help_popup();
            return;
        }
        return;
    }

    if (ev.type != SDL_KEYDOWN) return;

    const SDL_Keycode key = ev.key.keysym.sym;
    if (mode_ == GameMode::Title) {
        if (key == SDLK_ESCAPE) running = false;
        else if (key == SDLK_n) open_party_create();
        else if (key == SDLK_l) open_save_menu(false);
        else if (key == SDLK_RETURN || key == SDLK_SPACE) {
            if (!saves_.empty()) load_save_slot(0);
            else open_party_create();
        } else if (key == SDLK_t) {
            enter_town(town_id_, 0);
        } else if (key >= SDLK_1 && key <= SDLK_4) {
            const size_t slot = static_cast<size_t>(key - SDLK_1);
            if (slot < saves_.size()) load_save_slot(slot);
        }
        return;
    }

    if (key == SDLK_ESCAPE) {
        mode_ = GameMode::Title;
        return;
    }

    if (key == SDLK_F2) {
        open_save_menu(true);
        return;
    }
    if (key == SDLK_F9) {
        open_save_menu(false);
        return;
    }

    if (key >= SDLK_1 && key <= SDLK_6) {
        selected_pc_ = static_cast<int>(key - SDLK_1);
        inv_scroll_ = 0;
        return;
    }
    if (key >= SDLK_F5 && key <= SDLK_F8) {
        const size_t slot = static_cast<size_t>(key - SDLK_F5);
        if (slot < saves_.size()) load_save_slot(slot);
        return;
    }

    const int step = (ev.key.keysym.mod & KMOD_SHIFT) ? 8 : 1;
    switch (key) {
        case SDLK_UP: case SDLK_w: case SDLK_KP_8: move_player(0, -step); break;
        case SDLK_DOWN: case SDLK_s: case SDLK_KP_2: move_player(0, step); break;
        case SDLK_LEFT: case SDLK_a: case SDLK_KP_4: move_player(-step, 0); break;
        case SDLK_RIGHT: case SDLK_d: case SDLK_KP_6: move_player(step, 0); break;
        case SDLK_q: case SDLK_KP_7: move_player(-step, -step); break;
        case SDLK_e: case SDLK_KP_9: move_player(step, -step); break;
        case SDLK_z: case SDLK_KP_1: move_player(-step, step); break;
        case SDLK_c: case SDLK_KP_3: move_player(step, step); break;
        case SDLK_PERIOD:
            party_enter_fields(active_x(), active_y()); // FUN_10c0_19b2
            if (combat_mode_) { combat_pcs_[static_cast<size_t>(selected_pc_)].ap = 0; next_combat_pc(); }
            else if (mode_ == GameMode::Town || mode_ == GameMode::Outdoors) { advance_turn(); log("Wait."); }
            break;
        case SDLK_RETURN:
            if (combat_mode_) { combat_pcs_[static_cast<size_t>(selected_pc_)].ap = 0; next_combat_pc(); }
            break;
        case SDLK_b: toggle_combat_mode(); break;
        case SDLK_r: rest_and_camp(); break;
        case SDLK_x:
            talk_.active = popup_.active = spells_.active = shop_.active = false;
            charsheet_.active = true;
            break;
        case SDLK_t: try_talk_nearby(); break;
        case SDLK_o: operate_nearby_door_or_lever(); advance_turn(); break;
        case SDLK_u: search_nearby(); break;
        case SDLK_y: open_alchemy(); break;
        case SDLK_h: open_help_popup(); break;
        case SDLK_i: open_item_info(static_cast<size_t>(inv_scroll_)); break;
        case SDLK_g: pickup_nearby_item(); break;
        case SDLK_p:
            talk_.active = false;
            popup_.active = false;
            spells_.active = true;
            break;
        case SDLK_SPACE: fire_ranged_at_nearest(); break;
        case SDLK_PAGEUP: inv_scroll_ = std::max(0, inv_scroll_ - 3); break;
        case SDLK_PAGEDOWN: inv_scroll_ += 3; break;
        case SDLK_TAB:
            if (mode_ == GameMode::Outdoors) enter_town(town_id_, 0);
            else exit_town();
            break;
        case SDLK_LEFTBRACKET:
            if (mode_ == GameMode::Town) enter_town((town_id_ + Town::kStandardCount - 1) % Town::kStandardCount, 0);
            break;
        case SDLK_RIGHTBRACKET:
            if (mode_ == GameMode::Town) enter_town((town_id_ + 1) % Town::kStandardCount, 0);
            break;
        case SDLK_m: show_minimap_ = !show_minimap_; break;
        case SDLK_n: noclip_ = !noclip_; log(noclip_ ? "No-clip ON." : "No-clip OFF."); break;
        case SDLK_v: full_bright_ = !full_bright_; log(full_bright_ ? "Full vis ON." : "Authentic LOS."); break;
        case SDLK_l: light_level_ = (light_level_ > 0) ? 0 : 120; log("Light: " + std::to_string(light_level_)); break;
        case SDLK_k: sfx_enabled_ = !sfx_enabled_; log(sfx_enabled_ ? "SFX ON." : "SFX muted."); break;
        case SDLK_f: {
            const auto& waves = ne_.entries_of_type(NeResources::kRtWave);
            if (!waves.empty()) {
                const uint16_t rid = waves[test_sound_idx_ % waves.size()].res_id;
                assets_.play_sound(rid);
                log("SFX #" + std::to_string(rid));
                test_sound_idx_ = (test_sound_idx_ + 1) % waves.size();
            }
            break;
        }
        default: break;
    }
}

void Engine::update(uint32_t ticks_ms) {
    now_ms_ = ticks_ms;
    anim_frame_ = static_cast<int>((ticks_ms / 250) & 3);

    // Advance & expire VFX; apply deferred projectile impacts right on arrival
    std::vector<ActiveVfx> next_bursts;
    vfx_.erase(std::remove_if(vfx_.begin(), vfx_.end(), [&](ActiveVfx& v) {
        // Track moving target slightly so projectiles land cleanly on their sprite
        if (!v.is_burst && v.target_idx >= 0 && static_cast<size_t>(v.target_idx) < active_creatures_.size()) {
            const auto& tgt = active_creatures_[static_cast<size_t>(v.target_idx)];
            if (tgt.active) {
                v.x1 = tgt.x;
                v.y1 = tgt.y;
            }
        }
        if (ticks_ms >= v.start_ms + v.duration_ms) {
            if (!v.is_burst) {
                if (v.target_idx >= 0 && static_cast<size_t>(v.target_idx) < active_creatures_.size()) {
                    auto& tgt = active_creatures_[static_cast<size_t>(v.target_idx)];
                    if (tgt.active) {
                        if (v.is_miss) {
                            if (sfx_enabled_ && v.impact_sfx >= 0) assets_.play_sound(static_cast<uint16_t>(v.impact_sfx));
                            if (!v.miss_msg.empty()) log(v.miss_msg);
                        } else if (v.attacker_idx >= 0 && v.attacker_idx < 6) {
                            if (sfx_enabled_ && v.impact_sfx >= 0) assets_.play_sound(static_cast<uint16_t>(v.impact_sfx));
                            deal_damage_to_monster(party_pcs_[static_cast<size_t>(v.attacker_idx)], tgt, v.damage, v.verb);
                        }
                    }
                }
                if (v.burst_row >= 0) {
                    if (v.burst_row == 13 && v.row == 2 && !v.is_miss && mode_ == GameMode::Town) {
                        add_field(static_cast<int>(v.x1), static_cast<int>(v.y1), 3, 5, -1, 0); // scorch mark
                    }
                    ActiveVfx b;
                    b.x0 = b.x1 = v.x1; b.y0 = b.y1 = v.y1;
                    b.row = v.burst_row;
                    b.is_burst = true;
                    b.start_ms = ticks_ms;
                    b.duration_ms = 180;
                    next_bursts.push_back(b);
                }
            }
            return true;
        }
        return false;
    }), vfx_.end());
    for (auto& b : next_bursts) vfx_.push_back(b);
    floats_.erase(std::remove_if(floats_.begin(), floats_.end(), [&](const FloatingText& ft) {
        return ticks_ms >= ft.start_ms + ft.duration_ms;
    }), floats_.end());
    if (encounter_.active && !has_live_hostiles()) {
        end_outdoor_encounter(true);
    }
}

uint8_t Engine::current_tile(int x, int y) const {
    if (mode_ == GameMode::Outdoors) return world_.world_outdoor_tile(x, y);
    const int dim = town_dim();
    if (x < 0 || y < 0 || x >= dim || y >= dim) return 0;
    const size_t idx = static_cast<size_t>(x * dim + y);
    if (idx < town_terrain_.size()) return town_terrain_[idx];
    if (!encounter_.active) {
        if (const auto* t = world_.town(town_id_)) return t->tile_at(x, y);
    }
    return 0;
}

std::string Engine::town_name(int id) const {
    if (id >= 0 && id < 200) {
        const auto s = ne_.get_string_or(static_cast<uint16_t>(30001 + id * 20));
        if (!s.empty()) return s;
    }
    if (const auto* t = world_.town(id)) return t->display_name();
    return "Town " + std::to_string(id);
}

std::string Engine::terrain_name(uint8_t tile_id) const {
    return ne_.get_string_or(static_cast<uint16_t>(301 + tile_id), "Tile " + std::to_string(tile_id));
}

std::string Engine::monster_name(uint8_t species) const {
    return ne_.get_string_or(static_cast<uint16_t>(600 + species), "Creature #" + std::to_string(species));
}

bool Engine::save_screenshot(const std::filesystem::path& path) const {
    SDL_Surface* surf = SDL_CreateRGBSurfaceWithFormat(0, kLogicalW, kLogicalH, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!surf) return false;
    const bool ok = (SDL_RenderReadPixels(renderer_, nullptr, surf->format->format, surf->pixels, surf->pitch) == 0) &&
                    (SDL_SaveBMP(surf, path.string().c_str()) == 0);
    SDL_FreeSurface(surf);
    return ok;
}

} // namespace e3
