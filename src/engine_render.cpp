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

SDL_Color Engine::minimap_color(uint8_t t) const {
    const uint8_t b = tables_.terrain_blocked[t];
    if (t >= 50 && t <= 62) return {40, 80, 170, 255};
    if (t == 71 || t == 75 || t == 76) return {200, 75, 30, 255};
    if (b == 5) return {90, 80, 75, 255};
    if (b == 1) return {150, 90, 140, 255};
    if (b == 4) return {40, 100, 45, 255};
    if (b == 3) return {60, 95, 165, 255};
    if (t <= 1) return {70, 65, 60, 255};
    if (t <= 4) return {70, 135, 55, 255};
    return {150, 135, 100, 255};
}

void Engine::render_title() {
    SDL_SetRenderDrawColor(renderer_, 10, 10, 16, 255);
    SDL_RenderClear(renderer_);
    if (auto* st = assets_.start_screen()) {
        SDL_Rect dst{0, 0, kLogicalW, kLogicalH};
        SDL_RenderCopy(renderer_, st, nullptr, &dst);
    }
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 210);
    SDL_Rect banner{36, 386, 568, 80};
    SDL_RenderFillRect(renderer_, &banner);
    SDL_SetRenderDrawColor(renderer_, 205, 180, 115, 255);
    SDL_RenderDrawRect(renderer_, &banner);

    SDL_Rect bclip{40, 388, 560, 76};
    SDL_RenderSetClipRect(renderer_, &bclip);
    assets_.draw_text(renderer_, assets_.font_ui(),
                      "Exile III C++ Engine (v1.1) — N: New Party | L: Load | Esc: Quit",
                      48, 394, {245, 225, 165, 255});

    std::ostringstream slots;
    slots << "Quick Load: ";
    for (size_t i = 0; i < saves_.size() && i < 4; ++i) {
        if (i > 0) slots << " | ";
        slots << "[" << (i + 1) << "] " << saves_[i].filename;
    }
    assets_.draw_text(renderer_, assets_.font_tiny(), slots.str(), 48, 420, {220, 220, 225, 255});

    SDL_Rect bnew{48, 442, 120, 20};
    SDL_SetRenderDrawColor(renderer_, 85, 65, 35, 255);
    SDL_RenderFillRect(renderer_, &bnew);
    SDL_SetRenderDrawColor(renderer_, 215, 190, 125, 255);
    SDL_RenderDrawRect(renderer_, &bnew);
    assets_.draw_text(renderer_, assets_.font_tiny(), "New Party (N)", 66, 445, {245, 235, 200, 255});

    SDL_Rect bload{178, 442, 120, 20};
    SDL_SetRenderDrawColor(renderer_, 85, 65, 35, 255);
    SDL_RenderFillRect(renderer_, &bload);
    SDL_SetRenderDrawColor(renderer_, 215, 190, 125, 255);
    SDL_RenderDrawRect(renderer_, &bload);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Load Save (L)", 196, 445, {245, 235, 200, 255});

    assets_.draw_text(renderer_, assets_.font_tiny(),
                      "F10: Settings | F11: Fullscreen | H: Help.",
                      308, 446, {175, 180, 190, 255});
    SDL_RenderSetClipRect(renderer_, nullptr);
    if (save_menu_.active) render_save_menu_panel();
    if (settings_.active) render_settings_panel();
}

void Engine::render_party_create() {
    SDL_SetRenderDrawColor(renderer_, 28, 24, 20, 255);
    SDL_RenderClear(renderer_);
    SDL_Rect box{24, 20, 592, 440};
    SDL_SetRenderDrawColor(renderer_, 236, 226, 196, 255);
    SDL_RenderFillRect(renderer_, &box);
    SDL_SetRenderDrawColor(renderer_, 95, 70, 35, 255);
    SDL_RenderDrawRect(renderer_, &box);

    const SDL_Color ink{25, 20, 15, 255};
    static constexpr const char* kRaces[3] = {"Human", "Nephilim", "Slithzerikai"};
    static constexpr const char* kPresets[5] = {"Fighter", "Archer", "Rogue", "Mage", "Priest"};

    assets_.draw_text(renderer_, assets_.font_ui(), "Create Your Party — Exile III: Ruined World", 42, 34, {120, 35, 20, 255});
    assets_.draw_text(renderer_, assets_.font_tiny(),
                      "Click a hero (or Tab) to edit. Type to rename, click Race/Class/Portrait, then Start Adventure.",
                      42, 58, {75, 60, 40, 255});

    for (int i = 0; i < 6; ++i) {
        const auto& pc = create_.pcs[static_cast<size_t>(i)];
        SDL_Rect r{40, 82 + i * 50, 270, 44};
        create_.row_rects[static_cast<size_t>(i)] = r;
        SDL_SetRenderDrawColor(renderer_, i == create_.selected ? 210 : 224, i == create_.selected ? 222 : 214, i == create_.selected ? 245 : 184, 255);
        SDL_RenderFillRect(renderer_, &r);
        SDL_SetRenderDrawColor(renderer_, i == create_.selected ? 40 : 120, i == create_.selected ? 60 : 95, i == create_.selected ? 140 : 60, 255);
        SDL_RenderDrawRect(renderer_, &r);
        assets_.draw_pc(renderer_, pc.graphic, r.x + 6, r.y + 4, false);
        assets_.draw_text(renderer_, assets_.font_small(),
                          std::to_string(i + 1) + ". " + pc.name + (i == create_.selected ? "_" : ""),
                          r.x + 42, r.y + 6, ink);
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          std::string(kRaces[pc.race]) + "  |  " + kPresets[pc.preset],
                          r.x + 42, r.y + 24, {70, 55, 35, 255});
    }

    const auto& sel = create_.pcs[static_cast<size_t>(create_.selected)];
    SDL_Rect pane{330, 82, 266, 294};
    SDL_SetRenderDrawColor(renderer_, 226, 216, 186, 255);
    SDL_RenderFillRect(renderer_, &pane);
    SDL_SetRenderDrawColor(renderer_, 105, 85, 50, 255);
    SDL_RenderDrawRect(renderer_, &pane);

    assets_.draw_text(renderer_, assets_.font_ui(), "Hero #" + std::to_string(create_.selected + 1) + ": " + sel.name, 344, 94, {25, 35, 110, 255});
    assets_.draw_pc(renderer_, sel.graphic, 448, 126, false);

    auto draw_btn = [&](SDL_Rect r, const std::string& label) {
        SDL_SetRenderDrawColor(renderer_, 196, 178, 134, 255);
        SDL_RenderFillRect(renderer_, &r);
        SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
        SDL_RenderDrawRect(renderer_, &r);
        assets_.draw_text(renderer_, assets_.font_small(), label, r.x + 10, r.y + 5, ink);
    };

    create_.prev_pic_rect = {388, 132, 42, 26};
    create_.next_pic_rect = {494, 132, 42, 26};
    draw_btn(create_.prev_pic_rect, "<");
    draw_btn(create_.next_pic_rect, ">");

    create_.race_rect = {348, 182, 230, 28};
    draw_btn(create_.race_rect, std::string("Race: ") + kRaces[sel.race]);

    create_.preset_rect = {348, 220, 230, 28};
    draw_btn(create_.preset_rect, std::string("Class: ") + kPresets[sel.preset]);

    static constexpr const char* kTraits[7] = {
        "None", "Toughness", "Ambidextrous", "Magically Apt", "Nimble Fingers", "Cave Lore", "Recuperation"
    };
    create_.trait_rect = {348, 256, 230, 28};
    draw_btn(create_.trait_rect, std::string("Trait: ") + kTraits[sel.trait % 7]);

    assets_.draw_wrapped_text(renderer_, assets_.font_tiny(),
                              "Type to rename (Backspace deletes). [ ] or < > for portrait.\n"
                              "Starts with 350g, 120 food, gear, spells & 5 skill pts.",
                              348, 294, 230, {65, 55, 40, 255});

    create_.start_rect = {366, 402, 230, 34};
    SDL_SetRenderDrawColor(renderer_, 55, 115, 55, 255);
    SDL_RenderFillRect(renderer_, &create_.start_rect);
    SDL_SetRenderDrawColor(renderer_, 20, 60, 20, 255);
    SDL_RenderDrawRect(renderer_, &create_.start_rect);
    assets_.draw_text(renderer_, assets_.font_ui(), "Start Adventure (Enter)", 382, 410, {245, 245, 230, 255});

    create_.back_rect = {40, 402, 120, 34};
    draw_btn(create_.back_rect, "Back (Esc)");
}

void Engine::render_save_menu_panel() {
    SDL_Rect box{110, 60, 420, 360};
    SDL_SetRenderDrawColor(renderer_, 236, 226, 196, 255);
    SDL_RenderFillRect(renderer_, &box);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &box);

    const SDL_Color ink{25, 20, 15, 255};
    assets_.draw_text(renderer_, assets_.font_ui(),
                      save_menu_.saving ? "Save Game (Choose Slot 1-5)" : "Load Saved Game (Choose 1-8)",
                      128, 72, {115, 35, 20, 255});

    save_menu_.hit_rects.clear();
    int y = 104;
    if (save_menu_.saving) {
        static constexpr const char* kSaveSlots[5] = {
            "exile3_slot1.sav", "exile3_slot2.sav", "exile3_slot3.sav", "exile3_slot4.sav", "exile3_save.sav"
        };
        for (int i = 0; i < 5; ++i) {
            SDL_Rect r{126, y, 388, 44};
            SDL_SetRenderDrawColor(renderer_, 222, 212, 180, 255);
            SDL_RenderFillRect(renderer_, &r);
            SDL_SetRenderDrawColor(renderer_, 105, 85, 50, 255);
            SDL_RenderDrawRect(renderer_, &r);
            std::string desc = "(Empty Slot)";
            for (const auto& sg : saves_) {
                if (sg.filename == kSaveSlots[i]) {
                    desc = "Day " + std::to_string(sg.day()) + " | Gold " + std::to_string(sg.gold) + " | " +
                           (sg.in_town ? town_name(sg.town_num) : "Outdoors");
                    break;
                }
            }
            assets_.draw_text(renderer_, assets_.font_small(), std::to_string(i + 1) + ". " + kSaveSlots[i], 136, y + 6, {25, 35, 110, 255});
            assets_.draw_text(renderer_, assets_.font_tiny(), desc, 136, y + 24, {70, 55, 35, 255});
            save_menu_.hit_rects.push_back(r);
            y += 50;
        }
    } else {
        for (size_t i = 0; i < saves_.size() && i < 8; ++i) {
            const auto& sg = saves_[i];
            SDL_Rect r{126, y, 388, 30};
            SDL_SetRenderDrawColor(renderer_, 222, 212, 180, 255);
            SDL_RenderFillRect(renderer_, &r);
            SDL_SetRenderDrawColor(renderer_, 105, 85, 50, 255);
            SDL_RenderDrawRect(renderer_, &r);
            const std::string loc = sg.in_town ? town_name(sg.town_num) : "Outdoors";
            assets_.draw_text(renderer_, assets_.font_tiny(),
                              std::to_string(i + 1) + ". " + sg.filename + " — Day " + std::to_string(sg.day()) +
                                  " | " + loc + " | " + std::to_string(sg.gold) + "g",
                              134, y + 8, ink);
            save_menu_.hit_rects.push_back(r);
            y += 34;
        }
    }

    SDL_Rect done{430, 384, 80, 24};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &done);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &done);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Close (Esc)", 438, 389, ink);
}

