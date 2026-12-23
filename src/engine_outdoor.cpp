// Outdoor special handlers ported from EXILE3.EXE (Code21/Code22).
//
// Text-only ids (100+) and the 50..59 fight markers are handled before these
// run (see Engine::check_special_encounter). Each handler is a coroutine so it
// can wait for dialogs the way the EXE does; see exe_task.hpp. `co_return
// block()` is the EXE's "return 0": the party doesn't move onto the square.
// Per-sector flags are stuff_done[200 + sector][id] (osdf_off).

#include "engine.hpp"
#include "engine_internal.hpp"

#include <algorithm>

namespace e3 {

// FUN_10c0_482d: the shrine's three questions (dialogs 0x166c/0x166d). Each
// visit that passes raises the shrine progress byte (0xb41) and grants the
// next blessing. Reports false if the party is turned away.
ExeTask Engine::shrine_task(std::function<void(bool)> done) {
    auto t = [this](int i, int j = 0) { text2(0x57, i, j > 0 ? 0x57 : 0, j); };
    const int progress = pbyte(0xb41);
    int b = co_await dlg(0x166c);
    if (b == 1) {
        if (progress < 4) { t(0x35); done(false); co_return; }
        t(0x3b);
    }
    b = co_await dlg(0x166d);
    if (b == 1) {
        if (progress < 2) { t(0x36); done(false); co_return; }
        t(0x3c);
    }
    if (b == 3) {
        if (progress < 3) { t(0x40); done(false); co_return; }
        t(0x3c);
    }
    t(0x37);
    set_pbyte(0xb41, static_cast<uint8_t>(progress + 1));
    switch (progress + 1) {
    case 1: t(0x38); party_learn_spell(0x80); break;
    case 2: t(0x39); party_learn_spell(0x21); break;
    case 3:
        t(0x3a);
        for (auto& pc : party_pcs_) {
            if (pc.skills[1] < 0x12) ++pc.skills[1];
        }
        break;
    case 4: text2(0x53, 0xd); party_award_xp(0x28); break;
    case 5: text2(0x53, 0xe, 0x53, 0xf); party_learn_spell(0x38); party_learn_spell(0x3d); break;
    default: break;
    }
    t(0x3d);
    done(true);
}

CallbackAwait<bool> Engine::shrine() {
    return CallbackAwait<bool>{[this](std::function<void(bool)> done) { shrine_task(done); }};
}

// FUN_10a0_0062: sectors 0..20.
ExeTask Engine::outdoor_special_0_20(int sector, int sid) {
    const int L = specials::outdoor_text_list(sector);
    auto text = [this, L](int i, int j = 0) { text2(L, i, j > 0 ? L : 0, j); };
    auto flag = [this, sector](int col) { return osdf_off(sector, col); };
    auto ambush = [this, sector, L](int i1, int i2, int group, int flag_off, int code, int l1 = -1) {
        outdoor_ambush(sector, l1 < 0 ? L : l1, i1, L, i2, group, flag_off, code);
    };
    auto block = [this] { block_outdoor_move(); };
    auto once = [this, text](int flag_off, int i, int j = 0) { // FUN_10e0_0044
        if (pbyte(flag_off) != 0) return;
        set_pbyte(flag_off, specials::kDisabledFlag);
        text(i, j);
    };

    switch (sector) {
    case 0:
        if (sid == 1) {
            if (pbyte(0xc4b) == 0) co_await treasure(0x185, 0xc4b, 5000, 0);
            else text(0x16);
            ambush(0x17, 0, 0, osdf_off(0, 9), 0x33);
        }
        break;
    case 1: { // four markers: different text once byte 0xb41 (shrine progress) reaches 4
        const bool advanced = pbyte(0xb41) >= 4;
        if (pbyte(0x867) != 0) {
            if (sid == 3) set_pbyte(0x861, specials::kDisabledFlag);
            break;
        }
        switch (sid) {
        case 1: text(advanced ? 0x22 : 0x23); set_pbyte(0x85f, specials::kDisabledFlag); break;
        case 2: text(advanced ? 0x24 : 0x25); set_pbyte(0x860, specials::kDisabledFlag); break;
        case 3:
            if (advanced) {
                text(0x26);
                block();
            }
            break;
        case 4: text(advanced ? 0x27 : 0x28); set_pbyte(0x862, specials::kDisabledFlag); break;
        default: break;
        }
        break;
    }
    case 2:
        switch (sid) {
        case 1: case 2: case 3:
            if (!co_await ask(0x139c)) { block(); co_return; }
            ambush(0x29, 0, 0, flag(sid), sid + 0x32);
            break;
        case 4:
            if (!co_await ask(0x139d)) { block(); co_return; }
            ambush(0x2a, 0, 0, flag(sid), sid + 0x32);
            break;
        case 5:
            co_await treasure(0x141, flag(sid), 0x139e, 0x960);
            if (pbyte(flag(sid)) != 0) {
                set_pbyte(flag(sid), 0);
                ambush(0x2b, 0, 1, flag(sid), sid + 0x32);
            }
            break;
        default: break;
        }
        break;
    case 3:
        if (sid == 1) {
            if (pbyte(0xc4a) == 0) co_await treasure(0x181, 0xc4a, 0x13a6, 0);
            else text(0x11);
        } else if (sid == 2) {
            once(flag(2), 0x12, 0x13);
        } else if (sid == 3) {
            once(flag(3), 0x14, 0x15);
        }
        break;
    case 4:
        switch (sid) {
        case 1:
            if (co_await ask(0x13b0)) {
                ambush(0xc, 0, 0, flag(sid), 0x33);
            } else {
                co_await dlg(0x13b1);
                set_pbyte(0x87d, specials::kDisabledFlag);
            }
            break;
        case 2:
            ambush(0xd, 0, 0, flag(sid), 0x33);
            set_pbyte(0x87e, 0);
            block();
            break;
        case 3:
            if (pbyte(0xc49) == 0) co_await treasure(0x182, 0xc49, 0x13b2, 0);
            else text(0x21);
            break;
        case 4:
            if (co_await ask(0x13b3)) text(0xf, 0x10);
            else text(0xe);
            set_pbyte(0x880, specials::kDisabledFlag);
            break;
        case 5:
            ambush(0xd, 0, 0, flag(sid), 0x34);
            set_pbyte(0x881, 0);
            block();
            break;
        default: break;
        }
        break;
    case 5:
        if (sid == 1) { // a priest teaches two spells and Alchemy for 5000 gold; the square is never entered
            block();
            if (!co_await ask(0x13ba)) break;
            if (pbyte(0xac) == 3) { text(9); co_return; }
            if (pbyte(0x887) != 0) { text(7); co_return; }
            if (!co_await ask(0x13bb)) co_return;
            if (!pay_gold(5000)) {
                log("You don't have the gold.");
                break;
            }
            text(5, 6);
            party_learn_spell(0x97);
            party_learn_spell(0x9d);
            set_pbyte(0x887, 1);
            for (auto& pc : party_pcs_) {
                if (pc.skills[12] > 0 && pc.skills[12] < 7 && rng_() % 2 == 0) ++pc.skills[12];
            }
        } else if (sid == 2) {
            if (pbyte(0xc48) == 0) co_await treasure(0x186, 0xc48, 0x13bc, 0);
            else text(8);
        } else if (sid == 3) {
            if (!co_await ask(0x13bd)) { block(); co_return; }
            ambush(0, 0, 0, flag(3), 0x33);
        }
        break;
    case 6:
        if (sid == 1) {
            if (pbyte(0xc46) == 0) co_await treasure(0x183, 0xc46, 0x13c4, 0);
            else text(1);
        }
        break;
    case 7:
        if (sid == 1) {
            once(flag(1), 0x2e, 0x2f);
        } else if (sid >= 2 && sid <= 7) {
            spawn_wandering_group(sector);
            set_pbyte(flag(sid), specials::kDisabledFlag);
        }
        break;
    case 8:
        if (sid == 1) {
            ambush(0x30, 0, 0, flag(1), 0x33);
        } else if (sid == 2) {
            if (co_await ask(0x13d8)) {
                text(0x31, 0x32);
                party_heal(100);
                set_pbyte(0x8a6, specials::kDisabledFlag);
            }
        } else if (sid == 3) {
            once(flag(3), 0x33);
        }
        break;
    case 9:
        switch (sid) {
        case 1:
            set_outdoor_view_tile(0x17, 0xd, 0x5b);
            text(0x19);
            set_pbyte(0x8af, specials::kDisabledFlag);
            break;
        case 2: case 3: case 4: // a toll: 100 food, or a fight
            if (!co_await ask(0x13e2)) {
                text(0x1e);
            } else if (party_food_ > 99) {
                party_food_ -= 100;
                text(0x1d);
                break;
            } else {
                text(0x1f);
                party_food_ = 0;
            }
            ambush(0, 0, sid > 3 ? 1 : 0, flag(sid), sid + 0x32);
            set_pbyte(flag(sid), specials::kDisabledFlag);
            break;
        case 5:
            ambush(0x1b, 0, 2, flag(sid), 0x37);
            [[fallthrough]];
        case 6:
            set_outdoor_view_tile(0x17, 3, 2);
            set_outdoor_view_tile(0x17, 2, 2);
            if (pbyte(0x8b4) == 0) text(0x1a);
            set_pbyte(0x8b4, 1);
            break;
        default: break;
        }
        break;
    case 10:
        if (sid == 1) { // three waves, one flag
            ambush(0x1f, 0x20, 0, flag(1), 0x33);
            set_pbyte(0x8b9, 0);
            ambush(0, 0, 1, flag(1), 0x34, 0x50);
            set_pbyte(0x8b9, 0);
            ambush(0, 0, 2, flag(1), 0x35, 0x50);
        } else if (sid == 2) {
            if (!co_await ask(0x139d)) { block(); co_return; }
            ambush(0x2a, 0, 3, flag(2), 0x36, 0x50);
        }
        break;
    case 11:
        if (sid == 1) {
            if (pbyte(0xc4c) == 0) co_await treasure(0x180, 0xc4c, 0x13f6, 0);
            else text(0x1b);
        } else if (sid == 2) {
            if (co_await ask(0x13f7)) ambush(0x1d, 0, 0, flag(2), 0x33);
            else text(0x1c);
            set_pbyte(0x8c4, specials::kDisabledFlag);
        }
        break;
    case 12:
        if (sid == 1) {
            co_await treasure(0x177, flag(1), 0x1400, 0);
        } else if (sid == 2) {
            if (pbyte(0x925) == 0) {
                co_await dlg(0x1450);
                block();
                co_return;
            }
            co_await dlg(0x1451);
            ambush(0x1e, 0, 0, osdf_off(12, 9), 0x33);
        }
        break;
    case 13:
        if (sid == 1) {
            if (!co_await ask(0x140a)) { block(); co_return; }
            ambush(0x19, 0, 0, flag(1), 0x33);
        } else if (sid == 2) {
            co_await treasure(0x48, flag(2), 0x140b, 0x8ca);
        } else if (sid == 3) {
            co_await treasure(0, flag(3), 0x140c, 0x151);
        }
        break;
    case 14:
        if (sid == 1) {
            if (pbyte(0x84a5) == 1) {
                text(0x13);
                set_pbyte(0x8e1, specials::kDisabledFlag);
            } else {
                text(0x14);
            }
        } else if (sid == 2 || sid == 3) {
            const int b = co_await dlg(0x1414);
            if (b == 1) { block(); co_return; }
            if (b == 3) {
                ambush(0, 0, 0, flag(sid), sid + 0x31);
                block();
                co_return;
            }
            if (b == 2) { // FUN_10b0_a3e3: PCs with trait 6 talk their way past
                int n = 0;
                for (const auto& pc : party_pcs_) n += (pc.main_status == 1 && pc.traits[6] > 0) ? 1 : 0;
                if (n == 0) {
                    ambush(0x16, 0, 0, flag(sid), sid + 0x31);
                } else {
                    text(0x15);
                    set_pbyte(flag(sid), specials::kDisabledFlag);
                }
            }
        }
        break;
    case 15:
        switch (sid) {
        case 1: case 3:
            if (!co_await ask(0x141e)) { block(); co_return; }
            ambush(0xd, 0, 0, flag(sid), sid == 1 ? 0x33 : 0x34);
            break;
        case 2:
            if (co_await ask(0x141f)) {
                for (int i = 0; i < 10; ++i) {
                    if (!give_master_item(0x189)) break;
                }
                set_pbyte(0x8ec, specials::kDisabledFlag);
            }
            break;
        case 4:
            if (pbyte(0xc47) == 0) co_await treasure(0x180, 0xc47, 0x1420, 0);
            else text(0x10);
            break;
        default: break;
        }
        break;
    case 16:
        if (sid == 1) co_await treasure(0x101, flag(1), 0x1428, 0x514);
        else if (sid == 2) ambush(0x21, 0x26, 0, flag(2), 0x33);
        break;
    case 17:
        if (sid == 1) {
            if (!co_await ask(0x1432)) { block(); co_return; }
            ambush(0, 0, 0, flag(1), 0x33);
        } else if (sid == 2) {
            text(0x24);
            if (pbyte(0x8ff) == 0) {
                if (!co_await ask(0x1432)) { block(); co_return; }
                ambush(0, 0, 0, flag(2), 0x34);
                set_pbyte(0x8ff, specials::kDisabledFlag);
            }
        }
        break;
    case 18:
        if (sid == 1) {
            if (pbyte(0xc57) == 0) co_await treasure(0x185, 0xc57, 0x143c, 0);
            else text(1);
        } else if (sid == 2) {
            if (!co_await ask(0x143d)) {
                text(3);
                block();
                co_return;
            }
            ambush(2, 0, 0, flag(2), 0x33);
        }
        break;
    case 19:
        switch (sid) {
        case 1:
            if (pbyte(0x913) == 0) {
                text(5, 6);
                set_pbyte(0x913, 1);
            } else {
                text(9);
            }
            break;
        case 2: co_await treasure(0x13c, flag(2), 0x1446, 0xa28); break;
        case 3: ambush(7, 0, 0, flag(3), 0x34); break;
        case 4: ambush(10, 0, 1, flag(4), 0x33); break;
        case 11:
            log("When the end is near ...");
            log("Pants on the pedestal ...");
            log("And step on the rune.");
            break;
        default: break;
        }
        break;
    case 20:
        if (sid == 1) {
            if (pbyte(0x925) == 0) {
                co_await dlg(0x1450);
                block();
                co_return;
            }
            co_await dlg(0x1451);
        }
        break;
    default:
        break;
    }
}

// FUN_10a0_1595: sectors 21..44.
ExeTask Engine::outdoor_special_21_44(int sector, int sid) {
    const int L = specials::outdoor_text_list(sector);
    auto text = [this, L](int i, int j = 0) { text2(L, i, j > 0 ? L : 0, j); };
    auto flag = [sector](int col) { return osdf_off(sector, col); };
    auto ambush = [this, sector, L](int i1, int i2, int group, int flag_off, int code) {
        outdoor_ambush(sector, L, i1, L, i2, group, flag_off, code);
    };
    auto block = [this] { block_outdoor_move(); };
    auto once = [this, text](int flag_off, int i, int j = 0) {
        if (pbyte(flag_off) != 0) return;
        set_pbyte(flag_off, specials::kDisabledFlag);
        text(i, j);
    };

    switch (sector) {
    case 23:
        switch (sid) {
        case 1:
            if (pbyte(0x943) == 0) {
                if (co_await ask(0x146e)) ambush(0, 0, 0, 0x943, 0x33);
            } else {
                co_await treasure(0x4d, flag(1), 0x146f, 0x47e);
            }
            break;
        case 2:
            if (pbyte(0x84d1) == 1) once(flag(2), 0x1b);
            break;
        case 3: // a toll of 300 gold, or a fight; the square is never entered
            if (co_await dlg(0x1470) == 2) {
                if (pay_gold(300)) text(0x1c);
                else ambush(0x1d, 0, 1, flag(3), 0x34);
            } else {
                ambush(0x1d, 0, 1, flag(3), 0x34);
            }
            block();
            break;
        case 4:
            ambush(0x1e, 0, 2, flag(4), 0x35);
            break;
        case 5:
            if (pbyte(0x93f) == 0) {
                if (!co_await ask(0x1471)) {
                    co_await dlg(0x1473);
                } else if (co_await ask(0x1472)) {
                    set_pbyte(0x93f, 1);
                    set_pword(0x6e, 1); // special item 49
                    text(0x28);
                } else {
                    set_pbyte(0x93f, 3);
                    text(0x20);
                }
            } else if (pbyte(0x93f) == 2) {
                text(0x1f);
                party_heal(200);
            } else if (pbyte(0x93f) == 3) {
                text(0x29);
            } else {
                break; // 1: free to pass
            }
            block();
            break;
        default: break;
        }
        break;
    case 24:
        switch (sid) {
        case 1: case 2: case 3:
            if (co_await ask(0x1478)) ambush(0x23, 0, 0, flag(sid), sid + 0x32);
            block();
            break;
        case 4:
            if (co_await ask(0x1479)) ambush(0x24, 0, 1, flag(4), 0x36);
            else set_pbyte(0x948, specials::kDisabledFlag);
            break;
        case 5:
            once(flag(5), 0x27);
            break;
        default: break;
        }
        break;
    case 27:
        if (sid == 1) {
            co_await treasure(0x6d, flag(1), 0x1496, 0xa28);
            ambush(2, 0, 0, osdf_off(27, 9), 0x33);
        } else if (sid == 2) {
            if (co_await ask(0x1497)) {
                if (co_await ask(0x1498)) exe_shop(2, 0xc1, 0xc4, 1, "Nice Potions");
                else text(3);
            }
            block();
        }
        break;
    case 28:
        switch (sid) {
        case 1:
            if (co_await ask(0x14a0)) ambush(5, 0, 0, flag(1), 0x33);
            else text(0x12);
            set_pbyte(0x96d, specials::kDisabledFlag);
            break;
        case 2:
            once(flag(2), 0xd);
            break;
        case 3:
            if (pbyte(0x975) != 0) {
                const int b = co_await dlg(0x14a1);
                if (b == 1) {
                    text(10);
                } else if (b == 2) {
                    co_await dlg(0x14a2);
                    set_pbyte(0x975, 2);
                    set_pbyte(0x96f, specials::kDisabledFlag);
                } else {
                    text(8, 9);
                    set_pbyte(0x96f, specials::kDisabledFlag);
                    set_pbyte(0x975, 5);
                }
                block();
            }
            break;
        case 4:
            once(flag(4), 6, 7);
            break;
        case 5:
            if (co_await ask(0x14a0)) text(0xb, 0xc);
            else text(0x12);
            set_pbyte(0x971, specials::kDisabledFlag);
            break;
        default: break;
        }
        break;
    case 29:
        if (sid == 1) {
            co_await treasure(0xb5, flag(1), 0x14aa, 0);
            if (rng_() % 5 < 4) set_pbyte(0x977, 0); // usually there is more next time
        } else if (sid == 2) { // a trainer raises Archery for 3000 gold
            if (co_await ask(0x14ab)) {
                block();
                if (party_gold_ < 3000) {
                    log("You don't have enough gold.");
                    co_return;
                }
                auto& pc = party_pcs_[static_cast<size_t>(std::clamp(selected_pc_, 0, 5))];
                if (pc.skills[7] > 12) {
                    log(pc.name + " can't learn any more here.");
                    co_return;
                }
                party_gold_ -= 3000;
                ++pc.skills[7];
                log(pc.name + "'s Archery improves.");
            }
        }
        break;
    case 30:
        switch (sid) {
        case 1:
            if (co_await shrine()) set_pbyte(0x981, specials::kDisabledFlag);
            block();
            break;
        case 2: ambush(0x10, 0, 0, flag(2), 0x33); break;
        case 3:
            if (co_await ask(0x14b4)) co_await dlg(0x14b5);
            break;
        case 4: co_await treasure(0x15b, flag(4), 0x14b6, 0); break;
        case 5: ambush(0x11, 0, 1, flag(5), 0x34); break;
        case 6: co_await treasure(0, flag(6), 0x14b7, 0x158); break;
        default: break;
        }
        break;
    case 31:
        if (sid == 1) {
            set_pbyte(0x98b, specials::kDisabledFlag);
            text(co_await ask(0x14be) ? 0x13 : 0x12);
        } else if (sid == 2) {
            co_await treasure(0x9c, flag(2), 0x14bf, 0);
        } else if (sid == 3) {
            ambush(0x14, 0, 0, flag(3), 0x33);
        }
        break;
    case 32:
        switch (sid) {
        case 1: ambush(0x22, 0, 0, flag(1), 0x33); break;
        case 2:
            if (pbyte(0x99d) != 0) {
                if (!co_await ask(0x14c9)) co_return;
                party_gold_ += 1500;
                for (int i = 0; i < 10; ++i) {
                    if (!give_master_item(0x19a)) break;
                }
                set_pbyte(0x996, specials::kDisabledFlag);
                co_return;
            }
            {
                const int b = co_await dlg(0x14c8);
                if (b == 1) { block(); co_return; }
                if (b == 3) ambush(0x23, 0, 1, osdf_off(32, 9), 0x34);
                if (b == 2) {
                    if (pbyte(0x119) == 0) ambush(0x23, 0, 1, osdf_off(32, 9), 0x34);
                    else text(0x27, 0x31);
                }
            }
            block();
            break;
        case 3:
            if (co_await shrine()) set_pbyte(0x997, specials::kDisabledFlag);
            block();
            break;
        case 4:
            if (co_await ask(0x14ca)) text(0x24);
            break;
        case 5:
            if (co_await ask(0x14ca)) {
                text(0x25);
                set_pbyte(0x999, specials::kDisabledFlag);
                for (int i = 0; i < 10; ++i) give_master_item(0x194);
            }
            break;
        case 6: case 7:
            if (co_await ask(0x14ca)) ambush(0x26, 0, 2, flag(sid), sid + 0x2f);
            break;
        default: break;
        }
        break;
    case 33:
        switch (sid) {
        case 1:
            if (co_await ask(0x14d2)) ambush(0x29, 0, 0, flag(1), 0x33);
            else text(0x28);
            set_pbyte(0x99f, specials::kDisabledFlag);
            break;
        case 2: once(flag(2), 0x2b, 0x2c); break;
        case 3: co_await treasure(0x186, flag(3), 0x14d3, 0); break;
        case 4: ambush(0x32, 0, 1, flag(4), 0x34); break;
        case 5: once(flag(5), 0x2f, 0x30); break;
        default: break;
        }
        break;
    case 36:
        switch (sid) {
        case 1:
            if (co_await ask(0x14f0)) {
                for (auto& pc : party_pcs_) {
                    if (pc.main_status == 1) pc.status[2] = static_cast<int16_t>(pc.status[2] + 6); // FUN_10b0_933f
                }
                ambush(0x17, 0x18, 0, flag(1), 0x33);
            }
            break;
        case 2: case 3: ambush(0x19, 0, 1, flag(sid), sid + 0x32); break;
        case 4: case 5: ambush(0x1a, 0, 2, flag(sid), sid + 0x32); break;
        default: break;
        }
        break;
    case 37:
        switch (sid) {
        case 1: if (pbyte(0xb27) == 1) text(0x1b); break;
        case 2: if (pbyte(0xb27) == 1) co_await treasure(0x15a, flag(2), 0x14fa, 0); break;
        case 3:
            if (pbyte(0x975) == 2 && co_await ask(0x14fb)) {
                ambush(0, 0, 1, flag(3), 0x33);
                set_pbyte(0x975, 3);
            }
            break;
        case 4:
            if (co_await ask(0x14fc)) ambush(0x1d, 0, 0, flag(4), 0x34);
            break;
        case 5:
            if (pbyte(0xc58) == 0) co_await treasure(0x184, 0xc58, 0x14fd, 0);
            else text(0x1e);
            break;
        default: break;
        }
        break;
    case 38:
        switch (sid) {
        case 1: ambush(1, 0, 0, flag(1), 0x33); break;
        case 2: ambush(2, 0, 1, flag(2), 0x34); break;
        case 3: ambush(1, 0, 0, flag(3), 0x35); break;
        case 4: ambush(2, 0, 1, flag(4), 0x36); break;
        case 8: co_await treasure(0x13b, flag(8), 0x1504, 0); break;
        default: break;
        }
        break;
    case 39:
        switch (sid) {
        case 1: case 2: case 3:
            if (pbyte(0x9e3) == 0) {
                const int b = co_await dlg(0x150e);
                if (b == 1) {
                    text(7);
                    block();
                    co_return;
                }
                if (b == 3) {
                    set_pbyte(0x9e3, 1);
                    ambush(8, 0, 0, flag(sid), sid + 0x32);
                    set_pbyte(flag(sid), 0);
                } else if (pword(0x5c) == 0) { // special item 40
                    text(9);
                } else {
                    set_pbyte(0x9e3, 1);
                    ambush(10, 0, 0, flag(sid), sid + 0x32);
                    set_pbyte(flag(sid), 0);
                }
            } else {
                set_pbyte(0x9e3, 0);
                ambush(0x15, 0, 0, 0x9da, sid + 0x32);
            }
            break;
        case 4:
            if (!event_day_passed(0x96, 2)) {
                if (co_await ask(0x150f)) exe_shop(4, 0, 9, 0, "Farmer's Market");
            } else {
                text(0xc);
            }
            block();
            break;
        case 5:
            if (!event_day_passed(0xb4, 2)) {
                if (co_await ask(0x1510)) exe_shop(2, 0xf0, 0xf1, 5, "Herb Farm");
            } else {
                text(0xc);
            }
            block();
            break;
        default: break;
        }
        break;
    case 40:
        switch (sid) {
        case 1:
            if (!co_await ask(0x1518)) {
                text(0x25);
                set_pbyte(0x9e5, specials::kDisabledFlag);
                block();
                co_return;
            }
            ambush(0, 0, 0, flag(1), 0x33);
            break;
        case 2:
            if (pbyte(0x9ed) != 0) {
                text(0x29);
                move_in_outdoor_view(0x28, 0x1b);
                co_return;
            }
            ambush(0x26, 0x27, 1, 0x9ed, 0x34);
            break;
        case 3:
            if (co_await ask(0x1519)) {
                set_pbyte(0x9e7, specials::kDisabledFlag);
                text(0x32);
                move_in_outdoor_view(0x27, 0x1d);
            }
            break;
        default: break;
        }
        break;
    case 41:
        switch (sid) {
        case 1: co_await treasure(0x17c, flag(1), 0x1522, 0x834); break;
        case 2:
            if (co_await ask(0x1523)) ambush(0x2a, 0, 0, flag(2), 0x33);
            break;
        case 3:
            if (pbyte(0xc56) == 0) co_await treasure(0x185, 0xc56, 0x1524, 0);
            else text(0x2c);
            break;
        default: break;
        }
        break;
    case 42:
        if (sid == 1) {
            if (pbyte(0xa01) == 0) {
                if (co_await ask(0x152c)) ambush(0, 0, 0, 0xa01, 0x33);
            } else {
                co_await treasure(0xd1, 0xa00, 0x152d, 0xabe);
                text(0x34);
                party_learn_spell(0x3b);
            }
        } else if (sid == 2) {
            ambush(0x35, 0x36, 1, flag(2), 0x34);
        }
        break;
    default:
        break;
    }
}

// FUN_10a8_0100: sectors 45..79.
ExeTask Engine::outdoor_special_45_79(int sector, int sid) {
    const int L = specials::outdoor_text_list(sector);
    auto text = [this, L](int i, int j = 0) { text2(L, i, j > 0 ? L : 0, j); };
    auto flag = [sector](int col) { return osdf_off(sector, col); };
    auto ambush = [this, sector, L](int i1, int i2, int group, int flag_off, int code) {
        outdoor_ambush(sector, L, i1, L, i2, group, flag_off, code);
    };
    auto block = [this] { block_outdoor_move(); };
    auto once = [this, text](int flag_off, int i, int j = 0) {
        if (pbyte(flag_off) != 0) return;
        set_pbyte(flag_off, specials::kDisabledFlag);
        text(i, j);
    };
    auto give_n = [this](int item, int n) { // stops at the first PC who can't take one
        for (int i = 0; i < n; ++i) {
            if (!give_master_item(item)) break;
        }
    };
    switch (sector) {
    case 45:
        switch (sid) {
        case 1: case 2: case 3: case 4: ambush(0x18, 0, sid % 2, flag(sid), sid + 0x32); break;
        case 6:
            if (co_await ask(0x154a)) ambush(0, 0, 2, flag(6), 0x38);
            block();
            break;
        case 7:
            if (co_await ask(0x154b)) ambush(0, 0, 3, flag(7), 0x39);
            block();
            break;
        case 8:
            if (pbyte(0xc87) == 0) text(static_cast<int8_t>(pbyte(0x849f)) < 1 ? 0x16 : 0x17);
            break;
        default: break;
        }
        break;
    case 46:
        if (sid == 1) {
            if (pbyte(0xc52) != 0) text(0xd);
            else if (count_pcs_with_trait(6) == 0) text(0xc);
            else co_await treasure(0x182, 0xc52, 0x1554, 0);
        } else if (sid == 2) {
            if (co_await ask(0x1555)) ambush(0xe, 0, 0, flag(2), 0x33);
        } else if (sid == 3) {
            set_pbyte(0xa23, 0);
            text(co_await ask(0x1556) ? 0xf : 0x10);
        }
        break;
    case 47:
        switch (sid) {
        case 1:
            if (pbyte(0xc51) == 0) co_await treasure(0x183, 0xc51, 0x155e, 0);
            else text(4);
            break;
        case 2:
            if (co_await ask(0x155f)) {
                ambush(5, 0, 0, flag(2), 0x33);
            } else {
                text(6);
                set_pbyte(0xa2c, specials::kDisabledFlag);
            }
            break;
        case 3: ambush(9, 0, 1, flag(3), 0x34); break;
        case 5: co_await treasure(0x186, flag(5), 0x1562, 0); break;
        case 11:
            block();
            if (!co_await ask(0x1560)) break;
            if (pword(0x5a) < 1) { // special item 39
                if (co_await ask(0x1561)) exe_shop(2, 0xd9, 0xdc, 2, "Vanvor's Scrolls");
                else text(7);
            } else {
                co_await dlg(0x1563);
            }
            break;
        default: break;
        }
        break;
    case 48:
        switch (sid) {
        case 1: once(flag(1), 0x1c); break;
        case 2: // sell 100 food for 400 gold, four times
            block();
            if (!co_await ask(0x1568)) break;
            if (pbyte(0xa36) >= 4) {
                text(0x1f);
            } else if (co_await ask(0x1569)) {
                if (party_food_ < 100) {
                    text(0x1e);
                } else {
                    set_pbyte(0xa36, static_cast<uint8_t>(pbyte(0xa36) + 1));
                    text(0x1d);
                    party_food_ -= 100;
                    party_gold_ += 400;
                }
            }
            break;
        case 3:
            if (pbyte(0xc55) == 0) co_await treasure(0x184, 0xc55, 0x156c, 0);
            else text(0x21);
            break;
        case 4:
            block();
            if (!co_await ask(0x156a)) break;
            if (pbyte(0xac) != 3) text(0x22);
            else if (co_await ask(0x156b)) exe_shop(2, 200, 0xd4, 0, "Anama shop");
            else text(0x23);
            break;
        default: break;
        }
        break;
    case 49:
        switch (sid) {
        case 1:
            if (co_await ask(0x1572)) ambush(0, 0, 0, flag(1), 0x33);
            block();
            break;
        case 2:
            if (co_await ask(0x1573)) ambush(0x30, 0, 1, flag(2), 0x34);
            block();
            break;
        case 3:
            if (!co_await ask(0x1574)) { block(); co_return; }
            ambush(0, 0, 2, flag(3), 0x35);
            break;
        case 11: set_pbyte(0xa23, specials::kDisabledFlag); break;
        default: break;
        }
        break;
    case 50:
        switch (sid) {
        case 1: case 2: case 3: case 4:
            if (!co_await ask(0x157c)) { block(); co_return; }
            ambush(0x20, 0, sid == 3 ? 1 : 0, flag(sid), sid + 0x32);
            break;
        case 5:
            if (count_pcs_with_trait(6) == 0) break;
            co_await treasure(0x186, flag(5), 0x157d, 0);
            if (pbyte(flag(5)) != 0) text(0x23);
            break;
        case 6: co_await treasure(0x18b, flag(6), 0x157e, 0); break;
        case 14: set_outdoor_view_tile(0x24, 0x15, 0x5b); break;
        case 15: set_outdoor_view_tile(0x27, 0x13, 0x5b); break;
        case 16: set_outdoor_view_tile(0x29, 0x13, 0x5b); break;
        default: break;
        }
        break;
    case 51:
        if (sid == 1) {
            ambush(0x24, 0x25, 0, flag(1), 0x33);
        } else if (sid == 2) { // four waves, one flag
            ambush(0x26, 0, 1, flag(2), 0x34);
            for (int code : {0x35, 0x36, 0x37}) {
                set_pbyte(flag(2), 0);
                ambush(0, 0, 1, flag(2), code);
            }
        }
        break;
    case 54:
        switch (sid) {
        case 1: case 2: case 3: ambush(7, 8, 0, flag(sid), sid + 0x32); break;
        case 4: // the treasure is cursed: every visit after taking it brings disease
            co_await treasure(0x4b, flag(4), 0x15a5, 0);
            if (pbyte(flag(4)) != 0) {
                text(9);
                for (int i = 0; i < 6; ++i) disease_pc(i, 4); // FUN_10b0_183a
            }
            break;
        case 11: case 12:
            if (!co_await ask(0x15a4)) break;
            if (event_day_passed(sid * 2 + 'A', 1)) {
                text(4);
            } else if (pword(0x5a) < 1) { // special item 39
                text(5);
            } else {
                party_food_ += 3;
                text(6);
            }
            break;
        default: break;
        }
        break;
    case 55:
        switch (sid) {
        case 1:
            if (pbyte(0xa83) == 1 && co_await ask(0x15ae)) ambush(0, 0, 0, flag(1), 0x33);
            break;
        case 2: ambush(0xd, 0, 1, flag(2), 0x34); break;
        case 3:
            co_await treasure(300, flag(3), 0x15af, 0);
            if (pbyte(flag(3)) != 0) {
                set_pbyte(flag(3), 0);
                ambush(7, 0, 2, flag(3), 0x35);
            }
            break;
        case 4: co_await treasure(0xf3, flag(4), 0x15b0, 0); break;
        default: break;
        }
        break;
    case 56:
        if (sid == 1) {
            if (co_await shrine()) set_pbyte(0xa85, specials::kDisabledFlag);
            block();
        }
        break;
    case 57:
        switch (sid) {
        case 1: co_await treasure(0x155, flag(1), 0x15c3, 0); break;
        case 2: // 20 food for 10 gold
            if (!co_await ask(0x15c4)) break;
            if (party_gold_ < 10) {
                log("You don't have the gold.");
            } else {
                party_gold_ -= 10;
                party_food_ += 20;
            }
            break;
        case 14: case 15: case 16: case 17:
            if (pbyte(0xa97) % 6 != sid - 14) break; // the wandering merchant moves on after each visit
            if (co_await ask(0x15c2)) {
                exe_shop(7, 0, 0, 3, "Wandering Merchant");
                set_pbyte(0xa97, static_cast<uint8_t>(pbyte(0xa97) + 1));
                block();
            }
            break;
        default: break;
        }
        break;
    case 58:
        switch (sid) {
        case 1: ambush(0x1a, 0, 0, flag(1), 0x33); break;
        case 2:
            block();
            if (!co_await ask(0x15cc)) break;
            if (pword(0x5e) == 0) ambush(0x1b, 0, 1, flag(2), 0x34); // special item 41
            else text(0x1c);
            set_pbyte(0xa9a, specials::kDisabledFlag);
            break;
        case 3: co_await treasure(0x160, flag(3), 0x15cd, 0); break;
        case 11: set_pbyte(0xa9a, specials::kDisabledFlag); break;
        case 14: case 15:
            if (pbyte(0xa97) % 6 != sid - 10) break;
            if (co_await ask(0x15c2)) {
                exe_shop(7, 0, 0, 3, "Wandering Merchant");
                set_pbyte(0xa97, static_cast<uint8_t>(pbyte(0xa97) + 1));
                block();
            }
            break;
        default: break;
        }
        break;
    case 59:
        if (sid == 1) co_await treasure(0xb5, flag(1), 0x15d6, 0);
        else if (sid == 2 && co_await ask(0x15d7)) ambush(0, 0, 0, flag(2), 0x33);
        break;
    case 60:
        switch (sid) {
        case 1: case 2: case 3: case 4: case 8:
            if (count_pcs_with_trait(6) != 0) co_await treasure(0x196, flag(sid), 0x15e0, 0);
            break;
        case 5: case 6: case 7: ambush(0x2b, 0, 0, flag(sid), sid + 0x2e); break;
        case 9:
            if (co_await ask(0x15e3)) {
                give_n(0xb5, 10);
                ambush(0x2d, 0, 1, flag(9), 0x36);
            }
            break;
        case 11:
            if (co_await ask(0x15e2)) { move_in_outdoor_view(0x20, 0x21); co_return; }
            block();
            break;
        case 12:
            if (co_await ask(0x15e1)) {
                text(0x2c);
                move_in_outdoor_view(0x27, 0x1f);
                co_return;
            }
            block();
            break;
        default: break;
        }
        break;
    case 61:
        switch (sid) {
        case 1: ambush(0x1c, 0, 1, flag(1), 0x33); break;
        case 2: ambush(0x1d, 0, 2, flag(2), 0x34); break;
        case 3: ambush(0x1c, 0, 0, flag(3), 0x35); break;
        case 4: ambush(0x1c, 0, 0, flag(4), 0x36); break;
        default: break;
        }
        break;
    case 63:
        if (sid == 1) ambush(0x18, 0, 0, flag(1), 0x33);
        break;
    case 64:
        if (sid == 1) {
            co_await treasure(0x163, flag(1), 0x1608, 0);
            if (pbyte(flag(1)) != 0) text(1);
        }
        break;
    case 65:
        switch (sid) {
        case 1:
            if (co_await ask(0x1612)) {
                for (int i = 0; i < 40; ++i) {
                    if (!give_master_item(i % 5 == 0 ? 0xe9 : 0xe8)) break;
                }
            }
            break;
        case 2:
            if (co_await ask(0x1613)) ambush(0, 0, 0, flag(2), 0x33);
            set_pbyte(0xae0, specials::kDisabledFlag);
            break;
        case 3: case 4: { // a two-post race: 0xae6 is "running", 0xae7 the lap count
            block();
            if (!co_await ask(0x1614)) break;
            const int lap = pbyte(0xae7);
            if (pbyte(0xae6) == 0) {
                if (lap % 2 == sid % 2 && lap < 50) {
                    if (co_await ask(0x1616 - sid % 2)) {
                        set_pbyte(0xae6, static_cast<uint8_t>(pbyte(0xae6) + 1));
                        set_pbyte(0xae7, static_cast<uint8_t>(lap + 1));
                        text(0x17);
                    }
                } else {
                    text(0x12);
                }
            } else if (lap % 2 == sid % 2) {
                party_gold_ += 100;
                set_pbyte(0xae6, 0);
                if (lap < 8) {
                    text(0x14 - sid % 2);
                } else {
                    text(0x15, 0x16);
                    set_pbyte(0xae7, 100);
                }
            } else {
                text(0x12);
            }
            break;
        }
        default: break;
        }
        break;
    case 66:
        switch (sid) {
        case 1: co_await treasure(0x6f, flag(1), 0x161c, 0x44c); break;
        case 2: {
            block();
            const int b = co_await dlg(0x161d);
            if (b == 1) text(8);
            else if (b == 2) text(7);
            else if (b == 3) ambush(6, 0, 0, flag(2), 0x33);
            break;
        }
        case 3: { // a 25 gold toll, or a fight
            const int b = co_await dlg(0x161e);
            if (b == 2) {
                if (pay_gold(25)) {
                    text(10);
                    co_return;
                }
                log("You don't have the gold.");
            } else if (b == 3) {
                ambush(6, 0, 1, flag(3), 0x34);
                set_pbyte(flag(3), 0);
                ambush(0, 0, 1, flag(3), 0x35);
            }
            block();
            break;
        }
        case 4: ambush(0xb, 0, 2, flag(4), 0x36); break;
        default: break;
        }
        break;
    case 67:
        if (sid == 1) {
            if (co_await ask(0x1626)) {
                text(0x24);
                give_n(0x193, 40);
                set_pbyte(0xaf3, specials::kDisabledFlag);
            }
        } else if (sid == 2) {
            ambush(0x22, 0, 0, flag(2), 0x33);
            ambush(0, 0, 1, flag(9), 0x34);
        } else if (sid == 3) {
            co_await treasure(0xf1, flag(3), 0x1627, 0);
        }
        break;
    case 68:
        switch (sid) {
        case 1: { // dig for gold, 100 a time, until something wakes up (1d20 <= times dug)
            if (!co_await ask(0x1630)) break;
            int state = 0;
            while (state == 0) {
                if (!co_await ask(0x1631)) {
                    text(0x2a);
                    state = 1;
                    break;
                }
                party_gold_ += 100;
                log("You got some gold!");
                set_pbyte(0xafd, static_cast<uint8_t>(pbyte(0xafd) + 1));
                if (1 + static_cast<int>(rng_() % 20) <= pbyte(0xafd)) {
                    state = 2;
                    text(0x25);
                    set_pbyte(0xafd, 20);
                }
            }
            if (state == 2) ambush(0, 0, 0, flag(9), 0x33);
            break;
        }
        case 2:
            if (co_await ask(0x1632)) ambush(0x26, 0, 1, flag(2), 0x34);
            break;
        case 3:
            if (co_await ask(0x1633)) ambush(0, 0, 2, flag(3), 0x35);
            set_pbyte(0xaff, specials::kDisabledFlag);
            break;
        default: break;
        }
        break;
    case 69:
        if (sid == 1) {
            if (co_await shrine()) set_pbyte(0xb07, specials::kDisabledFlag);
            block();
        } else if (sid == 2) {
            if (co_await ask(0x163a)) exe_shop(2, 0xf6, 0xf6, 2, "Mandrake!");
            block();
        } else if (sid == 3) {
            co_await treasure(0x142, flag(3), 0x163b, 0);
        }
        break;
    case 70:
        switch (sid) {
        case 1: co_await treasure(0x97, flag(1), 0x1644, 0); break;
        case 2: // up to ten fights here, the later ones harder
            if (pbyte(0xb12) < 10) {
                set_pbyte(flag(8), 0);
                ambush(0xc, 0, pbyte(0xb12) < 6 ? 1 : 2, flag(8), 0x33);
                set_pbyte(0xb12, static_cast<uint8_t>(pbyte(0xb12) + 1));
                block();
                co_return;
            }
            text(0xd);
            break;
        case 3:
            co_await treasure(0x5e, flag(3), 0x1645, 0);
            ambush(0xe, 0, 0, flag(9), 0x34);
            break;
        case 11:
            if (co_await dlg(0x1646) == 2) {
                text(0xf);
                party_heal(50);
            }
            break;
        default: break;
        }
        break;
    case 71:
        switch (sid) {
        case 1:
            co_await treasure(0x75, flag(1), 0x164e, 0xb54);
            if (pbyte(flag(1)) != 0) ambush(0x13, 0, 0, flag(9), 0x33);
            break;
        case 2:
            if (pbyte(flag(8)) != 0) text(0x14);
            co_await treasure(0x183, flag(8), 0x164f, 0);
            break;
        case 3: ambush(0x15, 0, 1, flag(3), 0x33); break;
        case 4: ambush(0x16, 0, 2, flag(4), 0x34); break;
        case 5: ambush(0x17, 0, 3, flag(5), 0x35); break;
        case 6:
            if (pbyte(0xc96) == 0 && pbyte(0xc93) == 0 && pbyte(0xc8a) == 0) {
                text(0x19);
                block();
            } else {
                text(0x1a);
            }
            break;
        default: break;
        }
        break;
    case 72:
        switch (sid) {
        case 1: co_await treasure(0x18b, flag(1), 0x1658, 0); break;
        case 2: ambush(0x27, 0, 0, flag(2), 0x33); break;
        case 3: { // hand over an item of class 0x66, or the party is dumbfounded
            block();
            if (pbyte(0xb27) != 0) { text(0x31); co_return; }
            if (co_await dlg(0x1659) == 1) co_return;
            if (co_await dlg(0x165a) == 1) { text(0x32); co_return; }
            if (!take_item_of_class(0x66)) {
                text(0x2a, 0x2b);
                for (int i = 0; i < 6; ++i) dumbfound_pc(i, 2); // FUN_10b0_16e6
                co_return;
            }
            set_pbyte(0xb27, 1);
            text(0x2f, 0x30);
            break;
        }
        case 4:
            co_await treasure(0, flag(4), 0x165b, 0xabe);
            if (pbyte(flag(4)) != 0) ambush(0x2c, 0x2d, 1, flag(7), 0x34);
            break;
        default: break;
        }
        break;
    case 73:
        switch (sid) {
        case 1:
            if (pbyte(flag(8)) != 0) text(0x1c);
            co_await treasure(0x180, flag(8), 0x1662, 0);
            break;
        case 2: once(flag(2), 0x1d); break;
        case 3:
            add_job(3);
            co_await dlg(0x1663);
            set_pbyte(0xc95, 1);
            set_pbyte(flag(3), specials::kDisabledFlag);
            break;
        case 4: ambush(0x1e, 0, 0, flag(4), 0x33); break;
        case 5: ambush(0x21, 0, 1, flag(5), 0x34); break;
        case 6: once(flag(6), 0x22); break;
        default: break;
        }
        break;
    case 74:
        if (sid == 1) {
            if (co_await shrine()) set_pbyte(0xb39, specials::kDisabledFlag);
            block();
        } else if (sid == 2) {
            if (pbyte(0xb3f) == 0) break;
            co_await treasure(0, flag(2), 0x166e, 0x151);
            if (pbyte(flag(2)) != 0) ambush(0x3e, 0, 0, flag(8), 0x33);
        }
        break;
    case 75:
        switch (sid) {
        case 1: // PCs with trait 6 spot the danger; otherwise 20 damage to everyone
            if (pbyte(0xb43) != 0) {
                text(0x43);
                break;
            }
            block();
            if (count_pcs_with_trait(6) == 0) {
                text(0x41);
                damage_party(20, 0, "A trap!"); // 10a8:212c
            } else {
                text(0x42);
            }
            break;
        case 2:
            if (co_await ask(0x1676)) {
                text(0x44, 0x45);
                party_gold_ += 2000;
                set_pbyte(0xb44, specials::kDisabledFlag);
            }
            break;
        case 3: ambush(0x46, 0, 0, flag(3), 0x33); break;
        case 4:
            block();
            if (!co_await ask(0x1677)) break;
            if (co_await ask(0x1678)) exe_shop(0xc, 2, 2, 3, "Bulon's Alchemy");
            else text(0x47);
            break;
        case 5: ambush(0x48, 0, 1, flag(5), 0x34); break;
        case 11: set_pbyte(0xb43, 1); break;
        default: break;
        }
        break;
    case 76:
        switch (sid) {
        case 1:
            if (pbyte(0xc53) == 0) co_await treasure(0x182, 0xc53, 0x1680, 0);
            else text(0x54);
            break;
        case 2: ambush(0x4c, 0, 0, flag(2), 0x33); break;
        case 3: { // 0xb55: 1 = let through, 2 = turned away unless a PC is Nephilim
            const int state = pbyte(0xb55);
            if (state != 0) {
                if (!co_await ask(0x1684)) { block(); co_return; }
                if (state == 1) {
                    text(0x53);
                    co_return;
                }
                if (state == 2) {
                    bool nephil = false;
                    for (const auto& pc : party_pcs_) nephil = nephil || (pc.main_status == 1 && pc.race == 1);
                    text(nephil ? 0x52 : 0x51);
                    if (!nephil) block();
                    co_return;
                }
            }
            if (co_await ask(0x1683)) {
                text(0x4f);
                ambush(0, 0, 1, flag(3), 0x34);
            } else {
                text(0x50);
                set_pbyte(0xb55, 2);
            }
            block();
            break;
        }
        case 11:
            if (co_await ask(0x1681)) exe_shop(2, 0xf0, 0xf2, 1, "Rare Herbs");
            block();
            break;
        case 12:
            if (co_await ask(0x1682)) exe_shop(0, 0x3f, 0x46, 3, "Steel Weaponry");
            block();
            break;
        default: break;
        }
        break;
    case 77:
        switch (sid) {
        case 1:
            co_await treasure(0x197, flag(1), 0x168a, 0);
            if (pbyte(flag(1)) != 0) text(0x65);
            break;
        case 2: ambush(0x66, 0, 1, flag(2), 0x33); break;
        case 3: ambush(0x67, 0, 0, flag(3), 0x34); break;
        case 4: ambush(0x68, 0, 0, flag(4), 0x35); break;
        default: break;
        }
        break;
    case 78: // every scripted square here is refused
        if (sid == 11) {
            if (co_await ask(0x16e4)) {
                if (pay_gold(10)) {
                    log("You take a boat ride.");
                    move_in_outdoor_view(0x1b, 0x28);
                    co_return;
                }
                log("You don't have the gold.");
            }
        } else if (sid == 12) {
            if (co_await ask(0x16e5)) {
                log("You take a boat ride.");
                move_in_outdoor_view(0x1a, 0x23);
                co_return;
            }
        } else if (sid == 14) {
            co_await dlg(0x1694);
        }
        block();
        break;
    case 79:
        switch (sid) {
        case 1:
            if (pbyte(0xb73) == 0) {
                if (co_await dlg(0x169e) == 1) {
                    text(3);
                    block();
                    co_return;
                }
                ambush(4, 0, 0, flag(9), 0x33);
                co_return;
            }
            co_await treasure(0x151, flag(1), 0x169f, 0x960);
            break;
        case 2: ambush(5, 0, 1, flag(2), 0x34); break;
        case 3:
            co_await treasure(0x6c, flag(3), 0x16a0, 0x898);
            if (pbyte(flag(3)) != 0) ambush(10, 0, 2, flag(8), 0x35);
            break;
        case 11:
            text(9);
            if (count_pcs_with_trait(5) != 0) text(7);
            break;
        default: break;
        }
        break;
    default:
        break;
    }
}

// FUN_10a8_2acc: sectors 80..89.
ExeTask Engine::outdoor_special_80_89(int sector, int sid) {
    const int L = specials::outdoor_text_list(sector);
    auto text = [this, L](int i, int j = 0) { text2(L, i, j > 0 ? L : 0, j); };
    auto flag = [sector](int col) { return osdf_off(sector, col); };
    auto ambush = [this, sector, L](int i1, int i2, int group, int flag_off, int code) {
        outdoor_ambush(sector, L, i1, L, i2, group, flag_off, code);
    };
    auto block = [this] { block_outdoor_move(); };
    auto once = [this, text](int flag_off, int i, int j = 0) {
        if (pbyte(flag_off) != 0) return;
        set_pbyte(flag_off, specials::kDisabledFlag);
        text(i, j);
    };
    // The ferries. Dialog 0x16e4 asks 10 gold, 0x16e5 is free; either way the
    // party doesn't stay on the dock square.
    auto ferry = [this](bool paid, int x, int y) {
        if (paid && !pay_gold(10)) {
            log("You don't have the gold.");
            return false;
        }
        log("You take a boat ride.");
        move_in_outdoor_view(x, y);
        return true;
    };

    switch (sector) {
    case 80:
        switch (sid) {
        case 1:
            if (pbyte(0xc93) == 0) {
                if (co_await dlg(0x16aa) == 2) ambush(0, 0, 0, flag(1), 0x33);
                else text(0x1c);
            }
            set_pbyte(flag(1), specials::kDisabledFlag);
            break;
        case 2: co_await treasure(0x65, flag(2), 0x16ab, 0); break;
        case 11:
            if (co_await dlg(0x16a8) == 2) {
                if (co_await dlg(0x16a9) == 2) exe_shop(2, 0xc5, 0xca, 3, "Silverlocke's Potions");
                else text(0x1b);
            }
            break;
        case 12: case 15: { // a gate (terrain 74) beside the special opens (71)
            const int x = out_x_ - outdoor_view_corner().first * OutdoorSector::kSize + (sid == 12 ? -1 : 1);
            const int y = out_y_ - outdoor_view_corner().second * OutdoorSector::kSize;
            if (outdoor_view_tile(x, y) == 0x4a) {
                text(0x1e);
                set_outdoor_view_tile(x, y, 0x47);
            }
            break;
        }
        case 14: co_await dlg(0x16ac); break;
        default: break;
        }
        break;
    case 81:
        switch (sid) {
        case 1:
            if (co_await dlg(0x16b2) == 2) {
                set_pbyte(flag(1), specials::kDisabledFlag);
                text(0x27);
                for (int i = 0; i < 6; ++i) disease_pc(i, 8); // FUN_10b0_183a
            }
            break;
        case 2:
            if (co_await dlg(0x16b3) == 2) {
                text(0x2a);
                block();
            }
            break;
        case 3:
            if (co_await dlg(0x16b3) == 2 && co_await dlg(0x16b4) == 2) {
                exe_shop(0, 0x32, 0x3e, 0, "Remote iron mine.");
                block();
            }
            break;
        case 4:
            if (co_await dlg(0x16b5) == 2) {
                ambush(0x2c, 0, 0, flag(4), 0x33);
                set_pbyte(0xb83, 1);
            } else {
                text(0x2b);
            }
            set_pbyte(flag(4), specials::kDisabledFlag);
            break;
        default: break;
        }
        break;
    case 82:
        switch (sid) {
        case 1: case 2: ambush(0x20, 0, 0, flag(sid), sid + 0x32); break;
        case 3: ambush(0x25, 0x26, 1, flag(3), 0x35); break;
        case 4: ambush(0x25, 0x26, 2, flag(4), 0x36); break;
        default: break;
        }
        break;
    case 83: { // a farm; gone once its day passes (FUN_10d0_54b8(day, 0))
        auto gone = [this, text, block](int day) {
            if (!event_day_passed(day, 0)) return false;
            text(0x35);
            block();
            return true;
        };
        switch (sid) {
        case 1:
            if (co_await dlg(0x16c6) == 2) ambush(0x31, 0, 0, flag(1), 0x33);
            break;
        case 2: co_await treasure(0x102, flag(2), 0x16c9, 0); break;
        case 11:
            if (gone(0x23)) co_return;
            if (co_await dlg(0x16c7) == 2) text(0x32, 0x33);
            break;
        case 12:
            if (gone(0x19)) co_return;
            if (co_await dlg(0x16c7) == 2 && co_await dlg(0x16c8) == 2) {
                exe_shop(4, 9, 9, 0, "Friendly Farmhouse");
                block();
            }
            break;
        case 14:
            if (gone(0xf)) co_return;
            if (co_await dlg(0x16c7) == 2) text(0x34);
            break;
        default: break;
        }
        break;
    }
    case 84:
        switch (sid) {
        case 1: // a 50 gold toll, or a fight
            block();
            if (co_await ask(0x16d0) && party_gold_ >= 50) {
                party_gold_ -= 50;
                text(0x36);
                co_return;
            }
            ambush(0x37, 0, 0, flag(1), 0x33);
            break;
        case 2:
            block();
            if (!co_await ask(0x16d1)) break;
            if (pbyte(0xc85) == 0) { text(0x3a); co_return; }
            if (co_await ask(0x16d2)) exe_shop(2, 0xb8, 0xb8, 1, "Hill dwellers");
            else text(0x3b);
            break;
        case 3:
            if (co_await ask(0x16d4)) ambush(0x3d, 0, 2, flag(3), 0x34);
            else block();
            break;
        case 4:
            if (co_await ask(0x16d3)) ambush(0x3d, 0, 1, flag(4), 0x35);
            else block();
            break;
        case 5: once(flag(5), 0x3e); break;
        case 11:
            if (pbyte(0x849b) == 0) text(0x3c, 0x41);
            break;
        default: break;
        }
        break;
    case 85:
        switch (sid) {
        case 1:
            if (co_await ask(0x16db)) ambush(0xb, 0, 0, flag(1), 0x33);
            else if (co_await ask(0x16dc)) ambush(0x44, 0x46, 1, flag(1), 0x33);
            break;
        case 11:
            if (co_await ask(0x16da)) {
                if (pay_gold(10)) {
                    text(0x47);
                    move_in_outdoor_view(0x26, 0x12);
                    co_return;
                }
                log("You don't have the gold.");
            }
            block();
            break;
        case 12:
            if (co_await ask(0x16da)) {
                text(0x47);
                move_in_outdoor_view(0x22, 0x15);
                co_return;
            }
            block();
            break;
        default: break;
        }
        break;
    case 86: // jump table at 10a8:3ac3 (Ghidra didn't recover it)
        switch (sid) {
        case 1:
            if (pbyte(0xbb9) == 0) {
                if (co_await ask(0x16e6)) ambush(0, 0, 0, flag(9), 0x33);
                block();
                co_return;
            }
            if (pbyte(0xc54) > 0) text(0x42);
            else co_await treasure(0x186, 0xc54, 0x16e7, 0);
            break;
        case 2: once(flag(2), 0x43); break;
        case 14: case 15: // free ferries
            if (co_await ask(0x16e5) && ferry(false, sid == 14 ? 0x1b : 0x0e, sid == 14 ? 0x0b : 0x1b)) co_return;
            block();
            break;
        case 20: case 21:
            if (co_await ask(0x16e4) && ferry(true, sid == 20 ? 0x1d : 0x12, sid == 20 ? 0x18 : 0x10)) co_return;
            block();
            break;
        default: break;
        }
        break;
    case 87:
        switch (sid) {
        case 1: ambush(0x4e, 0, 0, flag(1), 0x33); break;
        case 2: ambush(0x4e, 0, 0, flag(2), 0x34); break;
        case 3:
            if (static_cast<int8_t>(pbyte(0x832e)) > 0) ambush(0x4b, 0x4c, 1, flag(3), 0x35);
            break;
        case 14: case 15:
            if (co_await ask(0x16e5) && ferry(false, sid == 14 ? 0x19 : 0x11, sid == 14 ? 0x13 : 8)) co_return;
            block();
            break;
        case 20: case 21:
            if (co_await ask(0x16e4) && ferry(true, sid == 20 ? 0x17 : 0xd, sid == 20 ? 0xb : 0x15)) co_return;
            block();
            break;
        default: break;
        }
        break;
    case 88:
        switch (sid) {
        case 1:
            if (co_await dlg(0x16f8) == 2) ambush(0x10, 0, 2, flag(1), 0x33);
            break;
        case 2: co_await treasure(0x93, flag(2), 0x16f9, 0); break;
        case 3:
            if (pbyte(0xc50) == 0) co_await treasure(0x181, 0xc50, 0x16fa, 0);
            else text(0x12);
            break;
        case 4:
            ambush(0x15, 0x16, 0, flag(4), 0x34);
            ambush(0, 0, 1, flag(6), 0x35);
            break;
        default: break;
        }
        break;
    case 89:
        switch (sid) {
        case 1: co_await treasure(0x38, flag(1), 0x1702, 0); break;
        case 2: co_await treasure(0, flag(2), 0x1703, 0x960); break;
        case 3: // asked on every visit
            if (const int b = co_await dlg(0x1704); b == 1) {
                text(4);
            } else {
                party_award_xp(10);
                text(2, 3);
            }
            set_pbyte(flag(3), specials::kDisabledFlag);
            break;
        case 4: once(flag(4), 5, 6); break;
        case 5: ambush(7, 8, 0, flag(5), 0x33); break;
        default: break;
        }
        break;
    default:
        break;
    }
}

} // namespace e3
