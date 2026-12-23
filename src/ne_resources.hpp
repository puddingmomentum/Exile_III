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
    uint8_t charges = 0;      // byte 7 (byte 6 is the metal tier)
    uint8_t graphic_num = 0;
    uint8_t ability = 0;
    uint16_t value = 0;
    std::string full_name;
    std::string short_name;
    std::array<uint8_t, 59> raw59{};
};

// A food item sold by type 4 shops (63-byte item records in Data33).
struct FoodOffer {
    std::string name;
    int food = 0;       // byte 2 (item level): food added
    int value = 0;      // bytes 13..14
    uint8_t graphic_num = 0;
};

struct GameTables {
    std::vector<int16_t> shop_items;            // Data33 + 0x02a0: master items for shops of types 0..2 (FUN_1020_0ebe)
    std::vector<FoodOffer> shop_food;           // Data33 + 0x1652: type 4 shops, 63 bytes each
    std::array<int32_t, 7> shop_price_mult{};   // Data48 + 0x0a90: price = cost * mult[level] / 10
    // Random item generator (FUN_1070_4025 and its pickers in Code14), all in Data48.
    std::array<int16_t, 48> item_gen_kind{};     // + 0x1c02: picker (1..14) by get_ran(0..41) (+3 at level 3, +6 at level 4)
    std::array<int16_t, 10> restock_level{};     // + 0x1c62: treasure level of each of a merchant list's 10 slots (FUN_1070_41a4)
    std::array<int16_t, 16> item_gen_t5{};       // + 0x1852: picker 5 (FUN_1068_0258)
    std::array<int16_t, 16> item_gen_t13{};      // + 0x1872: picker 13 (FUN_1068_02b9)
    std::array<int16_t, 15> item_gen_t14{};      // + 0x1892: picker 14 (FUN_1068_0327)
    std::array<int16_t, 17> item_gen_t7{};       // + 0x18b0: picker 7 (FUN_1068_03f7)
    std::array<int16_t, 23> item_gen_t8{};       // + 0x18d2: picker 8 (FUN_1068_04d6)
    std::array<int16_t, 15> item_gen_t10{};      // + 0x1900: picker 10 (FUN_1068_072c)
    std::array<int16_t, 24> item_gen_t11{};      // + 0x191e: picker 11 (FUN_1068_0817)
    std::array<int16_t, 40> job_dest_town{};     // Data33 + 0x0000: job destinations (town; < 0 = none) for FUN_1008_3c91
    std::array<uint16_t, 40> job_dest_sector{};  // Data33 + 0x0050: their sectors (x low byte, y high byte)
    std::array<uint16_t, 6> job_board_sector{};  // Data48 + 0x02ae: the six job boards' sectors
    std::array<uint8_t, 38> mage_shop_spell{};   // Data48 + 0x2049: spell sold at mage shop index i (FUN_1098_9084)
    std::array<int16_t, 38> mage_shop_cost{};    // Data48 + 0x2070
    std::array<uint8_t, 39> priest_shop_spell{}; // Data48 + 0x21e2 (FUN_1098_92f9)
    std::array<int16_t, 39> priest_shop_cost{};  // Data48 + 0x2194
    std::array<int16_t, 17> alchemy_cost{};      // Data48 + 0x22e6: recipe i (FUN_1098_94de)
    std::vector<std::string> alchemy_names;      // Code20 + 0x93b0: the 17 recipe names, one after another
    // Brewing (FUN_10b0_88f4 / FUN_10b0_8d45): Data48 words per recipe.
    std::array<int16_t, 17> alchemy_ingredient1{}; // + 0x30ba: item ability (byte 10) of the first herb
    std::array<int16_t, 17> alchemy_ingredient2{}; // + 0x30dc: second herb, 0 = none
    std::array<int16_t, 17> alchemy_skill{};       // + 0x30fe: Alchemy needed (copy at + 0x316a for the dialog)
    std::array<int16_t, 20> alchemy_fail{};        // + 0x3120: failure chance (of 0..100) by skill - needed
    std::array<int16_t, 17> alchemy_product{};     // + 0x3148: master item made
    std::array<int16_t, 9> healer_prices{};        // Data48 + 0x0a7e: healer service base prices (700..708)
    std::array<int16_t, 30> treasure_item_level{}; // Data48 + 0x1a98: FUN_1070_3afb [5][6] item levels
    std::array<int16_t, 30> treasure_item_chance{};// Data48 + 0x1ad4: FUN_1070_3afb [5][6] drop chances
    std::array<int16_t, 21> id_odds{};             // Data48 + 0x1b10: FUN_1070_3afb Item Lore auto-ID %
    std::array<int16_t, 50> treasure_val_mult{};   // Data48 + 0x1b3a: FUN_1070_3afb [5][10] value mult
    std::array<int16_t, 50> treasure_val_base{};   // Data48 + 0x1b9e: FUN_1070_3afb [5][10] value base
    std::array<int16_t, 21> stat_bonus{};          // Data48 + 0x24c8: FUN_10b0_87af stat bonus table (0..20)
    std::array<std::pair<uint8_t, uint8_t>, 5> slime_craters{}; // Data48 + 0x089c: town 23 blast targets
    std::array<int16_t, 21> skill_chance{};        // Data32 + 0: chance by skill 0..20 (Defence, Luck rolls in FUN_10b0_9676/9e2d)
    std::array<uint8_t, 81> blast_pattern{};       // Data32 + 0x0736: 9x9 grid holding a 3x3 square, FUN_1018_99f2's pattern
    uint16_t item_loc_word = 0;                  // + 0x194e: bytes 21..22 of a converted master item (FUN_1068_0886)
    std::array<uint16_t, 256> terrain_pic{};     // Data33 (seg 33) + 0x00a0
    std::array<uint8_t, 256> terrain_blocked{};  // Data48 (seg 48) + 0x1c7e
    std::array<int16_t, 6> light_thresholds{};   // Data48 (seg 48) + 0x1d88
    std::array<uint8_t, 200> monst_pic{};        // Data39 (seg 39) + 0x1068
    std::array<uint8_t, 200> monst_x_width{};    // Data39 (seg 39) + 0x1130
    std::array<uint8_t, 200> monst_y_width{};    // Data39 (seg 39) + 0x11f8
    std::vector<uint8_t> data39;                 // Data39 (seg 39) raw: monster columns for FUN_1090_0000
    std::array<uint8_t, 200> monst_level{};      // Data39 (seg 39) + 0x0000
    std::array<uint16_t, 200> monst_health{};    // Data39 (seg 39) + 0x00c8
    std::array<uint8_t, 200> monst_armor{};      // Data39 (seg 39) + 0x0258
    std::array<uint8_t, 200> monst_skill{};      // Data39 (seg 39) + 0x0320
    std::array<uint16_t, 200> monst_a1{};        // Data39 (seg 39) + 0x3e8: get_ran(a / 100 + 1, 1, a % 100)
    std::array<uint16_t, 200> monst_a2{};        // Data39 (seg 39) + 0x578
    std::array<uint16_t, 200> monst_a3{};        // Data39 (seg 39) + 0x708
    std::array<uint8_t, 200> monst_speed{};      // Data39 (seg 39) + 0x0af0
    std::array<uint8_t, 200> monst_mu{};         // Data39 (seg 39) + 0x0bb8
    std::array<uint8_t, 200> monst_cl{};         // Data39 (seg 39) + 0x0c80
    std::array<uint8_t, 200> monst_breath{};     // Data39 (seg 39) + 0x0d48
    std::array<uint8_t, 200> monst_poison{};     // Data39 (seg 39) + 0x0e10
    std::array<uint8_t, 200> monst_ability{};    // Data39 (seg 39) + 0x0fa0 (monster record + 0x1b)
    std::array<int16_t, 40> ranged_range{};      // Data32 + 0x66: range of special ability a (0 = not ranged)
    std::array<int16_t, 40> ranged_chance{};     // Data32 + 0xb6: used if get_ran(1, 1, 8) < this
    std::array<int16_t, 40> missile_dice{};      // Data48 + 0x81c: missile damage get_ran(n, 1, 7)
    std::array<int16_t, 3> breath_kind{};        // Data48 + 0x86c: damage kind of breath type (fire, cold, magic)
    std::array<int16_t, 3> breath_missile{};     // Data48 + 0x872: missile graphic of breath type
    std::array<int16_t, 14> breath_dice{};       // Data48 + 0x878: breath get_ran(n + 2, 1, 8)
    std::array<uint8_t, 81> gorgon_pattern{};    // Data32 + 0x7da: 9x9 pattern of ability 32's cloud
    std::array<uint8_t, 81> single_pattern{};    // Data32 + 0x640: 9x9 pattern, centre square only
    std::array<uint8_t, 81> ring_pattern{};      // Data32 + 0x788: 9x9 pattern, the 8 squares round the centre
    // Monster spells (FUN_1018_7a51 mage, FUN_1018_888e priest), by caster level row 0..6.
    std::array<int16_t, 7 * 18> monster_mage_pick{};    // Data32 + 0x3f6: 18 picks a row
    std::array<int16_t, 7 * 4> monster_mage_special{};  // Data32 + 0x4f2: slowed, outnumbered, many foes, hurt
    std::array<int16_t, 7 * 10> monster_priest_pick{};  // Data32 + 0x52a: 10 picks a row
    std::array<int16_t, 7 * 4> monster_priest_special{};// Data32 + 0x5b6: slowed, outnumbered, (unused), hurt
    std::array<int16_t, 28> monster_mage_cost{};        // Data48 + 0x642: SP of mage spell 1..27
    std::array<int16_t, 28> monster_mage_area{};        // Data48 + 0x678: > 0: cast at a square
    std::array<int16_t, 27> monster_priest_cost{};      // Data48 + 0x6ae
    std::array<int16_t, 27> monster_priest_area{};      // Data48 + 0x6e2
    std::array<uint8_t, 5> summon_beast{};              // Data48 + 0x770: Summon Beast species
    std::array<uint8_t, 20> summon_weak{};              // Data48 + 0x775: Weak Summoning
    std::array<uint8_t, 16> summon_normal{};            // Data48 + 0x789: Summoning
    std::array<uint8_t, 16> summon_major{};             // Data48 + 0x799: Major Summoning
    std::array<int16_t, 62> pc_priest_cost{};           // Data48 + 0x25ea: SP of priest spell 0..61 (FUN_10b0_4937)
    std::array<int16_t, 62> pc_mage_cost{};
    std::array<int16_t, 62> pc_priest_range{};          // Data32 + 0x29e (0x1d6 + 2 x (100 + n)): range of priest combat spell n
    std::array<int16_t, 124> pc_spell_target{};         // Data31 + 0xf8 (mage n) / + 0x174 (priest 62 + n): 0 no PC, 1 a living PC, 2 a fallen one too
    std::array<int16_t, 124> pc_spell_type{};           // Data31 + 0: how FUN_1018_b234 casts mage spell n (n) / priest spell n (62 + n): 0 at once, 1 untargeted, 2 one target, 3 several
    std::array<uint8_t, 81> spray_pattern{};            // Data32 + 0x692: centre and its 4 neighbours
    std::array<uint8_t, 81> pair_pattern{};             // Data32 + 0x6e4: a 2x2 square from the centre
    std::array<std::pair<uint8_t, uint8_t>, 16> town32_barriers{}; // Data41 + 0x190: the magic barriers Dispel Barrier breaks in town 32
    std::array<uint8_t, 81> circle_pattern{};           // Data48 + 0x8a6: Protective Circle's rings (field codes 4, 8, 9, 6)
    std::array<uint8_t, 81> disc_pattern{};             // Data32 + 0x82c: a 7x7 disc
    std::array<std::array<uint8_t, 81>, 8> wall_patterns{}; // Data32 + 0x87e + r * 0x51: a wall in 8 turns (DS 0x63e)
    std::array<int16_t, 62> pc_mage_range{};            // Data32 + 0x1fe: range of mage combat spell 0..61
    std::array<uint8_t, 5> pc_summon_beast{};           // Data48 + 0x3072: Summon Beast species
    std::array<uint8_t, 20> pc_summon_weak{};           // Data48 + 0x3077: Weak Summoning
    std::array<uint8_t, 16> pc_summon_normal{};         // Data48 + 0x308b: Summoning
    std::array<uint8_t, 16> pc_summon_major{};          // Data48 + 0x309b: Major Summoning
    std::array<int16_t, 21> monster_sleep_chance{};     // Data48 + 0x1dd0: by level / 2, FUN_1090_3a64
    std::vector<std::string> monster_mage_names;        // DS 0x3368 -> Code27 + 0: mage spells 1..27 (index 0 unused)
    std::vector<std::string> monster_priest_names;      // DS 0x33d4 -> Code27 + 279: priest spells 1..26
    std::array<uint8_t, 200> monst_treasure{};   // Data39 (seg 39) + 0x0ed8 (0..4, creature +0x21)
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
