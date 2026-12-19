#pragma once

#include <SDL.h>
#include <SDL_mixer.h>
#include <SDL_ttf.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>

namespace e3 {

class NeResources;
struct GameTables;

class Assets {
public:
    static constexpr int kTileW = 28;
    static constexpr int kTileH = 36;

    ~Assets();

    bool load(SDL_Renderer* renderer, const std::filesystem::path& data_dir,
              const NeResources& ne, bool audio_enabled, std::string& error);
    void unload();

    SDL_Texture* terrain_sheet(int idx) const;
    SDL_Texture* terrain_anim() const { return ter_anim_; }
    SDL_Texture* start_screen() const { return start_; }
    SDL_Texture* ter_screen() const { return ter_scrn_; }
    SDL_Texture* stat_area() const { return stat_area_; }
    SDL_Texture* text_bar() const { return text_bar_; }
    SDL_Texture* pcs() const { return pcs_; }
    SDL_Texture* talk_port() const { return talk_port_; }
    SDL_Texture* monst_sheet(int idx) const;

    TTF_Font* font_ui() const { return font_ui_; }
    TTF_Font* font_small() const { return font_small_; }
    TTF_Font* font_tiny() const { return font_tiny_; }

    void play_sound(uint16_t res_id) const;
    void set_sfx_volume(int vol) const;
    size_t loaded_sound_count() const { return sounds_.size(); }
    size_t loaded_texture_count() const { return textures_.size(); }

    void draw_terrain(SDL_Renderer* renderer, const GameTables& tables,
                      uint8_t tile_id, int dx, int dy, int anim_frame) const;
    void draw_pc(SDL_Renderer* renderer, int which_graphic, int dx, int dy, bool facing_left) const;
    void draw_monster_tile(SDL_Renderer* renderer, int pic_index, int dx, int dy, bool facing_left) const;
    void draw_talk_portrait(SDL_Renderer* renderer, int portrait_idx, int dx, int dy, int size = 48) const;
    void draw_tiny_obj(SDL_Renderer* renderer, int graphic_num, int dx, int dy) const;
    void draw_missile(SDL_Renderer* renderer, int row, int col, int dx, int dy) const;
    void draw_button_bar(SDL_Renderer* renderer, int mode_row, int dx, int dy) const;
    void draw_field(SDL_Renderer* renderer, int row, int col, int dx, int dy) const;
    void draw_boat(SDL_Renderer* renderer, int frame, int dx, int dy) const;
    void draw_horse(SDL_Renderer* renderer, bool mounted, bool facing_left, int dx, int dy) const;
    void draw_text(SDL_Renderer* renderer, TTF_Font* font, const std::string& text,
                   int x, int y, SDL_Color color) const;
    void draw_wrapped_text(SDL_Renderer* renderer, TTF_Font* font, const std::string& text,
                           int x, int y, int max_w, SDL_Color color) const;

private:
    SDL_Texture* load_bmp(SDL_Renderer* renderer, const std::filesystem::path& dir,
                          const std::string& name, bool colorkey_white = false);

    std::unordered_map<std::string, SDL_Texture*> textures_;
    std::array<SDL_Texture*, 5> ter_sheets_{};
    std::array<SDL_Texture*, 9> monst_sheets_{};
    SDL_Texture* ter_anim_ = nullptr;
    SDL_Texture* start_ = nullptr;
    SDL_Texture* ter_scrn_ = nullptr;
    SDL_Texture* stat_area_ = nullptr;
    SDL_Texture* text_bar_ = nullptr;
    SDL_Texture* pcs_ = nullptr;
    SDL_Texture* talk_port_ = nullptr;
    SDL_Texture* tiny_obj_ = nullptr;
    SDL_Texture* missiles_ = nullptr;
    SDL_Texture* buttons_ = nullptr;
    SDL_Texture* fields_ = nullptr;
    SDL_Texture* mixed_ = nullptr;

    TTF_Font* font_tiny_ = nullptr;
    TTF_Font* font_small_ = nullptr;
    TTF_Font* font_ui_ = nullptr;

    std::unordered_map<uint16_t, Mix_Chunk*> sounds_;
};

} // namespace e3
