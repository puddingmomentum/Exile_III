#include "ne_resources.hpp"

#include <cstring>
#include <fstream>

namespace e3 {

namespace {

uint16_t read_u16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

int16_t read_i16(const uint8_t* p) {
    return static_cast<int16_t>(read_u16(p));
}

uint32_t read_u32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24));
}

} // namespace

bool NeResources::load(const std::filesystem::path& exe_path, std::string& error) {
    exe_path_ = exe_path;
    segments_.clear();
    by_type_.clear();
    strings_.clear();
    wave_index_.clear();

    std::ifstream f(exe_path, std::ios::binary | std::ios::ate);
    if (!f) {
        error = "Failed to open executable: " + exe_path.string();
        return false;
    }
    const auto file_size = static_cast<size_t>(f.tellg());
    if (file_size < 0x40) {
        error = "Executable too small to contain MZ/NE header";
        return false;
    }

    std::vector<uint8_t> data(file_size);
    f.seekg(0);
    f.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(file_size));

    if (data[0] != 'M' || data[1] != 'Z') {
        error = "Missing MZ signature";
        return false;
    }

    const uint32_t ne_off = read_u32(data.data() + 0x3c);
    if (ne_off + 0x40 > file_size || data[ne_off] != 'N' || data[ne_off + 1] != 'E') {
        error = "Missing NE signature";
        return false;
    }

    // Parse NE segment table
    const uint16_t seg_count = read_u16(data.data() + ne_off + 0x1c);
    const uint32_t seg_tbl_off = ne_off + read_u16(data.data() + ne_off + 0x22);
    const uint16_t seg_align_shift = read_u16(data.data() + ne_off + 0x32);
    segments_.resize(seg_count);
    for (uint16_t i = 0; i < seg_count; ++i) {
        const size_t sp = seg_tbl_off + static_cast<size_t>(i) * 8;
        if (sp + 8 > file_size) break;
        const uint16_t sector = read_u16(data.data() + sp);
        const uint16_t raw_len = read_u16(data.data() + sp + 2);
        segments_[i].file_offset = static_cast<uint32_t>(sector) << seg_align_shift;
        segments_[i].size = (sector != 0 && raw_len == 0) ? 0x10000u : static_cast<uint32_t>(raw_len);
    }

    const uint32_t rt_off = ne_off + read_u16(data.data() + ne_off + 0x24);
    if (rt_off + 4 > file_size) {
        error = "Invalid NE resource table offset";
        return false;
    }

    const uint16_t align_shift = read_u16(data.data() + rt_off);
    size_t pos = rt_off + 2;

    while (pos + 8 <= file_size) {
        const uint16_t raw_type = read_u16(data.data() + pos);
        if (raw_type == 0) {
            break;
        }
        const uint16_t count = read_u16(data.data() + pos + 2);
        pos += 8;

        const bool int_type = (raw_type & 0x8000) != 0;
        const uint16_t type_id = static_cast<uint16_t>(raw_type & 0x7fff);

        if (pos + static_cast<size_t>(count) * 12 > file_size) {
            error = "Truncated NE resource table";
            return false;
        }

        for (uint16_t i = 0; i < count; ++i) {
            const uint8_t* rp = data.data() + pos;
            pos += 12;

            const uint16_t raw_off = read_u16(rp);
            const uint16_t raw_len = read_u16(rp + 2);
            const uint16_t raw_id = read_u16(rp + 6);

            if (!int_type || (raw_id & 0x8000) == 0) {
                continue;
            }

            NeResourceEntry entry;
            entry.type_id = type_id;
            entry.res_id = static_cast<uint16_t>(raw_id & 0x7fff);
            entry.file_offset = static_cast<uint32_t>(raw_off) << align_shift;
            entry.size = static_cast<uint32_t>(raw_len) << align_shift;

            if (entry.file_offset + entry.size > file_size) {
                continue;
            }

            auto& vec = by_type_[type_id];
            if (type_id == kRtWave) {
                wave_index_[entry.res_id] = vec.size();
            }
            vec.push_back(entry);

            if (type_id == kRtString && entry.res_id >= 1) {
                const uint32_t base_id = static_cast<uint32_t>(entry.res_id - 1) * 16;
                size_t sp = entry.file_offset;
                const size_t send = entry.file_offset + entry.size;
                for (uint32_t j = 0; j < 16 && sp < send; ++j) {
                    const uint8_t slen = data[sp++];
                    if (sp + slen > send) {
                        break;
                    }
                    if (slen > 0 && base_id + j <= 0xffff) {
                        strings_[static_cast<uint16_t>(base_id + j)] =
                            std::string(reinterpret_cast<const char*>(data.data() + sp), slen);
                    }
                    sp += slen;
                }
            }
        }
    }

    return true;
}