void Engine::render_spell_shop_panel() {
    SDL_Rect box{12, 36, 286, 348};
    SDL_SetRenderDrawColor(renderer_, 235, 226, 198, 255);
    SDL_RenderFillRect(renderer_, &box);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 35, 255);
    SDL_RenderDrawRect(renderer_, &box);

    const SDL_Color ink{25, 20, 15, 255};
    const auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    assets_.draw_text(renderer_, assets_.font_ui(), spell_shop_.title, 22, 46, {110, 35, 20, 255});
    assets_.draw_text(renderer_, assets_.font_tiny(),
                      "Student: " + pc.name + " (Tab) | Gold: " + std::to_string(party_gold_),
                      22, 68, {70, 55, 35, 255});

    spell_shop_.hit_rects.clear();
    const int kPerPage = 7;
    const int max_scroll = std::max(0, static_cast<int>(spell_shop_.offers.size()) - kPerPage);
    if (spell_shop_.scroll > max_scroll) spell_shop_.scroll = max_scroll;
    int y = 92;
    for (int row = 0; row < kPerPage; ++row) {
        const size_t idx = static_cast<size_t>(spell_shop_.scroll + row);
        if (idx >= spell_shop_.offers.size()) break;
        const auto& sp = spell_shop_.offers[idx];
        const int price = spell_shop_.prices[idx];
        const bool knows = (sp.id >= 0 && sp.id < 62) &&
            (spell_shop_.priest ? (pc.priest_spells[static_cast<size_t>(sp.id)] != 0)
                                : (pc.mage_spells[static_cast<size_t>(sp.id)] != 0));
        const bool afford = (party_gold_ >= static_cast<uint32_t>(price));
        const int skill = spell_shop_.priest ? pc.skills[10] : pc.skills[9];
        const bool has_skill = (skill >= sp.min_skill);
        SDL_Rect r{22, y, 264, 30};
        if (knows) SDL_SetRenderDrawColor(renderer_, 198, 218, 192, 255);
        else if (afford) SDL_SetRenderDrawColor(renderer_, 220, 210, 178, 255);
        else SDL_SetRenderDrawColor(renderer_, 202, 196, 180, 255);
        SDL_RenderFillRect(renderer_, &r);
        SDL_SetRenderDrawColor(renderer_, knows ? 55 : 105, knows ? 115 : 85, knows ? 55 : 50, 255);
        SDL_RenderDrawRect(renderer_, &r);

        const std::string tag = knows ? " [KNOWN]" : (" (" + std::to_string(price) + "g)");
        const SDL_Color col = knows ? SDL_Color{25, 105, 35, 255}
                            : (afford ? SDL_Color{25, 35, 110, 255} : SDL_Color{115, 110, 105, 255});
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          std::to_string(row + 1) + ". " + sp.name + tag,
                          28, y + 3, col);
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          "Lv " + std::to_string(sp.min_skill) + " | " + std::to_string(sp.sp_cost) + "SP",
                          28, y + 15,
                          has_skill ? SDL_Color{90, 78, 60, 255} : SDL_Color{155, 45, 35, 255});
        assets_.draw_text(renderer_, assets_.font_tiny(), sp.short_desc, 165, y + 15, {65, 55, 45, 255});
        spell_shop_.hit_rects.push_back(r);
        y += 34;
    }
    if (!spell_shop_.offers.empty()) {
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          std::to_string(spell_shop_.scroll + 1) + "-" +
                              std::to_string(std::min<int>(static_cast<int>(spell_shop_.offers.size()), spell_shop_.scroll + kPerPage)) +
                              "/" + std::to_string(spell_shop_.offers.size()),
                          22, 356, {70, 55, 35, 255});
    }

    auto draw_scroll_btns = [&]() {
        SDL_Rect up{140, 352, 28, 22}, dn{172, 352, 28, 22};
        SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
        SDL_RenderFillRect(renderer_, &up);
        SDL_RenderFillRect(renderer_, &dn);
        SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
        SDL_RenderDrawRect(renderer_, &up);
        SDL_RenderDrawRect(renderer_, &dn);
        // Up triangle
        SDL_SetRenderDrawColor(renderer_, 30, 25, 20, 255);
        for (int i = 0; i < 6; ++i) {
            SDL_RenderDrawLine(renderer_, 154 - i, 359 + i, 154 + i, 359 + i);
            SDL_RenderDrawLine(renderer_, 186 - i, 366 - i, 186 + i, 366 - i);
        }
    };
    draw_scroll_btns();

    SDL_Rect done{210, 352, 78, 22};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &done);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &done);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Done (Esc)", 220, 356, ink);
}

void Engine::render_popup_panel() {
    SDL_Rect box{24, 90, 262, 220};
    SDL_SetRenderDrawColor(renderer_, 240, 230, 200, 255);
    SDL_RenderFillRect(renderer_, &box);
    SDL_SetRenderDrawColor(renderer_, 85, 65, 35, 255);
    SDL_RenderDrawRect(renderer_, &box);
    SDL_Rect inner{27, 93, 256, 214};
    SDL_RenderDrawRect(renderer_, &inner);

    assets_.draw_text(renderer_, assets_.font_ui(), popup_.title, 38, 104, {120, 35, 20, 255});
    SDL_Rect clip{34, 130, 242, 136};
    SDL_RenderSetClipRect(renderer_, &clip);
    assets_.draw_wrapped_text(renderer_, assets_.font_small(), popup_.body, 36, 132, 238, {25, 20, 15, 255});
    SDL_RenderSetClipRect(renderer_, nullptr);

    if (popup_.on_choice) {
        SDL_Rect yb{52, 276, 92, 22};
        SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
        SDL_RenderFillRect(renderer_, &yb);
        SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
        SDL_RenderDrawRect(renderer_, &yb);
        assets_.draw_text(renderer_, assets_.font_tiny(), popup_.yes_label.empty() ? "Yes (Y)" : popup_.yes_label, 64, 280, {25, 20, 15, 255});

        SDL_Rect nb{166, 276, 92, 22};
        SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
        SDL_RenderFillRect(renderer_, &nb);
        SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
        SDL_RenderDrawRect(renderer_, &nb);
        assets_.draw_text(renderer_, assets_.font_tiny(), popup_.no_label.empty() ? "No (N)" : popup_.no_label, 178, 280, {25, 20, 15, 255});
    } else {
        SDL_Rect ok{116, 276, 78, 22};
        SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
        SDL_RenderFillRect(renderer_, &ok);
        SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
        SDL_RenderDrawRect(renderer_, &ok);
        assets_.draw_text(renderer_, assets_.font_tiny(), "OK (Esc)", 132, 280, {25, 20, 15, 255});
    }
}

void Engine::render_container_panel() {
    SDL_Rect box{12, 36, 286, 348};
    SDL_SetRenderDrawColor(renderer_, 235, 226, 198, 255);
    SDL_RenderFillRect(renderer_, &box);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 35, 255);
    SDL_RenderDrawRect(renderer_, &box);

    const SDL_Color ink{25, 20, 15, 255};
    const SDL_Color red{145, 25, 20, 255};
    assets_.draw_text(renderer_, assets_.font_ui(), container_.title, 24, 46, {110, 35, 20, 255});
    assets_.draw_text(renderer_, assets_.font_tiny(), "Click or press 1-9 to take (A = Take All)", 24, 68, ink);

    container_.hit_rects.clear();
    int y = 92;
    for (size_t i = 0; i < container_.item_indices.size() && i < 9; ++i) {
        const size_t idx = container_.item_indices[i];
        if (idx >= town_items_.size()) continue;
        const auto& it = town_items_[idx];
        SDL_Rect r{22, y, 264, 24};
        SDL_SetRenderDrawColor(renderer_, 222, 210, 178, 255);
        SDL_RenderFillRect(renderer_, &r);
        SDL_SetRenderDrawColor(renderer_, 120, 95, 60, 255);
        SDL_RenderDrawRect(renderer_, &r);
        assets_.draw_tiny_obj(renderer_, it.graphic_num, 26, y + 3);
        const std::string nm = it.full_name.empty() ? it.short_name : it.full_name;
        const std::string label = std::to_string(i + 1) + ". " + nm + (it.property ? " [NY]" : "");
        assets_.draw_text(renderer_, assets_.font_small(), label, 48, y + 5, it.property ? red : ink);
        container_.hit_rects.push_back(r);
        y += 28;
    }

    SDL_Rect tall{22, 352, 100, 24};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &tall);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &tall);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Take All (A)", 34, 357, ink);

    SDL_Rect done{210, 352, 80, 24};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &done);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &done);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Done (Esc)", 220, 357, ink);
}

