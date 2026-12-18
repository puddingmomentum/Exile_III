#include "engine.hpp"

#include <algorithm>
#include <cmath>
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

    if (!ne_.load_game_tables(tables_, error)) {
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

    // Load all .SAV files present in data_dir
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(cfg.data_dir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        auto ext = entry.path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (ext == ".sav") {
            SaveGame sg;
            std::string serr;
            if (world_.load_save(entry.path(), sg, serr)) {
                saves_.push_back(std::move(sg));
            }
        }
    }
    std::sort(saves_.begin(), saves_.end(),
              [](const SaveGame& a, const SaveGame& b) { return a.filename < b.filename; });

    // Pre-populate party HUD from first available save (or default placeholder)
    if (!saves_.empty()) {
        party_pcs_ = saves_[0].pcs;
        party_gold_ = saves_[0].gold;
        party_food_ = saves_[0].food;
        party_day_ = saves_[0].day();
        light_level_ = saves_[0].light_level;
    }

    out_x_ = std::clamp(cfg.start_out_x, 0, OutdoorSector::kGridWidth * OutdoorSector::kSize - 1);
    out_y_ = std::clamp(cfg.start_out_y, 0, OutdoorSector::kGridHeight * OutdoorSector::kSize - 1);

    if (!cfg.save_file.empty()) {
        std::error_code eq_ec;
        size_t found = saves_.size();
        for (size_t i = 0; i < saves_.size(); ++i) {
            if (std::filesystem::equivalent(saves_[i].path, cfg.save_file, eq_ec)) {
                found = i;
                break;
            }
        }
        if (found < saves_.size()) {
            load_save_slot(found);
        } else {
            SaveGame sg;
            if (!world_.load_save(cfg.save_file, sg, error)) {
                return false;
            }
            saves_.insert(saves_.begin(), std::move(sg));
            load_save_slot(0);
        }
    } else if (cfg.start_town >= 0 && cfg.start_town < Town::kStandardCount) {
        enter_town(cfg.start_town, 0);
    }

    log("Exile III C++ Engine (Milestone 2) ready.");
    log("Loaded " + std::to_string(world_.sector_count()) + " sectors, " +
        std::to_string(world_.town_count()) + " towns, " +
        std::to_string(world_.total_outdoor_exits()) + " entrances.");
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
    int anim_count = 0;
    int blocked_count = 0;
    for (int i = 0; i < 256; ++i) {
        if (tables_.terrain_pic[static_cast<size_t>(i)] >= 300) ++anim_count;
        if (tables_.is_impassable(static_cast<uint8_t>(i))) ++blocked_count;
    }
    int total_creatures = 0;
    for (int i = 0; i < Town::kStandardCount; ++i) {
        if (const auto* t = world_.town(i)) {
            total_creatures += static_cast<int>(t->creatures.size());
        }
    }

    std::cout << "Exile III C++ Engine (Milestone 2) Check OK\n"
              << "  NE Strings: " << ne_.string_count() << " | Dialogs: " << ne_.dialog_count()
              << " | Waves: " << ne_.wave_count() << " (loaded: " << assets_.loaded_sound_count() << ")\n"
              << "  GameTables: 256 terrains (" << anim_count << " animated, " << blocked_count
              << " impassable), 200 monsters, light thresholds=("
              << tables_.light_thresholds[0] << "," << tables_.light_thresholds[5] << ")\n"
              << "  Textures:   " << assets_.loaded_texture_count()
              << " | Font: " << (assets_.font_ui() ? "MAIDWORD.TTF" : "missing") << "\n"
              << "  Outdoors:   " << world_.sector_count() << " sectors, "
              << world_.total_outdoor_exits() << " town entrances\n"
              << "  Towns:      " << world_.town_count() << " towns, "
              << total_creatures << " placed creatures\n"
              << "  Saves:      " << saves_.size() << " files\n";
    for (const auto& s : saves_) {
        std::cout << "    - " << s.filename << " | Day " << s.day()
                  << " | Gold " << s.gold << " | Food " << s.food
                  << " | Light " << s.light_level << " | ";
        if (s.in_town) {
            std::cout << "Town #" << s.town_num << " @ (" << static_cast<int>(s.town_x)
                      << "," << static_cast<int>(s.town_y) << ") [" << s.town_monsters.size() << " active NPCs]";
        } else {
            std::cout << "Outdoors @ (" << s.world_out_x() << "," << s.world_out_y() << ")";
        }
        std::cout << " | Lead: " << s.pcs[0].name << " Lv" << s.pcs[0].level
                  << " (" << s.pcs[0].cur_health << "/" << s.pcs[0].max_health << " HP)\n";
    }
}

