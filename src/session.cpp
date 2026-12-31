#include "session.hpp"
#include "pack.hpp"
#include <cstdio>
#include <cstdlib>
#include <definitive/settings_file.hpp>
#include <definitive/bytes.hpp>
#include <definitive/spatial.hpp>
#include <stdexcept>

namespace {
std::string resource(const fs::path& path) {
    auto result = def::read_text_file(path, 1024 * 1024);
    if (result.status != def::TextReadStatus::Loaded)
        throw std::runtime_error("Dave Definitive needs two files from the original DOS game.\n\n"
                                 "Copy DAVE.EXE and EGADAVE.DAV into this folder and start again.\n" +
                                 std::string(reinterpret_cast<const char*>(path.parent_path().u8string().c_str())) +
                                 "\n\nCannot read " + path.filename().string() +
                                 ". You can also use --data-dir to select another folder.");
    return std::move(result.text);
}
const uint8_t* bytes(const std::string& data) { return reinterpret_cast<const uint8_t*>(data.data()); }
} // namespace

Assets::Assets(const fs::path& dir, const fs::path& path) {
    constexpr auto size = sizeof(game::score_file);
    if (!path.empty()) {
        auto saved = def::read_text_file(path, size);
        if (path != dir / "DSCORES.DAV" && saved.status != def::TextReadStatus::Missing &&
            (saved.status != def::TextReadStatus::Loaded || saved.text.size() != size))
            throw std::runtime_error("Cannot load saved scores safely. Check " + path.string());
        if (saved.status == def::TextReadStatus::Missing && path != dir / "DSCORES.DAV")
            saved = def::read_text_file(dir / "DSCORES.DAV", size);
        if (saved.text.size() == size)
            scores = std::move(saved.text);
    }
    const auto exe = resource(dir / "DAVE.EXE"), ega = resource(dir / "EGADAVE.DAV");
    char error[1024]{};
    if (!data_load_all(bytes(exe), exe.size(), bytes(ega), ega.size(), &data, error, sizeof error))
        throw std::runtime_error(error);
}

Session::Session(const fs::path& dir, settings cfg, const fs::path& path, bool render_pcm)
    : Assets(dir, path),
      Simulation(data.game, data.presentation.sounds, cfg, scores.empty() ? nullptr : bytes(scores)),
      speaker(render_pcm ? sound_create(&data.presentation.sounds, rate) : nullptr, sound_destroy),
      art_(import_art(data.presentation)) {
    if ((render_pcm && !speaker) ||
        !present_init(&screen, &data.presentation, &data.constants, unsigned(cfg.video_mode - 1), &art_))
        throw std::runtime_error("Native presentation initialization failed");
    // tiles.asm indexes VgaRowOfs with a byte-sized Y. Beyond the 200
    // normal rows, the original uses the next 56 words as offsets too.
    // Decode the bounded lookup once from the same revision as the art.
    const def::ByteView exe{data.unpacked_exe, data.unpacked_exe_size};
    const auto word = [&](std::size_t offset) {
        const auto bytes = def::checked_span(exe, offset, 2);
        return uint16_t(bytes[0] | (unsigned(bytes[1]) << 8));
    };
    const auto rows = 16u * word(8) + 0x7e5a + 2 * PRESENT_HEIGHT * sizeof(uint16_t);
    for (unsigned y = 0; y < screen.vga_save_rows.size(); ++y) {
        screen.vga_save_rows[y] = word(rows + 2 * y);
        if (y < PRESENT_HEIGHT && screen.vga_save_rows[y] != y * PRESENT_WIDTH)
            throw std::runtime_error("Unrecognized VGA background row table");
    }
    // All indexed art now lives in the catalog. Keep the borrowed speaker bank alive.
    const auto bank = data.presentation.sounds;
    data.presentation.sounds = {};
    data_presentation_free(&data.presentation);
    data.presentation.sounds = bank;
    std::free(data.unpacked_exe);
    data.unpacked_exe = nullptr;
    data.unpacked_exe_size = 0;
    consume();
}

void Session::consume() {
    unsigned failed = 0;
    if (!present_frame(&screen, &out, &failed))
        throw std::runtime_error("Invalid draw " + std::to_string(failed) + " at retrace " +
                                 std::to_string(steps));
    if (speaker) {
        if (def::PackUsage::active())
            for (const auto cue : std::span(out.sounds).first(out.n_sounds))
                if (cue > 0) def::PackUsage::record(sound_binding(unsigned(cue)), def::PackUse::requested);
        sound_set_enabled(speaker.get(), config.sound_enabled);
        sound_apply(speaker.get(), &out);
    }
}

void Session::pack_sounds(std::span<const def::PackLayer> layers) {
    has_replacement_sounds = false;
    for (unsigned id = 1; id < replacement_sounds.size(); ++id) {
        const auto* item = def::pack_replacement(layers, sound_binding(id));
        replacement_sounds[id] = item ? &item->sound : nullptr;
        has_replacement_sounds |= item != nullptr;
    }
}

std::span<const int16_t> Session::step(frame_input input, bool audible, bool use_pack) {
    const auto period_units = 1000 * (retrace_units / retrace_millihertz()); // F2 can change the video mode.
    advance(input);
    consume();
    produced = 0;
    if (!(out.retraces + out.idle_retraces) || !speaker)
        return {};
    const auto from = audio_clock_.target();
    const auto frames = size_t(audio_clock_.advance_units(period_units) - from);
    if (!audible) {
        sound_skip_frames(speaker.get(), frames);
        return {};
    }
    if (frames > pcm.size())
        throw std::runtime_error("Invalid PCM block size");
    const sound_sample_override replace_sample = [](void* context, unsigned id, uint64_t frame, int16_t* sample) {
        const auto* cue = static_cast<Session*>(context)->replacement_sounds.at(id);
        if (frame == 0) def::PackUsage::record(sound_binding(id), def::PackUse::played);
        if (!cue)
            return 0;
        const auto index = frame * cue->rate / rate;
        *sample = index < cue->pcm.size() ? cue->pcm[index] : 0;
        return 1;
    };
    const sound_sample_override audit_sample = [](void*, unsigned id, uint64_t frame, int16_t*) {
        if (frame == 0) def::PackUsage::record(sound_binding(id), def::PackUse::played);
        return 0;
    };
    sound_set_sample_override(speaker.get(), use_pack && has_replacement_sounds ? replace_sample :
        def::PackUsage::active() ? audit_sample : nullptr, this);
    if (sound_render_located(speaker.get(), pcm.data(), sources.data(), frames) != frames)
        throw std::runtime_error("Invalid PCM block size");
    produced = frames;
    return std::span(pcm).first(produced);
}

std::span<const def::Stereo> Session::stereo(bool spatial) {
    auto block = std::span(output).first(produced);
    def::stereo_pcm(std::span(pcm).first(produced), block, [&](size_t i) {
        const auto& source = sources[i];
        return spatial && source.positioned ? def::screen_balance(source.x, 0, PRESENT_WIDTH)
                                            : def::StereoBalance{};
    });
    return block;
}

void Session::colors(std::span<def::Color> destination) const {
    def::resolve_indexed(screen.pixels, screen.palettes[screen.mode], destination);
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
