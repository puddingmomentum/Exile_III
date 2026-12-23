#include "world_data.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>

namespace e3 {

namespace {

std::string read_cstr(const uint8_t* p, size_t max_len) {
    size_t len = 0;
    while (len < max_len && p[len] != 0) {
        ++len;
    }
    return std::string(reinterpret_cast<const char*>(p), len);
}

int16_t read_be16(const uint8_t* p) {
    return static_cast<int16_t>((p[0] << 8) | p[1]);
}

uint16_t read_le16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

int16_t read_le_i16(const uint8_t* p) {
    return static_cast<int16_t>(read_le16(p));
}

uint32_t read_le32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24));
}

std::string to_lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

} // namespace

std::filesystem::path find_file_ci(const std::filesystem::path& dir, const std::string& name) {
    auto direct = dir / name;
    if (std::filesystem::exists(direct)) {
        return direct;
    }
    const std::string target = to_lower(name);
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (entry.is_regular_file(ec) && to_lower(entry.path().filename().string()) == target) {
            return entry.path();
        }
    }
    return {};
}

std::string Town::display_name() const {
    for (const auto& s : area_desc) {
        if (!s.empty()) {
            return s;
        }
    }
    return "Town " + std::to_string(id);
}

std::string Town::room_name_at(int x, int y) const {
    for (size_t i = 0; i < room_rects.size() && i < area_desc.size(); ++i) {
        const auto& r = room_rects[i];
        if (!area_desc[i].empty() && x >= r.left && x <= r.right && y >= r.top && y <= r.bottom) {
            return area_desc[i];
        }
    }
    return {};
}

int Town::find_sign_index(int x, int y) const {
    for (size_t i = 0; i < sign_locs.size(); ++i) {
        if ((sign_locs[i].first != 0 || sign_locs[i].second != 0) &&
            sign_locs[i].first == x && sign_locs[i].second == y) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int Town::find_special_id(int x, int y) const {
    for (size_t i = 0; i < special_locs.size(); ++i) {
        if ((special_locs[i].first != 0 || special_locs[i].second != 0) &&
            special_locs[i].first == x && special_locs[i].second == y &&
            special_ids[i] != 255) {
            return static_cast<int>(special_ids[i]);
        }
    }
    return -1;
}

bool WorldData::load_outdoors(const std::filesystem::path& path, std::string& error) {
    sectors_.clear();
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) {
        error = "Failed to open OUTDOOR.DAT: " + path.string();
        return false;
    }
    const auto sz = static_cast<size_t>(f.tellg());
    const size_t expected = OutdoorSector::kSectorCount * OutdoorSector::kRecordBytes;
    if (sz < expected) {
        error = "OUTDOOR.DAT is smaller than expected (" + std::to_string(sz) + " < " + std::to_string(expected) + ")";
        return false;
    }

    std::vector<uint8_t> buf(expected);
    f.seekg(0);
    f.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(expected));

    sectors_.resize(OutdoorSector::kSectorCount);
    for (int gy = 0; gy < OutdoorSector::kGridHeight; ++gy) {
        for (int gx = 0; gx < OutdoorSector::kGridWidth; ++gx) {
            const size_t idx = static_cast<size_t>(gy * OutdoorSector::kGridWidth + gx);
            const uint8_t* rec = buf.data() + idx * OutdoorSector::kRecordBytes;
            auto& s = sectors_[idx];
            s.grid_x = gx;
            s.grid_y = gy;
            std::memcpy(s.terrain.data(), rec, s.terrain.size());

            // special_locs[18] @ 2304, special_ids[18] @ 2340
            for (size_t i = 0; i < 18; ++i) {
                s.special_locs[i] = {rec[2304 + i * 2], rec[2304 + i * 2 + 1]};
                s.special_ids[i] = rec[2340 + i];
            }

            // exit_locs[8] @ 2358 (16 bytes), exit_dests[8] @ 2374 (8 bytes)
            for (size_t i = 0; i < 8; ++i) {
                const uint8_t ex = rec[2358 + i * 2];
                const uint8_t ey = rec[2358 + i * 2 + 1];
                const uint8_t dest = rec[2374 + i];
                const bool valid = (ex < OutdoorSector::kSize && ey < OutdoorSector::kSize &&
                                    (ex != 0 || ey != 0) && dest < Town::kStandardCount);
                s.exits[i] = {ex, ey, dest, valid};
            }

            // sign_locs[8] @ 2382 (16 bytes)
            for (size_t i = 0; i < 8; ++i) {
                s.sign_locs[i] = {rec[2382 + i * 2], rec[2382 + i * 2 + 1]};
            }
            // wandering[4] @ 2398 (24 bytes each), wandering_locs[4] @ 2494 (8 bytes)
            for (size_t i = 0; i < 4; ++i) {
                const uint8_t* wp = rec + 2398 + i * 24;
                std::memcpy(s.wandering[i].monst.data(), wp, 7);
                std::memcpy(s.wandering[i].friendly.data(), wp + 7, 3);
                s.wandering_locs[i] = {rec[2494 + i * 2], rec[2494 + i * 2 + 1]};
            }
            for (size_t i = 0; i < 4; ++i) {
                const uint8_t* gp = rec + 2836 + i * 24;
                std::memcpy(s.special_groups[i].monst.data(), gp, 7);
                std::memcpy(s.special_groups[i].friendly.data(), gp + 7, 3);
            }

            for (size_t i = 0; i < 8; ++i) {
                s.area_desc[i] = read_cstr(rec + 2566 + i * 30, 30);
            }
            s.name = read_cstr(rec + 2806, 30);
        }
    }
    return true;
}

