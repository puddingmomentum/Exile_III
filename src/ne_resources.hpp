#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace e3 {

struct NeResourceEntry {
    uint16_t type_id = 0;
    uint16_t res_id = 0;
    uint32_t file_offset = 0;
    uint32_t size = 0;
};

// One control of a Win16 DLGTEMPLATE as Exile III uses it. Exile's dialog
// engine treats any control text of the form "A_B" as a code (button,
// picture, ...) rather than display text.
struct DialogItem {
    int16_t x = 0, y = 0, cx = 0, cy = 0;
    uint16_t id = 0;
    uint8_t class_id = 0; // predefined class (0x80 button, 0x81 edit, 0x82 static, ...), 0 if named
    std::string text;
    bool is_code = false; // text matches "<digits>_<digits>"
    int code_a = 0;       // left number of a code
    int code_b = 0;       // right number of a code
};

struct DialogTemplate {
    uint16_t id = 0;
    std::string caption;
    std::vector<DialogItem> items;
    // Concatenated display text (non-code controls), in template order.
    std::string body() const;
};

struct MasterItem {
    int16_t variety = 0;
    uint8_t item_level = 0;
    int8_t bonus = 0;
    int8_t protection = 0;
    uint8_t charges = 0;
    uint8_t graphic_num = 0;
    uint8_t ability = 0;
    uint16_t value = 0;
    std::string full_name;
    std::string short_name;
    std::array<uint8_t, 59> raw59{};
};

struct GameTables {
    std::array<uint16_t, 256> terrain_pic{};     // Data33 (seg 33) + 0x00a0
    std::array<uint8_t, 256> terrain_blocked{};  // Data48 (seg 48) + 0x1c7e
    std::array<int16_t, 6> light_thresholds{};   // Data48 (seg 48) + 0x1d88
    std::array<uint8_t, 200> monst_pic{};        // Data39 (seg 39) + 0x1068
    std::array<uint8_t, 200> monst_x_width{};    // Data39 (seg 39) + 0x1130
    std::array<uint8_t, 200> monst_y_width{};    // Data39 (seg 39) + 0x11f8
    std::array<uint8_t, 200> monst_level{};      // Data39 (seg 39) + 0x0000
    std::array<uint16_t, 200> monst_health{};    // Data39 (seg 39) + 0x00c8
    std::array<uint8_t, 200> monst_armor{};      // Data39 (seg 39) + 0x0258
    std::array<uint8_t, 200> monst_skill{};      // Data39 (seg 39) + 0x0320
    std::array<uint16_t, 200> monst_a1{};        // Data39 (seg 39) + 1200 (100*dice+sides)
    std::array<uint16_t, 200> monst_a2{};        // Data39 (seg 39) + 1600
    std::array<uint16_t, 200> monst_a3{};        // Data39 (seg 39) + 2000
    std::array<uint8_t, 200> monst_speed{};      // Data39 (seg 39) + 0x0af0
    std::array<uint8_t, 200> monst_mu{};         // Data39 (seg 39) + 0x0bb8
    std::array<uint8_t, 200> monst_cl{};         // Data39 (seg 39) + 0x0c80
    std::array<uint8_t, 200> monst_breath{};     // Data39 (seg 39) + 0x0d48
    std::array<uint8_t, 200> monst_poison{};     // Data39 (seg 39) + 0x0e10
    std::array<uint8_t, 200> monst_spec_skill{}; // Data39 (seg 39) + 0x0ed8
    std::array<uint8_t, 200> monst_magic_res{};  // Data39 (seg 39) + 0x12c0 (0=none,1=res,2=imm)
    std::array<uint8_t, 200> monst_fire_res{};   // Data39 (seg 39) + 0x1388
    std::array<uint8_t, 200> monst_cold_res{};   // Data39 (seg 39) + 0x1450
    std::array<uint8_t, 200> monst_poison_res{}; // Data39 (seg 39) + 0x1518
    std::vector<MasterItem> master_items;        // Data38 (seg 38): 415 x 59 bytes

