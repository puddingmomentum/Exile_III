#pragma once

#include "assets.hpp"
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
};

struct AlchemyRecipe {
    std::string name;
    int min_skill = 1;
    int gold_cost = 15;
    int power = 1; // 0=cure, 1=heal, 2=poison_weap, 3=speed, 4=med_cure, 5=med_heal, 6=strength, 7=graymold
    uint8_t graphic_num = 30;
};

struct AlchemyState {
    bool active = false;
    std::vector<AlchemyRecipe> recipes;
    std::vector<SDL_Rect> hit_rects;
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
    void test_set_day(int day) { party_age_ = static_cast<uint32_t>((day - 1) * 3700); }
    void test_set_pword(int off, int16_t v) { set_pword(off, v); }
    int16_t test_pword(int off) const { return pword(off); }
    const std::string& test_talk_body() const { return talk_.body; }
    void test_talk_special(int node) { talk_special(node, TalkTopic{}); }
    void test_close_all_popups() { for (int i = 0; i < 64 && popup_.active; ++i) test_answer(false); }
    uint8_t test_pbyte(int off) const { return pbyte(off); }
    void test_set_pbyte(int off, uint8_t v) { set_pbyte(off, v); }
    uint8_t test_tile(int x, int y) const { return current_tile(x, y); }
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
    PcItem make_pc_item(const MasterItem& mi) const;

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
    void damage_party(int amount, const std::string& cause);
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
    void damage_pc(int pc, int amount);                         // FUN_10b0_9676
    void set_town_tile(int x, int y, uint8_t t);                // FUN_1080_1b76
    void swap_town_tile(int x, int y, uint8_t a, uint8_t b);    // FUN_1080_1b1f
    void move_party_in_town(int x, int y);                      // FUN_10c0_46a4
    void change_town(int town, int x, int y);                   // FUN_10c0_4a61
    void set_outdoor_pos(int cx, int cy, int x, int y);         // FUN_1040_2c2d
    void activate_group(int group, int attitude);               // FUN_1090_4053
    void add_job(int job);                                      // FUN_1008_3780
    void plot_text(int idx, int idx2);                          // FUN_1008_386f
    void on_monster_killed(const TownCreature& m);
    void apply_creature_start_rules(std::vector<TownCreature>& creatures, const Town& town) const;
    int town_level() const;                                     // atoi(string 30002 + 20 * town)
    void area_blast(std::pair<int, int> loc, int amount);       // FUN_1018_99f2 (approximation)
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
    int pc_at_combat(int x, int y) const;
    int active_x() const;
    int active_y() const;
    int roll_monster_damage(uint8_t species);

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
    void brew_recipe(size_t idx);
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

    TalkState talk_;
    PopupState popup_;
    std::deque<PendingPopup> popup_queue_; // popups shown while another is open wait here
    ContainerState container_;
    SpellBookState spells_;
    TargetState targeting_;
    AlchemyState alchemy_;
    SpecPanelState spec_panel_;
    SettingsState settings_;
    ItemInfoState item_info_;
    SaveMenuState save_menu_;
    SpellShopState spell_shop_;
    PartyCreateState create_;
    ShopState shop_;
    CharSheetState charsheet_;
    bool combat_mode_ = false;
    bool town_hostile_ = false;
    std::array<CombatPc, 6> combat_pcs_{};
    std::array<uint8_t, 60> spec_items_{};
    std::array<uint8_t, 300 * 10> stuff_done_{};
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
