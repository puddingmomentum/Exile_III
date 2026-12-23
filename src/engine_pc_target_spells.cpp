// PC combat spells cast at targets (phase 3a-ii): FUN_1018_b234 (mage) and
// its priest twin hand a spell of Data31 type 2 to FUN_1018_c3d1 (one target,
// DS 0x3d50 = 11) and type 3 to FUN_1018_c5b3 (several, DS 0x3d50 = 14, added
// and removed by FUN_1018_1ae6). The chosen squares go to FUN_1018_1f82,
// which resolves them all. Spells are keyed as the EXE keys them (DS 0x48ca):
// mage spell n is n, priest spell n is 100 + n.
#include "engine.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace e3 {

namespace {
// FUN_1080_0000: whole-number distance between two squares.
int sq_dist(int x0, int y0, int x1, int y1) {
    const int dx = x0 - x1, dy = y0 - y1;
    return static_cast<int>(std::sqrt(static_cast<double>(dx * dx + dy * dy)));
}
int clamp_i(int lo, int hi, int v) { return std::max(lo, std::min(hi, v)); } // FUN_1048_0171
// DS 0x7da: the field codes Spray Fields picks from (get_ran(1, 0, 14)).
constexpr int kSprayCodes[15] = {1, 1, 1, 4, 4, 5, 5, 5, 6, 6, 7, 7, 8, 8, 9};
} // namespace

int Engine::exe_spell_type(int spell) const {
    const int n = spell % 100;
    if (n < 0 || n >= 62) return 0;
    return tables_.pc_spell_type[static_cast<size_t>(spell >= 100 ? 62 + n : n)];
}

// The targeted spells this port resolves (all of Data31 types 2 and 3).
bool Engine::exe_target_spell_ported(int spell) const {
    const int t = exe_spell_type(spell);
    return t == 2 || t == 3;
}

// FUN_1018_c3d1 / c5b3: the pattern the target square shows (DS 0x6dda;
// FUN_1018_1f82's field spells use it too), the range (Data32 0x1fe / 0x1d6)
// and, for type 3, how many targets: a clamp of Int bonus / 2 + level / d
// (Smite 1..8 with d 4, Weak Summoning 1..7 with 4, Summoning 1..6 with 6,
// Major Summoning 1..5 with 8; Flame Arrows d 4, Venom Arrows, Spray Fields,
// Sticks to Snakes 5, Paralyze and Death Arrows Int / 3 + level / 8, Summon
// Host 5), then 1..8. Disease has no entry and keeps the last count.
void Engine::begin_exe_target(int caster, int spell) {
    auto& t = targeting_;
    const int n = spell % 100;
    const auto& pc = party_pcs_[static_cast<size_t>(caster)];
    t = TargetState{};
    t.active = true;
    t.exe = true;
    t.exe_spell = spell;
    t.exe_caster = caster;
    t.exe_multi = exe_spell_type(spell) == 3;
    t.pending_spell = spell >= 100 ? spells_.priest_spells[static_cast<size_t>(n)] : spells_.mage_spells[static_cast<size_t>(n)];
    t.range = spell >= 100 ? tables_.pc_priest_range[static_cast<size_t>(n)] : tables_.pc_mage_range[static_cast<size_t>(n)];
    t.exe_pattern = tables_.single_pattern;
    switch (spell) {
    case 19: t.exe_pattern = tables_.pair_pattern; break;
    case 15: case 18: case 22: case 119: case 126: case 141: t.exe_pattern = tables_.blast_pattern; break;
    case 17: case 28: case 40: case 44: case 51: case 64: case 67: case 145: case 157: t.exe_pattern = tables_.gorgon_pattern; break;
    case 65: case 66: case 153: t.exe_pattern = tables_.disc_pattern; break;
    case 25: case 37: case 159: t.exe_wall = true; t.exe_pattern = tables_.wall_patterns[0]; break; // DS 0x63e = 0
    default: break;
    }
    if (t.exe_multi) {
        const int intel = pc_stat_bonus(caster, 2), lv = pc.level;
        int count = exe_last_count_;
        switch (spell) {
        case 129: count = clamp_i(1, 8, intel / 2 + lv / 4); break;
        case 143: count = 5; break;
        case 27: count = intel / 2 + lv / 4; break;
        case 36: case 134: count = intel / 2 + lv / 5; break;
        case 49: case 61: count = intel / 3 + lv / 8; break;
        case 45: count = intel / 2 + lv / 5; t.exe_pattern = tables_.spray_pattern; break;
        case 26: count = clamp_i(1, 7, intel / 2 + lv / 4); break;
        case 43: count = clamp_i(1, 6, intel / 2 + lv / 6); break;
        case 58: count = clamp_i(1, 5, intel / 2 + lv / 8); break;
        default: break;
        }
        exe_last_count_ = clamp_i(1, 8, count);
        t.exe_left = exe_last_count_;
    }
    if (auto* h = find_nearest_visible_hostile(t.range)) {
        t.x = h->x;
        t.y = h->y;
    } else {
        std::tie(t.x, t.y) = pc_spot(caster);
    }
    log("  Target spell.");
    if (t.exe_multi) log("  (Hit space to cast.)");
    else if (t.exe_wall) log("  (Hit space to rotate.)");
    log(spell >= 100 ? "  (Hit 'p' to cancel.)" : "  (Hit 'm' to cancel.)");
}

