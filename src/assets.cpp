#include "assets.hpp"

#include "ne_resources.hpp"
#include "world_data.hpp"

#include <algorithm>
#include <cstring>

namespace e3 {

Assets::~Assets() {
    unload();
}

void Assets::unload() {
    for (auto& [k, tex] : textures_) {
        if (tex) SDL_DestroyTexture(tex);
    }
    textures_.clear();
    ter_sheets_.fill(nullptr);
    monst_sheets_.fill(nullptr);
    ter_anim_ = start_ = ter_scrn_ = stat_area_ = text_bar_ = pcs_ = talk_port_ = tiny_obj_ = missiles_ = buttons_ = fields_ = mixed_ = nullptr;

    if (font_tiny_) { TTF_CloseFont(font_tiny_); font_tiny_ = nullptr; }
    if (font_small_) { TTF_CloseFont(font_small_); font_small_ = nullptr; }
    if (font_ui_) { TTF_CloseFont(font_ui_); font_ui_ = nullptr; }

    for (auto& [id, chunk] : sounds_) {
        if (chunk) Mix_FreeChunk(chunk);
    }
    sounds_.clear();
}

SDL_Texture* Assets::load_bmp(SDL_Renderer* renderer, const std::filesystem::path& dir,
                              const std::string& name, bool colorkey_white) {
    auto path = find_file_ci(dir, name);
    if (path.empty()) return nullptr;

    SDL_Surface* surf = SDL_LoadBMP(path.string().c_str());
    if (!surf) return nullptr;

    if (colorkey_white) {
        SDL_SetColorKey(surf, SDL_TRUE, SDL_MapRGB(surf->format, 255, 255, 255));
    }

    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surf);
    SDL_FreeSurface(surf);
    if (tex) {
        textures_[name] = tex;
    }
    return tex;
}

bool Assets::load(SDL_Renderer* renderer, const std::filesystem::path& data_dir,
                  const NeResources& ne, bool audio_enabled, std::string& error) {
    unload();

    for (int i = 0; i < 5; ++i) {
        ter_sheets_[static_cast<size_t>(i)] = load_bmp(renderer, data_dir, "TER" + std::to_string(i + 1) + ".BMP");
        if (!ter_sheets_[static_cast<size_t>(i)]) {
            error = "Missing terrain sheet TER" + std::to_string(i + 1) + ".BMP";
            return false;
        }
    }
    ter_anim_ = load_bmp(renderer, data_dir, "TERANIM.BMP");
    start_ = load_bmp(renderer, data_dir, "START.BMP");
    ter_scrn_ = load_bmp(renderer, data_dir, "TERSCRN.BMP");
    stat_area_ = load_bmp(renderer, data_dir, "STATAREA.BMP");
    text_bar_ = load_bmp(renderer, data_dir, "TEXTBAR.BMP");
    pcs_ = load_bmp(renderer, data_dir, "PCS.BMP", true);
    talk_port_ = load_bmp(renderer, data_dir, "TALKPORT.BMP");
    tiny_obj_ = load_bmp(renderer, data_dir, "TINYOBJ.BMP", true);
    missiles_ = load_bmp(renderer, data_dir, "MISSILES.BMP", true);
    buttons_ = load_bmp(renderer, data_dir, "BUTTONS.BMP");
    fields_ = load_bmp(renderer, data_dir, "FIELDS.BMP", true);
    mixed_ = load_bmp(renderer, data_dir, "MIXED.BMP", true);

    for (int i = 0; i < 9; ++i) {
        monst_sheets_[static_cast<size_t>(i)] =
            load_bmp(renderer, data_dir, "MONST" + std::to_string(i + 1) + ".BMP", true);
    }

    auto font_path = find_file_ci(data_dir, "MAIDWORD.TTF");
    if (!font_path.empty()) {
        font_tiny_ = TTF_OpenFont(font_path.string().c_str(), 11);
        font_small_ = TTF_OpenFont(font_path.string().c_str(), 13);
        font_ui_ = TTF_OpenFont(font_path.string().c_str(), 15);
    }

    if (audio_enabled) {
        for (const auto& entry : ne.entries_of_type(NeResources::kRtWave)) {
            auto bytes = ne.read_resource(entry);
            if (bytes.size() < 12) continue;
            if (std::memcmp(bytes.data(), "RIFF", 4) != 0) continue;
            const uint32_t riff_len =
                static_cast<uint32_t>(bytes[4] | (bytes[5] << 8) | (bytes[6] << 16) | (bytes[7] << 24));
            const size_t wav_len = std::min(bytes.size(), static_cast<size_t>(riff_len) + 8);
            SDL_RWops* rw = SDL_RWFromConstMem(bytes.data(), static_cast<int>(wav_len));
            if (!rw) continue;
            if (Mix_Chunk* chunk = Mix_LoadWAV_RW(rw, 1)) {
                sounds_[entry.res_id] = chunk;
            }
        }
    }

    return true;
}