void Engine::render_spellbook_panel() {
    SDL_Rect box{12, 36, 286, 348};
    SDL_SetRenderDrawColor(renderer_, 235, 226, 198, 255);
    SDL_RenderFillRect(renderer_, &box);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 35, 255);
    SDL_RenderDrawRect(renderer_, &box);

    const SDL_Color ink{25, 20, 15, 255};
    const auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];

    // Tabs
    SDL_Rect mtab{22, 46, 108, 22};
    SDL_Rect ptab{136, 46, 108, 22};
    SDL_SetRenderDrawColor(renderer_, spells_.priest_tab ? 195 : 225, spells_.priest_tab ? 185 : 210, 160, 255);
    SDL_RenderFillRect(renderer_, &mtab);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 35, 255);
    SDL_RenderDrawRect(renderer_, &mtab);
    assets_.draw_text(renderer_, assets_.font_tiny(),
                      "Mage (Lv " + std::to_string(pc.skills[9]) + ")", 32, 50, ink);

    SDL_SetRenderDrawColor(renderer_, spells_.priest_tab ? 225 : 195, spells_.priest_tab ? 210 : 185, 160, 255);
    SDL_RenderFillRect(renderer_, &ptab);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 35, 255);
    SDL_RenderDrawRect(renderer_, &ptab);
    assets_.draw_text(renderer_, assets_.font_tiny(),
                      "Priest (Lv " + std::to_string(pc.skills[10]) + ")", 146, 50, ink);

    assets_.draw_text(renderer_, assets_.font_tiny(),
                      pc.name + "  SP: " + std::to_string(pc.cur_sp) + "/" + std::to_string(pc.max_sp) +
                          "  (Tab: switch)",
                      24, 74, {70, 55, 35, 255});

    const auto& catalog = spells_.priest_tab ? spells_.priest_spells : spells_.mage_spells;
    spells_.shown_spells.clear();
    for (const auto& sp : catalog) {
        const bool learned = (sp.id >= 0 && sp.id < 62)
            ? (spells_.priest_tab ? (pc.priest_spells[static_cast<size_t>(sp.id)] != 0)
                                  : (pc.mage_spells[static_cast<size_t>(sp.id)] != 0))
            : true;
        if (learned || noclip_) spells_.shown_spells.push_back(sp);
    }
    if (spells_.shown_spells.empty()) {
        for (size_t i = 0; i < catalog.size() && i < 6; ++i) spells_.shown_spells.push_back(catalog[i]);
    }
    const int kPerPage = 7;
    const int max_scroll = std::max(0, static_cast<int>(spells_.shown_spells.size()) - kPerPage);
    if (spells_.scroll > max_scroll) spells_.scroll = max_scroll;
    for (auto& sp : spells_.shown_spells) sp.hit_rect = {0, 0, 0, 0};

    const int caster_skill = spells_.priest_tab ? pc.skills[10] : pc.skills[9];
    int y = 96;
    for (int row = 0; row < kPerPage; ++row) {
        const size_t idx = static_cast<size_t>(spells_.scroll + row);
        if (idx >= spells_.shown_spells.size()) break;
        auto& sp = spells_.shown_spells[idx];
        sp.hit_rect = {22, y, 266, 30};
        const bool has_skill = (caster_skill >= sp.min_skill) || noclip_;
        const bool can_cast = has_skill && (pc.cur_sp >= sp.sp_cost) && (pc.main_status == 1);
        SDL_SetRenderDrawColor(renderer_, can_cast ? 218 : 200, can_cast ? 205 : 195, can_cast ? 170 : 180, 255);
        SDL_RenderFillRect(renderer_, &sp.hit_rect);
        SDL_SetRenderDrawColor(renderer_, 105, 85, 50, 255);
        SDL_RenderDrawRect(renderer_, &sp.hit_rect);

        const char* tag = (sp.target_mode == TargetMode::AoE3) ? " [3x3]"
                        : (sp.target_mode != TargetMode::None ? " [TGT]" : "");
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          std::to_string(row + 1) + ". " + sp.name + " [" + std::to_string(sp.sp_cost) + "SP]" + tag,
                          28, y + 2, can_cast ? SDL_Color{25, 35, 110, 255} : SDL_Color{110, 105, 100, 255});
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          has_skill ? ("Lv " + std::to_string(sp.min_skill))
                                    : ("Need Lv " + std::to_string(sp.min_skill)),
                          28, y + 15,
                          has_skill ? SDL_Color{90, 78, 60, 255} : SDL_Color{155, 45, 35, 255});
        assets_.draw_text(renderer_, assets_.font_tiny(), sp.short_desc, 168, y + 15,
                          can_cast ? SDL_Color{65, 55, 45, 255} : SDL_Color{115, 110, 105, 255});
        y += 34;
    }
    assets_.draw_text(renderer_, assets_.font_tiny(),
                      std::to_string(spells_.shown_spells.size()) + " known (" +
                          std::to_string(spells_.scroll + 1) + "-" +
                          std::to_string(std::min<int>(static_cast<int>(spells_.shown_spells.size()), spells_.scroll + kPerPage)) + ")",
                      22, 356, {70, 55, 35, 255});

    SDL_Rect sup{140, 352, 28, 22}, sdn{172, 352, 28, 22};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &sup);
    SDL_RenderFillRect(renderer_, &sdn);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &sup);
    SDL_RenderDrawRect(renderer_, &sdn);
    SDL_SetRenderDrawColor(renderer_, 30, 25, 20, 255);
    for (int i = 0; i < 6; ++i) {
        SDL_RenderDrawLine(renderer_, 154 - i, 359 + i, 154 + i, 359 + i);
        SDL_RenderDrawLine(renderer_, 186 - i, 366 - i, 186 + i, 366 - i);
    }

    SDL_Rect done{210, 352, 78, 22};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &done);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &done);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Done (Esc)", 220, 356, ink);
}

void Engine::render_talk_panel() {
    SDL_Rect box{12, 36, 286, 348};
    SDL_SetRenderDrawColor(renderer_, 238, 228, 198, 255);
    SDL_RenderFillRect(renderer_, &box);
    SDL_SetRenderDrawColor(renderer_, 85, 65, 35, 255);
    SDL_RenderDrawRect(renderer_, &box);
    SDL_Rect inner{15, 39, 280, 342};
    SDL_RenderDrawRect(renderer_, &inner);

    SDL_Rect pframe{22, 46, 52, 52};
    SDL_SetRenderDrawColor(renderer_, 40, 32, 24, 255);
    SDL_RenderFillRect(renderer_, &pframe);
    if (talk_.facial_pic > 0 && talk_.facial_pic <= 59) {
        assets_.draw_talk_portrait(renderer_, static_cast<int>(talk_.facial_pic - 1), 24, 48, 48);
    } else {
        assets_.draw_monster_tile(renderer_, tables_.monster_pic(talk_.species), 34, 54, false);
    }
    SDL_SetRenderDrawColor(renderer_, 90, 70, 40, 255);
    SDL_RenderDrawRect(renderer_, &pframe);

    const SDL_Color ink{25, 20, 15, 255};
    assets_.draw_text(renderer_, assets_.font_ui(), talk_.title, 82, 50, {120, 35, 20, 255});
    assets_.draw_text(renderer_, assets_.font_tiny(), monster_name(talk_.species), 82, 70, {80, 70, 55, 255});

    SDL_Rect bclip{22, 104, 266, 176};
    SDL_RenderSetClipRect(renderer_, &bclip);
    assets_.draw_wrapped_text(renderer_, assets_.font_tiny(), talk_.body, 24, 106, 260, ink);
    SDL_RenderSetClipRect(renderer_, nullptr);

    int cx = 22, cy = 286;
    for (size_t i = 0; i < talk_.topics.size(); ++i) {
        auto& tp = talk_.topics[i];
        std::string chip = (i < 9 ? std::to_string(i + 1) + ":" : "") + tp.keyword;
        const int cw = std::max(44, static_cast<int>(chip.size()) * 7 + 10);
        if (cx + cw > 290) { cx = 22; cy += 21; }
        if (cy + 18 > 348) break;
        tp.hit_rect = {cx, cy, cw, 18};
        SDL_SetRenderDrawColor(renderer_, 210, 195, 155, 255);
        SDL_RenderFillRect(renderer_, &tp.hit_rect);
        SDL_SetRenderDrawColor(renderer_, 105, 85, 50, 255);
        SDL_RenderDrawRect(renderer_, &tp.hit_rect);
        assets_.draw_text(renderer_, assets_.font_tiny(), chip, cx + 4, cy + 2, ink);
        cx += cw + 5;
    }

    talk_.ask_rect = {22, 352, 180, 22};
    SDL_SetRenderDrawColor(renderer_, talk_.ask_mode ? 250 : 210, talk_.ask_mode ? 245 : 196, talk_.ask_mode ? 220 : 158, 255);
    SDL_RenderFillRect(renderer_, &talk_.ask_rect);
    SDL_SetRenderDrawColor(renderer_, talk_.ask_mode ? 40 : 80, talk_.ask_mode ? 60 : 60, talk_.ask_mode ? 150 : 30, 255);
    SDL_RenderDrawRect(renderer_, &talk_.ask_rect);
    assets_.draw_text(renderer_, assets_.font_tiny(),
                      talk_.ask_mode ? ("Ask: " + talk_.ask_input + "_")
                                     : ("Ask About (A) [" + std::to_string(talk_.all_topics.size()) + "]"),
                      28, 356, ink);

    SDL_Rect done{210, 352, 78, 22};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &done);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &done);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Done (Esc)", 220, 356, ink);
}

void Engine::render_shop_panel() {
    SDL_Rect box{12, 36, 286, 348};
    SDL_SetRenderDrawColor(renderer_, 236, 226, 196, 255);
    SDL_RenderFillRect(renderer_, &box);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 35, 255);
    SDL_RenderDrawRect(renderer_, &box);

    const SDL_Color ink{25, 20, 15, 255};
    assets_.draw_text(renderer_, assets_.font_ui(),
                      shop_.title + (shop_.selling ? " (Sell)" : ""), 22, 46, {120, 35, 20, 255});
    assets_.draw_text(renderer_, assets_.font_tiny(),
                      "Gold: " + std::to_string(party_gold_) + "   |   " +
                          party_pcs_[static_cast<size_t>(selected_pc_)].name + "   (1-7 / Click)",
                      22, 68, {70, 55, 35, 255});

    const auto& list = shop_.selling ? party_pcs_[static_cast<size_t>(selected_pc_)].items : shop_.stock;
    const int max_rows = 7;
    const int max_scroll = std::max(0, static_cast<int>(list.size()) - max_rows);
    if (shop_.scroll > max_scroll) shop_.scroll = max_scroll;
    shop_.hit_rects.clear();

    int y = 88;
    for (int r = 0; r < max_rows; ++r) {
        const size_t idx = static_cast<size_t>(shop_.scroll + r);
        if (idx >= list.size()) break;
        const auto& it = list[idx];
        SDL_Rect row{20, y, 270, 32};
        shop_.hit_rects.push_back(row);
        const uint32_t price = shop_.selling ? std::max<uint32_t>(1, it.value / 2) : shop_buy_price(idx);
        const bool afford = shop_.selling ? !it.equipped : (party_gold_ >= price);
        SDL_SetRenderDrawColor(renderer_, afford ? 220 : 200, afford ? 208 : 194, afford ? 172 : 180, 255);
        SDL_RenderFillRect(renderer_, &row);
        SDL_SetRenderDrawColor(renderer_, 105, 85, 50, 255);
        SDL_RenderDrawRect(renderer_, &row);

        assets_.draw_tiny_obj(renderer_, it.graphic_num, 24, y + 7);
        const std::string nm = it.full_name.empty() ? it.short_name : it.full_name;
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          std::to_string(r + 1) + ". " + nm + (it.equipped ? " [E]" : ""),
                          46, y + 3, afford ? ink : SDL_Color{110, 105, 100, 255});
        std::string info = "Lvl " + std::to_string(it.item_level);
        if (it.bonus != 0) info += (it.bonus > 0 ? " +" : " ") + std::to_string(it.bonus);
        assets_.draw_text(renderer_, assets_.font_tiny(), info, 46, y + 17, {80, 70, 55, 255});
        assets_.draw_text(renderer_, assets_.font_tiny(), std::to_string(price) + "g",
                          244, y + 10, {130, 60, 15, 255});
        y += 36;
    }

    if (list.empty()) {
        assets_.draw_text(renderer_, assets_.font_small(),
                          shop_.selling ? "Nothing to sell." : "Out of stock.", 28, 120, ink);
    }

    if (!list.empty()) {
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          "Showing " + std::to_string(shop_.scroll + 1) + "-" +
                              std::to_string(std::min<int>(static_cast<int>(list.size()), shop_.scroll + max_rows)) +
                              "/" + std::to_string(list.size()),
                          22, 356, {70, 55, 35, 255});
    }
    SDL_Rect shup{140, 352, 28, 22}, shdn{172, 352, 28, 22};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &shup);
    SDL_RenderFillRect(renderer_, &shdn);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &shup);
    SDL_RenderDrawRect(renderer_, &shdn);
    SDL_SetRenderDrawColor(renderer_, 30, 25, 20, 255);
    for (int i = 0; i < 6; ++i) {
        SDL_RenderDrawLine(renderer_, 154 - i, 359 + i, 154 + i, 359 + i);
        SDL_RenderDrawLine(renderer_, 186 - i, 366 - i, 186 + i, 366 - i);
    }

    SDL_Rect done{210, 352, 78, 22};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &done);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &done);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Done (Esc)", 220, 356, ink);
}

