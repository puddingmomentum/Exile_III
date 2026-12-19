#include "engine.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <unordered_set>

namespace e3 {

namespace {

constexpr uint16_t kSfxStep = 0;
constexpr uint16_t kSfxMiss = 2;
constexpr uint16_t kSfxSword = 3;
constexpr uint16_t kSfxBow = 4;
constexpr uint16_t kSfxHit = 5;
constexpr uint16_t kSfxDoor = 9;
constexpr uint16_t kSfxPotion = 10;
constexpr uint16_t kSfxMage = 11;
constexpr uint16_t kSfxFire = 12;
constexpr uint16_t kSfxDeath = 13;
constexpr uint16_t kSfxClick = 37;
constexpr uint16_t kSfxPriest = 51;
constexpr uint16_t kSfxHeal = 52;
constexpr uint16_t kSfxLevelUp = 58;

bool is_unlocked_door(uint8_t t) { return t == 103 || t == 120 || t == 135; }
bool is_locked_door(uint8_t t) {
    return (t >= 104 && t <= 106) || (t >= 121 && t <= 123) || (t >= 136 && t <= 138);
}
bool is_open_door(uint8_t t) { return t == 107 || t == 124 || t == 139; }
bool is_closed_port(uint8_t t) { return t == 108 || t == 125 || t == 140; }
bool is_open_port(uint8_t t) { return t == 109 || t == 126 || t == 141; }
bool is_container(uint8_t t) { return t == 155 || t == 167 || t == 174; }
bool is_sign(uint8_t t) { return t == 110 || t == 142 || t == 213 || t == 252; }
bool is_water_tile(uint8_t t) { return t >= 50 && t <= 62; }
bool is_equippable(int16_t v) {
    return (v == 1 || v == 2 || v == 5 || v == 6 || (v >= 12 && v <= 19));
}

uint8_t open_door_variant(uint8_t t) {
    if (t >= 103 && t <= 106) return 107;
    if (t >= 120 && t <= 123) return 124;
    if (t >= 135 && t <= 138) return 139;
    return t;
}

uint8_t closed_door_variant(uint8_t t) {
    if (t == 107) return 103;
    if (t == 124) return 120;
    if (t == 139) return 135;
    return t;
}

} // namespace

void Engine::init_spellbook() {
    auto mname = [&](int id, const char* fb) {
        return ne_.get_string_or(static_cast<uint16_t>(2101 + id * 2), fb);
    };
    auto pname = [&](int id, const char* fb) {
        return ne_.get_string_or(static_cast<uint16_t>(2401 + id * 2), fb);
    };

    spells_.mage_spells = {
        {0,  false, 1, 1, TargetMode::None,  mname(0, "Light"),          "Light +80 turns", {}},
        {1,  false, 1, 1, TargetMode::Enemy, mname(1, "Spark"),          "Bolt 6-12 dmg", {}},
        {2,  false, 2, 1, TargetMode::None,  mname(2, "Minor Haste"),    "Haste 6 turns", {}},
        {3,  false, 2, 1, TargetMode::None,  mname(3, "Strength"),       "Bless +dmg 10t", {}},
        {4,  false, 2, 1, TargetMode::Enemy, mname(4, "Scare"),          "Frighten foe", {}},
        {5,  false, 3, 2, TargetMode::Tile,  mname(5, "Flame Cloud"),    "Fire wall 10t", {}},
        {6,  false, 2, 1, TargetMode::None,  mname(6, "Identify"),       "ID all party items", {}},
        {7,  false, 2, 1, TargetMode::Enemy, mname(7, "Scry Monster"),   "Inspect foe stats", {}},
        {8,  false, 2, 1, TargetMode::Tile,  mname(8, "Goo"),            "Trap tile in web", {}},
        {9,  false, 3, 2, TargetMode::None,  mname(9, "True Sight"),     "Reveal full map", {}},
        {10, false, 3, 2, TargetMode::Enemy, mname(10, "Minor Poison"),  "Poison enemy", {}},
        {11, false, 3, 2, TargetMode::Enemy, mname(11, "Flame"),         "Fire 12-24 dmg", {}},
        {12, false, 3, 2, TargetMode::Enemy, mname(12, "Slow"),          "Slow enemy", {}},
        {15, false, 4, 2, TargetMode::AoE3,  mname(15, "Stinking Cloud"),"Cloud 3x3 foes", {}},
        {16, false, 4, 2, TargetMode::None,  mname(16, "Summon Beast"),  "Summon allied beast", {}},
        {18, false, 3, 2, TargetMode::AoE3,  mname(18, "Dispel Fields"), "Clear 3x3 fields", {}},
        {19, false, 4, 3, TargetMode::AoE3,  mname(19, "Sleep Cloud"),   "Sleep 3x3 foes", {}},
        {20, false, 3, 2, TargetMode::None,  mname(20, "Unlock Doors"),  "Open locked doors", {}},
        {21, false, 4, 3, TargetMode::None,  mname(21, "Haste"),         "Party haste 10t", {}},
        {22, false, 5, 3, TargetMode::AoE3,  mname(22, "Fireball"),      "3x3 fire burst!", {}},
        {23, false, 3, 2, TargetMode::None,  mname(23, "Long Light"),    "Light +200 turns", {}},
        {24, false, 4, 3, TargetMode::Enemy, mname(24, "Fear"),          "Make foe flee", {}},
        {25, false, 4, 3, TargetMode::Tile,  mname(25, "Wall of Force"), "Force field 10t", {}},
        {26, false, 5, 3, TargetMode::None,  mname(26, "Weak Summoning"),"Summon allied wolf", {}},
        {27, false, 5, 4, TargetMode::Enemy, mname(27, "Flame Arrows"),  "Heavy fire bolt", {}},
        {28, false, 4, 3, TargetMode::AoE3,  mname(28, "Web"),           "3x3 web trap", {}},
        {30, false, 4, 3, TargetMode::Enemy, mname(30, "Poison"),        "Strong poison", {}},
        {31, false, 5, 4, TargetMode::Enemy, mname(31, "Ice Bolt"),      "Cold 22-38 dmg", {}},
        {33, false, 4, 3, TargetMode::None,  mname(33, "Magic Map"),     "Reveal full map", {}},
        {37, false, 5, 4, TargetMode::Tile,  mname(37, "Wall of Ice"),   "Ice barrier 10t", {}},
        {39, false, 6, 4, TargetMode::None,  mname(39, "Major Haste"),   "Party haste 12t", {}},
        {40, false, 8, 5, TargetMode::AoE3,  mname(40, "Fire Storm"),    "3x3 fire + walls!", {}},
        {41, false, 5, 4, TargetMode::AoE3,  mname(41, "Dispel Barrier"),"Break magic barriers", {}},
        {48, false, 9, 6, TargetMode::Enemy, mname(48, "Kill"),          "Massive death bolt", {}},
        {54, false, 9, 6, TargetMode::None,  mname(54, "Shockwave"),     "Hit all nearby foes!", {}},
        {55, false, 7, 5, TargetMode::None,  mname(55, "Major Blessing"),"Strong party bless", {}},
        {58, false, 9, 6, TargetMode::None,  mname(58, "Major Summoning"),"Summon mighty ally", {}},
    };
    spells_.priest_spells = {
        {0,  true, 1, 1, TargetMode::None,  pname(0, "Minor Bless"),    "Bless party 10t", {}},
        {1,  true, 1, 1, TargetMode::None,  pname(1, "Minor Heal"),     "Heal 8-16 HP", {}},
        {2,  true, 1, 1, TargetMode::None,  pname(2, "Weaken Poison"),  "Reduce poison", {}},
        {3,  true, 2, 1, TargetMode::Enemy, pname(3, "Turn Undead"),    "Smite 10-20 dmg", {}},
        {4,  true, 1, 1, TargetMode::None,  pname(4, "Location"),       "Show exact coords", {}},
        {7,  true, 2, 1, TargetMode::None,  pname(7, "Minor Manna"),    "Conjure +15 food", {}},
        {10, true, 3, 2, TargetMode::None,  pname(10, "Bless"),         "Strong party bless", {}},
        {11, true, 3, 2, TargetMode::None,  pname(11, "Cure Poison"),   "Cure all poison", {}},
        {12, true, 3, 2, TargetMode::Enemy, pname(12, "Curse"),         "Slow & weaken foe", {}},
        {13, true, 2, 1, TargetMode::None,  pname(13, "Light"),         "Light +100 turns", {}},
        {14, true, 3, 2, TargetMode::Enemy, pname(14, "Wound"),         "Bolt 12-22 dmg", {}},
        {15, true, 4, 2, TargetMode::None,  pname(15, "Summon Spirit"), "Summon allied spirit", {}},
        {19, true, 2, 2, TargetMode::None,  pname(19, "Awaken"),        "Wake sleeping PCs", {}},
        {20, true, 4, 2, TargetMode::None,  pname(20, "Heal"),          "Heal 22-40 HP", {}},
        {21, true, 5, 3, TargetMode::None,  pname(21, "Light Heal All"),"Party +14-24 HP", {}},
        {22, true, 5, 3, TargetMode::Enemy, pname(22, "Holy Scourge"),  "Heavy holy bolt", {}},
        {25, true, 4, 3, TargetMode::None,  pname(25, "Manna"),         "Conjure +40 food", {}},
        {29, true, 6, 4, TargetMode::AoE3,  pname(29, "Smite"),         "3x3 holy burst!", {}},
        {30, true, 4, 3, TargetMode::None,  pname(30, "Cure All Poison"),"Cure party poison", {}},
        {38, true, 5, 3, TargetMode::None,  pname(38, "Bless Party"),   "Bless party 16t", {}},
        {39, true, 6, 4, TargetMode::None,  pname(39, "Major Heal"),    "Heal 40-70 HP", {}},
        {40, true, 8, 4, TargetMode::None,  pname(40, "Raise Dead"),    "Revive fallen PC", {}},
        {41, true, 7, 4, TargetMode::AoE3,  pname(41, "Flamestrike"),   "3x3 fire blast!", {}},
        {46, true, 8, 5, TargetMode::None,  pname(46, "Heal All"),      "Party +28-48 HP", {}},
        {56, true, 10,6, TargetMode::None,  pname(56, "Resurrect"),     "Revive all fallen", {}},
        {57, true, 9, 5, TargetMode::AoE3,  pname(57, "Divine Thud"),   "3x3 heavy holy!", {}},
    };

    alchemy_.recipes = {
        {"Weak Curing P.",   1, 15, 0, 30},
        {"Weak Healing P.",  1, 15, 1, 31},
        {"Weak Speed P.",    2, 25, 3, 32},
        {"Medium Curing P.", 3, 35, 4, 30},
        {"Medium Healing P.",4, 40, 5, 31},
        {"Strength Potion",  4, 45, 6, 33},
        {"Graymold Salve",   5, 60, 7, 34},
        {"Invulnerability",  6, 80, 6, 35},
    };
}

bool Engine::init(const Config& cfg, std::string& error) {
    data_dir_ = cfg.data_dir;

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
        if (SDL_Init(SDL_INIT_VIDEO) != 0) {
            error = std::string("SDL_Init failed: ") + SDL_GetError();
            return false;
        }
    } else if (Mix_OpenAudio(22050, AUDIO_S16SYS, 1, 1024) == 0) {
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

    log("Exile III C++ (Milestone 12).");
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
    std::cout << "Exile III C++ Engine (Milestone 12) Check OK\n"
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

void Engine::add_field(int x, int y, int row, int col, int turns, int kind) {
    for (auto& f : fields_) {
        if (f.x == x && f.y == y && f.kind == kind) {
            f.turns = std::max(f.turns, turns);
            return;
        }
    }
    fields_.push_back({x, y, row, col, turns, kind});
}

bool Engine::has_field_kind(int x, int y, int kind) const {
    for (const auto& f : fields_) {
        if (f.x == x && f.y == y && f.kind == kind) return true;
    }
    return false;
}

void Engine::tick_fields() {
    for (auto& f : fields_) {
        if (f.kind == 2) { // Fire wall damages monsters standing on it
            if (auto* m = monster_at_mut(f.x, f.y)) {
                if (m->attitude == 1) {
                    const int dmg = 3 + static_cast<int>(rng_() % 5);
                    deal_damage_to_monster(party_pcs_[static_cast<size_t>(selected_pc_)], *m, dmg, "fire burns");
                }
            }
        }
        if (f.turns > 0) --f.turns;
    }
    fields_.erase(std::remove_if(fields_.begin(), fields_.end(),
                                 [](const FloorField& f) { return f.turns == 0; }),
                  fields_.end());
}

void Engine::check_level_up(PcRecord& pc) {
    while (pc.level < 50 && pc.experience >= pc.level * 100) {
        ++pc.level;
        const int hp_gain = 4 + static_cast<int>(rng_() % 5) + pc.skills[0] / 4;
        pc.max_health = static_cast<int16_t>(pc.max_health + hp_gain);
        pc.cur_health = pc.max_health;
        if (pc.skills[9] > 0 || pc.skills[10] > 0) {
            const int sp_gain = 3 + static_cast<int>(rng_() % 4) + pc.skills[2] / 3;
            pc.max_sp = static_cast<int16_t>(pc.max_sp + sp_gain);
            pc.cur_sp = pc.max_sp;
        }
        pc.skill_pts = static_cast<int16_t>(pc.skill_pts + 5);
        if (sfx_enabled_) assets_.play_sound(kSfxLevelUp);
        if (mode_ == GameMode::Town) spawn_burst(active_x(), active_y(), 15);
        log(pc.name + " reached Lv" + std::to_string(pc.level) + "! (+5 SPts)");
    }
}

void Engine::tick_statuses() {
    for (auto& pc : party_pcs_) {
        if (pc.main_status != 1 || pc.cur_health <= 0) continue;
        if (pc.status[2] > 0) { // Poison
            const int dmg = 1 + (pc.status[2] > 4 ? 1 : 0);
            pc.cur_health = static_cast<int16_t>(std::max(1, pc.cur_health - dmg));
            --pc.status[2];
        }
        if (pc.status[1] > 0) --pc.status[1];
        if (pc.status[3] > 0) --pc.status[3];
        else if (pc.status[3] < 0) ++pc.status[3];
        if (pc.status[11] > 0) --pc.status[11];
    }
}

void Engine::open_jobs_popup() {
    std::ostringstream oss;
    int qcount = 0;
    auto add_q = [&](const char* label, bool done) {
        oss << (done ? "[DONE] " : "[OPEN] ") << label << "\n";
        ++qcount;
    };
    add_q("Report to Fort Emergence", sdf(210, 0) != 0);
    add_q("Clear Krizsan / Goblin Lair", sdf(44, 1) != 0 || sdf(210, 1) != 0);
    add_q("Investigate Bandit Hideout", sdf(45, 1) != 0 || sdf(210, 3) != 0);
    add_q("Investigate Tower of Magi", sdf(308 % 300, 5) != 0 || sdf(210, 5) != 0);
    add_q("Retrieve Amulet of Returning", spec_items_[7] != 0);

    oss << "\n--- Journal Notes ---\n";
    int notes = 0;
    for (uint16_t id = 5101; id <= 5104; ++id) {
        if (const auto* s = ne_.get_string(id)) {
            if (!s->empty()) {
                oss << "- " << format_exile_text(*s) << "\n";
                ++notes;
            }
        }
    }
    if (notes == 0 && qcount == 0) oss << "No journal entries recorded.";
    show_popup("Quests & Journal", oss.str());
}

void Engine::open_spec_popup() {
    int sdf_set = 0;
    for (uint8_t v : stuff_done_) if (v != 0) ++sdf_set;
    std::ostringstream oss;
    oss << "Special Quest Items:\n";
    int owned = 0;
    for (size_t i = 0; i < spec_items_.size(); ++i) {
        if (spec_items_[i] != 0) {
            const auto nm = ne_.get_string_or(static_cast<uint16_t>(1801 + i * 2), "Special Item #" + std::to_string(i));
            oss << " - " << nm << "\n";
            ++owned;
        }
    }
    if (owned == 0) oss << " (None yet)\n";
    oss << "\nGold: " << party_gold_ << " | Food: " << party_food_ << " | Day: " << (party_age_ / 3700u + 1) << "\n"
        << "Transport: " << (in_boat_ > 0 ? "Boat" : (in_horse_ > 0 ? "Horses" : "Foot"))
        << " | Flags: " << sdf_set;
    show_popup("Special Items & Party", oss.str());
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
    town_hostile_ = false;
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
    show_popup(title, body);
    popup_.yes_label = yes_label;
    popup_.no_label = no_label;
    popup_.on_choice = std::move(on_choice);
}

uint8_t Engine::sdf(int row, int col) const {
    if (row < 0 || row >= 300 || col < 0 || col >= 10) return 0;
    return stuff_done_[static_cast<size_t>(row * 10 + col)];
}

void Engine::set_sdf(int row, int col, uint8_t val) {
    if (row < 0 || row >= 300 || col < 0 || col >= 10) return;
    stuff_done_[static_cast<size_t>(row * 10 + col)] = val;
}

int Engine::town_dim() const {
    if (encounter_.active) return 32;
    if (const auto* t = world_.town(town_id_)) return t->size;
    return 64;
}

bool Engine::has_live_hostiles() const {
    for (const auto& c : active_creatures_) {
        if (c.active && c.species != 0 && c.attitude == 1) return true;
    }
    return false;
}

void Engine::open_container(int x, int y) {
    container_.item_indices.clear();
    container_.hit_rects.clear();
    for (size_t i = 0; i < town_items_.size(); ++i) {
        if (town_items_[i].variety > 0 && town_items_[i].x == x && town_items_[i].y == y) {
            container_.item_indices.push_back(i);
        }
    }
    if (container_.item_indices.empty()) {
        log("The " + terrain_name(current_tile(x, y)) + " is empty.");
        return;
    }
    talk_.active = popup_.active = spells_.active = shop_.active = charsheet_.active = false;
    container_.active = true;
    container_.x = x;
    container_.y = y;
    container_.title = terrain_name(current_tile(x, y));
}

void Engine::take_container_item(size_t list_pos) {
    if (list_pos >= container_.item_indices.size()) return;
    const size_t idx = container_.item_indices[list_pos];
    if (idx >= town_items_.size()) { container_.active = false; return; }
    auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    const auto it = town_items_[idx];
    const std::string nm = it.full_name.empty() ? it.short_name : it.full_name;
    if (it.variety == 3) {
        const uint32_t amt = std::max<uint32_t>(1, it.value);
        party_gold_ += amt;
        log("Took " + std::to_string(amt) + " gold.");
    } else if (it.variety == 4 || it.variety == 11) {
        const uint32_t amt = std::max<uint32_t>(1, it.item_level > 0 ? it.item_level : 5);
        party_food_ += amt;
        log("Took " + std::to_string(amt) + " food.");
    } else {
        if (pc.items.size() >= 24) {
            log(pc.name + "'s pack is full!");
            return;
        }
        PcItem picked = it;
        picked.equipped = false;
        picked.contained = false;
        pc.items.push_back(std::move(picked));
        log(pc.name + " takes " + nm + ".");
    }
    if (it.property) trigger_town_hostility("You stole private property!");
    if (sfx_enabled_) assets_.play_sound(kSfxClick);
    town_items_.erase(town_items_.begin() + static_cast<ptrdiff_t>(idx));
    // Refresh container list
    const int cx = container_.x, cy = container_.y;
    container_.active = false;
    for (const auto& rem : town_items_) {
        if (rem.variety > 0 && rem.x == cx && rem.y == cy) {
            open_container(cx, cy);
            return;
        }
    }
}

void Engine::take_all_container_items() {
    while (container_.active && !container_.item_indices.empty()) {
        const size_t before = town_items_.size();
        take_container_item(0);
        if (town_items_.size() == before) break; // pack full
    }
}

bool Engine::try_pick_lock(uint8_t& tile) {
    const auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    bool has_picks = false;
    int pick_bonus = 0;
    for (const auto& it : pc.items) {
        if (it.full_name.find("Lockpick") != std::string::npos ||
            it.short_name.find("Lockpick") != std::string::npos) {
            has_picks = true;
            pick_bonus = std::max(pick_bonus, 3 + it.bonus * 2);
        }
    }
    const int skill = pc.skills[15] * 2 + pc.skills[1] / 2 + pick_bonus;
    const int roll = static_cast<int>(rng_() % 20) + 1 + skill;
    if (noclip_ || roll >= 16) {
        tile = open_door_variant(tile);
        if (sfx_enabled_) assets_.play_sound(kSfxDoor);
        log(pc.name + " picks the lock!");
        return true;
    }
    log(has_picks ? (pc.name + " fails to pick the lock.")
                  : "Locked! (Need Lockpicking/lockpicks or Unlock spell.)");
    return false;
}

void Engine::search_nearby() {
    if (in_boat_ > 0 || in_horse_ > 0) {
        dismount_vehicle();
        return;
    }
    if (mode_ != GameMode::Town) {
        const auto* sec = world_.sector(out_x_ / OutdoorSector::kSize, out_y_ / OutdoorSector::kSize);
        if (sec) {
            const int lx = out_x_ % OutdoorSector::kSize, ly = out_y_ % OutdoorSector::kSize;
            for (size_t i = 0; i < 8; ++i) {
                if ((sec->sign_locs[i].first != 0 || sec->sign_locs[i].second != 0) &&
                    std::abs(static_cast<int>(sec->sign_locs[i].first) - lx) <= 1 &&
                    std::abs(static_cast<int>(sec->sign_locs[i].second) - ly) <= 1) {
                    const uint32_t sid = 10000u + static_cast<uint32_t>(sec->grid_y * OutdoorSector::kGridWidth + sec->grid_x) * 100u + static_cast<uint32_t>(i);
                    const auto s = (sid <= 0xffff) ? ne_.get_string_or(static_cast<uint16_t>(sid)) : std::string{};
                    show_popup("Road Sign", s.empty() ? "The sign points along the trail." : format_exile_text(s));
                    return;
                }
            }
        }
        log("You scan the horizon. Nothing hidden nearby.");
        return;
    }
    const int dim = town_dim();
    const int ax = active_x(), ay = active_y();
    static constexpr int kDirs[8][2] = {{0,-1},{1,0},{0,1},{-1,0},{1,-1},{-1,-1},{1,1},{-1,1}};
    for (const auto& d : kDirs) {
        const int nx = ax + d[0], ny = ay + d[1];
        if (nx < 0 || ny < 0 || nx >= dim || ny >= dim) continue;
        const uint8_t tile = current_tile(nx, ny);
        if (tables_.is_secret_passage(tile)) {
            if (sfx_enabled_) assets_.play_sound(kSfxClick);
            log("You found a secret passage! Walk into it.");
            return;
        }
        if (is_container(tile)) {
            open_container(nx, ny);
            return;
        }
        if (is_sign(tile)) {
            try_bump_terrain(nx, ny);
            return;
        }
    }
    log("You search around, finding nothing hidden.");
}

bool Engine::try_board_vehicle(int x, int y) {
    if (in_boat_ > 0 || in_horse_ > 0) return false;
    if (mode_ == GameMode::Outdoors) {
        for (int i = 1; i < 30; ++i) {
            auto& b = boats_[static_cast<size_t>(i)];
            if (b.exists && b.which_town == 200 && b.world_x() == x && b.world_y() == y) {
                if (b.property && !noclip_) { log("Not your boat."); return false; }
                in_boat_ = static_cast<int16_t>(i);
                log("You board the boat. (U to disembark)");
                return true;
            }
            auto& h = horses_[static_cast<size_t>(i)];
            if (h.exists && h.which_town == 200 && h.world_x() == x && h.world_y() == y) {
                if (h.property && !noclip_) { log("Not your horses."); return false; }
                in_horse_ = static_cast<int16_t>(i);
                log("You mount the horses. (U to dismount)");
                return true;
            }
        }
    } else if (mode_ == GameMode::Town && !encounter_.active) {
        for (int i = 1; i < 30; ++i) {
            auto& b = boats_[static_cast<size_t>(i)];
            if (b.exists && b.which_town == town_id_ && b.loc_x == x && b.loc_y == y) {
                if (b.property && !noclip_) { log("Not your boat."); return false; }
                in_boat_ = static_cast<int16_t>(i);
                log("You board the boat. (U to disembark)");
                return true;
            }
            auto& h = horses_[static_cast<size_t>(i)];
            if (h.exists && h.which_town == town_id_ && h.loc_x == x && h.loc_y == y) {
                if (h.property && !noclip_) { log("Not your horses."); return false; }
                in_horse_ = static_cast<int16_t>(i);
                log("You mount the horses. (U to dismount)");
                return true;
            }
        }
    }
    return false;
}

void Engine::dismount_vehicle() {
    auto park = [&](VehicleRecord& v) {
        if (mode_ == GameMode::Outdoors) {
            v.which_town = 200;
            v.sec_x = static_cast<uint8_t>(out_x_ / OutdoorSector::kSize);
            v.sec_y = static_cast<uint8_t>(out_y_ / OutdoorSector::kSize);
            v.in_sec_x = static_cast<uint8_t>(out_x_ % OutdoorSector::kSize);
            v.in_sec_y = static_cast<uint8_t>(out_y_ % OutdoorSector::kSize);
            v.loc_x = static_cast<uint8_t>(std::clamp(out_x_ - static_cast<int>(base_out_c_x_) * 48, 0, 95));
            v.loc_y = static_cast<uint8_t>(std::clamp(out_y_ - static_cast<int>(base_out_c_y_) * 48, 0, 95));
        } else if (mode_ == GameMode::Town && !encounter_.active) {
            v.which_town = static_cast<int16_t>(town_id_);
            v.loc_x = static_cast<uint8_t>(active_x());
            v.loc_y = static_cast<uint8_t>(active_y());
        }
    };
    if (in_boat_ > 0 && in_boat_ < 30) {
        park(boats_[static_cast<size_t>(in_boat_)]);
        in_boat_ = 0;
        log("You leave the boat.");
    } else if (in_horse_ > 0 && in_horse_ < 30) {
        park(horses_[static_cast<size_t>(in_horse_)]);
        in_horse_ = 0;
        log("You dismount your horses.");
    }
}

void Engine::start_outdoor_encounter(int group_idx) {
    if (group_idx < 0 || group_idx >= 10) return;
    const auto& oc = out_creatures_[static_cast<size_t>(group_idx)];
    const uint8_t lead = oc.lead_species();
    if (!oc.exists || lead == 0) return;

    const uint8_t base_tile = world_.world_outdoor_tile(out_x_, out_y_);
    uint8_t floor_tile = 2; // grass
    uint8_t obstacle_tile = 16; // tree
    if (base_tile <= 1 || (base_tile >= 82 && base_tile <= 89)) { floor_tile = 0; obstacle_tile = 36; }
    else if (base_tile >= 70 && base_tile <= 79) { floor_tile = 1; obstacle_tile = 36; }
    else if (base_tile >= 216 && base_tile <= 220) { floor_tile = 216; obstacle_tile = 218; }
    else if (base_tile >= 5 && base_tile <= 12) { floor_tile = 2; obstacle_tile = 15; }

    constexpr int kDim = 32;
    town_terrain_.assign(kDim * kDim, floor_tile);
    for (int x = 0; x < kDim; ++x) {
        for (int y = 0; y < kDim; ++y) {
            if (x == 0 || y == 0 || x == kDim - 1 || y == kDim - 1) {
                town_terrain_[static_cast<size_t>(x * kDim + y)] = obstacle_tile;
            } else if ((std::abs(x - 16) > 5 || std::abs(y - 16) > 6) && (rng_() % 9 == 0)) {
                town_terrain_[static_cast<size_t>(x * kDim + y)] = obstacle_tile;
            }
        }
    }

    active_creatures_.clear();
    town_items_.clear();
    fields_.clear();
    vfx_.clear();
    floats_.clear();
    talk_.active = popup_.active = spells_.active = shop_.active = charsheet_.active = container_.active = false;

    int spawned = 0;
    for (uint8_t sp : oc.monst) {
        if (sp == 0 || sp >= 200) continue;
        const int count = (spawned < 2) ? (1 + static_cast<int>(rng_() % 2)) : 1;
        for (int k = 0; k < count && active_creatures_.size() < 10; ++k) {
            TownCreature tc;
            tc.species = sp;
            tc.attitude = 1;
            tc.x = static_cast<uint8_t>(13 + (spawned % 6) * 1 + static_cast<int>(rng_() % 2));
            tc.y = static_cast<uint8_t>(10 + (spawned / 5) * 2);
            tc.mobile = 1;
            tc.active = true;
            active_creatures_.push_back(tc);
            ++spawned;
        }
    }
    init_creature_hp();

    encounter_.active = true;
    encounter_.group_idx = group_idx;
    encounter_.return_x = out_x_;
    encounter_.return_y = out_y_;
    encounter_.title = "Ambush: " + monster_name(lead);

    mode_ = GameMode::Town;
    town_x_ = 16;
    town_y_ = 19;
    town_explored_.assign(kDim * kDim, 1);
    combat_mode_ = false;
    toggle_combat_mode();
    if (sfx_enabled_) assets_.play_sound(kSfxSword);
    log("Encountered " + monster_name(lead) + " band! (B to flee)");
}

void Engine::end_outdoor_encounter(bool victory) {
    if (!encounter_.active) return;
    const int gi = encounter_.group_idx;
    const int rx = encounter_.return_x, ry = encounter_.return_y;
    encounter_.active = false;
    combat_mode_ = false;
    active_creatures_.clear();
    town_items_.clear();
    fields_.clear();
    vfx_.clear();
    floats_.clear();
    mode_ = GameMode::Outdoors;
    out_x_ = rx;
    out_y_ = ry;

    if (gi >= 0 && gi < 10) {
        if (victory) {
            out_creatures_[static_cast<size_t>(gi)].exists = 0;
            const uint32_t loot_gold = 10 + static_cast<uint32_t>(rng_() % 35);
            party_gold_ += loot_gold;
            if (sfx_enabled_) assets_.play_sound(kSfxHeal);
            log("Victory! Looted " + std::to_string(loot_gold) + " gold.");
        } else {
            auto& oc = out_creatures_[static_cast<size_t>(gi)];
            oc.world_x = std::clamp(oc.world_x + (rng_() % 2 ? 2 : -2), 0, OutdoorSector::kGridWidth * 48 - 1);
            oc.world_y = std::clamp(oc.world_y + (rng_() % 2 ? 2 : -2), 0, OutdoorSector::kGridHeight * 48 - 1);
            log("Fled from combat!");
        }
    }
}

void Engine::step_outdoor_creatures() {
    if (mode_ != GameMode::Outdoors || encounter_.active) return;
    const int max_x = OutdoorSector::kGridWidth * OutdoorSector::kSize - 1;
    const int max_y = OutdoorSector::kGridHeight * OutdoorSector::kSize - 1;
    int nearby_count = 0;

    for (int i = 0; i < 10; ++i) {
        auto& oc = out_creatures_[static_cast<size_t>(i)];
        if (!oc.exists || oc.lead_species() == 0) continue;
        const int dx = out_x_ - oc.world_x;
        const int dy = out_y_ - oc.world_y;
        const int dist = std::max(std::abs(dx), std::abs(dy));
        if (dist <= 40) ++nearby_count;
        if (dist > 42) continue;

        int sx = 0, sy = 0;
        if (dist <= 10) {
            sx = (dx > 0) ? 1 : (dx < 0 ? -1 : 0);
            sy = (dy > 0) ? 1 : (dy < 0 ? -1 : 0);
        } else if (rng_() % 3 == 0) {
            sx = static_cast<int>(rng_() % 3) - 1;
            sy = static_cast<int>(rng_() % 3) - 1;
        }
        if (sx == 0 && sy == 0) continue;
        const int nx = std::clamp(oc.world_x + sx, 0, max_x);
        const int ny = std::clamp(oc.world_y + sy, 0, max_y);
        if (nx == out_x_ && ny == out_y_) {
            oc.world_x = nx; oc.world_y = ny;
            start_outdoor_encounter(i);
            return;
        }
        const uint8_t tile = world_.world_outdoor_tile(nx, ny);
        if (!tables_.is_impassable(tile) && !world_.find_outdoor_entrance(nx, ny)) {
            oc.world_x = nx;
            oc.world_y = ny;
            oc.direction = static_cast<int16_t>(sx < 0 ? 1 : 0);
        }
    }

    // Periodically spawn a new wandering group from the current outdoor sector
    if (out_steps_ > 0 && (out_steps_ % 28 == 0) && nearby_count < 3) {
        const auto* sec = world_.sector(out_x_ / OutdoorSector::kSize, out_y_ / OutdoorSector::kSize);
        if (sec) {
            std::vector<int> valid_w;
            for (int w = 0; w < 4; ++w) {
                if (sec->wandering[static_cast<size_t>(w)].lead_species() != 0) valid_w.push_back(w);
            }
            if (!valid_w.empty()) {
                for (int i = 0; i < 10; ++i) {
                    if (!out_creatures_[static_cast<size_t>(i)].exists) {
                        const int w = valid_w[rng_() % valid_w.size()];
                        const auto loc = sec->wandering_locs[rng_() % 4];
                        const int wx = sec->grid_x * OutdoorSector::kSize + loc.first;
                        const int wy = sec->grid_y * OutdoorSector::kSize + loc.second;
                        if ((loc.first != 0 || loc.second != 0) &&
                            std::max(std::abs(wx - out_x_), std::abs(wy - out_y_)) >= 6 &&
                            !tables_.is_impassable(world_.world_outdoor_tile(wx, wy))) {
                            auto& oc = out_creatures_[static_cast<size_t>(i)];
                            oc = OutdoorCreature{};
                            oc.exists = 1;
                            oc.monst = sec->wandering[static_cast<size_t>(w)].monst;
                            oc.friendly = sec->wandering[static_cast<size_t>(w)].friendly;
                            std::memcpy(oc.raw_what.data(), oc.monst.data(), 7);
                            std::memcpy(oc.raw_what.data() + 7, oc.friendly.data(), 3);
                            oc.world_x = wx;
                            oc.world_y = wy;
                        }
                        break;
                    }
                }
            }
        }
    }
}

void Engine::init_creature_hp() {
    for (auto& c : active_creatures_) {
        c.max_hp = tables_.monster_max_hp(c.species);
        c.hp = c.max_hp;
    }
}

void Engine::load_save_slot(size_t idx) {
    if (idx >= saves_.size()) return;
    const auto& sg = saves_[idx];
    talk_.active = false;
    popup_.active = false;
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
    triggered_specials_.clear();
    spec_items_ = sg.spec_items;
    stuff_done_ = sg.stuff_done;
    boats_ = sg.boats;
    in_boat_ = sg.in_boat;
    horses_ = sg.horses;
    in_horse_ = sg.in_horse;
    out_creatures_ = sg.out_creatures;
    out_explored_ = sg.out_explored;
    disarmed_traps_.clear();
    out_steps_ = 0;
    fields_.clear();
    vfx_.clear();
    floats_.clear();
    party_pcs_ = sg.pcs;
    party_age_ = sg.age;
    party_gold_ = sg.gold;
    party_food_ = sg.food;
    light_level_ = sg.light_level;
    bless_turns_ = 0;
    haste_turns_ = 0;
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
        active_creatures_ = sg.town_monsters;
        if (active_creatures_.empty()) {
            if (const auto* t = world_.town(town_id_)) {
                active_creatures_ = t->creatures;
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
    sg.stuff_done = stuff_done_;
    sg.boats = boats_;
    sg.in_boat = in_boat_;
    sg.horses = horses_;
    sg.in_horse = in_horse_;
    sg.out_creatures = out_creatures_;
    sg.out_explored = out_explored_;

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

void Engine::enter_town(int town_id, int enter_dir) {
    const auto* t = world_.town(town_id);
    if (!t) return;

    talk_.active = false;
    popup_.active = false;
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
    triggered_specials_.clear();
    fields_.clear();
    vfx_.clear();
    floats_.clear();
    town_id_ = town_id;
    mode_ = GameMode::Town;
    town_terrain_ = t->terrain;
    active_creatures_ = t->creatures;
    town_items_.clear();
    for (const auto& pi : t->preset_items) {
        if (pi.item_code > 0 && static_cast<size_t>(pi.item_code) < tables_.master_items.size()) {
            PcItem it = make_pc_item(tables_.master_items[static_cast<size_t>(pi.item_code)]);
            it.x = pi.x;
            it.y = pi.y;
            it.contained = (pi.contained != 0);
            it.property = (pi.property != 0);
            if (pi.charges > 0) it.charges = pi.charges;
            town_items_.push_back(std::move(it));
        }
    }
    init_creature_hp();

    const int dir = std::clamp(enter_dir, 0, 3);
    int sx = t->start_locs[static_cast<size_t>(dir)].first;
    int sy = t->start_locs[static_cast<size_t>(dir)].second;
    if ((sx == 0 && sy == 0) || sx >= t->size || sy >= t->size) {
        for (int d = 0; d < 4; ++d) {
            const int cx = t->start_locs[static_cast<size_t>(d)].first;
            const int cy = t->start_locs[static_cast<size_t>(d)].second;
            if ((cx != 0 || cy != 0) && cx < t->size && cy < t->size) {
                sx = cx;
                sy = cy;
                break;
            }
        }
    }
    if (sx == 0 && sy == 0) {
        sx = t->size / 2;
        sy = t->size / 2;
    }
    town_x_ = sx;
    town_y_ = sy;
    town_explored_.assign(static_cast<size_t>(t->size * t->size), 0);
    update_explored();

    log("Entered " + town_name(town_id_) + (t->lighting_type > 0 ? " (Dark)." : "."));
}

void Engine::exit_town() {
    if (encounter_.active) {
        end_outdoor_encounter(false);
        return;
    }
    talk_.active = false;
    popup_.active = false;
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
    combat_mode_ = false;
    triggered_specials_.clear();
    fields_.clear();
    vfx_.clear();
    floats_.clear();
    if (auto pos = world_.find_entrance_for_town(town_id_)) {
        out_x_ = pos->first;
        out_y_ = pos->second;
    }
    mode_ = GameMode::Outdoors;
    update_explored();
    const auto* sec = world_.sector(out_x_ / OutdoorSector::kSize, out_y_ / OutdoorSector::kSize);
    log("Exited to " + (sec ? sec->name : std::string("Outdoors")) + ".");
}

const TownCreature* Engine::monster_at(int x, int y) const {
    if (mode_ != GameMode::Town) return nullptr;
    for (const auto& c : active_creatures_) {
        if (!c.active || c.species == 0) continue;
        const int w = tables_.monster_width(c.species);
        const int h = tables_.monster_height(c.species);
        if (x >= c.x && x < c.x + w && y >= c.y && y < c.y + h) {
            return &c;
        }
    }
    return nullptr;
}

TownCreature* Engine::monster_at_mut(int x, int y) {
    if (mode_ != GameMode::Town) return nullptr;
    for (auto& c : active_creatures_) {
        if (!c.active || c.species == 0) continue;
        const int w = tables_.monster_width(c.species);
        const int h = tables_.monster_height(c.species);
        if (x >= c.x && x < c.x + w && y >= c.y && y < c.y + h) {
            return &c;
        }
    }
    return nullptr;
}

const PcItem* Engine::ground_item_at(int x, int y) const {
    if (mode_ != GameMode::Town) return nullptr;
    for (const auto& it : town_items_) {
        if (it.variety > 0 && it.x == x && it.y == y) return &it;
    }
    return nullptr;
}

int Engine::direction_index(int dx, int dy) {
    if (dx == 0 && dy < 0) return 0; // N
    if (dx > 0 && dy < 0) return 1;  // NE
    if (dx > 0 && dy == 0) return 2; // E
    if (dx > 0 && dy > 0) return 3;  // SE
    if (dx == 0 && dy > 0) return 4; // S
    if (dx < 0 && dy > 0) return 5;  // SW
    if (dx < 0 && dy == 0) return 6; // W
    return 7;                        // NW
}

int Engine::creature_index(const TownCreature* ptr) const {
    if (!ptr || active_creatures_.empty()) return -1;
    const auto base = active_creatures_.data();
    const ptrdiff_t diff = ptr - base;
    if (diff < 0 || static_cast<size_t>(diff) >= active_creatures_.size()) return -1;
    return static_cast<int>(diff);
}

void Engine::spawn_projectile(int x0, int y0, int x1, int y1, int row, int burst_row, uint32_t ms) {
    ActiveVfx v;
    v.x0 = x0; v.y0 = y0; v.x1 = x1; v.y1 = y1;
    v.row = row;
    v.dir = direction_index(x1 - x0, y1 - y0);
    v.burst_row = burst_row;
    v.is_burst = false;
    v.start_ms = now_ms_;
    v.duration_ms = ms;
    vfx_.push_back(v);
}

void Engine::spawn_attack_projectile(int attacker_idx, int target_idx, int row, int burst_row,
                                     int damage, bool is_miss, int impact_sfx,
                                     const std::string& verb, const std::string& miss_msg,
                                     uint32_t ms) {
    if (target_idx < 0 || static_cast<size_t>(target_idx) >= active_creatures_.size()) return;
    const auto& tgt = active_creatures_[static_cast<size_t>(target_idx)];
    ActiveVfx v;
    v.x0 = active_x(); v.y0 = active_y();
    v.x1 = tgt.x;   v.y1 = tgt.y;
    v.row = row;
    v.dir = direction_index(tgt.x - active_x(), tgt.y - active_y());
    v.burst_row = burst_row;
    v.is_burst = false;
    v.start_ms = now_ms_;
    v.duration_ms = ms;
    v.attacker_idx = attacker_idx;
    v.target_idx = target_idx;
    v.damage = damage;
    v.is_miss = is_miss;
    v.impact_sfx = impact_sfx;
    v.verb = verb;
    v.miss_msg = miss_msg;
    vfx_.push_back(v);
}

void Engine::spawn_floating_text(int x, int y, const std::string& text, SDL_Color color) {
    floats_.push_back({static_cast<double>(x), static_cast<double>(y), text, color, now_ms_, 850});
}

void Engine::summon_ally(uint8_t species, int count) {
    if (mode_ != GameMode::Town) { log("Summoning requires a town or combat map."); return; }
    const int dim = town_dim();
    const int ax = active_x(), ay = active_y();
    int placed = 0;
    for (int r = 1; r <= 3 && placed < count; ++r) {
        for (int dx = -r; dx <= r && placed < count; ++dx) {
            for (int dy = -r; dy <= r && placed < count; ++dy) {
                const int nx = ax + dx, ny = ay + dy;
                if (nx < 0 || ny < 0 || nx >= dim || ny >= dim) continue;
                if (tables_.is_impassable(current_tile(nx, ny)) || has_field_kind(nx, ny, 3)) continue;
                if (monster_at(nx, ny) != nullptr) continue;
                if (combat_mode_ && pc_at_combat(nx, ny) != -1) continue;
                if (!combat_mode_ && nx == town_x_ && ny == town_y_) continue;
                TownCreature ally;
                ally.species = species;
                ally.attitude = 2; // friendly / summoned ally
                ally.x = static_cast<uint8_t>(nx);
                ally.y = static_cast<uint8_t>(ny);
                ally.mobile = 1;
                ally.hp = ally.max_hp = std::max(12, species < 200 ? static_cast<int>(tables_.monst_health[species]) : 20);
                ally.active = true;
                active_creatures_.push_back(ally);
                spawn_burst(nx, ny, 14, 220);
                spawn_floating_text(nx, ny, "ALLY!", {90, 240, 120, 255});
                ++placed;
            }
        }
    }
    if (placed > 0) log("Summoned " + std::to_string(placed) + " allied " + monster_name(species) + "!");
    else log("No room to summon an ally.");
}

void Engine::inspect_tile(int tx, int ty) {
    std::string msg = "Look: " + terrain_name(current_tile(tx, ty));
    if (mode_ == GameMode::Town) {
        if (const auto* m = monster_at(tx, ty)) {
            msg += " — " + monster_name(m->species) + " (" + std::to_string(m->hp) + "/" + std::to_string(m->max_hp) + " HP, " +
                   (m->attitude == 1 ? "Hostile" : (m->attitude == 2 ? "Ally" : "Friendly")) + ")";
        } else if (const auto* gi = ground_item_at(tx, ty)) {
            if (!gi->contained) msg += " — " + gi->display_name();
        }
    } else {
        if (auto dest = world_.find_outdoor_entrance(tx, ty)) {
            msg += " — Entrance to " + town_name(*dest);
        }
        for (const auto& oc : out_creatures_) {
            if (oc.exists && oc.world_x == tx && oc.world_y == ty && oc.lead_species() != 0) {
                msg += " — Wandering " + monster_name(oc.lead_species());
                break;
            }
        }
    }
    log(msg);
}

void Engine::toggle_fullscreen() {
    fullscreen_ = !fullscreen_;
    if (window_) {
        SDL_SetWindowFullscreen(window_, fullscreen_ ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    }
}

void Engine::spawn_burst(int x, int y, int row, uint32_t ms) {
    ActiveVfx v;
    v.x0 = v.x1 = x; v.y0 = v.y1 = y;
    v.row = row;
    v.is_burst = true;
    v.start_ms = now_ms_;
    v.duration_ms = ms;
    vfx_.push_back(v);
}

std::string Engine::format_exile_text(std::string s) {
    for (char& ch : s) {
        if (ch == '_') ch = '"';
        else if (ch == '|') ch = '\n';
    }
    return s;
}

void Engine::start_talk(const TownCreature& npc) {
    popup_.active = false;
    spells_.active = false;
    talk_ = TalkState{};
    talk_.active = true;
    talk_.personality = npc.personality;
    talk_.species = npc.species;
    talk_.facial_pic = npc.facial_pic;
    talk_.title = monster_name(npc.species);

    if (npc.personality > 0) {
        const uint32_t p = npc.personality;
        const uint32_t group = (p - 1) / 10;
        const uint32_t slot = (p - 1) % 10;
        const uint32_t base = 36000 + group * 300;
        if (base + 299 <= 0xffff) {
            const auto tstr = ne_.get_string_or(static_cast<uint16_t>(base + 1 + slot));
            if (!tstr.empty()) talk_.title = tstr;

            const std::string look = format_exile_text(ne_.get_string_or(static_cast<uint16_t>(base + 11 + slot * 3)));
            const std::string name = format_exile_text(ne_.get_string_or(static_cast<uint16_t>(base + 12 + slot * 3)));
            const std::string job = format_exile_text(ne_.get_string_or(static_cast<uint16_t>(base + 13 + slot * 3)));

            if (!look.empty()) {
                TalkTopic t{"Look", look, 0, 0, {}, "look", "", "", 0};
                talk_.topics.push_back(t);
                talk_.all_topics.push_back(t);
            }
            if (!name.empty()) {
                TalkTopic t{"Name", name, 0, 0, {}, "name", "", "", 0};
                talk_.topics.push_back(t);
                talk_.all_topics.push_back(t);
            }
            if (!job.empty()) {
                TalkTopic t{"Job", job, 0, 0, {}, "job", "", "", 0};
                talk_.topics.push_back(t);
                talk_.all_topics.push_back(t);
            }

            std::unordered_set<std::string> seen{"look", "name", "job"};
            const std::string p_prefix = std::to_string(p) + "^";
            for (uint32_t id = base + 41; id + 1 <= base + 299; ++id) {
                const auto* hdr = ne_.get_string(static_cast<uint16_t>(id));
                if (!hdr || hdr->rfind(p_prefix, 0) != 0) continue;
                std::vector<std::string> parts;
                std::stringstream ss(*hdr);
                std::string tok;
                while (std::getline(ss, tok, '^')) parts.push_back(tok);
                if (parts.size() < 5) continue;

                const std::string& k1 = parts[1];
                const std::string& k2 = parts[2];
                int ntype = 0, ex1 = 0, ex2 = 0;
                try { ntype = std::stoi(parts[3]); } catch (...) {}
                try { ex1 = std::stoi(parts[4]); } catch (...) {}
                if (parts.size() >= 6) { try { ex2 = std::stoi(parts[5]); } catch (...) {} }

                const std::string resp1 = format_exile_text(ne_.get_string_or(static_cast<uint16_t>(id + 1)));
                std::string resp2;
                if (const auto* r2 = ne_.get_string(static_cast<uint16_t>(id + 2))) {
                    if (r2->find('^') == std::string::npos && !r2->empty()) {
                        resp2 = format_exile_text(*r2);
                    }
                }
                if (resp1.empty() && ntype < 9) continue;

                std::string label = (k1 != "xxxx" && !k1.empty()) ? k1 : k2;
                if (label == "xxxx" || label.empty()) continue;
                if (ntype == 3) label += " (" + std::to_string(std::max(1, ex1)) + "g)";
                else if (ntype == 5 || ntype == 7 || ntype == 11 || ntype == 12 || ntype == 17 || ntype == 20) label += " [Shop]";
                else if (ntype == 6 || ntype == 8 || ntype == 13) label += " [Sell]";
                else if (ntype == 9) label += " [Train]";
                else if (ntype == 14 || ntype == 15 || ntype == 122 || ntype == 167) label += " [Spells]";
                else if (ntype == 16) label += " [Alch]";
                else if (ntype == 18) label += " [Heal]";
                else if (ntype == 19) label += " [ID]";
                else if (ntype == 21) label += " [Boat]";
                else if (ntype == 22) label += " [Map]";
                else if (ntype == 120 || ntype == 146) label += " [Horses]";
                else if (ntype >= 100) label += " [Quest]";

                TalkTopic tp{label, resp1, ntype, ex1, {}, k1, k2, resp2, ex2};
                talk_.all_topics.push_back(tp);
                if (talk_.topics.size() < 12 && seen.insert(k1).second) {
                    talk_.topics.push_back(std::move(tp));
                }
            }
            talk_.body = !look.empty() ? look : (!name.empty() ? name : "You speak with " + talk_.title + ".");
        }
    }

    if (talk_.topics.empty()) {
        talk_.body = talk_.title + " has nothing to say right now.";
    }
    log("Talking to " + talk_.title + ".");
}

void Engine::try_talk_nearby() {
    if (mode_ != GameMode::Town) return;
    static constexpr int kDirs[8][2] = {{0,-1},{1,0},{0,1},{-1,0},{1,-1},{-1,-1},{1,1},{-1,1}};
    const int ax = active_x(), ay = active_y();
    for (const auto& d : kDirs) {
        if (const auto* m = monster_at(ax + d[0], ay + d[1])) {
            if (m->attitude != 1) {
                start_talk(*m);
                return;
            }
        }
    }
    log("No friendly NPC adjacent.");
}

PcItem Engine::make_pc_item(const MasterItem& mi) const {
    PcItem out;
    out.variety = mi.variety;
    out.item_level = mi.item_level;
    out.bonus = mi.bonus;
    out.protection = mi.protection;
    out.charges = mi.charges;
    out.graphic_num = mi.graphic_num;
    out.ability = mi.ability;
    out.value = mi.value;
    out.full_name = mi.full_name;
    out.short_name = mi.short_name;
    out.raw.fill(0);
    std::memcpy(out.raw.data(), mi.raw59.data(), 19);
    out.raw[19] = 10; // default weight
    std::memcpy(out.raw.data() + 23, mi.raw59.data() + 19, 40);
    return out;
}

void Engine::submit_talk_ask(const std::string& query) {
    std::string q;
    for (char c : query) {
        if (std::isalnum(static_cast<unsigned char>(c))) q.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    if (q.size() > 4) q.resize(4);
    if (q.empty()) return;
    for (const auto& tp : talk_.all_topics) {
        std::string k1 = tp.key1, k2 = tp.key2;
        std::transform(k1.begin(), k1.end(), k1.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        std::transform(k2.begin(), k2.end(), k2.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if ((k1 != "xxxx" && !k1.empty() && k1.rfind(q, 0) == 0) ||
            (k2 != "xxxx" && !k2.empty() && k2.rfind(q, 0) == 0)) {
            activate_talk_topic(tp);
            return;
        }
    }
    talk_.body = talk_.title + " shrugs. \"I don't know anything about '" + query + "'.\"";
}

void Engine::activate_talk_topic(const TalkTopic& tp) {
    if (tp.node_type == 1) { // Conditional SDF check (ex1, ex2)
        const bool flag = (sdf(tp.extra1 % 300, tp.extra2 % 10) != 0);
        talk_.body = (flag && !tp.resp2.empty()) ? tp.resp2 : tp.response;
        return;
    }
    if (tp.node_type == 2) { // Set SDF flag (ex1, ex2) on first ask
        const int r = tp.extra1 % 300, c = tp.extra2 % 10;
        if (sdf(r, c) == 0) {
            set_sdf(r, c, 1);
            talk_.body = tp.response;
            log("Quest flag updated (" + std::to_string(r) + "," + std::to_string(c) + ").");
        } else {
            talk_.body = !tp.resp2.empty() ? tp.resp2 : tp.response;
        }
        return;
    }
    if (tp.node_type >= 100 && tp.node_type <= 170 &&
        tp.node_type != 120 && tp.node_type != 122 && tp.node_type != 146 && tp.node_type != 167) { // Story / Quest nodes
        auto award_quest = [&](int qflag_col, uint32_t gold, int xp, const std::string& msg) {
            if (sdf(210, qflag_col) != 0) {
                talk_.body = "You have already completed this task. Thank you for your service!";
                return;
            }
            set_sdf(210, qflag_col, 1);
            party_gold_ += gold;
            for (auto& pc : party_pcs_) {
                if (pc.main_status == 1 && pc.cur_health > 0) {
                    pc.experience = static_cast<int16_t>(pc.experience + xp);
                    check_level_up(pc);
                }
            }
            if (sfx_enabled_) assets_.play_sound(kSfxLevelUp);
            talk_.body = msg + "\n\n(Quest Complete: +" + std::to_string(gold) + " gold, +" + std::to_string(xp) + " XP!)";
            log("Quest reward: +" + std::to_string(gold) + "g, +" + std::to_string(xp) + " XP!");
        };
        if (tp.node_type == 100) {
            set_sdf(210, 0, 1);
            talk_.body = "You are officially enlisted in the service of Fort Emergence! Investigate the plagues troubling Valorim and report back.";
        } else if (tp.node_type == 101) {
            award_quest(1, 150, 25, "The commander commends your service to Valorim and pays your bounty.");
        } else if (tp.node_type == 102) {
            if (sdf(210, 2) == 0) {
                set_sdf(210, 2, 1);
                party_food_ += 20;
                talk_.body = "The quartermaster hands you fresh troop rations. (+20 food)";
                log("Received +20 troop rations.");
            } else {
                talk_.body = "You've already drawn your rations for now.";
            }
        } else if (tp.node_type == 103) {
            award_quest(3, 200, 40, "Your evidence is carefully recorded. The authorities reward your diligence.");
        } else if (tp.node_type == 105) {
            award_quest(5, 250, 50, "The Tower of Magi rewards your arcane investigation.");
        } else if (tp.node_type == 109) {
            if (spec_items_[7] == 0) {
                spec_items_[7] = 1;
                if (sfx_enabled_) assets_.play_sound(kSfxMage);
                talk_.body = "You receive the Amulet of Rapid Returning! (Check Spec panel)";
                log("Obtained Special Item: Amulet of Rapid Returning!");
            } else {
                talk_.body = "You already carry the Amulet of Rapid Returning.";
            }
        } else {
            const int qr = 220 + (tp.node_type % 70);
            if (sdf(qr, 0) == 0) {
                set_sdf(qr, 0, 1);
                party_gold_ += 50;
                talk_.body = (!tp.response.empty() ? tp.response : (talk_.title + " notes your progress on this quest.")) +
                             "\n\n(Quest updated! +50g)";
                log("Quest progress updated (#" + std::to_string(tp.node_type) + ").");
            } else {
                talk_.body = !tp.response.empty() ? tp.response : "This matter has already been settled.";
            }
        }
        return;
    }
    if (tp.node_type == 3) { // Inn
        const uint32_t cost = static_cast<uint32_t>(std::max(1, tp.extra1));
        if (party_gold_ < cost) {
            talk_.body = "You don't have enough gold (" + std::to_string(cost) + "g needed).";
            return;
        }
        party_gold_ -= cost;
        party_age_ += 800;
        for (auto& pc : party_pcs_) {
            if (pc.main_status == 1) {
                pc.cur_health = pc.max_health;
                pc.cur_sp = pc.max_sp;
                pc.status[2] = 0;
            }
        }
        if (sfx_enabled_) assets_.play_sound(10);
        talk_.body = tp.response + "\n\n(Party fully rested! -" + std::to_string(cost) + "g)";
        log("Rested at inn (-" + std::to_string(cost) + "g).");
        return;
    }
    if (tp.node_type == 10) { // Drink / food
        const uint32_t cost = static_cast<uint32_t>(std::max(1, tp.extra1));
        if (party_gold_ < cost) {
            talk_.body = "You need " + std::to_string(cost) + " gold.";
            return;
        }
        party_gold_ -= cost;
        party_food_ += 10;
        talk_.body = tp.response + "\n\n(+10 food, -" + std::to_string(cost) + "g)";
        return;
    }
    if (tp.node_type == 9) { // Trainer
        talk_.active = false;
        charsheet_.active = true;
        log("Opened training (Character Sheet).");
        return;
    }
    if (tp.node_type == 13) { // Sell Supplies
        open_shop(6, "Sell Supplies");
        return;
    }
    if (tp.node_type == 14 || tp.node_type == 122 || tp.node_type == 167) { // Mage Spell Trainer
        open_spell_shop(false, talk_.title + " — Mage Spells");
        return;
    }
    if (tp.node_type == 15) { // Priest Spell Trainer
        open_spell_shop(true, talk_.title + " — Priest Spells");
        return;
    }
    if (tp.node_type == 16) { // Alchemy
        open_alchemy();
        return;
    }
    if (tp.node_type == 18) { // Temple Healer
        const uint32_t cost = static_cast<uint32_t>(std::max(25, tp.extra1));
        if (party_gold_ < cost) {
            talk_.body = "Healing & resurrection costs " + std::to_string(cost) + " gold.";
            return;
        }
        party_gold_ -= cost;
        for (auto& pc : party_pcs_) {
            if (pc.main_status == 1) {
                pc.cur_health = pc.max_health;
                pc.cur_sp = pc.max_sp;
                pc.status.fill(0);
            }
        }
        if (sfx_enabled_) assets_.play_sound(kSfxHeal);
        talk_.body = tp.response + "\n\n(Party healed, cured & revived! -" + std::to_string(cost) + "g)";
        log("Healed at temple (-" + std::to_string(cost) + "g).");
        return;
    }
    if (tp.node_type == 19) { // Identifier
        const uint32_t cost = static_cast<uint32_t>(std::max(20, tp.extra1));
        if (party_gold_ < cost) {
            talk_.body = "Identification costs " + std::to_string(cost) + " gold.";
            return;
        }
        int cnt = 0;
        for (auto& pc : party_pcs_)
            for (auto& it : pc.items)
                if (!it.identified) { it.identified = true; ++cnt; }
        if (cnt == 0) { talk_.body = "All of your items are already identified."; return; }
        party_gold_ -= cost;
        if (sfx_enabled_) assets_.play_sound(kSfxMage);
        talk_.body = "Identified " + std::to_string(cnt) + " item(s) for " + std::to_string(cost) + " gold.";
        log("Identified " + std::to_string(cnt) + " item(s).");
        return;
    }
    if (tp.node_type == 21) { // Boat Vendor
        const uint32_t cost = static_cast<uint32_t>(std::max(250, tp.extra1));
        if (party_gold_ < cost) {
            talk_.body = "A boat costs " + std::to_string(cost) + " gold.";
            return;
        }
        party_gold_ -= cost;
        bool unlocked = false;
        for (int i = 1; i < 30; ++i) {
            if (boats_[static_cast<size_t>(i)].exists && boats_[static_cast<size_t>(i)].which_town == town_id_ &&
                boats_[static_cast<size_t>(i)].property) {
                boats_[static_cast<size_t>(i)].property = 0;
                unlocked = true;
            }
        }
        if (!unlocked) {
            for (int i = 1; i < 30; ++i) {
                if (!boats_[static_cast<size_t>(i)].exists) {
                    auto& b = boats_[static_cast<size_t>(i)];
                    b.exists = 1; b.property = 0; b.which_town = static_cast<int16_t>(town_id_);
                    b.loc_x = static_cast<uint8_t>(active_x()); b.loc_y = static_cast<uint8_t>(active_y());
                    break;
                }
            }
        }
        if (sfx_enabled_) assets_.play_sound(kSfxClick);
        talk_.body = tp.response + "\n\n(Boat purchased! -" + std::to_string(cost) + "g)";
        log("Purchased a boat (-" + std::to_string(cost) + "g).");
        return;
    }
    if (tp.node_type == 22) { // Map Vendor
        const uint32_t cost = static_cast<uint32_t>(std::max(50, tp.extra1));
        if (party_gold_ < cost) { talk_.body = "Maps cost " + std::to_string(cost) + " gold."; return; }
        party_gold_ -= cost;
        talk_.active = false;
        reveal_current_map();
        show_minimap_ = true;
        log("Bought local map (-" + std::to_string(cost) + "g).");
        return;
    }
    if (tp.node_type == 120 || tp.node_type == 146) { // Horse Vendor
        const uint32_t cost = static_cast<uint32_t>(std::max(500, tp.extra1));
        if (party_gold_ < cost) { talk_.body = "Horses cost " + std::to_string(cost) + " gold."; return; }
        party_gold_ -= cost;
        bool unlocked = false;
        for (int i = 1; i < 30; ++i) {
            if (horses_[static_cast<size_t>(i)].exists && horses_[static_cast<size_t>(i)].which_town == town_id_ &&
                horses_[static_cast<size_t>(i)].property) {
                horses_[static_cast<size_t>(i)].property = 0;
                unlocked = true;
            }
        }
        if (!unlocked) {
            for (int i = 1; i < 30; ++i) {
                if (!horses_[static_cast<size_t>(i)].exists) {
                    auto& h = horses_[static_cast<size_t>(i)];
                    h.exists = 1; h.property = 0; h.which_town = static_cast<int16_t>(town_id_);
                    h.loc_x = static_cast<uint8_t>(active_x()); h.loc_y = static_cast<uint8_t>(active_y());
                    break;
                }
            }
        }
        if (sfx_enabled_) assets_.play_sound(kSfxClick);
        talk_.body = tp.response + "\n\n(Horses purchased! -" + std::to_string(cost) + "g)";
        log("Purchased horses (-" + std::to_string(cost) + "g).");
        return;
    }
    if (tp.node_type == 5 || tp.node_type == 6 || tp.node_type == 7 ||
        tp.node_type == 8 || tp.node_type == 11 || tp.node_type == 12 ||
        tp.node_type == 17 || tp.node_type == 20) {
        const std::string title = tp.response.empty() ? (talk_.title + "'s Shop") : tp.response.substr(0, 28);
        open_shop(tp.node_type, title);
        return;
    }
    talk_.body = tp.response + (tp.resp2.empty() ? "" : ("\n\n" + tp.resp2));
}

void Engine::open_shop(int node_type, const std::string& title) {
    talk_.active = false;
    popup_.active = false;
    spells_.active = false;
    charsheet_.active = false;
    shop_ = ShopState{};
    shop_.active = true;
    shop_.selling = (node_type == 6 || node_type == 8);
    shop_.title = title;

    if (!shop_.selling) {
        for (const auto& mi : tables_.master_items) {
            if (mi.full_name.empty() || mi.value == 0 || mi.value > 2500) continue;
            bool ok = false;
            if (node_type == 7) ok = (mi.variety == 1 || mi.variety == 2 || mi.variety == 5 || mi.variety == 6);
            else if (node_type == 5) ok = (mi.variety >= 12 && mi.variety <= 16);
            else if (node_type == 11) ok = (mi.variety == 7 || mi.variety == 4 || mi.variety == 11);
            else if (node_type == 12) ok = (mi.variety == 7 || mi.variety == 8 || mi.variety == 18 || mi.variety == 19 || mi.variety == 20);
            else if (node_type == 17 || node_type == 20) ok = (mi.variety == 7 || mi.bonus > 0 || mi.ability > 0 || mi.variety == 18 || mi.variety == 19);
            if (ok) {
                shop_.stock.push_back(make_pc_item(mi));
                if (shop_.stock.size() >= 28) break;
            }
        }
        // Always include a ration option for provisioners
        if (node_type == 11 && !tables_.master_items.empty()) {
            PcItem rations = make_pc_item(tables_.master_items[1]);
            rations.full_name = "Rations (10 Food)";
            rations.value = 10;
            shop_.stock.insert(shop_.stock.begin(), rations);
        }
        std::sort(shop_.stock.begin(), shop_.stock.end(),
                  [](const PcItem& a, const PcItem& b) { return a.value < b.value; });
    }
    log("Opened " + shop_.title + ".");
}

void Engine::buy_shop_item(size_t idx) {
    if (idx >= shop_.stock.size()) return;
    const auto& it = shop_.stock[idx];
    if (party_gold_ < it.value) {
        log("Need " + std::to_string(it.value) + "g.");
        return;
    }
    if (it.variety == 4 || it.variety == 11) {
        party_gold_ -= it.value;
        party_food_ += 10;
        if (sfx_enabled_) assets_.play_sound(1);
        log("Bought food (+10, -" + std::to_string(it.value) + "g).");
        return;
    }
    auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    if (pc.items.size() >= 24) {
        log(pc.name + "'s pack is full!");
        return;
    }
    party_gold_ -= it.value;
    pc.items.push_back(it);
    if (sfx_enabled_) assets_.play_sound(1);
    log("Bought " + it.full_name + " (-" + std::to_string(it.value) + "g).");
}

void Engine::sell_pc_item(size_t idx) {
    auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    if (idx >= pc.items.size()) return;
    const auto& it = pc.items[idx];
    if (it.equipped) {
        log("Unequip " + it.full_name + " first.");
        return;
    }
    const uint32_t gain = std::max<uint32_t>(1, it.value / 2);
    party_gold_ += gain;
    log("Sold " + (it.full_name.empty() ? it.short_name : it.full_name) + " (+" + std::to_string(gain) + "g).");
    pc.items.erase(pc.items.begin() + static_cast<ptrdiff_t>(idx));
    if (sfx_enabled_) assets_.play_sound(1);
}

int Engine::active_x() const {
    if (combat_mode_ && combat_pcs_[static_cast<size_t>(selected_pc_)].placed) {
        return combat_pcs_[static_cast<size_t>(selected_pc_)].x;
    }
    return town_x_;
}

int Engine::active_y() const {
    if (combat_mode_ && combat_pcs_[static_cast<size_t>(selected_pc_)].placed) {
        return combat_pcs_[static_cast<size_t>(selected_pc_)].y;
    }
    return town_y_;
}

int Engine::pc_at_combat(int x, int y) const {
    if (!combat_mode_) return -1;
    for (int i = 0; i < 6; ++i) {
        if (combat_pcs_[static_cast<size_t>(i)].placed &&
            party_pcs_[static_cast<size_t>(i)].main_status == 1 &&
            party_pcs_[static_cast<size_t>(i)].cur_health > 0 &&
            combat_pcs_[static_cast<size_t>(i)].x == x &&
            combat_pcs_[static_cast<size_t>(i)].y == y) {
            return i;
        }
    }
    return -1;
}

void Engine::toggle_combat_mode() {
    if (mode_ != GameMode::Town) {
        log("Tactical combat is used in town.");
        return;
    }
    if (combat_mode_) {
        if (encounter_.active) {
            end_outdoor_encounter(false);
            return;
        }
        town_x_ = active_x();
        town_y_ = active_y();
        combat_mode_ = false;
        log("Combat ended. Party regrouped.");
        return;
    }
    const int dim = town_dim();
    combat_mode_ = true;
    combat_pcs_.fill({});
    int first_alive = -1;
    for (int i = 0; i < 6; ++i) {
        if (party_pcs_[static_cast<size_t>(i)].main_status != 1 ||
            party_pcs_[static_cast<size_t>(i)].cur_health <= 0) continue;
        if (first_alive < 0) first_alive = i;
        int px = town_x_, py = town_y_;
        bool placed = false;
        for (int r = 0; r <= 3 && !placed; ++r) {
            for (int dx = -r; dx <= r && !placed; ++dx) {
                for (int dy = -r; dy <= r && !placed; ++dy) {
                    const int nx = town_x_ + dx, ny = town_y_ + dy;
                    if (nx < 0 || ny < 0 || nx >= dim || ny >= dim) continue;
                    if (tables_.is_impassable(current_tile(nx, ny))) continue;
                    if (monster_at(nx, ny) != nullptr) continue;
                    if (pc_at_combat(nx, ny) != -1) continue;
                    px = nx; py = ny; placed = true;
                }
            }
        }
        combat_pcs_[static_cast<size_t>(i)] = {px, py, 4 + (haste_turns_ > 0 ? 2 : 0), facing_left_, true};
    }
    if (first_alive >= 0) selected_pc_ = first_alive;
    log("COMBAT MODE! (Enter: pass, B: regroup)");
}

void Engine::next_combat_pc() {
    if (!combat_mode_) return;
    for (int step = 1; step <= 6; ++step) {
        const int idx = (selected_pc_ + step) % 6;
        if (combat_pcs_[static_cast<size_t>(idx)].placed &&
            party_pcs_[static_cast<size_t>(idx)].main_status == 1 &&
            party_pcs_[static_cast<size_t>(idx)].cur_health > 0 &&
            combat_pcs_[static_cast<size_t>(idx)].ap > 0) {
            selected_pc_ = idx;
            inv_scroll_ = 0;
            return;
        }
    }
    // Round complete -> monsters act and refill AP
    party_age_ += 1;
    if (light_level_ > 0) --light_level_;
    if (bless_turns_ > 0) --bless_turns_;
    if (haste_turns_ > 0) --haste_turns_;
    tick_statuses();
    tick_fields();
    step_monsters();
    if (encounter_.active && !has_live_hostiles()) {
        end_outdoor_encounter(true);
        return;
    }
    int first_alive = -1;
    for (int i = 0; i < 6; ++i) {
        if (combat_pcs_[static_cast<size_t>(i)].placed &&
            party_pcs_[static_cast<size_t>(i)].main_status == 1 &&
            party_pcs_[static_cast<size_t>(i)].cur_health > 0) {
            combat_pcs_[static_cast<size_t>(i)].ap = 4 + (haste_turns_ > 0 ? 2 : 0);
            if (first_alive < 0) first_alive = i;
        }
    }
    if (first_alive >= 0) selected_pc_ = first_alive;
}

void Engine::consume_ap(int cost) {
    if (!combat_mode_) {
        advance_turn();
        return;
    }
    auto& cpc = combat_pcs_[static_cast<size_t>(selected_pc_)];
    cpc.ap = std::max(0, cpc.ap - cost);
    if (cpc.ap == 0) {
        next_combat_pc();
    }
}

void Engine::rest_and_camp() {
    if (combat_mode_ || find_nearest_visible_hostile(8) != nullptr) {
        log("Cannot camp with enemies nearby!");
        return;
    }
    if (party_food_ < 6) {
        log("Need 6 food to camp.");
        return;
    }
    party_food_ -= 6;
    party_age_ += 500;
    for (auto& pc : party_pcs_) {
        if (pc.main_status == 1 && pc.cur_health > 0) {
            pc.cur_health = static_cast<int16_t>(std::min<int>(pc.max_health, pc.cur_health + std::max(5, pc.max_health / 2)));
            pc.cur_sp = static_cast<int16_t>(std::min<int>(pc.max_sp, pc.cur_sp + std::max(5, pc.max_sp / 2)));
        }
    }
    if (sfx_enabled_) assets_.play_sound(kSfxPotion);
    if (mode_ == GameMode::Town) spawn_burst(active_x(), active_y(), 15);
    log("Camped (-6 food). HP/SP restored!");
}

void Engine::run_town_special(int tid, int sid) {
    if (tid < 0 || sid <= 0 || sid >= 100) return;
    const int sdf_row = (tid < 200) ? tid : (200 + (tid % 90));
    const int sdf_col = sid % 10;
    const uint32_t key = 20000u + static_cast<uint32_t>(tid) * 100u + static_cast<uint32_t>(sid);
    if (sdf(sdf_row, sdf_col) != 0 && triggered_specials_.count(key)) return;

    if (key <= 0xffff) {
        if (const auto* txt = ne_.get_string(static_cast<uint16_t>(key))) {
            if (!txt->empty()) {
                const std::string body = format_exile_text(*txt);
                if (body.find("fountain") != std::string::npos || body.find("basin") != std::string::npos) {
                    show_choice_popup(town_name(tid), body, "Drink (Y)", "Leave (N)", [this, sdf_row, sdf_col](bool yes) {
                        if (yes) {
                            for (auto& pc : party_pcs_) {
                                if (pc.main_status == 1 && pc.cur_health > 0) {
                                    pc.cur_health = static_cast<int16_t>(std::min<int>(pc.max_health, pc.cur_health + 15));
                                    pc.cur_sp = static_cast<int16_t>(std::min<int>(pc.max_sp, pc.cur_sp + 10));
                                    pc.status[2] = 0;
                                }
                            }
                            if (sfx_enabled_) assets_.play_sound(kSfxHeal);
                            log("The cool water restores the party!");
                            set_sdf(sdf_row, sdf_col, 1);
                        }
                    });
                } else {
                    if (sdf(sdf_row, sdf_col) != 0) return;
                    set_sdf(sdf_row, sdf_col, 1);
                    triggered_specials_.insert(key);
                    show_popup(town_name(tid), body);
                }
            }
        }
    }
}

void Engine::run_outdoor_special(int gx, int gy, int sid) {
    if (sid <= 0 || sid >= 100) return;
    const auto* s = world_.sector(gx, gy);
    if (!s) return;
    const int sec_idx = gy * OutdoorSector::kGridWidth + gx;
    const int sdf_row = 200 + (sec_idx % 90);
    const int sdf_col = sid % 10;
    const uint32_t key = 10000u + static_cast<uint32_t>(sec_idx) * 100u + static_cast<uint32_t>(sid);
    if (sdf(sdf_row, sdf_col) != 0) return;
    if (key <= 0xffff) {
        if (const auto* txt = ne_.get_string(static_cast<uint16_t>(key))) {
            if (!txt->empty()) {
                set_sdf(sdf_row, sdf_col, 1);
                triggered_specials_.insert(key);
                show_popup(s->name.empty() ? "Encounter" : s->name, format_exile_text(*txt));
            }
        }
    }
}

void Engine::check_special_encounter(int x, int y) {
    if (mode_ == GameMode::Town && !encounter_.active) {
        const auto* t = world_.town(town_id_);
        if (!t) return;
        const int sid = t->find_special_id(x, y);
        if (sid > 0) run_town_special(town_id_, sid);
    } else if (mode_ == GameMode::Outdoors) {
        const int gx = x / OutdoorSector::kSize, gy = y / OutdoorSector::kSize;
        const auto* s = world_.sector(gx, gy);
        if (!s) return;
        const int sid = s->find_special_id(x % OutdoorSector::kSize, y % OutdoorSector::kSize);
        if (sid > 0) run_outdoor_special(gx, gy, sid);
    }
}

int Engine::roll_monster_damage(uint8_t species) {
    if (species >= 200) return 3;
    int total = 0;
    const uint16_t attacks[3] = {tables_.monst_a1[species], tables_.monst_a2[species], tables_.monst_a3[species]};
    for (uint16_t a : attacks) {
        if (a >= 100 && (a / 100) <= 12 && (a % 100) >= 2) {
            const int dice = a / 100;
            const int sides = a % 100;
            for (int d = 0; d < dice; ++d) {
                total += static_cast<int>(rng_() % static_cast<uint32_t>(sides)) + 1;
            }
        }
    }
    if (total == 0) {
        total = 2 + tables_.monster_lvl(species) / 2 + static_cast<int>(rng_() % 5);
    }
    return total;
}

bool Engine::try_bump_terrain(int x, int y) {
    if (encounter_.active) return false;
    const auto* t = world_.town(town_id_);
    if (!t || x < 0 || y < 0 || x >= t->size || y >= t->size) return false;
    uint8_t& tile = town_terrain_[static_cast<size_t>(x * t->size + y)];

    if (is_sign(tile)) {
        const int sidx = t->find_sign_index(x, y);
        std::string text = "The sign is weathered and unreadable.";
        if (sidx >= 0) {
            const uint32_t sid = 30005 + static_cast<uint32_t>(town_id_) * 20 + static_cast<uint32_t>(sidx);
            if (sid <= 0xffff) {
                const auto s = ne_.get_string_or(static_cast<uint16_t>(sid));
                if (!s.empty()) text = format_exile_text(s);
            }
        }
        show_popup("Sign", text);
        return true;
    }
    if (is_unlocked_door(tile)) {
        tile = open_door_variant(tile);
        if (sfx_enabled_) assets_.play_sound(kSfxDoor);
        log("You open the door.");
        return true;
    }
    if (is_locked_door(tile)) {
        check_and_disarm_trap(x, y);
        try_pick_lock(tile);
        return true;
    }
    if (is_closed_port(tile)) {
        log("Closed portcullis. (Press O)");
        return true;
    }
    if (tile == 243 || tile == 244) {
        tile = (tile == 243) ? 244 : 243;
        if (sfx_enabled_) assets_.play_sound(kSfxDoor);
        log("You pull the lever.");
        return true;
    }
    if (is_container(tile)) {
        check_and_disarm_trap(x, y);
        open_container(x, y);
        return true;
    }
    return false;
}

void Engine::operate_nearby_door_or_lever() {
    if (mode_ != GameMode::Town || encounter_.active) return;
    const auto* t = world_.town(town_id_);
    if (!t) return;
    static constexpr int kDirs[4][2] = {{0,-1},{1,0},{0,1},{-1,0}};
    const int ax = active_x(), ay = active_y();
    for (const auto& d : kDirs) {
        const int nx = ax + d[0];
        const int ny = ay + d[1];
        if (nx < 0 || ny < 0 || nx >= t->size || ny >= t->size) continue;
        uint8_t& tile = town_terrain_[static_cast<size_t>(nx * t->size + ny)];
        if (is_sign(tile)) {
            try_bump_terrain(nx, ny);
            return;
        }
        if (is_container(tile)) {
            check_and_disarm_trap(nx, ny);
            open_container(nx, ny);
            return;
        }
        if (is_unlocked_door(tile)) {
            tile = open_door_variant(tile);
            if (sfx_enabled_) assets_.play_sound(kSfxDoor);
            log("Opened door.");
            return;
        }
        if (is_locked_door(tile)) {
            check_and_disarm_trap(nx, ny);
            try_pick_lock(tile);
            return;
        }
        if (is_open_door(tile)) {
            tile = closed_door_variant(tile);
            if (sfx_enabled_) assets_.play_sound(kSfxDoor);
            log("Closed door.");
            return;
        }
        if (is_closed_port(tile)) {
            tile = static_cast<uint8_t>(tile + 1);
            if (sfx_enabled_) assets_.play_sound(kSfxDoor);
            log("Raised portcullis.");
            return;
        }
        if (is_open_port(tile)) {
            tile = static_cast<uint8_t>(tile - 1);
            if (sfx_enabled_) assets_.play_sound(kSfxDoor);
            log("Lowered portcullis.");
            return;
        }
        if (tile == 243 || tile == 244) {
            tile = (tile == 243) ? 244 : 243;
            if (sfx_enabled_) assets_.play_sound(kSfxDoor);
            log("Pulled lever.");
            return;
        }
    }
    log("Nothing adjacent to operate.");
}

void Engine::use_or_equip_item(size_t item_idx) {
    auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    if (item_idx >= pc.items.size()) return;
    auto& it = pc.items[item_idx];
    const std::string nm = it.full_name.empty() ? it.short_name : it.full_name;

    if (it.variety == 7) { // Potion
        if (pc.cur_health >= pc.max_health) {
            log(pc.name + " is already at full HP.");
            return;
        }
        const int heal = 12 + static_cast<int>(rng_() % 14);
        pc.cur_health = static_cast<int16_t>(std::min<int>(pc.max_health, pc.cur_health + heal));
        if (sfx_enabled_) assets_.play_sound(kSfxPotion);
        if (mode_ == GameMode::Town) spawn_burst(active_x(), active_y(), 15);
        log(pc.name + " drinks " + nm + " (+" + std::to_string(heal) + " HP).");
        if (it.charges > 1) {
            --it.charges;
        } else {
            pc.items.erase(pc.items.begin() + static_cast<ptrdiff_t>(item_idx));
        }
        return;
    }
    if (it.variety == 4 || it.variety == 11) { // Food
        party_food_ += 10;
        log("Added " + nm + " (+10 food).");
        pc.items.erase(pc.items.begin() + static_cast<ptrdiff_t>(item_idx));
        return;
    }
    if (is_equippable(it.variety)) {
        if (!it.equipped) {
            // Unequip any existing item in the same slot variety
            for (auto& other : pc.items) {
                if (other.variety == it.variety) other.equipped = false;
            }
            it.equipped = true;
            if (sfx_enabled_) assets_.play_sound(1);
            log(pc.name + " equips " + nm + ".");
        } else {
            it.equipped = false;
            log(pc.name + " unequips " + nm + ".");
        }
        return;
    }
    log("Can't use " + nm + " directly.");
}

void Engine::drop_item(size_t item_idx) {
    if (mode_ != GameMode::Town) {
        log("Can only drop items in town.");
        return;
    }
    auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    if (item_idx >= pc.items.size()) return;
    PcItem dropped = pc.items[item_idx];
    dropped.equipped = false;
    dropped.x = static_cast<uint8_t>(active_x());
    dropped.y = static_cast<uint8_t>(active_y());
    town_items_.push_back(dropped);
    pc.items.erase(pc.items.begin() + static_cast<ptrdiff_t>(item_idx));
    log("Dropped " + (dropped.full_name.empty() ? dropped.short_name : dropped.full_name) + ".");
}

void Engine::pickup_nearby_item() {
    if (mode_ != GameMode::Town) {
        log("Nothing to pick up outdoors.");
        return;
    }
    auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    for (size_t i = 0; i < town_items_.size(); ++i) {
        const auto& it = town_items_[i];
        if (it.contained) continue;
        const int d = std::max(std::abs(static_cast<int>(it.x) - active_x()),
                               std::abs(static_cast<int>(it.y) - active_y()));
        if (d > 1) continue;
        const std::string nm = it.full_name.empty() ? it.short_name : it.full_name;
        if (it.variety == 3) { // Gold
            const uint32_t amt = std::max<uint32_t>(1, it.value);
            party_gold_ += amt;
            log("Picked up " + std::to_string(amt) + " gold.");
        } else if (it.variety == 4 || it.variety == 11) { // Food
            const uint32_t amt = std::max<uint32_t>(1, it.item_level > 0 ? it.item_level : 5);
            party_food_ += amt;
            log("Picked up " + std::to_string(amt) + " food.");
        } else {
            if (pc.items.size() >= 24) {
                log(pc.name + "'s pack is full!");
                return;
            }
            PcItem picked = it;
            picked.equipped = false;
            pc.items.push_back(std::move(picked));
            log(pc.name + " picks up " + nm + ".");
        }
        if (it.property) trigger_town_hostility("You stole private property!");
        if (sfx_enabled_) assets_.play_sound(1);
        town_items_.erase(town_items_.begin() + static_cast<ptrdiff_t>(i));
        return;
    }
    log("No items here to pick up.");
}

int Engine::pc_weapon_damage(const PcRecord& pc) const {
    int best = 2 + pc.skills[0] / 2; // unarmed + Str
    for (const auto& it : pc.items) {
        if (it.equipped && (it.variety == 1 || it.variety == 2)) {
            const int skill = std::max({pc.skills[3], pc.skills[4], pc.skills[5]});
            const int w = std::max(1, static_cast<int>(it.item_level)) + it.bonus + pc.skills[0] / 2 + skill / 2;
            if (w > best) best = w;
        }
    }
    if (bless_turns_ > 0) best += 3;
    return best;
}

int Engine::pc_armor_defense(const PcRecord& pc) const {
    int def = pc.skills[1] / 3 + pc.skills[8] / 2; // Dex + Defense
    for (const auto& it : pc.items) {
        if (it.equipped && it.variety >= 12 && it.variety <= 19) {
            def += it.item_level + it.bonus + it.protection;
        }
    }
    if (bless_turns_ > 0) def += 2;
    return def;
}

TownCreature* Engine::find_nearest_visible_hostile(int max_range) {
    if (mode_ != GameMode::Town) return nullptr;
    TownCreature* best = nullptr;
    int best_d = 999;
    for (size_t ci = 0; ci < active_creatures_.size(); ++ci) {
        auto& c = active_creatures_[ci];
        if (!c.active || c.species == 0 || c.attitude != 1) continue;
        const bool doomed = std::any_of(vfx_.begin(), vfx_.end(), [&](const ActiveVfx& v) {
            return !v.is_burst && v.target_idx == static_cast<int>(ci) && !v.is_miss && v.damage >= c.hp;
        });
        if (doomed) continue;
        const int d = std::max(std::abs(c.x - active_x()), std::abs(c.y - active_y()));
        if (d <= max_range && d < best_d && is_tile_visible(c.x, c.y)) {
            best = &c;
            best_d = d;
        }
    }
    return best;
}

void Engine::deal_damage_to_monster(PcRecord& pc, TownCreature& m, int dmg, const std::string& verb) {
    m.hp -= dmg;
    spawn_floating_text(m.x, m.y, "-" + std::to_string(dmg), {255, 110, 60, 255});
    if (m.hp <= 0) {
        m.active = false;
        const int xp = std::max(5, tables_.monster_lvl(m.species) * 6);
        pc.experience = static_cast<int16_t>(pc.experience + xp);
        add_field(m.x, m.y, 3, 0, -1, 0); // blood splatter
        if (sfx_enabled_) assets_.play_sound(kSfxDeath);
        log(pc.name + " slays " + monster_name(m.species) + "! (+" + std::to_string(xp) + " XP)");
        check_level_up(pc);
    } else {
        log(pc.name + " " + verb + " " + monster_name(m.species) + " (" + std::to_string(dmg) + ").");
    }
}

void Engine::begin_spell_target(const SpellDef& sp) {
    if (mode_ != GameMode::Town) {
        log("That spell requires a town or combat target.");
        return;
    }
    targeting_.active = true;
    targeting_.pending_spell = sp;
    targeting_.range = 6;
    targeting_.aoe_radius = (sp.target_mode == TargetMode::AoE3) ? 1 : 0;
    if (auto* h = find_nearest_visible_hostile(6)) {
        targeting_.x = h->x;
        targeting_.y = h->y;
    } else {
        targeting_.x = active_x();
        targeting_.y = active_y();
    }
    log("Target " + sp.name + ": click or arrows+Enter (Esc cancel).");
}

void Engine::execute_targeted_spell(const SpellDef& sp, int tx, int ty) {
    targeting_.active = false;
    auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    const int skill = sp.is_priest ? pc.skills[10] : pc.skills[9];
    const int dist = std::max(std::abs(tx - active_x()), std::abs(ty - active_y()));
    if (dist > targeting_.range || !is_tile_visible(tx, ty)) {
        log("Target out of range or sight.");
        return;
    }
    auto* tgt = monster_at_mut(tx, ty);
    if (sp.target_mode == TargetMode::Enemy && (!tgt || tgt->attitude != 1)) {
        log("No hostile enemy at that tile.");
        return;
    }

    pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
    if (!sp.is_priest) {
        if (sp.id == 1 || sp.id == 11 || sp.id == 27 || sp.id == 31 || sp.id == 48) { // Spark / Flame / Flame Arrows / Ice Bolt / Kill
            const int dmg = (sp.id == 1)  ? (6 + static_cast<int>(rng_() % 7) + skill)
                          : (sp.id == 11) ? (12 + static_cast<int>(rng_() % 13) + skill * 2)
                          : (sp.id == 27) ? (20 + static_cast<int>(rng_() % 16) + skill * 3)
                          : (sp.id == 31) ? (22 + static_cast<int>(rng_() % 17) + skill * 3)
                                          : (45 + static_cast<int>(rng_() % 35) + skill * 4);
            const int mrow = (sp.id == 1 || sp.id == 31) ? 6 : (sp.id == 48 ? 8 : 2);
            const int brow = (sp.id == 1 || sp.id == 31 || sp.id == 48) ? 14 : 13;
            const uint16_t sfx = (sp.id == 11 || sp.id == 27) ? kSfxFire : kSfxMage;
            if (sfx_enabled_) assets_.play_sound(sfx);
            spawn_attack_projectile(selected_pc_, creature_index(tgt), mrow, brow, dmg, false, sfx,
                                    sp.id == 31 ? "freezes" : (sp.id == 48 ? "blasts" : (sp.id == 1 ? "zaps" : "burns")));
        } else if (sp.id == 4 || sp.id == 24) { // Scare / Fear
            tgt->fear = std::max(tgt->fear, sp.id == 4 ? 5 : 10);
            spawn_burst(tx, ty, 14);
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            log(monster_name(tgt->species) + " is terrified!");
        } else if (sp.id == 5) { // Flame Cloud / Wall of Fire
            add_field(tx, ty, 0, 0, 10, 2);
            spawn_burst(tx, ty, 13);
            if (sfx_enabled_) assets_.play_sound(kSfxFire);
            log(pc.name + " summons a flame cloud!");
        } else if (sp.id == 7) { // Scry Monster
            std::ostringstream oss;
            oss << monster_name(tgt->species) << " (Lv " << static_cast<int>(tables_.monster_lvl(tgt->species)) << ")\n"
                << "HP: " << tgt->hp << "/" << tgt->max_hp
                << "  |  Armor: " << static_cast<int>(tables_.monster_arm(tgt->species)) << "\n"
                << "Mage: " << static_cast<int>(tables_.monst_mu[tgt->species])
                << "  |  Priest: " << static_cast<int>(tables_.monst_cl[tgt->species])
                << "  |  Poison: " << static_cast<int>(tables_.monst_poison[tgt->species]);
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            show_popup("Scry Monster", oss.str());
        } else if (sp.id == 8) { // Goo (Web)
            add_field(tx, ty, 0, 5, 10, 1);
            spawn_burst(tx, ty, 14);
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            log(pc.name + " traps the tile in goo!");
        } else if (sp.id == 10 || sp.id == 30) { // Minor Poison / Poison
            tgt->poison += (sp.id == 10 ? 4 : 8) + skill;
            spawn_burst(tx, ty, 15);
            spawn_floating_text(tx, ty, "POISON!", {80, 230, 80, 255});
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            log(monster_name(tgt->species) + " is poisoned!");
        } else if (sp.id == 12) { // Slow
            tgt->slow += 6 + skill;
            spawn_burst(tx, ty, 14);
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            log(monster_name(tgt->species) + " is slowed!");
        } else if (sp.id == 15) { // Stinking Cloud 3x3
            for (int dx = -1; dx <= 1; ++dx)
                for (int dy = -1; dy <= 1; ++dy) {
                    add_field(tx + dx, ty + dy, 0, 2, 8, 1);
                    if (auto* m = monster_at_mut(tx + dx, ty + dy)) if (m->attitude == 1) m->poison += 3;
                }
            spawn_burst(tx, ty, 15);
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            log(pc.name + " summons a stinking cloud!");
        } else if (sp.id == 18 || sp.id == 41) { // Dispel Fields / Dispel Barrier 3x3
            fields_.erase(std::remove_if(fields_.begin(), fields_.end(), [&](const FloorField& f) {
                return f.kind > 0 && std::abs(f.x - tx) <= 1 && std::abs(f.y - ty) <= 1;
            }), fields_.end());
            spawn_burst(tx, ty, 14);
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            log(pc.name + " dispels magical barriers & fields!");
        } else if (sp.id == 19) { // Sleep Cloud 3x3
            int slept = 0;
            for (int dx = -1; dx <= 1; ++dx)
                for (int dy = -1; dy <= 1; ++dy)
                    if (auto* m = monster_at_mut(tx + dx, ty + dy))
                        if (m->attitude == 1) { m->asleep += 5; ++slept; }
            spawn_burst(tx, ty, 14);
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            log(pc.name + " casts Sleep Cloud (" + std::to_string(slept) + " affected)!");
        } else if (sp.id == 22 || sp.id == 40) { // Fireball / Fire Storm 3x3 AoE
            if (sfx_enabled_) assets_.play_sound(kSfxFire);
            spawn_projectile(active_x(), active_y(), tx, ty, 2, 13, 180);
            int hits = 0;
            for (int dx = -1; dx <= 1; ++dx) {
                for (int dy = -1; dy <= 1; ++dy) {
                    if (sp.id == 40) add_field(tx + dx, ty + dy, 0, 0, 8, 2);
                    else add_field(tx + dx, ty + dy, 3, 5, -1, 0);
                    spawn_burst(tx + dx, ty + dy, 13, 220);
                    if (auto* m = monster_at_mut(tx + dx, ty + dy)) {
                        if (m->attitude == 1) {
                            const int dmg = (sp.id == 40 ? 24 : 14) + static_cast<int>(rng_() % 15) + skill * 2;
                            deal_damage_to_monster(pc, *m, dmg, "blasts");
                            ++hits;
                        }
                    }
                }
            }
            if (hits == 0) log(pc.name + " casts " + sp.name + "!");
            if (encounter_.active && !has_live_hostiles()) { end_outdoor_encounter(true); return; }
        } else if (sp.id == 25 || sp.id == 37) { // Wall of Force / Wall of Ice
            add_field(tx, ty, 0, sp.id == 37 ? 4 : 1, 10, sp.id == 37 ? 2 : 3);
            spawn_burst(tx, ty, 14);
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            log(pc.name + " raises a " + sp.name + "!");
        } else if (sp.id == 28) { // Web 3x3
            for (int dx = -1; dx <= 1; ++dx)
                for (int dy = -1; dy <= 1; ++dy)
                    add_field(tx + dx, ty + dy, 0, 5, 10, 1);
            spawn_burst(tx, ty, 14);
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            log(pc.name + " fills the area with webs!");
        }
    } else {
        if (sp.id == 3 || sp.id == 14 || sp.id == 22) { // Turn Undead / Wound / Holy Scourge
            const int dmg = (sp.id == 3) ? (10 + static_cast<int>(rng_() % 11) + skill * 2)
                          : (sp.id == 14) ? (12 + static_cast<int>(rng_() % 11) + skill * 2)
                                          : (18 + static_cast<int>(rng_() % 16) + skill * 3);
            if (sfx_enabled_) assets_.play_sound(kSfxPriest);
            spawn_attack_projectile(selected_pc_, creature_index(tgt),
                                    8, 15, dmg, false, kSfxPriest, "smites");
        } else if (sp.id == 12) { // Curse
            tgt->slow += 6;
            spawn_burst(tx, ty, 15);
            if (sfx_enabled_) assets_.play_sound(kSfxPriest);
            log(monster_name(tgt->species) + " is cursed!");
        } else if (sp.id == 29 || sp.id == 41 || sp.id == 57) { // Smite / Flamestrike / Divine Thud 3x3 AoE
            if (sfx_enabled_) assets_.play_sound(sp.id == 41 ? kSfxFire : kSfxPriest);
            for (int dx = -1; dx <= 1; ++dx) {
                for (int dy = -1; dy <= 1; ++dy) {
                    spawn_burst(tx + dx, ty + dy, sp.id == 41 ? 13 : 15, 220);
                    if (auto* m = monster_at_mut(tx + dx, ty + dy)) {
                        if (m->attitude == 1) {
                            const int base = (sp.id == 57) ? 28 : (sp.id == 41 ? 22 : 16);
                            const int dmg = base + static_cast<int>(rng_() % 15) + skill * 2;
                            if (sp.id == 29) m->slow += 4;
                            deal_damage_to_monster(pc, *m, dmg, sp.id == 41 ? "scorches" : "smites");
                        }
                    }
                }
            }
            if (encounter_.active && !has_live_hostiles()) { end_outdoor_encounter(true); return; }
        }
    }
    consume_ap(3);
}

void Engine::cast_spell(const SpellDef& sp) {
    auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    if (pc.main_status != 1 || pc.cur_health <= 0) {
        log("Selected PC is unable to cast.");
        return;
    }
    if (pc.cur_sp < sp.sp_cost) {
        log(pc.name + " needs " + std::to_string(sp.sp_cost) + " SP.");
        return;
    }
    const int skill = sp.is_priest ? pc.skills[10] : pc.skills[9];
    if (skill < sp.min_skill && !noclip_) {
        log(pc.name + " lacks " + std::string(sp.is_priest ? "Priest" : "Mage") + " " +
            std::to_string(sp.min_skill) + ".");
        return;
    }

    spells_.active = false;

    if (sp.target_mode != TargetMode::None) {
        begin_spell_target(sp);
        return;
    }

    if (!sp.is_priest) {
        if (sp.id == 0 || sp.id == 23) { // Light / Long Light
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            const int amt = (sp.id == 0) ? 80 : 200;
            light_level_ += amt;
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            if (mode_ == GameMode::Town) spawn_burst(active_x(), active_y(), 14);
            log(pc.name + " casts " + sp.name + " (+" + std::to_string(amt) + ").");
        } else if (sp.id == 2 || sp.id == 21 || sp.id == 39) { // Minor Haste / Haste / Major Haste
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            haste_turns_ += (sp.id == 2) ? 6 : (sp.id == 21 ? 10 : 14);
            for (auto& m : party_pcs_) {
                if (m.main_status == 1 && m.cur_health > 0) {
                    m.status[3] = static_cast<int16_t>(std::min<int>(8, m.status[3] + (sp.id == 2 ? 6 : 8)));
                }
            }
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            if (mode_ == GameMode::Town) spawn_burst(active_x(), active_y(), 14);
            log(pc.name + " casts " + sp.name + "!");
        } else if (sp.id == 3 || sp.id == 55) { // Strength / Major Blessing
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            bless_turns_ += (sp.id == 55) ? 16 : 10;
            for (auto& m : party_pcs_) {
                if (m.main_status == 1 && m.cur_health > 0) {
                    m.status[1] = static_cast<int16_t>(std::min<int>(8, m.status[1] + 8));
                }
            }
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            if (mode_ == GameMode::Town) spawn_burst(active_x(), active_y(), 15);
            log(pc.name + " casts " + sp.name + "!");
        } else if (sp.id == 16 || sp.id == 26 || sp.id == 58) { // Summon Beast / Weak Summoning / Major Summoning
            if (mode_ != GameMode::Town) { log("Summon in town or combat."); return; }
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            static constexpr uint8_t kBeasts[3] = {78, 82, 108};           // Cave Rat, Bat, Lizard
            static constexpr uint8_t kWeak[4]   = {115, 117, 72, 118};     // Wolf, Bear, Giant Lizard, Giant Spider
            static constexpr uint8_t kMajor[4]  = {45, 85, 159, 73};       // Ogre, Demon, Golem of Blades, Fire Lizard
            const uint8_t spc = (sp.id == 16) ? kBeasts[rng_() % 3]
                              : (sp.id == 26) ? kWeak[rng_() % 4]
                                              : kMajor[rng_() % 4];
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            summon_ally(spc, sp.id == 58 ? 2 : 1);
        } else if (sp.id == 54) { // Shockwave
            if (mode_ != GameMode::Town) { log("No enemies outdoors."); return; }
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            if (sfx_enabled_) assets_.play_sound(kSfxFire);
            for (auto& m : active_creatures_) {
                if (!m.active || m.species == 0 || m.attitude != 1) continue;
                const int d = std::max(std::abs(m.x - active_x()), std::abs(m.y - active_y()));
                if (d <= 4 && is_tile_visible(m.x, m.y)) {
                    spawn_burst(m.x, m.y, 14, 220);
                    deal_damage_to_monster(pc, m, 24 + static_cast<int>(rng_() % 20) + skill * 2, "shocks");
                }
            }
            if (encounter_.active && !has_live_hostiles()) { end_outdoor_encounter(true); return; }
        } else if (sp.id == 6) { // Identify
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            int cnt = 0;
            for (auto& m : party_pcs_) {
                for (auto& it : m.items) {
                    if (!it.identified) { it.identified = true; ++cnt; }
                }
            }
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            log(cnt > 0 ? ("Identified " + std::to_string(cnt) + " item(s)!") : "All items already identified.");
        } else if (sp.id == 9 || sp.id == 33) { // True Sight / Magic Map
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            reveal_current_map();
            show_minimap_ = true;
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            log(pc.name + " reveals the entire map!");
        } else if (sp.id == 20) { // Unlock Doors
            if (mode_ != GameMode::Town) { log("No doors outdoors."); return; }
            const int dim = town_dim();
            const int ax = active_x(), ay = active_y();
            int opened = 0;
            for (int dx = -1; dx <= 1; ++dx) {
                for (int dy = -1; dy <= 1; ++dy) {
                    const int nx = ax + dx, ny = ay + dy;
                    if (nx >= 0 && ny >= 0 && nx < dim && ny < dim) {
                        uint8_t& tile = town_terrain_[static_cast<size_t>(nx * dim + ny)];
                        if (is_locked_door(tile) || is_unlocked_door(tile)) {
                            tile = open_door_variant(tile);
                            spawn_burst(nx, ny, 14);
                            ++opened;
                        }
                    }
                }
            }
            if (opened == 0) { log("No locked doors adjacent."); return; }
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            if (sfx_enabled_) assets_.play_sound(kSfxDoor);
            log(pc.name + " unlocks " + std::to_string(opened) + " door(s)!");
        }
    } else {
        if (sp.id == 0 || sp.id == 10 || sp.id == 38) { // Minor Bless / Bless / Bless Party
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            bless_turns_ += (sp.id == 0) ? 10 : 18;
            for (auto& m : party_pcs_) {
                if (m.main_status == 1 && m.cur_health > 0) {
                    m.status[1] = static_cast<int16_t>(std::min<int>(8, m.status[1] + (sp.id == 0 ? 6 : 8)));
                }
            }
            if (sfx_enabled_) assets_.play_sound(kSfxPriest);
            if (mode_ == GameMode::Town) spawn_burst(active_x(), active_y(), 15);
            log(pc.name + " casts " + sp.name + "!");
        } else if (sp.id == 1 || sp.id == 2 || sp.id == 11 || sp.id == 20 || sp.id == 30 || sp.id == 39) { // Heal / Poison variants
            int best_pc = selected_pc_;
            for (int i = 0; i < 6; ++i) {
                if (party_pcs_[static_cast<size_t>(i)].main_status == 1 &&
                    party_pcs_[static_cast<size_t>(i)].cur_health > 0 &&
                    (party_pcs_[static_cast<size_t>(i)].max_health - party_pcs_[static_cast<size_t>(i)].cur_health) >
                    (party_pcs_[static_cast<size_t>(best_pc)].max_health - party_pcs_[static_cast<size_t>(best_pc)].cur_health)) {
                    best_pc = i;
                }
            }
            auto& target = party_pcs_[static_cast<size_t>(best_pc)];
            const int amt = (sp.id == 2 || sp.id == 11 || sp.id == 30) ? (4 + static_cast<int>(rng_() % 5))
                          : (sp.id == 1)  ? (8 + static_cast<int>(rng_() % 9) + skill)
                          : (sp.id == 20) ? (22 + static_cast<int>(rng_() % 19) + skill * 2)
                                          : (40 + static_cast<int>(rng_() % 31) + skill * 3);
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            target.cur_health = static_cast<int16_t>(std::min<int>(target.max_health, target.cur_health + amt));
            if (sp.id == 2 || sp.id == 11 || sp.id == 30) {
                for (auto& m : party_pcs_) {
                    if (m.main_status == 1 && m.status[2] > 0) {
                        m.status[2] = (sp.id == 2) ? static_cast<int16_t>(std::max(0, m.status[2] - 4)) : 0;
                    }
                }
            }
            if (sfx_enabled_) assets_.play_sound(kSfxHeal);
            if (mode_ == GameMode::Town) {
                spawn_burst(active_x(), active_y(), 15);
                spawn_floating_text(active_x(), active_y(), "+" + std::to_string(amt), {85, 240, 110, 255});
            }
            log(pc.name + " casts " + sp.name + " on " + target.name + " (+" + std::to_string(amt) + " HP).");
        } else if (sp.id == 15) { // Summon Spirit
            if (mode_ != GameMode::Town) { log("Summon in town or combat."); return; }
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            static constexpr uint8_t kSpirits[3] = {65, 61, 125}; // Spirit, Ghost, Shade
            if (sfx_enabled_) assets_.play_sound(kSfxPriest);
            summon_ally(kSpirits[rng_() % 3], 1);
        } else if (sp.id == 4) { // Location
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            if (sfx_enabled_) assets_.play_sound(kSfxPriest);
            log("Location: Outdoors (" + std::to_string(out_x_) + "," + std::to_string(out_y_) +
                ") Town (" + std::to_string(active_x()) + "," + std::to_string(active_y()) + ").");
        } else if (sp.id == 7 || sp.id == 25) { // Minor Manna / Manna
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            const uint32_t f = (sp.id == 7) ? 15u : 40u;
            party_food_ += f;
            if (sfx_enabled_) assets_.play_sound(kSfxHeal);
            log(pc.name + " conjures +" + std::to_string(f) + " food!");
        } else if (sp.id == 13) { // Priest Light
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            light_level_ += 100;
            if (sfx_enabled_) assets_.play_sound(kSfxPriest);
            log(pc.name + " casts Light (+100).");
        } else if (sp.id == 19) { // Awaken
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            for (auto& m : party_pcs_) m.status[11] = 0;
            if (sfx_enabled_) assets_.play_sound(kSfxHeal);
            log(pc.name + " awakens the party!");
        } else if (sp.id == 21 || sp.id == 46) { // Light Heal All / Heal All
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            const int amt = (sp.id == 46 ? 28 : 14) + static_cast<int>(rng_() % 15) + skill * 2;
            for (auto& m : party_pcs_) {
                if (m.main_status == 1 && m.cur_health > 0) {
                    m.cur_health = static_cast<int16_t>(std::min<int>(m.max_health, m.cur_health + amt));
                }
            }
            if (sfx_enabled_) assets_.play_sound(kSfxHeal);
            if (mode_ == GameMode::Town) {
                spawn_burst(active_x(), active_y(), 15);
                spawn_floating_text(active_x(), active_y(), "+" + std::to_string(amt), {85, 240, 110, 255});
            }
            log(pc.name + " heals party (+" + std::to_string(amt) + " HP).");
        } else if (sp.id == 40 || sp.id == 56) { // Raise Dead / Resurrect
            bool revived = false;
            for (auto& m : party_pcs_) {
                if (m.main_status == 1 && m.cur_health <= 0) {
                    if (!revived) pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
                    m.cur_health = std::max<int16_t>(1, static_cast<int16_t>(m.max_health / 2));
                    m.status[2] = 0;
                    if (sfx_enabled_) assets_.play_sound(kSfxHeal);
                    log(pc.name + " revives " + m.name + "!");
                    revived = true;
                    if (sp.id == 40) break;
                }
            }
            if (!revived) { log("No fallen party member to revive."); return; }
        }
    }
    consume_ap(3);
}

void Engine::check_party_wipe() {
    bool any_alive = false;
    for (const auto& pc : party_pcs_) {
        if (pc.main_status == 1 && pc.cur_health > 0) { any_alive = true; break; }
    }
    if (any_alive || popup_.active) return;
    show_choice_popup("Party Defeated!",
                      "Every member of your party has fallen. Reload your last save or revive at Fort Emergence?",
                      "Reload Save (Y)", "Revive (N)",
                      [this](bool reload) {
                          if (reload && !saves_.empty()) {
                              load_save_slot(0);
                          } else {
                              if (encounter_.active) end_outdoor_encounter(false);
                              combat_mode_ = false;
                              for (auto& pc : party_pcs_) {
                                  if (pc.main_status == 1) {
                                      pc.cur_health = std::max<int16_t>(1, static_cast<int16_t>(pc.max_health / 2));
                                      pc.cur_sp = std::max<int16_t>(0, static_cast<int16_t>(pc.max_sp / 2));
                                      pc.status.fill(0);
                                  }
                              }
                              enter_town(0, 0);
                              log("A passing healer revives your party in Krizsan.");
                          }
                      });
}

void Engine::open_alchemy() {
    talk_.active = popup_.active = spells_.active = shop_.active = charsheet_.active = container_.active = item_info_.active = false;
    alchemy_.active = true;
}

void Engine::brew_recipe(size_t idx) {
    if (idx >= alchemy_.recipes.size()) return;
    auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    const auto& r = alchemy_.recipes[idx];
    if (pc.skills[12] < r.min_skill && !noclip_) {
        log(pc.name + " needs Alchemy " + std::to_string(r.min_skill) + ".");
        return;
    }
    if (pc.items.size() >= 24) {
        log(pc.name + "'s pack is full!");
        return;
    }
    // Consume an alchemy herb (variety == 22) if carried, otherwise pay gold for herbs
    int herb_idx = -1;
    for (size_t i = 0; i < pc.items.size(); ++i) {
        if (pc.items[i].variety == 22) { herb_idx = static_cast<int>(i); break; }
    }
    if (herb_idx >= 0) {
        pc.items.erase(pc.items.begin() + herb_idx);
    } else {
        if (party_gold_ < static_cast<uint32_t>(r.gold_cost)) {
            log("Need an herb or " + std::to_string(r.gold_cost) + " gold for ingredients.");
            return;
        }
        party_gold_ -= static_cast<uint32_t>(r.gold_cost);
    }
    PcItem pot;
    pot.variety = 7;
    pot.item_level = static_cast<uint8_t>(r.min_skill + 1);
    pot.charges = 1;
    pot.graphic_num = r.graphic_num;
    pot.value = static_cast<uint16_t>(r.gold_cost * 2);
    pot.full_name = r.name;
    pot.short_name = "Potion";
    pot.identified = true;
    pot.raw.fill(0);
    pot.raw[0] = 7; pot.raw[2] = pot.item_level; pot.raw[6] = 1; pot.raw[9] = pot.graphic_num; pot.raw[17] = 1;
    std::strncpy(reinterpret_cast<char*>(pot.raw.data() + 23), pot.full_name.c_str(), 24);
    std::strncpy(reinterpret_cast<char*>(pot.raw.data() + 48), pot.short_name.c_str(), 14);
    pc.items.push_back(std::move(pot));
    if (sfx_enabled_) assets_.play_sound(kSfxPotion);
    log(pc.name + " brews " + r.name + "!");
}

void Engine::open_item_info(size_t item_idx) {
    const auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    if (item_idx >= pc.items.size()) return;
    talk_.active = popup_.active = spells_.active = shop_.active = charsheet_.active = container_.active = alchemy_.active = false;
    item_info_.active = true;
    item_info_.item_idx = item_idx;
}

void Engine::give_item_to_pc(size_t item_idx, int dest_pc) {
    if (dest_pc < 0 || dest_pc >= 6 || dest_pc == selected_pc_) return;
    auto& src = party_pcs_[static_cast<size_t>(selected_pc_)];
    auto& dst = party_pcs_[static_cast<size_t>(dest_pc)];
    if (item_idx >= src.items.size() || dst.main_status != 1) return;
    if (dst.items.size() >= 24) {
        log(dst.name + "'s pack is full!");
        return;
    }
    PcItem moved = src.items[item_idx];
    moved.equipped = false;
    const std::string nm = moved.display_name();
    dst.items.push_back(std::move(moved));
    src.items.erase(src.items.begin() + static_cast<ptrdiff_t>(item_idx));
    item_info_.active = false;
    if (sfx_enabled_) assets_.play_sound(kSfxClick);
    log(src.name + " gives " + nm + " to " + dst.name + ".");
}

void Engine::identify_item(size_t item_idx, int cost_gold) {
    auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    if (item_idx >= pc.items.size()) return;
    auto& it = pc.items[item_idx];
    if (it.identified) { log("Already identified."); return; }
    if (cost_gold > 0 && party_gold_ < static_cast<uint32_t>(cost_gold)) {
        log("Need " + std::to_string(cost_gold) + " gold to identify.");
        return;
    }
    party_gold_ -= static_cast<uint32_t>(cost_gold);
    it.identified = true;
    if (sfx_enabled_) assets_.play_sound(kSfxMage);
    log("Identified: " + it.display_name() + "!");
}

int Engine::time_of_day_phase() const {
    const uint32_t t = party_age_ % 3700u;
    if (t < 400u) return 0;   // Dawn
    if (t < 2600u) return 1;  // Day
    if (t < 3000u) return 2;  // Dusk
    return 3;                 // Night
}

const char* Engine::time_of_day_name() const {
    static constexpr const char* kNames[4] = {"Dawn", "Day", "Dusk", "Night"};
    return kNames[time_of_day_phase()];
}

void Engine::update_explored() {
    if (mode_ == GameMode::Outdoors) {
        const int ox0 = static_cast<int>(base_out_c_x_) * OutdoorSector::kSize;
        const int oy0 = static_cast<int>(base_out_c_y_) * OutdoorSector::kSize;
        for (int dx = -4; dx <= 4; ++dx) {
            for (int dy = -4; dy <= 4; ++dy) {
                const int wx = out_x_ + dx, wy = out_y_ + dy;
                if (!is_tile_visible(wx, wy)) continue;
                const int rx = wx - ox0, ry = wy - oy0;
                if (rx >= 0 && rx < 96 && ry >= 0 && ry < 96) {
                    out_explored_[static_cast<size_t>(rx * 96 + ry)] = 1;
                }
            }
        }
    } else if (mode_ == GameMode::Town) {
        const int dim = town_dim();
        if (static_cast<int>(town_explored_.size()) != dim * dim) {
            town_explored_.assign(static_cast<size_t>(dim * dim), 0);
        }
        const int ax = active_x(), ay = active_y();
        for (int dx = -4; dx <= 4; ++dx) {
            for (int dy = -4; dy <= 4; ++dy) {
                const int tx = ax + dx, ty = ay + dy;
                if (tx >= 0 && ty >= 0 && tx < dim && ty < dim && is_tile_visible(tx, ty)) {
                    town_explored_[static_cast<size_t>(tx * dim + ty)] = 1;
                }
            }
        }
    }
}

void Engine::reveal_current_map() {
    if (mode_ == GameMode::Outdoors) {
        out_explored_.fill(1);
    } else if (mode_ == GameMode::Town) {
        const int dim = town_dim();
        town_explored_.assign(static_cast<size_t>(dim * dim), 1);
    }
}

bool Engine::is_tile_explored(int x, int y) const {
    if (full_bright_) return true;
    if (mode_ == GameMode::Outdoors) {
        const int rx = x - static_cast<int>(base_out_c_x_) * OutdoorSector::kSize;
        const int ry = y - static_cast<int>(base_out_c_y_) * OutdoorSector::kSize;
        if (rx < 0 || rx >= 96 || ry < 0 || ry >= 96) return true;
        return out_explored_[static_cast<size_t>(rx * 96 + ry)] != 0;
    }
    const int dim = town_dim();
    if (x < 0 || y < 0 || x >= dim || y >= dim) return false;
    const size_t idx = static_cast<size_t>(x * dim + y);
    return idx < town_explored_.size() && town_explored_[idx] != 0;
}

void Engine::apply_tile_hazard(int x, int y) {
    if (noclip_) return;
    const uint8_t tile = current_tile(x, y);
    if (tile == 75 || tile == 76 || tile == 207) { // Lava / Fire Pit
        const int dmg = (in_boat_ > 0) ? 2 : (4 + static_cast<int>(rng_() % 7));
        if (combat_mode_) {
            auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
            pc.cur_health = static_cast<int16_t>(std::max(0, pc.cur_health - dmg));
        } else {
            for (auto& pc : party_pcs_) {
                if (pc.main_status == 1 && pc.cur_health > 0) {
                    pc.cur_health = static_cast<int16_t>(std::max(0, pc.cur_health - dmg));
                }
            }
        }
        if (sfx_enabled_) assets_.play_sound(kSfxFire);
        if (mode_ == GameMode::Town) spawn_burst(x, y, 13, 180);
        log("Ouch! The scorching heat deals " + std::to_string(dmg) + " damage!");
        check_party_wipe();
    } else if (tile == 88 || tile == 90) { // Swamp
        if (rng_() % 4 == 0) {
            auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
            if (pc.main_status == 1 && pc.cur_health > 0) {
                pc.status[2] = static_cast<int16_t>(std::min<int>(8, pc.status[2] + 2));
                log("The noxious swamp poisons " + pc.name + "!");
            }
        }
    } else if (tile == 226) { // Pit
        const int dmg = 3 + static_cast<int>(rng_() % 5);
        auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
        if (pc.main_status == 1 && pc.cur_health > 0) {
            pc.cur_health = static_cast<int16_t>(std::max(0, pc.cur_health - dmg));
            if (sfx_enabled_) assets_.play_sound(kSfxHit);
            log(pc.name + " stumbles into a pit (-" + std::to_string(dmg) + " HP)!");
            check_party_wipe();
        }
    }
}

bool Engine::check_and_disarm_trap(int x, int y) {
    if (mode_ != GameMode::Town || encounter_.active) return false;
    const uint32_t key = (static_cast<uint32_t>(town_id_) << 16) | (static_cast<uint32_t>(x) << 8) | static_cast<uint32_t>(y);
    if (disarmed_traps_.count(key)) return false;
    // Deterministic ~20% trap chance on locked doors & containers
    if (((town_id_ * 31 + x * 17 + y * 13) % 5) != 0) return false;
    disarmed_traps_.insert(key);
    auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    const int roll = static_cast<int>(rng_() % 20) + 1 + pc.skills[14] * 2 + pc.skills[1] / 2;
    if (noclip_ || roll >= 15) {
        if (sfx_enabled_) assets_.play_sound(kSfxClick);
        log(pc.name + " spots and disarms a trap!");
        return true;
    }
    const int dmg = 6 + static_cast<int>(rng_() % 9);
    pc.cur_health = static_cast<int16_t>(std::max(0, pc.cur_health - dmg));
    if (rng_() % 2 == 0) pc.status[2] = static_cast<int16_t>(std::min<int>(8, pc.status[2] + 3));
    if (sfx_enabled_) assets_.play_sound(kSfxFire);
    spawn_burst(x, y, 13, 200);
    log("TRAP! " + pc.name + " triggers a trap (-" + std::to_string(dmg) + " HP)!");
    check_party_wipe();
    return false;
}

void Engine::trigger_town_hostility(const std::string& reason) {
    if (mode_ != GameMode::Town || encounter_.active) return;
    if (!town_hostile_) {
        town_hostile_ = true;
        for (auto& c : active_creatures_) {
            if (c.active && c.species != 0) c.attitude = 1;
        }
        if (sfx_enabled_) assets_.play_sound(kSfxSword);
        log("CRIME! " + reason + " The town turns hostile!");
    }
}

void Engine::open_spell_shop(bool priest, const std::string& title) {
    talk_.active = popup_.active = spells_.active = shop_.active = charsheet_.active = container_.active = alchemy_.active = item_info_.active = false;
    spell_shop_ = SpellShopState{};
    spell_shop_.active = true;
    spell_shop_.priest = priest;
    spell_shop_.title = title;
    const auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    const auto& cat = priest ? spells_.priest_spells : spells_.mage_spells;
    for (const auto& sp : cat) {
        if (sp.id < 0 || sp.id >= 62) continue;
        const bool knows = priest ? (pc.priest_spells[static_cast<size_t>(sp.id)] != 0)
                                  : (pc.mage_spells[static_cast<size_t>(sp.id)] != 0);
        if (!knows) {
            spell_shop_.offers.push_back(sp);
            spell_shop_.prices.push_back(sp.min_skill * 40 + sp.sp_cost * 15);
        }
    }
    if (spell_shop_.offers.empty()) {
        spell_shop_.active = false;
        log(pc.name + " already knows all spells taught here!");
    }
}

void Engine::buy_spell(size_t idx) {
    if (idx >= spell_shop_.offers.size()) return;
    auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    const auto& sp = spell_shop_.offers[idx];
    const uint32_t price = static_cast<uint32_t>(spell_shop_.prices[idx]);
    if (party_gold_ < price) {
        log("Need " + std::to_string(price) + " gold to learn " + sp.name + ".");
        return;
    }
    party_gold_ -= price;
    if (spell_shop_.priest) pc.priest_spells[static_cast<size_t>(sp.id)] = 1;
    else pc.mage_spells[static_cast<size_t>(sp.id)] = 1;
    if (sfx_enabled_) assets_.play_sound(spell_shop_.priest ? kSfxPriest : kSfxMage);
    log(pc.name + " learned " + sp.name + " (-" + std::to_string(price) + "g)!");
    spell_shop_.offers.erase(spell_shop_.offers.begin() + static_cast<ptrdiff_t>(idx));
    spell_shop_.prices.erase(spell_shop_.prices.begin() + static_cast<ptrdiff_t>(idx));
    if (spell_shop_.offers.empty()) spell_shop_.active = false;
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
    talk_.active = popup_.active = spells_.active = shop_.active = charsheet_.active = container_.active = alchemy_.active = item_info_.active = spell_shop_.active = false;
    save_menu_.active = true;
    save_menu_.saving = saving;
}

void Engine::open_party_create() {
    save_menu_.active = false;
    create_ = PartyCreateState{};
    create_.pcs = {{
        {"Alaric", 0, 0, 0},
        {"Bryn",   2, 0, 8},
        {"Kael",   1, 1, 16},
        {"Lyra",   0, 2, 4},
        {"Orin",   0, 3, 24},
        {"Sera",   0, 4, 28},
    }};
    mode_ = GameMode::PartyCreate;
    SDL_StartTextInput();
}

void Engine::start_new_party() {
    SDL_StopTextInput();
    party_pcs_.fill(PcRecord{});
    auto give_master = [&](PcRecord& pc, int code, bool eq) {
        if (code > 0 && static_cast<size_t>(code) < tables_.master_items.size()) {
            PcItem it = make_pc_item(tables_.master_items[static_cast<size_t>(code)]);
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
    party_age_ = 0;
    party_gold_ = 350;
    party_food_ = 120;
    light_level_ = 0;
    bless_turns_ = haste_turns_ = 0;
    stuff_done_.fill(0);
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

void Engine::attack_monster(TownCreature& m, bool ranged) {
    if (m.attitude != 1) {
        trigger_town_hostility("You assaulted a citizen!");
    }
    int attacker = selected_pc_;
    if (party_pcs_[static_cast<size_t>(attacker)].main_status != 1 ||
        party_pcs_[static_cast<size_t>(attacker)].cur_health <= 0) {
        attacker = -1;
        for (int i = 0; i < 6; ++i) {
            if (party_pcs_[static_cast<size_t>(i)].main_status == 1 &&
                party_pcs_[static_cast<size_t>(i)].cur_health > 0) {
                attacker = i;
                break;
            }
        }
    }
    if (attacker < 0) {
        log("No conscious party member!");
        return;
    }

    auto& pc = party_pcs_[static_cast<size_t>(attacker)];
    const int roll = static_cast<int>(rng_() % 20) + 1 + pc.level * 2 + (bless_turns_ > 0 ? 3 : 0);
    const int target = 8 + tables_.monster_arm(m.species) / 3;
    const bool missed = (roll < target);

    if (ranged) {
        if (sfx_enabled_) assets_.play_sound(kSfxBow);
        const int base = 4 + pc.skills[7] + pc.level;
        const int dmg = std::max(1, base + static_cast<int>(rng_() % 6) - tables_.monster_arm(m.species) / 5);
        spawn_attack_projectile(attacker, creature_index(&m), 3, missed ? -1 : 13,
                                missed ? 0 : dmg, missed, missed ? kSfxMiss : kSfxHit,
                                "shoots", pc.name + " misses " + monster_name(m.species) + ".");
        return;
    }

    if (missed) {
        if (sfx_enabled_) assets_.play_sound(kSfxMiss);
        spawn_floating_text(m.x, m.y, "MISS", {200, 200, 210, 255});
        log(pc.name + " misses " + monster_name(m.species) + ".");
        return;
    }

    const int dmg = std::max(1, pc_weapon_damage(pc) + static_cast<int>(rng_() % 6) - tables_.monster_arm(m.species) / 5);
    if (sfx_enabled_) assets_.play_sound(kSfxSword);
    spawn_burst(m.x, m.y, 13, 140);
    deal_damage_to_monster(pc, m, dmg, "hits");
    if (encounter_.active && !has_live_hostiles()) {
        end_outdoor_encounter(true);
    }
}

void Engine::fire_ranged_at_nearest() {
    auto* best = find_nearest_visible_hostile(4);
    if (!best) {
        log("No visible hostile within range 4.");
        return;
    }
    attack_monster(*best, true);
    consume_ap(3);
}

void Engine::step_monsters() {
    if (mode_ != GameMode::Town) return;
    const int dim = town_dim();

    for (size_t ci = 0; ci < active_creatures_.size(); ++ci) {
        auto& c = active_creatures_[ci];
        if (!c.active || c.species == 0 || c.attitude != 1) continue;
        const bool doomed = std::any_of(vfx_.begin(), vfx_.end(), [&](const ActiveVfx& v) {
            return !v.is_burst && v.target_idx == static_cast<int>(ci) && !v.is_miss && v.damage >= c.hp;
        });
        if (doomed) continue;

        // Monster status ticks
        if (c.poison > 0) {
            const int pdmg = 2 + static_cast<int>(rng_() % 3);
            c.hp -= pdmg;
            --c.poison;
            if (c.hp <= 0) {
                c.active = false;
                add_field(c.x, c.y, 3, 0, -1, 0);
                log(monster_name(c.species) + " dies of poison!");
                continue;
            }
        }
        if (c.asleep > 0) { --c.asleep; continue; }
        if (c.slow > 0) {
            --c.slow;
            if (c.slow % 2 == 1) continue;
        }
        if (c.fear > 0) --c.fear;

        // Choose target (nearest living PC in combat mode, or party coord otherwise)
        int tx = town_x_, ty = town_y_, tgt_pc = -1;
        if (combat_mode_) {
            int best_d = 999;
            for (int i = 0; i < 6; ++i) {
                if (combat_pcs_[static_cast<size_t>(i)].placed &&
                    party_pcs_[static_cast<size_t>(i)].main_status == 1 &&
                    party_pcs_[static_cast<size_t>(i)].cur_health > 0) {
                    const int d = std::max(std::abs(combat_pcs_[static_cast<size_t>(i)].x - static_cast<int>(c.x)),
                                           std::abs(combat_pcs_[static_cast<size_t>(i)].y - static_cast<int>(c.y)));
                    if (d < best_d) { best_d = d; tx = combat_pcs_[static_cast<size_t>(i)].x; ty = combat_pcs_[static_cast<size_t>(i)].y; tgt_pc = i; }
                }
            }
            if (tgt_pc < 0) continue;
        }
        const int dx = tx - static_cast<int>(c.x);
        const int dy = ty - static_cast<int>(c.y);
        const int dist = std::max(std::abs(dx), std::abs(dy));
        if (dist > 8 || !can_see(c.x, c.y, tx, ty)) continue;

        auto pick_victim = [&]() -> int {
            if (tgt_pc >= 0) return tgt_pc;
            std::vector<int> alive;
            for (int i = 0; i < 6; ++i) {
                if (party_pcs_[static_cast<size_t>(i)].main_status == 1 &&
                    party_pcs_[static_cast<size_t>(i)].cur_health > 0) alive.push_back(i);
            }
            return alive.empty() ? -1 : alive[rng_() % alive.size()];
        };

        const bool fleeing = (c.fear > 0) || (c.max_hp > 0 && c.hp * 4 < c.max_hp && tables_.monster_lvl(c.species) < 12);
        const bool can_cast = (tables_.monst_mu[c.species] > 0 || tables_.monst_cl[c.species] > 0);
        const bool can_shoot = (tables_.monst_spec_skill[c.species] == 1 || tables_.monst_spec_skill[c.species] == 2);

        if (!fleeing && dist <= 1) {
            const int vi = pick_victim();
            if (vi < 0) continue;
            auto& victim = party_pcs_[static_cast<size_t>(vi)];
            const int def = pc_armor_defense(victim);
            const int raw = roll_monster_damage(c.species);
            const int dmg = std::max(1, raw - def / 4);
            victim.cur_health = static_cast<int16_t>(std::max(0, victim.cur_health - dmg));
            if (sfx_enabled_) assets_.play_sound(kSfxHit);
            spawn_floating_text(tx, ty, "-" + std::to_string(dmg), {255, 55, 55, 255});
            log(monster_name(c.species) + " hits " + victim.name + " (" + std::to_string(dmg) + ")!");
            if (tables_.monst_poison[c.species] > 0 && (rng_() % 3 == 0)) {
                victim.status[2] = static_cast<int16_t>(std::min<int>(8, victim.status[2] + std::max(1, static_cast<int>(tables_.monst_poison[c.species]) / 2)));
                log(victim.name + " is poisoned!");
            }
        } else if (!fleeing && dist >= 2 && dist <= 6 && (can_cast || can_shoot) && (rng_() % 2 == 0)) {
            const int vi = pick_victim();
            if (vi < 0) continue;
            auto& victim = party_pcs_[static_cast<size_t>(vi)];
            const int power = can_cast ? (5 + tables_.monst_mu[c.species] * 2 + tables_.monst_cl[c.species] * 2)
                                       : (4 + tables_.monster_lvl(c.species));
            const int dmg = std::max(1, power + static_cast<int>(rng_() % 7) - pc_armor_defense(victim) / 5);
            victim.cur_health = static_cast<int16_t>(std::max(0, victim.cur_health - dmg));
            spawn_projectile(c.x, c.y, tx, ty, can_cast ? 2 : 3, can_cast ? 13 : -1, 180);
            if (sfx_enabled_) assets_.play_sound(can_cast ? kSfxFire : kSfxBow);
            log(monster_name(c.species) + (can_cast ? " blasts " : " shoots ") + victim.name + " (" + std::to_string(dmg) + ")!");
        } else if (c.mobile != 0) {
            if (has_field_kind(c.x, c.y, 1) && (rng_() % 2 == 0)) continue;
            const int dir = fleeing ? -1 : 1;
            const int sx = ((dx > 0) ? 1 : (dx < 0 ? -1 : 0)) * dir;
            const int sy = ((dy > 0) ? 1 : (dy < 0 ? -1 : 0)) * dir;
            const int nx = c.x + sx;
            const int ny = c.y + sy;
            const bool occ_pc = combat_mode_ ? (pc_at_combat(nx, ny) != -1) : (nx == town_x_ && ny == town_y_);
            if (nx >= 0 && ny >= 0 && nx < dim && ny < dim &&
                !occ_pc && !tables_.is_impassable(current_tile(nx, ny)) && !has_field_kind(nx, ny, 3) && monster_at(nx, ny) == nullptr) {
                c.x = static_cast<uint8_t>(nx);
                c.y = static_cast<uint8_t>(ny);
            }
        }
    }
    // Allied summoned creatures (attitude == 2) pursue and fight hostile enemies
    for (size_t ci = 0; ci < active_creatures_.size(); ++ci) {
        auto& ally = active_creatures_[ci];
        if (!ally.active || ally.species == 0 || ally.attitude != 2) continue;
        TownCreature* best = nullptr;
        int best_d = 999;
        for (auto& foe : active_creatures_) {
            if (!foe.active || foe.species == 0 || foe.attitude != 1) continue;
            const int d = std::max(std::abs(static_cast<int>(foe.x) - static_cast<int>(ally.x)),
                                   std::abs(static_cast<int>(foe.y) - static_cast<int>(ally.y)));
            if (d < best_d && d <= 8) { best_d = d; best = &foe; }
        }
        if (!best) continue;
        if (best_d <= 1) {
            const int dmg = std::max(2, roll_monster_damage(ally.species));
            best->hp -= dmg;
            spawn_burst(best->x, best->y, 13, 140);
            spawn_floating_text(best->x, best->y, "-" + std::to_string(dmg), {110, 235, 130, 255});
            if (sfx_enabled_) assets_.play_sound(kSfxSword);
            if (best->hp <= 0) {
                best->active = false;
                add_field(best->x, best->y, 3, 0, -1, 0);
                log("Allied " + monster_name(ally.species) + " slays " + monster_name(best->species) + "!");
            } else {
                log("Allied " + monster_name(ally.species) + " hits " + monster_name(best->species) + " (" + std::to_string(dmg) + ").");
            }
        } else {
            const int sx = (best->x > ally.x) ? 1 : (best->x < ally.x ? -1 : 0);
            const int sy = (best->y > ally.y) ? 1 : (best->y < ally.y ? -1 : 0);
            const int nx = ally.x + sx, ny = ally.y + sy;
            if (nx >= 0 && ny >= 0 && nx < dim && ny < dim &&
                !tables_.is_impassable(current_tile(nx, ny)) && !has_field_kind(nx, ny, 3) && monster_at(nx, ny) == nullptr) {
                ally.x = static_cast<uint8_t>(nx);
                ally.y = static_cast<uint8_t>(ny);
            }
        }
    }
    check_party_wipe();
}

void Engine::advance_turn() {
    if (mode_ == GameMode::Outdoors) {
        party_age_ += (in_horse_ > 0) ? 5u : 10u;
        ++out_steps_;
        const int food_interval = (in_horse_ > 0) ? 30 : 15;
        if (out_steps_ % food_interval == 0) {
            if (party_food_ > 0) {
                --party_food_;
            } else {
                log("You are starving!");
                for (auto& pc : party_pcs_) {
                    if (pc.main_status == 1 && pc.cur_health > 1) --pc.cur_health;
                }
            }
        }
        tick_statuses();
        step_outdoor_creatures();
        return;
    }
    party_age_ += 1;
    if (light_level_ > 0 && mode_ == GameMode::Town) --light_level_;
    if (bless_turns_ > 0) --bless_turns_;
    tick_statuses();
    tick_fields();
    if (encounter_.active && !has_live_hostiles()) {
        end_outdoor_encounter(true);
        return;
    }
    if (haste_turns_ > 0) {
        --haste_turns_;
        return; // Haste grants a free action (monsters skip every hasted turn)
    }
    step_monsters();
}

void Engine::move_player(int dx, int dy) {
    if (dx < 0) facing_left_ = true;
    else if (dx > 0) facing_left_ = false;

    if (mode_ == GameMode::Outdoors) {
        const int max_x = OutdoorSector::kGridWidth * OutdoorSector::kSize - 1;
        const int max_y = OutdoorSector::kGridHeight * OutdoorSector::kSize - 1;
        const int nx = std::clamp(out_x_ + dx, 0, max_x);
        const int ny = std::clamp(out_y_ + dy, 0, max_y);

        if (auto dest_town = world_.find_outdoor_entrance(nx, ny)) {
            int dir = 0;
            if (std::abs(dx) >= std::abs(dy)) dir = (dx > 0) ? 3 : 1;
            else dir = (dy > 0) ? 0 : 2;
            out_x_ = nx;
            out_y_ = ny;
            enter_town(*dest_town, dir);
            return;
        }

        // Check outdoor wandering monster collision
        for (int i = 0; i < 10; ++i) {
            const auto& oc = out_creatures_[static_cast<size_t>(i)];
            if (oc.exists && oc.lead_species() != 0 && oc.world_x == nx && oc.world_y == ny) {
                start_outdoor_encounter(i);
                return;
            }
        }

        const uint8_t tile = world_.world_outdoor_tile(nx, ny);
        const bool water = is_water_tile(tile);
        if (in_boat_ > 0) {
            if (!water && !noclip_) {
                if (tables_.is_impassable(tile)) {
                    log("Blocked: " + terrain_name(tile));
                    return;
                }
                // Landing on shore: leave boat on current water tile
                dismount_vehicle();
            }
        } else {
            if (water && !noclip_) {
                if (try_board_vehicle(nx, ny)) {
                    out_x_ = nx; out_y_ = ny;
                    advance_turn();
                    return;
                }
                log("Blocked: " + terrain_name(tile));
                return;
            }
            if (!noclip_ && tables_.is_impassable(tile)) {
                log("Blocked: " + terrain_name(tile));
                return;
            }
            try_board_vehicle(nx, ny);
        }
        out_x_ = nx;
        out_y_ = ny;
        if (sfx_enabled_) assets_.play_sound(kSfxStep);
        update_explored();
        apply_tile_hazard(out_x_, out_y_);
        check_special_encounter(out_x_, out_y_);
        advance_turn();
    } else if (mode_ == GameMode::Town) {
        const auto* t = encounter_.active ? nullptr : world_.town(town_id_);
        const int dim = town_dim();
        const int cur_x = active_x();
        const int cur_y = active_y();
        const int nx = cur_x + dx;
        const int ny = cur_y + dy;

        if (!combat_mode_ && !noclip_ && (nx < 0 || ny < 0 || nx >= dim || ny >= dim || (t && t->is_out_of_bounds(nx, ny)))) {
            exit_town();
            return;
        }

        const int cx = std::clamp(nx, 0, dim - 1);
        const int cy = std::clamp(ny, 0, dim - 1);
        if (!noclip_) {
            if (auto* m = monster_at_mut(cx, cy)) {
                if (m->attitude == 1) {
                    attack_monster(*m, false);
                    if (mode_ == GameMode::Town) consume_ap(3);
                } else {
                    start_talk(*m);
                }
                return;
            }
            if (combat_mode_ && pc_at_combat(cx, cy) != -1 && pc_at_combat(cx, cy) != selected_pc_) {
                return;
            }
            if (try_bump_terrain(cx, cy)) {
                consume_ap(1);
                return;
            }
            const uint8_t tile = current_tile(cx, cy);
            if (has_field_kind(cx, cy, 3)) {
                log("Blocked by a Magic Barrier! (Cast Dispel Fields)");
                return;
            }
            const bool water = is_water_tile(tile);
            if (in_boat_ > 0) {
                if (!water && tables_.is_impassable(tile)) {
                    log("Blocked: " + terrain_name(tile));
                    return;
                }
                if (!water) dismount_vehicle();
            } else if (water && try_board_vehicle(cx, cy)) {
                // boarded boat on water tile
            } else if (tables_.is_impassable(tile)) {
                log("Blocked: " + terrain_name(tile));
                return;
            } else {
                try_board_vehicle(cx, cy);
            }
            if (tables_.is_secret_passage(tile)) {
                log("You slip into a secret passage!");
            }
        }
        if (combat_mode_) {
            auto& cpc = combat_pcs_[static_cast<size_t>(selected_pc_)];
            cpc.x = cx; cpc.y = cy; cpc.facing_left = facing_left_;
            update_explored();
            apply_tile_hazard(cx, cy);
            consume_ap(1);
        } else {
            town_x_ = cx;
            town_y_ = cy;
            if (sfx_enabled_) assets_.play_sound(kSfxStep);
            update_explored();
            apply_tile_hazard(town_x_, town_y_);
            if (!encounter_.active && current_tile(town_x_, town_y_) == 78) {
                const int next_t = (town_id_ + 1) % Town::kStandardCount;
                if (sfx_enabled_) assets_.play_sound(kSfxMage);
                log("Stepped through a Portal to " + town_name(next_t) + "!");
                enter_town(next_t, 0);
                return;
            }
            check_special_encounter(town_x_, town_y_);
            advance_turn();
        }
    }
}

bool Engine::can_see(int x0, int y0, int x1, int y1) const {
    if (full_bright_) return true;
    if (x0 == x1 && y0 == y1) return true;

    const int dx = x1 - x0;
    const int dy = y1 - y0;
    const int steps = std::max(std::abs(dx), std::abs(dy));
    int obs = 0;

    for (int i = 1; i < steps; ++i) {
        const int sx = x0 + static_cast<int>(std::lround(static_cast<double>(dx * i) / steps));
        const int sy = y0 + static_cast<int>(std::lround(static_cast<double>(dy * i) / steps));
        obs += tables_.obscurity(current_tile(sx, sy));
        if (obs >= 5) return false;
    }
    return true;
}

bool Engine::pt_in_light(int x, int y) const {
    if (full_bright_ || mode_ != GameMode::Town || encounter_.active) return true;
    const auto* t = world_.town(town_id_);
    if (!t || t->lighting_type == 0) return true;
    if (t->is_lit_permanently(x, y)) return true;

    const double d = std::hypot(static_cast<double>(x - active_x()), static_cast<double>(y - active_y()));
    return static_cast<int>(d) <= tables_.light_radius(light_level_);
}

bool Engine::is_tile_visible(int tx, int ty) const {
    if (full_bright_) return true;
    const int cx = (mode_ == GameMode::Outdoors) ? out_x_ : active_x();
    const int cy = (mode_ == GameMode::Outdoors) ? out_y_ : active_y();
    if (mode_ == GameMode::Outdoors && time_of_day_phase() == 3) {
        const double d = std::hypot(static_cast<double>(tx - cx), static_cast<double>(ty - cy));
        if (static_cast<int>(d) > std::max(2, tables_.light_radius(light_level_))) return false;
    }
    if (!pt_in_light(tx, ty)) return false;
    return can_see(cx, cy, tx, ty);
}

void Engine::handle_event(const SDL_Event& ev, bool& running) {
    if (ev.type == SDL_QUIT) {
        running = false;
        return;
    }
    if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_F11) {
        toggle_fullscreen();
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
            else if (key == SDLK_UP || key == SDLK_PAGEUP) spell_shop_.scroll = std::max(0, spell_shop_.scroll - 1);
            else if (key == SDLK_DOWN || key == SDLK_PAGEDOWN) spell_shop_.scroll += 1;
            else if (key >= SDLK_1 && key <= SDLK_7) buy_spell(static_cast<size_t>(spell_shop_.scroll + (key - SDLK_1)));
        } else if (ev.type == SDL_MOUSEWHEEL) {
            spell_shop_.scroll = std::max(0, spell_shop_.scroll - ev.wheel.y);
        } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
            const int mx = ev.button.x, my = ev.button.y;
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
                } else if (key == SDLK_n || key == SDLK_ESCAPE) {
                    auto cb = std::move(popup_.on_choice);
                    popup_.active = false;
                    cb(false);
                }
            } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
                const int mx = ev.button.x, my = ev.button.y;
                if (my >= 276 && my <= 298) {
                    if (mx >= 52 && mx <= 144) {
                        auto cb = std::move(popup_.on_choice);
                        popup_.active = false;
                        cb(true);
                    } else if (mx >= 166 && mx <= 258) {
                        auto cb = std::move(popup_.on_choice);
                        popup_.active = false;
                        cb(false);
                    }
                }
            }
            return;
        }
        if ((ev.type == SDL_KEYDOWN &&
             (ev.key.keysym.sym == SDLK_ESCAPE || ev.key.keysym.sym == SDLK_RETURN || ev.key.keysym.sym == SDLK_SPACE)) ||
            ev.type == SDL_MOUSEBUTTONDOWN) {
            popup_.active = false;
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
            else if (key == SDLK_RETURN || key == SDLK_SPACE) execute_targeted_spell(targeting_.pending_spell, targeting_.x, targeting_.y);
            else if (key == SDLK_UP || key == SDLK_w) targeting_.y = std::max(0, targeting_.y - 1);
            else if (key == SDLK_DOWN || key == SDLK_s) targeting_.y = std::min(dim - 1, targeting_.y + 1);
            else if (key == SDLK_LEFT || key == SDLK_a) targeting_.x = std::max(0, targeting_.x - 1);
            else if (key == SDLK_RIGHT || key == SDLK_d) targeting_.x = std::min(dim - 1, targeting_.x + 1);
        }
        return;
    }

    if (alchemy_.active) {
        if (ev.type == SDL_KEYDOWN) {
            const SDL_Keycode key = ev.key.keysym.sym;
            if (key == SDLK_ESCAPE || key == SDLK_y) alchemy_.active = false;
            else if (key >= SDLK_1 && key <= SDLK_8) brew_recipe(static_cast<size_t>(key - SDLK_1));
        } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
            const int mx = ev.button.x, my = ev.button.y;
            if (mx >= 210 && mx <= 290 && my >= 352 && my <= 376) { alchemy_.active = false; return; }
            for (size_t i = 0; i < alchemy_.hit_rects.size(); ++i) {
                const auto& r = alchemy_.hit_rects[i];
                if (mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h) {
                    brew_recipe(i);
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
            else if (key >= SDLK_1 && key <= SDLK_6) give_item_to_pc(item_info_.item_idx, static_cast<int>(key - SDLK_1));
        } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
            const int mx = ev.button.x, my = ev.button.y;
            auto hit = [&](const SDL_Rect& r) { return r.w > 0 && mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h; };
            if (mx >= 210 && mx <= 290 && my >= 352 && my <= 376) { item_info_.active = false; return; }
            if (hit(item_info_.use_rect)) { item_info_.active = false; use_or_equip_item(item_info_.item_idx); return; }
            if (hit(item_info_.id_rect)) { identify_item(item_info_.item_idx, 25); return; }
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
                    } else if (m->attitude == 1 && d <= 4 && is_tile_visible(tx, ty)) {
                        attack_monster(*m, d > 1);
                        if (mode_ == GameMode::Town) consume_ap(3);
                        return;
                    }
                }
            }
            const int sx = (vx > 4) ? 1 : (vx < 4 ? -1 : 0);
            const int sy = (vy > 4) ? 1 : (vy < 4 ? -1 : 0);
            if (sx == 0 && sy == 0) {
                if (combat_mode_) { combat_pcs_[static_cast<size_t>(selected_pc_)].ap = 0; next_combat_pc(); }
                else { advance_turn(); log("Wait."); }
            } else {
                move_player(sx, sy);
            }
            return;
        }
        // Click on STATAREA PC rows
        if (mx >= kStatX && mx <= kStatX + 270 && my >= kStatY + 17 && my < kStatY + 95) {
            const int row = (my - (kStatY + 17)) / 13;
            if (row >= 0 && row < 6) {
                selected_pc_ = row;
                inv_scroll_ = 0;
            }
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
            if (combat_mode_) { combat_pcs_[static_cast<size_t>(selected_pc_)].ap = 0; next_combat_pc(); }
            else { advance_turn(); log("Wait."); }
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

SDL_Color Engine::minimap_color(uint8_t t) const {
    const uint8_t b = tables_.terrain_blocked[t];
    if (t >= 50 && t <= 62) return {40, 80, 170, 255};
    if (t == 71 || t == 75 || t == 76) return {200, 75, 30, 255};
    if (b == 5) return {90, 80, 75, 255};
    if (b == 1) return {150, 90, 140, 255};
    if (b == 4) return {40, 100, 45, 255};
    if (b == 3) return {60, 95, 165, 255};
    if (t <= 1) return {70, 65, 60, 255};
    if (t <= 4) return {70, 135, 55, 255};
    return {150, 135, 100, 255};
}

void Engine::render_title() {
    SDL_SetRenderDrawColor(renderer_, 10, 10, 16, 255);
    SDL_RenderClear(renderer_);
    if (auto* st = assets_.start_screen()) {
        SDL_Rect dst{0, 0, kLogicalW, kLogicalH};
        SDL_RenderCopy(renderer_, st, nullptr, &dst);
    }
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 210);
    SDL_Rect banner{36, 386, 568, 80};
    SDL_RenderFillRect(renderer_, &banner);
    SDL_SetRenderDrawColor(renderer_, 205, 180, 115, 255);
    SDL_RenderDrawRect(renderer_, &banner);

    SDL_Rect bclip{40, 388, 560, 76};
    SDL_RenderSetClipRect(renderer_, &bclip);
    assets_.draw_text(renderer_, assets_.font_ui(),
                      "Exile III C++ (Milestone 12) — N: New Party | L: Load | Esc: Quit",
                      48, 394, {245, 225, 165, 255});

    std::ostringstream slots;
    slots << "Quick Load: ";
    for (size_t i = 0; i < saves_.size() && i < 4; ++i) {
        if (i > 0) slots << " | ";
        slots << "[" << (i + 1) << "] " << saves_[i].filename;
    }
    assets_.draw_text(renderer_, assets_.font_tiny(), slots.str(), 48, 420, {220, 220, 225, 255});

    SDL_Rect bnew{48, 442, 120, 20};
    SDL_SetRenderDrawColor(renderer_, 85, 65, 35, 255);
    SDL_RenderFillRect(renderer_, &bnew);
    SDL_SetRenderDrawColor(renderer_, 215, 190, 125, 255);
    SDL_RenderDrawRect(renderer_, &bnew);
    assets_.draw_text(renderer_, assets_.font_tiny(), "New Party (N)", 66, 445, {245, 235, 200, 255});

    SDL_Rect bload{178, 442, 120, 20};
    SDL_SetRenderDrawColor(renderer_, 85, 65, 35, 255);
    SDL_RenderFillRect(renderer_, &bload);
    SDL_SetRenderDrawColor(renderer_, 215, 190, 125, 255);
    SDL_RenderDrawRect(renderer_, &bload);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Load Save (L)", 196, 445, {245, 235, 200, 255});

    assets_.draw_text(renderer_, assets_.font_tiny(),
                      "SDF quests, Ask dialogue, Special Items & Jobs.",
                      308, 446, {175, 180, 190, 255});
    SDL_RenderSetClipRect(renderer_, nullptr);
    if (save_menu_.active) render_save_menu_panel();
}

void Engine::render_party_create() {
    SDL_SetRenderDrawColor(renderer_, 28, 24, 20, 255);
    SDL_RenderClear(renderer_);
    SDL_Rect box{24, 20, 592, 440};
    SDL_SetRenderDrawColor(renderer_, 236, 226, 196, 255);
    SDL_RenderFillRect(renderer_, &box);
    SDL_SetRenderDrawColor(renderer_, 95, 70, 35, 255);
    SDL_RenderDrawRect(renderer_, &box);

    const SDL_Color ink{25, 20, 15, 255};
    static constexpr const char* kRaces[3] = {"Human", "Nephilim", "Slithzerikai"};
    static constexpr const char* kPresets[5] = {"Fighter", "Archer", "Rogue", "Mage", "Priest"};

    assets_.draw_text(renderer_, assets_.font_ui(), "Create Your Party — Exile III: Ruined World", 42, 34, {120, 35, 20, 255});
    assets_.draw_text(renderer_, assets_.font_tiny(),
                      "Click a hero (or Tab) to edit. Type to rename, click Race/Class/Portrait, then Start Adventure.",
                      42, 58, {75, 60, 40, 255});

    for (int i = 0; i < 6; ++i) {
        const auto& pc = create_.pcs[static_cast<size_t>(i)];
        SDL_Rect r{40, 82 + i * 50, 270, 44};
        create_.row_rects[static_cast<size_t>(i)] = r;
        SDL_SetRenderDrawColor(renderer_, i == create_.selected ? 210 : 224, i == create_.selected ? 222 : 214, i == create_.selected ? 245 : 184, 255);
        SDL_RenderFillRect(renderer_, &r);
        SDL_SetRenderDrawColor(renderer_, i == create_.selected ? 40 : 120, i == create_.selected ? 60 : 95, i == create_.selected ? 140 : 60, 255);
        SDL_RenderDrawRect(renderer_, &r);
        assets_.draw_pc(renderer_, pc.graphic, r.x + 6, r.y + 4, false);
        assets_.draw_text(renderer_, assets_.font_small(),
                          std::to_string(i + 1) + ". " + pc.name + (i == create_.selected ? "_" : ""),
                          r.x + 42, r.y + 6, ink);
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          std::string(kRaces[pc.race]) + "  |  " + kPresets[pc.preset],
                          r.x + 42, r.y + 24, {70, 55, 35, 255});
    }

    const auto& sel = create_.pcs[static_cast<size_t>(create_.selected)];
    SDL_Rect pane{330, 82, 266, 294};
    SDL_SetRenderDrawColor(renderer_, 226, 216, 186, 255);
    SDL_RenderFillRect(renderer_, &pane);
    SDL_SetRenderDrawColor(renderer_, 105, 85, 50, 255);
    SDL_RenderDrawRect(renderer_, &pane);

    assets_.draw_text(renderer_, assets_.font_ui(), "Hero #" + std::to_string(create_.selected + 1) + ": " + sel.name, 344, 94, {25, 35, 110, 255});
    assets_.draw_pc(renderer_, sel.graphic, 448, 126, false);

    auto draw_btn = [&](SDL_Rect r, const std::string& label) {
        SDL_SetRenderDrawColor(renderer_, 196, 178, 134, 255);
        SDL_RenderFillRect(renderer_, &r);
        SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
        SDL_RenderDrawRect(renderer_, &r);
        assets_.draw_text(renderer_, assets_.font_small(), label, r.x + 10, r.y + 5, ink);
    };

    create_.prev_pic_rect = {388, 132, 42, 26};
    create_.next_pic_rect = {494, 132, 42, 26};
    draw_btn(create_.prev_pic_rect, "<");
    draw_btn(create_.next_pic_rect, ">");

    create_.race_rect = {348, 182, 230, 28};
    draw_btn(create_.race_rect, std::string("Race: ") + kRaces[sel.race]);

    create_.preset_rect = {348, 220, 230, 28};
    draw_btn(create_.preset_rect, std::string("Class: ") + kPresets[sel.preset]);

    assets_.draw_wrapped_text(renderer_, assets_.font_tiny(),
                              "Type on keyboard to edit name (Backspace to delete).\n"
                              "Use [ ] or < > for portrait.\n"
                              "Starts with 350 gold, 120 food, starting gear, spells & 5 skill pts each.",
                              348, 262, 230, {65, 55, 40, 255});

    create_.start_rect = {366, 402, 230, 34};
    SDL_SetRenderDrawColor(renderer_, 55, 115, 55, 255);
    SDL_RenderFillRect(renderer_, &create_.start_rect);
    SDL_SetRenderDrawColor(renderer_, 20, 60, 20, 255);
    SDL_RenderDrawRect(renderer_, &create_.start_rect);
    assets_.draw_text(renderer_, assets_.font_ui(), "Start Adventure (Enter)", 382, 410, {245, 245, 230, 255});

    create_.back_rect = {40, 402, 120, 34};
    draw_btn(create_.back_rect, "Back (Esc)");
}

void Engine::render_save_menu_panel() {
    SDL_Rect box{110, 60, 420, 360};
    SDL_SetRenderDrawColor(renderer_, 236, 226, 196, 255);
    SDL_RenderFillRect(renderer_, &box);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &box);

    const SDL_Color ink{25, 20, 15, 255};
    assets_.draw_text(renderer_, assets_.font_ui(),
                      save_menu_.saving ? "Save Game (Choose Slot 1-5)" : "Load Saved Game (Choose 1-8)",
                      128, 72, {115, 35, 20, 255});

    save_menu_.hit_rects.clear();
    int y = 104;
    if (save_menu_.saving) {
        static constexpr const char* kSaveSlots[5] = {
            "exile3_slot1.sav", "exile3_slot2.sav", "exile3_slot3.sav", "exile3_slot4.sav", "exile3_save.sav"
        };
        for (int i = 0; i < 5; ++i) {
            SDL_Rect r{126, y, 388, 44};
            SDL_SetRenderDrawColor(renderer_, 222, 212, 180, 255);
            SDL_RenderFillRect(renderer_, &r);
            SDL_SetRenderDrawColor(renderer_, 105, 85, 50, 255);
            SDL_RenderDrawRect(renderer_, &r);
            std::string desc = "(Empty Slot)";
            for (const auto& sg : saves_) {
                if (sg.filename == kSaveSlots[i]) {
                    desc = "Day " + std::to_string(sg.day()) + " | Gold " + std::to_string(sg.gold) + " | " +
                           (sg.in_town ? town_name(sg.town_num) : "Outdoors");
                    break;
                }
            }
            assets_.draw_text(renderer_, assets_.font_small(), std::to_string(i + 1) + ". " + kSaveSlots[i], 136, y + 6, {25, 35, 110, 255});
            assets_.draw_text(renderer_, assets_.font_tiny(), desc, 136, y + 24, {70, 55, 35, 255});
            save_menu_.hit_rects.push_back(r);
            y += 50;
        }
    } else {
        for (size_t i = 0; i < saves_.size() && i < 8; ++i) {
            const auto& sg = saves_[i];
            SDL_Rect r{126, y, 388, 30};
            SDL_SetRenderDrawColor(renderer_, 222, 212, 180, 255);
            SDL_RenderFillRect(renderer_, &r);
            SDL_SetRenderDrawColor(renderer_, 105, 85, 50, 255);
            SDL_RenderDrawRect(renderer_, &r);
            const std::string loc = sg.in_town ? town_name(sg.town_num) : "Outdoors";
            assets_.draw_text(renderer_, assets_.font_tiny(),
                              std::to_string(i + 1) + ". " + sg.filename + " — Day " + std::to_string(sg.day()) +
                                  " | " + loc + " | " + std::to_string(sg.gold) + "g",
                              134, y + 8, ink);
            save_menu_.hit_rects.push_back(r);
            y += 34;
        }
    }

    SDL_Rect done{430, 384, 80, 24};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &done);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &done);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Close (Esc)", 438, 389, ink);
}

void Engine::render_spell_shop_panel() {
    SDL_Rect box{12, 36, 286, 348};
    SDL_SetRenderDrawColor(renderer_, 235, 226, 198, 255);
    SDL_RenderFillRect(renderer_, &box);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 35, 255);
    SDL_RenderDrawRect(renderer_, &box);

