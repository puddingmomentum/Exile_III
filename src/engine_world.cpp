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
    const int skill = pc.skills[15] * 2 + pc.skills[1] / 2 + pick_bonus + (pc.traits[3] ? 4 : 0);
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

int Engine::plague_stage(int plague_idx) const {
    if (plague_idx < 0 || plague_idx > 4) return 0;
    if (sdf(250, plague_idx) != 0) return 0; // Plague defeated — city restored!
    static constexpr int kStartDay[5] = {25, 50, 75, 100, 125};
    const int d = current_day();
    const int base = kStartDay[plague_idx];
    if (d < base) return 0;
    if (d < base + 25) return 1;
    if (d < base + 50) return 2;
    return 3;
}

void Engine::complete_plague(int plague_idx) {
    if (plague_idx < 0 || plague_idx > 4) return;
    if (sdf(250, plague_idx) != 0) return;
    set_sdf(250, plague_idx, 1);

    static constexpr const char* kTitles[5] = {
        "Slime Plague Defeated!",
        "Cockroach Plague Defeated!",
        "Troglodyte & Giant Plague Defeated!",
        "Golem Plague Defeated!",
        "VALORIM SAVED! — Rentar-Ihrno Defeated!"
    };
    static constexpr const char* kBodies[5] = {
        "You shatter the Alien Slime Spawner in the depths of the Slime Pit! The oozing tide recedes and Krizsan is saved! (+400 XP, +300 gold)",
        "You smash the breeding vats of the Filth Factory! The chittering swarm collapses and Shayder is saved! (+500 XP, +400 gold)",
        "You break the warlords' pact beneath Castle Troglo and the Giant Caves! The siege lifts and Sharimik is saved! (+650 XP, +500 gold)",
        "You destroy the arcane control core of the Golem Factory! The rampaging constructs fall inert and Lorelei is saved! (+800 XP, +650 gold)",
        "You shatter Rentar-Ihrno's vengeance crystal engine! The surface world of Valorim is finally safe for Exile and Empire alike! (+1500 XP, +2000 gold)"
    };
    static constexpr int kXp[5]   = {400, 500, 650, 800, 1500};
    static constexpr int kGold[5] = {300, 400, 500, 650, 2000};

    party_gold_ += static_cast<uint32_t>(kGold[plague_idx]);
    for (auto& pc : party_pcs_) {
        if (pc.main_status == 1 && pc.cur_health > 0) {
            pc.experience += kXp[plague_idx];
            check_level_up(pc);
        }
    }
    if (sfx_enabled_) assets_.play_sound(kSfxLevelUp);
    if (mode_ == GameMode::Town) spawn_burst(active_x(), active_y(), 15, 300);

    int cleared = 0;
    for (int i = 0; i < 5; ++i) if (sdf(250, i) != 0) ++cleared;
    std::string msg = kBodies[plague_idx];
    if (cleared == 5) {
        set_sdf(250, 5, 1);
        msg += "\n\nAll 5 plagues have been ended on Day " + std::to_string(current_day()) +
               "! You are hailed as the Saviors of Valorim!";
    }
    show_popup(kTitles[plague_idx], msg);
    log(std::string(kTitles[plague_idx]) + " (" + std::to_string(cleared) + "/5 plagues ended)");
}

void Engine::check_plague_lair_cleared() {
    if (mode_ != GameMode::Town || encounter_.active) return;
    if (has_live_hostiles()) return;
    if (town_id_ == 23) complete_plague(0);       // Slime Pit (L2)
    else if (town_id_ == 27) complete_plague(1);  // Filth Factory (L2)
    else if (town_id_ == 29 || town_id_ == 31) complete_plague(2); // Under Castle Troglo / Lower Caves of the Giants
    else if (town_id_ == 63 || town_id_ == 60) complete_plague(3); // New Factory / Tower of Shifting Floors (L3)
    else if (town_id_ == 64 || town_id_ == 38) complete_plague(4); // Keep of Rentar-Ihrno (L2 / L1)
}