    // Exact Exile III locutils.c rules (Code17.c: FUN_1080_14f9, FUN_1080_1529, FUN_1080_15a1)
    bool is_impassable(uint8_t tile) const { return terrain_blocked[tile] >= 3; }
    bool is_secret_passage(uint8_t tile) const { return terrain_blocked[tile] == 1; }
    bool is_special_floor(uint8_t tile) const { return terrain_blocked[tile] == 2; }
    bool is_solid_wall(uint8_t tile) const { return terrain_blocked[tile] == 5; }

    int obscurity(uint8_t tile) const {
        const uint8_t b = terrain_blocked[tile];
        if (b == 5 || b == 1 || tile == 0x56) return 5;
        if (b < 4) return 0;
        return 1;
    }

    int light_radius(int light_level) const {
        int r = 1;
        for (int i = 0; i < 6; ++i) {
            if (light_thresholds[static_cast<size_t>(i)] < light_level) {
                ++r;
            }
        }
        return r;
    }

    uint8_t monster_pic(uint8_t species) const {
        return species < 200 ? monst_pic[species] : 0;
    }
    int monster_width(uint8_t species) const {
        const uint8_t w = species < 200 ? monst_x_width[species] : 1;
        return w > 0 ? w : 1;
    }
    int monster_height(uint8_t species) const {
        const uint8_t h = species < 200 ? monst_y_width[species] : 1;
        return h > 0 ? h : 1;
    }
    int monster_max_hp(uint8_t species) const {
        const uint16_t hp = species < 200 ? monst_health[species] : 10;
        return hp > 0 ? static_cast<int>(hp) : 10;
    }
    int monster_lvl(uint8_t species) const {
        return species < 200 ? static_cast<int>(monst_level[species]) : 1;
    }
    int monster_arm(uint8_t species) const {
        return species < 200 ? static_cast<int>(monst_armor[species]) : 0;
    }
    int monster_skl(uint8_t species) const {
        return species < 200 ? static_cast<int>(monst_skill[species]) : 1;
    }
};

class NeResources {
public:
    static constexpr uint16_t kRtCursor = 1;
    static constexpr uint16_t kRtIcon = 3;
    static constexpr uint16_t kRtMenu = 4;
    static constexpr uint16_t kRtDialog = 5;
    static constexpr uint16_t kRtString = 6;
    static constexpr uint16_t kRtWave = 100; // Exile III custom sound resource type

    bool load(const std::filesystem::path& exe_path, std::string& error);
    bool load_game_tables(GameTables& tables, std::string& error) const;
    std::vector<uint8_t> read_segment(int seg_1based) const;

    const std::string* get_string(uint16_t id) const;
    std::string get_string_or(uint16_t id, const std::string& fallback = "") const;

    std::vector<uint8_t> read_resource(const NeResourceEntry& entry) const;
    bool read_dialog(uint16_t dialog_id, DialogTemplate& out) const;
    // Dialog button captions, indexed by the B of a button code "A_B".
    // Read from the NUL-separated table at the start of code segment 6.
    bool load_button_labels(std::vector<std::string>& out) const;
    const std::vector<NeResourceEntry>& entries_of_type(uint16_t type_id) const;
    const NeResourceEntry* find_wave(uint16_t res_id) const;

    size_t string_count() const { return strings_.size(); }
    size_t wave_count() const { return entries_of_type(kRtWave).size(); }
    size_t dialog_count() const { return entries_of_type(kRtDialog).size(); }

private:
    struct NeSegmentInfo {
        uint32_t file_offset = 0;
        uint32_t size = 0;
    };

    std::filesystem::path exe_path_;
    std::vector<NeSegmentInfo> segments_;
    std::unordered_map<uint16_t, std::vector<NeResourceEntry>> by_type_;
    std::unordered_map<uint16_t, std::string> strings_;
    std::unordered_map<uint16_t, size_t> wave_index_;
};

} // namespace e3
