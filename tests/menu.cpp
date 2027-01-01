#include "system_menu.hpp"
#include <chrono>
#include <iostream>

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while (false)

namespace {
using client::Window;
using namespace menu_test;
using Tool = Window::SystemMenu::Tool;
using Sheet = Window::SystemMenu::Sheet;
using TouchMode = def::sdl::TouchControls;

void pad(Window& w, SDL_GamepadButton button) {
    SDL_Event e{};
    e.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    e.gbutton.button = button;
    e.gbutton.which = 1;
    e.gbutton.down = true;
    w.event(e);
    e.type = SDL_EVENT_GAMEPAD_BUTTON_UP;
    e.gbutton.down = false;
    w.event(e);
}

void swap_arrows(const Window& w) {
    CHECK(w.session->config.keys[BIND_E] == keyboard_scan(SDL_SCANCODE_LEFT));
    CHECK(w.session->config.keys[BIND_W] == keyboard_scan(SDL_SCANCODE_RIGHT));
}

void change(Window& w, std::string_view id) {
    const auto* field = client::Configuration::item(client::fields, id);
    CHECK(field);
    const auto before = field->get(w.values);
    const auto offer = w.available(id);
    CHECK(offer);
    activate(w, id);
    if (!offer->empty()) {
        CHECK(field->get(w.values) == before);
        CHECK(std::ranges::any_of(w.system.draw(), [&](const auto& draw) { return draw.label == *offer; }));
    } else if (field->get(w.values) == before)
        throw std::runtime_error("Setting did not change: " + std::string(id));
}

void captures(Window& w, const fs::path& output) {
    struct Size { int w, h, notch; double density; };
    for (const auto [width, height, notch, density] :
         {Size{2400,1080,110,16}, Size{1920,1200,0,8.8}, Size{1280,720,0,0}, Size{1080,2400,0,8.8}}) {
        CHECK(SDL_SetWindowSize(w.display.window(), width, height));
        const def::Box safe{notch, 0, width - notch * 2, height};
        const auto capture = [&](std::string_view name) {
            w.update_layout(safe, density);
            w.render();
            const auto frame = def::sdl::read_pixels(w.display.renderer());
            CHECK(frame && frame->w == width && frame->h == height);
            const auto file = output / (std::to_string(width) + "x" + std::to_string(height) + "-" +
                                         std::string(name) + ".png");
            CHECK(SDL_SavePNG(frame.get(), reinterpret_cast<const char*>(file.u8string().c_str())));
        };
        key(w, SDL_SCANCODE_F10);
        capture("pause");
        activate(w, "settings");
        for (auto id : {"picture", "sound", "keys", "gamepad", "touch"}) {
            page(w, id);
            capture(id);
        }
        activate(w, "touch_layout");
        capture("editor");
        key(w, SDL_SCANCODE_ESCAPE);
        key(w, SDL_SCANCODE_ESCAPE);
        key(w, SDL_SCANCODE_ESCAPE);
    }
}

void classic_panel(Window& w, const fs::path& file) {
    SDL_Event move{};
    move.type = SDL_EVENT_KEY_DOWN;
    move.key.scancode = SDL_SCANCODE_RIGHT;
    move.key.down = true;
    w.event(move);
    for (int i = 0; i < 40; ++i) w.advance();
    move.type = SDL_EVENT_KEY_UP;
    move.key.down = false;
    w.event(move);
    key(w, SDL_SCANCODE_F2);
    for (int i = 0; i < 40 && !w.session->state.seq.panel.pc; ++i) w.advance();
    CHECK(w.session->state.seq.panel.pc);
    const auto step = w.session->steps;
    const auto time = w.presentation_seconds;
    const auto elapsed = w.elapsed;
    key(w, SDL_SCANCODE_F12);
    CHECK(w.system.sheet() == Sheet::settings && w.system.page() == "picture");
    page(w, "sound");
    CHECK(w.available("speaker") == "Finish Dave's F2 panel first");
    change(w, "speaker");
    w.frame(200000000);
    key(w, SDL_SCANCODE_ESCAPE);
    w.frame(200000000);
    CHECK(!w.system.paused() && w.session->steps == step && w.presentation_seconds == time && w.elapsed == elapsed);
    key(w, SDL_SCANCODE_LEFT);
    for (int i = 0; i < 30; ++i) w.advance();
    key(w, SDL_SCANCODE_RETURN);
    for (int i = 0; i < 30; ++i) w.advance();
    CHECK(w.session->config.video_mode == 2 && w.session->screen.mode == DATA_MODE_EGA);
    key(w, SDL_SCANCODE_UP);
    for (int i = 0; i < 30; ++i) w.advance();
    key(w, SDL_SCANCODE_RETURN);
    for (int i = 0; i < 30; ++i) w.advance();
    CHECK(w.session->state.seq.config.pc == 1);
    key(w, SDL_SCANCODE_2);
    for (int i = 0; i < 30; ++i) w.advance();
    CHECK(w.session->state.seq.config.pc == 2);
    move.type = SDL_EVENT_KEY_DOWN;
    move.key.scancode = SDL_SCANCODE_KP_6;
    move.key.down = true;
    w.event(move);
    w.advance();
    move.type = SDL_EVENT_KEY_UP;
    move.key.down = false;
    w.event(move);
    CHECK(w.session->config.keys[BIND_E] == keyboard_scan(SDL_SCANCODE_RIGHT));
    CHECK(w.session->config.keys[BIND_W] == keyboard_scan(SDL_SCANCODE_RIGHT));
    const auto& out = w.session->out;
    CHECK(out.settings_changed);
    CHECK(std::ranges::count(std::span(out.draws, out.n_draws), DRAW_KEY_NAME, &draw_cmd::op) == 1);
    key(w, SDL_SCANCODE_ESCAPE);
    for (int i = 0; i < 30; ++i) w.advance();
    key(w, SDL_SCANCODE_AC_BACK);
    CHECK(!w.system.paused());
    for (int i = 0; i < 60 && w.session->state.seq.panel.pc; ++i) w.advance();
    CHECK(!w.session->state.seq.panel.pc);
    Window after(w.opt, std::nullopt, file);
    CHECK(after.session->config.video_mode == 2 && after.session->screen.mode == DATA_MODE_EGA);
    CHECK(std::ranges::equal(after.session->config.keys, w.session->config.keys));
}
} // namespace

