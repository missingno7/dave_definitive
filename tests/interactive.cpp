#include "system_menu.hpp"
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

static void demo_input_cuts(Options opt) {
    using namespace menu_test;
    opt.frames = 10000;
    client::Window w(opt, std::nullopt);
    for (int i = 0; i < 3000 && w.session->state.mode != MODE_DEMO; ++i) w.advance();
    CHECK(w.session->state.mode == MODE_DEMO);
    const auto area = w.ui.output();
    const auto corner = w.system.control_bounds(def::sdl::menu_control);
    for (const auto& [stop, resume] : {std::pair{0u, 0u},
         std::pair{Uint32(SDL_EVENT_WINDOW_FOCUS_LOST), Uint32(SDL_EVENT_WINDOW_FOCUS_GAINED)},
         std::pair{Uint32(SDL_EVENT_WILL_ENTER_BACKGROUND), Uint32(SDL_EVENT_DID_ENTER_FOREGROUND)}}) {
        SDL_Event held{};
        held.type = SDL_EVENT_KEY_DOWN;
        held.key.scancode = SDL_SCANCODE_RIGHT;
        held.key.down = true;
        w.event(held);
        finger(w, SDL_EVENT_FINGER_DOWN, area.w / 3, area.h / 2);
        CHECK(w.touch.tapped() && w.controls.sample(w.session->config).dir == DIR_E);
        const auto step = w.session->steps;
        SDL_Event event{};
        if (stop) {
            event.type = stop;
            w.event(event);
        } else {
            tap(w, corner, 74);
            CHECK(w.system.paused());
        }
        w.frame(200000000);
        CHECK(w.session->steps == step);
        if (resume) {
            event.type = resume;
            w.event(event);
        } else key(w, SDL_SCANCODE_ESCAPE);
        held.key.repeat = true;
        w.event(held);
        finger(w, SDL_EVENT_FINGER_UP, area.w / 3, area.h / 2);
        CHECK(w.controls.sample(w.session->config).key == 0 &&
              w.controls.sample(w.session->config).dir == DIR_NONE);
        for (int i = 0; i < 32; ++i) w.advance();
        CHECK(w.session->state.mode == MODE_DEMO);
    }
    tap(w, {area.w / 3, area.h / 2, 1, 1});
    for (int i = 0; i < 60 && w.session->state.mode == MODE_DEMO; ++i) w.advance();
    CHECK(w.session->state.mode == MODE_PLAY);
}

static void edited_touch(Options opt) {
    using namespace menu_test;
    using Menu = client::Window::SystemMenu;
    opt.touch = true;
    client::Window w(opt, std::nullopt);
    const auto resize = [&](int width, int height) {
        CHECK(SDL_SetWindowSize(w.display.window(), width, height));
        SDL_Event event{};
        event.type = SDL_EVENT_WINDOW_RESIZED;
        w.event(event);
        CHECK(w.ui.output().w == width && w.ui.output().h == height);
    };
    resize(1280, 720);
    w.frame(100000000);
    key(w, SDL_SCANCODE_SPACE);
    w.frame(200000000);
    CHECK(w.session->state.mode == MODE_PLAY);
    w.system.open(Menu::Sheet::touch);
    tap(w, w.system.control_bounds("fire"));
    w.system.edit(Menu::Tool::toggle);
    w.system.edit(Menu::Tool::fixed_stick);
    w.system.edit(Menu::Tool::apply);
    CHECK(!w.system.paused() && w.configuration.layout()->hidden(client::TouchControls::fire));
    tap(w, w.system.control_bounds("fire"));
    CHECK(!w.touch.held(client::TouchControls::fire));

    const auto start = [&](SDL_FingerID id) {
        const auto stick = w.system.control_bounds("move");
        const auto x = stick.x + stick.w * .5f, y = stick.y + stick.h * .5f;
        finger(w, SDL_EVENT_FINGER_DOWN, x, y, id);
        finger(w, SDL_EVENT_FINGER_MOTION, x + stick.w / 2, y, id);
        frame_input input{};
        w.touch.sample(input);
        w.touch.consume();
        CHECK(input.dir == DIR_E);
    };
    start(73);
    resize(720, 1280);
    const auto new_box = w.system.control_bounds("move");
    const auto new_x = new_box.x + new_box.w / 2, new_y = new_box.y + new_box.h / 2;
    finger(w, SDL_EVENT_FINGER_MOTION, new_x + new_box.w / 2, new_y);
    CHECK(!w.touch.stick_view().active);
    start(74);
    finger(w, SDL_EVENT_FINGER_UP, new_x, new_y, 73);
    CHECK(w.touch.stick_view().active);
    finger(w, SDL_EVENT_FINGER_UP, new_x, new_y, 74);
    CHECK(!w.touch.stick_view().active);
}

