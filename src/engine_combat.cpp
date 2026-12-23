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

void Engine::add_field(int x, int y, int row, int col, int turns, int kind) {
    if (kind == 7 && !has_field_kind(x, y, 7)) { make_quickfire(x, y, turns); return; }
    if (!objects_allow_field(x, y, kind, row, col)) return;
    if (kind == 3) erase_fields_at(x, y, true); // a force wall takes the web (1038:095a)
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
    std::vector<FloorField> to_spawn;
    int quickfire_count = 0;
    for (const auto& f : fields_) {
        if (f.kind == 7) ++quickfire_count;
    }
    const int dim = (mode_ == GameMode::Town) ? town_dim() : 0;
    // A kill leaves a mark in fields_, so the squares come from a copy.
    const auto standing = fields_;
    for (const auto& f : standing) {
        if (f.kind == 2 || f.kind == 7 || f.kind == 8) { // Fire wall / Quickfire / Wall of Blades
            if (auto* m = monster_at_mut(f.x, f.y)) {
                if (m->attitude == 1) {
                    const int dmg = (f.kind == 7) ? (14 + static_cast<int>(rng_() % 11))
                                  : (f.kind == 8) ? (10 + static_cast<int>(rng_() % 9))
                                                  : (3 + static_cast<int>(rng_() % 5));
                    const char* verb = (f.kind == 8) ? "blades slice" : "fire burns";
                    deal_damage_to_monster(party_pcs_[static_cast<size_t>(selected_pc_)], *m, dmg, verb);
                }
            }
            if (f.kind == 7 && dim > 0 && quickfire_count < 36 && (rng_() % 2 == 0)) {
                static constexpr int kDx[4] = {1, -1, 0, 0};
                static constexpr int kDy[4] = {0, 0, 1, -1};
                const int d = static_cast<int>(rng_() % 4);
                const int nx = f.x + kDx[d], ny = f.y + kDy[d];
                if (nx > 0 && ny > 0 && nx < dim - 1 && ny < dim - 1 &&
                    !tables_.is_impassable(current_tile(nx, ny)) && !has_field_kind(nx, ny, 7)) {
                    to_spawn.push_back({nx, ny, 1, 7, 12, 7});
                    ++quickfire_count;
                }
            }
        }
    }
    for (auto& f : fields_) if (f.turns > 0) --f.turns;
    for (const auto& nf : to_spawn) add_field(nf.x, nf.y, nf.row, nf.col, nf.turns, nf.kind);
    fields_.erase(std::remove_if(fields_.begin(), fields_.end(),
                                 [](const FloorField& f) { return f.turns == 0; }),
                  fields_.end());
    if (mode_ == GameMode::Town) { // the end of FUN_1018_c979
        const size_t n = active_creatures_.size();
        for (size_t i = 0; i < n; ++i) monster_crush_objects(i);
    }
}

// FUN_10d0_284b(pc): experience a level, (100 + race %) x (100 + the
// traits' %) / 100, from Data48 0x367c (Human 0, Nephilim 12, Slithzerikai 20)
// and 0x3682 (traits 1..15: 10, 20, 8, 10, 4, 6, 10, 7, 12, 15, -10, -8, -8,
// -20, -8).
int Engine::xp_per_level(const PcRecord& pc) const {
    static constexpr int kRace[3] = {0, 12, 20};
    static constexpr int kTrait[15] = {10, 20, 8, 10, 4, 6, 10, 7, 12, 15, -10, -8, -8, -20, -8};
    const int race = (pc.race >= 0 && pc.race < 3) ? kRace[pc.race] : 0;
    int pct = 100;
    for (int i = 0; i < 15; ++i) if (pc.traits[static_cast<size_t>(i + 1)] == 1) pct += kTrait[i];
    return ((race + 100) * 100 / 100) * pct / 100;
}

// The level-up loop of FUN_10b0_20b5: while experience reaches
// xp_per_level x level, the PC goes up a level (sound 7, "  %s is level
// %d!"), gains 5 skill points (4 from level 20), and health
// get_ran(1, 2, 6) + Data48 0x24c8[Strength] up to level 25, after that
// max(0, that table value) (never below 0); maximum and current health
// stop at 250.
void Engine::check_level_up(PcRecord& pc) {
    if (pc.level <= 0) return;
    while (xp_per_level(pc) * pc.level <= pc.experience) {
        if (sfx_enabled_) assets_.play_sound(7);
        ++pc.level;
        log("  " + pc.name + " is level " + std::to_string(pc.level) + "!");
        pc.skill_pts = static_cast<int16_t>(pc.skill_pts + (pc.level < 20 ? 5 : 4));
        const int bonus = tables_.stat_bonus[static_cast<size_t>(std::clamp<int>(pc.skills[0], 0, 20))];
        int gain = pc.level < 26 ? get_ran(1, 2, 6) + bonus : std::max(bonus, 0);
        if (gain < 0) gain = 0;
        pc.max_health = static_cast<int16_t>(std::min(250, pc.max_health + gain));
        pc.cur_health = static_cast<int16_t>(std::min(250, pc.cur_health + gain));
    }
}

// FUN_10b0_20b5(pc, amount): level 50 or more stays at 50 and gets nothing;
// an amount over 200 or below 0 is refused ("Oops! Too much xp!" /
// "Negative xp!"); a PC who isn't alive gets nothing. From level 8 an
// amount loses 1 when get_ran(1, 0, 100) < Data48 0x300c[level / 2]; then
// it gets amount x pct / 100 experience (pct = that table, 15 from level 40:
// 150 at level 0..1 down to 15), at most 15000 in all, and levels up.
void Engine::award_pc_xp(int idx, int amount) {
    if (idx < 0 || idx >= 6) return;
    static constexpr int kKeep[30] = {150, 120, 100, 90, 80, 70, 60, 50, 50, 50, 45, 40, 40, 40, 40,
                                      35, 30, 25, 23, 20, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15};
    auto& pc = party_pcs_[static_cast<size_t>(idx)];
    if (pc.level > 49) { pc.level = 50; return; }
    if (amount > 200) { log("Oops! Too much xp!"); return; }
    if (amount < 0) { log("Oops! Negative xp!"); return; }
    if (pc.main_status != 1) return;
    const int row = std::clamp<int>(pc.level / 2, 0, 29);
    const int pct = pc.level >= 40 ? 15 : kKeep[row];
    if (amount > 0 && pc.level > 7 && get_ran(1, 0, 100) < kKeep[row]) --amount;
    if (amount <= 0) return;
    const int gain = std::max(0, amount * pct / 100) * 100 / 100;
    const int xp = pc.experience + gain;
    if (xp > 15000) { pc.experience = 15000; return; }
    pc.experience = static_cast<int16_t>(xp);
    check_level_up(pc);
}

namespace {
int16_t step_to_zero(int v) { return static_cast<int16_t>(v > 0 ? v - 1 : (v < 0 ? v + 1 : 0)); }
} // namespace

// The word of the PC's first equipped item with an ability, or -1.
static int ability_word(const PcRecord& pc, int ability) {
    for (const auto& it : pc.items)
        if (it.variety != 0 && it.equipped && it.ability == ability)
            return static_cast<int16_t>(it.raw[2] | (it.raw[3] << 8));
    return -1;
}

// FUN_10b0_1463(pc, amount): health back, up to the maximum.
void Engine::heal_pc(int idx, int amount) {
    auto& pc = party_pcs_[static_cast<size_t>(idx)];
    if (pc.main_status != 1 || amount <= 0) return;
    pc.cur_health = static_cast<int16_t>(std::min<int>(pc.max_health, pc.cur_health + amount));
}

// FUN_1018_aa1e: "Poison:" and, for each living poisoned PC, get_ran(poison,
// 1, 6) poison damage (FUN_10b0_9676 kind 2, which can kill); poison drops
// by 1 when get_ran(1, 0, 8) < 6, and again on another < 6 with trait 7.
void Engine::poison_tick() {
    bool any = false;
    for (const auto& pc : party_pcs_) any = any || (pc.main_status == 1 && pc.status[2] > 0);
    if (!any) return;
    log("Poison:");
    for (int i = 0; i < 6; ++i) {
        auto& pc = party_pcs_[static_cast<size_t>(i)];
        if (pc.main_status != 1 || pc.status[2] <= 0) continue;
        damage_pc(i, get_ran(pc.status[2], 1, 6), 2);
        if (get_ran(1, 0, 8) < 6) pc.status[2] = step_to_zero(pc.status[2]);
        if (get_ran(1, 0, 8) < 6 && pc.traits[7] == 1) pc.status[2] = step_to_zero(pc.status[2]);
    }
}

// FUN_1018_abab: "Disease:" and, for each living diseased PC, get_ran(1, 1,
// 10): 1-2 poison 2, 3-4 slow 2, 5 drain 5 experience, 6-7 curse 3, 8
// dumbfound 3, 9-10 "  %s unaffected."; then (a get_ran(1, 0, 7) thrown
// away) disease drops by 1 on a second get_ran(1, 0, 7) of 0, or always with
// an ability-0x43 item.
void Engine::disease_tick() {
    bool any = false;
    for (const auto& pc : party_pcs_) any = any || (pc.main_status == 1 && pc.status[7] > 0);
    if (!any) return;
    log("Disease:");
    for (int i = 0; i < 6; ++i) {
        auto& pc = party_pcs_[static_cast<size_t>(i)];
        if (pc.main_status != 1 || pc.status[7] <= 0) continue;
        switch (get_ran(1, 1, 10)) {
        case 1: case 2: poison_pc(i, 2); break;
        case 3: case 4: slow_pc(i, 2); break;
        case 5: drain_pc(i, 5); break;
        case 6: case 7: curse_pc(i, 3); break;
        case 8: dumbfound_pc(i, 3); break;
        default: log("  " + pc.name + " unaffected."); break;
        }
        get_ran(1, 0, 7);
        if (get_ran(1, 0, 7) > 0 && !has_equipped_ability(i, 0x43)) continue;
        pc.status[7] = step_to_zero(pc.status[7]);
    }
}

// FUN_1018_ad72: "Acid:" and, for each living PC with acid (status 13),
// get_ran(acid, 1, 6) magic damage (kind 3); acid drops by 1.
void Engine::acid_tick() {
    bool any = false;
    for (const auto& pc : party_pcs_) any = any || (pc.main_status == 1 && pc.status[13] > 0);
    if (!any) return;
    log("Acid:");
    for (int i = 0; i < 6; ++i) {
        auto& pc = party_pcs_[static_cast<size_t>(i)];
        if (pc.main_status != 1 || pc.status[13] <= 0) continue;
        damage_pc(i, get_ran(pc.status[13], 1, 6), 3);
        pc.status[13] = step_to_zero(pc.status[13]);
    }
}

