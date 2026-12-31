#pragma once
#include "input.hpp"
#include "scene.hpp"
#include "xor_art.hpp"
#include "backdrops.hpp"
#include "touch.hpp"
#include "initials.hpp"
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
#include <definitive/settings_file.hpp>
#include <definitive/sound_settings.hpp>

namespace client {
struct SDLGuard {
    ~SDLGuard() { SDL_Quit(); }
};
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
    def::MenuCursor cursor{};
    def::Filter filter{}, hd_filter{def::Filter::Linear};
    def::FrameScale frame_scale{def::FrameScale::fit};
    std::array<def::Box, 10> rows{};
    std::vector<def::Color> rgba = std::vector<def::Color>(PRESENT_PIXELS);
    std::unique_ptr<Session> session;
    GameScene scene;
    XorArt xor_art;
    Backdrops backdrops;
    def::sdl::SceneRenderer sprites{display.renderer()};
    bool interpolate{}, hd{}, spatial{};
    std::vector<def::PackLayer> pack_layers;
    std::unique_ptr<def::PackCatalog> faithful_art;
    std::array<bool, DATA_MODE_COUNT> named_art{};
    std::set<std::uint64_t> loaded_clips;
    Input controls;
    TouchControls touch;
    Initials initials;

    bool entering_initials() const { return session->state.seq.high_score.pc == 2; }
    def::Box initials_box() {
        return initials.box(ui.safe(), def::fit_frame(ui.output(), 320, 240, 1.0, frame_scale),
                            session->state.seq.high_score.i);
    }
    static constexpr int pad_buttons = SDL_GAMEPAD_BUTTON_COUNT;
    double elapsed{};
    double presentation_seconds{};
    bool quit{}, menu{}, muted{}, dirty{true}, skip_delta{};

