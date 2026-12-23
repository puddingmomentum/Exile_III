#pragma once

#include "assets.hpp"
#include "exe_task.hpp"
#include "ne_resources.hpp"
#include "specials.hpp"
#include "world_data.hpp"

#include <SDL.h>

#include <deque>
#include <functional>
#include <optional>
#include <random>
#include <string>
#include <unordered_set>
#include <vector>

namespace e3 {

enum class GameMode {
    Title,
    PartyCreate,
    Outdoors,
    Town,
};

struct TalkTopic {
    std::string keyword;
    std::string response;
    int node_type = 0; // 0=text, 1=if_sdf, 2=set_sdf, 3=inn, 5..22=shops/services, 100..170=quests
    int extra1 = 0;    // gold cost / tier / sdf_row
    SDL_Rect hit_rect{};
    std::string key1;
    std::string key2;
    std::string resp2;
    int extra2 = 0;    // sdf_col
};

struct TalkState {
    bool active = false;
    uint16_t personality = 0;
    uint8_t species = 0;
    uint8_t facial_pic = 0;
    std::string title;
    std::string body;
    std::vector<TalkTopic> topics;
    std::vector<TalkTopic> all_topics;
    bool ask_mode = false;
    std::string ask_input;
    SDL_Rect ask_rect{};
    int creature_idx = -1; // index in active_creatures_ of the person talked to
};

struct PopupState {
    bool active = false;
    std::string title;
    std::string body;
    std::string yes_label;
    std::string no_label;
    std::function<void(bool)> on_choice;
};

struct PendingPopup {
    std::string title;
    std::string body;
    std::string yes_label;
    std::string no_label;
    std::function<void(bool)> on_choice;
};

struct ContainerState {
    bool active = false;
    int x = 0;
    int y = 0;
    std::string title;
    std::vector<size_t> item_indices;
    std::vector<SDL_Rect> hit_rects;
};

struct OutdoorEncounterState {
    bool active = false;
    int group_idx = -1;
    int return_x = 0;
    int return_y = 0;
    std::string title;
};

struct ShopState {
    bool active = false;
    bool selling = false;
    std::string title;
    std::vector<PcItem> stock; // real items from Data38 (buy) or pointer indices (sell)
    std::vector<uint32_t> prices; // EXE shops: price of each stock entry (else the item's value)
    std::vector<int> food;        // EXE food shops: food each entry adds (0 = an item)
    std::vector<int> recipe;      // EXE alchemy shops: recipe each entry teaches (-1 = none)
    std::vector<int> healer_code; // EXE healer shops (type 3): service 700..708 (0 = none)
    std::vector<int> merchant_slot; // types 5..9: party record offset of the entry's item (-1 otherwise)
    int exe_type = -1;            // EXE shop type (3 = healer rebuilds per PC)
    int exe_level = 0;            // original shop level before plague markup
    std::vector<SDL_Rect> hit_rects;
    int scroll = 0;
};

struct CharSheetState {
    bool active = false;
    std::array<SDL_Rect, 19> plus_rects{};
};

struct CombatPc {
    int x = 0;
    int y = 0;
    int ap = 0;
    bool facing_left = false;
    bool placed = false;
};

struct FloorField {
    int x = 0;
    int y = 0;
    int row = 0;   // FIELDS.BMP row
    int col = 0;   // FIELDS.BMP col
    int turns = 12; // -1 = permanent (e.g. blood/scorch)
    int kind = 0;  // 0=cosmetic, 1=web, 2=fire_wall, 3=force_wall
};

enum class TargetMode {
    None,
    Enemy,
    Tile,
    AoE3,
};

struct SpellDef {
    int id = 0;          // 0..61 index into RT_STRING (2101+2*id or 2401+2*id)
    bool is_priest = false;
    int sp_cost = 1;
    int min_skill = 1;
    TargetMode target_mode = TargetMode::None;
    std::string name;
    std::string short_desc;
    SDL_Rect hit_rect{};
};

struct SpellBookState {
    bool active = false;
    bool priest_tab = false;
    int scroll = 0;
    std::vector<SpellDef> mage_spells;
    std::vector<SpellDef> priest_spells;
    std::vector<SpellDef> shown_spells; // filtered for selected PC
};

struct TargetState {
    bool active = false;
    int x = 0;
    int y = 0;
    int range = 6;
    int aoe_radius = 0;
    SpellDef pending_spell;
    // The EXE's pickers (FUN_1018_c3d1 / c5b3, phase 3a-ii).
    bool exe = false;
    bool exe_multi = false;   // Data31 type 3: several targets
    bool exe_square = false;  // FUN_10b0_6032's square spells (DS 0x3d50 = 3)
    bool exe_wall = false;    // a wall that turns with space (DS 0x63e)
    int exe_spell = 0;        // mage n, priest 100 + n
    int exe_caster = 0;
    int exe_left = 0;         // targets still to choose (DS 0x3dfe)
    int exe_rotation = 0;
    std::array<std::pair<int, int>, 8> exe_slots{{{-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}}}; // DS 0x6db0
    std::array<uint8_t, 81> exe_pattern{}; // DS 0x6dda
};

// The "Known Alchemy" dialog (FUN_10b0_8d45): all 17 recipes, one row each.
struct AlchemyState {
    bool active = false;
    std::vector<SDL_Rect> hit_rects; // row i = recipe i
};

struct SaveMenuState {
    bool active = false;
    bool saving = false; // false = load, true = save
    std::vector<SDL_Rect> hit_rects;
};

struct SpellShopState {
    bool active = false;
    bool priest = false;
    std::string title;
    std::vector<SpellDef> offers;
    std::vector<int> prices;
    bool exe = false;             // stocked by FUN_1020_0ebe (types 10, 11)
    std::vector<SDL_Rect> hit_rects;
    int scroll = 0;
};

struct PartyCreatePc {
    std::string name;
    int race = 0;   // 0=Human, 1=Nephilim, 2=Slith
    int preset = 0; // 0=Fighter, 1=Archer, 2=Rogue, 3=Mage, 4=Priest
    int graphic = 0;
    int trait = 0;  // 0=None, 1=Toughness, 2=Ambidextrous, 3=Magically Apt, 4=Nimble Fingers, 5=Cave Lore, 6=Recuperation
};

struct PartyCreateState {
    int selected = 0;
    std::array<PartyCreatePc, 6> pcs{};
    std::array<SDL_Rect, 6> row_rects{};
    SDL_Rect race_rect{};
    SDL_Rect preset_rect{};
    SDL_Rect trait_rect{};
    SDL_Rect prev_pic_rect{};
    SDL_Rect next_pic_rect{};
    SDL_Rect start_rect{};
    SDL_Rect back_rect{};
};

struct SettingsState {
    bool active = false;
    int sfx_volume = 96; // 0..128
    SDL_Rect mute_rect{};
    SDL_Rect vol_down_rect{};
    SDL_Rect vol_up_rect{};
    SDL_Rect fs_rect{};
    SDL_Rect los_rect{};
    SDL_Rect noclip_rect{};
    SDL_Rect help_rect{};
};

struct SpecPanelState {
    bool active = false;
    std::vector<int> owned_ids;
    std::vector<SDL_Rect> hit_rects;
    int scroll = 0;
};

// The job board dialog (FUN_1008_40cb, dialog 0x3bf): the four offers of one board.
struct JobBoardState {
    bool active = false;
    int board = 0;
    std::array<SDL_Rect, 4> take_rects{};
};

struct ItemInfoState {
    bool active = false;
    size_t item_idx = 0;
    std::array<SDL_Rect, 6> give_rects{};
    SDL_Rect use_rect{};
    SDL_Rect id_rect{};
    SDL_Rect drop_rect{};
    SDL_Rect enchant_rect{};
};

struct FloatingText {
    double x = 0;
    double y = 0;
    std::string text;
    SDL_Color color{255, 255, 255, 255};
    uint32_t start_ms = 0;
    uint32_t duration_ms = 850;
};

struct ActiveVfx {
    double x0 = 0, y0 = 0; // map coords
    double x1 = 0, y1 = 0;
    int row = 2;           // MISSILES.BMP row
    int dir = 0;           // 0..7 direction or animated frame
    int burst_row = -1;    // optional burst row at destination
    bool is_burst = false;
    uint32_t start_ms = 0;
    uint32_t duration_ms = 220;

