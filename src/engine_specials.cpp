// Per-map special handlers ported from EXILE3.EXE.
//
// Each handler mirrors one function of the original executable; the comment
// on it names that function so the port can be checked against the
// decompiled reference. See docs/specials.md for the helper catalogue and
// how memory references map to stuff_done flags.

#include "engine.hpp"
#include "engine_internal.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

namespace e3 {

std::string Engine::special_text(int list, int idx) const {
    return format_exile_text(ne_.get_string_or(static_cast<uint16_t>(specials::text_id(list, idx))));
}

// FUN_1070_31cd: shows dialog resource `dialog_id` and reports the item id of
// the button pressed. Two-button dialogs map item 2 (the action, e.g. "Pull")
// to Yes and item 1 (usually "Leave") to No; FUN_10e0_0097 is "result > 1".
bool Engine::run_exe_dialog(uint16_t dialog_id, std::function<void(int)> on_button) {
    DialogTemplate dlg;
    if (!ne_.read_dialog(dialog_id, dlg)) return false;
    std::vector<const DialogItem*> buttons;
    for (const auto& it : dlg.items) {
        if (it.is_code && (it.code_a == 0 || it.code_a == 1)) buttons.push_back(&it);
    }
    std::sort(buttons.begin(), buttons.end(),
              [](const DialogItem* a, const DialogItem* b) { return a->id < b->id; });
    auto label = [this](const DialogItem* b) {
        const auto idx = static_cast<size_t>(b->code_b);
        return idx < button_labels_.size() && !button_labels_[idx].empty() ? button_labels_[idx]
                                                                           : std::string("OK");
    };
    const std::string title = mode_ == GameMode::Town ? town_name(town_id_) : std::string("Exile III");
    const std::string body = format_exile_text(dlg.body());
    if (buttons.size() == 3 && buttons[2]->code_b != 94) {
        // Three real buttons: offer the second, then the third, then the first.
        const auto hi = buttons[1]->id, mid = buttons[2]->id, lo = buttons[0]->id;
        const std::string mid_label = label(buttons[2]), lo_label = label(buttons[0]);
        auto cb = std::make_shared<std::function<void(int)>>(std::move(on_button));
        show_choice_popup(title, body, label(buttons[1]) + " (Y)", "More... (N)",
                          [this, title, cb, hi, mid, lo, mid_label, lo_label](bool yes) {
                              if (yes) {
                                  if (*cb) (*cb)(hi);
                                  return;
                              }
                              show_choice_popup(title, "Or:", mid_label + " (Y)", lo_label + " (N)",
                                                [cb, mid, lo](bool y2) {
                                                    if (*cb) (*cb)(y2 ? mid : lo);
                                                });
                          });
    } else if (buttons.size() >= 2 && buttons[1]->code_b != 94) {
        show_choice_popup(title, body, label(buttons[1]) + " (Y)", label(buttons[0]) + " (N)",
                          [cb = std::move(on_button), hi = buttons[1]->id, lo = buttons[0]->id](bool yes) {
                              if (cb) cb(yes ? hi : lo);
                          });
    } else {
        show_popup(title, body);
        if (on_button) on_button(buttons.empty() ? 1 : buttons[0]->id);
    }
    return true;
}

// FUN_10b0_958e(amount, type): FUN_10b0_9676 on every living PC.
void Engine::damage_party(int amount, int type, const std::string& cause) {
    if (!cause.empty()) log(cause);
    for (int i = 0; i < 6; ++i) {
        if (party_pcs_[static_cast<size_t>(i)].main_status == 1) damage_pc(i, amount, type);
    }
    check_party_wipe();
}

// ---------------------------------------------------------------------------
// EXE helpers shared by the ported handlers
// ---------------------------------------------------------------------------

namespace {
constexpr int kStuffDoneBegin = 0x84;
constexpr int kStuffDoneEnd = 0x84 + 3000; // 0xc3c
constexpr int kSpecItemsBegin = 0x0c;      // 16-bit counts, item k at 0x0c + 2k
constexpr int kSpecItemsEnd = 0x84;
constexpr int kPartyRecordLen = 0x8525;
} // namespace

uint8_t Engine::pbyte(int off) const {
    if (off >= kStuffDoneBegin && off < kStuffDoneEnd) return stuff_done_[static_cast<size_t>(off - kStuffDoneBegin)];
    if (off >= kSpecItemsBegin && off < kSpecItemsEnd) {
        const size_t k = static_cast<size_t>((off - kSpecItemsBegin) / 2);
        if ((off - kSpecItemsBegin) % 2 == 1 || k >= spec_items_.size()) return 0;
        return spec_items_[k];
    }
    if (off < 0 || off >= kPartyRecordLen) return 0;
    return party_rec_[static_cast<size_t>(off)];
}

void Engine::set_pbyte(int off, uint8_t v) {
    if (off >= kStuffDoneBegin && off < kStuffDoneEnd) {
        stuff_done_[static_cast<size_t>(off - kStuffDoneBegin)] = v;
    } else if (off >= kSpecItemsBegin && off < kSpecItemsEnd) {
        const size_t k = static_cast<size_t>((off - kSpecItemsBegin) / 2);
        if ((off - kSpecItemsBegin) % 2 == 0 && k < spec_items_.size()) spec_items_[k] = v;
    } else if (off >= 0 && off < kPartyRecordLen) {
        party_rec_[static_cast<size_t>(off)] = v;
    }
}

int16_t Engine::pword(int off) const {
    return static_cast<int16_t>(pbyte(off) | (pbyte(off + 1) << 8));
}

void Engine::set_pword(int off, int16_t v) {
    set_pbyte(off, static_cast<uint8_t>(v & 0xff));
    set_pbyte(off + 1, static_cast<uint8_t>((v >> 8) & 0xff));
}

void Engine::list_text(int list, int idx, int idx2) {
    std::string body = special_text(list, idx);
    if (idx2 >= 0) body += "\n\n" + special_text(list, idx2);
    show_popup(mode_ == GameMode::Town ? town_name(town_id_) : std::string("Exile III"), body);
}

void Engine::town_text(int idx, int idx2) { list_text(specials::town_text_list(town_id_), idx, idx2); }

// FUN_10e0_0044: show once, guarded by a stuff_done flag.
void Engine::one_time_text(int flag_off, int idx, int idx2) {
    if (pbyte(flag_off) != 0) return;
    set_pbyte(flag_off, specials::kDisabledFlag);
    town_text(idx, idx2 > 0 ? idx2 : -1);
}

// FUN_1008_386f: Anaximander's briefings, string list 14.
void Engine::plot_text(int idx, int idx2) { list_text(14, idx, idx2 > 0 ? idx2 : -1); }

// FUN_10e0_0097: true when the button pressed is past the first ("Leave").
void Engine::ask_exe(uint16_t dialog, std::function<void()> on_yes) {
    run_exe_dialog(dialog, [cb = std::move(on_yes)](int button) {
        if (button > 1 && cb) cb();
    });
}

std::pair<int, int> Engine::special_loc(int sid) const {
    if (const auto* t = world_.town(town_id_)) {
        for (size_t i = 0; i < t->special_ids.size(); ++i) {
            if (t->special_ids[i] == sid) return {t->special_locs[i].first, t->special_locs[i].second};
        }
    }
    return {town_x_, town_y_};
}

int Engine::town_level() const {
    const std::string s = ne_.get_string_or(static_cast<uint16_t>(30002 + town_id_ * 20));
    return std::clamp(std::atoi(s.c_str()), 0, 150);
}

// FUN_10e0_00ec(item, flag, dialog, code): one-time treasure. `item` is a
// master item given to the party; `code` adds food (1000..1999), gold
// (2000..2999) or a special item (300..399). Sets the flag to 20 when taken.
void Engine::exe_treasure(int item, int flag_off, uint16_t dialog, int code, std::function<void()> on_taken) {
    treasure_impl(item, flag_off, dialog, code, [cb = std::move(on_taken)](bool taken) {
        if (taken && cb) cb();
    });
}

// Reports whether the treasure was taken; called straight away if the flag is
// already set (no dialog, as in the EXE).
void Engine::treasure_impl(int item, int flag_off, uint16_t dialog, int code, std::function<void(bool)> on_done) {
    if (pbyte(flag_off) != 0) {
        if (on_done) on_done(false);
        return;
    }
    auto done = std::make_shared<std::function<void(bool)>>(std::move(on_done));
    const bool shown = run_exe_dialog(dialog, [this, item, flag_off, code, done](int button) {
        auto finish = [&](bool taken) {
            if (*done) (*done)(taken);
        };
        if (button == 1) return finish(false);
        if (item > 0 && (code < 300 || code > 999) && static_cast<size_t>(item) < tables_.master_items.size()) {
            PcItem it = make_pc_item(item);
            const std::string nm = it.full_name;
            int taker = -1;
            if (pc_give_item(selected_pc_, it, false)) {
                taker = selected_pc_;
            } else {
                for (int i = 0; i < 6; ++i) {
                    if (i != selected_pc_ && pc_give_item(i, it, false)) { taker = i; break; }
                }
            }
            if (taker < 0) {
                show_popup(mode_ == GameMode::Town ? town_name(town_id_) : std::string("Exile III"), "You can't carry any more.");
                return finish(false);
            }
            log(party_pcs_[static_cast<size_t>(taker)].name + " takes " + nm + ".");
        }
        if (code >= 1000 && code < 2000) party_food_ += static_cast<uint32_t>(code - 1000);
        if (code >= 2000 && code < 3000) party_gold_ += static_cast<uint32_t>(code - 2000);
        if (code >= 300 && code < 400) {
            const size_t k = static_cast<size_t>(code - 300);
            if (k < spec_items_.size()) {
                if (spec_items_[k] > 0) {
                    log("You already have this.");
                    return finish(false);
                }
                ++spec_items_[k];
                log("You get a special item.");
            }
        }
        set_pbyte(flag_off, specials::kDisabledFlag);
        finish(true);
    });
    if (!shown && *done) (*done)(false);
}

CallbackAwait<int> Engine::dlg(uint16_t dialog) {
    return CallbackAwait<int>{[this, dialog](std::function<void(int)> done) {
        if (!run_exe_dialog(dialog, done)) done(1);
    }};
}

CallbackAwait<bool> Engine::ask(uint16_t dialog) {
    return CallbackAwait<bool>{[this, dialog](std::function<void(bool)> done) {
        if (!run_exe_dialog(dialog, [done](int b) { done(b > 1); })) done(false);
    }};
}

CallbackAwait<bool> Engine::treasure(int item, int flag_off, uint16_t dialog, int code) {
    return CallbackAwait<bool>{[this, item, flag_off, dialog, code](std::function<void(bool)> done) {
        treasure_impl(item, flag_off, dialog, code, done);
    }};
}

// FUN_10e0_03ae(who = 7, flag, dialog, type): Flee/Onward trap dialog, then a
// disarm roll for the chosen PC and the trap's effect. Type >= 20 is the same
// trap at triple strength; type 0 is random 1..4; 5 and 6 do nothing.
void Engine::exe_trap(int flag_off, uint16_t dialog, int type) {
    if (pbyte(flag_off) != 0) return;
    run_exe_dialog(dialog, [this, flag_off, type](int button) {
        if (button == 1) return; // Flee
        set_pbyte(flag_off, specials::kDisabledFlag);
        const int who = std::clamp(selected_pc_, 0, 5); // the EXE asks which PC; the active PC goes
        auto& pc = party_pcs_[static_cast<size_t>(who)];
        int t = type;
        int strength = 1;
        bool big = false;
        if (t >= 20) {
            big = true;
            strength = 3;
            t -= 20;
        }
        if (t == 0) t = 1 + static_cast<int>(rng_() % 4);
        if (t == 5 || t == 6) return;
        const int lvl = town_level();
        auto roll = [this](int count, int sides) {
            int total = 0;
            for (int i = 0; i < count; ++i) total += 1 + static_cast<int>(rng_() % static_cast<uint32_t>(sides));
            return total;
        };

        // Disarm (10e0:0482..04f9): Disarm Traps + Luck / 2 + 3 - level / 10
        // + 2 * (Dex bonus (FUN_10b0_87af) + 2 with an equipped ability-61 item),
        // clamped to 0..20, against this table and a get_ran(1, 0, 100) roll.
        static constexpr int kDisarm[21] = {5, 30, 35, 42, 48, 55, 63, 69, 75, 77, 78,
                                            80, 82, 84, 86, 88, 90, 92, 94, 96, 98};
        int bonus = pc_stat_bonus(who, 1);
        if (has_equipped_ability(who, 61)) bonus += 2; // FUN_1070_0681
        const int skill = std::clamp(pc.skills[14] + pc.skills[18] / 2 + 3 - lvl / 10 + bonus * 2, 0, 20);
        int d100 = get_ran(1, 0, 100);
        if (pc.traits[4] == 0) d100 -= 6;
        if (t == 8 || t == 11) d100 += 10;
        if (noclip_ || d100 < kDisarm[skill]) {
            if (sfx_enabled_) assets_.play_sound(kSfxClick);
            log(pc.name + " disarms the trap.");
            return;
        }
        log(pc.name + " sets off the trap!");
        switch (t) {
        case 1: // blade: (level / 14 + 2) d10 to the PC
            for (int i = 0; i < strength; ++i) damage_pc(who, roll(lvl / 14 + 2, 10), 0); // 10e0:05ab
            break;
        case 2: // poison needle
            pc.status[2] = static_cast<int16_t>(pc.status[2] + lvl / 14 + 3 + (big ? 3 : 0));
            log(pc.name + " is poisoned.");
            break;
        case 3: // poison gas
            for (auto& p : party_pcs_) {
                if (p.main_status == 1) p.status[2] = static_cast<int16_t>(p.status[2] + lvl / 14 + 2 + (big ? 2 : 0));
            }
            log("Poison gas fills the room!");
            break;
        case 4: // explosion: (level / 13 + 3) d8 to everyone
            for (int i = 0; i < strength; ++i) damage_party(roll(lvl / 13 + 3, 8), 1, "The trap explodes!"); // 10e0:066f
            break;
        case 7: // drains experience
            pc.experience = static_cast<int16_t>(std::max(0, pc.experience - (big ? 80 : 40)));
            log(pc.name + " feels drained.");
            break;
        case 8: // alarm
        case 11:
            trigger_town_hostility("An alarm sounds!");
            break;
        case 9: // big explosion: 15d8 to everyone
            damage_party(roll(15, 8), 1, "A huge explosion!"); // 10e0:074f
            break;
        case 10: // dumbfounding cloud: FUN_10b0_16e6(pc, 2) on every PC
            log("A cloud of dumbfounding gas bursts out!");
            for (int i = 0; i < 6; ++i) dumbfound_pc(i, 2);
            break;
        default:
            break;
        }
        check_party_wipe();
    });
}

// FUN_10e0_09e5: lever dialog 1020; pulling it flips terrain 243 <-> 244 at
// the special's location. Reports 1 if the lever is now 243, else 2.
void Engine::exe_lever(std::pair<int, int> loc, std::function<void(int)> on_pulled) {
    run_exe_dialog(0x3fc, [this, loc, cb = std::move(on_pulled)](int button) {
        if (button == 1) return;
        if (sfx_enabled_) assets_.play_sound(94);
        const uint8_t t = current_tile(loc.first, loc.second);
        if (t == 243) set_town_tile(loc.first, loc.second, 244);
        else if (t == 244) set_town_tile(loc.first, loc.second, 243);
        if (cb) cb(current_tile(loc.first, loc.second) == 243 ? 1 : 2);
    });
}

void Engine::party_heal(int amount) {
    for (auto& pc : party_pcs_) {
        if (pc.main_status != 1 || pc.cur_health > pc.max_health) continue;
        pc.cur_health = static_cast<int16_t>(std::min<int>(pc.max_health, pc.cur_health + amount));
    }
}

void Engine::party_restore_sp(int amount) {
    for (auto& pc : party_pcs_) {
        if (pc.main_status != 1 || pc.cur_sp > pc.max_sp) continue;
        pc.cur_sp = static_cast<int16_t>(std::min<int>(pc.max_sp, pc.cur_sp + amount));
    }
}

void Engine::party_award_xp(int amount) {
    for (auto& pc : party_pcs_) {
        if (pc.main_status != 1) continue;
        pc.experience = static_cast<int16_t>(std::min(32000, pc.experience + amount));
        check_level_up(pc);
    }
}

// FUN_10b0_366a: codes 0..61 are priest spells, 100..161 mage spells.
void Engine::party_learn_spell(int code) {
    for (auto& pc : party_pcs_) {
        if (code >= 0 && code < 62) pc.mage_spells[static_cast<size_t>(code)] = 1;           // PC + 0x6bc
        else if (code >= 100 && code < 162) pc.priest_spells[static_cast<size_t>(code - 100)] = 1; // PC + 0x67e
    }
    if (sfx_enabled_) assets_.play_sound(kSfxMage);
    log("Your party learns a new spell.");
}

int Engine::party_mage_lore() const {
    int total = 0;
    for (const auto& pc : party_pcs_) {
        if (pc.main_status == 1) total += pc.skills[11];
    }
    return total;
}

void Engine::party_set_status(int status) {
    for (auto& pc : party_pcs_) {
        if (pc.main_status == 1) pc.main_status = static_cast<int16_t>(status);
    }
    check_party_wipe();
}

// FUN_10b0_9676(pc, amount, type): damage to a PC. type % 100 is the kind
// (30 and up: the same kind, without the "takes" message):
//   0 weapon, 1 fire, 2 poison, 3 magic, 4 (none), 5 cold, 6 undead, 7 demon,
//   10 unblockable.
// Kinds 0, 6, 7: minus status 1 (clamped to -5..5); for each equipped armour
// piece (variety 12..17) minus get_ran(1, 1, word at item bytes 2..3), minus
// get_ran(1, 1, p) + p / 2 for protection p = byte 5 > 0 (plus |p| if p < 0),
// and minus 1 if get_ran(1, 0, 100) < chance[Defence] - 20; for every equipped
// item, minus get_ran(1, 1, byte 6) (plus get_ran(1, 1, -byte 6) if negative).
// Every kind but 10: -3 with party byte 0xc7f, -1 with trait 1, -1 if
// get_ran(1, 0, 100) < (chance[Luck] - 20) * 2. Then halvings: undead with
// an equipped ability-0x30 item, demon with 0x32; magic with status 5 or an
// equipped ability-2 item; fire and cold with status 5; fire with 0x10; cold
// with 0x42; fire, poison, magic and cold with 0x7f; fire x 3/4 while party
// word 0x4c > 0. Status 4 (invulnerable) makes it 0. chance[] is Data32 + 0.
// A hit takes 1 off status 11, adds to the party's damage total (long at
// 0x8316) and lowers health; damage beyond it leaves the PC at 0, and damage
// to a PC already at 0 kills (FUN_10b0_9e2d: "killed", or "obliterated" over
// 25). Returns true if any damage was done.
// Not ported: the combat parry word (DS 0x4972 + 2 * pc, kinds 0 and 1) and
// the accumulate-only mode (DS 0x3d59) used while a spell's area is drawn.
bool Engine::damage_pc(int idx, int amount, int type) {
    if (idx < 0 || idx >= 6) return false;
    auto& pc = party_pcs_[static_cast<size_t>(idx)];
    if (pc.main_status != 1) return false;
    int t = type % 100;
    bool message = true;
    if (t >= 30) {
        message = false;
        t -= 30;
    }
    int dam = amount;
    auto chance = [this](int skill) {
        return tables_.skill_chance[static_cast<size_t>(std::clamp(skill, 0, 20))];
    };
    if (t == 0 || t == 6 || t == 7) {
        dam -= std::clamp<int>(pc.status[1], -5, 5);
        for (const auto& it : pc.items) {
            if (it.variety == 0 || !it.equipped) continue;
            if (it.variety >= 12 && it.variety <= 17) {
                dam -= get_ran(1, 1, static_cast<int16_t>(it.raw[2] | (it.raw[3] << 8)));
                const int prot = static_cast<int8_t>(it.raw[5]);
                if (prot > 0) dam -= get_ran(1, 1, prot) + prot / 2;
                if (prot < 0) dam -= prot;
                if (get_ran(1, 0, 100) < chance(pc.skills[8]) - 20) --dam;
            }
            const int b6 = static_cast<int8_t>(it.raw[6]);
            if (b6 > 0) dam -= get_ran(1, 1, b6);
            if (b6 < 0) dam += get_ran(1, 1, -b6);
        }
    }
    if (t != 10) {
        if (pbyte(0xc7f) != 0) dam -= 3;
        if (pc.traits[1] == 1) --dam;
        if (get_ran(1, 0, 100) < (chance(pc.skills[18]) - 20) * 2) --dam;
    }
    if (t == 6 && has_equipped_ability(idx, 0x30)) dam /= 2;
    if (t == 7 && has_equipped_ability(idx, 0x32)) dam /= 2;
    if (pc.status[4] > 0) dam = 0;
    if (t == 3 && (pc.status[5] > 0 || has_equipped_ability(idx, 2))) dam /= 2;
    if ((t == 1 || t == 5) && pc.status[5] > 0) dam /= 2;
    if (t == 1 && has_equipped_ability(idx, 0x10)) dam /= 2;
    if (t == 1 && pword(0x4c) > 0) dam = dam * 3 / 4;
    if (t == 5 && has_equipped_ability(idx, 0x42)) dam /= 2;
    if ((t == 1 || t == 2 || t == 3 || t == 5) && has_equipped_ability(idx, 0x7f)) dam /= 2;

    if (dam <= 0) {
        if ((t == 0 || t == 6 || t == 7) && sfx_enabled_) assets_.play_sound(2);
        log("  No damage.");
        return false;
    }
    if (pc.status[11] > 0) --pc.status[11];
    if (message) log("  " + pc.name + " takes " + std::to_string(dam) + ". ");
    if (sfx_enabled_) assets_.play_sound(kSfxHit);
    uint32_t total = static_cast<uint32_t>(party_rec_[0x8316]) | (static_cast<uint32_t>(party_rec_[0x8317]) << 8) |
                     (static_cast<uint32_t>(party_rec_[0x8318]) << 16) | (static_cast<uint32_t>(party_rec_[0x8319]) << 24);
    total += static_cast<uint32_t>(dam);
    for (int b = 0; b < 4; ++b) party_rec_[static_cast<size_t>(0x8316 + b)] = static_cast<uint8_t>(total >> (8 * b));
    if (pc.cur_health >= dam) {
        pc.cur_health = static_cast<int16_t>(pc.cur_health - dam);
    } else if (pc.cur_health > 0) {
        pc.cur_health = 0;
    } else {
        log("  " + pc.name + (dam > 25 ? " is obliterated.  " : " is killed."));
        kill_pc(idx, dam > 25 ? 3 : 2);
    }
    if (pc.cur_health == 0 && pc.main_status == 1 && sfx_enabled_) assets_.play_sound(3);
    check_party_wipe();
    return true;
}

// damage_pc, returning how much health it took (for the attack's own message).
int Engine::damage_pc_dealt(int idx, int amount, int type) {
    if (idx < 0 || idx >= 6) return 0;
    const int before = party_pcs_[static_cast<size_t>(idx)].cur_health;
    if (!damage_pc(idx, amount, type)) return 0;
    const auto& pc = party_pcs_[static_cast<size_t>(idx)];
    return pc.main_status == 1 ? std::max(0, before - pc.cur_health) : std::max(0, before);
}

// m_type (monster record + 0x14, Data39 column 0xa28): 7 undead, 8 demon.
uint8_t Engine::monster_m_type(uint8_t species) const {
    const auto& d = tables_.data39;
    return (species < 200 && d.size() > 0xa28u + species) ? d[0xa28u + species] : 0;
}

// FUN_10b0_9e2d(pc, how): how 2 killed, 3 dust, 4 stone (+10: no luck save).
// Unless how >= 10 or 0, a PC with Luck rolls get_ran(1, 0, 100) <
// chance[Luck] to survive at 0 health ("But you luck out!"). Otherwise an
// equipped ability-9 item (not for stone) is used up instead ("Life saved!",
// +200 health). Otherwise the PC's equipment is unequipped, in town and combat
// everything the PC carries drops where it stands, and main_status = how.
void Engine::kill_pc(int idx, int how) {
    if (idx < 0 || idx >= 6) return;
    auto& pc = party_pcs_[static_cast<size_t>(idx)];
    const bool no_luck = how > 9;
    if (no_luck) how -= 10;
    int saver = -1;
    if (how != 4) {
        for (size_t i = 0; i < pc.items.size(); ++i) {
            if (pc.items[i].variety != 0 && pc.items[i].equipped && pc.items[i].ability == 9) {
                saver = static_cast<int>(i);
                break;
            }
        }
    }
    if (!no_luck && how != 0 && pc.skills[18] > 0 &&
        get_ran(1, 0, 100) < tables_.skill_chance[static_cast<size_t>(std::clamp<int>(pc.skills[18], 0, 20))]) {
        log("  But you luck out!");
        pc.cur_health = 0;
    } else if (saver < 0 || how == 0) {
        for (auto& it : pc.items) it.equipped = false;
        if (mode_ == GameMode::Town) {
            const bool placed = combat_mode_ && combat_pcs_[static_cast<size_t>(idx)].placed;
            const int x = placed ? combat_pcs_[static_cast<size_t>(idx)].x : town_x_;
            const int y = placed ? combat_pcs_[static_cast<size_t>(idx)].y : town_y_;
            if (how == 2 || how == 3) add_field(x, y, 3, 0, -1, 0);
            for (auto& it : pc.items) {
                if (town_items_.size() >= 115) break;
                it.x = static_cast<uint8_t>(x);
                it.y = static_cast<uint8_t>(y);
                it.contained = false;
                town_items_.push_back(it);
            }
            pc.items.clear();
        }
        if ((how == 2 || how == 3) && sfx_enabled_) assets_.play_sound(0x15);
        pc.main_status = static_cast<int16_t>(how);
    } else {
        log("  Life saved!");
        pc.items.erase(pc.items.begin() + saver);
        if (pc.cur_health <= pc.max_health && pc.main_status == 1)
            pc.cur_health = static_cast<int16_t>(std::min<int>(pc.max_health, pc.cur_health + 200));
    }
    if (party_pcs_[static_cast<size_t>(selected_pc_)].main_status != 1) {
        for (int i = 0; i < 6; ++i) {
            if (party_pcs_[static_cast<size_t>(i)].main_status == 1) { selected_pc_ = i; break; }
        }
    }
}

void Engine::set_town_tile(int x, int y, uint8_t t) {
    const int dim = town_dim();
    if (x < 0 || y < 0 || x >= dim || y >= dim) return;
    const size_t i = static_cast<size_t>(x * dim + y);
    if (i < town_terrain_.size()) town_terrain_[i] = t;
}

void Engine::swap_town_tile(int x, int y, uint8_t a, uint8_t b) {
    const uint8_t t = current_tile(x, y);
    if (t == a) set_town_tile(x, y, b);
    else if (t == b) set_town_tile(x, y, a);
}

void Engine::move_party_in_town(int x, int y) {
    town_x_ = x;
    town_y_ = y;
    update_explored();
}

void Engine::change_town(int town, int x, int y) { enter_town(town, 0, x, y); }

void Engine::set_outdoor_pos(int cx, int cy, int x, int y) {
    pending_exit_pos_ = std::make_pair(cx * OutdoorSector::kSize + x, cy * OutdoorSector::kSize + y);
}

// FUN_1090_4053: creatures waiting in `group` appear with the given attitude.
void Engine::activate_group(int group, int attitude) {
    for (auto& c : active_creatures_) {
        if (c.species == 0 || c.group != group) continue;
        c.group = 0;
        c.active = true;
        c.attitude = static_cast<uint8_t>(attitude == 2 ? 2 : (attitude == 0 ? 0 : 1));
    }
}

// FUN_1008_3780: adds a job to the party's list (party + 0x7bb2, day at + 0x7c2a).
void Engine::add_job(int job) {
    for (int i = 0; i < 120; ++i) {
        if (pbyte(0x7bb2 + i) == 0) {
            set_pbyte(0x7bb2 + i, static_cast<uint8_t>(job));
            set_pword(0x7c2a + i * 2, static_cast<int16_t>(current_day()));
            break;
        }
    }
    log("You have a new job. (Check your Jobs list.)");
}

void Engine::on_monster_killed(const TownCreature& m) {
    // FUN_10c0_5051 (Code25.c:2629): only non-summoned creatures add to the town's kill count.
    if (mode_ == GameMode::Town && !encounter_.active && m.summoned == 0) {
        set_pword(0x7922 + town_id_ * 2, static_cast<int16_t>(pword(0x7922 + town_id_ * 2) + 1));
    }
    if (m.group < 200 && m.kill_flag < 10 && (m.group != 0 || m.kill_flag != 0)) set_sdf(m.group, m.kill_flag, 1);
    // FUN_10c0_5051 (Code25.c:2555-2589): temporary summons (1..99) do not satisfy
    // Type 3 slay jobs; only non-summoned creatures (summoned == 0) drop treasure.
    if (m.summoned == 0 || m.summoned >= 100) {
        for (int i = 0; i < 4; ++i) {
            const int off = 0x832f + i * 0xc;
            if (pword(off) == 3 && static_cast<uint16_t>(pword(off + 4)) == m.species) {
                text2(0x13, 0x48);
                set_pword(off + 4, -1);
            }
        }
    }
    if (m.summoned == 0 && m.species > 0 && m.species < 200) {
        drop_monster_treasure(m.x, m.y, tables_.monst_level[m.species] / 2,
                              tables_.monst_treasure[m.species], 0);
    }
    special_death(m);
}

// Town entry for a freshly loaded town (FUN_10d8_0107, Code28). In order:
//   * group 200..204 waits hidden until FUN_1090_4053 calls it;
//   * the time flag (start byte 5) with T = start bytes 10..11, event
//     FUN_10d0_54b8(T % 1000, T / 1000):
//       1 present only once the event has happened, 2 gone once it has,
//       3 turns hostile and becomes start byte 6 once it has,
//       4/5/6 present only while (age / 1000) % 3 + 4 equals the flag,
//       7 absent while today < stop day[T / 1000], 8 absent once today > it,
//       9 present only once the town's chop event has happened;
//   * the town empties of everyone not kept (hostiles once chopped, flag 9)
//     when it is chopped, when its kill count (party + 0x7922 + 2 * town)
//     passes the town's limit, or when one of a few towns' plot flags is set;
//   * a creature whose kill flag is set stays dead.
//   A town restored from its slot (Engine::restore_town_creatures) skips the
//   group and time-flag rules; the emptying and kill-flag rules apply to both.
void Engine::apply_creature_start_rules(std::vector<TownCreature>& creatures, const Town& town, bool restored) const {
    const bool chopped = town.chop_time > 0 && event_day_passed(town.chop_time, town.chop_key);
    std::vector<bool> kept(creatures.size(), false);
    for (size_t i = 0; i < creatures.size(); ++i) {
        auto& c = creatures[i];
        if (restored) {
            if (chopped && c.active && c.attitude % 2 == 1) kept[i] = true;
            continue;
        }
        if (c.group >= 200 && c.group < 205) c.active = false;
        const int day = c.monster_time % 1000, idx = c.monster_time / 1000;
        switch (c.time_flag) {
        case 1:
            if (!event_day_passed(day, idx)) c.active = false;
            break;
        case 2:
            if (event_day_passed(day, idx)) c.active = false;
            break;
        case 3:
            if (event_day_passed(day, idx)) {
                c.attitude = 1;
                c.species = c.alt_species;
            }
            break;
        case 4: case 5: case 6:
            if (static_cast<int>((party_age_ / 1000) % 3) + 4 == c.time_flag) c.time_flag = 0;
            else c.active = false;
            break;
        case 7:
            if (idx >= 0 && idx < 20 && current_day() < pword(0x84fd + idx * 2)) c.active = false;
            break;
        case 8:
            if (idx >= 0 && idx < 20 && pword(0x84fd + idx * 2) < current_day()) c.active = false;
            break;
        case 9:
            if (!chopped) c.active = false;
            else kept[i] = true;
            break;
        default:
            break;
        }
        if (chopped && c.active && c.attitude % 2 == 1) kept[i] = true;
    }

    auto f = [this](int off) { return pbyte(off) != 0; };
    const int t = town.id;
    const bool emptied = chopped || town.max_kills < pword(0x7922 + t * 2) ||
                         (t == 22 && f(0xc85)) || (t == 23 && f(0xc85)) || (t == 50 && f(0x281)) ||
                         (t == 52 && f(0x295)) || ((t == 46 || t == 90) && f(0x257) && f(0x259)) ||
                         (t == 36 && f(0x1f3));
    for (size_t i = 0; i < creatures.size(); ++i) {
        auto& c = creatures[i];
        if (emptied && !kept[i]) c.active = false;
        if (c.group != 0 && c.group < 200 && c.kill_flag < 10 && sdf(c.group, c.kill_flag) != 0) c.active = false;
    }
}

TownCreature* Engine::creature_by_start(int idx) {
    for (auto& c : active_creatures_) {
        if (c.start_idx == idx) return &c;
    }
    return nullptr;
}

// FUN_1070_3a53: sum of living PCs' levels.
int Engine::party_total_level() const {
    int sum = 0;
    for (const auto& pc : party_pcs_) {
        if (pc.main_status == 1) sum += pc.level;
    }
    return sum;
}

// FUN_1070_3fdd: sum of living PCs' Luck (skill 18).
int Engine::party_total_luck() const {
    int sum = 0;
    for (const auto& pc : party_pcs_) {
        if (pc.main_status == 1) sum += pc.skills[18];
    }
    return sum;
}

// FUN_1070_3afb (Code15.c:2346-2553): exact EXE monster treasure & item drop
// routine, using Data48 tables (0x1a98, 0x1ad4, 0x1b10, 0x1b3a, 0x1b9e) and
// Engine::random_item (FUN_1070_4025).
void Engine::drop_monster_treasure(int x, int y, int level, int treasure, int mode) {
    if (treasure < 0 || treasure > 4) return;
    if (mode_ != GameMode::Town) return;

    auto item_total_val = [](const ItemRecord& rec) -> int {
        const int16_t var = static_cast<int16_t>(rec[0] | (rec[1] << 8));
        if (var == 0) return 0;
        const int val = static_cast<int>(rec[13] | (rec[14] << 8));
        return rec[7] > 0 ? static_cast<int>(rec[7]) * val : val;
    };

    auto place_ground = [&](const ItemRecord& rec) {
        if (static_cast<int16_t>(rec[0] | (rec[1] << 8)) == 0) return;
        if (town_items_.size() >= 115) return;
        PcItem it = decode_item_record(rec.data());
        it.x = static_cast<uint8_t>(x);
        it.y = static_cast<uint8_t>(y);
        it.contained = false;
        it.property = false;
        town_items_.push_back(std::move(it));
    };

    // 1. Gold drop (b3d6c..b3e37)
    int gold = 0;
    if (treasure == 1) {
        gold = get_ran(2, 1, 7) + 1;
    } else {
        gold = (get_ran(1, 0, treasure * 6 + level * 2 + 10) + 5) * treasure;
    }
    const int plvl = party_total_level();
    if (plvl <= 12) ++gold;
    if (plvl <= 60 && gold > 2) gold += 2;
    if (gold > 3) {
        ItemRecord grec = master_item_record(0); // master item 0 = Gold
        grec[2] = static_cast<uint8_t>(gold & 0xff); // the amount is the word at bytes 2..3 (1070:3bdd)
        grec[3] = static_cast<uint8_t>((gold >> 8) & 0xff);
        const int r = get_ran(1, 1, 9);
        if ((treasure > 1 && r < 7) || (treasure == 1 && r < 5) || mode == 1 ||
            (r < 6 && plvl < 30) || treasure > 2) {
            place_ground(grec);
        }
    }

    // 2. Item drops (i = 0..4, b3e3f..b41cc)
    const int luck = party_total_luck();
    for (int i = 0; i < 5; ++i) {
        const int roll = get_ran(1, 0, 100);
        const int item_lvl = tables_.treasure_item_level[static_cast<size_t>(treasure * 6 + i)];
        const int chance = tables_.treasure_item_chance[static_cast<size_t>(treasure * 6 + i)];
        if (item_lvl < 0 || item_lvl > 4 || roll > chance + luck) continue;

        const int r1 = get_ran(1, 0, 9);
        const int base_v = tables_.treasure_val_base[static_cast<size_t>(item_lvl * 10 + r1)];
        const int r2 = get_ran(1, 0, 9);
        const int mult = tables_.treasure_val_mult[static_cast<size_t>(item_lvl * 10 + r2)];
        // The item's value must lie in min_val..max_val (1070:3cc1..3d32);
        // the 1-in-1001 jackpot makes the window 100..10000.
        int min_val = base_v;
        int max_val = ((luck / 3) + (treasure - 1) * 2 + level + base_v) * mult;
        if (get_ran(1, 0, 1000) == 500) {
            max_val = 10000;
            min_val = 100;
        }
        if (treasure == 1 && max_val > 100) {
            max_val = (get_ran(1, 0, 8) < 7) ? 100 : 0;
        }
        if (treasure == 2 && max_val > 200) {
            if (get_ran(1, 0, 8) < 6) max_val = 200;
        }

        ItemRecord rec = random_item(item_lvl);
        int val = item_total_val(rec);
        if (val < min_val || val > max_val) {
            rec = random_item(item_lvl);
            val = item_total_val(rec);
            if (val < min_val || val > max_val) {
                rec = random_item(item_lvl);
                val = item_total_val(rec);
                if (val > max_val) rec = {};
            }
        }
        if (mode == 0) {
            if (rec[17] == 1 && level < 2 && get_ran(1, 0, 5) < 3) rec = {};
            if (rec[17] == 1 && level == 2 && get_ran(1, 0, 5) < 2) rec = {};
            if (rec[10] == 14 && get_ran(1, 0, 5) < 3) rec = {};
        }
        if (mode == 1 && max_val >= 20) {
            for (int tries = 0; tries < 200; ++tries) {
                const int16_t v = static_cast<int16_t>(rec[0] | (rec[1] << 8));
                if (v != 0 && item_total_val(rec) <= max_val) break;
                rec = random_item(item_lvl);
            }
        }
        if (rec[10] == 14 && get_ran(1, 0, 2) == 1) rec = {};
        if (static_cast<int16_t>(rec[0] | (rec[1] << 8)) != 0) {
            for (int p = 0; p < 6; ++p) {
                const auto& pc = party_pcs_[static_cast<size_t>(p)];
                if (pc.main_status != 1) continue;
                const int lore = std::clamp<int>(pc.skills[13], 0, 20);
                if (get_ran(1, 0, 100) < tables_.id_odds[static_cast<size_t>(lore)]) {
                    rec[15] = 1; // auto-identified by Item Lore
                }
            }
            place_ground(rec);
        }
    }
}

// FUN_1008_38d6 (Code2.c:1554-1581): one-time help tip from string list 10
// (RT_STRING 3000 + tip). Respects party + 0x0c7c ("no instant help", unless
// tip1 >= 200) and persists per-tip flags at party + 0x7d1a + tip.
void Engine::show_help_tip(int tip1, int tip2) {
    const bool forced = (tip1 >= 200);
    if (forced) tip1 -= 200;
    if (tip1 < 0 || tip1 >= 120) return;
    if ((pbyte(0x0c7c) == 0 || forced) && pbyte(0x7d1a + tip1) == 0) {
        set_pbyte(0x7d1a + tip1, 1);
        std::string body = special_text(10, tip1);
        if (tip2 > 0) {
            const std::string s2 = special_text(10, tip2);
            if (!s2.empty()) body += (body.empty() ? "" : "\n\n") + s2;
        }
        if (!body.empty()) show_popup("Exile III Help", body);
    }
}

// FUN_10b0_87af: stat bonus table loaded from Data48 + 0x24c8 for Str(0)/Dex(1)/Int(2),
// plus trait 2 (+1 Int), an equipped ability-99 item in slots 0..15 (+1 Int), and trait 9 (+1 Str).
int Engine::pc_stat_bonus(int pc_idx, int stat) const {
    if (pc_idx < 0 || pc_idx >= 6 || stat < 0 || stat > 2) return 0;
    const auto& pc = party_pcs_[static_cast<size_t>(pc_idx)];
    int b = tables_.stat_bonus[static_cast<size_t>(std::clamp<int>(pc.skills[static_cast<size_t>(stat)], 0, 20))];
    if (stat == 2) {
        if (pc.traits[2]) ++b;
        // FUN_1070_0681(pc, 99) < 0x10: an equipped ability-99 item in slots 0..15.
        for (size_t i = 0; i < pc.items.size() && i < 16; ++i) {
            if (pc.items[i].equipped && pc.items[i].ability == 99) { ++b; break; }
        }
    }
    if (stat == 0 && pc.traits[9]) ++b;
    return b;
}

// FUN_10e0_0806: split the party so one PC goes on alone to (x, y).
// Non-selected PCs get main_status += 10 until rejoin_party() restores them.
void Engine::split_party(int x, int y, int solo_pc) {
    if (solo_pc < 0 || solo_pc >= 6 || party_pcs_[static_cast<size_t>(solo_pc)].main_status != 1) {
        solo_pc = selected_pc_;
    }
    set_pbyte(0xc64, 1);
    set_pbyte(0xc65, static_cast<uint8_t>(town_x_));
    set_pbyte(0xc66, static_cast<uint8_t>(town_y_));
    set_pbyte(0xc67, static_cast<uint8_t>(solo_pc));
    for (int i = 0; i < 6; ++i) {
        if (i != solo_pc) {
            party_pcs_[static_cast<size_t>(i)].main_status =
                static_cast<int16_t>(party_pcs_[static_cast<size_t>(i)].main_status + 10);
        }
    }
    selected_pc_ = solo_pc;
    move_party_in_town(x, y);
    log(party_pcs_[static_cast<size_t>(solo_pc)].name + " goes on alone.");
}

// FUN_10e0_0907: rejoin the split party at its saved point (party + 0xc65/0xc66).
void Engine::rejoin_party() {
    set_pbyte(0xc64, 0);
    for (int i = 0; i < 6; ++i) {
        if (party_pcs_[static_cast<size_t>(i)].main_status >= 10) {
            party_pcs_[static_cast<size_t>(i)].main_status =
                static_cast<int16_t>(party_pcs_[static_cast<size_t>(i)].main_status - 10);
        }
    }
    move_party_in_town(pbyte(0xc65), pbyte(0xc66));
    log("You rejoin your party.");
}

// FUN_1018_99f2(loc, n) -> FUN_1018_9a2b (Code4.c):
// Uses Data32 + 0x0736 (9x9 explosion pattern) filled with code = n + 0x32 (50 + n).
// Checks town 46 (24, 41) and town 23 slime craters (Data48 + 0x089c), masks
// cells by obscurity as the EXE does, then rolls get_ran(n, 1, 6) fire damage on
// living PCs and active creatures standing on any lit tile in the pattern.
// PCs take it untyped: FUN_10b0_9676's damage types aren't ported.
void Engine::area_blast(std::pair<int, int> loc, int amount) {
    const int code = amount + 0x32;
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
    std::array<uint8_t, 81> grid = tables_.blast_pattern;
    for (int r = 0; r < 9; ++r) {
        for (int c = 0; c < 9; ++c) {
            const size_t idx = static_cast<size_t>(r * 9 + c);
            if (grid[idx] == 0) continue;
            const int tx = loc.first + (r - 4);
            const int ty = loc.second + (c - 4);
            // 1018:9d1b: a cell whose line from the centre sums to exactly 5
            // obscurity (FUN_1080_0459 mode 0) is masked; effects then land
            // only on cells of obscurity < 5 (FUN_1080_0917).
            if (tx < 0 || ty < 0 || tx >= dim || ty >= dim ||
                sight_obscurity_sum(loc.first, loc.second, tx, ty) == 5 ||
                tables_.obscurity(current_tile(tx, ty)) >= 5) {
                grid[idx] = 0;
                continue;
            }
            grid[idx] = static_cast<uint8_t>(code);
            spawn_burst(tx, ty, 13, 250);
        }
    }
    if (sfx_enabled_) assets_.play_sound(kSfxFire);

    auto cell_code = [&](int x, int y) -> uint8_t {
        const int dr = x - loc.first + 4;
        const int dc = y - loc.second + 4;
        if (dr < 0 || dr >= 9 || dc < 0 || dc >= 9) return 0;
        return grid[static_cast<size_t>(dr * 9 + dc)];
    };

    for (int i = 0; i < 6; ++i) {
        if (party_pcs_[static_cast<size_t>(i)].main_status != 1) continue;
        const bool in_c = combat_mode_ && combat_pcs_[static_cast<size_t>(i)].placed;
        const int px = in_c ? combat_pcs_[static_cast<size_t>(i)].x : town_x_;
        const int py = in_c ? combat_pcs_[static_cast<size_t>(i)].y : town_y_;
        const uint8_t b = cell_code(px, py);
        if (b >= 0x32 && b < 0x50) {
            damage_pc(i, get_ran(b - 0x32, 1, 6), 1); // 1018:a118 fire
        } else if (b >= 0x5a && b < 0x78) {
            damage_pc(i, get_ran(b - 0x5a, 1, 6), 5); // 1018:a147 cold
        } else if (b >= 0x82 && b < 0xa0) {
            damage_pc(i, get_ran(b - 0x82, 1, 6), 3); // 1018:a176 magic
        }
    }
    for (auto& c : active_creatures_) {
        if (!c.active || c.species == 0) continue;
        const uint8_t b = cell_code(c.x, c.y);
        if (b >= 0x32 && b < 0x50) {
            int dmg = get_ran(b - 0x32, 1, 6);
            if (c.species < 200) {
                const uint8_t res = tables_.monst_fire_res[c.species];
                if (res >= 2) dmg = 0;
                else if (res == 1) dmg /= 2;
            }
            if (dmg > 0) {
                c.hp -= dmg;
                if (c.hp <= 0) { c.active = false; on_monster_killed(c); }
            }
        }
    }
}

// FUN_1090_03f3 (town branch, 1090:05c8..07de). Group g = get_ran(1, 0, 3)
// is rolled first. Nothing happens in town 28 while byte 0x1a4 < 7, in town
// 103 while byte 0xc8a is 0, if group g is empty (FUN_1090_0923), with more
// than 50 creatures (FUN_1090_03bb), or unless the town's kill count is below
// its limit. A spot is one of the 4 wandering locations (header + 0x14),
// rerolled while it lies within 4 squares of the party and inside the town
// rectangle (FUN_1080_0119 / FUN_1080_02e9). For each member i of the group:
// one try at spot + (get_ran(0..4) - 2, get_ran(0..4) - 2), placed if the
// square is free (FUN_1080_0cff); then two more rolls and, for g >= 2 and
// i == 0, a second copy; then two more and, for g == 3 and i == 1, a third.
// FUN_1090_3d56 places a creature hostile (attitude 3 for species 0x95..0x9a)
// in the first of 60 records that is free.
void Engine::spawn_town_wandering() {
    const int grp = get_ran(1, 0, 3);
    if (mode_ != GameMode::Town || encounter_.active) return;
    if (town_id_ == 28 && pbyte(0x1a4) < 7) return;
    if (town_id_ == 103 && pbyte(0xc8a) == 0) return;
    const auto* t = world_.town(town_id_);
    if (!t) return;
    const auto& group = t->wandering[static_cast<size_t>(grp)];
    if (group[0] == 0 && group[1] == 0 && group[2] == 0 && group[3] == 0) return;
    auto count_active = [this]() {
        int n = 0;
        for (const auto& c : active_creatures_) if (c.active && c.species != 0) ++n;
        return n;
    };
    if (count_active() > 50) return;
    if (pword(0x7922 + town_id_ * 2) >= t->max_kills) return;

    std::pair<int, int> spot;
    for (int tries = 0;; ++tries) { // the EXE loops until it finds one
        const auto& l = t->wandering_locs[static_cast<size_t>(get_ran(1, 0, 3))];
        spot = {l.first, l.second};
        const bool near = std::abs(spot.first - town_x_) < 5 && std::abs(spot.second - town_y_) < 5;
        if (!near || t->is_out_of_bounds(spot.first, spot.second) || tries >= 1000) break;
    }

    auto place = [&]() {
        const int x = static_cast<int8_t>(static_cast<uint8_t>(spot.first + get_ran(1, 0, 4) - 2));
        const int y = static_cast<int8_t>(static_cast<uint8_t>(spot.second + get_ran(1, 0, 4) - 2));
        return std::make_pair(x, y);
    };
    auto blocked = [&](std::pair<int, int> at) {
        const int dim = town_dim();
        if (at.first < 0 || at.second < 0 || at.first >= dim || at.second >= dim) return true;
        return tables_.is_impassable(current_tile(at.first, at.second)) || monster_at(at.first, at.second) != nullptr ||
               (at.first == town_x_ && at.second == town_y_);
    };
    auto add = [&](uint8_t sp, std::pair<int, int> at) {
        if (count_active() >= 60) return;
        TownCreature nc;
        nc.active = true;
        nc.species = sp;
        nc.attitude = (sp > 0x94 && sp < 0x9b) ? 3 : 1;
        nc.mobile = 1;
        nc.x = static_cast<uint8_t>(at.first);
        nc.y = static_cast<uint8_t>(at.second);
        nc.hp = nc.max_hp = tables_.monster_max_hp(sp);
        active_creatures_.push_back(nc);
    };
    for (int i = 0; i < 4; ++i) {
        const uint8_t sp = group[static_cast<size_t>(i)];
        if (sp == 0) continue;
        auto at = place();
        if (!blocked(at)) add(sp, at);
        at = place();
        if (grp >= 2 && i == 0 && !blocked(at)) add(sp, at);
        at = place();
        if (grp == 3 && i == 1 && !blocked(at)) add(sp, at);
    }
}

// ---------------------------------------------------------------------------
// Outdoor helpers
// ---------------------------------------------------------------------------

void Engine::text2(int l1, int i1, int l2, int i2) {
    std::string body;
    if (l1 > 0 && i1 > 0) body = special_text(l1, i1);
    if (l2 > 0 && i2 > 0) body += (body.empty() ? "" : "\n\n") + special_text(l2, i2);
    if (body.empty()) return;
    const auto* sec = world_.sector(out_x_ / OutdoorSector::kSize, out_y_ / OutdoorSector::kSize);
    std::string title = sec && !sec->name.empty() ? sec->name : "Exile III";
    if (encounter_.active) title = encounter_.title;
    else if (mode_ == GameMode::Town) title = town_name(town_id_);
    show_popup(title, body);
}

// FUN_10c0_443a: a one-time fight. If flag_off >= 0 and the flag is set it does
// nothing; otherwise it sets the flag to 20, and if the party's sector has a
// special with id `code` (the 50..59 markers), shows the text and starts a
// fight with the sector's special encounter group `group` at that spot.
void Engine::outdoor_ambush(int sector, int l1, int i1, int l2, int i2, int group, int flag_off, int code) {
    if (flag_off >= 0) {
        if (pbyte(flag_off) != 0) return;
        set_pbyte(flag_off, specials::kDisabledFlag);
    }
    const auto* s = world_.sector(sector % OutdoorSector::kGridWidth, sector / OutdoorSector::kGridWidth);
    if (!s || group < 0 || group >= 4) return;
    for (size_t i = 0; i < s->special_ids.size(); ++i) {
        if (s->special_ids[i] != code) continue;
        text2(l1, i1, l2, i2);
        begin_fight(s->special_groups[static_cast<size_t>(group)], -1, s->name.empty() ? "Ambush" : s->name);
        return;
    }
}

// The EXE's 96x96 outdoor view: top-left sector (party + 0x12e2/0x12e3). The
// engine keeps the loaded save's corner while the party stays inside it.
std::pair<int, int> Engine::outdoor_view_corner() const {
    int cx = std::clamp(static_cast<int>(base_out_c_x_), 0, OutdoorSector::kGridWidth - 2);
    int cy = std::clamp(static_cast<int>(base_out_c_y_), 0, OutdoorSector::kGridHeight - 2);
    if (out_x_ < cx * 48 || out_x_ >= cx * 48 + 96) cx = std::clamp(out_x_ / 48, 0, OutdoorSector::kGridWidth - 2);
    if (out_y_ < cy * 48 || out_y_ >= cy * 48 + 96) cy = std::clamp(out_y_ / 48, 0, OutdoorSector::kGridHeight - 2);
    return {cx, cy};
}

void Engine::move_in_outdoor_view(int x, int y) {
    const auto [cx, cy] = outdoor_view_corner();
    out_x_ = cx * OutdoorSector::kSize + x;
    out_y_ = cy * OutdoorSector::kSize + y;
    update_outdoor_view_corner();
    update_explored();
}

uint8_t Engine::outdoor_view_tile(int x, int y) const {
    const auto [cx, cy] = outdoor_view_corner();
    return world_.world_outdoor_tile(cx * OutdoorSector::kSize + x, cy * OutdoorSector::kSize + y);
}

void Engine::set_outdoor_view_tile(int x, int y, uint8_t t) {
    if (x < 0 || y < 0 || x >= 2 * OutdoorSector::kSize || y >= 2 * OutdoorSector::kSize) return;
    const auto [cx, cy] = outdoor_view_corner();
    world_.set_world_outdoor_tile(cx * OutdoorSector::kSize + x, cy * OutdoorSector::kSize + y, t);
}

// Living PCs with trait byte `trait` set (party + 0x70c + trait).
int Engine::count_pcs_with_trait(int trait) const {
    int n = 0;
    for (const auto& pc : party_pcs_) {
        if (pc.main_status == 1 && trait >= 0 && trait < static_cast<int>(pc.traits.size()) && pc.traits[static_cast<size_t>(trait)] > 0) ++n;
    }
    return n;
}

// Raises one status of a living PC, capped at 8 as in the EXE.
// FUN_10b0_183a(pc, amount): disease. A roll get_ran(1, 0, 100) under twice
// the PC's level takes 2 off ("saved" at nothing left); an equipped
// ability-0x4d item takes 1; trait 13 as for poison. Status 7 += amount
// (at most 8), "diseased", sound 0x42, help tip 29.
void Engine::disease_pc(int pc_idx, int amount) {
    if (pc_idx < 0 || pc_idx >= 6) return;
    auto& pc = party_pcs_[static_cast<size_t>(pc_idx)];
    if (pc.main_status != 1) return;
    if (get_ran(1, 0, 100) < pc.level * 2) amount -= 2;
    if (amount < 1) {
        log("  " + pc.name + " saved.");
        return;
    }
    if (has_equipped_ability(pc_idx, 0x4d)) --amount;
    if (pc.traits[13] == 1 && amount > 1) ++amount;
    if (pc.traits[13] == 1 && amount == 1 && get_ran(1, 0, 1) == 0) amount = 2;
    pc.status[7] = static_cast<int16_t>(std::min(8, pc.status[7] + amount));
    log("  " + pc.name + " diseased.");
    if (sfx_enabled_) assets_.play_sound(0x42);
    show_help_tip(0x1d, 0);
}

// FUN_10b0_24b3(pc, amount): experience -= amount (not below 0), "drained".
void Engine::drain_pc(int pc_idx, int amount) {
    if (pc_idx < 0 || pc_idx >= 6) return;
    auto& pc = party_pcs_[static_cast<size_t>(pc_idx)];
    if (pc.main_status != 1) return;
    pc.experience = static_cast<int16_t>(std::max(0, pc.experience - amount));
    log("  " + pc.name + " drained.");
}

// FUN_10b0_1bec(pc, amount): slow. Holding the Anama ring (special item 39,
// party word 0x5a) or being an Anama member (party byte 0xac == 3) each turns
// it aside 1 time in 3 ("Your Anama ring glows."). Status 3 -= amount (not
// below -8), "slowed", help tip 35.
void Engine::slow_pc(int pc_idx, int amount) {
    if (pc_idx < 0 || pc_idx >= 6) return;
    auto& pc = party_pcs_[static_cast<size_t>(pc_idx)];
    if (pc.main_status != 1) return;
    if (pword(0x5a) > 0 && get_ran(1, 0, 2) == 0) { log("Your Anama ring glows."); return; }
    if (pbyte(0xac) == 3 && get_ran(1, 0, 2) == 0) { log("Your Anama ring glows."); return; }
    pc.status[3] = static_cast<int16_t>(std::max(-8, pc.status[3] - amount));
    log("  " + pc.name + " slowed.");
    show_help_tip(0x23, 0);
}

// FUN_10b0_1d03(pc, amount): status 6 (webs) += amount (at most 8), "webbed",
// sound 0x11, help tip 31.
void Engine::web_pc(int pc_idx, int amount) {
    if (pc_idx < 0 || pc_idx >= 6) return;
    auto& pc = party_pcs_[static_cast<size_t>(pc_idx)];
    if (pc.main_status != 1) return;
    pc.status[6] = static_cast<int16_t>(std::min(8, pc.status[6] + amount));
    log("  " + pc.name + " webbed.");
    if (sfx_enabled_) assets_.play_sound(0x11);
    show_help_tip(0x1f, 0);
}

// FUN_10b0_19dd(pc, amount, which, mod): sleep (which 11) or paralysis (12).
// Sleep: an equipped ability-0x76 item prevents it; an ability-0x78 or 0x7f
// item takes 2 off. Paralysis: an ability-0x78 item prevents it. Either is
// resisted if get_ran(1, 0, 100) + mod < level * 2 + 30; sleep also by trait
// 8 or a negative status 11. Otherwise status[which] = amount ("falls asleep" /
// "paralyzed", sound 0x60 / 0x5a, help tip 30 / 32), else "resisted".
void Engine::sleep_or_paralyze_pc(int pc_idx, int amount, int which, int mod) {
    if (pc_idx < 0 || pc_idx >= 6) return;
    auto& pc = party_pcs_[static_cast<size_t>(pc_idx)];
    if (pc.main_status != 1 || amount == 0) return;
    if (which == 11) {
        if (has_equipped_ability(pc_idx, 0x76)) amount = -1;
        if (has_equipped_ability(pc_idx, 0x78) || has_equipped_ability(pc_idx, 0x7f)) amount -= 2;
    }
    if (which == 12 && has_equipped_ability(pc_idx, 0x78)) amount = -1;
    if (get_ran(1, 0, 100) + mod < pc.level * 2 + 30) amount = -1;
    if (which == 11 && (static_cast<int8_t>(pc.traits[8]) > 0 || pc.status[11] < 0)) amount = -1;
    if (amount < 1) {
        log("  " + pc.name + " resisted.");
        return;
    }
    pc.status[static_cast<size_t>(which)] = static_cast<int16_t>(amount);
    log("  " + pc.name + (which == 11 ? " falls asleep." : " paralyzed."));
    if (sfx_enabled_) assets_.play_sound(which == 11 ? 0x60 : 0x5a);
    show_help_tip(which == 11 ? 0x1e : 0x20, 0);
}

// FUN_10b0_1de3(pc, amount): acid. An equipped ability-0x7a item: "resists
// acid". Otherwise status 13 += amount, "covered with acid!", sound 0x2a.
void Engine::acid_pc(int pc_idx, int amount) {
    if (pc_idx < 0 || pc_idx >= 6) return;
    auto& pc = party_pcs_[static_cast<size_t>(pc_idx)];
    if (pc.main_status != 1) return;
    if (has_equipped_ability(pc_idx, 0x7a)) {
        log("  " + pc.name + " resists acid.");
        return;
    }
    pc.status[13] = static_cast<int16_t>(pc.status[13] + amount);
    log("  " + pc.name + " covered with acid!");
    if (sfx_enabled_) assets_.play_sound(0x2a);
}

// FUN_10b0_1606(pc, amount): curse. Status 1 -= amount (not below -8),
// "%s cursed.".
void Engine::curse_pc(int pc_idx, int amount) {
    if (pc_idx < 0 || pc_idx >= 6) return;
    auto& pc = party_pcs_[static_cast<size_t>(pc_idx)];
    if (pc.main_status != 1) return;
    pc.status[1] = static_cast<int16_t>(std::max(-8, pc.status[1] - amount));
    log("  " + pc.name + " cursed.");
}

// FUN_10b0_933f(pc, amount): poison a living PC. An equipped ability-1 item
// takes off its word at bytes 2..3 + 1, ability 0x4d and 0x7f items 1 each;
// trait 13 adds 1 to an amount over 1 and makes 1 into 2 half the time
// (get_ran(1, 0, 1) == 0). Anything left: status 2 += amount (at most 8),
// "%s poisoned.", help tip 33.
void Engine::poison_pc(int pc_idx, int amount) {
    if (pc_idx < 0 || pc_idx >= 6) return;
    auto& pc = party_pcs_[static_cast<size_t>(pc_idx)];
    if (pc.main_status != 1) return;
    for (const auto& it : pc.items) {
        if (it.variety != 0 && it.equipped && it.ability == 1) {
            amount -= static_cast<int16_t>(it.raw[2] | (it.raw[3] << 8)) + 1;
            break;
        }
    }
    if (has_equipped_ability(pc_idx, 0x4d)) --amount;
    if (has_equipped_ability(pc_idx, 0x7f)) --amount;
    if (pc.traits[13] == 1 && amount > 1) ++amount;
    if (pc.traits[13] == 1 && amount == 1 && get_ran(1, 0, 1) == 0) amount = 2;
    if (amount <= 0) return;
    pc.status[2] = static_cast<int16_t>(std::min(8, pc.status[2] + amount));
    log("  " + pc.name + " poisoned.");
    if (sfx_enabled_) assets_.play_sound(0x11);
    show_help_tip(0x21, 0);
}

// FUN_1070_0681: true if the PC has an equipped item with this ability.
bool Engine::has_equipped_ability(int pc_idx, int ability) const {
    if (pc_idx < 0 || pc_idx >= 6) return false;
    for (const auto& it : party_pcs_[static_cast<size_t>(pc_idx)].items) {
        if (it.variety != 0 && it.equipped && it.ability == ability) return true;
    }
    return false;
}

// FUN_10b0_16e6(pc, amount): dumbfound a living PC. Roll get_ran(1, 0, 90),
// 10 less with an equipped ability-75 item ("Ring of Will glows."); a roll
// under the PC's level takes 2 off the amount. Nothing left: "saved";
// otherwise status 9 += amount (at most 8), sound 0x43, help tip 28.
void Engine::dumbfound_pc(int pc_idx, int amount) {
    if (pc_idx < 0 || pc_idx >= 6) return;
    auto& pc = party_pcs_[static_cast<size_t>(pc_idx)];
    if (pc.main_status != 1) return;
    int r = get_ran(1, 0, 90);
    if (has_equipped_ability(pc_idx, 75)) {
        log("  Ring of Will glows.");
        r -= 10;
    }
    if (r < pc.level) amount -= 2;
    if (amount < 1) {
        log("  " + pc.name + " saved.");
        return;
    }
    pc.status[9] = static_cast<int16_t>(std::min(8, pc.status[9] + amount));
    log("  " + pc.name + " dumbfounded.");
    if (sfx_enabled_) assets_.play_sound(0x43);
    show_help_tip(0x1c, 0);
}

void Engine::pc_add_status(int pc_idx, int status, int amount) {
    if (pc_idx < 0 || pc_idx >= 6 || status < 0 || status >= 15) return;
    auto& pc = party_pcs_[static_cast<size_t>(pc_idx)];
    if (pc.main_status != 1 || amount <= 0) return;
    auto& v = pc.status[static_cast<size_t>(status)];
    v = static_cast<int16_t>(std::min(8, v + amount));
    log(pc.name + (status == 7 ? " is diseased." : status == 9 ? " is dumbfounded." : " is affected."));
}

// A handler that returns 0 refuses the move onto its square (the dispatcher's
// caller keeps the party where it was).
void Engine::block_outdoor_move() {
    if (prev_out_pos_.first < 0) return;
    if (encounter_.active) { // a fight already started from this square: come back to the previous one
        encounter_.return_x = prev_out_pos_.first;
        encounter_.return_y = prev_out_pos_.second;
        return;
    }
    if (mode_ != GameMode::Outdoors) return;
    out_x_ = prev_out_pos_.first;
    out_y_ = prev_out_pos_.second;
    update_explored();
}

// FUN_1090_03f3 places one of the sector's wandering groups near the party;
// here the party fights it straight away.
void Engine::spawn_wandering_group(int sector) {
    const auto* s = world_.sector(sector % OutdoorSector::kGridWidth, sector / OutdoorSector::kGridWidth);
    if (!s) return;
    std::vector<size_t> choices;
    for (size_t i = 0; i < s->wandering.size(); ++i) {
        if (s->wandering[i].lead_species() != 0) choices.push_back(i);
    }
    if (choices.empty()) return;
    begin_fight(s->wandering[choices[rng_() % choices.size()]], -1, s->name.empty() ? "Ambush" : s->name);
}

// FUN_1020_0082(type, first, last, level, title) and the stock it builds
// (FUN_1020_0ebe). Types 0..2 sell master items shop_items[first..last],
// type 4 food records first..last, types 5..9 the five ten-item lists the
// party record keeps at + 0x6ccc (refilled by restock_merchants). Buying from
// one of those lists empties the slot (FUN_1020_06d9 zeroes its variety).
// An item's cost is its value, times its charges if it has any; the price is
// cost * mult[level] / 10. In towns 0..19 the level rises by town % 4 (the
// plague stages), except for types 5..9. Types 10 and 11 sell mage and
// priest spells (Data48 tables, FUN_1098_9084 / 92f9) in the spell shop
// screen; type 12 sells alchemy recipes (FUN_1098_94de). Type 3 (healer) is
// still the engine's own.
void Engine::exe_shop(int type, int first, int last, int level, const std::string& title) {
    const int raw_level = level;
    const bool in_town = mode_ == GameMode::Town && !encounter_.active;
    if (in_town && town_id_ < 20 && (type < 5 || type > 9)) level += town_id_ % 4;
    level = std::clamp(level, 0, 6);
    const int64_t mult = tables_.shop_price_mult[static_cast<size_t>(level)];

    if (type == 10 || type == 11) {
        const bool priest = type == 11;
        open_spell_shop(priest, title);
        spell_shop_.offers.clear();
        spell_shop_.prices.clear();
        spell_shop_.exe = true;
        const auto& cat = priest ? spells_.priest_spells : spells_.mage_spells;
        const int n = priest ? 39 : 38;
        for (int i = std::max(0, first); i <= last && i < n; ++i) {
            const int id = priest ? tables_.priest_shop_spell[static_cast<size_t>(i)] : tables_.mage_shop_spell[static_cast<size_t>(i)];
            const int cost = priest ? tables_.priest_shop_cost[static_cast<size_t>(i)] : tables_.mage_shop_cost[static_cast<size_t>(i)];
            const auto it = std::find_if(cat.begin(), cat.end(), [id](const SpellDef& s) { return s.id == id; });
            if (it == cat.end()) continue;
            spell_shop_.offers.push_back(*it);
            spell_shop_.prices.push_back(static_cast<int>(std::max<int64_t>(0, cost * mult / 10)));
        }
        return;
    }

    open_shop(-1, title);
    shop_.exe_type = type;
    shop_.exe_level = raw_level;
    shop_.stock.clear();
    auto add = [this, mult](PcItem it, int cost, int food) {
        if (shop_.stock.size() >= 30) return;
        shop_.prices.push_back(static_cast<uint32_t>(std::max<int64_t>(0, cost * mult / 10)));
        shop_.food.push_back(food);
        shop_.recipe.push_back(-1);
        shop_.healer_code.push_back(0);
        shop_.merchant_slot.push_back(-1);
        shop_.stock.push_back(std::move(it));
    };
    auto item_cost = [](const PcItem& it) { return it.charges > 0 ? it.charges * it.value : it.value; };

    if (type >= 0 && type <= 2) {
        for (int i = std::max(0, first); i <= last && static_cast<size_t>(i) < tables_.shop_items.size(); ++i) {
            const int id = tables_.shop_items[static_cast<size_t>(i)];
            if (id <= 0 || static_cast<size_t>(id) >= tables_.master_items.size()) continue;
            PcItem it = make_pc_item(id);
            add(it, item_cost(it), 0);
        }
    } else if (type == 3) {
        // FUN_1020_0ebe case 3 (Code5.c:503-557): services 700..708 for the
        // selected PC, priced from Data48 + 0x0a7e scaled by shop_price_mult.
        const auto& pc = party_pcs_[static_cast<size_t>(std::clamp(selected_pc_, 0, 5))];
        auto add_heal = [&](int code, const char* label, size_t price_idx) {
            PcItem it;
            it.variety = 7;
            it.full_name = label;
            it.value = static_cast<uint16_t>(tables_.healer_prices[price_idx]);
            it.graphic_num = 18;
            add(it, tables_.healer_prices[price_idx], 0);
            if (!shop_.healer_code.empty()) shop_.healer_code.back() = code;
        };
        if (pc.cur_health < pc.max_health) add_heal(700, "Heal Damage", 0);
        if (pc.status[2] > 0) add_heal(701, "Cure Poison", 1);
        if (pc.status[7] > 0) add_heal(702, "Cure Disease", 2);
        if (pc.status[12] > 0) add_heal(703, "Cure Paralysis", 3);
        if (pc.status[9] > 0) add_heal(708, "Cure Dumbfounding", 8);
        bool has_cursed = false;
        for (const auto& it : pc.items) {
            if (it.equipped && (it.ability == 14 || it.ability == 95)) { has_cursed = true; break; }
        }
        if (has_cursed) add_heal(704, "Uncurse Items", 4);
        if (pc.main_status == 4) add_heal(705, "Cure Stoned Character", 5);
        if (pc.main_status == 2) add_heal(706, "Raise Dead", 6);
        if (pc.main_status == 3) add_heal(707, "Resurrection", 7);
    } else if (type == 12) {
        for (int i = std::max(0, first); i <= last && i < 17; ++i) {
            PcItem it;
            it.variety = 21;
            it.full_name = "Recipe: " + (static_cast<size_t>(i) < tables_.alchemy_names.size() ? tables_.alchemy_names[static_cast<size_t>(i)] : std::to_string(i));
            it.value = static_cast<uint16_t>(tables_.alchemy_cost[static_cast<size_t>(i)]);
            it.graphic_num = 20;
            add(it, tables_.alchemy_cost[static_cast<size_t>(i)], 0);
            shop_.recipe.back() = i;
        }
    } else if (type == 4) {
        for (int i = std::max(0, first); i <= last && static_cast<size_t>(i) < tables_.shop_food.size(); ++i) {
            const auto& f = tables_.shop_food[static_cast<size_t>(i)];
            PcItem it;
            it.variety = 11;
            it.full_name = f.name + " (" + std::to_string(f.food) + " food)";
            it.value = static_cast<uint16_t>(f.value);
            it.graphic_num = f.graphic_num;
            add(it, f.value, f.food);
        }
    } else if (type >= 5 && type <= 9) {
        for (int i = 0; i < 10; ++i) {
            const int off = 0x6ccc + (type - 5) * 0x276 + i * 63;
            if (off + 63 > static_cast<int>(party_rec_.size())) break;
            const uint8_t* ip = party_rec_.data() + off;
            if ((ip[0] | (ip[1] << 8)) == 0) continue;
            PcItem it = decode_item_record(ip);
            it.identified = true; // FUN_1070_41a4 marks the stock identified
            const size_t before = shop_.stock.size();
            add(it, item_cost(it), 0);
            if (shop_.stock.size() > before) shop_.merchant_slot.back() = off;
        }
        if (shop_.stock.empty()) log("The merchant has nothing to sell right now.");
    }
}

// FUN_1048_004f(times, lo, hi): the sum of `times` rolls of lo + rand() % (hi - lo + 1).
int Engine::get_ran(int times, int lo, int hi) {
    const int span = hi - lo + 1;
    if (span == 0) return 0;
    int sum = 0;
    for (int i = 0; i < times; ++i) sum += lo + static_cast<int>(rng_() & 0x7fff) % span;
    return sum;
}

// FUN_1068_0045(id): master item `id` (Data38, 59 bytes) as a 63-byte item
// record, converted by FUN_1068_0886; ids outside 0..414 give the blank
// record at DS:0x1812 (all zero). Bytes 0..15 copy over, 16 and 18 are 0,
// 17/19/20 take master bytes 16/17/18, 21..22 the word at DS:0x194e, and the
// two names move from 19/44 to 23/48.
Engine::ItemRecord Engine::master_item_record(int id) const {
    ItemRecord r{};
    if (id < 0 || id >= 0x19f || static_cast<size_t>(id) >= tables_.master_items.size()) return r;
    const auto& m = tables_.master_items[static_cast<size_t>(id)].raw59;
    std::memcpy(r.data(), m.data(), 16);
    r[17] = m[16];
    r[19] = m[17];
    r[20] = m[18];
    r[21] = static_cast<uint8_t>(tables_.item_loc_word & 0xff);
    r[22] = static_cast<uint8_t>(tables_.item_loc_word >> 8);
    for (size_t i = 0; i < 25 && m[19 + i] != 0; ++i) r[23 + i] = m[19 + i];
    for (size_t i = 0; i < 15 && m[44 + i] != 0; ++i) r[48 + i] = m[44 + i];
    return r;
}

// FUN_1070_4025(level): a random item of treasure level `level`. The picker
// comes from Data48 + 0x1c02[get_ran(0..41) (+3 at level >= 3, +3 more at
// level 4)]; each picker (Code14, FUN_1068_00cb..0817) chooses a master item
// and may adjust it. Byte 2 is the item level, 7 the charges, 9 the graphic.
Engine::ItemRecord Engine::random_item(int level) {
    const auto& t = tables_;
    const int l = level;
    auto pick = [this](const auto& table, int lo, int hi) {
        const int i = get_ran(1, lo, hi);
        return (i >= 0 && static_cast<size_t>(i) < table.size()) ? table[static_cast<size_t>(i)] : int16_t{-1};
    };
    auto set_variety = [](ItemRecord& r, int v) { r[0] = static_cast<uint8_t>(v & 0xff); r[1] = static_cast<uint8_t>((v >> 8) & 0xff); };
    auto variety = [](const ItemRecord& r) { return static_cast<int16_t>(r[0] | (r[1] << 8)); };
    auto add_byte = [](ItemRecord& r, size_t at, int v) { r[at] = static_cast<uint8_t>(r[at] + v); };

    int r0 = get_ran(1, 0, 0x29);
    if (l > 2) r0 += 3;
    if (l == 4) r0 += 3;
    const int kind = (r0 >= 0 && static_cast<size_t>(r0) < t.item_gen_kind.size()) ? t.item_gen_kind[static_cast<size_t>(r0)] : 0;

    ItemRecord rec{}; // the default case leaves only variety 0 (and value 0, below)
    switch (kind) {
    case 1: { // FUN_1068_00cb: food (master item 1), only one time in three
        rec = master_item_record(1);
        add_byte(rec, 9, get_ran(1, 0, 2));
        const int food = get_ran(1, 5, 10);
        rec[2] = static_cast<uint8_t>(food & 0xff);
        rec[3] = static_cast<uint8_t>((food >> 8) & 0xff);
        if (get_ran(1, 0, 2) != 1) set_variety(rec, 0);
        break;
    }
    case 2: // FUN_1068_014a
        if (l != 0) {
            const int id = get_ran(1, 0, 0x32) == 2 ? get_ran(1, 0, 7) + 0x18a : get_ran(1, (l - 1) * 16 + 0x23, 0x62);
            rec = master_item_record(id);
        }
        break;
    case 3: // FUN_1068_01e3
        if (l != 0) rec = master_item_record(get_ran(1, (l - 1) * 5 + 0x7c, 0x8e));
        break;
    case 4: // FUN_1068_0395
        rec = master_item_record(get_ran(1, 0, 100) < (4 - l) * 20 ? get_ran(1, 0x8f, 0x9d) : get_ran(1, 0xf7, 0xff));
        break;
    case 5: // FUN_1068_0258
        rec = master_item_record(pick(t.item_gen_t5, l * 2, 15));
        break;
    case 6: { // FUN_1068_055f
        const int id = get_ran(1, 0, 100) < (4 - l) * 20 ? get_ran(1, 100, 0x79) : get_ran(1, 0x11e, 0x127);
        rec = master_item_record(id);
        if (variety(rec) != 4 && variety(rec) != 0x17 && rec[10] != 0x41) add_byte(rec, 7, get_ran(1, 0, l) - 1);
        break;
    }
    case 7: { // FUN_1068_03f7
        const int id = get_ran(1, 0, 0x50) < (4 - l) * 20 ? pick(t.item_gen_t7, 0, 16) : get_ran(1, 0x100, 0x11d);
        rec = master_item_record(id);
        if (get_ran(1, 0, 6) <= l) add_byte(rec, 7, 1);
        if (get_ran(1, 0, 10) <= l) add_byte(rec, 7, 1);
        add_byte(rec, 9, get_ran(1, 0, 2));
        break;
    }
    case 8: { // FUN_1068_04d6
        int id = get_ran(1, 0xb4, 0xd8);
        if (get_ran(1, 0, 0x50) < (4 - l) * 20) id = pick(t.item_gen_t8, 0, 0x16);
        rec = master_item_record(id);
        break;
    }
    case 9: { // FUN_1068_069c
        const int id = get_ran(1, 0, 12) == 4 ? get_ran(1, 0, 1) + 0x176 : get_ran(1, 0x128, 0x132);
        rec = master_item_record(id);
        add_byte(rec, 7, get_ran(1, -1, l));
        break;
    }
    case 10: { // FUN_1068_072c
        int id;
        if (get_ran(1, 0, 0x55) < (4 - l) * 20) {
            id = pick(t.item_gen_t10, 0, 14);
        } else {
            id = get_ran(1, 0x141, 0x14c);
            if (id < 0x147 && get_ran(1, 0, 7) <= l) id -= 7;
            if (id < 0x147 && get_ran(1, 0, 8) <= l) id -= 7;
        }
        rec = master_item_record(id);
        add_byte(rec, 9, get_ran(1, 0, 2));
        break;
    }
    case 11: // FUN_1068_0817
        rec = master_item_record(pick(t.item_gen_t11, 0, 0x17));
        break;
    case 12: { // FUN_1068_0600
        int n = get_ran(1, 0, 3);
        if (n < 3 && l >= 3) ++n;
        if (n < 3 && l == 4) ++n;
        rec = master_item_record(0xb0 + n);
        if (get_ran(1, 0, 6) <= l) add_byte(rec, 7, 1);
        if (get_ran(1, 0, 10) <= l) add_byte(rec, 7, 1);
        break;
    }
    case 13: // FUN_1068_02b9
        rec = master_item_record(pick(t.item_gen_t13, l * 2, 15 - (4 - l)));
        break;
    case 14: // FUN_1068_0327
        rec = master_item_record(pick(t.item_gen_t14, l * 2, 14 - (4 - l)));
        break;
    default:
        break;
    }
    if (variety(rec) == 0) { rec[13] = 0; rec[14] = 0; }
    return rec;
}

// FUN_1070_41a4: refill the five ten-item merchant lists at party record +
// 0x6ccc + list * 0x276. Slot i gets a random item of level Data48 +
// 0x1c62[i] (1,1,1,1,2,2,2,3,3,4); gold (variety 3) and food (11) become
// the blank record, and every slot is marked identified (byte 15 = 1).
void Engine::restock_merchants() {
    for (int list = 0; list < 5; ++list) {
        for (int slot = 0; slot < 10; ++slot) {
            ItemRecord rec = random_item(tables_.restock_level[static_cast<size_t>(slot)]);
            const int v = static_cast<int16_t>(rec[0] | (rec[1] << 8));
            if (v == 3 || v == 11) rec = master_item_record(-1);
            rec[15] = 1;
            std::memcpy(party_rec_.data() + 0x6ccc + list * 0x276 + slot * 63, rec.data(), rec.size());
        }
    }
}

namespace {
// FUN_1080_0000: whole-number distance between two sectors (x low byte, y high byte).
int sector_distance(uint16_t a, uint16_t b) {
    const int dx = static_cast<int8_t>(a & 0xff) - static_cast<int8_t>(b & 0xff);
    const int dy = static_cast<int8_t>(a >> 8) - static_cast<int8_t>(b >> 8);
    return static_cast<int>(std::sqrt(static_cast<double>(dx * dx + dy * dy)));
}
constexpr int kJobOffers = 0x835f;  // 6 boards x 4 offers x 12 bytes
constexpr int kActiveJobs = 0x832f; // the party's 4 jobs, 12 bytes each
constexpr int kJobBanned = 0x847f;  // 6 bytes: 1 = on probation at that board
} // namespace

// FUN_1008_3c91: new offers on the six job boards, run with every restock.
// Each board has four 12-byte slots at party record + 0x835f + board * 0x30 +
// slot * 0xc: +0 job type (0 = none), +4 a type-specific value, +6 the time
// allowed in days, +8 the destination (0..39), +10 the board. A destination
// with no town (Data33 word < 0) or in the board's own sector gets type 0.
void Engine::generate_job_offers() {
    auto dist = sector_distance;
    for (int board = 0; board < 6; ++board) {
        for (int slot = 0; slot < 4; ++slot) {
            const int off = 0x835f + board * 0x30 + slot * 0xc;
            int type = get_ran(1, 0, 5);
            const int dest = get_ran(1, 0, 0x27);
            if (tables_.job_dest_town[static_cast<size_t>(dest)] < 0) type = 0;
            set_pword(off + 8, static_cast<int16_t>(dest));
            set_pword(off + 10, static_cast<int16_t>(board));
            const int d = dist(tables_.job_board_sector[static_cast<size_t>(board)],
                               tables_.job_dest_sector[static_cast<size_t>(dest)]);
            if (d == 0) type = 0;
            set_pword(off, static_cast<int16_t>(type));
            int reward = 0;
            switch (type) {
            case 1: reward = get_ran(1, 0, 3) + (d + 1) * 3; break;
            case 2:
                set_pword(off + 4, static_cast<int16_t>(get_ran(1, 0, 9)));
                reward = get_ran(1, 0, 4) + (d + 1) * 3;
                break;
            case 3:
                set_pword(off + 4, static_cast<int16_t>(get_ran(1, 0, 1) == 0 ? get_ran(1, 0x3a, 0x58) : get_ran(1, 0x73, 0x89)));
                reward = get_ran(2, 1, 6) + (d + 1) * 5 + 10;
                break;
            case 4: case 5:
                set_pword(off + 4, static_cast<int16_t>(get_ran(1, 10, 15)));
                reward = get_ran(1, 0, 1) + d;
                break;
            default: continue; // type 0 leaves +4 and +6 as they were
            }
            set_pword(off + 6, static_cast<int16_t>(reward));
        }
    }
}

// FUN_10d0_2540: the text of a 12-byte job record at party offset `off` (an
// offer when `active` is false, one of the party's jobs when true) and its pay,
// which depends only on the type and the distance in sectors from the board to
// the destination. The time is "within N days" on an offer and "by Day N" on a
// job taken (FUN_1008_3e97 adds the day to it).
std::string Engine::job_text(int off, bool active, int* reward) const {
    const int type = pword(off), value = pword(off + 4), time = pword(off + 6);
    const int dest = std::clamp<int>(pword(off + 8), 0, 39), board = std::clamp<int>(pword(off + 10), 0, 5);
    auto str = [this](int list, int idx) {
        return format_exile_text(ne_.get_string_or(static_cast<uint16_t>(specials::text_id(list, idx))));
    };
    auto fmt = [](const char* f, auto... args) {
        char buf[512];
        std::snprintf(buf, sizeof(buf), f, args...);
        return std::string(buf);
    };
    int pay = 0;
    std::string out;
    if (type > 0 && type <= 5) {
        const std::string who = str(19, dest + 1);
        const std::string when = fmt(active ? "by Day %d" : "within %d days", time);
        const char* lead = active ? "You must" : "We need someone to";
        const int d = sector_distance(tables_.job_board_sector[static_cast<size_t>(board)],
                                      tables_.job_dest_sector[static_cast<size_t>(dest)]);
        switch (type) {
        case 1:
            pay = d * 60 + 60;
            out = fmt("Message: %s an important message to %s %s. Pay is %d gold.",
                      active ? "You must convey" : "We need someone to convey", who.c_str(), when.c_str(), pay);
            break;
        case 2:
            pay = d * 70 + 75;
            out = fmt("Delivery: %s deliver %s to %s %s. Pay is %d gold.", lead, str(19, value + 40).c_str(),
                      who.c_str(), when.c_str(), pay);
            break;
        case 3:
            pay = d * 150 + 400;
            if (value < 0) { // the monster has been slain (FUN_10c0_5051)
                out = fmt("Magical Supplies: %s deliver monster parts to %s %s. Pay is %d gold.", lead, who.c_str(),
                          when.c_str(), pay);
            } else {
                out = fmt("Magical Supplies: %s slay a %s and take its body to %s %s. Pay is %d gold.", lead,
                          str(2, value).c_str(), who.c_str(), when.c_str(), pay);
            }
            break;
        case 4:
            pay = d * 140 + 200;
            out = fmt("Rush Delivery: %s deliver %s to %s %s. Time is of the essence. Pay is %d gold.", lead,
                      str(19, value + 40).c_str(), who.c_str(), when.c_str(), pay);
            break;
        case 5:
            pay = d * 120 + 150;
            out = fmt("Rush Message: %s an incredibly urgent message to %s %s. Time is of the essence. Pay is %d gold.",
                      active ? "You must deliver" : "We need someone to deliver", who.c_str(), when.c_str(), pay);
            break;
        }
    }
    if (reward) *reward = pay;
    return out;
}

// FUN_1008_40cb: the job board dialog (0x3bf) for board 0..5, opened by talk
// node type 25 (extra 1 = the board). It shows today's day and the board's four
// offers, each with a Take button (items 5, 7, 9, 11) when there is an offer.
// With all four of the party's job slots full the Take buttons are hidden and
// the dialog says "You have four jobs."
void Engine::open_job_board(int board) {
    if (board < 0 || board > 5) return;
    job_board_ = JobBoardState{};
    job_board_.active = true;
    job_board_.board = board;
    if (sfx_enabled_) assets_.play_sound(kSfxPriest); // FUN_1008_38d6(0x33)
}

// FUN_1008_3e97, Take button of offer `slot`: the offer moves into the first
// free job slot (party + 0x832f), its time becomes a deadline (+6 += today),
// and the offer's type is cleared.
bool Engine::take_job_offer(int slot) {
    if (!job_board_.active || slot < 0 || slot > 3) return false;
    const int src = kJobOffers + job_board_.board * 0x30 + slot * 0xc;
    if (pword(src) <= 0) return false; // the button is hidden
    for (int i = 0; i < 4; ++i) {
        const int dst = kActiveJobs + i * 0xc;
        if (pword(dst) != 0) continue;
        for (int b = 0; b < 12; ++b) set_pbyte(dst + b, pbyte(src + b));
        set_pword(dst + 6, static_cast<int16_t>(pword(dst + 6) + current_day()));
        set_pword(src, 0);
        if (sfx_enabled_) assets_.play_sound(kSfxClick);
        log("You take the job. (See your Jobs list.)");
        return true;
    }
    return false;
}

// FUN_1020_1484, on starting a conversation with `personality`: every job whose
// destination (Data33 word + dest * 2) is this person is finished. A "slay a
// monster" job (type 3) whose monster is still alive (+4 > 0) only gets text
// 19:71. Otherwise the party sees text 19:(60 + type), is paid the job's
// reward (FUN_1070_05e6) and the job slot is cleared. Personality 20 counts as
// 19 once any of plot bytes 0xc85, 0xc87, 0xc8a is set.
void Engine::complete_jobs_for(int personality) {
    if (personality == 0x14 && (pbyte(0xc85) || pbyte(0xc87) || pbyte(0xc8a))) personality = 0x13;
    for (int i = 0; i < 4; ++i) {
        const int off = kActiveJobs + i * 0xc;
        const int type = pword(off);
        if (type <= 0) continue;
        const int dest = pword(off + 8);
        if (dest < 0 || dest >= 40 || tables_.job_dest_town[static_cast<size_t>(dest)] != personality) continue;
        if (type == 3 && pword(off + 4) > 0) {
            text2(0x13, 0x47);
            continue;
        }
        text2(0x13, type + 60);
        int pay = 0;
        job_text(off, false, &pay);
        party_gold_ += static_cast<uint32_t>(pay);
        log("You are paid " + std::to_string(pay) + " gold.");
        set_pword(off, 0);
    }
}

// FUN_1010_5889, once the day changes during a turn: each of the six boards'
// probation flags (party + 0x847f) clears on get_ran(1, 0, 50) == 25, then any
// job past its deadline fails with text 19:70, puts its board on probation and
// is dropped.
void Engine::check_new_day(int old_day) {
    if (current_day() == old_day) return;
    for (int b = 0; b < 6; ++b) {
        if (get_ran(1, 0, 0x32) == 0x19) set_pbyte(kJobBanned + b, 0);
    }
    for (int i = 0; i < 4; ++i) {
        const int off = kActiveJobs + i * 0xc;
        if (pword(off) <= 0 || pword(off + 6) >= current_day()) continue;
        text2(0x13, 0x46);
        const int board = pword(off + 10);
        if (board >= 0 && board < 6) set_pbyte(kJobBanned + board, 1);
        set_pword(off, 0);
    }
}

// FUN_1010_5889, run after every turn's time step: when the party's age is a
// multiple of 4000 the merchants restock (FUN_1070_41a4), the job boards get
// new offers (FUN_1008_3c91) and the ten once-per-restock flags at party
// record + 0xc50..0xc59 are cleared.
void Engine::check_merchant_restock() {
    if (party_age_ % 4000 != 0) return;
    restock_merchants();
    generate_job_offers();
    for (int i = 0; i < 10; ++i) set_pbyte(0xc50 + i, 0);
}

uint32_t Engine::shop_buy_price(size_t idx) const {
    if (idx < shop_.prices.size()) return shop_.prices[idx];
    return idx < shop_.stock.size() ? shop_.stock[idx].value : 0;
}

// FUN_10c0_0c97 dispatch: sector -> handler (text ids are handled before this).
bool Engine::run_ported_outdoor_special(int sector, int sid) {
    if (sector < 0 || sector >= OutdoorSector::kSectorCount || sid <= 0 || sid >= 100) return false;
    if (sid >= 50 && sid < 60) return false;
    if (sector <= 20) outdoor_special_0_20(sector, sid);
    else if (sector <= 44) outdoor_special_21_44(sector, sid);
    else if (sector <= 79) outdoor_special_45_79(sector, sid);
    else outdoor_special_80_89(sector, sid);
    return true;
}

// ---------------------------------------------------------------------------
// FUN_10c0_0000 dispatch: town number -> handler
// ---------------------------------------------------------------------------

bool Engine::run_ported_town_special(int tid, int sid) {
    switch (tid) {
    case 0: case 1: case 2: case 3: return town_special_krizsan(sid);
    case 21: return town_special_fort_emergence(sid);
    case 23: return town_special_slime_pit_l2(sid);
    case 24: return town_special_tower_of_magi(sid);
    case 25: return town_special_tower_of_magi_upper(sid);
    case 27: return town_special_filth_factory_l2(sid);
    case 29: return town_special_under_castle_troglo(sid);
    case 31: return town_special_lower_giant_caves(sid);
    case 38: return town_special_keep_l1(sid);
    case 41: return town_special_ghikra(sid);
    case 44: return town_special_goblin_lair(sid);
    case 45: return town_special_bandit_hideout(sid);
    case 60: return town_special_shifting_floors_l3(sid);
    case 63: return town_special_new_factory(sid);
    case 64: return town_special_keep_l2(sid);
    case 103: return town_special_barrier_cavern(sid);
    default: return false;
    }
}

// FUN_1078_0000: Krizsan (towns 0..3). Flags at DS:0x85/0x86/0x89 are
// stuff_done[0][1], [0][2] and [0][5]; per-town flags are stuff_done[town][id].
bool Engine::town_special_krizsan(int sid) {
    const int list = specials::town_text_list(town_id_);
    const int tid = town_id_;
    switch (sid) {
    case 1: // arrival description, once
        if (sdf(0, 1) == 0) {
            run_exe_dialog(3000);
            set_sdf(0, 1, specials::kDisabledFlag);
        }
        return true;
    case 2: // runed dresser: pulling it open sets off the rune
        run_exe_dialog(3001, [this, list](int button) {
            if (button != 2) return;
            show_popup(town_name(town_id_), special_text(list, 1));
            set_sdf(0, 2, specials::kDisabledFlag);
            damage_party(25, 1, "The rune explodes!"); // 1078:00a1
        });
        return true;
    case 3:
    case 4: // trapped warehouse floor: type 31 = trap 11 (alarm) at triple strength
        exe_trap(sdf_off(tid, sid), 3002, 31);
        return true;
    case 5: // chickens have uncovered a buried box: 300 gold
        if (sdf(0, 5) != 0) return true;
        run_exe_dialog(3003, [this, list](int button) {
            if (button != 2) return;
            show_popup(town_name(town_id_), special_text(list, 38));
            party_gold_ += 300;
            set_sdf(0, 5, specials::kDisabledFlag);
        });
        return true;
    case 6: // ring on a dissolved body: master item 322
        exe_treasure(322, sdf_off(tid, sid), 3005, 0);
        return true;
    case 11: // ruined shipyard description
        run_exe_dialog(3004);
        return true;
    default:
        return false;
    }
}

// FUN_1078_0b66: Fort Emergence (town 21).
bool Engine::town_special_fort_emergence(int sid) {
    const int tid = town_id_;
    switch (sid) {
    case 1:
        fort_emergence_briefing();
        return true;
    case 2:
        exe_treasure(0x192, sdf_off(tid, sid), 0x803, 0);
        return true;
    case 3:
        exe_trap(sdf_off(tid, sid), 0x805, 0);
        return true;
    case 4:
        if (pbyte(0x15a) == 0) town_text(14, 15); // stuff_done[21][6]
        else town_text(16);
        return true;
    case 5:
        one_time_text(sdf_off(tid, sid), 0x13);
        return true;
    case 6:
        one_time_text(sdf_off(tid, sid), 4);
        return true;
    case 11: // which gate you leave by depends on the outdoor view
        if (static_cast<int8_t>(pbyte(0x12e2)) > 5) set_outdoor_pos(1, 8, 20, 25);
        return true;
    case 12:
        if (static_cast<int8_t>(pbyte(0x12e2)) < 5) set_outdoor_pos(7, 8, 84, 84);
        return true;
    case 14:
    case 15:
        run_exe_dialog(0x809, [this, sid](int button) {
            if (button == 1) return;
            if (party_mage_lore() > 6) {
                town_text(sid - 3);
                party_learn_spell(sid == 14 ? 9 : 106);
            } else {
                town_text(10);
            }
        });
        return true;
    case 16:
        exe_lever(special_loc(sid), [this](int pos) {
            town_text(pos + 20);
            swap_town_tile(0x3a, 0x35, 0x7c, 0x7d);
            swap_town_tile(0x3a, 0x38, 0x7c, 0x7d);
            swap_town_tile(0x3a, 0x3a, 0x7c, 0x7d);
            swap_town_tile(0x34, 0x37, 0x7c, 0x7d);
            swap_town_tile(0x36, 0x37, 0x7c, 0x7d);
        });
        return true;
    case 17: // rest in the barracks
        run_exe_dialog(0x806, [this](int button) {
            if (button <= 1) return;
            town_text(0x17);
            party_heal(200);
            party_restore_sp(100);
            party_age_ += 500;
        });
        return true;
    case 18:
        if (pbyte(0xc8c) != 0) town_text(6);
        return true;
    default:
        return false;
    }
}

// FUN_1078_0ee6: reporting to Anaximander. Plot bytes at party + 0xc82..0xc9f
// go 0 -> 1 when an event happens elsewhere and 1 -> 2 once he has heard of it.
void Engine::fort_emergence_briefing() {
    auto report = [this](int off, int a, int b) {
        if (pbyte(off) != 1) return false;
        plot_text(a, b);
        set_pbyte(off, 2);
        return true;
    };
    if (pbyte(0xc82) == 0) {
        run_exe_dialog(0x802);
        plot_text(1, 0);
        set_pbyte(0xc82, 2);
        add_job(2);
    }
    report(0xc83, 2, 3);
    report(0xc84, 4, 5);
    if (report(0xc85, 6, 7)) {
        plot_text(8, 9);
        set_pbyte(0xc9a, 1);
    }
    report(0xc86, 10, 0);
    if (report(0xc87, 11, 0)) {
        set_pbyte(0xc9a, 1);
        set_pbyte(0xc9c, 1);
    }
    report(0xc88, 12, 13);
    report(0xc89, 14, 15);
    if (report(0xc8a, 16, 17)) {
        set_pbyte(0xc9c, 1);
        set_pbyte(0xc9a, 1);
    }
    report(0xc8b, 18, 19);
    if (report(0xc8c, 20, 21)) {
        set_pbyte(0xc9a, 1);
        set_pbyte(0xc9c, 1);
    }
    report(0xc8d, 22, 0);
    report(0xc8e, 23, 24);
    if (pbyte(0xc94) == 1 || pword(0x3a) > 0) { // special item 23 handed in
        plot_text(0x2b, 0x2c);
        plot_text(0x2d, 0x2e);
        set_pword(0x3a, 0);
        set_pword(0x3c, 1);
        party_age_ += 2500;
        set_pbyte(0xc94, 2);
        add_job(0x11);
    }
    report(0xc8f, 0x19, 0x1a);
    if (pbyte(0xc90) != 0) set_pbyte(0x23b, 1);
    if (pbyte(0xc90) > pbyte(0xc9f)) { // plagues destroyed so far
        switch (pbyte(0xc90)) {
        case 1: plot_text(0x1c, 0); break;
        case 2: plot_text(0x1d, 0); break;
        case 3: plot_text(0x1e, 0); break;
        case 4: plot_text(0x1f, 0); break;
        case 5:
            plot_text(0x20, 0);
            set_pbyte(0xc90, 6);
            break;
        default: break;
        }
        set_pbyte(0xc9f, pbyte(0xc90));
    }
    if (pbyte(0xc91) == 1) {
        plot_text(0x21, 0x22);
        plot_text(0x23, 0);
        set_pbyte(0xc91, 2);
    } else if (pbyte(0xc91) == 3) {
        plot_text(0x24, 0x25);
        set_pbyte(0xc91, 4);
    }
    if (pbyte(0xc92) == 1) {
        plot_text(0x26, 0x27);
        set_pbyte(0xc92, 2);
    } else if (pbyte(0xc92) == 3) {
        plot_text(0x28, 0);
        set_pbyte(0xc92, 4);
    }
    if (report(0xc93, 0x29, 0x2a)) {
        plot_text(0x48, 0);
        set_pbyte(0x225, 1);
    }
    report(0xc95, 0x2f, 0x30);
    report(0xc96, 0x31, 0x32);
    report(0xc97, 0x33, 0x34);
    if (pbyte(0xc98) == 0 && pbyte(0xc95) == 0 && current_day() > 50) {
        plot_text(0x35, 0);
        set_pbyte(0xc98, 2);
    }
    if (pbyte(0xc99) == 0 && pbyte(0xc95) == 0 && current_day() > 150) {
        plot_text(0x36, 0);
        set_pbyte(0xc99, 2);
    }
    if (pbyte(0xc9a) == 1) {
        if (pbyte(0xc91) == 0) {
            plot_text(0x37, 0);
            set_pbyte(0xc9a, 2);
        } else if (pbyte(0xc91) > 2) {
            plot_text(0x3b, 0);
            set_pbyte(0xc9a, 2);
        }
    }
    if (pbyte(0xc9b) == 0) {
        plot_text(0x38, 0);
        set_pbyte(0xc9b, 2);
    }
    if (pbyte(0xc9c) == 1 && pword(0x1a) == 0) { // gives special item 7, the Amulet of Rapid Returning
        plot_text(0x39, 0x3a);
        set_pbyte(0xc9c, 0);
        set_pword(0x1a, 1);
    }
    report(0xc9e, 0x3c, 0x3d);
    if (pbyte(0xac) == 3 && pbyte(0x10f) == 0) {
        list_text(0x36, 0x11);
        set_pbyte(0x10f, 1);
    }
    if (pbyte(0x105) == 1) {
        list_text(0x36, 0xb);
        set_pbyte(0x105, 2);
    }
}

// FUN_1078_19df: Slime Pit level 2 (town 23).
bool Engine::town_special_slime_pit_l2(int sid) {
    const int tid = town_id_;
    switch (sid) {
    case 1:
        exe_trap(sdf_off(tid, sid), 0xc9f, 3);
        return true;
    case 2:
        run_exe_dialog(0xca0);
        set_pbyte(0x16c, specials::kDisabledFlag);
        return true;
    case 3:
        town_text(0x36, 0x37);
        return true;
    case 4:
        run_exe_dialog(0xca1);
        set_pbyte(0x16e, specials::kDisabledFlag);
        return true;
    case 5: { // the barrier falls and the slimes come
        town_text(0x38);
        activate_group(200, 1);
        set_pbyte(0x16f, specials::kDisabledFlag);
        const int dim = town_dim();
        for (int x = 0; x < dim; ++x) {
            for (int y = 0; y < dim; ++y) {
                if (current_tile(x, y) == 209) set_town_tile(x, y, 0);
            }
        }
        return true;
    }
    case 6:
        one_time_text(sdf_off(tid, sid), 0x39);
        return true;
    case 7:
        one_time_text(sdf_off(tid, sid), 0x3a);
        return true;
    case 8:
        ask_exe(0xca3, [this] {
            town_text(0x3b, 0x3c);
            set_pbyte(0x172, specials::kDisabledFlag);
            activate_group(201, 2);
        });
        return true;
    case 9: // drink from the pool: helps the first time, then a gamble, then nothing
        ask_exe(0xca4, [this] {
            const uint8_t n = pbyte(0x173);
            if (n == 0) {
                town_text(0x3d);
                party_restore_sp(20);
            } else if (n < 10) {
                if (rng_() % 2 == 0) {
                    town_text(0x3e);
                    damage_party(20, 4, "The water burns!"); // 1078:1c95
                } else {
                    town_text(0x3d);
                    party_restore_sp(20);
                }
            } else {
                town_text(0x3f);
            }
            set_pbyte(0x173, static_cast<uint8_t>(n + 1));
        });
        return true;
    case 11:
        run_exe_dialog(0xca2);
        set_pbyte(0x40, 1); // special item 26
        return true;
    case 21: case 22: case 23: case 24: case 25: case 26: {
        static constexpr int kDest[6][2] = {{3, 0x3c}, {6, 0x37}, {0x1f, 0x35}, {0x1f, 0x3a}, {0x32, 0x17}, {0x3a, 1}};
        const auto* d = kDest[sid - 21];
        ask_exe(0xc9e, [this, d] { change_town(22, d[0], d[1]); });
        return true;
    }
    default:
        return false;
    }
}

// FUN_1078_1e05: Tower of Magi (town 24).
bool Engine::town_special_tower_of_magi(int sid) {
    const int tid = town_id_;
    switch (sid) {
    case 1:
        one_time_text(sdf_off(tid, sid), 0x48);
        return true;
    case 2:
        exe_treasure(0, sdf_off(tid, sid), 0xcaa, 0x14a);
        return true;
    case 3:
        exe_treasure(0xca, sdf_off(tid, sid), 0xcac, 0);
        return true;
    case 4: // the fortune teller
        run_exe_dialog(0xcae, [this](int button) {
            if (button == 2) {
                if (party_gold_ < 5) {
                    log("You don't have enough gold.");
                    return;
                }
                party_gold_ -= 5;
                set_pbyte(0x17c, 1);
                town_text(0x5d);
            } else if (button == 3) {
                town_text(0x5e);
                set_pbyte(0x178, specials::kDisabledFlag);
                if (pbyte(0x17c) == 0) set_pbyte(0x17c, 2);
            }
        });
        return true;
    case 11:
        ask_exe(0xca8, [this] {
            town_text(0x45);
            change_town(40, 5, 0x29);
        });
        return true;
    case 12:
        town_text(0x47);
        return true;
    case 14:
        town_text(0x4b);
        return true;
    case 15: // study: Mage Lore 14 teaches priest spell 58 at the cost of 20 XP each
        ask_exe(0xcad, [this] {
            if (party_mage_lore() < 14) {
                town_text(0x52);
                return;
            }
            town_text(0x51);
            party_learn_spell(0x3a);
            for (auto& pc : party_pcs_) {
                if (pc.experience > 20) pc.experience = static_cast<int16_t>(pc.experience - 20);
            }
        });
        return true;
    case 16:
        ask_exe(0xca9, [this] {
            town_text(0x53);
            party_heal(200);
            party_restore_sp(150);
            party_age_ += 500;
        });
        return true;
    case 17: // the fortune's effect on Intelligence, once
        ask_exe(0xcab, [this] {
            const uint8_t f = pbyte(0x17c);
            if (f == 2) {
                town_text(0x60);
                set_pbyte(0x17c, 3);
                for (auto& pc : party_pcs_) {
                    if (pc.skills[2] > 2) pc.skills[2] = static_cast<int16_t>(pc.skills[2] - 2);
                }
            } else if (f == 1) {
                town_text(0x5a);
                set_pbyte(0x17c, 3);
                for (auto& pc : party_pcs_) {
                    if (pc.skills[2] < 15) pc.skills[2] = static_cast<int16_t>(pc.skills[2] + 2);
                }
            } else {
                town_text(0x5f);
            }
        });
        return true;
    case 20:
        town_text(0x49);
        return true;
    default:
        return false;
    }
}

// FUN_1078_222d: Tower of Magi, upper level (town 25).
bool Engine::town_special_tower_of_magi_upper(int sid) {
    switch (sid) {
    case 1:
        run_exe_dialog(0xcb2);
        activate_group(200, 1);
        set_pbyte(0x17f, specials::kDisabledFlag);
        return true;
    case 2:
        run_exe_dialog(0xcb3, [this](int button) {
            if (button == 3) {
                town_text(0x18);
                party_set_status(0);
            } else if (button == 2) {
                if (pword(0x52) == 0) { // special item 35
                    town_text(0x17);
                    return;
                }
                set_town_tile(0xc, 0xb, 0);
                set_pword(0x850f, 0);
                set_pword(0x8505, static_cast<int16_t>(current_day()));
                run_exe_dialog(0xcb4);
                add_job(0x13);
                party_award_xp(0x32);
                set_pbyte(0xc91, 3);
                town_memory_ = specials::TownMemory{}; // the EXE empties all four remembered towns
                change_town(40, 5, 0x29);
            }
        });
        return true;
    case 3:
        if (pbyte(0x184) == 0) {
            exe_treasure(0, 0x184, 0xcb6, 0x14f, [this] {
                town_text(0x16);
                activate_group(201, 1);
            });
        } else {
            ask_exe(0xcb7, [this] {
                if (pbyte(0x182) == 0) {
                    town_text(0x11);
                    set_pbyte(0x182, 1);
                    party_restore_sp(40);
                    party_heal(60);
                } else {
                    town_text(0x12);
                }
            });
        }
        return true;
    case 6:
        exe_treasure(0, 0x176, 0xcaa, 0x14a); // shares stuff_done[24][2] with the lower floor
        return true;
    case 11:
        town_text(0xb);
        return true;
    case 12:
        ask_exe(0xcb5, [this] {
            town_text(0xe);
            party_set_status(2);
        });
        return true;
    case 15:
        ask_exe(0xcad, [this] {
            if (party_mage_lore() < 14) {
                list_text(0x38, 0x52);
                return;
            }
            list_text(0x38, 0x51);
            party_learn_spell(0x3a);
            for (auto& pc : party_pcs_) {
                if (pc.experience > 20) pc.experience = static_cast<int16_t>(pc.experience - 20);
            }
        });
        return true;
    default:
        return false;
    }
}

// FUN_1078_294f: Filth Factory level 2 (town 27). Terrain at (52, 34) is the
// machine's state (DS 1160:37e0); 132 means it is running.
bool Engine::town_special_filth_factory_l2(int sid) {
    const int tid = town_id_;
    auto machine_on = [this] { return current_tile(52, 34) == 132; };
    switch (sid) {
    case 1:
        run_exe_dialog(0xcc8);
        set_pbyte(0x193, specials::kDisabledFlag);
        return true;
    case 2:
        if (pword(0x58) == 0) { // special item 38
            run_exe_dialog(0xcc9);
            return true;
        }
        ask_exe(0xcca, [this] {
            run_exe_dialog(0xccb);
            set_pbyte(0x194, specials::kDisabledFlag);
            set_pbyte(0xc87, 1);
            add_job(8);
            party_award_xp(0x19);
            set_pword(0x58, 0);
            for (auto& c : active_creatures_) c.active = false; // the factory empties
            set_pword(0x84ff, static_cast<int16_t>(current_day()));
            set_pbyte(0x849f, 0);
        });
        return true;
    case 3:
    case 4:
        exe_trap(sdf_off(tid, sid), 0xccc, 0x17);
        return true;
    case 5:
        exe_treasure(0, sdf_off(tid, sid), 0xccd, 0x147);
        return true;
    case 9:
        town_text(0x36);
        return true;
    case 11:
        run_exe_dialog(0x10a4);
        return true;
    case 12:
        ask_exe(0xcc6, [this] { change_town(26, 0x2f, 0x28); });
        return true;
    case 14: case 15: case 16: case 17: case 18: {
        static constexpr int kDest[5][2] = {{6, 0x3a}, {0x3c, 0x3c}, {6, 0x38}, {3, 3}, {0x3a, 3}};
        const auto* d = kDest[sid - 14];
        ask_exe(0xcc5, [this, d] { move_party_in_town(d[0], d[1]); });
        return true;
    }
    case 19:
        ask_exe(0xcc6, [this] { change_town(26, 0xe, 0x27); });
        return true;
    case 21: // food spoils
        town_text(0x35);
        party_food_ /= 2;
        return true;
    case 22:
        exe_lever(special_loc(sid), [this, machine_on](int) {
            if (!machine_on()) {
                log("Nothing happens.");
                return;
            }
            town_text(pbyte(0x199) == 0 ? 0x68 : 0x67);
            set_pbyte(0x199, static_cast<uint8_t>(1 - pbyte(0x199)));
        });
        return true;
    case 23:
        exe_lever(special_loc(sid), [this](int) {
            town_text(0x69);
            set_pbyte(0x19b, static_cast<uint8_t>(1 - pbyte(0x19b)));
        });
        return true;
    case 24:
        exe_lever(special_loc(sid), [this, machine_on](int) {
            if (!machine_on()) {
                log("Nothing happens.");
                return;
            }
            if (pbyte(0x19a) == 0) {
                town_text(0x70);
                set_pbyte(0x19a, 10);
            } else {
                town_text(0x6b);
                set_pbyte(0x19a, 0);
            }
        });
        return true;
    case 25:
        exe_lever(special_loc(sid), [this](int) {
            town_text(0x6a);
            swap_town_tile(0x38, 0x1c, 0x8c, 0x8d);
            swap_town_tile(0x3a, 0x1c, 0x8c, 0x8d);
        });
        return true;
    case 26:
        if (machine_on()) {
            town_text(pbyte(0x199) == 0 ? 0x65 : 0x66);
            if (pbyte(0x198) != 0) town_text(0x6f);
        } else {
            town_text(0x71);
        }
        return true;
    case 27: // the vat: 10d10 to everyone unless it was drained
        if (pbyte(0x19b) == 0) {
            town_text(0x3a);
            return true;
        }
        town_text(0x3b);
        {
            int dmg = 0;
            for (int i = 0; i < 10; ++i) dmg += 1 + static_cast<int>(rng_() % 10);
            for (int i = 0; i < 6; ++i) damage_pc(i, dmg, 0); // 1078:2e18
        }
        return true;
    default:
        return false;
    }
}

// FUN_1078_37c4: Under Castle Troglo (town 29).
bool Engine::town_special_under_castle_troglo(int sid) {
    const int tid = town_id_;
    switch (sid) {
    case 1:
        town_text(0x49);
        activate_group(201, 3);
        set_pbyte(0x1a7, specials::kDisabledFlag);
        return true;
    case 2:
        run_exe_dialog(0xcdb);
        area_blast(special_loc(sid), 0xd);
        return true;
    case 3: { // the six dials (stuff_done[297][8..9], [298][0..3]) shown as floor tiles
        static constexpr struct { int flag, x, y0, n; } kRows[6] = {
            {0xc32, 3, 0xe, 6}, {0xc33, 4, 0xe, 6}, {0xc34, 5, 0xe, 6},
            {0xc35, 6, 0xe, 3}, {0xc36, 7, 0x11, 3}, {0xc37, 8, 0xe, 3}};
        for (const auto& r : kRows) {
            for (int i = 0; i < r.n; ++i) set_town_tile(r.x, r.y0 + i, pbyte(r.flag) == i ? 150 : 132);
        }
        return true;
    }
    case 4:
        exe_trap(sdf_off(tid, sid), 0xd7a, 0x14);
        return true;
    case 5:
        run_exe_dialog(0xcde);
        return true;
    case 6:
        town_text(0x52);
        activate_group(200, 3);
        set_pbyte(0x1ac, specials::kDisabledFlag);
        return true;
    case 11: // Mage Lore 10 teaches mage spells 59 and 61
        ask_exe(0xcda, [this] {
            if (party_mage_lore() < 10) {
                town_text(0x4c);
                return;
            }
            town_text(0x4d);
            party_learn_spell(0x9f);
            party_learn_spell(0xa1);
        });
        return true;
    case 14: { // FUN_1008_481b: dialog 0xcdf with the six dial values
        std::string vals;
        for (int i = 0; i < 6; ++i) vals += (i ? " " : "") + std::to_string(pbyte(0xc32 + i));
        run_exe_dialog(0xcdf);
        log("Dials: " + vals);
        return true;
    }
    case 15:
    case 21:
    case 22:
        ask_exe(0xcdc, [this, sid] {
            town_text(0x4f);
            area_blast(special_loc(sid), 0xd);
        });
        return true;
    case 16: {
        const auto loc = special_loc(sid);
        if (current_tile(loc.first, loc.second) == 164) {
            town_text(0x51);
            set_town_tile(loc.first, loc.second, 150);
        }
        return true;
    }
    case 17:
    case 19:
        if (pbyte(0xc8a) == 0) {
            ask_exe(0xd7f, [this] { town_text(0x54); });
        } else {
            ask_exe(0xd7f, [this, sid] {
                if (sid == 17) change_town(28, 0x15, 0x2b);
                else change_town(28, 0x3d, 0x1b);
            });
        }
        return true;
    case 18:
        ask_exe(0xd7f, [this] {
            if (pbyte(0x1a4) == 6) {
                run_exe_dialog(0xcd7);
                set_pbyte(0x1a4, 7);
                set_pword(0x5e, 0); // special item 41 taken
                set_pword(0x62, 1); // special item 43 given
                add_job(0x22);
            }
            change_town(28, 0x33, 0x33);
        });
        return true;
    case 20:
        ask_exe(0xcdd, [this] { change_town(103, 4, 0x1a); });
        return true;
    default:
        return false;
    }
}

// FUN_1078_4089: Lower Caves of the Giants (town 31).
bool Engine::town_special_lower_giant_caves(int sid) {
    const int tid = town_id_;
    auto rumble = [this](std::initializer_list<std::pair<int, int>> tiles, uint8_t t) {
        log("You hear a loud rumbling.");
        if (sfx_enabled_) assets_.play_sound(0x22);
        for (const auto& [x, y] : tiles) set_town_tile(x, y, t);
    };
    switch (sid) {
    case 1:
        exe_treasure(0, sdf_off(tid, sid), 0xcf0, 0x13d);
        return true;
    case 2:
        town_text(0xc, 0xd);
        activate_group(200, 1);
        set_pbyte(0x1bc, specials::kDisabledFlag);
        return true;
    case 3:
        run_exe_dialog(0xcf1);
        return true;
    case 4:
        one_time_text(sdf_off(tid, sid), 0xe);
        return true;
    case 5:
    case 11:
        ask_exe(0xcee, [this] {
            town_text(0xb);
            set_outdoor_pos(4, 5, 0x1a, 0x1d);
            change_town(55, 0x2a, 0x2c);
        });
        return true;
    case 12:
        rumble({{0xc, 0x11}, {0xc, 0x12}, {0xc, 0x13}, {0xd, 0x20}, {0xe, 0x20}}, 0);
        return true;
    case 14: case 15: case 16: case 17: {
        static constexpr int kDest[4][2] = {{1, 0x32}, {1, 8}, {0x2b, 7}, {0x38, 1}};
        const auto* d = kDest[sid - 14];
        ask_exe(sid == 17 ? 0xcf2 : 0xcef, [this, d] { change_town(30, d[0], d[1]); });
        return true;
    }
    case 19:
        ask_exe(0xcee, [this] { change_town(103, 4, 5); });
        return true;
    case 20:
        if (pbyte(0x1bc) == 0) rumble({{0xc, 0x11}, {0xc, 0x12}, {0xc, 0x13}}, 0x5f);
        return true;
    case 21:
        if (pbyte(0x1bc) == 0) rumble({{0xd, 0x20}, {0xe, 0x20}}, 0x5f);
        return true;
    case 22:
        if (current_tile(47, 23) != 138) return true;
        if (pword(0x2e) == 0) { // special item 17
            town_text(0x10);
            return true;
        }
        town_text(0x11);
        set_town_tile(0x2f, 0x17, 0x87);
        return true;
    case 23: // FUN_1008_4a91: dialog 0xcf4 listing stuff_done[296][4..9], [297][0]
        run_exe_dialog(0xcf4);
        return true;
    case 24:
        rumble({{0x3b, 7}}, 0);
        return true;
    case 25:
        rumble({{0x38, 6}}, 0);
        return true;
    default:
        return false;
    }
}

// FUN_1078_55ff: Keep of Rentar-Ihrno (town 38).
bool Engine::town_special_keep_l1(int sid) {
    const int tid = town_id_;
    switch (sid) {
    case 1:
        run_exe_dialog(0xd34);
        set_pbyte(0x201, specials::kDisabledFlag);
        return true;
    case 2:
        one_time_text(sdf_off(tid, sid), 0x2a);
        return true;
    case 3:
        run_exe_dialog(0xd35);
        set_pbyte(0x203, specials::kDisabledFlag);
        return true;
    case 4: // all ten crystals of level 2 (stuff_done[64][0..9]) are lit
        for (int i = 0; i < 10; ++i) {
            if (pbyte(0x304 + i) == 0) return true;
        }
        run_exe_dialog(0xd36);
        if (pword(0x54) > 0 && pbyte(0x262) > 2 && pbyte(0x263) == 0) {
            run_exe_dialog(0xd37);
            activate_group(200, 2);
        }
        set_pbyte(0x204, specials::kDisabledFlag);
        return true;
    case 5:
        exe_trap(sdf_off(tid, sid), 0xd3c, 0x14);
        return true;
    case 11: // an item of variety 22 lying at (17, 58) opens the way
        for (const auto& it : town_items_) {
            if (it.variety == 22 && it.x == 0x11 && it.y == 0x3a) {
                change_town(65, 4, 0x2b);
                return true;
            }
        }
        return true;
    case 12:
        ask_exe(0xe2e, [this] {
            town_text(0x2d);
            set_town_tile(0x29, 1, current_tile(0x29, 1) == 0x8c ? 0x8d : 0x8c);
        });
        return true;
    case 14: case 15: case 16: case 17: {
        static constexpr int kDest[4][2] = {{7, 0x2e}, {6, 2}, {0x2e, 4}, {0x2a, 0x2e}};
        const auto* d = kDest[sid - 14];
        ask_exe(0xd7e, [this, d] { change_town(64, d[0], d[1]); });
        return true;
    }
    case 20: case 21: case 22: case 23: case 24: case 25: {
        const auto loc = special_loc(sid);
        ask_exe(0xd38, [this, loc] {
            const uint8_t n = pbyte(0x207);
            auto drain = [this] {
                for (auto& pc : party_pcs_) {
                    if (pc.cur_sp > 4) pc.cur_sp = static_cast<int16_t>(pc.cur_sp - 5);
                }
            };
            switch (n) {
            case 0: case 1: town_text(0x2e); drain(); break;
            case 2: case 3: town_text(0x2f); drain(); break;
            case 4: town_text(0x30); break;
            case 5: town_text(0x31, 0x35); break;
            default: break;
            }
            set_pbyte(0x207, static_cast<uint8_t>(n + 1));
            spent_specials_.insert(specials::spent_key(true, town_id_, loc.first, loc.second));
        });
        return true;
    }
    case 26: { // Rentar-Ihrno's chamber
        if (auto* c = creature_by_start(14); c && c->active && c->species == 180) {
            set_pbyte(0x209, 10);
            run_exe_dialog(0xd3a);
            c->active = false;
        }
        const uint8_t n = pbyte(0x209);
        if (n < 5) {
            set_pbyte(0x209, static_cast<uint8_t>(n + 1));
            town_text(n + 1 < 2 ? 0x36 : 0x37);
            for (int w = 0; w < 4; ++w) spawn_town_wandering();
            move_party_in_town(0xe, 0x20);
        } else {
            if (n == 5) {
                town_text(0x38);
                set_pbyte(0x209, 6);
            }
            run_exe_dialog(0xd39); // FUN_1008_545f
            if (pbyte(0x208) == 3) {
                run_exe_dialog(0xd3b); // then FUN_1098_0e09(2): the ending
                log("Rentar-Ihrno is defeated. Valorim is saved!");
            }
        }
        return true;
    }
    case 27:
        ask_exe(0xd38, [this] { town_text(0x34); });
        return true;
    default:
        return false;
    }
}

// FUN_1088_0586: Ghikra (town 41).
bool Engine::town_special_ghikra(int sid) {
    const int tid = town_id_;
    switch (sid) {
    case 1:
        one_time_text(sdf_off(tid, sid), 0x2b, 0x2c);
        return true;
    case 2:
        if (pbyte(0x220) == 0) {
            set_pbyte(0x220, specials::kDisabledFlag);
            run_exe_dialog(0xd54);
            activate_group(201, 1);
        }
        return true;
    case 3:
        if (pbyte(0x225) == 0) town_text(0x2e);
        return true;
    case 4:
        if (pbyte(0x222) == 0) {
            set_pbyte(0x222, specials::kDisabledFlag);
            town_text(0x2f);
            activate_group(200, 1);
        }
        return true;
    case 9:
        if (pbyte(0x227) == 0) town_text(0x27);
        return true;
    case 11: // Mage Lore 15 teaches priest spell 55
        run_exe_dialog(0xd52, [this](int button) {
            if (button != 2) return;
            if (party_mage_lore() < 15) {
                town_text(0x23);
                return;
            }
            town_text(0x24);
            party_learn_spell(0x37);
        });
        return true;
    case 12: { // 20d10 to everyone
        town_text(0x28);
        int dmg = 0;
        for (int i = 0; i < 20; ++i) dmg += 1 + static_cast<int>(rng_() % 10);
        for (int i = 0; i < 6; ++i) damage_pc(i, dmg, 3); // 1088:078f
        return true;
    }
    case 14: // one PC goes on alone (FUN_10e0_0806)
        run_exe_dialog(0xd53, [this](int button) {
            if (button == 1) return;
            split_party(0x28, 0x25, selected_pc_);
        });
        return true;
    case 15:
        set_town_tile(0x1d, 0x1d, 0x4b);
        set_town_tile(0x1d, 0x1e, 0x4b);
        set_town_tile(0x1e, 0x1d, 0x4b);
        return true;
    case 16: // FUN_10e0_0907: rejoin the party where it was left
        town_text(0x30);
        rejoin_party();
        return true;
    case 17:
        if (pbyte(0x225) == 0) town_text(0x25, 0x26);
        return true;
    default:
        return false;
    }
}

// FUN_1088_0305: Goblin Lair (town 44).
bool Engine::town_special_goblin_lair(int sid) {
    const int tid = town_id_;
    switch (sid) {
    case 1:
        exe_treasure(0xd0, sdf_off(tid, sid), 0xd72, 0);
        return true;
    case 5:
        return true;
    case 11:
        run_exe_dialog(0xd71, [this](int button) {
            if (button == 2) change_town(80, 0x1e, 0x1c);
        });
        return true;
    case 12:
        run_exe_dialog(0xd70, [this](int button) {
            if (button == 2) move_party_in_town(7, 0xb);
        });
        return true;
    case 14:
        run_exe_dialog(0xd73, [this](int button) {
            if (button == 2) town_text(0x1a);
        });
        return true;
    default:
        return false;
    }
}

// FUN_1088_040d: Bandit Hideout (town 45).
bool Engine::town_special_bandit_hideout(int sid) {
    const int tid = town_id_;
    switch (sid) {
    case 1:
    case 3:
    case 4:
        exe_trap(sdf_off(tid, sid), 0xd7b, 0);
        return true;
    case 2:
        exe_treasure(0, sdf_off(tid, sid), 0xd7d, 0x14b);
        return true;
    case 5:
        exe_trap(sdf_off(tid, sid), 0xd7a, 0x15);
        return true;
    case 11:
        exe_lever(special_loc(sid), [this](int) {
            town_text(0x1c);
            swap_town_tile(9, 6, 0x6c, 0x6d);
            swap_town_tile(9, 7, 0x6c, 0x6d);
        });
        return true;
    case 14:
        run_exe_dialog(0xd71, [this](int button) {
            if (button == 2) change_town(80, 2, 1);
        });
        return true;
    case 15:
        run_exe_dialog(0xd7e, [this](int button) {
            if (button == 2) change_town(80, 0x1e, 2);
        });
        return true;
    case 16:
        run_exe_dialog(0xd80);
        return true;
    case 17:
        run_exe_dialog(0xd81);
        return true;
    default:
        return false;
    }
}

// FUN_1088_4745: Tower of Shifting Floors level 3 (town 60).
bool Engine::town_special_shifting_floors_l3(int sid) {
    switch (sid) {
    case 1:
        run_exe_dialog(0xe13);
        set_pbyte(0x2dd, specials::kDisabledFlag);
        return true;
    case 2:
        if (pbyte(0x713) == 0 || pbyte(0x71d) == 0 || pbyte(0x727) == 0 || pbyte(0x731) == 0) town_text(1);
        else town_text(2, 3);
        return true;
    case 11:
        ask_exe(0xd7e, [this] { change_town(33, 0x20, 5); });
        return true;
    default:
        return false;
    }
}

// FUN_1088_5402: New Factory (town 63).
bool Engine::town_special_new_factory(int sid) {
    const int tid = town_id_;
    switch (sid) {
    case 1:
        one_time_text(sdf_off(tid, sid), 0x15, 0x1d);
        return true;
    case 2:
        one_time_text(sdf_off(tid, sid), 0x17);
        return true;
    case 11:
        if (combat_mode_) return true;
        ask_exe(0xe2e, [this] {
            town_text(0x16);
            move_party_in_town(0x28, 10);
        });
        return true;
    case 12:
        ask_exe(0xe2f, [this] {
            town_text(0x19);
            party_food_ += 10;
        });
        return true;
    case 14:
    case 15:
        ask_exe(0xe2e, [this, sid] {
            town_text(0x18);
            for (int x = 0x16; x < 0x2a; ++x) set_town_tile(x, 0x2c, sid == 14 ? 0xf8 : 0xfa);
        });
        return true;
    case 16:
        ask_exe(0xe2e, [this] {
            town_text(0x18);
            for (int y = 0x11; y <= 0x13; ++y) set_town_tile(0x24, y, 0xf7);
        });
        return true;
    case 17:
        ask_exe(0xe2e, [this] {
            town_text(0x1e);
            swap_town_tile(0x24, 0x1c, 0x8c, 0x8d);
        });
        return true;
    case 20: case 21: case 22: case 23: case 24:
    case 25: case 26: case 27: case 28: case 29:
        area_blast(special_loc(sid), 0x14);
        return true;
    case 30:
        if (current_tile(39, 28) < 5) {
            town_text(0x1a);
            set_town_tile(0x27, 0x1c, 0xfa);
            set_town_tile(0x28, 0x1c, 0xfa);
        }
        return true;
    default:
        return false;
    }
}

// FUN_1088_56f5: Keep of Rentar-Ihrno level 2 (town 64). Ids 20..29 are ten
// crystals (stuff_done[64][0..9]); each needs the one listed in the EXE's
// table at DS:1dbc lit first (-1 = none).
bool Engine::town_special_keep_l2(int sid) {
    static constexpr int kNeeds[10] = {-1, 0, -1, 2, -1, 4, 5, -1, 7, 8};
    switch (sid) {
    case 14: case 15: case 16: case 17: {
        static constexpr int kDest[4][2] = {{0x2a, 1}, {0x23, 0x3b}, {0x3e, 0x3b}, {0x3e, 1}};
        const auto* d = kDest[sid - 14];
        const bool flip_gate = (sid == 14);
        ask_exe(0xd7f, [this, d, flip_gate] {
            change_town(38, d[0], d[1]);
            if (flip_gate) set_town_tile(41, 1, 0x8d); // written into level 1 once loaded
        });
        return true;
    }
    case 20: case 21: case 22: case 23: case 24:
    case 25: case 26: case 27: case 28: case 29: {
        const int k = sid - 20;
        if (pbyte(0x304 + k) != 0) {
            run_exe_dialog(0xe39);
            return true;
        }
        ask_exe(0xe38, [this, k] {
            const int need = kNeeds[k];
            if (need < 0 || pbyte(0x304 + need) != 0) {
                town_text(0x21);
                set_pbyte(0x304 + k, 1);
            } else {
                town_text(0x20);
            }
        });
        return true;
    }
    default:
        return false;
    }
}


// FUN_10b8_2def: Barrier Cavern (town 103). Special 1 stops plague 2.
bool Engine::town_special_barrier_cavern(int sid) {
    switch (sid) {
    case 1:
        if (pbyte(0x48b) != 0) { // stuff_done[103][7]: the barrier is already down
            town_text(0x15);
            set_pword(0x44, 1); // special item 28
            set_pbyte(0x48b, specials::kDisabledFlag);
            return true;
        }
        ask_exe(0xfbf, [this] {
            set_pword(0x8501, static_cast<int16_t>(current_day())); // plague 2's stop day
            set_pbyte(0x48b, 1);
            run_exe_dialog(0xfc0);
            damage_party(0x32, 3, "The barrier explodes!"); // 10b8:2ec7
            run_exe_dialog(0xfc1);
            party_award_xp(0x19);
            add_job(0xb);
            activate_group(200, 1);
            set_pbyte(0xc8a, 1);
            for (int off : {0x1bd, 0x1a1, 0x19f, 0x19e, 0x1ab}) set_pbyte(off, specials::kDisabledFlag);
            for (int x = 0; x < 0x20; ++x) {
                for (int y = 0; y < 0x20; ++y) {
                    if (current_tile(x, y) == 255) set_town_tile(x, y, 0);
                }
            }
        });
        return true;
    case 2:
        set_pbyte(0x48c, specials::kDisabledFlag);
        run_exe_dialog(0xfc2);
        return true;
    case 11:
        ask_exe(0xfbe, [this] {
            set_outdoor_pos(4, 5, 0x1e, 0x22);
            change_town(0x1f, 0x15, 0x39);
        });
        return true;
    case 12:
        ask_exe(0xfbe, [this] {
            set_outdoor_pos(4, 6, 0x24, 3);
            change_town(0x1d, 0x20, 6);
        });
        return true;
    case 14:
        ask_exe(0xfbe, [this] {
            set_outdoor_pos(5, 6, 0x13, 0x11);
            change_town(0x36, 5, 0x12);
        });
        return true;
    default:
        return false;
    }
}

} // namespace e3

