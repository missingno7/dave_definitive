#include "pack.hpp"
#include "scene.hpp"

#include "content_catalog.hpp"
#include <stdexcept>

using namespace dave_content;

namespace {
using Kind = def::PackKind;
using Page = PageArt::Kind;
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
        def::catalog_generated(object, id, name);
    }
    auto& player = catalog.objects[player_object];
    player.name = "Dave";
    def::catalog_states(player, player_states);
    catalog.objects[digits].name = "HUD digit";
    catalog.objects[shots_object].name = "Dave's shot";
    catalog.objects[enemy_shots].name = "Enemy shot";
    catalog.objects[GameScene::explosion_clip(0)].name = "Explosion";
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
        for (std::size_t i = 0; i < std::size(poses); ++i) {
            const auto owner = "dave/" + std::string(poses[i]);
            def::CatalogClip clip;
            for (int f = 0; f < 4; ++f) {
                const int id = c.g_sprite_sets[pose_sets[i]][mode][f], mask = c.g_sprite_sets[pose_sets[i] + 1][mode][f];
                world(id, owner + "/pose-" + std::to_string(f + 1), "Player", mask);
                clip.frames.push_back({1, {{world_key(mode, id, mask)}}});
            }
            player.looks.emplace(look(mode, i), def::CatalogLook{prefix + std::string(poses[i]), std::move(clip)});
        }
        auto screen = p;
        screen.mode = mode;
        for (int level = 2; level < LEVEL_COUNT; ++level) {
            auto& monster = catalog.objects[monster_object(level)];
            const auto name = "enemy/level-" + std::to_string(level + 1);
            monster.name = name;
            def::CatalogClip clip;
            for (int f = 0; f < 4; ++f) {
                const auto id = present_sprite_id(&screen, SPRITE_MONSTER, (level - 2) * 4 + f);
                world(id, name + "/pose-" + std::to_string(f + 1), "Level enemies");
                clip.frames.push_back({1, {{world_key(mode, id)}}});
            }
            monster.looks.emplace(look(mode), def::CatalogLook{prefix + "patrol", std::move(clip)});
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
        def::CatalogChoices numbers;
        for (unsigned i = 0; i < 10; ++i) {
            const auto id = c.g_tile_digit0[mode] + i;
            page(Page::Digit, id, "hud/digit-" + std::to_string(i), "HUD");
            numbers.choices.push_back({PageArt::key(Page::Digit, mode, id)});
        }
        catalog.objects[digits].looks.emplace(look(mode), def::CatalogLook{prefix + "digits", std::move(numbers)});
        for (unsigned i = 0; i < 256; ++i)
            page(Page::Glyph, i, std::string(i < 128 ? "font/normal/" : "font/inverse/") +
                 "code-" + std::to_string(i % 128), "Text, menus and dialogs");
        for (unsigned i = 0; i < p.pictures[mode].size(); ++i)
            page(Page::Picture, i, "panel/control-" + std::to_string(i + 1), "Controls and configuration");
        auto& title = catalog.objects[title_object];
        title.name = "Title figure";
        def::CatalogClip title_frames;
        for (unsigned i = 0; i < 4; ++i) {
            const auto id = c.g_title_anim_tiles[mode * 4 + i];
            page(Page::Title, id, "title/pose-" + std::to_string(i + 1), "Title");
            title_frames.frames.push_back({1, {{PageArt::key(Page::Title, mode, id)}}});
        }
        title.looks.emplace(look(mode), def::CatalogLook{prefix + "title", std::move(title_frames)});
        for (unsigned i = 0; i < std::size(c.g_animated_tile_ids); ++i) {
            const auto first = c.g_animated_tile_ids[i], count = c.g_animated_tile_frames[i];
            auto& animated = catalog.objects[tile_object(first)];
            animated.name = std::string(tiles[first].substr(0, tiles[first].find_last_of('/')));
            def::CatalogClip sequence;
            for (int f = 0; f < count; ++f) sequence.frames.push_back({1, {{world_key(mode, first + f)}}});
            animated.looks.emplace(look(mode), def::CatalogLook{prefix + "cycle", std::move(sequence)});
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
                        for (int tick = 0; tick < 70; ++tick) {
                            session.advance(input);
                            session.apply_picture();
                        }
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
