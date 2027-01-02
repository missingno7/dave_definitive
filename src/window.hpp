#pragma once
#include "input.hpp"
#include "scene.hpp"
#include "xor_art.hpp"
#include "backdrops.hpp"
#include "light.hpp"
#include "touch.hpp"
#include <definitive/sdl_name_input.hpp>
#include "config.hpp"
#include "pack.hpp"
#include <ctime>
#include <definitive/sdl_audio_output.hpp>
#include <definitive/sdl_bitmap.hpp>
#include <definitive/sdl_gamepads.hpp>
#include <definitive/sdl_host.hpp>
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
    Light light{display.renderer()};
    def::sdl::SceneRenderer sprites{display.renderer()};
    def::sdl::ScenePack scene_pack{sprites};
    std::vector<def::PackLayer> pack_layers;
    std::unique_ptr<def::PackCatalog> faithful_art;
    std::array<bool, DATA_MODE_COUNT> named_art{};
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

    explicit Window(const Options& options, std::optional<fs::path> installed = def::sdl::installed_pack(),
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
        if (installed || !pack_dirs.empty()) {
            faithful_art = std::make_unique<def::PackCatalog>(dave_pack(*session, true));
            if (installed && std::ranges::none_of(pack_dirs, [&](const auto& dir) {
                    std::error_code error;
                    return fs::equivalent(dir, *installed, error);
                }))
                def::sdl::append_optional_pack(pack_layers, *faithful_art, *installed, "unknown name");
            def::sdl::append_pack_layers(pack_layers, *faithful_art, pack_dirs, "unknown name");
            constexpr std::string_view prefixes[]{"cga/", "ega/", "vga/"};
            for (const auto& [id, item] : faithful_art->items()) {
                if (!def::pack_replacement(pack_layers, id))
                    continue;
                for (unsigned mode = 0; mode < DATA_MODE_COUNT; ++mode)
                    named_art[mode] |= item.name.starts_with(prefixes[mode]);
            }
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

    // The light a pack gives to the room of this level. Without one the picture stays as it is painted.
    std::optional<def::Color> room_light() const {
        const auto mode = session->screen.mode;
        for (const int layer : {session->state.level.index + 1, 0})
            if (const auto* item = def::pack_replacement(pack_layers, layer_binding(mode, unsigned(layer))); item && item->light)
                return item->light->color;
        return std::nullopt;
    }

    // Tiles that shine, also the ones a few columns beside the view, and everything that shines and moves.
    std::vector<Light::Lamp> lamps(const def::SceneSample& world, double seconds) {
        std::vector<Light::Lamp> result;
        const auto add = [&](const def::PackItem* item, double x, double y, unsigned seed, double left = 1) {
            if (!item || !item->light) return false;
            const auto& lamp = *item->light;
            auto color = lamp.color;
            const double wave = .6 * std::sin(seconds * 11.3 + seed * 1.7) + .4 * std::sin(seconds * 23.9 + seed * 2.9);
            color.a = std::uint8_t(color.a * left * (1. - lamp.flicker * .005 * (1. + wave)));
            result.push_back({x + lamp.x, y + lamp.y, double(lamp.reach), color});
            return true;
        };
        const auto mode = session->screen.mode;
        const int first = int(std::floor(world.camera.x / 16)) - 4;
        for (int column = std::max(0, first); column < std::min<int>(LEVEL_COLS, first + VIEW_COLUMNS + 9); ++column)
            for (int row = 0; row < LEVEL_ROWS; ++row)
                add(scene_pack.replacement(GameScene::tile_key(mode, tile_at(column, row))), column * 16., row * 16., unsigned(column * 7 + row));
        for (const auto& object : world.objects) {
            if (object.id.slot >= 100) continue;
            const double x = object.position.x, y = object.position.y - 16;
            // What is shown once, such as an explosion, goes dark as it ends.
            const auto& clip = object.animation;
            const double left = clip && clip->playback == def::Playback::Hold ? 1. - std::clamp(clip->cycles, 0., 1.) : 1.;
            if (!add(scene_pack.replacement(object.asset), x, y, object.id.slot, left) && clip)
                add(scene_pack.replacement(clip->clip), x, y, object.id.slot, left);
        }
        return result;
    }

    int tile_at(int column, int row) const {
        if (const auto shown = scene.tile(column, row)) return *shown;
        if (column < 0 || column >= LEVEL_COLS || row < 0 || row >= LEVEL_ROWS) return 0;
        return std::uint8_t(level_live_map(&session->state)[row][column]);
    }

    bool has_pack_art() const { return named_art[session->screen.mode]; }
    def::Filter active_filter() const { return values.hd && has_pack_art() ? values.pack_filter : values.filter; }

    static bool reserved(SDL_Scancode code) { return code == SDL_SCANCODE_F12; }

    std::optional<std::string_view> available(std::string_view id) const {
        const bool packed = values.hd && has_pack_art();
        if ((id == "filter" && packed) || (id == "pack_filter" && !packed)) return std::nullopt;
        if (id == "speaker" && game_panel_open(&session->state)) return "Finish Dave's F2 panel first";
        if (id == "pack_artwork" && !has_pack_art()) return "No artwork pack for this adapter";
        if (id == "lighting" && !(packed && room_light())) return std::nullopt;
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
            backdrop = backdrops.draw(ren, pack_layers, p.mode, level, world.camera.x / range, area, field);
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
            const auto room = pack_art && values.lighting && !inspection ? room_light() : std::nullopt;
            const auto shining = room ? lamps(world, now) : std::vector<Light::Lamp>{};
            xor_art.prepare(*session, world, sprites, pack_art, values.interpolate);
            // Fire, crystals and shots give light and do not get any, so they come after it.
            def::SceneSample bright{world.epoch, world.camera};
            if (room)
                std::erase_if(world.objects, [&](const auto& object) {
                    if (object.id.slot < 2) return false;
                    const auto* item = scene_pack.replacement(object.asset);
                    const auto* clip = object.animation ? scene_pack.replacement(object.animation->clip) : nullptr;
                    if (!(item && item->light) && !(clip && clip->light)) return false;
                    bright.objects.push_back(object);
                    return true;
                });
            if (values.hd)
                scene_pack.variants(world, [&](unsigned slot) { return scene.cell(slot, p.mode); });
            // The player can overlap the upper border on a warp jump.
            const int top = p.player_visible && p.player_y < 16 ? (p.mode == DATA_MODE_CGA ? 14 : 13) : 16;
            draw(world, top, 166, true);
            if (room) {
                const SDL_FRect field{area.x, area.y + line(16), area.w, float(line(166) - line(16))};
                def::sdl::with_scene_clip(ren, {r.x, r.y + line(16), r.w, line(166) - line(16)}, [&] {
                    light.draw(ren, field, world.camera.x, 320, 150, *room, shining, [&](int column, int row) {
                        return row >= 0 && row < LEVEL_ROWS && session->rules().collision[std::uint8_t(tile_at(column, row))] == ATTR_SOLID;
                    });
                });
                draw(bright, 16, 166, true);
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
            backdrops.panel(ren, pack_layers, p.mode, bounds);
        }
        draw(p.page.overlay, 0, 200);
    }
    void paint_picture(def::Box r) {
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
