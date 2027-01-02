#pragma once
#include "adapter_art.hpp"
#include "input.hpp"
#include "scene.hpp"
#include "xor_art.hpp"
#include "backdrops.hpp"
#include "dotted_light.hpp"
#include "touch.hpp"
#include <definitive/sdl_name_input.hpp>
#include "config.hpp"
#include "pack.hpp"
#include <ctime>
#include <definitive/sdl_audio_output.hpp>
#include <definitive/sdl_bitmap.hpp>
#include <definitive/sdl_gamepads.hpp>
#include <definitive/sdl_host.hpp>
#include <definitive/sdl_light.hpp>
#include <definitive/sdl_overlay.hpp>
#include <definitive/sdl_paths.hpp>
#include <definitive/sdl_pack.hpp>
#include <definitive/sdl_pointer.hpp>
#include <definitive/sdl_scene.hpp>
#include <definitive/sdl_scene_pack.hpp>
#include <definitive/settings_file.hpp>
#include <definitive/sdl_system_menu.hpp>

namespace client {
inline uint32_t demo_clock_seconds() {
    const auto now = std::time(nullptr);
    return now == std::time_t(-1) ? 0u : uint32_t(now);
}
struct Window {
    static constexpr std::uint64_t nothing = UINT64_MAX;
    const Options& opt;
    const bool persist;
    fs::path prefs;
    Configuration configuration;
    Values& values = configuration.active();
    using SystemMenu = def::sdl::SystemMenu<Window, Values, Bindings>;
    SystemMenu system{*this, configuration};
    def::sdl::Display display{"Dave Definitive  |  F10 Menu", 960, 720, 320, 240, true};
    def::sdl::SoundOutput audio{{{Session::rate, 2, true, 500}, 1440, 800}};
    def::sdl::Lifecycle life{audio};
    def::sdl::Overlay ui{display.renderer()};
    def::sdl::Picture picture{display.renderer()};
    def::sdl::Gamepads<> pads;
    def::Diagnostics stats = def::Diagnostics::environment();
    std::vector<def::Color> rgba = std::vector<def::Color>(PRESENT_PIXELS);
    std::unique_ptr<Session> session;
    GameScene scene;
    XorArt xor_art;
    Backdrops backdrops;
    def::LightMap light_map;
    def::sdl::Light light{display.renderer()};
    def::sdl::Picture haze{display.renderer()};
    DottedLight dotted_light{display.renderer()};
    std::vector<def::Lamp> lamps;
    std::vector<std::size_t> shining;
    def::SceneSample bright;
    def::sdl::SceneRenderer sprites{display.renderer()};
    def::sdl::ScenePack scene_pack{sprites};
    std::vector<def::PackLayer> pack_layers; // the first holds the twins for EGA and CGA
    std::unique_ptr<def::PackCatalog> faithful_art;
    std::array<bool, DATA_MODE_COUNT> named_art{}, twins_made{}, reduced{};
    Input controls;
    TouchControls touch;
    const std::string initials_font = def::sdl::ascii_range(32, 90);
    def::sdl::NameInput initials;

    bool entering_initials() const { return game_initials(&session->state, nullptr, nullptr) != nullptr; }
    def::PauseReasons inactive{};
    double elapsed{};
    double presentation_seconds{};
    def::Box picture_bounds{};
    bool quit{}, dirty{true}, skip_delta{};

    // Beside the program lie a layer that only lights the original game and a pack of the player.
    static std::vector<fs::path> installed_layers() {
        std::vector<fs::path> found;
        std::error_code error;
        if (const auto light = def::sdl::base_path() / "light"; fs::exists(light / "pack.json", error)) found.push_back(light);
        if (auto pack = def::sdl::installed_pack()) found.push_back(std::move(*pack));
        return found;
    }