void Engine::enter_town(int town_id, int enter_dir) {
    int plague_banner_idx = -1;
    int plague_banner_stage = 0;
    if (town_id == 0 || town_id == 4 || town_id == 8 || town_id == 12 || town_id == 16) {
        const int pidx = town_id / 4;
        const int st = plague_stage(pidx);
        if (st > 0 && world_.town(town_id + st) != nullptr) {
            town_id += st;
        }
        plague_banner_idx = pidx;
        plague_banner_stage = st;
    }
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
    if (plague_banner_idx >= 0) {
        if (sdf(250, plague_banner_idx) != 0) {
            log("The citizens cheer — " + town_name(town_id_) + " is free from the plague!");
        } else if (plague_banner_stage > 0) {
            log("WARNING: " + town_name(town_id_) + " is under siege by the plague (Stage " +
                std::to_string(plague_banner_stage) + "/3)!");
        }
    }
}

void Engine::exit_town(int exit_dx, int exit_dy) {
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
    spec_panel_.active = false;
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
        const int sx = (exit_dx > 0) ? 1 : (exit_dx < 0 ? -1 : 0);
        const int sy = (exit_dy > 0) ? 1 : (exit_dy < 0 ? -1 : 0);
        if (sx != 0 || sy != 0) {
            const int nx = std::clamp(out_x_ + sx, 0, OutdoorSector::kGridWidth * OutdoorSector::kSize - 1);
            const int ny = std::clamp(out_y_ + sy, 0, OutdoorSector::kGridHeight * OutdoorSector::kSize - 1);
            if (!tables_.is_impassable(world_.world_outdoor_tile(nx, ny)) && !world_.find_outdoor_entrance(nx, ny)) {
                out_x_ = nx;
                out_y_ = ny;
            }
        }
    }
    mode_ = GameMode::Outdoors;
    update_explored();
    const auto* sec = world_.sector(out_x_ / OutdoorSector::kSize, out_y_ / OutdoorSector::kSize);
    log("Exited to " + (sec ? sec->name : std::string("Outdoors")) + ".");
}

