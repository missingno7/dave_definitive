#include "window.hpp"
#include <definitive/sound_emitter.hpp>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
void snapshot(std::ostream& log, std::ostream& pixels, const game& state, const present& screen,
              std::uint64_t retrace) {
    log << "T " << retrace;
    for (int field : {int(state.mode), int(state.score), int(state.lives), int(state.level.index),
                      int(state.dave.x), int(state.dave.y), int(state.level.scroll_x), int(state.dave.state),
                      int(state.game_over), int(state.inv.has_gun), int(state.inv.got_trophy),
                      int(state.inv.has_jetpack), int(state.inv.jetpack_fuel), int(state.level.done),
                      int(state.dave.death_timer), int(state.dave.input_dir), int(state.dave.facing)})
        log << ' ' << field;
    log << '\n';
    pixels.write(reinterpret_cast<const char*>(screen.pixels), sizeof screen.pixels);
}
struct Trace {
    present screen;
    std::ostream& log;
    std::ostream& pixels;
    std::uint64_t base_retrace;
};
void observe(void* context, const game* state, const frame_output* output, std::uint16_t draw_begin,
             std::uint16_t sound_begin, std::uint8_t tick_completed) {
    auto& trace = *static_cast<Trace*>(context);
    for (unsigned i = draw_begin; i < output->n_draws; ++i)
        if (!present_apply(&trace.screen, &output->draws[i], output)) {
            const auto& cmd = output->draws[i];
            std::cerr << "Invalid draw at retrace " << trace.base_retrace << " level " << state->level.index + 1
                      << " op " << int(cmd.op) << " args " << cmd.a << "," << cmd.b << "," << cmd.c << "," << cmd.d << '\n';
            throw std::runtime_error("Invalid draw command in game-step observer");
        }
    if (tick_completed)
        snapshot(trace.log, trace.pixels, *state, trace.screen, trace.base_retrace);
    const auto tick = state->seq.tick_heads + (tick_completed ? 0u : 1u);
    for (unsigned i = sound_begin; i < output->n_sounds; ++i)
        if (output->sounds[i] >= 0)
            trace.log << "S " << tick << ' ' << output->sounds[i] << '\n';
}

void check_scene(client::Window& window, std::uint64_t& replacements) {
    auto& s = *window.session;
    window.scene.publish(s);
    window.render_level({0, 0, 320, 200});
    SDL_Rect rect{0, 0, 320, 200};
    const auto frame = def::sdl::read_pixels(window.display.renderer(), &rect);
    if (!frame || !SDL_ConvertPixels(320, 200, frame->format, frame->pixels, frame->pitch,
                                     SDL_PIXELFORMAT_RGBA32, window.rgba.data(), 320 * 4))
        throw std::runtime_error(SDL_GetError());
    const auto& p = s.screen;
    for (int i = 0; i < PRESENT_PIXELS; ++i) {
        if (window.rgba[i] != p.palettes[p.mode][p.pixels[i]]) {
            std::cerr << "Scene mismatch at retrace " << s.steps << " (" << i % 320 << ',' << i / 320
                      << "), level " << s.state.level.index + 1 << ", player " << s.state.dave.x << ","
                      << s.state.dave.y << ", expected index " << int(p.pixels[i]) << '\n';
            throw std::runtime_error("Scene differs from classic presentation");
        }
    }
    if (!window.opt.pack_dirs.empty()) {
        window.hd = true;
        window.interpolate = true;
        window.elapsed = s.period() * 0.5;
        std::vector<def::InspectedPart> parts;
        window.render_level({0, 0, 320, 200}, &parts);
        if (!def::PackUsage::active()) for (const auto& part : parts) {
            const auto& obj = part.object;
            const auto count = obj.animation && obj.animation->clip == GameScene::explosion_clip(s.screen.mode)
                                   ? 12 : 4;
            if ((part.source != "image" && part.source != "tile variant" && part.source != "clip") ||
                part.tex_width != 8 * obj.size.width || part.tex_height != 8 * obj.size.height ||
                (obj.animation && (part.source != "clip" || part.frames != count))) {
                const auto stem = PageArt::owns(obj.asset) ? PageArt::stem(obj.asset)
                                                           : std::to_string(std::uint16_t(obj.asset));
                std::cerr << "Missing HD asset " << stem << " at " << s.steps << ": " << part.source
                          << " " << part.reason << '\n';
                throw std::runtime_error("Incomplete campaign pack");
            }
        }
        replacements += parts.size();
        window.hd = window.interpolate = false;
        window.elapsed = 0;
    }
}
} // namespace