    explicit Window(const Options& options, const std::vector<fs::path>& installed = installed_layers(),
                    const fs::path& settings_file = {})
        : opt(options), persist(opt.frames == UINT64_MAX),
          prefs(persist ? def::sdl::preferences("Definitive", "Dave") : fs::path{}),
          configuration(!settings_file.empty() ? settings_file : prefs.empty() ? fs::path{} : prefs / "settings.json",
                        defaults(), fields, Bindings{}, touch_controls) {
        if (persist && prefs.empty())
            throw std::runtime_error("Cannot locate user preferences");
        configuration.load([this](auto code) { return def::sdl::reserved_input(*this, code); });
        for (const auto& warning : configuration.warnings()) SDL_Log("%s", warning.c_str());
        values.spatial |= opt.stereo;
        values.interpolate |= opt.interpolate;
        if (opt.touch && values.touch == def::sdl::TouchControls::automatic)
            values.touch = def::sdl::TouchControls::on;
        if (opt.video)
            values.native.video_mode = int16_t(opt.video);
        session = std::make_unique<Session>(opt.data, values.native, (persist ? prefs : opt.data) / "DSCORES.DAV",
                                            audio.available());
        const auto& pack_dirs = opt.pack_dirs;
        if (!installed.empty() || !pack_dirs.empty()) {
            faithful_art = std::make_unique<def::PackCatalog>(dave_pack(*session, true));
            for (const auto& folder : installed)
                if (std::ranges::none_of(pack_dirs, [&](const auto& dir) {
                        std::error_code error;
                        return fs::equivalent(dir, folder, error);
                    }))
                    def::sdl::append_optional_pack(pack_layers, *faithful_art, folder, "unknown name");
            def::sdl::append_pack_layers(pack_layers, *faithful_art, pack_dirs, "unknown name");
            constexpr std::string_view prefixes[]{"cga/", "ega/", "vga/"};
            for (const auto& [id, item] : faithful_art->items()) {
                if (!def::pack_replacement(pack_layers, id))
                    continue;
                for (unsigned mode = 0; mode < DATA_MODE_COUNT; ++mode)
                    named_art[mode] |= item.name.starts_with(prefixes[mode]);
            }
            // EGA and CGA show the art that was painted for VGA in their own colours.
            for (const auto mode : {DATA_MODE_CGA, DATA_MODE_EGA}) named_art[mode] |= named_art[DATA_MODE_VGA];
            pack_layers.insert(pack_layers.begin(), adapter_lights(*faithful_art, pack_layers));
            session->pack_sounds(pack_layers);
            scene_pack.use(faithful_art.get(), pack_layers);
            values.hd |= !pack_dirs.empty();
            values.pack_sounds |= !pack_dirs.empty();
        }
        if (values.fullscreen && !def::sdl::fixed_display())
            changed("fullscreen");
        else update_layout();
        if (audio.available()) changed("volume");
        save_scores();
        if (!audio.available())
            SDL_Log("Audio unavailable, continuing silently");
    }

    void save_scores() {
        if (!persist)
            return;
        const auto& file = session->state.score_file;
        if (session->out.scores_dirty &&
            def::write_binary_file_atomic(prefs / "DSCORES.DAV",
                                          {reinterpret_cast<const std::uint8_t*>(file), sizeof file})
                    .status != def::TextWriteStatus::Written)
            throw std::runtime_error("Cannot save scores");
    }

    // The light of the room, if a layer gives one to this level or to all.
    const def::Color* room_light() const {
        const auto mode = session->screen.mode;
        const auto* level = def::pack_room_light(pack_layers, layer_binding(mode, unsigned(session->state.level.index + 1)));
        return level ? level : def::pack_room_light(pack_layers, layer_binding(mode, 0));
    }

    const def::PackLight* lamp_of(const def::PresentedObject& object) const {
        const auto* own = scene_pack.light(object.asset);
        return own || !object.animation ? own : scene_pack.light(object.animation->clip);
    }

    // Dave and the monsters pass in front of tiles. A tile behind one of them waits for it in the light of the room.
    static bool covered(const def::SceneSample& world, const def::PresentedObject& tile) {
        return std::ranges::any_of(world.objects, [&](const auto& actor) {
            return actor.id.slot < GameScene::shots && actor.position.x < tile.position.x + tile.size.width &&
                   actor.position.x + actor.size.width - 4 > tile.position.x && // the last columns of an actor are empty
                   actor.position.y < tile.position.y + tile.size.height && actor.position.y + actor.size.height > tile.position.y;
        });
    }

    // Tiles that shine, also the ones a few columns beside the view, and everything that shines and moves.
    void collect_lamps(const def::SceneSample& world, double seconds) {
        lamps.clear();
        const auto mode = session->screen.mode;
        const int first = int(std::floor(world.camera.x / 16)) - 4;
        for (int column = std::max(0, first); column < std::min<int>(LEVEL_COLS, first + VIEW_COLUMNS + 9); ++column)
            for (int row = 0; row < LEVEL_ROWS; ++row)
                if (const auto* lamp = scene_pack.light(GameScene::tile_key(mode, tile_at(column, row))))
                    lamps.push_back(def::pack_lamp(*lamp, column * 16., row * 16., seconds, unsigned(column * LEVEL_ROWS + row)));
        for (const auto& object : world.objects) {
            if (object.id.slot >= 100) continue;
            // What is shown once, such as an explosion, goes dark as it ends.
            const auto& clip = object.animation;
            const double left = clip && clip->playback == def::Playback::Hold ? 1. - clip->cycles : 1.;
            if (const auto* lamp = lamp_of(object))
                lamps.push_back(def::pack_lamp(*lamp, object.position.x, object.position.y - 16, seconds, object.id.slot, left));
        }
    }

