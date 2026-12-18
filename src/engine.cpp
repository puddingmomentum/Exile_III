#include "engine.hpp"

#include <algorithm>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace e3 {

bool Engine::init(const Config& cfg, std::string& error) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
        if (SDL_Init(SDL_INIT_VIDEO) != 0) {
            error = std::string("SDL_Init failed: ") + SDL_GetError();
            return false;
        }
    } else if (Mix_OpenAudio(22050, AUDIO_S16SYS, 1, 1024) == 0) {
        audio_ok_ = true;
    }

    if (TTF_Init() != 0) {
        error = std::string("TTF_Init failed: ") + TTF_GetError();
        return false;
    }

    const Uint32 win_flags = cfg.headless_check
                                 ? SDL_WINDOW_HIDDEN
                                 : (SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    window_ = SDL_CreateWindow("Exile III: Ruined World (C++ Re-implementation)",
                               SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               cfg.headless_check ? kLogicalW : 960,
                               cfg.headless_check ? kLogicalH : 720,
                               win_flags);
    if (!window_) {
        error = std::string("SDL_CreateWindow failed: ") + SDL_GetError();
        return false;
    }

    renderer_ = SDL_CreateRenderer(window_, -1,
                                   cfg.headless_check ? SDL_RENDERER_SOFTWARE
                                                      : (SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC));
    if (!renderer_) {
        renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!renderer_) {
        error = std::string("SDL_CreateRenderer failed: ") + SDL_GetError();
        return false;
    }
    SDL_RenderSetLogicalSize(renderer_, kLogicalW, kLogicalH);

    auto exe_path = find_file_ci(cfg.data_dir, "EXILE3.EXE");
    if (exe_path.empty() || !ne_.load(exe_path, error)) {
        if (error.empty()) error = "EXILE3.EXE not found in " + cfg.data_dir.string();
        return false;
    }

    auto out_path = find_file_ci(cfg.data_dir, "OUTDOOR.DAT");
    if (out_path.empty() || !world_.load_outdoors(out_path, error)) {
        if (error.empty()) error = "OUTDOOR.DAT not found in " + cfg.data_dir.string();
        return false;
    }

    auto town_path = find_file_ci(cfg.data_dir, "TOWN.DAT");
    if (town_path.empty() || !world_.load_towns(town_path, error)) {
        if (error.empty()) error = "TOWN.DAT not found in " + cfg.data_dir.string();
        return false;
    }

    if (!assets_.load(renderer_, cfg.data_dir, ne_, audio_ok_, error)) {
        return false;
    }

    // Load any .SAV files present for inspection
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(cfg.data_dir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        auto ext = entry.path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (ext == ".sav") {
            SaveSummary s;
            std::string serr;
            if (world_.load_save(entry.path(), s, serr)) {
                saves_.push_back(std::move(s));
            }
        }
    }
    std::sort(saves_.begin(), saves_.end(),
              [](const SaveSummary& a, const SaveSummary& b) { return a.filename < b.filename; });

    out_x_ = std::clamp(cfg.start_out_x, 0, OutdoorSector::kGridWidth * OutdoorSector::kSize - 1);
    out_y_ = std::clamp(cfg.start_out_y, 0, OutdoorSector::kGridHeight * OutdoorSector::kSize - 1);
    if (cfg.start_town >= 0 && cfg.start_town < Town::kStandardCount) {
        town_id_ = cfg.start_town;
        if (const auto* t = world_.town(town_id_)) {
            town_x_ = t->size / 2;
            town_y_ = t->size / 2;
        }
        mode_ = GameMode::Town;
    }

    log("Loaded Exile III data: " + std::to_string(world_.sector_count()) + " outdoor sectors, " +
        std::to_string(world_.town_count()) + " towns, " + std::to_string(ne_.string_count()) + " strings.");
    log("WASD/Arrows: move (Shift=fast) | Tab: Town/Out | [/]: Town | M: Map | F: SFX");
    return true;
}

void Engine::shutdown() {
    assets_.unload();
    if (renderer_) { SDL_DestroyRenderer(renderer_); renderer_ = nullptr; }
    if (window_) { SDL_DestroyWindow(window_); window_ = nullptr; }
    if (audio_ok_) { Mix_CloseAudio(); audio_ok_ = false; }
    TTF_Quit();
    SDL_Quit();
}

