#include "scene.hpp"
#include <stdexcept>

namespace {
uint64_t key(unsigned mode, int id, int mask = -1) {
    return (uint64_t(mask + 1) << 32) | (uint64_t(mode) << 16) | uint16_t(id);
}
constexpr double explosion_life = 110.;
constexpr double explosion_cycle_ticks = 4. * 13.;
} // namespace

uint64_t GameScene::explosion_clip(unsigned mode) {
    if (mode >= DATA_MODE_COUNT)
        throw std::invalid_argument("invalid explosion display mode");
    return (uint64_t{1} << 63) | mode;
}

std::optional<GameScene::TileCell> GameScene::cell(unsigned slot, unsigned mode) const {
    if (column_ < 0 || slot < 100 || slot >= 100 + LEVEL_ROWS * LEVEL_COLS)
        return std::nullopt;
    const int column = (slot - 100) % LEVEL_COLS, row = (slot - 100) / LEVEL_COLS;
    const auto at = [&](int x, int y) -> std::optional<std::uint64_t> {
        if (x < column_ || x >= column_ + VIEW_COLUMNS || y < 0 || y >= LEVEL_ROWS)
            return std::nullopt;
        return key(mode, tiles_[y][x]);
    };
    return TileCell{column, row, {at(column, row - 1), at(column + 1, row),
                                  at(column, row + 1), at(column - 1, row)}};
}

void GameScene::publish(const Session& s) {
    const auto& g = s.state;
    const auto& p = s.screen;
    const auto& seq = g.seq;
    const int previous = column_;
    const bool was_ready = ready_;
    bool change = false, cut = !world_;
    for (unsigned i = 0; i < s.out.n_draws; i++) {
        const auto& c = s.out.draws[i];
        if (c.op == DRAW_SET_VIDEO_MODE) {
            column_ = -1;
            cut = true;
        } else if (c.op == DRAW_LEVEL_VIEW) {
            cut |= level_ != c.a || column_ < 0 || std::abs(column_ - c.b) > 1;
            column_ = c.b;
            level_ = c.a;
            for (int y = 0; y < LEVEL_ROWS; ++y)
                for (int x = 0; x < VIEW_COLUMNS; ++x)
                    tiles_[y][column_ + x] = uint8_t(s.out.views[c.c][y][x]);
            change = true;
        } else if (c.op == DRAW_TILE && !p.page.window && column_ >= 0 && unsigned(c.a) < VIEW_COLUMNS &&
                   unsigned(c.b) < LEVEL_ROWS) {
            tiles_[c.b][column_ + c.a] = uint8_t(c.c);
            change = true;
        }
    }
    // Before the first transition wipe the world is still visible. The
    // input wait following a new view also runs inside the transition.
    const bool between = (seq.complete.pc > 1 || seq.warp.pc > 1) && !seq.wait_input.pc;
    world_ = column_ >= 0 && level_ == g.level.index && !between && !seq.ending.pc;
    ready_ = world_ && (g.mode == MODE_PLAY || g.mode == MODE_DEMO) &&
             !seq.menu.pc && !seq.panel.pc && !seq.high_score.pc && !seq.config.pc;
    if (!world_)
        return;
    cut |= ready_ != was_ready;
    if (cut)
        ++epoch_;
    if (change || cut) {
        background_.clear();
        // Keep the outgoing edge column while the camera crosses a tile.
        const int from = cut ? column_ : previous;
        for (int x = std::min(from, column_); x < std::max(from, column_) + VIEW_COLUMNS; x++)
            for (int y = 0; y < LEVEL_ROWS; y++)
                background_.push_back({{unsigned(100 + y * LEVEL_COLS + x), epoch_},
                                       key(p.mode, tiles_[y][x]),
                                       {16, 16},
                                       {x * 16., (y + 1) * 16.}});
    }
    std::vector<def::VisualObject> objects;
    auto add = [&](unsigned slot, int id, int x, int y, int mask = -1, bool spawned = false,
                   std::optional<def::AnimationPhase> animation = {}) {
        auto size = present_size(&p, id);
        if (!size.width || !size.height)
            return;
        auto& generation = generations_[slot];
        const auto* last = motion_.current().find({slot, generation});
        def::Point2 pos{double(x), double(y)};
        const bool jump = last && !def::within_motion_distance(last->position, pos, 16);
        if (cut || spawned || !last)
            ++generation;
        if (animation)
            animation->instance = generation;
        objects.push_back({{slot, generation}, key(p.mode, id, mask), size, pos, {}, jump,
                           std::move(animation)});
    };
    if (p.player_visible)
        add(1, p.player_image, p.player_x + column_ * 16, p.player_y, p.player_mask);
    const int offset = g.level.scroll_x * 16;
    for (int i = 0; i < MONSTER_COUNT; i++) {
        const auto& m = g.monsters[i];
        if (m.active == 1 && m.shown_frame >= 0)
            add(2 + i, present_sprite_id(&p, SPRITE_MONSTER, (level_ - 2) * 4 + m.shown_frame), m.x + offset,
                m.y);
    }
    for (int i = 0; i < SHOT_COUNT; i++) {
        const auto& b = g.shots[i];
        if (b.active != 1)
            continue;
        const bool player = b.kind == SHOT_KIND_DAVE;
        const int set = player ? (b.dir == SHOT_LEFT ? SPRITE_SHOT_B0 : SPRITE_SHOT_B1)
                               : (b.dir == SHOT_LEFT ? SPRITE_SHOT_LEFT : SPRITE_SHOT_RIGHT);
        add(shots + i, present_sprite_id(&p, set, player ? 0 : b.frame), b.x + offset, b.y, -1,
            s.out.spawned_shots & (1u << i));
    }
    for (int i = 0; i < EXPLOSION_COUNT; i++) {
        const auto& e = g.explosions[i];
        if (e.active == 1)
            add(bursts + i, present_sprite_id(&p, SPRITE_EXPLOSION, e.frame), e.x + offset, e.y, -1,
                s.out.spawned_explosions & (1u << i),
                def::AnimationPhase{explosion_clip(p.mode), (explosion_life - e.life) / explosion_cycle_ticks,
                                    0, 0, def::Playback::Hold});
    }
    time_ = s.steps;
    motion_.publish({epoch_, {column_ * 16., 0}, std::move(objects)}, double(time_), 1, [&](const auto& obj) {
        if (obj.id.slot == 1) {
            if (g.dave.state & DAVE_WALK)
                return 3.;
            if (g.dave.state & (DAVE_JUMP | DAVE_CLIMB))
                return 2.;
            return 1.;
        }
        if (obj.id.slot < shots)
            return 5.;
        return obj.id.slot < bursts ? 1. : 0.;
    });
}