    // What gives light and does not get any. It is drawn again over the light.
    void find_shining(const def::SceneSample& world) {
        shining.clear();
        for (std::size_t i = 0; i < world.objects.size(); ++i) {
            const auto& object = world.objects[i];
            if (object.id.slot >= GameScene::shots && lamp_of(object) &&
                (object.id.slot < 100 || !covered(world, object))) shining.push_back(i);
        }
    }

    // The lines 16 to 166 of the screen.
    static def::Box field_of(const def::Box& r) {
        const int top = int(std::round(r.h * .08)), bottom = int(std::round(r.h * .83));
        return {r.x, r.y + top, r.w, bottom - top};
    }

    void lay_light(const def::Box& r, double camera, const def::Color& room, const def::Palette* inks) {
        const auto field = field_of(r);
        const SDL_FRect to{float(field.x), float(field.y), float(field.w), float(field.h)};
        const def::LightMap::View view{camera, 0, 320, 150};
        light_map.spread(view, room, lamps, [&](double x, double y) { return solid(x, y); });
        def::sdl::with_scene_clip(display.renderer(), field, [&] {
            if (inks) dotted_light.draw(light_map, view, to, *inks, session->screen.mode);
            else light.draw(light_map, view, to);
        });
        haze.upload(light_map.columns(), light_map.rows(), light_map.haze(), def::scaler(def::Filter::Linear));
        if (!SDL_SetTextureBlendMode(haze.get(), SDL_BLENDMODE_ADD)) throw std::runtime_error(SDL_GetError());
    }

    // Draws the original picture of one shining object over the light and the glow of the air over that. The black
    // ground of the object belongs to the room, so without the glow it would be a dark square.
    template<class Draw>
    void shine(const def::Box& r, const def::PresentedObject& object, double camera, const Draw& draw) {
        const double sx = r.w / 320., sy = r.h / 200., x = object.position.x - camera;
        const int left = int(std::round(x * sx)), top = int(std::round(object.position.y * sy));
        const int right = int(std::round((x + object.size.width) * sx));
        const int bottom = int(std::round((object.position.y + object.size.height) * sy));
        const auto field = field_of(r);
        const double ux = field.w / 320., uy = field.h / 150.;
        // Only the cells under the object and one around them: a renderer without a graphics card works through all it gets.
        const auto cells = [&](double from, double size, double offset, int count) {
            const int first = std::clamp(int(std::floor((from - offset) / light_map.cell())) - 1, 0, count - 1);
            return std::pair{first, std::clamp(int(std::ceil((from + size - offset) / light_map.cell())) + 1, first + 1, count) - first};
        };
        const auto [column, columns] = cells(x, object.size.width, light_map.offset_x(), light_map.columns());
        const auto [row, rows] = cells(object.position.y - 16, object.size.height, light_map.offset_y(), light_map.rows());
        const double cx = light_map.cell() * ux, cy = light_map.cell() * uy;
        const SDL_FRect part{float(column), float(row), float(columns), float(rows)};
        const SDL_FRect place{float(field.x + light_map.offset_x() * ux + column * cx), float(field.y + light_map.offset_y() * uy + row * cy),
                              float(columns * cx), float(rows * cy)};
        def::sdl::with_scene_clip(display.renderer(), field, [&] {
            def::sdl::with_scene_clip(display.renderer(), {r.x + left, r.y + top, right - left, bottom - top}, [&] {
                draw();
                if (!SDL_RenderTexture(display.renderer(), haze.get(), &part, &place)) throw std::runtime_error(SDL_GetError());
            });
        });
    }

