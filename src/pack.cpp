#include "pack.hpp"
#include "scene.hpp"

extern "C" {
#include "shots.h"
}
#include <stdexcept>

namespace {
using Kind = def::PackKind;
using Page = PageArt::Kind;
using Key = std::uint64_t;
constexpr std::string_view modes[]{"cga", "ega", "vga"};
constexpr std::string_view tiles[]{
    "tile/empty", "tile/stone-seam", "tile/exit-door", "tile/steel", "pickup/jetpack",
    "tile/brick-blue", "hazard/fire/low", "hazard/fire/rising", "hazard/fire/high", "hazard/fire/falling",
    "pickup/trophy/front", "pickup/trophy/left", "pickup/trophy/back", "pickup/trophy/right", "pickup/trophy/shine",
    "tile/pipe-horizontal", "tile/pipe-vertical", "tile/brick-red", "tile/rock", "tile/aqueduct", "pickup/pistol",
    "tile/slope-up", "tile/slope-down", "tile/slope-up-fill", "tile/slope-down-fill",
    "hazard/plasma/low", "hazard/plasma/rising", "hazard/plasma/high", "hazard/plasma/falling",
    "tile/girder-post", "tile/girder-open", "tile/girder-closed", "tile/grass", "tile/tree-trunk",
    "tile/foliage-left", "tile/foliage-right", "hazard/water/first", "hazard/water/second", "hazard/water/third",
    "hazard/water/fourth", "hazard/water/fifth", "tile/stars", "tile/moon", "tile/leaves-upper-left",
    "tile/leaves-upper-right", "tile/leaves-lower-left", "tile/leaves-lower-right", "pickup/crystal-blue",
    "pickup/pearl", "pickup/crystal-red", "pickup/crown", "pickup/ring", "pickup/scepter"
};
constexpr std::string_view status[]{
    "jetpack", "gun", "level", "score", "high-score", "trophy", "life", "reserved"
};
constexpr std::string_view poses[]{"walk-left", "walk-right", "climb", "jet-right", "jet-left"};
constexpr int pose_sets[]{9, 11, 7, 3, 5};
constexpr Key player_object(unsigned mode) { return layer_binding(mode, 20); }
constexpr Key monster_object(unsigned mode, int level) { return layer_binding(mode, 24 + unsigned(level)); }
constexpr Key tile_clip(unsigned mode, int first) { return layer_binding(mode, 64 + unsigned(first)); }
constexpr Key title_clip(unsigned mode) { return layer_binding(mode, 63); }
constexpr Key page_object = layer_binding(0, 40), hud_object = layer_binding(0, 41);
constexpr std::string_view player_states[]{"standing", "walking", "falling", "jumping", "climbing", "flying", "dying"};
constexpr Key world_key(unsigned mode, int id, int mask = -1) {
    return (Key(mask + 1) << 32) | (Key(mode) << 16) | std::uint16_t(id);
}

def::PackSound render_cue(const data_soundbank& bank, int id) {
    def::PackSound clip{Session::rate, {}};
    std::unique_ptr<sound_player, decltype(&sound_destroy)> player(sound_create(&bank, clip.rate), sound_destroy);
    if (!player)
        throw std::runtime_error("Cannot initialize the faithful sound exporter");
    frame_output events{};
    out_sound(&events, id);
    sound_apply(player.get(), &events);
    do {
        std::int16_t sample{};
        sound_render(player.get(), &sample, 1);
        clip.pcm.push_back(sample);
    } while (sound_busy(player.get()) && clip.pcm.size() < std::size_t(clip.rate) * 60);
    if (sound_busy(player.get()))
        throw std::runtime_error("Sound exceeds the pack duration limit");
    return clip;
}

std::string cue_name(const data_sound& cue) {
    constexpr std::string_view named[]{
        "", "bump", "fall", "death", "step", "jump", "level-countdown", "treasure", "enemy-hit",
        "jetpack", "ending", "jetpack-start", "extra-life"
    };
    if (cue.id < std::size(named))
        return std::string(named[cue.id]);
    std::string name;
    for (const auto c : cue.name_field) {
        if (!c) break;
        if (c >= 'A' && c <= 'Z') name += char(c - 'A' + 'a');
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) name += char(c);
        else if (!name.empty() && name.back() != '-') name += '-';
    }
    if (!name.empty() && name.back() == '-') name.pop_back();
    return name.empty() ? "spare-" + std::to_string(cue.id) : name;
}
} // namespace

