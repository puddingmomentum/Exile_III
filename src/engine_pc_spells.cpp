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
        const int target = caster;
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

} // namespace e3