std::vector<uint8_t> NeResources::read_segment(int seg_1based) const {
    std::vector<uint8_t> out;
    if (seg_1based < 1 || static_cast<size_t>(seg_1based) > segments_.size()) {
        return out;
    }
    const auto& seg = segments_[static_cast<size_t>(seg_1based - 1)];
    if (seg.file_offset == 0 || seg.size == 0) {
        return out;
    }
    std::ifstream f(exe_path_, std::ios::binary);
    if (!f) return out;
    f.seekg(seg.file_offset);
    out.resize(seg.size);
    f.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(seg.size));
    if (!f) out.clear();
    return out;
}

bool NeResources::load_game_tables(GameTables& tables, std::string& error) const {
    auto d33 = read_segment(33); // Data33 (1100): terrain_pic[256] @ 0x00a0
    if (d33.size() < 0x00a0 + 512) {
        error = "Segment 33 (Data33) too small for terrain_pic[256]";
        return false;
    }
    for (size_t i = 0; i < 256; ++i) {
        tables.terrain_pic[i] = read_u16(d33.data() + 0x00a0 + i * 2);
    }

    auto d39 = read_segment(39);
    tables.data39 = d39; // Data39 (1130): m_pic[200] @ 0x1068, m_x_width @ 0x1130, m_y_width @ 0x11f8
    if (d39.size() < 0x11f8 + 200) {
        error = "Segment 39 (Data39) too small for monster graphic tables";
        return false;
    }
    std::memcpy(tables.monst_pic.data(), d39.data() + 0x1068, 200);
    std::memcpy(tables.monst_x_width.data(), d39.data() + 0x1130, 200);
    std::memcpy(tables.monst_y_width.data(), d39.data() + 0x11f8, 200);
    std::memcpy(tables.monst_level.data(), d39.data() + 0x0000, 200);
    for (size_t i = 0; i < 200; ++i) {
        tables.monst_health[i] = read_u16(d39.data() + 0x00c8 + i * 2);
        tables.monst_a1[i] = read_u16(d39.data() + 0x3e8 + i * 2); // monster record + 0xc
        tables.monst_a2[i] = read_u16(d39.data() + 0x578 + i * 2); // + 0xe
        tables.monst_a3[i] = read_u16(d39.data() + 0x708 + i * 2); // + 0x10
    }
    std::memcpy(tables.monst_armor.data(), d39.data() + 0x0258, 200);
    std::memcpy(tables.monst_skill.data(), d39.data() + 0x0320, 200);
    std::memcpy(tables.monst_speed.data(), d39.data() + 0x0af0, 200);
    std::memcpy(tables.monst_mu.data(), d39.data() + 0x0bb8, 200);
    std::memcpy(tables.monst_cl.data(), d39.data() + 0x0c80, 200);
    std::memcpy(tables.monst_breath.data(), d39.data() + 0x0d48, 200);
    std::memcpy(tables.monst_poison.data(), d39.data() + 0x0e10, 200);
    std::memcpy(tables.monst_ability.data(), d39.data() + 0x0fa0, 200);
    std::memcpy(tables.monst_treasure.data(), d39.data() + 0x0ed8, 200);
    if (d39.size() >= 0x1518 + 200) {
        std::memcpy(tables.monst_magic_res.data(), d39.data() + 0x12c0, 200);
        std::memcpy(tables.monst_fire_res.data(), d39.data() + 0x1388, 200);
        std::memcpy(tables.monst_cold_res.data(), d39.data() + 0x1450, 200);
        std::memcpy(tables.monst_poison_res.data(), d39.data() + 0x1518, 200);
    }

    // Data38 (seg 38): master item table (415 x 59 bytes)
    auto d38 = read_segment(38);
    tables.master_items.clear();
    const size_t n_items = d38.size() / 59;
    tables.master_items.reserve(n_items);
    for (size_t i = 0; i < n_items; ++i) {
        const uint8_t* ip = d38.data() + i * 59;
        MasterItem mi;
        mi.variety = read_i16(ip + 0);
        mi.item_level = ip[2];
        mi.bonus = static_cast<int8_t>(ip[4]);
        mi.protection = static_cast<int8_t>(ip[5]);
        mi.charges = ip[7];
        mi.graphic_num = ip[9];
        mi.ability = ip[10];
        mi.value = read_u16(ip + 13);
        size_t fl = 0; while (fl < 25 && ip[19 + fl] != 0) ++fl;
        mi.full_name.assign(reinterpret_cast<const char*>(ip + 19), fl);
        size_t sl = 0; while (sl < 15 && ip[44 + sl] != 0) ++sl;
        mi.short_name.assign(reinterpret_cast<const char*>(ip + 44), sl);
        std::memcpy(mi.raw59.data(), ip, 59);
        tables.master_items.push_back(std::move(mi));
    }

    auto d48 = read_segment(48); // Data48 (1178 / DGROUP): terrain_blocked[256] @ 0x1c7e, light_thresholds[6] @ 0x1d88
    if (d48.size() < 0x1d88 + 12) {
        error = "Segment 48 (Data48) too small for terrain_blocked/light tables";
        return false;
    }
    std::memcpy(tables.terrain_blocked.data(), d48.data() + 0x1c7e, 256);
    for (size_t i = 0; i < 6; ++i) {
        tables.light_thresholds[i] = read_i16(d48.data() + 0x1d88 + i * 2);
    }

    // Shop stock (FUN_1020_0ebe). Item shops list master items from Data33 +
    // 0x2a0 (249 words); food shops use 63-byte item records at Data33 +
    // 0x1652; prices are scaled by Data48 + 0xa90 (longs, tenths) by level.
    tables.shop_items.clear();
    tables.shop_food.clear();
    if (d33.size() >= 0x2a0 + 249 * 2) {
        for (size_t i = 0; i < 249; ++i) tables.shop_items.push_back(read_i16(d33.data() + 0x2a0 + i * 2));
    }
    for (size_t i = 0; i < 30 && 0x1652 + (i + 1) * 63 <= d33.size(); ++i) {
        const uint8_t* ip = d33.data() + 0x1652 + i * 63;
        if (read_i16(ip) != 11) break; // food
        FoodOffer f;
        size_t nl = 0;
        while (nl < 25 && ip[23 + nl] != 0) ++nl;
        f.name.assign(reinterpret_cast<const char*>(ip + 23), nl);
        f.food = ip[2];
        f.value = read_u16(ip + 13);
        f.graphic_num = ip[9];
        tables.shop_food.push_back(std::move(f));
    }
    if (d48.size() >= 0xa90 + 7 * 4) {
        for (size_t i = 0; i < 7; ++i) {
            const uint8_t* p = d48.data() + 0xa90 + i * 4;
            tables.shop_price_mult[i] = static_cast<int32_t>(p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t>(p[3]) << 24));
        }
    }

    // Random item generator tables (FUN_1070_4025, FUN_1070_41a4, Code14 pickers).
    auto read_words = [&d48](size_t off, auto& arr) {
        if (d48.size() < off + arr.size() * 2) return;
        for (size_t i = 0; i < arr.size(); ++i) arr[i] = read_i16(d48.data() + off + i * 2);
    };
    read_words(0x1c02, tables.item_gen_kind);
    read_words(0x1c62, tables.restock_level);
    read_words(0x1852, tables.item_gen_t5);
    read_words(0x1872, tables.item_gen_t13);
    read_words(0x1892, tables.item_gen_t14);
    read_words(0x18b0, tables.item_gen_t7);
    read_words(0x18d2, tables.item_gen_t8);
    read_words(0x1900, tables.item_gen_t10);
    read_words(0x191e, tables.item_gen_t11);
    read_words(0x02ae, tables.job_board_sector);
    // Spell and alchemy shop tables (FUN_1098_9084 / 92f9 / 94de copy these
    // into the shop's item records: byte 2 the spell or recipe, 13..14 the cost).
    if (d48.size() >= 0x2308) {
        std::memcpy(tables.mage_shop_spell.data(), d48.data() + 0x2049, 38);
        std::memcpy(tables.priest_shop_spell.data(), d48.data() + 0x21e2, 39);
    }
    read_words(0x2070, tables.mage_shop_cost);
    read_words(0x2194, tables.priest_shop_cost);
    read_words(0x22e6, tables.alchemy_cost);
    read_words(0x30ba, tables.alchemy_ingredient1);
    read_words(0x30dc, tables.alchemy_ingredient2);
    read_words(0x30fe, tables.alchemy_skill);
    read_words(0x3120, tables.alchemy_fail);
    read_words(0x3148, tables.alchemy_product);
    read_words(0x0a7e, tables.healer_prices);
    read_words(0x081c, tables.missile_dice);
    read_words(0x086c, tables.breath_kind);
    read_words(0x0872, tables.breath_missile);
    read_words(0x0878, tables.breath_dice);
    read_words(0x1dd0, tables.monster_sleep_chance);
    read_words(0x256e, tables.pc_mage_cost);
    read_words(0x25ea, tables.pc_priest_cost);
    if (d48.size() >= 0x30ab) {
        std::memcpy(tables.pc_summon_beast.data(), d48.data() + 0x3072, 5);
        std::memcpy(tables.pc_summon_weak.data(), d48.data() + 0x3077, 20);
        std::memcpy(tables.pc_summon_normal.data(), d48.data() + 0x308b, 16);
        std::memcpy(tables.pc_summon_major.data(), d48.data() + 0x309b, 16);
    }
    read_words(0x0642, tables.monster_mage_cost);
    read_words(0x0678, tables.monster_mage_area);
    read_words(0x06ae, tables.monster_priest_cost);
    read_words(0x06e2, tables.monster_priest_area);
    if (d48.size() >= 0x07a9) {
        std::memcpy(tables.summon_beast.data(), d48.data() + 0x770, 5);
        std::memcpy(tables.summon_weak.data(), d48.data() + 0x775, 20);
        std::memcpy(tables.summon_normal.data(), d48.data() + 0x789, 16);
        std::memcpy(tables.summon_major.data(), d48.data() + 0x799, 16);
    }
    read_words(0x1a98, tables.treasure_item_level);
    read_words(0x1ad4, tables.treasure_item_chance);
    read_words(0x1b10, tables.id_odds);
    read_words(0x1b3a, tables.treasure_val_mult);
    read_words(0x1b9e, tables.treasure_val_base);
    read_words(0x24c8, tables.stat_bonus);
    if (d48.size() >= 0x8a6 + 81) std::memcpy(tables.circle_pattern.data(), d48.data() + 0x8a6, 81);
    if (d48.size() >= 0x089c + 10) {
        for (size_t i = 0; i < 5; ++i) {
            tables.slime_craters[i] = {d48[0x089c + i * 2], d48[0x089c + i * 2 + 1]};
        }
    }
    {
        const auto d32 = read_segment(32);
        if (d32.size() >= 0x0736 + 81) {
            std::memcpy(tables.blast_pattern.data(), d32.data() + 0x0736, 81);
        }
        if (d32.size() >= 42) {
            for (size_t i = 0; i < 21; ++i) tables.skill_chance[i] = read_i16(d32.data() + i * 2);
        }
        if (d32.size() >= 0xb6 + 80) {
            for (size_t i = 0; i < 40; ++i) {
                tables.ranged_range[i] = read_i16(d32.data() + 0x66 + i * 2);
                tables.ranged_chance[i] = read_i16(d32.data() + 0xb6 + i * 2);
            }
        }
        if (d32.size() >= 0x7da + 81) {
            std::memcpy(tables.gorgon_pattern.data(), d32.data() + 0x7da, 81);
            std::memcpy(tables.single_pattern.data(), d32.data() + 0x640, 81);
            std::memcpy(tables.ring_pattern.data(), d32.data() + 0x788, 81);
            auto words = [&](size_t off, auto& arr) {
                for (size_t i = 0; i < arr.size(); ++i) arr[i] = read_i16(d32.data() + off + i * 2);
            };
            words(0x3f6, tables.monster_mage_pick);
            words(0x1fe, tables.pc_mage_range);
            words(0x29e, tables.pc_priest_range);
            std::memcpy(tables.spray_pattern.data(), d32.data() + 0x692, 81);
            std::memcpy(tables.pair_pattern.data(), d32.data() + 0x6e4, 81);
            std::memcpy(tables.disc_pattern.data(), d32.data() + 0x82c, 81);
            if (d32.size() >= 0x87e + 8 * 0x51) {
                for (size_t r = 0; r < 8; ++r) std::memcpy(tables.wall_patterns[r].data(), d32.data() + 0x87e + r * 0x51, 81);
            }
            words(0x4f2, tables.monster_mage_special);
            words(0x52a, tables.monster_priest_pick);
            words(0x5b6, tables.monster_priest_special);
        }
    }
    {
        const auto d41 = read_segment(41);
        if (d41.size() >= 0x190 + 32) {
            for (size_t i = 0; i < 16; ++i) tables.town32_barriers[i] = {d41[0x190 + i * 2], d41[0x191 + i * 2]};
        }
    }
    {
        const auto d31 = read_segment(31);
        if (d31.size() >= 124 * 2) {
            for (size_t i = 0; i < 124; ++i) tables.pc_spell_type[i] = read_i16(d31.data() + i * 2);
        }
        if (d31.size() >= 0x174 + 62 * 2) {
            for (size_t i = 0; i < 62; ++i) {
                tables.pc_spell_target[i] = read_i16(d31.data() + 0xf8 + i * 2);
                tables.pc_spell_target[62 + i] = read_i16(d31.data() + 0x174 + i * 2);
            }
        }
    }
    {
        // The names DS 0x3368 / 0x33d4 point at lie in a row at the start of Code27.
        const auto c27 = read_segment(27);
        size_t p = 0;
        auto next = [&]() {
            std::string out;
            while (p < c27.size() && c27[p] != 0) out.push_back(static_cast<char>(c27[p++]));
            ++p;
            return out;
        };
        tables.monster_mage_names.assign(1, std::string());
        tables.monster_priest_names.assign(1, std::string());
        for (int i = 0; i < 27 && p < c27.size(); ++i) tables.monster_mage_names.push_back(next());
        for (int i = 0; i < 26 && p < c27.size(); ++i) tables.monster_priest_names.push_back(next());
    }
    tables.alchemy_names.clear();
    {
        const auto c20 = read_segment(20);
        size_t p = 0x93b0;
        for (int i = 0; i < 17 && p < c20.size(); ++i) {
            size_t e = p;
            while (e < c20.size() && c20[e] != 0) ++e;
            tables.alchemy_names.emplace_back(reinterpret_cast<const char*>(c20.data() + p), e - p);
            p = e + 1;
        }
        if (tables.alchemy_names.empty() || tables.alchemy_names[0] != "Weak Curing Potion") tables.alchemy_names.clear();
    }
    if (d33.size() >= 0xa0) {
        for (size_t i = 0; i < 40; ++i) {
            tables.job_dest_town[i] = read_i16(d33.data() + i * 2);
            tables.job_dest_sector[i] = read_u16(d33.data() + 0x50 + i * 2);
        }
    }
    if (d48.size() >= 0x1950) tables.item_loc_word = static_cast<uint16_t>(read_i16(d48.data() + 0x194e));

    return true;
}

