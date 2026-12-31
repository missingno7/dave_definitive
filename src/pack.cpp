#include "pack.hpp"
#include "scene.hpp"
#include <set>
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
            for (int f = 0; f < 4; ++f)
                world(c.g_sprite_sets[pose_sets[i]][mode][f], owner + "/pose-" + std::to_string(f + 1),
                      "Player", c.g_sprite_sets[pose_sets[i] + 1][mode][f]);
        }
        constexpr int enemy_base[]{0x7d, 0xc5, 0x59}, enemy_step[]{2, 4, 1};
        for (int i = 0; i < 32; ++i)
            world(enemy_base[mode] + enemy_step[mode] * i,
                  "enemy/level-" + std::to_string(i / 4 + 3) + "/pose-" + std::to_string(i % 4 + 1), "Level enemies");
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
            auto sprite = GameScene::sprite(s, world_key(mode, id));
            clip.frames.push_back(std::move(sprite.image));
            clip.width = sprite.width;
            clip.height = sprite.height;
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
        for (unsigned i = 0; i < 4; ++i)
            page(Page::Title, c.g_title_anim_tiles[mode * 4 + i], "title/pose-" + std::to_string(i + 1), "Title");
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

std::vector<def::PackPreview> dave_pack_previews(const fs::path& data, const def::PackCatalog& catalog) {
    std::vector<def::PackPreview> results;
    std::set<Key> seen;
    const auto capture = [&](const Session& session, GameScene& scene, std::string_view label) {
        scene.publish(session);
        std::vector<Key> appeared;
        const auto add = [&](Key key) {
            if (catalog.find(key) && seen.insert(key).second)
                appeared.push_back(key);
        };
        const auto scan = [&](const def::SceneSample& sample) {
            for (const auto& obj : sample.objects) {
                add(obj.asset);
                if (obj.animation) add(obj.animation->clip);
            }
        };
        const auto& p = session.screen;
        scan(p.page.hud);
        scan(p.page.tiles);
        scan(p.page.overlay);
        const auto level = scene.has_world() ? session.state.level.index + 1 : 0;
        if (scene.has_world()) {
            scan(scene.sample(1., false));
            add(layer_binding(p.mode, trim_layer));
        }
        add(layer_binding(p.mode, level));
        if (p.page.window) add(layer_binding(p.mode, panel_layer));
        if (p.player_visible) add(world_key(p.mode, p.player_image, p.player_mask));
        for (unsigned i = 0; i < session.out.n_sounds; ++i)
            if (session.out.sounds[i] >= 0) add(sound_binding(session.out.sounds[i]));
        if (appeared.empty())
            return;
        def::PackPreview picture{
            std::string(modes[p.mode]) + " " + std::string(label) + " at retrace " + std::to_string(session.steps),
            "previews/" + std::to_string(results.size() + 1) + ".png", std::move(appeared),
            PRESENT_WIDTH, PRESENT_HEIGHT, std::vector<def::Color>(PRESENT_PIXELS)
        };
        session.colors(picture.pixels);
        results.push_back(std::move(picture));
    };
    const Assets originals(data);
    for (unsigned mode = 0; mode < DATA_MODE_COUNT; ++mode) {
        settings cfg{};
        settings_default(&cfg);
        cfg.video_mode = mode + 1;
        frame_input input{};
        input.dir = DIR_NONE;
        {
            Session attract(data, cfg, {}, false);
            GameScene scene;
            for (int tick = 0; tick < 2400; ++tick) {
                attract.step(input);
                capture(attract, scene, "attract");
            }
        }
        for (int level = 0; level < LEVEL_COUNT; ++level) {
            Session session(data, cfg, {}, false);
            GameScene scene;
            auto& g = session.state;
            auto& out = session.out;
            world_io io{};
            out = {};
            g.seq = {};
            g.seq.stepping = 1;
            init_game_state(&g, &out);
            g.mode = MODE_PLAY;
            g.level.index = level;
            load_level(&g, &originals.data.game, &out);
            redraw_screen(&g, &io, &out);
            unsigned failed{};
            if (!present_frame(&session.screen, &out, &failed))
                throw std::runtime_error("Cannot capture level " + std::to_string(level + 1));
            const auto label = "level " + std::to_string(level + 1);
            capture(session, scene, label);
            for (int tick = 0; tick < 240; ++tick) {
                frame_input walking{};
                walking.dir = tick % 85 < 22 ? DIR_NE : DIR_E;
                walking.fire = (tick / 12) & 1;
                session.step(walking);
                capture(session, scene, label);
            }
            if (level != 0)
                continue;
            for (const int key : {0x3b00, 0x3920, 0x3920, 0x011b, 0x3c00, 0x011b}) {
                input.key = key;
                input.menu_key = key >> 8;
                session.step(input);
                capture(session, scene, "help and controls");
                input.key = input.menu_key = 0;
                for (int tick = 0; tick < 10; ++tick) {
                    session.step(input);
                    capture(session, scene, "help and controls");
                }
            }
        }
    }
    return results;
}
