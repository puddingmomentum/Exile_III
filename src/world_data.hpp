#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace e3 {

struct OutdoorSector {
    static constexpr int kSize = 48;
    static constexpr int kGridWidth = 9;
    static constexpr int kGridHeight = 10;
    static constexpr int kSectorCount = kGridWidth * kGridHeight;
    static constexpr size_t kRecordBytes = 3220; // 0xc94

    int grid_x = 0;
    int grid_y = 0;
    std::array<uint8_t, kSize * kSize> terrain{}; // indexed as x * kSize + y
    std::array<std::string, 8> area_desc;
    std::string name;

    uint8_t tile_at(int x, int y) const {
        if (x < 0 || x >= kSize || y < 0 || y >= kSize) return 0;
        return terrain[static_cast<size_t>(x * kSize + y)];
    }
};

struct TownRect {
    int16_t top = 0;
    int16_t left = 0;
    int16_t bottom = 0;
    int16_t right = 0;
};

struct Town {
    static constexpr int kStandardCount = 120;
    static constexpr size_t kHeaderBytes = 1058;
    static constexpr size_t kLargeBytes = 6962;  // 0..39  (64x64)
    static constexpr size_t kMediumBytes = 4590; // 40..79 (48x48)
    static constexpr size_t kSmallBytes = 2782;  // 80..119 (32x32)

    int id = 0;
    int size = 64; // 64, 48, or 32
    std::vector<uint8_t> terrain; // size * size, indexed as x * size + y
    std::vector<TownRect> room_rects;
    std::vector<std::string> area_desc;

    uint8_t tile_at(int x, int y) const {
        if (x < 0 || x >= size || y < 0 || y >= size) return 0;
        return terrain[static_cast<size_t>(x * size + y)];
    }

    std::string display_name() const;
};

struct SaveSummary {
    static constexpr size_t kExpectedBytes = 210745;
    std::string filename;
    std::array<uint16_t, 3> flags{};
    std::vector<uint8_t> decoded; // XOR 0x5c applied to bytes [6..]
    bool in_town() const { return flags[0] == 0x169e || flags[0] == 0x053e; }
};

class WorldData {
public:
    bool load_outdoors(const std::filesystem::path& path, std::string& error);
    bool load_towns(const std::filesystem::path& path, std::string& error);
    bool load_save(const std::filesystem::path& path, SaveSummary& out, std::string& error) const;

    const OutdoorSector* sector(int gx, int gy) const;
    const Town* town(int id) const;

    uint8_t world_outdoor_tile(int wx, int wy) const;

    size_t sector_count() const { return sectors_.size(); }
    size_t town_count() const { return towns_.size(); }

private:
    std::vector<OutdoorSector> sectors_;
    std::vector<Town> towns_;
};

std::filesystem::path find_file_ci(const std::filesystem::path& dir, const std::string& name);

} // namespace e3