    const SDL_Color ink{25, 20, 15, 255};
    const auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    assets_.draw_text(renderer_, assets_.font_ui(), spell_shop_.title, 22, 46, {110, 35, 20, 255});
    assets_.draw_text(renderer_, assets_.font_tiny(),
                      "Student: " + pc.name + "  |  Gold: " + std::to_string(party_gold_),
                      22, 68, {70, 55, 35, 255});

    spell_shop_.hit_rects.clear();
    const int kPerPage = 7;
    const int max_scroll = std::max(0, static_cast<int>(spell_shop_.offers.size()) - kPerPage);
    if (spell_shop_.scroll > max_scroll) spell_shop_.scroll = max_scroll;
    int y = 92;
    for (int row = 0; row < kPerPage; ++row) {
        const size_t idx = static_cast<size_t>(spell_shop_.scroll + row);
        if (idx >= spell_shop_.offers.size()) break;
        const auto& sp = spell_shop_.offers[idx];
        const int price = spell_shop_.prices[idx];
        SDL_Rect r{22, y, 264, 30};
        SDL_SetRenderDrawColor(renderer_, 220, 210, 178, 255);
        SDL_RenderFillRect(renderer_, &r);
        SDL_SetRenderDrawColor(renderer_, 105, 85, 50, 255);
        SDL_RenderDrawRect(renderer_, &r);
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          std::to_string(row + 1) + ". " + sp.name + " (" + std::to_string(price) + "g)",
                          28, y + 3, {25, 35, 110, 255});
        assets_.draw_text(renderer_, assets_.font_tiny(), sp.short_desc, 165, y + 15, {65, 55, 45, 255});
        spell_shop_.hit_rects.push_back(r);
        y += 34;
    }

    auto draw_scroll_btns = [&]() {
        SDL_Rect up{140, 352, 28, 22}, dn{172, 352, 28, 22};
        SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
        SDL_RenderFillRect(renderer_, &up);
        SDL_RenderFillRect(renderer_, &dn);
        SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
        SDL_RenderDrawRect(renderer_, &up);
        SDL_RenderDrawRect(renderer_, &dn);
        // Up triangle
        SDL_SetRenderDrawColor(renderer_, 30, 25, 20, 255);
        for (int i = 0; i < 6; ++i) {
            SDL_RenderDrawLine(renderer_, 154 - i, 359 + i, 154 + i, 359 + i);
            SDL_RenderDrawLine(renderer_, 186 - i, 366 - i, 186 + i, 366 - i);
        }
    };
    draw_scroll_btns();

    SDL_Rect done{210, 352, 78, 22};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &done);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &done);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Done (Esc)", 220, 356, ink);
}