void Engine::print_summary() const {
    std::cout << "Exile III C++ Engine Check OK\n"
              << "  NE Strings: " << ne_.string_count() << "\n"
              << "  NE Dialogs: " << ne_.dialog_count() << "\n"
              << "  NE Waves:   " << ne_.wave_count() << " (loaded into mixer: " << assets_.loaded_sound_count() << ")\n"
              << "  Textures:   " << assets_.loaded_texture_count() << "\n"
              << "  Font:       " << (assets_.font_ui() ? "MAIDWORD.TTF loaded" : "missing") << "\n"
              << "  Outdoors:   " << world_.sector_count() << " sectors ("
              << OutdoorSector::kGridWidth << "x" << OutdoorSector::kGridHeight << ")\n"
              << "  Towns:      " << world_.town_count() << " standard towns (0..119)\n"
              << "  Saves:      " << saves_.size() << " files\n";
    for (const auto& s : saves_) {
        std::cout << "    - " << s.filename << " flags=("
                  << std::hex << "0x" << s.flags[0] << ", 0x" << s.flags[1] << ", 0x" << s.flags[2]
                  << std::dec << ") decoded=" << s.decoded.size() << "B\n";
    }
}

void Engine::log(const std::string& msg) {
    transcript_.push_back(msg);
    if (transcript_.size() > 6) {
        transcript_.erase(transcript_.begin());
    }
}

void Engine::move_player(int dx, int dy) {
    if (mode_ == GameMode::Outdoors) {
        const int max_x = OutdoorSector::kGridWidth * OutdoorSector::kSize - 1;
        const int max_y = OutdoorSector::kGridHeight * OutdoorSector::kSize - 1;
        out_x_ = std::clamp(out_x_ + dx, 0, max_x);
        out_y_ = std::clamp(out_y_ + dy, 0, max_y);
    } else if (mode_ == GameMode::Town) {
        if (const auto* t = world_.town(town_id_)) {
            town_x_ = std::clamp(town_x_ + dx, 0, t->size - 1);
            town_y_ = std::clamp(town_y_ + dy, 0, t->size - 1);
        }
    }
}

void Engine::handle_event(const SDL_Event& ev, bool& running) {
    if (ev.type == SDL_QUIT) {
        running = false;
        return;
    }

    if (ev.type == SDL_MOUSEMOTION && mode_ != GameMode::Title) {
        const int rx = ev.motion.x - kViewX;
        const int ry = ev.motion.y - kViewY;
        if (rx >= 0 && ry >= 0 && rx < kViewTiles * Assets::kTileW && ry < kViewTiles * Assets::kTileH) {
            hover_tx_ = rx / Assets::kTileW;
            hover_ty_ = ry / Assets::kTileH;
        }
        return;
    }

    if (ev.type == SDL_MOUSEBUTTONDOWN && mode_ == GameMode::Title) {
        mode_ = GameMode::Outdoors;
        return;
    }

    if (ev.type != SDL_KEYDOWN) return;

    const SDL_Keycode key = ev.key.keysym.sym;
    if (mode_ == GameMode::Title) {
        if (key == SDLK_ESCAPE) running = false;
        else if (key == SDLK_RETURN || key == SDLK_SPACE) mode_ = GameMode::Outdoors;
        else if (key == SDLK_t) mode_ = GameMode::Town;
        return;
    }

    if (key == SDLK_ESCAPE) {
        mode_ = GameMode::Title;
        return;
    }

    const int step = (ev.key.keysym.mod & KMOD_SHIFT) ? 8 : 1;
    switch (key) {
        case SDLK_UP: case SDLK_w: case SDLK_KP_8: move_player(0, -step); break;
        case SDLK_DOWN: case SDLK_s: case SDLK_KP_2: move_player(0, step); break;
        case SDLK_LEFT: case SDLK_a: case SDLK_KP_4: move_player(-step, 0); break;
        case SDLK_RIGHT: case SDLK_d: case SDLK_KP_6: move_player(step, 0); break;
        case SDLK_q: case SDLK_KP_7: move_player(-step, -step); break;
        case SDLK_e: case SDLK_KP_9: move_player(step, -step); break;
        case SDLK_z: case SDLK_KP_1: move_player(-step, step); break;
        case SDLK_c: case SDLK_KP_3: move_player(step, step); break;
        case SDLK_TAB:
            mode_ = (mode_ == GameMode::Outdoors) ? GameMode::Town : GameMode::Outdoors;
            log(mode_ == GameMode::Town ? "Switched to Town explorer." : "Switched to Outdoor explorer.");
            break;
        case SDLK_LEFTBRACKET:
            if (mode_ == GameMode::Town) {
                town_id_ = (town_id_ + Town::kStandardCount - 1) % Town::kStandardCount;
                if (const auto* t = world_.town(town_id_)) { town_x_ = t->size / 2; town_y_ = t->size / 2; }
                log("Town #" + std::to_string(town_id_) + ": " + world_.town(town_id_)->display_name());
            }
            break;
        case SDLK_RIGHTBRACKET:
            if (mode_ == GameMode::Town) {
                town_id_ = (town_id_ + 1) % Town::kStandardCount;
                if (const auto* t = world_.town(town_id_)) { town_x_ = t->size / 2; town_y_ = t->size / 2; }
                log("Town #" + std::to_string(town_id_) + ": " + world_.town(town_id_)->display_name());
            }
            break;
        case SDLK_m:
            show_minimap_ = !show_minimap_;
            break;
        case SDLK_f: {
            const auto& waves = ne_.entries_of_type(NeResources::kRtWave);
            if (!waves.empty()) {
                const uint16_t rid = waves[test_sound_idx_ % waves.size()].res_id;
                assets_.play_sound(rid);
                log("Playing sound resource #" + std::to_string(rid));
                test_sound_idx_ = (test_sound_idx_ + 1) % waves.size();
            }
            break;
        }
        default: break;
    }
}

