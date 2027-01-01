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
public:
    static constexpr unsigned shots = 2 + MONSTER_COUNT, bursts = shots + SHOT_COUNT;

private:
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
    struct TileCell {
        int column, row;
        std::array<std::optional<std::uint64_t>, 4> neighbors;
    };
    std::optional<TileCell> cell(unsigned slot, unsigned mode) const;
    bool ready() const { return ready_; }
    bool has_world() const { return world_; }
    static uint64_t explosion_clip(unsigned mode);
    void publish(const Session&);
    def::SceneSample sample(double fraction, bool interpolate) const;
    static def::Sprite sprite(const Session&, uint64_t asset);
};
