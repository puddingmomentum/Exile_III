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

std::string Engine::format_exile_text(std::string s) {
    for (char& ch : s) {
        if (ch == '_') ch = '"';
        else if (ch == '|') ch = '\n';
    }
    return s;
}

void Engine::start_talk(const TownCreature& npc) {
    popup_.active = false;
    spells_.active = false;
    talk_ = TalkState{};
    talk_.active = true;
    talk_.personality = npc.personality;
    talk_.species = npc.species;
    talk_.facial_pic = npc.facial_pic;
    talk_.title = monster_name(npc.species);
    talk_.creature_idx = creature_index(&npc);
    if (npc.personality > 0) complete_jobs_for(npc.personality); // FUN_1020_1484

    if (npc.personality > 0) {
        const uint32_t p = npc.personality;
        const uint32_t group = (p - 1) / 10;
        const uint32_t slot = (p - 1) % 10;
        const uint32_t base = 36000 + group * 300;
        if (base + 299 <= 0xffff) {
            const auto tstr = ne_.get_string_or(static_cast<uint16_t>(base + 1 + slot));
            if (!tstr.empty()) talk_.title = tstr;

            const std::string look = format_exile_text(ne_.get_string_or(static_cast<uint16_t>(base + 11 + slot * 3)));
            const std::string name = format_exile_text(ne_.get_string_or(static_cast<uint16_t>(base + 12 + slot * 3)));
            const std::string job = format_exile_text(ne_.get_string_or(static_cast<uint16_t>(base + 13 + slot * 3)));

            if (!look.empty()) {
                TalkTopic t{"Look", look, 0, 0, {}, "look", "", "", 0};
                talk_.topics.push_back(t);
                talk_.all_topics.push_back(t);
            }
            if (!name.empty()) {
                TalkTopic t{"Name", name, 0, 0, {}, "name", "", "", 0};
                talk_.topics.push_back(t);
                talk_.all_topics.push_back(t);
            }
            if (!job.empty()) {
                TalkTopic t{"Job", job, 0, 0, {}, "job", "", "", 0};
                talk_.topics.push_back(t);
                talk_.all_topics.push_back(t);
            }

            std::unordered_set<std::string> seen{"look", "name", "job"};
            const std::string p_prefix = std::to_string(p) + "^";
            for (uint32_t id = base + 41; id + 1 <= base + 299; ++id) {
                const auto* hdr = ne_.get_string(static_cast<uint16_t>(id));
                if (!hdr || hdr->rfind(p_prefix, 0) != 0) continue;
                std::vector<std::string> parts;
                std::stringstream ss(*hdr);
                std::string tok;
                while (std::getline(ss, tok, '^')) parts.push_back(tok);
                if (parts.size() < 5) continue;

                const std::string& k1 = parts[1];
                const std::string& k2 = parts[2];
                int ntype = 0, ex1 = 0, ex2 = 0;
                try { ntype = std::stoi(parts[3]); } catch (...) {}
                try { ex1 = std::stoi(parts[4]); } catch (...) {}
                if (parts.size() >= 6) { try { ex2 = std::stoi(parts[5]); } catch (...) {} }

                const std::string resp1 = format_exile_text(ne_.get_string_or(static_cast<uint16_t>(id + 1)));
                std::string resp2;
                if (const auto* r2 = ne_.get_string(static_cast<uint16_t>(id + 2))) {
                    if (r2->find('^') == std::string::npos && !r2->empty()) {
                        resp2 = format_exile_text(*r2);
                    }
                }
                if (resp1.empty() && ntype < 9) continue;

                std::string label = (k1 != "xxxx" && !k1.empty()) ? k1 : k2;
                if (label == "xxxx" || label.empty()) continue;
                if (ntype == 3) label += " (" + std::to_string(std::max(1, ex1)) + "g)";
                else if (ntype == 5 || ntype == 7 || ntype == 11 || ntype == 12 || ntype == 17 || ntype == 20) label += " [Shop]";
                else if (ntype == 6 || ntype == 8 || ntype == 13) label += " [Sell]";
                else if (ntype == 9) label += " [Train]";
                else if (ntype == 14 || ntype == 15 || ntype == 122 || ntype == 167) label += " [Spells]";
                else if (ntype == 16) label += " [Alch]";
                else if (ntype == 18) label += " [Heal]";
                else if (ntype == 19) label += " [ID]";
                else if (ntype == 21) label += " [Boat]";
                else if (ntype == 22) label += " [Map]";
                else if (ntype == 25) label += " [Jobs]";
                else if (ntype == 120 || ntype == 146) label += " [Horses]";
                else if (ntype >= 100) label += " [Quest]";

                TalkTopic tp{label, resp1, ntype, ex1, {}, k1, k2, resp2, ex2};
                talk_.all_topics.push_back(tp);
                if (talk_.topics.size() < 12 && seen.insert(k1).second) {
                    talk_.topics.push_back(std::move(tp));
                }
            }
            talk_.body = !look.empty() ? look : (!name.empty() ? name : "You speak with " + talk_.title + ".");
        }
    }

    if (talk_.topics.empty()) {
        talk_.body = talk_.title + " has nothing to say right now.";
    }
    log("Talking to " + talk_.title + ".");
}