// The PCs' statuses each turn, after the party's age has moved on.
// In combat (end of a round, FUN_1018_43f2): every 4th round bless and
// haste/slow (status 1, 3) step toward 0 and an ability-0x2e item heals
// get_ran(1, 0, word + 1); every round invulnerability, magic resistance,
// sanctuary, Martyr's Shield, sleep and paralysis (4, 5, 8, 10, 11, 12) step
// toward 0, and 1 in 11 an ability-0x2a item hastes + 1 ("Helm of speed
// glows."), 0x2f blesses + 1 ("Necklace glows." / "Gauntlets glow." for
// variety 0x13), 0x5f takes 2 bless ("%s starts dancing!"), and 1 in 13 a
// 0x62 item poisons 2 ("%s feels ill."); poison every 2nd round, disease
// every 3rd, acid every round.
// Outside combat (FUN_1010_5889): statuses 4, 5, 8, 10, 11, 12 step toward 0
// every turn and the poisoned blade (0) every 40th; poison every 50th turn
// outdoors (20th in town), disease every 100th (25th), acid every turn;
// health + 1 every 50th turn in town (+ 2 every 100th outdoors), spell points
// + 1 every 40th (+ 2 every 80th); Recuperation (trait 10) heals 2 on
// get_ran(1, 0, 10) == 1, Chronic Disease (trait 14) diseases 4 on
// get_ran(1, 0, 110) == 1; every 4th turn bless and haste step toward 0 and an
// ability-0x2e item heals get_ran(1, 0, word + 1) (x 4 outdoors, where it also
// needs get_ran(1, 0, 10) == 5).
void Engine::tick_statuses() {
    const uint32_t age = party_age_;
    const bool outdoors = mode_ == GameMode::Outdoors;
    auto decay_fast = [&](PcRecord& pc) {
        for (int k : {4, 5, 8, 10, 11, 12}) pc.status[static_cast<size_t>(k)] = step_to_zero(pc.status[static_cast<size_t>(k)]);
    };
    if (combat_mode_) {
        if (age % 4 == 0) {
            if (stealth_turns_ > 0) --stealth_turns_;
            for (int i = 0; i < 6; ++i) {
                auto& pc = party_pcs_[static_cast<size_t>(i)];
                pc.status[1] = step_to_zero(pc.status[1]);
                pc.status[3] = step_to_zero(pc.status[3]);
                const int w = ability_word(pc, 0x2e);
                if (w >= 0) heal_pc(i, get_ran(1, 0, w + 1));
            }
        }
        for (int i = 0; i < 6; ++i) {
            auto& pc = party_pcs_[static_cast<size_t>(i)];
            if (pc.main_status != 1) continue;
            decay_fast(pc);
            if (has_equipped_ability(i, 0x2a) && get_ran(1, 0, 10) == 5) {
                ++pc.status[3];
                log("Helm of speed glows.");
            }
            for (const auto& it : pc.items) {
                if (it.variety == 0 || !it.equipped || it.ability != 0x2f) continue;
                if (get_ran(1, 0, 10) == 5) {
                    ++pc.status[1];
                    log(it.variety == 0x13 ? "Necklace glows." : "Gauntlets glow.");
                }
                break;
            }
            if (has_equipped_ability(i, 0x5f) && get_ran(1, 0, 10) == 5) {
                pc.status[1] = static_cast<int16_t>(pc.status[1] - 2);
                log(pc.name + " starts dancing!");
            }
            if (has_equipped_ability(i, 0x62) && get_ran(1, 0, 12) == 5) {
                log(pc.name + " feels ill.");
                poison_pc(i, 2);
            }
        }
        if (age % 2 == 0) poison_tick();
        if (age % 3 == 0) disease_tick();
        acid_tick();
        return;
    }
    for (auto& pc : party_pcs_) {
        decay_fast(pc);
        if (age % 40 == 0 && pc.status[0] > 0) pc.status[0] = step_to_zero(pc.status[0]);
    }
    if ((outdoors && age % 50 == 0) || (!outdoors && age % 20 == 0)) poison_tick();
    if ((outdoors && age % 100 == 0) || (!outdoors && age % 25 == 0)) disease_tick();
    acid_tick();
    if (!outdoors ? age % 50 == 0 : age % 100 == 0) party_heal(outdoors ? 2 : 1);
    if (!outdoors ? age % 40 == 0 : age % 80 == 0) party_restore_sp(outdoors ? 2 : 1);
    for (int i = 0; i < 6; ++i) {
        auto& pc = party_pcs_[static_cast<size_t>(i)];
        if (pc.main_status != 1) continue;
        if (pc.traits[10] > 0 && get_ran(1, 0, 10) == 1 && pc.cur_health < pc.max_health) heal_pc(i, 2);
        if (pc.traits[14] > 0 && get_ran(1, 0, 110) == 1) disease_pc(i, 4);
    }
    if (age % 4 == 0) {
        for (int i = 0; i < 6; ++i) {
            auto& pc = party_pcs_[static_cast<size_t>(i)];
            pc.status[1] = step_to_zero(pc.status[1]);
            pc.status[3] = step_to_zero(pc.status[3]);
            const int w = ability_word(pc, 0x2e);
            if (w >= 0 && pc.cur_health < pc.max_health) {
                if (outdoors && get_ran(1, 0, 10) != 5) continue;
                int amt = get_ran(1, 0, w + 1);
                if (outdoors) amt *= 4;
                heal_pc(i, amt);
            }
        }
    }
}

bool Engine::has_live_hostiles() const {
    for (const auto& c : active_creatures_) {
        if (c.active && c.species != 0 && c.attitude == 1) return true;
    }
    return false;
}

