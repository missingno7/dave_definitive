#include "window.hpp"
#include <chrono>

#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr))                                                                                         \
            throw std::runtime_error(#expr);                                                                 \
    } while (0)

static void save_indexed_bmp(const std::filesystem::path& path, int width, int height) {
    def::sdl::SurfacePtr image(SDL_CreateSurface(width, height, SDL_PIXELFORMAT_INDEX8), SDL_DestroySurface);
    CHECK(image && SDL_CreateSurfacePalette(image.get()));
    std::array<SDL_Color, 256> colors{};
    colors[0] = {255, 0, 255, 255};
    colors[250] = {1, 2, 3, 255};
    CHECK(SDL_SetPaletteColors(SDL_GetSurfacePalette(image.get()), colors.data(), 0, int(colors.size())));
    CHECK(SDL_LockSurface(image.get()));
    for (int y = 0; y < height; ++y) {
        auto* row = static_cast<std::uint8_t*>(image->pixels) + y * image->pitch;
        for (int x = 0; x < width; ++x)
            row[x] = x >= width / 4 && x < 3 * width / 4 && y >= height / 4 && y < 3 * height / 4 ? 250 : 0;
    }
    SDL_UnlockSurface(image.get());
    CHECK(SDL_SaveBMP(image.get(), path.string().c_str()));
}