static void touch_during_scroll(Options opt) {
    opt.touch = true;
    client::Window w(opt);
    auto& s = *w.session;
    auto& game = s.state;
    game.mode = MODE_PLAY;
    game.dave.x = 282;
    game.dave.y = 16;
    game.dave.state = DAVE_ALIVE | DAVE_WALK;
    game.dave.move_throttle = 1;
    game.inv.has_gun = 1;
    for (auto& row : game.level_maps[0])
        std::ranges::fill(row, 0);

    w.controls.key(SDL_SCANCODE_RIGHT, SDL_SCANCODE_RIGHT, true);
    w.advance(false);
    CHECK(game.seq.scroll.pc && s.out.player_input_read);
    w.controls.key(SDL_SCANCODE_RIGHT, SDL_SCANCODE_RIGHT, false);
    menu_test::tap(w, w.system.control_bounds("fire"));

    unsigned waits = 0;
    do {
        CHECK(w.touch.held(client::TouchControls::fire));
        w.advance(false);
        ++waits;
    } while (!s.out.player_input_read && waits < 20);
    CHECK(waits > 10 && s.out.player_input_read);
    CHECK(!w.touch.held(client::TouchControls::fire) && game.buttons.fire_repeat == 29);
    w.advance(false);
    CHECK(s.out.player_input_read && s.out.spawned_shots);
}

