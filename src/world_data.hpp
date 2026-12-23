#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace e3 {

struct OutdoorExit {
    uint8_t x = 0;
    uint8_t y = 0;
    uint8_t town_id = 0;
    bool valid = false;
};

struct OutdoorWanderingGroup {
    std::array<uint8_t, 7> monst{};
    std::array<uint8_t, 3> friendly{};
    uint8_t lead_species() const {
        for (uint8_t m : monst) {
            if (m > 0 && m < 200) return m;
        }
        return 0;
    }
};

struct OutdoorSector {
    static constexpr int kSize = 48;
    static constexpr int kGridWidth = 9;
    static constexpr int kGridHeight = 10;
    static constexpr int kSectorCount = kGridWidth * kGridHeight;
    static constexpr size_t kRecordBytes = 3220; // 0xc94

    int grid_x = 0;
    int grid_y = 0;
    std::array<uint8_t, kSize * kSize> terrain{}; // indexed as x * kSize + y
    std::array<std::pair<uint8_t, uint8_t>, 18> special_locs{};
    std::array<uint8_t, 18> special_ids{};
    std::array<OutdoorExit, 8> exits{};
    std::array<std::pair<uint8_t, uint8_t>, 8> sign_locs{};
    std::array<OutdoorWanderingGroup, 4> wandering{};
    std::array<std::pair<uint8_t, uint8_t>, 4> wandering_locs{};
    std::array<OutdoorWanderingGroup, 4> special_groups{}; // @ 2836, 24 bytes each: fights started by specials (FUN_10c0_443a)
    std::array<std::string, 8> area_desc;
    std::string name;

    uint8_t tile_at(int x, int y) const {
        if (x < 0 || x >= kSize || y < 0 || y >= kSize) return 0;
        return terrain[static_cast<size_t>(x * kSize + y)];
    }
    int find_special_id(int x, int y) const {
        for (size_t i = 0; i < 18; ++i) {
            if ((special_locs[i].first != 0 || special_locs[i].second != 0) &&
                special_locs[i].first == x && special_locs[i].second == y) {
                return static_cast<int>(special_ids[i]);
            }
        }
        return -1;
    }
};

struct TownRect {
    int16_t left = 0;
    int16_t top = 0;
    int16_t right = 0;
    int16_t bottom = 0;
};

struct TownCreature {
    uint8_t species = 0;
    uint8_t attitude = 0; // 0 = friendly/docile, 1 = hostile, 2 = friendly
    uint8_t x = 0;
    uint8_t y = 0;
    uint8_t mobile = 0;
    uint8_t facial_pic = 0;
    uint16_t personality = 0;
    int hp = 10;
    int max_hp = 10;
    int poison = 0;
    int slow = 0;
    int asleep = 0;
    int fear = 0;
    // Monster record + 6 / + 8 (creature + 0xd / + 0xf): spell points, -1 until
    // set from the species (FUN_1090_0000: level x 8, x 16 from species 0xb1,
    // for a caster). Record + 0x22: status[15] as a PC's (1 bless, 3 haste or
    // slow, 6 webs, 9 dumbfounded, 10 Martyr's Shield); the engine's own poison,
    // slow and asleep fields above are kept apart.
    int sp = -1;
    int max_sp = -1;
    std::array<int16_t, 15> status{};
    // Record + 0x1c / + 0x1e: morale and its maximum (level x 10, plus
    // (level - 20) x 10 from level 20); -1 until set.
    int morale = 0;
    int max_morale = -1;
    uint8_t act = 1;      // creature + 0: 1 waiting, 2 roused (active == false is the EXE's 0)
    int target = 6;       // DS 0x6e2c: 0..5 a PC, 6 none, 100 + i creature i
    uint8_t wander_x = 0; // DS 0x6cb2: where it wanders to (x 0: nowhere)
    uint8_t wander_y = 0;
    int save_slot = -1; // index 0..59 in current_town_type if loaded from .SAV
    // Creature-start bytes 8 and 9 (record + 0x56/0x57 in a save). Group 200..204
    // starts hidden until a special calls FUN_1090_4053; otherwise, if group or
    // kill_flag is set and kill_flag < 10, killing it sets stuff_done[group][kill_flag].
    int start_idx = -1; // creature slot 0..59 in the town record (the EXE's creature index)
    uint16_t summoned = 0; // creature_data_type + 0x4c (0=normal, 1..99=temp summon, >=100=perm)
    uint8_t group = 0;
    uint8_t kill_flag = 0;
    uint8_t time_flag = 0;     // creature-start byte 5: when the creature is present (see Engine::apply_creature_start_rules)
    uint8_t alt_species = 0;   // byte 6: what time flag 3 turns it into
    int16_t monster_time = 0;  // bytes 10..11: event day % 1000, event index / 1000
    bool active = true;
};

