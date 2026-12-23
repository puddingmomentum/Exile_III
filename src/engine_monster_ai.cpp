// The monsters' turn: FUN_1090_0b24 (town movement), FUN_1018_4929 (the turn
// in town and in combat), FUN_1018_5d0b (statuses), with the target, step and
// status helpers of Code19 (1090:...).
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
int16_t toward_zero(int v) { return static_cast<int16_t>(v > 0 ? v - 1 : (v < 0 ? v + 1 : 0)); }
bool odd(int attitude) { return attitude % 2 == 1; }
constexpr int kNone = 6;
} // namespace

// --- creature helpers -------------------------------------------------------

bool Engine::pc_targetable(int pc) const {
    if (pc < 0 || pc >= 6 || party_pcs_[static_cast<size_t>(pc)].main_status != 1) return false;
    return !combat_mode_ || combat_pcs_[static_cast<size_t>(pc)].placed;
}

// Where a target (0..5 PC, 100 + i creature) stands; outside combat every PC
// stands on the party's square.
std::pair<int, int> Engine::target_spot(int t) const {
    if (t >= 100 && static_cast<size_t>(t - 100) < active_creatures_.size()) {
        const auto& m = active_creatures_[static_cast<size_t>(t - 100)];
        return {m.x, m.y};
    }
    if (t >= 0 && t < 6 && combat_mode_) return pc_spot(t);
    return {town_x_, town_y_};
}

bool Engine::creature_live(int t) const {
    return t >= 100 && static_cast<size_t>(t - 100) < active_creatures_.size() &&
           active_creatures_[static_cast<size_t>(t - 100)].active &&
           active_creatures_[static_cast<size_t>(t - 100)].species != 0;
}

// FUN_1080_10e4: (x, y) next to (FUN_1080_00ca: both axes within 1) a square
// of the creature.
bool Engine::monster_next_to(const TownCreature& m, int x, int y) const {
    const int w = tables_.monster_width(m.species), h = tables_.monster_height(m.species);
    for (int i = 0; i < w; ++i)
        for (int j = 0; j < h; ++j)
            if (std::abs(m.x + i - x) < 2 && std::abs(m.y + j - y) < 2) return true;
    return false;
}

// FUN_1080_1187 / 12c9: the line between a square of the creature and
// (x, y), one way, sums under 5 obscurity.
bool Engine::monster_sees(const TownCreature& m, int x, int y, bool from_target) const {
    const int w = tables_.monster_width(m.species), h = tables_.monster_height(m.species);
    for (int i = 0; i < w; ++i)
        for (int j = 0; j < h; ++j) {
            const int s = from_target ? sight_obscurity_sum(x, y, m.x + i, m.y + j)
                                      : sight_obscurity_sum(m.x + i, m.y + j, x, y);
            if (s < 5) return true;
        }
    return false;
}

// FUN_1018_9777: the square of the living PC nearest (x, y), else (0x78, 0x78).
std::pair<int, int> Engine::nearest_pc_spot(int x, int y) const {
    std::pair<int, int> best{0x78, 0x78};
    for (int i = 0; i < 6; ++i) {
        if (party_pcs_[static_cast<size_t>(i)].main_status != 1) continue;
        const auto p = combat_mode_ ? pc_spot(i) : std::make_pair(town_x_, town_y_);
        if (sq_dist(x, y, p.first, p.second) < sq_dist(x, y, best.first, best.second)) best = p;
    }
    return best;
}

// FUN_1080_02e9: outside the area creatures may use (the town rectangle,
// header + 0xc6 .. 0xcc, exclusive), or off the map.
bool Engine::outside_monster_area(int x, int y) const {
    const int dim = town_dim();
    if (x < 0 || y < 0 || x >= dim || y >= dim) return true;
    if (mode_ == GameMode::Town && !encounter_.active) {
        if (const auto* t = world_.town(town_id_)) return t->is_out_of_bounds(x, y);
    }
    return x < 1 || y < 1 || x >= dim - 1 || y >= dim - 1;
}

// FUN_1090_41c3(pc): how awkward the PC's equipment is: for each of the
// first 16 slots that is equipped, item byte 4; a 1 counts nothing if
// get_ran(1, 0, 130) < chance[skill 8], over 1 one less if get_ran(1, 0, 70)
// < chance[skill 8].
int Engine::pc_awkwardness(int pc) {
    const auto& p = party_pcs_[static_cast<size_t>(pc)];
    const int chance = tables_.skill_chance[static_cast<size_t>(std::clamp<int>(p.skills[8], 0, 20))];
    int total = 0;
    for (const auto& it : p.items) {
        if (it.variety == 0 || !it.equipped || it.slot_index < 0 || it.slot_index >= 16) continue;
        int v = static_cast<int8_t>(it.raw[4]);
        if (v == 1 && get_ran(1, 0, 130) < chance) v = 0;
        if (v > 1 && get_ran(1, 0, 70) < chance) --v;
        total += v;
    }
    return total;
}

// --- monster statuses (FUN_1090_36f7 .. 3a64) ---------------------------------

namespace {
// Record + 0x41 (FUN_1090_0000): resistance bits from Data39.
uint8_t immunity_bits(const GameTables& t, uint8_t sp) {
    if (sp >= 200) return 0;
    uint8_t imm = 0;
    if (t.monst_magic_res[sp] == 1) imm |= 0x01;
    if (t.monst_magic_res[sp] == 2) imm |= 0x02;
    if (t.monst_poison_res[sp] == 1) imm |= 0x40;
    if (t.monst_poison_res[sp] == 2) imm |= 0x80;
    return imm;
}
} // namespace

// what: 2 poison (FUN_1090_36f7), 13 acid (377a), 3 slow (37dd), 1 curse
// (384b), 6 webs (38b9), 0 scare (3927: morale - amount), 7 disease (3988),
// 9 dumbfound (39f6). All but poison first go through FUN_1090_369b: ability
// 0x1a takes the amount to 0 and heals 3; magic resistance 1 halves it, 2
// stops it. Poison: poison resistance 1 halves, 2 resists. Statuses stay in
// -8..8 (poison at most 8). "%s resists." when the amount is 0.
void Engine::monster_affect(TownCreature& m, int what, int amount) {
    if (!m.active || m.species == 0) return;
    const uint8_t imm = immunity_bits(tables_, m.species);
    const std::string name = monster_name(m.species);
    auto say = [&](const char* text) { log("  " + name + text); };
    if (what == 2) {
        if (imm & 0x40) amount /= 2;
        if (imm & 0x80) { say(" resists."); return; }
        m.status[2] = static_cast<int16_t>(std::min(8, m.status[2] + amount));
        say(amount == 0 ? " resists." : " poisoned.");
        return;
    }
    if (m.species < 200 && tables_.monst_ability[m.species] == 0x1a) {
        amount = 0;
        m.hp += 3;
    }
    if (imm & 0x01) amount /= 2;
    if (imm & 0x02) amount = 0;
    auto clamp8 = [](int v) { return static_cast<int16_t>(std::clamp(v, -8, 8)); };
    switch (what) {
    case 13: m.status[13] = clamp8(m.status[13] + amount); say(" covered with acid."); return;
    case 3: m.status[3] = clamp8(m.status[3] - amount); break;
    case 1: m.status[1] = clamp8(m.status[1] - amount); break;
    case 6: m.status[6] = clamp8(m.status[6] + amount); break;
    case 0: m.morale -= amount; break;
    case 7: m.status[7] = clamp8(m.status[7] + amount); break;
    case 9: m.status[9] = clamp8(m.status[9] + amount); break;
    default: return;
    }
    if (amount == 0) { say(" resists."); return; }
    switch (what) {
    case 3: say(" slowed."); break;
    case 1: say(" cursed."); break;
    case 6: say(" is webbed."); break;
    case 0: say(" scared."); break;
    case 7: say(" is diseased."); break;
    case 9: say(" is dumbfounded."); break;
    default: break;
    }
}

