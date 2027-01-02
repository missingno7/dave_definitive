#include "window.hpp"
#include <definitive/sdl_bitmap.hpp>
#include <cstring>
#include <iostream>
#include <set>

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while (0)

namespace {
// The first line of the output for a line of the original screen.
int line(int y, const def::Box& area) { return int(std::round(y * area.h / 200.)); }

void enter(client::Window& w, unsigned mode, int level, int column) {
    auto& s = *w.session;
    auto& g = s.state;
    frame_input input{};
    s.config.video_mode = int16_t(mode + 1);
    g.seq = {};
    s.out = {};
    out_draw(&s.out, DRAW_SET_VIDEO_MODE, int(mode) + 1, 0, 0, 0);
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

// Light belongs to the field of play. The bars and the game do not know of it. What shines never gets darker.
void check_light(client::Window& w, client::Window& plain_window, def::Box area) {
    for (unsigned mode = 0; mode < DATA_MODE_COUNT; ++mode)
        for (int level = 0; level < LEVEL_COUNT; ++level) {
            enter(w, mode, level, 0);
            enter(plain_window, mode, level, 0);
            CHECK(w.room_light());
            const auto before = std::make_unique<game>(w.session->state);
            const auto plain = draw(w, area, false), lit = draw(w, area, true);
            CHECK(!std::memcmp(before.get(), &w.session->state, sizeof(game)));
            CHECK(plain == draw(plain_window, area, true));
            std::size_t changed = 0, kept = 0;
            const auto world = w.scene.sample(0, false);
            std::set<int> behind; // tiles behind an actor stay in the light of the room
            for (const auto& object : world.objects)
                if (object.id.slot >= 100 && client::Window::covered(world, object)) behind.insert(int(object.id.slot) - 100);
            for (std::size_t at = 0; at < plain.size(); ++at) {
                const int y = int(at / area.w), x = int(at % area.w);
                if (y < line(16, area) || y >= line(166, area)) {
                    CHECK(plain[at] == lit[at]);
                    continue;
                }
                changed += plain[at] != lit[at];
                const int column = x * 20 / area.w, row = (y - line(16, area)) * 150 / (line(166, area) - line(16, area)) / 16;
                const int tile = w.tile_at(column, row);
                if (!behind.contains(row * LEVEL_COLS + column) && w.scene_pack.light(GameScene::tile_key(mode, tile))) {
                    CHECK(lit[at].r >= plain[at].r && lit[at].g >= plain[at].g && lit[at].b >= plain[at].b);
                    ++kept;
                }
            }
            CHECK(changed > lit.size() / 50 && kept);
        }
}

// The black ground of a shining tile belongs to the air around it. Without the glow it would be a dark square.
void check_grounds(client::Window& w, def::Box area) {
    for (const bool smooth : {false, true})
        for (unsigned mode = 0; mode < DATA_MODE_COUNT; ++mode)
            for (const int level : {2, 4}) {
                w.values.interpolate = smooth;
                enter(w, mode, level, 0);
                const auto plain = draw(w, area, false), lit = draw(w, area, true);
                const auto world = w.scene.sample(0, false);
                int grounds = 0;
                for (const auto i : w.shining) {
                    const auto& tile = world.objects[i];
                    if (tile.id.slot < 100 || tile.position.x < 0 || tile.position.x >= 320) continue;
                    const auto at = std::size_t(line(int(tile.position.y) + 2, area)) * area.w + int(tile.position.x + 2) * area.w / 320;
                    const auto black = plain[at], glowing = lit[at];
                    if (black.r + black.g + black.b) continue;
                    CHECK(glowing.r + glowing.g + glowing.b > 0);
                    ++grounds;
                }
                CHECK(grounds);
            }
    w.values.interpolate = false;
}

// The lamp of an explosion goes out with it.
void check_explosion(client::Window& w) {
    for (unsigned mode = 0; mode < DATA_MODE_COUNT; ++mode) {
        enter(w, mode, 2, 0);
        const auto shine = [&](int life) {
            w.session->state.explosions[0] = {.active = 1, .x = 80, .y = 80, .life = int16_t(life), .anim = EXPLOSION_FRAME_TICKS};
            w.session->out = {};
            w.publish();
            w.collect_lamps(w.scene.sample(0, false), 0);
            const auto& lamp = w.lamps.back();
            CHECK(lamp.x > 80 && lamp.x < 100);
            return lamp.color.r * int(lamp.color.a);
        };
        const int first = shine(EXPLOSION_LIFE), middle = shine(EXPLOSION_LIFE - 2 * EXPLOSION_FRAME_TICKS), last = shine(1);
        CHECK(first > middle && middle > last && last < first / 8);
    }
}

// Help, prompts and the high scores lie over the world. Light around them must not reach the text.
void check_windows(client::Window& w, def::Box area) {
    const auto step = [&](int key) {
        frame_input input{};
        input.dir = DIR_NONE;
        input.key = int16_t(key);
        w.session->step(input, false);
        w.session->apply_picture();
        w.publish();
    };
    const auto check = [&] {
        const auto panel = w.panel_of(area);
        CHECK(w.scene.has_world() && panel.w > area.w / 4 && panel.h >= line(40, area));
        const auto plain = draw(w, area, false), lit = draw(w, area, true);
        CHECK(plain != lit);
        for (int y = 0; y < area.h; ++y)
            for (int x = 0; x < area.w; ++x)
                CHECK(!panel.contains(x, y) || plain[std::size_t(y) * area.w + x] == lit[std::size_t(y) * area.w + x]);
    };
    for (unsigned mode = 0; mode < DATA_MODE_COUNT; ++mode) {
        for (const int key : {SCAN_F1, SCAN_F3, SCAN_F9, SCAN_ESC}) {
            enter(w, mode, 2, 0);
            for (int i = 0; i < 4; ++i) step(i ? 0 : key << 8);
            check();
        }
        // The prompt for the initials opens a second window under the table.
        enter(w, mode, 0, 0);
        w.session->state.score = 90000;
        w.session->state.game_over = 1;
        for (int i = 0; i < 100 && !w.entering_initials(); ++i) step(0);
        CHECK(w.entering_initials());
        check();
    }
}

// Full light without glow must not change a single pixel, whatever filter and art the player has chosen.
void check_full_light(client::Window& w, def::Box area) {
    for (auto& layer : w.pack_layers) {
        for (auto& [id, lamp] : layer.lights)
            if (lamp) lamp->color = {0, 0, 0, lamp->color.a};
        for (auto& [id, room] : layer.room_lights) room = {255, 255, 255};
    }
    for (const int density : {1, 2, 3}) {
        if (density > 1) {
            // Art of our own for a part of the items, so that original tiles remain beside it.
            def::PackLayer painted;
            for (const auto& [id, item] : w.faithful_art->items()) {
                if (!item.name.starts_with("vga/") || item.kind == def::PackKind::layer || item.frames.empty() ||
                    item.name.starts_with("vga/hazard/plasma") || item.name.starts_with("vga/tile/rock")) continue;
                auto own = item;
                for (auto& frame : own.frames) {
                    std::vector<def::Color> pixels;
                    for (int y = 0; y < item.height * density; ++y)
                        for (int x = 0; x < item.width * density; ++x) {
                            const auto c = frame->pixel(x / density, y / density);
                            pixels.push_back({std::uint8_t(c.g / 2 + 60 * (x & 1)), c.r, std::uint8_t(c.b / 2 + 70 * (y & 1)), c.a});
                        }
                    frame = std::make_shared<def::Image>(item.width * density, item.height * density, std::move(pixels));
                }
                painted.replacements.emplace(id, std::move(own));
            }
            if (density == 2) w.pack_layers.push_back(std::move(painted));
            else w.pack_layers.back() = std::move(painted);
            w.pack_layers.front().replacements.clear(); // EGA and CGA reduce the new art
            w.named_art = {true, true, true};
            w.twins_made = {};
        }
        w.values.hd = density > 1;
        w.scene_pack.use(w.faithful_art.get(), w.pack_layers);
        w.sprites.invalidate();
        for (unsigned mode = 0; mode < DATA_MODE_COUNT; ++mode)
            for (const int level : {2, 3, 4, 7})
                for (const bool smooth : {false, true})
                    for (const auto filter : {def::Filter::Nearest, def::Filter::Linear, def::Filter::PixelArt, def::Filter::Contour}) {
                        w.values.filter = w.values.pack_filter = filter;
                        w.values.interpolate = smooth;
                        enter(w, mode, level, 0);
                        const auto plain = draw(w, area, false), lit = draw(w, area, true);
                        CHECK(!w.shining.empty());
                        // Walls fade the light of the room. Compare the pixels whose surroundings have all of it, and what shines.
                        const auto& map = w.light_map;
                        const auto world = w.scene.sample(0, false);
                        const auto full = [&](int x, int y) {
                            const double px = (x + .5) * 320 / area.w, py = (y + .5) * 200 / area.h;
                            for (const auto i : w.shining) {
                                const auto& object = world.objects[i];
                                const double in = 320. / area.w, left = object.position.x - world.camera.x, top = object.position.y;
                                if (object.id.slot >= 100 && px > left + in && px < left + 16 - in && py > top + in && py < top + 16 - in)
                                    return true;
                            }
                            const int column = int((px - map.offset_x()) / map.cell()), row = int((py - 16 - map.offset_y()) / map.cell());
                            for (int v = row - 1; v <= row + 1; ++v)
                                for (int u = column - 1; u <= column + 1; ++u) {
                                    if (u < 0 || v < 0 || u >= map.columns() || v >= map.rows()) return false;
                                    const auto at = std::size_t(v) * map.columns() + u;
                                    if (map.shade()[at] != def::Color{255, 255, 255, map.shade()[at].a}) return false;
                                }
                            return true;
                        };
                        int differ = 0, compared = 0;
                        for (int y = line(16, area); y < line(166, area); ++y)
                            for (int x = 0; x < area.w; ++x)
                                if (full(x, y)) ++compared, differ += plain[std::size_t(y) * area.w + x] != lit[std::size_t(y) * area.w + x];
                        CHECK(compared > area.w * area.h / 10);
                        if (differ)
                            throw std::runtime_error("full light changes " + std::to_string(differ) + " of " + std::to_string(compared) + " pixels: mode " +
                                std::to_string(mode) + " level " + std::to_string(level + 1) + " density " + std::to_string(density) +
                                (smooth ? " smooth " : " stepped ") + def::filter_keys[int(filter)]);
                    }
    }
}

// Dave walks in front of what shines, whatever art the two have.
void check_hero_before_lamps(client::Window& w, def::Box area) {
    int compared = 0;
    for (unsigned mode = 0; mode < DATA_MODE_COUNT; ++mode)
        for (const int level : {2, 4}) {
            enter(w, mode, level, 0);
            for (int column = 1; column < VIEW_COLUMNS - 1; ++column)
                for (int row = 1; row < LEVEL_ROWS - 1; ++row) {
                    if (!w.scene_pack.light(GameScene::tile_key(mode, w.tile_at(column, row))) || w.solid(column * 16, row * 16)) continue;
                    auto& s = *w.session;
                    s.state.dave.x = int16_t(column * 16 - 2);
                    s.state.dave.y = int16_t((row + 1) * 16);
                    s.out = {};
                    out_level_view(&s.out, &s.state);
                    draw_actors(&s.state, &s.out);
                    s.apply_picture();
                    w.publish();
                    const auto plain = draw(w, area, false), lit = draw(w, area, true);
                    const auto world = w.scene.sample(0, false);
                    const auto dave = std::ranges::find(world.objects, std::uint64_t(DAVE_VISUAL_SLOT), [](const auto& object) { return object.id.slot; });
                    CHECK(dave != world.objects.end());
                    // The room can be darker beside a wall, but no lamp covers him.
                    for (int y = s.state.dave.y + 2; y < s.state.dave.y + 14; ++y)
                        for (int x = s.state.dave.x + 4; x < s.state.dave.x + 12; ++x) {
                            const auto at = std::size_t(line(y, area)) * area.w + x * area.w / 320;
                            CHECK(lit[at].r <= plain[at].r && lit[at].g <= plain[at].g && lit[at].b <= plain[at].b);
                            CHECK(lit[at].r >= plain[at].r / 4 && lit[at].g >= plain[at].g / 4 && lit[at].b >= plain[at].b / 4);
                            ++compared;
                        }
                }
        }
    CHECK(compared > 1000);
}

// Art that was painted for VGA appears in the colours of the other adapters, with light and without.
void check_adapters(client::Window& w, def::Box area) {
    w.values.hd = true;
    const auto& layer = w.pack_layers.front();
    for (unsigned mode = 0; mode < DATA_MODE_COUNT; ++mode) {
        const auto inks = adapter_inks(w.session->screen.palettes[mode], mode);
        const auto known = [&](def::Color color) {
            return std::ranges::any_of(inks, [&](auto ink) { return ink.r == color.r && ink.g == color.g && ink.b == color.b; });
        };
        for (const int level : {0, 2, 3, 4, 7}) {
            enter(w, mode, level, 0);
            CHECK(w.has_pack_art());
            const auto plain = draw(w, area, false), lit = draw(w, area, true);
            CHECK(plain != lit && w.few_colors() == (mode != DATA_MODE_VGA));
            if (mode == DATA_MODE_VGA) continue;
            CHECK(std::ranges::all_of(plain, known));
            CHECK(std::ranges::all_of(lit, known));
            // The player must always find his hero: dotted light leaves out no dot of him.
            const auto world = w.scene.sample(0, false);
            const auto dave = std::ranges::find(world.objects, std::uint64_t(DAVE_VISUAL_SLOT), [](const auto& object) { return object.id.slot; });
            CHECK(dave != world.objects.end());
            const auto* art = w.scene_pack.replacement(dave->asset);
            CHECK(art && !art->frames.empty());
            const int left = 2 * int(2 * std::floor((dave->position.x - world.camera.x) / 2)), top = 2 * int(dave->position.y);
            int dots = 0;
            for (int y = 0; y < art->frames[0]->height(); ++y)
                for (int x = 0; x < art->frames[0]->width(); ++x)
                    if (art->frames[0]->pixel(x, y).a) {
                        const auto at = std::size_t(top + y) * area.w + left + x;
                        CHECK(lit[at] == plain[at] && lit[at].r == art->frames[0]->pixel(x, y).r);
                        ++dots;
                    }
            CHECK(dots > 200);
        }
        if (mode == DATA_MODE_VGA) continue;
        std::size_t twins = 0;
        for (const auto& [id, item] : layer.replacements) {
            const auto* original = w.faithful_art->find(id);
            CHECK(original && original->width == item.width && original->height == item.height && !item.frames.empty());
            const int across = item.frames.front()->width() / item.width;
            if (item.kind != def::PackKind::layer)
                CHECK(across == 2 && item.frames.front()->width() == 2 * item.width && item.frames.front()->height() == 2 * item.height);
            ++twins;
        }
        CHECK(twins);
    }
}

// The images of two adapters can differ in size. A painting equal to the VGA image must land where the other one draws.
void check_places(client::Window& w) {
    def::PackLayer painted;
    for (const auto& [id, item] : w.faithful_art->items())
        if (item.name.starts_with("vga/") && item.kind != def::PackKind::layer && !item.frames.empty())
            painted.replacements.emplace(id, item);
    const auto edges = [](const def::Image& image, double scale) {
        std::array<double, 4> box{1e9, 1e9, 0, 0};
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
                if (image.pixel(x, y).a)
                    box = {std::min(box[0], x / scale), std::min(box[1], y / scale),
                           std::max(box[2], (x + 1) / scale), std::max(box[3], (y + 1) / scale)};
        return box;
    };
    for (const unsigned mode : {DATA_MODE_CGA, DATA_MODE_EGA}) {
        def::PackLayer twins;
        CHECK(add_adapter_art(twins, *w.faithful_art, std::span(&painted, 1), mode, w.session->screen.palettes[mode]));
        int moved = 0;
        for (const auto& [id, twin] : twins.replacements) {
            const auto* own = w.faithful_art->find(id);
            const auto* vga = w.faithful_art->find("vga/" + own->name.substr(4));
            CHECK(own && vga);
            if ((vga->width == own->width && vga->height == own->height) || own->frames.size() != 1) continue;
            const auto drawn = edges(*own->frames[0], 1), shown = edges(*twin.frames[0], Inks::fineness);
            for (int side = 0; side < 4; ++side)
                if (std::abs(drawn[side] - shown[side]) > 1)
                    throw std::runtime_error(own->name + " is misplaced by " + std::to_string(shown[side] - drawn[side]));
            ++moved;
        }
        CHECK(moved);
    }
}

// No output size mixes colours that the adapter does not have.
void check_inks(client::Window& w, def::Box area) {
    for (const unsigned mode : {DATA_MODE_CGA, DATA_MODE_EGA}) {
        const auto inks = adapter_inks(w.session->screen.palettes[mode], mode);
        for (const int level : {2, 4})
            for (const bool lighting : {false, true}) {
                enter(w, mode, level, 0);
                for (const auto color : draw(w, area, lighting))
                    CHECK(std::ranges::any_of(inks, [&](auto ink) { return ink.r == color.r && ink.g == color.g && ink.b == color.b; }));
            }
    }
}
} // namespace

// light DATA [PACK]
int main(int argc, char** argv) try {
    CHECK(argc == 2 || argc == 3);
    def::sdl::Runtime runtime{SDL_INIT_VIDEO};
    Options opts;
    opts.data = argv[1];
    opts.frames = 100000;
    client::Window plain(opts, {});
    plain.pack_layers.clear(); // no lamps at all
    plain.scene_pack.use(plain.faithful_art.get(), plain.pack_layers);
    if (argc == 3) opts.pack_dirs.push_back(argv[2]);
    client::Window w(opts, {});
    const def::Box area{0, 0, 640, 400}; // two whole pixels for each one, so all paths draw the same places
    for (auto* window : {&w, &plain}) {
        CHECK(SDL_SetWindowSize(window->display.window(), area.w, area.h));
        window->ui.update();
        window->values.frame_scale = def::FrameScale::stretch;
    }
    CHECK(!w.values.lighting);
    if (argc == 3) {
        check_adapters(w, area);
        const def::Box uneven{0, 0, 700, 523};
        CHECK(SDL_SetWindowSize(w.display.window(), uneven.w, uneven.h));
        w.ui.update();
        check_inks(w, uneven);
    }
    else {
        check_light(w, plain, area);
        check_windows(w, area);
        check_grounds(w, area);
        check_explosion(w);
        check_places(w);
        for (const def::Box size : {area, def::Box{0, 0, 800, 600}}) {
            client::Window fresh(opts, {});
            CHECK(SDL_SetWindowSize(fresh.display.window(), size.w, size.h));
            fresh.ui.update();
            fresh.values.frame_scale = def::FrameScale::stretch;
            check_full_light(fresh, size);
            check_hero_before_lamps(fresh, size);
        }
    }
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << "\n";
    return 1;
}