void Engine::try_talk_nearby() {
    if (mode_ != GameMode::Town) return;
    static constexpr int kDirs[8][2] = {{0,-1},{1,0},{0,1},{-1,0},{1,-1},{-1,-1},{1,1},{-1,1}};
    const int ax = active_x(), ay = active_y();
    for (const auto& d : kDirs) {
        if (const auto* m = monster_at(ax + d[0], ay + d[1])) {
            if (m->attitude != 1) {
                start_talk(*m);
                return;
            }
        }
    }
    log("No friendly NPC adjacent.");
}

// A master item as the EXE carries it: the 63-byte record FUN_1068_0045
// builds (master_item_record), with the fields decoded from that record.
PcItem Engine::make_pc_item(int id) const {
    const ItemRecord rec = master_item_record(id);
    return decode_item_record(rec.data());
}

// FUN_1070_094b: item weight. Stackables (arrows/bolts/thrown/potions/herbs)
// multiply byte 19 (weight) by byte 7 (charges).
int Engine::item_weight(const PcItem& it) {
    if (it.variety == 0) return 0;
    const bool stacked = (it.variety == 5 || it.variety == 6 || it.variety == 24 ||
                          it.variety == 7 || (it.variety == 21 && it.charges > 0));
    if (stacked) return static_cast<int>(it.charges) * static_cast<int>(it.weight);
    return static_cast<int>(it.weight);
}

// FUN_1070_082e: PC maximum carry weight = 100 + min(Str, 20) * 15
// + 30 (trait 9, Strong Back) - 50 (trait 15, Frail).
int Engine::pc_max_weight(int pc_idx) const {
    if (pc_idx < 0 || pc_idx >= 6) return 0;
    const auto& pc = party_pcs_[static_cast<size_t>(pc_idx)];
    const int str = std::clamp<int>(pc.skills[0], 0, 20);
    const int bonus = pc.traits[9] ? 30 : 0;
    const int pen = pc.traits[15] ? -50 : 0;
    return 100 + str * 15 + bonus + pen;
}

// FUN_1070_08aa: PC current carried weight, minus 30 if carrying an ability-117
// ('u') burden-reducing item, clamped >= 0.
int Engine::pc_carry_weight(int pc_idx) const {
    if (pc_idx < 0 || pc_idx >= 6) return 0;
    const auto& pc = party_pcs_[static_cast<size_t>(pc_idx)];
    int total = 0;
    bool has_lightener = false;
    for (const auto& it : pc.items) {
        if (it.variety > 0) {
            total += item_weight(it);
            if (it.ability == 117) has_lightener = true;
        }
    }
    if (has_lightener) total -= 30;
    return std::max(0, total);
}