namespace e3 {

// ---------------------------------------------------------------------------
// Plagues (town entry, FUN_10d8_0107 in Code28)
// ---------------------------------------------------------------------------
//
// Towns 0, 4, 8, 12 and 16 each have three worse versions (town + 1..3). The
// town shown is base + the number of stage days D for which
// FUN_10d0_54b8(D, plague) holds: today >= D + 20 and the plague's stop day
// (party + 0x84fd + 2 * plague, 30000 until stopped) >= D + 20. So a plague
// keeps getting worse until the day it is stopped, then stays as it was.

namespace {
constexpr int kPlagueStageDays[5][3] = {
    {10, 25, 55}, {50, 70, 105}, {95, 130, 170}, {120, 165, 210}, {140, 200, 250}};
constexpr int kStopDaysOff = 0x84fd;
} // namespace

bool Engine::event_day_passed(int day, int idx) const {
    // FUN_10d0_54b8: index 8 has no stop day.
    return (idx == 8 || day + 20 <= pword(kStopDaysOff + idx * 2)) && day + 20 <= current_day();
}

int Engine::plague_stage(int plague_idx) const {
    if (plague_idx < 0 || plague_idx > 4) return 0;
    int stage = 0;
    for (int s = 0; s < 3; ++s) {
        if (event_day_passed(kPlagueStageDays[plague_idx][s], plague_idx)) stage = s + 1;
    }
    return stage;
}

bool Engine::plague_stopped(int plague_idx) const {
    return plague_idx >= 0 && plague_idx < 5 && pword(kStopDaysOff + plague_idx * 2) < 30000;
}

int Engine::plague_town(int town) {
    if (town != 0 && town != 4 && town != 8 && town != 12 && town != 16) return town;
    const int p = town / 4;
    if (town == 12 && pbyte(0x105) < 2) set_pbyte(0x105, 1);
    const int shown = town + plague_stage(p);
    // Horses kept in this town move to the version now shown.
    for (auto& h : horses_) {
        if (h.exists == 1 && h.which_town >= town && h.which_town < town + 4) h.which_town = static_cast<int16_t>(shown);
    }
    return shown;
}

void Engine::init_party_record_defaults() {
    for (int i = 0; i < 20; ++i) set_pword(kStopDaysOff + i * 2, 30000); // Code23, new party
    set_pbyte(0x7bb2, 1);    // job 1
    set_pword(0x7c2a, 1);    // on day 1
}

// ---------------------------------------------------------------------------
// Special deaths (FUN_10c0_5051, Code25): after the kill flag is set, the
// creature's byte 9 picks an event from the table at CS:57e2.
// ---------------------------------------------------------------------------

void Engine::special_death(const TownCreature& m) {
    auto clear_town = [this] {
        for (auto& c : active_creatures_) c.active = false;
    };
    const int g = m.group;
    switch (m.kill_flag) {
    case 8:
        if (g == 0x68 || g == 0x69 || g == 0x39) run_exe_dialog(0xfc8);
        break;
    case 9:
        if (g == 0x1c) {
            run_exe_dialog(0xcd9);
            party_award_xp(20);
        }
        if (g == 0x1d) {
            run_exe_dialog(0xce0);
            party_award_xp(20);
            set_pbyte(0x1a4, 6);
        }
        if (g == 0x47) {
            run_exe_dialog(0xe7e);
            party_award_xp(20);
            set_pbyte(0x353, 1);
        }
        if (g >= 0xa7 && g <= 0xaa) run_exe_dialog(0xe12);
        if (g == 0x3c) { // the Golem plague's controller: plague 3 stops
            run_exe_dialog(0xe10);
            run_exe_dialog(0xe11);
            set_pword(0x46, 1);
            set_pword(kStopDaysOff + 3 * 2, static_cast<int16_t>(current_day()));
            clear_town();
            set_pbyte(0xc8c, 1);
            add_job(0xd);
            party_award_xp(0x19);
        }
        break;
    case 200:
        town_text(0x21);
        set_pbyte(0x84dd, 0);
        break;
    case 201: // the slime creator: plague 0 stops
        set_pbyte(0xc85, 1);
        run_exe_dialog(0xca5);
        party_award_xp(0x19);
        clear_town();
        add_job(6);
        set_pword(kStopDaysOff, static_cast<int16_t>(current_day()));
        break;
    case 202:
        run_exe_dialog(0xd90);
        add_job(0x1b);
        set_pbyte(0x84b4, 0);
        set_pbyte(0x263, 1);
        set_pword(0x4c, 0);
        set_pword(0x54, 0);
        break;
    case 203:
        list_text(0x41, 0x2f);
        set_pbyte(0x46b, 1);
        set_pbyte(0x465, specials::kDisabledFlag);
        set_pbyte(0x46a, 1);
        set_pbyte(0x469, 1);
        if (auto* c = creature_by_start(1)) c->active = false;
        break;
    case 205:
        list_text(0x3d, 0x19, 0x1a);
        set_pbyte(0x28f, specials::kDisabledFlag);
        set_pbyte(0x295, 1);
        set_pbyte(0xb0f, 1);
        break;
    case 206: // this death kills the party
        list_text(0x42, 0xa);
        party_set_status(2);
        break;
    case 207:
        list_text(0x42, 0x16);
        set_pbyte(0x49d, 1);
        trigger_town_hostility("The town is roused!");
        break;
    case 208:
        if (current_tile(9, 3) != 0) {
            list_text(0x3e, 0xe);
            set_town_tile(9, 3, 0);
            set_pbyte(0x2ef, 2);
        }
        break;
    case 209:
        set_pbyte(0x1f5, static_cast<uint8_t>(pbyte(0x1f5) + 1));
        if (pbyte(0x1f5) < 3) {
            run_exe_dialog(0xd20);
        } else {
            run_exe_dialog(0xd21);
            clear_town();
        }
        break;
    case 210:
        set_pbyte(0x2f8, static_cast<uint8_t>(pbyte(0x2f8) + 1));
        if (pbyte(0x2f8) < 3) {
            run_exe_dialog(0xe24);
        } else {
            run_exe_dialog(0xe25);
            clear_town();
        }
        break;
    default:
        break;
    }
}

// ---------------------------------------------------------------------------
// Talk specials: node types 100..170 (FUN_1020_2eb0, Code5). Each picks one or
// two responses from string list 15 and may change plot bytes.
// ---------------------------------------------------------------------------

namespace {
// FUN_1070_06f4: an item matches when byte 10 of its record equals `cls`.
bool item_matches(const PcItem& it, int cls) { return it.variety != 0 && it.raw[10] == cls; }
} // namespace

// FUN_1070_079e: removes one item of class `cls` from the first living PC who
// has one (a charge if it has more than one). True if one was taken.
bool Engine::take_item_of_class(int cls) {
    for (auto& pc : party_pcs_) {
        if (pc.main_status != 1) continue;
        for (size_t i = 0; i < pc.items.size(); ++i) {
            auto& it = pc.items[i];
            if (!item_matches(it, cls)) continue;
            if (it.charges >= 2) {
                --it.charges;
                it.raw[7] = it.charges;
            } else {
                pc.items.erase(pc.items.begin() + static_cast<ptrdiff_t>(i));
            }
            return true;
        }
    }
    return false;
}

// FUN_1070_0564 / FUN_1070_0464: gives master item `item` to the first living
// PC with room; `charges` > 0 overrides its charges. True if given.
bool Engine::give_master_item(int item, int charges) {
    if (item < 0 || static_cast<size_t>(item) >= tables_.master_items.size()) return false;
    for (auto& pc : party_pcs_) {
        if (pc.main_status != 1 || pc.items.size() >= 24) continue;
        PcItem it = make_pc_item(item);
        if (charges > 0) it.charges = static_cast<uint8_t>(charges);
        log(pc.name + " receives " + it.full_name + ".");
        pc.items.push_back(std::move(it));
        return true;
    }
    log("Nobody has room for it.");
    return false;
}

bool Engine::pay_gold(int amount) {
    if (party_gold_ < static_cast<uint32_t>(amount)) return false;
    party_gold_ -= static_cast<uint32_t>(amount);
    return true;
}

void Engine::talk_special(int node, const TalkTopic& tp) {
    int r1 = 1, r2 = 0;
    bool end_talk = false;
    auto gold = [this](int n) { party_gold_ = static_cast<uint32_t>(std::max<int64_t>(0, static_cast<int64_t>(party_gold_) + n)); };
    auto flag = [this](int off) { return pbyte(off); };
    auto set = [this](int off, int v) { set_pbyte(off, static_cast<uint8_t>(v)); };
    auto inc = [this](int off) { set_pbyte(off, static_cast<uint8_t>(pbyte(off) + 1)); };
    auto count_sold = [this](int cls) {
        int n = 0;
        while (take_item_of_class(cls)) ++n;
        return n;
    };
    // Report deliveries at 0xc85/0xc87/0xc8a/0xc8c: 2 = reported, 3 = rewarded.
    auto reward_once = [&](int off, int resp, int item) {
        r1 = resp;
        set(off, give_master_item(item) ? 3 : 2);
    };
    auto partner_leaves = [this] {
        if (talk_.creature_idx >= 0 && static_cast<size_t>(talk_.creature_idx) < active_creatures_.size()) {
            auto& c = active_creatures_[static_cast<size_t>(talk_.creature_idx)];
            c.active = false;
            on_monster_killed(c);
        }
    };
    switch (node) {
    case 100: // Levy's per diem, once a day
        if (current_day() == flag(0x15d)) {
            r1 = 2;
        } else {
            gold(0x19);
            set(0x15d, current_day());
            r1 = 1;
        }
        break;
    case 101: // a potion for each reported success
        if (flag(0xc85) == 2) reward_once(0xc85, 4, 0x107);
        else if (flag(0xc87) == 2) reward_once(0xc87, 5, 0x173);
        else if (flag(0xc8a) == 2) reward_once(0xc8a, 6, 0x150);
        else if (flag(0xc8c) == 2) reward_once(0xc8c, 7, 0xf5);
        else if (flag(0xc91) == 4) {
            r1 = 0x8b;
            set(0xc91, give_master_item(0x9d) ? 5 : 4);
        } else r1 = 3;
        break;
    case 102: // Elisa's lunches, once a day
        if (current_day() == flag(0x15e)) {
            r1 = 8;
        } else {
            party_food_ += 8;
            set(0x15e, current_day());
            r1 = 9;
        }
        break;
    case 103: // hand in evidence (special items 26..29)
        if (pword(0x40) > 0) {
            add_job(0x16);
            set_pword(0x40, 0);
            set(0xc96, 1);
            r1 = 10;
        } else if (pword(0x42) > 0) {
            add_job(0x17);
            set_pword(0x42, 0);
            set(0xc97, 1);
            r1 = 0xb;
        } else if (pword(0x44) > 0) {
            add_job(0x18);
            set_pword(0x44, 0);
            set(0xc9e, 1);
            r1 = 0xc;
        } else if (pword(0x46) > 0) {
            add_job(0x19);
            set_pword(0x46, 0);
            set(0xc93, 1);
            run_exe_dialog(0x808);
            set(0x84dc, 1);
            r1 = 0x1b;
            set(0x225, 1);
        } else r1 = 0x1a;
        break;
    case 104:
        if (flag(0xc95) == 0) r1 = 0xd;
        else {
            r1 = 0xe;
            r2 = 0x18;
            set(0x15a, 1);
        }
        break;
    case 105: // spells for reports on the slimes and roaches
        if (flag(0xc85) && flag(0xc87)) { r1 = 0x10; r2 = 0x11; }
        else if (flag(0xc85)) r1 = 0x10;
        else if (flag(0xc87)) r1 = 0x11;
        else r1 = 0xf;
        if (flag(0xc85)) { party_learn_spell(0x1f); party_learn_spell(0x24); }
        if (flag(0xc87)) { party_learn_spell(0x28); party_learn_spell(0x2b); }
        break;
    case 106: // spells for reports on the troglodytes and golems
        if (flag(0xc8a) && flag(0xc8c)) { r1 = 0x13; r2 = 0x14; }
        else if (flag(0xc8a)) r1 = 0x13;
        else if (flag(0xc8c)) r1 = 0x14;
        else r1 = 0x12;
        if (flag(0xc8a)) { party_learn_spell(0x32); party_learn_spell(0x34); }
        if (flag(0xc8c)) { party_learn_spell(0x36); party_learn_spell(0x39); }
        break;
    case 107:
        switch (flag(0xc90)) {
        case 0: r1 = 0x1c; break;
        case 1: case 2: case 3:
            set(0x84db, 1);
            r1 = 0x15;
            r2 = 0x19;
            if (flag(0xc90) < 3) inc(0xc90);
            break;
        case 4: r1 = 0x16; inc(0xc90); break;
        default: r1 = 0x17; break;
        }
        break;
    case 108:
        switch (flag(0xc91)) {
        case 0: case 3: case 4: case 5:
            r1 = flag(0xc91) == 0 ? 0x1d : 0x1f;
            if (flag(0xc92) == 0 || pword(0x18) != 0) {
                if (flag(0xc91) == 0 && (flag(0xc85) || flag(0xc87) || flag(0xc8a) || flag(0xc8c))) r1 = 0x1e;
            } else {
                r1 = 0x20;
            }
            break;
        case 1: case 2: r1 = 0x24; break;
        default: break;
        }
        break;
    case 109:
        if (pword(0x48) < 1) {
            r1 = flag(0x21c) + 0x21;
        } else {
            r1 = 0x22;
            if (give_master_item(0xd3)) {
                set(0x21c, 2);
                set_pword(0x48, 0);
            }
        }
        break;
    case 110:
        if (pword(0x4a) < 1) {
            r1 = flag(0x223) + 0x25;
        } else {
            r1 = 0x26;
            set_pword(0x3e, 1);
            set_pword(0x4a, 0);
            set(0x223, 2);
        }
        break;
    case 112: case 113: case 114:
        if (pword(0x8511) > 20000) {
            set(0x22b, node - 0x6f);
            r2 = 0x2d;
            r1 = node - 0x46;
            set_pword(0x8511, static_cast<int16_t>(current_day()));
            break;
        }
        [[fallthrough]];
    case 111:
        if (pword(0x8511) < 20001) {
            if (current_day() - pword(0x8511) < 4) {
                r1 = 0x34;
            } else {
                if (auto* c = creature_by_start(1)) c->active = false;
                if (auto* c = creature_by_start(2)) c->active = false;
                r1 = 0x32;
                r2 = 0x33;
            }
        } else {
            r1 = 0x28;
            r2 = 0x29;
        }
        break;
    case 115:
        if (flag(0x22b) == 0) {
            talk_.body = tp.response + (tp.resp2.empty() ? "" : "\n\n" + tp.resp2);
            return;
        }
        r1 = flag(0x22b) + 0x2d;
        r2 = 0x31;
        break;
    case 116: // buy the boat for 500
        if (boats_[2].property == 0) r1 = 0x3a;
        else if (party_gold_ < 500) r1 = 0x38;
        else {
            r1 = 0x39;
            gold(-500);
            boats_[2].property = 0;
        }
        break;
    case 117:
        if (flag(0xbc9) == 0 || flag(0x22e) != 0) r1 = flag(0x22e) + 0x35;
        else {
            set(0x22e, 2);
            r1 = 0x36;
            gold(300);
        }
        break;
    case 118:
        if (flag(0xa3) == 0) {
            r1 = 0x3e;
            r2 = 0x3f;
            set(0xa3, 1);
            set(0xc84, 1);
            add_job(5);
        } else if (flag(0xc85) == 0 || flag(0xa3) != 1) {
            r1 = flag(0xc85) == 0 ? 0x40 : 0x43;
        } else {
            party_award_xp(0xa);
            gold(1500);
            set(0xa3, 2);
            r1 = 0x41;
            r2 = 0x42;
        }
        break;
    case 119: { // 10 gold each for item class 0x6f
        const int n = count_sold(0x6f);
        if (n == 0) { r1 = 0x3b; r2 = 0x3c; }
        else { r1 = 0x3d; gold(n * 10); }
        break;
    }
    case 120: // a horse for 1000
        if (flag(0x53d) == 2) r1 = 0x47;
        else if (flag(0x53d) == 0) { r1 = 0x44; set(0x53d, 1); }
        else if (!pay_gold(1000)) r1 = 0x45;
        else {
            r1 = 0x46;
            horses_[1].property = 0;
            inc(0x53d);
        }
        break;
    case 121:
        if (flag(0x549) == 0) {
            if (flag(0x548) < 2) { r1 = 0x48; r2 = 0x49; set(0x548, 1); }
            else { r1 = 0x4c; party_learn_spell(0x73); party_learn_spell(0x75); }
        } else {
            r1 = 0x4a;
            r2 = 0x4b;
            set(0x549, 0);
            party_learn_spell(0x73);
            party_learn_spell(0x75);
            set(0x548, 2);
        }
        break;
    case 122:
        party_learn_spell(0x74);
        r1 = 0x4d;
        break;
    case 123:
        switch (flag(0x262)) {
        case 0: r1 = 0x4e; r2 = 0x4f; inc(0x262); break;
        case 1: r1 = 0x50; break;
        case 2:
            set(0x262, 3);
            r1 = 0x50; // replaced once the dialog is answered
            run_exe_dialog(0xd91, [this](int button) {
                if (button > 1) {
                    add_job(0x1f);
                    talk_.body = special_text(15, 0x51) + "\n\n" + special_text(15, 0x52);
                } else {
                    set_pword(0x54, 0);
                    talk_.body = special_text(15, 0x53);
                }
            });
            break;
        case 3: r1 = pword(0x54) == 0 ? 0x55 : 0x54; break;
        default: break;
        }
        break;
    case 124:
        if (flag(0x55b) == 0) {
            if (pword(0x56) < 1) { r1 = 0x56; r2 = 0x57; set(0xb3f, 1); }
            else {
                r1 = 0x58; r2 = 0x59;
                party_learn_spell(0x10); party_learn_spell(0x11);
                set(0x55b, 1);
                set_pword(0x56, 0);
            }
        } else {
            r1 = 0x5a;
            party_learn_spell(0x10);
            party_learn_spell(0x11);
        }
        break;
    case 125: case 126: case 127: case 128: case 129: { // five questions, dialogs 0x10ae..0x10b2
        const int off = 0x4fd + node;
        if (flag(off) == 0) {
            run_exe_dialog(static_cast<uint16_t>(node + 0x1031), [this, inc](int button) {
                if (button > 1) {
                    inc(0x57f);
                    talk_.body = special_text(15, 0x5b);
                } else {
                    inc(0x580);
                    talk_.body = special_text(15, 0x5c);
                }
            });
            r1 = 0x5b;
        } else {
            r1 = 0x5d;
        }
        set(off, 1);
        break;
    }
    case 130: // joining Anama
        switch (flag(0xac)) {
        case 0:
            if (pword(0x5a) < 1) {
                if (flag(0x580) >= 3) r1 = 0x60;
                else if (flag(0x57f) < 3) { r1 = 0x5e; r2 = 0x5f; }
                else {
                    r1 = 0x6f;
                    ask_exe(0xbe7, [this] {
                        run_exe_dialog(0xbe8);
                        set_pbyte(0xac, 3);
                        set_pword(0x5a, 1);
                        add_job(0x20);
                        for (auto& pc : party_pcs_) {
                            if (pc.main_status <= 0) continue;
                            pc.skills[10] = static_cast<int16_t>(std::min(7, pc.skills[10] + std::max<int>(2, pc.skills[9])));
                            pc.skills[9] = 0;
                            for (int s = 30; s < 62; ++s) pc.priest_spells[static_cast<size_t>(s)] = 0;
                            pc.max_sp = static_cast<int16_t>(pc.max_sp + 6);
                        }
                        talk_.body = special_text(15, 0x70);
                    });
                }
            } else {
                r1 = 99;
                r2 = 100;
                set(0x580, 5);
                set_pword(0x5a, 0);
            }
            break;
        case 1: case 2: r1 = 0x62; break;
        case 3: r1 = 0x61; break;
        default: break;
        }
        break;
    case 131:
        if (flag(0xc87) == 0) {
            if (flag(0xca) == 0) { add_job(0x1a); r1 = 0x65; r2 = 0x66; set(0xca, 1); }
            else r1 = 0x67;
        } else if (flag(0xca) < 2) {
            r1 = 0x68; r2 = 0x69;
            if (give_master_item(0x136)) set(0xca, 2);
        } else r1 = 0x6a;
        break;
    case 132:
        if (pword(0x5c) < 1) {
            if (flag(0xc0) == 0) { set(0xc0, 1); r1 = 0x6c; r2 = 0x6d; }
            else r1 = 0x6e;
        } else r1 = 0x6b;
        break;
    case 133:
        if (flag(0xa83) < 2) { r1 = 0x71; set(0xa83, 1); }
        else { r1 = flag(0xa83) + 0x70; r2 = 0x74; set(0x84e1, 1); }
        break;
    case 134:
        if (flag(0x5ce) == 0) {
            if (flag(0x849f) == 0) r1 = 0x75;
            else { r1 = 0x76; set(0x5ce, 1); set_pword(0x58, 1); }
        } else r1 = 0x77;
        break;
    case 135:
        switch (flag(0x5e8)) {
        case 0: r1 = 0x78; r2 = 0x79; inc(0x5e8); break;
        case 1:
            if (flag(0x281) == 0) r1 = 0x7a;
            else { r1 = 0x7b; inc(0x5e8); gold(1000); }
            break;
        case 2: r1 = 0x7c; r2 = 0x7d; inc(0x5e8); break;
        case 3:
            if (pword(0x7988) < 0x26) r1 = 0x7e;
            else { give_master_item(0x58); r1 = 0x7f; r2 = 0x80; inc(0x5e8); }
            break;
        case 4: r1 = 0x80; break;
        default: break;
        }
        break;
    case 136:
        if (flag(0x5e9) < 2) {
            if (flag(0x5e9) == 1 && pword(0x50) > 0) {
                set_pword(0x50, 0);
                set(0x5e9, 2);
                party_learn_spell(6);
                r1 = 0x83; r2 = 0x84;
            } else {
                r1 = 0x81; r2 = 0x82;
                set(0x5e9, 1);
                set(0x3df, 1);
            }
        } else r1 = 0x85;
        break;
    case 137: { // 100 gold each for item class 0x84
        const int n = count_sold(0x84);
        if (n == 0) r1 = 0x87;
        else { r1 = 0x86; gold(n * 100); }
        break;
    }
    case 138: r1 = 0x88; set_town_tile(26, 8, 2); break;
    case 139: r1 = 0x89; set_town_tile(14, 21, 2); break;
    case 140:
        r1 = 0x8a;
        trigger_town_hostility("You are attacked!");
        if (auto* c = creature_by_start(5)) { c->x = 0x1e; c->y = 0x18; }
        end_talk = true;
        set(0x291, specials::kDisabledFlag);
        set(0x292, specials::kDisabledFlag);
        break;
    case 141:
        if (flag(0xe8) == 0) { r1 = 0x8c; r2 = 0x8d; set(0xe8, 1); }
        else if (flag(0xe8) == 1) {
            if (flag(0xf1) == 0) r1 = 0x8f;
            else if (flag(0xf2) == 0) r1 = 0x8e;
            else { r1 = 0x90; set(0xe8, 2); set_pword(0x5e, 1); add_job(0x1c); }
        } else if (flag(0xe8) == 2) {
            if (pword(0x62) < 1) {
                if (flag(0x1a4) == 7 || flag(0xc8a) != 0) {
                    r1 = 0xd9; set(0xe8, 3); set_pword(0x62, 0); set_pword(0x5e, 0);
                } else r1 = 0x91;
            } else {
                r1 = 0x92; r2 = 0x93; set(0xe8, 3); set_pword(0x62, 0);
            }
        } else r1 = 0x94;
        break;
    case 142:
        if (flag(0xe8) == 0) r1 = 0x95;
        else if (flag(0xf2) == 1) r1 = 0x99;
        else if (flag(0x47f) == 0) { r1 = 0x96; r2 = 0x97; }
        else { r1 = 0x98; set(0xf2, 1); }
        break;
    case 143:
        if (flag(0xe8) == 0) r1 = 0x9a;
        else if (flag(0xf1) == 0) {
            if (flag(0xfb) == 0) { r1 = 0x9b; r2 = 0x9c; set(0xfb, 1); }
            else if (party_gold_ < 1000) r1 = 0x9f;
            else { r1 = 0x9d; gold(-1000); set(0xf1, 1); }
        } else r1 = 0x9e;
        break;
    case 144:
        if (flag(0xe7) == 0) { r1 = 0xa0; set(0xe7, 1); }
        else if (flag(0xe7) == 2) r1 = 0xa4;
        else if (pword(0x60) < 1) r1 = 0xa1;
        else {
            r1 = 0xa2; r2 = 0xa3;
            set_pword(0x60, 0);
            inc(0xe7);
            party_food_ += 500;
            party_award_xp(0xa);
        }
        break;
    case 145:
        if (flag(0xe7) == 2) r1 = 0xa7;
        else if (pword(0x60) < 1) { r1 = 0xa5; set(0xde, 1); }
        else r1 = 0xa6;
        break;
    case 146: // horses at 500, up to three (horses 4..6)
        if (flag(0x5e7) < 3) {
            if (party_gold_ < 500) r1 = 0xba;
            else {
                r1 = 0xb8;
                horses_[static_cast<size_t>(3 + flag(0x5e7))].property = 0;
                gold(-500);
                inc(0x5e7);
            }
        } else r1 = 0xb9;
        break;
    case 147:
        if (flag(0x5e6) == 1) r1 = 0xb7;
        else if (party_gold_ < 500) r1 = 0xb6;
        else { gold(-500); r1 = 0xb5; set(0x5e6, 1); }
        break;
    case 148:
        if (flag(0x654) == 1) {
            r1 = 0xad; r2 = 0xae;
            if (give_master_item(0x198)) set(0x654, 0);
        } else if (flag(0x654) < 2) {
            if (flag(0x655) == 0) { r1 = 0xa8; set(0x655, 1); }
            else if (pword(0x56) == 0) r1 = 0xa9;
            else if (party_gold_ < 1000) r1 = 0xaa;
            else { r1 = 0xab; set(0x654, 100); gold(-1000); set_pword(0x56, 0); }
        } else r1 = 0xac;
        break;
    case 149:
        if (flag(0x64b) == 1) r1 = 0xb4;
        else if (party_gold_ < 2000) r1 = 0xb3;
        else { gold(-2000); r1 = 0xb2; give_master_item(0x1f, 0xb3); set(0x64b, 1); }
        break;
    case 150: { // 50 gold each for item class 0x67
        const int n = count_sold(0x67);
        if (n == 0) r1 = 0xb0;
        else { r1 = 0xaf; gold(n * 0x32); }
        break;
    }
    case 151:
        r1 = 0xbb;
        party_learn_spell(0x6c);
        end_talk = true;
        break;
    case 152:
        if (pword(0x5c) == 0) r1 = flag(0x119) == 0 ? 0xbc : 0xbf;
        else { set_pword(0x5c, 0); r1 = 0xbd; r2 = 0xbe; set(0x119, 1); gold(1000); }
        break;
    case 153:
        if (current_tile(13, 21) == 0x84) { r1 = 0xc0; set_town_tile(0xd, 0x15, 0x86); }
        else r1 = 0xc1;
        break;
    case 154:
        if (flag(0x123) == 0) {
            if (flag(0xac) == 3) r1 = 0xc5;
            else if (party_gold_ < 2500) r1 = 0xc2;
            else { gold(-2500); r1 = 0xc4; set_pword(0x5a, 1); set(0x123, 1); }
        } else r1 = 0xc3;
        break;
    case 155:
        if (flag(0x122) == 0) {
            r1 = 0xc6; r2 = 0xcf; set(0x122, 1); add_job(0x21);
        } else {
            r1 = 199;
            for (int off : {0x68, 0x6a, 0x6c, 0x66}) {
                if (pword(off) > 0) { set_pword(off, 0); gold(300); r1 = 200; break; }
            }
            r2 = 0xc9;
            for (int off : {0xc3b, 0xc2f, 0xc30, 0xc31}) {
                if (flag(off) == 1) { set(off, 2); gold(500); r2 = 0xca; break; }
            }
        }
        break;
    case 156:
        if (flag(0xc8e) == 2) r1 = 0xce;
        else if (flag(0x10e) == 0) { r1 = 0xcb; r2 = 0xcc; add_job(0xf); set(0xc8e, 1); set(0x10e, 1); }
        else r1 = 0xcd;
        break;
    case 157: // horses at 600, up to four (horses 7..10)
        if (flag(0x111) == 4) r1 = 0xd2;
        else if (party_gold_ < 600) r1 = 0xd1;
        else {
            r1 = 0xd0;
            gold(-600);
            horses_[static_cast<size_t>(7 + flag(0x111))].property = 0;
            inc(0x111);
        }
        break;
    case 158:
        if (flag(0x691) == 0) {
            if (pword(0x64) < 1) r1 = 0xd3;
            else { r1 = 0xd4; set_pword(0x64, 0); set(0x691, 1); }
        } else r1 = 0xd5;
        break;
    case 159:
        if (flag(0x1b0) == 0) { r1 = 0xd6; break; }
        r1 = 0xd7; r2 = 0xd8;
        for (int off : {0xc3b, 0xc2f, 0xc30, 0xc31}) {
            if (flag(off) == 0) {
                set(off, 1);
                break;
            }
        }
        partner_leaves();
        end_talk = true;
        break;
    case 160:
        if (flag(0x975) == 5) { r1 = 0xe4; end_talk = true; }
        else if (flag(0x975) == 3) { r1 = 0xe3; gold(500); set(0x975, 4); }
        else if (flag(0x975) == 4) r1 = 0xe5;
        else if (flag(0x975) == 0) { r1 = 0xe0; r2 = 0xe1; set(0x975, 1); }
        else r1 = 0xe2;
        break;
    case 161:
        if (flag(0x58d) == 0) { r1 = 0xda; r2 = 0xdb; set(0x58d, 1); }
        else if (flag(0x58d) == 1) r1 = 0xdc;
        else if (flag(0x58d) == 2) { r1 = 0xdd; r2 = 0xde; if (give_master_item(0x178)) inc(0x58d); }
        else r1 = 0xdf;
        break;
    case 162:
        if (flag(0x2da) == 0) { r1 = 0xe6; r2 = 0xe7; set(0x2da, 1); }
        else if (flag(0x2d7) == 0) r1 = 0xec;
        else if (flag(0x2da) == 1) { r1 = 0xe9; r2 = 0xed; party_learn_spell(0xa0); inc(0x2da); }
        else r1 = 0xe9;
        break;
    case 163:
        if (flag(0x2da) < 2) r1 = 0xeb;
        else {
            r1 = 0xea;
            set(0x2db, 1);
            end_talk = true;
            if (auto* c = creature_by_start(15)) c->active = false;
            if (auto* c = creature_by_start(16)) c->active = false;
        }
        break;
    case 164:
        if (flag(0x2c5) == 2) r1 = 0xf5;
        else if (flag(0x2c5) == 0) { r1 = 0xee; r2 = 0xef; set(0x2c5, 1); }
        else if (pword(0x56) < 1 || flag(0x4a4) == 0) {
            if (pword(0x56) >= 1) r1 = 0xf2;
            else if (flag(0x4a4) == 0) { r1 = 0xf0; r2 = 0xef; }
            else r1 = 0xf1;
        } else {
            if (!give_master_item(0x199)) give_master_item(0x199, -1);
            set_pword(0x56, 0);
            add_job(0x1e);
            set(0x2c5, 2);
            r1 = 0xf3; r2 = 0xf4;
        }
        break;
    case 165:
        if (flag(0xc8c) == 0) {
            if (flag(0x136) == 0) {
                if (!flag(0xc85) && !flag(0xc87) && !flag(0xc8a)) { r1 = 0xf6; r2 = 0xf7; }
                else { r1 = 0xf8; r2 = 0xf9; set(0x136, 1); }
            } else r1 = 0xfb;
        } else { r1 = 0xfa; set(0x136, 1); }
        break;
    case 166: // horses at 750, up to three (horses 12..14)
        if (flag(0x6c3) < 3) {
            if (party_gold_ < 750) r1 = 0xfd;
            else {
                r1 = 0xfc;
                horses_[static_cast<size_t>(12 + flag(0x6c3))].property = 0;
                gold(-750);
                inc(0x6c3);
            }
        } else r1 = 0xfe;
        break;
    case 167:
        r1 = 0xff;
        party_learn_spell(0x79);
        break;
    case 168:
        if (flag(0x73b) == 0) {
            if (!pay_gold(4000)) r1 = 0x101;
            else { set(0x73b, 1); r1 = 0x100; }
        } else r1 = 0x102;
        break;
    case 169:
        if (flag(0xc8a) == 0 && flag(0xc8c) == 0) {
            if (flag(0x1e0) == 0) { r1 = 0x103; r2 = 0x104; set(0x1e0, 1); }
            else r1 = 0x105;
        } else { r1 = 0x106; set_town_tile(0x33, 0x28, 0x7c); }
        break;
    case 170:
        if (pword(0x3a) == 1) r1 = 0x109;
        else if (flag(0xc94) == 0) { r1 = 0x107; r2 = 0x108; set_pword(0x3a, 1); add_job(0x10); set(0xc94, 1); }
        else if (flag(0x925) == 0) {
            r1 = 0x10a; r2 = 0x10b; set(0x925, 1); add_job(0x12); set_pword(0x3c, 0); set(0xc8f, 1);
        } else r1 = 0x10c;
        break;
    default:
        talk_.body = tp.response;
        return;
    }
    talk_.body = special_text(15, r1);
    if (r2 != 0) talk_.body += "\n\n" + special_text(15, r2);
    if (end_talk) { // the EXE closes the conversation (DS:49a0 = 1)
        talk_.active = false;
        show_popup(talk_.title, talk_.body);
    }
}

} // namespace e3
