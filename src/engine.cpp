#include "engine.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <unordered_set>

namespace e3 {

namespace {

bool is_unlocked_door(uint8_t t) { return t == 103 || t == 120 || t == 135; }
bool is_locked_door(uint8_t t) {
    return (t >= 104 && t <= 106) || (t >= 121 && t <= 123) || (t >= 136 && t <= 138);
}
bool is_open_door(uint8_t t) { return t == 107 || t == 124 || t == 139; }
bool is_closed_port(uint8_t t) { return t == 108 || t == 125 || t == 140; }
bool is_open_port(uint8_t t) { return t == 109 || t == 126 || t == 141; }
bool is_container(uint8_t t) { return t == 155 || t == 167 || t == 174; }
bool is_sign(uint8_t t) { return t == 110 || t == 142 || t == 213 || t == 252; }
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
        {0,  false, 1, 1, mname(0, "Light"),       "Light +80 turns", {}},
        {1,  false, 1, 1, mname(1, "Spark"),       "Bolt 6-12 dmg", {}},
        {2,  false, 2, 1, mname(2, "Minor Haste"), "Haste 6 turns", {}},
        {3,  false, 2, 1, mname(3, "Strength"),    "Bless +dmg 10t", {}},
        {11, false, 3, 2, mname(11, "Flame"),      "Fire 12-24 dmg", {}},
        {90, false, 3, 2, "Unlock Doors",          "Open locked doors", {}},
        {91, false, 3, 2, "Magic Map",             "Reveal minimap", {}},
    };
    spells_.priest_spells = {
        {0,  true, 1, 1, pname(0, "Minor Bless"),   "Bless party 10t", {}},
        {1,  true, 1, 1, pname(1, "Minor Heal"),    "Heal 8-16 HP", {}},
        {2,  true, 1, 1, pname(2, "Weaken Poison"), "Soothe 4-8 HP", {}},
        {3,  true, 2, 1, pname(3, "Turn Undead"),   "Smite 10-20 dmg", {}},
        {90, true, 4, 2, "Heal",                    "Heal 20-38 HP", {}},
        {91, true, 6, 3, "Heal All",                "Party +12-22 HP", {}},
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

    log("Exile III C++ (Milestone 4).");
    log("P:Spells  G:Get  Click item:Use/Equip");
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
    std::cout << "Exile III C++ Engine (Milestone 4) Check OK\n"
              << "  NE Strings: " << ne_.string_count() << " | Waves: " << ne_.wave_count()
              << " | Textures: " << assets_.loaded_texture_count() << "\n"
              << "  Spellbook: " << spells_.mage_spells.size() << " Mage, "
              << spells_.priest_spells.size() << " Priest spells\n"
              << "  Active Town Items: " << town_items_.size() << "\n"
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
    transcript_.push_back(msg);
    if (transcript_.size() > 40) {
        transcript_.erase(transcript_.begin());
    }
}

void Engine::show_popup(const std::string& title, const std::string& body) {
    talk_.active = false;
    spells_.active = false;
    popup_.active = true;
    popup_.title = title;
    popup_.body = body;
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
    vfx_.clear();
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
        mode_ = GameMode::Town;
        log("Loaded " + sg.filename + ": " + town_name(town_id_));
    } else {
        town_items_.clear();
        mode_ = GameMode::Outdoors;
        const auto* sec = world_.sector(out_x_ / OutdoorSector::kSize, out_y_ / OutdoorSector::kSize);
        log("Loaded " + sg.filename + ": " + (sec ? sec->name : "Outdoors"));
    }
}