struct PresetItem {
    uint8_t x = 0;
    uint8_t y = 0;
    int16_t item_code = 0;
    uint8_t charges = 0;
    uint8_t always = 0;
    uint8_t property = 0;
    uint8_t contained = 0;
    int16_t amount = -1; // preset + 4: gold/food amount (item word 2..3), else ignored here
};

struct Town {
    static constexpr int kStandardCount = 120;
    static constexpr size_t kHeaderBytes = 1058;
    static constexpr size_t kLargeBytes = 6962;  // 0..39  (64x64)
    static constexpr size_t kMediumBytes = 4590; // 40..79 (48x48)
    static constexpr size_t kSmallBytes = 2782;  // 80..119 (32x32)

    int id = 0;
    int size = 64; // 64, 48, or 32
    int16_t lighting_type = 0; // 0 = lit, >0 = dark
    int16_t chop_time = 0;  // header + 0: the town is "chopped" once FUN_10d0_54b8(chop_time, chop_key) holds (0 = never)
    int16_t chop_key = 0;   // header + 2
    int16_t max_kills = 0;  // header + 0x34e: kills that empty the town (DS 1160:0352)
    std::array<std::array<uint8_t, 4>, 4> wandering{};          // @ 0x04 in TOWN.DAT header
    std::array<std::pair<uint8_t, uint8_t>, 4> wandering_locs{};// @ 0x14 in TOWN.DAT header
    std::array<std::pair<uint8_t, uint8_t>, 40> special_locs{}; // @ 0x1c in TOWN.DAT header
    std::array<uint8_t, 40> special_ids{};                      // @ 0x6c in TOWN.DAT header
    std::array<std::pair<uint8_t, uint8_t>, 12> sign_locs{};    // @ 0x94 in TOWN.DAT header
    std::array<std::pair<uint8_t, uint8_t>, 4> start_locs{}; // N, E, S, W
    TownRect in_town_rect{};
    std::vector<uint8_t> terrain; // size * size, indexed as x * size + y
    std::vector<TownRect> room_rects;
    std::vector<std::string> area_desc;
    std::vector<TownCreature> creatures;
    std::vector<PresetItem> preset_items;
    struct PresetField { uint8_t x, y; int16_t kind; };
    std::vector<PresetField> preset_fields; // header + 0x352: 3 web, 4 crate, 5 barrel, 6 fire / 7 force barrier, 8 quickfire
    std::vector<uint8_t> lighting_bits; // (size / 8) * size bytes

    uint8_t tile_at(int x, int y) const {
        if (x < 0 || x >= size || y < 0 || y >= size) return 0;
        return terrain[static_cast<size_t>(x * size + y)];
    }

    bool is_lit_permanently(int x, int y) const {
        if (lighting_type == 0) return true;
        if (x < 0 || x >= size || y < 0 || y >= size) return false;
        const size_t idx = static_cast<size_t>((x / 8) * size + y);
        if (idx >= lighting_bits.size()) return false;
        return (lighting_bits[idx] & (1u << (x % 8))) != 0;
    }

    bool is_out_of_bounds(int x, int y) const {
        return !(in_town_rect.left < x && x < in_town_rect.right &&
                 in_town_rect.top < y && y < in_town_rect.bottom);
    }

