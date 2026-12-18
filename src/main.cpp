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
        } else if (std::strcmp(argv[i], "--check") == 0) {
            cfg.headless_check = true;
        } else if (std::strcmp(argv[i], "--town") == 0 && i + 1 < argc) {
            cfg.start_town = std::stoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--out") == 0 && i + 2 < argc) {
            cfg.start_out_x = std::stoi(argv[++i]);
            cfg.start_out_y = std::stoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
            std::cout << "Usage: exile3 [--data DIR] [--save FILE.SAV] [--town N] [--out X Y] [--check]\n";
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
