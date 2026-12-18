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

            // exit_locs[8] @ 2358 (16 bytes), exit_dests[8] @ 2374 (8 bytes)
            for (size_t i = 0; i < 8; ++i) {
                const uint8_t ex = rec[2358 + i * 2];
                const uint8_t ey = rec[2358 + i * 2 + 1];
                const uint8_t dest = rec[2374 + i];
                const bool valid = (ex < OutdoorSector::kSize && ey < OutdoorSector::kSize &&
                                    (ex != 0 || ey != 0) && dest < Town::kStandardCount);
                s.exits[i] = {ex, ey, dest, valid};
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
        t.lighting_type = read_be16(rec + 0xac);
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
                t.creatures.push_back({cp[0], cp[1], cp[2], cp[3], cp[4], true});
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
    out.flags[0] = read_le16(raw.data() + 0);
    out.flags[1] = read_le16(raw.data() + 2);
    out.flags[2] = read_le16(raw.data() + 4);
    out.in_town = (out.flags[0] == SaveGame::kFlagInTown);

    // Decode party_record_type (XOR 0x5c)
    std::vector<uint8_t> party(kPartyLen);
    for (size_t i = 0; i < kPartyLen; ++i) {
        party[i] = static_cast<uint8_t>(raw[kPartyOff + i] ^ 0x5c);
    }
    out.age = read_le32(party.data() + 0);
    out.gold = read_le32(party.data() + 4);
    out.food = read_le32(party.data() + 8);
    out.light_level = read_le_i16(party.data() + 0x12e0);
    out.out_c_x = party[0x12e2];
    out.out_c_y = party[0x12e3];
    out.p_loc_x = party[0x12e6];
    out.p_loc_y = party[0x12e7];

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
        dst.max_health = read_le_i16(pc.data() + 82);
        dst.cur_health = read_le_i16(pc.data() + 84);
        dst.max_sp = read_le_i16(pc.data() + 86);
        dst.cur_sp = read_le_i16(pc.data() + 88);
        dst.experience = read_le_i16(pc.data() + 90);
        dst.skill_pts = read_le_i16(pc.data() + 92);
        dst.level = read_le_i16(pc.data() + 94);
        dst.which_graphic = read_le_i16(pc.data() + 0x6fa);
        dst.race = read_le_i16(pc.data() + 0x71c);

        dst.items.clear();
        for (size_t k = 0; k < 24; ++k) {
            const uint8_t* ip = pc.data() + 126 + k * 63;
            if (ip[0] != 0) {
                PcItem item;
                item.variety = ip[0];
                item.full_name = read_cstr(ip + 23, 25);
                item.short_name = read_cstr(ip + 48, 15);
                item.equipped = (pc[0x666 + k] != 0);
                dst.items.push_back(std::move(item));
            }
        }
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
                if (tc.species != 0) {
                    out.town_monsters.push_back(tc);
                }
            }
        }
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