const std::string* NeResources::get_string(uint16_t id) const {
    auto it = strings_.find(id);
    return it != strings_.end() ? &it->second : nullptr;
}

std::string NeResources::get_string_or(uint16_t id, const std::string& fallback) const {
    if (const auto* s = get_string(id)) {
        return *s;
    }
    return fallback;
}

std::vector<uint8_t> NeResources::read_resource(const NeResourceEntry& entry) const {
    std::vector<uint8_t> out;
    std::ifstream f(exe_path_, std::ios::binary);
    if (!f) {
        return out;
    }
    f.seekg(entry.file_offset);
    out.resize(entry.size);
    f.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(entry.size));
    if (!f) {
        out.clear();
    }
    return out;
}

std::string DialogTemplate::body() const {
    std::string out;
    for (const auto& it : items) {
        if (it.is_code || it.text.empty()) continue;
        if (!out.empty()) out += "\n\n";
        out += it.text;
    }
    return out;
}

// Parses a Win16 DLGTEMPLATE (byte-sized item count, 16-bit coordinates,
// one-byte predefined class ids with the high bit set).
bool NeResources::read_dialog(uint16_t dialog_id, DialogTemplate& out) const {
    const NeResourceEntry* entry = nullptr;
    for (const auto& e : entries_of_type(kRtDialog)) {
        if ((e.res_id & 0x7fff) == dialog_id) {
            entry = &e;
            break;
        }
    }
    if (!entry) return false;
    const std::vector<uint8_t> b = read_resource(*entry);
    size_t p = 0;
    auto need = [&](size_t n) { return p + n <= b.size(); };
    auto u8 = [&]() -> uint8_t { return need(1) ? b[p++] : 0; };
    auto u16 = [&]() -> uint16_t {
        if (!need(2)) { p = b.size(); return 0; }
        const uint16_t v = static_cast<uint16_t>(b[p] | (b[p + 1] << 8));
        p += 2;
        return v;
    };
    auto cstr = [&]() {
        std::string s;
        while (p < b.size() && b[p] != 0) s.push_back(static_cast<char>(b[p++]));
        if (p < b.size()) ++p;
        return s;
    };
    auto name_or_ord = [&]() { // menu / class: 0xFF + ordinal, or a C string
        if (p < b.size() && b[p] == 0xff) { p += 3; return std::string(); }
        return cstr();
    };

    if (!need(13)) return false;
    p += 4; // style
    const uint8_t count = u8();
    p += 8; // x, y, cx, cy
    name_or_ord();
    name_or_ord();
    out = DialogTemplate{};
    out.id = dialog_id;
    out.caption = cstr();
    for (uint8_t i = 0; i < count && need(14); ++i) {
        DialogItem it;
        it.x = static_cast<int16_t>(u16());
        it.y = static_cast<int16_t>(u16());
        it.cx = static_cast<int16_t>(u16());
        it.cy = static_cast<int16_t>(u16());
        it.id = u16();
        p += 4; // style
        if (p < b.size() && (b[p] & 0x80)) {
            it.class_id = u8();
        } else {
            cstr();
        }
        it.text = cstr();
        const uint8_t extra = u8();
        p += extra;
        const auto us = it.text.find('_');
        if (us != std::string::npos && us > 0 && us + 1 < it.text.size() &&
            it.text.find_first_not_of("0123456789") == us &&
            it.text.find_first_not_of("0123456789", us + 1) == std::string::npos) {
            it.is_code = true;
            it.code_a = std::stoi(it.text.substr(0, us));
            it.code_b = std::stoi(it.text.substr(us + 1));
        }
        out.items.push_back(std::move(it));
    }
    return true;
}

