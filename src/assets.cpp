#include "assets.hpp"

#include "ne_resources.hpp"
#include "world_data.hpp"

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
    ter_anim_ = start_ = ter_scrn_ = stat_area_ = text_bar_ = pcs_ = nullptr;

    if (font_ui_) { TTF_CloseFont(font_ui_); font_ui_ = nullptr; }
    if (font_small_) { TTF_CloseFont(font_small_); font_small_ = nullptr; }
    if (font_title_) { TTF_CloseFont(font_title_); font_title_ = nullptr; }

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

    for (int i = 0; i < 9; ++i) {
        monst_sheets_[static_cast<size_t>(i)] =
            load_bmp(renderer, data_dir, "MONST" + std::to_string(i + 1) + ".BMP", true);
    }

    auto font_path = find_file_ci(data_dir, "MAIDWORD.TTF");
    if (!font_path.empty()) {
        font_small_ = TTF_OpenFont(font_path.string().c_str(), 12);
        font_ui_ = TTF_OpenFont(font_path.string().c_str(), 15);
        font_title_ = TTF_OpenFont(font_path.string().c_str(), 24);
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

void Assets::draw_terrain(SDL_Renderer* renderer, uint8_t tile_id, int dx, int dy, int anim_frame) const {
    SDL_Rect dst{dx, dy, kTileW, kTileH};
    if (tile_id < 240) {
        const int sheet = tile_id / 50;
        const int local = tile_id % 50;
        const int col = local % 10;
        const int row = local / 10;
        SDL_Texture* tex = terrain_sheet(sheet);
        if (tex) {
            SDL_Rect src{col * kTileW, row * kTileH, kTileW, kTileH};
            SDL_RenderCopy(renderer, tex, &src, &dst);
            return;
        }
    } else if (ter_anim_) {
        // TERANIM.BMP is 336x180 (12x5 cells of 28x36): 3 animated tiles per row x 4 frames
        const int idx = tile_id - 240;
        const int anim_row = (idx / 3) % 5;
        const int anim_group = idx % 3;
        const int frame = anim_frame & 3;
        SDL_Rect src{(anim_group * 4 + frame) * kTileW, anim_row * kTileH, kTileW, kTileH};
        SDL_RenderCopy(renderer, ter_anim_, &src, &dst);
        return;
    }

    SDL_SetRenderDrawColor(renderer, static_cast<Uint8>(tile_id), 40, 80, 255);
    SDL_RenderFillRect(renderer, &dst);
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

} // namespace e3
