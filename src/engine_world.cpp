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
    const std::string what = object_at(x, y, kCrate) ? "Crate" : (object_at(x, y, kBarrel) ? "Barrel" : terrain_name(current_tile(x, y)));
    if (container_.item_indices.empty()) {
        log("The " + what + " is empty.");
        return;
    }
    talk_.active = popup_.active = spells_.active = shop_.active = charsheet_.active = false;
    container_.active = true;
    container_.x = x;
    container_.y = y;
    container_.title = what;
}

// FUN_1070_2bbe (item pickup, Code15): gold (variety 3) adds the word
// at item bytes 2..3 to the party's gold, capped at 3000; food (variety 11)
// adds that word to the food.
uint32_t Engine::gold_food_amount(const PcItem& it) {
    int amt = static_cast<int16_t>(it.raw[2] | (it.raw[3] << 8));
    if (it.variety == 3 && amt > 3000) amt = 3000;
    return static_cast<uint32_t>(std::max(0, amt));
}

void Engine::take_container_item(size_t list_pos) {
    if (list_pos >= container_.item_indices.size()) return;
    const size_t idx = container_.item_indices[list_pos];
    if (idx >= town_items_.size()) { container_.active = false; return; }
    auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    const auto it = town_items_[idx];
    const std::string nm = it.full_name.empty() ? it.short_name : it.full_name;
    if (it.variety == 3) {
        const uint32_t amt = gold_food_amount(it);
        party_gold_ += amt;
        log("Took " + std::to_string(amt) + " gold.");
    } else if (it.variety == 11) {
        const uint32_t amt = gold_food_amount(it);
        party_food_ += amt;
        log("Took " + std::to_string(amt) + " food.");
    } else {
        PcItem picked = it;
        picked.equipped = false;
        picked.contained = false;
        if (!pc_give_item(selected_pc_, std::move(picked), true)) return;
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
    const int skill = pc.skills[15] * 2 + pc.skills[1] / 2 + pick_bonus + (pc.traits[4] ? 4 : 0); // Nimble Fingers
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
        if (is_container(tile) || object_at(nx, ny, kCrate | kBarrel)) { // FUN_1080_0a87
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
    OutdoorWanderingGroup g;
    g.monst = oc.monst;
    begin_fight(g, group_idx, "Ambush: " + monster_name(lead));
}

// Places a group's creatures in the fight arena, from row `row` down.
void Engine::spawn_fight_group(const OutdoorWanderingGroup& oc, int row) {
    const size_t first = active_creatures_.size();
    const size_t cap = first + 10;
    int spawned = 0;
    for (uint8_t sp : oc.monst) {
        if (sp == 0 || sp >= 200) continue;
        const int count = (spawned < 2) ? (1 + static_cast<int>(rng_() % 2)) : 1;
        for (int k = 0; k < count && active_creatures_.size() < cap; ++k) {
            TownCreature tc;
            tc.species = sp;
            tc.attitude = 1;
            tc.x = static_cast<uint8_t>(13 + (spawned % 6) * 1 + static_cast<int>(rng_() % 2));
            tc.y = static_cast<uint8_t>(std::clamp(row + (spawned / 5) * 2, 1, 30));
            tc.mobile = 1;
            tc.active = true;
            active_creatures_.push_back(tc);
            ++spawned;
        }
    }
    for (size_t i = first; i < active_creatures_.size(); ++i) {
        auto& c = active_creatures_[i];
        c.max_hp = tables_.monster_max_hp(c.species);
        c.hp = c.max_hp;
    }
}

void Engine::begin_fight(const OutdoorWanderingGroup& oc, int group_idx, const std::string& title) {
    const uint8_t lead = oc.lead_species();
    if (lead == 0) return;
    if (encounter_.active) { // another wave from the same special (FUN_10c0_443a again): it joins the fight
        if (active_creatures_.size() >= 30) return;
        spawn_fight_group(oc, 4 + static_cast<int>(rng_() % 4));
        log(monster_name(lead) + " band joins the fight!");
        return;
    }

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
    objects_.fill(0);
    vfx_.clear();
    floats_.clear();
    talk_.active = popup_.active = spells_.active = shop_.active = charsheet_.active = container_.active = false;

    spawn_fight_group(oc, 10);

    encounter_.active = true;
    encounter_.group_idx = group_idx;
    encounter_.return_x = out_x_;
    encounter_.return_y = out_y_;
    encounter_.title = title;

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
    objects_.fill(0);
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




void Engine::enter_town(int town_id, int enter_dir, int at_x, int at_y) {
    town_id = plague_town(town_id);
    const auto* t = world_.town(town_id);
    if (!t) return;
    if (mode_ == GameMode::Town && !encounter_.active) remember_current_town();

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
    alchemy_.active = false;
    item_info_.active = false;
    save_menu_.active = false;
    spell_shop_.active = false;
    targeting_.active = false;
    encounter_.active = false;
    combat_mode_ = false;
    town_hostile_ = false;
    // A town with no remembered slot starts with every special live again.
    if (town_memory_.slot_of(town_id) < 0) specials::forget_town(town_id, spent_specials_);
    fields_.clear();
    vfx_.clear();
    floats_.clear();
    town_id_ = town_id;
    mode_ = GameMode::Town;
    town_terrain_ = t->terrain;
    bool hostile = false;
    if (restore_town_creatures(*t, active_creatures_, hostile)) {
        town_hostile_ = hostile;
        apply_creature_start_rules(active_creatures_, *t, true);
    } else {
        active_creatures_ = t->creatures;
        apply_creature_start_rules(active_creatures_, *t, false);
    }
    init_creature_hp();
    town_items_.clear();
    for (const auto& pi : t->preset_items) {
        if (pi.item_code > 0 && static_cast<size_t>(pi.item_code) < tables_.master_items.size()) {
            PcItem it = make_pc_item(pi.item_code);
            it.x = pi.x;
            it.y = pi.y;
            it.contained = (pi.contained != 0);
            it.property = (pi.property != 0);
            if (pi.charges > 0) it.charges = pi.charges;
            // FUN_10d8_0107: a gold or food preset's amount is the word at item bytes 2..3.
            if ((it.variety == 3 || it.variety == 11) && pi.amount >= 0) {
                it.raw[2] = static_cast<uint8_t>(pi.amount & 0xff);
                it.raw[3] = static_cast<uint8_t>((pi.amount >> 8) & 0xff);
                it.item_level = it.raw[2];
            }
            town_items_.push_back(std::move(it));
        }
    }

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
    if (at_x >= 0 && at_y >= 0 && at_x < t->size && at_y < t->size) {
        sx = at_x;
        sy = at_y;
    }
    town_x_ = sx;
    town_y_ = sy;
    load_town_objects(*t);
    town_explored_.assign(static_cast<size_t>(t->size * t->size), 0);
    update_explored();

    log("Entered " + town_name(town_id_) + (t->lighting_type > 0 ? " (Dark)." : "."));
}

void Engine::exit_town(int exit_dx, int exit_dy) {
    if (encounter_.active) {
        end_outdoor_encounter(false);
        return;
    }
    talk_.active = false;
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
    remember_current_town(); // before the fields go: the slot keeps webs and quickfire
    fields_.clear();
    objects_.fill(0);
    vfx_.clear();
    floats_.clear();
    if (pending_exit_pos_) {
        out_x_ = pending_exit_pos_->first;
        out_y_ = pending_exit_pos_->second;
        pending_exit_pos_.reset();
    } else if (auto pos = world_.find_entrance_for_town(town_id_)) {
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
        if (has_field_kind(tx, ty, 1)) msg += " — Web"; // 10d0:3270 on
        if (object_at(tx, ty, kCrate)) msg += " — Crate";
        if (object_at(tx, ty, kBarrel)) msg += " — Barrel";
        if (object_at(tx, ty, kFireBarrier | kForceBarrier)) msg += " — Magic Barrier";
        if (has_field_kind(tx, ty, 7)) msg += " — Quickfire";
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
    const uint32_t food_cost = (party_pcs_[0].traits[5] || party_pcs_[1].traits[5] || party_pcs_[2].traits[5]) ? 4u : 6u; // Cave Lore
    if (party_food_ < food_cost) {
        log("Need " + std::to_string(food_cost) + " food to camp.");
        return;
    }
    party_food_ -= food_cost;
    party_age_ += 500;
    for (auto& pc : party_pcs_) {
        if (pc.main_status == 1) {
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
    // Ids without a ported handler belong to per-town functions in EXILE3.EXE
    // that aren't ported yet (see docs/specials.md); they do nothing.
    run_ported_town_special(tid, sid);
}

void Engine::run_outdoor_special(int gx, int gy, int sid) {
    run_ported_outdoor_special(gy * OutdoorSector::kGridWidth + gx, sid);
}

bool Engine::show_special_text(const specials::Resolution& r, const std::string& title) {
    std::string body = ne_.get_string_or(static_cast<uint16_t>(specials::text_id(r.list, r.idx1)));
    if (r.kind == specials::Kind::DoubleMessage) {
        const std::string second =
            ne_.get_string_or(static_cast<uint16_t>(specials::text_id(r.list, r.idx2)));
        if (!second.empty()) body += (body.empty() ? "" : "\n\n") + second;
    }
    if (body.empty()) return false;
    show_popup(title, format_exile_text(body));
    return true;
}

// Town exit (Code28, FUN_10d8_0107 at 10d8:0b..): the town keeps its slot or
// takes the next one; the town that loses a slot forgets its erased specials.
// The town's whole creature block (town data 1160:0x1427, 0x1594 bytes) is
// copied to party + 0x1416 + slot * 0x1594: 60 creature records of 0x5c bytes,
// then the town number (+ 0x1590, the word at 0x29a6 + slot * 0x1594) and the
// town-hostile flag (+ 0x1592, set by FUN_1070_23b9).
void Engine::remember_current_town() {
    const int evicted = town_memory_.remember(town_id_);
    if (evicted >= 0 && evicted != town_id_) specials::forget_town(evicted, spent_specials_);
    const int slot = town_memory_.slot_of(town_id_);
    if (slot < 0) return;
    save_town_creatures_to_slot(slot, town_id_);
    uint8_t* grid = base_town_setup_.data() + static_cast<size_t>(slot) * specials::kMiscBytes;
    std::fill_n(grid, specials::kMiscBytes, uint8_t{0});
    write_object_grid(grid);
    base_remembered_towns_[static_cast<size_t>(slot)] = static_cast<int16_t>(town_id_);
}

namespace {
constexpr size_t kSlotBase = 0x1416;
constexpr size_t kSlotSize = 0x1594;
constexpr size_t kCreatureSize = 0x5c;
void put16(uint8_t* p, int v) {
    p[0] = static_cast<uint8_t>(v & 0xff);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xff);
}
int get16(const uint8_t* p) { return static_cast<int16_t>(p[0] | (p[1] << 8)); }
} // namespace

// FUN_1090_0000(species): the 0x44-byte monster record kept at creature + 7,
// built from the Data39 columns (200 bytes or 200 words each).
void Engine::build_monster_record(uint8_t sp, uint8_t* r) const {
    std::memset(r, 0, 0x44);
    const auto& d = tables_.data39;
    if (sp >= 200 || d.size() < 0x15e0) return;
    auto b = [&](size_t off) { return d[off + sp]; };
    auto w = [&](size_t off) { return static_cast<int>(static_cast<int16_t>(d[off + sp * 2] | (d[off + sp * 2 + 1] << 8))); };
    const int level = b(0);
    int health = w(0xc8);
    if (pbyte(0xc7f) != 0) health /= 2; // party + 0xc7f halves monster health
    r[0] = sp;
    r[1] = static_cast<uint8_t>(level);
    put16(r + 2, health);
    put16(r + 4, health);
    int mp = 0;
    if (b(0xbb8) != 0 || b(0xc80) != 0) mp = (sp >= 0xb1 ? 16 : 8) * level;
    put16(r + 6, mp);
    put16(r + 8, mp);
    r[0x0a] = b(0x258);
    r[0x0b] = b(0x320);
    put16(r + 0x0c, w(0x3e8));
    put16(r + 0x0e, w(0x578));
    put16(r + 0x10, w(0x708));
    r[0x12] = b(0x898);
    r[0x13] = b(0x960);
    r[0x14] = b(0xa28);
    r[0x15] = b(0xaf0);
    r[0x17] = b(0xbb8);
    r[0x18] = b(0xc80);
    r[0x19] = b(0xd48);
    r[0x1a] = b(0xed8);
    r[0x1b] = b(0xfa0);
    int morale = level * 10;
    if (level >= 20) morale += (level - 20) * 10;
    put16(r + 0x1c, morale);
    put16(r + 0x1e, morale);
    r[0x20] = b(0xe10);
    r[0x21] = b(0x1068);
    // + 0x22: 15 status words, all 0; + 0x40: 0
    uint8_t imm = 0;
    if (b(0x12c0) == 1) imm |= 0x01;
    if (b(0x12c0) == 2) imm |= 0x02;
    if (b(0x1388) == 1) imm |= 0x04;
    if (b(0x1388) == 2) imm |= 0x08;
    if (b(0x1450) == 1) imm |= 0x10;
    if (b(0x1450) == 2) imm |= 0x20;
    if (b(0x1518) == 1) imm |= 0x40;
    if (b(0x1518) == 2) imm |= 0x80;
    r[0x41] = imm;
    r[0x42] = b(0x1130);
    r[0x43] = b(0x11f8);
}

// Writes the live creatures in the EXE's creature_data layout:
//   + 0 active, + 2 attitude, + 4 species, + 5/6 location, + 7 monster record
//   (+ 9 health, + 0xb maximum), + 0x4b mobile, + 0x4c summoned,
//   + 0x4e the 14-byte creature start record (words little-endian).
void Engine::save_town_creatures_to_slot(int slot, int tid) {
    if (slot < 0 || slot >= 4) return;
    const size_t base = kSlotBase + static_cast<size_t>(slot) * kSlotSize;
    if (base + kSlotSize > party_rec_.size()) return;
    uint8_t* blk = party_rec_.data() + base;
    std::memset(blk, 0, kSlotSize);
    const auto* town = world_.town(tid);
    std::array<bool, 60> used{};
    std::vector<std::pair<const TownCreature*, size_t>> placed;
    for (const auto& c : active_creatures_) { // start creatures keep their index
        if (!c.active || c.species == 0 || c.start_idx < 0 || c.start_idx >= 60) continue;
        if (used[static_cast<size_t>(c.start_idx)]) continue;
        used[static_cast<size_t>(c.start_idx)] = true;
        placed.emplace_back(&c, static_cast<size_t>(c.start_idx));
    }
    size_t next = 0;
    for (const auto& c : active_creatures_) { // the rest (wanderers) take free records
        if (!c.active || c.species == 0) continue;
        if (c.start_idx >= 0 && c.start_idx < 60 && placed.end() != std::find_if(placed.begin(), placed.end(), [&](const auto& e) { return e.first == &c; })) continue;
        while (next < 60 && used[next]) ++next;
        if (next >= 60) break;
        used[next] = true;
        placed.emplace_back(&c, next);
    }
    for (const auto& [cp, idx] : placed) {
        const TownCreature& c = *cp;
        uint8_t* p = blk + idx * kCreatureSize;
        put16(p + 0, 1);
        put16(p + 2, c.attitude);
        p[4] = c.species;
        p[5] = c.x;
        p[6] = c.y;
        build_monster_record(c.species, p + 7);
        put16(p + 9, c.hp);
        put16(p + 0x0b, c.max_hp);
        p[0x4b] = c.mobile;
        put16(p + 0x4c, c.summoned);
        const TownCreature* st = nullptr;
        if (town && c.start_idx >= 0) {
            for (const auto& s : town->creatures) if (s.start_idx == c.start_idx) { st = &s; break; }
        }
        const TownCreature& s = st ? *st : c;
        uint8_t* q = p + 0x4e;
        q[0] = s.species;
        q[1] = s.attitude;
        q[2] = s.x;
        q[3] = s.y;
        q[4] = s.mobile;
        q[5] = c.time_flag;
        q[6] = c.alt_species;
        q[7] = c.facial_pic;
        q[8] = c.group;
        q[9] = c.kill_flag;
        put16(q + 10, c.monster_time);
        put16(q + 12, c.personality);
    }
    put16(blk + 0x1590, tid);
    blk[0x1592] = town_hostile_ ? 1 : 0;
}

// FUN_10d8_0107 (Code28.c:138-176) entering a town that holds a slot: the
// slot's creatures come back instead of the town's start list. A creature
// is dropped if its saved location is outside the town rectangle
// (FUN_1080_02e9) or it was summoned; the rest return to their start
// location (the town's start record for that index) with full health, and
// time flags 4..6 are checked again. The town-hostile flag comes back too.
bool Engine::restore_town_creatures(const Town& t, std::vector<TownCreature>& out, bool& hostile) const {
    const int slot = town_memory_.slot_of(t.id);
    if (slot < 0) return false;
    const size_t base = kSlotBase + static_cast<size_t>(slot) * kSlotSize;
    if (base + kSlotSize > party_rec_.size()) return false;
    const uint8_t* blk = party_rec_.data() + base;
    if (get16(blk + 0x1590) != t.id) return false;
    out.clear();
    for (size_t m = 0; m < 60; ++m) {
        const uint8_t* p = blk + m * kCreatureSize;
        if (get16(p) <= 0 || p[4] == 0) continue;
        if (t.is_out_of_bounds(p[5], p[6])) continue;
        if (get16(p + 0x4c) > 0) continue;
        TownCreature c;
        c.active = true;
        c.attitude = static_cast<uint8_t>(get16(p + 2));
        c.species = p[4];
        c.mobile = p[0x4b];
        c.start_idx = static_cast<int>(m);
        c.save_slot = static_cast<int>(m);
        const uint8_t* q = p + 0x4e;
        c.time_flag = q[5];
        c.alt_species = q[6];
        c.facial_pic = q[7];
        c.group = q[8];
        c.kill_flag = q[9];
        c.monster_time = static_cast<int16_t>(get16(q + 10));
        c.personality = static_cast<uint16_t>(get16(q + 12));
        c.x = c.y = 0; // the town's start table entry for this index
        for (const auto& s : t.creatures) {
            if (s.start_idx == static_cast<int>(m)) { c.x = s.x; c.y = s.y; break; }
        }
        if (c.time_flag > 3 && c.time_flag < 7) {
            if (static_cast<int>((party_age_ / 1000) % 3) + 4 != c.time_flag) continue;
            c.time_flag = 0;
        }
        out.push_back(c);
    }
    hostile = blk[0x1592] != 0;
    return true;
}

void Engine::update_outdoor_view_corner() {
    int cx = std::clamp(static_cast<int>(base_out_c_x_), 0, OutdoorSector::kGridWidth - 2);
    int cy = std::clamp(static_cast<int>(base_out_c_y_), 0, OutdoorSector::kGridHeight - 2);
    const int lx = out_x_ - cx * OutdoorSector::kSize;
    const int ly = out_y_ - cy * OutdoorSector::kSize;
    // FUN_1010_7169 (1010:7232..72e7), with the new view-local position:
    //   x < 6 and 0 < cx < 7 -> west (FUN_1040_2621); x > 90 and cx < 5 -> east;
    //   y < 6 and cy > 0 -> north; y > 90 and cy < 8 -> south.
    // The shareware EXE refuses to go north while cy < 6 unless registered
    // (DAT_1178_3d3c); the engine plays the registered game.
    // (A position outside the view, after a teleport, recentres it.)
    if (lx < 0 || lx >= 2 * OutdoorSector::kSize) {
        cx = std::clamp(out_x_ / OutdoorSector::kSize, 0, OutdoorSector::kGridWidth - 2);
    } else if (lx < 6 && cx > 0 && cx < 7) {
        --cx;
    } else if (lx > 90 && cx < 5) {
        ++cx;
    }
    if (ly < 0 || ly >= 2 * OutdoorSector::kSize) {
        cy = std::clamp(out_y_ / OutdoorSector::kSize, 0, OutdoorSector::kGridHeight - 2);
    } else if (ly < 6 && cy > 0) {
        --cy;
    } else if (ly > 90 && cy < 8) {
        ++cy;
    }
    const int old_cx = static_cast<int>(base_out_c_x_);
    const int old_cy = static_cast<int>(base_out_c_y_);
    base_out_c_x_ = static_cast<uint8_t>(cx);
    base_out_c_y_ = static_cast<uint8_t>(cy);
    party_rec_[0x12e2] = base_out_c_x_;
    party_rec_[0x12e3] = base_out_c_y_;
    const int dcx = cx - old_cx;
    const int dcy = cy - old_cy;
    if (dcx != 0 || dcy != 0) {
        std::array<uint8_t, 96 * 96> shifted{};
        for (int rx = 0; rx < 96; ++rx) {
            const int nrx = rx - dcx * OutdoorSector::kSize;
            if (nrx < 0 || nrx >= 96) continue;
            for (int ry = 0; ry < 96; ++ry) {
                const int nry = ry - dcy * OutdoorSector::kSize;
                if (nry < 0 || nry >= 96) continue;
                shifted[static_cast<size_t>(nrx * 96 + nry)] = out_explored_[static_cast<size_t>(rx * 96 + ry)];
            }
        }
        out_explored_ = shifted;
    }
}

void Engine::check_special_encounter(int x, int y) {
    const bool in_town = (mode_ == GameMode::Town);
    if (in_town && !encounter_.active) {
        const auto* t = world_.town(town_id_);
        if (!t) return;
        const uint32_t key = specials::spent_key(true, town_id_, x, y);
        if (spent_specials_.count(key)) return;
        const int sid = t->find_special_id(x, y);
        if (sid <= 0) return;
        const auto r = specials::resolve_town(town_id_, sid, stuff_done_);
        if (r.kind == specials::Kind::Message || r.kind == specials::Kind::DoubleMessage) {
            if (show_special_text(r, town_name(town_id_)) &&
                specials::is_one_shot(true, combat_mode_, current_tile(x, y))) {
                spent_specials_.insert(key);
            }
        } else if (r.kind == specials::Kind::Scripted) {
            show_help_tip(54, 0); // FUN_1008_38d6(0x36, 0, 0) in FUN_10c0_0000
            run_town_special(town_id_, sid);
        }
    } else if (mode_ == GameMode::Outdoors) {
        const int gx = x / OutdoorSector::kSize, gy = y / OutdoorSector::kSize;
        const auto* s = world_.sector(gx, gy);
        if (!s) return;
        const int sector = gy * OutdoorSector::kGridWidth + gx;
        const int lx = x % OutdoorSector::kSize, ly = y % OutdoorSector::kSize;
        const uint32_t key = specials::spent_key(false, sector, lx, ly);
        if (spent_specials_.count(key)) return;
        const int sid = s->find_special_id(lx, ly);
        if (sid <= 0) return;
        const auto r = specials::resolve_outdoor(sector, sid);
        if (r.kind == specials::Kind::Message || r.kind == specials::Kind::DoubleMessage) {
            if (show_special_text(r, s->name.empty() ? "Encounter" : s->name) &&
                specials::is_one_shot(false, combat_mode_, s->tile_at(lx, ly))) {
                spent_specials_.insert(key);
            }
        } else if (r.kind == specials::Kind::Scripted) {
            show_help_tip(54, 0); // FUN_1008_38d6(0x36, 0, 0) in FUN_10c0_0c97
            run_outdoor_special(gx, gy, sid);
        }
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
        if (has_field_kind(nx, ny, 1)) { // FUN_10c0_3ece
            log("  You clear the webs.");
            erase_fields_at(nx, ny, true);
            return;
        }
        if (object_at(nx, ny, kCrate | kBarrel)) {
            open_container(nx, ny);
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
    if (it.variety == 11) { // Food (variety 4 is a bow)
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
            const uint32_t amt = gold_food_amount(it);
            party_gold_ += amt;
            log("Picked up " + std::to_string(amt) + " gold.");
        } else if (it.variety == 11) { // Food
            const uint32_t amt = gold_food_amount(it);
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

// FUN_1010_10b7, menu command 1000 (1010:35b1): Alchemy needs town mode (1),
// so neither outdoors nor in combat.
void Engine::open_alchemy() {
    if (mode_ != GameMode::Town || combat_mode_) {
        log("Alchemy: Only in town.");
        return;
    }
    talk_.active = popup_.active = spells_.active = shop_.active = charsheet_.active = container_.active = item_info_.active = false;
    alchemy_.active = true;
}

// FUN_10b0_8d45: a recipe's button is enabled when the party knows it (party
// + 0x831e) and the PC's Alchemy (skill 12) is at least Data48 + 0x316a[r].
bool Engine::alchemy_can_brew(int recipe) const {
    if (recipe < 0 || recipe >= 17) return false;
    const auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    return alchemy_known(recipe) && pc.skills[12] >= tables_.alchemy_skill[static_cast<size_t>(recipe)];
}

// FUN_10b0_88f4: brew recipe `recipe` with the selected PC.
void Engine::brew_recipe(int recipe) {
    if (recipe < 0 || recipe >= 17) return;
    if (!alchemy_can_brew(recipe) && !noclip_) return; // the dialog's button is disabled
    auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    if (pc.main_status != 1) return; // FUN_1070_3479 only offers living PCs
    const size_t r = static_cast<size_t>(recipe);
    const int ing1 = tables_.alchemy_ingredient1[r], ing2 = tables_.alchemy_ingredient2[r];

    // FUN_1070_0a5f: a free slot is needed before anything is used up.
    if (pc.items.size() >= 24) {
        log("Alchemy: Can't carry another item.");
        return;
    }
    // FUN_1070_06f4: the first slot holding an item whose byte 10 is the herb.
    auto find = [&pc](int cls) {
        for (size_t i = 0; i < pc.items.size(); ++i)
            if (pc.items[i].variety != 0 && pc.items[i].raw[10] == cls) return static_cast<int>(i);
        return 24;
    };
    const int s1 = find(ing1);
    const int s2 = ing2 > 0 ? find(ing2) : 24;
    if (s1 == 24 || (ing2 > 0 && s2 == 24)) {
        log("Alchemy: Don't have ingredients.");
        return;
    }
    if (sfx_enabled_) assets_.play_sound(8);
    // FUN_1070_0ceb: one charge off the slot, removing the item at 0 charges.
    // The second herb is taken by the slot number found before the first was
    // used, so when the first herb goes away and sat before the second, the
    // charge comes off whatever moved into that slot (as in the EXE).
    auto use_charge = [&pc](int slot) {
        if (slot < 0 || static_cast<size_t>(slot) >= pc.items.size()) return;
        auto& it = pc.items[static_cast<size_t>(slot)];
        if (it.raw[7] == 0) return;
        it.raw[7] = static_cast<uint8_t>(it.raw[7] - 1);
        it.charges = it.raw[7];
        if (it.raw[7] == 0) pc.items.erase(pc.items.begin() + slot);
    };
    use_charge(s1);
    if (ing2 > 0) use_charge(s2);

    const int over = pc.skills[12] - tables_.alchemy_skill[r];
    const int fail = tables_.alchemy_fail[static_cast<size_t>(std::clamp(over, 0, 19))];
    const int roll = get_ran(1, 0, 100);
    if (fail > roll) {
        log("Alchemy: Failed.");
        get_ran(1, 0, 1); // rolled and thrown away
        if (sfx_enabled_) assets_.play_sound(0x29);
        return;
    }
    // FUN_1068_0045 builds the product; it is marked identified, gets one more
    // charge at 5 over the skill needed and another at 11, and a potion's
    // graphic moves up by 0..2.
    ItemRecord rec = master_item_record(tables_.alchemy_product[r]);
    rec[15] = 1;
    if (over >= 5) ++rec[7];
    if (over >= 11) ++rec[7];
    if (static_cast<int16_t>(rec[0] | (rec[1] << 8)) == 7) rec[9] = static_cast<uint8_t>(rec[9] + get_ran(1, 0, 2));
    // FUN_1070_01d1 (no message): checks alive, free slot, and carry weight.
    if (!pc_give_item(selected_pc_, decode_item_record(rec.data()), false)) {
        log("No room in inventory.");
        return;
    }
    log("Alchemy: Successful.");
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
    PcItem moved = src.items[item_idx];
    moved.equipped = false;
    const std::string nm = moved.display_name();
    if (!pc_give_item(dest_pc, std::move(moved), true)) return;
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
    if (it.cursed) {
        it.cursed = false;
        it.ability = 0;
        it.raw[10] = 0;
    }
    it.raw[17] = 1; // magic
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
        // Fire damage through FUN_10b0_9676 (kind 1), as the EXE's lava
        // (1010:5c8a, FUN_10b0_958e(get_ran(..), 1)); the amount is the engine's.
        if (combat_mode_) {
            damage_pc(selected_pc_, dmg, 1);
        } else {
            for (int i = 0; i < 6; ++i) damage_pc(i, dmg, 1);
        }
        if (sfx_enabled_) assets_.play_sound(kSfxFire);
        if (mode_ == GameMode::Town) spawn_burst(x, y, 13, 180);
        log("Ouch! The scorching heat deals " + std::to_string(dmg) + " damage!");
        check_party_wipe();
    } else if (tile == 88 || tile == 90) { // Swamp
        if (rng_() % 4 == 0) {
            auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
            if (pc.main_status == 1) {
                pc.status[2] = static_cast<int16_t>(std::min<int>(8, pc.status[2] + 2));
                log("The noxious swamp poisons " + pc.name + "!");
            }
        }
    } else if (tile == 226) { // Pit
        const int dmg = 3 + static_cast<int>(rng_() % 5);
        auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
        if (pc.main_status == 1) {
            log(pc.name + " stumbles into a pit!");
            damage_pc(selected_pc_, dmg, 0);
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
    const int roll = static_cast<int>(rng_() % 20) + 1 + pc.skills[14] * 2 + pc.skills[1] / 2 + (pc.traits[4] ? 4 : 0); // Nimble Fingers
    if (noclip_ || roll >= 15) {
        if (sfx_enabled_) assets_.play_sound(kSfxClick);
        log(pc.name + " spots and disarms a trap!");
        return true;
    }
    const int dmg = 6 + static_cast<int>(rng_() % 9);
    damage_pc(selected_pc_, dmg, 0);
    if (rng_() % 2 == 0) pc.status[2] = static_cast<int16_t>(std::min<int>(8, pc.status[2] + 3));
    if (sfx_enabled_) assets_.play_sound(kSfxFire);
    spawn_burst(x, y, 13, 200);
    log("TRAP! " + pc.name + " triggers a trap (-" + std::to_string(dmg) + " HP)!");
    check_party_wipe();
    return false;
}

void Engine::advance_turn() {
    const int old_day = current_day();
    if (mode_ == GameMode::Outdoors) {
        { // FUN_1010_5889: outdoors the age moves to the next multiple of 10 (5 on horseback)
            const uint32_t step = (in_horse_ > 0) ? 5u : 10u;
            party_age_ = party_age_ - party_age_ % step + step;
        }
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
        check_new_day(old_day);
        check_merchant_restock();
        step_outdoor_creatures();
        return;
    }
    party_age_ += 1;
    check_new_day(old_day);
    check_merchant_restock();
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
        prev_out_pos_ = {out_x_, out_y_};
        out_x_ = nx;
        out_y_ = ny;
        update_outdoor_view_corner();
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
                    if (mode_ == GameMode::Town) consume_ap(4); // FUN_10b0_a346(4)
                } else {
                    start_talk(*m);
                }
                return;
            }
            if (combat_mode_ && pc_at_combat(cx, cy) != -1 && pc_at_combat(cx, cy) != selected_pc_) {
                return;
            }
            // FUN_10c0_0c97: the square's fields, then its barrier, crate and
            // barrel, all before its terrain.
            party_enter_fields(cx, cy);
            if (mode_ != GameMode::Town) return;
            if (combat_mode_ && party_pcs_[static_cast<size_t>(selected_pc_)].main_status != 1) {
                combat_pcs_[static_cast<size_t>(selected_pc_)].ap = 0;
                next_combat_pc();
                return;
            }
            if (force_barrier_at(cx, cy)) {
                log("  Magic barrier!");
                return;
            }
            party_push_objects(cur_x, cur_y, cx, cy);
            if (try_bump_terrain(cx, cy)) {
                consume_ap(1);
                return;
            }
            const uint8_t tile = current_tile(cx, cy);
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

// FUN_1080_0459 in mode 0: the obscurity of the squares between two points,
// summed along the whole line (endpoints excluded; the engine's line walk).
int Engine::sight_obscurity_sum(int x0, int y0, int x1, int y1) const {
    const int dx = x1 - x0;
    const int dy = y1 - y0;
    const int steps = std::max(std::abs(dx), std::abs(dy));
    int obs = 0;
    for (int i = 1; i < steps; ++i) {
        const int sx = x0 + static_cast<int>(std::lround(static_cast<double>(dx * i) / steps));
        const int sy = y0 + static_cast<int>(std::lround(static_cast<double>(dy * i) / steps));
        obs += square_obscurity(sx, sy);
    }
    return obs;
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
        obs += square_obscurity(sx, sy);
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