// A click or Enter on (x, y): one target casts at once (FUN_1018_1f82);
// several are added, or removed if already chosen (FUN_1018_1ae6), until the
// count is used up.
void Engine::exe_target_pick(int x, int y) {
    auto& t = targeting_;
    if (t.exe_square) {
        t.active = false;
        exe_square_spell(t.exe_caster, t.exe_spell, x, y);
        consume_ap(combat_mode_ ? 6 : 3);
        return;
    }
    if (!t.exe_multi) {
        const std::vector<std::pair<int, int>> one{{x, y}};
        exe_resolve_spell(t.exe_caster, t.exe_spell, one, t.exe_pattern);
        return;
    }
    const int dim = town_dim();
    const auto spot = pc_spot(t.exe_caster);
    if (x < 0 || y < 0 || x >= dim || y >= dim) { log("  Space not in town."); return; }
    if (sight_obscurity_sum(spot.first, spot.second, x, y) > 4) { log("  Can't see target."); return; }
    if (sq_dist(spot.first, spot.second, x, y) > t.range) { log("  Target out of range."); return; }
    if (tables_.obscurity(current_tile(x, y)) == 5 && t.exe_spell != 41) { log("  Target space obstructed."); return; }
    if (has_field_kind(x, y, 6)) { log("  Target in antimagic field."); return; }
    for (auto& s : t.exe_slots) {
        if (s == std::make_pair(x, y)) {
            log("  Target removed.");
            s = {-1, -1};
            ++t.exe_left;
            return;
        }
    }
    for (auto& s : t.exe_slots) {
        if (s.first < 0) {
            log("  Target added.");
            s = {x, y};
            --t.exe_left;
            break;
        }
    }
    if (t.exe_left <= 0) exe_target_space();
}

// Space: a wall turns (DS 0x63e + 1, mod 8); several targets cast now.
void Engine::exe_target_space() {
    auto& t = targeting_;
    if (t.exe_square) {
        exe_target_pick(t.x, t.y);
        return;
    }
    if (t.exe_wall) {
        t.exe_rotation = (t.exe_rotation + 1) % 8;
        t.exe_pattern = tables_.wall_patterns[static_cast<size_t>(t.exe_rotation)];
        return;
    }
    if (!t.exe_multi) {
        exe_target_pick(t.x, t.y);
        return;
    }
    std::vector<std::pair<int, int>> chosen(t.exe_slots.begin(), t.exe_slots.end());
    exe_resolve_spell(t.exe_caster, t.exe_spell, chosen, t.exe_pattern);
}

// FUN_10b0_7174: a dispel on one square. Fire and force walls and stinking
// clouds go; a web 1 time in 6, ice 5 in 6, a sleep cloud 4 in 6, quickfire
// 1 in 8, a blade wall 4 in 7.
void Engine::dispel_square(int x, int y) {
    auto drop = [&](auto pred) {
        fields_.erase(std::remove_if(fields_.begin(), fields_.end(),
                                     [&](const FloorField& f) { return f.x == x && f.y == y && pred(f); }),
                      fields_.end());
    };
    drop([](const FloorField& f) { return (f.kind == 2 && f.col != 4) || f.kind == 3 || (f.kind == 0 && f.col == 2); });
    if (get_ran(1, 1, 6) == 1) drop([](const FloorField& f) { return f.kind == 1; });
    if (get_ran(1, 1, 6) < 6) drop([](const FloorField& f) { return f.kind == 2 && f.col == 4; });
    if (get_ran(1, 1, 6) < 5) drop([](const FloorField& f) { return f.kind == 0 && f.col == 3; });
    if (get_ran(1, 1, 8) == 1) drop([](const FloorField& f) { return f.kind == 7; });
    if (get_ran(1, 1, 7) < 5) drop([](const FloorField& f) { return f.kind == 8; });
}

