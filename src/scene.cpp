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

// A tile copy cancels any XOR pixels at the same position. When the game
// later erases that actor by XOR, the covered part remains until the next
// tile write. Recover the stamps at copy time from the previous publication
// and the ordered commands. Do not sample the finished framebuffer.
void GameScene::tile_overlaps(const Session& s) {
    const auto& p = s.screen;
    struct Stamp {
        uint64_t asset;
        int x, y;
        bool operator==(const Stamp&) const = default;
    };
    std::vector<Stamp> live;
    std::optional<Stamp> player;
    if (world_) {
        const auto& prev = motion_.current();
        for (const auto& actor : prev.objects()) {
            const Stamp item{actor.asset, int(actor.position.x - prev.camera().x), int(actor.position.y)};
            if (actor.id.slot == 1) player = item;
            else live.push_back(item);
        }
    }
    const int shift_mask = present_shift_mask(p.mode);
    const auto aligned = [&](int x) { return shift_mask ? x & ~(shift_mask | 1) : x; };
    const auto mask_for = [&](const Stamp& pose) {
        return s.art().find(key(p.mode, int(pose.asset >> 32) - 1 + (pose.x & shift_mask) / 2));
    };
    auto hidden = [&](const Stamp& pose) {
        const auto* mask = mask_for(pose);
        if (!mask) throw std::runtime_error("Missing native player mask");
        std::vector<uint8_t> covered;
        const int px = aligned(pose.x);
        const int w = mask->width, h = mask->height;
        for (const auto& actor : live) {
            const int bias = actor.x & shift_mask;
            const auto* art = s.art().find(actor.asset + bias / 2);
            const int dx = aligned(actor.x) - px;
            const int dy = actor.y - pose.y;
            if (!art || dx >= w || dy >= h || dx + art->width <= 0 || dy + art->height <= 0) continue;
            if (covered.empty()) covered.resize(w * h);
            def::stamp({covered, w, h}, dx, dy, *art, def::IndexBlend::Xor);
        }
        for (size_t i = 0; i < covered.size(); ++i)
            covered[i] &= ~mask->pixels[i];
        return covered;
    };
    int column = column_;
    for (unsigned i = 0; i < s.out.n_draws; ++i) {
        const auto& c = s.out.draws[i];
        if (c.op == DRAW_SET_VIDEO_MODE || c.op == DRAW_LEVEL_VIEW) {
            player.reset();
            live.clear();
            overlaps_.clear();
            covered_.clear();
            repainted_.clear();
            column = c.op == DRAW_LEVEL_VIEW ? c.b : -1;
            if (column >= 0)
                for (int y = 0; y < LEVEL_ROWS; ++y)
                    for (int x = 0; x < VIEW_COLUMNS; ++x)
                        tiles_[y][column + x] = uint8_t(s.out.views[c.c][y][x]);
        } else if (c.op == DRAW_ERASE_DAVE) {
            // Even a clipped VGA pose saves background. A tile that
            // animated underneath it can retain bits from the prior frame.
            for (const auto& change : p.tile_changes) {
                if (change.draw != i || column < 0) continue;
                const int y = change.pixel / PRESENT_WIDTH, x = change.pixel % PRESENT_WIDTH;
                if (y < 16 || y >= 166) continue;
                const int row = y / 16 - 1, col = column + x / 16;
                const auto* base = s.art().find(key(p.mode, tiles_[row][col]));
                if (!base) throw std::runtime_error("Missing native background");
                auto& tile = overlaps_.try_emplace(100 + row * LEVEL_COLS + col, *base).first->second;
                tile.pixels[(y % 16) * 16 + x % 16] ^= change.delta;
            }
            // The previous pose concealed parts of any XOR actors
            // already present. Restore their saved bits, even if a shot
            // or explosion changed before this erase.
            if (player && column >= 0) {
                auto now = hidden(*player);
                if (now != covered_) {
                    const auto* mask = mask_for(*player);
                    const int px = aligned(player->x);
                    for (int j = 0; j < mask->width * mask->height; ++j) {
                        const int delta = (now.empty() ? 0 : now[j]) ^ (covered_.empty() ? 0 : covered_.at(j));
                        const int x = px + j % mask->width, y = player->y + j / mask->width;
                        if (!delta || x < 0 || x >= 320 || y < 16 || y >= 166) continue;
                        const int col = column + x / 16, row = y / 16 - 1;
                        const auto* base = s.art().find(key(p.mode, tiles_[row][col]));
                        if (!base) throw std::runtime_error("Missing native background");
                        auto& cell = overlaps_.try_emplace(100 + row * LEVEL_COLS + col, *base).first->second;
                        cell.pixels[(y % 16) * 16 + x % 16] ^= delta;
                    }
                }
            }
            player.reset();
            covered_.clear();
            repainted_.clear();
        } else if (column >= 0 && c.op == DRAW_DAVE && p.player_visible &&
                   c.a == p.player_x && c.b == p.player_y) {
            player = Stamp{key(p.mode, p.player_image, p.player_mask), c.a, c.b};
            covered_ = hidden(*player);
            repainted_.clear();
        } else if (column >= 0 && c.op == DRAW_XOR_SPRITE && c.c < SPRITE_STATUS) {
            const Stamp stamp{key(p.mode, present_sprite_id(&p, c.c, c.d)), c.a, c.b};
            if (!std::erase(live, stamp)) live.push_back(stamp);
        } else if (column >= 0 && c.op == DRAW_TILE && !p.page.window &&
                   unsigned(c.a) < VIEW_COLUMNS && unsigned(c.b) < LEVEL_ROWS) {
            const unsigned slot = 100 + c.b * LEVEL_COLS + column + c.a;
            auto old = overlaps_.extract(slot);
            const auto* tile = s.art().find(key(p.mode, uint8_t(c.c)));
            if (!tile || tile->width != 16 || tile->height != 16)
                throw std::runtime_error("Invalid native background tile");
            for (const auto& sprite : live) {
                const auto* art = s.art().find(sprite.asset + (sprite.x & shift_mask) / 2);
                const int dx = aligned(sprite.x) - 16 * c.a;
                const int dy = sprite.y - 16 * (1 + c.b);
                if (!art || dx >= 16 || dy >= 16 || dx + art->width <= 0 || dy + art->height <= 0)
                    continue;
                auto& cell = overlaps_.try_emplace(slot, *tile).first->second;
                def::stamp({cell.pixels, 16, 16}, dx, dy, *art, def::IndexBlend::Xor);
            }
            // If the tile changes before the previous player pose is
            // erased, RestoreUnder keeps the old tile under opaque bits.
            if (player) {
                const auto* mask = mask_for(*player);
                const int dx = aligned(player->x) - 16 * c.a;
                const int dy = player->y - 16 * (1 + c.b);
                if (mask && dx < 16 && dy < 16 && dx + mask->width > 0 && dy + mask->height > 0) {
                    const auto* prior = old.empty() ? s.art().find(key(p.mode, tiles_[c.b][column + c.a]))
                                                    : &old.mapped();
                    if (!prior || prior->pixels.size() != tile->pixels.size())
                        throw std::runtime_error("Missing native tile before player restore");
                    auto& cell = overlaps_.try_emplace(slot, *tile).first->second;
                    const auto* pose = s.art().find(uint32_t(player->asset) + (player->x & shift_mask) / 2);
                    if (!pose || pose->pixels.size() != mask->pixels.size())
                        throw std::runtime_error("Missing native player pose");
                    if (repainted_.empty()) {
                        repainted_ = covered_;
                        repainted_.resize(mask->pixels.size());
                    }
                    for (int y = std::max(0, dy); y < std::min(16, dy + mask->height); ++y)
                        for (int x = std::max(0, dx); x < std::min(16, dx + mask->width); ++x) {
                            const int at = 16 * y + x;
                            const auto bits = mask->at(x - dx, y - dy);
                            // A tile copy wins until Dave moves. The subsequent
                            // erase still restores the original saved bits.
                            const int local = (y - dy) * mask->width + x - dx;
                            const auto pixel = cell.pixels[at];
                            repainted_[local] = pixel ^ ((pixel & bits) | pose->pixels[local]);
                            cell.pixels[at] = (pixel & bits) | (prior->pixels[at] & ~bits);
                        }
                }
            }
            if (auto it = overlaps_.find(slot); it != overlaps_.end() && it->second.pixels == tile->pixels)
                overlaps_.erase(it);
            // A second erase can follow this tile in the same retrace.
            tiles_[c.b][column + c.a] = uint8_t(c.c);
        }
    }
}

void GameScene::publish(const Session& s) {
    const auto& g = s.state;
    const auto& p = s.screen;
    const auto& seq = g.seq;
    for (unsigned i = 0; i < s.out.n_draws; ++i) {
        const auto op = s.out.draws[i].op;
        if (op == DRAW_SET_VIDEO_MODE || op == DRAW_LEVEL_VIEW || op == DRAW_TILE ||
            op == DRAW_DAVE || op == DRAW_ERASE_DAVE) {
            tile_overlaps(s);
            break;
        }
    }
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
            change = true;
        } else if (c.op == DRAW_TILE && !p.page.window && column_ >= 0 && unsigned(c.a) < VIEW_COLUMNS &&
                   unsigned(c.b) < LEVEL_ROWS) {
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
