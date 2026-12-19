#include "engine.hpp"

#include <cstring>
#include <iostream>

int main(int argc, char** argv) {
    e3::Config cfg;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--data") == 0 && i + 1 < argc) {
            cfg.data_dir = argv[++i];
        } else if (std::strcmp(argv[i], "--save") == 0 && i + 1 < argc) {
            cfg.save_file = argv[++i];
        } else if (std::strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) {
            cfg.screenshot_file = argv[++i];
            cfg.headless_check = true;
        } else if (std::strcmp(argv[i], "--test-save") == 0 && i + 1 < argc) {
            cfg.test_save_out = argv[++i];
            cfg.headless_check = true;
        } else if (std::strcmp(argv[i], "--talk") == 0) {
            cfg.open_adjacent_talk = true;
        } else if (std::strcmp(argv[i], "--spells") == 0) {
            cfg.open_spellbook = true;
        } else if (std::strcmp(argv[i], "--sign-demo") == 0) {
            cfg.open_sign_demo = true;
        } else if (std::strcmp(argv[i], "--combat") == 0) {
            cfg.open_combat = true;
        } else if (std::strcmp(argv[i], "--charsheet") == 0) {
            cfg.open_charsheet = true;
        } else if (std::strcmp(argv[i], "--shop-demo") == 0) {
            cfg.open_shop_demo = true;
        } else if (std::strcmp(argv[i], "--new-party") == 0) {
            cfg.open_new_party = true;
        } else if (std::strcmp(argv[i], "--check") == 0) {
            cfg.headless_check = true;
        } else if (std::strcmp(argv[i], "--town") == 0 && i + 1 < argc) {
            cfg.start_town = std::stoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--out") == 0 && i + 2 < argc) {
            cfg.start_out_x = std::stoi(argv[++i]);
            cfg.start_out_y = std::stoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
            std::cout << "Usage: exile3 [--data DIR] [--save FILE.SAV] [--town N] [--out X Y] "
                         "[--talk] [--screenshot FILE.bmp] [--test-save FILE.SAV] [--check]\n";
            return 0;
        }
    }

    e3::Engine engine;
    std::string error;
    if (!engine.init(cfg, error)) {
        std::cerr << "Error: " << error << "\n";
        engine.shutdown();
        return 1;
    }

    if (cfg.headless_check) {
        engine.print_summary();
        if (!cfg.test_save_out.empty()) {
            if (!engine.save_current_game(cfg.test_save_out, error)) {
                std::cerr << "Save test failed: " << error << "\n";
                engine.shutdown();
                return 1;
            }
            std::cout << "  Save test OK -> " << cfg.test_save_out << "\n";
        }
        engine.update(0);
        engine.render();
        if (!cfg.screenshot_file.empty()) {
            if (!engine.save_screenshot(cfg.screenshot_file)) {
                std::cerr << "Warning: failed to write screenshot to " << cfg.screenshot_file << "\n";
            }
        }
        engine.shutdown();
        return 0;
    }

    bool running = true;
    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            engine.handle_event(ev, running);
        }
        engine.update(SDL_GetTicks());
        engine.render();
        SDL_Delay(16);
    }

    engine.shutdown();
    return 0;
}