void Engine::render_popup_panel() {
    SDL_Rect box{24, 90, 262, 220};
    SDL_SetRenderDrawColor(renderer_, 240, 230, 200, 255);
    SDL_RenderFillRect(renderer_, &box);
    SDL_SetRenderDrawColor(renderer_, 85, 65, 35, 255);
    SDL_RenderDrawRect(renderer_, &box);
    SDL_Rect inner{27, 93, 256, 214};
    SDL_RenderDrawRect(renderer_, &inner);

    assets_.draw_text(renderer_, assets_.font_ui(), popup_.title, 38, 104, {120, 35, 20, 255});
    SDL_Rect clip{34, 130, 242, 136};
    SDL_RenderSetClipRect(renderer_, &clip);
    assets_.draw_wrapped_text(renderer_, assets_.font_small(), popup_.body, 36, 132, 238, {25, 20, 15, 255});
    SDL_RenderSetClipRect(renderer_, nullptr);

    if (popup_.on_choice) {
        SDL_Rect yb{52, 276, 92, 22};
        SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
        SDL_RenderFillRect(renderer_, &yb);
        SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
        SDL_RenderDrawRect(renderer_, &yb);
        assets_.draw_text(renderer_, assets_.font_tiny(), popup_.yes_label.empty() ? "Yes (Y)" : popup_.yes_label, 64, 280, {25, 20, 15, 255});

        SDL_Rect nb{166, 276, 92, 22};
        SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
        SDL_RenderFillRect(renderer_, &nb);
        SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
        SDL_RenderDrawRect(renderer_, &nb);
        assets_.draw_text(renderer_, assets_.font_tiny(), popup_.no_label.empty() ? "No (N)" : popup_.no_label, 178, 280, {25, 20, 15, 255});
    } else {
        SDL_Rect ok{116, 276, 78, 22};
        SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
        SDL_RenderFillRect(renderer_, &ok);
        SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
        SDL_RenderDrawRect(renderer_, &ok);
        assets_.draw_text(renderer_, assets_.font_tiny(), "OK (Esc)", 132, 280, {25, 20, 15, 255});
    }
}