    // Light over the original picture, which went through the image filter as a whole.
    void light_picture(const def::Box& r, const SDL_FRect& dst) {
        const auto world = scene.sample(0, false);
        collect_lamps(world, presentation_seconds + elapsed);
        find_shining(world);
        lay_light(r, world.camera.x, *room_light(), nullptr);
        if (!SDL_SetTextureBlendMode(picture.get(), SDL_BLENDMODE_NONE)) throw std::runtime_error(SDL_GetError());
        for (const auto i : shining) {
            auto object = world.objects[i];
            if (session->screen.mode != DATA_MODE_VGA) object.position.x = 2 * std::floor(object.position.x / 2);
            shine(r, object, world.camera.x, [&] {
                if (!SDL_RenderTexture(display.renderer(), picture.get(), nullptr, &dst)) throw std::runtime_error(SDL_GetError());
            });
        }
    }

    // The image of a cell, from the map where the view does not reach.
    int tile_at(int column, int row) const {
        if (const auto shown = scene.tile(column, row)) return *shown;
        if (column < 0 || column >= LEVEL_COLS || row < 0 || row >= LEVEL_ROWS) return 0;
        return present_tile_image(&session->screen, std::uint8_t(level_live_map(&session->state)[row][column]));
    }

    bool solid(double x, double y) const {
        const int tile = tile_at(int(std::floor(x / 16)), int(std::floor(y / 16)));
        return tile < present_tile_count && session->rules().collision[tile] == ATTR_SOLID;
    }

    bool has_pack_art() const { return named_art[session->screen.mode]; }
    // Few colours and their pattern do not go through a filter that mixes new ones.
    bool few_colors() const { return reduced[session->screen.mode]; }
    def::Filter active_filter() const {
        if (!values.hd || !has_pack_art()) return values.filter;
        return few_colors() ? def::Filter::Nearest : values.pack_filter;
    }

    void prepare_art() {
        const auto mode = session->screen.mode;
        if (!values.hd || mode == DATA_MODE_VGA || twins_made[mode] || !has_pack_art()) return;
        twins_made[mode] = true;
        reduced[mode] = add_adapter_art(pack_layers.front(), *faithful_art, std::span(pack_layers).subspan(1), mode,
                                            session->screen.palettes[mode]);
        if (reduced[mode]) scene_pack.use(faithful_art.get(), pack_layers);
    }

    static bool reserved(SDL_Scancode code) { return code == SDL_SCANCODE_F12; }

    std::optional<std::string_view> available(std::string_view id) const {
        const bool packed = values.hd && has_pack_art();
        if ((id == "filter" && packed) || (id == "pack_filter" && !packed)) return std::nullopt;
        if (id == "pack_filter" && few_colors()) return "The colours of this adapter stay sharp";
        if (id == "speaker" && game_panel_open(&session->state)) return "Finish Dave's F2 panel first";
        if (id == "pack_artwork" && !has_pack_art()) return "No artwork pack for this adapter";
        if (id == "lighting" && !room_light()) return std::nullopt;
        if (id == "pack_sounds" && !session->has_pack_audio()) return "No replacement sounds installed";
        if ((id == "volume" || id == "mute" || id == "directional_sound" || id == "pack_sounds") && !audio.available())
            return "Audio output unavailable";
        return "";
    }

    void changed(std::string_view id) {
        if (id == "quit") quit = true;
        if (id == "fullscreen") {
            if (!display.set_fullscreen(values.fullscreen)) {
                SDL_Log("%s", SDL_GetError());
                values.fullscreen = display.fullscreen();
            }
            controls.clear();
        }
        if (id == "volume") audio.set_gain(values.volume / 100.f);
        if (id == "mute") audio.pause(true);
        if (id == "filter" || id == "pack_filter") dirty = true;
        if (id == "scale" || id == "fullscreen" || id == "touch_layout")
            update_layout();
    }

    void release_controls() { touch.clear(); }

    void open_initials(bool show_keys) {
        int length = 0;
        if (const char* text = game_initials(&session->state, nullptr, &length))
            initials.open(display.window(), {3, initials_font, true},
                          {text, std::size_t(length)}, show_keys || SDL_HasScreenKeyboardSupport());
    }

    void paused(bool on) {
        controls.clear();
        if (on && initials.next()) open_initials(initials.visible());
        initials.suspend(on || inactive);
        skip_delta = true;
        audio.pause(true);
        update_layout();
    }

    bool dialog_back(const SDL_Event& event) {
        const auto& e = event.key;
        if (initials.active() && !system.paused()) {
            initials.event(event);
            update_layout();
            return true;
        }
        const auto response = system.paused() ? 0 : game_back_key(&session->state);
        const auto code = keyboard_scancode(std::uint8_t(response >> 8));
        if (code != no_key || !e.down)
            controls.key(code, SDL_SCANCODE_AC_BACK, e.down, e.repeat);
        return code != no_key;
    }

