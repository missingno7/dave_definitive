#include "window.hpp"
#include <chrono>

#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr))                                                                                         \
            throw std::runtime_error(#expr);                                                                 \
    } while (0)

static std::shared_ptr<const def::Image> indexed_marker(const def::PackItem& item) {
    const int width = 2 * item.width, height = 2 * item.height;
    std::vector<std::uint8_t> colors(width * height), mask(width * height, 1);
    for (int y = height / 4; y < 3 * height / 4; ++y)
        for (int x = width / 4; x < 3 * width / 4; ++x) {
            colors[y * width + x] = 250;
            mask[y * width + x] = 0;
        }
    const auto palette = item.frames.front()->palette();
    return std::make_shared<def::Image>(width, height, std::move(colors),
        std::vector<def::Color>(palette.begin(), palette.end()), std::move(mask));
}

static void paint_explosion(def::PackItem& item) {
    constexpr std::array<def::Color, 8> colors = {{{230, 20, 40, 255}, {20, 220, 60, 255},
                                                  {30, 60, 230, 255}, {240, 180, 20, 255},
                                                  {200, 30, 220, 255}, {20, 200, 210, 255},
                                                  {220, 220, 220, 255}, {100, 50, 20, 255}}};
    item.frames.clear();
    for (auto color : colors)
        item.frames.push_back(std::make_shared<def::Image>(item.width * 2, item.height * 2,
            std::vector<def::Color>(item.width * item.height * 4, color)));
}

