// PC spells cast at a square (phase 3b): FUN_10b0_3a72 / 4937 put the game
// in DS 0x3d50 = 3 with the spell (DS 0x55be: mage n, priest 100 + n) and the
// caster (DS 0x55c0, FUN_10b0_8837); a click goes to FUN_10b0_6032. Out of
// combat that is every spell below; in combat the mage spells of Data31 type
// 2 go to FUN_1018_1f82 instead, leaving Unlock, Dispel Barrier and the
// priest's Sanctify and Move Mountains.
#include "engine.hpp"

#include <algorithm>
#include <cmath>

namespace e3 {

namespace {
// FUN_1080_0000: whole-number distance between two squares.
int sq_dist(int x0, int y0, int x1, int y1) {
    const int dx = x0 - x1, dy = y0 - y1;
    return static_cast<int>(std::sqrt(static_cast<double>(dx * dx + dy * dy)));
}
// Data48 0x298a: the lock table by caster level (min(level, 19)).
constexpr int kLockLevel[20] = {150, 120, 100, 90, 80, 80, 80, 70, 70, 70, 70, 70, 67, 62, 57, 52, 47, 42, 40, 40};
} // namespace

bool Engine::exe_square_spell_ported(int spell) const {
    switch (spell) {
    case 7: case 18: case 34: case 42: case 51: case 59: case 60: return !combat_mode_;
    case 20: case 41: case 108: case 116: case 145: return spell != 145 || !combat_mode_;
    default: return false;
    }
}

// The pattern each one shows (DS 0x6dda): one square, but Antimagic Cloud,
// the barriers and Quickfire show Data32 0x7da, priest Dispel Field 45 too.
// "  Sanctify which space?" / "  Destroy what?" / "  Target spell.".
void Engine::begin_exe_square(int caster, int spell) {
    auto& t = targeting_;
    const int n = spell % 100;
    t = TargetState{};
    t.active = true;
    t.exe = true;
    t.exe_square = true;
    t.exe_spell = spell;
    t.exe_caster = caster;
    t.pending_spell = spell >= 100 ? spells_.priest_spells[static_cast<size_t>(n)] : spells_.mage_spells[static_cast<size_t>(n)];
    t.range = 64;
    const bool wide = spell == 42 || spell == 51 || spell == 59 || spell == 60 || spell == 145;
    t.exe_pattern = wide ? tables_.gorgon_pattern : tables_.single_pattern;
    std::tie(t.x, t.y) = combat_mode_ ? pc_spot(caster) : std::make_pair(town_x_, town_y_);
    log(spell == 108 ? "  Sanctify which space?" : (spell == 116 ? "  Destroy what?" : "  Target spell."));
}

bool Engine::fire_barrier_at(int x, int y) const {
    return std::any_of(fields_.begin(), fields_.end(), [&](const FloorField& f) {
        return f.x == x && f.y == y && f.kind == 2 && f.col == 0 && f.turns < 0;
    });
}
bool Engine::force_barrier_at(int x, int y) const {
    return std::any_of(fields_.begin(), fields_.end(), [&](const FloorField& f) {
        return f.x == x && f.y == y && f.kind == 3 && f.col == 1 && f.turns < 0;
    });
}

// FUN_10b0_6032: off the town's area "  Can't target outside town." and
// nothing paid; otherwise the spell points go, then a square out of sight
// from the party (over 4 obscurity) says "  Can't see target.".
void Engine::exe_square_spell(int caster, int spell, int x, int y) {
    targeting_.active = false;
    if (mode_ != GameMode::Town || outside_monster_area(x, y)) { log("  Can't target outside town."); return; }
    auto& pc = party_pcs_[static_cast<size_t>(caster)];
    const int n = spell % 100;
    const int cost = spell >= 100 ? tables_.pc_priest_cost[static_cast<size_t>(n)] : tables_.pc_mage_cost[static_cast<size_t>(n)];
    pc.cur_sp = static_cast<int16_t>(std::max(0, pc.cur_sp - std::max(0, cost)));
    if (sight_obscurity_sum(town_x_, town_y_, x, y) > 4) { log("  Can't see target."); return; }
    auto sound = [&](int s) { if (sfx_enabled_) assets_.play_sound(static_cast<uint16_t>(s)); };
    auto creature_there = [&]() {
        return std::any_of(active_creatures_.begin(), active_creatures_.end(), [&](const TownCreature& c) {
            return c.active && c.species != 0 && x >= c.x && x < c.x + tables_.monster_width(c.species) &&
                   y >= c.y && y < c.y + tables_.monster_height(c.species);
        });
    };
    // FUN_10b0_87af(caster, 2) and the town's level (DS 1160:0x2).
    const int intel = pc_stat_bonus(caster, 2);
    auto lock_roll = [&]() { return get_ran(1, 0, 100) - intel * 5 + town_level() / 10 * 5; };
    const int lock_row = kLockLevel[std::min(19, std::max(0, static_cast<int>(pc.level)))];

    switch (spell) {
    case 7: case 34: { // Scry Monster / Capture Soul on the creature there
        TownCreature* m = nullptr;
        for (auto& c : active_creatures_) {
            if (c.active && c.species != 0 && x >= c.x && x < c.x + tables_.monster_width(c.species) &&
                y >= c.y && y < c.y + tables_.monster_height(c.species)) { m = &c; break; }
        }
        if (!m) { log("  No monster there."); break; }
        if (spell == 7) scry_monster(*m);
        else capture_soul(*m);
        break;
    }
    case 18: case 145: // dispel (FUN_1018_9a2b code 11); 119 is in the table but priest 19 never comes here
        log("  You attempt to dispel.");
        pattern_effect(spell == 145 ? tables_.gorgon_pattern : tables_.single_pattern, {x, y}, 11, 7);
        break;
    case 116: // Move Mountains
        log("  You blast the area.");
        crumble_wall(x, y);
        break;
    case 108:
        exe_sanctify(x, y);
        break;
    case 42: case 59: { // the barriers (FUN_1038_0554 / 066e)
        if (tables_.obscurity(current_tile(x, y)) == 5 || creature_there()) { log("  Target space obstructed."); break; }
        bool made = true;
        if (has_field_kind(x, y, 6) && get_ran(1, 0, spell == 42 ? 3 : 2) < (spell == 42 ? 3 : 2)) made = false;
        if (made) {
            fields_.erase(std::remove_if(fields_.begin(), fields_.end(), [&](const FloorField& f) {
                              return f.x == x && f.y == y && f.kind != 6;
                          }),
                          fields_.end());
            if (spell == 42) add_field(x, y, 0, 0, -1, 2);
            else add_field(x, y, 0, 1, -1, 3);
        }
        log(made ? "  You create the barrier." : "  Failed.");
        break;
    }
    case 60: { // FUN_1038_0788: not on a wall, 1 in 2 in antimagic, not on a barrier
        bool made = !tables_.is_solid_wall(current_tile(x, y));
        if (made && has_field_kind(x, y, 6)) made = get_ran(1, 0, 1) != 0;
        if (made && (force_barrier_at(x, y) || fire_barrier_at(x, y))) made = false;
        if (made) {
            fields_.erase(std::remove_if(fields_.begin(), fields_.end(), [&](const FloorField& f) {
                              return f.x == x && f.y == y && f.kind != 1;
                          }),
                          fields_.end());
            add_field(x, y, 0, 7, 16, 7);
        }
        log(made ? "  You create quickfire." : "  Failed.");
        break;
    }
    case 51: { // within 2, in sight of the square, not the far corners (FUN_1038_0b06)
        log("  You create an antimagic cloud.");
        const int dim = town_dim();
        for (int i = 0; i < dim; ++i) {
            for (int j = 0; j < dim; ++j) {
                if (sq_dist(x, y, i, j) > 2 || sight_obscurity_sum(x, y, i, j) >= 5) continue;
                if (std::abs(i - x) >= 2 && std::abs(j - y) >= 2) continue;
                if (tables_.is_solid_wall(current_tile(i, j))) continue;
                add_field(i, j, 0, 3, 12, 6);
            }
        }
        break;
    }
    case 20: { // Unlock, by the door terrain (Data48 doors 0x67.., 0x78.., 0x87..)
        const uint8_t t = current_tile(x, y);
        const int k = t >= 0x87 && t <= 0x8c ? t - 0x87 : (t >= 0x78 && t <= 0x7d ? t - 0x78 : (t >= 0x67 && t <= 0x6c ? t - 0x67 : -1));
        switch (k) {
        case 0: log("  Door already unlocked."); break;
        case 1: case 2: {
            const int r = lock_roll();
            if (135 - lock_row > r) {
                log("  Door unlocked.");
                sound(9);
                set_town_tile(x, y, static_cast<uint8_t>(k == 1 ? t - 1 : t - 2));
            } else {
                sound(0x29);
                log("  Didn't work.");
            }
            break;
        }
        case 3: sound(0x29); log("  Didn't work."); break;
        case 4: log("  It's open, silly!"); break;
        case 5: log("  Doesn't work on portculli."); break;
        default: log("  Wrong terrain type."); break;
        }
        break;
    }
    case 41: { // Dispel Barrier
        const bool fire = fire_barrier_at(x, y);
        if (fire || force_barrier_at(x, y)) {
            int r = lock_roll();
            if (fire) r -= 8;
            if (120 - lock_row > r) {
                log("  Barrier broken.");
                fields_.erase(std::remove_if(fields_.begin(), fields_.end(), [&](const FloorField& f) {
                                  return f.x == x && f.y == y && f.turns < 0 && ((f.kind == 2 && f.col == 0) || (f.kind == 3 && f.col == 1));
                              }),
                              fields_.end());
            } else {
                get_ran(1, 0, 1);
                sound(0x29);
                log("  Didn't work.");
            }
            break;
        }
        const uint8_t t = current_tile(x, y);
        if (t == 0x69 || t == 0x7a || t == 0x89) {
            log("The magic lock breaks!");
            set_town_tile(x, y, static_cast<uint8_t>(t - 2));
            break;
        }
        if (town_id_ == 32) { // the Data41 0x190 barriers: dialog 0xcf9, 6 experience, a flag each
            for (size_t i = 0; i < 16; ++i) {
                if (tables_.town32_barriers[i] != std::make_pair(static_cast<uint8_t>(x), static_cast<uint8_t>(y))) continue;
                run_exe_dialog(0xcf9);
                party_award_xp(6);
                set_pbyte(i < 10 ? static_cast<int>(0xc0a + i) : static_cast<int>(0xbf6 + i), 1);
                set_town_tile(x, y, 0);
                return;
            }
        }
        log("  No barrier there.");
        break;
    }
    default: break;
    }
}

// Scry Monster: sound 0x34, the species marked as seen (party + 0x7ab2 +
// species) and its record shown (FUN_1008_1cd3; the engine's own summary).
void Engine::scry_monster(const TownCreature& m) {
    if (sfx_enabled_) assets_.play_sound(0x34);
    if (m.species < 200) set_pbyte(0x7ab2 + m.species, 1);
    auto rstr = [](uint8_t r) { return r >= 2 ? "Imm" : (r == 1 ? "Res" : "-"); };
    const uint8_t s = m.species;
    std::string body = monster_name(s) + " (Lv " + std::to_string(tables_.monster_lvl(s)) + ")\n" +
                       "HP: " + std::to_string(m.hp) + "/" + std::to_string(m.max_hp) +
                       "  |  Armor: " + std::to_string(tables_.monster_arm(s)) + "\n";
    if (s < 200) {
        body += "Mage: " + std::to_string(tables_.monst_mu[s]) + "  |  Priest: " + std::to_string(tables_.monst_cl[s]) +
                "  |  Breath: " + std::to_string(tables_.monst_breath[s]) + "\n" +
                "Res - Fire:" + rstr(tables_.monst_fire_res[s]) + " Cold:" + rstr(tables_.monst_cold_res[s]) +
                " Pois:" + rstr(tables_.monst_poison_res[s]) + " Mag:" + rstr(tables_.monst_magic_res[s]);
    }
    show_popup("Scry Monster", body);
}

// FUN_1090_3bf8: resisted ("  %s resists.", sound 0x44) when Data48
// 0x1dd0[level / 2] < get_ran(1, 0, 100) x 7 / 10, for ability 12, species
// 123 and the species from 177; else it needs the soul crystal (special item
// 25) and a one-square creature; the species goes in one of the four slots
// at party + 0x791a (drawn, drawn again once if full).
void Engine::capture_soul(TownCreature& m) {
    static constexpr int kSoulResist[20] = {90, 90, 85, 80, 78, 75, 73, 60, 40, 30, 20, 10, 5, 2, 1, 0, 0, 0, 0, 0};
    const int r = get_ran(1, 0, 100) * 7 / 10;
    const int lvl = tables_.monster_lvl(m.species);
    const uint8_t ability = m.species < 200 ? tables_.monst_ability[m.species] : 0;
    if (kSoulResist[std::min(19, lvl / 2)] < r || ability == 12 || m.species == 123 || m.species > 176) {
        log("  " + monster_name(m.species) + " resists.");
        if (sfx_enabled_) assets_.play_sound(0x44);
        return;
    }
    if (pbyte(0x3e) == 0) { log("Capture Soul: No soul crystal."); return; }
    if (tables_.monster_width(m.species) > 1 || tables_.monster_height(m.species) > 1) {
        log("Capture Soul: Monster is too big.");
        return;
    }
    log("  " + monster_name(m.species) + " is recorded.");
    int slot = get_ran(1, 0, 3);
    if (pbyte(0x791a + slot * 2) != 0 || pbyte(0x791b + slot * 2) != 0) slot = get_ran(1, 0, 3);
    set_pbyte(0x791a + slot * 2, m.species);
    set_pbyte(0x791b + slot * 2, 0);
    captured_soul_ = m.species;
    log("Capture Soul: Success!");
    log("  Caught in slot " + std::to_string(slot + 1) + ".");
    if (sfx_enabled_) assets_.play_sound(0x35);
}

// FUN_10b0_6ea7: the caster's edge is (level + int) / 2 - the monster's level
// x 2, + 20 with an ability 0x4b item equipped; up to ten rounds while both
// stand: get_ran(1, 0, 100) + edge + (its dumbfounding - the caster's) x 5 +
// the running score x 5, and d = get_ran(1, 1, 6). Under 30 the caster is
// drained (or, out of points, dumbfounded + 2 and killed past 7); over 70
// the caster drains the creature the same way.
void Engine::mindduel(int caster, TownCreature& m) {
    auto& pc = party_pcs_[static_cast<size_t>(caster)];
    init_monster_sp(m);
    int edge = (pc.level + pc.skills[2]) / 2 - tables_.monster_lvl(m.species) * 2;
    if (has_equipped_ability(caster, 0x4b)) edge += 20;
    if (m.attitude % 2 != 1) trigger_town_hostility("You attacked " + monster_name(m.species) + ".");
    m.attitude = 1;
    log("Mindduel!");
    int score = 0;
    for (int round = 0; round < 10 && pc.main_status == 1 && m.active; ++round) {
        if (sfx_enabled_) assets_.play_sound(1);
        const int r = get_ran(1, 0, 100) + edge + (m.status[9] - pc.status[9]) * 5 + score * 5;
        const int d = get_ran(1, 1, 6);
        if (r < 30) {
            log("  " + pc.name + " is drained " + std::to_string(d) + ".");
            m.sp += d;
            ++score;
            if (pc.cur_sp == 0) {
                pc.status[9] = static_cast<int16_t>(pc.status[9] + 2);
                log("  " + pc.name + " is dumbfounded.");
                if (pc.status[9] > 7) {
                    log("  " + pc.name + " is killed!");
                    kill_pc(caster, 2);
                }
            } else {
                pc.cur_sp = static_cast<int16_t>(std::max(0, pc.cur_sp - d));
            }
        }
        if (r > 70) {
            log("  " + pc.name + " drains " + std::to_string(d) + ".");
            pc.cur_sp = static_cast<int16_t>(pc.cur_sp + d);
            --score;
            if (m.sp == 0) {
                m.status[9] = static_cast<int16_t>(m.status[9] + 2);
                log("  " + monster_name(m.species) + " is dumbfounded.");
                if (m.status[9] > 7) monster_dies(m, caster);
            } else {
                m.sp = std::max(0, m.sp - d);
            }
        }
    }
}

// FUN_10b0_91df: the soul to call, from the four slots (the EXE's dialog
// 0x3dc; here one question per stored soul); it costs its level in spell
// points ("Cast: Not enough spell points."), then a square is picked.
void Engine::begin_simulacrum(int caster, int slot) {
    const int start = slot;
    for (; slot < 4; ++slot) {
        if (pbyte(0x791a + slot * 2) != 0) break;
    }
    if (slot >= 4) {
        if (start == 0) log("  No souls stored."); // the EXE shows its dialog with every slot empty
        return;
    }
    const uint8_t sp = pbyte(0x791a + slot * 2);
    const int lvl = tables_.monster_lvl(sp);
    show_choice_popup("Simulacrum", "Slot " + std::to_string(slot + 1) + ": " + monster_name(sp) + " (level " + std::to_string(lvl) + ")",
                      "Summon", "Next", [this, caster, slot, sp, lvl](bool yes) {
                          if (!yes) { begin_simulacrum(caster, slot + 1); return; }
                          if (party_pcs_[static_cast<size_t>(caster)].cur_sp < lvl) { log("Cast: Not enough spell points."); return; }
                          simulacrum_species_ = sp;
                          simulacrum_cost_ = lvl;
                          begin_exe_target(caster, 35);
                      });
}

// FUN_10b0_682f: Sanctify at the holy places, by town and square; texts
// from FUN_1008_37de / 3812 (list, index). Anywhere else "  Nothing
// happens.".
void Engine::exe_sanctify(int x, int y) {
    const int town = town_id_;
    auto at = [&](int ax, int ay) { return x == ax && y == ay; };
    if (at(0x2c, 2) && town == 0x2c) { list_text(0x3c, 0x1b); return; }
    if (at(0x16, 2) && town == 0x2d) { list_text(0x3c, 0x1b); return; }
    if (at(0xc, 0x13) && town == 0x2e && pbyte(0x253) < 2) {
        list_text(0x3c, 0x67);
        set_pbyte(0x253, 2);
        party_award_xp(6);
        return;
    }
    if (at(0x14, 0xe) && town >= 4 && town <= 7) { // the party is struck down
        list_text(0x34, 0x15);
        for (auto& p : party_pcs_) p.main_status = 0;
        return;
    }
    if (at(0xb, 0xf) && town == 0x30 && pbyte(0x26c) == 0) {
        list_text(0x3c, 0x55);
        set_pbyte(0x26c, 0); // the EXE writes 0: it can be done again
        party_award_xp(6);
        activate_group(200, 1);
        return;
    }
    if ((at(0x2b, 3) || at(0x2b, 4)) && town == 0x33) { list_text(0x3d, 0xd); return; }
    if (at(0x19, 0xd) && town == 0x65 && pbyte(0x47f) == 0) {
        list_text(0x42, 6, 7);
        set_pbyte(0x47f, 1);
        set_pbyte(0x47b, 0x14);
        party_award_xp(10);
        activate_group(200, 3);
        return;
    }
    if (at(0x1c, 0x19) && town == 0x65 && pbyte(0x47e) == 0) {
        activate_group(201, 3);
        list_text(0x42, 8);
        set_pbyte(0x47e, 1);
        set_pbyte(0x47c, 0x14);
        party_award_xp(10);
        return;
    }
    if (at(0xe, 0x26) && town == 0x1c && pbyte(0x19d) == 0) {
        list_text(0x39, 0x3f);
        set_pbyte(0x19d, 0x14);
        party_award_xp(8);
        return;
    }
    if (at(7, 0x38) && town == 0x1d && pbyte(0x1a8) == 0) {
        list_text(0x39, 0x55);
        set_pbyte(0x1a8, 0x14);
        party_award_xp(8);
        return;
    }
    if (at(0x18, 5) && town == 0x4e) { list_text(0x3f, 1); return; }
    if (at(0x17, 0x18) && town == 0x3e && pbyte(0x2f1) == 0) {
        set_pbyte(0x867, 1);
        set_pbyte(0x2f1, 0x14);
        const int list = town / 10 + 0x38;
        run_exe_dialog(0xe27, [this, list](int button) {
            if (button == 2) { // every magic item (record byte 17) goes, the party's and the town's
                list_text(list, 0xf);
                for (auto& p : party_pcs_) {
                    if (p.main_status != 1) continue;
                    p.items.erase(std::remove_if(p.items.begin(), p.items.end(), [](const PcItem& it) { return it.raw[17] == 1; }),
                                  p.items.end());
                }
                town_items_.erase(std::remove_if(town_items_.begin(), town_items_.end(), [](const PcItem& it) { return it.raw[17] == 1; }),
                                  town_items_.end());
                list_text(list, 0x13);
            } else {
                list_text(list, 0x10);
                activate_group(200, 1);
            }
        });
        return;
    }
    log("  Nothing happens.");
}

} // namespace e3
