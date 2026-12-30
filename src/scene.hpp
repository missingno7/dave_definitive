#pragma once
#include "session.hpp"
#include <unordered_map>
#include <definitive/media.hpp>
#include <definitive/motion.hpp>

// Project the displayed level, not the live collision map. During scrolling
// the game has already changed view-relative coordinates before the retrace.
class GameScene {
    def::SceneMotion motion_;
    std::vector<def::PresentedObject> background_;
    uint8_t tiles_[LEVEL_ROWS][LEVEL_COLS]{};
    static constexpr unsigned shots = 2 + MONSTER_COUNT, bursts = shots + SHOT_COUNT;
    std::array<uint64_t, bursts + EXPLOSION_COUNT> generations_{};
    uint64_t epoch_{}, time_{};
    int column_ = -1, level_ = -1;
    bool ready_{}, world_{};

    std::unordered_map<unsigned, def::IndexedBitmap> overlaps_;
    // Bits hidden when the pose was saved, and the current compensation
    // if later tile copies painted over part of that pose.
    std::vector<uint8_t> covered_, repainted_;
    void tile_overlaps(const Session&);

public:
    const auto& covered() const { return repainted_.empty() ? covered_ : repainted_; }
    const auto& overlaps() const { return overlaps_; }
    // Inspect the published view. Offscreen cells can still belong to an older level.
    enum class Join { None, Submerged, Left, Right, Both };
    Join join(unsigned slot) const {
        if (slot < 100 || slot >= 100 + LEVEL_ROWS * LEVEL_COLS)
            return Join::None;
        const int x = (slot - 100) % LEVEL_COLS, y = (slot - 100) / LEVEL_COLS;
        const int id = tiles_[y][x];
        auto water = [](int v) { return v >= 36 && v <= 40; };
        if (water(id) && y && water(tiles_[y - 1][x]))
            return Join::Submerged;
        if (id != 29)
            return Join::None;
        auto beam = [&](int col) {
            if (col < column_ || col >= column_ + VIEW_COLUMNS)
                return false;
            return tiles_[y][col] == 30 || tiles_[y][col] == 31;
        };
        bool left = beam(x - 1), right = beam(x + 1);
        return left ? (right ? Join::Both : Join::Left) : (right ? Join::Right : Join::None);
    }
    bool ready() const { return ready_; }
    bool has_world() const { return world_; }
    static uint64_t explosion_clip(unsigned mode);
    void publish(const Session&);
    def::SceneSample sample(double fraction, bool interpolate) const;
    static def::Sprite sprite(const Session&, uint64_t asset);
};
