#include "content_catalog.hpp"
#include "scene.hpp"
#include <definitive/catalog_audit.hpp>
extern "C" {
#include "shots.h"
}

using namespace dave_content;

namespace {
def::CatalogInstance player_content(const Session& s, def::VisualObject& visual, const def::PackCatalog& catalog) {
    const auto& g = s.state;
    const auto state = g.dave.state;
    const unsigned action = state & DAVE_KILLED ? 6 : state & DAVE_WALK ? 1 : state & DAVE_FALL ? 2 :
                            state & DAVE_JUMP ? 3 : state & DAVE_CLIMB ? 4 : state & DAVE_JETPACK ? 5 : 0;
    def::CatalogInstance content{visual.id, player_object, visual.asset, player_states[action], {},
        (action == 5 ? !g.dave.jet_facing : !g.dave.facing) ? "left" : "right"};
    for (const auto& [id, look] : catalog.objects.at(player_object).looks) {
        if (id < dave_content::look(s.screen.mode) || id >= dave_content::look(s.screen.mode + 1)) continue;
        const auto& frames = std::get<def::CatalogClip>(look.form).frames;
        for (const auto frame : {int(g.dave.pose_frame & 3), 0, 1, 2, 3}) {
            if (frames[frame].parts.front().item != visual.asset) continue;
            content.look = id;
            visual.animation = def::AnimationPhase{id, (frame + .5) / double(frames.size())};
            return content;
        }
    }
    return content;
}
}

void observe_dave_catalog(def::CatalogAudit& audit, const Session& s, const GameScene& scene, const def::PackCatalog& catalog) {
    const auto& p = s.screen;
    const auto& g = s.state;
    const auto world = scene.has_world() ? scene.sample(1., false) : def::SceneSample{};
    std::vector<def::VisualObject> objects;
    std::vector<def::CatalogInstance> instances;
    const auto append = [&](const def::SceneSample& sample, bool fixed) {
        for (const auto& obj : sample.objects) {
            auto& part = objects.emplace_back(def::VisualObject{obj.id, obj.asset, obj.size, obj.position, {}, false, obj.animation});
            if (fixed) part.position.x += world.camera.x;
        }
    };
    append(world, false);
    if (!scene.has_world() && p.player_visible)
        objects.push_back({{1, p.page.epoch}, world_key(p.mode, p.player_image, p.player_mask),
                           present_size(&p, p.player_image), {double(p.player_x), double(p.player_y)}});
    for (auto& obj : objects) {
        const auto slot = obj.id.slot;
        if (slot == 1) instances.push_back(player_content(s, obj, catalog));
        else if (slot < GameScene::shots) {
            const auto& m = g.monsters[slot - 2];
            const auto look_id = look(p.mode);
            instances.push_back({obj.id, monster_object(g.level.index), look_id});
            obj.animation = def::AnimationPhase{look_id, (m.shown_frame + .5) / 4.};
        } else if (slot < GameScene::bursts) {
            const auto& b = g.shots[slot - GameScene::shots];
            instances.push_back({obj.id, b.kind == SHOT_KIND_DAVE ? shots_object : enemy_shots,
                                 obj.asset, {}, {}, b.dir == SHOT_LEFT ? "left" : "right"});
        } else if (slot < 100) {
            const auto& e = g.explosions[slot - GameScene::bursts];
            instances.push_back({obj.id, GameScene::explosion_clip(0), GameScene::explosion_clip(p.mode)});
            // The replacement clock is continuous. The native speaker replays
            // also check retraces where the effect's life and cel disagree.
            obj.animation->cycles = (e.frame + .5) / 4.;
        } else {
            const auto tile = std::uint16_t(obj.asset);
            const auto& c = *p.constants;
            for (unsigned i = 0; i < std::size(c.g_animated_tile_ids); ++i) {
                const auto first = c.g_animated_tile_ids[i], count = c.g_animated_tile_frames[i];
                if (tile < first || tile >= first + count) continue;
                instances.push_back({obj.id, tile_object(first), look(p.mode)});
                obj.animation = def::AnimationPhase{look(p.mode), (tile - first + .5) / count};
                break;
            }
        }
    }
    append(p.page.hud, true);
    if (!scene.has_world()) append(p.page.tiles, true);
    append(p.page.overlay, true);
    for (auto& obj : objects) {
        const auto kind = PageArt::Kind(obj.asset >> 56);
        if (kind == PageArt::Kind::Title) instances.push_back({obj.id, title_object, look(p.mode)});
        if (kind == PageArt::Kind::Digit)
            instances.push_back({obj.id, digits, look(p.mode), {}, double(unsigned(obj.asset) - p.constants->g_tile_digit0[p.mode])});
    }
    const auto display = [&](unsigned slot, Key binding, const char* role, double y, double height) {
        auto& obj = objects.emplace_back(def::VisualObject{{slot, p.page.epoch}, 0, {320., height}, {world.camera.x, y}});
        instances.push_back({obj.id, binding, binding});
        obj.role = role;
    };
    if (g.mode == MODE_TITLE || g.level.in_warp_zone)
        display(8000, page_object, g.level.in_warp_zone ? "warp zone" : "title", 16, 150);
    display(8001, hud_object, "score bar", 168, 32);
    const def::SceneSnapshot snapshot{scene.has_world() ? 2 * world.epoch : 2 * p.page.epoch + 1,
                                      world.camera, std::move(objects)};
    audit.observe(snapshot, instances);
    audit.capture(snapshot, PRESENT_WIDTH, PRESENT_HEIGHT, scene.ready() ? 2 : 1);
}
