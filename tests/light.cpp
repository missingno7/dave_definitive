#include "window.hpp"
#include <definitive/sdl_bitmap.hpp>
#include <cstring>
#include <iostream>

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while (0)

namespace {
// The first line of the output for a line of the original screen.
int line(int y, const def::Box& area) { return int(std::round(y * area.h / 200.)); }

void enter(client::Window& w, int level, int column) {
    auto& s = *w.session;
    auto& g = s.state;
    frame_input input{};
    g.seq = {};
    s.out = {};
    out_draw(&s.out, DRAW_SET_VIDEO_MODE, 3, 0, 0, 0);
    init_game_state(&g, &s.out);
    g.mode = MODE_PLAY;
    g.level.index = int16_t(level);
    load_level(&g, &s.rules(), &s.out);
    g.level.scroll_x = int16_t(column);
    redraw_screen(&g, &input, &s.out);
    unsigned failed{};
    CHECK(present_frame(&s.screen, &s.out, &failed));
    w.publish();
    CHECK(w.scene.has_world());
}

std::vector<def::Color> draw(client::Window& w, def::Box area, bool lighting) {
    w.values.lighting = lighting;
    CHECK(w.draw_picture(area) == area);
    const SDL_Rect rect{0, 0, area.w, area.h};
    const auto picture = def::sdl::read_pixels(w.display.renderer(), &rect);
    std::vector<def::Color> pixels(std::size_t(area.w) * area.h);
    CHECK(picture && SDL_ConvertPixels(area.w, area.h, picture->format, picture->pixels, picture->pitch,
                                       SDL_PIXELFORMAT_RGBA32, pixels.data(), area.w * 4));
    return pixels;
}

// Light belongs to the field of play of a pack that declares it. The bars, the game and other packs do not know of it.
void check(client::Window& w, def::Box area) {
    for (int level = 0; level < LEVEL_COUNT; ++level) {
        enter(w, level, 0);
        const auto before = std::make_unique<game>(w.session->state);
        const auto plain = draw(w, area, false), lit = draw(w, area, true);
        CHECK(!std::memcmp(before.get(), &w.session->state, sizeof(game)));
        bool changed = false;
        for (std::size_t at = 0; at < plain.size(); ++at) {
            const int y = int(at / area.w);
            if (plain[at] == lit[at]) continue;
            CHECK(y >= line(16, area) && y < line(166, area));
            changed = true;
        }
        CHECK(changed == w.room_light().has_value());
    }
}

// Draw a running level for people to look at.
void film(client::Window& w, def::Box area, char** argv) {
    const int level = std::stoi(argv[0]), frames = std::stoi(argv[2]), direction = std::stoi(argv[3]);
    const bool lighting = std::stoi(argv[4]) != 0;
    enter(w, level - 1, std::stoi(argv[1]));
    w.values.interpolate = true;
    std::uint64_t spent = 0;
    for (int i = 0; i < frames; ++i) {
        for (w.elapsed += 1. / 30; w.elapsed >= w.session->period(); w.elapsed -= w.session->period()) {
            frame_input input{};
            input.dir = int16_t(i < 20 ? int(DIR_NONE) : direction);
            w.session->step(input);
            w.session->apply_picture();
            w.publish();
            w.presentation_seconds += w.session->period();
        }
        const auto begun = SDL_GetTicksNS();
        w.values.lighting = lighting;
        w.draw_picture(area);
        spent += SDL_GetTicksNS() - begun;
        const SDL_Rect rect{0, 0, area.w, area.h};
        const auto picture = def::sdl::read_pixels(w.display.renderer(), &rect);
        char name[16];
        std::snprintf(name, sizeof name, "%04d.png", i);
        CHECK(picture && SDL_SavePNG(picture.get(), (fs::path(argv[5]) / name).string().c_str()));
    }
    std::cout << spent / 1e6 / frames << " ms for a picture\n";
}
} // namespace

// light DATA PACK [LEVEL COLUMN FRAMES DIRECTION LIGHT FOLDER]
int main(int argc, char** argv) try {
    CHECK(argc == 3 || argc == 9);
    def::sdl::Runtime runtime{SDL_INIT_VIDEO};
    Options opts;
    opts.data = argv[1];
    opts.video = 3;
    opts.frames = 100000;
    opts.pack_dirs.push_back(argv[2]);
    client::Window w(opts);
    const def::Box area = argc == 3 ? def::Box{0, 0, 640, 480} : def::Box{0, 0, 1280, 960};
    CHECK(SDL_SetWindowSize(w.display.window(), area.w, area.h));
    w.ui.update();
    if (argc == 3) check(w, area);
    else film(w, area, argv + 3);
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << "\n";
    return 1;
}