    explicit Window(const Options& options) : opt(options), persist(opt.frames == UINT64_MAX) {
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
        auto pack_dirs = opt.pack_dirs;
        const auto installed = def::sdl::base_path() / "hd";
        if (fs::is_regular_file(installed / "pack.json") &&
            std::ranges::none_of(pack_dirs, [&](const auto& dir) { return fs::equivalent(dir, installed); }))
            pack_dirs.insert(pack_dirs.begin(), installed);
        if (persist)
            touch.load(prefs / "touch-layout");
        spatial |= opt.stereo;
        interpolate |= opt.interpolate;
        if (opt.video)
            cfg.video_mode = int16_t(opt.video);
        session = std::make_unique<Session>(opt.data, cfg, (persist ? prefs : opt.data) / "DSCORES.DAV",
                                            audio.available());
        if (!pack_dirs.empty()) {
            faithful_art = std::make_unique<def::PackCatalog>(dave_pack(*session, true));
            for (const auto& path : pack_dirs) {
                pack_layers.push_back(def::load_pack(*faithful_art, path, def::sdl::read_pack_png));
                for (const auto& check : pack_layers.back().checks)
                    if (check.status == def::PackStatus::unknown || check.status == def::PackStatus::invalid)
                        SDL_Log("Pack item %s: %s", check.name.c_str(),
                                check.detail.empty() ? "unknown name" : check.detail.c_str());
            }
            constexpr std::string_view prefixes[]{"cga/", "ega/", "vga/"};
            for (const auto& [id, item] : faithful_art->items()) {
                if (!def::pack_replacement(pack_layers, id))
                    continue;
                for (unsigned mode = 0; mode < DATA_MODE_COUNT; ++mode)
                    named_art[mode] |= item.name.starts_with(prefixes[mode]);
            }
            session->pack_sounds(pack_layers);
            hd |= !opt.pack_dirs.empty();
        }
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
        controls.clear();
        touch.clear();
        initials.reset();
        skip_delta = true;
        audio.pause(true);
    }
    bool fullscreen() const { return SDL_GetWindowFlags(display.window()) & SDL_WINDOW_FULLSCREEN; }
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
            break;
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
            if (!display.fullscreen(display.window(), !fullscreen()))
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
            touch.project(ui.output());
            break;
        }
    }

    void key(SDL_KeyboardEvent e, int source) {
        auto k = e.scancode;
        if (k <= SDL_SCANCODE_UNKNOWN || k >= SDL_SCANCODE_COUNT)
            return;
        if (touch.editing()) {
            if (e.down && !e.repeat && k == SDL_SCANCODE_ESCAPE)
                touch.cancel_edit();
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
            if (!e.repeat) {
                touch.begin_edit();
                touch.project(ui.output());
            }
        } else if (menu) {
            if (k == SDL_SCANCODE_UP || k == SDL_SCANCODE_DOWN)
                cursor.step(int(rows.size()), k == SDL_SCANCODE_UP ? -1 : 1);
            else if (!e.repeat &&
                     (k == SDL_SCANCODE_RETURN || k == SDL_SCANCODE_KP_ENTER || k == SDL_SCANCODE_SPACE))
                choose(cursor.row);
            else if (!e.repeat && cursor.row == 1 && (k == SDL_SCANCODE_LEFT || k == SDL_SCANCODE_RIGHT))
                choose(1, k == SDL_SCANCODE_LEFT ? -1 : 1);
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
            initials.reset();
            return;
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
        if (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP)
            key(e.key, int(e.key.scancode));
        const int id = pads.route(e);
        if (e.type == SDL_EVENT_GAMEPAD_REMOVED && id >= 0)
            controls.disconnect(id);
        if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
            if (id < 0 || e.gbutton.button >= pad_buttons)
                return;
            if (!menu && entering_initials() && e.gbutton.down) {
                initials.pad(e.gbutton.button);
                return;
            }
            SDL_KeyboardEvent mapped{};
            mapped.scancode = button(e.gbutton.button);
            if (menu && e.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH)
                mapped.scancode = SDL_SCANCODE_RETURN;
            if (menu && e.gbutton.button == SDL_GAMEPAD_BUTTON_EAST)
                mapped.scancode = SDL_SCANCODE_ESCAPE;
            mapped.down = e.gbutton.down;
            key(mapped, SDL_SCANCODE_COUNT + id * pad_buttons + e.gbutton.button);
        }
        if (auto p = def::sdl::pointer(display.renderer(), e)) {
            if (!menu && entering_initials()) {
                if (p->phase == def::sdl::Phase::down)
                    initials.pointer(initials_box(), p->x, p->y);
                return;
            }
            touch.project(ui.output());
            const bool editor_consumed = touch.editing();
            touch.pointer(*p, menu);
            if (menu && !editor_consumed && !touch.editing() && p->phase == def::sdl::Phase::down) {
                if (auto i = def::first_hit(rows.size(), p->x, p->y, [&](size_t j) { return rows[j]; })) {
                    cursor.select(int(*i), int(rows.size()));
                    choose(cursor.row);
                }
            }
            if (touch.take_menu_request())
                toggle();
            if (touch.take_save_request() && persist && !touch.save(prefs / "touch-layout"))
                SDL_Log("Cannot save touch layout");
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

    void advance() {
        auto input = controls.sample(session->config);
        const bool naming = entering_initials();
        const auto key = naming && !input.key ? initials.next() : SDL_SCANCODE_UNKNOWN;
        if (key != SDL_SCANCODE_UNKNOWN) {
            keyboard keys{};
            SDL_KeyboardEvent press{};
            press.down = true;
            press.scancode = key;
            keyboard_event(&keys, &press);
            keyboard_sample(&keys, &session->config, &input);
        }
        if (!naming) touch.apply(input);
        if (session->state.seq.ending.pc && input.fire && !input.key) input.key = 0x3920;
        input.dos_seconds = persist ? seconds_today() : 0;
        {
            def::Measure timing(&stats, def::Phase::simulation);
            presentation_seconds += session->period();
            session->step(input, !muted, hd);
        }
        publish();
        pump(session->stereo(spatial));
        if (key != SDL_SCANCODE_UNKNOWN && session->out.key_taken) initials.consume();
        controls.consume(session->out);
        if (naming != entering_initials()) {
            initials.reset();
            touch.clear();
            if (entering_initials() && touch.visible()) initials.reveal();
        }
        save();
    }

    void publish() {
        scene.publish(*session);
        dirty |= session->out.n_draws > 0;
    }

    void options() {
        auto box = ui.safe();
        ui.fill(ui.output(), {0, 0, 0, 155});
        int h = std::max(1, std::min(box.h / 14, box.w / 10)), w = 7 * h;
        int x = box.x + (box.w - w) / 2, y = box.y + (box.h - 12 * h) / 2;
        ui.fill({x, y, w, 11 * h}, {22, 28, 40, 248}, h / 4);
        const char* scale_name = frame_scale == def::FrameScale::fit       ? "Fit"
                                 : frame_scale == def::FrameScale::integer ? "Integer"
                                                                           : "Stretch";
        ui.text({x, y, w, h}, "Options", h * 3 / 5, {250, 213, 94});
        const def::SoundSettings audio_settings{{.mute = muted}, spatial};
        const auto output_setting = def::sound_setting_row(def::SoundSetting::mute, audio_settings, audio.available());
        const auto stereo_setting = def::sound_setting_row(def::SoundSetting::spatial, audio_settings);
        std::array<std::string, 10> labels = {"Resume",
                                             "Filter   " + std::string(def::scaler(active_filter()).name),
                                             output_setting.label + "   " + output_setting.value,
                                             fullscreen() ? "Windowed" : "Fullscreen",
                                             interpolate ? "Interpolation   On" : "Interpolation   Off",
                                             !has_pack() ? "HD art   Not installed"
                                             : hd        ? "HD art   On"
                                                         : "HD art   Off",
                                             "Stereo   " + stereo_setting.value,
                                             std::string("Display scale   ") + scale_name,
                                             "Quit",
                                             "Touch controls"};
        for (int i = 0; i < int(rows.size()); ++i) {
            auto& row = rows[i];
            row = {x + h / 3, y + (i + 1) * h, w - 2 * (h / 3), h};
            if (i == cursor.row)
                ui.fill(row, {43, 91, 139}, h / 8);
            ui.text(row, labels[i], h / 2, {249, 251, 255});
        }
        ui.text({x, y + 11 * h, w, h}, "F2  Touch layout", h / 3, {173, 194, 214});
    }

    void bind_art(const def::SceneSample& sample) {
        for (const auto& obj : sample.objects) {
            if (obj.animation && loaded_clips.insert(obj.animation->clip).second) {
                if (const auto* clip = def::pack_replacement(pack_layers, obj.animation->clip))
                    if (!sprites.replace_clip(clip->binding, clip->width, clip->height, clip->frames))
                        throw std::runtime_error("Cannot bind pack animation " + clip->name);
            }
            if (sprites.contains(obj.asset))
                continue;
            const auto* base = faithful_art ? faithful_art->find(obj.asset) : nullptr;
            const auto art = base ? def::Sprite{base->frames.front(), base->width, base->height,
                                                 base->pivot_x, base->pivot_y}
                                  : GameScene::sprite(*session, obj.asset);
            sprites.bind(obj.asset, art);
            if (const auto* replacement = def::pack_replacement(pack_layers, obj.asset)) {
                if (!replacement->frames.empty() && !sprites.replace(obj.asset, replacement->frames.front()))
                    throw std::runtime_error("Cannot bind pack image " + replacement->name);
            }
        }
    }

    void animate_pack(def::SceneSample& sample) const {
        if (!hd || pack_layers.empty())
            return;
        const double seconds = presentation_seconds + elapsed;
        for (auto& obj : sample.objects)
            if (const auto* item = def::pack_replacement(pack_layers, obj.asset))
                if (const auto phase = def::pack_animation(*item, seconds, obj.id.slot))
                    obj.animation = *phase;
    }

    // Alternate art is selected after the indexed/XOR pass.
    static constexpr unsigned variant_shift = 48;
    static constexpr std::uint64_t variant_bit = std::uint64_t{1} << 54;
    void variant_tiles(def::SceneSample& sample) {
        if (pack_layers.empty())
            return;
        for (auto& obj : sample.objects) {
            const auto* item = def::pack_replacement(pack_layers, obj.asset);
            if (!item || item->tile_variants.empty())
                continue;
            const auto cell = scene.cell(obj.id.slot, session->screen.mode);
            if (!cell)
                continue;
            const auto selected = def::pack_tile_variant(*item, cell->column, cell->row, cell->neighbors);
            if (!selected)
                continue;
            const auto key = variant_bit | (std::uint64_t(*selected) << variant_shift) | obj.asset;
            if (!sprites.contains(key)) {
                const auto* base = faithful_art->find(obj.asset);
                sprites.bind(key, {base->frames.front(), item->width, item->height, item->pivot_x, item->pivot_y});
                if (!sprites.replace(key, item->tile_variants[*selected].image))
                    throw std::runtime_error("Cannot bind tile variant " + item->name);
            }
            obj.asset = key;
            obj.animation.reset();
        }
    }

    def::SceneSample pack_glows(const def::SceneSample& scene_sample) {
        def::SceneSample glows{scene_sample.epoch, scene_sample.camera};
        for (const auto& obj : scene_sample.objects) {
            const auto* item = def::pack_replacement(pack_layers, obj.asset);
            if (!item || !item->glow)
                continue;
            const auto& glow = *item->glow;
            const auto key = (std::uint64_t{1} << 53) | obj.asset;
            const int side = glow.image->width();
            if (!sprites.contains(key))
                sprites.bind(key, {glow.image, side, side, side / 2, side / 2});
            glows.objects.push_back({obj.id, key, {double(side), double(side)},
                {obj.position.x - item->pivot_x + glow.x, obj.position.y - item->pivot_y + glow.y}});
        }
        return glows;
    }

    void render_level(def::Box r, std::vector<def::InspectedPart>* inspection = nullptr) {
        const auto& p = session->screen;
        const auto& palette = p.palettes[p.mode];
        const auto line = [&](int y) { return int(std::round(y * r.h / 200.)); };
        auto draw = [&](const def::SceneSample& layer, int first, int end, bool bound = false) {
            if (layer.objects.empty())
                return;
            std::optional<def::SceneSample> decorated;
            if (!bound && hd && !pack_layers.empty()) {
                decorated = layer;
                animate_pack(*decorated);
            }
            const auto& picture = decorated ? *decorated : layer;
            if (!bound)
                bind_art(picture);
            const def::Box clip{r.x, r.y + line(first), r.w, line(end) - line(first)};
            sprites.draw_clipped(picture, r, {320, 200}, clip, active_filter(), hd, palette, inspection);
        };
        auto ren = display.renderer();
        const auto bg = palette[0];
        SDL_FRect area{float(r.x), float(r.y), float(r.w), float(r.h)};
        if (!SDL_SetRenderDrawColor(ren, bg.r, bg.g, bg.b, 255) || !SDL_RenderFillRect(ren, &area))
            throw std::runtime_error(SDL_GetError());
        auto world = scene.has_world() ? scene.sample(elapsed / session->period(), interpolate && scene.ready())
                                       : def::SceneSample{};
        if (hd && has_pack_art()) {
            const SDL_FRect field{area.x, area.y + line(16), area.w, float(line(166) - line(16))};
            const double range = (LEVEL_COLS - VIEW_COLUMNS) * 16.;
            const int level = scene.has_world() ? session->state.level.index + 1 : 0;
            backdrops.draw(ren, pack_layers, p.mode, level, world.camera.x / range, area, field);
        }
        draw(p.page.hud, 0, 200);
        if (scene.has_world()) {
            // CGA and EGA have even source shifts. Smooth motion retains subpixels.
            if (!interpolate && p.mode != DATA_MODE_VGA)
                for (auto& obj : world.objects)
                    obj.position.x = 2 * std::floor(obj.position.x / 2);
            animate_pack(world);
            bind_art(world);
            const auto first = inspection ? inspection->size() : 0;
            auto resolved = xor_art.prepare(*session, scene, world, sprites, hd && has_pack_art(), interpolate);
            if (hd)
                variant_tiles(resolved);
            // The player can overlap the upper border on a warp jump.
            const int top = p.player_visible && p.player_y < 16 ? (p.mode == DATA_MODE_CGA ? 14 : 13) : 16;
            draw(resolved, top, 166, true);
            if (hd && !pack_layers.empty()) {
                const auto glows = pack_glows(world);
                if (!glows.objects.empty())
                    sprites.draw_clipped(glows, r, {320, 200}, {r.x, r.y + line(16), r.w, line(166) - line(16)},
                                         active_filter(), false, palette);
            }
            if (inspection) {
                for (std::size_t i = first; i < inspection->size(); ++i) {
                    auto& part = (*inspection)[i];
                    const auto asset = world.objects[i - first].asset;
                    if (part.object.asset & variant_bit) {
                        part.object = world.objects[i - first];
                        part.source = "tile variant";
                    } else if (part.object.asset != asset) {
                        part.object = world.objects[i - first];
                        part.source = part.object.id.slot == 1 ? "indexed mask" :
                                      part.object.id.slot >= 100 ? "restored tile" : "indexed XOR";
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
        if (hd && has_pack_art() && p.page.window) {
            const auto column = [&](int x) { return int(std::round(x * r.w / 320.)); };
            const int x = column(p.win_x1 * 8), y = line(p.win_y1 * 8);
            const SDL_FRect bounds{float(r.x + x), float(r.y + y), float(column((p.win_x2 + 1) * 8) - x),
                                   float(line((p.win_y2 + 1) * 8) - y)};
            backdrops.panel(ren, pack_layers, p.mode, bounds);
        }
        draw(p.page.overlay, 0, 200);
    }
    def::Box draw_picture(def::Box area) {
        const bool enhanced = (interpolate && scene.ready()) || (hd && has_pack_art());
        if (dirty && !enhanced) {
            session->colors(rgba);
            picture.upload(PRESENT_WIDTH, PRESENT_HEIGHT, rgba, def::scaler(filter));
            dirty = false;
        }
        auto r = def::fit_frame(area, 320, 240, 1.0, frame_scale);
        SDL_FRect dst{float(r.x), float(r.y), float(r.w), float(r.h)};
        auto ren = display.renderer();
        if (!SDL_SetRenderDrawColor(ren, 0, 0, 0, 255) || !SDL_RenderClear(ren))
            throw std::runtime_error(SDL_GetError());
        if (enhanced)
            render_level(r);
        else if (!SDL_RenderTexture(ren, picture.get(), nullptr, &dst))
            throw std::runtime_error(SDL_GetError());
        return r;
    }

    bool done() const { return quit || session->out.quit_requested || session->steps >= opt.frames; }
    void frame(uint64_t delta) {
        if (life.take_resume())
            skip_delta = true;
        if (!menu && !skip_delta)
            elapsed += std::min(0.25, delta / 1.0e9);
        skip_delta = false;
        while (!menu && !done() && elapsed >= session->period()) {
            elapsed -= session->period();
            advance();
        }
        audio.report(stats);
        def::Measure timing(&stats, def::Phase::render);
        ui.update();
        auto area = ui.output();
        if (area.w <= 0 || area.h <= 0)
            return;
        draw_picture(area);
        if (menu)
            options();
        if (!menu && entering_initials()) {
            if (initials.visible()) initials.draw(ui, initials_box());
        } else if (touch.visible() && (!menu || touch.editing())) {
            touch.project(area);
            touch.draw(ui);
        }
        if (stats.overlay)
            ui.debug(stats);
        if (!display.present())
            throw std::runtime_error(SDL_GetError());
    }
};
} // namespace client
