#include "content_catalog.hpp"
#include "scene.hpp"
extern "C" {
#include "shots.h"
}

using namespace dave_content;

namespace {
def::ContentInstance player_content(const Session& s, Key asset, const def::PackCatalog& catalog,
                                    std::optional<def::AnimationPhase>& phase) {
    const auto& g = s.state;
    const auto state = g.dave.state;
    const unsigned action = state & DAVE_KILLED ? 6 : state & DAVE_WALK ? 1 : state & DAVE_FALL ? 2 :
                            state & DAVE_JUMP ? 3 : state & DAVE_CLIMB ? 4 : state & DAVE_JETPACK ? 5 : 0;
    const auto player = player_object(s.screen.mode);
    def::ContentInstance content{player, asset, player_states[action], {},
        (action == 5 ? !g.dave.jet_facing : !g.dave.facing) ? "left" : "right"};
    content.parameters = {{"gun", double(g.inv.has_gun)}, {"jetpack fuel", double(g.inv.jetpack_fuel)}};
    for (const auto& [id, look] : catalog.objects.at(player).looks) {
        const auto& frames = std::get<def::CatalogClip>(look.form).frames;
        for (const auto frame : {int(g.dave.pose_frame & 3), 0, 1, 2, 3}) {
            if (frames[frame].parts.front().item != asset) continue;
            content.look = id;
            phase = def::AnimationPhase{id, (frame + .5) / double(frames.size())};
            return content;
        }
    }
    return content;
}
}

def::SceneSnapshot dave_catalog_scene(const Session& s, const GameScene& scene, const def::PackCatalog& catalog) {
    const auto& p = s.screen;
    const auto& g = s.state;
    const auto world = scene.has_world() ? scene.sample(1., false) : def::SceneSample{};
    std::vector<def::VisualObject> objects;
    const auto append = [&](const def::SceneSample& sample, bool fixed) {
        for (const auto& obj : sample.objects) {
            auto& part = objects.emplace_back(def::VisualObject{obj.id, obj.asset, obj.size, obj.position, {}, false, obj.animation});
            if (fixed) part.position.x += world.camera.x;
            else if (obj.id.slot >= TILE_VISUAL_SLOT)
                part.id.generation = obj.id.generation * 2 + (std::uint16_t(obj.asset) != 0);
        }
    };
    append(world, false);
    if (!scene.has_world() && p.player_visible)
        objects.push_back({{1, p.page.epoch}, world_key(p.mode, p.player_image, p.player_mask),
                           present_size(&p, p.player_image), {double(p.player_x), double(p.player_y)}});
    const auto object_id = [&](unsigned slot) -> std::optional<def::VisualId> {
        const auto it = std::ranges::find_if(objects, [slot](const auto& o) { return o.id.slot == slot; });
        return it == objects.end() ? std::nullopt : std::optional(it->id);
    };
    const auto creator = [&](int owner) { return object_id(owner == SHOT_OWNER_DAVE ? 1 : unsigned(owner + 1)); };
    for (auto& obj : objects) {
        const auto slot = obj.id.slot;
        if (slot == 1) obj.content = player_content(s, obj.asset, catalog, obj.animation);
        else if (slot < GameScene::shots) {
            const auto& m = g.monsters[slot - 2];
            obj.content = def::ContentInstance{monster_object(p.mode, g.level.index), 1};
            obj.content->script_site = m.path_pos;
            obj.content->parameters = {{"move countdown", double(m.move_count)}, {"fire countdown", double(m.fire_count)}};
            obj.animation = def::AnimationPhase{1, (m.shown_frame + .5) / 4.};
        } else if (slot < GameScene::bursts) {
            const auto& b = g.shots[slot - GameScene::shots];
            obj.content = def::ContentInstance{obj.asset, obj.asset, {}, {}, b.dir == SHOT_LEFT ? "left" : "right", creator(b.owner)};
        } else if (slot < 100) {
            const auto& e = g.explosions[slot - GameScene::bursts];
            obj.content = def::ContentInstance{GameScene::explosion_clip(p.mode), 0, {}, {}, {}, creator(e.type)};
            obj.content->parameters = {{"target", double(e.type)}};
            // The replacement clock is continuous. The native speaker replays
            // also check retraces where the effect's life and cel disagree.
            obj.animation->cycles = (e.frame + .5) / 4.;
        } else {
            const auto tile = std::uint16_t(obj.asset);
            const auto& c = *p.constants;
            for (unsigned i = 0; i < std::size(c.g_animated_tile_ids); ++i) {
                const auto first = c.g_animated_tile_ids[i], count = c.g_animated_tile_frames[i];
                if (tile < first || tile >= first + count) continue;
                obj.content = def::ContentInstance{tile_clip(p.mode, first), 1};
                obj.animation = def::AnimationPhase{1, (tile - first + .5) / count};
                break;
            }
        }
    }
    append(p.page.hud, true);
    if (!scene.has_world()) append(p.page.tiles, true);
    append(p.page.overlay, true);
    for (auto& obj : objects) {
        if ((obj.asset >> 56) != unsigned(PageArt::Kind::Title)) continue;
        obj.content = def::ContentInstance{title_clip(p.mode), 1};
    }
    const auto display = [&](unsigned slot, Key binding, const char* role, double y, double height) {
        auto& obj = objects.emplace_back(def::VisualObject{{slot, p.page.epoch}, 0, {320., height}, {world.camera.x, y}});
        obj.content = def::ContentInstance{binding, binding};
        obj.role = role;
    };
    if (g.mode == MODE_TITLE || g.level.in_warp_zone)
        display(8000, page_object, g.level.in_warp_zone ? "warp zone" : "title", 16, 150);
    display(8001, hud_object, "score bar", 168, 32);
    objects.back().content->parameters = {{"score", double(g.score)}, {"lives", double(g.lives)}};
    return {scene.has_world() ? 2 * world.epoch : 2 * p.page.epoch + 1, world.camera, std::move(objects)};
}
