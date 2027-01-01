#include "session.hpp"
#include "pack.hpp"
#include <charconv>
#include <cstdio>
#include <stdexcept>
#ifdef DAVE_SDL
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <definitive/sdl_data_folder.hpp>
#include <definitive/sdl_pack.hpp>
#include <definitive/sdl_paths.hpp>
#include <iostream>
#endif

int main(int argc, char** argv) {
    Options opt;
    fs::path test_pack_dir;
#ifndef DAVE_SDL
    opt.headless = true;
#endif
    try {
        for (int i = 1; i < argc; ++i) {
            std::string_view arg = argv[i];
            if (arg == "--version") {
                std::puts("Dave Definitive " DAVE_VERSION);
                return 0;
            }
            if (arg == "--headless")
                opt.headless = true;
#ifdef DAVE_SDL
            else if (arg == "--stereo")
                opt.stereo = true;
            else if (arg == "--touch")
                opt.touch = true;
            else if (arg == "--interpolate")
                opt.interpolate = true;
            else if (arg == "--pack" && i + 1 < argc)
                opt.pack_dirs.push_back(fs::u8path(argv[++i]));
            else if (arg == "--check-pack" && i + 1 < argc)
                opt.check_pack_dir = fs::u8path(argv[++i]);
#endif
            else if (arg == "--export-pack" && i + 1 < argc)
                opt.export_pack_dir = fs::u8path(argv[++i]);
            else if (arg == "--test-pack" && i + 1 < argc)
                test_pack_dir = fs::u8path(argv[++i]);
            else if ((arg == "--data" || arg == "--data-dir") && i + 1 < argc)
                opt.data = fs::u8path(argv[++i]);
            else if (arg == "--dump-frame" && i + 1 < argc)
                opt.dump = fs::u8path(argv[++i]);
            else if (arg == "--frames" && i + 1 < argc) {
                std::string_view n = argv[++i];
                auto [end, ec] = std::from_chars(n.data(), n.data() + n.size(), opt.frames);
                if (ec != std::errc{} || end != n.data() + n.size() || opt.frames == UINT64_MAX)
                    throw std::runtime_error("Invalid retrace count");
            } else if (arg == "--video" && i + 1 < argc) {
                std::string_view mode = argv[++i];
                opt.video = mode == "cga" ? 1 : mode == "ega" ? 2 : mode == "vga" ? 3 : 0;
                if (!opt.video)
                    throw std::runtime_error("Expected cga, ega or vga");
            } else {
                std::puts("dave_definitive [--version] [--data DIR] [--headless] [--frames N] [--video cga|ega|vga] "
                          "[--dump-frame FILE] [--export-pack DIR] [--test-pack DIR]"
#ifdef DAVE_SDL
                          " [--touch] [--stereo] [--interpolate] [--pack DIR] [--check-pack DIR]"
#endif
                );
                return arg == "--help" ? 0 : 2;
            }
        }
#ifdef DAVE_SDL
        if (!opt.export_pack_dir.empty() || !opt.check_pack_dir.empty() || !test_pack_dir.empty())
            opt.headless = true;
#ifndef __ANDROID__
        opt.data = def::sdl::player_data("Dave game data", "DAVE.EXE and EGADAVE.DAV", opt.data,
            def::sdl::preferences("Definitive", "Dave"), !opt.headless && opt.frames == UINT64_MAX,
            [](const auto& folder) {
                const Assets checked(folder);
                return folder;
            });
        if (opt.data.empty()) return 2;
#endif
        if (!opt.headless) return play(opt);
#else
        if (opt.data.empty())
            opt.data = "gamedata";
#endif
        settings cfg{};
        settings_default(&cfg);
        cfg.control[1] = 0;
        if (opt.video)
            cfg.video_mode = int16_t(opt.video);
        auto game = std::make_unique<Session>(opt.data, cfg, opt.data / "DSCORES.DAV", false);
        if (const auto command = def::select_pack_command(opt.export_pack_dir, opt.check_pack_dir, test_pack_dir)) {
            auto catalog = dave_pack(*game, true);
            if (command->kind == def::PackCommand::export_art) {
                dave_pack_views(catalog, opt.data);
                const auto code = def::run_pack_command(*command, catalog);
                std::printf("Exported %zu items. Keep this folder private.\n", catalog.items().size());
                return code;
            }
#ifdef DAVE_SDL
            return def::run_pack_command(*command, catalog, def::sdl::read_pack_png);
#else
            return def::run_pack_command(*command, catalog);
#endif
        }
        frame_input in{};
        in.dir = DIR_NONE;
        if (opt.frames == UINT64_MAX)
            opt.frames = 120;
        while (!game->out.quit_requested && game->steps < opt.frames) {
            game->step(in);
            if (!opt.dump.empty())
                game->apply_picture();
        }
        game->finish(opt);
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
#ifdef DAVE_SDL
        if (!opt.headless && opt.frames == UINT64_MAX)
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Dave Definitive", e.what(), nullptr);
#endif
        return 1;
    }
}
