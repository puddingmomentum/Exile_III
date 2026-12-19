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

PcItem Engine::make_pc_item(const MasterItem& mi) const {
    PcItem out;
    out.variety = mi.variety;
    out.item_level = mi.item_level;
    out.bonus = mi.bonus;
    out.protection = mi.protection;
    out.charges = mi.charges;
    out.graphic_num = mi.graphic_num;
    out.ability = mi.ability;
    out.value = mi.value;
    out.full_name = mi.full_name;
    out.short_name = mi.short_name;
    out.raw.fill(0);
    std::memcpy(out.raw.data(), mi.raw59.data(), 19);
    out.raw[19] = 10; // default weight
    std::memcpy(out.raw.data() + 23, mi.raw59.data() + 19, 40);
    return out;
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
    if (tp.node_type >= 100 && tp.node_type <= 170 &&
        tp.node_type != 120 && tp.node_type != 122 && tp.node_type != 146 && tp.node_type != 167) { // Story / Quest nodes
        auto award_quest = [&](int qflag_col, uint32_t gold, int xp, const std::string& msg) {
            if (sdf(210, qflag_col) != 0) {
                talk_.body = "You have already completed this task. Thank you for your service!";
                return;
            }
            set_sdf(210, qflag_col, 1);
            party_gold_ += gold;
            for (auto& pc : party_pcs_) {
                if (pc.main_status == 1 && pc.cur_health > 0) {
                    pc.experience = static_cast<int16_t>(pc.experience + xp);
                    check_level_up(pc);
                }
            }
            if (sfx_enabled_) assets_.play_sound(kSfxLevelUp);
            talk_.body = msg + "\n\n(Quest Complete: +" + std::to_string(gold) + " gold, +" + std::to_string(xp) + " XP!)";
            log("Quest reward: +" + std::to_string(gold) + "g, +" + std::to_string(xp) + " XP!");
        };
        if (tp.node_type == 100) {
            set_sdf(210, 0, 1);
            talk_.body = "You are officially enlisted in the service of Fort Emergence! Investigate the plagues troubling Valorim and report back.";
        } else if (tp.node_type == 101) {
            award_quest(1, 150, 25, "The commander commends your service to Valorim and pays your bounty.");
        } else if (tp.node_type == 102) {
            if (sdf(210, 2) == 0) {
                set_sdf(210, 2, 1);
                party_food_ += 20;
                talk_.body = "The quartermaster hands you fresh troop rations. (+20 food)";
                log("Received +20 troop rations.");
            } else {
                talk_.body = "You've already drawn your rations for now.";
            }
        } else if (tp.node_type == 103) {
            award_quest(3, 200, 40, "Your evidence is carefully recorded. The authorities reward your diligence.");
        } else if (tp.node_type == 105) {
            award_quest(5, 250, 50, "The Tower of Magi rewards your arcane investigation.");
        } else if (tp.node_type == 109) {
            if (spec_items_[7] == 0) {
                spec_items_[7] = 1;
                if (sfx_enabled_) assets_.play_sound(kSfxMage);
                talk_.body = "You receive the Amulet of Rapid Returning! (Check Spec panel)";
                log("Obtained Special Item: Amulet of Rapid Returning!");
            } else {
                talk_.body = "You already carry the Amulet of Rapid Returning.";
            }
        } else {
            const int qr = 220 + (tp.node_type % 70);
            if (sdf(qr, 0) == 0) {
                set_sdf(qr, 0, 1);
                party_gold_ += 50;
                talk_.body = (!tp.response.empty() ? tp.response : (talk_.title + " notes your progress on this quest.")) +
                             "\n\n(Quest updated! +50g)";
                log("Quest progress updated (#" + std::to_string(tp.node_type) + ").");
            } else {
                talk_.body = !tp.response.empty() ? tp.response : "This matter has already been settled.";
            }
        }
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
    if (tp.node_type == 14 || tp.node_type == 122 || tp.node_type == 167) { // Mage Spell Trainer
        open_spell_shop(false, talk_.title + " — Mage Spells");
        return;
    }
    if (tp.node_type == 15) { // Priest Spell Trainer
        open_spell_shop(true, talk_.title + " — Priest Spells");
        return;
    }
    if (tp.node_type == 16) { // Alchemy
        open_alchemy();
        return;
    }
    if (tp.node_type == 18) { // Temple Healer
        const uint32_t cost = static_cast<uint32_t>(std::max(25, tp.extra1));
        if (party_gold_ < cost) {
            talk_.body = "Healing & resurrection costs " + std::to_string(cost) + " gold.";
            return;
        }
        party_gold_ -= cost;
        for (auto& pc : party_pcs_) {
            if (pc.main_status == 1) {
                pc.cur_health = pc.max_health;
                pc.cur_sp = pc.max_sp;
                pc.status.fill(0);
            }
        }
        if (sfx_enabled_) assets_.play_sound(kSfxHeal);
        talk_.body = tp.response + "\n\n(Party healed, cured & revived! -" + std::to_string(cost) + "g)";
        log("Healed at temple (-" + std::to_string(cost) + "g).");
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
    if (tp.node_type == 120 || tp.node_type == 146) { // Horse Vendor
        const uint32_t cost = static_cast<uint32_t>(std::max(500, tp.extra1));
        if (party_gold_ < cost) { talk_.body = "Horses cost " + std::to_string(cost) + " gold."; return; }
        party_gold_ -= cost;
        bool unlocked = false;
        for (int i = 1; i < 30; ++i) {
            if (horses_[static_cast<size_t>(i)].exists && horses_[static_cast<size_t>(i)].which_town == town_id_ &&
                horses_[static_cast<size_t>(i)].property) {
                horses_[static_cast<size_t>(i)].property = 0;
                unlocked = true;
            }
        }
        if (!unlocked) {
            for (int i = 1; i < 30; ++i) {
                if (!horses_[static_cast<size_t>(i)].exists) {
                    auto& h = horses_[static_cast<size_t>(i)];
                    h.exists = 1; h.property = 0; h.which_town = static_cast<int16_t>(town_id_);
                    h.loc_x = static_cast<uint8_t>(active_x()); h.loc_y = static_cast<uint8_t>(active_y());
                    break;
                }
            }
        }
        if (sfx_enabled_) assets_.play_sound(kSfxClick);
        talk_.body = tp.response + "\n\n(Horses purchased! -" + std::to_string(cost) + "g)";
        log("Purchased horses (-" + std::to_string(cost) + "g).");
        return;
    }
    if (tp.node_type == 5 || tp.node_type == 6 || tp.node_type == 7 ||
        tp.node_type == 8 || tp.node_type == 11 || tp.node_type == 12 ||
        tp.node_type == 17 || tp.node_type == 20) {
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
        for (const auto& mi : tables_.master_items) {
            if (mi.full_name.empty() || mi.value == 0 || mi.value > 2500) continue;
            bool ok = false;
            if (node_type == 7) ok = (mi.variety == 1 || mi.variety == 2 || mi.variety == 5 || mi.variety == 6);
            else if (node_type == 5) ok = (mi.variety >= 12 && mi.variety <= 16);
            else if (node_type == 11) ok = (mi.variety == 7 || mi.variety == 4 || mi.variety == 11);
            else if (node_type == 12) ok = (mi.variety == 7 || mi.variety == 8 || mi.variety == 18 || mi.variety == 19 || mi.variety == 20);
            else if (node_type == 17 || node_type == 20) ok = (mi.variety == 7 || mi.bonus > 0 || mi.ability > 0 || mi.variety == 18 || mi.variety == 19);
            if (ok) {
                shop_.stock.push_back(make_pc_item(mi));
                if (shop_.stock.size() >= 28) break;
            }
        }
        // Always include a ration option for provisioners
        if (node_type == 11 && !tables_.master_items.empty()) {
            PcItem rations = make_pc_item(tables_.master_items[1]);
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
    if (party_gold_ < it.value) {
        log("Need " + std::to_string(it.value) + "g.");
        return;
    }
    if (it.variety == 4 || it.variety == 11) {
        party_gold_ -= it.value;
        party_food_ += 10;
        if (sfx_enabled_) assets_.play_sound(1);
        log("Bought food (+10, -" + std::to_string(it.value) + "g).");
        return;
    }
    auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    if (pc.items.size() >= 24) {
        log(pc.name + "'s pack is full!");
        return;
    }
    party_gold_ -= it.value;
    pc.items.push_back(it);
    if (sfx_enabled_) assets_.play_sound(1);
    log("Bought " + it.full_name + " (-" + std::to_string(it.value) + "g).");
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
    const auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    const auto& cat = priest ? spells_.priest_spells : spells_.mage_spells;
    for (const auto& sp : cat) {
        if (sp.id < 0 || sp.id >= 62) continue;
        const bool knows = priest ? (pc.priest_spells[static_cast<size_t>(sp.id)] != 0)
                                  : (pc.mage_spells[static_cast<size_t>(sp.id)] != 0);
        if (!knows) {
            spell_shop_.offers.push_back(sp);
            spell_shop_.prices.push_back(sp.min_skill * 40 + sp.sp_cost * 15);
        }
    }
    if (spell_shop_.offers.empty()) {
        spell_shop_.active = false;
        log(pc.name + " already knows all spells taught here!");
    }
}

void Engine::buy_spell(size_t idx) {
    if (idx >= spell_shop_.offers.size()) return;
    auto& pc = party_pcs_[static_cast<size_t>(selected_pc_)];
    const auto& sp = spell_shop_.offers[idx];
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
    spell_shop_.offers.erase(spell_shop_.offers.begin() + static_cast<ptrdiff_t>(idx));
    spell_shop_.prices.erase(spell_shop_.prices.begin() + static_cast<ptrdiff_t>(idx));
    if (spell_shop_.offers.empty()) spell_shop_.active = false;
}

} // namespace e3