void Engine::render_container_panel() {
    SDL_Rect box{12, 36, 286, 348};
    SDL_SetRenderDrawColor(renderer_, 235, 226, 198, 255);
    SDL_RenderFillRect(renderer_, &box);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 35, 255);
    SDL_RenderDrawRect(renderer_, &box);

    const SDL_Color ink{25, 20, 15, 255};
    const SDL_Color red{145, 25, 20, 255};
    assets_.draw_text(renderer_, assets_.font_ui(), container_.title, 24, 46, {110, 35, 20, 255});
    assets_.draw_text(renderer_, assets_.font_tiny(), "Click or press 1-9 to take (A = Take All)", 24, 68, ink);

    container_.hit_rects.clear();
    int y = 92;
    for (size_t i = 0; i < container_.item_indices.size() && i < 9; ++i) {
        const size_t idx = container_.item_indices[i];
        if (idx >= town_items_.size()) continue;
        const auto& it = town_items_[idx];
        SDL_Rect r{22, y, 264, 24};
        SDL_SetRenderDrawColor(renderer_, 222, 210, 178, 255);
        SDL_RenderFillRect(renderer_, &r);
        SDL_SetRenderDrawColor(renderer_, 120, 95, 60, 255);
        SDL_RenderDrawRect(renderer_, &r);
        assets_.draw_tiny_obj(renderer_, it.graphic_num, 26, y + 3);
        const std::string nm = it.full_name.empty() ? it.short_name : it.full_name;
        const std::string label = std::to_string(i + 1) + ". " + nm + (it.property ? " [NY]" : "");
        assets_.draw_text(renderer_, assets_.font_small(), label, 48, y + 5, it.property ? red : ink);
        container_.hit_rects.push_back(r);
        y += 28;
    }

    SDL_Rect tall{22, 352, 100, 24};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &tall);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &tall);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Take All (A)", 34, 357, ink);

    SDL_Rect done{210, 352, 80, 24};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &done);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &done);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Done (Esc)", 220, 357, ink);
}