    void event(const SDL_Event& e) {
        using def::sdl::AppEvent;
        if (!inactive && (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP) &&
            e.key.scancode == SDL_SCANCODE_AC_BACK && dialog_back(e)) return;
        const auto pointer = def::sdl::pointer(display.renderer(), e);
        if (pointer) update_layout();
        const bool capturing = system.capturing();
        const bool handled = system.event(e, pointer);
        if (!inactive && !capturing && e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
            using Sheet = SystemMenu::Sheet;
            const auto code = e.key.scancode;
            if (code == SDL_SCANCODE_F12) {
                if (system.sheet() == Sheet::touch) system.edit(SystemMenu::Tool::apply);
                else system.open(system.paused() ? Sheet::closed : Sheet::settings, "picture");
                return;
            }
            if (code == SDL_SCANCODE_F2 && system.paused()) {
                system.open(Sheet::touch);
                return;
            }
        }
        const auto app = def::sdl::app_event(e.type);
        const auto transition = def::sdl::Lifecycle::transition(app, inactive, 1, 2);
        switch (app) {
        case AppEvent::quit:
            quit = true;
            return;
        case AppEvent::focus_lost:
        case AppEvent::suspended:
            if (transition.release_input) paused(true);
            return;
        case AppEvent::focus_gained:
        case AppEvent::resumed:
            skip_delta |= transition.resume_clock;
            initials.suspend(system.paused() || inactive);
            update_layout();
            return;
        case AppEvent::reset:
            sprites.invalidate();
            backdrops.invalidate();
            light.invalidate();
            haze.invalidate();
            dotted_light.invalidate();
            picture.invalidate();
            ui.invalidate();
            dirty = true;
            return;
        default:
            break;
        }
        switch (e.type) {
        case SDL_EVENT_WINDOW_RESIZED:
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
        case SDL_EVENT_WINDOW_SAFE_AREA_CHANGED:
            update_layout();
            return;
        default:
            break;
        }
        const int id = pads.route(e);
        if (e.type == SDL_EVENT_GAMEPAD_REMOVED && id >= 0)
            controls.disconnect(id);
        SDL_GamepadButton button = no_button;
        bool down = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        if (down || e.type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
            if (e.gbutton.button < SDL_GAMEPAD_BUTTON_COUNT) button = SDL_GamepadButton(e.gbutton.button);
        } else if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && id >= 0 &&
                   (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) {
            // Track the physical trigger even when the menu owns this event.
            pads.controls(id).axis(SDL_GamepadAxis(e.gaxis.axis), e.gaxis.value, [&](def::PadControl trigger, bool pressed) {
                button = trigger == def::PadControl::left_trigger ? def::sdl::left_trigger_button : def::sdl::right_trigger_button;
                down = pressed;
            });
        }
        if (handled || system.paused() || inactive) return;

        const auto action = configuration.bindings().lookup(button);
        const auto pad_key = action ? actions[*action].key : no_key;
        if (initials.active()) {
            const bool visible = initials.visible();
            if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_LEFT)
                initials.action(def::sdl::NameEdit::erase);
            else if (down && pad_key == SDL_SCANCODE_RETURN)
                initials.action(def::sdl::NameEdit::accept);
            else initials.event(e, pointer);
            if (visible != initials.visible())
                update_layout();
            return;
        }
        if (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP)
            controls.event(e.key, int(e.key.scancode));
        if (id >= 0 && button != no_button)
            controls.pad(pad_key, id, button, down);
        if (pointer && pointer->finger) {
            if (pointer->phase == def::sdl::Phase::down && picture_bounds.contains(pointer->x, pointer->y))
                touch.tap_picture();
            if (system.controls_shown()) touch.pointer(*pointer);
        }
    }

    void pump(std::span<const def::Stereo> pcm) {
        if (system.paused() || inactive || values.muted || pcm.empty())
            return;
        def::Measure timing(&stats, def::Phase::audio);
        if (stats.enabled)
            stats[def::Phase::queue].add(audio.queued_frames() * 1000000000ULL / Session::rate);
        if (audio.pause(false))
            audio.push(pcm);
    }

