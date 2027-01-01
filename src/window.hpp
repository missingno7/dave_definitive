#include <definitive/sdl_settings.hpp>
#pragma once
#include "input.hpp"
#include "scene.hpp"
#include "xor_art.hpp"
#include "backdrops.hpp"
#include "touch.hpp"
#include <definitive/sdl_name_input.hpp>
#include "config.hpp"
#include "pack.hpp"
#include <ctime>
#include <definitive/menu.hpp>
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
#include <definitive/sound_settings.hpp>

namespace client {
inline uint32_t seconds_today() {
    auto t = std::time(nullptr);
    auto local = std::localtime(&t);
    return local ? uint32_t(local->tm_hour * 3600 + local->tm_min * 60 + local->tm_sec) : 0;
}
inline SDL_Scancode button(int index) {
    switch (index) {
    case SDL_GAMEPAD_BUTTON_START:
        return SDL_SCANCODE_F12;
    case SDL_GAMEPAD_BUTTON_BACK:
        return SDL_SCANCODE_ESCAPE;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
        return SDL_SCANCODE_LEFT;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
        return SDL_SCANCODE_RIGHT;
    case SDL_GAMEPAD_BUTTON_DPAD_UP:
        return SDL_SCANCODE_UP;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
        return SDL_SCANCODE_DOWN;
    case SDL_GAMEPAD_BUTTON_SOUTH:
        return SDL_SCANCODE_UP;
    case SDL_GAMEPAD_BUTTON_WEST:
        return SDL_SCANCODE_LCTRL;
    case SDL_GAMEPAD_BUTTON_EAST:
        return SDL_SCANCODE_LALT;
    case SDL_GAMEPAD_BUTTON_NORTH:
        return SDL_SCANCODE_RETURN;
    default:
        return SDL_SCANCODE_UNKNOWN;
    }
}

struct Window {
    const Options& opt;
    const bool persist;
    fs::path prefs;
    def::sdl::Display display{"Dave Definitive  |  F12 Options", 960, 720, 320, 240, true};
    def::sdl::SoundOutput audio{{{Session::rate, 2, true, 500}, 1440, 800}};
    def::sdl::Lifecycle life{audio};
    def::sdl::Overlay ui{display.renderer()};
    def::sdl::Picture picture{display.renderer()};
    def::sdl::Gamepads<> pads;
    def::Diagnostics stats = def::Diagnostics::environment();
    def::Menu options_menu;
    def::Filter filter{}, hd_filter{def::Filter::Linear};
    def::FrameScale frame_scale{def::FrameScale::fit};
    std::vector<def::Color> rgba = std::vector<def::Color>(PRESENT_PIXELS);
    std::unique_ptr<Session> session;
    GameScene scene;
    XorArt xor_art;
    Backdrops backdrops;
    def::sdl::SceneRenderer sprites{display.renderer()};
    def::sdl::ScenePack scene_pack{sprites};
    bool interpolate{}, hd{}, spatial{};
    std::vector<def::PackLayer> pack_layers;
    std::unique_ptr<def::PackCatalog> faithful_art;
    std::array<bool, DATA_MODE_COUNT> named_art{};
    Input controls;
    TouchControls touch;
    const std::string initials_font = def::sdl::ascii_range(32, 90);
    def::sdl::NameInput initials;

    bool entering_initials() const { return session->state.seq.high_score.pc == 2; }
    static constexpr int pad_buttons = SDL_GAMEPAD_BUTTON_COUNT;
    double elapsed{};
    double presentation_seconds{};
    def::Box picture_bounds{};
    bool quit{}, menu{}, muted{}, dirty{true}, skip_delta{};