void Engine::render_spellbook_panel() {
    SDL_Rect box{12, 36, 286, 348};
    SDL_SetRenderDrawColor(renderer_, 235, 226, 198, 255);
    SDL_RenderFillRect(renderer_, &box);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 35, 255);
    SDL_RenderDrawRect(renderer_, &box);

    const SDL_Color ink{25, 20, 15, 255};
    const auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];

    // Tabs
    SDL_Rect mtab{22, 46, 108, 22};
    SDL_Rect ptab{136, 46, 108, 22};
    SDL_SetRenderDrawColor(renderer_, spells_.priest_tab ? 195 : 225, spells_.priest_tab ? 185 : 210, 160, 255);
    SDL_RenderFillRect(renderer_, &mtab);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 35, 255);
    SDL_RenderDrawRect(renderer_, &mtab);
    assets_.draw_text(renderer_, assets_.font_tiny(),
                      "Mage (Lv " + std::to_string(pc.skills[9]) + ")", 32, 50, ink);

    SDL_SetRenderDrawColor(renderer_, spells_.priest_tab ? 225 : 195, spells_.priest_tab ? 210 : 185, 160, 255);
    SDL_RenderFillRect(renderer_, &ptab);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 35, 255);
    SDL_RenderDrawRect(renderer_, &ptab);
    assets_.draw_text(renderer_, assets_.font_tiny(),
                      "Priest (Lv " + std::to_string(pc.skills[10]) + ")", 146, 50, ink);

    assets_.draw_text(renderer_, assets_.font_tiny(),
                      pc.name + "  SP: " + std::to_string(pc.cur_sp) + "/" + std::to_string(pc.max_sp) +
                          "  (Tab: switch)",
                      24, 74, {70, 55, 35, 255});

    const auto& catalog = spells_.priest_tab ? spells_.priest_spells : spells_.mage_spells;
    spells_.shown_spells.clear();
    for (const auto& sp : catalog) {
        const bool learned = (sp.id >= 0 && sp.id < 62)
            ? (spells_.priest_tab ? (pc.priest_spells[static_cast<size_t>(sp.id)] != 0)
                                  : (pc.mage_spells[static_cast<size_t>(sp.id)] != 0))
            : true;
        if (learned || noclip_) spells_.shown_spells.push_back(sp);
    }
    if (spells_.shown_spells.empty()) {
        for (size_t i = 0; i < catalog.size() && i < 6; ++i) spells_.shown_spells.push_back(catalog[i]);
    }
    const int kPerPage = 7;
    const int max_scroll = std::max(0, static_cast<int>(spells_.shown_spells.size()) - kPerPage);
    if (spells_.scroll > max_scroll) spells_.scroll = max_scroll;
    for (auto& sp : spells_.shown_spells) sp.hit_rect = {0, 0, 0, 0};

    int y = 96;
    for (int row = 0; row < kPerPage; ++row) {
        const size_t idx = static_cast<size_t>(spells_.scroll + row);
        if (idx >= spells_.shown_spells.size()) break;
        auto& sp = spells_.shown_spells[idx];
        sp.hit_rect = {22, y, 266, 30};
        const bool can_cast = (pc.cur_sp >= sp.sp_cost);
        SDL_SetRenderDrawColor(renderer_, can_cast ? 218 : 200, can_cast ? 205 : 195, can_cast ? 170 : 180, 255);
        SDL_RenderFillRect(renderer_, &sp.hit_rect);
        SDL_SetRenderDrawColor(renderer_, 105, 85, 50, 255);
        SDL_RenderDrawRect(renderer_, &sp.hit_rect);

        const char* tag = (sp.target_mode == TargetMode::AoE3) ? " [3x3]"
                        : (sp.target_mode != TargetMode::None ? " [TGT]" : "");
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          std::to_string(row + 1) + ". " + sp.name + " [" + std::to_string(sp.sp_cost) + "SP]" + tag,
                          28, y + 2, can_cast ? SDL_Color{25, 35, 110, 255} : SDL_Color{110, 105, 100, 255});
        assets_.draw_text(renderer_, assets_.font_tiny(), sp.short_desc, 168, y + 15, {65, 55, 45, 255});
        y += 34;
    }
    assets_.draw_text(renderer_, assets_.font_tiny(),
                      std::to_string(spells_.shown_spells.size()) + " known (" +
                          std::to_string(spells_.scroll + 1) + "-" +
                          std::to_string(std::min<int>(static_cast<int>(spells_.shown_spells.size()), spells_.scroll + kPerPage)) + ")",
                      22, 356, {70, 55, 35, 255});

    SDL_Rect sup{140, 352, 28, 22}, sdn{172, 352, 28, 22};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &sup);
    SDL_RenderFillRect(renderer_, &sdn);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &sup);
    SDL_RenderDrawRect(renderer_, &sdn);
    SDL_SetRenderDrawColor(renderer_, 30, 25, 20, 255);
    for (int i = 0; i < 6; ++i) {
        SDL_RenderDrawLine(renderer_, 154 - i, 359 + i, 154 + i, 359 + i);
        SDL_RenderDrawLine(renderer_, 186 - i, 366 - i, 186 + i, 366 - i);
    }

    SDL_Rect done{210, 352, 78, 22};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &done);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &done);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Done (Esc)", 220, 356, ink);
}