bool WorldData::load_towns(const std::filesystem::path& path, std::string& error) {
    towns_.clear();
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) {
        error = "Failed to open TOWN.DAT: " + path.string();
        return false;
    }
    const auto sz = static_cast<size_t>(f.tellg());
    const size_t std_total = 40 * Town::kLargeBytes + 40 * Town::kMediumBytes + 40 * Town::kSmallBytes;
    if (sz < std_total) {
        error = "TOWN.DAT is smaller than expected (" + std::to_string(sz) + " < " + std::to_string(std_total) + ")";
        return false;
    }

    std::vector<uint8_t> buf(sz);
    f.seekg(0);
    f.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(sz));

    towns_.resize(Town::kStandardCount);
    size_t offset = 0;
    for (int id = 0; id < Town::kStandardCount; ++id) {
        int dim = 64;
        int num_rooms = 12;
        int num_creatures = 60;
        size_t stride = Town::kLargeBytes;
        if (id >= 80) {
            dim = 32;
            num_rooms = 4;
            num_creatures = 30;
            stride = Town::kSmallBytes;
        } else if (id >= 40) {
            dim = 48;
            num_rooms = 10;
            num_creatures = 40;
            stride = Town::kMediumBytes;
        }

        const uint8_t* rec = buf.data() + offset;
        auto& t = towns_[static_cast<size_t>(id)];
        t.id = id;
        t.size = dim;

        // Town header fields (big-endian int16s in TOWN.DAT, flipped on load in Code9.c)
        for (int g = 0; g < 4; ++g) {
            for (int m = 0; m < 4; ++m) {
                t.wandering[static_cast<size_t>(g)][static_cast<size_t>(m)] = rec[0x04 + g * 4 + m];
            }
            t.wandering_locs[static_cast<size_t>(g)] = {rec[0x14 + g * 2], rec[0x14 + g * 2 + 1]};
        }
        for (int s = 0; s < 40; ++s) {
            t.special_locs[static_cast<size_t>(s)] = {rec[0x1c + s * 2], rec[0x1c + s * 2 + 1]};
            t.special_ids[static_cast<size_t>(s)] = rec[0x6c + s];
        }
        for (int s = 0; s < 12; ++s) {
            t.sign_locs[static_cast<size_t>(s)] = {rec[0x94 + s * 2], rec[0x94 + s * 2 + 1]};
        }
        t.lighting_type = read_be16(rec + 0xac);
        t.chop_time = read_be16(rec + 0);
        t.chop_key = read_be16(rec + 2);
        t.max_kills = read_be16(rec + 0x34e);
        for (int d = 0; d < 4; ++d) {
            t.start_locs[static_cast<size_t>(d)] = {rec[0xae + d * 2], rec[0xae + d * 2 + 1]};
        }
        t.in_town_rect = {
            read_be16(rec + 0xc6),
            read_be16(rec + 0xc8),
            read_be16(rec + 0xca),
            read_be16(rec + 0xcc),
        };
        if (t.in_town_rect.right <= t.in_town_rect.left || t.in_town_rect.bottom <= t.in_town_rect.top) {
            t.in_town_rect = {0, 0, static_cast<int16_t>(dim - 1), static_cast<int16_t>(dim - 1)};
        }

        // preset_items[64] @ 0x0ce (10 bytes each)
        t.preset_items.clear();
        for (int p = 0; p < 64; ++p) {
            const uint8_t* pp = rec + 0x0ce + p * 10;
            const int16_t code = read_be16(pp + 2);
            if (code > 0 && code < 415 && pp[0] < dim && pp[1] < dim) {
                t.preset_items.push_back({pp[0], pp[1], code, pp[6], pp[7], pp[8], pp[9], read_be16(pp + 4)});
            }
        }

        // preset_fields[50] @ 0x352 (x, y, kind): bit kind - 1 of the object grid
        t.preset_fields.clear();
        for (int p = 0; p < 50; ++p) {
            const uint8_t* pp = rec + 0x352 + p * 4;
            const int16_t kind = read_be16(pp + 2);
            if (kind > 0 && kind < 9) t.preset_fields.push_back({pp[0], pp[1], kind});
        }

        t.terrain.assign(rec + Town::kHeaderBytes,
                         rec + Town::kHeaderBytes + static_cast<size_t>(dim * dim));

        const uint8_t* rect_ptr = rec + Town::kHeaderBytes + static_cast<size_t>(dim * dim);
        t.room_rects.resize(static_cast<size_t>(num_rooms));
        for (int r = 0; r < num_rooms; ++r) {
            const uint8_t* rp = rect_ptr + r * 8;
            // Mac Rect order in room_rect: top, left, bottom, right
            const int16_t r_top = read_be16(rp);
            const int16_t r_left = read_be16(rp + 2);
            const int16_t r_bottom = read_be16(rp + 4);
            const int16_t r_right = read_be16(rp + 6);
            t.room_rects[static_cast<size_t>(r)] = {r_left, r_top, r_right, r_bottom};
        }

        const uint8_t* desc_ptr = rect_ptr + static_cast<size_t>(num_rooms) * 8;
        t.area_desc.resize(static_cast<size_t>(num_rooms));
        for (int r = 0; r < num_rooms; ++r) {
            t.area_desc[static_cast<size_t>(r)] = read_cstr(desc_ptr + r * 30, 30);
        }

        const uint8_t* cr_ptr = desc_ptr + static_cast<size_t>(num_rooms) * 30;
        t.creatures.clear();
        for (int c = 0; c < num_creatures; ++c) {
            const uint8_t* cp = cr_ptr + c * 14;
            if (cp[0] != 0) {
                TownCreature tc;
                tc.species = cp[0];
                tc.attitude = cp[1];
                tc.x = cp[2];
                tc.y = cp[3];
                tc.mobile = cp[4];
                tc.facial_pic = cp[7];
                tc.personality = static_cast<uint16_t>((cp[12] << 8) | cp[13]);
                tc.group = cp[8];
                tc.time_flag = cp[5];
                tc.alt_species = cp[6];
                tc.monster_time = static_cast<int16_t>((cp[10] << 8) | cp[11]);
                tc.start_idx = c;
                tc.kill_flag = cp[9];
                tc.active = true;
                t.creatures.push_back(tc);
            }
        }

        const uint8_t* light_ptr = cr_ptr + static_cast<size_t>(num_creatures) * 14;
        const size_t light_bytes = static_cast<size_t>((dim / 8) * dim);
        t.lighting_bits.assign(light_ptr, light_ptr + light_bytes);

        offset += stride;
    }
    return true;
}