    explicit Window(const Options& options, std::optional<fs::path> installed = def::sdl::installed_pack())
        : opt(options), persist(opt.frames == UINT64_MAX), touch(options.touch) {
        settings cfg{};
        if (persist) {
            prefs = def::sdl::preferences("Definitive", "Dave");
            if (prefs.empty())
                throw std::runtime_error("Cannot locate user preferences");
            cfg = load_config(prefs / "dave.cfg");
            filter = def::parse_filter(def::read_text_file(prefs / "filter", 32).text)
                         .value_or(def::Filter::Nearest);
            if (def::parse_filter(def::read_text_file(prefs / "hd-filter", 32).text) == def::Filter::Nearest)
                hd_filter = def::Filter::Nearest;
        } else {
            settings_default(&cfg);
            cfg.control[1] = 0;
        }
        if (persist) {
            spatial = def::read_text_file(prefs / "stereo", 1).text == "1";
            auto flags = def::read_text_file(prefs / "presentation", 3).text;
            if (flags.size() >= 2 && flags.size() <= 3) {
                interpolate = flags[0] == '1';
                hd = flags[1] == '1';
                if (flags.size() == 3 && flags[2] >= '0' && flags[2] <= '2')
                    frame_scale = def::FrameScale(flags[2] - '0');
            }
        }
        const auto& pack_dirs = opt.pack_dirs;
        if (persist)
            touch.load(prefs / "touch-layout");
        spatial |= opt.stereo;
        interpolate |= opt.interpolate;
        if (opt.video)
            cfg.video_mode = int16_t(opt.video);
        session = std::make_unique<Session>(opt.data, cfg, (persist ? prefs : opt.data) / "DSCORES.DAV",
                                            audio.available());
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
            hd |= !opt.pack_dirs.empty();
        }
        update_layout();
        save();
        if (!audio.available())
            SDL_Log("Audio unavailable, continuing silently");
    }

    void save() {
        if (!persist)
            return;
        const auto& file = session->state.score_file;
        if (session->out.scores_dirty &&
            def::write_text_file_atomic(prefs / "DSCORES.DAV",
                                        {reinterpret_cast<const char*>(file), sizeof file})
                    .status != def::TextWriteStatus::Written)
            throw std::runtime_error("Cannot save scores");
        if (session->out.settings_changed &&
            !save_config(prefs / "dave.cfg", session->config))
            throw std::runtime_error("Cannot save controls");
    }
    void toggle() {
        menu = !menu;
        if (menu) {
            options_menu.open();
        } else {
            options_menu.close();
        }
        controls.clear();
        touch.clear();
        initials.suspend(menu);
        skip_delta = true;
        audio.pause(true);
        update_layout();
    }
    bool has_pack_art() const { return named_art[session->screen.mode]; }
    bool has_pack() const { return has_pack_art() || session->has_pack_audio(); }
    def::Filter active_filter() const { return hd && has_pack_art() ? hd_filter : filter; }
    void save_presentation() const {
        const char flags[]{interpolate ? '1' : '0', hd ? '1' : '0', char('0' + int(frame_scale))};
        if (persist && def::write_text_file_atomic(prefs / "presentation", {flags, sizeof flags}).status !=
                           def::TextWriteStatus::Written)
            SDL_Log("Cannot save presentation options");
    }

    void choose(int row, int by = 1) {
        switch (row) {
        case 0:
            toggle();
            return;
        case 1: {
            const bool enhanced = hd && has_pack_art();
            auto& current = enhanced ? hd_filter : filter;
            if (enhanced)
                current = current == def::Filter::Linear ? def::Filter::Nearest : def::Filter::Linear;
            else {
                int n = int(def::scalers().size());
                current = def::Filter((int(current) + n + by) % n);
            }
            dirty = true;
            if (persist &&
                def::write_text_file_atomic(prefs / (enhanced ? "hd-filter" : "filter"),
                                            def::filter_keys[int(current)]).status !=
                    def::TextWriteStatus::Written)
                SDL_Log("Cannot save filter");
            break;
        }
        case 2:
            muted = !muted;
            audio.pause(true);
            break;
        case 3:
            if (!display.set_fullscreen(!display.fullscreen()))
                SDL_Log("%s", SDL_GetError());
            controls.clear();
            break;
        case 4:
        case 5:
            if (row == 5 && !has_pack())
                break;
            if (row == 4)
                interpolate = !interpolate;
            else
                hd = !hd;
            save_presentation();
            break;
        case 6:
            spatial = !spatial;
            if (persist && def::write_text_file_atomic(prefs / "stereo", spatial ? "1" : "0").status !=
                               def::TextWriteStatus::Written)
                SDL_Log("Cannot save stereo setting");
            break;
        case 7:
            frame_scale = def::FrameScale((int(frame_scale) + 3 + by) % 3);
            save_presentation();
            break;
        case 8:
            quit = true;
            break;
        case 9:
            touch.begin_edit();
            break;
        }
        update_layout();
    }

