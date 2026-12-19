// Per-map special handlers ported from EXILE3.EXE.
//
// Each handler mirrors one function of the original executable; the comment
// on it names that function so the port can be checked against the
// decompiled reference. See docs/specials.md for the helper catalogue and
// how memory references map to stuff_done flags.

#include "engine.hpp"
#include "engine_internal.hpp"

#include <algorithm>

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
    if (buttons.size() >= 2) {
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

// FUN_10b0_958e: damages every living PC.
void Engine::damage_party(int amount, const std::string& cause) {
    for (auto& pc : party_pcs_) {
        if (pc.main_status != 1 || pc.cur_health <= 0) continue;
        pc.cur_health = static_cast<int16_t>(std::max(0, pc.cur_health - amount));
    }
    if (sfx_enabled_) assets_.play_sound(kSfxFire);
    log(cause + " (-" + std::to_string(amount) + " HP to each PC)");
    check_party_wipe();
}

// FUN_10c0_0000 dispatch: town number -> handler.
bool Engine::run_ported_town_special(int tid, int sid) {
    if (tid >= 0 && tid <= 3) return town_special_krizsan(sid);
    return false;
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
            damage_party(25, "The rune explodes!");
        });
        return true;
    case 3:
    case 4: // trapped warehouse floor (FUN_10e0_03ae). The exact trap type is
            // not recovered yet, so the engine's own trap check stands in.
        if (sdf(tid, sid) != 0) return true;
        run_exe_dialog(3002, [this, tid, sid](int button) {
            if (button == 1) return; // Flee
            set_sdf(tid, sid, specials::kDisabledFlag);
            check_and_disarm_trap(town_x_, town_y_);
        });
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
    case 6: // ring on a dissolved body (FUN_10e0_00ec, item 322 = special item 22)
        if (sdf(tid, sid) != 0) return true;
        run_exe_dialog(3005, [this, tid, sid](int button) {
            if (button == 1) return;
            spec_items_[22] = 1;
            set_sdf(tid, sid, specials::kDisabledFlag);
            log("You take the ring.");
        });
        return true;
    case 11: // ruined shipyard description
        run_exe_dialog(3004);
        return true;
    default:
        return false;
    }
}

} // namespace e3