bool WorldData::load_save(const std::filesystem::path& path, SaveGame& out, std::string& error) const {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) {
        error = "Failed to open save file: " + path.string();
        return false;
    }
    const auto sz = static_cast<size_t>(f.tellg());
    constexpr size_t kPartyOff = 6;
    constexpr size_t kPartyLen = 0x8525;
    constexpr size_t kSetupLen = 0x4000;
    constexpr size_t kPcLen = 0x722;
    constexpr size_t kOutInfoLen = 0x2400;
    constexpr size_t kPcBase = kPartyOff + kPartyLen + kSetupLen;
    constexpr size_t kCtBase = kPcBase + 6 * kPcLen + kOutInfoLen;

    if (sz < kCtBase) {
        error = "Save file too small (" + std::to_string(sz) + " bytes)";
        return false;
    }

    std::vector<uint8_t> raw(sz);
    f.seekg(0);
    f.read(reinterpret_cast<char*>(raw.data()), static_cast<std::streamsize>(sz));

    out = SaveGame{};
    out.filename = path.filename().string();
    out.path = path;
    out.raw_bytes = raw;
    out.flags[0] = read_le16(raw.data() + 0);
    out.flags[1] = read_le16(raw.data() + 2);
    out.flags[2] = read_le16(raw.data() + 4);
    out.in_town = (out.flags[0] == SaveGame::kFlagInTown);

    // Decode party_record_type (XOR 0x5c)
    std::vector<uint8_t> party(kPartyLen);
    for (size_t i = 0; i < kPartyLen; ++i) {
        party[i] = static_cast<uint8_t>(raw[kPartyOff + i] ^ 0x5c);
    }
    std::memcpy(out.party_record.data(), party.data(), kPartyLen);
    out.age = read_le32(party.data() + 0);
    out.gold = read_le32(party.data() + 4);
    out.food = read_le32(party.data() + 8);
    out.light_level = read_le_i16(party.data() + 0x12e0);
    out.out_c_x = party[0x12e2];
    out.out_c_y = party[0x12e3];
    out.p_loc_x = party[0x12e6];
    out.p_loc_y = party[0x12e7];

    // spec_items[55] @ 0x0c, stuff_done[300][10] @ 0x84
    // Special items are 16-bit counts: item k at party + 0x0c + 2k (FUN_10e0_00ec
    // indexes them as item * 2 - 0x24c for codes 300 + k).
    for (size_t k = 0; k < out.spec_items.size(); ++k) {
        out.spec_items[k] = static_cast<uint8_t>(std::min<int>(255, std::max<int>(0, read_le_i16(party.data() + 0x0c + k * 2))));
    }
    std::memcpy(out.stuff_done.data(), party.data() + 0x84, out.stuff_done.size());

    // boats[30] @ 0x12ea, in_boat @ 0x6a66, horses[30] @ 0x6a68, in_horse @ 0x6b94
    auto read_vehicle = [](const uint8_t* vp) {
        VehicleRecord v;
        v.loc_x = vp[0]; v.loc_y = vp[1];
        v.in_sec_x = vp[2]; v.in_sec_y = vp[3];
        v.sec_x = vp[4]; v.sec_y = vp[5];
        v.which_town = read_le_i16(vp + 6);
        v.exists = vp[8];
        v.property = vp[9];
        return v;
    };
    for (size_t i = 0; i < 30; ++i) {
        out.boats[i] = read_vehicle(party.data() + 0x12ea + i * 10);
        out.horses[i] = read_vehicle(party.data() + 0x6a68 + i * 10);
    }
    out.in_boat = read_le_i16(party.data() + 0x6a66);
    for (size_t i = 0; i < 4; ++i) {
        out.remembered_towns[i] = read_le_i16(party.data() + 0x29a6 + i * 0x1594);
    }
    out.remembered_next = read_le_i16(party.data() + 0x831c);
    std::memcpy(out.town_setup.data(), raw.data() + kPartyOff + kPartyLen, kSetupLen);
    if (sz >= SaveGame::kMiscOffset + out.town_misc.size()) {
        std::memcpy(out.town_misc.data(), raw.data() + SaveGame::kMiscOffset, out.town_misc.size());
    }
    out.in_horse = read_le_i16(party.data() + 0x6b94);

    // out_c[10] @ 0x6b96 (31 bytes each)
    for (size_t i = 0; i < 10; ++i) {
        const uint8_t* op = party.data() + 0x6b96 + i * 0x1f;
        auto& oc = out.out_creatures[i];
        oc.exists = op[0];
        oc.direction = read_le_i16(op + 1);
        std::memcpy(oc.raw_what.data(), op + 3, 24);
        std::memcpy(oc.monst.data(), op + 3, 7);
        std::memcpy(oc.friendly.data(), op + 10, 3);
        oc.world_x = static_cast<int>(out.out_c_x) * OutdoorSector::kSize + static_cast<int>(op[29]);
        oc.world_y = static_cast<int>(out.out_c_y) * OutdoorSector::kSize + static_cast<int>(op[30]);
    }

    // Decode 6 pc_record_type structs (XOR 0x6b)
    std::vector<uint8_t> pc(kPcLen);
    for (size_t i = 0; i < 6; ++i) {
        const size_t base = kPcBase + i * kPcLen;
        for (size_t j = 0; j < kPcLen; ++j) {
            pc[j] = static_cast<uint8_t>(raw[base + j] ^ 0x6b);
        }
        auto& dst = out.pcs[i];
        dst.main_status = read_le_i16(pc.data() + 0);
        dst.name = read_cstr(pc.data() + 2, 20);
        for (size_t s = 0; s < 19; ++s) {
            dst.skills[s] = read_le_i16(pc.data() + 22 + s * 2);
        }
        dst.max_health = read_le_i16(pc.data() + 82);
        dst.cur_health = read_le_i16(pc.data() + 84);
        dst.max_sp = read_le_i16(pc.data() + 86);
        dst.cur_sp = read_le_i16(pc.data() + 88);
        dst.experience = read_le_i16(pc.data() + 90);
        dst.skill_pts = read_le_i16(pc.data() + 92);
        dst.level = read_le_i16(pc.data() + 94);
        for (size_t s = 0; s < 15; ++s) {
            dst.status[s] = read_le_i16(pc.data() + 96 + s * 2);
        }
        // 0x67e priest, 0x6bc mage: FUN_10b0_7259 checks skill 9 (Mage Spells)
        // against 0x6bc and skill 10 against 0x67e.
        std::memcpy(dst.priest_spells.data(), pc.data() + 0x67e, 62);
        std::memcpy(dst.mage_spells.data(), pc.data() + 0x6bc, 62);
        dst.which_graphic = read_le_i16(pc.data() + 0x6fa);
        std::memcpy(dst.traits.data(), pc.data() + 0x70c, dst.traits.size());
        dst.race = read_le_i16(pc.data() + 0x71c);
        dst.weap_poisoned = read_le_i16(pc.data() + 0x6fc);

        dst.items.clear();
        for (size_t k = 0; k < 24; ++k) {
            const uint8_t* ip = pc.data() + 126 + k * 63;
            const int16_t var = read_le_i16(ip + 0);
            if (var > 0 && var < 30) {
                PcItem item;
                item.variety = var;
                item.item_level = ip[2];
                item.bonus = static_cast<int8_t>(ip[4]);
                item.protection = static_cast<int8_t>(ip[5]);
                item.charges = ip[7];
                item.graphic_num = ip[9];
                item.ability = ip[10];
                item.value = read_le16(ip + 13);
                item.x = ip[21];
                item.y = ip[22];
                item.slot_index = static_cast<int>(k);
                item.full_name = read_cstr(ip + 23, 25);
                item.short_name = read_cstr(ip + 48, 15);
                const bool needs_id = (item.variety == 7 || item.bonus != 0 || item.ability != 0);
                item.identified = !needs_id || ip[15] != 0;
                item.property = ip[16] != 0;
                item.cursed = item_ability_cursed(item.ability);
                item.equipped = (pc[0x666 + k] != 0);
                std::memcpy(item.raw.data(), ip, 63);
                dst.items.push_back(std::move(item));
            }
        }
    }

    // Decode out_info (96x96 = 0x2400 explored outdoor tiles)
    const size_t kOutInfoBase = kPcBase + 6 * kPcLen;
    if (kOutInfoBase + kOutInfoLen <= sz) {
        std::memcpy(out.out_explored.data(), raw.data() + kOutInfoBase, kOutInfoLen);
    }

    // If saved in town, decode current_town_type position and active monsters
    if (out.in_town && sz >= kCtBase + 0x29be) {
        out.town_num = read_le_i16(raw.data() + kCtBase + 0);
        out.town_x = raw[kCtBase + 0x29bc];
        out.town_y = raw[kCtBase + 0x29bd];
        out.town_monsters.clear();
        for (size_t m = 0; m < 60; ++m) {
            const size_t mo = kCtBase + 0x1427 + m * 0x5c;
            if (mo + 0x5c > sz) break;
            const int16_t active = read_le_i16(raw.data() + mo);
            if (active > 0) {
                TownCreature tc;
                tc.active = true;
                tc.attitude = static_cast<uint8_t>(read_le_i16(raw.data() + mo + 2));
                tc.species = raw[mo + 4];
                tc.x = raw[mo + 5];
                tc.y = raw[mo + 6];
                tc.mobile = 1;
                tc.save_slot = static_cast<int>(m);
                tc.facial_pic = raw[mo + 0x55]; // m_start[7]
                tc.personality = read_le16(raw.data() + mo + 0x5a); // m_start[12..13] LE in save
                tc.group = raw[mo + 0x56];     // m_start[8]
                tc.time_flag = raw[mo + 0x53];   // m_start[5]
                tc.alt_species = raw[mo + 0x54]; // m_start[6]
                tc.monster_time = read_le_i16(raw.data() + mo + 0x58); // m_start[10..11]
                tc.start_idx = static_cast<int>(m);
                tc.summoned = read_le16(raw.data() + mo + 0x4c);
                tc.kill_flag = raw[mo + 0x57]; // m_start[9]
                if (tc.species != 0) {
                    out.town_monsters.push_back(tc);
                }
            }
        }

        // town_item_list: 115 x 63 bytes @ ct_off + 0x40d2
        out.town_items.clear();
        constexpr size_t kTownItemsRel = 0x40d2;
        for (size_t k = 0; k < 115; ++k) {
            const size_t io = kCtBase + kTownItemsRel + k * 63;
            if (io + 63 > sz) break;
            const uint8_t* ip = raw.data() + io;
            const int16_t var = read_le_i16(ip + 0);
            if (var > 0 && var < 30) {
                PcItem item;
                item.variety = var;
                item.item_level = ip[2];
                item.bonus = static_cast<int8_t>(ip[4]);
                item.protection = static_cast<int8_t>(ip[5]);
                item.charges = ip[7];
                item.graphic_num = ip[9];
                item.ability = ip[10];
                item.value = read_le16(ip + 13);
                item.x = ip[21];
                item.y = ip[22];
                item.slot_index = static_cast<int>(k);
                item.full_name = read_cstr(ip + 23, 25);
                item.short_name = read_cstr(ip + 48, 15);
                const bool needs_id = (item.variety == 7 || item.bonus != 0 || item.ability != 0);
                item.identified = !needs_id || ip[15] != 0;
                item.property = ip[16] != 0;
                item.contained = ip[18] != 0;
                item.cursed = item_ability_cursed(item.ability);
                std::memcpy(item.raw.data(), ip, 63);
                out.town_items.push_back(std::move(item));
            }
        }
    }

    return true;
}