bool NeResources::load_button_labels(std::vector<std::string>& out) const {
    constexpr int kSegment = 6;
    constexpr size_t kTableEnd = 0x21e; // just past "Touch", the last caption
    const std::vector<uint8_t> seg = read_segment(kSegment);
    if (seg.size() < kTableEnd) return false;
    out.clear();
    std::string cur;
    for (size_t i = 0; i < kTableEnd; ++i) {
        if (seg[i] == 0) {
            while (!cur.empty() && cur.back() == ' ') cur.pop_back();
            out.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(static_cast<char>(seg[i]));
        }
    }
    // Sanity check against known captions.
    if (out.size() < 105 || out[0] != "Done" || out[9] != "Leave" || out[63] != "OK") {
        out.clear();
        return false;
    }
    return true;
}

const std::vector<NeResourceEntry>& NeResources::entries_of_type(uint16_t type_id) const {
    static const std::vector<NeResourceEntry> kEmpty;
    auto it = by_type_.find(type_id);
    return it != by_type_.end() ? it->second : kEmpty;
}

const NeResourceEntry* NeResources::find_wave(uint16_t res_id) const {
    auto it = wave_index_.find(res_id);
    if (it == wave_index_.end()) {
        return nullptr;
    }
    return &entries_of_type(kRtWave)[it->second];
}

} // namespace e3