SDL_Texture* Assets::terrain_sheet(int idx) const {
    if (idx < 0 || idx >= 5) return nullptr;
    return ter_sheets_[static_cast<size_t>(idx)];
}

SDL_Texture* Assets::monst_sheet(int idx) const {
    if (idx < 0 || idx >= 9) return nullptr;
    return monst_sheets_[static_cast<size_t>(idx)];
}

void Assets::play_sound(uint16_t res_id) const {
    auto it = sounds_.find(res_id);
    if (it != sounds_.end() && it->second) {
        Mix_PlayChannel(-1, it->second, 0);
    }
}

void Assets::set_sfx_volume(int vol) const {
    Mix_Volume(-1, std::clamp(vol, 0, MIX_MAX_VOLUME));
}

void Assets::draw_terrain(SDL_Renderer* renderer, const GameTables& tables,
                          uint8_t tile_id, int dx, int dy, int anim_frame) const {
    SDL_Rect dst{dx, dy, kTileW, kTileH};
    const uint16_t pic = tables.terrain_pic[tile_id];
    if (pic < 300) {
        const int sheet = pic / 50;
        const int local = pic % 50;
        const int col = local % 10;
        const int row = local / 10;
        SDL_Texture* tex = terrain_sheet(sheet);
        if (tex) {
            SDL_Rect src{col * kTileW, row * kTileH, kTileW, kTileH};
            SDL_RenderCopy(renderer, tex, &src, &dst);
            return;
        }
    } else if (ter_anim_) {
        // TERANIM.BMP (336x180): column-major groups of 5 rows x 4 animation frames
        const int idx = static_cast<int>(pic - 300);
        const int group = idx / 5;
        const int row = idx % 5;
        const int frame = anim_frame & 3;
        SDL_Rect src{(group * 4 + frame) * kTileW, row * kTileH, kTileW, kTileH};
        SDL_RenderCopy(renderer, ter_anim_, &src, &dst);
        return;
    }

    SDL_SetRenderDrawColor(renderer, static_cast<Uint8>(tile_id), 40, 80, 255);
    SDL_RenderFillRect(renderer, &dst);
}

void Assets::draw_pc(SDL_Renderer* renderer, int which_graphic, int dx, int dy, bool facing_left) const {
    if (!pcs_) return;
    const int wg = std::clamp(which_graphic, 0, 35);
    const int col = (wg / 8) * 2 + (facing_left ? 1 : 0);
    const int row = wg % 8;
    SDL_Rect src{col * kTileW, row * kTileH, kTileW, kTileH};
    SDL_Rect dst{dx, dy, kTileW, kTileH};
    SDL_RenderCopy(renderer, pcs_, &src, &dst);
}

void Assets::draw_monster_tile(SDL_Renderer* renderer, int pic_index, int dx, int dy, bool facing_left) const {
    if (pic_index <= 0 || pic_index >= 180) return;
    const int sheet = pic_index / 20;
    const int local = pic_index % 20;
    SDL_Texture* tex = monst_sheet(sheet);
    if (!tex) return;
    const int col = (local / 10) * 2 + (facing_left ? 1 : 0);
    const int row = local % 10;
    SDL_Rect src{col * kTileW, row * kTileH, kTileW, kTileH};
    SDL_Rect dst{dx, dy, kTileW, kTileH};
    SDL_RenderCopy(renderer, tex, &src, &dst);
}