    std::string display_name() const;
    std::string room_name_at(int x, int y) const;
    int find_sign_index(int x, int y) const;
    int find_special_id(int x, int y) const;
};

struct PcItem {
    int16_t variety = 0;
    uint8_t item_level = 0;
    int8_t bonus = 0;
    int8_t protection = 0;
    uint8_t charges = 0;
    uint8_t graphic_num = 0;
    uint8_t ability = 0;
    uint8_t weight = 0;
    uint16_t value = 0;
    uint8_t x = 0; // town ground coord
    uint8_t y = 0;
    int slot_index = -1; // 0..23 in PC inventory, or 0..114 in town_item_list
    std::string full_name;
    std::string short_name;
    bool equipped = false;
    bool contained = false;
    bool property = false;
    bool identified = true;
    bool cursed = false;
    std::array<uint8_t, 63> raw{}; // exact 63-byte item_record_type for lossless write-back

    std::string display_name() const {
        std::string base = identified ? (full_name.empty() ? short_name : full_name)
                                      : ((short_name.empty() ? full_name : short_name) + " (?)");
        if (cursed && identified) base += " [C]";
        return base;
    }
};

// Decodes a 63-byte item_record_type (PC inventories, town items, shop stock).
PcItem decode_item_record(const uint8_t* ip);
// Writes identified / property / contained and the ability byte back into a record.
void write_item_flags(std::array<uint8_t, 63>& ir, const PcItem& it);
// True for the ability codes that make an item cursed (14, 95).
bool item_ability_cursed(int ability);

struct PcRecord {
    int16_t main_status = 0; // 1 = alive
    std::string name;
    std::array<int16_t, 19> skills{};
    int16_t max_health = 0;
    int16_t cur_health = 0;
    int16_t max_sp = 0;
    int16_t cur_sp = 0;
    int16_t experience = 0;
    int16_t skill_pts = 0;
    int16_t level = 0;
    std::array<int16_t, 15> status{}; // @ 96..125 (1=bless, 2=poison, 3=haste/slow, 11=asleep)
    int16_t which_graphic = 0;
    int16_t race = 0; // 0=Human, 1=Nephilim, 2=Slithzerikai
    int16_t weap_poisoned = 24; // @ 0x6fc: inventory slot whose blade is poisoned (status 0)
    std::array<uint8_t, 62> mage_spells{};
    std::array<uint8_t, 62> priest_spells{};
    std::array<uint8_t, 16> traits{}; // @ 0x70c..0x71b, numbered from 1 (1 Toughness, 2 Magically Apt, 3 Ambidextrous, 4 Nimble Fingers, 5 Cave Lore, 6 Woodsman, 10 Recuperation, 13 Frail, 14 Chronic Disease)
    std::vector<PcItem> items;
};

struct VehicleRecord {
    uint8_t loc_x = 0;
    uint8_t loc_y = 0;
    uint8_t in_sec_x = 0;
    uint8_t in_sec_y = 0;
    uint8_t sec_x = 0;
    uint8_t sec_y = 0;
    int16_t which_town = 200; // 200 = outdoors, <200 = town id
    uint8_t exists = 0;
    uint8_t property = 0;

    int world_x() const { return static_cast<int>(sec_x) * OutdoorSector::kSize + static_cast<int>(in_sec_x); }
    int world_y() const { return static_cast<int>(sec_y) * OutdoorSector::kSize + static_cast<int>(in_sec_y); }
};

struct OutdoorCreature {
    uint8_t exists = 0;
    int16_t direction = 0;
    std::array<uint8_t, 7> monst{};
    std::array<uint8_t, 3> friendly{};
    int world_x = 0;
    int world_y = 0;
    std::array<uint8_t, 24> raw_what{};

    uint8_t lead_species() const {
        for (uint8_t m : monst) {
            if (m > 0 && m < 200) return m;
        }
        return 0;
    }
};