    // Optional deferred impact applied when projectile reaches target
    int attacker_idx = -1;
    int target_idx = -1;
    int damage = 0;
    bool is_miss = false;
    int impact_sfx = -1;
    std::string verb;
    std::string miss_msg;
};

struct Config {
    std::filesystem::path data_dir = "EXILE3";
    std::filesystem::path save_file;
    std::filesystem::path screenshot_file;
    std::filesystem::path test_save_out;
    bool open_adjacent_talk = false;
    bool open_spellbook = false;
    bool open_sign_demo = false;
    bool open_combat = false;
    bool open_charsheet = false;
    bool open_shop_demo = false;
    bool open_new_party = false;
    bool headless_check = false;
    int start_town = -1;
    int start_out_x = 428;
    int start_out_y = 447;
};

class Engine {
public:
    // Object grid bits (DS 1160 - 0x19e4; engine_objects.cpp).
    static constexpr uint8_t kCrate = 0x08, kBarrel = 0x10, kFireBarrier = 0x20, kForceBarrier = 0x40;

    static constexpr int kLogicalW = 640;
    static constexpr int kLogicalH = 480;
    static constexpr int kViewTiles = 9;
    static constexpr int kViewX = 24;
    static constexpr int kViewY = 48;
    static constexpr int kStatX = 340;
    static constexpr int kStatY = 10;

    bool init(const Config& cfg, std::string& error);
    void shutdown();

    void handle_event(const SDL_Event& ev, bool& running);
    void update(uint32_t ticks_ms);
    void render();
    bool save_screenshot(const std::filesystem::path& path) const;
    size_t mage_spell_count() const { return spells_.mage_spells.size(); }
    size_t priest_spell_count() const { return spells_.priest_spells.size(); }
    int current_day() const { return static_cast<int>(party_age_ / 3700u) + 1; }
    int plague_stage(int plague_idx) const;
    bool town_special_spent(int town, int x, int y) const {
        return spent_specials_.count(specials::spent_key(true, town, x, y)) != 0;
    }
    const specials::TownMemory& town_memory() const { return town_memory_; }
    bool save_current_game(const std::filesystem::path& dest_path, std::string& error);

    void print_summary() const;

