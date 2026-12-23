// PC melee (FUN_1018_0edd, with FUN_1018_1915) and damage to a creature
// (FUN_10c0_4af4).
#include "engine.hpp"
#include "engine_internal.hpp"

#include <algorithm>
#include <cmath>

namespace e3 {

namespace {
int16_t toward_zero(int v) { return static_cast<int16_t>(v > 0 ? v - 1 : (v < 0 ? v + 1 : 0)); }
int item_word(const PcItem& it) { return static_cast<int16_t>(it.raw[2] | (it.raw[3] << 8)); }
// Record + 0x41 (FUN_1090_0000): magic 1 / 2, fire 4 / 8, cold 0x10 / 0x20,
// poison 0x40 / 0x80 for resistance 1 (half) / 2 (none).
uint8_t resist_bits(const GameTables& t, uint8_t sp) {
    if (sp >= 200) return 0;
    uint8_t imm = 0;
    auto add = [&](uint8_t v, uint8_t half, uint8_t none) { if (v == 1) imm |= half; if (v == 2) imm |= none; };
    add(t.monst_magic_res[sp], 0x01, 0x02);
    add(t.monst_fire_res[sp], 0x04, 0x08);
    add(t.monst_cold_res[sp], 0x10, 0x20);
    add(t.monst_poison_res[sp], 0x40, 0x80);
    return imm;
}
} // namespace

// FUN_1018_a7f9(square, amount, kind, say, mode): damage to whatever stands
// there. Off the 64x64 map nothing; antimagic stops fire, magic and cold
// (kinds 1, 3, 5); amount < 1: "  No damage.". Unless mode is 10 or more,
// creatures covering the square take it (FUN_10c0_4af4, credited to who, or
// nobody during the monsters' turn); in combat a living PC standing there
// (FUN_10b0_9676); outside combat the party, if there (FUN_10b0_958e). Mode
// 1 hits everyone there, otherwise only the first. Nothing hit with say and
// mode 0: "  Missed.".
void Engine::square_damage(int x, int y, int amount, int kind, bool say, int mode, int who) {
    if (x < 0 || x >= 64 || y < 0 || y >= 64) return;
    const bool creatures = mode <= 9;
    if (mode > 9) mode -= 10;
    if (has_field_kind(x, y, 6) && (kind == 1 || kind == 3 || kind == 5)) return;
    if (amount < 1) {
        log("  No damage.");
        return;
    }
    bool hit = false;
    for (size_t i = 0; i < active_creatures_.size() && creatures && !hit; ++i) {
        const auto& c = active_creatures_[i];
        if (!c.active || c.species == 0) continue;
        const int w = tables_.monster_width(c.species), h = tables_.monster_height(c.species);
        if (x < c.x || x >= c.x + w || y < c.y || y >= c.y + h) continue;
        monster_take_damage(i, in_monster_turn_ ? 7 : who, amount, 0, kind);
        hit = mode != 1;
    }
    if (combat_mode_) {
        for (int i = 0; i < 6 && !hit; ++i) {
            if (party_pcs_[static_cast<size_t>(i)].main_status != 1 || !combat_pcs_[static_cast<size_t>(i)].placed) continue;
            if (pc_spot(i) != std::make_pair(x, y)) continue;
            damage_pc(i, amount, kind);
            hit = mode != 1;
        }
    } else if (!hit && x == town_x_ && y == town_y_) {
        damage_party(amount, kind, "");
        hit = mode != 1;
    }
    if (say && mode == 0 && !hit) log("  Missed.");
}

// The death of creature m at the hands of who (0..5 a PC, 6 the party).
// "  %s dies." (FUN_10d0_4b13), then FUN_10c0_5051: unless it was summoned
// for under 100 turns, x = level x 2 experience goes to the killing PC
// (FUN_10b0_20b5), or x / 6 + 1 to each PC when the party (6) killed it, and
// for a PC or the party max(1, x / 6) more to each PC (FUN_10b0_1ff2); the
// rest of the bookkeeping is on_monster_killed.
void Engine::monster_dies(TownCreature& m, int who) {
    m.active = false;
    log("  " + monster_name(m.species) + " dies.");
    if (m.summoned == 0 || m.summoned >= 100) {
        const int x = (m.species < 200 ? tables_.monst_level[m.species] : 0) * 2;
        if (who >= 0 && who < 6) {
            award_pc_xp(who, x);
        } else if (who == 6) {
            party_award_xp(x / 6 + 1);
        }
        if (who >= 0 && who < 7) party_award_xp(std::max(x / 6, 1));
    }
    on_monster_killed(m);
    add_field(m.x, m.y, 3, 0, -1, 0);
    if (sfx_enabled_) assets_.play_sound(kSfxDeath);
}

// FUN_10c0_4af4(creature, who, amount, extra, type): kind = type % 100 (less
// 10 from 10). Resistance (record + 0x41) halves or stops magic (3), fire
// (1), cold (5) and poison (2). Ability 0x1a turns fire, magic and cold into
// health ("  Magic absorbed."). Fire and cold are halved when
// get_ran(1, 0, 20) <= level, magic when get_ran(1, 0, 24) <= level; ability
// 0x24 takes a tenth. get_ran(1, 0, armour x 5 / 4) (Data39 0x258) is rolled
// and, for kind 0, taken off. A hit (amount > 0) takes amount + extra
// health, rouses it, and a creature with ability 0xc still alive splits (a
// copy with its health on a free square near it, "  %s splits!"). Below 0
// health it dies; else morale - 1 for any hit, - 1 more over 5, over 10,
// - 2 more over 20. A PC hitting a creature of even attitude outside the
// monsters' turn: "Damaged an innocent.", it turns hostile with the town.
// Otherwise "  %s undamaged." in combat (sound 2 for weapon kinds).
bool Engine::monster_take_damage(size_t mi, int who, int dmg, int spec, int type) {
    if (mi >= active_creatures_.size() || !active_creatures_[mi].active) return false;
    int kind = type % 100;
    if (kind > 9) kind -= 10;
    const uint8_t sp = active_creatures_[mi].species;
    const uint8_t imm = resist_bits(tables_, sp);
    if (kind == 3) { if (imm & 0x01) dmg /= 2; if (imm & 0x02) dmg = 0; }
    if (kind == 1) { if (imm & 0x04) dmg /= 2; if (imm & 0x08) dmg = 0; }
    if (kind == 5) { if (imm & 0x10) dmg /= 2; if (imm & 0x20) dmg = 0; }
    if (kind == 2) { if (imm & 0x40) dmg /= 2; if (imm & 0x80) dmg = 0; }
    const uint8_t ab = sp < 200 ? tables_.monst_ability[sp] : 0;
    const int level = sp < 200 ? tables_.monst_level[sp] : 0;
    if ((kind == 1 || kind == 3 || kind == 5) && ab == 0x1a) {
        active_creatures_[mi].hp += dmg;
        log("  Magic absorbed.");
        return false;
    }
    if ((kind == 1 || kind == 5) && get_ran(1, 0, 20) <= level) dmg /= 2;
    if (kind == 3 && get_ran(1, 0, 24) <= level) dmg /= 2;
    if (ab == 0x24) dmg /= 10;
    const int armour = sp < 200 ? tables_.monst_armor[sp] : 0;
    const int soak = get_ran(1, 0, armour * 5 / 4);
    if (kind == 0) dmg -= soak;
    auto& m = active_creatures_[mi];
    const std::string name = monster_name(sp);
    if (dmg <= 0) {
        if (combat_mode_) log("  " + name + " undamaged.");
        if (sfx_enabled_ && (kind == 0 || kind == 6 || kind == 7)) assets_.play_sound(2);
        return false;
    }
    log("  " + name + " takes " + std::to_string(dmg) + (spec > 0 ? "+" + std::to_string(spec) : ""));
    m.hp -= dmg + spec;
    spawn_floating_text(m.x, m.y, "-" + std::to_string(dmg + spec), {255, 110, 60, 255});
    if (ab == 0xc && m.hp > 0) {
        const int dim = town_dim();
        for (int r = 1; r <= 2; ++r) {
            bool done = false;
            for (int dx = -r; dx <= r && !done; ++dx) {
                for (int dy = -r; dy <= r && !done; ++dy) {
                    const int nx = m.x + dx, ny = m.y + dy;
                    if (nx < 0 || ny < 0 || nx >= dim || ny >= dim || outside_monster_area(nx, ny)) continue;
                    if (tables_.is_impassable(current_tile(nx, ny)) || monster_at(nx, ny) != nullptr) continue;
                    if (combat_mode_ ? pc_at_combat(nx, ny) != -1 : (nx == town_x_ && ny == town_y_)) continue;
                    TownCreature child = active_creatures_[mi];
                    child.x = static_cast<uint8_t>(nx);
                    child.y = static_cast<uint8_t>(ny);
                    child.save_slot = -1;
                    child.start_idx = -1;
                    active_creatures_.push_back(child);
                    log("  " + name + " splits!");
                    done = true;
                }
            }
            if (done) break;
        }
    }
    auto& mm = active_creatures_[mi];
    mm.act = 2;
    if (mm.hp < 0) {
        monster_dies(mm, who);
    } else {
        if (dmg > 0) --mm.morale;
        if (dmg > 5) --mm.morale;
        if (dmg > 10) --mm.morale;
        if (dmg > 20) mm.morale -= 2;
    }
    if (mm.attitude % 2 != 1 && who >= 0 && who < 6 && !in_monster_turn_) {
        log("Damaged an innocent.");
        mm.attitude = 1;
        if (mode_ == GameMode::Town && !encounter_.active) trigger_town_hostility("Damaged an innocent.");
    }
    return true;
}

// FUN_1018_1915(ability, creature): extra weapon damage. 0x21 get_ran(1, 0, 5)
// + 8 unless undead (m_type 7); 0x22 / 0x32 get_ran(1, 0, 10) + 25 to undead;
// 0x23 get_ran(1, 0, 10) + 5 to demons (8); 0x33 get_ran(1, 0, 11) + 20 to
// m_type 9; 0x80 acid 3 (FUN_1090_377a); 0x83 50 to m_type 1; 0x86 30 to
// species 0xa6 / 0xa7.
int Engine::weapon_slay_bonus(int ability, TownCreature& m) {
    const uint8_t mt = monster_m_type(m.species);
    switch (ability) {
    case 0x21: return mt != 7 ? get_ran(1, 0, 5) + 8 : 0;
    case 0x22: case 0x32: return mt == 7 ? get_ran(1, 0, 10) + 25 : 0;
    case 0x23: return mt == 8 ? get_ran(1, 0, 10) + 5 : 0;
    case 0x33: return mt == 9 ? get_ran(1, 0, 11) + 20 : 0;
    case 0x80: monster_affect(m, 13, 3); return 0;
    case 0x83: return mt == 1 ? 50 : 0;
    case 0x86: return (m.species == 0xa6 || m.species == 0xa7) ? 30 : 0;
    default: return 0;
    }
}

// FUN_1018_0edd(pc, creature): a PC's melee attack. Nothing if the PC isn't
// alive or is asleep / paralysed (status 11, 12). The weapons are the first
// two equipped items of variety 1 or 2 in inventory order. With bless b
// (status 1) and the creature's bless mb, both kept to -8..8:
//   to-hit base = -5 b + 5 mb - 5 x Dex bonus + 5 x awkwardness
//   damage base = b - mb + Str bonus (FUN_10b0_87af)
// A sleeping or paralysed creature: -80 to hit, +10 damage. An equipped
// ability-0x65 item adds (its word + 1) x 5 to hit and its word to damage;
// 0x60 +1 / +2; 0x61 +5 / +3. A hidden PC (status 8) becomes visible. Webs
// of the PC whose turn it is add (webs / 3) x 5.
//   No weapon: "%s punches.", get_ran(1, 0, 100) + base - 20 against
//     chance[skill 1]; get_ran(1, 1, 4) + base (type 400).
//   Weapon 1: "%s swings.", skill = item type (byte 8) + 2 (0 counts as 1);
//     get_ran(1, 0, 100) + base - 5 - 5 x item bonus (byte 5), + 25 with a
//     second weapon unless ambidextrous (trait 3), - 10 for a
//     Slithzerikai (race 2) with a pole weapon (type 3); damage
//     get_ran(1, 1, item word) + base + bonus + 2. A hit adds
//     FUN_1018_1915's bonus, and when the PC's level >= the creature's - 1
//     and skill 16 >= its level / 2 (not ability 0xc), "  You assassinate."
//     adds the damage again if chance[max(0, skill 16 - level)] >
//     get_ran(1, 0, 100); edged (skill 3) type 100 (200 from item word 8),
//     bashing 400, pole 300. A poisoned blade (status 0, slot at PC + 0x6fc)
//     poisons by status 0 (+ 2 with an ability-0x31 item) and status 0 drops;
//     ability 0x20: 1 in 2 "  Blade drips venom.", poison 2. A miss:
//     "  %s misses." (sound 0x13 for pole, else 2).
//   Weapon 2, if the creature still stands: the same with no - 5, + 25
//     unless ambidextrous, damage + bonus - 1, no assassination or poisoned
//     blade; edged uses weapon 1's word for its type.
// Status 0 then drops by 1. Afterwards a creature with Martyr's Shield
// (status 10) that lost health "  Shares damage!": that much to the PC
// (kind 3). The caller takes 4 action points (FUN_10b0_a346).
void Engine::pc_melee(int pc, size_t mi) {
    if (pc < 0 || pc >= 6 || mi >= active_creatures_.size()) return;
    auto& p = party_pcs_[static_cast<size_t>(pc)];
    if (p.main_status != 1 || p.status[11] > 0 || p.status[12] > 0) return;
    if (!active_creatures_[mi].active) return;
    const PcItem* w1 = nullptr;
    const PcItem* w2 = nullptr;
    {
        std::vector<const PcItem*> by_slot(24, nullptr);
        for (const auto& it : p.items)
            if (it.slot_index >= 0 && it.slot_index < 24) by_slot[static_cast<size_t>(it.slot_index)] = &it;
        for (const auto* it : by_slot) {
            if (it == nullptr || !it->equipped || (it->variety != 1 && it->variety != 2)) continue;
            if (w1 == nullptr) w1 = it;
            else if (w2 == nullptr) w2 = it;
        }
    }
    auto clamp8 = [](int v) { return std::clamp(v, -8, 8); };
    auto chance = [this](int skill) { return static_cast<int>(tables_.skill_chance[static_cast<size_t>(std::clamp(skill, 0, 20))]); };
    auto ability_item = [&](int ab) -> const PcItem* {
        for (const auto& it : p.items) if (it.variety != 0 && it.equipped && it.ability == ab) return &it;
        return nullptr;
    };
    const TownCreature& m0 = active_creatures_[mi];
    int base_r = -5 * clamp8(p.status[1]) + 5 * clamp8(m0.status[1]) - 5 * pc_stat_bonus(pc, 1) + 5 * pc_awkwardness(pc);
    int base_d = clamp8(p.status[1]) - clamp8(m0.status[1]) + pc_stat_bonus(pc, 0);
    if (m0.status[11] > 0 || m0.status[12] > 0) {
        base_r -= 80;
        base_d += 10;
    }
    if (const auto* it = ability_item(0x65)) {
        base_r += (item_word(*it) + 1) * 5;
        base_d += item_word(*it);
    }
    if (ability_item(0x60)) { base_d += 2; base_r += 1; }
    if (ability_item(0x61)) { base_r += 5; base_d += 3; }
    if (p.status[8] > 0) {
        log("You become visible!");
        p.status[8] = 0;
    }
    const int hp_before = m0.hp;
    const int turn_pc = (combat_mode_ && selected_pc_ >= 0 && selected_pc_ < 6) ? selected_pc_ : pc;
    const int webs = (party_pcs_[static_cast<size_t>(turn_pc)].status[6] / 3) * 5;
    const uint8_t mlevel = m0.species < 200 ? tables_.monst_level[m0.species] : 0;
    const uint8_t mab = m0.species < 200 ? tables_.monst_ability[m0.species] : 0;
    auto miss_sound = [&](int skill) { if (sfx_enabled_) assets_.play_sound(skill == 5 ? 0x13 : 2); };
    auto weapon_type = [](int skill, const PcItem& word_from) {
        if (skill == 3) return item_word(word_from) < 8 ? 100 : 200;
        if (skill == 4) return 400;
        if (skill == 5) return 300;
        return -1;
    };

    if (w1 == nullptr) {
        log(p.name + " punches.");
        const int r = get_ran(1, 0, 100) + base_r - 20 + webs;
        const int d = get_ran(1, 1, 4) + base_d;
        if (chance(p.skills[1]) >= r) {
            if (sfx_enabled_) assets_.play_sound(kSfxSword);
            monster_take_damage(mi, pc, d, 0, 400);
        } else {
            log(p.name + " misses.");
            if (sfx_enabled_) assets_.play_sound(2);
        }
    } else {
        int skill = static_cast<int8_t>(w1->raw[8]) + 2;
        if (skill == 2) skill = 3;
        log(p.name + " swings.");
        const int bonus = static_cast<int8_t>(w1->raw[5]);
        int r = get_ran(1, 0, 100) + base_r - 5 - 5 * bonus + webs;
        if (w2 != nullptr && p.traits[3] == 0) r += 25;
        if (p.race == 2 && w1->raw[8] == 3) r -= 10;
        const int d = get_ran(1, 1, item_word(*w1)) + base_d + bonus + 2;
        if (chance(p.skills[static_cast<size_t>(std::clamp(skill, 0, 18))]) >= r) {
            int spec = weapon_slay_bonus(w1->raw[10], active_creatures_[mi]);
            const int roll2 = get_ran(1, 0, 100);
            if (p.level >= mlevel - 1 && p.skills[16] >= mlevel / 2 && mab != 0xc &&
                chance(std::max(0, p.skills[16] - mlevel)) > roll2) {
                log("  You assassinate.");
                spec += d;
            }
            if (sfx_enabled_) assets_.play_sound(kSfxSword);
            const int type = weapon_type(skill, *w1);
            if (type > 0) monster_take_damage(mi, pc, d, spec, type);
            if (p.status[0] > 0 && p.weap_poisoned == w1->slot_index) {
                int amt = p.status[0];
                if (ability_item(0x31)) amt += 2;
                monster_affect(active_creatures_[mi], 2, amt);
                p.status[0] = toward_zero(p.status[0]);
            }
            if (w1->raw[10] == 0x20 && get_ran(1, 0, 1) == 1) {
                log("  Blade drips venom.");
                monster_affect(active_creatures_[mi], 2, 2);
            }
        } else {
            log("  " + p.name + " misses.");
            miss_sound(skill);
        }
    }

    if (w2 != nullptr && active_creatures_[mi].active) {
        int skill = static_cast<int8_t>(w2->raw[8]) + 2;
        if (skill == 2) skill = 3;
        log(p.name + " swings.");
        const int bonus = static_cast<int8_t>(w2->raw[5]);
        int r = get_ran(1, 0, 100) + base_r - 5 * bonus + (p.traits[3] == 0 ? 25 : 0) + webs;
        const int d = get_ran(1, 1, item_word(*w2)) + base_d + bonus - 1;
        if (chance(p.skills[static_cast<size_t>(std::clamp(skill, 0, 18))]) >= r) {
            const int spec = weapon_slay_bonus(w2->raw[10], active_creatures_[mi]);
            if (sfx_enabled_) assets_.play_sound(kSfxSword);
            const int type = weapon_type(skill, *w1);
            if (type > 0) monster_take_damage(mi, pc, d, spec, type);
            if (w2->raw[10] == 0x20 && get_ran(1, 0, 1) == 1) {
                log("  Blade drips venom.");
                monster_affect(active_creatures_[mi], 2, 2);
            }
        } else {
            log(p.name + " misses.");
            miss_sound(skill);
        }
    }
    p.status[0] = toward_zero(p.status[0]);
    const auto& m = active_creatures_[mi];
    const int lost = hp_before - m.hp;
    if (m.status[10] > 0 && lost > 0) {
        log("  Shares damage!");
        damage_pc(pc, lost, 3);
    }
}

} // namespace e3