bool WorldData::write_save(const SaveGame& sg, const std::filesystem::path& dest_path, std::string& error) const {
    std::vector<uint8_t> raw = sg.raw_bytes;
    if (raw.size() < SaveGame::kExpectedBytes) {
        raw.assign(SaveGame::kExpectedBytes, 0);
        // Initialize XOR-encoded regions for brand-new party saves
        for (size_t i = 0; i < 0x8525; ++i) raw[6 + i] = 0x5c;
        constexpr size_t kPcBaseInit = 6 + 0x8525 + 0x4000;
        for (size_t i = 0; i < 6 * 0x722; ++i) raw[kPcBaseInit + i] = 0x6b;
    }

    auto write_le16 = [](uint8_t* p, uint16_t v) {
        p[0] = static_cast<uint8_t>(v & 0xff);
        p[1] = static_cast<uint8_t>((v >> 8) & 0xff);
    };
    auto write_le32 = [](uint8_t* p, uint32_t v) {
        p[0] = static_cast<uint8_t>(v & 0xff);
        p[1] = static_cast<uint8_t>((v >> 8) & 0xff);
        p[2] = static_cast<uint8_t>((v >> 16) & 0xff);
        p[3] = static_cast<uint8_t>((v >> 24) & 0xff);
    };

    constexpr size_t kPartyOff = 6;
    constexpr size_t kPartyLen = 0x8525;
    constexpr size_t kPcBase = kPartyOff + kPartyLen + 0x4000;
    constexpr size_t kPcLen = 0x722;
    constexpr size_t kCtBase = kPcBase + 6 * kPcLen + 0x2400;

    write_le16(raw.data() + 0, sg.in_town ? SaveGame::kFlagInTown : SaveGame::kFlagOutdoors);

    // Patch party_record_type (XOR 0x5c)
    // Start from sg.party_record so fields the engine doesn't model by name
    // (plot flags, journal) round-trip; the named fields are patched over it.
    std::vector<uint8_t> party(sg.party_record.begin(), sg.party_record.end());
    write_le32(party.data() + 0, sg.age);
    write_le32(party.data() + 4, sg.gold);
    write_le32(party.data() + 8, sg.food);
    write_le16(party.data() + 0x12e0, static_cast<uint16_t>(sg.light_level));
    party[0x12e2] = sg.out_c_x;
    party[0x12e3] = sg.out_c_y;
    party[0x12e6] = sg.p_loc_x;
    party[0x12e7] = sg.p_loc_y;
    for (size_t k = 0; k < sg.spec_items.size(); ++k) {
        write_le16(party.data() + 0x0c + k * 2, sg.spec_items[k]);
    }
    std::memcpy(party.data() + 0x84, sg.stuff_done.data(), sg.stuff_done.size());
    auto write_vehicle = [&](uint8_t* vp, const VehicleRecord& v) {
        vp[0] = v.loc_x; vp[1] = v.loc_y;
        vp[2] = v.in_sec_x; vp[3] = v.in_sec_y;
        vp[4] = v.sec_x; vp[5] = v.sec_y;
        write_le16(vp + 6, static_cast<uint16_t>(v.which_town));
        vp[8] = v.exists;
        vp[9] = v.property;
    };
    for (size_t i = 0; i < 30; ++i) {
        write_vehicle(party.data() + 0x12ea + i * 10, sg.boats[i]);
        write_vehicle(party.data() + 0x6a68 + i * 10, sg.horses[i]);
    }
    write_le16(party.data() + 0x6a66, static_cast<uint16_t>(sg.in_boat));
    for (size_t i = 0; i < 4; ++i) {
        write_le16(party.data() + 0x29a6 + i * 0x1594, static_cast<uint16_t>(sg.remembered_towns[i]));
    }
    write_le16(party.data() + 0x831c, static_cast<uint16_t>(sg.remembered_next));
    write_le16(party.data() + 0x6b94, static_cast<uint16_t>(sg.in_horse));
    for (size_t i = 0; i < 10; ++i) {
        uint8_t* op = party.data() + 0x6b96 + i * 0x1f;
        const auto& oc = sg.out_creatures[i];
        op[0] = oc.exists;
        write_le16(op + 1, static_cast<uint16_t>(oc.direction));
        std::memcpy(op + 3, oc.raw_what.data(), 24);
        std::memcpy(op + 3, oc.monst.data(), 7);
        std::memcpy(op + 10, oc.friendly.data(), 3);
        const int rx = oc.world_x - static_cast<int>(sg.out_c_x) * OutdoorSector::kSize;
        const int ry = oc.world_y - static_cast<int>(sg.out_c_y) * OutdoorSector::kSize;
        if (oc.exists && rx >= 0 && rx < 96 && ry >= 0 && ry < 96) {
            op[27] = static_cast<uint8_t>(rx / 48);
            op[28] = static_cast<uint8_t>(ry / 48);
            op[29] = static_cast<uint8_t>(rx);
            op[30] = static_cast<uint8_t>(ry);
        } else {
            op[0] = 0;
        }
    }
    for (size_t i = 0; i < kPartyLen; ++i) {
        raw[kPartyOff + i] = static_cast<uint8_t>(party[i] ^ 0x5c);
    }

    // Patch pc_record_type[6] (XOR 0x6b)
    std::vector<uint8_t> pc(kPcLen);
    for (size_t i = 0; i < 6; ++i) {
        const size_t base = kPcBase + i * kPcLen;
        for (size_t j = 0; j < kPcLen; ++j) {
            pc[j] = static_cast<uint8_t>(raw[base + j] ^ 0x6b);
        }
        const auto& src = sg.pcs[i];
        write_le16(pc.data() + 0, static_cast<uint16_t>(src.main_status));
        std::memset(pc.data() + 2, 0, 20);
        std::strncpy(reinterpret_cast<char*>(pc.data() + 2), src.name.c_str(), 19);
        for (size_t s = 0; s < 19; ++s) {
            write_le16(pc.data() + 22 + s * 2, static_cast<uint16_t>(src.skills[s]));
        }
        write_le16(pc.data() + 82, static_cast<uint16_t>(src.max_health));
        write_le16(pc.data() + 84, static_cast<uint16_t>(src.cur_health));
        write_le16(pc.data() + 86, static_cast<uint16_t>(src.max_sp));
        write_le16(pc.data() + 88, static_cast<uint16_t>(src.cur_sp));
        write_le16(pc.data() + 90, static_cast<uint16_t>(src.experience));
        write_le16(pc.data() + 92, static_cast<uint16_t>(src.skill_pts));
        write_le16(pc.data() + 94, static_cast<uint16_t>(src.level));
        for (size_t s = 0; s < 15; ++s) {
            write_le16(pc.data() + 96 + s * 2, static_cast<uint16_t>(src.status[s]));
        }
        std::memcpy(pc.data() + 0x67e, src.priest_spells.data(), 62);
        std::memcpy(pc.data() + 0x6bc, src.mage_spells.data(), 62);
        write_le16(pc.data() + 0x6fa, static_cast<uint16_t>(src.which_graphic));
        std::memcpy(pc.data() + 0x70c, src.traits.data(), src.traits.size());
        write_le16(pc.data() + 0x71c, static_cast<uint16_t>(src.race));
        write_le16(pc.data() + 0x6fc, static_cast<uint16_t>(src.weap_poisoned));
        // Rewrite items[24] and equip[24]
        std::memset(pc.data() + 126, 0, 24 * 63);
        std::memset(pc.data() + 0x666, 0, 24);
        for (size_t k = 0; k < src.items.size() && k < 24; ++k) {
            std::array<uint8_t, 63> ir = src.items[k].raw;
            write_le16(ir.data() + 0, static_cast<uint16_t>(src.items[k].variety));
            ir[4] = static_cast<uint8_t>(src.items[k].bonus);
            ir[7] = src.items[k].charges;
            write_item_flags(ir, src.items[k]);
            std::memcpy(pc.data() + 126 + k * 63, ir.data(), 63);
            pc[0x666 + k] = src.items[k].equipped ? 1 : 0;
        }
        for (size_t j = 0; j < kPcLen; ++j) {
            raw[base + j] = static_cast<uint8_t>(pc[j] ^ 0x6b);
        }
    }

    std::memcpy(raw.data() + kPartyOff + kPartyLen, sg.town_setup.data(), sg.town_setup.size());
    if (raw.size() >= SaveGame::kMiscOffset + sg.town_misc.size()) {
        std::memcpy(raw.data() + SaveGame::kMiscOffset, sg.town_misc.data(), sg.town_misc.size());
    }

    // Write out_info (96x96 = 0x2400 explored outdoor tiles)
    const size_t kOutInfoBase = kPcBase + 6 * kPcLen;
    if (kOutInfoBase + 0x2400 <= raw.size()) {
        std::memcpy(raw.data() + kOutInfoBase, sg.out_explored.data(), 0x2400);
    }

    // Patch current_town_type if saved in town
    if (sg.in_town && raw.size() >= kCtBase + 0x29be) {
        write_le16(raw.data() + kCtBase + 0, static_cast<uint16_t>(sg.town_num));
        raw[kCtBase + 0x29bc] = sg.town_x;
        raw[kCtBase + 0x29bd] = sg.town_y;
        for (const auto& m : sg.town_monsters) {
            if (m.save_slot >= 0 && m.save_slot < 60) {
                const size_t mo = kCtBase + 0x1427 + static_cast<size_t>(m.save_slot) * 0x5c;
                if (mo + 0x5c <= raw.size()) {
                    write_le16(raw.data() + mo + 0, m.active ? 1 : 0);
                    write_le16(raw.data() + mo + 2, m.attitude);
                    raw[mo + 5] = m.x;
                    raw[mo + 6] = m.y;
                }
            }
        }
        // Rewrite town_item_list (115 x 63 bytes @ ct_off + 0x40d2)
        constexpr size_t kTownItemsRel = 0x40d2;
        if (kCtBase + kTownItemsRel + 115 * 63 <= raw.size()) {
            std::memset(raw.data() + kCtBase + kTownItemsRel, 0, 115 * 63);
            for (size_t k = 0; k < sg.town_items.size() && k < 115; ++k) {
                std::array<uint8_t, 63> ir = sg.town_items[k].raw;
                write_le16(ir.data() + 0, static_cast<uint16_t>(sg.town_items[k].variety));
                ir[21] = sg.town_items[k].x;
                ir[22] = sg.town_items[k].y;
                write_item_flags(ir, sg.town_items[k]);
                std::memcpy(raw.data() + kCtBase + kTownItemsRel + k * 63, ir.data(), 63);
            }
        }
    }

    std::ofstream f(dest_path, std::ios::binary | std::ios::trunc);
    if (!f) {
        error = "Failed to open " + dest_path.string() + " for writing";
        return false;
    }
    f.write(reinterpret_cast<const char*>(raw.data()), static_cast<std::streamsize>(raw.size()));
    if (!f) {
        error = "Failed writing save file: " + dest_path.string();
        return false;
    }
    return true;
}