    // Test hooks for tests/test_exile3.cpp: drive town specials headlessly.
    void test_enter_town(int town, int x, int y) { mode_ = GameMode::Outdoors; enter_town(town, 0, x, y); }
    void test_run_special(int sid) { run_town_special(town_id_, sid); }
    bool test_popup_open() const { return popup_.active; }
    bool test_popup_is_choice() const { return popup_.active && popup_.on_choice != nullptr; }
    const std::string& test_popup_body() const { return popup_.body; }
    // Closes the current popup; for a choice popup, answers Yes or No.
    void test_answer(bool yes) {
        if (!popup_.active) return;
        if (popup_.on_choice) {
            auto cb = std::move(popup_.on_choice);
            popup_.active = false;
            cb(yes);
            if (!popup_.active) close_popup();
        } else {
            close_popup();
        }
    }
    void test_set_age(uint32_t age) { party_age_ = age; }
    void test_go_outdoors(int wx, int wy) {
        encounter_.active = false;
        mode_ = GameMode::Outdoors;
        out_x_ = wx;
        out_y_ = wy;
        prev_out_pos_ = {wx - 1, wy};
    }
    void test_run_outdoor_special(int sector, int sid) { run_ported_outdoor_special(sector, sid); }
    bool test_in_encounter() const { return encounter_.active; }
    std::pair<int, int> test_out_pos() const { return {out_x_, out_y_}; }
    void test_end_encounter() { end_outdoor_encounter(false); }
    size_t test_fight_size() const { return encounter_.active ? active_creatures_.size() : 0; }
    void test_set_gold(uint32_t g) { party_gold_ = g; }
    void test_exe_shop(int type, int first, int last, int level) { exe_shop(type, first, last, level, "Test"); }
    std::array<uint8_t, 63> test_random_item(int level) { return random_item(level); }
    std::array<uint8_t, 63> test_master_item_record(int id) const { return master_item_record(id); }
    void test_restock_merchants() { restock_merchants(); }
    void test_advance_turn() { advance_turn(); }
    const uint8_t* test_party_rec(int off) const { return party_rec_.data() + off; }
    void test_seed(uint32_t s) { rng_.seed(s); }
    void test_start_new_party() { start_new_party(); }
    void test_open_party_create() { open_party_create(); }
    uint32_t test_age() const { return party_age_; }
    size_t test_shop_size() const { return shop_.active ? shop_.stock.size() : 0; }
    std::string test_shop_name(size_t i) const { return i < shop_.stock.size() ? shop_.stock[i].full_name : std::string(); }
    uint32_t test_shop_price(size_t i) const { return shop_buy_price(i); }
    void test_buy(size_t i) { buy_shop_item(i); }
    static int test_item_weight(const PcItem& it) { return item_weight(it); }
    static uint32_t test_gold_food_amount(const PcItem& it) { return gold_food_amount(it); }
    int test_pc_max_weight(int pc_idx) const { return pc_max_weight(pc_idx); }
    int test_pc_carry_weight(int pc_idx) const { return pc_carry_weight(pc_idx); }
    bool test_pc_give_item(int pc_idx, const PcItem& it) { return pc_give_item(pc_idx, it, false); }
    int test_pc_stat_bonus(int pc_idx, int stat) const { return pc_stat_bonus(pc_idx, stat); }
    void test_split_party(int x, int y, int solo) { split_party(x, y, solo); }
    void test_rejoin_party() { rejoin_party(); }
    void test_spawn_town_wandering() { spawn_town_wandering(); }
    size_t test_active_creature_count() const {
        size_t n = 0;
        for (const auto& c : active_creatures_) if (c.active && c.species != 0) ++n;
        return n;
    }
    void test_remember_town() { remember_current_town(); }
    // As the EXE forgets a town (party + 0x29a6 + slot * 0x1594 = 200).
    void test_forget_town(int tid) {
        for (size_t i = 0; i < town_memory_.towns.size(); ++i) {
            if (town_memory_.towns[i] != tid) continue;
            town_memory_.towns[i] = 200;
            set_pword(static_cast<int>(0x29a6 + i * 0x1594), 200);
        }
    }
    void test_dumbfound(int pc, int amount) { dumbfound_pc(pc, amount); }
    bool test_damage_pc(int pc, int amount, int type) { return damage_pc(pc, amount, type); }
    int test_damage_pc_dealt(int pc, int amount, int type) { return damage_pc_dealt(pc, amount, type); }
    uint8_t test_monster_m_type(uint8_t sp) const { return monster_m_type(sp); }
    void test_monster_ranged(uint8_t sp, int pc) {
        TownCreature c;
        c.species = sp;
        c.active = true;
        c.attitude = 1;
        c.hp = c.max_hp = 1000;
        monster_ranged(c, pc);
    }
    // Places species sp next to the party / PC pc and has it cast once; returns its index.
    size_t test_monster_cast(uint8_t sp, int pc, bool priest, int sp_points = -1) {
        TownCreature c;
        c.species = sp;
        c.attitude = 1;
        const auto [px, py] = pc_spot(pc);
        c.x = static_cast<uint8_t>(px + 2);
        c.y = static_cast<uint8_t>(py);
        c.hp = c.max_hp = tables_.monster_max_hp(sp);
        c.active = true;
        init_monster_sp(c);
        if (sp_points >= 0) c.sp = sp_points;
        active_creatures_.push_back(c);
        const size_t ci = active_creatures_.size() - 1;
        monster_cast(ci, pc, priest);
        return ci;
    }
    TownCreature& test_creature(size_t i) { return active_creatures_[i]; }
    // Creature ci casts spell s at PC pc; area spells land on the PC's square.
    void test_monster_spell_effect(size_t ci, int pc, bool priest, int s) {
        const auto t = combat_mode_ ? pc_spot(pc) : std::make_pair(town_x_, town_y_);
        monster_spell_effect(ci, pc, priest, s, t, t);
    }
    size_t test_creature_count() const { return active_creatures_.size(); }
    size_t test_add_creature(uint8_t sp, int x, int y, uint8_t attitude, uint8_t act) {
        TownCreature c;
        c.species = sp;
        c.attitude = attitude;
        c.act = act;
        c.x = static_cast<uint8_t>(x);
        c.y = static_cast<uint8_t>(y);
        c.mobile = 1;
        c.hp = c.max_hp = tables_.monster_max_hp(sp);
        c.active = true;
        init_monster_sp(c);
        active_creatures_.push_back(c);
        return active_creatures_.size() - 1;
    }
    void test_step_monsters() { step_monsters(); }
    void test_pc_melee(int pc, size_t mi) { pc_melee(pc, mi); }
    int test_pc_fire(int pc, int tx, int ty) { return pc_fire(pc, tx, ty); }
    int test_last_shooter() const { return last_shooter_; }
    void test_tick_statuses() { tick_statuses(); }
    bool test_exe_mage_spell(int pc, int spell) { return exe_mage_spell(pc, spell); }
    bool test_exe_priest_spell(int pc, int spell) { return exe_priest_spell(pc, spell); }
    bool test_exe_mage_combat_spell(int pc, int spell) { return exe_mage_combat_spell(pc, spell); }
    bool test_exe_priest_combat_spell(int pc, int spell) { return exe_priest_combat_spell(pc, spell); }
    int test_exe_spell_type(int spell) const { return exe_spell_type(spell); }
    void test_exe_resolve_spell(int pc, int spell, const std::vector<std::pair<int, int>>& targets) {
        begin_exe_target(pc, spell);
        exe_resolve_spell(pc, spell, targets, targeting_.exe_pattern);
    }
    void test_begin_exe_target(int pc, int spell) { begin_exe_target(pc, spell); }
    void test_exe_target_pick(int x, int y) { exe_target_pick(x, y); }
    void test_exe_square_spell(int pc, int spell, int x, int y) { exe_square_spell(pc, spell, x, y); }
    int test_exe_spell_target_type(int spell) const { return exe_spell_target_type(spell); }
    bool test_pc_pick_active() const { return pc_pick_.active; }
    void test_cast_spell(bool priest, int id) { cast_spell(priest ? spells_.priest_spells[static_cast<size_t>(id)] : spells_.mage_spells[static_cast<size_t>(id)]); }
    void test_pc_pick_choose(int pc) { pc_pick_choose(pc); }
    void test_capture_soul(int ci) { capture_soul(active_creatures_[static_cast<size_t>(ci)]); }
    void test_mindduel(int pc, int ci) { mindduel(pc, active_creatures_[static_cast<size_t>(ci)]); }
    void test_set_simulacrum(uint8_t sp, int cost) { simulacrum_species_ = sp; simulacrum_cost_ = cost; }
    void test_targeting_space() { if (targeting_.active && targeting_.exe) exe_target_space(); }
    const TargetState& test_targeting() const { return targeting_; }
    const std::vector<FloorField>& test_fields() const { return fields_; }
    void test_set_combat(bool on) { combat_mode_ = on; combat_pcs_.fill({}); } // no combat positions: everyone on the party's square
    bool test_monster_sees(size_t i, int x, int y) const { return monster_sees(active_creatures_[i], x, y, false); }
    int test_light_level() const { return light_level_; }
    int test_stealth() const { return stealth_turns_; }
    void test_square_damage(int x, int y, int amount, int kind, int who) { square_damage(x, y, amount, kind, true, 0, who); }
    void test_award_pc_xp(int pc, int amount) { award_pc_xp(pc, amount); }
    int test_xp_per_level(int pc) const { return xp_per_level(party_pcs_[static_cast<size_t>(pc)]); }
    int test_slay_bonus(int ability, size_t mi) { return weapon_slay_bonus(ability, active_creatures_[mi]); }
    bool test_monster_take_damage(size_t mi, int who, int dmg, int spec, int type) { return monster_take_damage(mi, who, dmg, spec, type); }
    void test_monster_affect(size_t i, int what, int amount) { monster_affect(active_creatures_[i], what, amount); }
    bool test_monster_toward(size_t i, int x, int y) { return monster_toward(i, x, y); }
    bool test_monster_can_enter(size_t i, int x, int y) const { return monster_can_enter(i, x, y); }
    bool test_monster_step_rules(size_t i, int x, int y) { return monster_step_rules(i, x, y); }
    void test_add_field(int x, int y, int row, int col, int turns, int kind) { add_field(x, y, row, col, turns, kind); }
    void test_clear_fields() { fields_.clear(); }
    bool test_object_at(int x, int y, uint8_t mask) const { return object_at(x, y, mask); }
    void test_set_object(int x, int y, uint8_t bit) { set_object(x, y, bit); }
    void test_clear_objects() { objects_.fill(0); }
    int test_square_obscurity(int x, int y) const { return square_obscurity(x, y); }
    bool test_monster_step(size_t ci, int dx, int dy) { return monster_step(ci, dx, dy); }
    void test_tick_fields() { tick_fields(); }
    void test_step_party(int dx, int dy) { move_player(dx, dy); }
    std::vector<PcItem>& test_town_items() { return town_items_; }
    void test_set_tile(int x, int y, uint8_t t) { set_town_tile(x, y, t); }
    void test_truncate_creatures(size_t n) { if (n < active_creatures_.size()) active_creatures_.resize(n); }
    void test_pattern_effect(int which, int x, int y, int code) {
        pattern_effect(which == 0 ? tables_.single_pattern : (which == 1 ? tables_.blast_pattern : tables_.gorgon_pattern), {x, y}, code);
    }
    int test_monster_side_value(int x, int y, int r) const { return monster_side_value(x, y, r); }
    void test_tick_monster_statuses() { tick_monster_statuses(); }
    bool test_monster_breathe(uint8_t sp, int pc) {
        TownCreature c;
        c.species = sp;
        c.active = true;
        c.attitude = 1;
        c.hp = c.max_hp = 1000;
        return monster_breathe(c, pc);
    }
    void test_monster_melee(uint8_t sp, int pc) {
        TownCreature c;
        c.species = sp;
        c.active = true;
        c.attitude = 1;
        c.hp = c.max_hp = 1000;
        monster_melee(c, pc, 0, 0);
    }
    size_t test_restore_creatures(int tid) const {
        std::vector<TownCreature> tmp;
        bool hostile = false;
        const auto* t = world_.town(tid);
        return t && restore_town_creatures(*t, tmp, hostile) ? tmp.size() : 0;
    }
    std::array<uint8_t, 0x44> test_monster_record(uint8_t sp) const { std::array<uint8_t, 0x44> r{}; build_monster_record(sp, r.data()); return r; }
    std::pair<int, int> test_outdoor_view_corner() const { return {base_out_c_x_, base_out_c_y_}; }
    void test_update_outdoor_view() { update_outdoor_view_corner(); }
    void test_set_pc_trait(int pc_idx, int trait, uint8_t val) {
        if (pc_idx >= 0 && pc_idx < 6 && trait >= 0 && trait < 16)
            party_pcs_[static_cast<size_t>(pc_idx)].traits[static_cast<size_t>(trait)] = val;
    }
    size_t test_town_items_count() const { return town_items_.size(); }
    void test_drop_treasure(int x, int y, int level, int treasure, int mode) {
        drop_monster_treasure(x, y, level, treasure, mode);
    }
    void test_show_help_tip(int tip1, int tip2 = 0) { show_help_tip(tip1, tip2); }
    void test_kill_species(uint8_t species, uint16_t summoned) {
        TownCreature tc;
        tc.active = false;
        tc.species = species;
        tc.summoned = summoned;
        tc.x = static_cast<uint8_t>(town_x_);
        tc.y = static_cast<uint8_t>(town_y_);
        on_monster_killed(tc);
    }
    void test_set_pc_hp(int pc_idx, int16_t hp) {
        if (pc_idx >= 0 && pc_idx < 6) party_pcs_[static_cast<size_t>(pc_idx)].cur_health = hp;
    }
    void test_set_pc_status(int pc_idx, int st, int16_t val) {
        if (pc_idx >= 0 && pc_idx < 6 && st >= 0 && st < 15)
            party_pcs_[static_cast<size_t>(pc_idx)].status[static_cast<size_t>(st)] = val;
    }
    void test_set_pc_main_status(int pc_idx, int16_t val) {
        if (pc_idx >= 0 && pc_idx < 6) party_pcs_[static_cast<size_t>(pc_idx)].main_status = val;
    }
    uint32_t test_food() const { return party_food_; }
    size_t test_spell_shop_size() const { return spell_shop_.active ? spell_shop_.offers.size() : 0; }
    std::string test_spell_shop_name(size_t i) const { return i < spell_shop_.offers.size() ? spell_shop_.offers[i].name : std::string(); }
    int test_spell_shop_id(size_t i) const { return i < spell_shop_.offers.size() ? spell_shop_.offers[i].id : -1; }
    int test_spell_shop_price(size_t i) const { return i < spell_shop_.prices.size() ? spell_shop_.prices[i] : -1; }
    void test_buy_spell(size_t i) { buy_spell(i); }
    void test_select_pc(int i) { selected_pc_ = i; }
    bool test_alchemy_known(int r) const { return alchemy_known(r); }
    const GameTables& test_tables() const { return tables_; }
    bool test_alchemy_open() const { return alchemy_.active; }
    bool test_alchemy_can_brew(int r) const { return alchemy_can_brew(r); }
    void test_open_alchemy() { open_alchemy(); }
    void test_brew(int r) { brew_recipe(r); }
    void test_set_skill(int pc, int skill, int v) { party_pcs_[static_cast<size_t>(pc)].skills[static_cast<size_t>(skill)] = static_cast<int16_t>(v); }
    PcRecord& test_pc_mut(int i) { return party_pcs_[static_cast<size_t>(i)]; }
    // Talks to each creature in turn and opens its first shop node (types 5, 7, 11, 12, 17);
    // calls f(creature index, node type) with the shop open.
    template <typename F> void test_each_town_shop(F f) {
        for (size_t c = 0; c < active_creatures_.size(); ++c) {
            if (active_creatures_[c].personality == 0) continue;
            start_talk(active_creatures_[c]);
            const auto topics = talk_.all_topics;
            for (const auto& tp : topics) {
                if (tp.node_type != 5 && tp.node_type != 7 && tp.node_type != 11 && tp.node_type != 12 &&
                    (tp.node_type < 14 || tp.node_type > 17)) continue;
                talk_.creature_idx = static_cast<int>(c);
                activate_talk_topic(tp);
                f(c, tp.node_type);
                shop_.active = false;
                spell_shop_.active = false;
            }
            talk_.active = false;
        }
    }
    void test_set_day(int day) { party_age_ = static_cast<uint32_t>((day - 1) * 3700); }
    void test_set_pword(int off, int16_t v) { set_pword(off, v); }
    int16_t test_pword(int off) const { return pword(off); }
    const std::string& test_talk_body() const { return talk_.body; }
    void test_talk_special(int node) { talk_special(node, TalkTopic{}); }
    void test_close_all_popups() { for (int i = 0; i < 64 && popup_.active; ++i) test_answer(false); }
    uint8_t test_pbyte(int off) const { return pbyte(off); }
    // Whether the message log (its last 50 lines, wrapping undone) holds `msg`.
    bool test_log_contains(const std::string& msg) const {
        auto squash = [](const std::string& t) { std::string r; for (char c : t) if (c != ' ') r += c; return r; };
        std::string all;
        for (const auto& l : transcript_) all += squash(l);
        return all.find(squash(msg)) != std::string::npos;
    }
    std::string test_monster_name(uint8_t sp) const { return monster_name(sp); }
    void test_set_pbyte(int off, uint8_t v) { set_pbyte(off, v); }
    uint8_t test_tile(int x, int y) const { return current_tile(x, y); }
    uint8_t test_terrain_blocked(uint8_t tile) const { return tables_.terrain_blocked[tile]; }
    int test_town() const { return town_id_; }
    bool test_town_hostile() const { return town_hostile_; }
    void test_make_town_hostile() { trigger_town_hostility("Test."); }
    std::pair<int, int> test_party_pos() const { return {town_x_, town_y_}; }
    uint32_t test_gold() const { return party_gold_; }
    uint8_t test_spec_item(int k) const { return spec_items_[static_cast<size_t>(k)]; }
    const PcRecord& test_pc(int i) const { return party_pcs_[static_cast<size_t>(i)]; }
    bool test_creature_active(int start_idx) {
        const auto* c = creature_by_start(start_idx);
        return c && c->active;
    }
    int test_count_group(int group) const {
        int n = 0;
        for (const auto& c : active_creatures_) n += (c.group == group) ? 1 : 0;
        return n;
    }
    int test_count_active() const {
        int n = 0;
        for (const auto& c : active_creatures_) n += (c.active && c.species != 0) ? 1 : 0;
        return n;
    }
    void test_start_talk(uint16_t personality) {
        TownCreature c;
        c.personality = personality;
        start_talk(c);
    }
    void test_talk_node(int type, int ex1) { activate_talk_topic(TalkTopic{"t", "Probation.", type, ex1, {}, "jobs", "", "", 0}); }
    bool test_job_board_open() const { return job_board_.active; }
    void test_close_job_board() { job_board_.active = false; }
    bool test_take_job(int slot) { return take_job_offer(slot); }
    std::string test_job_text(int off, bool active, int* reward = nullptr) const { return job_text(off, active, reward); }
    void test_new_day(int old_day) { check_new_day(old_day); }
    void test_kill_species(uint8_t species) {
        TownCreature c;
        c.species = species;
        on_monster_killed(c);
    }
    void test_kill_creature(int start_idx) {
        if (auto* c = creature_by_start(start_idx)) {
            c->active = false;
            on_monster_killed(*c);
        }
    }

private:
    void init_spellbook();
    void load_save_slot(size_t idx);
    void enter_town(int town_id, int enter_dir, int at_x = -1, int at_y = -1);
    void exit_town(int exit_dx = 0, int exit_dy = 0);
    bool read_outdoor_sign_at(int wx, int wy);
    void move_player(int dx, int dy);
    void advance_turn();