def::SceneSample GameScene::sample(double fraction, bool interpolate) const {
    if (!world_)
        throw std::logic_error("No level scene");
    const auto& now = motion_.current();
    auto result = interpolate ? motion_.sample(double(time_) + def::sample_alpha(fraction),
                                               def::sample_alpha(fraction))
                              : def::sample_scene(now, now, 1);
    result.objects.insert(result.objects.begin(), background_.begin(), background_.end());
    return result;
}

def::Sprite GameScene::sprite(const Session& s, uint64_t asset) {
    if (PageArt::owns(asset))
        return PageArt::sprite(s.screen, asset);
    unsigned mode = uint16_t(asset >> 16), id = uint16_t(asset);
    int mask = int(asset >> 32) - 1;
    const auto& meta = s.screen.images.at(mode).at(id);
    const auto* image = s.art().find(key(mode, id));
    const auto* stencil = mask >= 0 ? s.art().find(key(mode, mask)) : nullptr;
    if (!image || (mask >= 0 && !stencil))
        throw std::runtime_error("Missing scene art");
    auto palette = s.screen.palettes[mode];
    if (!stencil && meta.kind == DATA_IMAGE_SPRITE)
        palette[0].a = 0;
    // An RGB replacement under a native player has no palette bits to
    // preserve. Keep the jetpack's painted pixels even on partial masks.
    if (stencil && mode == DATA_MODE_VGA && stencil->pixels.size() == image->pixels.size()) {
        auto cutout = *stencil;
        for (std::size_t i = 0; i < cutout.pixels.size(); ++i)
            cutout.pixels[i] = cutout.pixels[i] == 255 && !image->pixels[i];
        return def::indexed_sprite(*image, meta.width, meta.height, palette, &cutout);
    }
    return def::indexed_sprite(*image, meta.width, meta.height, palette, stencil);
}