    void advance(bool prepare_picture = true) {
        const auto previous = values.native;
        auto input = controls.sample(session->config);
        const bool naming = entering_initials();
        const auto* edit = naming && !input.key ? initials.next() : nullptr;
        if (edit) {
            using Edit = def::sdl::NameEdit;
            if (edit->kind == Edit::cancel) initials.consume();
            else {
                input.key = edit->kind == Edit::insert ? std::uint8_t(edit->value) :
                            edit->kind == Edit::erase ? 0x0e08 : 0x1c0d;
            }
        }
        if (!naming)
            touch.sample(input, session->touch_can_climb(), (session->state.dave.state & DAVE_JETPACK) != 0);
        const int16_t fire_key = input.fire && !input.key ? game_ending_fire_key(&session->state) : 0;
        if (fire_key) input.key = fire_key;
        const int16_t picture_input = naming ? 0 : game_picture_key(&session->state);
        const bool tap = picture_input && touch.tapped() && !input.key;
        if (tap)
            input.key = picture_input;
        if (!picture_input) touch.forget_tap();
        input.dos_seconds = persist ? demo_clock_seconds() : 0;
        {
            def::Measure timing(&stats, def::Phase::simulation);
            presentation_seconds += session->period();
            session->step(input, !values.muted, values.pack_sounds);
        }
        if (prepare_picture) {
            session->apply_picture();
            publish();
        }
        pump(session->stereo(values.spatial));
        if (edit && input.key && session->out.key_taken) initials.consume();
        if (tap && session->out.key_taken) touch.forget_tap();
        if (session->out.player_input_read || session->out.keyboard_flush || (fire_key && session->out.key_taken))
            touch.consume();
        controls.consume(session->out);
        if (naming != entering_initials()) {
            touch.clear();
            if (entering_initials()) open_initials(system.controls_shown() || system.menu_control_visible());
            else initials.close();
            update_layout();
        }
        if (!configuration.path().empty() && session->out.settings_changed) {
            // The classic panel changes adapters before it requests a save.
            configuration.commit("video_mode");
            if (previous.sound_enabled != values.native.sound_enabled) configuration.commit("speaker");
            if (!std::ranges::equal(previous.keys, values.native.keys)) configuration.commit("bindings");
        }
        save_scores();
    }

    void publish() {
        scene.publish(*session);
        dirty |= session->out.n_draws > 0;
    }

    void update_layout(std::optional<def::Box> safe_override = {}, std::optional<double> density_override = {}) {
        ui.update();
        const auto area = ui.output(), safe = safe_override.value_or(ui.safe());
        const auto density = density_override.value_or(ui.pixels_per_mm());
        const bool naming = !system.paused() && initials.active();
        const auto available = naming ? initials.layout(safe, area.h, density) : safe;
        picture_bounds = def::fit_frame(available != safe ? available : area, 320, 240, 1.0, values.frame_scale);
        const auto [x, y, w, h] = picture_bounds;
        if (naming) {
            int row = 0;
            game_initials(&session->state, &row, nullptr);
            initials.field(display.renderer(), {x + 136 * w / 320, y + (9 + 2 * row) * 8 * h / 200,
                                                 56 * w / 320, 24 * h / 200});
        }
        system.layout(area, safe, density, picture_bounds, ui.font_metrics());
        touch.layout(*configuration.layout(), safe);
    }

    void paint_control(std::vector<def::UiDraw>& out, std::size_t i, const def::TouchLayout& layout) const {
        const auto first = out.size();
        system.paint_control(out, i, !layout.editing() && touch.held(i),
                             i == TouchControls::stick && !layout.editing()
                                      ? std::optional(touch.stick_view()) : std::nullopt);
        if (i == TouchControls::jump && (session->state.dave.state & DAVE_JETPACK))
            for (std::size_t j = first; j < out.size(); ++j)
                if (out[j].kind == def::UiDraw::Kind::text) out[j].label = "Up";
    }

    void paint_controls() const {
        const auto area = ui.output();
        std::vector<def::UiDraw> out;
        const auto& layout = *configuration.layout();
        if (system.controls_shown() && !system.paused() && !entering_initials()) {
            for (std::size_t i = 0; i < touch_controls.size(); ++i)
                if (!layout.hidden(i))
                    paint_control(out, i, layout);
        }
        auto menu = system.draw();
        out.insert(out.end(), std::make_move_iterator(menu.begin()), std::make_move_iterator(menu.end()));
        ui.paint(area.w, area.h, out);
    }