int main(int argc, char** argv) try {
    CHECK(argc == 3);
    def::sdl::Runtime runtime{SDL_INIT_VIDEO | SDL_INIT_AUDIO};
    const fs::path output = argv[2];
    fs::create_directories(output);
    const auto work = output / ("test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    CHECK(fs::create_directory(work));
    struct Scratch {
        fs::path path;
        ~Scratch() { std::error_code error; fs::remove_all(path, error); }
    } scratch{work};
    Options opt;
    opt.data = argv[1];
    opt.frames = 10000;
    {
        Window bare(opt, std::nullopt);
        CHECK(bare.values.touch == TouchMode::automatic && !bare.system.controls_shown());
        const auto fire = bare.system.control_bounds("fire");
        tap(bare, fire);
        CHECK(bare.system.controls_shown() && bare.system.menu_control_visible() &&
              bare.touch.held(client::TouchControls::fire));
        key(bare, SDL_SCANCODE_LSHIFT);
        CHECK(!bare.system.controls_shown() && !bare.touch.held(client::TouchControls::fire));
        tap(bare, fire);
        key(bare, SDL_SCANCODE_AC_BACK);
        CHECK(bare.system.paused() && bare.session->steps == 0);
        activate(bare, "settings");
        CHECK(bare.available("pack_artwork") == "No artwork pack for this adapter");
        change(bare, "pack_artwork");
        page(bare, "sound");
        CHECK(bare.available("pack_sounds") == "No replacement sounds installed");
        change(bare, "pack_sounds");
        const auto catalog = dave_pack(*bare.session, true);
        def::PackCatalog pack("dave");
        auto tile = *catalog.find("vga/tile/empty");
        tile.frames = {std::make_shared<def::Image>(16, 16, std::vector<def::Color>(256, {30, 43, 82}))};
        pack.add(std::move(tile));
        auto cue = *catalog.find("sound/jump");
        cue.sound.pcm.assign(Session::rate / 10, 1234);
        pack.add(std::move(cue));
        opt.pack_dirs = {work / "pack"};
        def::export_pack(pack, opt.pack_dirs.front());
    }
    const auto file = work / "settings.json";
    {
        const auto reserved_file = work / "reserved.json";
        const auto json = R"({"bindings":{"up":{"key":)" + std::to_string(SDL_SCANCODE_F12) + "}}}";
        CHECK(def::write_text_file_atomic(reserved_file, json).status == def::TextWriteStatus::Written);
        Options bare = opt;
        bare.pack_dirs.clear();
        Window reserved(bare, std::nullopt, reserved_file);
        CHECK(reserved.session->config.keys[BIND_N] == keyboard_scan(SDL_SCANCODE_UP));
        CHECK(!reserved.configuration.warnings().empty());
        const auto collision_file = work / "duplicate.json";
        const auto duplicate = R"({"bindings":{"right":{"key":)" + std::to_string(SDL_SCANCODE_KP_4) + "}}}";
        CHECK(def::write_text_file_atomic(collision_file, duplicate).status == def::TextWriteStatus::Written);
        Window shared(bare, std::nullopt, collision_file);
        auto expected = client::defaults().native;
        expected.keys[BIND_E] = expected.keys[BIND_W];
        CHECK(std::ranges::equal(shared.session->config.keys, expected.keys));
    }
    Window w(opt, std::nullopt, file);
    w.display.set_vsync(false);
    w.frame(100000000);
    key(w, SDL_SCANCODE_SPACE);
    w.frame(200000000);
    CHECK(w.session->state.mode == MODE_PLAY);
    key(w, SDL_SCANCODE_F10);
    const auto steps = w.session->steps;
    w.frame(200000000);
    CHECK(w.session->steps == steps && &w.session->config == &w.values.native);
    activate(w, "settings");
    for (auto id : {"fullscreen", "pack_filter", "scale", "interpolation", "pack_artwork", "filter"}) change(w, id);
    page(w, "sound");
    for (auto id : {"volume", "mute", "directional_sound", "pack_sounds", "speaker"}) change(w, id);
    CHECK(w.values.volume != 100 && w.values.muted);
    const auto volume = w.values.volume;
    change(w, "mute");
    CHECK(w.values.volume == volume && !w.values.muted);
    change(w, "mute");
    const auto sheet = w.system.sheet();
    key(w, SDL_SCANCODE_RETURN, SDL_KMOD_LALT);
    CHECK(!w.values.fullscreen && w.system.sheet() == sheet && w.values.volume == volume);
    key(w, SDL_SCANCODE_F11);
    CHECK(w.values.fullscreen && w.system.sheet() == sheet);
    page(w, "keys");
    for (int i = 0; i < BIND_COUNT; ++i) {
        const auto id = client::actions[i].id;
        activate(w, id);
        CHECK(w.system.capturing());
        const auto scan = SDL_Scancode(SDL_SCANCODE_A + i);
        key(w, scan);
        CHECK(!w.system.capturing() && w.session->config.keys[i] == keyboard_scan(scan));
    }
    activate(w, "reset_keys");
    CHECK(std::ranges::equal(w.session->config.keys, client::defaults().native.keys));
    activate(w, "up");
    key(w, SDL_SCANCODE_W);
    CHECK(w.session->config.keys[BIND_N] == keyboard_scan(SDL_SCANCODE_W));
    activate(w, "up");
    key(w, SDL_SCANCODE_F12);
    CHECK(w.system.capturing() && w.session->config.keys[BIND_N] == keyboard_scan(SDL_SCANCODE_W));
    key(w, SDL_SCANCODE_ESCAPE);
    activate(w, "right");
    key(w, SDL_SCANCODE_KP_4);
    swap_arrows(w);
    page(w, "gamepad");
    for (std::size_t i = 0; i < client::actions.size(); ++i) {
        if (!client::actions[i].bind_pad) continue;
        activate(w, client::actions[i].id);
        CHECK(w.system.capturing());
        pad(w, SDL_GAMEPAD_BUTTON_LEFT_STICK);
        CHECK(!w.system.capturing() && w.configuration.bindings().binding(i).button == SDL_GAMEPAD_BUTTON_LEFT_STICK);
    }
    activate(w, "reset_gamepad");
    CHECK(w.configuration.bindings().binding(client::actions.size() - 1).button == SDL_GAMEPAD_BUTTON_START);
    activate(w, "fire");
    SDL_Event trigger{};
    trigger.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
    trigger.gaxis.which = 1;
    trigger.gaxis.axis = SDL_GAMEPAD_AXIS_LEFT_TRIGGER;
    trigger.gaxis.value = 23000;
    w.event(trigger);
    CHECK(!w.system.capturing() &&
          w.configuration.bindings().lookup(def::sdl::left_trigger_button) == BIND_FIRE);
    trigger.gaxis.value = 0;
    w.event(trigger);
    activate(w, "menu");
    pad(w, SDL_GAMEPAD_BUTTON_GUIDE);
    CHECK(w.configuration.bindings().binding(client::actions.size() - 1).button == SDL_GAMEPAD_BUTTON_GUIDE);
    key(w, SDL_SCANCODE_RIGHT);
    activate(w, "menu");
    pad(w, SDL_GAMEPAD_BUTTON_START);
    CHECK(w.configuration.bindings().binding(client::actions.size() - 1).alternate_button == SDL_GAMEPAD_BUTTON_START);
    page(w, "touch");
    change(w, "touch_controls");
    CHECK(w.values.touch == TouchMode::on);
    change(w, "touch_controls");
    activate(w, "touch_layout");
    const auto before = w.configuration.layout()->anchors()[0];
    const auto stick = w.system.control_bounds("move");
    menu_test::finger(w, SDL_EVENT_FINGER_DOWN, stick.x + stick.w * .5f, stick.y + stick.h * .5f);
    menu_test::finger(w, SDL_EVENT_FINGER_MOTION, stick.x + stick.w * .5f + 32, stick.y + stick.h * .5f - 22);
    menu_test::finger(w, SDL_EVENT_FINGER_UP, stick.x + stick.w * .5f + 32, stick.y + stick.h * .5f - 22);
    tap(w, w.system.tool_bounds(Tool::apply));
    CHECK(w.system.sheet() != Sheet::touch && w.configuration.layout()->anchors()[0] != before);
    activate(w, "touch_layout");
    tap(w, w.system.tool_bounds(Tool::opacity_down));
    tap(w, w.system.tool_bounds(Tool::apply));
    CHECK(w.configuration.layout()->opacity() < 70);
    Options restart = opt;
    restart.pack_dirs.clear();
    restart.touch = true;
    Window after(restart, std::nullopt, file);
    swap_arrows(after);
    SDL_Event arrow{};
    arrow.type = SDL_EVENT_KEY_DOWN;
    arrow.key.scancode = SDL_SCANCODE_LEFT;
    arrow.key.down = true;
    after.event(arrow);
    CHECK(after.controls.sample(after.session->config).dir == DIR_E);
    after.controls.clear();
    for (const auto& entry : client::fields)
        if (!entry.field.same(after.values, w.values)) throw std::runtime_error(entry.field.key);
    for (std::size_t i = 0; i < client::actions.size(); ++i) {
        const auto a = w.configuration.bindings().binding(i), b = after.configuration.bindings().binding(i);
        CHECK(a.key == b.key && a.alternate == b.alternate && a.button == b.button &&
              a.alternate_button == b.alternate_button);
    }
    CHECK(std::ranges::equal(w.configuration.layout()->anchors(), after.configuration.layout()->anchors()));
    CHECK(w.configuration.layout()->opacity() == after.configuration.layout()->opacity());
    CHECK(after.values.touch == TouchMode::off && !after.system.controls_shown());
    tap(after, after.system.control_bounds(def::sdl::menu_control));
    CHECK(after.system.paused() && after.session->steps == 0 && !after.system.controls_shown());
    key(w, SDL_SCANCODE_ESCAPE);
    activate(w, "resume");
    CHECK(!w.system.paused());
    key(w, SDL_SCANCODE_F11);
    CHECK(!w.values.fullscreen);
    classic_panel(w, file);
    Options visual = opt;
    visual.pack_dirs.clear();
    visual.touch = true;
    Window screen(visual, std::nullopt);
    screen.frame(100000000);
    key(screen, SDL_SCANCODE_SPACE);
    screen.frame(200000000);
    CHECK(screen.session->state.mode == MODE_PLAY);
    captures(screen, output);
    key(w, SDL_SCANCODE_F10);
    activate(w, "quit");
    CHECK(w.done());
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