    void key(SDL_KeyboardEvent e, int source) {
        auto k = e.scancode;
        if (k <= SDL_SCANCODE_UNKNOWN || k >= SDL_SCANCODE_COUNT)
            return;
        if (touch.editing()) {
            if (e.down && !e.repeat && k == SDL_SCANCODE_ESCAPE) {
                touch.cancel_edit();
                update_layout();
            }
            return;
        }
        if (!e.down) {
            controls.event(e, source);
            return;
        }
        if (k == SDL_SCANCODE_F12 || (menu && k == SDL_SCANCODE_ESCAPE)) {
            if (!e.repeat)
                toggle();
        } else if (k == SDL_SCANCODE_F11 ||
                   ((k == SDL_SCANCODE_RETURN || k == SDL_SCANCODE_KP_ENTER) && (e.mod & SDL_KMOD_ALT))) {
            if (!e.repeat)
                choose(3);
        } else if (menu && k == SDL_SCANCODE_F2) {
            if (!e.repeat)
                choose(9);
        } else if (menu) {
            if (auto cmd = def::menu_key(int(k), e.repeat, false)) {
                if ((*cmd == def::MenuCommand::Left || *cmd == def::MenuCommand::Right) && options_menu.row() != 1)
                    return;
                if (!e.repeat || *cmd == def::MenuCommand::Up || *cmd == def::MenuCommand::Down) {
                    const auto result = options_menu.command(*cmd);
                    if (result.kind == def::Menu::Kind::adjust || result.kind == def::Menu::Kind::activate)
                        choose(options_menu.row(), result.direction);
                }
            }
        } else {
            controls.event(e, source);
        }
    }