void Engine::render_charsheet_panel() {
    SDL_Rect box{12, 36, 286, 348};
    SDL_SetRenderDrawColor(renderer_, 236, 226, 196, 255);
    SDL_RenderFillRect(renderer_, &box);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 35, 255);
    SDL_RenderDrawRect(renderer_, &box);

    const auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    const SDL_Color ink{25, 20, 15, 255};
    const char* race_str = (pc.race == 1) ? "Nephilim" : (pc.race == 2 ? "Slithzerikai" : "Human");

    assets_.draw_pc(renderer_, pc.which_graphic, 24, 46, false);
    assets_.draw_text(renderer_, assets_.font_ui(), pc.name, 60, 44, {120, 35, 20, 255});
    assets_.draw_text(renderer_, assets_.font_tiny(),
                      std::string("Lv") + std::to_string(pc.level) + " " + race_str +
                          "  XP:" + std::to_string(pc.experience) +
                          "  SPts:" + std::to_string(pc.skill_pts),
                      60, 64, {40, 35, 110, 255});
    assets_.draw_text(renderer_, assets_.font_tiny(),
                      "HP " + std::to_string(pc.cur_health) + "/" + std::to_string(pc.max_health) +
                          "  SP " + std::to_string(pc.cur_sp) + "/" + std::to_string(pc.max_sp) +
                          "  Atk:" + std::to_string(pc_weapon_damage(pc)) +
                          " Def:" + std::to_string(pc_armor_defense(pc)),
                      22, 86, ink);

    static constexpr const char* kSkillNames[19] = {
        "Strength", "Dexterity", "Intelligence", "Edged Weap", "Bashing",
        "Pole Weap", "Thrown", "Archery", "Defense", "Mage Spells",
        "Priest Spells", "Mage Lore", "Alchemy", "Item Lore", "Disarm Trap",
        "Lockpicking", "Assassin", "Poison", "Luck"
    };

    for (size_t s = 0; s < 19; ++s) {
        const int col = (s < 10) ? 0 : 1;
        const int row = static_cast<int>(s < 10 ? s : s - 10);
        const int x = 22 + col * 136;
        const int y = 108 + row * 22;
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          std::string(kSkillNames[s]) + ": " + std::to_string(pc.skills[s]),
                          x, y + 2, ink);
        SDL_Rect plus{x + 108, y, 18, 17};
        charsheet_.plus_rects[s] = plus;
        if (pc.skill_pts > 0) {
            SDL_SetRenderDrawColor(renderer_, 195, 185, 140, 255);
            SDL_RenderFillRect(renderer_, &plus);
            SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
            SDL_RenderDrawRect(renderer_, &plus);
            assets_.draw_text(renderer_, assets_.font_tiny(), "+", x + 114, y + 1, {20, 75, 20, 255});
        }
    }

    assets_.draw_text(renderer_, assets_.font_tiny(), "1-6: switch PC", 22, 356, {80, 70, 55, 255});
    SDL_Rect done{210, 352, 78, 22};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &done);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &done);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Done (Esc)", 220, 356, ink);
}

void Engine::render_alchemy_panel() {
    SDL_Rect box{12, 36, 286, 348};
    SDL_SetRenderDrawColor(renderer_, 235, 226, 198, 255);
    SDL_RenderFillRect(renderer_, &box);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 35, 255);
    SDL_RenderDrawRect(renderer_, &box);

    const SDL_Color ink{25, 20, 15, 255};
    const auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    assets_.draw_text(renderer_, assets_.font_ui(), "Select Alchemy", 24, 46, {95, 35, 115, 255});
    assets_.draw_text(renderer_, assets_.font_tiny(),
                      pc.name + " (skill " + std::to_string(pc.skills[12]) + ")",
                      24, 68, {70, 55, 35, 255});

    // FUN_10b0_8d45: every recipe is listed as "name (skill n)"; the button
    // is disabled unless the party knows it and the PC has the skill.
    alchemy_.hit_rects.clear();
    int y = 86;
    for (int i = 0; i < 17; ++i) {
        const size_t r = static_cast<size_t>(i);
        SDL_Rect hr{22, y, 264, 15};
        const bool ok = alchemy_can_brew(i) || noclip_;
        SDL_SetRenderDrawColor(renderer_, ok ? 218 : 200, ok ? 205 : 195, ok ? 170 : 180, 255);
        SDL_RenderFillRect(renderer_, &hr);
        SDL_SetRenderDrawColor(renderer_, 105, 85, 50, 255);
        SDL_RenderDrawRect(renderer_, &hr);
        const std::string name = r < tables_.alchemy_names.size() ? tables_.alchemy_names[r] : "Recipe " + std::to_string(i);
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          std::string(1, static_cast<char>('a' + i)) + ". " + name + " (skill " +
                              std::to_string(tables_.alchemy_skill[r]) + ")" + (alchemy_known(i) ? "" : " - unknown"),
                          28, y + 1, ok ? ink : SDL_Color{120, 115, 110, 255});
        alchemy_.hit_rects.push_back(hr);
        y += 15;
    }

    SDL_Rect done{210, 352, 78, 22};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &done);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &done);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Done (Esc)", 220, 356, ink);
}

// The job board (dialog 0x3bf, FUN_1008_40cb): today's day, the board's four
// offers with a Take button each, or "You have four jobs." when the party's
// job slots are full.
void Engine::render_job_board_panel() {
    SDL_Rect box{12, 36, 286, 348};
    SDL_SetRenderDrawColor(renderer_, 236, 226, 196, 255);
    SDL_RenderFillRect(renderer_, &box);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 35, 255);
    SDL_RenderDrawRect(renderer_, &box);
    const SDL_Color ink{25, 20, 15, 255};
    assets_.draw_text(renderer_, assets_.font_ui(), "Job Board", 22, 44, {110, 35, 20, 255});
    assets_.draw_text(renderer_, assets_.font_tiny(), "Day " + std::to_string(current_day()), 230, 50, ink);
    bool full = true;
    for (int i = 0; i < 4; ++i) full = full && pword(0x832f + i * 0xc) != 0;
    if (full) assets_.draw_text(renderer_, assets_.font_tiny(), "You have four jobs.", 22, 66, {120, 30, 20, 255});
    for (int i = 0; i < 4; ++i) {
        const int off = 0x835f + job_board_.board * 0x30 + i * 0xc;
        const int y = 82 + i * 66;
        auto& take = job_board_.take_rects[static_cast<size_t>(i)];
        take = SDL_Rect{};
        if (pword(off) <= 0) continue;
        assets_.draw_wrapped_text(renderer_, assets_.font_tiny(), job_text(off, false), 22, y, 210, ink);
        if (full) continue;
        take = SDL_Rect{238, y + 4, 52, 20};
        SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
        SDL_RenderFillRect(renderer_, &take);
        SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
        SDL_RenderDrawRect(renderer_, &take);
        assets_.draw_text(renderer_, assets_.font_tiny(), "Take " + std::to_string(i + 1), 242, y + 7, ink);
    }
    SDL_Rect done{210, 352, 78, 22};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &done);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &done);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Done (Esc)", 220, 356, ink);
}