bool Engine::save_current_game(const std::filesystem::path& dest_path, std::string& error) {
    SaveGame sg;
    sg.raw_bytes = base_save_raw_;
    sg.in_town = (mode_ == GameMode::Town);
    sg.age = party_age_;
    sg.gold = party_gold_;
    sg.food = party_food_;
    sg.light_level = static_cast<int16_t>(light_level_);
    sg.pcs = party_pcs_;

    int ocx = std::clamp(static_cast<int>(base_out_c_x_), 0, OutdoorSector::kGridWidth - 2);
    int ocy = std::clamp(static_cast<int>(base_out_c_y_), 0, OutdoorSector::kGridHeight - 2);
    if (out_x_ < ocx * 48 || out_x_ >= ocx * 48 + 96) {
        ocx = std::clamp(out_x_ / 48, 0, OutdoorSector::kGridWidth - 2);
    }
    if (out_y_ < ocy * 48 || out_y_ >= ocy * 48 + 96) {
        ocy = std::clamp(out_y_ / 48, 0, OutdoorSector::kGridHeight - 2);
    }
    sg.out_c_x = static_cast<uint8_t>(ocx);
    sg.out_c_y = static_cast<uint8_t>(ocy);
    sg.p_loc_x = static_cast<uint8_t>(std::clamp(out_x_ - ocx * 48, 0, 95));
    sg.p_loc_y = static_cast<uint8_t>(std::clamp(out_y_ - ocy * 48, 0, 95));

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
    vfx_.clear();
    town_id_ = town_id;
    mode_ = GameMode::Town;
    town_terrain_ = t->terrain;
    active_creatures_ = t->creatures;
    town_items_.clear();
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

    log("Entered " + town_name(town_id_) + (t->lighting_type > 0 ? " (Dark)." : "."));
}

