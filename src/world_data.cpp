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
        size_t stride = Town::kLargeBytes;
        if (id >= 80) {
            dim = 32;
            num_rooms = 4;
            stride = Town::kSmallBytes;
        } else if (id >= 40) {
            dim = 48;
            num_rooms = 10;
            stride = Town::kMediumBytes;
        }

        const uint8_t* rec = buf.data() + offset;
        auto& t = towns_[static_cast<size_t>(id)];
        t.id = id;
        t.size = dim;
        t.terrain.assign(rec + Town::kHeaderBytes,
                         rec + Town::kHeaderBytes + static_cast<size_t>(dim * dim));

        const uint8_t* rect_ptr = rec + Town::kHeaderBytes + static_cast<size_t>(dim * dim);
        t.room_rects.resize(static_cast<size_t>(num_rooms));
        for (int r = 0; r < num_rooms; ++r) {
            const uint8_t* rp = rect_ptr + r * 8;
            t.room_rects[static_cast<size_t>(r)] = {
                read_be16(rp), read_be16(rp + 2), read_be16(rp + 4), read_be16(rp + 6)
            };
        }

        const uint8_t* desc_ptr = rect_ptr + static_cast<size_t>(num_rooms) * 8;
        t.area_desc.resize(static_cast<size_t>(num_rooms));
        for (int r = 0; r < num_rooms; ++r) {
            t.area_desc[static_cast<size_t>(r)] = read_cstr(desc_ptr + r * 30, 30);
        }

        offset += stride;
    }
    return true;
}

bool WorldData::load_save(const std::filesystem::path& path, SaveSummary& out, std::string& error) const {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) {
        error = "Failed to open save file: " + path.string();
        return false;
    }
    const auto sz = static_cast<size_t>(f.tellg());
    if (sz < 6) {
        error = "Save file too small";
        return false;
    }
    std::vector<uint8_t> raw(sz);
    f.seekg(0);
    f.read(reinterpret_cast<char*>(raw.data()), static_cast<std::streamsize>(sz));

    out.filename = path.filename().string();
    out.flags[0] = read_le16(raw.data() + 0);
    out.flags[1] = read_le16(raw.data() + 2);
    out.flags[2] = read_le16(raw.data() + 4);
    out.decoded.resize(sz - 6);
    for (size_t i = 6; i < sz; ++i) {
        out.decoded[i - 6] = static_cast<uint8_t>(raw[i] ^ 0x5c);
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
    const int gx = wx / OutdoorSector::kSize;
    const int gy = wy / OutdoorSector::kSize;
    if (wx < 0 || wy < 0) return 50; // water outside border
    const auto* s = sector(gx, gy);
    if (!s) return 50;
    return s->tile_at(wx % OutdoorSector::kSize, wy % OutdoorSector::kSize);
}

} // namespace e3