bool Engine::read_outdoor_sign_at(int wx, int wy) {
    const auto* sec = world_.sector(wx / OutdoorSector::kSize, wy / OutdoorSector::kSize);
    if (!sec) return false;
    const int lx = wx % OutdoorSector::kSize, ly = wy % OutdoorSector::kSize;
    for (size_t i = 0; i < 8; ++i) {
        if ((sec->sign_locs[i].first != 0 || sec->sign_locs[i].second != 0) &&
            sec->sign_locs[i].first == lx && sec->sign_locs[i].second == ly) {
            const uint32_t base = 10000u + static_cast<uint32_t>(sec->grid_y * OutdoorSector::kGridWidth + sec->grid_x) * 100u;
            std::string txt;
            if (base + 20 + i <= 0xffff) txt = ne_.get_string_or(static_cast<uint16_t>(base + 20 + i));
            if (txt.empty() && base + i <= 0xffff) txt = ne_.get_string_or(static_cast<uint16_t>(base + i));
            show_popup("Road Sign", txt.empty() ? ("Road through " + sec->name + ".") : format_exile_text(txt));
            return true;
        }
    }
    return false;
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

void Engine::rest_and_camp() {
    if (combat_mode_ || find_nearest_visible_hostile(8) != nullptr) {
        log("Cannot camp with enemies nearby!");
        return;
    }
    const uint32_t food_cost = (party_pcs_[0].traits[4] || party_pcs_[1].traits[4] || party_pcs_[2].traits[4]) ? 4u : 6u;
    if (party_food_ < food_cost) {
        log("Need " + std::to_string(food_cost) + " food to camp.");
        return;
    }
    party_food_ -= food_cost;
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

    // Bespoke early-game town specials (Krizsan #0, Ghikra #41, Goblin Lair #44, Bandit Hideout #45)
    if (tid == 0 && sid == 3 && sdf(0, 3) == 0) {
        show_choice_popup("Krizsan Shrine",
                          "A quiet shrine to the surface sun glows warmly. Pause to pray for a blessing?",
                          "Pray (Y)", "Leave (N)", [this](bool yes) {
                              if (yes) {
                                  set_sdf(0, 3, 1);
                                  bless_turns_ += 15;
                                  for (auto& pc : party_pcs_) {
                                      if (pc.main_status == 1 && pc.cur_health > 0)
                                          pc.cur_health = pc.max_health;
                                  }
                                  if (sfx_enabled_) assets_.play_sound(kSfxHeal);
                                  log("The Krizsan shrine heals and blesses your party!");
                              }
                          });
        return;
    }
    if (tid == 41 && sid == 1 && sdf(41, 1) == 0) {
        set_sdf(41, 1, 1);
        for (auto& pc : party_pcs_) {
            if (pc.main_status == 1 && pc.cur_health > 0) pc.cur_sp = pc.max_sp;
        }
        if (sfx_enabled_) assets_.play_sound(kSfxMage);
        show_popup("Ghikra Crystal Spire", "The Vahnatai crystal hums with resonant energy, restoring your party's spell energy!");
        return;
    }
    if (tid == 44 && sid == 1 && sdf(44, 1) == 0) {
        set_sdf(44, 1, 1);
        party_gold_ += 75;
        if (sfx_enabled_) assets_.play_sound(kSfxLevelUp);
        show_popup("Goblin Lair Stash", "You discover the goblins' plundered cache (+75 gold) and clear their foothold!");
        return;
    }
    if (tid == 45 && sid == 1 && sdf(45, 1) == 0) {
        set_sdf(45, 1, 1);
        party_gold_ += 100;
        if (sfx_enabled_) assets_.play_sound(kSfxLevelUp);
        show_popup("Bandit Strongbox", "You recover stolen merchant coin from the bandits (+100 gold)!");
        return;
    }

    // Bespoke Plague Lair & Endgame Scripts (all 5 Valorim Plagues + Rentar-Ihrno Finale)
    if (tid == 21 && sid == 1 && sdf(210, 0) == 0) { // Fort Emergence briefing
        set_sdf(210, 0, 1);
        show_popup("Fort Emergence Command",
                   "Commander Anaximander briefs you: five devastating plagues threaten Valorim — Slimes near Krizsan, "
                   "Cockroaches near Shayder, Troglodytes & Giants near Sharimik, Golems near Lorelei, and an unseen "
                   "Vahnatai force menacing Gale. Check your Jobs journal anytime to track the plagues!");
        return;
    }
    if ((tid == 24 || tid == 25) && sid == 1 && sdf(210, 5) == 0) { // Tower of Magi
        set_sdf(210, 5, 1);
        for (auto& pc : party_pcs_) {
            if (pc.main_status == 1 && pc.cur_health > 0) pc.cur_sp = pc.max_sp;
        }
        if (sfx_enabled_) assets_.play_sound(kSfxMage);
        show_popup("Tower of Magi",
                   "The archmages attune your party to the surface leylines (full SP restored) and warn that the "
                   "plagues are engineered by a vengeful Vahnatai crystal-wright!");
        return;
    }
    if (tid == 23 && sid >= 1 && sdf(250, 0) == 0) { // Slime Pit (L2)
        show_choice_popup("Alien Slime Spawner",
                          "A pulsing alien pool of corrosive ooze churns before you, spawning endless slimes toward Krizsan. "
                          "Shatter the crystal conduit feeding it?",
                          "Destroy (Y)", "Wait (N)", [this](bool yes) {
                              if (yes) complete_plague(0);
                          });
        return;
    }
    if (tid == 27 && sid >= 1 && sdf(250, 1) == 0) { // Filth Factory (L2)
        show_choice_popup("Roach Breeding Vats",
                          "Towering vats of foul ichor hatch waves of giant cockroaches bound for Shayder. "
                          "Sabotage the breeding core?",
                          "Sabotage (Y)", "Wait (N)", [this](bool yes) {
                              if (yes) complete_plague(1);
                          });
        return;
    }
    if ((tid == 29 || tid == 31) && sid >= 1 && sdf(250, 2) == 0) { // Under Castle Troglo / Lower Caves of the Giants
        show_choice_popup("Warlord Sanctum",
                          "You uncover the Vahnatai war-beacon driving the Troglodytes and Giants to besiege Sharimik. "
                          "Smash the crystal beacon?",
                          "Smash (Y)", "Wait (N)", [this](bool yes) {
                              if (yes) complete_plague(2);
                          });
        return;
    }
    if ((tid == 63 || tid == 60) && sid >= 1 && sdf(250, 3) == 0) { // New Factory / Tower of Shifting Floors (L3)
        show_choice_popup("Golem Control Core",
                          "A blinding matrix of crystal gears animates the Golem legions marching on Lorelei. "
                          "Overload the control core?",
                          "Overload (Y)", "Wait (N)", [this](bool yes) {
                              if (yes) complete_plague(3);
                          });
        return;
    }
    if ((tid == 64 || tid == 38) && sid >= 1 && sdf(250, 4) == 0) { // Keep of Rentar-Ihrno (L2 / L1)
        show_choice_popup("Rentar-Ihrno's Crystal Engine",
                          "At the heart of the Keep stands Rentar-Ihrno's great vengeance crystal, channeling ruin across Valorim. "
                          "Strike the crystal and end the plagues forever?",
                          "Strike! (Y)", "Step Back (N)", [this](bool yes) {
                              if (yes) complete_plague(4);
                          });
        return;
    }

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
            // Unequip any existing item in the same slot variety (unless cursed!)
            for (auto& other : pc.items) {
                if (other.variety == it.variety && other.equipped) {
                    if (other.cursed && !noclip_) {
                        log(other.display_name() + " is cursed and cannot be removed!");
                        return;
                    }
                    other.equipped = false;
                }
            }
            it.equipped = true;
            if (sfx_enabled_) assets_.play_sound(1);
            log(pc.name + " equips " + nm + (it.cursed ? " (CURSED!)" : "") + ".");
        } else {
            if (it.cursed && !noclip_) {
                log(nm + " is cursed! Cast Remove Curse first.");
                return;
            }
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
    if (pc.items[item_idx].equipped && pc.items[item_idx].cursed && !noclip_) {
        log("Cannot drop a cursed equipped item!");
        return;
    }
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
    if (src.items[item_idx].equipped && src.items[item_idx].cursed && !noclip_) {
        log("Cannot give away a cursed equipped item!");
        return;
    }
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

void Engine::enchant_item(size_t item_idx) {
    auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    if (item_idx >= pc.items.size()) return;
    auto& it = pc.items[item_idx];
    if (!is_equippable(it.variety)) {
        log("Only weapons and armor can be enchanted.");
        return;
    }
    if (it.bonus >= 3) {
        log(it.display_name() + " is already maximally enchanted (+3).");
        return;
    }
    const uint32_t cost = static_cast<uint32_t>(150 * (std::max<int>(0, it.bonus) + 1));
    if (party_gold_ < cost) {
        log("Need " + std::to_string(cost) + " gold to enchant.");
        return;
    }
    party_gold_ -= cost;
    it.bonus = static_cast<int8_t>(it.bonus + 1);
    it.identified = true;
    it.cursed = false;
    if (sfx_enabled_) assets_.play_sound(kSfxMage);
    log("Enchanted " + it.display_name() + " to +" + std::to_string(it.bonus) + " (-" + std::to_string(cost) + "g)!");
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
    if (noclip_ || flying_turns_ > 0) return;
    const uint8_t tile = current_tile(x, y);
    if (tile == 75 || tile == 76 || tile == 207) { // Lava / Fire Pit
        if (firewalk_turns_ > 0) return;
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
    const int roll = static_cast<int>(rng_() % 20) + 1 + pc.skills[14] * 2 + pc.skills[1] / 2 + (pc.traits[3] ? 4 : 0);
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
        if (flying_turns_ > 0) --flying_turns_;
        if (stealth_turns_ > 0) --stealth_turns_;
        if (firewalk_turns_ > 0) --firewalk_turns_;
        if (detect_life_turns_ > 0) --detect_life_turns_;
        step_outdoor_creatures();
        return;
    }
    party_age_ += 1;
    if (light_level_ > 0 && mode_ == GameMode::Town) --light_level_;
    if (bless_turns_ > 0) --bless_turns_;
    if (flying_turns_ > 0) --flying_turns_;
    if (stealth_turns_ > 0) --stealth_turns_;
    if (firewalk_turns_ > 0) --firewalk_turns_;
    if (detect_life_turns_ > 0) --detect_life_turns_;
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
            if (in_boat_ > 0) {
                // Shoreline boat-to-town entry: park boat safely on current water tile
                dismount_vehicle();
            }
            int dir = 0;
            if (std::abs(dx) >= std::abs(dy)) dir = (dx > 0) ? 3 : 1;
            else dir = (dy > 0) ? 0 : 2;
            out_x_ = nx;
            out_y_ = ny;
            enter_town(*dest_town, dir);
            return;
        }

        if (read_outdoor_sign_at(nx, ny)) {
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
        } else if (flying_turns_ > 0) {
            if (!noclip_ && tables_.is_solid_wall(tile)) {
                log("Blocked: " + terrain_name(tile));
                return;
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
            exit_town(dx, dy);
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
            } else if (flying_turns_ > 0 && !tables_.is_solid_wall(tile)) {
                // flying over water/pits/obstacles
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

} // namespace e3