// FUN_1070_01d1: give an item to a living PC if they have a free slot (< 24)
// and enough carry weight. Handles auto-equip cursed ability 129 (-0x7f).
bool Engine::pc_give_item(int pc_idx, PcItem it, bool verbose) {
    if (pc_idx < 0 || pc_idx >= 6) return false;
    if (it.variety == 0) return true;
    auto& pc = party_pcs_[static_cast<size_t>(pc_idx)];
    if (pc.main_status != 1 || pc.items.size() >= 24) {
        if (verbose) log(pc.name + "'s pack is full!");
        return false;
    }
    const int free_wt = pc_max_weight(pc_idx) - pc_carry_weight(pc_idx);
    if (free_wt < item_weight(it)) {
        if (verbose) log(pc.name + " cannot carry that much weight!");
        return false;
    }
    if (it.ability == 129) { // -0x7f: auto-equip cursed item (FUN_1070_01d1)
        it.ability = 14;
        it.cursed = true;
        it.equipped = true;
        it.identified = true;
        it.raw[10] = 14;
        it.raw[15] = 1;
        it.raw[19] = 20;
        it.weight = 20;
    } else if (it.ability == 117) { // 'u': burden-reducing item transform (FUN_1070_01d1)
        it.ability = 0;
        it.identified = true;
        it.raw[10] = 0;
        it.raw[15] = 1;
        it.raw[19] = 0xec; // -20
        it.weight = 0xec;
    }
    write_item_flags(it.raw, it);
    pc.items.push_back(std::move(it));
    return true;
}