int main(int argc, char** argv) try {
    if (argc != 4 && argc != 5) return 2;
    std::ofstream log(argv[2]), pixels(argv[3], std::ios::binary);
    Options opt;
    opt.data = argv[1];
    if (argc == 5) opt.pack_dirs.emplace_back(argv[4]);
    const auto* report = std::getenv("DEF_PACK_USAGE");
    std::optional<def::PackUsage> usage;
    if (report) {
        usage.emplace();
        if (const auto* probe = std::getenv("DEF_PACK_PROBE")) opt.pack_dirs = {probe};
    }
    opt.frames = UINT32_MAX;
    def::sdl::Runtime runtime{SDL_INIT_VIDEO | SDL_INIT_AUDIO};
    client::Window window(opt);
    window.hd = false;
    std::uint64_t replacements = 0;
    auto& session = window.session;
    log << "P";
    for (auto c : session->screen.palettes[DATA_MODE_VGA])
        log << ' ' << int(c.r) << ' ' << int(c.g) << ' ' << int(c.b);
    log << '\n';
    Input keyboard;
    snapshot(log, pixels, session->state, session->screen, 0);
    int sample, previous = 0;
    constexpr SDL_Scancode map[] = {SDL_SCANCODE_SPACE, SDL_SCANCODE_RIGHT, SDL_SCANCODE_PAGEUP,
        SDL_SCANCODE_LEFT, SDL_SCANCODE_UP, SDL_SCANCODE_LALT, SDL_SCANCODE_LCTRL,
        SDL_SCANCODE_DOWN, SDL_SCANCODE_HOME, SDL_SCANCODE_END, SDL_SCANCODE_RETURN};
    const auto* catalog_report = std::getenv("DAVE_CATALOG_REPORT");
    std::optional<def::PackCatalog> catalog;
    std::optional<def::CatalogAudit> audit;
    std::optional<def::SceneSnapshot> previous_scene;
    if (catalog_report) {
        catalog.emplace(dave_pack(*session, true));
        audit.emplace(*catalog);
    }
    std::uint64_t retrace = 0;
    while (std::cin >> sample) {
        const int flags = sample & 0xffff, taps = sample >> 16;
        for (int i = 0; i < int(std::size(map)); ++i) if ((previous ^ flags) & (1 << i)) {
            SDL_KeyboardEvent event{};
            event.scancode = map[i];
            event.down = (flags & (1 << i)) != 0;
            keyboard.event(event, int(event.scancode));
        }
        previous = flags;
        for (int i = 0; i < int(std::size(map)); ++i) if (taps & (1 << i)) {
            SDL_KeyboardEvent event{};
            event.scancode = map[i];
            event.down = true;
            keyboard.event(event, int(event.scancode));
            event.down = false;
            keyboard.event(event, int(event.scancode));
        }
        // The DOS capture samples WaitVBL. Waiting for a speaker tone
        // advances audio, but it does not consume another keyboard sample.
        for (int idle = 0;; ++idle) {
            auto input = keyboard.sample(session->config);
            Trace trace{session->screen, log, pixels, retrace};
            session->observer = observe;
            session->observer_context = &trace;
            session->step(input, true, usage && !opt.pack_dirs.empty());
            session->observer = nullptr;
            session->observer_context = nullptr;
            keyboard.consume(session->out);
            check_scene(window, replacements);
            if (audit) {
                auto scene = dave_catalog_scene(*session, window.scene, *catalog);
                std::vector<def::SoundEmission> cues;
                for (unsigned i = 0; i < session->out.n_sounds; ++i) {
                    const auto cue = session->out.sounds[i];
                    if (cue < 0) continue;
                    def::SoundEmission event{sound_binding(cue)};
                    const auto slot = session->out.sources[i].visual_slot;
                    for (const auto* publication : {previous_scene ? &*previous_scene : nullptr, &scene}) {
                        if (!slot || !publication) continue;
                        const auto actor = std::ranges::find_if(publication->objects(), [slot](const auto& obj) {
                            return obj.id.slot == slot;
                        });
                        if (actor == publication->objects().end()) continue;
                        event.source = actor->id;
                        event.epoch = publication->epoch();
                        break;
                    }
                    cues.push_back(event);
                }
                audit->observe(scene, cues);
                previous_scene = std::move(scene);
            }
            for (int i = 0; session->steps > 1 && i < session->out.n_draws; ++i) {
                const auto& draw = session->out.draws[i];
                if (draw.op == DRAW_TEXT_CURSOR || draw.op == DRAW_TEXT_XOR || draw.op == DRAW_SET_DAVE_SPRITE)
                    continue;
                log << "D " << retrace << ' ' << int(draw.op) << ' ' << draw.a << ' ' << draw.b << ' '
                    << draw.c << ' ' << draw.d << '\n';
            }
            if (std::memcmp(trace.screen.pixels, session->screen.pixels, PRESENT_PIXELS) != 0)
                throw std::runtime_error("Observed presentation differs from the session framebuffer");
            if (session->out.scores_dirty) {
                log << "H";
                for (const auto& entry : session->state.score_file) {
                    const auto* bytes = reinterpret_cast<const unsigned char*>(&entry);
                    for (std::size_t i = 0; i < sizeof entry; ++i) log << ' ' << int(bytes[i]);
                }
                log << '\n';
            }
            if (session->out.retraces == 1) break;
            if (session->out.idle_retraces != 1 || idle >= 600)
                throw std::runtime_error("Expected a bounded sound wait before the next retrace");
        }
        log << "R " << session->state.seq.tick_heads + 1 << '\n';
        ++retrace;
    }
    std::cout << "Matched " << retrace << " scene readbacks against classic output\n";
    if (argc == 5) {
        if (!replacements) throw std::runtime_error("No HD draws");
        std::cout << "Checked " << replacements << " HD submissions during playback\n";
    }
    if (usage) usage->report(report, dave_pack(*session, true));
    if (audit) {
        std::ofstream details(std::string(catalog_report) + ".txt");
        if (const auto status = audit->report(details, fs::u8path(catalog_report))) return status;
    }
    return log && pixels ? 0 : 1;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