void Engine::update(uint32_t ticks_ms) {
    anim_frame_ = static_cast<int>((ticks_ms / 250) & 3);
}

uint8_t Engine::current_tile(int x, int y) const {
    if (mode_ == GameMode::Outdoors) {
        return world_.world_outdoor_tile(x, y);
    }
    if (const auto* t = world_.town(town_id_)) {
        return t->tile_at(x, y);
    }
    return 0;
}

std::string Engine::terrain_name(uint8_t tile_id) const {
    return ne_.get_string_or(static_cast<uint16_t>(301 + tile_id), "Tile " + std::to_string(tile_id));
}

SDL_Color Engine::minimap_color(uint8_t t) const {
    if (t <= 1) return {70, 65, 60, 255};      // cave floor
    if (t <= 4) return {65, 130, 55, 255};     // grass
    if (t <= 22) return {105, 85, 70, 255};    // cave wall
    if (t <= 35) return {130, 125, 120, 255};  // mountains
    if (t <= 49) return {125, 115, 75, 255};   // hills
    if (t <= 64) return {40, 80, 165, 255};    // water
    if (t <= 89) return {145, 130, 95, 255};   // roads/floors
    if (t <= 110) return {40, 95, 40, 255};    // trees/forest
    return {170, 150, 120, 255};
}

void Engine::render_title() {
    SDL_SetRenderDrawColor(renderer_, 10, 10, 16, 255);
    SDL_RenderClear(renderer_);
    if (auto* st = assets_.start_screen()) {
        SDL_Rect dst{0, 0, kLogicalW, kLogicalH};
        SDL_RenderCopy(renderer_, st, nullptr, &dst);
    }
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 190);
    SDL_Rect banner{60, 412, 520, 48};
    SDL_RenderFillRect(renderer_, &banner);
    SDL_SetRenderDrawColor(renderer_, 200, 175, 110, 255);
    SDL_RenderDrawRect(renderer_, &banner);
    assets_.draw_text(renderer_, assets_.font_ui(),
                      "C++ Engine (Milestone 1)  |  Enter/Click: Outdoors  |  T: Towns  |  Esc: Quit",
                      82, 428, {240, 225, 170, 255});
}