// FUN_1090_3a64(monster, mod, which, amount): which 11 sleep, 12 paralysis,
// 0 charm. Species 0x8a..0x8e and demons (m_type 8) can't be put to sleep;
// a sleep at a creature with ability 0x20 does nothing. roll =
// get_ran(1, 0, 100) (x 2 with magic resistance 1, 200 with 2) + mod, - 25
// for sleep, - 15 for paralysis; over Data48 0x1dd0[level / 2] it resists,
// else charm makes it friendly (attitude 2), "%s is charmed.", and the
// others set status which to amount ("falls asleep." / "paralyzed.").
void Engine::monster_sleep(TownCreature& m, int mod, int which, int amount) {
    if (!m.active || m.species == 0 || m.species >= 200) return;
    if (which == 11 && ((m.species >= 0x8a && m.species <= 0x8e) || monster_m_type(m.species) == 8)) return;
    const uint8_t imm = immunity_bits(tables_, m.species);
    int roll = get_ran(1, 0, 100);
    if (imm & 0x01) roll *= 2;
    if (imm & 0x02) roll = 200;
    roll += mod;
    if (which == 11) roll -= 25;
    if (which == 12) roll -= 15;
    if (which == 11 && tables_.monst_ability[m.species] == 0x20) return;
    const std::string name = monster_name(m.species);
    const size_t row = std::min<size_t>(tables_.monster_sleep_chance.size() - 1, tables_.monst_level[m.species] / 2u);
    if (tables_.monster_sleep_chance[row] < roll) {
        log("  " + name + " resists.");
    } else if (which == 0) {
        m.attitude = 2;
        log("  " + name + " is charmed.");
    } else {
        m.status[static_cast<size_t>(which)] = static_cast<int16_t>(amount);
        log("  " + name + (which == 11 ? " falls asleep." : " paralyzed."));
    }
}

// The engine's own spells still mark creatures with poison, slow, sleep and
// fear; each turn these are handed to the EXE's statuses (poison and slow as
// FUN_1090_36f7 / 37dd amounts, sleep as status 11, fear off morale).
void Engine::fold_engine_statuses(TownCreature& c) {
    if (c.poison > 0) { monster_affect(c, 2, c.poison); c.poison = 0; }
    if (c.slow > 0) { c.status[3] = static_cast<int16_t>(std::max(-8, c.status[3] - c.slow)); c.slow = 0; }
    if (c.asleep > 0) { c.status[11] = static_cast<int16_t>(std::max<int>(c.status[11], c.asleep)); c.asleep = 0; }
    if (c.fear > 0) { c.morale -= c.fear; c.fear = 0; }
}

// FUN_1018_5d0b, after the monsters act, for every active creature:
//   acid (13): get_ran(acid, 1, 6) kind 3, acid - 1 ("Acid:" once);
//   asleep (11) at 1: "%s wakes up."; sleep and paralysis (12) step toward 0;
//   even turns (party age): bless, haste/slow and webs (1, 3, 6) step toward
//   0; poison (2): get_ran(poison, 1, 6) kind 2, poison - 1; disease (7):
//   get_ran(1, 1, 5) 1-2 poison 2, 3 slow 2, 4 curse 2, 5 scare 10, then 1 off
//   it if get_ran(1, 1, 6) < 4;
//   every 4th turn: spell points + 2 while below the maximum; dumbfounded
//   (9) steps toward 0.
void Engine::tick_monster_statuses() {
    bool acid_msg = false, poison_msg = false, disease_msg = false;
    for (size_t i = 0; i < active_creatures_.size(); ++i) {
        auto& c = active_creatures_[i];
        if (!c.active || c.species == 0) continue;
        init_monster_sp(c);
        if (c.status[13] > 0) {
            if (!acid_msg) { log("Acid:"); acid_msg = true; }
            monster_spell_damage(c, get_ran(c.status[13], 1, 6), 3);
            --c.status[13];
        }
        if (!c.active) continue;
        if (c.status[11] == 1) log("  " + monster_name(c.species) + " wakes up.");
        c.status[11] = toward_zero(c.status[11]);
        c.status[12] = toward_zero(c.status[12]);
        if (party_age_ % 2 == 0) {
            c.status[1] = toward_zero(c.status[1]);
            c.status[3] = toward_zero(c.status[3]);
            c.status[6] = toward_zero(c.status[6]);
            if (c.status[2] > 0) {
                if (!poison_msg) { log("Poisoned monsters:"); poison_msg = true; }
                monster_spell_damage(c, get_ran(c.status[2], 1, 6), 2);
                --c.status[2];
            }
            if (!c.active) continue;
            if (c.status[7] > 0) {
                if (!disease_msg) { log("Diseased monsters:"); disease_msg = true; }
                switch (get_ran(1, 1, 5)) {
                case 1: case 2: monster_affect(c, 2, 2); break;
                case 3: monster_affect(c, 3, 2); break;
                case 4: monster_affect(c, 1, 2); break;
                case 5: monster_affect(c, 0, 10); break;
                default: break;
                }
                if (get_ran(1, 1, 6) < 4) --c.status[7];
            }
        }
        if (party_age_ % 4 == 0) {
            if (c.sp < c.max_sp) c.sp += 2;
            c.status[9] = toward_zero(c.status[9]);
        }
    }
}

// --- stepping (FUN_1090_2465 .. 2244, 1d48) ----------------------------------

// FUN_1080_0fee / 0cff: every square of the creature at (x, y) must be on
// the map and inside the area (FUN_1080_02e9), not impassable (FUN_1080_14f9:
// terrain block >= 3), in combat not terrain 0xed..0xf2 or 0x4e, and
// without a PC (in combat any living one; outside, the party) or another
// creature. A force barrier also blocks (so none is broken in combat).
bool Engine::monster_can_enter(size_t ci, int x, int y) const {
    const auto& m = active_creatures_[ci];
    const int w = tables_.monster_width(m.species), h = tables_.monster_height(m.species);
    for (int i = 0; i < w; ++i) {
        for (int j = 0; j < h; ++j) {
            const int sx = x + i, sy = y + j;
            if (outside_monster_area(sx, sy)) return false;
            const uint8_t t = current_tile(sx, sy);
            if (tables_.is_impassable(t) || force_barrier_at(sx, sy)) return false;
            if (combat_mode_ && ((t >= 0xed && t <= 0xf2) || t == 0x4e)) return false;
            if (combat_mode_ ? pc_at_combat(sx, sy) != -1 : (sx == town_x_ && sy == town_y_)) return false;
            const auto* o = monster_at(sx, sy);
            if (o != nullptr && o != &m) return false;
        }
    }
    return true;
}

