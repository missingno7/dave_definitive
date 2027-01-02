#include "window.hpp"
#include <chrono>
#include <iostream>
#include <thread>

namespace {
void require(bool condition, std::string_view message) {
    if (!condition)
        throw std::runtime_error(std::string(message));
}

template<class T>
auto bytes(const T& value) {
    return std::as_bytes(std::span(&value, 1));
}

struct Step {
    std::array<std::byte, sizeof(game)> state;
    std::array<std::byte, sizeof(settings)> config;
    std::uint64_t clock;
    std::array<unsigned, 9> signals;
    std::vector<std::int16_t> sounds;
    std::vector<DefSoundOrigin> origins;

    explicit Step(const Session& s)
        : clock(s.steps),
          signals{s.out.retraces, s.out.idle_retraces, s.out.key_taken, s.out.keyboard_flush, s.out.player_input_read,
                  s.out.quit_requested, s.out.scores_dirty, s.out.settings_changed},
          sounds(s.out.sounds, s.out.sounds + s.out.n_sounds),
          origins(s.out.sources, s.out.sources + s.out.n_sounds) {
        std::ranges::copy(bytes(s.state), state.begin());
        std::ranges::copy(bytes(s.config), config.begin());
    }

    bool operator==(const Step& other) const {
        return state == other.state && config == other.config && clock == other.clock &&
            signals == other.signals && sounds == other.sounds &&
            std::ranges::equal(origins, other.origins, [](const auto& a, const auto& b) {
                return std::ranges::equal(bytes(a), bytes(b));
            });
    }

    std::uint64_t digest() const {
        std::uint64_t hash = 14695981039346656037ull;
        for (auto byte : state)
            hash = (hash ^ std::to_integer<unsigned>(byte)) * 1099511628211ull;
        return hash;
    }
};

struct Variant {
    std::string_view name;
    unsigned pictures;
    bool irregular{}, smooth{}, muted{}, stall{}, hud = true, packed{}, framed{}, slow_picture{}, lit{};
};

void post(SDL_Event e) {
    require(SDL_PushEvent(&e), SDL_GetError());
}

void key(SDL_WindowID window, SDL_Scancode code, bool down) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.windowID = window;
    e.key.scancode = code;
    e.key.down = down;
    post(e);
}

void finger(SDL_WindowID window, Uint32 type, SDL_FingerID contact, float x, float y) {
    SDL_Event e{};
    e.type = type;
    e.tfinger.windowID = window;
    e.tfinger.touchID = 1;
    e.tfinger.fingerID = contact;
    e.tfinger.x = x;
    e.tfinger.y = y;
    post(e);
}

struct Pad {
    SDL_JoystickID id{};

    Pad() {
        SDL_VirtualJoystickDesc desc{};
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.nbuttons = 4;
        desc.button_mask = (1u << SDL_GAMEPAD_BUTTON_DPAD_RIGHT) | (1u << SDL_GAMEPAD_BUTTON_WEST) |
                           (1u << SDL_GAMEPAD_BUTTON_SOUTH) | (1u << SDL_GAMEPAD_BUTTON_NORTH);
        desc.name = "Dave replay pad";
        id = SDL_AttachVirtualJoystick(&desc);
        require(id != 0, SDL_GetError());
    }

    ~Pad() { SDL_DetachVirtualJoystick(id); }

    void button(SDL_GamepadButton button, bool down) const {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_GAMEPAD_BUTTON_DOWN : SDL_EVENT_GAMEPAD_BUTTON_UP;
        e.gbutton.which = id;
        e.gbutton.button = button;
        e.gbutton.down = down;
        post(e);
    }
};

void make_pack(const Session& session, const fs::path& directory) {
    auto originals = dave_pack(session, true);
    def::PackCatalog pack("dave");
    auto tile = *originals.find("vga/tile/empty");
    tile.frames.clear();
    for (auto color : {def::Color{40, 60, 80}, def::Color{80, 60, 40}})
        tile.frames.push_back(std::make_shared<def::Image>(tile.width, tile.height,
            std::vector<def::Color>(tile.width * tile.height, color)));
    tile.period_ms = 250;
    pack.add(std::move(tile));
    auto cue = *originals.find("sound/jump");
    cue.sound.pcm.assign(Session::rate / 10, 1234);
    pack.add(std::move(cue));
    def::export_pack(pack, directory);
}