void Engine::render_minimap() {
    const int dim = (mode_ == GameMode::Outdoors) ? OutdoorSector::kSize
                                                  : (world_.town(town_id_) ? world_.town(town_id_)->size : 64);
    const int scale = (dim == 32) ? 6 : (dim == 48 ? 4 : 3);
    const int mw = dim * scale;
    const int mh = dim * scale;
    const int ox = kViewX + (kViewTiles * Assets::kTileW - mw) / 2;
    const int oy = kViewY + (kViewTiles * Assets::kTileH - mh) / 2;

    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 240);
    SDL_Rect bg{ox - 4, oy - 4, mw + 8, mh + 8};
    SDL_RenderFillRect(renderer_, &bg);

    const int sx = (out_x_ / OutdoorSector::kSize) * OutdoorSector::kSize;
    const int sy = (out_y_ / OutdoorSector::kSize) * OutdoorSector::kSize;
    for (int x = 0; x < dim; ++x) {
        for (int y = 0; y < dim; ++y) {
            const uint8_t t = (mode_ == GameMode::Outdoors) ? world_.world_outdoor_tile(sx + x, sy + y)
                                                            : current_tile(x, y);
            const auto c = minimap_color(t);
            SDL_SetRenderDrawColor(renderer_, c.r, c.g, c.b, 255);
            SDL_Rect px{ox + x * scale, oy + y * scale, scale, scale};
            SDL_RenderFillRect(renderer_, &px);
        }
    }

    const int px = (mode_ == GameMode::Outdoors) ? (out_x_ % OutdoorSector::kSize) : town_x_;
    const int py = (mode_ == GameMode::Outdoors) ? (out_y_ % OutdoorSector::kSize) : town_y_;
    SDL_SetRenderDrawColor(renderer_, 255, 40, 40, 255);
    SDL_Rect marker{ox + px * scale - 1, oy + py * scale - 1, scale + 2, scale + 2};
    SDL_RenderFillRect(renderer_, &marker);
    SDL_SetRenderDrawColor(renderer_, 220, 200, 140, 255);
    SDL_RenderDrawRect(renderer_, &bg);
}

