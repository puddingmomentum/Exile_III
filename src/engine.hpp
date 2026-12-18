#pragma once

#include "assets.hpp"
#include "ne_resources.hpp"
#include "world_data.hpp"

#include <SDL.h>

#include <string>
#include <vector>

namespace e3 {

enum class GameMode {
    Title,
    Outdoors,
    Town,
};

struct Config {
    std::filesystem::path data_dir = "EXILE3";
    std::filesystem::path save_file;
    std::filesystem::path screenshot_file;
    bool headless_check = false;
    int start_town = -1;
    int start_out_x = 428; // Near Fort Emergence (sector 8,9)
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

    void print_summary() const;

private:
    void load_save_slot(size_t idx);
    void enter_town(int town_id, int enter_dir);
    void exit_town();
    void move_player(int dx, int dy);

    bool can_see(int x0, int y0, int x1, int y1) const;
    bool pt_in_light(int x, int y) const;
    bool is_tile_visible(int tx, int ty) const;
    const TownCreature* monster_at(int x, int y) const;

    void render_title();
    void render_world();
    void render_stat_panel();
    void render_minimap();

    uint8_t current_tile(int x, int y) const;
    std::string terrain_name(uint8_t tile_id) const;
    std::string monster_name(uint8_t species) const;
    SDL_Color minimap_color(uint8_t tile_id) const;
    void log(const std::string& msg);

    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    bool audio_ok_ = false;

    NeResources ne_;
    GameTables tables_;
    WorldData world_;
    Assets assets_;
    std::vector<SaveGame> saves_;

    // Active party state (populated from loaded .SAV or defaults)
    std::array<PcRecord, 6> party_pcs_{};
    uint32_t party_gold_ = 0;
    uint32_t party_food_ = 0;
    int party_day_ = 1;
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
    std::vector<TownCreature> active_creatures_;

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