void Engine::submit_talk_ask(const std::string& query) {
    std::string q;
    for (char c : query) {
        if (std::isalnum(static_cast<unsigned char>(c))) q.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    if (q.size() > 4) q.resize(4);
    if (q.empty()) return;
    for (const auto& tp : talk_.all_topics) {
        std::string k1 = tp.key1, k2 = tp.key2;
        std::transform(k1.begin(), k1.end(), k1.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        std::transform(k2.begin(), k2.end(), k2.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if ((k1 != "xxxx" && !k1.empty() && k1.rfind(q, 0) == 0) ||
            (k2 != "xxxx" && !k2.empty() && k2.rfind(q, 0) == 0)) {
            activate_talk_topic(tp);
            return;
        }
    }
    talk_.body = talk_.title + " shrugs. \"I don't know anything about '" + query + "'.\"";
}

void Engine::activate_talk_topic(const TalkTopic& tp) {
    if (tp.node_type == 1) { // Conditional SDF check (ex1, ex2)
        const bool flag = (sdf(tp.extra1 % 300, tp.extra2 % 10) != 0);
        talk_.body = (flag && !tp.resp2.empty()) ? tp.resp2 : tp.response;
        return;
    }
    if (tp.node_type == 2) { // Set SDF flag (ex1, ex2) on first ask
        const int r = tp.extra1 % 300, c = tp.extra2 % 10;
        if (sdf(r, c) == 0) {
            set_sdf(r, c, 1);
            talk_.body = tp.response;
            log("Quest flag updated (" + std::to_string(r) + "," + std::to_string(c) + ").");
        } else {
            talk_.body = !tp.resp2.empty() ? tp.resp2 : tp.response;
        }
        return;
    }
    if (tp.node_type >= 100 && tp.node_type <= 170) { // talk specials compiled into the EXE
        talk_special(tp.node_type, tp);
        return;
    }
    if (tp.node_type == 25) { // Job board (FUN_1020_1d1d case 25): extra 1 is the board
        const int board = tp.extra1;
        if (board >= 0 && board < 6 && pbyte(0x847f + board) > 0) { // on probation: the reply
            talk_.body = tp.response;
            return;
        }
        open_job_board(board);
        talk_.body = "You conclude your business.";
        return;
    }
    if (tp.node_type == 3) { // Inn
        const uint32_t cost = static_cast<uint32_t>(std::max(1, tp.extra1));
        if (party_gold_ < cost) {
            talk_.body = "You don't have enough gold (" + std::to_string(cost) + "g needed).";
            return;
        }
        party_gold_ -= cost;
        party_age_ += 800;
        for (auto& pc : party_pcs_) {
            if (pc.main_status == 1) {
                pc.cur_health = pc.max_health;
                pc.cur_sp = pc.max_sp;
                pc.status[2] = 0;
            }
        }
        if (sfx_enabled_) assets_.play_sound(10);
        talk_.body = tp.response + "\n\n(Party fully rested! -" + std::to_string(cost) + "g)";
        log("Rested at inn (-" + std::to_string(cost) + "g).");
        return;
    }
    if (tp.node_type == 10) { // Drink / food
        const uint32_t cost = static_cast<uint32_t>(std::max(1, tp.extra1));
        if (party_gold_ < cost) {
            talk_.body = "You need " + std::to_string(cost) + " gold.";
            return;
        }
        party_gold_ -= cost;
        party_food_ += 10;
        talk_.body = tp.response + "\n\n(+10 food, -" + std::to_string(cost) + "g)";
        return;
    }
    if (tp.node_type == 9) { // Trainer
        talk_.active = false;
        charsheet_.active = true;
        log("Opened training (Character Sheet).");
        return;
    }
    if (tp.node_type == 13) { // Sell Supplies
        open_shop(6, "Sell Supplies");
        return;
    }

    if (tp.node_type == 18) { // Temple Healer (FUN_1020_2283: shop type 3, level extra1)
        const std::string title = tp.response.empty() ? (talk_.title + " — Healer") : tp.response.substr(0, 28);
        exe_shop(3, 0, 0, tp.extra1, title);
        return;
    }
    if (tp.node_type == 19) { // Identifier
        const uint32_t cost = static_cast<uint32_t>(std::max(20, tp.extra1));
        if (party_gold_ < cost) {
            talk_.body = "Identification costs " + std::to_string(cost) + " gold.";
            return;
        }
        int cnt = 0;
        for (auto& pc : party_pcs_)
            for (auto& it : pc.items)
                if (!it.identified) { it.identified = true; ++cnt; }
        if (cnt == 0) { talk_.body = "All of your items are already identified."; return; }
        party_gold_ -= cost;
        if (sfx_enabled_) assets_.play_sound(kSfxMage);
        talk_.body = "Identified " + std::to_string(cnt) + " item(s) for " + std::to_string(cost) + " gold.";
        log("Identified " + std::to_string(cnt) + " item(s).");
        return;
    }
    if (tp.node_type == 21) { // Boat Vendor
        const uint32_t cost = static_cast<uint32_t>(std::max(250, tp.extra1));
        if (party_gold_ < cost) {
            talk_.body = "A boat costs " + std::to_string(cost) + " gold.";
            return;
        }
        party_gold_ -= cost;
        bool unlocked = false;
        for (int i = 1; i < 30; ++i) {
            if (boats_[static_cast<size_t>(i)].exists && boats_[static_cast<size_t>(i)].which_town == town_id_ &&
                boats_[static_cast<size_t>(i)].property) {
                boats_[static_cast<size_t>(i)].property = 0;
                unlocked = true;
            }
        }
        if (!unlocked) {
            for (int i = 1; i < 30; ++i) {
                if (!boats_[static_cast<size_t>(i)].exists) {
                    auto& b = boats_[static_cast<size_t>(i)];
                    b.exists = 1; b.property = 0; b.which_town = static_cast<int16_t>(town_id_);
                    b.loc_x = static_cast<uint8_t>(active_x()); b.loc_y = static_cast<uint8_t>(active_y());
                    break;
                }
            }
        }
        if (sfx_enabled_) assets_.play_sound(kSfxClick);
        talk_.body = tp.response + "\n\n(Boat purchased! -" + std::to_string(cost) + "g)";
        log("Purchased a boat (-" + std::to_string(cost) + "g).");
        return;
    }
    if (tp.node_type == 22) { // Map Vendor
        const uint32_t cost = static_cast<uint32_t>(std::max(50, tp.extra1));
        if (party_gold_ < cost) { talk_.body = "Maps cost " + std::to_string(cost) + " gold."; return; }
        party_gold_ -= cost;
        talk_.active = false;
        reveal_current_map();
        show_minimap_ = true;
        log("Bought local map (-" + std::to_string(cost) + "g).");
        return;
    }
    if (tp.node_type == 5 || tp.node_type == 7 || tp.node_type == 11 || tp.node_type == 12 ||
        (tp.node_type >= 14 && tp.node_type <= 17)) {
        // Talk nodes in FUN_1020_2283 (Code5): the shopkeeper's creature start
        // bytes 6 and 7 give the first and last stock index; the node's first
        // number is the price level. Node 17 sells list ex1 (types 5..9) at
        // level ex2 + 1.
        const std::string title = tp.response.empty() ? (talk_.title + "'s Shop") : tp.response.substr(0, 28);
        int first = 0, last = -1;
        if (talk_.creature_idx >= 0 && static_cast<size_t>(talk_.creature_idx) < active_creatures_.size()) {
            const auto& npc = active_creatures_[static_cast<size_t>(talk_.creature_idx)];
            first = npc.alt_species; // start byte 6
            last = npc.facial_pic;   // start byte 7
        }
        int type = 0, level = tp.extra1;
        switch (tp.node_type) {
        case 5: type = 1; break;
        case 7: type = 0; break;
        case 11: type = 4; break;
        case 12: type = 2; break;
        case 14: case 15: case 16: type = tp.node_type - 4; break; // spells, alchemy recipes
        default: type = tp.extra1 + 5; level = tp.extra2 + 1; break;
        }
        exe_shop(type, first, last, level, title);
        return;
    }
    if (tp.node_type == 6 || tp.node_type == 8 || tp.node_type == 20) {
        const std::string title = tp.response.empty() ? (talk_.title + "'s Shop") : tp.response.substr(0, 28);
        open_shop(tp.node_type, title);
        return;
    }
    talk_.body = tp.response + (tp.resp2.empty() ? "" : ("\n\n" + tp.resp2));
}

void Engine::open_shop(int node_type, const std::string& title) {
    talk_.active = false;
    popup_.active = false;
    spells_.active = false;
    charsheet_.active = false;
    shop_ = ShopState{};
    shop_.active = true;
    shop_.selling = (node_type == 6 || node_type == 8);
    shop_.title = title;

    if (!shop_.selling) {
        for (size_t mid = 0; mid < tables_.master_items.size(); ++mid) {
            const auto& mi = tables_.master_items[mid];
            if (mi.full_name.empty() || mi.value == 0 || mi.value > 2500) continue;
            bool ok = false;
            if (node_type == 7) ok = (mi.variety == 1 || mi.variety == 2 || mi.variety == 5 || mi.variety == 6);
            else if (node_type == 5) ok = (mi.variety >= 12 && mi.variety <= 16);
            else if (node_type == 11) ok = (mi.variety == 7 || mi.variety == 4 || mi.variety == 11);
            else if (node_type == 12) ok = (mi.variety == 7 || mi.variety == 8 || mi.variety == 18 || mi.variety == 19 || mi.variety == 20);
            else if (node_type == 17 || node_type == 20) ok = (mi.variety == 7 || mi.bonus > 0 || mi.ability > 0 || mi.variety == 18 || mi.variety == 19);
            if (ok) {
                shop_.stock.push_back(make_pc_item(static_cast<int>(mid)));
                if (shop_.stock.size() >= 28) break;
            }
        }
        // Always include a ration option for provisioners
        if (node_type == 11 && !tables_.master_items.empty()) {
            PcItem rations = make_pc_item(1);
            rations.full_name = "Rations (10 Food)";
            rations.value = 10;
            shop_.stock.insert(shop_.stock.begin(), rations);
        }
        std::sort(shop_.stock.begin(), shop_.stock.end(),
                  [](const PcItem& a, const PcItem& b) { return a.value < b.value; });
    }
    log("Opened " + shop_.title + ".");
}

void Engine::buy_shop_item(size_t idx) {
    if (idx >= shop_.stock.size()) return;
    const auto& it = shop_.stock[idx];
    const uint32_t price = shop_buy_price(idx);
    if (idx < shop_.healer_code.size() && shop_.healer_code[idx] >= 700) { // FUN_1020_06d9 case 7
        const int code = shop_.healer_code[idx];
        if (!pay_gold(static_cast<int>(price))) {
            log("Not enough gold.");
            return;
        }
        auto& pc = party_pcs_[static_cast<size_t>(std::clamp(selected_pc_, 0, 5))];
        switch (code) {
        case 700: pc.cur_health = pc.max_health; break;
        case 701: pc.status[2] = 0; break;
        case 702: pc.status[7] = 0; break;
        case 703: pc.status[12] = 0; break;
        case 704:
            for (auto& pit : pc.items) {
                if (pit.equipped && (pit.ability == 14 || pit.ability == 95)) {
                    pit.ability = 0;
                    pit.cursed = false;
                    pit.raw[10] = 0;
                }
            }
            break;
        case 705:
        case 706:
        case 707:
            pc.main_status = 1;
            if (pc.cur_health <= 0) pc.cur_health = std::max<int16_t>(1, pc.max_health);
            break;
        case 708: pc.status[9] = 0; break;
        default: break;
        }
        if (sfx_enabled_) assets_.play_sound(kSfxHeal);
        log(pc.name + ": " + it.full_name + " (-" + std::to_string(price) + "g).");
        const int lvl = shop_.exe_level;
        const std::string ttl = shop_.title;
        exe_shop(3, 0, 0, lvl, ttl); // rebuild stock for this PC (FUN_1020_0ebe)
        return;
    }
    if (idx < shop_.recipe.size() && shop_.recipe[idx] >= 0) { // FUN_1020_06d9 case 5
        const int r = shop_.recipe[idx];
        if (alchemy_known(r)) {
            log("You already know that recipe.");
        } else if (!pay_gold(static_cast<int>(price))) {
            log("Not enough gold.");
        } else {
            if (sfx_enabled_) assets_.play_sound(0x3e);
            log("You buy an alchemical recipe.");
            set_pbyte(0x831e + r, 1); // party + 0x831e[17]: recipes known
        }
        return;
    }
    if (party_gold_ < price) {
        log("Need " + std::to_string(price) + "g.");
        return;
    }
    if (idx < shop_.food.size() && shop_.food[idx] > 0) { // FUN_1020_06d9 case 6
        party_gold_ -= price;
        party_food_ += static_cast<uint32_t>(shop_.food[idx]);
        if (sfx_enabled_) assets_.play_sound(1);
        log("Bought food (+" + std::to_string(shop_.food[idx]) + ", -" + std::to_string(price) + "g).");
        return;
    }
    if (shop_.prices.empty() && (it.variety == 4 || it.variety == 11)) {
        party_gold_ -= it.value;
        party_food_ += 10;
        if (sfx_enabled_) assets_.play_sound(1);
        log("Bought food (+10, -" + std::to_string(it.value) + "g).");
        return;
    }
    PcItem bought = it;
    bought.identified = true; // FUN_1020_06d9 sets byte 15 before giving it
    bought.raw[15] = 1;
    if (!pc_give_item(selected_pc_, std::move(bought), true)) return;
    party_gold_ -= price;
    if (sfx_enabled_) assets_.play_sound(1);
    log("Bought " + it.full_name + " (-" + std::to_string(price) + "g).");
    // FUN_1020_06d9: a merchant's item leaves its list (variety 0) and the
    // stock is rebuilt (FUN_1020_0ebe), so it is gone from the shop.
    if (idx < shop_.merchant_slot.size() && shop_.merchant_slot[idx] >= 0) {
        const size_t off = static_cast<size_t>(shop_.merchant_slot[idx]);
        party_rec_[off] = 0;
        party_rec_[off + 1] = 0;
        const auto at = static_cast<std::ptrdiff_t>(idx);
        shop_.stock.erase(shop_.stock.begin() + at);
        if (idx < shop_.prices.size()) shop_.prices.erase(shop_.prices.begin() + at);
        if (idx < shop_.food.size()) shop_.food.erase(shop_.food.begin() + at);
        if (idx < shop_.recipe.size()) shop_.recipe.erase(shop_.recipe.begin() + at);
        shop_.merchant_slot.erase(shop_.merchant_slot.begin() + at);
    }
}

void Engine::sell_pc_item(size_t idx) {
    auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    if (idx >= pc.items.size()) return;
    const auto& it = pc.items[idx];
    if (it.equipped) {
        log("Unequip " + it.full_name + " first.");
        return;
    }
    const uint32_t gain = std::max<uint32_t>(1, it.value / 2);
    party_gold_ += gain;
    log("Sold " + (it.full_name.empty() ? it.short_name : it.full_name) + " (+" + std::to_string(gain) + "g).");
    pc.items.erase(pc.items.begin() + static_cast<ptrdiff_t>(idx));
    if (sfx_enabled_) assets_.play_sound(1);
}

void Engine::trigger_town_hostility(const std::string& reason) {
    if (mode_ != GameMode::Town || encounter_.active) return;
    if (!town_hostile_) {
        town_hostile_ = true;
        for (auto& c : active_creatures_) {
            if (c.active && c.species != 0) c.attitude = 1;
        }
        if (sfx_enabled_) assets_.play_sound(kSfxSword);
        log("CRIME! " + reason + " The town turns hostile!");
    }
}

void Engine::open_spell_shop(bool priest, const std::string& title) {
    talk_.active = popup_.active = spells_.active = shop_.active = charsheet_.active = container_.active = alchemy_.active = item_info_.active = false;
    spell_shop_ = SpellShopState{};
    spell_shop_.active = true;
    spell_shop_.priest = priest;
    spell_shop_.title = title;
    const auto& cat = priest ? spells_.priest_spells : spells_.mage_spells;
    for (const auto& sp : cat) {
        if (sp.id < 0 || sp.id >= 62) continue;
        spell_shop_.offers.push_back(sp);
        spell_shop_.prices.push_back(sp.min_skill * sp.min_skill * 25 + sp.sp_cost * 15);
    }
}

void Engine::buy_spell(size_t idx) {
    if (!spell_shop_.exe) { // the engine's own spell list (no EXE range)
        if (idx >= spell_shop_.offers.size()) return;
        auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
        const auto& sp = spell_shop_.offers[idx];
        const bool knows = spell_shop_.priest ? (pc.priest_spells[static_cast<size_t>(sp.id)] != 0)
                                              : (pc.mage_spells[static_cast<size_t>(sp.id)] != 0);
        if (knows) {
            log(pc.name + " already knows " + sp.name + ".");
            return;
        }
        const uint32_t price = static_cast<uint32_t>(spell_shop_.prices[idx]);
        if (party_gold_ < price) {
            log("Need " + std::to_string(price) + " gold to learn " + sp.name + ".");
            return;
        }
        party_gold_ -= price;
        if (spell_shop_.priest) pc.priest_spells[static_cast<size_t>(sp.id)] = 1;
        else pc.mage_spells[static_cast<size_t>(sp.id)] = 1;
        if (sfx_enabled_) assets_.play_sound(spell_shop_.priest ? kSfxPriest : kSfxMage);
        log(pc.name + " learned " + sp.name + " (-" + std::to_string(price) + "g)!");
        return;
    }
    buy_spell_task(idx);
}

// FUN_1020_06d9 cases 8 (mage, PC + 0x6bc) and 9 (priest, PC + 0x67e). No
// skill check: the selected PC learns the spell if it doesn't know it and the
// party can pay. A member of Anama (party byte 0xac == 3) buying a mage spell
// is asked to leave the order first (dialogs 0xbe9, 0xbea): byte 0xac becomes
// 1, special item 39 is taken, and every PC loses 6 maximum spell points, 2
// Priest Spells skill, and each priest spell 30..61 with chance 2 in 3.
ExeTask Engine::buy_spell_task(size_t idx) {
    if (idx >= spell_shop_.offers.size()) co_return;
    const bool priest = spell_shop_.priest;
    const SpellDef sp = spell_shop_.offers[idx];
    const int price = spell_shop_.prices[idx];
    const int who = std::clamp(selected_pc_, 0, 5);
    if (!priest && pbyte(0xac) == 3) {
        if (!co_await ask(0xbe9)) co_return;
        co_await dlg(0xbea);
        set_pbyte(0xac, 1);
        set_pword(0x5a, 0);
        for (auto& pc : party_pcs_) {
            pc.max_sp = static_cast<int16_t>(std::max(0, pc.max_sp - 6));
            pc.cur_sp = std::min(pc.cur_sp, pc.max_sp);
            pc.skills[10] = static_cast<int16_t>(std::max(0, pc.skills[10] - 2));
            for (int s = 30; s < 62; ++s) {
                if (get_ran(1, 0, 2) < 2) pc.priest_spells[static_cast<size_t>(s)] = 0;
            }
        }
    }
    auto& pc = party_pcs_[static_cast<size_t>(who)];
    auto& known = priest ? pc.priest_spells : pc.mage_spells;
    if (sp.id < 0 || sp.id >= 62) co_return;
    if (known[static_cast<size_t>(sp.id)] == 1) {
        log("You already have this spell.");
        co_return;
    }
    if (!pay_gold(price)) {
        log("Not enough gold.");
        co_return;
    }
    if (sfx_enabled_) assets_.play_sound(0x3e);
    log("You buy a spell.");
    known[static_cast<size_t>(sp.id)] = 1;
}

} // namespace e3
