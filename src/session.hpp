#pragma once
#include <array>
#include <definitive/clock.hpp>
#include <definitive/indexed.hpp>
#include <definitive/pack.hpp>
#include <filesystem>
#include <memory>
#include <numeric>
#include <span>

#include "present.h"
#include "simulation.hpp"

namespace fs = std::filesystem;
struct Options {
    fs::path data, dump, export_pack_dir, check_pack_dir;
    std::vector<fs::path> pack_dirs;
    uint64_t frames = UINT64_MAX;
    int video = 0;
    bool headless = false, interpolate = false, stereo = false, touch = false;
};

struct Assets {
    data_bundle data{};
    std::string scores;
    explicit Assets(const fs::path&, const fs::path& score_path = {});
    ~Assets() { data_bundle_free(&data); }
    Assets(const Assets&) = delete;
    Assets& operator=(const Assets&) = delete;
};

class Session : private Assets, public Simulation {
public:
    static constexpr int rate = 48000;

private:
    using Player = std::unique_ptr<sound_player, decltype(&sound_destroy)>;
    Player speaker;
    std::array<const def::PackSound*, DATA_SOUND_COUNT + 1> replacement_sounds{};
    bool has_replacement_sounds{};
    def::IndexedCatalog art_;
    static constexpr size_t capacity = 802;
    std::array<int16_t, capacity> pcm{};
    std::array<DefSoundOrigin, capacity> sources{};
    std::array<def::Stereo, capacity> output{};
    size_t produced{};
    static constexpr auto retrace_units = std::lcm(cga_ega_retrace_rate, vga_retrace_rate);
    def::Clock audio_clock_{rate, 1, retrace_units};

public:
    present screen{};
    const def::IndexedCatalog& art() const { return art_; }
    const resources& rules() const { return data.game; }
    const data_soundbank& sounds() const { return data.presentation.sounds; }
    Session(const fs::path& data, settings& cfg, const fs::path& scores, bool render_pcm);
    void pack_sounds(std::span<const def::PackLayer> layers);
    bool has_pack_audio() const { return has_replacement_sounds; }
    std::span<const int16_t> step(frame_input input, bool audible = true, bool use_pack = false);
    void apply_picture();
    std::span<const def::Stereo> stereo(bool spatial);
    void colors(std::span<def::Color> destination) const;
    void finish(const Options&) const;
};
int play(const Options&);