    bool try_bump_terrain(int x, int y);
    void operate_nearby_door_or_lever();
    void show_popup(const std::string& title, const std::string& body);
    void close_popup(); // closes the current popup and shows the next queued one
    void show_choice_popup(const std::string& title, const std::string& body,
                           const std::string& yes_label, const std::string& no_label,
                           std::function<void(bool)> on_choice);
    void open_container(int x, int y);
    void take_container_item(size_t list_pos);
    void take_all_container_items();
    bool try_pick_lock(uint8_t& tile);
    void search_nearby();
    uint8_t sdf(int row, int col) const;
    void set_sdf(int row, int col, uint8_t val);
    void run_town_special(int town_id, int spec_id);
    void run_outdoor_special(int gx, int gy, int spec_id);
    int town_dim() const;
    void start_outdoor_encounter(int group_idx);
    void end_outdoor_encounter(bool victory);
    void step_outdoor_creatures();
    bool try_board_vehicle(int x, int y);
    void dismount_vehicle();
    bool has_live_hostiles() const;
    void start_talk(const TownCreature& npc);
    void try_talk_nearby();
    void activate_talk_topic(const TalkTopic& tp);
    void submit_talk_ask(const std::string& query);
    void open_shop(int node_type, const std::string& title);
    void buy_shop_item(size_t idx);
    void sell_pc_item(size_t idx);
    PcItem make_pc_item(int id) const;                          // FUN_1068_0045
    static int item_weight(const PcItem& it);                   // FUN_1070_094b
    static uint32_t gold_food_amount(const PcItem& it);         // pickup amount: word at bytes 2..3
    int pc_max_weight(int pc_idx) const;                        // FUN_1070_082e
    int pc_carry_weight(int pc_idx) const;                      // FUN_1070_08aa
    bool pc_give_item(int pc_idx, PcItem it, bool verbose = true); // FUN_1070_01d1