struct SaveGame {
    static constexpr size_t kExpectedBytes = 210745;
    static constexpr uint16_t kFlagInTown = 0x053e;
    static constexpr uint16_t kFlagOutdoors = 0x169e;
    // misc_i of the current town: written after the stored items, the 0x9100 +
    // 0x6540 block and the 0x1000 block from DS:5cb1 (save writer in Code9).
    static constexpr size_t kMiscOffset = 183609;

    std::string filename;
    std::filesystem::path path;
    std::array<uint16_t, 3> flags{};

    bool in_town = false;
    uint32_t age = 0;
    uint32_t gold = 0;
    uint32_t food = 0;
    int16_t light_level = 0;

    uint8_t out_c_x = 0;
    uint8_t out_c_y = 0;
    uint8_t p_loc_x = 0;
    uint8_t p_loc_y = 0;

    std::array<uint8_t, 60> spec_items{};       // party + 0x0c + 2k (60 16-bit special item counts)
    std::array<uint8_t, 300 * 10> stuff_done{}; // party + 0x84
    std::array<VehicleRecord, 30> boats{};      // party + 0x12ea
    int16_t in_boat = 0;                        // party + 0x6a66 (0 = none)
    std::array<VehicleRecord, 30> horses{};     // party + 0x6a68
    int16_t in_horse = 0;                       // party + 0x6b94 (0 = none)
    std::array<OutdoorCreature, 10> out_creatures{}; // party + 0x6b96 (31B each)
    std::array<uint8_t, 96 * 96> out_explored{};     // out_info @ kPcBase + 6*kPcLen (0x2400 bytes)
    // Remembered towns: creature_save[i].which_town @ party + 0x29a6 + i * 0x1594,
    // next slot @ party + 0x831c, setup[4][64][64] after the party record, and
    // the current town's misc_i at kMiscOffset (see specials::TownMemory).
    std::array<uint8_t, 0x8525> party_record{}; // decoded party record (XOR 0x5c removed)
    std::array<int16_t, 4> remembered_towns{200, 200, 200, 200};
    int16_t remembered_next = 0;
    std::array<uint8_t, 4 * 64 * 64> town_setup{};
    std::array<uint8_t, 64 * 64> town_misc{};

    int16_t town_num = 0;
    uint8_t town_x = 0;
    uint8_t town_y = 0;
    std::vector<TownCreature> town_monsters;
    std::vector<PcItem> town_items;

    std::array<PcRecord, 6> pcs{};
    std::vector<uint8_t> raw_bytes; // Original binary for lossless 100%-compatible write-back

    int day() const { return static_cast<int>(age / 3700u) + 1; }
    int world_out_x() const { return static_cast<int>(out_c_x) * OutdoorSector::kSize + static_cast<int>(p_loc_x); }
    int world_out_y() const { return static_cast<int>(out_c_y) * OutdoorSector::kSize + static_cast<int>(p_loc_y); }
};

class WorldData {
public:
    bool load_outdoors(const std::filesystem::path& path, std::string& error);
    bool load_towns(const std::filesystem::path& path, std::string& error);
    bool load_save(const std::filesystem::path& path, SaveGame& out, std::string& error) const;
    bool write_save(const SaveGame& sg, const std::filesystem::path& dest_path, std::string& error) const;

    const OutdoorSector* sector(int gx, int gy) const;
    const Town* town(int id) const;

    uint8_t world_outdoor_tile(int wx, int wy) const;
    void set_world_outdoor_tile(int wx, int wy, uint8_t t); // for this session only (not saved)
    std::optional<int> find_outdoor_entrance(int wx, int wy) const;
    std::optional<std::pair<int, int>> find_entrance_for_town(int town_id) const;
    size_t total_outdoor_exits() const;

    size_t sector_count() const { return sectors_.size(); }
    size_t town_count() const { return towns_.size(); }

private:
    std::vector<OutdoorSector> sectors_;
    std::vector<Town> towns_;
};

std::filesystem::path find_file_ci(const std::filesystem::path& dir, const std::string& name);

} // namespace e3
