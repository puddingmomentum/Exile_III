// Monster spell casting: FUN_1018_7a51 (mage) and FUN_1018_888e (priest),
// with the area routine FUN_1018_9a2b they share with FUN_1018_99f2.
#include "engine.hpp"
#include "engine_internal.hpp"

#include <algorithm>
#include <cmath>

namespace e3 {

namespace {
// FUN_1080_0000: whole-number distance between two squares.
int sq_dist(int x0, int y0, int x1, int y1) {
    const int dx = x0 - x1, dy = y0 - y1;
    return static_cast<int>(std::sqrt(static_cast<double>(dx * dx + dy * dy)));
}
// FUN_1080_0076: the larger of the two axis distances.
int cheb(int x0, int y0, int x1, int y1) { return std::max(std::abs(x0 - x1), std::abs(y0 - y1)); }
// FUN_1048_00f1: one step toward 0.
int16_t toward_zero(int16_t v) { return static_cast<int16_t>(v > 0 ? v - 1 : (v < 0 ? v + 1 : 0)); }
bool odd(int attitude) { return attitude % 2 == 1; }
} // namespace

// FUN_1090_0000 (record + 6 / + 8): a caster's spell points are its level x 8,
// x 16 from species 0xb1; it starts with all of them.
void Engine::init_monster_sp(TownCreature& c) const {
    if (c.max_sp >= 0) return;
    int mp = 0;
    if (c.species < 200 && (tables_.monst_mu[c.species] != 0 || tables_.monst_cl[c.species] != 0)) {
        mp = (c.species >= 0xb1 ? 16 : 8) * tables_.monst_level[c.species];
    }
    c.max_sp = c.sp = mp;
}

// FUN_1018_5d0b, each turn for each creature: on even turns (party age)
// bless, haste/slow and webs (status 1, 3, 6) step toward 0; every 4th turn
// spell points + 2 while below the maximum, and dumbfounding (9) steps
// toward 0.
void Engine::tick_monster_spell_state() {
    for (auto& c : active_creatures_) {
        if (!c.active || c.species == 0) continue;
        init_monster_sp(c);
        if (party_age_ % 2 == 0) {
            c.status[1] = toward_zero(c.status[1]);
            c.status[3] = toward_zero(c.status[3]);
            c.status[6] = toward_zero(c.status[6]);
        }
        if (party_age_ % 4 == 0) {
            if (c.sp < c.max_sp) c.sp += 2;
            c.status[9] = toward_zero(c.status[9]);
        }
    }
}

// FUN_1018_97f6(square, r): how much a square is worth hitting. Each active
// creature within r (FUN_1080_0076) adds its level, or takes it away if its
// attitude is odd (hostile); in combat each living PC within r adds 10;
// outside combat in town the party adds 20 if within r and the line to it
// sums under 5 obscurity.
int Engine::monster_side_value(int x, int y, int r) const {
    int v = 0;
    for (const auto& m : active_creatures_) {
        if (!m.active || m.species == 0 || m.species >= 200) continue;
        if (cheb(m.x, m.y, x, y) > r) continue;
        const int lvl = tables_.monst_level[m.species];
        v += odd(m.attitude) ? -lvl : lvl;
    }
    if (combat_mode_) {
        for (int i = 0; i < 6; ++i) {
            if (party_pcs_[static_cast<size_t>(i)].main_status != 1) continue;
            const auto [px, py] = pc_spot(i);
            if (cheb(px, py, x, y) <= r) v += 10;
        }
    } else if (cheb(town_x_, town_y_, x, y) <= r && sight_obscurity_sum(x, y, town_x_, town_y_) < 5) {
        v += 20;
    }
    return v;
}

// FUN_1018_965c(from, 1, flip, &best): the square for an area spell. Every
// square (1 .. dim - 2 each way, x outer) within distance 8 of the caster,
// seen from it (obscurity sum < 5) and not itself obscured, is scored by
// monster_side_value(square, 1), negated when flip (a caster whose attitude
// is even). A score over the best so far (starting at 10), or equal to it on
// get_ran(1, 0, 1) == 0, wins if the square is more than 1 away. No winner:
// (0x78, 0) (DS 0x898), which callers treat as none (x > 0x40).
std::pair<int, int> Engine::monster_area_target(const TownCreature& c, int& best) {
    const int dim = town_dim();
    const bool flip = !odd(c.attitude);
    best = 10;
    std::pair<int, int> at{0x78, 0};
    for (int x = 1; x < dim - 1; ++x) {
        for (int y = 1; y < dim - 1; ++y) {
            if (sq_dist(c.x, c.y, x, y) >= 9) continue;
            if (sight_obscurity_sum(c.x, c.y, x, y) >= 5) continue;
            if (tables_.obscurity(current_tile(x, y)) >= 5) continue;
            int v = monster_side_value(x, y, 1);
            if (flip) v = -v;
            bool take = v > best;
            if (!take && v == best) take = get_ran(1, 0, 1) == 0;
            if (take && sq_dist(c.x, c.y, x, y) > 1) {
                best = v;
                at = {x, y};
            }
        }
    }
    return at;
}

// FUN_10c0_4af4 against a creature, approximated: fire (1), cold (5) and
// magic (3) are halved by a resistance of 1 and stopped by 2 (Data39
// 0x1388 / 0x1450 / 0x12c0); a creature brought to 0 dies with no experience.
void Engine::monster_spell_damage(TownCreature& m, int dmg, int type) {
    if (!m.active || m.species == 0 || dmg <= 0) return;
    if (m.species < 200) {
        uint8_t res = 0;
        if (type == 1) res = tables_.monst_fire_res[m.species];
        else if (type == 5) res = tables_.monst_cold_res[m.species];
        else if (type == 3) res = tables_.monst_magic_res[m.species];
        if (res >= 2) dmg = 0;
        else if (res == 1) dmg /= 2;
    }
    if (dmg <= 0) return;
    m.hp -= dmg;
    spawn_floating_text(m.x, m.y, "-" + std::to_string(dmg), {255, 110, 60, 255});
    if (m.hp <= 0) {
        m.active = false;
        on_monster_killed(m);
        add_field(m.x, m.y, 3, 0, -1, 0);
        log("  " + monster_name(m.species) + " dies.");
    }
}

// FUN_1018_9a2b(pattern, centre, code, _, who): fills the 9x9 pattern's lit
// cells with code. In town 46 a fire code (0x32..0x59) on (24, 41) with byte
// 0x259 clear sets it and does nothing else; in town 23 on a slime crater
// (Data48 0x89c) whose byte 0x14c + i is clear, sets it and makes the square
// floor (tile 2). Then a cell is dropped if the line from the centre sums to
// exactly 5 obscurity (FUN_1080_0459 mode 0); the rest act where the square
// itself is under 5 obscurity:
//   fields: 1 web (FUN_1018_d2d2), 4 force wall (FUN_1038_0906), 5 fire wall
//     (FUN_1038_0a0b), 7 stinking cloud (FUN_1018_d1e1), 12 sleep cloud
//     (FUN_1018_d396); the others (2, 3, 6, 8..11) aren't used by monsters
//     and place nothing here.
//   a living PC on a cell (FUN_10b0_9676): 4 get_ran(2, 1, 6) kind 3,
//     5 get_ran(1, 1, 6) + 1 kind 1, 8 get_ran(2, 1, 6) kind 5,
//     9 get_ran(4, 1, 8) kind 0, 0x32..0x4f get_ran(c - 0x32, 1, 6) fire,
//     0x5a..0x77 the same cold, 0x82..0x9f magic.
//   an active creature within 5 of the centre, once, on its first lit cell:
//     1 webs 3 (FUN_1090_38b9), 4 get_ran(3, 1, 6) kind 3, 5 get_ran(2, 1, 6)
//     kind 1 unless its ability is 0x16, 7 cursed get_ran(1, 1, 2)
//     (FUN_1090_384b), 8 get_ran(3, 1, 6) kind 5 unless ability 0x17,
//     9 get_ran(6, 1, 8) kind 0, 12 asleep (FUN_1090_3a64(m, 0, 11, 3)),
//     and the fire / cold / magic codes as for PCs (FUN_10c0_4af4).
void Engine::pattern_effect(const std::array<uint8_t, 81>& pattern, std::pair<int, int> loc, int code) {
    if (mode_ == GameMode::Town && code >= 0x32 && code <= 0x59) {
        if (town_id_ == 46 && loc.first == 0x18 && loc.second == 0x29 && pbyte(0x259) == 0) {
            set_pbyte(0x259, 1);
            spawn_burst(loc.first, loc.second, 13, 250);
            if (sfx_enabled_) assets_.play_sound(kSfxFire);
            return;
        }
        if (town_id_ == 23) {
            for (size_t i = 0; i < tables_.slime_craters.size(); ++i) {
                if (loc.first == tables_.slime_craters[i].first &&
                    loc.second == tables_.slime_craters[i].second &&
                    pbyte(static_cast<int>(0x14c + i)) == 0) {
                    set_pbyte(static_cast<int>(0x14c + i), 1);
                    set_town_tile(loc.first, loc.second, 2);
                    spawn_burst(loc.first, loc.second, 13, 250);
                    if (sfx_enabled_) assets_.play_sound(kSfxFire);
                    return;
                }
            }
        }
    }

    const int dim = town_dim();
    std::array<uint8_t, 81> grid{};
    for (int r = 0; r < 9; ++r) {
        for (int c = 0; c < 9; ++c) {
            const size_t idx = static_cast<size_t>(r * 9 + c);
            if (pattern[idx] == 0) continue;
            const int tx = loc.first + (r - 4);
            const int ty = loc.second + (c - 4);
            if (tx < 0 || ty < 0 || tx >= dim || ty >= dim ||
                sight_obscurity_sum(loc.first, loc.second, tx, ty) == 5 ||
                tables_.obscurity(current_tile(tx, ty)) >= 5) continue;
            grid[idx] = static_cast<uint8_t>(code);
        }
    }
    auto cell_code = [&](int x, int y) -> uint8_t {
        const int dr = x - loc.first + 4;
        const int dc = y - loc.second + 4;
        if (dr < 0 || dr >= 9 || dc < 0 || dc >= 9) return 0;
        return grid[static_cast<size_t>(dr * 9 + dc)];
    };

    const int burst = (code >= 0x5a && code < 0x78) ? 14 : 13;
    for (int r = 0; r < 9; ++r) {
        for (int c = 0; c < 9; ++c) {
            const uint8_t b = grid[static_cast<size_t>(r * 9 + c)];
            if (b == 0) continue;
            const int tx = loc.first + (r - 4);
            const int ty = loc.second + (c - 4);
            switch (b) {
            case 1: monster_field_hit(tx, ty, 2); break;
            case 4: add_field(tx, ty, 0, 1, 10, 3); break;
            case 5: add_field(tx, ty, 0, 0, 10, 2); break;
            case 7: monster_field_hit(tx, ty, 1); break;
            case 12: monster_field_hit(tx, ty, 3); break;
            default: break;
            }
            if (b >= 0x32) spawn_burst(tx, ty, burst, 250);
        }
    }
    if (sfx_enabled_ && code >= 0x32) assets_.play_sound(kSfxFire);

    for (int i = 0; i < 6; ++i) {
        if (party_pcs_[static_cast<size_t>(i)].main_status != 1) continue;
        const auto [px, py] = combat_mode_ ? pc_spot(i) : std::make_pair(town_x_, town_y_);
        const uint8_t b = cell_code(px, py);
        switch (b) {
        case 4: damage_pc(i, get_ran(2, 1, 6), 3); continue;
        case 5: damage_pc(i, get_ran(1, 1, 6) + 1, 1); continue;
        case 8: damage_pc(i, get_ran(2, 1, 6), 5); continue;
        case 9: damage_pc(i, get_ran(4, 1, 8), 0); continue;
        default: break;
        }
        if (b >= 0x32 && b < 0x50) damage_pc(i, get_ran(b - 0x32, 1, 6), 1);
        if (b >= 0x5a && b < 0x78) damage_pc(i, get_ran(b - 0x5a, 1, 6), 5);
        if (b >= 0x82 && b < 0xa0) damage_pc(i, get_ran(b - 0x82, 1, 6), 3);
    }

    for (size_t mi = 0; mi < active_creatures_.size(); ++mi) {
        auto& m = active_creatures_[mi];
        if (!m.active || m.species == 0 || sq_dist(loc.first, loc.second, m.x, m.y) > 5) continue;
        const int w = tables_.monster_width(m.species);
        const int h = tables_.monster_height(m.species);
        uint8_t b = 0;
        for (int dx = 0; dx < w && b == 0; ++dx) {
            for (int dy = 0; dy < h && b == 0; ++dy) b = cell_code(m.x + dx, m.y + dy);
        }
        if (b == 0) continue;
        const uint8_t ab = m.species < 200 ? tables_.monst_ability[m.species] : 0;
        switch (b) {
        case 1: m.status[6] = static_cast<int16_t>(m.status[6] + 3); log("  " + monster_name(m.species) + " is webbed."); break;
        case 4: monster_spell_damage(m, get_ran(3, 1, 6), 3); break;
        case 5: if (ab != 0x16) monster_spell_damage(m, get_ran(2, 1, 6), 1); break;
        case 7: m.status[1] = static_cast<int16_t>(m.status[1] - get_ran(1, 1, 2)); log("  " + monster_name(m.species) + " cursed."); break;
        case 8: if (ab != 0x17) monster_spell_damage(m, get_ran(3, 1, 6), 5); break;
        case 9: monster_spell_damage(m, get_ran(6, 1, 8), 0); break;
        case 12: m.asleep = std::max(m.asleep, 3); log("  " + monster_name(m.species) + " falls asleep."); break;
        default:
            if (b >= 0x32 && b < 0x50) monster_spell_damage(m, get_ran(b - 0x32, 1, 6), 1);
            else if (b >= 0x5a && b < 0x78) monster_spell_damage(m, get_ran(b - 0x5a, 1, 6), 5);
            else if (b >= 0x82 && b < 0xa0) monster_spell_damage(m, get_ran(b - 0x82, 1, 6), 3);
            break;
        }
    }
}

// FUN_1090_3f2c(species, near, summoned, attitude): a creature of the
// caster's attitude on a free square near the caster (the EXE's search,
// FUN_1090_2612, isn't ported: the nearest free square within 3), "  %s
// summoned." The EXE stores the time + 100 for a hostile caster; the engine
// keeps the plain time so its countdown (1..99) sends it away.
bool Engine::monster_summon(size_t caster, uint8_t species, int turns) {
    if (caster >= active_creatures_.size() || species == 0 || species >= 200) return false;
    const int dim = town_dim();
    const int cx = active_creatures_[caster].x, cy = active_creatures_[caster].y;
    const uint8_t att = active_creatures_[caster].attitude;
    for (int r = 1; r <= 3; ++r) {
        for (int dx = -r; dx <= r; ++dx) {
            for (int dy = -r; dy <= r; ++dy) {
                if (std::max(std::abs(dx), std::abs(dy)) != r) continue;
                const int nx = cx + dx, ny = cy + dy;
                if (nx < 0 || ny < 0 || nx >= dim || ny >= dim) continue;
                if (tables_.is_impassable(current_tile(nx, ny)) || has_field_kind(nx, ny, 3)) continue;
                if (monster_at(nx, ny) != nullptr) continue;
                if (combat_mode_ ? pc_at_combat(nx, ny) != -1 : (nx == town_x_ && ny == town_y_)) continue;
                TownCreature m;
                m.species = species;
                m.attitude = att;
                m.x = static_cast<uint8_t>(nx);
                m.y = static_cast<uint8_t>(ny);
                m.mobile = 1;
                m.hp = m.max_hp = tables_.monster_max_hp(species);
                m.summoned = static_cast<uint16_t>(std::clamp(turns, 1, 99));
                m.active = true;
                init_monster_sp(m);
                active_creatures_.push_back(m);
                spawn_burst(nx, ny, 14, 220);
                log("  " + monster_name(species) + " summoned.");
                return true;
            }
        }
    }
    return false;
}

// FUN_1018_7a51 (mage) / FUN_1018_888e (priest)(monster, target): one cast.
// Nothing happens if the caster stands in antimagic (FUN_1038_0ad3) or the
// target PC isn't alive. The level row is max(1, mage / priest level -
// dumbfounded (status 9)) - 1. The spell, in order:
//   health x 4 < maximum and get_ran(1, 0, 10) < 9: row's "hurt" spell;
//   mage: slowed (status 3 < 0) with get_ran(1, 0, 10) < 7, or status 3 == 0
//     with < 5: the "slowed" spell if non-zero (priest: slowed and < 7);
//   monster_side_value(caster, 3), negated for a hostile caster, <= -10 and
//     get_ran(1, 0, 10) < 7: the "outnumbered" spell if non-zero;
//   mage only: the area score > 50 and get_ran(1, 0, 10) < 7: the "many
//     foes" spell if non-zero (the priest's test can never pass);
//   else the row's get_ran(1, 0, 17) pick (priest: get_ran(1, 0, 9)).
// Mage: hasted (status 3 > 0) turns Minor / Major Haste (2, 0x12) into the
// "hurt" spell. An area spell (Data48 0x678 / 0x6e2 > 0) with no area square
// is picked again from the row's first 10; still so, nothing. An area spell
// is cast at the area square, else at the target (outside combat, the
// party; the mage also moves the area square there), and not into
// antimagic. Mage Shockwave (27) is Major Summoning (26) for a caster of
// even attitude, or when monster_side_value(caster, 10) < 45. Priest Major
// Heal / Heal All (0x11 / 0x14) at full health is the spell before it. With
// fewer spell points than the spell costs (Data48 0x642 / 0x6ae) the caster
// gains 1 and casts nothing; else it pays, "%s casts:" / "  %s" (spell
// names from DS 0x3368 / 0x33d4), and the spell acts. The caller counts any call as the monster's action.
void Engine::monster_cast(size_t ci, int vi, bool priest) {
    if (ci >= active_creatures_.size() || vi < 0 || vi >= 6) return;
    auto me = [&]() -> TownCreature& { return active_creatures_[ci]; };
    TownCreature& c0 = me();
    if (c0.species >= 200) return;
    init_monster_sp(c0);
    if (has_field_kind(c0.x, c0.y, 6)) return;
    if (party_pcs_[static_cast<size_t>(vi)].main_status != 1) return;

    const uint8_t sp = c0.species;
    const int skill = priest ? tables_.monst_cl[sp] : tables_.monst_mu[sp];
    const size_t row = static_cast<size_t>(std::min(6, std::max(1, skill - c0.status[9]) - 1));
    int area_best = 0;
    std::pair<int, int> area = monster_area_target(c0, area_best);
    int crowd = monster_side_value(c0.x, c0.y, 3);
    if (odd(c0.attitude)) crowd = -crowd;

    const auto& special = priest ? tables_.monster_priest_special : tables_.monster_mage_special;
    auto pick = [&](int n) {
        const int k = get_ran(1, 0, n - 1);
        return priest ? tables_.monster_priest_pick[row * 10 + static_cast<size_t>(k)]
                      : tables_.monster_mage_pick[row * 18 + static_cast<size_t>(k)];
    };
    auto sp_at = [&](int i) { return static_cast<int>(special[row * 4 + static_cast<size_t>(i)]); };
    auto area_flag = [&](int s) {
        if (s < 0) return false;
        return priest ? (s < 27 && tables_.monster_priest_area[static_cast<size_t>(s)] > 0)
                      : (s < 28 && tables_.monster_mage_area[static_cast<size_t>(s)] > 0);
    };

    int spell = -1;
    if (c0.hp * 4 < c0.max_hp && get_ran(1, 0, 10) < 9) {
        spell = sp_at(3);
    } else {
        if (!priest) {
            bool try_slowed = false;
            if (c0.status[3] < 0) try_slowed = get_ran(1, 0, 10) < 7;
            else if (c0.status[3] == 0) try_slowed = get_ran(1, 0, 10) < 5;
            if (try_slowed && sp_at(0) != 0) spell = sp_at(0);
        } else if (c0.status[3] < 0 && get_ran(1, 0, 10) < 7 && sp_at(0) != 0) {
            spell = sp_at(0);
        }
        if (spell < 0 && crowd <= -10 && get_ran(1, 0, 10) < 7 && sp_at(1) != 0) spell = sp_at(1);
        if (spell < 0 && !priest && area_best > 50 && get_ran(1, 0, 10) < 7 && sp_at(2) != 0) spell = sp_at(2);
        if (spell < 0) spell = pick(priest ? 10 : 18);
    }
    if (!priest && c0.status[3] > 0 && (spell == 2 || spell == 0x12)) spell = sp_at(3);
    const bool no_area = area.first > 0x40;
    if (no_area && area_flag(spell)) {
        spell = pick(10);
        if (area_flag(spell)) return;
    }
    const bool at_area = area_flag(spell);
    std::pair<int, int> target = pc_spot(vi);
    if (!combat_mode_) target = {town_x_, town_y_};
    if (at_area && has_field_kind(area.first, area.second, 6)) return;
    if (!at_area && has_field_kind(target.first, target.second, 6)) return;
    if (!priest && spell == 0x1b) {
        if (!odd(c0.attitude) || monster_side_value(c0.x, c0.y, 10) < 45) spell = 0x1a;
    }
    if (priest && c0.hp == c0.max_hp && (spell == 0x11 || spell == 0x14)) --spell;
    if (spell <= 0 || spell > (priest ? 26 : 27)) return;

    const int cost = priest ? tables_.monster_priest_cost[static_cast<size_t>(spell)]
                            : tables_.monster_mage_cost[static_cast<size_t>(spell)];
    if (c0.sp < cost) {
        ++c0.sp;
        return;
    }
    c0.sp -= cost;
    const auto& names = priest ? tables_.monster_priest_names : tables_.monster_mage_names;
    const std::string who = monster_name(sp);
    const std::string spell_name = static_cast<size_t>(spell) < names.size() ? names[static_cast<size_t>(spell)]
                                                                             : "spell " + std::to_string(spell);
    log(who + " casts:");
    log("  " + spell_name);
    monster_spell_effect(ci, vi, priest, spell, target, area);
}

// The spell effects of FUN_1018_7a51 (1018:7f1a..8801) and FUN_1018_888e
// (1018:8c93..952f), cast by creature ci at PC vi (target: its square, area:
// the area square). Missiles carry the EXE's graphic and sound numbers.
void Engine::monster_spell_effect(size_t ci, int vi, bool priest, int spell, std::pair<int, int> target,
                                  std::pair<int, int> area) {
    if (ci >= active_creatures_.size() || vi < 0 || vi >= 6) return;
    auto me = [&]() -> TownCreature& { return active_creatures_[ci]; };
    const uint8_t sp = me().species;
    if (sp >= 200) return;
    const int level = tables_.monst_level[sp];
    const std::string who = monster_name(sp);
    auto& pc = party_pcs_[static_cast<size_t>(vi)];
    const int cx = me().x, cy = me().y;
    auto missile = [&](std::pair<int, int> to, int row_gfx, int sound) {
        spawn_projectile(cx, cy, to.first, to.second, row_gfx, -1, 200);
        if (sfx_enabled_) assets_.play_sound(static_cast<uint16_t>(sound));
    };
    auto sound = [&](int s) { if (sfx_enabled_ && s > 0) assets_.play_sound(static_cast<uint16_t>(s)); };
    // FUN_1018_960e(target, amount, kind): FUN_10b0_9676 on a PC.
    auto hurt = [&](int amount, int kind) {
        const int before = pc.cur_health;
        damage_pc(vi, amount, kind);
        const int lost = pc.main_status == 1 ? before - pc.cur_health : before;
        hit_flash_ms_ = now_ms_ + 150;
        spawn_floating_text(target.first, target.second, "-" + std::to_string(std::max(0, lost)), {255, 70, 55, 255});
    };
    auto summon_many = [&](uint8_t species, int count, int turns, bool stop_on_fail) {
        for (int i = 0; i < count; ++i) {
            if (sfx_enabled_) assets_.play_sound(61);
            if (!monster_summon(ci, species, turns) && stop_on_fail) {
                log("  Summon failed.");
                break;
            }
        }
    };
    // Same-attitude creatures within 8 (FUN_1018_9985(i, from, 8, 0)).
    auto each_friend = [&](auto fn) {
        const int att = me().attitude;
        for (size_t i = 0; i < active_creatures_.size(); ++i) {
            auto& m = active_creatures_[i];
            if (!m.active || m.species == 0 || m.attitude != att) continue;
            if (cheb(m.x, m.y, cx, cy) > 8) continue;
            fn(m);
        }
    };
    // Creatures of the other side within 7 (distance): odd vs even
    // attitude, or another odd attitude.
    auto each_foe = [&](auto fn) {
        const int att = me().attitude;
        for (size_t i = 0; i < active_creatures_.size(); ++i) {
            auto& m = active_creatures_[i];
            if (!m.active || m.species == 0) continue;
            const bool foe = odd(m.attitude) != odd(att) || (odd(m.attitude) && m.attitude != att);
            if (!foe || sq_dist(m.x, m.y, cx, cy) > 7) continue;
            fn(m);
        }
    };
    // FUN_1018_98ed(pc, from, 8): living PCs within 8 (FUN_1080_0076).
    auto each_pc_near = [&](auto fn) {
        if (!odd(me().attitude)) return;
        for (int i = 0; i < 6; ++i) {
            if (party_pcs_[static_cast<size_t>(i)].main_status != 1) continue;
            const auto [px, py] = combat_mode_ ? pc_spot(i) : std::make_pair(town_x_, town_y_);
            if (cheb(px, py, cx, cy) <= 8) fn(i);
        }
    };
    if (!priest) {
        switch (spell) {
        case 1: missile(target, 6, 11); hurt(get_ran(2, 1, 4), 1); break;                    // Spark
        case 2: sound(25); me().status[3] = static_cast<int16_t>(me().status[3] + 2); break; // Minor Haste
        case 3: sound(25); me().status[1] = static_cast<int16_t>(me().status[1] + 3); break; // Strength
        case 4: missile(target, 2, 11); pattern_effect(tables_.single_pattern, target, 5); break; // Flame Cloud
        case 5: missile(target, 2, 11); hurt(get_ran(level, 1, 4), 1); break;                // Flame
        case 6: missile(target, 11, 25); poison_pc(vi, get_ran(1, 0, 1) + 2); break;         // Minor Poison
        case 7: missile(target, 15, 25); slow_pc(vi, level / 2 + 2); break;                  // Slow
        case 8: missile(target, 14, 25); dumbfound_pc(vi, 2); break;                         // Dumbfound
        case 9: missile(area, 0, 25); pattern_effect(tables_.blast_pattern, area, 7); break;  // Stinking Cloud
        case 10: {                                                                           // Summon Beast
            const uint8_t s = tables_.summon_beast[static_cast<size_t>(get_ran(1, 0, 4))];
            const int t = get_ran(3, 1, 4);
            sound(25);
            sound(61);
            monster_summon(ci, s, t);
            break;
        }
        case 11: missile(area, 13, 25); pattern_effect(tables_.gorgon_pattern, area, 5); break; // Conflagration
        case 12: {                                                                           // Fireball
            const int n = std::min(29, level * 3 / 4 + 1);
            missile(area, 2, 11);
            pattern_effect(tables_.blast_pattern, area, n + 0x32);
            break;
        }
        case 13: case 20: case 26: {                                                         // Weak / - / Major Summoning
            sound(25);
            uint8_t s = 0;
            int count = 0;
            if (spell == 13) { s = tables_.summon_weak[static_cast<size_t>(get_ran(1, 0, 19))]; count = get_ran(2, 1, 3) + 1; }
            else if (spell == 20) { s = tables_.summon_normal[static_cast<size_t>(get_ran(1, 0, 15))]; count = get_ran(2, 1, 2) + 1; }
            else { s = tables_.summon_major[static_cast<size_t>(get_ran(1, 0, 15))]; count = get_ran(1, 2, 3); }
            const int t = get_ran(4, 1, 4);
            summon_many(s, count, t, true);
            break;
        }
        case 14: sound(25); pattern_effect(tables_.gorgon_pattern, area, 1); break;           // Web
        case 15: missile(target, 11, 25); poison_pc(vi, get_ran(1, 0, 3) + 4); break;        // Poison
        case 16: missile(target, 6, 11); hurt(get_ran(level / 5 + 5, 1, 8), 5); break;       // Ice Bolt
        case 17:                                                                             // Slow Group
            sound(25);
            each_pc_near([&](int i) { slow_pc(i, level / 4 + 2); });
            each_foe([&](TownCreature& m) { m.slow += level / 4 + 2; log("  " + monster_name(m.species) + " slowed."); });
            break;
        case 18:                                                                             // Major Haste
            sound(25);
            each_friend([](TownCreature& m) { m.status[3] = static_cast<int16_t>(m.status[3] + 3); });
            sound(4);
            break;
        case 19: {                                                                           // Firestorm
            const int n = std::min(29, level * 3 / 4 + 4);
            missile(area, 2, 11);
            pattern_effect(tables_.gorgon_pattern, area, n + 0x32);
            break;
        }
        case 21: missile(area, 6, 11); pattern_effect(tables_.gorgon_pattern, area, 4); break; // Shockstorm
        case 22: missile(target, 11, 11); poison_pc(vi, get_ran(1, 1, 2) + 6); break;        // Major Poison
        case 23: missile(target, 9, 11); hurt(get_ran(3, 1, 10) + 35, 3); break;             // Kill
        case 24: {                                                                           // Daemon
            const int t = get_ran(3, 1, 4);
            sound(25);
            sound(61);
            monster_summon(ci, 0x55, t);
            break;
        }
        case 25:                                                                             // Major Blessing
            sound(25);
            each_friend([&](TownCreature& m) {
                m.hp += get_ran(2, 1, 10);
                m.status[1] = static_cast<int16_t>(std::min(8, m.status[1] + get_ran(3, 1, 4)));
                m.status[6] = 0;
                if (m.status[3] < 0) m.status[3] = 0;
                get_ran(3, 1, 10); // morale (record + 0x1c), which the engine doesn't keep
            });
            sound(4);
            break;
        case 27: {                                                                           // Shockwave (FUN_1018_a624)
            for (int i = 0; i < 6; ++i) {
                if (party_pcs_[static_cast<size_t>(i)].main_status != 1) continue;
                const auto [px, py] = pc_spot(i);
                const int d = sq_dist(cx, cy, px, py);
                if (d > 0 && d < 11) damage_pc(i, get_ran(d / 2 + 2, 1, 6), 4);
            }
            for (size_t i = 0; i < active_creatures_.size(); ++i) {
                auto& m = active_creatures_[i];
                if (!m.active || m.species == 0) continue;
                const int d = sq_dist(cx, cy, m.x, m.y);
                if (d > 0 && d < 11 && sight_obscurity_sum(cx, cy, m.x, m.y) < 5)
                    monster_spell_damage(m, get_ran(d / 2 + 2, 1, 6), 4);
            }
            if (sfx_enabled_) assets_.play_sound(kSfxFire);
            break;
        }
        default: break;
        }
        return;
    }

    switch (spell) {
    case 1: case 5:                                                                          // Minor Bless / Bless
        sound(24);
        // As compiled: min(8, (bless + (spell == 1)) ? 3 : 5).
        me().status[1] = static_cast<int16_t>(std::min(8, (me().status[1] + (spell == 1 ? 1 : 0)) != 0 ? 3 : 5));
        sound(4);
        break;
    case 2: case 10: case 17: case 20: {                                                     // heals (the caster)
        sound(24);
        int amt = 50;
        if (spell == 2) amt = get_ran(2, 1, 4) + 2;
        else if (spell == 10) amt = get_ran(3, 1, 6);
        else if (spell == 17) amt = get_ran(5, 1, 6) + 3;
        me().hp = std::min(me().max_hp, me().hp + amt);
        break;
    }
    case 3: missile(target, 8, 24); hurt(get_ran(2, 1, 4), 4); break;                        // Wrack
    case 4: sound(24); pattern_effect(tables_.single_pattern, target, 1); break;              // Stumble
    case 6: missile(target, 8, 24); curse_pc(vi, get_ran(1, 0, 1) + 2); break;               // Curse
    case 7: missile(target, 8, 24); hurt(get_ran(2, 1, 6) + 2, 3); break;                    // Wound
    case 8: case 22: {                                                                       // Summon Spirit / Guardian
        sound(24);
        sound(61);
        const int t = get_ran(3, 1, 4);
        monster_summon(ci, spell == 8 ? 0x7d : 0x7a, t);
        break;
    }
    case 9: missile(target, 11, 24); disease_pc(vi, get_ran(1, 0, 2) + 2); break;            // Disease
    case 11:                                                                                 // Holy Scourge
        missile(target, 15, 24);
        slow_pc(vi, get_ran(1, 0, 2) + 2);
        curse_pc(vi, get_ran(1, 0, 2) + 3);
        break;
    case 12: missile(target, 6, 24); hurt(get_ran(4, 1, 6) + 2, 5); break;                   // Smite
    case 13: case 23: {                                                                      // Curse All / Pestilence
        sound(24);
        const int a = get_ran(2, 0, 2);
        const int b = get_ran(1, 0, 2);
        each_pc_near([&](int i) {
            if (spell == 13) curse_pc(i, a + 2);
            else disease_pc(i, b + 2);
        });
        each_foe([&](TownCreature& m) {
            if (spell == 13) { m.status[1] = static_cast<int16_t>(m.status[1] - (a + 2)); log("  " + monster_name(m.species) + " cursed."); }
            else { m.status[7] = static_cast<int16_t>(m.status[7] + b + 2); log("  " + monster_name(m.species) + " is diseased."); }
        });
        break;
    }
    case 14: {                                                                               // Sticks to Snakes
        sound(24);
        const int n = get_ran(1, 1, 4) + 2;
        for (int i = 0; i < n; ++i) {
            sound(61);
            const int k = get_ran(1, 0, 7);
            const int t = get_ran(3, 1, 4);
            monster_summon(ci, k == 1 ? 100 : 99, t);
        }
        break;
    }
    case 15: sound(24); me().status[10] = static_cast<int16_t>(std::min(10, me().status[10] + 5)); break; // Martyr's Shield
    case 16: case 24: {                                                                      // Bless All / Revive All
        sound(24);
        const int a = get_ran(2, 1, 4);
        const int b = get_ran(3, 1, 6);
        each_friend([&](TownCreature& m) {
            if (spell == 16) m.status[1] = static_cast<int16_t>(std::min(8, m.status[1] + a));
            else m.hp += a; // the same roll; get_ran(3, 1, 6) is rolled and unused
        });
        (void)b;
        sound(4);
        break;
    }
    case 18: {                                                                               // Flamestrike
        missile(area, 2, 11);
        pattern_effect(tables_.blast_pattern, area, level / 2 + 4 + 0x32);
        break;
    }
    case 19: {                                                                               // Summon Host
        sound(24);
        const int t = get_ran(3, 1, 4) + 1;
        sound(61);
        monster_summon(ci, 0x7e, t);
        for (int i = 0; i < 4; ++i) {
            sound(61);
            if (!monster_summon(ci, 0x7d, t)) break;
        }
        break;
    }
    case 21:                                                                                 // Unholy Ravaging
        missile(target, 14, 53);
        hurt(get_ran(4, 1, 8), 3);
        slow_pc(vi, 6);
        poison_pc(vi, get_ran(1, 0, 2) + 5);
        break;
    case 25:                                                                                 // Avatar
        sound(24);
        log("  " + who + " is an avatar!");
        me().hp = me().max_hp;
        me().status[1] = 8;
        me().status[2] = 0;
        me().status[3] = 8;
        me().status[6] = 0;
        me().status[7] = 0;
        me().status[9] = 0;
        me().status[10] = 8;
        me().poison = 0;
        break;
    case 26: {                                                                               // Divine Thud
        const int n = std::min(29, level * 3 / 4 + 5);
        missile(area, 9, 11);
        pattern_effect(tables_.gorgon_pattern, area, n + 0x82);
        break;
    }
    default: break;
    }
}

} // namespace e3
