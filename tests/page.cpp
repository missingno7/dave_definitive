#include "window.hpp"
#include <iostream>
#include <fstream>
#include <map>
#include <set>

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while (0)

#ifdef DAVE_PAGE_REFERENCE
extern "C" int reference_init(const data_bundle*, unsigned);
extern "C" const uint8_t* reference_frame(const frame_output*);
#endif

namespace {
void exercise(const fs::path& data, int mode, std::ostream* manifest, const fs::path& pack_root = {},
              bool verify_default = false) {
    const bool real_pack = !pack_root.empty();
    Options opts;
    opts.data = data;
    opts.video = verify_default && mode == 3 ? 0 : mode;
    opts.frames = 100000;
    if (real_pack) opts.pack_dirs.push_back(pack_root);
    client::Window w(opts);
    if (real_pack) w.values.hd = false;
    CHECK(!w.values.hd && !w.values.interpolate && w.values.filter == def::Filter::Nearest &&
          w.values.frame_scale == def::FrameScale::fit);
    auto& s = *w.session;
    auto& g = s.state;
    auto& p = s.screen;
    CHECK(p.mode == unsigned(mode - 1));
    auto assets = std::make_unique<Assets>(data);
    const uint8_t* reference = nullptr;
#ifdef DAVE_PAGE_REFERENCE
    if (verify_default) {
        CHECK(reference_init(&assets->data, p.mode));
        reference = reference_frame(&s.out);
        CHECK(reference);
    }
#endif
    const int height = verify_default ? 240 : 200;
    if (verify_default) {
        CHECK(SDL_SetWindowSize(w.display.window(), 320, height));
        w.ui.update();
        CHECK((w.ui.output() == def::Box{0, 0, 320, 240}));
    }

    if (!verify_default) w.values.frame_scale = def::FrameScale::stretch;

    // Test art is generated in a new private directory, never in the
    // installed pack. Register every observed page binding before first use.
    const std::string mode_name = std::array{"cga", "ega", "vga"}[mode - 1];
    std::set<std::uint64_t> markers;
    auto prepare = [&](const def::SceneSample& layer) {
        for (const auto& obj : layer.objects) {
            if (!PageArt::owns(obj.asset)) continue;
            if (!markers.insert(obj.asset).second) continue;
            auto base = PageArt::sprite(p, obj.asset);
            const int width = base.width * 2, height = base.height * 2;
            w.sprites.bind(obj.asset, base);
            CHECK(w.sprites.replace(obj.asset, std::make_shared<def::Image>(width, height,
                std::vector<def::Color>(width * height, {23, 57, 91}))));
        }
    };
    using Entry = std::tuple<std::string, int, int>;
    std::map<Entry, unsigned> usage;
    unsigned replacements = 0, xor_draws = 0;
    unsigned compared = 0;
    std::vector<def::Color> pixels(320 * 240);
    auto check = [&](const char* label, bool hud_only = false) {
        if (!real_pack && !verify_default) {
            prepare(p.page.hud);
            prepare(p.page.tiles);
            prepare(p.page.overlay);
        }
        const def::Box area{0, 0, 320, height};
        SDL_Rect rect{0, 0, 320, height};
        CHECK(w.draw_picture(area) == area);
        const auto frame = def::sdl::read_pixels(w.display.renderer(), &rect);
        CHECK(frame && frame->w == rect.w && frame->h == rect.h);
        CHECK(SDL_ConvertPixels(frame->w, frame->h, frame->format, frame->pixels, frame->pitch,
                                SDL_PIXELFORMAT_RGBA32, pixels.data(), frame->w * 4));
        for (int output_y = 0; output_y < rect.h; ++output_y) {
            const auto y = (2 * output_y + 1) * 200 / (2 * rect.h);
            if (!verify_default && hud_only && y >= 16 && y < 166) continue;
            for (int x = 0; x < 320; ++x) {
                auto index = (reference ? reference : p.pixels)[y * 320 + x];
                const auto expected = p.palettes[p.mode][index];
                const auto actual = pixels[output_y * frame->w + x];
                if (actual != expected) {
                    std::cerr << "mode " << mode << " " << label << " step " << s.steps << " at " << x << "," << y
                              << " index " << int(index) << " got " << int(actual.r) << "," << int(actual.g)
                              << "," << int(actual.b) << "\n";
                    throw std::runtime_error("Default renderer differs from indexed output");
                }
            }
        }
        ++compared;
        if (verify_default) return;
        // A second draw of the same publication must only change the art.
        std::vector<def::InspectedPart> parts, hd;
        w.render_level(area, &parts);
        CHECK(!parts.empty());
        w.values.hd = true;
        w.named_art[p.mode] = true;
        w.render_level(area, &hd);
        w.values.hd = false;
        CHECK(hd.size() == parts.size());
        for (size_t i = 0; i < parts.size(); ++i) {
            const auto& a = parts[i].object;
            const auto& b = hd[i].object;
            CHECK(a.id == b.id && a.position == b.position && a.size == b.size && a.asset == b.asset);
            const bool crystal = real_pack && !PageArt::owns(a.asset) &&
                                 (std::uint16_t(a.asset) == 47 || std::uint16_t(a.asset) == 49);
            CHECK((crystal ? !a.animation && b.animation.has_value() : a.animation == b.animation) &&
                  a.effect_phase == b.effect_phase);
            const bool page = PageArt::owns(a.asset);
            const auto stem = page ? PageArt::stem(a.asset) : std::to_string(std::uint16_t(a.asset));
            ++usage[{stem, int(a.size.width), int(a.size.height)}];
            if (parts[i].source == "indexed XOR") ++xor_draws;
            if (real_pack) {
                const auto& part = hd[i];
                const auto source = b.animation ? "clip" : "image";
                if (a.animation) CHECK(part.frames == 12);
                if (crystal) CHECK(part.frames == 4);
                const bool alternate = part.source == "tile variant";
                if ((!alternate && part.source != source) || part.tex_width != 8 * a.size.width ||
                    part.tex_height != 8 * a.size.height) {
                    std::cerr << label << " " << stem << " got " << part.source << " "
                              << part.tex_width << 'x' << part.tex_height << " " << part.reason << '\n';
                    throw std::runtime_error("Incomplete HD pack");
                }
                ++replacements;
            } else if (page) {
                CHECK(hd[i].source == "image" && hd[i].tex_width == 2 * a.size.width &&
                      hd[i].tex_height == 2 * a.size.height);
                ++replacements;
            }
        }
        if (!real_pack && std::string_view(label) == "start") {
            const auto marker = def::sdl::read_pixels(w.display.renderer());
            def::Color c{};
            CHECK(marker && SDL_ReadSurfacePixel(marker.get(), 0, 12, &c.r, &c.g, &c.b, &c.a));
            CHECK((c == def::Color{23, 57, 91, 255}));
        }
    };

    auto step = [&](int dir, int key = 0) {
        frame_input input{};
        input.dir = dir;
        input.key = key;
        input.menu_key = key >> 8;
        s.step(input);
        s.apply_picture();
        w.publish();
#ifdef DAVE_PAGE_REFERENCE
        if (reference) {
            reference = reference_frame(&s.out);
            CHECK(reference);
        }
#endif
    };
    for (int i = 0; i < 32; ++i) {
        step(DIR_NONE);
        if (!i || i % 6 == 0) check("title");
    }
    for (int i = 0; i < 10 && g.mode != MODE_PLAY; ++i) step(DIR_NONE, 0x3920);
    CHECK(w.scene.ready());
    check("start");
    for (int i = 0; i < 24; ++i) step(DIR_E);
    check("walking");
    // Escape uses the original four-glyph spinner. Exercise every source frame
    // and require a matching high-resolution replacement in the real pack.
    step(DIR_NONE, 0x011b);
    std::set<unsigned> quit_cursor_frames;
    for (int tick = 0; tick < 24; ++tick) {
        step(DIR_NONE);
        for (const auto& glyph : p.page.overlay.objects) {
            const auto stem = PageArt::stem(glyph.asset);
            constexpr std::string_view prefix = "font/normal/";
            if (stem.starts_with(prefix)) {
                const auto frame = unsigned(std::stoi(stem.substr(prefix.size())));
                if (frame >= 9 && frame <= 12) quit_cursor_frames.insert(frame);
            }
        }
        check("quit cursor");
    }
    CHECK((quit_cursor_frames == std::set<unsigned>{9, 10, 11, 12}));
    step(DIR_NONE, 0x314e);
    for (int i = 0; i < 40 && g.seq.menu.pc; ++i) step(DIR_NONE);
    CHECK(!g.seq.menu.pc);
    // The full-screen panel, help pages and pause are entered through
    // the same sampled keys as live play.
    auto open = [&](int key) {
        for (int i = 0; i < 12 && !g.seq.menu.pc; ++i) step(DIR_NONE, key);
        CHECK(g.seq.menu.pc);
    };
    auto close = [&](int key) {
        for (int i = 0; i < 32 && g.seq.menu.pc; ++i) step(DIR_NONE, key);
        CHECK(!g.seq.menu.pc);
    };
    open(0x3b00);
    check("help 1");
    step(DIR_NONE, 0x3920);
    check("help 2");
    step(DIR_NONE, 0x3920);
    check("help 3");
    close(0x011b);
    open(0x3c00);
    check("panel");
    close(0x011b);
    open(0x4300);
    check("pause");
    close(0x4300);
    // The following tests deliberately seed native state and command batches.
    // Their reference is the faithful indexed renderer in the same session.
    reference = nullptr;

    // Exercise incremental HUD updates without inventing level routes.
    auto apply = [&] {
        unsigned failed{};
        CHECK(present_frame(&p, &s.out, &failed));
#ifdef DAVE_PAGE_REFERENCE
        if (reference) {
            reference = reference_frame(&s.out);
            CHECK(reference);
        }
#endif
        w.publish();
        s.out = {};
    };
    s.out = {};
    g.inv.jetpack_fuel = 60;
    draw_status_meter(&g, &s.out);
    out_draw(&s.out, DRAW_XOR_SPRITE, 0, 170, SPRITE_STATUS, 0);
    out_draw(&s.out, DRAW_XOR_SPRITE, 240, 170, SPRITE_STATUS, 1);
    out_draw(&s.out, DRAW_XOR_SPRITE, 72, 184, SPRITE_STATUS, 5);
    apply();
    check("full inventory", true);
    for (int fuel = 60; fuel > 0; --fuel) {
        out_draw(&s.out, DRAW_XOR_SPRITE, 74 + 2 * fuel, 174, SPRITE_METER_BAR, 0);
        apply();
        check("meter", true);
    }
    out_draw(&s.out, DRAW_XOR_SPRITE, 72, 170, SPRITE_METER_LABEL, 0);
    out_draw(&s.out, DRAW_XOR_SPRITE, 0, 170, SPRITE_STATUS, 0);
    out_draw(&s.out, DRAW_XOR_SPRITE, 240, 170, SPRITE_STATUS, 1);
    out_draw(&s.out, DRAW_XOR_SPRITE, 288, 0, SPRITE_STATUS, 6);
    --g.lives;
    apply();
    check("lost life", true);
    g.score = 21039;
    update_score(&g, &s.out);
    apply();
    check("extra life", true);

    // Drive the original corridor and ending routines. Entering with the
    // door flag set tests presentation and cannot prove level reachability.
    auto& r = assets->data.game;
    world_io io{};
    io.player = [](void*, uint32_t) { frame_input in{}; in.dir = DIR_E; return in; };
    int16_t pending = 0;
    io.ctx = &pending;
    io.key_peek = [](void* ctx, uint32_t) -> int16_t { return *static_cast<int16_t*>(ctx); };
    io.key_take = [](void* ctx, uint32_t) { *static_cast<int16_t*>(ctx) = 0; };
    for (int level = 0; level < LEVEL_COUNT; ++level) {
        CHECK(g.level.index == level);
        g.seq = {};
        g.seq.stepping = 1;
        g.level.done = 1;
        g.inv.got_trophy = 1;
        if (level) {
            out_draw(&s.out, DRAW_XOR_SPRITE, 72, 184, SPRITE_STATUS, 5);
            apply();
        }
        bool corridor = false;
        int ending = 0;
        for (int i = 0; i < 520; ++i) {
            g.seq.yielded = 0;
            level_complete(&g, &r, &io, &s.out);
            ++s.steps;
            apply();
            if (g.seq.ending.pc) {
                check("ending");
                if (++ending == 16) pending = 0x3920;
            } else if (g.seq.complete.pc == 2 && (!corridor || i % 83 == 0)) {
                check("corridor");
                corridor = true;
            } else if (g.seq.wait_input.pc && i % 5 == 0) {
                CHECK(w.scene.ready());
                check("arrival");
            }
            if (!g.seq.complete.pc) break;
        }
        CHECK(corridor);
        if (level == LEVEL_COUNT - 1) {
            CHECK(ending == 16 && g.game_over && !g.seq.ending.pc && !pending);
            check("ending exit");
        }
        else CHECK(!g.seq.complete.pc && g.level.index == level + 1);
    }
    g.seq = {};
    g.seq.stepping = 1;
    g.score = 98765;
    for (int i = 0; i < 20; ++i) {
        g.seq.yielded = 0;
        game_check_high_score(&g, &r, &io, &s.out);
        apply();
        if (g.seq.high_score.pc == 2) break;
    }
    CHECK(g.seq.high_score.pc == 2);
    check("high score");
    bool saved = false;
    for (auto key : {0x1e61, 0x3062, 0x0e08, 0x2e63, 0x2064, 0x1c0d}) {
        pending = int16_t(key);
        for (int i = 0; pending && i < 10; ++i) {
            g.seq.yielded = 0;
            game_check_high_score(&g, &r, &io, &s.out);
            saved |= s.out.scores_dirty;
            apply();
        }
        CHECK(!pending);
        check("initials");
    }
    CHECK(saved && !g.seq.high_score.pc);
    CHECK(std::string_view(g.score_file[0].initials, 3) == "ACD");

    g.seq = {};
    g.seq.stepping = 1;
    init_game_state(&g, &s.out);
    load_level(&g, &r, &s.out);
    redraw_screen(&g, &io, &s.out);
    apply();
    for (int i = 0; i < 32; ++i) {
        g.seq.yielded = 0;
        if (i == 31) pending = 0x3920;
        game_check_high_score(&g, &r, &io, &s.out);
        apply();
        if (i % 5 == 0) check("game over");
    }
    CHECK(!g.seq.high_score.pc);
    pending = 0;
    // All four authored entry points, seeded just before the warp check.
    for (int level : {4, 7, 8, 9}) {
        g.seq = {};
        g.seq.stepping = 1;
        init_game_state(&g, &s.out);
        g.level.index = level;
        load_level(&g, &r, &s.out);
        redraw_screen(&g, &io, &s.out);
        apply();
        g.dave.x = 0;
        g.dave.y = 0;
        for (int i = 0; i < 300; ++i) {
            g.seq.yielded = 0;
            check_warp_transition(&g, &r, &io, &s.out);
            ++s.steps;
            apply();
            if (g.seq.warp.pc == 7 || (i > 1 && !g.seq.wait_input.pc && i % 31 == 0))
                check("warp");
            if (!g.seq.warp.pc) break;
        }
        CHECK(g.level.in_warp_zone && g.level.warp_return == level && g.level.warp_used[level]);
    }
    if (mode == 3) {
        const auto redraw = [&] {
            g.seq = {};
            g.seq.stepping = 1;
            s.out = {};
            out_draw(&s.out, DRAW_SET_VIDEO_MODE, mode, 0, 0, 0);
            init_game_state(&g, &s.out);
            g.mode = MODE_PLAY;
            load_level(&g, &r, &s.out);
            redraw_screen(&g, &io, &s.out);
        };
        // The C reference rejects VGA save-under addresses past row 199.
        // Keep this clipped command case on the native indexed picture.
        redraw();
        out_draw(&s.out, DRAW_ERASE_DAVE, 0, 0, 0, 0);
        out_draw(&s.out, DRAW_SET_DAVE_SPRITE, -3, 0, 0, 0);
        out_draw(&s.out, DRAW_TILE, 16, 9, 7, 0);
        apply();
        out_draw(&s.out, DRAW_DAVE, 179, 233, 0, 0);
        out_draw(&s.out, DRAW_TILE, 16, 9, 8, 0);
        apply();
        CHECK(!p.player_visible);
        check("clipped jump");
        const std::vector<uint8_t> before_erase(p.pixels + 16 * 320, p.pixels + 166 * 320);
        out_draw(&s.out, DRAW_ERASE_DAVE, 0, 0, 0, 0);
        apply();
        CHECK(!std::ranges::equal(before_erase, std::span(p.pixels + 16 * 320, 150 * 320)));
        check("clipped restore");

        // A visible pose may also be overpainted by a tile before it moves.
#ifdef DAVE_PAGE_REFERENCE
        CHECK(reference_init(&assets->data, p.mode));
        reference = reference_frame(&s.out);
        CHECK(reference);
#endif
        redraw();
        out_draw(&s.out, DRAW_SET_DAVE_SPRITE, -3, 0, 0, 0);
        out_draw(&s.out, DRAW_DAVE, 64, 96, 0, 0);
        out_draw(&s.out, DRAW_TILE, 4, 5, 28, 0);
        apply();
        check("tile over player");
        out_draw(&s.out, DRAW_ERASE_DAVE, 0, 0, 0, 0);
        apply();
        check("tile after erase");
        reference = nullptr;
    }
    // Start from each map and run normal retrace steps including movement,
    // fire input, jumps, enemy actions and any resulting deaths.
    for (int level = 0; level < LEVEL_COUNT; ++level) {
        g.seq = {};
        g.seq.stepping = 1;
        s.out = {};
        init_game_state(&g, &s.out);
        g.mode = MODE_PLAY;
        g.level.index = level;
        load_level(&g, &r, &s.out);
        redraw_screen(&g, &io, &s.out);
        apply();
        CHECK(w.scene.ready());
        const int start = g.dave.x;
        bool moved = false;
        for (int tick = 0; tick < 240; ++tick) {
            frame_input in{};
            in.dir = tick % 85 < 22 ? DIR_NE : DIR_E;
            in.fire = (tick / 12) & 1;
            s.step(in);
            s.apply_picture();
            w.publish();
            moved |= g.dave.x != start;
            check("level play");
        }
        CHECK(moved);
    }
    if (manifest) {
        for (const auto& [entry, count] : usage) {
            const auto& [stem, width, height] = entry;
            *manifest << mode_name << '/' << stem << '\t' << width << '\t' << height << '\t' << count << '\n';
        }
    }
    if (verify_default) {
        std::cout << mode_name << " matched " << compared << " default SDL pictures\n";
        return;
    }
    CHECK(replacements && xor_draws);
    std::cout << mode_name << " matched " << compared << " samples, " << replacements << " HD draws, "
              << xor_draws << " XOR composites, " << usage.size() << " observed image keys\n";
}

void tablet_pictures(const fs::path& data, const fs::path& output) {
    Options opts;
    opts.data = data;
    opts.touch = true;
    opts.frames = 1000;
    client::Window w(opts);
    auto& session = *w.session;
    for (int step = 0; step < 300 && session.state.mode != MODE_PLAY; ++step) {
        frame_input input{};
        input.dir = DIR_NONE;
        input.key = 0x3920;
        session.step(input);
        session.apply_picture();
        w.publish();
    }
    CHECK(session.state.mode == MODE_PLAY);
    fs::create_directories(output);
    for (const auto& [width, height] : {std::pair{1920, 1200}, std::pair{2400, 1080}, std::pair{1280, 720}}) {
        CHECK(SDL_SetWindowSize(w.display.window(), width, height));
        w.ui.update();
        const auto area = w.ui.output();
        CHECK((area == def::Box{0, 0, width, height}));
        const auto picture = w.draw_picture(area);
        w.update_layout();
        for (std::size_t control = 1; control < 5; ++control) {
            const auto box = w.system.control_bounds(control == 4 ? def::sdl::menu_control : client::touch_controls[control].id);
            CHECK(box.w >= height / 12 && box.h >= height / 12);
            CHECK(box.x >= 0 && box.y >= 0 && box.x + box.w <= width && box.y + box.h <= height);
            CHECK(box.x + box.w <= picture.x || box.x >= picture.x + picture.w);
        }
        const auto capture = [&](std::string_view pose) {
            w.draw_picture(area);
            w.paint_controls();
            const auto frame = def::sdl::read_pixels(w.display.renderer());
            CHECK(frame && frame->w == width && frame->h == height);
            const auto filename = output / ("dave-" + std::to_string(width) + "x" + std::to_string(height) + "-" +
                                            std::string(pose) + ".png");
            CHECK(SDL_SavePNG(frame.get(), reinterpret_cast<const char*>(filename.u8string().c_str())));
        };
        capture("rest");
        const auto jump = w.system.control_bounds("jump");
        const int x = width / 4, y = 2 * height / 3, drag = height / 6;
        CHECK(picture.contains(x, y));
        w.touch.pointer({def::sdl::Phase::down, 1, x, y, true});
        w.touch.pointer({def::sdl::Phase::move, 1, x + drag, y, true});
        frame_input input{};
        input.dir = DIR_NONE;
        w.touch.apply(input);
        CHECK(input.dir == DIR_E);
        capture("right");
        w.touch.pointer({def::sdl::Phase::move, 1, x + drag, y - drag, true});
        w.touch.apply(input);
        CHECK(input.dir == DIR_E);
        w.touch.apply(input, true);
        CHECK(input.dir == DIR_N);
        w.touch.apply(input, false, true);
        CHECK(input.dir == DIR_NE);
        const auto state = w.session->state.dave.state;
        w.session->state.dave.state |= DAVE_JETPACK;
        capture("up-right");
        w.session->state.dave.state = state;
        w.touch.pointer({def::sdl::Phase::move, 1, x + drag, y, true});
        const int jx = jump.x + jump.w / 2, jy = jump.y + jump.h / 2;
        w.touch.pointer({def::sdl::Phase::down, 2, jx, jy, true});
        w.touch.pointer({def::sdl::Phase::up, 2, jx, jy, true});
        w.touch.apply(input);
        CHECK(input.dir == DIR_NE && !input.jump); // Original Up jumps. The jump field toggles the jetpack.
        w.touch.apply(input);
        CHECK(input.dir == DIR_E);
        w.touch.pointer({def::sdl::Phase::cancel, 1, x, y, true});
        input.dir = DIR_NONE;
        w.touch.apply(input);
        CHECK(input.dir == DIR_NONE);
    }
}
} // namespace