void Engine::render_spec_panel() {
    SDL_Rect box{12, 36, 286, 348};
    SDL_SetRenderDrawColor(renderer_, 236, 226, 196, 255);
    SDL_RenderFillRect(renderer_, &box);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 35, 255);
    SDL_RenderDrawRect(renderer_, &box);

    const SDL_Color ink{25, 20, 15, 255};
    assets_.draw_text(renderer_, assets_.font_ui(), "Special Quest Items", 22, 46, {110, 35, 20, 255});
    assets_.draw_text(renderer_, assets_.font_tiny(),
                      "Click or 1-7 to Use / Inspect  |  Transport: " +
                          std::string(flying_turns_ > 0 ? "Flying" : (in_boat_ > 0 ? "Boat" : (in_horse_ > 0 ? "Horses" : "Foot"))),
                      22, 68, {70, 55, 35, 255});

    const int kPerPage = 7;
    const int max_scroll = std::max(0, static_cast<int>(spec_panel_.owned_ids.size()) - kPerPage);
    if (spec_panel_.scroll > max_scroll) spec_panel_.scroll = max_scroll;
    spec_panel_.hit_rects.clear();

    int y = 90;
    for (int r = 0; r < kPerPage; ++r) {
        const size_t idx = static_cast<size_t>(spec_panel_.scroll + r);
        if (idx >= spec_panel_.owned_ids.size()) break;
        const int sid = spec_panel_.owned_ids[idx];
        const std::string nm = ne_.get_string_or(static_cast<uint16_t>(1801 + sid * 2), "Special Item #" + std::to_string(sid));
        const bool usable = (sid <= 9);
        SDL_Rect hr{22, y, 264, 30};
        SDL_SetRenderDrawColor(renderer_, usable ? 218 : 206, usable ? 208 : 198, usable ? 172 : 170, 255);
        SDL_RenderFillRect(renderer_, &hr);
        SDL_SetRenderDrawColor(renderer_, 105, 85, 50, 255);
        SDL_RenderDrawRect(renderer_, &hr);
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          std::to_string(r + 1) + ". " + nm + (usable ? " [Use]" : " [Info]"),
                          28, y + 8, usable ? SDL_Color{25, 35, 110, 255} : ink);
        spec_panel_.hit_rects.push_back(hr);
        y += 34;
    }
    if (spec_panel_.owned_ids.empty()) {
        assets_.draw_text(renderer_, assets_.font_small(), "No special items carried yet.", 28, 120, ink);
    }

    SDL_Rect up{140, 352, 28, 22}, dn{172, 352, 28, 22};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &up);
    SDL_RenderFillRect(renderer_, &dn);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &up);
    SDL_RenderDrawRect(renderer_, &dn);
    SDL_SetRenderDrawColor(renderer_, 30, 25, 20, 255);
    for (int i = 0; i < 6; ++i) {
        SDL_RenderDrawLine(renderer_, 154 - i, 359 + i, 154 + i, 359 + i);
        SDL_RenderDrawLine(renderer_, 186 - i, 366 - i, 186 + i, 366 - i);
    }

    SDL_Rect done{210, 352, 78, 22};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &done);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &done);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Done (Esc)", 220, 356, ink);
}

void Engine::render_settings_panel() {
    SDL_Rect box{12, 36, 286, 348};
    SDL_SetRenderDrawColor(renderer_, 236, 226, 196, 255);
    SDL_RenderFillRect(renderer_, &box);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 35, 255);
    SDL_RenderDrawRect(renderer_, &box);

    const SDL_Color ink{25, 20, 15, 255};
    assets_.draw_text(renderer_, assets_.font_ui(), "Settings & Options (F10)", 24, 48, {110, 35, 20, 255});

    auto draw_row_btn = [&](SDL_Rect r, const std::string& label, bool active_hi = false) {
        SDL_SetRenderDrawColor(renderer_, active_hi ? 200 : 216, active_hi ? 222 : 206, active_hi ? 185 : 172, 255);
        SDL_RenderFillRect(renderer_, &r);
        SDL_SetRenderDrawColor(renderer_, 95, 75, 45, 255);
        SDL_RenderDrawRect(renderer_, &r);
        assets_.draw_text(renderer_, assets_.font_small(), label, r.x + 10, r.y + 5, ink);
    };

    settings_.mute_rect = {24, 84, 260, 28};
    draw_row_btn(settings_.mute_rect, std::string("Sound Effects: ") + (sfx_enabled_ ? "ON" : "MUTED"), sfx_enabled_);

    const int pct = (settings_.sfx_volume * 100) / 128;
    assets_.draw_text(renderer_, assets_.font_small(), "SFX Volume: " + std::to_string(pct) + "%", 26, 124, ink);
    settings_.vol_down_rect = {184, 120, 44, 24};
    settings_.vol_up_rect = {236, 120, 44, 24};
    draw_row_btn(settings_.vol_down_rect, " -", false);
    draw_row_btn(settings_.vol_up_rect, " +", false);

    // Volume bar
    SDL_Rect vbg{24, 150, 260, 10};
    SDL_SetRenderDrawColor(renderer_, 180, 168, 136, 255);
    SDL_RenderFillRect(renderer_, &vbg);
    SDL_Rect vfg{24, 150, (260 * settings_.sfx_volume) / 128, 10};
    SDL_SetRenderDrawColor(renderer_, 60, 115, 165, 255);
    SDL_RenderFillRect(renderer_, &vfg);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 35, 255);
    SDL_RenderDrawRect(renderer_, &vbg);

    settings_.fs_rect = {24, 174, 260, 28};
    draw_row_btn(settings_.fs_rect, std::string("Fullscreen (F11): ") + (fullscreen_ ? "ON" : "OFF"), fullscreen_);

    settings_.los_rect = {24, 210, 260, 28};
    draw_row_btn(settings_.los_rect, std::string("Line of Sight (V): ") + (full_bright_ ? "Full Vis" : "Authentic"), !full_bright_);

    settings_.noclip_rect = {24, 246, 260, 28};
    draw_row_btn(settings_.noclip_rect, std::string("No-Clip Debug (N): ") + (noclip_ ? "ON" : "OFF"), noclip_);

    settings_.help_rect = {24, 290, 260, 28};
    draw_row_btn(settings_.help_rect, "View Controls & Quick Help (H)", false);

    SDL_Rect done{210, 352, 78, 22};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &done);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &done);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Done (Esc)", 220, 356, ink);
}

void Engine::render_item_info_panel() {
    const auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    if (item_info_.item_idx >= pc.items.size()) { item_info_.active = false; return; }
    const auto& it = pc.items[item_info_.item_idx];

    SDL_Rect box{12, 36, 286, 348};
    SDL_SetRenderDrawColor(renderer_, 235, 226, 198, 255);
    SDL_RenderFillRect(renderer_, &box);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 35, 255);
    SDL_RenderDrawRect(renderer_, &box);

    const SDL_Color ink{25, 20, 15, 255};
    assets_.draw_tiny_obj(renderer_, it.graphic_num, 24, 48);
    assets_.draw_text(renderer_, assets_.font_ui(), it.display_name(), 48, 48, {110, 35, 20, 255});

    std::ostringstream oss;
    oss << "Owner: " << pc.name << (it.equipped ? " [Equipped]" : "") << "\n"
        << "Status: " << (it.identified ? "Identified" : "Unidentified") << "\n"
        << "Power/Lv: " << static_cast<int>(it.item_level)
        << "  |  Bonus: " << static_cast<int>(it.bonus)
        << "  |  Prot: " << static_cast<int>(it.protection) << "\n"
        << "Charges: " << static_cast<int>(it.charges)
        << "  |  Value: " << it.value << " gold";
    assets_.draw_wrapped_text(renderer_, assets_.font_small(), oss.str(), 24, 78, 260, ink);

    item_info_.use_rect = {24, 168, 82, 24};
    SDL_SetRenderDrawColor(renderer_, 195, 178, 132, 255);
    SDL_RenderFillRect(renderer_, &item_info_.use_rect);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &item_info_.use_rect);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Use/Eq (U)", 32, 173, ink);

    item_info_.drop_rect = {114, 168, 72, 24};
    SDL_SetRenderDrawColor(renderer_, 195, 178, 132, 255);
    SDL_RenderFillRect(renderer_, &item_info_.drop_rect);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &item_info_.drop_rect);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Drop (D)", 124, 173, ink);

    if (!it.identified) {
        item_info_.id_rect = {194, 168, 92, 24};
        item_info_.enchant_rect = {0, 0, 0, 0};
        SDL_SetRenderDrawColor(renderer_, 185, 200, 230, 255);
        SDL_RenderFillRect(renderer_, &item_info_.id_rect);
        SDL_SetRenderDrawColor(renderer_, 50, 70, 120, 255);
        SDL_RenderDrawRect(renderer_, &item_info_.id_rect);
        assets_.draw_text(renderer_, assets_.font_tiny(), "Identify (25g)", 202, 173, ink);
    } else if (is_equippable(it.variety) && it.bonus < 3) {
        item_info_.id_rect = {0, 0, 0, 0};
        item_info_.enchant_rect = {192, 168, 96, 24};
        const int ecost = 150 * (std::max<int>(0, it.bonus) + 1);
        SDL_SetRenderDrawColor(renderer_, 205, 188, 230, 255);
        SDL_RenderFillRect(renderer_, &item_info_.enchant_rect);
        SDL_SetRenderDrawColor(renderer_, 85, 50, 125, 255);
        SDL_RenderDrawRect(renderer_, &item_info_.enchant_rect);
        assets_.draw_text(renderer_, assets_.font_tiny(), "Ench " + std::to_string(ecost) + "g (E)", 198, 173, ink);
    } else {
        item_info_.id_rect = {0, 0, 0, 0};
        item_info_.enchant_rect = {0, 0, 0, 0};
    }

    assets_.draw_text(renderer_, assets_.font_tiny(), "Give to party member (keys 1-6):", 24, 206, {70, 55, 35, 255});
    int gy = 224;
    for (int i = 0; i < 6; ++i) {
        const auto& dst = party_pcs_[static_cast<size_t>(i)];
        if (i == selected_pc_ || dst.main_status != 1 || dst.name.empty()) {
            item_info_.give_rects[static_cast<size_t>(i)] = {0, 0, 0, 0};
            continue;
        }
        SDL_Rect gr{24 + (i % 2) * 132, gy + (i / 2) * 28, 124, 22};
        SDL_SetRenderDrawColor(renderer_, 215, 204, 172, 255);
        SDL_RenderFillRect(renderer_, &gr);
        SDL_SetRenderDrawColor(renderer_, 105, 85, 50, 255);
        SDL_RenderDrawRect(renderer_, &gr);
        assets_.draw_text(renderer_, assets_.font_tiny(), std::to_string(i + 1) + ". " + dst.name, gr.x + 6, gr.y + 4, ink);
        item_info_.give_rects[static_cast<size_t>(i)] = gr;
    }

    SDL_Rect done{210, 352, 78, 22};
    SDL_SetRenderDrawColor(renderer_, 190, 170, 125, 255);
    SDL_RenderFillRect(renderer_, &done);
    SDL_SetRenderDrawColor(renderer_, 80, 60, 30, 255);
    SDL_RenderDrawRect(renderer_, &done);
    assets_.draw_text(renderer_, assets_.font_tiny(), "Done (Esc)", 220, 356, ink);
}