void Engine::log(const std::string& msg) {
    transcript_.push_back(msg);
    if (transcript_.size() > 30) {
        transcript_.erase(transcript_.begin());
    }
}

void Engine::load_save_slot(size_t idx) {
    if (idx >= saves_.size()) return;
    const auto& sg = saves_[idx];
    party_pcs_ = sg.pcs;
    party_gold_ = sg.gold;
    party_food_ = sg.food;
    party_day_ = sg.day();
    light_level_ = sg.light_level;
    selected_pc_ = 0;
    inv_scroll_ = 0;

    out_x_ = std::clamp(sg.world_out_x(), 0, OutdoorSector::kGridWidth * OutdoorSector::kSize - 1);
    out_y_ = std::clamp(sg.world_out_y(), 0, OutdoorSector::kGridHeight * OutdoorSector::kSize - 1);

    if (sg.in_town && sg.town_num >= 0 && sg.town_num < Town::kStandardCount) {
        town_id_ = sg.town_num;
        town_x_ = sg.town_x;
        town_y_ = sg.town_y;
        active_creatures_ = sg.town_monsters;
        if (active_creatures_.empty()) {
            if (const auto* t = world_.town(town_id_)) {
                active_creatures_ = t->creatures;
            }
        }
        mode_ = GameMode::Town;
        const auto* t = world_.town(town_id_);
        log("Loaded " + sg.filename + ": Town #" + std::to_string(town_id_) +
            (t ? " (" + t->display_name() + ")" : "") +
            " @ (" + std::to_string(town_x_) + "," + std::to_string(town_y_) + ")");
    } else {
        mode_ = GameMode::Outdoors;
        const auto* sec = world_.sector(out_x_ / OutdoorSector::kSize, out_y_ / OutdoorSector::kSize);
        log("Loaded " + sg.filename + ": " + (sec ? sec->name : "Outdoors") +
            " @ (" + std::to_string(out_x_) + "," + std::to_string(out_y_) + ")");
    }
}

void Engine::enter_town(int town_id, int enter_dir) {
    const auto* t = world_.town(town_id);
    if (!t) return;

    town_id_ = town_id;
    mode_ = GameMode::Town;
    active_creatures_ = t->creatures;

    // Pick start_loc matching entry direction (0=N, 1=E, 2=S, 3=W), with safe fallback
    const int dir = std::clamp(enter_dir, 0, 3);
    int sx = t->start_locs[static_cast<size_t>(dir)].first;
    int sy = t->start_locs[static_cast<size_t>(dir)].second;
    if ((sx == 0 && sy == 0) || sx >= t->size || sy >= t->size) {
        for (int d = 0; d < 4; ++d) {
            const int cx = t->start_locs[static_cast<size_t>(d)].first;
            const int cy = t->start_locs[static_cast<size_t>(d)].second;
            if ((cx != 0 || cy != 0) && cx < t->size && cy < t->size) {
                sx = cx;
                sy = cy;
                break;
            }
        }
    }
    if (sx == 0 && sy == 0) {
        sx = t->size / 2;
        sy = t->size / 2;
    }
    town_x_ = sx;
    town_y_ = sy;

    log("Entered Town #" + std::to_string(town_id_) + ": " + t->display_name() +
        (t->lighting_type > 0 ? " (Dark)" : ""));
}

void Engine::exit_town() {
    if (auto pos = world_.find_entrance_for_town(town_id_)) {
        out_x_ = pos->first;
        out_y_ = pos->second;
    }
    mode_ = GameMode::Outdoors;
    const auto* sec = world_.sector(out_x_ / OutdoorSector::kSize, out_y_ / OutdoorSector::kSize);
    log("Left town into " + (sec ? sec->name : std::string("Outdoors")) + ".");
}