namespace e3 {

// FUN_1018_3566 then FUN_1018_38ba(target): a PC fires at a square. The
// missile (last equipped of each in inventory order): a thrown weapon
// (variety 6) is thrown (DS 0x3d50 = 13); else a bow (4) with arrows (5) or a
// crossbow (0x17) with bolts (0x18) fires (12). Arrows with a crossbow or
// bolts with a bow: "Fire: Wrong ammunition."; a bow without arrows: "Fire:
// Equip some arrows."; nothing: "Fire: Equip a missile." Then:
//   skill: Archery (skill 7) when firing; thrown missiles read skill 8, as
//   the EXE does; range 12 firing, 8 thrown;
//   to-hit bonus = the bow's bonus (byte 5, firing only) + Dex bonus
//   - obscurity to the square + bless (-8..8), + (word + 1) with an
//   ability-0x46 item, + 2 for a Nephilim (race 1);
//   damage = get_ran(1, 1, missile word) + bless + missile bonus, + (word + 1)
//   with an ability-0x46 item;
//   one missile is used (an ability-0x41 missile stays at 1), another with an
//   ability-0x5d item; at none the item is gone;
//   an exploding missile (ability 0x5c): "  The arrow explodes!", the 5x5 at
//   Data32 0x7da with code 0x36 (4d6 fire), 3 / 2 action points;
//   farther than the range: "  Out of range."; obscurity 5 or more: "  Can't
//   see target." (the missile is still used);
//   else 3 / 2 action points, the PC becomes visible and is remembered as the
//   last to shoot (DS 0x6ea6); "%s fires.", roll get_ran(1, 0, 100) - 5 x
//   bonus - 10 + (webs / 3) x 5 against chance[skill]: "  Missed." or a hit
//   on the creature there with the slayer bonus (FUN_1018_1915) as type 1300
//   (no creature: FUN_1018_a7f9 on the square), and a poisoned missile (status 0, slot at PC + 0x6fc) poisons by status 0
//   (+ 1 with an ability-0x31 item).
// Status 0 drops by 1 at the end. Returns the action points used.
int Engine::pc_fire(int pc, int tx, int ty) {
    if (pc < 0 || pc >= 6) return 0;
    auto& p = party_pcs_[static_cast<size_t>(pc)];
    if (p.main_status != 1) return 0;
    int thrown = -1, bow = -1, arrows = -1, xbow = -1, bolts = -1;
    for (size_t i = 0; i < p.items.size(); ++i) {
        const auto& it = p.items[i];
        if (!it.equipped) continue;
        if (it.variety == 6) thrown = static_cast<int>(i);
        if (it.variety == 4) bow = static_cast<int>(i);
        if (it.variety == 5) arrows = static_cast<int>(i);
        if (it.variety == 0x17) xbow = static_cast<int>(i);
        if (it.variety == 0x18) bolts = static_cast<int>(i);
    }
    int ammo = -1, launcher = -1;
    bool firing = false;
    if (thrown >= 0) {
        ammo = thrown;
    } else if ((bolts >= 0 && bow >= 0) || (arrows >= 0 && xbow >= 0)) {
        log("Fire: Wrong ammunition.");
        return 0;
    } else if (arrows < 0 && bow >= 0) {
        log("Fire: Equip some arrows.");
        return 0;
    } else if (arrows >= 0 && bow >= 0) {
        launcher = bow; ammo = arrows; firing = true;
    } else if (bolts >= 0 && xbow >= 0) {
        launcher = xbow; ammo = bolts; firing = true;
    } else {
        log("Fire: Equip a missile.");
        return 0;
    }
    auto ability_item = [&](int ab) -> const PcItem* {
        for (const auto& it : p.items) if (it.variety != 0 && it.equipped && it.ability == ab) return &it;
        return nullptr;
    };
    auto clamp8 = [](int v) { return std::clamp(v, -8, 8); };
    const int skill = firing ? p.skills[7] : p.skills[8];
    const int range = firing ? 12 : 8;
    const auto [px, py] = combat_mode_ ? pc_spot(pc) : std::make_pair(town_x_, town_y_);
    const PcItem missile = p.items[static_cast<size_t>(ammo)];
    const int word = item_word(missile);
    int dmg_add = clamp8(p.status[1]) + static_cast<int8_t>(missile.raw[5]);
    int bonus = (firing ? static_cast<int8_t>(p.items[static_cast<size_t>(launcher)].raw[5]) : 0) +
                pc_stat_bonus(pc, 1) - sight_obscurity_sum(px, py, tx, ty) + clamp8(p.status[1]);
    if (const auto* it = ability_item(0x46)) {
        bonus += item_word(*it) + 1;
        dmg_add += item_word(*it) + 1;
    }
    if (p.race == 1) bonus += 2;
    {
        auto& m = p.items[static_cast<size_t>(ammo)];
        if (missile.ability != 0x41) --m.charges;
        else m.charges = 1;
        if (ability_item(0x5d) && missile.ability != 0x41) --m.charges;
        m.raw[7] = m.charges;
        if (static_cast<int8_t>(m.charges) <= 0) p.items.erase(p.items.begin() + ammo);
    }
    const int ap = firing ? 3 : 2;
    auto finish = [&](int used) {
        p.status[0] = static_cast<int16_t>(p.status[0] > 0 ? p.status[0] - 1 : (p.status[0] < 0 ? p.status[0] + 1 : 0));
        return used;
    };
    if (missile.ability == 0x5c) {
        log("  The arrow explodes!");
        spawn_projectile(px, py, tx, ty, 2, 13, 200);
        pattern_effect(tables_.gorgon_pattern, {tx, ty}, 0x36);
        return ap; // FUN_1018_38ba returns here without the status 0 step
    }
    if (std::max(0, static_cast<int>(std::sqrt(static_cast<double>((px - tx) * (px - tx) + (py - ty) * (py - ty))))) > range) {
        log("  Out of range.");
        return finish(0);
    }
    if (sight_obscurity_sum(px, py, tx, ty) >= 5) {
        log("  Can't see target.");
        return finish(0);
    }
    if (p.status[8] > 0) {
        log("You become visible!");
        p.status[8] = 0;
    }
    last_shooter_ = pc;
    const int webs = (party_pcs_[static_cast<size_t>(pc)].status[6] / 3) * 5;
    const int roll = get_ran(1, 0, 100) - 5 * bonus - 10 + webs;
    const int dmg = get_ran(1, 1, word) + dmg_add;
    log(p.name + " fires.");
    if (sfx_enabled_) assets_.play_sound(kSfxBow);
    spawn_projectile(px, py, tx, ty, firing ? 3 : 1, -1, 200);
    if (tables_.skill_chance[static_cast<size_t>(std::clamp(skill, 0, 20))] < roll) {
        log("  Missed.");
        return finish(ap);
    }
    TownCreature* m = monster_at_mut(tx, ty);
    const int mi = m ? creature_index(m) : -1;
    if (mi < 0) {
        square_damage(tx, ty, dmg, 0, true, 0, pc); // FUN_1018_a7f9(target, damage, 0, 1, 0)
        return finish(ap);
    }
    const int spec = weapon_slay_bonus(missile.raw[10], active_creatures_[static_cast<size_t>(mi)]);
    monster_take_damage(static_cast<size_t>(mi), pc, dmg, spec, 1300);
    if (p.status[0] > 0 && p.weap_poisoned == missile.slot_index && active_creatures_[static_cast<size_t>(mi)].active) {
        int amt = p.status[0];
        if (ability_item(0x31)) ++amt;
        monster_affect(active_creatures_[static_cast<size_t>(mi)], 2, amt);
    }
    if (encounter_.active && !has_live_hostiles()) end_outdoor_encounter(true);
    return finish(ap);
}

} // namespace e3