def::PackCatalog dave_pack(const Session& s, bool include_sounds) {
    def::PackCatalog catalog("dave");
    const auto& p = s.screen;
    const auto& c = *p.constants;
    for (const auto& [id, name] : {std::pair{page_object, "Title and warp zone"}, {hud_object, "Score bar"}}) {
        auto& object = catalog.objects[id];
        object.name = name;
        object.source = def::ContentSource::rule;
        object.looks.emplace(id, def::CatalogLook{name, def::ContentSource::rule, def::CatalogGenerated{}});
    }
    for (unsigned mode = 0; mode < DATA_MODE_COUNT; ++mode) {
        const auto prefix = std::string(modes[mode]) + '/';
        auto add = [&](Key binding, Kind kind, std::string name, int id, std::string where,
                       std::string owner = {}) {
            if (catalog.find(binding))
                return;
            const auto sprite = GameScene::sprite(s, binding);
            def::PackItem item;
            item.binding = binding;
            item.kind = kind;
            item.name = prefix + name;
            item.original_number = id;
            item.width = sprite.width;
            item.height = sprite.height;
            item.pivot_x = sprite.pivot_x;
            item.pivot_y = sprite.pivot_y;
            item.where = std::move(where);
            if (!owner.empty()) {
                item.owner = prefix + owner;
                item.role = "pose";
            }
            item.legacy = prefix + (PageArt::owns(binding) ? PageArt::stem(binding) : std::to_string(id));
            item.frames.push_back(sprite.image);
            catalog.add(std::move(item));
        };
        auto world = [&](int id, std::string name, std::string where, int mask = -1, std::string owner = {}) {
            add(world_key(mode, id, mask), Kind::image, std::move(name), id, std::move(where), std::move(owner));
        };
        auto page = [&](Page kind, unsigned id, std::string name, std::string where, int number = -1) {
            add(PageArt::key(kind, mode, id), kind == Page::Glyph ? Kind::glyph : Kind::image,
                std::move(name), number < 0 ? int(id) : number, std::move(where));
        };
        for (int id = 0; id < int(std::size(tiles)); ++id)
            add(world_key(mode, id), Kind::tile, std::string(tiles[id]), id, "Level map and help");
        world(c.g_spr_dave_front[mode], "dave/stand", "Player", c.g_mask_dave_front[mode]);
        world(c.g_spr_jump_left[mode], "dave/jump-left", "Player", c.g_mask_jump_left[mode]);
        world(c.g_spr_jump_right[mode], "dave/jump-right", "Player", c.g_mask_jump_right[mode]);
        auto& player = catalog.objects[player_object(mode)];
        player.name = prefix + "Dave";
        for (const auto state : player_states) player.states.push_back({std::string(state), def::ContentSource::rule, {}});
        for (std::size_t i = 0; i < std::size(poses); ++i) {
            const auto owner = "dave/" + std::string(poses[i]);
            def::CatalogClip clip;
            for (int f = 0; f < 4; ++f) {
                const int id = c.g_sprite_sets[pose_sets[i]][mode][f], mask = c.g_sprite_sets[pose_sets[i] + 1][mode][f];
                world(id, owner + "/pose-" + std::to_string(f + 1), "Player", mask);
                clip.frames.push_back({1, {{world_key(mode, id, mask)}}});
            }
            player.looks.emplace(i + 1, def::CatalogLook{std::string(poses[i]), def::ContentSource::table, std::move(clip)});
        }
        auto screen = p;
        screen.mode = mode;
        for (int level = 2; level < LEVEL_COUNT; ++level) {
            auto& monster = catalog.objects[monster_object(mode, level)];
            const auto name = "enemy/level-" + std::to_string(level + 1);
            monster.name = prefix + name;
            def::CatalogClip clip;
            for (int f = 0; f < 4; ++f) {
                const auto id = present_sprite_id(&screen, SPRITE_MONSTER, (level - 2) * 4 + f);
                world(id, name + "/pose-" + std::to_string(f + 1), "Level enemies");
                clip.frames.push_back({1, {{world_key(mode, id)}}});
            }
            monster.looks.emplace(1, def::CatalogLook{"patrol", def::ContentSource::table, std::move(clip)});
        }
        world(c.g_spr_shot_b0[mode], "projectile/dave-left", "Level play");
        world(c.g_spr_shot_b1[mode], "projectile/dave-right", "Level play");
        def::PackItem clip;
        clip.binding = GameScene::explosion_clip(mode);
        clip.kind = Kind::animation;
        clip.name = prefix + "effect/explosion";
        clip.where = "Level play, animated by the explosion phase";
        clip.legacy = prefix + "clips/explosion";
        for (int f = 0; f < 4; ++f) {
            const auto id = c.g_sprite_sets[SPRITE_EXPLOSION][mode][f];
            world(id, "effect/explosion/pose-" + std::to_string(f + 1), "Level play", -1, "effect/explosion");
            const auto& cel = *catalog.find(world_key(mode, id));
            clip.frames.push_back(cel.frames.front());
            clip.width = cel.width;
            clip.height = cel.height;
            for (const auto set : {SPRITE_SHOT_LEFT, SPRITE_SHOT_RIGHT})
                world(c.g_sprite_sets[set][mode][f],
                      std::string(set == SPRITE_SHOT_LEFT ? "projectile/enemy-left/" : "projectile/enemy-right/") +
                          "pose-" + std::to_string(f + 1), "Level play");
        }
        catalog.add(std::move(clip));
        for (int i = 0; i < c.g_status_row_len; ++i)
            page(Page::Status, c.g_status_tiles[mode * c.g_status_row_len + i], "hud/" + std::string(status[i]), "HUD");
        page(Page::Status, c.g_spr_meter_label[mode], "hud/fuel-label", "HUD");
        page(Page::Fuel, c.g_spr_meter_bar[mode], "hud/fuel-bar", "HUD");
        page(Page::Warp, c.g_spr_warp_left[mode], "warp/left", "Warp transition");
        page(Page::Warp, c.g_spr_warp_right[mode], "warp/right", "Warp transition");
        page(Page::Border, 0, "hud/border", "HUD");
        for (unsigned i = 0; i < 10; ++i)
            page(Page::Digit, c.g_tile_digit0[mode] + i, "hud/digit-" + std::to_string(i), "HUD");
        for (unsigned i = 0; i < 256; ++i)
            page(Page::Glyph, i, std::string(i < 128 ? "font/normal/" : "font/inverse/") +
                 "code-" + std::to_string(i % 128), "Text, menus and dialogs");
        for (unsigned i = 0; i < p.pictures[mode].size(); ++i)
            page(Page::Picture, i, "panel/control-" + std::to_string(i + 1), "Controls and configuration");
        auto& title = catalog.objects[title_clip(mode)];
        title.name = prefix + "Title figure";
        def::CatalogClip title_frames;
        for (unsigned i = 0; i < 4; ++i) {
            const auto id = c.g_title_anim_tiles[mode * 4 + i];
            page(Page::Title, id, "title/pose-" + std::to_string(i + 1), "Title");
            title_frames.frames.push_back({1, {{PageArt::key(Page::Title, mode, id)}}});
        }
        title.looks.emplace(1, def::CatalogLook{"title", def::ContentSource::table, std::move(title_frames)});
        for (unsigned i = 0; i < std::size(c.g_animated_tile_ids); ++i) {
            const auto first = c.g_animated_tile_ids[i], count = c.g_animated_tile_frames[i];
            auto& animated = catalog.objects[tile_clip(mode, first)];
            animated.name = prefix + std::string(tiles[first].substr(0, tiles[first].find_last_of('/')));
            def::CatalogClip sequence;
            for (int f = 0; f < count; ++f) sequence.frames.push_back({1, {{world_key(mode, first + f)}}});
            animated.looks.emplace(1, def::CatalogLook{"cycle", def::ContentSource::table, std::move(sequence)});
        }
        for (const auto [i, f, x] : {std::array{1, 0, 76}, std::array{0, 0, 240}, std::array{3, 0, 76},
                                    std::array{4, 0, 240}, std::array{2, 0, 76}, std::array{2, 2, 240}}) {
            const auto set = pose_sets[i];
            const unsigned shift = (x & present_shift_mask(mode)) / 2;
            const unsigned id = c.g_sprite_sets[set][mode][f] + shift;
            const unsigned mask = c.g_sprite_sets[set + 1][mode][f] + shift;
            page(Page::Masked, (mask << 16) | id, "help/" + std::string(poses[i]) + "-" + std::to_string(f + 1),
                 "Help", id);
        }
        for (unsigned i = 0; i <= trim_layer; ++i) {
            def::PackItem layer;
            layer.binding = layer_binding(mode, i);
            layer.kind = Kind::layer;
            layer.name = prefix + "layer/" + (i == 0 ? "landscape" : i == panel_layer ? "panel" :
                         i == trim_layer ? "trim" : "landscape-level-" + std::to_string(i));
            layer.where = i == panel_layer ? "Behind the DOS text window" :
                          i == trim_layer ? "Above the landscape and behind the HUD" :
                          i == 0 ? "Behind the map, including the title" : "Behind the map in level " + std::to_string(i);
            layer.width = PRESENT_WIDTH;
            layer.height = PRESENT_HEIGHT;
            catalog.add(std::move(layer));
        }
    }
    const auto& bank = s.sounds();
    for (std::size_t i = 0; include_sounds && i < bank.sound_count; ++i) {
        const auto& cue = bank.sounds[i];
        def::PackItem item;
        item.binding = sound_binding(cue.id);
        item.kind = Kind::sound;
        item.name = "sound/" + cue_name(cue);
        if (catalog.find(item.name))
            item.name += "-" + std::to_string(cue.id);
        item.where = cue.id <= 12 ? "PC speaker during play and transitions" : "Original speaker bank";
        item.original_number = cue.id;
        item.sound = render_cue(bank, cue.id);
        catalog.add(std::move(item));
    }
    return catalog;
}