void Engine::render_talk_panel() {
    SDL_Rect box{12, 36, 286, 348};
    SDL_SetRenderDrawColor(renderer_, 238, 228, 198, 255);
    SDL_RenderFillRect(renderer_, &box);
    SDL_SetRenderDrawColor(renderer_, 85, 65, 35, 255);
    SDL_RenderDrawRect(renderer_, &box);
    SDL_Rect inner{15, 39, 280, 342};
    SDL_RenderDrawRect(renderer_, &inner);

    SDL_Rect pframe{22, 46, 52, 52};
    SDL_SetRenderDrawColor(renderer_, 40, 32, 24, 255);
    SDL_RenderFillRect(renderer_, &pframe);
    if (talk_.facial_pic > 0 && talk_.facial_pic <= 59) {
        assets_.draw_talk_portrait(renderer_, static_cast<int>(talk_.facial_pic - 1), 24, 48, 48);
    } else {
        assets_.draw_monster_tile(renderer_, tables_.monster_pic(talk_.species), 34, 54, false);
    }
    SDL_SetRenderDrawColor(renderer_, 90, 70, 40, 255);
    SDL_RenderDrawRect(renderer_, &pframe);

    const SDL_Color ink{25, 20, 15, 255};
    assets_.draw_text(renderer_, assets_.font_ui(), talk_.title, 82, 50, {120, 35, 20, 255});
    assets_.draw_text(renderer_, assets_.font_tiny(), monster_name(talk_.species), 82, 70, {80, 70, 55, 255});

    SDL_Rect bclip{22, 104, 266, 176};
    SDL_RenderSetClipRect(renderer_, &bclip);
    assets_.draw_wrapped_text(renderer_, assets_.font_tiny(), talk_.body, 24, 106, 260, ink);
    SDL_RenderSetClipRect(renderer_, nullptr);

    int cx = 22, cy = 286;
    for (size_t i = 0; i < talk_.topics.size(); ++i) {
        auto& tp = talk_.topics[i];
        std::string chip = (i < 9 ? std::to_string(i + 1) + ":" : "") + tp.keyword;
        const int cw = std::max(44, static_cast<int>(chip.size()) * 7 + 10);
        if (cx + cw > 290) { cx = 22; cy += 21; }
        if (cy + 18 > 348) break;
        tp.hit_rect = {cx, cy, cw, 18};
        SDL_SetRenderDrawColor(renderer_, 210, 195, 155, 255);
        SDL_RenderFillRect(renderer_, &tp.hit_rect);
        SDL_SetRenderDrawColor(renderer_, 105, 85, 50, 255);
        SDL_RenderDrawRect(renderer_, &tp.hit_rect);
        assets_.draw_text(renderer_, assets_.font_tiny(), chip, cx + 4, cy + 2, ink);
        cx += cw + 5;
    }

    talk_.ask_rect = {22, 352, 180, 22};
    SDL_SetRenderDrawColor(renderer_, talk_.ask_mode ? 250 : 210, talk_.ask_mode ? 245 : 196, talk_.ask_mode ? 220 : 158, 255);
    SDL_RenderFillRect(renderer_, &talk_.ask_rect);
    SDL_SetRenderDrawColor(renderer_, talk_.ask_mode ? 40 : 80, talk_.ask_mode ? 60 : 60, talk_.ask_mode ? 150 : 30, 255);
    SDL_RenderDrawRect(renderer_, &talk_.ask_rect);
    assets_.draw_text(renderer_, assets_.font_tiny(),
                      talk_.ask_mode ? ("Ask: " + talk_.ask_input + "_")
                                     : ("Ask About (A) [" + std::to_string(talk_.all_topics.size()) + "]"),
                      28, 356, ink);

    SDL_Rect done{210, 352, 78, 22};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &done);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &done);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Done (Esc)", 220, 356, ink);
}