int main(int argc, char** argv) try {
    const bool verify = argc == 4 && std::string_view(argv[2]) == "--verify-hd";
    const bool verify_default = argc == 3 && std::string_view(argv[2]) == "--verify-default";
    const bool tablets = argc == 4 && std::string_view(argv[2]) == "--tablet-pictures";
    if (argc != 2 && !verify && !verify_default && !tablets && !(argc == 4 && std::string_view(argv[2]) == "--manifest"))
        throw std::invalid_argument("page_test DATA [--manifest TSV | --verify-hd DIR | --verify-default | --tablet-pictures DIR]");
    def::sdl::Runtime runtime{SDL_INIT_VIDEO | SDL_INIT_AUDIO};
    if (tablets) {
        tablet_pictures(argv[1], argv[3]);
        return 0;
    }
    if (verify) {
        CHECK(*argv[3]);
        exercise(argv[1], 3, nullptr, argv[3]);
        return 0;
    }
    std::ofstream manifest;
    if (argc == 4) {
        manifest.exceptions(std::ios::failbit | std::ios::badbit);
        manifest.open(argv[3]);
        manifest << "stem\twidth\theight\tsubmissions\n";
    }
    for (int i = 1; i <= 3; ++i) exercise(argv[1], i, argc == 4 ? &manifest : nullptr, {}, verify_default);
    if (argc == 4) manifest.close();
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