namespace {
// The EXE's field bits (town + 0x426 and the object grid at - 0x19e4) as the
// engine's fields hold them (Engine::add_field row / col / kind).
enum class FieldTest { Fire, Force, Ice, Antimagic, Stink, Sleep, Blades, Quickfire, Web };
bool field_is(const FloorField& f, FieldTest t) {
    switch (t) {
    case FieldTest::Fire: return f.kind == 2 && f.col != 4;
    case FieldTest::Ice: return f.kind == 2 && f.col == 4;
    case FieldTest::Force: return f.kind == 3;
    case FieldTest::Antimagic: return f.kind == 6;
    case FieldTest::Quickfire: return f.kind == 7;
    case FieldTest::Blades: return f.kind == 8;
    case FieldTest::Web: return f.kind == 1;
    case FieldTest::Stink: return f.kind == 0 && f.row == 0 && f.col == 2;
    case FieldTest::Sleep: return f.kind == 0 && f.row == 0 && f.col == 3;
    }
    return false;
}
} // namespace

// FUN_1090_2e2b(to, mode, creature): may the creature step onto (x, y)?
//   From a one-way square (terrain 0xf7..0xfa) not against its direction
//   (0xf7 no step to larger y, 0xf8 to smaller x, 0xf9 to smaller y, 0xfa to
//   larger x).
//   Willingness w = get_ran(1, 1, level / 2) (20 for ability 0xd) + health /
//   20, halved for a caster and for a docile creature (attitude 0). Into
//   antimagic (town + 0x426 bit 8) no caster; fire wall (4) needs w >= 3
//   (ability 0x16 ignores it), force wall (2) w >= 4, ice wall (0x20) w >= 5
//   (ability 0x17 ignores it), sleep cloud (0x80), blade wall (0x40) and
//   quickfire w >= 8, stinking cloud (0x10) w >= 4, web w >= 3 (m_type 12
//   ignores it).
//   Barriers, crates and barrels: monster_meets_objects.
//   Terrain there: 7, 10, 13, 16, 78, 101, 118, 133, 151, 153, 187, 200,
//   237..242 block; lava (75, 76) only takes a creature that fire can't hurt
//   (resistance 2); an unlocked door (103, 120, 135) blocks, and a creature
//   that isn't docile (or friendly outside combat: FUN_1090_2960) opens it
//   (+ 4, sound 58); 172 blocks docile creatures; 86 in an outdoor fight lets
//   the creature leave the field ("Monster escaped!"); the rest are fine.
bool Engine::monster_step_rules(size_t ci, int x, int y) {
    auto& m = active_creatures_[ci];
    const uint8_t here = current_tile(m.x, m.y);
    if ((here == 0xf7 && y > m.y) || (here == 0xf8 && x < m.x) || (here == 0xf9 && y < m.y) || (here == 0xfa && x > m.x))
        return false;
    const uint8_t sp = m.species;
    const bool caster = sp < 200 && (tables_.monst_mu[sp] || tables_.monst_cl[sp]);
    const uint8_t ab = sp < 200 ? tables_.monst_ability[sp] : 0;
    int w = ab == 0xd ? 20 : get_ran(1, 1, (sp < 200 ? tables_.monst_level[sp] : 0) / 2);
    w += m.hp / 20;
    if (caster) w /= 2;
    if (m.attitude == 0) w /= 2;
    auto has = [&](FieldTest t) {
        for (const auto& f : fields_) if (f.x == x && f.y == y && field_is(f, t)) return true;
        return false;
    };
    if (has(FieldTest::Antimagic) && caster) return false;
    if (has(FieldTest::Fire) && ab != 0x16 && w < 3) return false;
    if (has(FieldTest::Force) && w < 4) return false;
    if (has(FieldTest::Ice) && ab != 0x17 && w < 5) return false;
    if (has(FieldTest::Sleep) && w < 8) return false;
    if (has(FieldTest::Blades) && w < 8) return false;
    if (has(FieldTest::Quickfire) && w < 8) return false;
    if (has(FieldTest::Stink) && w < 4) return false;
    if (has(FieldTest::Web) && monster_m_type(sp) != 12 && w < 3) return false;
    // FUN_1090_2960: docile, or friendly while no hostile creature is about.
    const bool timid = m.attitude == 0 || (m.attitude == 2 && !combat_mode_);
    bool stop = false;
    const bool enter = monster_meets_objects(ci, x, y, w, timid, stop);
    if (stop) return false;
    const uint8_t t = current_tile(x, y);
    switch (t) {
    case 7: case 10: case 13: case 16: case 78: case 101: case 118: case 133:
    case 151: case 153: case 187: case 200: case 237: case 238: case 239: case 240: case 241: case 242:
        return false;
    case 75: case 76:
        return sp < 200 && tables_.monst_fire_res[sp] >= 2; // whatever is on it (1090:34d1)
    case 103: case 120: case 135:
        if (!timid) {
            set_town_tile(x, y, static_cast<uint8_t>(t + 4));
            if (sfx_enabled_) assets_.play_sound(58);
        }
        return false;
    case 172:
        return enter && !timid;
    case 86:
        if (combat_mode_ && encounter_.active) {
            m.active = false;
            log("Monster escaped!");
        }
        return false;
    default:
        return enter;
    }
}

// FUN_1090_2465 / 28d4 / 24e8: one step by (dx, dy). In combat the squares
// are checked first (FUN_1080_0fee), then the step rules (FUN_1090_2e2b);
// outside combat the rules come first, so a door opens even when someone
// stands behind it.
bool Engine::monster_step(size_t ci, int dx, int dy) {
    const int nx = active_creatures_[ci].x + dx, ny = active_creatures_[ci].y + dy;
    if (combat_mode_) {
        if (!monster_can_enter(ci, nx, ny) || !monster_step_rules(ci, nx, ny)) return false;
    } else {
        if (!monster_step_rules(ci, nx, ny) || !monster_can_enter(ci, nx, ny)) return false;
    }
    auto& m = active_creatures_[ci];
    if (!m.active) return false;
    m.x = static_cast<uint8_t>(nx);
    m.y = static_cast<uint8_t>(ny);
    monster_crush_objects(ci);
    return true;
}

// FUN_1090_2005(monster, from, to): toward (tx, ty): the diagonal toward it
// (NW, SE, SW, NE order of tests), then straight (W, E, S, N); failing all,
// DS 0x48d0 + 1 and one random step get_ran(1, 0, 2) - 1 each way (the first
// roll is made and thrown away, so both axes get the second).
bool Engine::monster_toward(size_t ci, int tx, int ty) {
    const int fx = active_creatures_[ci].x, fy = active_creatures_[ci].y;
    bool moved = false;
    if (!moved && tx < fx && ty < fy) moved = monster_step(ci, -1, -1);
    if (!moved && fx < tx && fy < ty) moved = monster_step(ci, 1, 1);
    if (!moved && tx < fx && fy < ty) moved = monster_step(ci, -1, 1);
    if (!moved && fx < tx && ty < fy) moved = monster_step(ci, 1, -1);
    if (!moved && tx < fx) moved = monster_step(ci, -1, 0);
    if (!moved && fx < tx) moved = monster_step(ci, 1, 0);
    if (!moved && fy < ty) moved = monster_step(ci, 0, 1);
    if (!moved && ty < fy) moved = monster_step(ci, 0, -1);
    if (!moved) {
        ++stuck_moves_;
        get_ran(1, 0, 2);
        const int d = get_ran(1, 0, 2) - 1;
        moved = monster_step(ci, d, d);
    }
    return moved;
}