    void toggle_combat_mode();
    void consume_ap(int cost);
    void next_combat_pc();
    void rest_and_camp();
    void check_special_encounter(int x, int y);
    void remember_current_town();
    bool show_special_text(const specials::Resolution& r, const std::string& title);
    // Ported per-map special handlers from EXILE3.EXE (engine_specials.cpp).
    bool run_exe_dialog(uint16_t dialog_id, std::function<void(int)> on_button = nullptr);
    std::string special_text(int list, int idx) const;
    void damage_party(int amount, int type, const std::string& cause); // FUN_10b0_958e
    bool run_ported_town_special(int tid, int sid);
    bool town_special_krizsan(int sid);
    bool town_special_fort_emergence(int sid);
    void fort_emergence_briefing();
    bool town_special_slime_pit_l2(int sid);
    bool town_special_tower_of_magi(int sid);
    bool town_special_tower_of_magi_upper(int sid);
    bool town_special_filth_factory_l2(int sid);
    bool town_special_under_castle_troglo(int sid);
    bool town_special_lower_giant_caves(int sid);
    bool town_special_keep_l1(int sid);
    bool town_special_ghikra(int sid);
    bool town_special_goblin_lair(int sid);
    bool town_special_bandit_hideout(int sid);
    bool town_special_shifting_floors_l3(int sid);
    bool town_special_new_factory(int sid);
    bool town_special_keep_l2(int sid);
    bool town_special_barrier_cavern(int sid);

    // EXE helpers used by the ported handlers (engine_specials.cpp).
    // Party-record bytes by DS offset (party record starts at DS:0). Offsets in
    // stuff_done (0x84..0xc3b) go to stuff_done_.
    uint8_t pbyte(int ds_off) const;
    void set_pbyte(int ds_off, uint8_t v);
    int16_t pword(int ds_off) const;
    void set_pword(int ds_off, int16_t v);
    static constexpr int sdf_off(int row, int col) { return 0x84 + row * 10 + col; }
    void town_text(int idx, int idx2 = -1);                     // FUN_1008_37de / 3812, town list
    void list_text(int list, int idx, int idx2 = -1);           // same, explicit list
    void one_time_text(int flag_off, int idx, int idx2 = 0);    // FUN_10e0_0044
    void ask_exe(uint16_t dialog, std::function<void()> on_yes); // FUN_10e0_0097
    void exe_treasure(int item, int flag_off, uint16_t dialog, int code,
                      std::function<void()> on_taken = nullptr); // FUN_10e0_00ec
    void exe_trap(int flag_off, uint16_t dialog, int type);     // FUN_10e0_03ae (who = 7)
    void exe_lever(std::pair<int, int> loc, std::function<void(int)> on_pulled); // FUN_10e0_09e5
    std::pair<int, int> special_loc(int sid) const;             // FUN_10e0_07b7
    void party_heal(int amount);                                // FUN_10b0_1509
    void party_restore_sp(int amount);                          // FUN_10b0_1fb3
    void party_award_xp(int amount);                            // FUN_10b0_1ff2
    void party_learn_spell(int code);                           // FUN_10b0_366a
    int party_mage_lore() const;                                // FUN_10b0_302f
    void party_set_status(int status);                          // FUN_10b0_95db
    bool damage_pc(int pc, int amount, int type);               // FUN_10b0_9676
    void kill_pc(int pc, int how);                              // FUN_10b0_9e2d
    int damage_pc_dealt(int pc, int amount, int type);          // damage_pc, returns health lost
    uint8_t monster_m_type(uint8_t species) const;              // Data39 + 0xa28
    void set_town_tile(int x, int y, uint8_t t);                // FUN_1080_1b76
    void swap_town_tile(int x, int y, uint8_t a, uint8_t b);    // FUN_1080_1b1f
    void move_party_in_town(int x, int y);                      // FUN_10c0_46a4
    void change_town(int town, int x, int y);                   // FUN_10c0_4a61
    void set_outdoor_pos(int cx, int cy, int x, int y);         // FUN_1040_2c2d
    void activate_group(int group, int attitude);               // FUN_1090_4053
    void add_job(int job);                                      // FUN_1008_3780
    void plot_text(int idx, int idx2);                          // FUN_1008_386f
    void on_monster_killed(const TownCreature& m);
    void apply_creature_start_rules(std::vector<TownCreature>& creatures, const Town& town, bool restored = false) const;
    int town_level() const;                                     // atoi(string 30002 + 20 * town)
    void area_blast(std::pair<int, int> loc, int amount);       // FUN_1018_99f2
    TownCreature* creature_by_start(int idx);
    bool event_day_passed(int day, int idx) const;              // FUN_10d0_54b8
    bool plague_stopped(int plague_idx) const;
    int plague_town(int town);                                  // town entry redirect for 0/4/8/12/16
    void init_party_record_defaults();                          // new party (Code23)
    void special_death(const TownCreature& m);                  // FUN_10c0_5051 table
    bool take_item_of_class(int cls);                           // FUN_1070_079e
    bool give_master_item(int item, int charges = 0);           // FUN_1070_0564 / 0464
    bool pay_gold(int amount);                                  // FUN_1070_0623
    void talk_special(int node, const TalkTopic& tp);           // FUN_1020_2eb0

    // Coroutine awaitables for ported handlers (see exe_task.hpp).
    CallbackAwait<int> dlg(uint16_t dialog);                     // FUN_1070_31cd: button id
    CallbackAwait<bool> ask(uint16_t dialog);                    // FUN_10e0_0097
    CallbackAwait<bool> treasure(int item, int flag_off, uint16_t dialog, int code); // FUN_10e0_00ec: true if taken
    void treasure_impl(int item, int flag_off, uint16_t dialog, int code, std::function<void(bool)> on_done);