void Engine::render_shop_panel() {
    SDL_Rect box{12, 36, 286, 348};
    SDL_SetRenderDrawColor(renderer_, 236, 226, 196, 255);
    SDL_RenderFillRect(renderer_, &box);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 35, 255);
    SDL_RenderDrawRect(renderer_, &box);

    const SDL_Color ink{25, 20, 15, 255};
    assets_.draw_text(renderer_, assets_.font_ui(),
                      shop_.title + (shop_.selling ? " (Sell)" : ""), 22, 46, {120, 35, 20, 255});
    assets_.draw_text(renderer_, assets_.font_tiny(),
                      "Gold: " + std::to_string(party_gold_) + "   |   " +
                          party_pcs_[static_cast<size_t>(selected_pc_)].name + "   (1-7 / Click)",
                      22, 68, {70, 55, 35, 255});

    const auto& list = shop_.selling ? party_pcs_[static_cast<size_t>(selected_pc_)].items : shop_.stock;
    const int max_rows = 7;
    const int max_scroll = std::max(0, static_cast<int>(list.size()) - max_rows);
    if (shop_.scroll > max_scroll) shop_.scroll = max_scroll;
    shop_.hit_rects.clear();

    int y = 88;
    for (int r = 0; r < max_rows; ++r) {
        const size_t idx = static_cast<size_t>(shop_.scroll + r);
        if (idx >= list.size()) break;
        const auto& it = list[idx];
        SDL_Rect row{20, y, 270, 32};
        shop_.hit_rects.push_back(row);
        const uint32_t price = shop_.selling ? std::max<uint32_t>(1, it.value / 2) : it.value;
        const bool afford = shop_.selling ? !it.equipped : (party_gold_ >= price);
        SDL_SetRenderDrawColor(renderer_, afford ? 220 : 200, afford ? 208 : 194, afford ? 172 : 180, 255);
        SDL_RenderFillRect(renderer_, &row);
        SDL_SetRenderDrawColor(renderer_, 105, 85, 50, 255);
        SDL_RenderDrawRect(renderer_, &row);

        assets_.draw_tiny_obj(renderer_, it.graphic_num, 24, y + 7);
        const std::string nm = it.full_name.empty() ? it.short_name : it.full_name;
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          std::to_string(r + 1) + ". " + nm + (it.equipped ? " [E]" : ""),
                          46, y + 3, afford ? ink : SDL_Color{110, 105, 100, 255});
        std::string info = "Lvl " + std::to_string(it.item_level);
        if (it.bonus != 0) info += (it.bonus > 0 ? " +" : " ") + std::to_string(it.bonus);
        assets_.draw_text(renderer_, assets_.font_tiny(), info, 46, y + 17, {80, 70, 55, 255});
        assets_.draw_text(renderer_, assets_.font_tiny(), std::to_string(price) + "g",
                          244, y + 10, {130, 60, 15, 255});
        y += 36;
    }

    if (list.empty()) {
        assets_.draw_text(renderer_, assets_.font_small(),
                          shop_.selling ? "Nothing to sell." : "Out of stock.", 28, 120, ink);
    }

    if (!list.empty()) {
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          "Showing " + std::to_string(shop_.scroll + 1) + "-" +
                              std::to_string(std::min<int>(static_cast<int>(list.size()), shop_.scroll + max_rows)) +
                              "/" + std::to_string(list.size()),
                          22, 356, {70, 55, 35, 255});
    }
    SDL_Rect shup{140, 352, 28, 22}, shdn{172, 352, 28, 22};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &shup);
    SDL_RenderFillRect(renderer_, &shdn);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &shup);
    SDL_RenderDrawRect(renderer_, &shdn);
    SDL_SetRenderDrawColor(renderer_, 30, 25, 20, 255);
    for (int i = 0; i < 6; ++i) {
        SDL_RenderDrawLine(renderer_, 154 - i, 359 + i, 154 + i, 359 + i);
        SDL_RenderDrawLine(renderer_, 186 - i, 366 - i, 186 + i, 366 - i);
    }

    SDL_Rect done{210, 352, 78, 22};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &done);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &done);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Done (Esc)", 220, 356, ink);
}

void Engine::render_charsheet_panel() {
    SDL_Rect box{12, 36, 286, 348};
    SDL_SetRenderDrawColor(renderer_, 236, 226, 196, 255);
    SDL_RenderFillRect(renderer_, &box);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 35, 255);
    SDL_RenderDrawRect(renderer_, &box);

    const auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    const SDL_Color ink{25, 20, 15, 255};
    const char* race_str = (pc.race == 1) ? "Nephilim" : (pc.race == 2 ? "Slithzerikai" : "Human");

    assets_.draw_pc(renderer_, pc.which_graphic, 24, 46, false);
    assets_.draw_text(renderer_, assets_.font_ui(), pc.name, 60, 44, {120, 35, 20, 255});
    assets_.draw_text(renderer_, assets_.font_tiny(),
                      std::string("Lv") + std::to_string(pc.level) + " " + race_str +
                          "  XP:" + std::to_string(pc.experience) +
                          "  SPts:" + std::to_string(pc.skill_pts),
                      60, 64, {40, 35, 110, 255});
    assets_.draw_text(renderer_, assets_.font_tiny(),
                      "HP " + std::to_string(pc.cur_health) + "/" + std::to_string(pc.max_health) +
                          "  SP " + std::to_string(pc.cur_sp) + "/" + std::to_string(pc.max_sp) +
                          "  Atk:" + std::to_string(pc_weapon_damage(pc)) +
                          " Def:" + std::to_string(pc_armor_defense(pc)),
                      22, 86, ink);

    static constexpr const char* kSkillNames[19] = {
        "Strength", "Dexterity", "Intelligence", "Edged Weap", "Bashing",
        "Pole Weap", "Thrown", "Archery", "Defense", "Mage Spells",
        "Priest Spells", "Mage Lore", "Alchemy", "Item Lore", "Disarm Trap",
        "Lockpicking", "Assassin", "Poison", "Luck"
    };

    for (size_t s = 0; s < 19; ++s) {
        const int col = (s < 10) ? 0 : 1;
        const int row = static_cast<int>(s < 10 ? s : s - 10);
        const int x = 22 + col * 136;
        const int y = 108 + row * 22;
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          std::string(kSkillNames[s]) + ": " + std::to_string(pc.skills[s]),
                          x, y + 2, ink);
        SDL_Rect plus{x + 108, y, 18, 17};
        charsheet_.plus_rects[s] = plus;
        if (pc.skill_pts > 0) {
            SDL_SetRenderDrawColor(renderer_, 195, 185, 140, 255);
            SDL_RenderFillRect(renderer_, &plus);
            SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
            SDL_RenderDrawRect(renderer_, &plus);
            assets_.draw_text(renderer_, assets_.font_tiny(), "+", x + 114, y + 1, {20, 75, 20, 255});
        }
    }

    assets_.draw_text(renderer_, assets_.font_tiny(), "1-6: switch PC", 22, 356, {80, 70, 55, 255});
    SDL_Rect done{210, 352, 78, 22};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &done);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &done);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Done (Esc)", 220, 356, ink);
}

void Engine::render_alchemy_panel() {
    SDL_Rect box{12, 36, 286, 348};
    SDL_SetRenderDrawColor(renderer_, 235, 226, 198, 255);
    SDL_RenderFillRect(renderer_, &box);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 35, 255);
    SDL_RenderDrawRect(renderer_, &box);

    const SDL_Color ink{25, 20, 15, 255};
    const auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    assets_.draw_text(renderer_, assets_.font_ui(), "Alchemy — " + pc.name, 24, 46, {95, 35, 115, 255});
    assets_.draw_text(renderer_, assets_.font_tiny(),
                      "Alchemy Skill: " + std::to_string(pc.skills[12]) + "  |  Gold: " + std::to_string(party_gold_),
                      24, 68, {70, 55, 35, 255});

    alchemy_.hit_rects.clear();
    int y = 90;
    for (size_t i = 0; i < alchemy_.recipes.size(); ++i) {
        const auto& r = alchemy_.recipes[i];
        SDL_Rect hr{22, y, 264, 28};
        const bool ok = (pc.skills[12] >= r.min_skill || noclip_);
        SDL_SetRenderDrawColor(renderer_, ok ? 218 : 200, ok ? 205 : 195, ok ? 170 : 180, 255);
        SDL_RenderFillRect(renderer_, &hr);
        SDL_SetRenderDrawColor(renderer_, 105, 85, 50, 255);
        SDL_RenderDrawRect(renderer_, &hr);
        assets_.draw_tiny_obj(renderer_, r.graphic_num, 26, y + 5);
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          std::to_string(i + 1) + ". " + r.name + " (Sk " + std::to_string(r.min_skill) + ", " +
                              std::to_string(r.gold_cost) + "g)",
                          48, y + 7, ok ? ink : SDL_Color{120, 115, 110, 255});
        alchemy_.hit_rects.push_back(hr);
        y += 31;
    }

    SDL_Rect done{210, 352, 78, 22};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &done);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &done);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Done (Esc)", 220, 356, ink);
}

void Engine::render_item_info_panel() {
    const auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    if (item_info_.item_idx >= pc.items.size()) { item_info_.active = false; return; }
    const auto& it = pc.items[item_info_.item_idx];

    SDL_Rect box{12, 36, 286, 348};
    SDL_SetRenderDrawColor(renderer_, 235, 226, 198, 255);
    SDL_RenderFillRect(renderer_, &box);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 35, 255);
    SDL_RenderDrawRect(renderer_, &box);

    const SDL_Color ink{25, 20, 15, 255};
    assets_.draw_tiny_obj(renderer_, it.graphic_num, 24, 48);
    assets_.draw_text(renderer_, assets_.font_ui(), it.display_name(), 48, 48, {110, 35, 20, 255});

    std::ostringstream oss;
    oss << "Owner: " << pc.name << (it.equipped ? " [Equipped]" : "") << "\n"
        << "Status: " << (it.identified ? "Identified" : "Unidentified") << "\n"
        << "Power/Lv: " << static_cast<int>(it.item_level)
        << "  |  Bonus: " << static_cast<int>(it.bonus)
        << "  |  Prot: " << static_cast<int>(it.protection) << "\n"
        << "Charges: " << static_cast<int>(it.charges)
        << "  |  Value: " << it.value << " gold";
    assets_.draw_wrapped_text(renderer_, assets_.font_small(), oss.str(), 24, 78, 260, ink);

    item_info_.use_rect = {24, 168, 82, 24};
    SDL_SetRenderDrawColor(renderer_, 195, 178, 132, 255);
    SDL_RenderFillRect(renderer_, &item_info_.use_rect);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &item_info_.use_rect);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Use/Eq (U)", 32, 173, ink);

    item_info_.drop_rect = {114, 168, 72, 24};
    SDL_SetRenderDrawColor(renderer_, 195, 178, 132, 255);
    SDL_RenderFillRect(renderer_, &item_info_.drop_rect);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &item_info_.drop_rect);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Drop (D)", 124, 173, ink);

    if (!it.identified) {
        item_info_.id_rect = {194, 168, 92, 24};
        SDL_SetRenderDrawColor(renderer_, 185, 200, 230, 255);
        SDL_RenderFillRect(renderer_, &item_info_.id_rect);
        SDL_SetRenderDrawColor(renderer_, 50, 70, 120, 255);
        SDL_RenderDrawRect(renderer_, &item_info_.id_rect);
        assets_.draw_text(renderer_, assets_.font_tiny(), "Identify (25g)", 202, 173, ink);
    } else {
        item_info_.id_rect = {0, 0, 0, 0};
    }

    assets_.draw_text(renderer_, assets_.font_tiny(), "Give to party member (keys 1-6):", 24, 206, {70, 55, 35, 255});
    int gy = 224;
    for (int i = 0; i < 6; ++i) {
        const auto& dst = party_pcs_[static_cast<size_t>(i)];
        if (i == selected_pc_ || dst.main_status != 1 || dst.name.empty()) {
            item_info_.give_rects[static_cast<size_t>(i)] = {0, 0, 0, 0};
            continue;
        }
        SDL_Rect gr{24 + (i % 2) * 132, gy + (i / 2) * 28, 124, 22};
        SDL_SetRenderDrawColor(renderer_, 215, 204, 172, 255);
        SDL_RenderFillRect(renderer_, &gr);
        SDL_SetRenderDrawColor(renderer_, 105, 85, 50, 255);
        SDL_RenderDrawRect(renderer_, &gr);
        assets_.draw_text(renderer_, assets_.font_tiny(), std::to_string(i + 1) + ". " + dst.name, gr.x + 6, gr.y + 4, ink);
        item_info_.give_rects[static_cast<size_t>(i)] = gr;
    }

    SDL_Rect done{210, 352, 78, 22};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &done);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &done);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Done (Esc)", 220, 356, ink);
}