// FUN_1090_2244: away from (tx, ty), the same order reversed; failing all,
// DS 0x48d0 + 1 and a wander (FUN_1090_1d48).
bool Engine::monster_away(size_t ci, int tx, int ty) {
    const int fx = active_creatures_[ci].x, fy = active_creatures_[ci].y;
    bool moved = false;
    if (!moved && ty < fy && tx < fx) moved = monster_step(ci, 1, 1);
    if (!moved && fx < tx && fy < ty) moved = monster_step(ci, -1, -1);
    if (!moved && tx < fx && fy < ty) moved = monster_step(ci, 1, -1);
    if (!moved && fx < tx && ty < fy) moved = monster_step(ci, -1, 1);
    if (!moved && tx < fx) moved = monster_step(ci, 1, 0);
    if (!moved && fx < tx) moved = monster_step(ci, -1, 0);
    if (!moved && fy < ty) moved = monster_step(ci, 0, -1);
    if (!moved && ty < fy) moved = monster_step(ci, 0, 1);
    if (!moved) {
        ++stuck_moves_;
        moved = monster_wander(ci);
    }
    return moved;
}

// FUN_1090_1d48: the creature walks toward its wander square (DS 0x6cb2),
// dropped once reached. With none, or no step: 3 tries at (x, y) +
// get_ran(1, 0, 24) - 12 each way, inside the area and in sight (obscurity
// sum < 5); else one of the town's 4 wandering spots (header + 0x14,
// get_ran(1, 0, 3)) if inside the area and get_ran(1, 0, 1) == 1, else
// (x, y) + get_ran(1, 0, 20) - 10 each way if inside.
bool Engine::monster_wander(size_t ci) {
    {
        auto& m = active_creatures_[ci];
        if (m.wander_x == m.x && m.wander_y == m.y) m.wander_x = 0;
    }
    bool moved = false;
    if (active_creatures_[ci].wander_x > 0)
        moved = monster_toward(ci, active_creatures_[ci].wander_x, active_creatures_[ci].wander_y);
    if (moved) return true;
    auto& m = active_creatures_[ci];
    m.wander_x = 0;
    for (int k = 0; k < 3; ++k) {
        const int x = static_cast<int8_t>(static_cast<uint8_t>(m.x + get_ran(1, 0, 24) - 12));
        const int y = static_cast<int8_t>(static_cast<uint8_t>(m.y + get_ran(1, 0, 24) - 12));
        if (!outside_monster_area(x, y) && sight_obscurity_sum(m.x, m.y, x, y) < 5) {
            m.wander_x = static_cast<uint8_t>(x);
            m.wander_y = static_cast<uint8_t>(y);
            break;
        }
    }
    if (m.wander_x == 0) {
        const int k = get_ran(1, 0, 3);
        std::pair<int, int> spot{0, 0};
        if (mode_ == GameMode::Town && !encounter_.active) {
            if (const auto* t = world_.town(town_id_)) spot = t->wandering_locs[static_cast<size_t>(k)];
        }
        if (!outside_monster_area(spot.first, spot.second) && get_ran(1, 0, 1) == 1) {
            m.wander_x = static_cast<uint8_t>(spot.first);
            m.wander_y = static_cast<uint8_t>(spot.second);
        } else {
            const int x = static_cast<int8_t>(static_cast<uint8_t>(m.x + get_ran(1, 0, 20) - 10));
            const int y = static_cast<int8_t>(static_cast<uint8_t>(m.y + get_ran(1, 0, 20) - 10));
            if (!outside_monster_area(x, y)) {
                m.wander_x = static_cast<uint8_t>(x);
                m.wander_y = static_cast<uint8_t>(y);
            }
        }
    }
    if (active_creatures_[ci].wander_x > 0)
        return monster_toward(ci, active_creatures_[ci].wander_x, active_creatures_[ci].wander_y);
    return false;
}

// FUN_1090_107f / 2612: a creature standing in a barrier, quickfire, force or
// blade wall, stinking or sleep cloud (or a caster in antimagic) looks for a
// square up to 2 away each way (75 tries, get_ran(1, -2, 2)) inside the area,
// free, in plain sight (obscurity sum 0) and clear of all but webs; the first
// next to it is taken, else the last that passed. (Fire and ice walls never
// count: the EXE tests a byte against 0 there.)
bool Engine::monster_field_escape(size_t ci, std::pair<int, int>& spot) {
    const auto& m = active_creatures_[ci];
    bool bad = false;
    for (int k : {3, 7, 8}) if (has_field_kind(m.x, m.y, k)) bad = true;
    for (const auto& f : fields_) {
        if (f.x == m.x && f.y == m.y && (field_is(f, FieldTest::Stink) || field_is(f, FieldTest::Sleep))) bad = true;
    }
    if (object_at(m.x, m.y, kFireBarrier | kForceBarrier)) bad = true;
    const bool caster = m.species < 200 && (tables_.monst_mu[m.species] || tables_.monst_cl[m.species]);
    if (caster && has_field_kind(m.x, m.y, 6)) bad = true;
    if (!bad) return false;
    std::pair<int, int> found{0x78, 0x78};
    bool any = false;
    for (int i = 0; i < 75; ++i) {
        const int x = m.x + get_ran(1, -2, 2);
        const int y = m.y + get_ran(1, -2, 2);
        if (outside_monster_area(x, y) || !monster_can_enter(ci, x, y) || sight_obscurity_sum(m.x, m.y, x, y) != 0) continue;
        if (creature_avoids(x, y)) continue;
        found = {x, y};
        any = true;
        if (std::abs(x - m.x) < 2 && std::abs(y - m.y) < 2) break;
    }
    if (!any) return false;
    spot = found;
    return true;
}

// --- targets (FUN_1090_11d9, 1a10, 15f5, 175d, 18da, 188e) -----------------

// FUN_1090_15f5: the nearest creature of the other side (odd vs even
// attitude, or another odd attitude) the creature can see; a tie goes to the
// newer one when get_ran(1, 0, 7) < 4. 100 + index, or 6.
int Engine::nearest_enemy_creature(size_t ci) {
    const auto& m = active_creatures_[ci];
    int best = 1000, res = kNone;
    for (size_t i = 0; i < active_creatures_.size(); ++i) {
        const auto& o = active_creatures_[i];
        if (!o.active || o.species == 0) continue;
        const bool foe = (odd(m.attitude) && !odd(o.attitude)) || (!odd(m.attitude) && odd(o.attitude)) ||
                         (odd(m.attitude) && o.attitude != m.attitude);
        if (!foe) continue;
        const int d = sq_dist(m.x, m.y, o.x, o.y);
        bool look = d < best;
        if (!look && d == best) look = get_ran(1, 0, 7) < 4;
        if (look && monster_sees(m, o.x, o.y, false)) {
            best = d;
            res = 100 + static_cast<int>(i);
        }
    }
    return res;
}

