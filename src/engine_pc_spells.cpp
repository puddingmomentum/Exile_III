// PC spells (FUN_10b0_3a72 mage). Phase 1: the costs of every mage spell and
// the spells that act at once; the targeted and combat spells are still the
// engine's own (Engine::cast_spell / execute_targeted_spell).
#include "engine.hpp"
#include "engine_internal.hpp"

#include <algorithm>
#include <cmath>

namespace e3 {

// FUN_10b0_3a72(caster, spell), the cases that act at once. Every cast plays
// sound 0x19; most take the spell's points (Data48 0x256e) first. The
// Intelligence bonus (FUN_10b0_87af(caster, 2)) is "int" below.
//   0 / 23 Light / Long Light: light + 50 / 200 (FUN_10b0_1eaa).
//   6 Identify: "All of your items are identified." (item byte 15 = 1).
//   9: every town square within 2 of the party is marked seen
//     (FUN_1038_005e).
//   16 Summon Beast: one of Data48 0x3072 (5), get_ran(3, 1, 4) + int turns.
//   26 / 43 / 58 Weak / - / Major Summoning: clamp(int / 3 + level / 5 /7 /10
//     + get_ran(1, 0, 2 / 1 / 1), 1, 7 / 6 / 5) creatures of one kind from
//     Data48 0x3077 (20) / 0x308b (16) / 0x309b (16), get_ran(4 / 5 / 7, 1, 4)
//     + int turns; "  Summon failed." for each that finds no room.
//   50 Daemon: species 0x55 for get_ran(5, 1, 4) + 2 x int turns; when it
//     fails ("  Summon failed.") the points aren't taken.
//   33 Magic Map: needs an item with ability 0x11 ("  You need a
//     sapphire."); in towns 0x1d, 0x23, 0x24, 0x26, 0x36, 0x40, 0x48, 0x49,
//     0x4a "  The spell fails."; else one charge of it goes, "  As the
//     sapphire dissolves, you have a vision." and the whole town is seen.
//   38 Stealth: hiding (party + 0xc6e) + max(6, level x 2).
//   53 Flight: not while flying ("  Not while already flying."), in a boat
//     or on a horse ("  Leave boat first." / "Leave horse first."); else
//     "  You start flying!", flying (party + 0xc6f) = 3.
//   29 Resist Magic / 57 Protection, on a PC (DS 0x3de4; the engine uses the
//     caster): magic resistance (status 5) + int + get_ran(2, 1, 2) + 2,
//     "  %s protected."; Protection instead gives that much invulnerability
//     (status 4) and every living PC magic resistance + int + its level / 3
//     + 4, "  Party protected.".
// Returns false for a spell this phase doesn't cover.
bool Engine::exe_mage_spell(int caster, int spell) {
    if (caster < 0 || caster >= 6 || spell < 0 || spell >= 62) return false;
    switch (spell) {
    case 0: case 6: case 9: case 16: case 23: case 26: case 29: case 33: case 38:
    case 43: case 50: case 53: case 57: case 58: break;
    default: return false;
    }
    auto& pc = party_pcs_[static_cast<size_t>(caster)];
    const int cost = tables_.pc_mage_cost[static_cast<size_t>(spell)];
    auto pay = [&]() { pc.cur_sp = static_cast<int16_t>(std::max(0, pc.cur_sp - std::max(0, cost))); };
    if (sfx_enabled_) assets_.play_sound(0x19);
    const int intel = pc_stat_bonus(caster, 2);
    const int px = active_x(), py = active_y();
    log(pc.name + " casts " + spells_.mage_spells[static_cast<size_t>(spell)].name + ".");
    switch (spell) {
    case 0: case 23:
        pay();
        light_level_ += spell == 0 ? 50 : 200;
        break;
    case 6:
        pay();
        log("All of your items are identified.");
        for (auto& p : party_pcs_)
            for (auto& it : p.items) { it.identified = true; it.raw[15] = 1; }
        break;
    case 9:
        pay();
        if (mode_ == GameMode::Town) {
            const int dim = town_dim();
            if (static_cast<int>(town_explored_.size()) == dim * dim) {
                for (int x = 0; x < dim && x < 64; ++x)
                    for (int y = 0; y < dim && y < 64; ++y)
                        if (static_cast<int>(std::sqrt(static_cast<double>((x - town_x_) * (x - town_x_) + (y - town_y_) * (y - town_y_)))) <= 2)
                            town_explored_[static_cast<size_t>(y * dim + x)] = 1;
            }
        }
        break;
    case 16: {
        const int k = get_ran(1, 0, 4);
        pay();
        const int turns = get_ran(3, 1, 4) + intel;
        if (!summon_creature(tables_.pc_summon_beast[static_cast<size_t>(k)], px, py, 2, turns)) log("  Summon failed.");
        break;
    }
    case 26: case 43: case 58: {
        const int div = spell == 26 ? 5 : (spell == 43 ? 7 : 10);
        const int hi = spell == 26 ? 7 : (spell == 43 ? 6 : 5);
        const int n = std::clamp(intel / 3 + pc.level / div + get_ran(1, 0, spell == 26 ? 2 : 1), 1, hi);
        const int k = get_ran(1, 0, spell == 26 ? 19 : 15);
        pay();
        const int turns = get_ran(spell == 26 ? 4 : (spell == 43 ? 5 : 7), 1, 4) + intel;
        const uint8_t sp = spell == 26 ? tables_.pc_summon_weak[static_cast<size_t>(k)]
                         : spell == 43 ? tables_.pc_summon_normal[static_cast<size_t>(k)]
                                       : tables_.pc_summon_major[static_cast<size_t>(k)];
        for (int i = 0; i < n; ++i)
            if (!summon_creature(sp, px, py, 2, turns)) log("  Summon failed.");
        break;
    }
    case 50: {
        const int turns = get_ran(5, 1, 4) + 2 * intel;
        if (!summon_creature(0x55, px, py, 2, turns)) log("  Summon failed.");
        else pay();
        break;
    }
    case 33: {
        const PcItem* gem = nullptr;
        size_t gem_i = 0;
        for (size_t i = 0; i < pc.items.size(); ++i) {
            if (pc.items[i].variety != 0 && pc.items[i].ability == 0x11) { gem = &pc.items[i]; gem_i = i; break; }
        }
        if (gem == nullptr) { log("  You need a sapphire."); break; }
        static constexpr int kNoMap[9] = {0x36, 0x1d, 0x4a, 0x48, 0x49, 0x23, 0x24, 0x26, 0x40};
        if (mode_ == GameMode::Town && std::find(std::begin(kNoMap), std::end(kNoMap), town_id_) != std::end(kNoMap)) {
            log("  The spell fails.");
            break;
        }
        auto& g = pc.items[gem_i];
        if (g.charges > 1) { --g.charges; g.raw[7] = g.charges; }
        else pc.items.erase(pc.items.begin() + static_cast<long>(gem_i));
        pay();
        log("  As the sapphire dissolves, you have a vision.");
        reveal_current_map();
        break;
    }
    case 38:
        pay();
        stealth_turns_ = std::min(255, stealth_turns_ + std::max(6, pc.level * 2));
        break;
    case 53:
        if (flying_turns_ > 0) { log("  Not while already flying."); break; }
        if (in_boat_ > 0) { log("  Leave boat first."); break; }
        if (in_horse_ > 0) { log("  Leave horse first."); break; }
        pay();
        log("  You start flying!");
        flying_turns_ = 3;
        break;
    case 29: case 57: {
        const int target = one_pc_target(caster);
        pay();
        auto& t = party_pcs_[static_cast<size_t>(target)];
        const int amt = intel + get_ran(2, 1, 2) + 2;
        if (spell == 57) {
            t.status[4] = static_cast<int16_t>(t.status[4] + amt);
            for (auto& p : party_pcs_) {
                if (p.main_status != 1) continue;
                p.status[5] = static_cast<int16_t>(p.status[5] + intel + p.level / 3 + 4);
            }
            log("  Party protected.");
        } else {
            t.status[5] = static_cast<int16_t>(t.status[5] + amt);
            log("  " + t.name + " protected.");
        }
        break;
    }
    default: break;
    }
    return true;
}

// Data31 0xf8 (mage) / 0x174 (priest): whether the spell goes to one PC (1
// a living one, 2 one that may be fallen), asked for in FUN_10b0_827a's
// spell dialog (DS 0x3de4).
int Engine::exe_spell_target_type(int spell) const {
    const int n = spell % 100;
    if (n < 0 || n >= 62) return 0;
    return tables_.pc_spell_target[static_cast<size_t>(spell >= 100 ? 62 + n : n)];
}

// The PC a priest spell goes to when none was picked (tests call the spell
// routines directly): the engine picks the living PC who needs it most: the most hurt
// for heals, the one with the most of the status for cures, a fallen one
// (main status 2..4) for raising, any other PC for Symbiosis.
int Engine::priest_target(int caster, int spell) const {
    int best = -1, best_v = -1;
    for (int i = 0; i < 6; ++i) {
        const auto& p = party_pcs_[static_cast<size_t>(i)];
        int v = -1;
        switch (spell) {
        case 40: v = p.main_status == 2 ? 1 : -1; break;               // Raise Dead
        case 49: v = p.main_status == 4 ? 1 : -1; break;               // Destone
        case 56: v = (p.main_status >= 2 && p.main_status <= 4) ? 1 : -1; break; // Resurrect
        default:
            if (p.main_status != 1) break;
            if (spell == 6 && i == caster) break;
            if (spell == 2 || spell == 11) v = p.status[2];
            else if (spell == 19) v = p.status[11];
            else if (spell == 24) v = p.status[12];
            else if (spell == 27) v = p.status[7];
            else if (spell == 28) v = p.status[9];
            else if (spell == 36) v = p.status[6] + p.status[7];
            else if (spell == 5 || spell == 35 || spell == 33) v = i == caster ? 1 : 0;
            else v = p.max_health - p.cur_health;
            break;
        }
        if (v > best_v) { best_v = v; best = i; }
    }
    return best;
}

// FUN_10b0_4937(caster, spell), the cases that act at once. Every cast plays
// sound 0x18; the spell's points (Data48 0x25ea) are taken as noted; "int" is
// the Intelligence bonus.
//   4 Location: "  Spell fails, somehow." in town 200; else the party's
//     position ("  You're at: x %d  y %d.", outdoors in world squares).
//   7 / 25 Minor Manna / Manna: max(0, int x 2 + level / 3 + get_ran(4, 1,
//     2)) food (a third for Minor Manna), "  You gain %d food.".
//   13 Light: light + 210.
//   15 / 50 Summon Spirit / Guardian: species 0x7d / 0x7a for get_ran(2 / 6,
//     1, 4) + int turns; no points if it fails.
//   34 Sticks to Snakes: int / 3 + level / 6 + get_ran(1, 0, 1) snakes
//     (species 100 1 in 8, else 99), each get_ran(2, 1, 5) + int turns.
//   43 Summon Host: species 0x7e, then 4 of 0x7d, each get_ran(2, 1, 4) +
//     int turns.
//   23 Detect Life: "  Monsters now on map.", detect (party + 0xc70) +
//     get_ran(1, 0, 6) + 6.
//   37 Firewalk: "  You are now firewalking.", firewalk (+ 0xc71) + level /
//     12 + 2.
//   44 Shatter: "  You send out a burst of energy."; each square round the
//     party that is one of Data48 0x30b0's walls crumbles ("  Barrier
//     crumbles.", FUN_10b0_6d91).
//   60 Word of Recall: outdoors only, not in a boat or on a horse; "  You are
//     moved...", outdoor square (7, 8) / (84, 84) and town 21.
//   On one PC: 1 / 20 / 39 heal get_ran(spell / 6 x 2 + 2, 1, 4) ("  %s
//     healed %d."); 2 / 11 cure poison by get_ran(1, 0, 2) + 1 / 3 + int / 2
//     ("  %s cured."); 19 wakes, 24 unparalyses; 27 / 28 take get_ran(1, 0,
//     2) + int / 2 + 2 / 1 off disease / dumbfounding; 36 clears webs and
//     disease; 5 Sanctuary gives hiding (status 8) max(0, level / 4 + int);
//     35 Martyr's Shield max(1, get_ran((level + 5) / 5, 1, 3) + int); 6
//     Symbiosis moves health from the caster ("  Can't cast on self."): each
//     point given costs one when get_ran(1, 0, 100) + level / 2 + int x 3 <
//     100, another under 50; 47 Revive heals 250 and clears poison; 49
//     Destone turns stone back; 33 Remove Curse takes each curse (item
//     ability 0xe or 0x5f) off when get_ran(1, 0, 200) - int x 10 < 60; 40
//     Raise Dead / 56 Resurrect need a resurrection balm (ability 0xd, used
//     up): Raise Dead turns a dead PC to dust 1 in level / 2 (get_ran(1, 1,
//     level / 2) == 1), else raises it at 1 health with 1 off each of Str,
//     Dex and Int over 1; Resurrect raises any fallen PC at 1 health, each
//     stat over 1 losing 1 on get_ran(1, 0, 1) == 0.
//   Party: 21 / 46 / 54 heal get_ran(spell / 7 + int, 1, 4) each ("  Party
//     healed %d."; Revive All twice that, "  Party revived.", and poison - int
//     - 3); 30 "  Party cured.", poison - int - 3; 42 hiding + max(0, level /
//     6 + int) ("  Party hidden."); 61 webs and disease cleared ("  Party
//     cleansed."); 48 sleep - int x 2 - 6 and slowing cleared.
// Returns false for a spell this phase doesn't cover.
bool Engine::exe_priest_spell(int caster, int spell) {
    if (caster < 0 || caster >= 6 || spell < 0 || spell >= 62) return false;
    switch (spell) {
    case 1: case 2: case 4: case 5: case 6: case 7: case 11: case 13: case 15: case 19:
    case 20: case 21: case 23: case 24: case 25: case 27: case 28: case 30: case 33: case 34:
    case 35: case 36: case 37: case 39: case 40: case 42: case 43: case 44: case 46: case 47:
    case 48: case 49: case 50: case 54: case 56: case 60: case 61: break;
    default: return false;
    }
    auto& pc = party_pcs_[static_cast<size_t>(caster)];
    const int cost = tables_.pc_priest_cost[static_cast<size_t>(spell)];
    auto pay = [&]() { pc.cur_sp = static_cast<int16_t>(std::max(0, pc.cur_sp - std::max(0, cost))); };
    if (sfx_enabled_) assets_.play_sound(0x18);
    const int intel = pc_stat_bonus(caster, 2);
    const int px = active_x(), py = active_y();
    log(pc.name + " casts " + spells_.priest_spells[static_cast<size_t>(spell)].name + ".");
    auto step0 = [](int v) { return static_cast<int16_t>(v > 0 ? v - 1 : (v < 0 ? v + 1 : 0)); };
    auto summon = [&](uint8_t sp, int turns) { return summon_creature(sp, px, py, 2, turns); };
    switch (spell) {
    case 4:
        pay();
        if (mode_ == GameMode::Town && town_id_ == 200) { log("  Spell fails, somehow."); break; }
        if (mode_ == GameMode::Town) log("  You're at: x " + std::to_string(town_x_) + "  y " + std::to_string(town_y_) + ".");
        else log("  You're outside at: x " + std::to_string(out_x_) + "  y " + std::to_string(out_y_) + ".");
        break;
    case 7: case 25: {
        pay();
        int food = std::max(0, intel * 2 + pc.level / 3 + get_ran(4, 1, 2));
        if (spell == 7) food /= 3;
        log("  You gain " + std::to_string(food) + " food.");
        party_food_ += static_cast<uint32_t>(food);
        break;
    }
    case 13: pay(); light_level_ += 210; break;
    case 15: case 50: {
        const int turns = get_ran(spell == 15 ? 2 : 6, 1, 4) + intel;
        if (!summon(spell == 15 ? 0x7d : 0x7a, turns)) log("  Summon failed.");
        else pay();
        break;
    }
    case 34: {
        pay();
        const int n = intel / 3 + pc.level / 6 + get_ran(1, 0, 1);
        for (int i = 0; i < n; ++i) {
            const int k = get_ran(1, 0, 7);
            const int turns = get_ran(2, 1, 5) + intel;
            if (!summon(k == 1 ? 100 : 99, turns)) log("  Summon failed.");
        }
        break;
    }
    case 43:
        pay();
        if (!summon(0x7e, get_ran(2, 1, 4) + intel)) log("  Summon failed.");
        for (int i = 0; i < 4; ++i)
            if (!summon(0x7d, get_ran(2, 1, 4) + intel)) log("  Summon failed.");
        break;
    case 23:
        log("  Monsters now on map.");
        detect_life_turns_ = std::min(255, detect_life_turns_ + get_ran(1, 0, 6) + 6);
        pay();
        break;
    case 37:
        log("  You are now firewalking.");
        firewalk_turns_ = std::min(255, firewalk_turns_ + pc.level / 12 + 2);
        pay();
        break;
    case 44: {
        log("  You send out a burst of energy.");
        pay();
        if (mode_ == GameMode::Town) {
            for (int x = town_x_ - 1; x < town_x_ + 2; ++x) {
                for (int y = town_y_ - 1; y < town_y_ + 2; ++y) crumble_wall(x, y);
            }
        }
        break;
    }
    case 60:
        if (mode_ != GameMode::Outdoors) { log("  Can only cast outdoors."); break; }
        if (in_boat_ > 0) { log("  Not while in boat."); break; }
        if (in_horse_ > 0) { log("  Not while on horseback."); break; }
        pay();
        log("  You are moved... ");
        set_outdoor_pos(7, 8, 0x54, 0x54);
        enter_town(21, 0, -1, -1);
        town_y_ = 7;
        break;
    case 21: case 46: case 54: {
        pay();
        const int amt = get_ran(spell / 7 + intel, 1, 4);
        if (spell < 54) {
            log("  Party healed " + std::to_string(amt) + ".");
            party_heal(amt);
        } else {
            log("  Party revived.");
            party_heal(amt * 2);
            for (int i = 0; i < 6; ++i) {
                auto& p = party_pcs_[static_cast<size_t>(i)];
                if (p.main_status == 1) p.status[2] = static_cast<int16_t>(std::max(0, p.status[2] - (intel + 3)));
            }
        }
        if (sfx_enabled_) assets_.play_sound(0x34);
        break;
    }
    case 30:
        pay();
        log("  Party cured.");
        for (auto& p : party_pcs_)
            if (p.main_status == 1) p.status[2] = static_cast<int16_t>(std::max(0, p.status[2] - (intel + 3)));
        break;
    case 42: case 48: case 61:
        pay();
        log(spell == 42 ? "  Party hidden." : (spell == 61 ? "  Party cleansed." : "  Party is now really, REALLY awake."));
        for (auto& p : party_pcs_) {
            if (p.main_status != 1) continue;
            if (spell == 42) p.status[8] = static_cast<int16_t>(p.status[8] + std::max(0, get_ran(0, 1, 3) + pc.level / 6 + intel));
            if (spell == 61) { p.status[6] = 0; p.status[7] = 0; }
            if (spell == 48) {
                p.status[11] = static_cast<int16_t>(p.status[11] - (intel * 2 + 6));
                p.status[3] = static_cast<int16_t>(std::max<int>(0, p.status[3]));
            }
        }
        break;
    default: {
        // One PC (DS 0x3de4).
        const int t = one_pc_target(priest_target(caster, spell));
        if (t < 0) { log("  No one to cast it on."); break; }
        auto& tp = party_pcs_[static_cast<size_t>(t)];
        if (spell == 6 && t == caster) { log("  Can't cast on self."); break; }
        pay();
        switch (spell) {
        case 1: case 20: case 39: {
            const int amt = get_ran(spell / 6 * 2 + 2, 1, 4);
            log("  " + tp.name + " healed " + std::to_string(amt) + ".");
            heal_pc(t, amt);
            if (sfx_enabled_) assets_.play_sound(0x34);
            break;
        }
        case 2: case 11: {
            log("  " + tp.name + " cured.");
            const int amt = get_ran(1, 0, 2) + (spell == 2 ? 1 : 3) + intel / 2;
            if (tp.main_status == 1) tp.status[2] = static_cast<int16_t>(amt < tp.status[2] ? tp.status[2] - amt : 0);
            break;
        }
        case 19:
            if (tp.status[11] <= 0) log("  " + tp.name + " is already awake!");
            else { log("  " + tp.name + " wakes up."); tp.status[11] = 0; }
            break;
        case 24:
            if (tp.status[12] <= 0) log("  " + tp.name + " isn't paralyzed!");
            else { log("  " + tp.name + " can move now."); tp.status[12] = 0; }
            break;
        case 27:
            log("  " + tp.name + " recovers.");
            tp.status[7] = static_cast<int16_t>(std::max(0, tp.status[7] - (get_ran(1, 0, 2) + intel / 2 + 2)));
            break;
        case 28:
            log("  " + tp.name + " restored.");
            tp.status[9] = static_cast<int16_t>(std::max(0, tp.status[9] - (get_ran(1, 0, 2) + intel / 2 + 1)));
            break;
        case 36:
            log("  " + tp.name + " cleansed.");
            tp.status[7] = 0;
            tp.status[6] = 0;
            break;
        case 35:
            log("  " + tp.name + " shielded.");
            tp.status[10] = static_cast<int16_t>(tp.status[10] + std::max(1, get_ran((pc.level + 5) / 5, 1, 3) + intel));
            break;
        case 5:
            log("  " + tp.name + " hidden.");
            tp.status[8] = static_cast<int16_t>(tp.status[8] + std::max(0, get_ran(0, 1, 3) + pc.level / 4 + intel));
            break;
        case 6: {
            const int t0 = tp.cur_health, c0 = pc.cur_health;
            while (tp.max_health - tp.cur_health > 0 && pc.cur_health > 0) {
                ++tp.cur_health;
                const int r = get_ran(1, 0, 100) + pc.level / 2 + intel * 3;
                if (r < 100) --pc.cur_health;
                if (r < 50) pc.cur_health = step0(pc.cur_health);
            }
            log("  You absorb damage.");
            log("  " + tp.name + " healed " + std::to_string(tp.cur_health - t0) + ".");
            log("  " + pc.name + " takes " + std::to_string(c0 - pc.cur_health) + ".");
            break;
        }
        case 47:
            log("  " + tp.name + " healed.");
            heal_pc(t, 250);
            tp.status[2] = 0;
            if (sfx_enabled_) assets_.play_sound(0x34);
            break;
        case 49:
            if (tp.main_status == 4) {
                tp.main_status = 1;
                log("  " + tp.name + " destoned.");
                if (sfx_enabled_) assets_.play_sound(0x35);
            } else {
                log("  Wasn't stoned.");
            }
            break;
        case 33:
            for (auto& it : tp.items) {
                if (it.ability != 0xe && it.ability != 0x5f) continue;
                if (get_ran(1, 0, 200) - intel * 10 < 60) { it.ability = 0; it.raw[10] = 0; it.cursed = false; }
            }
            if (sfx_enabled_) assets_.play_sound(0x34);
            log("  Your items glow.");
            break;
        case 40: case 56: {
            size_t balm = pc.items.size();
            for (size_t i = 0; i < pc.items.size(); ++i)
                if (pc.items[i].variety != 0 && pc.items[i].ability == 0xd) { balm = i; break; }
            if (balm == pc.items.size()) { log("  Need resurrection balm."); break; }
            pc.items.erase(pc.items.begin() + static_cast<long>(balm));
            auto& r = party_pcs_[static_cast<size_t>(t)];
            if (spell == 40) {
                if (r.main_status != 2) { log("  Didn't work."); break; }
                if (get_ran(1, 1, std::max(1, pc.level / 2)) == 1) {
                    log("  " + r.name + " now dust.");
                    if (sfx_enabled_) assets_.play_sound(5);
                    r.main_status = 3;
                    break;
                }
                r.main_status = 1;
                for (int k = 0; k < 3; ++k) if (get_ran(1, 0, 1) < 2 && r.skills[static_cast<size_t>(k)] > 1) --r.skills[static_cast<size_t>(k)];
            } else {
                if (r.main_status == 1) { log("  Was OK."); break; }
                r.main_status = 1;
                for (int k = 0; k < 3; ++k) if (get_ran(1, 0, 1) < 1 && r.skills[static_cast<size_t>(k)] > 1) --r.skills[static_cast<size_t>(k)];
            }
            r.cur_health = 1;
            log("  " + r.name + " raised.");
            if (sfx_enabled_) assets_.play_sound(0x34);
            break;
        }
        default: break;
        }
        break;
    }
    }
    return true;
}

// FUN_10b0_30f4(pc, amount, quiet): poison the first equipped blade or
// missile (variety 1, 2, 5 or 0x18; none: "  No weapon to poison."): it
// becomes the poisoned blade (PC + 0x6fc) and status 0 becomes max(status
// 0, amount). (Applied by hand, not quietly, the EXE also risks poisoning
// the PC; spells apply it quietly.)
bool Engine::poison_weapon(int idx, int amount) {
    auto& pc = party_pcs_[static_cast<size_t>(idx)];
    int slot = 24;
    std::vector<const PcItem*> by_slot(24, nullptr);
    for (const auto& it : pc.items) if (it.slot_index >= 0 && it.slot_index < 24) by_slot[static_cast<size_t>(it.slot_index)] = &it;
    for (int i = 0; i < 24; ++i) {
        const auto* it = by_slot[static_cast<size_t>(i)];
        if (it && it->equipped && (it->variety == 1 || it->variety == 2 || it->variety == 5 || it->variety == 0x18)) { slot = i; break; }
    }
    if (slot == 24) { log("  No weapon to poison."); return false; }
    pc.weap_poisoned = static_cast<int16_t>(slot);
    pc.status[0] = static_cast<int16_t>(std::max<int>(pc.status[0], amount));
    return true;
}

// FUN_1018_b234, the combat spells it handles itself (Data31 type 1; the
// points are Data32 0x106, the same as 0x256e for these). On one PC (DS
// 0x3de4; the engine uses the caster), sound 4:
//   2 / 21 Minor Haste / Haste: haste (status 3) + 2 / max(2, level / 2 +
//     int), at most 8, "  %s hasted.";
//   3 Strength: bless + 3, "  %s stronger.";
//   14 Envenom: FUN_10b0_30f4(pc, int + 3), "  %s receives venom.";
//   29 Resist Magic: magic resistance + int + 5, "  %s resistant.".
// Every living PC: 39 Major Haste haste + level / 8 + int + 1, "  Party
// hasted."; 55 Major Blessing haste + int + 3, the blade poisoned 2 and
// bless + 4, "  Party blessed!" (haste at most 8).
// Each hostile creature within the spell's range (Data32 0x1fe) and in sight:
// 32 Slow Group slows int + 5 ("  Enemy slowed:"); 47 Group Fear scares
// get_ran(level / 3, 1, 8) ("  Enemy scared:"); 56 Mass Paralysis paralyses
// (FUN_1090_3a64(m, 15, 12, 1000), "  Enemy paralyzed:").
// 54 Shockwave: "  The ground shakes.", FUN_1018_a624 from the caster.
// Before any combat cast (FUN_1018_b234): not in antimagic ("  Not in
// antimagic field."), and an awkwardness (FUN_1090_41c3) over 1 means "Cast:
// Too encumbered." and the PC's turn.
// Returns false for a spell this covers not.
// FUN_10b0_6d91: a Data48 0x30b0 wall on the square crumbles to floor 0x4f
// (0x61 when DS 0x3dd2 >= 2, which the engine doesn't keep), "  Barrier
// crumbles.", sound 0x3c.
void Engine::crumble_wall(int x, int y) {
    static constexpr uint8_t kWalls[9] = {111, 112, 113, 128, 129, 130, 143, 144, 145};
    if (outside_monster_area(x, y)) return;
    const uint8_t t = current_tile(x, y);
    if (std::find(std::begin(kWalls), std::end(kWalls), t) == std::end(kWalls)) return;
    if (sfx_enabled_) assets_.play_sound(0x3c);
    set_town_tile(x, y, 0x4f);
    log("  Barrier crumbles.");
}

// FUN_1018_b234's refusals before any spell: in antimagic, or with
// awkwardness (FUN_1090_41c3) over 1.
bool Engine::exe_combat_cast_blocked(int caster) {
    const auto [cx, cy] = pc_spot(caster);
    if (has_field_kind(cx, cy, 6)) { log("  Not in antimagic field."); return true; }
    if (pc_awkwardness(caster) > 1) {
        log("Cast: Too encumbered.");
        return true;
    }
    return false;
}

// The priest combat cast (FUN_1018_b234's twin, Data31 + 0x7c): the type-1
// spells, after the antimagic refusal (no encumbrance test here). One-PC
// spells go to the caster (the EXE asks, DS 0x3de4). int is the Int bonus.
//   0 / 10 Minor Bless / Bless: bless + 2 / max(2, level x 3 / 4 + int + 1)
//     ("  %s blessed.").
//   38 Bless Party: each living PC bless + level / 3 ("  Party blessed.").
//   58 Avatar: "  %s is an avatar! ", 200 health (FUN_10b0_1463), poison - 8
//     (FUN_10b0_1548); bless, haste, magic resistance and status 10 at 8,
//     invulnerable 3, webs, disease and dumbfounding cleared.
//   31 / 51 / 53 Curse All / Mass Charm / Pestilence: each hostile creature
//     within range (Data32 0x29e, no sight test): curse int + 3 / charm
//     (FUN_1090_3a64(m, 28 - int, 0, 0)) / disease int + 3.
//   52 Protective Circle: "  Protective field created.", the Data48 0x8a6
//     rings round the caster (force walls, ice, blades, antimagic at the
//     centre; FUN_1018_9a2b with code 0 keeps each cell's own code).
bool Engine::exe_priest_combat_spell(int caster, int spell) {
    switch (spell) {
    case 0: case 10: case 31: case 38: case 51: case 52: case 53: case 58: break;
    default: return false;
    }
    auto& pc = party_pcs_[static_cast<size_t>(caster)];
    const auto spot = pc_spot(caster);
    if (has_field_kind(spot.first, spot.second, 6)) { log("  Not in antimagic field."); return true; }
    const int cost = tables_.pc_priest_cost[static_cast<size_t>(spell)];
    pc.cur_sp = static_cast<int16_t>(std::max(0, pc.cur_sp - std::max(0, cost)));
    const int intel = pc_stat_bonus(caster, 2);
    log(pc.name + " casts " + spells_.priest_spells[static_cast<size_t>(spell)].name + ".");
    int snd = 0;
    switch (spell) {
    case 0: case 10: {
        auto& t = party_pcs_[static_cast<size_t>(one_pc_target(caster))];
        t.status[1] = static_cast<int16_t>(t.status[1] + (spell == 0 ? 2 : std::max(2, pc.level * 3 / 4 + intel + 1)));
        log("  " + t.name + " blessed.");
        snd = 4;
        break;
    }
    case 38:
        for (auto& p : party_pcs_) {
            if (p.main_status == 1) p.status[1] = static_cast<int16_t>(p.status[1] + pc.level / 3);
        }
        log("  Party blessed.");
        snd = 4;
        break;
    case 58:
        log("  " + pc.name + " is an avatar! ");
        heal_pc(caster, 200);
        if (pc.main_status == 1) pc.status[2] = static_cast<int16_t>(std::max(0, pc.status[2] - 8));
        pc.status[1] = 8; pc.status[3] = 8; pc.status[4] = 3; pc.status[5] = 8;
        pc.status[6] = 0; pc.status[7] = 0; pc.status[9] = 0; pc.status[10] = 8;
        break;
    case 31: case 51: case 53: {
        snd = 0x18;
        const int range = tables_.pc_priest_range[static_cast<size_t>(spell)];
        for (auto& m : active_creatures_) {
            if (!m.active || m.species == 0 || m.attitude % 2 != 1) continue;
            const int dx = m.x - spot.first, dy = m.y - spot.second;
            if (static_cast<int>(std::sqrt(static_cast<double>(dx * dx + dy * dy))) > range) continue;
            if (spell == 31) monster_affect(m, 1, intel + 3);
            else if (spell == 51) monster_sleep(m, 28 - intel, 0, 0);
            else monster_affect(m, 7, intel + 3);
        }
        break;
    }
    case 52:
        if (sfx_enabled_) assets_.play_sound(0x18);
        log("  Protective field created.");
        pattern_effect(tables_.circle_pattern, spot, 0, 6);
        break;
    default: break;
    }
    if (snd && sfx_enabled_) assets_.play_sound(static_cast<uint16_t>(snd));
    return true;
}

bool Engine::exe_mage_combat_spell(int caster, int spell) {
    switch (spell) {
    case 2: case 3: case 14: case 21: case 29: case 32: case 39: case 47: case 54: case 55: case 56: break;
    default: return false;
    }
    auto& pc = party_pcs_[static_cast<size_t>(caster)];
    const auto [cx, cy] = pc_spot(caster);
    if (exe_combat_cast_blocked(caster)) return true;
    const int cost = tables_.pc_mage_cost[static_cast<size_t>(spell)];
    pc.cur_sp = static_cast<int16_t>(std::max(0, pc.cur_sp - std::max(0, cost)));
    const int intel = pc_stat_bonus(caster, 2);
    log(pc.name + " casts " + spells_.mage_spells[static_cast<size_t>(spell)].name + ".");
    auto add8 = [](int16_t& v, int a) { v = static_cast<int16_t>(std::min(8, v + a)); };
    switch (spell) {
    case 2: case 3: case 14: case 21: case 29: {
        if (sfx_enabled_) assets_.play_sound(4);
        const int ti = one_pc_target(caster);
        auto& t = party_pcs_[static_cast<size_t>(ti)];
        if (spell == 14) { log("  " + t.name + " receives venom."); poison_weapon(ti, intel + 3); }
        else if (spell == 3) { log("  " + t.name + " stronger."); t.status[1] = static_cast<int16_t>(t.status[1] + 3); }
        else if (spell == 29) { log("  " + t.name + " resistant."); t.status[5] = static_cast<int16_t>(t.status[5] + intel + 5); }
        else { add8(t.status[3], spell == 2 ? 2 : std::max(2, pc.level / 2 + intel)); log("  " + t.name + " hasted."); }
        break;
    }
    case 39: case 55:
        for (int i = 0; i < 6; ++i) {
            auto& p = party_pcs_[static_cast<size_t>(i)];
            if (p.main_status != 1) continue;
            add8(p.status[3], spell == 39 ? pc.level / 8 + intel + 1 : intel + 3);
            if (spell == 55) { poison_weapon(i, 2); p.status[1] = static_cast<int16_t>(p.status[1] + 4); }
        }
        log(spell == 39 ? "  Party hasted." : "  Party blessed!");
        if (sfx_enabled_) assets_.play_sound(0x19);
        break;
    case 32: case 47: case 56: {
        log(spell == 32 ? "  Enemy slowed:" : (spell == 47 ? "  Enemy scared:" : "  Enemy paralyzed:"));
        const int range = tables_.pc_mage_range[static_cast<size_t>(spell)];
        for (size_t i = 0; i < active_creatures_.size(); ++i) {
            auto& m = active_creatures_[i];
            if (!m.active || m.species == 0 || m.attitude % 2 != 1) continue;
            const int d = static_cast<int>(std::sqrt(static_cast<double>((m.x - cx) * (m.x - cx) + (m.y - cy) * (m.y - cy))));
            if (d > range || sight_obscurity_sum(cx, cy, m.x, m.y) >= 5) continue;
            if (spell == 32) monster_affect(m, 3, intel + 5);
            else if (spell == 47) monster_affect(m, 0, get_ran(pc.level / 3, 1, 8));
            else monster_sleep(m, 15, 12, 1000);
        }
        if (sfx_enabled_) assets_.play_sound(spell == 47 ? 0x36 : 0x19);
        break;
    }
    case 54:
        log("  The ground shakes.");
        shockwave(cx, cy, caster);
        break;
    default: break;
    }
    return true;
}

} // namespace e3
