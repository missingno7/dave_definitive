#pragma once
#include <array>
#include <definitive/indexed.hpp>
#include <filesystem>
#include <memory>
#include <span>

#include "present.h"
#include "simulation.hpp"

namespace fs = std::filesystem;
struct Options {
    fs::path data, dump, hd_dir;
    uint64_t frames = UINT64_MAX;
    int video = 0;
    bool headless = false, interpolate = false, stereo = false;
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
    using Player = std::unique_ptr<sound_player, decltype(&sound_destroy)>;
    Player speaker;
    def::IndexedCatalog art_;
    static constexpr size_t capacity = 802;
    std::array<int16_t, capacity> pcm{};
    std::array<sound_source, capacity> sources{};
    std::array<def::Stereo, capacity> output{};
    size_t produced{};
    double fraction = 0;
    void consume();

public:
    static constexpr int rate = 48000;
    present screen{};
    const def::IndexedCatalog& art() const { return art_; }
    Session(const fs::path& data, settings cfg, const fs::path& scores, bool render_pcm);
    std::span<const int16_t> step(frame_input input);
    std::span<const def::Stereo> stereo(bool spatial);
    void colors(std::span<def::Color> destination) const;
    void finish(const Options&) const;
};
int play(const Options&);