int main(int argc, char** argv) {
    if (argc != 2)
        return 2;
    def::sdl::Runtime runtime{SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD};
    Options opt;
    opt.data = argv[1];
    opt.frames = 300;
    demo_input_cuts(opt);
    edited_touch(opt);
    touch_during_scroll(opt);
    const fs::path directory = "test-hd-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    CHECK(fs::create_directory(directory));
    struct Fixture {
        fs::path directory;
        ~Fixture() {
            std::error_code ec;
            fs::remove_all(directory, ec);
        }
    } fixture{directory};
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
        menu_test::key(keyboard, SDL_SCANCODE_SPACE);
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
    CHECK(w.configuration.bindings().bind(BIND_FIRE, 1, def::sdl::left_trigger_button));
    SDL_Event trigger{};
    trigger.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
    trigger.gaxis.which = virtual_id;
    trigger.gaxis.axis = SDL_GAMEPAD_AXIS_LEFT_TRIGGER;
    trigger.gaxis.value = 23000;
    w.event(trigger);
    CHECK(w.controls.sample(w.session->config).fire);
    menu_test::key(w, SDL_SCANCODE_F10);
    menu_test::key(w, SDL_SCANCODE_F10);
    w.event(trigger);
    CHECK(!w.controls.sample(w.session->config).fire);
    trigger.gaxis.value = 0;
    w.event(trigger);
    trigger.gaxis.value = 23000;
    w.event(trigger);
    CHECK(w.controls.sample(w.session->config).fire);
    trigger.gaxis.value = 0;
    w.event(trigger);
    CHECK(!w.controls.sample(w.session->config).fire);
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
    CHECK(w.system.paused() && w.session->steps == pad_menu_step);
    CHECK(SDL_SetJoystickVirtualButton(joystick, 1, false));
    pump_device_events();
    CHECK(SDL_SetJoystickVirtualButton(joystick, 2, true));
    pump_device_events();
    CHECK(!w.system.paused());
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
    CHECK(w.values.frame_scale == def::FrameScale::fit);
    CHECK(w.values.hd);
    SDL_Event finger{};
    finger.type = SDL_EVENT_FINGER_DOWN;
    finger.tfinger.windowID = SDL_GetWindowID(w.display.window());
    finger.tfinger.touchID = 1;
    finger.tfinger.fingerID = 123;
    const auto area = w.ui.output();
    w.update_layout();
    const auto center = [&](std::size_t control) {
        const auto box = w.system.control_bounds(control == 4 ? def::sdl::menu_control : client::touch_controls[control].id);
        return std::pair{(box.x + box.w * .5f) / area.w, (box.y + box.h * .5f) / area.h};
    };
    const auto [menu_x, menu_y] = center(4);
    finger.tfinger.x = menu_x;
    finger.tfinger.y = menu_y;
    w.event(finger);
    CHECK(w.system.paused());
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
    CHECK(!w.system.paused());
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
        w.touch.sample(input);
        w.touch.consume();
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
    contact(SDL_EVENT_FINGER_DOWN, 41, .15f, .65f);
    contact(SDL_EVENT_FINGER_MOTION, 41, .28f, .65f);
    contact(SDL_EVENT_FINGER_DOWN, 42, fire_x, fire_y);
    CHECK(touch_sample().fire);
    contact(SDL_EVENT_FINGER_UP, 41, .28f, .65f);
    moving = touch_sample();
    CHECK(moving.dir == DIR_NONE && moving.fire);
    contact(SDL_EVENT_FINGER_UP, 42, fire_x, fire_y);
    CHECK(!touch_sample().fire);
    contact(SDL_EVENT_FINGER_DOWN, 41, fire_x, fire_y);
    contact(SDL_EVENT_FINGER_DOWN, 42, fire_x, fire_y);
    contact(SDL_EVENT_FINGER_MOTION, 41, .15f, .65f);
    contact(SDL_EVENT_FINGER_UP, 42, fire_x, fire_y);
    moving = touch_sample();
    CHECK(moving.dir == DIR_NONE && moving.fire);
    contact(SDL_EVENT_FINGER_UP, 41, .15f, .65f);
    CHECK(!touch_sample().fire);
    // Select the player's frame before the first scene draw caches its art.
    w.values.hd = false;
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
    const auto fire = w.system.control_bounds("fire");
    w.touch.pointer({def::sdl::Phase::down, 40, fire.x + fire.w / 2, fire.y + fire.h / 2, true});
    w.frame(150000000);
    w.touch.pointer({def::sdl::Phase::up, 40, fire.x + fire.w / 2, fire.y + fire.h / 2, true});
    CHECK(w.session->state.mode == MODE_PLAY);
    auto initial = w.session->state.dave.x;
    press(SDL_SCANCODE_RIGHT, true);
    for (int i = 0; i < 4; ++i)
        w.frame(150000000);
    CHECK(w.session->state.dave.x > initial);
    CHECK(w.audio.stats().pushed_frames > 0);
    CHECK(w.scene.ready() && !w.values.hd && !w.values.interpolate);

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
    w.values.hd = true;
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
    w.values.hd = false;
    w.render_level({0, 0, 320, 200});
    CHECK(pixel(80 + int(explosion_size.width / 2), 80 + int(explosion_size.height / 2)) !=
          (def::Color{20, 220, 60, 255}));
    w.values.hd = true;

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
        w.sprites.draw(without_player, {0, 0, 320, 200}, {320, 200}, w.active_filter(), w.values.hd,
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
    tap(SDL_SCANCODE_F12);
    CHECK(w.system.sheet() == client::Window::SystemMenu::Sheet::settings);
    menu_test::activate(w, "pack_filter");
    CHECK(w.active_filter() == def::Filter::Nearest);
    menu_test::activate(w, "pack_filter");
    CHECK(w.active_filter() == def::Filter::Linear);
    menu_test::activate(w, "pack_artwork");
    CHECK(!w.values.hd && !marker_visible());
    tap(SDL_SCANCODE_F12);
    const auto now = w.session->steps;
    press(SDL_SCANCODE_RIGHT, true);
    tap(SDL_SCANCODE_F10);
    w.frame(200000000);
    CHECK(w.system.paused() && w.session->steps == now && w.controls.sample(w.session->config).dir == DIR_NONE);
    menu_test::activate(w, "settings");
    menu_test::activate(w, "filter");
    CHECK(w.values.filter == def::Filter::Linear);
    menu_test::activate(w, "interpolation");
    CHECK(w.values.interpolate);
    menu_test::activate(w, "pack_artwork");
    CHECK(w.values.hd && marker_visible());
    menu_test::activate(w, "scale");
    CHECK(w.values.frame_scale == def::FrameScale::integer);
    menu_test::activate(w, "scale");
    CHECK(w.values.frame_scale == def::FrameScale::stretch);
    menu_test::page(w, "sound");
    menu_test::activate(w, "mute");
    CHECK(w.values.muted);
    CHECK(!w.values.spatial);
    menu_test::activate(w, "directional_sound");
    CHECK(w.values.spatial && w.audio.channels() == 2);
    menu_test::activate(w, "mute");
    CHECK(!w.values.muted);
    w.frame(50000000);
    tap(SDL_SCANCODE_ESCAPE);
    tap(SDL_SCANCODE_ESCAPE);
    w.frame(1000000000);
    CHECK(!w.system.paused() && w.session->steps == now && w.controls.sample(w.session->config).key == 0);
    w.frame(100000000);
    CHECK(w.session->steps > now);
    press(SDL_SCANCODE_LEFT, true);
    SDL_KeyboardEvent e{};
    e.down = true;
    e.scancode = SDL_SCANCODE_LEFT;
    w.controls.event(e, SDL_SCANCODE_COUNT);
    w.controls.disconnect(0);
    CHECK(w.controls.sample(w.session->config).dir == DIR_W);
    frame_input touched{};
    w.touch.pointer({def::sdl::Phase::down, 43, 263, 178, false});
    touched.dir = DIR_NONE;
    w.touch.sample(touched);
    w.touch.consume();
    CHECK(!touched.jump);
    w.touch.pointer({def::sdl::Phase::up, 43, 263, 178, false});
    w.touch.pointer({def::sdl::Phase::down, 44, 44, 180, true});
    w.touch.pointer({def::sdl::Phase::move, 44, 92, 180, true});
    touched = {};
    touched.dir = DIR_NONE;
    w.touch.sample(touched);
    w.touch.consume();
    CHECK(touched.dir == DIR_E);
    w.touch.pointer({def::sdl::Phase::up, 44, 92, 180, true});
    touched = {};
    touched.dir = DIR_NONE;
    w.touch.sample(touched);
    w.touch.consume();
    CHECK(touched.dir == DIR_NONE);
    const auto jetpack = w.system.control_bounds("jetpack");
    w.touch.pointer({def::sdl::Phase::down, 45, jetpack.x + jetpack.w / 2, jetpack.y + jetpack.h / 2, true});
    touched = {};
    touched.dir = DIR_NONE;
    w.touch.sample(touched);
    w.touch.consume();
    CHECK(touched.jump);
    w.touch.pointer({def::sdl::Phase::up, 45, jetpack.x + jetpack.w / 2, jetpack.y + jetpack.h / 2, true});
    {
        // One tap beside the buttons starts a game from the title, like any key. A tap on Menu does not.
        Options title = opt;
        title.frames = 100000;
        client::Window tablet(title);
        tablet.update_layout();
        for (int i = 0; i < 2000 && tablet.session->state.mode != MODE_TITLE; ++i) tablet.advance();
        CHECK(tablet.session->state.mode == MODE_TITLE);
        const auto corner = tablet.system.control_bounds(def::sdl::menu_control);
        tablet.values.touch = def::sdl::TouchControls::off;
        menu_test::tap(tablet, corner);
        CHECK(tablet.system.paused());
        menu_test::key(tablet, SDL_SCANCODE_ESCAPE);
        CHECK(!tablet.touch.tapped());
        CHECK(!tablet.system.controls_shown());
        menu_test::tap(tablet, {480, 200, 1, 1});
        for (int i = 0; i < 400 && tablet.session->state.mode != MODE_PLAY; ++i) tablet.advance();
        CHECK(tablet.session->state.mode == MODE_PLAY);
        CHECK(!tablet.touch.tapped());
        menu_test::tap(tablet, {480, 200, 1, 1});
        for (int i = 0; i < 50 && tablet.session->state.seq.wait_input.pc; ++i) tablet.advance();
        CHECK(!tablet.session->state.seq.wait_input.pc);
        menu_test::key(tablet, SDL_SCANCODE_F1);
        for (int i = 0; i < 40 && !tablet.session->state.seq.menu.pc; ++i) tablet.advance();
        CHECK(tablet.session->state.seq.menu.pc == 1 && tablet.session->state.seq.menu.i == 1);
        menu_test::tap(tablet, {480, 200, 1, 1});
        tablet.advance();
        CHECK(tablet.session->state.seq.menu.pc == 1 && tablet.session->state.seq.menu.i == 2);
        menu_test::key(tablet, SDL_SCANCODE_ESCAPE);
        for (int i = 0; i < 50 && tablet.session->state.seq.menu.pc; ++i) tablet.advance();
        CHECK(!tablet.session->state.seq.menu.pc);
        for (auto dialog : {SDL_SCANCODE_F9, SDL_SCANCODE_F3}) {
            menu_test::key(tablet, dialog);
            for (int i = 0; i < 50 && tablet.session->state.seq.menu.pc != 3; ++i) tablet.advance();
            CHECK(tablet.session->state.seq.menu.pc == 3);
            menu_test::tap(tablet, {480, 200, 1, 1});
            for (int i = 0; i < 100 && tablet.session->state.seq.menu.pc; ++i) tablet.advance();
            CHECK(!tablet.session->state.seq.menu.pc && tablet.session->state.mode == MODE_PLAY);
        }
    }
    tap(SDL_SCANCODE_F10);
    tap(SDL_SCANCODE_F2);
    using Sheet = client::Window::SystemMenu::Sheet;
    CHECK(w.system.sheet() == Sheet::touch);
    w.touch.clear();
    CHECK(w.system.sheet() == Sheet::touch);
    menu_test::tap(w, w.system.tool_bounds(client::Window::SystemMenu::Tool::cancel));
    CHECK(w.system.sheet() == Sheet::pause);
    tap(SDL_SCANCODE_ESCAPE);

    SDL_Event lost{};
    lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    w.event(lost);
    CHECK(w.controls.sample(w.session->config).dir == DIR_NONE);
    lost.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    w.event(lost);
    w.values.touch = def::sdl::TouchControls::off;

    // Drive the real score cursor through game_program_tick after a seeded loss.
    auto& game = w.session->state;
    game.seq = {};
    game.seq.program.pc = 2;
    game.score = 98765;
    for (int i = 0; i < 1200 && !w.entering_initials(); ++i) w.advance();
    CHECK(w.entering_initials() && !w.initials.visible());
    menu_test::tap(w, {w.ui.output().w / 2, w.ui.output().h / 3, 1, 1});
    CHECK(w.initials.visible());
    SDL_Event abandoned{};
    abandoned.type = SDL_EVENT_TEXT_INPUT;
    abandoned.text.text = "Q";
    w.event(abandoned);
    CHECK(w.initials.next());
    const auto initials_step = w.session->steps;
    menu_test::tap(w, w.system.control_bounds(def::sdl::menu_control));
    CHECK(w.system.paused());
    w.frame(200000000);
    tap(SDL_SCANCODE_F10);
    w.frame(200000000);
    CHECK(!w.system.paused() && w.session->steps == initials_step &&
          w.entering_initials() && w.initials.visible() && !w.initials.next());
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
    pad(SDL_GAMEPAD_BUTTON_NORTH);
    for (int i = 0; i < 80 && w.entering_initials(); ++i) w.advance();
    CHECK(!w.entering_initials() && !w.initials.visible() && w.session->out.scores_dirty);
    CHECK(std::string_view(game.score_file[0].initials, 3) == "ACD");
}