    void render_level(def::Box r, std::vector<def::InspectedPart>* inspection = nullptr, bool draw_hud = true) {
        const auto& p = session->screen;
        const auto& palette = p.palettes[p.mode];
        const auto line = [&](int y) { return int(std::round(y * r.h / 200.)); };
        const auto native = [&](std::uint64_t key) { return GameScene::sprite(*session, key); };
        const auto now = presentation_seconds + elapsed;
        auto draw = [&](const def::SceneSample& layer, int first, int end, bool bound = false) {
            if (layer.objects.empty())
                return;
            std::optional<def::SceneSample> decorated;
            if (!bound && values.hd && !pack_layers.empty()) {
                decorated = layer;
                scene_pack.animate(*decorated, now);
            }
            const auto& picture = decorated ? *decorated : layer;
            if (!bound)
                scene_pack.bind(picture, native);
            const def::Box clip{r.x, r.y + line(first), r.w, line(end) - line(first)};
            sprites.draw_clipped(picture, r, {320, 200}, clip, active_filter(), values.hd, palette, inspection);
        };
        auto ren = display.renderer();
        const auto bg = palette[0];
        const SDL_FRect area{float(r.x), float(r.y), float(r.w), float(r.h)};
        auto world = scene.has_world() ? scene.sample(elapsed / session->period(), values.interpolate && scene.ready())
                                       : def::SceneSample{};
        const bool pack_art = values.hd && has_pack_art();
        bool backdrop = false;
        if (pack_art) {
            const SDL_FRect field{area.x, area.y + line(16), area.w, float(line(166) - line(16))};
            const double range = (LEVEL_COLS - VIEW_COLUMNS) * 16.;
            const int level = scene.has_world() ? session->state.level.index + 1 : 0;
            backdrop = backdrops.draw(ren, pack_layers, p.mode, level, world.camera.x / range, area, field, few_colors());
        }
        if (!backdrop && (!SDL_SetRenderDrawColor(ren, bg.r, bg.g, bg.b, 255) || !SDL_RenderFillRect(ren, &area)))
            throw std::runtime_error(SDL_GetError());
        if (draw_hud)
            draw(p.page.hud, 0, 200);
        if (scene.has_world()) {
            // CGA and EGA have even source shifts. Smooth motion retains subpixels.
            if (!values.interpolate && p.mode != DATA_MODE_VGA)
                for (auto& obj : world.objects)
                    obj.position.x = 2 * std::floor(obj.position.x / 2);
            if (values.hd)
                scene_pack.animate(world, now);
            scene_pack.bind(world, native);
            const auto glows = values.hd ? scene_pack.glows(world) : def::SceneSample{};
            const auto original = inspection ? world.objects : std::vector<def::PresentedObject>{};
            const auto first = inspection ? inspection->size() : 0;
            // An inspection lists the draws in the order of the scene, so it does without light.
            const auto* room = values.lighting && !inspection ? room_light() : nullptr;
            if (!room) shining.clear();
            else {
                collect_lamps(world, now);
                find_shining(world);
            }
            xor_art.prepare(*session, world, sprites, pack_art, values.interpolate);
            // Painted art that shines moves behind the light. Original art is drawn in both places.
            bright.epoch = world.epoch;
            bright.camera = world.camera;
            bright.objects.clear();
            for (const auto i : shining) {
                const auto& object = bright.objects.emplace_back(world.objects[i]);
                if (pack_art && sprites.has_part_replacement(object)) world.objects[i].asset = nothing;
            }
            if (!shining.empty()) {
                std::erase_if(world.objects, [](const auto& object) { return object.asset == nothing; });
                scene_pack.bind(bright, native);
            }
            if (values.hd)
                scene_pack.variants(world, [&](unsigned slot) { return scene.cell(slot, p.mode); });
            // The player can overlap the upper border on a warp jump.
            const int top = p.player_visible && p.player_y < 16 ? (p.mode == DATA_MODE_CGA ? 14 : 13) : 16;
            draw(world, top, 166, true);
            if (room) {
                const bool dotted = pack_art && few_colors();
                lay_light(r, world.camera.x, *room, dotted ? &palette : nullptr);
                draw(bright, 16, 166, true);
                for (const auto& object : bright.objects)
                    if (!dotted && object.id.slot >= 100 && !(pack_art && sprites.has_part_replacement(object)))
                        shine(r, object, world.camera.x, [] {});
            }
            if (!glows.objects.empty())
                sprites.draw_clipped(glows, r, {320, 200}, {r.x, r.y + line(16), r.w, line(166) - line(16)},
                                     active_filter(), false, palette);
            if (inspection) {
                for (std::size_t i = first; i < inspection->size(); ++i) {
                    auto& part = (*inspection)[i];
                    const auto& object = original[i - first];
                    if (scene_pack.is_variant(part.object.asset)) {
                        part.object = object;
                        part.source = "tile variant";
                    } else if (part.object.asset != object.asset) {
                        part.object = object;
                        part.source = part.object.id.slot == 1 ? "indexed mask" : "indexed XOR";
                        part.reason.clear();
                    }
                }
            }
        } else {
            draw(p.page.tiles, 16, 166);
            if (p.player_visible) {
                const auto asset = (uint64_t(p.player_mask + 1) << 32) | (uint64_t(p.mode) << 16) |
                                   uint16_t(p.player_image);
                def::SceneSample actor;
                actor.objects.push_back({{1, p.page.epoch}, asset, present_size(&p, p.player_image),
                                         {double(p.player_x), double(p.player_y)}});
                draw(actor, p.mode == DATA_MODE_CGA ? 14 : 13, 166);
            }
        }
        // The DOS window clears its interior by writing opaque spaces. A
        // transparent font needs a single backing surface below all glyphs.
        if (pack_art && p.page.window) {
            const auto column = [&](int x) { return int(std::round(x * r.w / 320.)); };
            const int x = column(p.win_x1 * 8), y = line(p.win_y1 * 8);
            const SDL_FRect bounds{float(r.x + x), float(r.y + y), float(column((p.win_x2 + 1) * 8) - x),
                                   float(line((p.win_y2 + 1) * 8) - y)};
            backdrops.panel(ren, pack_layers, p.mode, bounds, few_colors());
        }
        draw(p.page.overlay, 0, 200);
    }
    void paint_picture(def::Box r) {
        prepare_art();
        const bool enhanced = (values.interpolate && scene.ready()) || (values.hd && has_pack_art());
        if (dirty && !enhanced) {
            session->colors(rgba);
            picture.upload(PRESENT_WIDTH, PRESENT_HEIGHT, rgba, def::scaler(values.filter));
            dirty = false;
        }
        SDL_FRect dst{float(r.x), float(r.y), float(r.w), float(r.h)};
        auto ren = display.renderer();
        int width{}, height{};
        const bool fills_output = !r.x && !r.y && SDL_GetCurrentRenderOutputSize(ren, &width, &height) &&
            r.w == width && r.h == height && !SDL_RenderViewportSet(ren) && !SDL_RenderClipEnabled(ren);
        if (!fills_output && (!SDL_SetRenderDrawColor(ren, 0, 0, 0, 255) || !SDL_RenderClear(ren)))
            throw std::runtime_error(SDL_GetError());
        if (enhanced)
            render_level(r);
        else if (!SDL_RenderTexture(ren, picture.get(), nullptr, &dst))
            throw std::runtime_error(SDL_GetError());
        else if (values.lighting && scene.has_world() && room_light())
            light_picture(r, dst);
    }

