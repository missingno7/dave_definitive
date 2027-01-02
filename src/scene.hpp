#pragma once
#include "session.hpp"
#include <definitive/media.hpp>
#include <definitive/motion.hpp>

// Project the displayed level, not the live collision map. During scrolling
// the game has already changed view-relative coordinates before the retrace.
class GameScene {
    def::SceneMotion motion_;
    std::vector<def::PresentedObject> background_;
    uint16_t tiles_[LEVEL_ROWS][LEVEL_COLS]{}; // image numbers
public:
    static constexpr unsigned shots = 2 + MONSTER_COUNT, bursts = shots + SHOT_COUNT;

private:
    std::array<uint64_t, bursts + EXPLOSION_COUNT> generations_{};
    uint64_t epoch_{}, time_{};
    int column_ = -1, level_ = -1;
    bool ready_{}, world_{};

public:

    struct TileCell {
        int column, row;
        std::array<std::optional<std::uint64_t>, 4> neighbors;
    };
    std::optional<TileCell> cell(unsigned slot, unsigned mode) const;
    // The image of the tile on the screen, or nothing outside the view.
    std::optional<int> tile(int column, int row) const {
        if (!world_ || column < column_ || column >= column_ + VIEW_COLUMNS || row < 0 || row >= LEVEL_ROWS) return std::nullopt;
        return tiles_[row][column];
    }
    static std::uint64_t tile_key(unsigned mode, int id);
    bool ready() const { return ready_; }
    bool has_world() const { return world_; }
    static uint64_t explosion_clip(unsigned mode);
    void publish(const Session&);
    def::SceneSample sample(double fraction, bool interpolate) const;
    static def::Sprite sprite(const Session&, uint64_t asset);
};