void play(const fs::path& data, const fs::path& pack, const std::vector<unsigned>& samples,
          Variant variant, std::vector<Step>& expected) {
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, variant.stall ? "32768" : "512");
    def::sdl::Runtime runtime{SDL_INIT_VIDEO | SDL_INIT_AUDIO};
    def::sdl::init_gamepads();
    const Pad pad;
    Options opt;
    opt.data = data;
    opt.frames = UINT32_MAX;
    opt.touch = true;
    opt.interpolate = variant.smooth;
    if (variant.packed)
        opt.pack_dirs.push_back(pack);
    client::Window w(opt);
    require(w.audio.available(), "SDL dummy audio unavailable");
    if (variant.packed)
        require(w.has_pack_art() && w.session->has_pack_audio(), "Generated pack replacements missing");
    w.values.muted = variant.muted;
    require(!variant.lit || def::pack_room_light(w.pack_layers, layer_binding(DATA_MODE_VGA, 0)), "The light layer is not beside the test");
    w.values.lighting = variant.lit;
    w.display.set_vsync(false);
    w.display.set_window_size(320, 240);
    const auto window = SDL_GetWindowID(w.display.window());
    const auto poll = [&] { def::sdl::poll(w.stats, [&](const SDL_Event& e) { w.event(e); }); };
    poll();
    require(w.pads.slot(pad.id) >= 0, "Virtual gamepad did not connect");

    auto& s = *w.session;
    const bool record = expected.empty();
    std::size_t tick = 0, pictures = 0, sounds = 0, idle = 0;
    unsigned drawn = 0;
    const auto picture = [&](double phase) {
        if (variant.slow_picture && drawn == 0 && tick % 256 == 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        w.elapsed = s.period() * phase;
        if (variant.hud) {
            w.render();
        } else {
            w.render_level({0, 0, 320, 200}, nullptr, false);
            require(w.display.present(), SDL_GetError());
        }
        ++pictures;
        ++drawn;
    };
    const auto count = [&]() -> unsigned {
        constexpr unsigned irregular[] = {7, 0, 2, 0, 3, 1, 0, 5};
        return variant.irregular ? irregular[tick % std::size(irregular)] : variant.pictures;
    };
    const auto before_events = [&] {
        drawn = 0;
        for (; drawn < count() / 2;)
            picture(.15 * (drawn + 1));
    };
    const auto advance = [&] {
        poll();
        if (variant.framed) {
            const auto before = s.steps;
            w.frame(std::uint64_t(s.period() * 1.0e9) + 1);
            require(s.steps == before + 1, "The delta loop did not advance one retrace");
            ++pictures;
        } else {
            for (; drawn < count();)
                picture(.5 + .06 * drawn);
            w.elapsed = 0;
            w.advance(variant.pictures > 0 || variant.irregular);
        }
        const Step actual(s);
        if (record) {
            expected.push_back(actual);
        } else {
            require(tick < expected.size(), "Replay length increased");
            if (actual != expected[tick]) {
                std::cerr << variant.name << " step " << tick + 1 << ", game state digests "
                          << std::hex << expected[tick].digest() << " and " << actual.digest() << std::dec << '\n';
                throw std::runtime_error("State or ordered sound requests changed");
            }
        }
        ++tick;
        sounds += s.out.n_sounds;
        idle += s.out.idle_retraces;
    };

    constexpr SDL_Scancode keys[]{SDL_SCANCODE_SPACE, SDL_SCANCODE_RIGHT, SDL_SCANCODE_PAGEUP,
        SDL_SCANCODE_LEFT, SDL_SCANCODE_UP, SDL_SCANCODE_LALT, SDL_SCANCODE_LCTRL,
        SDL_SCANCODE_DOWN, SDL_SCANCODE_HOME, SDL_SCANCODE_END, SDL_SCANCODE_RETURN};
    unsigned previous = 0;
    for (const unsigned sample : samples) {
        before_events();
        for (unsigned i = 0; i < std::size(keys); ++i)
            if ((previous ^ sample) & (1u << i))
                key(window, keys[i], sample & (1u << i));
        previous = sample & 0xffff;
        for (unsigned i = 0; i < std::size(keys); ++i)
            if (sample & (1u << (16 + i))) {
                key(window, keys[i], true);
                key(window, keys[i], false);
            }
        advance();
        for (int wait = 0; !s.out.retraces && wait < 600; ++wait) {
            before_events();
            advance();
        }
        require(s.out.retraces == 1, "Recording stopped advancing");
    }
    require(s.state.level.index == 1 && s.state.score == 3200, "Level 1 recording did not finish");
    for (unsigned i = 0; i < std::size(keys); ++i)
        if (previous & (1u << i))
            key(window, keys[i], false);
    poll();

    // Send the first initials tap before the prompt is painted.
    s.state.seq = {};
    s.state.seq.program.pc = 2;
    s.state.score = 98765;
    bool entered = false, saved = false;
    for (int i = 0; i < 360; ++i) {
        if (w.entering_initials() && !entered) {
            finger(window, SDL_EVENT_FINGER_DOWN, 41, .05f, .36f);
            finger(window, SDL_EVENT_FINGER_UP, 41, .05f, .36f);
            pad.button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, true);
            pad.button(SDL_GAMEPAD_BUTTON_SOUTH, true);
            pad.button(SDL_GAMEPAD_BUTTON_NORTH, true);
            entered = true;
        }
        before_events();
        advance();
        saved |= s.out.scores_dirty;
    }
    require(entered && saved && std::string_view(s.state.score_file[0].initials, 2) == "AB",
            "Raw touch and pad events did not enter AB");
    require(tick == expected.size() && sounds > 183 && idle > 5, "Replay missed sound requests or waits");
    if (variant.stall)
        require(w.audio.stats().clears > 0 && w.audio.stats().pushes > 0, "Dummy device did not back up");
    if (record)
        make_pack(s, pack);
    std::cout << variant.name << ": " << tick << " steps, " << pictures << " pictures, "
              << sounds << " sound requests, " << idle << " idle retraces\n";
}