const OutdoorSector* WorldData::sector(int gx, int gy) const {
    if (gx < 0 || gx >= OutdoorSector::kGridWidth || gy < 0 || gy >= OutdoorSector::kGridHeight) {
        return nullptr;
    }
    return &sectors_[static_cast<size_t>(gy * OutdoorSector::kGridWidth + gx)];
}

const Town* WorldData::town(int id) const {
    if (id < 0 || id >= static_cast<int>(towns_.size())) {
        return nullptr;
    }
    return &towns_[static_cast<size_t>(id)];
}

uint8_t WorldData::world_outdoor_tile(int wx, int wy) const {
    if (wx < 0 || wy < 0) return 50;
    const int gx = wx / OutdoorSector::kSize;
    const int gy = wy / OutdoorSector::kSize;
    const auto* s = sector(gx, gy);
    if (!s) return 50;
    return s->tile_at(wx % OutdoorSector::kSize, wy % OutdoorSector::kSize);
}

// Item record flag bytes (checked against the shipped saves, TOWN.DAT preset
// items and the EXE): 15 identified, 16 property (preset byte 8), 17 magic
// (an enchanted weapon can't be enchanted again), 18 contained (preset byte 9).
// There is no cursed flag: an item is cursed while its ability (byte 10) is
// 14 or 95, and removing the curse sets the ability to 0.
bool item_ability_cursed(int ability) { return ability == 14 || ability == 95; }