    void event(const SDL_Event& e) {
        using def::sdl::AppEvent;
        switch (def::sdl::app_event(e.type)) {
        case AppEvent::quit:
            quit = true;
            return;
        case AppEvent::focus_lost:
        case AppEvent::suspended:
            controls.clear();
            touch.clear();
            initials.suspend(true);
            return;
        case AppEvent::focus_gained:
        case AppEvent::resumed:
            initials.suspend(menu);
            update_layout();
            break;
        case AppEvent::reset:
            sprites.invalidate();
            backdrops.invalidate();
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
        const auto pointer = def::sdl::pointer(display.renderer(), e);
        if (pointer)
            update_layout();
        const bool keyboard = e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP;
        if (initials.active() && !menu &&
            !(keyboard && (e.key.scancode == SDL_SCANCODE_F11 || e.key.scancode == SDL_SCANCODE_F12 ||
               ((e.key.scancode == SDL_SCANCODE_RETURN || e.key.scancode == SDL_SCANCODE_KP_ENTER) &&
                (e.key.mod & SDL_KMOD_ALT))))) {
            const bool visible = initials.visible();
            if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_LEFT)
                initials.action(def::sdl::NameEdit::erase);
            else initials.event(e, pointer);
            if (visible != initials.visible())
                update_layout();
            return;
        }
        if (keyboard) key(e.key, int(e.key.scancode));
        if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
            if (id < 0 || e.gbutton.button >= pad_buttons)
                return;
            SDL_KeyboardEvent mapped{};
            mapped.scancode = button(e.gbutton.button);
            if (menu && e.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH)
                mapped.scancode = SDL_SCANCODE_RETURN;
            if (menu && e.gbutton.button == SDL_GAMEPAD_BUTTON_EAST)
                mapped.scancode = SDL_SCANCODE_ESCAPE;
            mapped.down = e.gbutton.down;
            key(mapped, SDL_SCANCODE_COUNT + id * pad_buttons + e.gbutton.button);
        }
        if (auto p = pointer) {
            const bool editor_consumed = touch.editing();
            const bool visible = touch.visible();
            touch.pointer(*p, menu);
            if (menu && !editor_consumed && !touch.editing() && p->phase == def::sdl::Phase::down) {
                const auto result = options_menu.tap(p->x, p->y);
                if (result.kind == def::Menu::Kind::adjust || result.kind == def::Menu::Kind::activate)
                    choose(options_menu.row());
            }
            if (touch.take_menu_request())
                toggle();
            if (touch.take_save_request() && persist && !touch.save(prefs / "touch-layout"))
                SDL_Log("Cannot save touch layout");
            if (editor_consumed != touch.editing() || (menu && visible != touch.visible()))
                update_layout();
        }
    }

    void pump(std::span<const def::Stereo> pcm) {
        if (muted || pcm.empty())
            return;
        def::Measure timing(&stats, def::Phase::audio);
        if (stats.enabled)
            stats[def::Phase::queue].add(audio.queued_frames() * 1000000000ULL / Session::rate);
        if (audio.pause(false))
            audio.push(pcm);
    }

    void advance(bool prepare_picture = true) {
        auto input = controls.sample(session->config);
        const bool naming = entering_initials();
        const auto* edit = naming && !input.key ? initials.next() : nullptr;
        if (edit) {
            using Edit = def::sdl::NameEdit;
            if (edit->kind == Edit::cancel) initials.consume();
            else {
                input.key = edit->kind == Edit::insert ? std::uint8_t(edit->value) :
                            edit->kind == Edit::erase ? 0x0e08 : 0x1c0d;
                input.menu_key = input.key >> 8;
            }
        }
        if (!naming)
            touch.apply(input, session->touch_can_climb(), (session->state.dave.state & DAVE_JETPACK) != 0);
        if (session->state.seq.ending.pc && input.fire && !input.key) input.key = 0x3920;
        // The title, the scores and the demos end with any key. A tap waits like one until it is read.
        const bool any_key = !naming && session->state.mode != MODE_PLAY;
        const bool tap = any_key && touch.tapped() && !input.key;
        if (tap) {
            input.key = 0x3920;
            input.menu_key = input.key >> 8;
        }
        if (!any_key) touch.forget_tap();
        input.dos_seconds = persist ? seconds_today() : 0;
        {
            def::Measure timing(&stats, def::Phase::simulation);
            presentation_seconds += session->period();
            session->step(input, !muted, hd);
        }
        if (prepare_picture) {
            session->apply_picture();
            publish();
        }
        pump(session->stereo(spatial));
        if (edit && input.key && session->out.key_taken) initials.consume();
        if (tap && session->out.key_taken) touch.forget_tap();
        controls.consume(session->out);
        if (naming != entering_initials()) {
            touch.clear();
            if (entering_initials())
                initials.open(display.window(), {3, initials_font, true}, {},
                              touch.visible() || SDL_HasScreenKeyboardSupport());
            else initials.close();
            update_layout();
        }
        save();
    }

    void publish() {
        scene.publish(*session);
        dirty |= session->out.n_draws > 0;
    }

    void update_layout() {
        ui.update();
        const auto area = ui.output(), safe = ui.safe();
        const bool naming = !menu && initials.active();
        const auto available = naming ? initials.layout(safe, area.h, ui.pixels_per_mm()) : safe;
        picture_bounds = def::fit_frame(available != safe ? available : area, 320, 240, 1.0, frame_scale);
        const auto [x, y, w, h] = picture_bounds;
        if (naming) {
            const int row = session->state.seq.high_score.i;
            initials.field(display.renderer(), {x + 136 * w / 320, y + (9 + 2 * row) * 8 * h / 200,
                                                 56 * w / 320, 24 * h / 200});
        } else {
            touch.project(area, safe, picture_bounds);
        }
        if (!menu)
            return;

        using enum def::MenuRowKind;
        const char* scale_name = frame_scale == def::FrameScale::fit ? "Fit"
            : frame_scale == def::FrameScale::integer ? "Integer" : "Stretch";
        const def::SoundSettings audio_settings{{.mute = muted}, spatial};
        const auto output_setting = def::sound_setting_row(def::SoundSetting::mute, audio_settings, audio.available());
        const auto stereo_setting = def::sound_setting_row(def::SoundSetting::spatial, audio_settings);
        options_menu.pages({{"", {
            {action, "Resume"},
            {value, "Filter", std::string(def::scaler(active_filter()).name)},
            {value, output_setting.label, output_setting.value},
            {action, display.fullscreen() ? "Windowed" : "Fullscreen"},
            {value, "Interpolation", interpolate ? "On" : "Off"},
            {value, "HD art", !has_pack() ? "Not installed" : hd ? "On" : "Off"},
            {value, "Stereo", stereo_setting.value},
            {value, "Display scale", scale_name},
            {action, "Quit"},
            {action, "Touch controls"},
        }}});
        const bool finger = touch.visible();
        options_menu.layout(safe, {.footer_rows = 1, .list = true, .outside_closes = false,
                                        .autosize = true, .row_gap = finger ? 4 : 2,
                                        .pixels_per_mm = finger ? ui.pixels_per_mm() : 0, .touch = finger}, area);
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
            if (!bound && hd && !pack_layers.empty()) {
                decorated = layer;
                scene_pack.animate(*decorated, now);
            }
            const auto& picture = decorated ? *decorated : layer;
            if (!bound)
                scene_pack.bind(picture, native);
            const def::Box clip{r.x, r.y + line(first), r.w, line(end) - line(first)};
            sprites.draw_clipped(picture, r, {320, 200}, clip, active_filter(), hd, palette, inspection);
        };
        auto ren = display.renderer();
        const auto bg = palette[0];
        const SDL_FRect area{float(r.x), float(r.y), float(r.w), float(r.h)};
        auto world = scene.has_world() ? scene.sample(elapsed / session->period(), interpolate && scene.ready())
                                       : def::SceneSample{};
        const bool pack_art = hd && has_pack_art();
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
            if (!interpolate && p.mode != DATA_MODE_VGA)
                for (auto& obj : world.objects)
                    obj.position.x = 2 * std::floor(obj.position.x / 2);
            if (hd)
                scene_pack.animate(world, now);
            scene_pack.bind(world, native);
            const auto glows = hd ? scene_pack.glows(world) : def::SceneSample{};
            const auto original = inspection ? world.objects : std::vector<def::PresentedObject>{};
            const auto first = inspection ? inspection->size() : 0;
            xor_art.prepare(*session, world, sprites, pack_art, interpolate);
            if (hd)
                scene_pack.variants(world, [&](unsigned slot) { return scene.cell(slot, p.mode); });
            // The player can overlap the upper border on a warp jump.
            const int top = p.player_visible && p.player_y < 16 ? (p.mode == DATA_MODE_CGA ? 14 : 13) : 16;
            draw(world, top, 166, true);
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
        const bool enhanced = (interpolate && scene.ready()) || (hd && has_pack_art());
        if (dirty && !enhanced) {
            session->colors(rgba);
            picture.upload(PRESENT_WIDTH, PRESENT_HEIGHT, rgba, def::scaler(filter));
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
        const auto bounds = def::fit_frame(area, 320, 240, 1.0, frame_scale);
        paint_picture(bounds);
        return bounds;
    }

    bool done() const { return quit || session->out.quit_requested || session->steps >= opt.frames; }

    void run(auto observe_frame) {
        def::sdl::run(display, life, stats, [&](const SDL_Event& e) { event(e); },
                      [&](uint64_t delta) { frame(delta); observe_frame(); }, [&] { return done(); });
    }

    void frame(uint64_t delta) {
        if (!menu && !skip_delta)
            elapsed += std::min(0.25, delta / 1.0e9);
        skip_delta = false;
        while (!menu && !done() && elapsed >= session->period()) {
            elapsed -= session->period();
            advance();
        }
        audio.report(stats);
        render();
    }

    void render() {
        def::Measure timing(&stats, def::Phase::render);
        paint_picture(picture_bounds);
        if (menu)
            def::sdl::paint_menu(ui, options_menu, "Options", {"F2  Touch layout"});
        if (!menu && entering_initials()) {
            initials.draw([&](auto box, auto label, bool selected) {
                ui.fill(box, selected ? def::Color{43, 91, 139} : def::Color{22, 28, 40});
                ui.text(box, label, std::max(1, std::min(box.h / 2, box.w / 3)), {249, 251, 255});
            });
        } else if (touch.visible() && (!menu || touch.editing())) {
            touch.draw(ui, (session->state.dave.state & DAVE_JETPACK) != 0);
        }
        if (stats.overlay)
            ui.debug(stats);
        if (!display.present())
            throw std::runtime_error(SDL_GetError());
    }
};
} // namespace client