// FUN_1018_1f82: the spell at each chosen square. "lv" is level / 2 + 1, int
// the Int bonus (FUN_10b0_87af(caster, 2)). The spell points go with the
// first square, whatever happens there; each square must be in sight (under
// 5 obscurity: "  Can't see target."), in town, in range (Data32 0x1fe /
// 0x1d6), not a wall (but for Dispel Barrier) and not in antimagic. The first
// good square takes 5 action points (FUN_10b0_a346(5)). Damage to the
// squares of Flame Arrows, Smite and Death Arrows comes after all are aimed.
// See docs/specials.md for each spell.
void Engine::exe_resolve_spell(int caster, int spell, const std::vector<std::pair<int, int>>& targets,
                               const std::array<uint8_t, 81>& pattern) {
    targeting_.active = false;
    auto& pc = party_pcs_[static_cast<size_t>(caster)];
    const int n = spell % 100;
    const int lv = pc.level / 2 + 1;
    const int intel = pc_stat_bonus(caster, 2);
    const int range = spell >= 100 ? tables_.pc_priest_range[static_cast<size_t>(n)] : tables_.pc_mage_range[static_cast<size_t>(n)];
    // Mindduel takes nothing here; Simulacrum takes its soul's level (DS 0x48d4).
    const int cost = spell == 52 ? 0 : (spell == 35 ? simulacrum_cost_ :
                     (spell >= 100 ? tables_.pc_priest_cost[static_cast<size_t>(n)] : tables_.pc_mage_cost[static_cast<size_t>(n)]));
    last_caster_ = caster; // DS 0x6ea4
    const auto spot = pc_spot(caster);
    const int dim = town_dim();
    auto sound = [&](int s) { if (sfx_enabled_) assets_.play_sound(static_cast<uint16_t>(s)); };
    auto missile = [&](std::pair<int, int> to, int gfx) { spawn_projectile(spot.first, spot.second, to.first, to.second, gfx, -1, 200); };

    uint8_t summon_species = 0; // drawn once, before the squares
    if (spell == 16) summon_species = tables_.summon_beast[static_cast<size_t>(get_ran(1, 0, 4))];
    if (spell == 26) summon_species = tables_.summon_weak[static_cast<size_t>(get_ran(1, 0, 19))];
    if (spell == 43) summon_species = tables_.summon_normal[static_cast<size_t>(get_ran(1, 0, 15))];
    if (spell == 58) summon_species = tables_.summon_major[static_cast<size_t>(get_ran(1, 0, 15))];

    bool paid = false, acted = false;
    std::array<std::pair<int, int>, 8> hit{};
    std::array<int, 8> later_amount{}, later_kind{};
    for (size_t i = 0; i < targets.size() && i < 8; ++i) {
        const auto tg = targets[i];
        if (tg.first < 0) continue;
        if (!paid) {
            pc.cur_sp = static_cast<int16_t>(std::max(0, pc.cur_sp - std::max(0, cost)));
            paid = true;
        }
        const int x = tg.first, y = tg.second;
        if (sight_obscurity_sum(spot.first, spot.second, x, y) > 4) { log("  Can't see target."); continue; }
        if (x < 0 || y < 0 || x >= dim || y >= dim) { log("  Space not in town."); continue; }
        if (sq_dist(spot.first, spot.second, x, y) > range) { log("  Target out of range."); continue; }
        if (tables_.obscurity(current_tile(x, y)) == 5 && spell != 41) { log("  Target space obstructed."); continue; }
        if (has_field_kind(x, y, 6)) { log("  Target in antimagic field."); continue; }
        acted = true;
        hit[i] = tg;

        // Fields and areas at the square, with the picker's pattern.
        int code = -1;
        switch (spell) {
        case 8: case 28: case 65: code = 1; break;
        case 5: case 17: code = 5; break;
        case 15: case 66: code = 7; break;
        case 25: case 44: case 126: code = 4; break;
        case 37: case 64: code = 8; break;
        case 51: code = 6; break;
        case 19: case 67: code = 12; break;
        case 18: case 119: case 145: code = 11; break;
        case 159: code = 9; break;
        case 45: code = kSprayCodes[get_ran(1, 0, 14)]; break;
        default: break;
        }
        if (code >= 0) {
            pattern_effect(pattern, tg, code, caster);
            continue;
        }
        switch (spell) {
        case 60: add_field(x, y, 0, 7, 16, 7); continue; // FUN_1038_0788
        case 42: case 59: { // the barriers: FUN_1038_0554 / 066e
            sound(0x44);
            square_damage(x, y, get_ran(spell == 42 ? 3 : 7, 2, 7), 1, true, 1, caster);
            if (spell == 42) add_field(x, y, 0, 0, -1, 2);
            else add_field(x, y, 0, 1, -1, 3);
            log("  You create the barrier.");
            continue;
        }
        // Missiles.
        case 157: {
            missile(tg, 9);
            const int s = std::min(18, lv * 7 / 10 + intel * 2);
            pattern_effect(tables_.gorgon_pattern, tg, s + 0x82, caster);
            continue;
        }
        case 1: case 31: {
            const int amount = spell == 1 ? get_ran(2, 1, 4) : get_ran(std::min(20, lv + intel), 1, 4);
            missile(tg, 6);
            sound(11);
            square_damage(x, y, amount, spell == 1 ? 3 : 5, true, 0, caster);
            continue;
        }
        case 27: missile(tg, 4); later_amount[i] = get_ran(2, 1, 4); later_kind[i] = 1; continue;
        case 129: missile(tg, 6); later_amount[i] = get_ran(2, 1, 5); later_kind[i] = 5; continue;
        case 114: {
            const int amount = get_ran(std::min(7, lv / 2 + intel + 2), 1, 4);
            missile(tg, 14);
            sound(24);
            square_damage(x, y, amount, 4, true, 0, caster);
            continue;
        }
        case 11: {
            const int amount = get_ran(std::min(10, lv / 3 + intel + 1), 1, 6);
            missile(tg, 2);
            sound(11);
            square_damage(x, y, amount, 1, true, 0, caster);
            continue;
        }
        case 22: case 141: {
            int dice = std::min(9, lv * 2 / 3 + intel + 1) + 1;
            missile(tg, 2);
            if (spell == 141) dice = dice * 14 / 10;
            else if (dice > 10) dice = dice * 8 / 10;
            if (dice <= 0) dice = 1;
            pattern_effect(tables_.blast_pattern, tg, dice + 0x32, caster);
            continue;
        }
        case 40: {
            missile(tg, 2);
            int dice = std::min(12, lv * 2 / 3 + intel + 1) + 2;
            if (dice > 20) dice = dice * 8 / 10;
            pattern_effect(tables_.gorgon_pattern, tg, dice + 0x32, caster);
            continue;
        }
        case 48: {
            missile(tg, 9);
            sound(11);
            const int amount = get_ran(3, 0, 10) + pc.level * 2;
            square_damage(x, y, amount + 40, 3, true, 0, caster);
            continue;
        }
        case 61:
            missile(tg, 9);
            later_amount[i] = get_ran(3, 0, 10) + pc.level + intel * 3;
            later_kind[i] = 3;
            continue;
        // Summons (FUN_1090_3f2c, friendly), "  Summon failed." if no room.
        case 16: case 26: case 35: case 43: case 58: case 50: case 63: case 115: case 134: case 143: case 150: {
            missile(tg, 8);
            uint8_t sp = summon_species;
            int turns = 0;
            switch (spell) {
            case 16: turns = get_ran(3, 1, 4) + intel; break;
            case 35: sp = simulacrum_species_; turns = get_ran(3, 1, 4) + intel; break;
            case 26: turns = get_ran(4, 1, 3) + intel; break;
            case 43: turns = get_ran(5, 1, 4) + intel; break;
            case 58: turns = get_ran(7, 1, 4) + intel; break;
            case 50: sp = 0x55; turns = get_ran(5, 1, 4) + intel; break;
            case 63: sp = 0x50; turns = get_ran(3, 1, 4); break;
            case 115: sp = 0x7d; turns = get_ran(2, 1, 5) + intel; break;
            case 134: sp = get_ran(1, 0, 7) == 1 ? 0x64 : 0x63; turns = get_ran(2, 1, 5) + intel; break;
            case 143: sp = i == 0 ? 0x7e : 0x7d; turns = get_ran(2, 1, 4) + intel; break;
            default: sp = 0x7a; turns = get_ran(6, 1, 4) + intel; break; // 150
            }
            if (!summon_creature(sp, x, y, 2, turns)) log("  Summon failed.");
            continue;
        }
        default: break;
        }

        // The rest act on the creature there (FUN_1080_0fa1).
        int ci = -1;
        for (size_t k = 0; k < active_creatures_.size() && ci < 0; ++k) {
            const auto& c = active_creatures_[k];
            if (!c.active || c.species == 0) continue;
            if (x >= c.x && x < c.x + tables_.monster_width(c.species) && y >= c.y && y < c.y + tables_.monster_height(c.species))
                ci = static_cast<int>(k);
        }
        if (ci < 0) { log("  Nobody there"); continue; }
        auto& m = active_creatures_[static_cast<size_t>(ci)];
        if (m.attitude % 2 != 1 && spell != 7 && spell != 34)
            trigger_town_hostility("You attacked " + monster_name(m.species) + "."); // FUN_1070_23b9
        const int mlevel = tables_.monster_lvl(m.species);
        switch (spell) {
        case 7: scry_monster(m); break;
        case 34: capture_soul(m); break;
        case 52: { // a caster to duel and a smoky crystal (ability 0x44), used up
            if (tables_.monst_mu[m.species] == 0 && tables_.monst_cl[m.species] == 0) { log("  Can't duel: no magic."); break; }
            size_t slot = 0;
            while (slot < pc.items.size() && slot < 24 && (pc.items[slot].variety == 0 || pc.items[slot].raw[10] != 0x44)) ++slot;
            if (slot >= pc.items.size() || slot >= 24) { log("  You need a smoky crystal."); break; }
            auto& it = pc.items[slot];
            if (it.raw[7] != 0) {
                it.raw[7] = static_cast<uint8_t>(it.raw[7] - 1);
                it.charges = it.raw[7];
                if (it.raw[7] == 0) pc.items.erase(pc.items.begin() + static_cast<long>(slot));
            }
            mindduel(caster, m);
            break;
        }
        case 4: monster_affect(m, 0, get_ran(intel + 2, 1, 6)); break;
        case 24: monster_affect(m, 0, get_ran(std::min(20, pc.level / 2 + intel), 1, 8)); break;
        case 10: case 36: monster_affect(m, 2, intel / 2 + 2); break;
        case 30: monster_affect(m, 2, intel / 2 + 4); break;
        case 46: monster_affect(m, 2, intel / 2 + 8); break;
        case 12: monster_affect(m, 3, get_ran(1, 0, 1) + intel + 2); break;
        case 13: monster_affect(m, 9, intel / 3 + 1); break;
        case 49: monster_sleep(m, -10, 12, 1000); break;
        case 109: monster_affect(m, 1, intel + 4); break;
        case 112: monster_affect(m, 1, intel + 2); break;
        case 122: monster_affect(m, 1, pc.level / 2 + 2); break;
        case 117: monster_sleep(m, -(pc.level / 8 + intel), 0, 0); break;
        case 118: monster_affect(m, 7, get_ran(1, 0, 1) + intel + 2); break;
        case 103: case 132: case 155: {
            const bool demon = spell == 155;
            if (monster_m_type(m.species) != (demon ? 7 : 8)) { log(demon ? "  Not a demon." : "  Not undead."); break; }
            const int roll = get_ran(1, 0, demon ? 100 : 90);
            const int row = demon ? clamp_i(0, 19, lv * 4 - mlevel + 10) : clamp_i(0, 19, intel * 2 + lv * 4 - mlevel / 2 + 3);
            if (tables_.skill_chance[static_cast<size_t>(row)] < roll) {
                log(demon ? "  Demon resisted." : "  Monster resisted.");
                break;
            }
            int amount = demon ? get_ran(intel * 2 + 8, 1, 11) : get_ran(spell == 103 ? 2 : 6, 1, 14);
            if (pbyte(0xac) == 3) amount += demon ? 25 : 10; // a member of Anama
            // FUN_1018_a7f9(square, amount, 4, 0, caster): the caster's
            // number stands where the mode goes.
            square_damage(m.x, m.y, amount, 4, false, caster, caster);
            break;
        }
        default: break;
        }
    }
    for (size_t i = 0; i < 8; ++i) {
        if (later_amount[i] > 0) square_damage(hit[i].first, hit[i].second, later_amount[i], later_kind[i], true, 0, caster);
    }
    if (acted && combat_mode_) consume_ap(5);
}

} // namespace e3