void dave_pack_views(def::PackCatalog& catalog, const fs::path& data) {
    for (unsigned mode = 0; mode < DATA_MODE_COUNT; ++mode) {
        for (int level = -1; level < LEVEL_COUNT; ++level) {
            catalog.views.push_back({std::string(modes[mode]) + (level < 0 ? " title" : " level " + std::to_string(level + 1)),
                [data, mode, level] {
                    settings cfg{};
                    settings_default(&cfg);
                    cfg.video_mode = mode + 1;
                    Session session(data, cfg, {}, false);
                    if (level < 0) {
                        frame_input input{};
                        input.dir = DIR_NONE;
                        for (int tick = 0; tick < 70; ++tick) session.step(input);
                    } else {
                        Assets originals(data);
                        auto& g = session.state;
                        world_io io{};
                        g.seq = {};
                        g.seq.stepping = 1;
                        init_game_state(&g, &session.out);
                        g.mode = MODE_PLAY;
                        g.level.index = level;
                        load_level(&g, &originals.data.game, &session.out);
                        redraw_screen(&g, &io, &session.out);
                        if (!present_frame(&session.screen, &session.out, nullptr))
                            throw std::runtime_error("Cannot capture Dave level");
                    }
                    std::vector<def::Color> pixels(PRESENT_PIXELS);
                    session.colors(pixels);
                    return def::Image(PRESENT_WIDTH, PRESENT_HEIGHT, std::move(pixels));
                }});
        }
    }
}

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
        if ((obj.asset >> 56) != unsigned(Page::Title)) continue;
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