    // Outdoor specials (Code21/Code22).
    static constexpr int osdf_off(int sector, int col) { return 0x854 + sector * 10 + col; } // stuff_done[200 + sector][col]
    void text2(int l1, int i1, int l2 = 0, int i2 = 0);         // FUN_1008_3b3f: shown when list and index > 0
    void outdoor_ambush(int sector, int l1, int i1, int l2, int i2, int group, int flag_off, int code); // FUN_10c0_443a
    void begin_fight(const OutdoorWanderingGroup& g, int group_idx, const std::string& title);
    std::pair<int, int> outdoor_view_corner() const;
    void move_in_outdoor_view(int x, int y);                    // FUN_10c0_4652
    void update_outdoor_view_corner();                          // shift 96x96 view (party + 0x12e2)
    void save_town_creatures_to_slot(int slot, int tid);
    bool restore_town_creatures(const Town& t, std::vector<TownCreature>& out, bool& hostile) const; // FUN_10d8_0107
    void build_monster_record(uint8_t species, uint8_t* rec) const; // FUN_1090_0000
    void split_party(int x, int y, int solo_pc);                // FUN_10e0_0806
    void rejoin_party();                                        // FUN_10e0_0907
    void spawn_town_wandering();                                // FUN_1090_03f3 (town branch)
    int pc_stat_bonus(int pc_idx, int stat) const;              // FUN_10b0_87af
    bool has_equipped_ability(int pc_idx, int ability) const;   // FUN_1070_0681
    void dumbfound_pc(int pc_idx, int amount);                  // FUN_10b0_16e6
    void poison_pc(int pc_idx, int amount);                     // FUN_10b0_933f
    void disease_pc(int pc_idx, int amount);                    // FUN_10b0_183a
    void drain_pc(int pc_idx, int amount);                      // FUN_10b0_24b3
    void slow_pc(int pc_idx, int amount);                       // FUN_10b0_1bec
    void web_pc(int pc_idx, int amount);                        // FUN_10b0_1d03
    void sleep_or_paralyze_pc(int pc_idx, int amount, int which, int mod); // FUN_10b0_19dd
    void acid_pc(int pc_idx, int amount);                       // FUN_10b0_1de3
    void curse_pc(int pc_idx, int amount);                      // FUN_10b0_1606
    int party_total_level() const;                              // FUN_1070_3a53
    int party_total_luck() const;                               // FUN_1070_3fdd
    void drop_monster_treasure(int x, int y, int level, int treasure, int mode = 0); // FUN_1070_3afb
    void show_help_tip(int tip1, int tip2 = 0);                 // FUN_1008_38d6
    uint8_t outdoor_view_tile(int x, int y) const;              // party + 0x5e1b[96][96]
    void set_outdoor_view_tile(int x, int y, uint8_t t);        // FUN_1080_1b76 outdoors
    int count_pcs_with_trait(int trait) const;                  // FUN_10b0_a395 (5) / FUN_10b0_a3e3 (6)
    void spawn_fight_group(const OutdoorWanderingGroup& g, int row);
    void block_outdoor_move();                                  // handler returned 0: step back
    void spawn_wandering_group(int sector);                     // FUN_1090_03f3 (approximation)
    void exe_shop(int type, int first, int last, int level, const std::string& title); // FUN_1020_0082 / FUN_1020_0ebe
    using ItemRecord = std::array<uint8_t, 63>;
    int get_ran(int times, int lo, int hi);                     // FUN_1048_004f
    ItemRecord master_item_record(int id) const;                // FUN_1068_0045 + FUN_1068_0886
    ItemRecord random_item(int level);
    void generate_job_offers();                                 // FUN_1008_3c91
    ExeTask buy_spell_task(size_t idx);                         // FUN_1020_06d9 cases 8, 9
    bool alchemy_known(int recipe) const { return recipe >= 0 && recipe < 17 && pbyte(0x831e + recipe) == 1; }                          // FUN_1070_4025 and the Code14 pickers
    void restock_merchants();                                   // FUN_1070_41a4
    void check_merchant_restock();                              // FUN_1010_5889: every 4000 turns of party age
    void check_new_day(int old_day);                            // FUN_1010_5889: probation and job deadlines
    std::string job_text(int off, bool active, int* reward = nullptr) const; // FUN_10d0_2540
    void open_job_board(int board);                             // FUN_1008_40cb
    bool take_job_offer(int slot);                              // FUN_1008_3e97, buttons 5/7/9/11
    void complete_jobs_for(int personality);                    // FUN_1020_1484: jobs done on talking
    uint32_t shop_buy_price(size_t idx) const;
    bool run_ported_outdoor_special(int sector, int sid);
    ExeTask shrine_task(std::function<void(bool)> done);         // FUN_10c0_482d
    CallbackAwait<bool> shrine();
    ExeTask outdoor_special_0_20(int sector, int sid);          // FUN_10a0_0062
    ExeTask outdoor_special_21_44(int sector, int sid);         // FUN_10a0_1595
    ExeTask outdoor_special_45_79(int sector, int sid);         // FUN_10a8_0100
    ExeTask outdoor_special_80_89(int sector, int sid);         // FUN_10a8_2acc
    int pc_at_combat(int x, int y) const;
    int active_x() const;
    int active_y() const;
    int roll_monster_damage(uint8_t species);
    void monster_melee(TownCreature& c, int pc, int tx, int ty); // FUN_1018_60ff
    void monster_touch_effect(const TownCreature& c, int pc);   // FUN_1018_60ff special abilities
    std::pair<int, int> pc_spot(int pc) const;                  // where a PC stands (combat or party square)
    bool monster_breathe(TownCreature& c, int pc);              // FUN_1018_78ca
    void monster_ranged(TownCreature& c, int pc);               // FUN_1018_6e1a
    void monster_field_hit(int x, int y, int what);             // FUN_1018_d1e1 / d2d2 / d396
    // Monster spells (engine_monster_spells.cpp).
    void init_monster_sp(TownCreature& c) const;                // FUN_1090_0000 record + 6 / + 8, + 0x1c
    // The monsters' turn (engine_monster_ai.cpp).
    bool pc_targetable(int pc) const;
    std::pair<int, int> target_spot(int t) const;
    bool creature_live(int t) const;
    bool monster_next_to(const TownCreature& m, int x, int y) const;   // FUN_1080_10e4
    bool monster_sees(const TownCreature& m, int x, int y, bool from_target) const; // FUN_1080_1187 / 12c9
    std::pair<int, int> nearest_pc_spot(int x, int y) const;    // FUN_1018_9777
    bool outside_monster_area(int x, int y) const;              // FUN_1080_02e9
    int pc_awkwardness(int pc);                                 // FUN_1090_41c3
    void monster_affect(TownCreature& m, int what, int amount); // FUN_1090_36f7 .. 39f6
    void monster_sleep(TownCreature& m, int mod, int which, int amount); // FUN_1090_3a64
    void fold_engine_statuses(TownCreature& c);
    void tick_monster_statuses();                               // FUN_1018_5d0b
    bool monster_can_enter(size_t ci, int x, int y) const;      // FUN_1080_0fee
    bool monster_step_rules(size_t ci, int x, int y);           // FUN_1090_2e2b
    bool monster_step(size_t ci, int dx, int dy);               // FUN_1090_2465
    bool monster_toward(size_t ci, int tx, int ty);             // FUN_1090_2005
    bool monster_away(size_t ci, int tx, int ty);               // FUN_1090_2244
    bool monster_wander(size_t ci);                             // FUN_1090_1d48
    bool monster_field_escape(size_t ci, std::pair<int, int>& spot); // FUN_1090_107f / 2612
    int nearest_enemy_creature(size_t ci);                      // FUN_1090_15f5
    int pick_pc_target(size_t ci);                              // FUN_1090_175d
    int pick_target(size_t ci);                                 // FUN_1090_11d9
    int prefer_adjacent_target(size_t ci, int t);               // FUN_1090_1a10
    int nearest_pc(int x, int y) const;                         // FUN_1090_18da
    int random_living_pc();                                     // FUN_1090_188e
    void monster_melee_monster(size_t ai, size_t ti);           // FUN_1018_67f7
    void monster_after_action(size_t ci);                       // FUN_1018_5a9c
    void town_monster_moves();                                  // FUN_1090_0b24
    // PC melee (engine_pc_melee.cpp).
    void monster_dies(TownCreature& m, int who);                // FUN_10d0_4b13 + FUN_10c0_5051
    bool monster_take_damage(size_t mi, int who, int dmg, int spec, int type); // FUN_10c0_4af4
    int weapon_slay_bonus(int ability, TownCreature& m);        // FUN_1018_1915
    void pc_melee(int pc, size_t mi);                           // FUN_1018_0edd
    void mark_poisoned_weapon(PcRecord& pc);
    int pc_fire(int pc, int tx, int ty);                        // FUN_1018_3566 + FUN_1018_38ba
    int xp_per_level(const PcRecord& pc) const;                 // FUN_10d0_284b
    void heal_pc(int pc, int amount);                           // FUN_10b0_1463
    bool summon_creature(uint8_t species, int x, int y, uint8_t attitude, int turns); // FUN_1090_3f2c
    bool exe_mage_spell(int caster, int spell);                 // FUN_10b0_3a72 (phase 1)
    bool exe_priest_spell(int caster, int spell);               // FUN_10b0_4937 (phase 2)
    bool exe_mage_combat_spell(int caster, int spell);          // FUN_1018_b234 type-1 spells (phase 3a-i)
    bool exe_priest_combat_spell(int caster, int spell);        // the priest twin of FUN_1018_b234, type-1 spells
    int exe_spell_type(int spell) const;
    void crumble_wall(int x, int y);                            // FUN_10b0_6d91
    void capture_soul(TownCreature& m);                         // FUN_1090_3bf8
    void mindduel(int caster, TownCreature& m);                 // FUN_10b0_6ea7
    void scry_monster(const TownCreature& m);                   // FUN_1018 group D 7 / FUN_10b0_6032
    void begin_simulacrum(int caster, int slot = 0);            // FUN_10b0_91df and the cost test
    bool exe_square_spell_ported(int spell) const;
    void begin_exe_square(int caster, int spell);               // FUN_10b0_3a72 / 4937 into DS 0x3d50 = 3
    void exe_square_spell(int caster, int spell, int x, int y); // FUN_10b0_6032
    void exe_sanctify(int x, int y);                            // FUN_10b0_682f
    bool fire_barrier_at(int x, int y) const;                   // FUN_1038_0521
    bool force_barrier_at(int x, int y) const;                  // FUN_1038_063b                        // Data31: mage n / priest 100 + n
    bool exe_target_spell_ported(int spell) const;
    bool exe_combat_cast_blocked(int caster);                   // FUN_1018_b234's antimagic / encumbrance refusals
    void begin_exe_target(int caster, int spell);               // FUN_1018_c3d1 / c5b3
    void exe_target_pick(int x, int y);                         // FUN_1018_1ae6
    void exe_target_space();
    void exe_resolve_spell(int caster, int spell, const std::vector<std::pair<int, int>>& targets,
                           const std::array<uint8_t, 81>& pattern); // FUN_1018_1f82
    bool poison_weapon(int pc, int amount);                     // FUN_10b0_30f4 (quiet)
    void shockwave(int x, int y, int who);                      // FUN_1018_a624
    int priest_target(int caster, int spell) const;             // the stand-in when no PC was picked
    int exe_spell_target_type(int spell) const;                 // Data31 0xf8 / 0x174
    void pc_pick_choose(int pc);                                // a PC button of FUN_10b0_827a's dialog
    int one_pc_target(int fallback) const { return spell_target_pc_ < 6 ? spell_target_pc_ : fallback; }
    void square_damage(int x, int y, int amount, int kind, bool say, int mode, int who); // FUN_1018_a7f9
    void poison_tick();                                         // FUN_1018_aa1e
    void disease_tick();                                        // FUN_1018_abab
    void acid_tick();                                           // FUN_1018_ad72
    void award_pc_xp(int pc, int amount);                       // FUN_10b0_20b5
    int monster_side_value(int x, int y, int r) const;          // FUN_1018_97f6
    std::pair<int, int> monster_area_target(const TownCreature& c, int& best); // FUN_1018_965c
    void monster_spell_damage(TownCreature& m, int dmg, int type, int who = 7); // FUN_10c0_4af4 (approximation)
    void pattern_effect(const std::array<uint8_t, 81>& pattern, std::pair<int, int> loc, int code, int who = 7); // FUN_1018_9a2b
    void dispel_square(int x, int y);                           // FUN_10b0_7174
    bool monster_summon(size_t caster, uint8_t species, int turns); // FUN_1090_3f2c
    void monster_cast(size_t ci, int pc, bool priest);          // FUN_1018_7a51 / FUN_1018_888e
    void monster_spell_effect(size_t ci, int pc, bool priest, int spell, std::pair<int, int> target,
                              std::pair<int, int> area);