void Engine::init_creature_hp() {
    for (auto& c : active_creatures_) {
        c.max_hp = tables_.monster_max_hp(c.species);
        c.hp = c.max_hp;
    }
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
                if (tables_.is_impassable(current_tile(nx, ny)) || creature_avoids(nx, ny)) continue;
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
                ally.summoned = 25; // temporary summon (1..99 in creature_data_type + 0x4c)
                ally.active = true;
                ally.act = 2;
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

void Engine::spawn_burst(int x, int y, int row, uint32_t ms) {
    ActiveVfx v;
    v.x0 = v.x1 = x; v.y0 = v.y1 = y;
    v.row = row;
    v.is_burst = true;
    v.start_ms = now_ms_;
    v.duration_ms = ms;
    vfx_.push_back(v);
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
    last_caster_ = last_shooter_ = 6; // FUN_1018_003e
    combat_pcs_.fill({});
    int first_alive = -1;
    for (int i = 0; i < 6; ++i) {
        if (party_pcs_[static_cast<size_t>(i)].main_status != 1) continue;
        if (first_alive < 0) first_alive = i;
        int px = town_x_, py = town_y_;
        bool placed = false;
        for (int r = 0; r <= 3 && !placed; ++r) {
            for (int dx = -r; dx <= r && !placed; ++dx) {
                for (int dy = -r; dy <= r && !placed; ++dy) {
                    const int nx = town_x_ + dx, ny = town_y_ + dy;
                    if (nx < 0 || ny < 0 || nx >= dim || ny >= dim) continue;
                    if (tables_.is_impassable(current_tile(nx, ny))) continue;
                    if (r > 0 && square_obscurity(nx, ny) != 0) continue; // FUN_10d8_30ec: no objects or webs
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
            combat_pcs_[static_cast<size_t>(idx)].ap > 0) {
            selected_pc_ = idx;
            inv_scroll_ = 0;
            return;
        }
    }
    // Round complete -> monsters act and refill AP
    const int old_day = current_day();
    party_age_ += 1;
    check_new_day(old_day);
    check_merchant_restock();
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
            party_pcs_[static_cast<size_t>(i)].main_status == 1) {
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

// The damage of a monster's attacks: attack a (Data39 + 0x3e8 / 0x578 / 0x708)
// rolls get_ran(a / 100 + 1, 1, a % 100), as in FUN_1018_60ff. Used for the
// engine's summoned allies; monsters attacking PCs use monster_melee.
int Engine::roll_monster_damage(uint8_t species) {
    if (species >= 200) return 3;
    int total = 0;
    const uint16_t attacks[3] = {tables_.monst_a1[species], tables_.monst_a2[species], tables_.monst_a3[species]};
    for (uint16_t a : attacks) {
        const int v = static_cast<int16_t>(a);
        if (v > 0 && v % 100 > 0) total += get_ran(v / 100 + 1, 1, v % 100);
    }
    return total;
}

// FUN_1018_60ff(monster, pc): a hostile monster's melee attacks on a PC.
// A PC with status 8 can't be found: nothing happens, with "Can't find
// target!" unless get_ran(1, 0, 100) <= chance[level / 2]. Otherwise each of
// the monster's 3 attacks a > 0, while the PC is alive:
//   roll = get_ran(1, 0, 100) - 5 * min(8, monster bless) + 5 * PC status 1
//          + 5 * Dex bonus (FUN_10b0_87af) - 15 + 5 * (monster webs / 3)
//   damage = get_ran(a / 100 + 1, 1, a % 100) + min(8, monster bless)
//          - PC status 1 + 1
//   a sleeping or paralysed PC (status 11 / 12): roll - 80, damage x 2.
// It hits if chance[(skill + 4) / 2] >= roll (skill: Data39 + 0x320). A hit is
// FUN_10b0_9676 kind 0 (6 undead, 7 demon) + 30. If it took health: Martyr's
// Shield (status 10) shares the damage back ("Shares damage!"), and the first
// attack poisons by the monster's poison (FUN_10b0_933f). A miss: "Misses.",
// sound 2. chance[] is Data32 + 0. Bless and webs are the monster's status 1
// and 6; the combat parry word isn't ported, so that term is 0.
// Each hit that took health then runs the special ability (monster_touch_effect).
void Engine::monster_melee(TownCreature& c, int vi, int tx, int ty) {
    auto& victim = party_pcs_[static_cast<size_t>(vi)];
    const uint8_t sp = c.species;
    if (sp >= 200) return;
    auto chance = [this](int i) { return tables_.skill_chance[static_cast<size_t>(std::clamp(i, 0, 20))]; };
    if (victim.status[8] > 0) {
        if (chance(tables_.monst_level[sp] / 2) < get_ran(1, 0, 100)) log("  Can't find target!");
        return;
    }
    const uint8_t mt = monster_m_type(sp);
    const int kind = mt == 7 ? 6 : (mt == 8 ? 7 : 0);
    const uint16_t attacks[3] = {tables_.monst_a1[sp], tables_.monst_a2[sp], tables_.monst_a3[sp]};
    for (int i = 0; i < 3; ++i) {
        const int a = static_cast<int16_t>(attacks[i]);
        if (a <= 0) continue;
        if (victim.main_status != 1 || !c.active) break;
        const int bless = std::min<int>(8, c.status[1]);
        int roll = get_ran(1, 0, 100) - 5 * bless + 5 * victim.status[1] + 5 * pc_stat_bonus(vi, 1) - 15 +
                   5 * (c.status[6] / 3);
        int dam = get_ran(a / 100 + 1, 1, a % 100) + bless - victim.status[1] + 1;
        if (victim.status[11] > 0 || victim.status[12] > 0) {
            roll -= 80;
            dam *= 2;
        }
        if (chance((tables_.monst_skill[sp] + 4) / 2) < roll) {
            log("  " + monster_name(sp) + " misses.");
            if (sfx_enabled_) assets_.play_sound(2);
            continue;
        }
        const int before = victim.cur_health;
        const bool hurt = damage_pc(vi, dam, kind + 30);
        const int lost = victim.main_status == 1 ? before - victim.cur_health : 0;
        hit_flash_ms_ = now_ms_ + 150;
        spawn_floating_text(tx, ty, lost > 0 ? ("-" + std::to_string(lost)) : "0", {255, 55, 55, 255});
        log(monster_name(sp) + " hits " + victim.name + " (" + std::to_string(lost) + ")!");
        if (!hurt || lost <= 0) continue;
        if (victim.status[10] > 0) {
            log("  Shares damage!");
            deal_damage_to_monster(victim, c, lost, "shield reflects");
        }
        if (tables_.monst_poison[sp] > 0 && i == 0) poison_pc(vi, tables_.monst_poison[sp]);
        monster_touch_effect(c, vi);
    }
}

// FUN_1018_60ff (1018:64a4..670c): after a hit that took health, the
// monster's special ability (monster record + 0x1b, Data39 0xfa0) acts:
//   0x15 2 in 3: "Steals food!", food -= get_ran(1, 0, 10) + 10 (not below 0)
//   0x19 / 0x1e 2 in 3: "Causes disease!", FUN_10b0_183a(pc, 6 / 2)
//   0x10 / 0x11 unless an equipped ability-0x30 item: "Drains life!",
//        experience -= level * 3 / 2 (FUN_10b0_24b3)
//   0x12 6 in 9, unless 0x30: "Stuns!", slow 2 (FUN_10b0_1bec)
//   0x1b "Webs!", webs 5 (FUN_10b0_1d03)
//   0x1c "Sleeps!", FUN_10b0_19dd(pc, 6, sleep, -15)
//   0x1d "Paralysis touch!", FUN_10b0_19dd(pc, 500, paralysis, -5)
//   0x1f "Acid touch!", acid 4 above level 5 else 2 (FUN_10b0_1de3)
//   0x0f / 0x11 6 in 9, unless 0x30: "Freezing touch!", get_ran(3, 1, 10) cold
void Engine::monster_touch_effect(const TownCreature& c, int vi) {
    const auto& d = tables_.data39;
    const uint8_t sp = c.species;
    if (sp >= 200 || d.size() <= 0xfa0u + sp) return;
    const uint8_t ab = d[0xfa0u + sp];
    const int level = tables_.monst_level[sp];
    if (ab == 0x15 && get_ran(1, 0, 2) < 2) {
        log("  Steals food!");
        if (sfx_enabled_) assets_.play_sound(0x1a);
        party_food_ = static_cast<uint32_t>(std::max(0, static_cast<int>(party_food_) - get_ran(1, 0, 10) - 10));
    }
    if ((ab == 0x19 || ab == 0x1e) && get_ran(1, 0, 2) < 2) {
        log("  Causes disease!");
        disease_pc(vi, ab == 0x19 ? 6 : 2);
    }
    if ((ab == 0x10 || ab == 0x11) && !has_equipped_ability(vi, 0x30)) {
        log("  Drains life!");
        drain_pc(vi, level * 3 / 2);
    }
    if (ab == 0x12 && get_ran(1, 0, 8) < 6 && !has_equipped_ability(vi, 0x30)) {
        log("  Stuns!");
        slow_pc(vi, 2);
    }
    if (ab == 0x1b) {
        log("  Webs!");
        web_pc(vi, 5);
    }
    if (ab == 0x1c) {
        log("  Sleeps!");
        sleep_or_paralyze_pc(vi, 6, 11, -15);
    }
    if (ab == 0x1d) {
        log("  Paralysis touch!");
        sleep_or_paralyze_pc(vi, 500, 12, -5);
    }
    if (ab == 0x1f) {
        log("  Acid touch!");
        acid_pc(vi, level > 5 ? 4 : 2);
    }
    if ((ab == 0x0f || ab == 0x11) && get_ran(1, 0, 8) < 6 && !has_equipped_ability(vi, 0x30)) {
        log("  Freezing touch!");
        damage_pc(vi, get_ran(3, 1, 10), 5);
    }
}

std::pair<int, int> Engine::pc_spot(int pc) const {
    if (combat_mode_ && pc >= 0 && pc < 6 && combat_pcs_[static_cast<size_t>(pc)].placed)
        return {combat_pcs_[static_cast<size_t>(pc)].x, combat_pcs_[static_cast<size_t>(pc)].y};
    return {town_x_, town_y_};
}

namespace {
// FUN_1080_0000: whole-number distance between two squares.
int square_distance(int x0, int y0, int x1, int y1) {
    const int dx = x0 - x1, dy = y0 - y1;
    return static_cast<int>(std::sqrt(static_cast<double>(dx * dx + dy * dy)));
}
} // namespace

// FUN_1018_d1e1 / d2d2 / d396 (what 1 / 2 / 3): a stinking cloud, web or
// sleep field at (x, y) (FUN_1038_0c06 / 02f2 / 0f0e). In combat each living
// PC standing on it, outside combat every living PC if the party stands on
// it, is cursed by get_ran(1, 1, 2) (FUN_10b0_1606), webbed by 3 or put to
// sleep (FUN_10b0_19dd(pc, 3, 11, 0)). The engine's fields are drawn but
// these three do nothing on later turns.
void Engine::monster_field_hit(int x, int y, int what) {
    add_field(x, y, 0, what == 1 ? 2 : (what == 2 ? 5 : 3), 8, what == 2 ? 1 : 0);
    for (int i = 0; i < 6; ++i) {
        if (party_pcs_[static_cast<size_t>(i)].main_status != 1) continue;
        if (combat_mode_ ? pc_spot(i) != std::make_pair(x, y) : (town_x_ != x || town_y_ != y)) continue;
        if (what == 1) curse_pc(i, get_ran(1, 1, 2));
        else if (what == 2) web_pc(i, 3);
        else sleep_or_paralyze_pc(i, 3, 11, 0);
    }
}

// FUN_1018_78ca(monster, target, _): breath (monster record + 0x19, Data39
// 0xd48). b / 10 picks the type (Data48 0x86c: kind 1 fire, 5 cold, 3 magic;
// missile graphic at 0x872), b % 10 the strength: get_ran(n + 2, 1, 8) with
// n = Data48 0x878[b % 10]; a third of that outside combat (mode < 10). The
// damage lands on the target square (FUN_1018_a7f9): FUN_10b0_9676 with the
// type's kind. "<monster> breathes.", sound 0x2c.
bool Engine::monster_breathe(TownCreature& c, int vi) {
    const uint8_t sp = c.species;
    if (sp >= 200 || vi < 0 || vi >= 6) return false;
    const int b = tables_.monst_breath[sp];
    if (b == 0) return false;
    const size_t type = static_cast<size_t>(std::min(b / 10, 2));
    const auto [tx, ty] = pc_spot(vi);
    spawn_projectile(c.x, c.y, tx, ty, tables_.breath_missile[type], type == 1 ? 14 : 13, 180);
    if (sfx_enabled_) assets_.play_sound(0x2c);
    log(monster_name(sp) + " breathes.");
    int dam = get_ran(tables_.breath_dice[static_cast<size_t>(b % 10)] + 2, 1, 8);
    if (!combat_mode_) dam /= 3;
    const int before = party_pcs_[static_cast<size_t>(vi)].cur_health;
    damage_pc(vi, dam, tables_.breath_kind[type]);
    const auto& victim = party_pcs_[static_cast<size_t>(vi)];
    const int lost = victim.main_status == 1 ? before - victim.cur_health : before;
    hit_flash_ms_ = now_ms_ + 160;
    spawn_floating_text(tx, ty, "-" + std::to_string(std::max(0, lost)), {255, 120, 40, 255});
    return true;
}

// FUN_1018_6e1a(monster, skill, bless, ability, from, target): a monster's
// ranged special ability (monster record + 0x1b) against a PC:
//   0x20 "Gorgon breathes.": the 9x9 pattern at Data32 0x7da, centred on the
//        target, masked as FUN_1018_9a2b masks blasts, makes sleep fields
//   0x0e "Breathes on %s.": stinking cloud on the target (FUN_1018_d1e1)
//   0x13 "Throws web at %s.": web on the target (FUN_1018_d2d2)
//   8    "Gazes at %s.": get_ran(1, 0, 20) + level / 4 + status 1, 20 with an
//        equipped ability-25 item; over 14 "%s resists.", else "%s is turned
//        to stone." and FUN_10b0_9e2d(pc, 4)
//   9    a PC with under 4 spell points gives way to the first of 8 random
//        picks get_ran(1, 0, 5) that is alive with over 4, in sight (sum of
//        obscurity < 5) and within 8; "Drains %s.", spell points / 2
//   10   "Hits %s with heat ray.": get_ran(7, 1, 6) fire (FUN_10b0_9676 kind 1)
//   0x21 "Spits acid on %s.": acid 6 (FUN_10b0_1de3)
//   any other: a missile ("Shoots at" 1, 2, 0x14; "Throws spear at" 3;
//        "Throws razordisk at" 7; "Fires spines at" 0x22; "Throws rock at"
//        the rest). A PC with status 8 isn't hit ("Can't find target!" if
//        chance[ability] < get_ran(1, 0, 100)). Otherwise, with n = Data48
//        0x81c[ability]: roll = get_ran(1, 0, 100) - 5 * min(10, bless)
//        + 5 * status 1 - 5 * obscurity between them; damage get_ran(n, 1, 7)
//        + min(10, bless); a hit if chance[n * 2] >= roll, FUN_10b0_9676
//        type 1300 (kind 0, with "takes"), else "Misses %s.".
// chance[] is Data32 + 0, whose words 21..40 are all 99. Bless is the
// monster's status 1; the combat parry word (DS 0x4972) isn't ported, so
// that term is 0.
void Engine::monster_ranged(TownCreature& c, int vi) {
    const uint8_t sp = c.species;
    if (sp >= 200 || vi < 0 || vi >= 6) return;
    if (party_pcs_[static_cast<size_t>(vi)].main_status != 1) return;
    const int ab = tables_.monst_ability[sp];
    const std::string who = monster_name(sp);
    const int bless = c.status[1];
    auto chance = [this](int i) {
        if (i < 0) return static_cast<int>(tables_.skill_chance[0]);
        return i <= 20 ? static_cast<int>(tables_.skill_chance[static_cast<size_t>(i)]) : 99;
    };
    auto missile = [&](int row, int sound, int tx, int ty) {
        spawn_projectile(c.x, c.y, tx, ty, row, -1, 180);
        if (sfx_enabled_) assets_.play_sound(static_cast<uint16_t>(sound));
    };
    auto [tx, ty] = pc_spot(vi);
    if (ab == 0x20) {
        missile(12, 0x2c, tx, ty);
        log("Gorgon breathes.");
        const int dim = town_dim();
        for (int r = 0; r < 9; ++r) {
            for (int col = 0; col < 9; ++col) {
                if (tables_.gorgon_pattern[static_cast<size_t>(r * 9 + col)] == 0) continue;
                const int x = tx + r - 4, y = ty + col - 4;
                if (x < 0 || y < 0 || x >= dim || y >= dim ||
                    sight_obscurity_sum(tx, ty, x, y) == 5 || square_obscurity(x, y) >= 5) continue;
                monster_field_hit(x, y, 3);
            }
        }
        return;
    }
    if (ab == 0x0e || ab == 0x13) {
        auto& pc = party_pcs_[static_cast<size_t>(vi)];
        missile(ab == 0x0e ? 12 : 8, ab == 0x0e ? 0x2c : 0x0e, tx, ty);
        log(who + (ab == 0x0e ? " breathes on " : " throws web at ") + pc.name + ".");
        monster_field_hit(tx, ty, ab == 0x0e ? 1 : 2);
        return;
    }
    if (ab == 8) {
        auto& pc = party_pcs_[static_cast<size_t>(vi)];
        missile(14, 0x2b, tx, ty);
        log(who + " gazes at " + pc.name + ".");
        int roll = get_ran(1, 0, 20) + pc.level / 4 + pc.status[1];
        if (has_equipped_ability(vi, 25)) roll = 20;
        if (roll > 14) {
            log("  " + pc.name + " resists.");
        } else {
            log("  " + pc.name + " is turned to stone.");
            kill_pc(vi, 4);
            check_party_wipe();
        }
        return;
    }
    if (ab == 9) {
        if (party_pcs_[static_cast<size_t>(vi)].cur_sp < 4) {
            for (int i = 0; i < 8; ++i) {
                const int p = get_ran(1, 0, 5);
                const auto& o = party_pcs_[static_cast<size_t>(p)];
                if (o.main_status != 1 || o.cur_sp <= 4) continue;
                const auto [px, py] = pc_spot(p);
                if (sight_obscurity_sum(c.x, c.y, px, py) >= 5 || square_distance(c.x, c.y, px, py) > 8) continue;
                vi = p;
                tx = px;
                ty = py;
                break;
            }
        }
        auto& pc = party_pcs_[static_cast<size_t>(vi)];
        missile(8, 0x2b, tx, ty);
        log(who + " drains " + pc.name + ".");
        pc.cur_sp = static_cast<int16_t>(pc.cur_sp / 2);
        return;
    }
    if (ab == 10) {
        auto& pc = party_pcs_[static_cast<size_t>(vi)];
        missile(13, 0x33, tx, ty);
        const int dam = get_ran(7, 1, 6);
        log(who + " hits " + pc.name + " with heat ray.");
        damage_pc(vi, dam, 1);
        hit_flash_ms_ = now_ms_ + 150;
        return;
    }
    if (ab == 0x21) {
        auto& pc = party_pcs_[static_cast<size_t>(vi)];
        missile(0, 0x40, tx, ty);
        log(who + " spits acid on " + pc.name + ".");
        acid_pc(vi, 6);
        return;
    }
    auto& pc = party_pcs_[static_cast<size_t>(vi)];
    const char* verb = " throws rock at ";
    int row = 12, sound = 0x0e;
    if (ab == 1 || ab == 2 || ab == 0x14) { verb = " shoots at "; row = 3; sound = 0x0c; }
    else if (ab == 3) { verb = " throws spear at "; row = 5; }
    else if (ab == 7) { verb = " throws razordisk at "; row = 7; }
    else if (ab == 0x22) { verb = " fires spines at "; row = 5; }
    missile(row, sound, tx, ty);
    log(who + verb + pc.name + ".");
    if (pc.status[8] > 0) {
        if (chance(ab) < get_ran(1, 0, 100)) log("  Can't find target!");
        return;
    }
    const int n = (ab >= 0 && ab < 40) ? tables_.missile_dice[static_cast<size_t>(ab)] : 0;
    const int roll = get_ran(1, 0, 100) - 5 * std::min(10, bless) + 5 * pc.status[1] -
                     5 * sight_obscurity_sum(c.x, c.y, tx, ty);
    const int dam = get_ran(n, 1, 7) + std::min(10, bless);
    if (chance(n * 2) >= roll) {
        const int before = pc.cur_health;
        damage_pc(vi, dam, 1300);
        const int lost = pc.main_status == 1 ? before - pc.cur_health : before;
        hit_flash_ms_ = now_ms_ + 150;
        spawn_floating_text(tx, ty, "-" + std::to_string(std::max(0, lost)), {255, 70, 55, 255});
    } else {
        log("  Misses " + pc.name + ".");
    }
}

int Engine::pc_weapon_damage(const PcRecord& pc) const {
    int best = 2 + pc.skills[0] / 2; // unarmed + Str
    for (const auto& it : pc.items) {
        if (it.equipped && (it.variety == 1 || it.variety == 2)) {
            const std::string& nm = it.full_name.empty() ? it.short_name : it.full_name;
            const bool is_bash = (nm.find("Club") != std::string::npos || nm.find("Mace") != std::string::npos ||
                                  nm.find("Hammer") != std::string::npos || nm.find("Flail") != std::string::npos ||
                                  nm.find("Staff") != std::string::npos);
            const int skill = is_bash ? pc.skills[5] : (it.variety == 2 ? pc.skills[4] : pc.skills[3]);
            const int w = std::max(1, static_cast<int>(it.item_level)) + it.bonus + pc.skills[0] / 2 + skill / 2;
            if (w > best) best = w;
        }
    }
    if (pc.traits[3]) best += 3; // Ambidextrous
    if (bless_turns_ > 0 || pc.status[1] > 0) best += 3;
    return best;
}

int Engine::pc_armor_defense(const PcRecord& pc) const {
    int def = pc.skills[1] / 3 + pc.skills[8] / 2 + (pc.traits[1] ? 4 : 0); // Dex + Defense + Toughness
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
        const int who = static_cast<int>(&pc - party_pcs_.data());
        monster_dies(m, who >= 0 && who < 6 ? who : 7); // kill experience: FUN_10c0_5051
    } else {
        log(pc.name + " " + verb + " " + monster_name(m.species) + " (" + std::to_string(dmg) + ").");
        // Slime splitting trait on hit
        const uint8_t sp = m.species;
        const bool is_slime = (sp == 75 || sp == 76 || (sp >= 138 && sp <= 142) || sp == 175 || sp == 176);
        if (is_slime && m.hp > 4 && active_creatures_.size() < 56 && (rng_() % 4 == 0)) {
            const int dim = town_dim();
            static constexpr int kDirs[4][2] = {{1,0},{-1,0},{0,1},{0,-1}};
            for (const auto& d : kDirs) {
                const int nx = m.x + d[0], ny = m.y + d[1];
                if (nx >= 0 && ny >= 0 && nx < dim && ny < dim &&
                    !tables_.is_impassable(current_tile(nx, ny)) && monster_at(nx, ny) == nullptr &&
                    !(nx == active_x() && ny == active_y())) {
                    TownCreature child = m;
                    m.hp = std::max(2, m.hp / 2);
                    child.hp = m.hp;
                    child.x = static_cast<uint8_t>(nx);
                    child.y = static_cast<uint8_t>(ny);
                    child.save_slot = -1;
                    active_creatures_.push_back(child);
                    spawn_floating_text(nx, ny, "SPLIT!", {120, 240, 90, 255});
                    log(monster_name(sp) + " splits in two!");
                    break;
                }
            }
        }
    }
}

void Engine::begin_spell_target(const SpellDef& sp) {
    if (mode_ != GameMode::Town) {
        log("That spell requires a town or combat target.");
        return;
    }
    targeting_ = TargetState{};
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
    if (targeting_.exe) {
        exe_target_pick(tx, ty);
        return;
    }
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
    if (sp.target_mode == TargetMode::Enemy || sp.target_mode == TargetMode::AoE3) stealth_turns_ = 0;
    last_caster_ = selected_pc_; // DS 0x6ea4 (FUN_1018_07d0)
    const int trait_sp = pc.traits[2] ? 2 : 0; // Magically Apt
    auto apply_elem = [&](uint8_t species, int raw_dmg, int elem, int ex, int ey) -> int {
        if (species >= 200) return raw_dmg;
        const uint8_t res = (elem == 1) ? tables_.monst_fire_res[species]
                          : (elem == 2) ? tables_.monst_cold_res[species]
                          : (elem == 3) ? tables_.monst_poison_res[species]
                                        : tables_.monst_magic_res[species];
        if (res >= 2) {
            spawn_floating_text(ex, ey, "IMMUNE!", {180, 200, 255, 255});
            return 0;
        }
        if (res == 1) {
            spawn_floating_text(ex, ey, "RESIST!", {210, 210, 230, 255});
            return std::max(1, raw_dmg / 2);
        }
        return raw_dmg;
    };
    if (!sp.is_priest) {
        if (sp.id == 1 || sp.id == 11 || sp.id == 27 || sp.id == 31 || sp.id == 36 || sp.id == 48 || sp.id == 61) {
            // Spark / Flame / Flame Arrows / Ice Bolt / Venom Arrows / Kill / Death Arrows
            const int raw = (sp.id == 1)  ? (6 + static_cast<int>(rng_() % 7) + skill + trait_sp)
                          : (sp.id == 11) ? (12 + static_cast<int>(rng_() % 13) + skill * 2 + trait_sp)
                          : (sp.id == 27) ? (20 + static_cast<int>(rng_() % 16) + skill * 3 + trait_sp)
                          : (sp.id == 31) ? (22 + static_cast<int>(rng_() % 17) + skill * 3 + trait_sp)
                          : (sp.id == 36) ? (16 + static_cast<int>(rng_() % 13) + skill * 2 + trait_sp)
                          : (sp.id == 48) ? (45 + static_cast<int>(rng_() % 35) + skill * 4 + trait_sp)
                                          : (60 + static_cast<int>(rng_() % 45) + skill * 5 + trait_sp);
            const int elem = (sp.id == 11 || sp.id == 27) ? 1 : (sp.id == 31 ? 2 : (sp.id == 36 ? 3 : 0));
            const int dmg = apply_elem(tgt->species, raw, elem, tx, ty);
            const int mrow = (sp.id == 1 || sp.id == 31) ? 6 : ((sp.id == 48 || sp.id == 61) ? 8 : 2);
            const int brow = (sp.id == 1 || sp.id == 31 || sp.id == 48 || sp.id == 61) ? 14 : 13;
            const uint16_t sfx = (sp.id == 11 || sp.id == 27) ? kSfxFire : kSfxMage;
            if (sfx_enabled_) assets_.play_sound(sfx);
            if (dmg <= 0) {
                log(monster_name(tgt->species) + " is immune to " + sp.name + "!");
            } else {
                if (sp.id == 36) tgt->poison += 8 + skill;
                spawn_attack_projectile(selected_pc_, creature_index(tgt), mrow, brow, dmg, false, sfx,
                                        sp.id == 31 ? "freezes" : (sp.id == 36 ? "envenoms" : ((sp.id == 48 || sp.id == 61) ? "blasts" : (sp.id == 1 ? "zaps" : "burns"))));
            }
        } else if (sp.id == 4 || sp.id == 24) { // Scare / Fear
            tgt->fear = std::max(tgt->fear, sp.id == 4 ? 5 : 10);
            spawn_burst(tx, ty, 14);
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            log(monster_name(tgt->species) + " is terrified!");
        } else if (sp.id == 5 || sp.id == 42) { // Flame Cloud / Fire Barrier
            add_field(tx, ty, 0, 0, sp.id == 42 ? 18 : 10, 2);
            spawn_burst(tx, ty, 13);
            if (sfx_enabled_) assets_.play_sound(kSfxFire);
            log(pc.name + " raises a " + sp.name + "!");
        } else if (sp.id == 7) { // Scry Monster
            auto rstr = [](uint8_t r) { return r >= 2 ? "Imm" : (r == 1 ? "Res" : "-"); };
            std::ostringstream oss;
            oss << monster_name(tgt->species) << " (Lv " << static_cast<int>(tables_.monster_lvl(tgt->species)) << ")\n"
                << "HP: " << tgt->hp << "/" << tgt->max_hp
                << "  |  Armor: " << static_cast<int>(tables_.monster_arm(tgt->species)) << "\n"
                << "Mage: " << static_cast<int>(tables_.monst_mu[tgt->species])
                << "  |  Priest: " << static_cast<int>(tables_.monst_cl[tgt->species])
                << "  |  Breath: " << static_cast<int>(tables_.monst_breath[tgt->species]) << "\n"
                << "Res — Fire:" << rstr(tables_.monst_fire_res[tgt->species])
                << " Cold:" << rstr(tables_.monst_cold_res[tgt->species])
                << " Pois:" << rstr(tables_.monst_poison_res[tgt->species])
                << " Mag:" << rstr(tables_.monst_magic_res[tgt->species]);
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            show_popup("Scry Monster", oss.str());
        } else if (sp.id == 8) { // Goo (Web)
            add_field(tx, ty, 0, 5, 10, 1);
            spawn_burst(tx, ty, 14);
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            log(pc.name + " traps the tile in goo!");
        } else if (sp.id == 10 || sp.id == 30 || sp.id == 46) { // Minor Poison / Poison / Major Poison
            if (tgt->species < 200 && tables_.monst_poison_res[tgt->species] >= 2) {
                spawn_floating_text(tx, ty, "IMMUNE!", {180, 200, 255, 255});
                log(monster_name(tgt->species) + " is immune to poison!");
            } else {
                const int pamt = (sp.id == 10 ? 4 : (sp.id == 30 ? 8 : 16)) + skill;
                tgt->poison += pamt;
                spawn_burst(tx, ty, 15);
                spawn_floating_text(tx, ty, "POISON!", {80, 230, 80, 255});
                if (sfx_enabled_) assets_.play_sound(kSfxMage);
                log(monster_name(tgt->species) + " is poisoned!");
            }
        } else if (sp.id == 12 || sp.id == 13) { // Slow / Dumbfound
            tgt->slow += (sp.id == 13 ? 8 : 6) + skill;
            if (sp.id == 13) tgt->fear = std::max(tgt->fear, 4);
            spawn_burst(tx, ty, 14);
            spawn_floating_text(tx, ty, sp.id == 13 ? "DUMB!" : "SLOW!", {160, 200, 255, 255});
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            log(monster_name(tgt->species) + (sp.id == 13 ? " is dumbfounded!" : " is slowed!"));
        } else if (sp.id == 15) { // Stinking Cloud 3x3
            for (int dx = -1; dx <= 1; ++dx)
                for (int dy = -1; dy <= 1; ++dy) {
                    add_field(tx + dx, ty + dy, 0, 2, 8, 1);
                    if (auto* m = monster_at_mut(tx + dx, ty + dy)) if (m->attitude == 1) m->poison += 3;
                }
            spawn_burst(tx, ty, 15);
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            log(pc.name + " summons a stinking cloud!");
        } else if (sp.id == 17) { // Conflagration 3x3 fire walls
            for (int dx = -1; dx <= 1; ++dx)
                for (int dy = -1; dy <= 1; ++dy)
                    add_field(tx + dx, ty + dy, 0, 0, 10, 2);
            spawn_burst(tx, ty, 13);
            if (sfx_enabled_) assets_.play_sound(kSfxFire);
            log(pc.name + " ignites a Conflagration!");
        } else if (sp.id == 18 || sp.id == 41) { // Dispel Fields / Dispel Barrier 3x3
            fields_.erase(std::remove_if(fields_.begin(), fields_.end(), [&](const FloorField& f) {
                if (f.kind == 7) return (std::abs(f.x - tx) <= 1 && std::abs(f.y - ty) <= 1) && (rng_() % 3 == 0);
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
        } else if (sp.id == 22 || sp.id == 40 || sp.id == 44) { // Fireball / Fire Storm / Shockstorm 3x3 AoE
            const bool shock = (sp.id == 44);
            if (sfx_enabled_) assets_.play_sound(shock ? kSfxMage : kSfxFire);
            spawn_projectile(active_x(), active_y(), tx, ty, shock ? 6 : 2, shock ? 14 : 13, 180);
            int hits = 0;
            for (int dx = -1; dx <= 1; ++dx) {
                for (int dy = -1; dy <= 1; ++dy) {
                    if (sp.id == 40) add_field(tx + dx, ty + dy, 0, 0, 8, 2);
                    else if (shock) add_field(tx + dx, ty + dy, 0, 1, 8, 2);
                    else add_field(tx + dx, ty + dy, 3, 5, -1, 0);
                    spawn_burst(tx + dx, ty + dy, shock ? 14 : 13, 220);
                    if (auto* m = monster_at_mut(tx + dx, ty + dy)) {
                        if (m->attitude == 1) {
                            const int raw = (sp.id == 22 ? 14 : 24) + static_cast<int>(rng_() % 16) + skill * 2 + trait_sp;
                            const int dmg = apply_elem(m->species, raw, shock ? 0 : 1, tx + dx, ty + dy);
                            if (dmg > 0) deal_damage_to_monster(pc, *m, dmg, shock ? "shocks" : "blasts");
                            ++hits;
                        }
                    }
                }
            }
            if (hits == 0) log(pc.name + " casts " + sp.name + "!");
            if (encounter_.active && !has_live_hostiles()) { end_outdoor_encounter(true); return; }
        } else if (sp.id == 25 || sp.id == 37 || sp.id == 59) { // Wall of Force / Wall of Ice / Force Barrier
            const int dur = (sp.id == 59) ? 40 : 10;
            add_field(tx, ty, 0, sp.id == 37 ? 4 : 1, dur, sp.id == 37 ? 2 : 3);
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
        } else if (sp.id == 32) { // Slow Group 3x3
            int cnt = 0;
            for (int dx = -1; dx <= 1; ++dx)
                for (int dy = -1; dy <= 1; ++dy)
                    if (auto* m = monster_at_mut(tx + dx, ty + dy))
                        if (m->attitude == 1) { m->slow += 6 + skill; ++cnt; }
            spawn_burst(tx, ty, 14);
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            log(pc.name + " slows " + std::to_string(cnt) + " foe(s)!");
        } else if (sp.id == 34) { // Capture Soul
            captured_soul_ = tgt->species;
            spawn_burst(tx, ty, 14);
            spawn_floating_text(tx, ty, "CAPTURED!", {190, 140, 255, 255});
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            log("Captured the soul of " + monster_name(tgt->species) + " for Simulacrum!");
        } else if (sp.id == 45) { // Spray Fields 3x3
            for (int dx = -1; dx <= 1; ++dx)
                for (int dy = -1; dy <= 1; ++dy) {
                    const int r = static_cast<int>(rng_() % 4);
                    const int col = (r == 0) ? 0 : (r == 1 ? 5 : (r == 2 ? 2 : 4));
                    const int knd = (r == 0 || r == 3) ? 2 : 1;
                    add_field(tx + dx, ty + dy, 0, col, 10, knd);
                }
            spawn_burst(tx, ty, 14);
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            log(pc.name + " sprays chaotic magical fields!");
        } else if (sp.id == 47) { // Group Fear 3x3
            int cnt = 0;
            for (int dx = -1; dx <= 1; ++dx)
                for (int dy = -1; dy <= 1; ++dy)
                    if (auto* m = monster_at_mut(tx + dx, ty + dy))
                        if (m->attitude == 1) { m->fear = std::max(m->fear, 8 + skill); ++cnt; }
            spawn_burst(tx, ty, 14);
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            log(pc.name + " terrifies " + std::to_string(cnt) + " foe(s)!");
        } else if (sp.id == 49) { // Paralyze
            tgt->asleep += 8 + skill;
            spawn_burst(tx, ty, 14);
            spawn_floating_text(tx, ty, "PARALYZED!", {220, 220, 90, 255});
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            log(monster_name(tgt->species) + " is paralyzed!");
        } else if (sp.id == 51) { // Antimagic Cloud 3x3
            for (int dx = -1; dx <= 1; ++dx)
                for (int dy = -1; dy <= 1; ++dy)
                    add_field(tx + dx, ty + dy, 0, 3, 12, 6);
            spawn_burst(tx, ty, 14);
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            log(pc.name + " conjures an Antimagic Cloud!");
        } else if (sp.id == 52) { // Mindduel
            const int foe_mag = (tgt->species < 200) ? (tables_.monst_mu[tgt->species] + tables_.monst_cl[tgt->species]) : 0;
            const int dmg = 20 + static_cast<int>(rng_() % 20) + skill * 3 + foe_mag * 4;
            tgt->slow += 8;
            spawn_burst(tx, ty, 14);
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            deal_damage_to_monster(pc, *tgt, dmg, "mind-blasts");
            if (encounter_.active && !has_live_hostiles()) { end_outdoor_encounter(true); return; }
        } else if (sp.id == 60) { // Quickfire!
            add_field(tx, ty, 0, 7, 16, 7);
            spawn_burst(tx, ty, 13, 240);
            if (sfx_enabled_) assets_.play_sound(kSfxFire);
            log(pc.name + " unleashes QUICKFIRE! Stand back!");
        }
    } else {
        auto is_undead = [&](uint8_t spc) {
            const std::string mnm = monster_name(spc);
            return mnm.find("Skeleton") != std::string::npos || mnm.find("Zombie") != std::string::npos ||
                   mnm.find("Ghost") != std::string::npos || mnm.find("Ghoul") != std::string::npos ||
                   mnm.find("Shade") != std::string::npos || mnm.find("Spirit") != std::string::npos ||
                   mnm.find("Wight") != std::string::npos || mnm.find("Wraith") != std::string::npos ||
                   mnm.find("Vampire") != std::string::npos || mnm.find("Lich") != std::string::npos;
        };
        auto is_demon = [&](uint8_t spc) {
            const std::string mnm = monster_name(spc);
            return mnm.find("Demon") != std::string::npos || mnm.find("Imp") != std::string::npos ||
                   mnm.find("Devil") != std::string::npos || mnm.find("Spirit") != std::string::npos ||
                   mnm.find("Shade") != std::string::npos || mnm.find("Raksha") != std::string::npos;
        };
        if (sp.id == 3 || sp.id == 14 || sp.id == 22 || sp.id == 32 || sp.id == 55) {
            // Turn Undead / Wound / Holy Scourge / Dispel Undead / Ravage Spirit
            int dmg = (sp.id == 3)  ? (10 + static_cast<int>(rng_() % 11) + skill * 2)
                    : (sp.id == 14) ? (12 + static_cast<int>(rng_() % 11) + skill * 2)
                    : (sp.id == 22) ? (18 + static_cast<int>(rng_() % 16) + skill * 3)
                    : (sp.id == 32) ? (22 + static_cast<int>(rng_() % 18) + skill * 3)
                                    : (28 + static_cast<int>(rng_() % 22) + skill * 4);
            if ((sp.id == 3 || sp.id == 32) && is_undead(tgt->species)) {
                dmg *= (sp.id == 32 ? 3 : 2);
                spawn_floating_text(tx, ty, sp.id == 32 ? "UNDEAD 3x!" : "UNDEAD 2x!", {255, 240, 120, 255});
            } else if (sp.id == 55 && is_demon(tgt->species)) {
                dmg *= 3;
                spawn_floating_text(tx, ty, "DEMON 3x!", {255, 220, 100, 255});
            }
            if (sfx_enabled_) assets_.play_sound(kSfxPriest);
            spawn_attack_projectile(selected_pc_, creature_index(tgt),
                                    8, 15, dmg, false, kSfxPriest, "smites");
        } else if (sp.id == 9 || sp.id == 12) { // Stumble / Curse
            tgt->slow += (sp.id == 9 ? 4 : 6) + skill / 2;
            spawn_burst(tx, ty, 15);
            if (sfx_enabled_) assets_.play_sound(kSfxPriest);
            log(monster_name(tgt->species) + (sp.id == 9 ? " stumbles!" : " is cursed!"));
        } else if (sp.id == 16) { // Move Mountains
            const int dim = town_dim();
            if (tx > 0 && ty > 0 && tx < dim - 1 && ty < dim - 1) {
                uint8_t& tile = town_terrain_[static_cast<size_t>(tx * dim + ty)];
                if (tables_.is_impassable(tile) && tile >= 5 && tile <= 35) {
                    tile = 2; // crumble rock wall into cave floor
                    spawn_burst(tx, ty, 13, 240);
                    if (sfx_enabled_) assets_.play_sound(kSfxFire);
                    log("The rock wall crumbles to dust!");
                } else {
                    log("That tile cannot be crumbled.");
                }
            }
        } else if (sp.id == 17) { // Charm Foe
            if (tables_.monster_lvl(tgt->species) <= skill * 3 + 6 || (rng_() % 3 == 0)) {
                tgt->attitude = 0;
                spawn_burst(tx, ty, 15);
                spawn_floating_text(tx, ty, "CHARMED!", {255, 160, 240, 255});
                if (sfx_enabled_) assets_.play_sound(kSfxPriest);
                log(monster_name(tgt->species) + " joins your side!");
            } else {
                spawn_floating_text(tx, ty, "RESIST!", {210, 210, 230, 255});
                log(monster_name(tgt->species) + " resists Charm!");
            }
        } else if (sp.id == 18) { // Disease
            tgt->poison += 7 + skill;
            spawn_burst(tx, ty, 15);
            spawn_floating_text(tx, ty, "DISEASE!", {120, 210, 90, 255});
            if (sfx_enabled_) assets_.play_sound(kSfxPriest);
            log(monster_name(tgt->species) + " is afflicted with disease!");
        } else if (sp.id == 26) { // Forcefield
            add_field(tx, ty, 0, 1, 10, 3);
            spawn_burst(tx, ty, 15);
            if (sfx_enabled_) assets_.play_sound(kSfxPriest);
            log(pc.name + " raises a Forcefield!");
        } else if (sp.id == 45) { // Priest Dispel Fields 3x3
            fields_.erase(std::remove_if(fields_.begin(), fields_.end(), [&](const FloorField& f) {
                if (f.kind == 7) return (std::abs(f.x - tx) <= 1 && std::abs(f.y - ty) <= 1) && (rng_() % 2 == 0);
                return f.kind > 0 && std::abs(f.x - tx) <= 1 && std::abs(f.y - ty) <= 1;
            }), fields_.end());
            spawn_burst(tx, ty, 15);
            if (sfx_enabled_) assets_.play_sound(kSfxPriest);
            log(pc.name + " dispels magical fields!");
        } else if (sp.id == 59) { // Wall of Blades (3-tile horizontal wall)
            for (int dx = -1; dx <= 1; ++dx) {
                add_field(tx + dx, ty, 0, 6, 14, 8);
                spawn_burst(tx + dx, ty, 15);
            }
            if (sfx_enabled_) assets_.play_sound(kSfxPriest);
            log(pc.name + " conjures a deadly Wall of Blades!");
        } else if (sp.id == 29 || sp.id == 41 || sp.id == 57) { // Smite / Flamestrike / Divine Thud 3x3 AoE
            if (sfx_enabled_) assets_.play_sound(sp.id == 41 ? kSfxFire : kSfxPriest);
            for (int dx = -1; dx <= 1; ++dx) {
                for (int dy = -1; dy <= 1; ++dy) {
                    spawn_burst(tx + dx, ty + dy, sp.id == 41 ? 13 : 15, 220);
                    if (auto* m = monster_at_mut(tx + dx, ty + dy)) {
                        if (m->attitude == 1) {
                            const int base = (sp.id == 57) ? 32 : (sp.id == 41 ? 22 : 16);
                            const int dmg = base + static_cast<int>(rng_() % 16) + skill * 2;
                            if (sp.id == 29 || sp.id == 57) m->slow += 4;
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

// A PC button in the spell dialog: type 1 offers only the living (main status
// 1), type 2 anyone not gone (main status > 0), as FUN_10b0_7460 enables them.
void Engine::pc_pick_choose(int idx) {
    if (!pc_pick_.active || idx < 0 || idx >= 6) return;
    const int st = party_pcs_[static_cast<size_t>(idx)].main_status;
    if (pc_pick_.type == 1 ? st != 1 : st <= 0) { log("  Can't cast on that PC."); return; }
    pc_pick_.active = false;
    spell_target_pc_ = idx;
    const SpellDef sp = pc_pick_.spell;
    cast_spell(sp);
    spell_target_pc_ = 6;
}

void Engine::cast_spell(const SpellDef& sp) {
    auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    if (pc.main_status != 1) {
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

    // One-PC spells: the EXE's spell dialog asks which PC (DS 0x3de4, Data31
    // 0xf8 / 0x174); the cast waits for the answer, then the choice lasts for
    // this cast only.
    const int one_pc = exe_spell_target_type(sp.is_priest ? 100 + sp.id : sp.id);
    if (one_pc != 0 && spell_target_pc_ >= 6) {
        pc_pick_.active = true;
        pc_pick_.spell = sp;
        pc_pick_.type = one_pc;
        log("  Cast on whom? (1-6, Esc cancels)");
        return;
    }
    struct ClearTarget {
        int& v;
        ~ClearTarget() { v = 6; }
    } clear_target{spell_target_pc_};

    // FUN_10b0_3a72: the mage spells ported so far act at once.
    // The EXE's spells: a combat cast takes the PC's turn (FUN_10b0_a346(6)),
    // outside combat a turn passes.
    const int ported_ap = combat_mode_ ? 6 : 3;
    if (!sp.is_priest && combat_mode_ && exe_mage_combat_spell(selected_pc_, sp.id)) { // FUN_1018_b234
        last_ranged_ap_ = 0;
        consume_ap(ported_ap);
        return;
    }
    if (sp.is_priest && combat_mode_ && exe_priest_combat_spell(selected_pc_, sp.id)) { // the priest twin of FUN_1018_b234
        last_ranged_ap_ = 0;
        consume_ap(ported_ap);
        return;
    }
    // Spells cast at a square (DS 0x3d50 = 3, resolved by FUN_10b0_6032).
    if (exe_square_spell_ported(sp.is_priest ? 100 + sp.id : sp.id)) {
        if (combat_mode_ && !sp.is_priest && exe_combat_cast_blocked(selected_pc_)) return;
        if (combat_mode_ && sp.is_priest) {
            const auto [cx, cy] = pc_spot(selected_pc_);
            if (has_field_kind(cx, cy, 6)) { log("  Not in antimagic field."); return; }
        }
        if (mode_ != GameMode::Town) { log("  Can't target outside town."); return; }
        begin_exe_square(selected_pc_, sp.is_priest ? 100 + sp.id : sp.id);
        return;
    }
    // Simulacrum and Mindduel are combat spells only (FUN_10b0_3a72 has no
    // case for them); the message is the engine's own.
    if (!sp.is_priest && !combat_mode_ && (sp.id == 35 || sp.id == 52)) { log("  Can only cast in combat."); return; }
    // Spells cast at targets (FUN_1018_c3d1 / c5b3, resolved by FUN_1018_1f82).
    if (combat_mode_ && mode_ == GameMode::Town && exe_target_spell_ported(sp.is_priest ? 100 + sp.id : sp.id)) {
        if (exe_combat_cast_blocked(selected_pc_)) return;
        if (!sp.is_priest && sp.id == 35) begin_simulacrum(selected_pc_);
        else begin_exe_target(selected_pc_, sp.is_priest ? 100 + sp.id : sp.id);
        return;
    }
    if ((!sp.is_priest && !(combat_mode_ && sp.id == 29) && exe_mage_spell(selected_pc_, sp.id)) ||
        (sp.is_priest && exe_priest_spell(selected_pc_, sp.id))) { // FUN_10b0_3a72 / 4937
        consume_ap(ported_ap);
        return;
    }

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
                if (m.main_status == 1) {
                    m.status[3] = static_cast<int16_t>(std::min<int>(8, m.status[3] + (sp.id == 2 ? 6 : 8)));
                }
            }
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            if (mode_ == GameMode::Town) spawn_burst(active_x(), active_y(), 14);
            log(pc.name + " casts " + sp.name + "!");
        } else if (sp.id == 3 || sp.id == 55) { // Strength / Major Blessing
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            bless_turns_ += (sp.id == 55) ? 16 : 10;
            if (sp.id == 55) haste_turns_ += 10;
            for (auto& m : party_pcs_) {
                if (m.main_status == 1) {
                    m.status[1] = static_cast<int16_t>(std::min<int>(8, m.status[1] + 8));
                    if (sp.id == 55) {
                        m.status[3] = static_cast<int16_t>(std::min<int>(8, m.status[3] + 8));
                        m.status[0] = static_cast<int16_t>(std::min<int>(8, m.status[0] + 4));
                        mark_poisoned_weapon(m);
                    }
                }
            }
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            if (mode_ == GameMode::Town) spawn_burst(active_x(), active_y(), 15);
            log(pc.name + " casts " + sp.name + "!");
        } else if (sp.id == 14) { // Envenom
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            pc.status[0] = static_cast<int16_t>(std::min<int>(8, pc.status[0] + 4 + skill / 2));
            mark_poisoned_weapon(pc);
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            if (mode_ == GameMode::Town) spawn_burst(active_x(), active_y(), 15);
            log(pc.name + " coats their weapon in deadly venom!");
        } else if (sp.id == 16 || sp.id == 26 || sp.id == 43 || sp.id == 50 || sp.id == 58) {
            // Summon Beast / Weak Summoning / Summoning / Daemon / Major Summoning
            if (mode_ != GameMode::Town) { log("Summon in town or combat."); return; }
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            static constexpr uint8_t kBeasts[3] = {78, 82, 108};           // Cave Rat, Bat, Lizard
            static constexpr uint8_t kWeak[4]   = {115, 117, 72, 118};     // Wolf, Bear, Giant Lizard, Giant Spider
            static constexpr uint8_t kMid[4]    = {54, 155, 160, 161};     // Cave Giant, Hill Giant, Fire Golem, Ice Golem
            static constexpr uint8_t kMajor[4]  = {85, 159, 162, 163};     // Demon, Golem of Blades, Jeweled Golem, Demon Golem
            const uint8_t spc = (sp.id == 16) ? kBeasts[rng_() % 3]
                              : (sp.id == 26) ? kWeak[rng_() % 4]
                              : (sp.id == 43) ? kMid[rng_() % 4]
                              : (sp.id == 50) ? static_cast<uint8_t>(85)   // Demon
                                              : kMajor[rng_() % 4];
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            summon_ally(spc, sp.id == 58 ? 2 : 1);
        } else if (sp.id == 29) { // Resist Magic
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            for (auto& m : party_pcs_) {
                if (m.main_status == 1) {
                    m.status[5] = static_cast<int16_t>(std::min<int>(8, m.status[5] + 6 + skill / 2));
                }
            }
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            if (mode_ == GameMode::Town) spawn_burst(active_x(), active_y(), 14);
            log(pc.name + " shields the party with Resist Magic!");
        } else if (sp.id == 35) { // Simulacrum
            if (mode_ != GameMode::Town) { log("Cast Simulacrum in town or combat."); return; }
            if (captured_soul_ == 0) { log("No soul captured yet! Cast Capture Soul on a monster first."); return; }
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            summon_ally(captured_soul_, 1);
        } else if (sp.id == 38) { // Stealth
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            stealth_turns_ += 10 + skill;
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            if (mode_ == GameMode::Town) spawn_burst(active_x(), active_y(), 14);
            log(pc.name + " shrouds the party in Stealth!");
        } else if (sp.id == 53) { // Flight
            if (mode_ != GameMode::Outdoors) { log("Flight can only be cast outdoors."); return; }
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            flying_turns_ += 12 + skill * 2;
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            log(pc.name + " lifts the party into Flight (" + std::to_string(flying_turns_) + " turns)!");
        } else if (sp.id == 54) { // Shockwave
            if (mode_ != GameMode::Town) { log("No enemies outdoors."); return; }
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            if (sfx_enabled_) assets_.play_sound(kSfxFire);
            for (auto& m : active_creatures_) {
                if (!m.active || m.species == 0 || m.attitude != 1) continue;
                const int d = std::max(std::abs(m.x - active_x()), std::abs(m.y - active_y()));
                if (d <= 6 && is_tile_visible(m.x, m.y)) {
                    spawn_burst(m.x, m.y, 14, 220);
                    deal_damage_to_monster(pc, m, 24 + d * 4 + static_cast<int>(rng_() % 20) + skill * 2, "shocks");
                }
            }
            if (encounter_.active && !has_live_hostiles()) { end_outdoor_encounter(true); return; }
        } else if (sp.id == 56) { // Mass Paralysis
            if (mode_ != GameMode::Town) { log("No enemies outdoors."); return; }
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            int cnt = 0;
            for (auto& m : active_creatures_) {
                if (!m.active || m.species == 0 || m.attitude != 1) continue;
                const int d = std::max(std::abs(m.x - active_x()), std::abs(m.y - active_y()));
                if (d <= 5 && is_tile_visible(m.x, m.y)) {
                    m.asleep += 7 + skill;
                    spawn_burst(m.x, m.y, 14, 180);
                    spawn_floating_text(m.x, m.y, "PARALYZED!", {220, 220, 90, 255});
                    ++cnt;
                }
            }
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            log(pc.name + " casts Mass Paralysis (" + std::to_string(cnt) + " paralyzed)!");
        } else if (sp.id == 57) { // Protection
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            for (auto& m : party_pcs_) {
                if (m.main_status == 1) {
                    m.status[5] = static_cast<int16_t>(std::min<int>(8, m.status[5] + 8));
                }
            }
            pc.status[4] = static_cast<int16_t>(std::min<int>(8, pc.status[4] + 5 + skill / 3));
            if (sfx_enabled_) assets_.play_sound(kSfxMage);
            if (mode_ == GameMode::Town) {
                spawn_burst(active_x(), active_y(), 15);
                spawn_floating_text(active_x(), active_y(), "INVULN!", {255, 240, 120, 255});
            }
            log(pc.name + " casts Protection (Party Magic Res + Invulnerability)!");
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
                if (m.main_status == 1) {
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
        } else if (sp.id == 4) { // Location
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            if (sfx_enabled_) assets_.play_sound(kSfxPriest);
            log("Location: Outdoors (" + std::to_string(out_x_) + "," + std::to_string(out_y_) +
                ") Town (" + std::to_string(active_x()) + "," + std::to_string(active_y()) + ").");
        } else if (sp.id == 5 || sp.id == 42) { // Sanctuary / Mass Sanctuary
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            stealth_turns_ += (sp.id == 42 ? 16 : 10) + skill;
            if (sfx_enabled_) assets_.play_sound(kSfxPriest);
            if (mode_ == GameMode::Town) spawn_burst(active_x(), active_y(), 15);
            log(pc.name + " casts " + sp.name + "! Enemies ignore you.");
        } else if (sp.id == 6) { // Symbiosis
            int best_pc = -1;
            for (int i = 0; i < 6; ++i) {
                if (i == selected_pc_) continue;
                auto& m = party_pcs_[static_cast<size_t>(i)];
                if (m.main_status == 1 && m.cur_health < m.max_health) {
                    if (best_pc < 0 || (m.max_health - m.cur_health) >
                        (party_pcs_[static_cast<size_t>(best_pc)].max_health - party_pcs_[static_cast<size_t>(best_pc)].cur_health))
                        best_pc = i;
                }
            }
            if (best_pc < 0) { log("No injured ally for Symbiosis."); return; }
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            const int heal = 16 + skill * 2;
            const int self_dmg = std::max(2, heal / 2 - skill / 3);
            auto& target = party_pcs_[static_cast<size_t>(best_pc)];
            target.cur_health = static_cast<int16_t>(std::min<int>(target.max_health, target.cur_health + heal));
            pc.cur_health = static_cast<int16_t>(std::max(1, pc.cur_health - self_dmg));
            if (sfx_enabled_) assets_.play_sound(kSfxHeal);
            log(pc.name + " shares vitality with " + target.name + " (+" + std::to_string(heal) + " HP).");
        } else if (sp.id == 8) { // Ritual - Sanctify
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            if (mode_ == GameMode::Town) {
                fields_.erase(std::remove_if(fields_.begin(), fields_.end(), [&](const FloorField& f) {
                    return f.kind > 0 && std::abs(f.x - active_x()) <= 2 && std::abs(f.y - active_y()) <= 2;
                }), fields_.end());
                spawn_burst(active_x(), active_y(), 15);
            }
            bless_turns_ += 6;
            if (sfx_enabled_) assets_.play_sound(kSfxPriest);
            log(pc.name + " sanctifies the ground!");
        } else if (sp.id == 15 || sp.id == 34 || sp.id == 43 || sp.id == 50) {
            // Summon Spirit / Sticks to Snakes / Summon Host / Summon Guardian
            if (mode_ != GameMode::Town) { log("Summon in town or combat."); return; }
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            static constexpr uint8_t kSpirits[3] = {65, 61, 125}; // Spirit, Ghost, Shade
            if (sfx_enabled_) assets_.play_sound(kSfxPriest);
            if (sp.id == 15) summon_ally(kSpirits[rng_() % 3], 1);
            else if (sp.id == 34) summon_ally(100, 2 + (skill >= 6 ? 1 : 0)); // Asps
            else if (sp.id == 43) { summon_ally(65, 2); summon_ally(125, 2); } // 4 spirits/shades
            else summon_ally(122, 1); // Guardian
        } else if (sp.id == 23) { // Detect Life
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            detect_life_turns_ += 15 + skill;
            show_minimap_ = true;
            int hostiles = 0;
            for (const auto& m : active_creatures_) if (m.active && m.species != 0 && m.attitude == 1) ++hostiles;
            if (sfx_enabled_) assets_.play_sound(kSfxPriest);
            log(pc.name + " senses " + std::to_string(hostiles) + " hostile creature(s) nearby!");
        } else if (sp.id == 24 || sp.id == 27 || sp.id == 28 || sp.id == 36 || sp.id == 61) {
            // Cure Paralysis / Cure Disease / Restore Mind / Cleanse / Major Cleansing
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            for (auto& m : party_pcs_) {
                if (m.main_status != 1) continue;
                if (sp.id == 24 || sp.id == 61) { m.status[11] = 0; m.status[12] = 0; m.status[6] = 0; }
                if (sp.id == 27 || sp.id == 36 || sp.id == 61) { m.status[7] = 0; m.status[6] = 0; }
                if (sp.id == 28 || sp.id == 61) { m.status[9] = 0; }
                if (sp.id == 61) { m.status[2] = 0; }
            }
            if (sfx_enabled_) assets_.play_sound(kSfxHeal);
            if (mode_ == GameMode::Town) spawn_burst(active_x(), active_y(), 15);
            log(pc.name + " casts " + sp.name + "!");
        } else if (sp.id == 31 || sp.id == 53) { // Curse All / Pestilence
            if (mode_ != GameMode::Town) { log("No enemies outdoors."); return; }
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            int cnt = 0;
            for (auto& m : active_creatures_) {
                if (!m.active || m.species == 0 || m.attitude != 1) continue;
                const int d = std::max(std::abs(m.x - active_x()), std::abs(m.y - active_y()));
                if (d <= 8 && is_tile_visible(m.x, m.y)) {
                    if (sp.id == 31) m.slow += 6 + skill;
                    else m.poison += 10 + skill * 2;
                    spawn_burst(m.x, m.y, 15, 180);
                    ++cnt;
                }
            }
            if (sfx_enabled_) assets_.play_sound(kSfxPriest);
            log(pc.name + " casts " + sp.name + " (" + std::to_string(cnt) + " afflicted)!");
        } else if (sp.id == 35) { // Martyr's Shield
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            pc.status[10] = static_cast<int16_t>(std::min<int>(8, pc.status[10] + 6 + skill / 2));
            if (sfx_enabled_) assets_.play_sound(kSfxPriest);
            if (mode_ == GameMode::Town) spawn_burst(active_x(), active_y(), 15);
            log(pc.name + " is surrounded by Martyr's Shield!");
        } else if (sp.id == 37) { // Firewalk
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            firewalk_turns_ += 12 + skill * 2;
            if (sfx_enabled_) assets_.play_sound(kSfxPriest);
            log(pc.name + " grants Firewalk (" + std::to_string(firewalk_turns_) + " turns)!");
        } else if (sp.id == 44) { // Shatter
            if (mode_ != GameMode::Town) { log("Cast Shatter in town or dungeons."); return; }
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            const int dim = town_dim();
            int broken = 0;
            for (int dx = -1; dx <= 1; ++dx) {
                for (int dy = -1; dy <= 1; ++dy) {
                    if (dx == 0 && dy == 0) continue;
                    const int nx = active_x() + dx, ny = active_y() + dy;
                    if (nx > 0 && ny > 0 && nx < dim - 1 && ny < dim - 1) {
                        uint8_t& tile = town_terrain_[static_cast<size_t>(nx * dim + ny)];
                        if (tables_.is_impassable(tile) && tile >= 5 && tile <= 35) {
                            tile = 2;
                            spawn_burst(nx, ny, 13, 220);
                            ++broken;
                        }
                    }
                }
            }
            if (sfx_enabled_) assets_.play_sound(kSfxFire);
            log(broken > 0 ? ("Shatter crumbles " + std::to_string(broken) + " rock wall(s)!")
                           : "The earth shakes, but no rock walls are adjacent.");
        } else if (sp.id == 47 || sp.id == 54) { // Revive / Revive All
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            if (sp.id == 47) {
                int best_pc = selected_pc_;
                for (int i = 0; i < 6; ++i) {
                    auto& m = party_pcs_[static_cast<size_t>(i)];
                    if (m.main_status == 1 &&
                        (m.max_health - m.cur_health) >
                        (party_pcs_[static_cast<size_t>(best_pc)].max_health - party_pcs_[static_cast<size_t>(best_pc)].cur_health))
                        best_pc = i;
                }
                auto& target = party_pcs_[static_cast<size_t>(best_pc)];
                target.cur_health = target.max_health;
                target.status[2] = 0;
                target.status[7] = 0;
                log(pc.name + " fully revives " + target.name + "!");
            } else {
                for (auto& m : party_pcs_) {
                    if (m.main_status == 1) {
                        m.cur_health = m.max_health;
                        m.status[2] = 0;
                        m.status[7] = 0;
                    }
                }
                log(pc.name + " casts Revive All! The whole party is restored!");
            }
            if (sfx_enabled_) assets_.play_sound(kSfxHeal);
            if (mode_ == GameMode::Town) spawn_burst(active_x(), active_y(), 15);
        } else if (sp.id == 48) { // Hyperactivity
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            haste_turns_ += 10;
            for (auto& m : party_pcs_) {
                if (m.main_status == 1) {
                    m.status[11] = 0;
                    m.status[3] = static_cast<int16_t>(std::max<int>(6, std::min<int>(8, m.status[3] + 6)));
                }
            }
            if (sfx_enabled_) assets_.play_sound(kSfxPriest);
            if (mode_ == GameMode::Town) spawn_burst(active_x(), active_y(), 15);
            log(pc.name + " energizes the party with Hyperactivity!");
        } else if (sp.id == 49) { // Destone
            bool cured = false;
            for (auto& m : party_pcs_) {
                if (m.main_status == 4) { // Stoned
                    m.main_status = 1;
                    m.cur_health = std::max<int16_t>(1, static_cast<int16_t>(m.max_health / 2));
                    cured = true;
                    log(pc.name + " restores " + m.name + " from stone!");
                }
            }
            if (!cured) { log("No petrified party member to Destone."); return; }
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            if (sfx_enabled_) assets_.play_sound(kSfxHeal);
        } else if (sp.id == 51) { // Mass Charm
            if (mode_ != GameMode::Town) { log("No enemies outdoors."); return; }
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            int cnt = 0;
            for (auto& m : active_creatures_) {
                if (!m.active || m.species == 0 || m.attitude != 1) continue;
                const int d = std::max(std::abs(m.x - active_x()), std::abs(m.y - active_y()));
                if (d <= 8 && is_tile_visible(m.x, m.y) &&
                    (tables_.monster_lvl(m.species) <= skill * 3 + 4 || (rng_() % 3 == 0))) {
                    m.attitude = 0;
                    spawn_burst(m.x, m.y, 15, 180);
                    spawn_floating_text(m.x, m.y, "CHARMED!", {255, 160, 240, 255});
                    ++cnt;
                }
            }
            if (sfx_enabled_) assets_.play_sound(kSfxPriest);
            log(pc.name + " casts Mass Charm (" + std::to_string(cnt) + " charmed)!");
        } else if (sp.id == 52) { // Protective Circle
            if (mode_ != GameMode::Town) { log("Cast Protective Circle in town or combat."); return; }
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            for (int dx = -1; dx <= 1; ++dx) {
                for (int dy = -1; dy <= 1; ++dy) {
                    if (dx == 0 && dy == 0) continue;
                    add_field(active_x() + dx, active_y() + dy, 0, 1, 10, 3);
                }
            }
            spawn_burst(active_x(), active_y(), 15);
            if (sfx_enabled_) assets_.play_sound(kSfxPriest);
            log(pc.name + " raises a Protective Circle!");
        } else if (sp.id == 58) { // Avatar
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            pc.status[1] = 8; // Bless
            pc.status[3] = 8; // Haste
            pc.status[4] = 8; // Invulnerable
            pc.status[5] = 8; // Magic Resist
            pc.status[10] = 8; // Martyr's Shield
            bless_turns_ += 12;
            haste_turns_ += 8;
            if (sfx_enabled_) assets_.play_sound(kSfxLevelUp);
            if (mode_ == GameMode::Town) {
                spawn_burst(active_x(), active_y(), 15, 260);
                spawn_floating_text(active_x(), active_y(), "AVATAR!", {255, 240, 90, 255});
            }
            log(pc.name + " becomes a divine AVATAR!");
        } else if (sp.id == 60) { // Word of Recall
            if (mode_ != GameMode::Outdoors) { log("Word of Recall can only be cast outdoors."); return; }
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            out_x_ = 428;
            out_y_ = 447;
            if (sfx_enabled_) assets_.play_sound(kSfxPriest);
            log("Word of Recall teleports the party back to Fort Emergence!");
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
                if (m.main_status == 1) {
                    m.cur_health = static_cast<int16_t>(std::min<int>(m.max_health, m.cur_health + amt));
                }
            }
            if (sfx_enabled_) assets_.play_sound(kSfxHeal);
            if (mode_ == GameMode::Town) {
                spawn_burst(active_x(), active_y(), 15);
                spawn_floating_text(active_x(), active_y(), "+" + std::to_string(amt), {85, 240, 110, 255});
            }
            log(pc.name + " heals party (+" + std::to_string(amt) + " HP).");
        } else if (sp.id == 33) { // Remove Curse
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
            int cured = 0;
            for (auto& m : party_pcs_) {
                for (auto& it : m.items) {
                    if (it.cursed) { // as in the EXE: the curse is the ability code
                        it.cursed = false;
                        it.ability = 0;
                        it.raw[10] = 0;
                        ++cured;
                    }
                }
            }
            if (sfx_enabled_) assets_.play_sound(kSfxHeal);
            log(cured > 0 ? ("Lifted curses from " + std::to_string(cured) + " item(s)!")
                          : "No cursed items carried.");
        } else if (sp.id == 40 || sp.id == 56) { // Raise Dead / Resurrect
            bool revived = false;
            // A PC at 0 health is alive (EXE model); Raise Dead brings back the
            // dead (main_status 2), Resurrect the dead and dust (2, 3).
            for (auto& m : party_pcs_) {
                if (m.main_status == 2 || (sp.id == 56 && m.main_status == 3)) {
                    if (!revived) pc.cur_sp = static_cast<int16_t>(pc.cur_sp - sp.sp_cost);
                    m.main_status = 1;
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
        if (pc.main_status == 1) { any_alive = true; break; }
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
                                  if (pc.main_status >= 1 && pc.main_status <= 3) { // the dead come back too
                                      pc.main_status = 1;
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

void Engine::attack_monster(TownCreature& m, bool ranged) {
    stealth_turns_ = 0;
    if (ranged && m.attitude != 1) {
        trigger_town_hostility("You assaulted a citizen!");
    }
    int attacker = selected_pc_;
    if (party_pcs_[static_cast<size_t>(attacker)].main_status != 1) {
        attacker = -1;
        for (int i = 0; i < 6; ++i) {
            if (party_pcs_[static_cast<size_t>(i)].main_status == 1) {
                attacker = i;
                break;
            }
        }
    }
    if (attacker < 0) {
        log("No conscious party member!");
        return;
    }

    if (ranged) {
        // Missiles are the EXE's (FUN_1018_3566 / 38ba).
        last_ranged_ap_ = pc_fire(attacker, m.x, m.y);
        return;
    }

    // Melee is the EXE's (FUN_1018_0edd).
    const int mi = creature_index(&m);
    if (mi >= 0) pc_melee(attacker, static_cast<size_t>(mi));
    if (encounter_.active && !has_live_hostiles()) {
        end_outdoor_encounter(true);
    }
}

// The slot of the first equipped weapon (variety 1 or 2) becomes the
// poisoned blade (PC + 0x6fc), else none (24).
void Engine::mark_poisoned_weapon(PcRecord& pc) {
    pc.weap_poisoned = 24;
    int best = 24;
    for (const auto& it : pc.items)
        if (it.equipped && (it.variety == 1 || it.variety == 2) && it.slot_index >= 0 && it.slot_index < best) best = it.slot_index;
    pc.weap_poisoned = static_cast<int16_t>(best);
}

void Engine::fire_ranged_at_nearest() {
    auto* best = find_nearest_visible_hostile(12);
    if (!best) {
        log("No visible hostile within range 4.");
        return;
    }
    attack_monster(*best, true);
    if (last_ranged_ap_ > 0) consume_ap(last_ranged_ap_);
}

} // namespace e3
