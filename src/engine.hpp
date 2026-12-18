#pragma once

#include "assets.hpp"
#include "ne_resources.hpp"
#include "world_data.hpp"

#include <SDL.h>

#include <random>
#include <string>
#include <vector>

namespace e3 {

enum class GameMode {
    Title,
    Outdoors,
    Town,
};

struct TalkTopic {
    std::string keyword;
    std::string response;
    SDL_Rect hit_rect{};
};

struct TalkState {
    bool active = false;
    uint16_t personality = 0;
    uint8_t species = 0;
    uint8_t facial_pic = 0;
    std::string title;
    std::string body;
    std::vector<TalkTopic> topics;
};

struct Config {
    std::filesystem::path data_dir = "EXILE3";
    std::filesystem::path save_file;
    std::filesystem::path screenshot_file;
    std::filesystem::path test_save_out;
    bool open_adjacent_talk = false;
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
    bool save_current_game(const std::filesystem::path& dest_path, std::string& error);

    void print_summary() const;

private:
    void load_save_slot(size_t idx);
    void enter_town(int town_id, int enter_dir);
    void exit_town();
    void move_player(int dx, int dy);
    void advance_turn();

    bool try_bump_terrain(int x, int y);
    void operate_nearby_door_or_lever();
    void start_talk(const TownCreature& npc);
    void try_talk_nearby();
    void attack_monster(TownCreature& m);
    void fire_ranged_at_nearest();
    void step_monsters();
    void init_creature_hp();

    bool can_see(int x0, int y0, int x1, int y1) const;
    bool pt_in_light(int x, int y) const;
    bool is_tile_visible(int tx, int ty) const;
    const TownCreature* monster_at(int x, int y) const;
    TownCreature* monster_at_mut(int x, int y);

    void render_title();
    void render_world();
    void render_stat_panel();
    void render_minimap();
    void render_talk_panel();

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
    int selected_pc_ = 0;
    int inv_scroll_ = 0;
    bool facing_left_ = false;

    GameMode mode_ = GameMode::Title;
    int out_x_ = 428;
    int out_y_ = 447;
    int town_id_ = 44;
    int town_x_ = 24;
    int town_y_ = 4;
    std::vector<uint8_t> town_terrain_; // mutable copy of active town terrain (doors/levers)
    std::vector<TownCreature> active_creatures_;

    TalkState talk_;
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