static void save_color_strip(const std::filesystem::path& path, int width, int height, int frames) {
    def::sdl::SurfacePtr image(
        SDL_CreateSurface(width * frames * 2, height * 2, SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
    CHECK(image);
    constexpr std::array<SDL_Color, 8> colors = {{{230, 20, 40, 255}, {20, 220, 60, 255},
                                                  {30, 60, 230, 255}, {240, 180, 20, 255},
                                                  {200, 30, 220, 255}, {20, 200, 210, 255},
                                                  {220, 220, 220, 255}, {100, 50, 20, 255}}};
    for (int frame = 0; frame < frames; ++frame) {
        SDL_Rect cell{frame * width * 2, 0, width * 2, height * 2};
        CHECK(SDL_FillSurfaceRect(image.get(), &cell,
                                  SDL_MapSurfaceRGBA(image.get(), colors[frame].r, colors[frame].g,
                                                     colors[frame].b, colors[frame].a)));
    }
    CHECK(SDL_SaveBMP(image.get(), path.string().c_str()));
}

int main(int argc, char** argv) {
    if (argc != 2 || !SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO))
        return 2;
    client::SDLGuard guard;
    Options opt;
    opt.data = argv[1];
    opt.frames = 300;
    opt.hd_dir = "test-hd-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    CHECK(fs::create_directory(opt.hd_dir));
    struct Fixture {
        fs::path directory;
        ~Fixture() {
            std::error_code ec;
            fs::remove_all(directory, ec);
        }
    } fixture{opt.hd_dir};
    for (auto mode : {"cga", "ega", "vga"})
        fs::create_directories(opt.hd_dir / mode);
    def::sdl::SurfacePtr marker(SDL_CreateSurface(32, 32, SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
    CHECK(marker && SDL_FillSurfaceRect(marker.get(), nullptr, SDL_MapSurfaceRGB(marker.get(), 27, 55, 123)));
    for (auto mode : {"cga", "ega", "vga"})
        CHECK(SDL_SaveBMP(marker.get(), (opt.hd_dir / mode / "0.bmp").string().c_str()));
    for (auto mode : {"cga", "ega", "vga"})
        save_indexed_bmp(opt.hd_dir / mode / "0.idx.bmp", 4, 4);
    CHECK(def::fit_frame({0, 0, 1000, 700}, 320, 240, 1.0, def::FrameScale::fit) ==
          (def::Box{33, 0, 933, 700}));
    CHECK(def::fit_frame({0, 0, 1000, 700}, 320, 240, 1.0, def::FrameScale::integer) ==
          (def::Box{180, 110, 640, 480}));
    CHECK(def::fit_frame({0, 0, 1000, 700}, 320, 240, 1.0, def::FrameScale::stretch) ==
          (def::Box{0, 0, 1000, 700}));
    {
        client::Window keyboard(opt);
        keyboard.frame(100000000);
        SDL_KeyboardEvent space{};
        space.scancode = SDL_SCANCODE_SPACE;
        space.down = true;
        keyboard.key(space, int(space.scancode));
        space.down = false;
        keyboard.key(space, int(space.scancode));
        keyboard.frame(150000000);
        CHECK(keyboard.session->state.mode == MODE_PLAY);
    }
    client::Window w(opt);
    CHECK(w.frame_scale == def::FrameScale::fit);
    CHECK(w.hd);
    // Select the player's frame before the first scene draw caches its art.
    w.hd = false;
    auto press = [&](SDL_Scancode key, bool down) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.scancode = key;
        e.key.down = down;
        w.event(e);
    };
    auto tap = [&](SDL_Scancode key) {
        press(key, true);
        press(key, false);
    };
    w.frame(100000000);
    w.touch.project({0, 0, 320, 240});
    w.touch.pointer({def::sdl::Phase::down, 40, 291, 136, true}, false);
    w.frame(150000000);
    w.touch.pointer({def::sdl::Phase::up, 40, 291, 136, true}, false);
    CHECK(w.session->state.mode == MODE_PLAY);
    auto initial = w.session->state.dave.x;
    press(SDL_SCANCODE_RIGHT, true);
    for (int i = 0; i < 4; ++i)
        w.frame(150000000);
    CHECK(w.session->state.dave.x > initial);
    CHECK(w.audio.stats().pushed_frames > 0);
    CHECK(w.scene.ready() && !w.hd && !w.interpolate);

    const unsigned mode = w.session->screen.mode;
    // The explosion pass also binds the player. Install both before the first draw.
    const int player_id = w.session->screen.player_image;
    const auto player_size = present_size(&w.session->screen, player_id);
    CHECK(player_size.width > 0 && player_size.height > 0);
    auto indexed_path = w.packs[mode] / (std::to_string(player_id) + ".idx.bmp");
    save_indexed_bmp(indexed_path, player_size.width * 2, player_size.height * 2);
    const auto explosion_size = present_size(
        &w.session->screen, present_sprite_id(&w.session->screen, SPRITE_EXPLOSION, 0));
    CHECK(explosion_size.width > 0 && explosion_size.height > 0);
    auto clip_path = w.packs[mode] / "clips";
    fs::create_directories(clip_path);
    save_color_strip(clip_path / "explosion.bmp", int(explosion_size.width), int(explosion_size.height), 8);
    auto& explosion = w.session->state.explosions[0];
    explosion = {};
    explosion.active = 1;
    explosion.life = 110;
    explosion.anim = 13;
    explosion.frame = 0;
    explosion.x = 80;
    explosion.y = 80;
    w.session->out = {};
    w.session->out.spawned_explosions = 1;
    w.scene.publish(*w.session);
    w.hd = true;
    w.render_level({0, 0, 320, 200});
    auto pixel = [&](int x, int y) {
        def::sdl::SurfacePtr frame(SDL_RenderReadPixels(w.display.renderer(), nullptr), SDL_DestroySurface);
        CHECK(frame);
        Uint8 r{}, g{}, b{}, a{};
        CHECK(SDL_ReadSurfacePixel(frame.get(), x, y, &r, &g, &b, &a));
        return def::Color{r, g, b, a};
    };
    CHECK(pixel(80 + int(explosion_size.width / 2), 80 + int(explosion_size.height / 2)) ==
          (def::Color{230, 20, 40, 255}));
    ++w.session->steps;
    explosion.life = 103;
    w.session->out = {};
    w.scene.publish(*w.session);
    w.render_level({0, 0, 320, 200});
    CHECK(pixel(80 + int(explosion_size.width / 2), 80 + int(explosion_size.height / 2)) ==
          (def::Color{20, 220, 60, 255}));
    CHECK(explosion.life == 103);
    w.hd = false;
    w.render_level({0, 0, 320, 200});
    CHECK(pixel(80 + int(explosion_size.width / 2), 80 + int(explosion_size.height / 2)) !=
          (def::Color{20, 220, 60, 255}));
    w.hd = true;

    auto sample = w.scene.sample(0, false);
    auto player = std::find_if(sample.objects.begin(), sample.objects.end(),
                               [](const auto& object) { return object.id.slot == 1; });
    CHECK(player != sample.objects.end());
    int player_x = int(std::round(player->position.x - sample.camera.x)) + int(player->size.width / 2);
    int player_y = int(std::round(player->position.y - sample.camera.y)) + int(player->size.height / 2);
    auto native_player = GameScene::sprite(*w.session, player->asset);
    int transparent_x = -1, transparent_y = -1;
    for (int y = 0; y < player_size.height / 4 && transparent_y < 0; ++y)
        for (int x = 0; x < player_size.width / 4; ++x)
            if (native_player.image->pixel(x, y, w.session->screen.palettes[mode]).a == 0) {
                transparent_x = x;
                transparent_y = y;
                break;
            }
    CHECK(transparent_x >= 0);
    int edge_x = int(std::round(player->position.x - sample.camera.x)) + transparent_x;
    int edge_y = int(std::round(player->position.y - sample.camera.y)) + transparent_y;
    const std::array<std::uint8_t, PRESENT_PIXELS> original_indices = [&] {
        std::array<std::uint8_t, PRESENT_PIXELS> result{};
        std::copy_n(w.session->screen.pixels, result.size(), result.begin());
        return result;
    }();
    w.session->screen.palettes[mode][250] = {17, 213, 59, 255};
    w.render_level({0, 0, 320, 200});
    CHECK(pixel(player_x, player_y) == (def::Color{17, 213, 59, 255}));
    const auto transparent_edge = pixel(edge_x, edge_y);
    auto without_player = sample;
    std::erase_if(without_player.objects, [](const auto& object) { return object.id.slot == 1; });
    auto background_pixel = [&] {
        auto* renderer = w.display.renderer();
        CHECK(SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255));
        CHECK(SDL_RenderClear(renderer));
        w.sprites.draw(without_player, {0, 0, 320, 200}, {320, 200}, w.active_filter(), w.hd,
                       w.session->screen.palettes[mode]);
        return pixel(edge_x, edge_y);
    };
    CHECK(background_pixel() == transparent_edge);
    w.render_level({0, 0, 320, 200});
    w.session->screen.palettes[mode][250] = {201, 31, 227, 255};
    w.render_level({0, 0, 320, 200});
    CHECK(pixel(player_x, player_y) == (def::Color{201, 31, 227, 255}));
    const auto changed_edge = pixel(edge_x, edge_y);
    CHECK(background_pixel() == changed_edge);
    w.render_level({0, 0, 320, 200});
    CHECK(std::equal(original_indices.begin(), original_indices.end(), w.session->screen.pixels));
    auto marker_visible = [&] {
        w.render_level({0, 0, 320, 200});
        def::sdl::SurfacePtr image(SDL_RenderReadPixels(w.display.renderer(), nullptr), SDL_DestroySurface);
        CHECK(image);
        int count = 0;
        for (int y = 0; y < 200; y++)
            for (int x = 0; x < 320; x++) {
                Uint8 r, g, b, a;
                CHECK(SDL_ReadSurfacePixel(image.get(), x, y, &r, &g, &b, &a));
                if (r == 27 && g == 55 && b == 123) {
                    CHECK(y >= 16 && y < 166);
                    ++count;
                }
            }
        return count > 100;
    };
    CHECK(marker_visible());
    CHECK(w.active_filter() == def::Filter::Linear);
    w.choose(1);
    CHECK(w.active_filter() == def::Filter::Nearest);
    w.choose(1);
    w.choose(5);
    CHECK(w.active_filter() == def::Filter::Nearest);
    CHECK(!w.hd && !marker_visible());
    const auto now = w.session->steps;
    tap(SDL_SCANCODE_F12);
    w.frame(500000000);
    CHECK(w.menu && w.session->steps == now && w.controls.sample(w.session->config).dir == DIR_NONE);
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RIGHT);
    CHECK(w.filter == def::Filter::Linear);
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    CHECK(w.muted);
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    CHECK(w.interpolate);
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    CHECK(w.hd && marker_visible());
    CHECK(!w.spatial);
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    CHECK(w.spatial && w.audio.channels() == 2);
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    CHECK(w.frame_scale == def::FrameScale::integer);
    tap(SDL_SCANCODE_RETURN);
    CHECK(w.frame_scale == def::FrameScale::stretch);
    w.choose(2);
    CHECK(!w.muted);
    w.frame(50000000);
    tap(SDL_SCANCODE_ESCAPE);
    w.frame(1000000000);
    CHECK(!w.menu && w.session->steps == now && w.controls.sample(w.session->config).key == 0);
    w.frame(100000000);
    CHECK(w.session->steps > now);
    press(SDL_SCANCODE_LEFT, true);
    SDL_KeyboardEvent e{};
    e.down = true;
    e.scancode = SDL_SCANCODE_LEFT;
    w.controls.event(e, SDL_SCANCODE_COUNT);
    w.controls.disconnect(0);
    CHECK(w.controls.sample(w.session->config).dir == DIR_W);
    w.touch.project({0, 0, 320, 240});
    frame_input touched{};
    w.touch.pointer({def::sdl::Phase::down, 43, 263, 178, false}, false);
    touched.dir = DIR_NONE;
    w.touch.apply(touched);
    CHECK(!touched.jump);
    w.touch.pointer({def::sdl::Phase::up, 43, 263, 178, false}, false);
    w.touch.pointer({def::sdl::Phase::down, 44, 44, 180, true}, false);
    w.touch.pointer({def::sdl::Phase::move, 44, 92, 180, true}, false);
    touched = {};
    touched.dir = DIR_NONE;
    w.touch.apply(touched);
    CHECK(touched.dir == DIR_E);
    w.touch.pointer({def::sdl::Phase::up, 44, 92, 180, true}, false);
    touched = {};
    touched.dir = DIR_NONE;
    w.touch.apply(touched);
    CHECK(touched.dir == DIR_NONE);
    w.touch.pointer({def::sdl::Phase::down, 45, 263, 178, true}, false);
    touched = {};
    touched.dir = DIR_NONE;
    w.touch.apply(touched);
    CHECK(touched.jump);
    w.touch.pointer({def::sdl::Phase::up, 45, 263, 178, true}, false);
    w.touch.begin_edit();
    w.touch.pointer({def::sdl::Phase::down, 46, 950, 50, true}, true);
    CHECK(w.touch.editing() && !w.touch.take_menu_request());
    w.touch.clear();
    CHECK(w.touch.editing() && !w.touch.take_menu_request());
    w.touch.cancel_edit();
    CHECK(!w.touch.editing());

    SDL_Event lost{};
    lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    w.event(lost);
    CHECK(w.controls.sample(w.session->config).dir == DIR_NONE);

    // Drive the real score cursor through game_program_tick after a seeded loss.
    auto& game = w.session->state;
    game.seq = {};
    game.seq.stepping = 1;
    game.seq.program.pc = 2;
    game.score = 98765;
    for (int i = 0; i < 1200 && !w.entering_initials(); ++i) w.advance();
    CHECK(w.entering_initials() && w.initials.visible());
    w.frame(0);
    auto box = w.initials_box();
    w.initials.pointer(box, box.x + box.w / 20, box.y + box.h / 8);
    w.initials.pad(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
    w.initials.pad(SDL_GAMEPAD_BUTTON_SOUTH);
    w.initials.pad(SDL_GAMEPAD_BUTTON_EAST);
    w.initials.pad(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
    w.initials.pad(SDL_GAMEPAD_BUTTON_SOUTH);
    w.initials.pad(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
    w.initials.pad(SDL_GAMEPAD_BUTTON_SOUTH);
    w.initials.pad(SDL_GAMEPAD_BUTTON_START);
    for (int i = 0; i < 80 && w.entering_initials(); ++i) w.advance();
    CHECK(!w.entering_initials() && !w.initials.visible() && w.session->out.scores_dirty);
    CHECK(std::string_view(game.score_file[0].initials, 3) == "ACD");
}