void Engine::render_targeting_cursor() {
    if (!targeting_.active || mode_ != GameMode::Town) return;
    const int cx = active_x(), cy = active_y();
    const int r = targeting_.aoe_radius;
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    for (int dx = -r; dx <= r; ++dx) {
        for (int dy = -r; dy <= r; ++dy) {
            const int vx = (targeting_.x + dx) - cx + 4;
            const int vy = (targeting_.y + dy) - cy + 4;
            if (vx < 0 || vx >= kViewTiles || vy < 0 || vy >= kViewTiles) continue;
            SDL_Rect tr{kViewX + vx * Assets::kTileW, kViewY + vy * Assets::kTileH, Assets::kTileW, Assets::kTileH};
            SDL_SetRenderDrawColor(renderer_, 255, 200, 40, (dx == 0 && dy == 0) ? 90 : 45);
            SDL_RenderFillRect(renderer_, &tr);
            SDL_SetRenderDrawColor(renderer_, 255, 230, 60, 255);
            SDL_RenderDrawRect(renderer_, &tr);
        }
    }
}

void Engine::render_floating_text() {
    if (floats_.empty() || mode_ != GameMode::Town) return;
    const int cx = active_x(), cy = active_y();
    for (const auto& ft : floats_) {
        const double t = std::clamp(static_cast<double>(now_ms_ - ft.start_ms) / std::max<uint32_t>(1, ft.duration_ms), 0.0, 1.0);
        const int sx = kViewX + static_cast<int>((ft.x - cx + 4.0) * Assets::kTileW) + 2;
        const int sy = kViewY + static_cast<int>((ft.y - cy + 4.0) * Assets::kTileH) - static_cast<int>(t * 16.0);
        assets_.draw_text(renderer_, assets_.font_tiny(), ft.text, sx + 1, sy + 1, {0, 0, 0, 255});
        assets_.draw_text(renderer_, assets_.font_tiny(), ft.text, sx, sy, ft.color);
    }
}

void Engine::render_vfx() {
    if (vfx_.empty() || mode_ != GameMode::Town) return;
    const int cx = active_x(), cy = active_y();
    for (const auto& v : vfx_) {
        const double t = std::clamp(static_cast<double>(now_ms_ - v.start_ms) / std::max<uint32_t>(1, v.duration_ms), 0.0, 1.0);
        const double mx = v.x0 + (v.x1 - v.x0) * t;
        const double my = v.y0 + (v.y1 - v.y0) * t;
        const int sx = kViewX + static_cast<int>((mx - cx + 4.0) * Assets::kTileW) + 5;
        const int sy = kViewY + static_cast<int>((my - cy + 4.0) * Assets::kTileH) + 9;
        const int col = v.is_burst ? static_cast<int>(t * 7.9) : v.dir;
        if (v.is_burst && v.row >= 13 && v.row <= 15) {
            const int fx = kViewX + static_cast<int>((mx - cx + 4.0) * Assets::kTileW);
            const int fy = kViewY + static_cast<int>((my - cy + 4.0) * Assets::kTileH);
            assets_.draw_field(renderer_, v.row - 9, col, fx, fy);
        } else {
            assets_.draw_missile(renderer_, v.row, col, sx, sy);
        }
    }
}

void Engine::render_minimap() {
    const int dim = (mode_ == GameMode::Outdoors) ? OutdoorSector::kSize : town_dim();
    const int scale = (dim == 32) ? 6 : (dim == 48 ? 4 : 3);
    const int mw = dim * scale, mh = dim * scale;
    const int ox = kViewX + (kViewTiles * Assets::kTileW - mw) / 2;
    const int oy = kViewY + (kViewTiles * Assets::kTileH - mh) / 2;

    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 240);
    SDL_Rect bg{ox - 4, oy - 4, mw + 8, mh + 8};
    SDL_RenderFillRect(renderer_, &bg);

    const int sx = (out_x_ / OutdoorSector::kSize) * OutdoorSector::kSize;
    const int sy = (out_y_ / OutdoorSector::kSize) * OutdoorSector::kSize;
    for (int x = 0; x < dim; ++x) {
        for (int y = 0; y < dim; ++y) {
            const int wx = (mode_ == GameMode::Outdoors) ? (sx + x) : x;
            const int wy = (mode_ == GameMode::Outdoors) ? (sy + y) : y;
            if (!is_tile_explored(wx, wy)) continue;
            const uint8_t t = (mode_ == GameMode::Outdoors) ? world_.world_outdoor_tile(wx, wy)
                                                            : current_tile(x, y);
            const auto c = minimap_color(t);
            SDL_SetRenderDrawColor(renderer_, c.r, c.g, c.b, 255);
            SDL_Rect px{ox + x * scale, oy + y * scale, scale, scale};
            SDL_RenderFillRect(renderer_, &px);
        }
    }

    if (mode_ == GameMode::Outdoors) {
        if (const auto* sec = world_.sector(out_x_ / OutdoorSector::kSize, out_y_ / OutdoorSector::kSize)) {
            SDL_SetRenderDrawColor(renderer_, 255, 225, 40, 255);
            for (const auto& ex : sec->exits) {
                if (!ex.valid) continue;
                SDL_Rect m{ox + ex.x * scale, oy + ex.y * scale, scale, scale};
                SDL_RenderFillRect(renderer_, &m);
            }
        }
        for (const auto& oc : out_creatures_) {
            if (!oc.exists || oc.lead_species() == 0) continue;
            const int lx = oc.world_x - sx, ly = oc.world_y - sy;
            if (lx >= 0 && lx < OutdoorSector::kSize && ly >= 0 && ly < OutdoorSector::kSize) {
                SDL_SetRenderDrawColor(renderer_, 255, 65, 65, 255);
                SDL_Rect m{ox + lx * scale, oy + ly * scale, scale, scale};
                SDL_RenderFillRect(renderer_, &m);
            }
        }
    } else {
        for (const auto& c : active_creatures_) {
            if (!c.active || c.species == 0) continue;
            SDL_SetRenderDrawColor(renderer_, c.attitude == 1 ? 255 : 90, c.attitude == 1 ? 80 : 220,
                                   c.attitude == 1 ? 80 : 255, 255);
            SDL_Rect m{ox + c.x * scale, oy + c.y * scale, scale, scale};
            SDL_RenderFillRect(renderer_, &m);
        }
    }

    const int px = (mode_ == GameMode::Outdoors) ? (out_x_ % OutdoorSector::kSize) : town_x_;
    const int py = (mode_ == GameMode::Outdoors) ? (out_y_ % OutdoorSector::kSize) : town_y_;
    SDL_SetRenderDrawColor(renderer_, 255, 255, 40, 255);
    SDL_Rect marker{ox + px * scale - 1, oy + py * scale - 1, scale + 2, scale + 2};
    SDL_RenderFillRect(renderer_, &marker);
    SDL_SetRenderDrawColor(renderer_, 220, 200, 140, 255);
    SDL_RenderDrawRect(renderer_, &bg);
}

void Engine::render_stat_panel() {
    if (auto* sa = assets_.stat_area()) {
        SDL_Rect dst{kStatX, kStatY, 271, 398};
        SDL_RenderCopy(renderer_, sa, nullptr, &dst);
    }

    const SDL_Color black{15, 15, 20, 255};
    const SDL_Color blue{20, 45, 145, 255};
    const SDL_Color red{165, 25, 25, 255};
    const SDL_Color gray{95, 95, 105, 255};

    for (int i = 0; i < 6; ++i) {
        const auto& pc = party_pcs_[static_cast<size_t>(i)];
        const int row_y = kStatY + 18 + i * 13;
        if (i == selected_pc_) {
            SDL_SetRenderDrawColor(renderer_, 215, 225, 248, 255);
            SDL_Rect hi{kStatX + 2, row_y, 267, 13};
            SDL_RenderFillRect(renderer_, &hi);
        }
        if (pc.main_status <= 0 || pc.name.empty()) {
            assets_.draw_text(renderer_, assets_.font_tiny(), std::to_string(i + 1) + ". (empty)",
                              kStatX + 6, row_y, gray);
            continue;
        }
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          std::to_string(i + 1) + ". " + pc.name, kStatX + 6, row_y, i == selected_pc_ ? blue : black);
        if (pc.cur_health > 0) {
            int bx = kStatX + 128;
            if (pc.status[1] > 0 || bless_turns_ > 0) {
                assets_.draw_text(renderer_, assets_.font_tiny(), "B", bx, row_y, {175, 125, 0, 255});
                bx += 10;
            }
            if (pc.status[3] > 0 || haste_turns_ > 0) {
                assets_.draw_text(renderer_, assets_.font_tiny(), "H", bx, row_y, {0, 125, 165, 255});
                bx += 10;
            } else if (pc.status[3] < 0) {
                assets_.draw_text(renderer_, assets_.font_tiny(), "S", bx, row_y, {145, 20, 145, 255});
                bx += 10;
            }
            if (pc.status[2] > 0) {
                assets_.draw_text(renderer_, assets_.font_tiny(), "P", bx, row_y, {20, 130, 35, 255});
            }
        }
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          std::to_string(pc.cur_health) + "/" + std::to_string(pc.max_health),
                          kStatX + 178, row_y, (pc.cur_health * 2 < pc.max_health) ? red : black);
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          std::to_string(pc.cur_sp) + "/" + std::to_string(pc.max_sp),
                          kStatX + 224, row_y, black);
    }

    const int day = static_cast<int>(party_age_ / 3700u) + 1;
    assets_.draw_text(renderer_, assets_.font_tiny(), std::to_string(party_food_), kStatX + 38, kStatY + 102, black);
    assets_.draw_text(renderer_, assets_.font_tiny(), std::to_string(party_gold_), kStatX + 106, kStatY + 102, black);
    assets_.draw_text(renderer_, assets_.font_tiny(), std::to_string(day), kStatX + 174, kStatY + 102, black);

    const auto& sel = party_pcs_[static_cast<size_t>(selected_pc_)];
    if (sel.main_status > 0 && !sel.name.empty()) {
        const char* race_str = (sel.race == 1) ? "Nephilim" : (sel.race == 2 ? "Slith" : "Human");
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          sel.name + " Lv" + std::to_string(sel.level) + " " + race_str +
                              "  Atk:" + std::to_string(pc_weapon_damage(sel)) +
                              " Def:" + std::to_string(pc_armor_defense(sel)),
                          kStatX + 6, kStatY + 118, black);

        assets_.draw_pc(renderer_, sel.which_graphic, kStatX + 220, kStatY + 138, false);

        const int max_rows = 7;
        const int max_scroll = std::max(0, static_cast<int>(sel.items.size()) - max_rows);
        if (inv_scroll_ > max_scroll) inv_scroll_ = max_scroll;

        for (int r = 0; r < max_rows; ++r) {
            const size_t idx = static_cast<size_t>(inv_scroll_ + r);
            if (idx >= sel.items.size()) break;
            const auto& it = sel.items[idx];
            const std::string label = (it.equipped ? "* " : "  ") + it.display_name();
            assets_.draw_text(renderer_, assets_.font_tiny(), label,
                              kStatX + 6, kStatY + 136 + r * 14, it.equipped ? blue : black);
        }
    }

    SDL_Rect tclip{kStatX + 3, kStatY + 258, 250, 138};
    SDL_RenderSetClipRect(renderer_, &tclip);
    const size_t max_lines = 9;
    const size_t start = transcript_.size() > max_lines ? transcript_.size() - max_lines : 0;
    int ty = kStatY + 261;
    for (size_t i = start; i < transcript_.size(); ++i) {
        assets_.draw_text(renderer_, assets_.font_tiny(), transcript_[i], kStatX + 6, ty, black);
        ty += 14;
    }
    SDL_RenderSetClipRect(renderer_, nullptr);
}

void Engine::render_world() {
    SDL_SetRenderDrawColor(renderer_, 34, 34, 42, 255);
    SDL_RenderClear(renderer_);

    if (auto* tb = assets_.text_bar()) {
        SDL_Rect dst{kViewX - 13, 10, 279, 21};
        SDL_RenderCopy(renderer_, tb, nullptr, &dst);
    }
    std::string header;
    if (mode_ == GameMode::Outdoors) {
        const auto* s = world_.sector(out_x_ / OutdoorSector::kSize, out_y_ / OutdoorSector::kSize);
        header = s ? s->name : "Outdoors";
    } else if (encounter_.active) {
        header = encounter_.title;
    } else if (const auto* t = world_.town(town_id_)) {
        const std::string room = t->room_name_at(town_x_, town_y_);
        header = room.empty() ? town_name(town_id_) : (town_name(town_id_) + " - " + room);
    }
    SDL_Rect hclip{kViewX - 8, 10, 268, 21};
    SDL_RenderSetClipRect(renderer_, &hclip);
    assets_.draw_text(renderer_, assets_.font_small(), header, kViewX - 6, 12, {20, 20, 20, 255});
    SDL_RenderSetClipRect(renderer_, nullptr);

    if (auto* ts = assets_.ter_screen()) {
        SDL_Rect dst{kViewX - 13, kViewY - 13, 279, 351};
        SDL_RenderCopy(renderer_, ts, nullptr, &dst);
    }

    const int cx = (mode_ == GameMode::Outdoors) ? out_x_ : active_x();
    const int cy = (mode_ == GameMode::Outdoors) ? out_y_ : active_y();

    for (int vx = 0; vx < kViewTiles; ++vx) {
        for (int vy = 0; vy < kViewTiles; ++vy) {
            const int tx = cx + vx - 4;
            const int ty = cy + vy - 4;
            const int dx = kViewX + vx * Assets::kTileW;
            const int dy = kViewY + vy * Assets::kTileH;

            if (!is_tile_visible(tx, ty)) {
                SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
                SDL_Rect black_tile{dx, dy, Assets::kTileW, Assets::kTileH};
                SDL_RenderFillRect(renderer_, &black_tile);
                continue;
            }
            assets_.draw_terrain(renderer_, tables_, current_tile(tx, ty), dx, dy, anim_frame_);
        }
    }

    // Draw visible boats & horses
    auto draw_vehicles_at = [&](const std::array<VehicleRecord, 30>& arr, int16_t riding, bool is_boat) {
        for (int i = 1; i < 30; ++i) {
            if (i == riding) continue;
            const auto& v = arr[static_cast<size_t>(i)];
            if (!v.exists) continue;
            int vx_tile = -999, vy_tile = -999;
            if (mode_ == GameMode::Outdoors && v.which_town == 200) {
                vx_tile = v.world_x(); vy_tile = v.world_y();
            } else if (mode_ == GameMode::Town && !encounter_.active && v.which_town == town_id_) {
                vx_tile = v.loc_x; vy_tile = v.loc_y;
            }
            const int vx = vx_tile - cx + 4, vy = vy_tile - cy + 4;
            if (vx < 0 || vx >= kViewTiles || vy < 0 || vy >= kViewTiles) continue;
            if (!is_tile_visible(vx_tile, vy_tile)) continue;
            const int dx = kViewX + vx * Assets::kTileW, dy = kViewY + vy * Assets::kTileH;
            if (is_boat) assets_.draw_boat(renderer_, anim_frame_, dx, dy);
            else assets_.draw_horse(renderer_, false, false, dx, dy);
        }
    };
    draw_vehicles_at(boats_, in_boat_, true);
    draw_vehicles_at(horses_, in_horse_, false);

    // Draw wandering monster groups outdoors
    if (mode_ == GameMode::Outdoors) {
        for (const auto& oc : out_creatures_) {
            const uint8_t sp = oc.lead_species();
            if (!oc.exists || sp == 0) continue;
            const int vx = oc.world_x - cx + 4, vy = oc.world_y - cy + 4;
            if (vx < 0 || vx >= kViewTiles || vy < 0 || vy >= kViewTiles) continue;
            const int pic = tables_.monster_pic(sp);
            assets_.draw_monster_tile(renderer_, pic, kViewX + vx * Assets::kTileW, kViewY + vy * Assets::kTileH, oc.direction != 0);
        }
    }

    // Draw visible persistent fields & ground items in town
    if (mode_ == GameMode::Town) {
        for (const auto& f : fields_) {
            const int vx = f.x - cx + 4;
            const int vy = f.y - cy + 4;
            if (vx < 0 || vx >= kViewTiles || vy < 0 || vy >= kViewTiles) continue;
            if (!is_tile_visible(f.x, f.y)) continue;
            assets_.draw_field(renderer_, f.row, f.col,
                               kViewX + vx * Assets::kTileW,
                               kViewY + vy * Assets::kTileH);
        }
        for (const auto& it : town_items_) {
            if (it.contained) continue;
            const int vx = static_cast<int>(it.x) - cx + 4;
            const int vy = static_cast<int>(it.y) - cy + 4;
            if (vx < 0 || vx >= kViewTiles || vy < 0 || vy >= kViewTiles) continue;
            if (!is_tile_visible(it.x, it.y)) continue;
            assets_.draw_tiny_obj(renderer_, it.graphic_num,
                                  kViewX + vx * Assets::kTileW + 5,
                                  kViewY + vy * Assets::kTileH + 16);
        }

        for (const auto& c : active_creatures_) {
            if (!c.active || c.species == 0) continue;
            const int base_pic = tables_.monster_pic(c.species);
            const int w = tables_.monster_width(c.species);
            const int h = tables_.monster_height(c.species);
            const bool face_left = (c.x > cx);
            for (int my = 0; my < h; ++my) {
                for (int mx = 0; mx < w; ++mx) {
                    const int tx = c.x + mx, ty = c.y + my;
                    const int vx = tx - cx + 4, vy = ty - cy + 4;
                    if (vx < 0 || vx >= kViewTiles || vy < 0 || vy >= kViewTiles) continue;
                    if (!is_tile_visible(tx, ty)) continue;
                    assets_.draw_monster_tile(renderer_, base_pic + my * w + mx,
                                              kViewX + vx * Assets::kTileW,
                                              kViewY + vy * Assets::kTileH, face_left);
                }
            }
            if (c.attitude == 2) {
                const int vx = c.x - cx + 4, vy = c.y - cy + 4;
                if (vx >= 0 && vx < kViewTiles && vy >= 0 && vy < kViewTiles && is_tile_visible(c.x, c.y)) {
                    SDL_SetRenderDrawColor(renderer_, 70, 235, 95, 255);
                    SDL_Rect dot{kViewX + vx * Assets::kTileW + 2, kViewY + vy * Assets::kTileH + 2, 5, 5};
                    SDL_RenderFillRect(renderer_, &dot);
                }
            }
            if (c.hp < c.max_hp && c.max_hp > 0) {
                const int vx = c.x - cx + 4, vy = c.y - cy + 4;
                if (vx >= 0 && vx < kViewTiles && vy >= 0 && vy < kViewTiles && is_tile_visible(c.x, c.y)) {
                    const int bx = kViewX + vx * Assets::kTileW + 2;
                    const int by = kViewY + vy * Assets::kTileH + Assets::kTileH - 4;
                    const int bw = std::max(1, ((Assets::kTileW - 4) * c.hp) / c.max_hp);
                    SDL_SetRenderDrawColor(renderer_, 60, 0, 0, 255);
                    SDL_Rect bg{bx, by, Assets::kTileW - 4, 3};
                    SDL_RenderFillRect(renderer_, &bg);
                    SDL_SetRenderDrawColor(renderer_, 220, 40, 40, 255);
                    SDL_Rect fg{bx, by, bw, 3};
                    SDL_RenderFillRect(renderer_, &fg);
                }
            }
        }
    }

    if (combat_mode_ && mode_ == GameMode::Town) {
        for (int i = 0; i < 6; ++i) {
            const auto& cpc = combat_pcs_[static_cast<size_t>(i)];
            const auto& pc = party_pcs_[static_cast<size_t>(i)];
            if (!cpc.placed || pc.main_status != 1 || pc.cur_health <= 0) continue;
            const int vx = cpc.x - cx + 4, vy = cpc.y - cy + 4;
            if (vx < 0 || vx >= kViewTiles || vy < 0 || vy >= kViewTiles) continue;
            const int dx = kViewX + vx * Assets::kTileW, dy = kViewY + vy * Assets::kTileH;
            assets_.draw_pc(renderer_, pc.which_graphic, dx, dy, cpc.facing_left);
            if (i == selected_pc_) {
                SDL_SetRenderDrawColor(renderer_, 255, 225, 40, 255);
                SDL_Rect sel_r{dx, dy, Assets::kTileW, Assets::kTileH};
                SDL_RenderDrawRect(renderer_, &sel_r);
            }
        }
    } else {
        const int lead_wg = party_pcs_[static_cast<size_t>(selected_pc_)].which_graphic;
        const int px = kViewX + 4 * Assets::kTileW;
        const int py = kViewY + 4 * Assets::kTileH;
        if (in_horse_ > 0) {
            assets_.draw_horse(renderer_, true, facing_left_, px, py);
        } else {
            assets_.draw_pc(renderer_, lead_wg, px, py, facing_left_);
            if (in_boat_ > 0) assets_.draw_boat(renderer_, anim_frame_, px, py);
        }
    }

    render_vfx();
    render_floating_text();
    render_targeting_cursor();

    // Outdoor Day/Night atmospheric tint
    if (mode_ == GameMode::Outdoors && !full_bright_) {
        const int tod = time_of_day_phase();
        if (tod != 1) {
            SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
            if (tod == 0) SDL_SetRenderDrawColor(renderer_, 55, 30, 10, 35);       // Dawn
            else if (tod == 2) SDL_SetRenderDrawColor(renderer_, 45, 20, 50, 55);  // Dusk
            else SDL_SetRenderDrawColor(renderer_, 10, 14, 48, 105);               // Night
            SDL_Rect vrect{kViewX, kViewY, kViewTiles * Assets::kTileW, kViewTiles * Assets::kTileH};
            SDL_RenderFillRect(renderer_, &vrect);
        }
    }

    if (show_minimap_) render_minimap();
    if (talk_.active) render_talk_panel();
    if (spells_.active) render_spellbook_panel();
    if (shop_.active) render_shop_panel();
    if (charsheet_.active) render_charsheet_panel();
    if (container_.active) render_container_panel();
    if (alchemy_.active) render_alchemy_panel();
    if (item_info_.active) render_item_info_panel();
    if (spell_shop_.active) render_spell_shop_panel();
    if (popup_.active) render_popup_panel();
    if (save_menu_.active) render_save_menu_panel();

    render_stat_panel();

    const int bar_row = (mode_ == GameMode::Outdoors) ? 0 : (combat_mode_ ? 1 : 2);
    assets_.draw_button_bar(renderer_, bar_row, 12, 389);

    SDL_Rect ibox{11, 430, 316, 42};
    SDL_SetRenderDrawColor(renderer_, 20, 20, 26, 255);
    SDL_RenderFillRect(renderer_, &ibox);
    SDL_SetRenderDrawColor(renderer_, 140, 125, 90, 255);
    SDL_RenderDrawRect(renderer_, &ibox);

    SDL_Rect iclip{14, 432, 310, 38};
    SDL_RenderSetClipRect(renderer_, &iclip);
    const SDL_Color gold{235, 210, 145, 255};
    const SDL_Color white{225, 225, 225, 255};
    const SDL_Color dim{170, 175, 185, 255};

    const int htx = cx + hover_tx_ - 4;
    const int hty = cy + hover_ty_ - 4;
    std::string pos_str;
    if (mode_ == GameMode::Outdoors) {
        pos_str = "Outdoors (" + std::to_string(out_x_) + "," + std::to_string(out_y_) + ") [" + time_of_day_name() + "]";
    } else if (encounter_.active) {
        pos_str = "Ambush (" + std::to_string(active_x()) + "," + std::to_string(active_y()) + ") [Lit]";
    } else {
        const auto* t = world_.town(town_id_);
        pos_str = town_name(town_id_) + " (" + std::to_string(active_x()) + "," + std::to_string(active_y()) + ") " +
                  (t && t->lighting_type > 0 ? "[L=" + std::to_string(light_level_) + "]" : "[Lit]");
    }
    if (in_boat_ > 0) pos_str += " [Boat]";
    if (in_horse_ > 0) pos_str += " [Horse]";
    if (town_hostile_) pos_str += " [HOSTILE]";
    if (combat_mode_) {
        pos_str += " [AP:" + std::to_string(combat_pcs_[static_cast<size_t>(selected_pc_)].ap) + "]";
    }
    if (bless_turns_ > 0) pos_str += " [BL]";
    if (haste_turns_ > 0) pos_str += " [HS]";
    if (noclip_) pos_str += " [NC]";
    assets_.draw_text(renderer_, assets_.font_tiny(), pos_str, 18, 434, gold);

    std::string hover_str = "Look: " + terrain_name(current_tile(htx, hty));
    if (const auto* m = monster_at(htx, hty)) {
        hover_str += " | " + monster_name(m->species) + (m->attitude == 1 ? " [Hostile]" : " [NPC]");
    } else if (const auto* gi = ground_item_at(htx, hty)) {
        hover_str += " | " + (gi->full_name.empty() ? gi->short_name : gi->full_name);
    } else if (mode_ == GameMode::Outdoors) {
        if (auto dest = world_.find_outdoor_entrance(htx, hty)) {
            hover_str += " -> " + town_name(*dest);
        }
    }
    assets_.draw_text(renderer_, assets_.font_tiny(), hover_str, 18, 450, white);
    SDL_RenderSetClipRect(renderer_, nullptr);

    SDL_Rect rbox{kStatX, 414, 271, 56};
    SDL_SetRenderDrawColor(renderer_, 20, 20, 26, 255);
    SDL_RenderFillRect(renderer_, &rbox);
    SDL_SetRenderDrawColor(renderer_, 140, 125, 90, 255);
    SDL_RenderDrawRect(renderer_, &rbox);

    assets_.draw_text(renderer_, assets_.font_tiny(), "Saves (F5-F8) | Tab:Mode | M:Map | L:Light", kStatX + 8, 420, gold);
    std::string sline1, sline2;
    for (size_t i = 0; i < saves_.size() && i < 4; ++i) {
        std::string item = "F" + std::to_string(5 + i) + ":" + saves_[i].filename;
        if (i < 2) { if (!sline1.empty()) sline1 += "  "; sline1 += item; }
        else { if (!sline2.empty()) sline2 += "  "; sline2 += item; }
    }
    assets_.draw_text(renderer_, assets_.font_tiny(), sline1, kStatX + 8, 436, dim);
    assets_.draw_text(renderer_, assets_.font_tiny(), sline2, kStatX + 8, 451, dim);
}

void Engine::render() {
    if (mode_ == GameMode::Title) render_title();
    else if (mode_ == GameMode::PartyCreate) render_party_create();
    else render_world();
    SDL_RenderPresent(renderer_);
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