const TownCreature* Engine::monster_at(int x, int y) const {
    if (mode_ != GameMode::Town) return nullptr;
    for (const auto& c : active_creatures_) {
        if (!c.active || c.species == 0) continue;
        const int w = tables_.monster_width(c.species);
        const int h = tables_.monster_height(c.species);
        if (x >= c.x && x < c.x + w && y >= c.y && y < c.y + h) {
            return &c;
        }
    }
    return nullptr;
}

void Engine::move_player(int dx, int dy) {
    if (dx < 0) facing_left_ = true;
    else if (dx > 0) facing_left_ = false;

    if (mode_ == GameMode::Outdoors) {
        const int max_x = OutdoorSector::kGridWidth * OutdoorSector::kSize - 1;
        const int max_y = OutdoorSector::kGridHeight * OutdoorSector::kSize - 1;
        const int nx = std::clamp(out_x_ + dx, 0, max_x);
        const int ny = std::clamp(out_y_ + dy, 0, max_y);

        // Stepping onto a town entrance enters that town directly
        if (auto dest_town = world_.find_outdoor_entrance(nx, ny)) {
            int dir = 0; // default North
            if (std::abs(dx) >= std::abs(dy)) {
                dir = (dx > 0) ? 3 : 1; // moving East enters West gate (3); West enters East (1)
            } else {
                dir = (dy > 0) ? 0 : 2; // moving South enters North gate (0); North enters South (2)
            }
            out_x_ = nx;
            out_y_ = ny;
            enter_town(*dest_town, dir);
            return;
        }

        const uint8_t tile = world_.world_outdoor_tile(nx, ny);
        if (!noclip_ && tables_.is_impassable(tile)) {
            log("Blocked: " + terrain_name(tile));
            return;
        }
        out_x_ = nx;
        out_y_ = ny;
    } else if (mode_ == GameMode::Town) {
        const auto* t = world_.town(town_id_);
        if (!t) return;
        const int nx = town_x_ + dx;
        const int ny = town_y_ + dy;

        if (!noclip_ && (nx < 0 || ny < 0 || nx >= t->size || ny >= t->size || t->is_out_of_bounds(nx, ny))) {
            exit_town();
            return;
        }

        const int cx = std::clamp(nx, 0, t->size - 1);
        const int cy = std::clamp(ny, 0, t->size - 1);
        if (!noclip_) {
            if (const auto* m = monster_at(cx, cy)) {
                log("Blocked by " + monster_name(m->species) + ".");
                return;
            }
            const uint8_t tile = t->tile_at(cx, cy);
            if (tables_.is_impassable(tile)) {
                log("Blocked: " + terrain_name(tile));
                return;
            }
        }
        town_x_ = cx;
        town_y_ = cy;
    }
}

bool Engine::can_see(int x0, int y0, int x1, int y1) const {
    if (full_bright_) return true;
    if (x0 == x1 && y0 == y1) return true;

    const int dx = x1 - x0;
    const int dy = y1 - y0;
    const int steps = std::max(std::abs(dx), std::abs(dy));
    int obs = 0;

    for (int i = 1; i < steps; ++i) {
        const int sx = x0 + static_cast<int>(std::lround(static_cast<double>(dx * i) / steps));
        const int sy = y0 + static_cast<int>(std::lround(static_cast<double>(dy * i) / steps));
        obs += tables_.obscurity(current_tile(sx, sy));
        if (obs >= 5) return false;
    }
    return true;
}

bool Engine::pt_in_light(int x, int y) const {
    if (full_bright_ || mode_ != GameMode::Town) return true;
    const auto* t = world_.town(town_id_);
    if (!t || t->lighting_type == 0) return true;
    if (t->is_lit_permanently(x, y)) return true;

    const double d = std::hypot(static_cast<double>(x - town_x_), static_cast<double>(y - town_y_));
    return static_cast<int>(d) <= tables_.light_radius(light_level_);
}