void Engine::render_world() {
    SDL_SetRenderDrawColor(renderer_, 32, 32, 38, 255);
    SDL_RenderClear(renderer_);

    // Top text bar
    if (auto* tb = assets_.text_bar()) {
        SDL_Rect dst{kViewX - 13, 12, 279, 21};
        SDL_RenderCopy(renderer_, tb, nullptr, &dst);
    }
    std::string header;
    if (mode_ == GameMode::Outdoors) {
        const auto* s = world_.sector(out_x_ / OutdoorSector::kSize, out_y_ / OutdoorSector::kSize);
        header = s ? s->name : "Outdoors";
    } else if (const auto* t = world_.town(town_id_)) {
        header = "T" + std::to_string(t->id) + " (" + std::to_string(t->size) + "): " + t->display_name();
    }
    assets_.draw_text(renderer_, assets_.font_small(), header, kViewX - 6, 15, {20, 20, 20, 255});

    // Terrain frame
    if (auto* ts = assets_.ter_screen()) {
        SDL_Rect dst{kViewX - 13, kViewY - 13, 279, 351};
        SDL_RenderCopy(renderer_, ts, nullptr, &dst);
    }

    const int cx = (mode_ == GameMode::Outdoors) ? out_x_ : town_x_;
    const int cy = (mode_ == GameMode::Outdoors) ? out_y_ : town_y_;
    for (int vx = 0; vx < kViewTiles; ++vx) {
        for (int vy = 0; vy < kViewTiles; ++vy) {
            const uint8_t t = current_tile(cx + vx - 4, cy + vy - 4);
            assets_.draw_terrain(renderer_, t, kViewX + vx * Assets::kTileW,
                                 kViewY + vy * Assets::kTileH, anim_frame_);
        }
    }

    // Center PC marker
    if (auto* pcs = assets_.pcs()) {
        SDL_Rect src{0, 0, Assets::kTileW, Assets::kTileH};
        SDL_Rect dst{kViewX + 4 * Assets::kTileW, kViewY + 4 * Assets::kTileH,
                     Assets::kTileW, Assets::kTileH};
        SDL_RenderCopy(renderer_, pcs, &src, &dst);
    } else {
        SDL_SetRenderDrawColor(renderer_, 255, 255, 0, 255);
        SDL_Rect dst{kViewX + 4 * Assets::kTileW + 6, kViewY + 4 * Assets::kTileH + 6, 16, 24};
        SDL_RenderDrawRect(renderer_, &dst);
    }

    if (show_minimap_) {
        render_minimap();
    }

    // Right status panel
    const int rx = 340;
    const int ry = 12;
    SDL_SetRenderDrawColor(renderer_, 22, 22, 28, 255);
    SDL_Rect panel{rx, ry, 286, 368};
    SDL_RenderFillRect(renderer_, &panel);
    SDL_SetRenderDrawColor(renderer_, 150, 130, 90, 255);
    SDL_RenderDrawRect(renderer_, &panel);

    const SDL_Color gold{235, 210, 145, 255};
    const SDL_Color white{225, 225, 225, 255};
    const SDL_Color dim{170, 170, 180, 255};

    int y = ry + 12;
    assets_.draw_text(renderer_, assets_.font_ui(), "EXILE III — INSPECTOR", rx + 12, y, gold);
    y += 26;

    if (mode_ == GameMode::Outdoors) {
        const int gx = out_x_ / OutdoorSector::kSize;
        const int gy = out_y_ / OutdoorSector::kSize;
        assets_.draw_text(renderer_, assets_.font_small(),
                          "Mode: Outdoors (9x10 sectors)", rx + 12, y, white); y += 18;
        assets_.draw_text(renderer_, assets_.font_small(),
                          "Sector: (" + std::to_string(gx) + ", " + std::to_string(gy) + ")", rx + 12, y, white); y += 18;
        assets_.draw_text(renderer_, assets_.font_small(),
                          "Local: (" + std::to_string(out_x_ % 48) + ", " + std::to_string(out_y_ % 48) +
                          ")  World: (" + std::to_string(out_x_) + ", " + std::to_string(out_y_) + ")",
                          rx + 12, y, white); y += 22;
    } else {
        const auto* t = world_.town(town_id_);
        assets_.draw_text(renderer_, assets_.font_small(),
                          "Mode: Town #" + std::to_string(town_id_) + " / 119 (" +
                          std::to_string(t ? t->size : 0) + "x" + std::to_string(t ? t->size : 0) + ")",
                          rx + 12, y, white); y += 18;
        assets_.draw_text(renderer_, assets_.font_small(),
                          "Pos: (" + std::to_string(town_x_) + ", " + std::to_string(town_y_) + ")",
                          rx + 12, y, white); y += 22;
    }

    const uint8_t stand_t = current_tile(cx, cy);
    const uint8_t hover_t = current_tile(cx + hover_tx_ - 4, cy + hover_ty_ - 4);
    assets_.draw_text(renderer_, assets_.font_small(),
                      "Standing: " + terrain_name(stand_t) + " (#" + std::to_string(stand_t) + ")",
                      rx + 12, y, white); y += 18;
    assets_.draw_text(renderer_, assets_.font_small(),
                      "Hovered:  " + terrain_name(hover_t) + " (#" + std::to_string(hover_t) + ")",
                      rx + 12, y, dim); y += 26;

    assets_.draw_text(renderer_, assets_.font_small(), "Save Files Detected:", rx + 12, y, gold); y += 18;
    for (const auto& s : saves_) {
        std::ostringstream oss;
        oss << s.filename << " [0x" << std::hex << s.flags[0] << "]";
        assets_.draw_text(renderer_, assets_.font_small(), oss.str(), rx + 18, y, dim);
        y += 16;
    }
    y += 14;

    assets_.draw_text(renderer_, assets_.font_small(), "Controls:", rx + 12, y, gold); y += 18;
    assets_.draw_text(renderer_, assets_.font_small(), "WASD / Arrows / QEZC : Move", rx + 18, y, dim); y += 16;
    assets_.draw_text(renderer_, assets_.font_small(), "Hold Shift : Move 8 tiles", rx + 18, y, dim); y += 16;
    assets_.draw_text(renderer_, assets_.font_small(), "Tab : Outdoors / Town", rx + 18, y, dim); y += 16;
    assets_.draw_text(renderer_, assets_.font_small(), "[ / ] : Prev / Next town", rx + 18, y, dim); y += 16;
    assets_.draw_text(renderer_, assets_.font_small(), "M : Minimap   F : Test SFX", rx + 18, y, dim); y += 16;
    assets_.draw_text(renderer_, assets_.font_small(), "Esc : Title screen", rx + 18, y, dim);

    // Bottom transcript box
    SDL_Rect tbox{12, 392, 614, 76};
    SDL_SetRenderDrawColor(renderer_, 16, 16, 20, 255);
    SDL_RenderFillRect(renderer_, &tbox);
    SDL_SetRenderDrawColor(renderer_, 150, 130, 90, 255);
    SDL_RenderDrawRect(renderer_, &tbox);

    int ty = 398;
    for (size_t i = transcript_.size() > 4 ? transcript_.size() - 4 : 0; i < transcript_.size(); ++i) {
        assets_.draw_text(renderer_, assets_.font_small(), transcript_[i], 20, ty, white);
        ty += 16;
    }
}

void Engine::render() {
    if (mode_ == GameMode::Title) {
        render_title();
    } else {
        render_world();
    }
    SDL_RenderPresent(renderer_);
}

} // namespace e3