// FUN_1090_175d: a PC for a hostile creature (even attitude: 6; outside
// combat: 0, the party). get_ran(1, 0, 5) until a living PC it can see (6
// tries); then, carrying the count on, rerolled while the count is under 4
// and the PC is dead, over 4 away or out of sight. The last roll is taken
// whenever the count stayed under 6.
int Engine::pick_pc_target(size_t ci) {
    const auto& m = active_creatures_[ci];
    if (!odd(m.attitude)) return kNone;
    if (!combat_mode_) return 0;
    int tries = 0, res = kNone;
    int k = get_ran(1, 0, 5);
    auto ok_seen = [&](int p) { return pc_targetable(p) && monster_sees(m, pc_spot(p).first, pc_spot(p).second, false); };
    while (tries < 6 && !ok_seen(k)) {
        k = get_ran(1, 0, 5);
        ++tries;
    }
    if (tries < 6) res = k;
    k = get_ran(1, 0, 5);
    while (tries < 4 && (!pc_targetable(k) || sq_dist(m.x, m.y, pc_spot(k).first, pc_spot(k).second) > 4 || !ok_seen(k))) {
        k = get_ran(1, 0, 5);
        ++tries;
    }
    if (tries < 6) res = k;
    return res;
}

// FUN_1090_11d9: a creature target that is on its own side or gone, or a
// dead PC, is dropped. In combat a hostile creature first takes the last PC
// to cast a spell (DS 0x6ea4) when get_ran(1, 1, 5) < 5, then the last to
// shoot (0x6ea6) when < 3, if alive and in sight; then it keeps a PC target
// it can see. Otherwise a PC
// (pick_pc_target) and a creature (nearest_enemy_creature): with only one,
// that; outside combat a creature of even attitude takes the creature, and a
// hostile one the creature only if it is nearer than the party (else 0); in
// combat the PC unless both are equally far, then the creature when
// get_ran(1, 0, 6) < 3.
int Engine::pick_target(size_t ci) {
    auto& m = active_creatures_[ci];
    int& t = m.target;
    if (t >= 100) {
        if (!creature_live(t)) t = kNone;
        else {
            const int a = active_creatures_[static_cast<size_t>(t - 100)].attitude;
            if ((odd(m.attitude) && a == m.attitude) || (!odd(m.attitude) && !odd(a))) t = kNone;
        }
    }
    if (t < 6 && !pc_targetable(t)) t = kNone;
    if (combat_mode_ && odd(m.attitude)) {
        if (last_caster_ < 6 && get_ran(1, 1, 5) < 5) {
            const auto p = pc_spot(last_caster_);
            if (monster_sees(m, p.first, p.second, false) && party_pcs_[static_cast<size_t>(last_caster_)].main_status == 1)
                return last_caster_;
        }
        if (last_shooter_ < 6 && get_ran(1, 1, 5) < 3) {
            const auto p = pc_spot(last_shooter_);
            if (monster_sees(m, p.first, p.second, false) && party_pcs_[static_cast<size_t>(last_shooter_)].main_status == 1)
                return last_shooter_;
        }
    }
    if (combat_mode_ && odd(m.attitude) && t < 6) {
        const auto p = pc_spot(t);
        if (monster_sees(m, p.first, p.second, false)) return t;
    }
    const int pc = pick_pc_target(ci);
    const int mon = nearest_enemy_creature(ci);
    const auto& me = active_creatures_[ci];
    if (pc != kNone && mon == kNone) return pc;
    if (pc == kNone && mon != kNone) return mon;
    if (pc == kNone && mon == kNone) return kNone;
    const auto ms = target_spot(mon);
    if (!combat_mode_) {
        if (!odd(me.attitude)) return mon;
        return sq_dist(me.x, me.y, ms.first, ms.second) < sq_dist(me.x, me.y, town_x_, town_y_) ? mon : 0;
    }
    const auto ps = pc_spot(pc);
    if (sq_dist(me.x, me.y, ms.first, ms.second) == sq_dist(me.x, me.y, ps.first, ps.second) && get_ran(1, 0, 6) < 3)
        return mon;
    return pc;
}

// FUN_1090_1a10(monster, t): prefer something next to it. Hostile: outside
// combat 0 (the party) if next to it, else t; in combat t if it is a PC or
// creature next to it, else the first living PC next to it with
// awkwardness (FUN_1090_41c3) under 2, else a creature of even attitude next
// to it (each 2 in 3: get_ran(1, 0, 2) < 2), else, if any PCs are next to it,
// the get_ran(1, 1, n)th of them, else t. Even attitude: t if a creature next
// to it, else the first hostile creature next to it, else t.
int Engine::prefer_adjacent_target(size_t ci, int t) {
    const auto& m = active_creatures_[ci];
    if (odd(m.attitude)) {
        if (!combat_mode_) return monster_next_to(m, town_x_, town_y_) ? 0 : t;
        if (t < 6 && pc_targetable(t) && monster_next_to(m, pc_spot(t).first, pc_spot(t).second)) return t;
        if (creature_live(t)) {
            const auto s = target_spot(t);
            if (monster_next_to(m, s.first, s.second)) return t;
        }
        for (int i = 0; i < 6; ++i) {
            if (pc_targetable(i) && monster_next_to(m, pc_spot(i).first, pc_spot(i).second) && pc_awkwardness(i) < 2) return i;
        }
        for (size_t i = 0; i < active_creatures_.size(); ++i) {
            const auto& o = active_creatures_[i];
            if (o.active && o.species != 0 && !odd(o.attitude) && monster_next_to(m, o.x, o.y) && get_ran(1, 0, 2) < 2)
                return 100 + static_cast<int>(i);
        }
        int n = 0;
        for (int i = 0; i < 6; ++i) if (pc_targetable(i) && monster_next_to(m, pc_spot(i).first, pc_spot(i).second)) ++n;
        if (n == 0) return t;
        int k = get_ran(1, 1, n);
        for (int i = 0; i < 6; ++i) {
            const bool next = pc_targetable(i) && monster_next_to(m, pc_spot(i).first, pc_spot(i).second);
            if (k < 2 && next) return i;
            if (next) --k;
        }
        return t;
    }
    if (creature_live(t)) {
        const auto s = target_spot(t);
        if (monster_next_to(m, s.first, s.second)) return t;
    }
    for (size_t i = 0; i < active_creatures_.size(); ++i) {
        const auto& o = active_creatures_[i];
        if (o.active && o.species != 0 && odd(o.attitude) && monster_next_to(m, o.x, o.y)) return 100 + static_cast<int>(i);
    }
    return t;
}

// FUN_1090_18da: the living PC nearest the square, or 6.
int Engine::nearest_pc(int x, int y) const {
    int best = 200, res = kNone;
    for (int i = 0; i < 6; ++i) {
        if (!pc_targetable(i)) continue;
        const auto p = pc_spot(i);
        const int d = sq_dist(x, y, p.first, p.second);
        if (d < best) { best = d; res = i; }
    }
    return res;
}

// FUN_1090_188e: get_ran(1, 0, 5) until a living PC (51 tries), else the last.
int Engine::random_living_pc() {
    int k = 0;
    for (int i = 0; i <= 50; ++i) {
        k = get_ran(1, 0, 5);
        if (party_pcs_[static_cast<size_t>(k)].main_status == 1) return k;
    }
    return k;
}

// --- creature against creature (FUN_1018_67f7) ------------------------------