int main(int argc, char** argv) {
    if (argc != 2)
        return 2;
    def::sdl::Runtime runtime{SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD};
    Options opt;
    opt.data = argv[1];
    opt.frames = 300;
    const fs::path directory = "test-hd-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    CHECK(fs::create_directory(directory));
    struct Fixture {
        fs::path directory;
        ~Fixture() {
            std::error_code ec;
            fs::remove_all(directory, ec);
        }
    } fixture{directory};
    const auto legacy_config = fixture.directory / "dave.cfg";
    constexpr std::string_view legacy =
        "DAVE_CONFIG 1\r\nvideo 2\r\nsound 0\r\nkeys 1 2 3 4 5 6 7 8 9 10\r\n";
    CHECK(def::write_text_file_atomic(legacy_config, legacy).status == def::TextWriteStatus::Written);
    auto cfg = client::load_config(legacy_config);
    CHECK(cfg.video_mode == 2 && cfg.sound_enabled == 0 && cfg.keys[0] == 1 && cfg.keys[9] == 10);
    cfg.keys[9] = 127;
    CHECK(client::save_config(legacy_config, cfg));
    const auto reloaded = client::load_config(legacy_config);
    CHECK(reloaded.video_mode == 2 && reloaded.sound_enabled == 0 && std::ranges::equal(reloaded.keys, cfg.keys));
    {
        settings native{};
        settings_default(&native);
        const auto faithful = dave_pack(Session(opt.data, native, {}, false), false);
        def::PackCatalog pack("dave");
        for (const auto& [id, base] : faithful.items()) {
            auto item = base;
            if (item.name.ends_with("/tile/empty")) {
                item.frames = {std::make_shared<def::Image>(32, 32,
                    std::vector<def::Color>(32 * 32, {27, 55, 123}))};
            } else if (item.name.starts_with("vga/dave/")) {
                item.frames = {indexed_marker(item)};
            } else if (item.name == "vga/effect/explosion") {
                paint_explosion(item);
            } else {
                continue;
            }
            pack.add(std::move(item));
        }
        opt.pack_dirs.push_back(directory / "pack");
        def::export_pack(pack, opt.pack_dirs.front());
    }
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
    // Use SDL's virtual joystick API to exercise the device event path.
    SDL_VirtualJoystickDesc virtual_desc{};
    SDL_INIT_INTERFACE(&virtual_desc);
    virtual_desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    virtual_desc.nbuttons = 5;
    virtual_desc.button_mask = (1u << SDL_GAMEPAD_BUTTON_START) |
                               (1u << SDL_GAMEPAD_BUTTON_DPAD_RIGHT) |
                               (1u << SDL_GAMEPAD_BUTTON_EAST) |
                               (1u << SDL_GAMEPAD_BUTTON_SOUTH) |
                               (1u << SDL_GAMEPAD_BUTTON_WEST);
    virtual_desc.name = "Dave Definitive interactive test gamepad";
    const SDL_JoystickID virtual_id = SDL_AttachVirtualJoystick(&virtual_desc);
    CHECK(virtual_id != 0);
    char guid[33]{};
    SDL_GUIDToString(SDL_GetJoystickGUIDForID(virtual_id), guid, sizeof(guid));
    const std::string mapping = std::string(guid) +
                                ",Dave Definitive interactive test gamepad,dpright:b0,start:b1,b:b2,a:b3,x:b4";
    CHECK(SDL_SetGamepadMapping(virtual_id, mapping.c_str()));
    SDL_Event device{};
    device.type = SDL_EVENT_GAMEPAD_ADDED;
    device.gdevice.which = virtual_id;
    w.event(device);
    CHECK(w.pads.slot(virtual_id) >= 0);
    SDL_Joystick* joystick = SDL_OpenJoystick(virtual_id);
    CHECK(joystick);
    auto pump_device_events = [&] {
        SDL_PumpEvents();
        bool mapped_button = false;
        SDL_Event polled{};
        while (SDL_PollEvent(&polled)) {
            if (polled.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN &&
                polled.gbutton.which == virtual_id &&
                polled.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_RIGHT)
                mapped_button = true;
            w.event(polled);
        }
        return mapped_button;
    };
    CHECK(SDL_SetJoystickVirtualButton(joystick, 0, true));
    CHECK(pump_device_events());
    CHECK(w.controls.sample(w.session->config).dir == DIR_E);
    CHECK(SDL_SetJoystickVirtualButton(joystick, 0, false));
    pump_device_events();
    CHECK(w.controls.sample(w.session->config).dir == DIR_NONE);

    // Up (jump), Fire and Jetpack must survive simultaneous button presses.
    for (int button : {3, 4, 2}) {
        CHECK(SDL_SetJoystickVirtualButton(joystick, button, true));
        pump_device_events();
    }
    const auto combined = w.controls.sample(w.session->config);
    CHECK(combined.dir == DIR_N && combined.fire && combined.jump);
    for (int button : {3, 4, 2}) {
        CHECK(SDL_SetJoystickVirtualButton(joystick, button, false));
        pump_device_events();
    }
    const auto released = w.controls.sample(w.session->config);
    CHECK(released.dir == DIR_NONE && !released.fire && !released.jump);

    const auto pad_menu_step = w.session->steps;
    CHECK(SDL_SetJoystickVirtualButton(joystick, 1, true));
    pump_device_events();
    CHECK(w.menu && w.session->steps == pad_menu_step);
    CHECK(SDL_SetJoystickVirtualButton(joystick, 1, false));
    pump_device_events();
    CHECK(SDL_SetJoystickVirtualButton(joystick, 2, true));
    pump_device_events();
    CHECK(!w.menu);
    CHECK(SDL_SetJoystickVirtualButton(joystick, 2, false));
    pump_device_events();

    // A held direction must be cleared when SDL reports device removal.
    CHECK(SDL_SetJoystickVirtualButton(joystick, 0, true));
    pump_device_events();
    CHECK(w.controls.sample(w.session->config).dir == DIR_E);
    // A keyboard key holding the same action must survive pad removal.
    SDL_Event physical{};
    physical.type = SDL_EVENT_KEY_DOWN;
    physical.key.scancode = SDL_SCANCODE_RIGHT;
    physical.key.down = true;
    w.event(physical);
    SDL_CloseJoystick(joystick);
    CHECK(SDL_DetachVirtualJoystick(virtual_id));
    SDL_PumpEvents();
    SDL_Event removed{};
    bool removed_event = false;
    while (SDL_PollEvent(&removed)) {
        removed_event |= removed.type == SDL_EVENT_GAMEPAD_REMOVED && removed.gdevice.which == virtual_id;
        w.event(removed);
    }
    CHECK(removed_event);
    CHECK(w.pads.slot(virtual_id) < 0);
    CHECK(w.controls.sample(w.session->config).dir == DIR_E);
    physical.type = SDL_EVENT_KEY_UP;
    physical.key.down = false;
    w.event(physical);
    CHECK(w.controls.sample(w.session->config).dir == DIR_NONE);
    CHECK(w.frame_scale == def::FrameScale::fit);
    CHECK(w.hd);
    SDL_Event finger{};
    finger.type = SDL_EVENT_FINGER_DOWN;
    finger.tfinger.windowID = SDL_GetWindowID(w.display.window());
    finger.tfinger.touchID = 1;
    finger.tfinger.fingerID = 123;
    const auto area = w.ui.output();
    w.touch.project(area, w.ui.safe(), def::fit_frame(area, 320, 240, 1.0, w.frame_scale));
    const auto center = [&](std::size_t control) {
        const auto box = w.touch.bounds(control);
        return std::pair{(box.x + box.w * .5f) / area.w, (box.y + box.h * .5f) / area.h};
    };
    const auto [menu_x, menu_y] = center(4);
    finger.tfinger.x = menu_x;
    finger.tfinger.y = menu_y;
    w.event(finger);
    CHECK(w.menu);
    const auto touch_menu_step = w.session->steps;
    w.frame(200000000);
    CHECK(w.session->steps == touch_menu_step);
    finger.type = SDL_EVENT_FINGER_UP;
    w.event(finger);
    SDL_Event close_menu{};
    close_menu.type = SDL_EVENT_KEY_DOWN;
    close_menu.key.scancode = SDL_SCANCODE_ESCAPE;
    close_menu.key.down = true;
    w.event(close_menu);
    CHECK(!w.menu);
    close_menu.type = SDL_EVENT_KEY_UP;
    close_menu.key.down = false;
    w.event(close_menu);
    // The stick and Fire are independent fingers. Losing one contact must
    // release that action without leaving a stuck key or stopping movement.
    auto contact = [&](Uint32 type, SDL_FingerID id, float x, float y) {
        finger.type = type;
        finger.tfinger.fingerID = id;
        finger.tfinger.x = x;
        finger.tfinger.y = y;
        w.event(finger);
    };
    auto touch_sample = [&] {
        frame_input input{};
        input.dir = DIR_NONE;
        w.touch.apply(input);
        return input;
    };
    contact(SDL_EVENT_FINGER_DOWN, 41, .15f, .65f);
    contact(SDL_EVENT_FINGER_MOTION, 41, .28f, .65f);
    const auto [fire_x, fire_y] = center(3);
    contact(SDL_EVENT_FINGER_DOWN, 42, fire_x, fire_y);
    auto moving = touch_sample();
    CHECK(moving.dir == DIR_E && moving.fire);
    contact(SDL_EVENT_FINGER_CANCELED, 42, fire_x, fire_y);
    moving = touch_sample();
    CHECK(moving.dir == DIR_E && !moving.fire);
    contact(SDL_EVENT_FINGER_UP, 41, .28f, .65f);
    CHECK(touch_sample().dir == DIR_NONE);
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
    const def::Box touch_area{0, 0, 320, 240};
    w.touch.project(touch_area, touch_area, touch_area);
    const auto fire = w.touch.bounds(3);
    w.touch.pointer({def::sdl::Phase::down, 40, fire.x + fire.w / 2, fire.y + fire.h / 2, true}, false);
    w.frame(150000000);
    w.touch.pointer({def::sdl::Phase::up, 40, fire.x + fire.w / 2, fire.y + fire.h / 2, true}, false);
    CHECK(w.session->state.mode == MODE_PLAY);
    auto initial = w.session->state.dave.x;
    press(SDL_SCANCODE_RIGHT, true);
    for (int i = 0; i < 4; ++i)
        w.frame(150000000);
    CHECK(w.session->state.dave.x > initial);
    CHECK(w.audio.stats().pushed_frames > 0);
    CHECK(w.scene.ready() && !w.hd && !w.interpolate);

    const unsigned mode = w.session->screen.mode;
    const int player_id = w.session->screen.player_image;
    const auto player_size = present_size(&w.session->screen, player_id);
    CHECK(player_size.width > 0 && player_size.height > 0);
    const auto explosion_size = present_size(
        &w.session->screen, present_sprite_id(&w.session->screen, SPRITE_EXPLOSION, 0));
    CHECK(explosion_size.width > 0 && explosion_size.height > 0);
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
        const auto frame = def::sdl::read_pixels(w.display.renderer());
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
        const auto image = def::sdl::read_pixels(w.display.renderer());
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
    w.touch.project(touch_area, touch_area, touch_area);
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
    const auto jetpack = w.touch.bounds(2);
    w.touch.pointer({def::sdl::Phase::down, 45, jetpack.x + jetpack.w / 2, jetpack.y + jetpack.h / 2, true}, false);
    touched = {};
    touched.dir = DIR_NONE;
    w.touch.apply(touched);
    CHECK(touched.jump);
    w.touch.pointer({def::sdl::Phase::up, 45, jetpack.x + jetpack.w / 2, jetpack.y + jetpack.h / 2, true}, false);
    {
        // One tap beside the buttons starts a game from the title, like any key. A tap on Menu does not.
        Options title = opt;
        title.frames = 100000;
        client::Window tablet(title);
        const def::Box area{0, 0, 960, 600};
        tablet.touch.project(area, area, area);
        for (int i = 0; i < 2000 && tablet.session->state.mode != MODE_TITLE; ++i) tablet.advance();
        CHECK(tablet.session->state.mode == MODE_TITLE);
        const auto corner = tablet.touch.bounds(4);
        const auto finger = [&](def::sdl::Phase phase, int x, int y) {
            tablet.touch.pointer({phase, 47, x, y, true}, false);
        };
        finger(def::sdl::Phase::down, corner.x + corner.w / 2, corner.y + corner.h / 2);
        finger(def::sdl::Phase::up, corner.x + corner.w / 2, corner.y + corner.h / 2);
        CHECK(!tablet.touch.tapped());
        finger(def::sdl::Phase::down, 480, 200);
        finger(def::sdl::Phase::up, 480, 200);
        for (int i = 0; i < 400 && tablet.session->state.mode != MODE_PLAY; ++i) tablet.advance();
        CHECK(tablet.session->state.mode == MODE_PLAY);
        CHECK(!tablet.touch.tapped());
    }
    w.choose(9);
    w.touch.pointer({def::sdl::Phase::down, 46, 950, 50, true}, true);
    CHECK(w.touch.editing() && !w.touch.take_menu_request());
    w.touch.clear();
    CHECK(w.touch.editing() && !w.touch.take_menu_request());
    const auto editor_safe = w.ui.safe();
    const int cancel_x = editor_safe.x + editor_safe.w * 93 / 100;
    const int cancel_y = editor_safe.y + editor_safe.h * 8 / 100;
    w.touch.pointer({def::sdl::Phase::down, 46, cancel_x, cancel_y, true}, true);
    w.touch.pointer({def::sdl::Phase::up, 46, cancel_x, cancel_y, true}, true);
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
    SDL_Event name_touch{};
    name_touch.type = SDL_EVENT_FINGER_DOWN;
    name_touch.tfinger.touchID = 1;
    name_touch.tfinger.fingerID = 1;
    name_touch.tfinger.x = .16f;
    name_touch.tfinger.y = .71f;
    w.event(name_touch);
    const auto pad = [&](int button) {
        SDL_Event event{};
        event.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        event.gbutton.button = static_cast<Uint8>(button);
        event.gbutton.down = true;
        w.event(event);
    };
    pad(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
    pad(SDL_GAMEPAD_BUTTON_SOUTH);
    pad(SDL_GAMEPAD_BUTTON_EAST);
    SDL_Event text{};
    text.type = SDL_EVENT_TEXT_INPUT;
    text.text.text = "\xf0\x9f\x8f\x86\xc3\xa7" "dZ?";
    w.event(text);
    SDL_Event escape{};
    escape.type = SDL_EVENT_KEY_DOWN;
    escape.key.scancode = SDL_SCANCODE_ESCAPE;
    w.event(escape);
    pad(SDL_GAMEPAD_BUTTON_START);
    for (int i = 0; i < 80 && w.entering_initials(); ++i) w.advance();
    CHECK(!w.entering_initials() && !w.initials.visible() && w.session->out.scores_dirty);
    CHECK(std::string_view(game.score_file[0].initials, 3) == "ACD");
}