void write_item_flags(std::array<uint8_t, 63>& ir, const PcItem& it) {
    const bool needs_id = (it.variety == 7 || it.bonus != 0 || it.ability != 0);
    if (!it.identified) ir[15] = 0;
    else if (needs_id) ir[15] = 1; // plain items keep whatever the record had
    ir[16] = it.property ? 1 : 0;
    ir[18] = it.contained ? 1 : 0;
    ir[10] = it.ability;
}

PcItem decode_item_record(const uint8_t* ip) {
    PcItem item;
    item.variety = read_le_i16(ip + 0);
    item.item_level = ip[2];
    item.bonus = static_cast<int8_t>(ip[4]);
    item.protection = static_cast<int8_t>(ip[5]);
    item.charges = ip[7];
    item.graphic_num = ip[9];
    item.ability = ip[10];
    item.weight = ip[19];
    item.value = read_le16(ip + 13);
    item.full_name = read_cstr(ip + 23, 25);
    item.short_name = read_cstr(ip + 48, 15);
    const bool needs_id = (item.variety == 7 || item.bonus != 0 || item.ability != 0);
    item.identified = !needs_id || ip[15] != 0;
    item.property = ip[16] != 0;
    item.contained = ip[18] != 0;
    item.cursed = item_ability_cursed(item.ability);
    std::memcpy(item.raw.data(), ip, 63);
    return item;
}