// Each of the attacker's 3 attacks a > 0 while the target is active: a
// docile target (attitude 0) becomes 2. roll = get_ran(1, 0, 100)
// - 5 x min(10, bless) + 5 x target's bless - 15 + 5 x (webs / 3), - 80 at a
// sleeping or paralysed target; it hits if chance[(skill + 4) / 2] >= roll
// for get_ran(a / 100 + 1, 1, a % 100) + min(10, bless) (kind from the
// attacker's m_type: FUN_1018_d4ba), else "Misses." After a hit: the first
// attack poisons by the attacker's poison; ability 0x12 slows 2 (6 in 9),
// 0x1b webs 4, 0x1c sleep (6, -15), 0x1d paralysis (500, -5), 0x1f acid 3,
// 0x0f / 0x11 get_ran(3, 1, 10) cold (6 in 9).
void Engine::monster_melee_monster(size_t ai, size_t ti) {
    if (ai >= active_creatures_.size() || ti >= active_creatures_.size()) return;
    const uint8_t sp = active_creatures_[ai].species;
    if (sp >= 200) return;
    const uint16_t attacks[3] = {tables_.monst_a1[sp], tables_.monst_a2[sp], tables_.monst_a3[sp]};
    auto chance = [this](int i) { return tables_.skill_chance[static_cast<size_t>(std::clamp(i, 0, 20))]; };
    const uint8_t mt = monster_m_type(sp);
    const int kind = mt == 7 ? 6 : (mt == 8 ? 7 : 0);
    const uint8_t ab = tables_.monst_ability[sp];
    for (int i = 0; i < 3; ++i) {
        const int a = static_cast<int16_t>(attacks[i]);
        auto& me = active_creatures_[ai];
        auto& t = active_creatures_[ti];
        if (!t.active) break;
        if (a <= 0) continue;
        if (t.attitude == 0) t.attitude = 2;
        const int bless = std::min<int>(10, me.status[1]);
        int roll = get_ran(1, 0, 100) - 5 * bless + 5 * t.status[1] - 15 + 5 * (me.status[6] / 3);
        const int dam = get_ran(a / 100 + 1, 1, a % 100) + bless;
        if (t.status[11] > 0 || t.status[12] > 0) roll -= 80;
        if (chance((tables_.monst_skill[sp] + 4) / 2) < roll) {
            log(monster_name(sp) + " misses.");
            if (sfx_enabled_) assets_.play_sound(2);
            continue;
        }
        log(monster_name(sp) + " hits " + monster_name(t.species) + ".");
        const int before = t.hp;
        monster_spell_damage(t, dam, kind);
        if (t.hp >= before) continue;
        if (i == 0 && tables_.monst_poison[sp] > 0) monster_affect(t, 2, tables_.monst_poison[sp]);
        if (ab == 0x12 && get_ran(1, 0, 8) < 6) { log("  Stuns!"); monster_affect(t, 3, 2); }
        if (ab == 0x1b) { log("  Webs!"); monster_affect(t, 6, 4); }
        if (ab == 0x1c) { log("  Sleeps!"); monster_sleep(t, -15, 11, 6); }
        if (ab == 0x1d) { log("  Paralysis touch!"); monster_sleep(t, -5, 12, 500); }
        if (ab == 0x1f) { log("  Acid touch!"); monster_affect(t, 13, 3); }
        if ((ab == 0x0f || ab == 0x11) && get_ran(1, 0, 8) < 6) {
            log("  Freezing touch!");
            monster_spell_damage(t, get_ran(3, 1, 10), 5);
        }
    }
}

// FUN_1018_5a9c, after a creature acts in sight of its target: ability 0x16
// leaves fire walls (Data32 0x788 ring, code 5), 0x17 cold (code 8), 0x18
// antimagic (the 3x3 at 0x736, code 6); ability 0x23 1 in 2 summons species
// 0x8a + get_ran(1, 0, 3) ("Alien slime summons aid."), species 0x88 1 in 4
// summons 100 ("Naga summons aid."), 0xa8 1 in 5 summons 0x3f ("Dark Wyrm
// summons aid."), 0x62 / 0xb1 1 in 5 summon 0x66 + get_ran(1, 0, 1)
// ("Vahnatai uses Soul Crystal."), each for 130 (sound 0x3d).
void Engine::monster_after_action(size_t ci) {
    const auto me = active_creatures_[ci];
    const uint8_t ab = me.species < 200 ? tables_.monst_ability[me.species] : 0;
    if (ab == 0x16) pattern_effect(tables_.ring_pattern, {me.x, me.y}, 5);
    if (ab == 0x17) pattern_effect(tables_.ring_pattern, {me.x, me.y}, 8);
    if (ab == 0x18) pattern_effect(tables_.blast_pattern, {me.x, me.y}, 6);
    auto aid = [&](uint8_t s, const char* text) {
        if (monster_summon(ci, s, 130)) {
            log(text);
            if (sfx_enabled_) assets_.play_sound(0x3d);
        }
    };
    if (ab == 0x23 && get_ran(1, 0, 1) == 0) {
        const int k = get_ran(1, 0, 3);
        aid(static_cast<uint8_t>(0x8a + k), "Alien slime summons aid.");
    }
    if (me.species == 0x88 && get_ran(1, 0, 3) == 1) aid(100, "Naga summons aid.");
    if (me.species == 0xa8 && get_ran(1, 0, 4) == 1) aid(0x3f, "Dark Wyrm summons aid.");
    if ((me.species == 0x62 || me.species == 0xb1) && get_ran(1, 0, 4) == 1) {
        const int k = get_ran(1, 0, 1);
        aid(static_cast<uint8_t>(0x66 + k), "Vahnatai uses Soul Crystal.");
    }
}

// --- the turn ---------------------------------------------------------------

// FUN_1090_0b24 (town, outside combat), for each creature that isn't asleep
// or paralysed: a waiting one has no target; a roused one takes
// prefer_adjacent_target(pick_target()), and 0 (the party) becomes a random
// living PC (FUN_1090_188e) within 8, else none; only hostile ones keep a PC.
// A roused creature, or any of even attitude, that is docile or has no
// target, the town not hostile and it mobile: hostile ones 1 in 2 step toward
// the party, the rest wander. Then, if hostile (or the town is) and mobile
// with a target: below 0 morale (unless ability 0xd or m_type 8) it steps
// away and gains 1 morale when get_ran(1, 0, 10) < 6; else it leaves a bad
// field, or a caster with the target in sight (obscurity sum < 4) stays, or
// it steps toward the target. A waiting hostile creature within 8 of the
// party is roused when get_ran(1, 1, 100) (+ 46 while the party is hidden)
// + 10 x obscurity between them < 50 ("Monster saw you!"), or when any
// roused creature is within 5.
void Engine::town_monster_moves() {
    for (size_t ci = 0; ci < active_creatures_.size(); ++ci) {
        {
            auto& c = active_creatures_[ci];
            if (!c.active || c.species == 0 || c.status[11] > 0 || c.status[12] > 0) continue;
            init_monster_sp(c);
        }
        int t = kNone;
        if (active_creatures_[ci].act != 1) {
            t = prefer_adjacent_target(ci, pick_target(ci));
            if (t == 0) {
                const auto& c = active_creatures_[ci];
                t = sq_dist(c.x, c.y, town_x_, town_y_) < 9 ? random_living_pc() : kNone;
            }
        }
        if (!odd(active_creatures_[ci].attitude) && t < 6) t = kNone;
        active_creatures_[ci].target = t;
        const auto& c0 = active_creatures_[ci];
        if (c0.act == 2 || !odd(c0.attitude)) {
            if ((c0.attitude == 0 || t == kNone) && !town_hostile_ && c0.mobile == 1) {
                if (odd(c0.attitude) && get_ran(1, 0, 1) != 0) monster_toward(ci, town_x_, town_y_);
                else monster_wander(ci);
            }
            const auto& c = active_creatures_[ci];
            if ((c.attitude > 0 || town_hostile_) && c.mobile == 1 && t != kNone) {
                const auto ts = t > 6 ? target_spot(t) : std::make_pair(town_x_, town_y_);
                const uint8_t ab = c.species < 200 ? tables_.monst_ability[c.species] : 0;
                std::pair<int, int> spot;
                if (c.morale < 0 && ab != 0xd && monster_m_type(c.species) != 8) {
                    monster_away(ci, ts.first, ts.second);
                    if (get_ran(1, 0, 10) < 6) ++active_creatures_[ci].morale;
                } else if (monster_field_escape(ci, spot)) {
                    monster_toward(ci, spot.first, spot.second);
                } else {
                    const bool caster = c.species < 200 && (tables_.monst_mu[c.species] || tables_.monst_cl[c.species]);
                    if (!(caster && sight_obscurity_sum(c.x, c.y, ts.first, ts.second) < 4))
                        monster_toward(ci, ts.first, ts.second);
                }
            }
        }
        auto& c = active_creatures_[ci];
        if (c.act == 1 && odd(c.attitude) && sq_dist(c.x, c.y, town_x_, town_y_) <= 8) {
            const int roll = get_ran(1, 1, 100) + (stealth_turns_ > 0 ? 46 : 0) +
                             10 * sight_obscurity_sum(c.x, c.y, town_x_, town_y_);
            if (roll < 50) {
                c.act = 2;
                log("Monster saw you!");
                if (sfx_enabled_) assets_.play_sound(kSfxMiss);
            }
            for (const auto& o : active_creatures_) {
                if (o.active && o.act == 2 && sq_dist(c.x, c.y, o.x, o.y) < 6) c.act = 2;
            }
        }
    }
}