    void use_or_equip_item(size_t item_idx);
    void drop_item(size_t item_idx);
    void pickup_nearby_item();
    int pc_weapon_damage(const PcRecord& pc) const;
    int pc_armor_defense(const PcRecord& pc) const;

    void cast_spell(const SpellDef& sp);
    void begin_spell_target(const SpellDef& sp);
    void execute_targeted_spell(const SpellDef& sp, int tx, int ty);
    void check_party_wipe();
    void open_alchemy();
    bool alchemy_can_brew(int recipe) const;                    // FUN_10b0_8d45: known and skill high enough
    void brew_recipe(int recipe);                               // FUN_10b0_88f4
    void open_item_info(size_t item_idx);
    void give_item_to_pc(size_t item_idx, int dest_pc);
    void identify_item(size_t item_idx, int cost_gold);
    void enchant_item(size_t item_idx);
    void open_party_create();
    void start_new_party();
    void open_save_menu(bool saving);
    void refresh_save_list();
    void open_spell_shop(bool priest, const std::string& title);
    void buy_spell(size_t idx);
    void trigger_town_hostility(const std::string& reason);
    void update_explored();
    void reveal_current_map();
    bool is_tile_explored(int x, int y) const;
    void apply_tile_hazard(int x, int y);
    bool check_and_disarm_trap(int x, int y);
    int time_of_day_phase() const; // 0=Dawn, 1=Day, 2=Dusk, 3=Night
    const char* time_of_day_name() const;
    TownCreature* find_nearest_visible_hostile(int max_range);
    void deal_damage_to_monster(PcRecord& pc, TownCreature& m, int dmg, const std::string& verb);
    void attack_monster(TownCreature& m, bool ranged = false);
    void fire_ranged_at_nearest();
    void step_monsters();
    void check_level_up(PcRecord& pc);
    void tick_statuses();
    void add_field(int x, int y, int row, int col, int turns, int kind);
    void tick_fields();
    bool has_field_kind(int x, int y, int kind) const;
    // The object grid (engine_objects.cpp).
    bool object_at(int x, int y, uint8_t mask) const;
    void set_object(int x, int y, uint8_t bit);
    void clear_object(int x, int y, uint8_t mask);
    void erase_fields_at(int x, int y, bool webs_only);
    bool objects_allow_field(int x, int y, int kind, int row, int col) const;
    bool live_special_at(int x, int y) const;
    bool creature_avoids(int x, int y) const;
    bool make_barrier(int x, int y, bool fire);                 // FUN_1038_0554 / 066e
    bool make_quickfire(int x, int y, int turns);               // FUN_1038_0788
    int square_obscurity(int x, int y) const;                   // FUN_1080_0917
    std::pair<int, int> push_target(int fx, int fy, int tx, int ty) const; // FUN_1080_1986
    void move_object(int x, int y, uint8_t bit, std::pair<int, int> to);
    void party_push_objects(int fx, int fy, int x, int y);
    void party_enter_fields(int x, int y);                      // FUN_10c0_19b2
    void monster_crush_objects(size_t ci);                      // the end of FUN_1090_29b3
    bool monster_meets_objects(size_t ci, int x, int y, int w, bool timid, bool& stop);
    void write_object_grid(uint8_t* grid) const;
    void read_object_grid(const uint8_t* grid);
    void load_town_objects(const Town& t);
    void click_toolbar_button(int col, int half_y);
    void open_jobs_popup();
    void open_spec_popup();
    void use_spec_item(int spec_id);
    void open_help_popup();
    void swap_party_members(int a, int b);

