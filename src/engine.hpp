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
    bool headless_check = false;
    int start_town = -1;
    int start_out_x = 120; // near Northwest Valorim / Krizsan area
    int start_out_y = 120;
};

class Engine {
public:
    static constexpr int kLogicalW = 640;
    static constexpr int kLogicalH = 480;
    static constexpr int kViewTiles = 9;
    static constexpr int kViewX = 24;
    static constexpr int kViewY = 42;

    bool init(const Config& cfg, std::string& error);
    void shutdown();

    void handle_event(const SDL_Event& ev, bool& running);
    void update(uint32_t ticks_ms);
    void render();

    void print_summary() const;

private:
    void move_player(int dx, int dy);
    void render_title();
    void render_world();
    void render_minimap();
    uint8_t current_tile(int x, int y) const;
    std::string terrain_name(uint8_t tile_id) const;
    SDL_Color minimap_color(uint8_t tile_id) const;
    void log(const std::string& msg);

    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    bool audio_ok_ = false;

    NeResources ne_;
    WorldData world_;
    Assets assets_;
    std::vector<SaveSummary> saves_;

    GameMode mode_ = GameMode::Title;
    int out_x_ = 120;
    int out_y_ = 120;
    int town_id_ = 0;
    int town_x_ = 32;
    int town_y_ = 32;
    bool show_minimap_ = false;
    int anim_frame_ = 0;
    int hover_tx_ = 4;
    int hover_ty_ = 4;
    size_t test_sound_idx_ = 0;

    std::vector<std::string> transcript_;
};

} // namespace e3