void WorldData::set_world_outdoor_tile(int wx, int wy, uint8_t t) {
    if (wx < 0 || wy < 0) return;
    const int gx = wx / OutdoorSector::kSize;
    const int gy = wy / OutdoorSector::kSize;
    const size_t idx = static_cast<size_t>(gy * OutdoorSector::kGridWidth + gx);
    if (gx >= OutdoorSector::kGridWidth || idx >= sectors_.size()) return;
    auto& s = sectors_[idx];
    s.terrain[static_cast<size_t>((wx % OutdoorSector::kSize) * OutdoorSector::kSize + wy % OutdoorSector::kSize)] = t;
}

std::optional<int> WorldData::find_outdoor_entrance(int wx, int wy) const {
    if (wx < 0 || wy < 0) return std::nullopt;
    const auto* s = sector(wx / OutdoorSector::kSize, wy / OutdoorSector::kSize);
    if (!s) return std::nullopt;
    const int lx = wx % OutdoorSector::kSize;
    const int ly = wy % OutdoorSector::kSize;
    for (const auto& ex : s->exits) {
        if (ex.valid && ex.x == lx && ex.y == ly) {
            return static_cast<int>(ex.town_id);
        }
    }
    return std::nullopt;
}

std::optional<std::pair<int, int>> WorldData::find_entrance_for_town(int town_id) const {
    for (const auto& s : sectors_) {
        for (const auto& ex : s.exits) {
            if (ex.valid && ex.town_id == town_id) {
                return std::make_pair(s.grid_x * OutdoorSector::kSize + ex.x,
                                      s.grid_y * OutdoorSector::kSize + ex.y);
            }
        }
    }
    return std::nullopt;
}

size_t WorldData::total_outdoor_exits() const {
    size_t n = 0;
    for (const auto& s : sectors_) {
        for (const auto& ex : s.exits) {
            if (ex.valid) ++n;
        }
    }
    return n;
}

} // namespace e3