void check_sdl_loop(const fs::path& data, std::span<const unsigned> samples, std::span<const Step> expected) {
    const auto prefix = samples.first(32);
    require(std::ranges::all_of(prefix, [](unsigned sample) { return sample == 0; }),
            "Expected an idle recording prefix");
    def::sdl::Runtime runtime{SDL_INIT_VIDEO | SDL_INIT_AUDIO};
    Options opt;
    opt.data = data;
    opt.frames = prefix.size();
    opt.touch = true;
    client::Window w(opt);
    w.display.set_vsync(false);
    w.display.set_window_size(320, 240);
    const Step initial(*w.session);
    std::uint64_t previous = 0;
    unsigned redraws = 0;
    w.run([&] {
        const auto step = w.session->steps;
        require(step <= prefix.size(), "SDL loop advanced beyond the prefix");
        require(Step(*w.session) == (step ? expected[step - 1] : initial),
                "State or ordered sound requests changed in the SDL wrapper");
        redraws += step == previous;
        previous = step;
    });
    require(previous == prefix.size() && redraws, "SDL loop missed steps or redraws");
    std::cout << "SDL wrapper: " << previous << " steps, " << redraws << " redraws between steps\n";
}
} // namespace

int main(int argc, char** argv) try {
    require(argc == 3, "Expected game data and generated pack directory");
    const auto start = std::chrono::steady_clock::now();
    std::vector<unsigned> samples;
    for (unsigned sample; std::cin >> sample;)
        samples.push_back(sample);
    require(samples.size() >= 32, "Missing recording");
    std::vector<Step> expected;
    expected.reserve(samples.size() + 600);
    play(argv[1], argv[2], samples, Variant{"three pictures", 3}, expected);
    check_sdl_loop(argv[1], samples, expected);
    for (const auto variant : {
        Variant{.name = "no picture, muted", .pictures = 0, .muted = true},
        Variant{.name = "one picture through the delta loop", .pictures = 1, .framed = true},
        Variant{"seven pictures", 7},
        Variant{.name = "slow picture", .pictures = 1, .slow_picture = true},
        Variant{.name = "irregular", .pictures = 0, .irregular = true},
        Variant{.name = "fractional", .pictures = 3, .smooth = true},
        Variant{.name = "stalled audio", .pictures = 1, .stall = true},
        Variant{.name = "HUD omitted", .pictures = 1, .hud = false},
        Variant{.name = "generated pack", .pictures = 3, .smooth = true, .packed = true},
        Variant{.name = "lit", .pictures = 1, .smooth = true, .lit = true}
    }) play(argv[1], argv[2], samples, variant, expected);
    std::cout << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count()
              << " seconds\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