void Assets::draw_talk_portrait(SDL_Renderer* renderer, int portrait_idx, int dx, int dy, int size) const {
    if (!talk_port_) return;
    const int idx = std::clamp(portrait_idx, 0, 58);
    const int col = idx % 10;
    const int row = idx / 10;
    SDL_Rect src{col * 32, row * 32, 32, 32};
    SDL_Rect dst{dx, dy, size, size};
    SDL_RenderCopy(renderer, talk_port_, &src, &dst);
}

void Assets::draw_tiny_obj(SDL_Renderer* renderer, int graphic_num, int dx, int dy) const {
    if (!tiny_obj_ || graphic_num < 0 || graphic_num >= 100) return;
    const int col = graphic_num % 10;
    const int row = graphic_num / 10;
    SDL_Rect src{col * 18, row * 18, 18, 18};
    SDL_Rect dst{dx, dy, 18, 18};
    SDL_RenderCopy(renderer, tiny_obj_, &src, &dst);
}

void Assets::draw_missile(SDL_Renderer* renderer, int row, int col, int dx, int dy) const {
    if (!missiles_ || row < 0 || row >= 16) return;
    const int c = col & 7;
    SDL_Rect src{c * 18 + 1, row * 18 + 1, 16, 16};
    SDL_Rect dst{dx, dy, 18, 18};
    SDL_RenderCopy(renderer, missiles_, &src, &dst);
}

void Assets::draw_button_bar(SDL_Renderer* renderer, int mode_row, int dx, int dy) const {
    if (!buttons_) return;
    const int r = std::clamp(mode_row, 0, 2);
    SDL_Rect src{0, r * 37, 258, 37};
    SDL_Rect dst{dx, dy, 258, 37};
    SDL_RenderCopy(renderer, buttons_, &src, &dst);
}

void Assets::draw_field(SDL_Renderer* renderer, int row, int col, int dx, int dy) const {
    if (!fields_ || row < 0 || row >= 7 || col < 0 || col >= 8) return;
    SDL_Rect src{col * kTileW, row * kTileH, kTileW, kTileH};
    SDL_Rect dst{dx, dy, kTileW, kTileH};
    SDL_RenderCopy(renderer, fields_, &src, &dst);
}

void Assets::draw_boat(SDL_Renderer* renderer, int frame, int dx, int dy) const {
    if (!mixed_) return;
    SDL_Rect src{61 + (frame & 3) * kTileW, 0, kTileW, kTileH};
    SDL_Rect dst{dx, dy, kTileW, kTileH};
    SDL_RenderCopy(renderer, mixed_, &src, &dst);
}

void Assets::draw_horse(SDL_Renderer* renderer, bool mounted, bool facing_left, int dx, int dy) const {
    if (!mixed_) return;
    const int sx = (mounted ? 61 : 117) + (facing_left ? kTileW : 0);
    const int sy = mounted ? 74 : 110;
    SDL_Rect src{sx, sy, kTileW, kTileH};
    SDL_Rect dst{dx, dy, kTileW, kTileH};
    SDL_RenderCopy(renderer, mixed_, &src, &dst);
}

void Assets::draw_text(SDL_Renderer* renderer, TTF_Font* font, const std::string& text,
                       int x, int y, SDL_Color color) const {
    if (!font || text.empty()) return;
    SDL_Surface* surf = TTF_RenderUTF8_Blended(font, text.c_str(), color);
    if (!surf) return;
    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surf);
    if (tex) {
        SDL_Rect dst{x, y, surf->w, surf->h};
        SDL_RenderCopy(renderer, tex, nullptr, &dst);
        SDL_DestroyTexture(tex);
    }
    SDL_FreeSurface(surf);
}

void Assets::draw_wrapped_text(SDL_Renderer* renderer, TTF_Font* font, const std::string& text,
                               int x, int y, int max_w, SDL_Color color) const {
    if (!font || text.empty()) return;
    SDL_Surface* surf = TTF_RenderUTF8_Blended_Wrapped(font, text.c_str(), color, static_cast<Uint32>(max_w));
    if (!surf) return;
    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surf);
    if (tex) {
        SDL_Rect dst{x, y, surf->w, surf->h};
        SDL_RenderCopy(renderer, tex, nullptr, &dst);
        SDL_DestroyTexture(tex);
    }
    SDL_FreeSurface(surf);
}

} // namespace e3