void Engine::exit_town() {
    talk_.active = false;
    popup_.active = false;
    spells_.active = false;
    vfx_.clear();
    if (auto pos = world_.find_entrance_for_town(town_id_)) {
        out_x_ = pos->first;
        out_y_ = pos->second;
    }
    mode_ = GameMode::Outdoors;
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
    v.x0 = town_x_; v.y0 = town_y_;
    v.x1 = tgt.x;   v.y1 = tgt.y;
    v.row = row;
    v.dir = direction_index(tgt.x - town_x_, tgt.y - town_y_);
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

            if (!look.empty()) talk_.topics.push_back({"Look", look, {}});
            if (!name.empty()) talk_.topics.push_back({"Name", name, {}});
            if (!job.empty()) talk_.topics.push_back({"Job", job, {}});

            std::unordered_set<std::string> seen{"look", "name", "job"};
            const std::string p_prefix = std::to_string(p) + "^";
            for (uint32_t id = base + 41; id + 1 <= base + 299 && talk_.topics.size() < 12; ++id) {
                const auto* hdr = ne_.get_string(static_cast<uint16_t>(id));
                if (!hdr || hdr->rfind(p_prefix, 0) != 0) continue;
                const size_t c1 = hdr->find('^');
                const size_t c2 = (c1 != std::string::npos) ? hdr->find('^', c1 + 1) : std::string::npos;
                const size_t c3 = (c2 != std::string::npos) ? hdr->find('^', c2 + 1) : std::string::npos;
                if (c1 == std::string::npos || c2 == std::string::npos) continue;

                std::string k1 = hdr->substr(c1 + 1, c2 - c1 - 1);
                std::string k2 = (c3 != std::string::npos) ? hdr->substr(c2 + 1, c3 - c2 - 1) : "";
                std::string resp = format_exile_text(ne_.get_string_or(static_cast<uint16_t>(id + 1)));
                if (const auto* r2 = ne_.get_string(static_cast<uint16_t>(id + 2))) {
                    if (r2->find('^') == std::string::npos && !r2->empty()) {
                        resp += "\n\n" + format_exile_text(*r2);
                    }
                }
                if (resp.empty()) continue;

                std::string label = (k1 != "xxxx" && !k1.empty()) ? k1 : k2;
                if (label == "xxxx" || label.empty()) continue;
                if (seen.insert(label).second) {
                    talk_.topics.push_back({label, resp, {}});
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
    for (const auto& d : kDirs) {
        if (const auto* m = monster_at(town_x_ + d[0], town_y_ + d[1])) {
            if (m->attitude != 1) {
                start_talk(*m);
                return;
            }
        }
    }
    log("No friendly NPC adjacent.");
}

bool Engine::try_bump_terrain(int x, int y) {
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
        if (sfx_enabled_) assets_.play_sound(9);
        log("You open the door.");
        return true;
    }
    if (is_locked_door(tile)) {
        log("Door is locked. (O or Unlock)");
        return true;
    }
    if (is_closed_port(tile)) {
        log("Closed portcullis. (Press O)");
        return true;
    }
    if (tile == 243 || tile == 244) {
        tile = (tile == 243) ? 244 : 243;
        if (sfx_enabled_) assets_.play_sound(9);
        log("You pull the lever.");
        return true;
    }
    if (is_container(tile)) {
        log("Searched " + terrain_name(tile) + ".");
        return true;
    }
    return false;
}

void Engine::operate_nearby_door_or_lever() {
    if (mode_ != GameMode::Town) return;
    const auto* t = world_.town(town_id_);
    if (!t) return;
    static constexpr int kDirs[4][2] = {{0,-1},{1,0},{0,1},{-1,0}};
    for (const auto& d : kDirs) {
        const int nx = town_x_ + d[0];
        const int ny = town_y_ + d[1];
        if (nx < 0 || ny < 0 || nx >= t->size || ny >= t->size) continue;
        uint8_t& tile = town_terrain_[static_cast<size_t>(nx * t->size + ny)];
        if (is_sign(tile)) {
            try_bump_terrain(nx, ny);
            return;
        }
        if (is_unlocked_door(tile) || is_locked_door(tile)) {
            tile = open_door_variant(tile);
            if (sfx_enabled_) assets_.play_sound(9);
            log("Opened door.");
            return;
        }
        if (is_open_door(tile)) {
            tile = closed_door_variant(tile);
            if (sfx_enabled_) assets_.play_sound(9);
            log("Closed door.");
            return;
        }
        if (is_closed_port(tile)) {
            tile = static_cast<uint8_t>(tile + 1);
            if (sfx_enabled_) assets_.play_sound(9);
            log("Raised portcullis.");
            return;
        }
        if (is_open_port(tile)) {
            tile = static_cast<uint8_t>(tile - 1);
            if (sfx_enabled_) assets_.play_sound(9);
            log("Lowered portcullis.");
            return;
        }
        if (tile == 243 || tile == 244) {
            tile = (tile == 243) ? 244 : 243;
            if (sfx_enabled_) assets_.play_sound(9);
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
        if (sfx_enabled_) assets_.play_sound(10);
        if (mode_ == GameMode::Town) spawn_burst(town_x_, town_y_, 15);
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
    dropped.x = static_cast<uint8_t>(town_x_);
    dropped.y = static_cast<uint8_t>(town_y_);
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
        const int d = std::max(std::abs(static_cast<int>(it.x) - town_x_),
                               std::abs(static_cast<int>(it.y) - town_y_));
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
        const int d = std::max(std::abs(c.x - town_x_), std::abs(c.y - town_y_));
        if (d <= max_range && d < best_d && is_tile_visible(c.x, c.y)) {
            best = &c;
            best_d = d;
        }
    }
    return best;
}

void Engine::deal_damage_to_monster(PcRecord& pc, TownCreature& m, int dmg, const std::string& verb) {
    m.hp -= dmg;
    if (m.hp <= 0) {
        m.active = false;
        const int xp = std::max(5, tables_.monster_lvl(m.species) * 6);
        pc.experience = static_cast<int16_t>(pc.experience + xp);
        if (sfx_enabled_) assets_.play_sound(4);
        log(pc.name + " slays " + monster_name(m.species) + "! (+" + std::to_string(xp) + " XP)");
    } else {
        log(pc.name + " " + verb + " " + monster_name(m.species) + " (" + std::to_string(dmg) + ").");
    }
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

    if (!sp.is_priest) {
        if (sp.id == 0) { // Light
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            light_level_ += 80;
            if (sfx_enabled_) assets_.play_sound(10);
            if (mode_ == GameMode::Town) spawn_burst(town_x_, town_y_, 14);
            log(pc.name + " casts Light (+80).");
        } else if (sp.id == 1 || sp.id == 11) { // Spark / Flame
            auto* tgt = find_nearest_visible_hostile(6);
            if (!tgt) { log("No visible hostile target."); return; }
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            const int dmg = (sp.id == 1) ? (6 + static_cast<int>(rng_() % 7) + skill)
                                         : (12 + static_cast<int>(rng_() % 13) + skill * 2);
            if (sfx_enabled_) assets_.play_sound(2);
            spawn_attack_projectile(selected_pc_, creature_index(tgt),
                                    sp.id == 1 ? 6 : 2, sp.id == 1 ? 14 : 13,
                                    dmg, false, sp.id == 1 ? 11 : 12,
                                    sp.id == 1 ? "zaps" : "burns");
        } else if (sp.id == 2) { // Minor Haste
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            haste_turns_ += 6;
            if (mode_ == GameMode::Town) spawn_burst(town_x_, town_y_, 14);
            log(pc.name + " casts Minor Haste!");
        } else if (sp.id == 3) { // Strength / Bless
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            bless_turns_ += 10;
            if (mode_ == GameMode::Town) spawn_burst(town_x_, town_y_, 15);
            log(pc.name + " casts Strength (+dmg/def)!");
        } else if (sp.id == 90) { // Unlock Doors
            if (mode_ != GameMode::Town) { log("No doors outdoors."); return; }
            const auto* t = world_.town(town_id_);
            int opened = 0;
            for (int dx = -1; dx <= 1; ++dx) {
                for (int dy = -1; dy <= 1; ++dy) {
                    const int nx = town_x_ + dx, ny = town_y_ + dy;
                    if (t && nx >= 0 && ny >= 0 && nx < t->size && ny < t->size) {
                        uint8_t& tile = town_terrain_[static_cast<size_t>(nx * t->size + ny)];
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
            if (sfx_enabled_) assets_.play_sound(9);
            log(pc.name + " unlocks " + std::to_string(opened) + " door(s)!");
        } else if (sp.id == 91) { // Magic Map
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            show_minimap_ = true;
            log(pc.name + " casts Magic Map.");
        }
    } else {
        if (sp.id == 0) { // Minor Bless
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            bless_turns_ += 10;
            if (mode_ == GameMode::Town) spawn_burst(town_x_, town_y_, 15);
            log(pc.name + " casts Minor Bless!");
        } else if (sp.id == 1 || sp.id == 2 || sp.id == 90) { // Heal variants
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
            const int amt = (sp.id == 2) ? (4 + static_cast<int>(rng_() % 5))
                          : (sp.id == 1) ? (8 + static_cast<int>(rng_() % 9) + skill)
                                         : (20 + static_cast<int>(rng_() % 19) + skill * 2);
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            target.cur_health = static_cast<int16_t>(std::min<int>(target.max_health, target.cur_health + amt));
            if (sfx_enabled_) assets_.play_sound(10);
            if (mode_ == GameMode::Town) spawn_burst(town_x_, town_y_, 15);
            log(pc.name + " heals " + target.name + " (+" + std::to_string(amt) + " HP).");
        } else if (sp.id == 3) { // Turn Undead
            auto* tgt = find_nearest_visible_hostile(6);
            if (!tgt) { log("No visible hostile target."); return; }
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            const int dmg = 10 + static_cast<int>(rng_() % 11) + skill * 2;
            if (sfx_enabled_) assets_.play_sound(2);
            spawn_attack_projectile(selected_pc_, creature_index(tgt),
                                    8, 15, dmg, false, 11, "smites");
        } else if (sp.id == 91) { // Heal All
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            const int amt = 12 + static_cast<int>(rng_() % 11) + skill * 2;
            for (auto& m : party_pcs_) {
                if (m.main_status == 1 && m.cur_health > 0) {
                    m.cur_health = static_cast<int16_t>(std::min<int>(m.max_health, m.cur_health + amt));
                }
            }
            if (sfx_enabled_) assets_.play_sound(10);
            if (mode_ == GameMode::Town) spawn_burst(town_x_, town_y_, 15);
            log(pc.name + " heals party (+" + std::to_string(amt) + " HP).");
        }
    }
    advance_turn();
}

void Engine::attack_monster(TownCreature& m, bool ranged) {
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
        if (sfx_enabled_) assets_.play_sound(2);
        const int base = 4 + pc.skills[7] + pc.level;
        const int dmg = std::max(1, base + static_cast<int>(rng_() % 6) - tables_.monster_arm(m.species) / 5);
        spawn_attack_projectile(attacker, creature_index(&m), 3, missed ? -1 : 13,
                                missed ? 0 : dmg, missed, missed ? 2 : 3,
                                "shoots", pc.name + " misses " + monster_name(m.species) + ".");
        return;
    }

    if (missed) {
        if (sfx_enabled_) assets_.play_sound(2);
        log(pc.name + " misses " + monster_name(m.species) + ".");
        return;
    }

    const int dmg = std::max(1, pc_weapon_damage(pc) + static_cast<int>(rng_() % 6) - tables_.monster_arm(m.species) / 5);
    if (sfx_enabled_) assets_.play_sound(3);
    spawn_burst(m.x, m.y, 13, 140);
    deal_damage_to_monster(pc, m, dmg, "hits");
}

void Engine::fire_ranged_at_nearest() {
    auto* best = find_nearest_visible_hostile(4);
    if (!best) {
        log("No visible hostile within range 4.");
        return;
    }
    attack_monster(*best, true);
    advance_turn();
}

void Engine::step_monsters() {
    if (mode_ != GameMode::Town) return;
    const auto* t = world_.town(town_id_);
    if (!t) return;

    for (size_t ci = 0; ci < active_creatures_.size(); ++ci) {
        auto& c = active_creatures_[ci];
        if (!c.active || c.species == 0 || c.attitude != 1) continue;
        const bool doomed = std::any_of(vfx_.begin(), vfx_.end(), [&](const ActiveVfx& v) {
            return !v.is_burst && v.target_idx == static_cast<int>(ci) && !v.is_miss && v.damage >= c.hp;
        });
        if (doomed) continue;
        const int dx = town_x_ - static_cast<int>(c.x);
        const int dy = town_y_ - static_cast<int>(c.y);
        const int dist = std::max(std::abs(dx), std::abs(dy));
        if (dist > 8 || !can_see(c.x, c.y, town_x_, town_y_)) continue;

        if (dist <= 1) {
            std::vector<int> alive;
            for (int i = 0; i < 6; ++i) {
                if (party_pcs_[static_cast<size_t>(i)].main_status == 1 &&
                    party_pcs_[static_cast<size_t>(i)].cur_health > 0) {
                    alive.push_back(i);
                }
            }
            if (alive.empty()) continue;
            auto& victim = party_pcs_[static_cast<size_t>(alive[rng_() % alive.size()])];
            const int def = pc_armor_defense(victim);
            const int raw = 2 + tables_.monster_lvl(c.species) / 2 + static_cast<int>(rng_() % 5);
            const int dmg = std::max(1, raw - def / 4);
            victim.cur_health = static_cast<int16_t>(std::max(0, victim.cur_health - dmg));
            if (sfx_enabled_) assets_.play_sound(5);
            log(monster_name(c.species) + " hits " + victim.name + " (" + std::to_string(dmg) + ")!");
        } else if (c.mobile != 0) {
            const int sx = (dx > 0) ? 1 : (dx < 0 ? -1 : 0);
            const int sy = (dy > 0) ? 1 : (dy < 0 ? -1 : 0);
            const int nx = c.x + sx;
            const int ny = c.y + sy;
            if (nx >= 0 && ny >= 0 && nx < t->size && ny < t->size &&
                !(nx == town_x_ && ny == town_y_) &&
                !tables_.is_impassable(current_tile(nx, ny)) &&
                monster_at(nx, ny) == nullptr) {
                c.x = static_cast<uint8_t>(nx);
                c.y = static_cast<uint8_t>(ny);
            }
        }
    }
}

void Engine::advance_turn() {
    party_age_ += (mode_ == GameMode::Outdoors) ? 10 : 1;
    if (light_level_ > 0 && mode_ == GameMode::Town) --light_level_;
    if (bless_turns_ > 0) --bless_turns_;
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

        const uint8_t tile = world_.world_outdoor_tile(nx, ny);
        if (!noclip_ && tables_.is_impassable(tile)) {
            log("Blocked: " + terrain_name(tile));
            return;
        }
        out_x_ = nx;
        out_y_ = ny;
        advance_turn();
    } else if (mode_ == GameMode::Town) {
        const auto* t = world_.town(town_id_);
        if (!t) return;
        const int nx = town_x_ + dx;
        const int ny = town_y_ + dy;

        if (!noclip_ && (nx < 0 || ny < 0 || nx >= t->size || ny >= t->size || t->is_out_of_bounds(nx, ny))) {
            exit_town();
            return;
        }

        const int cx = std::clamp(nx, 0, t->size - 1);
        const int cy = std::clamp(ny, 0, t->size - 1);
        if (!noclip_) {
            if (auto* m = monster_at_mut(cx, cy)) {
                if (m->attitude == 1) {
                    attack_monster(*m, false);
                    advance_turn();
                } else {
                    start_talk(*m);
                }
                return;
            }
            if (try_bump_terrain(cx, cy)) {
                advance_turn();
                return;
            }
            const uint8_t tile = current_tile(cx, cy);
            if (tables_.is_impassable(tile)) {
                log("Blocked: " + terrain_name(tile));
                return;
            }
        }
        town_x_ = cx;
        town_y_ = cy;
        advance_turn();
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
    if (full_bright_ || mode_ != GameMode::Town) return true;
    const auto* t = world_.town(town_id_);
    if (!t || t->lighting_type == 0) return true;
    if (t->is_lit_permanently(x, y)) return true;

    const double d = std::hypot(static_cast<double>(x - town_x_), static_cast<double>(y - town_y_));
    return static_cast<int>(d) <= tables_.light_radius(light_level_);
}

bool Engine::is_tile_visible(int tx, int ty) const {
    if (full_bright_) return true;
    const int cx = (mode_ == GameMode::Outdoors) ? out_x_ : town_x_;
    const int cy = (mode_ == GameMode::Outdoors) ? out_y_ : town_y_;
    if (!pt_in_light(tx, ty)) return false;
    return can_see(cx, cy, tx, ty);
}

void Engine::handle_event(const SDL_Event& ev, bool& running) {
    if (ev.type == SDL_QUIT) {
        running = false;
        return;
    }

    if (popup_.active) {
        if ((ev.type == SDL_KEYDOWN &&
             (ev.key.keysym.sym == SDLK_ESCAPE || ev.key.keysym.sym == SDLK_RETURN || ev.key.keysym.sym == SDLK_SPACE)) ||
            ev.type == SDL_MOUSEBUTTONDOWN) {
            popup_.active = false;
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
            } else if (key >= SDLK_1 && key <= SDLK_9) {
                const auto& list = spells_.priest_tab ? spells_.priest_spells : spells_.mage_spells;
                const size_t idx = static_cast<size_t>(key - SDLK_1);
                if (idx < list.size()) cast_spell(list[idx]);
            }
        } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
            const int mx = ev.button.x, my = ev.button.y;
            if (mx >= 22 && mx <= 130 && my >= 46 && my <= 68) { spells_.priest_tab = false; return; }
            if (mx >= 136 && mx <= 244 && my >= 46 && my <= 68) { spells_.priest_tab = true; return; }
            if (mx >= 210 && mx <= 290 && my >= 352 && my <= 376) { spells_.active = false; return; }
            const auto& list = spells_.priest_tab ? spells_.priest_spells : spells_.mage_spells;
            for (const auto& sp : list) {
                if (mx >= sp.hit_rect.x && mx < sp.hit_rect.x + sp.hit_rect.w &&
                    my >= sp.hit_rect.y && my < sp.hit_rect.y + sp.hit_rect.h) {
                    cast_spell(sp);
                    return;
                }
            }
        }
        return;
    }

    if (talk_.active) {
        if (ev.type == SDL_KEYDOWN) {
            const SDL_Keycode key = ev.key.keysym.sym;
            if (key == SDLK_ESCAPE || key == SDLK_RETURN || key == SDLK_SPACE) {
                talk_.active = false;
            } else if (key >= SDLK_1 && key <= SDLK_9) {
                const size_t idx = static_cast<size_t>(key - SDLK_1);
                if (idx < talk_.topics.size()) talk_.body = talk_.topics[idx].response;
            }
        } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
            const int mx = ev.button.x, my = ev.button.y;
            for (const auto& tp : talk_.topics) {
                if (mx >= tp.hit_rect.x && mx < tp.hit_rect.x + tp.hit_rect.w &&
                    my >= tp.hit_rect.y && my < tp.hit_rect.y + tp.hit_rect.h) {
                    talk_.body = tp.response;
                    return;
                }
            }
            if (mx >= 210 && mx <= 290 && my >= 352 && my <= 376) {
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
            if (!saves_.empty()) load_save_slot(0);
            else mode_ = GameMode::Outdoors;
            return;
        }
        // Click on viewport NPC to talk or attack
        if (mode_ == GameMode::Town && mx >= kViewX && my >= kViewY &&
            mx < kViewX + kViewTiles * Assets::kTileW && my < kViewY + kViewTiles * Assets::kTileH) {
            const int tx = town_x_ + (mx - kViewX) / Assets::kTileW - 4;
            const int ty = town_y_ + (my - kViewY) / Assets::kTileH - 4;
            if (auto* m = monster_at_mut(tx, ty)) {
                const int d = std::max(std::abs(tx - town_x_), std::abs(ty - town_y_));
                if (m->attitude != 1 && d <= 2) {
                    start_talk(*m);
                    return;
                } else if (m->attitude == 1 && d <= 4 && is_tile_visible(tx, ty)) {
                    attack_monster(*m, d > 1);
                    advance_turn();
                    return;
                }
            }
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
        // Click on STATAREA Inventory rows (left = use/equip, right = drop)
        if (mx >= kStatX + 4 && mx <= kStatX + 216 && my >= kStatY + 136 && my < kStatY + 234) {
            const int row = (my - (kStatY + 136)) / 14;
            const size_t idx = static_cast<size_t>(inv_scroll_ + row);
            if (ev.button.button == SDL_BUTTON_RIGHT) {
                drop_item(idx);
            } else {
                use_or_equip_item(idx);
            }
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
        return;
    }

    if (ev.type != SDL_KEYDOWN) return;

    const SDL_Keycode key = ev.key.keysym.sym;
    if (mode_ == GameMode::Title) {
        if (key == SDLK_ESCAPE) running = false;
        else if (key == SDLK_RETURN || key == SDLK_SPACE) {
            if (!saves_.empty()) load_save_slot(0);
            else mode_ = GameMode::Outdoors;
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
        const auto dest = data_dir_ / "exile3_save.sav";
        std::string err;
        if (save_current_game(dest, err)) {
            log("Saved to exile3_save.sav");
        } else {
            log("Save failed: " + err);
        }
        return;
    }
    if (key == SDLK_F9) {
        const auto dest = data_dir_ / "exile3_save.sav";
        SaveGame sg;
        std::string err;
        if (world_.load_save(dest, sg, err)) {
            saves_.insert(saves_.begin(), std::move(sg));
            load_save_slot(0);
        } else {
            log("No exile3_save.sav yet.");
        }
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
        case SDLK_PERIOD: advance_turn(); log("Wait."); break;
        case SDLK_t: try_talk_nearby(); break;
        case SDLK_o: operate_nearby_door_or_lever(); advance_turn(); break;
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
}

uint8_t Engine::current_tile(int x, int y) const {
    if (mode_ == GameMode::Outdoors) return world_.world_outdoor_tile(x, y);
    if (const auto* t = world_.town(town_id_)) {
        if (x < 0 || y < 0 || x >= t->size || y >= t->size) return 0;
        const size_t idx = static_cast<size_t>(x * t->size + y);
        if (idx < town_terrain_.size()) return town_terrain_[idx];
        return t->tile_at(x, y);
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

    assets_.draw_text(renderer_, assets_.font_ui(),
                      "Exile III C++ Engine (Milestone 4)  —  Enter: Load Save  |  T: Town  |  Esc: Quit",
                      48, 396, {245, 225, 165, 255});

    std::ostringstream slots;
    slots << "Quick Load: ";
    for (size_t i = 0; i < saves_.size() && i < 4; ++i) {
        if (i > 0) slots << "  |  ";
        slots << "[" << (i + 1) << "] " << saves_[i].filename;
    }
    assets_.draw_text(renderer_, assets_.font_small(), slots.str(), 48, 424, {220, 220, 225, 255});
    assets_.draw_text(renderer_, assets_.font_tiny(),
                      "Signs, inventory equip/use/drop, ground loot, Mage/Priest spells (P), and missile VFX.",
                      48, 446, {175, 180, 190, 255});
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

    SDL_Rect ok{116, 276, 78, 22};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &ok);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &ok);
    assets_.draw_text(renderer_, assets_.font_tiny(), "OK (Esc)", 132, 280, {25, 20, 15, 255});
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

    auto& list = spells_.priest_tab ? spells_.priest_spells : spells_.mage_spells;
    int y = 96;
    for (size_t i = 0; i < list.size(); ++i) {
        auto& sp = list[i];
        sp.hit_rect = {22, y, 266, 28};
        const bool can_cast = (pc.cur_sp >= sp.sp_cost);
        SDL_SetRenderDrawColor(renderer_, can_cast ? 218 : 200, can_cast ? 205 : 195, can_cast ? 170 : 180, 255);
        SDL_RenderFillRect(renderer_, &sp.hit_rect);
        SDL_SetRenderDrawColor(renderer_, 105, 85, 50, 255);
        SDL_RenderDrawRect(renderer_, &sp.hit_rect);

        assets_.draw_text(renderer_, assets_.font_tiny(),
                          std::to_string(i + 1) + ". " + sp.name + "  [" + std::to_string(sp.sp_cost) + " SP]",
                          28, y + 2, can_cast ? SDL_Color{25, 35, 110, 255} : SDL_Color{110, 105, 100, 255});
        assets_.draw_text(renderer_, assets_.font_tiny(), sp.short_desc, 168, y + 14, {65, 55, 45, 255});
        y += 32;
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

    SDL_Rect done{210, 352, 78, 22};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &done);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &done);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Done (Esc)", 220, 356, ink);
}

void Engine::render_vfx() {
    if (vfx_.empty() || mode_ != GameMode::Town) return;
    for (const auto& v : vfx_) {
        const double t = std::clamp(static_cast<double>(now_ms_ - v.start_ms) / std::max<uint32_t>(1, v.duration_ms), 0.0, 1.0);
        const double mx = v.x0 + (v.x1 - v.x0) * t;
        const double my = v.y0 + (v.y1 - v.y0) * t;
        const int sx = kViewX + static_cast<int>((mx - town_x_ + 4.0) * Assets::kTileW) + 5;
        const int sy = kViewY + static_cast<int>((my - town_y_ + 4.0) * Assets::kTileH) + 9;
        const int col = v.is_burst ? static_cast<int>(t * 7.9) : v.dir;
        assets_.draw_missile(renderer_, v.row, col, sx, sy);
    }
}

void Engine::render_minimap() {
    const int dim = (mode_ == GameMode::Outdoors) ? OutdoorSector::kSize
                                                  : (world_.town(town_id_) ? world_.town(town_id_)->size : 64);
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
            const uint8_t t = (mode_ == GameMode::Outdoors) ? world_.world_outdoor_tile(sx + x, sy + y)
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
            const std::string label = (it.equipped ? "* " : "  ") +
                                      (it.full_name.empty() ? it.short_name : it.full_name);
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

    const int cx = (mode_ == GameMode::Outdoors) ? out_x_ : town_x_;
    const int cy = (mode_ == GameMode::Outdoors) ? out_y_ : town_y_;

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

    // Draw visible ground items in town
    if (mode_ == GameMode::Town) {
        for (const auto& it : town_items_) {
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
            const bool face_left = (c.x > town_x_);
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

    const int lead_wg = party_pcs_[static_cast<size_t>(selected_pc_)].which_graphic;
    assets_.draw_pc(renderer_, lead_wg, kViewX + 4 * Assets::kTileW, kViewY + 4 * Assets::kTileH, facing_left_);

    render_vfx();

    if (show_minimap_) render_minimap();
    if (talk_.active) render_talk_panel();
    if (spells_.active) render_spellbook_panel();
    if (popup_.active) render_popup_panel();

    render_stat_panel();

    SDL_Rect ibox{11, 392, 316, 78};
    SDL_SetRenderDrawColor(renderer_, 20, 20, 26, 255);
    SDL_RenderFillRect(renderer_, &ibox);
    SDL_SetRenderDrawColor(renderer_, 140, 125, 90, 255);
    SDL_RenderDrawRect(renderer_, &ibox);

    SDL_Rect iclip{14, 394, 310, 74};
    SDL_RenderSetClipRect(renderer_, &iclip);
    const SDL_Color gold{235, 210, 145, 255};
    const SDL_Color white{225, 225, 225, 255};
    const SDL_Color dim{170, 175, 185, 255};

    const int htx = cx + hover_tx_ - 4;
    const int hty = cy + hover_ty_ - 4;
    std::string pos_str;
    if (mode_ == GameMode::Outdoors) {
        pos_str = "Outdoors (" + std::to_string(out_x_) + "," + std::to_string(out_y_) + ")";
    } else {
        const auto* t = world_.town(town_id_);
        pos_str = town_name(town_id_) + " (" + std::to_string(town_x_) + "," + std::to_string(town_y_) + ") " +
                  (t && t->lighting_type > 0 ? "[L=" + std::to_string(light_level_) + "]" : "[Lit]");
    }
    if (bless_turns_ > 0) pos_str += " [BL]";
    if (haste_turns_ > 0) pos_str += " [HS]";
    if (noclip_) pos_str += " [NC]";
    assets_.draw_text(renderer_, assets_.font_tiny(), pos_str, 18, 398, gold);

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
    assets_.draw_text(renderer_, assets_.font_tiny(), hover_str, 18, 415, white);
    assets_.draw_text(renderer_, assets_.font_tiny(),
                      "P:Spell  G:Get  T:Talk  O:Door  Space:Shoot",
                      18, 434, dim);
    assets_.draw_text(renderer_, assets_.font_tiny(),
                      "Click:Equip/Use  RClick:Drop  F2:Save  F9:Load",
                      18, 450, dim);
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