bool Engine::is_tile_visible(int tx, int ty) const {
    if (full_bright_) return true;
    const int cx = (mode_ == GameMode::Outdoors) ? out_x_ : town_x_;
    const int cy = (mode_ == GameMode::Outdoors) ? out_y_ : town_y_;
    if (!pt_in_light(tx, ty)) return false;
    return can_see(cx, cy, tx, ty);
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

    if (ev.type == SDL_MOUSEWHEEL && mode_ != GameMode::Title) {
        inv_scroll_ = std::max(0, inv_scroll_ - ev.wheel.y);
        return;
    }

    if (ev.type == SDL_MOUSEBUTTONDOWN) {
        const int mx = ev.button.x;
        const int my = ev.button.y;
        if (mode_ == GameMode::Title) {
            if (!saves_.empty()) {
                load_save_slot(0);
            } else {
                mode_ = GameMode::Outdoors;
            }
            return;
        }
        // Click on STATAREA PC rows (top box: y = kStatY + 17 .. kStatY + 95)
        if (mx >= kStatX && mx <= kStatX + 270 && my >= kStatY + 17 && my < kStatY + 95) {
            const int row = (my - (kStatY + 17)) / 13;
            if (row >= 0 && row < 6) {
                selected_pc_ = row;
                inv_scroll_ = 0;
            }
            return;
        }
        // Click on STATAREA "1 2 3 4 5 6" selector bar (y = kStatY + 239 .. kStatY + 257)
        if (mx >= kStatX && mx < kStatX + 168 && my >= kStatY + 239 && my <= kStatY + 257) {
            const int idx = (mx - kStatX) / 28;
            if (idx >= 0 && idx < 6) {
                selected_pc_ = idx;
                inv_scroll_ = 0;
            }
            return;
        }
        return;
    }

    if (ev.type != SDL_KEYDOWN) return;

    const SDL_Keycode key = ev.key.keysym.sym;
    if (mode_ == GameMode::Title) {
        if (key == SDLK_ESCAPE) running = false;
        else if (key == SDLK_RETURN || key == SDLK_SPACE) {
            if (!saves_.empty()) load_save_slot(0);
            else mode_ = GameMode::Outdoors;
        } else if (key == SDLK_t) {
            enter_town(town_id_, 0);
        } else if (key >= SDLK_1 && key <= SDLK_4) {
            const size_t slot = static_cast<size_t>(key - SDLK_1);
            if (slot < saves_.size()) load_save_slot(slot);
        }
        return;
    }

    if (key == SDLK_ESCAPE) {
        mode_ = GameMode::Title;
        return;
    }

    if (key >= SDLK_1 && key <= SDLK_6) {
        selected_pc_ = static_cast<int>(key - SDLK_1);
        inv_scroll_ = 0;
        return;
    }
    if (key >= SDLK_F5 && key <= SDLK_F8) {
        const size_t slot = static_cast<size_t>(key - SDLK_F5);
        if (slot < saves_.size()) load_save_slot(slot);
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
        case SDLK_PAGEUP: inv_scroll_ = std::max(0, inv_scroll_ - 3); break;
        case SDLK_PAGEDOWN: inv_scroll_ += 3; break;
        case SDLK_TAB:
            if (mode_ == GameMode::Outdoors) enter_town(town_id_, 0);
            else exit_town();
            break;
        case SDLK_LEFTBRACKET:
            if (mode_ == GameMode::Town) {
                enter_town((town_id_ + Town::kStandardCount - 1) % Town::kStandardCount, 0);
            }
            break;
        case SDLK_RIGHTBRACKET:
            if (mode_ == GameMode::Town) {
                enter_town((town_id_ + 1) % Town::kStandardCount, 0);
            }
            break;
        case SDLK_m:
            show_minimap_ = !show_minimap_;
            break;
        case SDLK_n:
            noclip_ = !noclip_;
            log(noclip_ ? "No-clip ON (walk through walls)." : "No-clip OFF (authentic collision).");
            break;
        case SDLK_v:
            full_bright_ = !full_bright_;
            log(full_bright_ ? "Full visibility ON (LOS/darkness bypassed)." : "Authentic LOS & lighting restored.");
            break;
        case SDLK_l:
            light_level_ = (light_level_ > 0) ? 0 : 120;
            log("Party light level: " + std::to_string(light_level_) +
                " (radius " + std::to_string(tables_.light_radius(light_level_)) + ").");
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

std::string Engine::monster_name(uint8_t species) const {
    return ne_.get_string_or(static_cast<uint16_t>(600 + species), "Creature #" + std::to_string(species));
}

SDL_Color Engine::minimap_color(uint8_t t) const {
    const uint8_t b = tables_.terrain_blocked[t];
    if (t >= 50 && t <= 62) return {40, 80, 170, 255};     // water
    if (t == 71 || t == 75 || t == 76) return {200, 75, 30, 255}; // animated water/lava
    if (b == 5) return {90, 80, 75, 255};                  // walls/mountains
    if (b == 1) return {150, 90, 140, 255};                // secret passage
    if (b == 4) return {40, 100, 45, 255};                 // trees/bushes
    if (b == 3) return {60, 95, 165, 255};                 // impassable transparent
    if (t <= 1) return {70, 65, 60, 255};                  // cave floor
    if (t <= 4) return {70, 135, 55, 255};                 // grass
    return {150, 135, 100, 255};
}

void Engine::render_title() {
    SDL_SetRenderDrawColor(renderer_, 10, 10, 16, 255);
    SDL_RenderClear(renderer_);
    if (auto* st = assets_.start_screen()) {
        SDL_Rect dst{0, 0, kLogicalW, kLogicalH};
        SDL_RenderCopy(renderer_, st, nullptr, &dst);
    }
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 210);
    SDL_Rect banner{36, 386, 568, 80};
    SDL_RenderFillRect(renderer_, &banner);
    SDL_SetRenderDrawColor(renderer_, 205, 180, 115, 255);
    SDL_RenderDrawRect(renderer_, &banner);

    assets_.draw_text(renderer_, assets_.font_ui(),
                      "Exile III C++ Engine (Milestone 2)  —  Enter/Click: Load Save  |  T: Town  |  Esc: Quit",
                      48, 396, {245, 225, 165, 255});

    std::ostringstream slots;
    slots << "Quick Load: ";
    for (size_t i = 0; i < saves_.size() && i < 4; ++i) {
        if (i > 0) slots << "  |  ";
        slots << "[" << (i + 1) << "] " << saves_[i].filename;
    }
    assets_.draw_text(renderer_, assets_.font_small(), slots.str(), 48, 424, {220, 220, 225, 255});
    assets_.draw_text(renderer_, assets_.font_tiny(),
                      "Includes exact terrain_pic/blocked tables, LOS & lighting, STATAREA party HUD, town entry, and NPCs.",
                      48, 446, {175, 180, 190, 255});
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

    // Highlight town entrances on outdoor minimap
    if (mode_ == GameMode::Outdoors) {
        if (const auto* sec = world_.sector(out_x_ / OutdoorSector::kSize, out_y_ / OutdoorSector::kSize)) {
            SDL_SetRenderDrawColor(renderer_, 255, 225, 40, 255);
            for (const auto& ex : sec->exits) {
                if (!ex.valid) continue;
                SDL_Rect m{ox + ex.x * scale, oy + ex.y * scale, scale, scale};
                SDL_RenderFillRect(renderer_, &m);
            }
        }
    } else {
        // Show active NPCs on town minimap
        SDL_SetRenderDrawColor(renderer_, 90, 220, 255, 255);
        for (const auto& c : active_creatures_) {
            if (!c.active || c.species == 0) continue;
            SDL_Rect m{ox + c.x * scale, oy + c.y * scale, scale, scale};
            SDL_RenderFillRect(renderer_, &m);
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

void Engine::render_stat_panel() {
    if (auto* sa = assets_.stat_area()) {
        SDL_Rect dst{kStatX, kStatY, 271, 398};
        SDL_RenderCopy(renderer_, sa, nullptr, &dst);
    } else {
        SDL_SetRenderDrawColor(renderer_, 235, 235, 235, 255);
        SDL_Rect dst{kStatX, kStatY, 271, 398};
        SDL_RenderFillRect(renderer_, &dst);
    }

    const SDL_Color black{15, 15, 20, 255};
    const SDL_Color blue{20, 45, 145, 255};
    const SDL_Color red{165, 25, 25, 255};
    const SDL_Color gray{95, 95, 105, 255};

    // 1. Party Stats box (y = kStatY + 18 .. kStatY + 96)
    for (int i = 0; i < 6; ++i) {
        const auto& pc = party_pcs_[static_cast<size_t>(i)];
        const int row_y = kStatY + 18 + i * 13;
        if (i == selected_pc_) {
            SDL_SetRenderDrawColor(renderer_, 215, 225, 248, 255);
            SDL_Rect hi{kStatX + 2, row_y, 267, 13};
            SDL_RenderFillRect(renderer_, &hi);
        }
        if (pc.main_status <= 0 || pc.name.empty()) {
            assets_.draw_text(renderer_, assets_.font_tiny(), std::to_string(i + 1) + ". (empty)",
                              kStatX + 6, row_y, gray);
            continue;
        }
        const SDL_Color name_col = (i == selected_pc_) ? blue : black;
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          std::to_string(i + 1) + ". " + pc.name, kStatX + 6, row_y, name_col);

        const SDL_Color hp_col = (pc.cur_health * 2 < pc.max_health) ? red : black;
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          std::to_string(pc.cur_health) + "/" + std::to_string(pc.max_health),
                          kStatX + 178, row_y, hp_col);
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          std::to_string(pc.cur_sp) + "/" + std::to_string(pc.max_sp),
                          kStatX + 224, row_y, black);
    }

    // 2. Food / Gold / Day bar (y = kStatY + 102)
    assets_.draw_text(renderer_, assets_.font_tiny(), std::to_string(party_food_), kStatX + 38, kStatY + 102, black);
    assets_.draw_text(renderer_, assets_.font_tiny(), std::to_string(party_gold_), kStatX + 106, kStatY + 102, black);
    assets_.draw_text(renderer_, assets_.font_tiny(), std::to_string(party_day_), kStatX + 174, kStatY + 102, black);

    // 3. Selected PC title bar (y = kStatY + 118) & Inventory box (y = kStatY + 135 .. kStatY + 236)
    const auto& sel = party_pcs_[static_cast<size_t>(selected_pc_)];
    if (sel.main_status > 0 && !sel.name.empty()) {
        const char* race_str = (sel.race == 1) ? "Nephilim" : (sel.race == 2 ? "Slith" : "Human");
        assets_.draw_text(renderer_, assets_.font_tiny(),
                          sel.name + "  Lv" + std::to_string(sel.level) + " " + race_str +
                              "  XP:" + std::to_string(sel.experience),
                          kStatX + 6, kStatY + 118, black);

        // Draw PC portrait inside top-right of inventory box
        assets_.draw_pc(renderer_, sel.which_graphic, kStatX + 220, kStatY + 138, false);

        const int max_rows = 7;
        const int max_scroll = std::max(0, static_cast<int>(sel.items.size()) - max_rows);
        if (inv_scroll_ > max_scroll) inv_scroll_ = max_scroll;

        for (int r = 0; r < max_rows; ++r) {
            const size_t idx = static_cast<size_t>(inv_scroll_ + r);
            if (idx >= sel.items.size()) break;
            const auto& it = sel.items[idx];
            const std::string label = (it.equipped ? "* " : "  ") +
                                      (it.full_name.empty() ? it.short_name : it.full_name);
            assets_.draw_text(renderer_, assets_.font_tiny(), label,
                              kStatX + 6, kStatY + 136 + r * 14, it.equipped ? blue : black);
        }
    }

    // 4. Transcript box (y = kStatY + 260 .. kStatY + 394, 9 lines, clipped cleanly inside scrollbar)
    SDL_Rect tclip{kStatX + 3, kStatY + 258, 250, 138};
    SDL_RenderSetClipRect(renderer_, &tclip);
    const size_t max_lines = 9;
    const size_t start = transcript_.size() > max_lines ? transcript_.size() - max_lines : 0;
    int ty = kStatY + 261;
    for (size_t i = start; i < transcript_.size(); ++i) {
        std::string line = transcript_[i];
        if (line.size() > 36) line = line.substr(0, 35) + "...";
        assets_.draw_text(renderer_, assets_.font_tiny(), line, kStatX + 6, ty, black);
        ty += 14;
    }
    SDL_RenderSetClipRect(renderer_, nullptr);
}

void Engine::render_world() {
    SDL_SetRenderDrawColor(renderer_, 34, 34, 42, 255);
    SDL_RenderClear(renderer_);

    // Top text bar
    if (auto* tb = assets_.text_bar()) {
        SDL_Rect dst{kViewX - 13, 10, 279, 21};
        SDL_RenderCopy(renderer_, tb, nullptr, &dst);
    }
    std::string header;
    if (mode_ == GameMode::Outdoors) {
        const auto* s = world_.sector(out_x_ / OutdoorSector::kSize, out_y_ / OutdoorSector::kSize);
        header = s ? s->name : "Outdoors";
    } else if (const auto* t = world_.town(town_id_)) {
        const std::string room = t->room_name_at(town_x_, town_y_);
        header = room.empty() ? ("T" + std::to_string(t->id) + ": " + t->display_name()) : room;
    }
    assets_.draw_text(renderer_, assets_.font_small(), header, kViewX - 6, 12, {20, 20, 20, 255});

    // Terrain frame
    if (auto* ts = assets_.ter_screen()) {
        SDL_Rect dst{kViewX - 13, kViewY - 13, 279, 351};
        SDL_RenderCopy(renderer_, ts, nullptr, &dst);
    }

    const int cx = (mode_ == GameMode::Outdoors) ? out_x_ : town_x_;
    const int cy = (mode_ == GameMode::Outdoors) ? out_y_ : town_y_;

    // Draw 9x9 terrain tiles with exact LOS + Town Lighting
    for (int vx = 0; vx < kViewTiles; ++vx) {
        for (int vy = 0; vy < kViewTiles; ++vy) {
            const int tx = cx + vx - 4;
            const int ty = cy + vy - 4;
            const int dx = kViewX + vx * Assets::kTileW;
            const int dy = kViewY + vy * Assets::kTileH;

            if (!is_tile_visible(tx, ty)) {
                SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
                SDL_Rect black_tile{dx, dy, Assets::kTileW, Assets::kTileH};
                SDL_RenderFillRect(renderer_, &black_tile);
                continue;
            }

            const uint8_t t = current_tile(tx, ty);
            assets_.draw_terrain(renderer_, tables_, t, dx, dy, anim_frame_);
        }
    }

    // Draw active town NPCs/monsters inside the visible 9x9 viewport
    if (mode_ == GameMode::Town) {
        for (const auto& c : active_creatures_) {
            if (!c.active || c.species == 0) continue;
            const int base_pic = tables_.monster_pic(c.species);
            const int w = tables_.monster_width(c.species);
            const int h = tables_.monster_height(c.species);
            const bool face_left = (c.x > town_x_);
            for (int my = 0; my < h; ++my) {
                for (int mx = 0; mx < w; ++mx) {
                    const int tx = c.x + mx;
                    const int ty = c.y + my;
                    const int vx = tx - cx + 4;
                    const int vy = ty - cy + 4;
                    if (vx < 0 || vx >= kViewTiles || vy < 0 || vy >= kViewTiles) continue;
                    if (!is_tile_visible(tx, ty)) continue;
                    const int sub_pic = base_pic + my * w + mx;
                    assets_.draw_monster_tile(renderer_, sub_pic,
                                              kViewX + vx * Assets::kTileW,
                                              kViewY + vy * Assets::kTileH,
                                              face_left);
                }
            }
        }
    }

    // Center PC sprite (selected party member!)
    const int lead_wg = party_pcs_[static_cast<size_t>(selected_pc_)].which_graphic;
    assets_.draw_pc(renderer_, lead_wg,
                    kViewX + 4 * Assets::kTileW, kViewY + 4 * Assets::kTileH, facing_left_);

    if (show_minimap_) {
        render_minimap();
    }

    // Classic STATAREA.BMP HUD on the right
    render_stat_panel();

    // Bottom-left inspector strip
    SDL_Rect ibox{11, 392, 316, 78};
    SDL_SetRenderDrawColor(renderer_, 20, 20, 26, 255);
    SDL_RenderFillRect(renderer_, &ibox);
    SDL_SetRenderDrawColor(renderer_, 140, 125, 90, 255);
    SDL_RenderDrawRect(renderer_, &ibox);

    const SDL_Color gold{235, 210, 145, 255};
    const SDL_Color white{225, 225, 225, 255};
    const SDL_Color dim{170, 175, 185, 255};

    const int htx = cx + hover_tx_ - 4;
    const int hty = cy + hover_ty_ - 4;
    std::string pos_str;
    if (mode_ == GameMode::Outdoors) {
        pos_str = "Outdoors (" + std::to_string(out_x_) + "," + std::to_string(out_y_) + ") Sec (" +
                  std::to_string(out_x_ / 48) + "," + std::to_string(out_y_ / 48) + ")";
    } else {
        const auto* t = world_.town(town_id_);
        pos_str = "Town #" + std::to_string(town_id_) + " (" + std::to_string(town_x_) + "," +
                  std::to_string(town_y_) + ") " +
                  (t && t->lighting_type > 0 ? "[Dark L=" + std::to_string(light_level_) + "]" : "[Lit]");
    }
    if (noclip_) pos_str += " [NOCLIP]";
    if (full_bright_) pos_str += " [FULLVIS]";
    assets_.draw_text(renderer_, assets_.font_tiny(), pos_str, 18, 398, gold);

    std::string hover_str = "Look: " + terrain_name(current_tile(htx, hty)) +
                            " (#" + std::to_string(current_tile(htx, hty)) + ")";
    if (const auto* m = monster_at(htx, hty)) {
        hover_str += " | " + monster_name(m->species);
    } else if (mode_ == GameMode::Outdoors) {
        if (auto dest = world_.find_outdoor_entrance(htx, hty)) {
            if (const auto* dt = world_.town(*dest)) {
                hover_str += " -> " + dt->display_name();
            }
        }
    }
    assets_.draw_text(renderer_, assets_.font_tiny(), hover_str, 18, 415, white);
    assets_.draw_text(renderer_, assets_.font_tiny(),
                      "1-6: PC | L: Light | N: NoClip | V: FullVis | M: Map",
                      18, 434, dim);
    assets_.draw_text(renderer_, assets_.font_tiny(),
                      "WASD/Arrows: Move (Shift=8) | Tab: Mode | [/]: Town",
                      18, 450, dim);

    // Bottom-right quick status under STATAREA
    SDL_Rect rbox{kStatX, 414, 271, 56};
    SDL_SetRenderDrawColor(renderer_, 20, 20, 26, 255);
    SDL_RenderFillRect(renderer_, &rbox);
    SDL_SetRenderDrawColor(renderer_, 140, 125, 90, 255);
    SDL_RenderDrawRect(renderer_, &rbox);

    assets_.draw_text(renderer_, assets_.font_tiny(), "Loaded Save Slots (F5-F8):", kStatX + 8, 420, gold);
    std::string sline1, sline2;
    for (size_t i = 0; i < saves_.size() && i < 4; ++i) {
        std::string item = "F" + std::to_string(5 + i) + ":" + saves_[i].filename;
        if (i < 2) {
            if (!sline1.empty()) sline1 += "  ";
            sline1 += item;
        } else {
            if (!sline2.empty()) sline2 += "  ";
            sline2 += item;
        }
    }
    assets_.draw_text(renderer_, assets_.font_tiny(), sline1, kStatX + 8, 436, dim);
    assets_.draw_text(renderer_, assets_.font_tiny(), sline2, kStatX + 8, 451, dim);
}

void Engine::render() {
    if (mode_ == GameMode::Title) {
        render_title();
    } else {
        render_world();
    }
    SDL_RenderPresent(renderer_);
}

bool Engine::save_screenshot(const std::filesystem::path& path) const {
    SDL_Surface* surf = SDL_CreateRGBSurfaceWithFormat(0, kLogicalW, kLogicalH, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!surf) return false;
    const bool ok = (SDL_RenderReadPixels(renderer_, nullptr, surf->format->format, surf->pixels, surf->pitch) == 0) &&
                    (SDL_SaveBMP(surf, path.string().c_str()) == 0);
    SDL_FreeSurface(surf);
    return ok;
}

} // namespace e3