    def::Box draw_picture(def::Box area) {
        const auto bounds = def::fit_frame(area, 320, 240, 1.0, values.frame_scale);
        paint_picture(bounds);
        return bounds;
    }

    bool done() const { return quit || session->out.quit_requested || session->steps >= opt.frames; }

    void run(auto observe_frame) {
        def::sdl::run(display, life, stats, [&](const SDL_Event& e) { event(e); },
                      [&](uint64_t delta) { frame(delta); observe_frame(); }, [&] { return done(); });
    }

    void frame(uint64_t delta) {
        system.repeat(SDL_GetTicksNS());
        if (!system.paused() && !inactive && !skip_delta)
            elapsed += std::min(0.25, delta / 1.0e9);
        skip_delta = false;
        while (!system.paused() && !inactive && !done() && elapsed >= session->period()) {
            elapsed -= session->period();
            advance();
        }
        audio.report(stats);
        render();
    }

    void render() {
        def::Measure timing(&stats, def::Phase::render);
        paint_picture(picture_bounds);
        if (!system.paused() && entering_initials()) {
            initials.draw([&](auto box, auto label, bool selected) {
                ui.fill(box, selected ? def::Color{43, 91, 139} : def::Color{22, 28, 40});
                ui.text(box, label, std::max(1, std::min(box.h / 2, box.w / 3)), {249, 251, 255});
            });
        }
        paint_controls();
        if (stats.overlay)
            ui.debug(stats);
        if (!display.present())
            throw std::runtime_error(SDL_GetError());
    }
};
} // namespace client
