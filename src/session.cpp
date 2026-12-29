#include "session.hpp"
#include <cstdio>
#include <definitive/settings_file.hpp>
#include <stdexcept>

namespace {
std::string resource(const fs::path& path) {
    auto result = def::read_text_file(path, 1024 * 1024);
    if (result.status != def::TextReadStatus::Loaded)
        throw std::runtime_error("Cannot read " + path.string() +
                                 ". Use --data-dir with your original files.");
    return std::move(result.text);
}
const uint8_t* bytes(const std::string& data) { return reinterpret_cast<const uint8_t*>(data.data()); }
} // namespace

Assets::Assets(const fs::path& dir) {
    const auto exe = resource(dir / "DAVE.EXE"), ega = resource(dir / "EGADAVE.DAV");
    char error[1024]{};
    if (!data_load_all(bytes(exe), exe.size(), bytes(ega), ega.size(), &data, error, sizeof error))
        throw std::runtime_error(error);
}

Session::Session(const fs::path& dir, settings cfg, const fs::path& scores, bool render_pcm)
    : assets(dir), logical(sound_create(&assets.data.presentation.sounds, rate), sound_destroy),
      speaker(render_pcm ? sound_create(&assets.data.presentation.sounds, rate) : nullptr, sound_destroy),
      config(cfg) {
    if (!logical || (render_pcm && !speaker) ||
        !present_init(&screen, &assets.data.presentation, &assets.data.constants,
                      unsigned(cfg.video_mode - 1)))
        throw std::runtime_error("Native presentation initialization failed");
    auto saved = def::read_text_file(scores, sizeof state.score_file);
    if (scores != dir / "DSCORES.DAV" && saved.status != def::TextReadStatus::Missing &&
        (saved.status != def::TextReadStatus::Loaded || saved.text.size() != sizeof state.score_file))
        throw std::runtime_error("Cannot load saved scores safely. Check " + scores.string());
    if (saved.status == def::TextReadStatus::Missing && scores != dir / "DSCORES.DAV")
        saved = def::read_text_file(dir / "DSCORES.DAV", sizeof state.score_file);
    game_init(&state, &assets.data.game,
              saved.text.size() == sizeof state.score_file ? bytes(saved.text) : nullptr, &out);
    consume();
}

void Session::consume() {
    unsigned failed = 0;
    if (!present_frame(&screen, &out, &failed))
        throw std::runtime_error("Invalid draw " + std::to_string(failed) + " at retrace " +
                                 std::to_string(steps));
    for (auto player : {logical.get(), speaker.get()}) {
        if (!player)
            continue;
        sound_set_enabled(player, config.sound_enabled);
        sound_apply(player, &out);
    }
}

std::span<const int16_t> Session::step(frame_input input) {
    const double seconds = period(); // F2 can switch video mode inside this step.
    input.settings = &config;
    input.sound_busy = sound_busy(logical.get()) != 0;
    game_step(&state, &assets.data.game, &input, &out);
    // U-R5: DOS leaves the title counter uninitialized. The first six
    // waits precede its first use. Seed only this initial title from the
    // observed boot phase, leaving subsequent entries to the native core.
    if (!steps && state.mode == MODE_TITLE && state.seq.attract.pc)
        state.seq.attract.j = screen.mode == DATA_MODE_EGA ? 0 : 2;
    const auto elapsed = out.retraces + out.idle_retraces;
    steps += elapsed;
    consume();
    if (!elapsed)
        return {};
    // WaitSound uses the unrounded headless timeline even with no audio device.
    sound_advance(logical.get(), seconds);
    if (!speaker)
        return {};
    fraction += rate * seconds;
    const auto frames = size_t(fraction);
    fraction -= double(frames);
    if (frames > pcm.size() || sound_render(speaker.get(), pcm.data(), frames) != frames)
        throw std::runtime_error("Invalid PCM block size");
    return std::span(pcm).first(frames);
}

void Session::colors(std::span<def::Color> destination) const {
    std::array<def::Color, 256> palette{};
    const auto& source = *present_palette(&screen);
    for (size_t i = 0; i < palette.size(); ++i) {
        const auto& rgb = source.rgb[i];
        palette[i] = {rgb[0], rgb[1], rgb[2]};
    }
    def::resolve_indexed(screen.pixels, palette, destination);
}

void Session::finish(const Options& opt) const {
    if (!opt.dump.empty() &&
        def::write_text_file_atomic(opt.dump,
                                    {reinterpret_cast<const char*>(screen.pixels), sizeof screen.pixels})
                .status != def::TextWriteStatus::Written)
        throw std::runtime_error("Cannot write frame");
    std::printf("Retraces %llu, mode %u, level %d, position %d,%d\n", static_cast<unsigned long long>(steps),
                screen.mode + 1, state.level.index + 1, state.dave.x, state.dave.y);
}