    void init_creature_hp();
    void spawn_projectile(int x0, int y0, int x1, int y1, int row, int burst_row, uint32_t ms = 220);
    void spawn_attack_projectile(int attacker_idx, int target_idx, int row, int burst_row,
                                 int damage, bool is_miss, int impact_sfx,
                                 const std::string& verb, const std::string& miss_msg = "",
                                 uint32_t ms = 220);
    void spawn_burst(int x, int y, int row, uint32_t ms = 200);
    void spawn_floating_text(int x, int y, const std::string& text, SDL_Color color);
    void summon_ally(uint8_t species, int count);
    void inspect_tile(int tx, int ty);
    void toggle_fullscreen();
    int creature_index(const TownCreature* ptr) const;
    static int direction_index(int dx, int dy);

    int sight_obscurity_sum(int x0, int y0, int x1, int y1) const; // FUN_1080_0459 (mode 0)
    bool can_see(int x0, int y0, int x1, int y1) const;
    bool pt_in_light(int x, int y) const;
    bool is_tile_visible(int tx, int ty) const;
    const TownCreature* monster_at(int x, int y) const;
    TownCreature* monster_at_mut(int x, int y);
    const PcItem* ground_item_at(int x, int y) const;

    void render_title();
    void render_party_create();
    void render_world();
    void render_stat_panel();
    void render_minimap();
    void render_talk_panel();
    void render_popup_panel();
    void render_container_panel();
    void render_spellbook_panel();
    void render_spell_shop_panel();
    void render_save_menu_panel();
    void render_shop_panel();
    void render_charsheet_panel();
    void render_alchemy_panel();
    void render_spec_panel();
    void render_job_board_panel();
    void render_settings_panel();
    void render_item_info_panel();
    void render_targeting_cursor();
    void render_vfx();
    void render_floating_text();

    uint8_t current_tile(int x, int y) const;
    std::string town_name(int id) const;
    std::string terrain_name(uint8_t tile_id) const;
    std::string monster_name(uint8_t species) const;
    static std::string format_exile_text(std::string s);
    SDL_Color minimap_color(uint8_t tile_id) const;
    void log(const std::string& msg);

    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    bool audio_ok_ = false;
    bool sfx_enabled_ = true;
    std::filesystem::path data_dir_;

    NeResources ne_;
    GameTables tables_;
    WorldData world_;
    Assets assets_;
    std::vector<SaveGame> saves_;
    std::vector<uint8_t> base_save_raw_;
    uint8_t base_out_c_x_ = 7;
    uint8_t base_out_c_y_ = 8;

    std::array<PcRecord, 6> party_pcs_{};
    uint32_t party_age_ = 0;
    int stuck_moves_ = 0; // DS 0x48d0: idle tries of the creature acting
    bool in_monster_turn_ = false; // DS 0x3d58
    int last_caster_ = 6;  // DS 0x6ea4: the last PC to cast a spell (combat)
    int last_shooter_ = 6; // DS 0x6ea6: the last PC to fire a missile
    int last_ranged_ap_ = 0; // action points pc_fire used
    uint32_t party_gold_ = 0;
    uint32_t party_food_ = 0;
    int light_level_ = 0;
    int bless_turns_ = 0;
    int haste_turns_ = 0;
    int flying_turns_ = 0;
    int stealth_turns_ = 0;
    int firewalk_turns_ = 0;
    int detect_life_turns_ = 0;
    uint8_t captured_soul_ = 0;
    uint8_t simulacrum_species_ = 0; // DS 0x48d2: the soul Simulacrum calls
    int simulacrum_cost_ = 0;        // DS 0x48d4: its level, the spell points it takes
    int selected_pc_ = 0;
    int inv_scroll_ = 0;
    bool facing_left_ = false;

    GameMode mode_ = GameMode::Title;
    int out_x_ = 428;
    int out_y_ = 447;
    int town_id_ = 44;
    int town_x_ = 24;
    int town_y_ = 4;
    std::vector<uint8_t> town_terrain_;
    std::vector<TownCreature> active_creatures_;
    std::vector<PcItem> town_items_;
    std::vector<FloorField> fields_;
    std::array<uint8_t, 64 * 64> objects_{}; // crates, barrels and barriers (kCrate ..)

    TalkState talk_;
    PopupState popup_;
    std::deque<PendingPopup> popup_queue_; // popups shown while another is open wait here
    ContainerState container_;
    SpellBookState spells_;
    TargetState targeting_;
    int spell_target_pc_ = 6;  // DS 0x3de4: the PC a one-PC spell goes to, 6 none
    struct PcPickState {
        bool active = false;
        SpellDef spell;
        int type = 0;          // Data31 0xf8 / 0x174
    } pc_pick_;
    AlchemyState alchemy_;
    SpecPanelState spec_panel_;
    JobBoardState job_board_;
    SettingsState settings_;
    ItemInfoState item_info_;
    SaveMenuState save_menu_;
    SpellShopState spell_shop_;
    PartyCreateState create_;
    ShopState shop_;
    CharSheetState charsheet_;
    bool combat_mode_ = false;
    int exe_last_count_ = 0; // DS 0x3dfe, kept between casts
    bool town_hostile_ = false;
    std::array<CombatPc, 6> combat_pcs_{};
    std::array<uint8_t, 60> spec_items_{};
    std::array<uint8_t, 300 * 10> stuff_done_{};
    std::pair<int, int> prev_out_pos_{-1, -1}; // outdoor square the party last stepped from
    std::optional<std::pair<int, int>> pending_exit_pos_; // FUN_1040_2c2d: where the next town exit lands
    std::array<uint8_t, 0x8525> party_rec_{}; // decoded party record; plot bytes outside stuff_done live here
    std::array<VehicleRecord, 30> boats_{};
    int16_t in_boat_ = 0;
    std::array<VehicleRecord, 30> horses_{};
    int16_t in_horse_ = 0;
    std::array<OutdoorCreature, 10> out_creatures_{};
    std::array<uint8_t, 96 * 96> out_explored_{};
    std::vector<uint8_t> town_explored_;
    std::unordered_set<uint32_t> disarmed_traps_;
    int out_steps_ = 0;
    OutdoorEncounterState encounter_;
    std::vector<std::string> button_labels_; // EXE dialog button captions
    std::unordered_set<uint32_t> spent_specials_; // erased one-shot text specials (specials::spent_key)
    specials::TownMemory town_memory_;            // the EXE's four remembered towns
    std::array<uint8_t, 4 * 64 * 64> base_town_setup_{}; // setup[4][64][64] from the loaded save
    std::array<uint8_t, 64 * 64> base_town_misc_{};      // current town's misc_i from the loaded save
    std::array<int16_t, 4> base_remembered_towns_{200, 200, 200, 200};
    int base_misc_town_ = -1; // town whose misc_i base_town_misc_ holds, or -1
    std::vector<ActiveVfx> vfx_;
    std::vector<FloatingText> floats_;
    uint32_t now_ms_ = 0;
    uint32_t hit_flash_ms_ = 0;
    bool fullscreen_ = false;
    std::mt19937 rng_{1997};

    bool show_minimap_ = false;
    bool noclip_ = false;
    bool full_bright_ = false;
    int anim_frame_ = 0;
    int hover_tx_ = 4;
    int hover_ty_ = 4;
    size_t test_sound_idx_ = 0;

    std::vector<std::string> transcript_;
};

} // namespace e3