void Engine::render_targeting_cursor() {
    if (!targeting_.active || mode_ != GameMode::Town) return;
    const int cx = active_x(), cy = active_y();
    const int r = targeting_.aoe_radius;
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    if (targeting_.exe) { // the EXE's pattern round the cursor, and the targets chosen
        auto mark = [&](int x, int y, uint8_t alpha) {
            const int vx = x - cx + 4, vy = y - cy + 4;
            if (vx < 0 || vx >= kViewTiles || vy < 0 || vy >= kViewTiles) return;
            SDL_Rect tr{kViewX + vx * Assets::kTileW, kViewY + vy * Assets::kTileH, Assets::kTileW, Assets::kTileH};
            SDL_SetRenderDrawColor(renderer_, 255, 200, 40, alpha);
            SDL_RenderFillRect(renderer_, &tr);
            SDL_SetRenderDrawColor(renderer_, 255, 230, 60, 255);
            SDL_RenderDrawRect(renderer_, &tr);
        };
        for (int i = 0; i < 81; ++i) {
            if (targeting_.exe_pattern[static_cast<size_t>(i)]) mark(targeting_.x + i / 9 - 4, targeting_.y + i % 9 - 4, i == 40 ? 90 : 45);
        }
        for (const auto& s : targeting_.exe_slots) {
            if (s.first >= 0) mark(s.first, s.second, 120);
        }
        return;
    }
    for (int dx = -r; dx <= r; ++dx) {
        for (int dy = -r; dy <= r; ++dy) {
            const int vx = (targeting_.x + dx) - cx + 4;
            const int vy = (targeting_.y + dy) - cy + 4;
            if (vx < 0 || vx >= kViewTiles || vy < 0 || vy >= kViewTiles) continue;
            SDL_Rect tr{kViewX + vx * Assets::kTileW, kViewY + vy * Assets::kTileH, Assets::kTileW, Assets::kTileH};
            SDL_SetRenderDrawColor(renderer_, 255, 200, 40, (dx == 0 && dy == 0) ? 90 : 45);
            SDL_RenderFillRect(renderer_, &tr);
            SDL_SetRenderDrawColor(renderer_, 255, 230, 60, 255);
            SDL_RenderDrawRect(renderer_, &tr);
        }
    }
}

void Engine::render_floating_text() {
    if (floats_.empty() || mode_ != GameMode::Town) return;
    const int cx = active_x(), cy = active_y();
    for (const auto& ft : floats_) {
        const double t = std::clamp(static_cast<double>(now_ms_ - ft.start_ms) / std::max<uint32_t>(1, ft.duration_ms), 0.0, 1.0);
        const int sx = kViewX + static_cast<int>((ft.x - cx + 4.0) * Assets::kTileW) + 2;
        const int sy = kViewY + static_cast<int>((ft.y - cy + 4.0) * Assets::kTileH) - static_cast<int>(t * 16.0);
        assets_.draw_text(renderer_, assets_.font_tiny(), ft.text, sx + 1, sy + 1, {0, 0, 0, 255});
        assets_.draw_text(renderer_, assets_.font_tiny(), ft.text, sx, sy, ft.color);
    }
}

void Engine::render_vfx() {
    if (vfx_.empty() || mode_ != GameMode::Town) return;
    const int cx = active_x(), cy = active_y();
    for (const auto& v : vfx_) {
        const double t = std::clamp(static_cast<double>(now_ms_ - v.start_ms) / std::max<uint32_t>(1, v.duration_ms), 0.0, 1.0);
        const double mx = v.x0 + (v.x1 - v.x0) * t;
        const double my = v.y0 + (v.y1 - v.y0) * t;
        const int sx = kViewX + static_cast<int>((mx - cx + 4.0) * Assets::kTileW) + 5;
        const int sy = kViewY + static_cast<int>((my - cy + 4.0) * Assets::kTileH) + 9;
        const int col = v.is_burst ? static_cast<int>(t * 7.9) : v.dir;
        if (v.is_burst && v.row >= 13 && v.row <= 15) {
            const int fx = kViewX + static_cast<int>((mx - cx + 4.0) * Assets::kTileW);
            const int fy = kViewY + static_cast<int>((my - cy + 4.0) * Assets::kTileH);
            assets_.draw_field(renderer_, v.row - 9, col, fx, fy);
        } else {
            assets_.draw_missile(renderer_, v.row, col, sx, sy);
        }
    }
}

void Engine::render_minimap() {
    const int dim = (mode_ == GameMode::Outdoors) ? OutdoorSector::kSize : town_dim();
    const int scale = (dim == 32) ? 6 : (dim == 48 ? 4 : 3);
    const int mw = dim * scale, mh = dim * scale;
    const int ox = kViewX + (kViewTiles * Assets::kTileW - mw) / 2;
    const int oy = kViewY + (kViewTiles * Assets::kTileH - mh) / 2;

    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 240);
    SDL_Rect bg{ox - 4, oy - 4, mw + 8, mh + 8};
    SDL_RenderFillRect(renderer_, &bg);

    const int sx = (out_x_ / OutdoorSector::kSize) * OutdoorSector::kSize;
    const int sy = (out_y_ / OutdoorSector::kSize) * OutdoorSector::kSize;
    for (int x = 0; x < dim; ++x) {
        for (int y = 0; y < dim; ++y) {
            const int wx = (mode_ == GameMode::Outdoors) ? (sx + x) : x;
            const int wy = (mode_ == GameMode::Outdoors) ? (sy + y) : y;
            if (!is_tile_explored(wx, wy)) continue;
            const uint8_t t = (mode_ == GameMode::Outdoors) ? world_.world_outdoor_tile(wx, wy)
                                                            : current_tile(x, y);
            const auto c = minimap_color(t);
            SDL_SetRenderDrawColor(renderer_, c.r, c.g, c.b, 255);
            SDL_Rect px{ox + x * scale, oy + y * scale, scale, scale};
            SDL_RenderFillRect(renderer_, &px);
        }
    }

    if (mode_ == GameMode::Outdoors) {
        if (const auto* sec = world_.sector(out_x_ / OutdoorSector::kSize, out_y_ / OutdoorSector::kSize)) {
            SDL_SetRenderDrawColor(renderer_, 255, 225, 40, 255);
            for (const auto& ex : sec->exits) {
                if (!ex.valid) continue;
                SDL_Rect m{ox + ex.x * scale, oy + ex.y * scale, scale, scale};
                SDL_RenderFillRect(renderer_, &m);
            }
        }
        for (const auto& oc : out_creatures_) {
            if (!oc.exists || oc.lead_species() == 0) continue;
            const int lx = oc.world_x - sx, ly = oc.world_y - sy;
            if (lx >= 0 && lx < OutdoorSector::kSize && ly >= 0 && ly < OutdoorSector::kSize) {
                SDL_SetRenderDrawColor(renderer_, 255, 65, 65, 255);
                SDL_Rect m{ox + lx * scale, oy + ly * scale, scale, scale};
                SDL_RenderFillRect(renderer_, &m);
            }
        }
    } else {
        for (const auto& c : active_creatures_) {
            if (!c.active || c.species == 0) continue;
            SDL_SetRenderDrawColor(renderer_, c.attitude == 1 ? 255 : 90, c.attitude == 1 ? 80 : 220,
                                   c.attitude == 1 ? 80 : 255, 255);
            SDL_Rect m{ox + c.x * scale, oy + c.y * scale, scale, scale};
            SDL_RenderFillRect(renderer_, &m);
        }
    }

    const int px = (mode_ == GameMode::Outdoors) ? (out_x_ % OutdoorSector::kSize) : town_x_;
    const int py = (mode_ == GameMode::Outdoors) ? (out_y_ % OutdoorSector::kSize) : town_y_;
    SDL_SetRenderDrawColor(renderer_, 255, 255, 40, 255);
    SDL_Rect marker{ox + px * scale - 1, oy + py * scale - 1, scale + 2, scale + 2};
    SDL_RenderFillRect(renderer_, &marker);
    SDL_SetRenderDrawColor(renderer_, 220, 200, 140, 255);
    SDL_RenderDrawRect(renderer_, &bg);
}

void Engine::render_stat_panel() {
    if (auto* sa = assets_.stat_area()) {
        SDL_Rect dst{kStatX, kStatY, 271, 398};
        SDL_RenderCopy(renderer_, sa, nullptr, &dst);
    }

    const SDL_Color black{15, 15, 20, 255};
    const SDL_Color blue{20, 45, 145, 255};
    const SDL_Color red{165, 25, 25, 255};
    const SDL_Color gray{95, 95, 105, 255};

    for (int i = 0; i < 6; ++i) {
        const auto& pc = party_pcs_[static_cast<size_t>(i)];
        const int row_y = kStatY + 18 + i * 13;
        if (i == selected_pc_) {
            SDL_SetRenderDrawColor(renderer_, 215, 225, 248, 255);
            SDL_Rect hi{kStatX + 2, row_y, 267, 13};
            SDL_RenderFillRect(renderer_, &hi);
        }
        if (pc.main_status <= 0 || pc.name.empty()) {
            assets_.draw_text(renderer_, assets_.font_tiny(), std::to_string(i + 1) + ". (empty)",
                              kStatX + 6, row_y, gray);
            continue;
        }
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          std::to_string(i + 1) + ". " + pc.name, kStatX + 6, row_y, i == selected_pc_ ? blue : black);
        if (pc.main_status == 1) {
            int bx = kStatX + 128;
            if (pc.status[1] > 0 || bless_turns_ > 0) {
                assets_.draw_text(renderer_, assets_.font_tiny(), "B", bx, row_y, {175, 125, 0, 255});
                bx += 10;
            }
            if (pc.status[3] > 0 || haste_turns_ > 0) {
                assets_.draw_text(renderer_, assets_.font_tiny(), "H", bx, row_y, {0, 125, 165, 255});
                bx += 10;
            } else if (pc.status[3] < 0) {
                assets_.draw_text(renderer_, assets_.font_tiny(), "S", bx, row_y, {145, 20, 145, 255});
                bx += 10;
            }
            if (pc.status[2] > 0) {
                assets_.draw_text(renderer_, assets_.font_tiny(), "P", bx, row_y, {20, 130, 35, 255});
            }
        }
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          std::to_string(pc.cur_health) + "/" + std::to_string(pc.max_health),
                          kStatX + 178, row_y, (pc.cur_health * 2 < pc.max_health) ? red : black);
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          std::to_string(pc.cur_sp) + "/" + std::to_string(pc.max_sp),
                          kStatX + 224, row_y, black);
    }

    const int day = static_cast<int>(party_age_ / 3700u) + 1;
    assets_.draw_text(renderer_, assets_.font_tiny(), std::to_string(party_food_), kStatX + 38, kStatY + 102, black);
    assets_.draw_text(renderer_, assets_.font_tiny(), std::to_string(party_gold_), kStatX + 106, kStatY + 102, black);
    assets_.draw_text(renderer_, assets_.font_tiny(), std::to_string(day), kStatX + 174, kStatY + 102, black);

    const auto& sel = party_pcs_[static_cast<size_t>(selected_pc_)];
    if (sel.main_status > 0 && !sel.name.empty()) {
        const char* race_str = (sel.race == 1) ? "Nephilim" : (sel.race == 2 ? "Slith" : "Human");
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          sel.name + " Lv" + std::to_string(sel.level) + " " + race_str +
                              "  Atk:" + std::to_string(pc_weapon_damage(sel)) +
                              " Def:" + std::to_string(pc_armor_defense(sel)),
                          kStatX + 6, kStatY + 118, black);

        assets_.draw_pc(renderer_, sel.which_graphic, kStatX + 220, kStatY + 138, false);

        const int max_rows = 7;
        const int max_scroll = std::max(0, static_cast<int>(sel.items.size()) - max_rows);
        if (inv_scroll_ > max_scroll) inv_scroll_ = max_scroll;

        for (int r = 0; r < max_rows; ++r) {
            const size_t idx = static_cast<size_t>(inv_scroll_ + r);
            if (idx >= sel.items.size()) break;
            const auto& it = sel.items[idx];
            const std::string label = (it.equipped ? "* " : "  ") + it.display_name();
            assets_.draw_text(renderer_, assets_.font_tiny(), label,
                              kStatX + 6, kStatY + 136 + r * 14, it.equipped ? blue : black);
        }
    }

    SDL_Rect tclip{kStatX + 3, kStatY + 258, 250, 138};
    SDL_RenderSetClipRect(renderer_, &tclip);
    const size_t max_lines = 9;
    const size_t start = transcript_.size() > max_lines ? transcript_.size() - max_lines : 0;
    int ty = kStatY + 261;
    for (size_t i = start; i < transcript_.size(); ++i) {
        assets_.draw_text(renderer_, assets_.font_tiny(), transcript_[i], kStatX + 6, ty, black);
        ty += 14;
    }
    SDL_RenderSetClipRect(renderer_, nullptr);
}