// FUN_1018_4929. First, for every active creature:
//   in combat a waiting hostile one is roused when get_ran(1, 1, 100) (+ 45
//   while hidden) + 10 x obscurity to the nearest PC < 50, or when a roused
//   creature is within 5 (FUN_1018_9985 with 1);
//   a waiting hostile one is roused by an active creature of even attitude
//   within 6 in sight; a waiting friendly one (attitude 2) by a hostile one,
//   and made mobile;
//   action points (record + 0x16): a roused creature's speed (Data39 0xaf0),
//   max(1, speed / 3) outside combat; 0 on even turns while slowed; less
//   webs / 2 (not below 0; at 0, webs - 2); doubled while hasted; 0 asleep or
//   paralysed;
//   a summoned creature whose time % 100 is 1 "disappears."; the time steps
//   toward 0.
// Then each creature acts while it has points (and, per creature, fewer than
// 2 idle tries, DS 0x48d0):
//   target: in combat prefer_adjacent_target(pick_target()), outside it the
//   one town_monster_moves chose;
//   a creature that would rather keep away (a caster within 4 of the nearest
//   PC but not next to it, or a thrower, ability 1..3 or 0x14, within 5 of
//   its target but not next to it), or one out of morale (<= 0, unless
//   ability 0xd or m_type 8): morale + 1 if below 0, + 1 above 50 health,
//   + 1 on get_ran(1, 1, 6) == 3; mobile, it steps away (1 point);
//   with the target in sight both ways and not docile: breath (4 points),
//   mage (5), priest (4), ranged ability (2 for 0xb, 7, 0x14; 1 for 0xa; else
//   3) as in step 1..3 of the attack order, then melee next to the target (4);
//   in combat, not having acted: mobile, it leaves a bad field or steps toward
//   its target (or the nearest PC), a docile one wanders (an idle try), 1
//   point; not mobile, 1 point and an idle try. Outside combat 1 point and an
//   idle try.
//   After acting in sight of the target: monster_after_action.
// Last: tick_monster_statuses.
void Engine::step_monsters() {
    if (mode_ != GameMode::Town) return;
    in_monster_turn_ = true;
    for (auto& c : active_creatures_) {
        if (!c.active || c.species == 0) continue;
        init_monster_sp(c);
        fold_engine_statuses(c);
    }
    if (!combat_mode_) town_monster_moves();

    std::vector<int> ap(active_creatures_.size(), 0);
    for (size_t ci = 0; ci < active_creatures_.size(); ++ci) {
        auto& c = active_creatures_[ci];
        if (!c.active || c.species == 0) continue;
        if (combat_mode_ && c.act == 1 && odd(c.attitude)) {
            const auto np = nearest_pc_spot(c.x, c.y);
            const int roll = get_ran(1, 1, 100) + (stealth_turns_ > 0 ? 45 : 0) +
                             10 * sight_obscurity_sum(c.x, c.y, np.first, np.second);
            if (roll < 50) c.act = 2;
            for (const auto& o : active_creatures_) {
                if (o.active && o.act == 2 && std::max(std::abs(o.x - c.x), std::abs(o.y - c.y)) <= 5) c.act = 2;
            }
        }
        if (c.act == 1 && odd(c.attitude)) {
            for (const auto& o : active_creatures_) {
                if (o.active && o.species != 0 && !odd(o.attitude) && sq_dist(c.x, c.y, o.x, o.y) <= 6 &&
                    sight_obscurity_sum(c.x, c.y, o.x, o.y) < 5)
                    c.act = 2;
            }
        }
        if (c.act == 1 && c.attitude == 2) {
            for (const auto& o : active_creatures_) {
                if (o.active && o.species != 0 && odd(o.attitude) && sq_dist(c.x, c.y, o.x, o.y) <= 6 &&
                    sight_obscurity_sum(c.x, c.y, o.x, o.y) < 5) {
                    c.act = 2;
                    c.mobile = 1;
                }
            }
        }
        int p = 0;
        if (c.act == 2) {
            p = c.species < 200 ? tables_.monst_speed[c.species] : 4;
            if (!combat_mode_) p = std::max(1, p / 3);
            if (party_age_ % 2 == 0 && c.status[3] < 0) p = 0;
            if (p > 0) {
                p = std::max(0, p - c.status[6] / 2);
                if (p == 0) c.status[6] = static_cast<int16_t>(std::max(0, c.status[6] - 2));
            }
            if (c.status[3] > 0) p *= 2;
        }
        if (c.status[11] > 0 || c.status[12] > 0) p = 0;
        if (c.summoned > 0) {
            if (c.summoned % 100 == 1) {
                c.active = false;
                p = 0;
                log(monster_name(c.species) + " disappears.");
            }
            c.summoned = static_cast<uint16_t>(c.summoned - 1);
        }
        ap[ci] = p;
    }

    for (size_t ci = 0; ci < active_creatures_.size(); ++ci) {
        if (ci >= ap.size()) ap.push_back(0); // creatures summoned this turn wait
        if (!active_creatures_[ci].active || active_creatures_[ci].species == 0) continue;
        const bool doomed = std::any_of(vfx_.begin(), vfx_.end(), [&](const ActiveVfx& v) {
            return !v.is_burst && v.target_idx == static_cast<int>(ci) && !v.is_miss &&
                   v.damage >= active_creatures_[ci].hp;
        });
        if (doomed) continue;
        stuck_moves_ = 0;
        // 1018:4d3f: which PCs stand next to it before it acts.
        std::array<bool, 6> beside{};
        for (int i = 0; i < 6; ++i)
            beside[static_cast<size_t>(i)] = combat_mode_ && pc_targetable(i) &&
                                             monster_next_to(active_creatures_[ci], pc_spot(i).first, pc_spot(i).second);
        while (ap[ci] > 0 && active_creatures_[ci].active) {
            auto spend = [&](int n) { ap[ci] = std::max(0, ap[ci] - n); };
            int t;
            if (combat_mode_) {
                t = prefer_adjacent_target(ci, pick_target(ci));
                active_creatures_[ci].target = t;
            } else {
                t = active_creatures_[ci].target;
            }
            if (t < 0 || (t > 5 && t < 100)) t = kNone;
            active_creatures_[ci].target = t;
            const auto ts = target_spot(t);
            bool acted = false;
            bool keep_away = false;
            {
                const auto& c = active_creatures_[ci];
                const uint8_t ab = c.species < 200 ? tables_.monst_ability[c.species] : 0;
                if (t != kNone && ap[ci] > 1 && stuck_moves_ == 0) {
                    const auto np = nearest_pc_spot(c.x, c.y);
                    const bool caster = c.species < 200 && (tables_.monst_mu[c.species] || tables_.monst_cl[c.species]);
                    if (caster && sq_dist(c.x, c.y, np.first, np.second) < 5 && !monster_next_to(c, np.first, np.second)) keep_away = true;
                    if (((ab > 0 && ab < 4) || ab == 0x14) && sq_dist(c.x, c.y, ts.first, ts.second) < 6 &&
                        !monster_next_to(c, ts.first, ts.second))
                        keep_away = true;
                }
                if (t != kNone && ((c.morale <= 0 && ab != 0xd && monster_m_type(c.species) != 8) || keep_away)) {
                    auto& cm = active_creatures_[ci];
                    if (cm.morale < 0) ++cm.morale;
                    if (cm.hp > 50) ++cm.morale;
                    if (get_ran(1, 1, 6) == 3) ++cm.morale;
                    const bool can_flee = cm.mobile == 1 && ((t < 6 && party_pcs_[static_cast<size_t>(t)].main_status == 1) || t >= 100);
                    if (can_flee && monster_away(ci, ts.first, ts.second)) {
                        acted = true;
                        spend(1);
                    }
                }
            }
            const auto& c = active_creatures_[ci];
            const bool sees = t != kNone && c.attitude > 0 && monster_sees(c, ts.first, ts.second, false) &&
                              monster_sees(c, ts.first, ts.second, true);
            const int edist = sq_dist(c.x, c.y, ts.first, ts.second);
            const bool adjacent = t != kNone && monster_next_to(c, ts.first, ts.second);
            if (sees && t < 6) {
                const uint8_t sp = c.species;
                const uint8_t breath = tables_.monst_breath[sp];
                const uint8_t mu = tables_.monst_mu[sp], cl = tables_.monst_cl[sp];
                const int lvl = tables_.monst_level[sp];
                const uint8_t ab = tables_.monst_ability[sp];
                if (breath > 0 && get_ran(1, 1, 8) < 4 && !acted && edist <= 7) {
                    monster_breathe(active_creatures_[ci], t);
                    acted = true;
                    spend(4);
                }
                if (mu > 0 && get_ran(1, 1, 10) < (cl > 0 ? 6 : 9) && !acted) {
                    const bool skip = adjacent && get_ran(1, 0, 2) >= 2 && sp < 0xa0 && lvl <= 9;
                    if (!skip && edist <= 10) {
                        monster_cast(ci, t, false);
                        acted = true;
                        spend(5);
                    }
                }
                if (cl > 0 && get_ran(1, 1, 8) < 7 && !acted) {
                    const bool skip = adjacent && get_ran(1, 0, 2) >= 2 && lvl <= 9;
                    if (!skip && edist <= 10) {
                        monster_cast(ci, t, true);
                        acted = true;
                        spend(4);
                    }
                }
                if (ab < 40 && tables_.ranged_range[ab] > 0 && get_ran(1, 1, 8) < tables_.ranged_chance[ab] && !acted &&
                    (!adjacent || (ab > 7 && ab != 0x14 && ab != 0x21)) && edist <= tables_.ranged_range[ab]) {
                    monster_ranged(active_creatures_[ci], t);
                    acted = true;
                    spend((ab == 0xb || ab == 7 || ab == 0x14) ? 2 : (ab == 0xa ? 1 : 3));
                }
            }
            if (active_creatures_[ci].active && t < 6 && party_pcs_[static_cast<size_t>(t)].main_status == 1 &&
                monster_next_to(active_creatures_[ci], ts.first, ts.second) && odd(active_creatures_[ci].attitude) && !acted) {
                monster_melee(active_creatures_[ci], t, ts.first, ts.second);
                acted = true;
                spend(4);
            }
            if (active_creatures_[ci].active && creature_live(t) && monster_next_to(active_creatures_[ci], ts.first, ts.second) &&
                active_creatures_[ci].attitude > 0 && !acted) {
                monster_melee_monster(ci, static_cast<size_t>(t - 100));
                acted = true;
                spend(4);
            }
            if (combat_mode_) {
                const auto& cm = active_creatures_[ci];
                if (!acted && cm.mobile == 1) {
                    const int t2 = t != kNone ? t : nearest_pc(cm.x, cm.y);
                    std::pair<int, int> spot;
                    if (monster_field_escape(ci, spot)) {
                        monster_toward(ci, spot.first, spot.second);
                    } else {
                        if (odd(active_creatures_[ci].attitude) && t2 < 6 && pc_targetable(t2)) {
                            const auto p = pc_spot(t2);
                            monster_toward(ci, p.first, p.second);
                        }
                        if (creature_live(t2)) {
                            const auto s = target_spot(t2);
                            monster_toward(ci, s.first, s.second);
                        }
                        if (active_creatures_[ci].attitude == 0) {
                            acted = monster_wander(ci);
                            ++stuck_moves_;
                        }
                    }
                    spend(1);
                }
                if (!acted && active_creatures_[ci].mobile != 1) {
                    spend(1);
                    ++stuck_moves_;
                }
            } else if (!acted) {
                spend(1);
                ++stuck_moves_;
            }
            // 1018:582d: in combat a PC it has stepped away from (not hidden,
            // status 8) gets a free attack (FUN_1018_0edd), once.
            if (combat_mode_ && odd(active_creatures_[ci].attitude)) {
                for (int i = 0; i < 6 && active_creatures_[ci].active; ++i) {
                    if (!beside[static_cast<size_t>(i)] || !pc_targetable(i)) continue;
                    if (monster_next_to(active_creatures_[ci], pc_spot(i).first, pc_spot(i).second)) continue;
                    if (party_pcs_[static_cast<size_t>(i)].status[8] != 0) continue;
                    beside[static_cast<size_t>(i)] = false;
                    pc_melee(i, ci);
                }
            }
            if (t != kNone && active_creatures_[ci].active) {
                const auto& cm = active_creatures_[ci];
                const auto s2 = target_spot(t);
                if (sight_obscurity_sum(cm.x, cm.y, s2.first, s2.second) < 5) monster_after_action(ci);
            }
            if (!active_creatures_[ci].active) ap[ci] = 0;
            if (stuck_moves_ > 1) ap[ci] = 0;
        }
    }
    tick_monster_statuses();
    in_monster_turn_ = false;
    check_party_wipe();
}

} // namespace e3