void Engine::render_world() {
    SDL_SetRenderDrawColor(renderer_, 34, 34, 42, 255);
    SDL_RenderClear(renderer_);

    if (auto* tb = assets_.text_bar()) {
        SDL_Rect dst{kViewX - 13, 10, 279, 21};
        SDL_RenderCopy(renderer_, tb, nullptr, &dst);
    }
    std::string header;
    if (mode_ == GameMode::Outdoors) {
        const auto* s = world_.sector(out_x_ / OutdoorSector::kSize, out_y_ / OutdoorSector::kSize);
        header = s ? s->name : "Outdoors";
    } else if (encounter_.active) {
        header = encounter_.title;
    } else if (const auto* t = world_.town(town_id_)) {
        const std::string room = t->room_name_at(town_x_, town_y_);
        header = room.empty() ? town_name(town_id_) : (town_name(town_id_) + " - " + room);
    }
    SDL_Rect hclip{kViewX - 8, 10, 268, 21};
    SDL_RenderSetClipRect(renderer_, &hclip);
    assets_.draw_text(renderer_, assets_.font_small(), header, kViewX - 6, 12, {20, 20, 20, 255});
    SDL_RenderSetClipRect(renderer_, nullptr);

    if (auto* ts = assets_.ter_screen()) {
        SDL_Rect dst{kViewX - 13, kViewY - 13, 279, 351};
        SDL_RenderCopy(renderer_, ts, nullptr, &dst);
    }

    const int cx = (mode_ == GameMode::Outdoors) ? out_x_ : active_x();
    const int cy = (mode_ == GameMode::Outdoors) ? out_y_ : active_y();

    for (int vx = 0; vx < kViewTiles; ++vx) {
        for (int vy = 0; vy < kViewTiles; ++vy) {
            const int tx = cx + vx - 4;
            const int ty = cy + vy - 4;
            const int dx = kViewX + vx * Assets::kTileW;
            const int dy = kViewY + vy * Assets::kTileH;

            if (!is_tile_visible(tx, ty)) {
                SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
                SDL_Rect black_tile{dx, dy, Assets::kTileW, Assets::kTileH};
                SDL_RenderFillRect(renderer_, &black_tile);
                continue;
            }
            assets_.draw_terrain(renderer_, tables_, current_tile(tx, ty), dx, dy, anim_frame_);
        }
    }

    // Draw visible boats & horses
    auto draw_vehicles_at = [&](const std::array<VehicleRecord, 30>& arr, int16_t riding, bool is_boat) {
        for (int i = 1; i < 30; ++i) {
            if (i == riding) continue;
            const auto& v = arr[static_cast<size_t>(i)];
            if (!v.exists) continue;
            int vx_tile = -999, vy_tile = -999;
            if (mode_ == GameMode::Outdoors && v.which_town == 200) {
                vx_tile = v.world_x(); vy_tile = v.world_y();
            } else if (mode_ == GameMode::Town && !encounter_.active && v.which_town == town_id_) {
                vx_tile = v.loc_x; vy_tile = v.loc_y;
            }
            const int vx = vx_tile - cx + 4, vy = vy_tile - cy + 4;
            if (vx < 0 || vx >= kViewTiles || vy < 0 || vy >= kViewTiles) continue;
            if (!is_tile_visible(vx_tile, vy_tile)) continue;
            const int dx = kViewX + vx * Assets::kTileW, dy = kViewY + vy * Assets::kTileH;
            if (is_boat) assets_.draw_boat(renderer_, anim_frame_, dx, dy);
            else assets_.draw_horse(renderer_, false, false, dx, dy);
        }
    };
    draw_vehicles_at(boats_, in_boat_, true);
    draw_vehicles_at(horses_, in_horse_, false);

    // Draw wandering monster groups outdoors
    if (mode_ == GameMode::Outdoors) {
        for (const auto& oc : out_creatures_) {
            const uint8_t sp = oc.lead_species();
            if (!oc.exists || sp == 0) continue;
            const int vx = oc.world_x - cx + 4, vy = oc.world_y - cy + 4;
            if (vx < 0 || vx >= kViewTiles || vy < 0 || vy >= kViewTiles) continue;
            const int pic = tables_.monster_pic(sp);
            assets_.draw_monster_tile(renderer_, pic, kViewX + vx * Assets::kTileW, kViewY + vy * Assets::kTileH, oc.direction != 0);
        }
    }

    // Draw visible persistent fields & ground items in town
    if (mode_ == GameMode::Town) {
        // Marks, loose items, objects with webs and quickfire (FUN_1060_163e),
        // then walls and clouds (FUN_1060_172a), as at 1050:4666.
        auto draw_fields = [&](auto cell) {
            for (const auto& f : fields_) {
                const int vx = f.x - cx + 4;
                const int vy = f.y - cy + 4;
                if (vx < 0 || vx >= kViewTiles || vy < 0 || vy >= kViewTiles) continue;
                const std::pair<int, int> rc = cell(f);
                if (rc.first < 0 || !is_tile_visible(f.x, f.y)) continue;
                assets_.draw_field(renderer_, rc.first, rc.second, kViewX + vx * Assets::kTileW, kViewY + vy * Assets::kTileH);
            }
        };
        const std::pair<int, int> none{-1, 0};
        draw_fields([&](const FloorField& f) { return f.kind == 0 && f.row == 3 ? std::make_pair(f.row, f.col) : none; });
        for (const auto& it : town_items_) {
            if (it.contained) continue;
            const int vx = static_cast<int>(it.x) - cx + 4;
            const int vy = static_cast<int>(it.y) - cy + 4;
            if (vx < 0 || vx >= kViewTiles || vy < 0 || vy >= kViewTiles) continue;
            if (!is_tile_visible(it.x, it.y)) continue;
            assets_.draw_tiny_obj(renderer_, it.graphic_num,
                                  kViewX + vx * Assets::kTileW + 5,
                                  kViewY + vy * Assets::kTileH + 16);
        }
        for (int vx = 0; vx < kViewTiles; ++vx) {
            for (int vy = 0; vy < kViewTiles; ++vy) {
                const int ox = cx + vx - 4, oy = cy + vy - 4;
                if (!object_at(ox, oy, 0xff) || !is_tile_visible(ox, oy)) continue;
                const int dx = kViewX + vx * Assets::kTileW, dy = kViewY + vy * Assets::kTileH;
                if (object_at(ox, oy, kCrate)) assets_.draw_field(renderer_, 0, 6, dx, dy);
                if (object_at(ox, oy, kBarrel)) assets_.draw_field(renderer_, 0, 7, dx, dy);
                if (object_at(ox, oy, kFireBarrier | kForceBarrier)) // both the same four frames
                    assets_.draw_field(renderer_, 2, static_cast<int>(anim_frame_ % 4), dx, dy);
            }
        }
        draw_fields([&](const FloorField& f) { return f.kind == 1 ? std::make_pair(0, 5) : f.kind == 7 ? std::make_pair(1, 7) : none; });
        draw_fields([&](const FloorField& f) {
            switch (f.kind) {
            case 0: return f.row == 3 ? none : std::make_pair(1, f.col == 3 ? 6 : 3); // sleep, stinking cloud
            case 2: return std::make_pair(1, f.col == 4 ? 4 : 1); // ice, fire
            case 3: return std::make_pair(1, 0); // force
            case 6: return std::make_pair(1, 2); // antimagic
            case 8: return std::make_pair(1, 5); // blades
            default: return none;
            }
        });

        for (const auto& c : active_creatures_) {
            if (!c.active || c.species == 0) continue;
            const int base_pic = tables_.monster_pic(c.species);
            const int w = tables_.monster_width(c.species);
            const int h = tables_.monster_height(c.species);
            const bool face_left = (c.x > cx);
            for (int my = 0; my < h; ++my) {
                for (int mx = 0; mx < w; ++mx) {
                    const int tx = c.x + mx, ty = c.y + my;
                    const int vx = tx - cx + 4, vy = ty - cy + 4;
                    if (vx < 0 || vx >= kViewTiles || vy < 0 || vy >= kViewTiles) continue;
                    if (!is_tile_visible(tx, ty)) continue;
                    assets_.draw_monster_tile(renderer_, base_pic + my * w + mx,
                                              kViewX + vx * Assets::kTileW,
                                              kViewY + vy * Assets::kTileH, face_left);
                }
            }
            // The engine's own marks fold into the EXE statuses on the monsters' turn.
            const bool poisoned = c.poison > 0 || c.status[2] > 0;
            const bool slowed = c.slow > 0 || c.status[3] < 0;
            const bool sleeping = c.asleep > 0 || c.status[11] > 0 || c.status[12] > 0;
            const bool afraid = c.fear > 0 || (c.max_morale >= 0 && c.morale < 0);
            if (c.attitude == 2 || poisoned || slowed || sleeping || afraid) {
                const int vx = c.x - cx + 4, vy = c.y - cy + 4;
                if (vx >= 0 && vx < kViewTiles && vy >= 0 && vy < kViewTiles && is_tile_visible(c.x, c.y)) {
                    int bx = kViewX + vx * Assets::kTileW + 2;
                    const int by = kViewY + vy * Assets::kTileH + 1;
                    if (c.attitude == 2) {
                        SDL_SetRenderDrawColor(renderer_, 70, 235, 95, 255);
                        SDL_Rect dot{bx, by + 1, 5, 5};
                        SDL_RenderFillRect(renderer_, &dot);
                        bx += 7;
                    }
                    if (poisoned) { assets_.draw_text(renderer_, assets_.font_tiny(), "P", bx, by, {70, 240, 80, 255}); bx += 7; }
                    if (slowed) { assets_.draw_text(renderer_, assets_.font_tiny(), "S", bx, by, {90, 210, 255, 255}); bx += 7; }
                    if (sleeping) { assets_.draw_text(renderer_, assets_.font_tiny(), "Z", bx, by, {210, 170, 255, 255}); bx += 7; }
                    if (afraid) { assets_.draw_text(renderer_, assets_.font_tiny(), "F", bx, by, {255, 225, 70, 255}); }
                }
            }
            if (c.hp < c.max_hp && c.max_hp > 0) {
                const int vx = c.x - cx + 4, vy = c.y - cy + 4;
                if (vx >= 0 && vx < kViewTiles && vy >= 0 && vy < kViewTiles && is_tile_visible(c.x, c.y)) {
                    const int bx = kViewX + vx * Assets::kTileW + 2;
                    const int by = kViewY + vy * Assets::kTileH + Assets::kTileH - 4;
                    const int bw = std::max(1, ((Assets::kTileW - 4) * c.hp) / c.max_hp);
                    SDL_SetRenderDrawColor(renderer_, 60, 0, 0, 255);
                    SDL_Rect bg{bx, by, Assets::kTileW - 4, 3};
                    SDL_RenderFillRect(renderer_, &bg);
                    SDL_SetRenderDrawColor(renderer_, 220, 40, 40, 255);
                    SDL_Rect fg{bx, by, bw, 3};
                    SDL_RenderFillRect(renderer_, &fg);
                }
            }
        }
    }

    if (combat_mode_ && mode_ == GameMode::Town) {
        for (int i = 0; i < 6; ++i) {
            const auto& cpc = combat_pcs_[static_cast<size_t>(i)];
            const auto& pc = party_pcs_[static_cast<size_t>(i)];
            if (!cpc.placed || pc.main_status != 1) continue;
            const int vx = cpc.x - cx + 4, vy = cpc.y - cy + 4;
            if (vx < 0 || vx >= kViewTiles || vy < 0 || vy >= kViewTiles) continue;
            const int dx = kViewX + vx * Assets::kTileW, dy = kViewY + vy * Assets::kTileH;
            assets_.draw_pc(renderer_, pc.which_graphic, dx, dy, cpc.facing_left);
            if (i == selected_pc_) {
                SDL_SetRenderDrawColor(renderer_, 255, 225, 40, 255);
                SDL_Rect sel_r{dx, dy, Assets::kTileW, Assets::kTileH};
                SDL_RenderDrawRect(renderer_, &sel_r);
            }
        }
    } else {
        const int lead_wg = party_pcs_[static_cast<size_t>(selected_pc_)].which_graphic;
        const int px = kViewX + 4 * Assets::kTileW;
        const int py = kViewY + 4 * Assets::kTileH;
        if (in_horse_ > 0) {
            assets_.draw_horse(renderer_, true, facing_left_, px, py);
        } else {
            assets_.draw_pc(renderer_, lead_wg, px, py, facing_left_);
            if (in_boat_ > 0) assets_.draw_boat(renderer_, anim_frame_, px, py);
        }
    }

    render_vfx();
    render_floating_text();
    render_targeting_cursor();

    if (now_ms_ < hit_flash_ms_) {
        SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer_, 220, 30, 30, 55);
        SDL_Rect vrect{kViewX, kViewY, kViewTiles * Assets::kTileW, kViewTiles * Assets::kTileH};
        SDL_RenderFillRect(renderer_, &vrect);
    }

    // Outdoor Day/Night atmospheric tint
    if (mode_ == GameMode::Outdoors && !full_bright_) {
        const int tod = time_of_day_phase();
        if (tod != 1) {
            SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
            if (tod == 0) SDL_SetRenderDrawColor(renderer_, 55, 30, 10, 35);       // Dawn
            else if (tod == 2) SDL_SetRenderDrawColor(renderer_, 45, 20, 50, 55);  // Dusk
            else SDL_SetRenderDrawColor(renderer_, 10, 14, 48, 105);               // Night
            SDL_Rect vrect{kViewX, kViewY, kViewTiles * Assets::kTileW, kViewTiles * Assets::kTileH};
            SDL_RenderFillRect(renderer_, &vrect);
        }
    }

    if (show_minimap_) render_minimap();
    if (talk_.active) render_talk_panel();
    if (spells_.active) render_spellbook_panel();
    if (shop_.active) render_shop_panel();
    if (charsheet_.active) render_charsheet_panel();
    if (container_.active) render_container_panel();
    if (alchemy_.active) render_alchemy_panel();
    if (spec_panel_.active) render_spec_panel();
    if (job_board_.active) render_job_board_panel();
    if (item_info_.active) render_item_info_panel();
    if (spell_shop_.active) render_spell_shop_panel();
    if (popup_.active) render_popup_panel();
    if (save_menu_.active) render_save_menu_panel();
    if (settings_.active) render_settings_panel();

    render_stat_panel();

    const int bar_row = (mode_ == GameMode::Outdoors) ? 0 : (combat_mode_ ? 1 : 2);
    assets_.draw_button_bar(renderer_, bar_row, 12, 389);

    SDL_Rect ibox{11, 430, 316, 42};
    SDL_SetRenderDrawColor(renderer_, 20, 20, 26, 255);
    SDL_RenderFillRect(renderer_, &ibox);
    SDL_SetRenderDrawColor(renderer_, 140, 125, 90, 255);
    SDL_RenderDrawRect(renderer_, &ibox);

    SDL_Rect iclip{14, 432, 310, 38};
    SDL_RenderSetClipRect(renderer_, &iclip);
    const SDL_Color gold{235, 210, 145, 255};
    const SDL_Color white{225, 225, 225, 255};
    const SDL_Color dim{170, 175, 185, 255};

    const int htx = cx + hover_tx_ - 4;
    const int hty = cy + hover_ty_ - 4;
    std::string pos_str;
    if (mode_ == GameMode::Outdoors) {
        pos_str = "Outdoors (" + std::to_string(out_x_) + "," + std::to_string(out_y_) + ") [" + time_of_day_name() + "]";
    } else if (encounter_.active) {
        pos_str = "Ambush (" + std::to_string(active_x()) + "," + std::to_string(active_y()) + ") [Lit]";
    } else {
        const auto* t = world_.town(town_id_);
        pos_str = town_name(town_id_) + " (" + std::to_string(active_x()) + "," + std::to_string(active_y()) + ") " +
                  (t && t->lighting_type > 0 ? "[L=" + std::to_string(light_level_) + "]" : "[Lit]");
    }
    if (in_boat_ > 0) pos_str += " [Boat]";
    if (in_horse_ > 0) pos_str += " [Horse]";
    if (flying_turns_ > 0) pos_str += " [Fly]";
    if (stealth_turns_ > 0) pos_str += " [Stealth]";
    if (town_hostile_) pos_str += " [HOSTILE]";
    if (combat_mode_) {
        pos_str += " [AP:" + std::to_string(combat_pcs_[static_cast<size_t>(selected_pc_)].ap) + "]";
    }
    if (bless_turns_ > 0) pos_str += " [BL]";
    if (haste_turns_ > 0) pos_str += " [HS]";
    if (noclip_) pos_str += " [NC]";
    assets_.draw_text(renderer_, assets_.font_tiny(), pos_str, 18, 434, gold);

    std::string hover_str = "Look: " + terrain_name(current_tile(htx, hty));
    if (const auto* m = monster_at(htx, hty)) {
        hover_str += " | " + monster_name(m->species) + (m->attitude == 1 ? " [Hostile]" : " [NPC]");
    } else if (const auto* gi = ground_item_at(htx, hty)) {
        hover_str += " | " + (gi->full_name.empty() ? gi->short_name : gi->full_name);
    } else if (mode_ == GameMode::Outdoors) {
        if (auto dest = world_.find_outdoor_entrance(htx, hty)) {
            hover_str += " -> " + town_name(*dest);
        } else if (const auto* s = world_.sector(htx / OutdoorSector::kSize, hty / OutdoorSector::kSize)) {
            const int lx = htx % OutdoorSector::kSize, ly = hty % OutdoorSector::kSize;
            for (size_t i = 0; i < 8; ++i) {
                if ((s->sign_locs[i].first != 0 || s->sign_locs[i].second != 0) &&
                    s->sign_locs[i].first == lx && s->sign_locs[i].second == ly) {
                    hover_str += " | Road Sign";
                    break;
                }
            }
        }
    }
    assets_.draw_text(renderer_, assets_.font_tiny(), hover_str, 18, 450, white);
    SDL_RenderSetClipRect(renderer_, nullptr);

    SDL_Rect rbox{kStatX, 414, 271, 56};
    SDL_SetRenderDrawColor(renderer_, 20, 20, 26, 255);
    SDL_RenderFillRect(renderer_, &rbox);
    SDL_SetRenderDrawColor(renderer_, 140, 125, 90, 255);
    SDL_RenderDrawRect(renderer_, &rbox);

    assets_.draw_text(renderer_, assets_.font_tiny(), "Saves (F5-F8) | Tab:Mode | M:Map | L:Light", kStatX + 8, 420, gold);
    std::string sline1, sline2;
    for (size_t i = 0; i < saves_.size() && i < 4; ++i) {
        std::string item = "F" + std::to_string(5 + i) + ":" + saves_[i].filename;
        if (i < 2) { if (!sline1.empty()) sline1 += "  "; sline1 += item; }
        else { if (!sline2.empty()) sline2 += "  "; sline2 += item; }
    }
    assets_.draw_text(renderer_, assets_.font_tiny(), sline1, kStatX + 8, 436, dim);
    assets_.draw_text(renderer_, assets_.font_tiny(), sline2, kStatX + 8, 451, dim);
}

void Engine::render() {
    if (mode_ == GameMode::Title) render_title();
    else if (mode_ == GameMode::PartyCreate) render_party_create();
    else render_world();
    SDL_RenderPresent(renderer_);
}

} // namespace e3
