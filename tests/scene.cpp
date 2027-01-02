#include "scene.hpp"
extern "C" {
#include "world.h"
}
#include <cstring>
#include <iostream>
#include <set>
#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr))                                                                                         \
            throw std::runtime_error(#expr);                                                                 \
    } while (0)

// Who leaves level 6 through its ceiling waits a quarter of an hour on level -1. Its monsters read on through the
// bytes of the levels and wander anywhere, also across the last line of the screen. Every retrace must be drawn.
static void wait_on_level_minus_one(const char* data, int mode) {
    settings cfg{};
    settings_default(&cfg);
    cfg.video_mode = int16_t(mode);
    Session s(data, cfg, fs::path{}, false);
    GameScene scene;
    frame_input input{};
    input.dir = DIR_NONE;
    auto& g = s.state;
    g.mode = MODE_PLAY;
    g.level.index = 5;
    s.out = {};
    load_level(&g, &s.rules(), &s.out);
    g.dave.x = 1;
    g.dave.y = 0;
    bool low = false;
    for (int i = 0; i < 66200; ++i) {
        input.dir = g.seq.wait_input.pc ? DIR_E : DIR_NONE;
        s.step(input, false);
        s.apply_picture();
        scene.publish(s);
        for (const auto& monster : g.monsters)
            low |= monster.active && monster.y < PRESENT_HEIGHT && monster.y + 16 > PRESENT_HEIGHT;
    }
    // The timer gave him back, and the ground there killed him soon after.
    CHECK(low && g.level.index == -1 && g.lives == 1);
}

// A map byte past the 53 tiles shows what follows them in memory. In VGA that is the first sprite with its size.
static void tiles_past_the_last(const Session& s, int mode) {
    const auto& images = s.screen.images[mode - 1];
    const auto picture = [&](int number) { return images.at(std::size_t(present_tile_image(&s.screen, number))); };
    for (int number = 0; number < 256; ++number)
        CHECK(picture(number).kind == DATA_IMAGE_TILE && picture(number).width == 16);
    if (mode != 3) return;
    const auto& tile = *picture(present_tile_count).art;
    const auto& sprite = images[present_tile_count];
    CHECK(sprite.kind == DATA_IMAGE_SPRITE);
    CHECK(tile.pixels[0] == sprite.width && !tile.pixels[1] && tile.pixels[2] == sprite.height && !tile.pixels[3]);
    CHECK(std::equal(tile.pixels.begin() + 4, tile.pixels.end(), sprite.art->pixels.begin()));
}

int main(int argc, char** argv) {
    if (argc != 2)
        return 2;
    for (int mode = 1; mode <= 3; mode++) {
        wait_on_level_minus_one(argv[1], mode);
        settings cfg{};
        settings_default(&cfg);
        cfg.video_mode = mode;
        auto reference_cfg = cfg;
        auto s = std::make_unique<Session>(argv[1], cfg, fs::path{}, false);
        auto reference = std::make_unique<Session>(argv[1], reference_cfg, fs::path{}, false);
        tiles_past_the_last(*s, mode);
        GameScene scene;
        frame_input input{};
        input.dir = DIR_NONE;
        std::set<uint64_t> checked;
        int scenes = 0, subpixel = 0;
        for (int i = 0; i < 4200; i++) {
            s->step(input);
            reference->step(input);
            s->apply_picture();
            reference->apply_picture();
            scene.publish(*s);
            if (!i)
                CHECK(!scene.ready());
            if (!scene.ready())
                continue;
            scenes++;
            auto smooth = scene.sample(.375, true);
            auto raw = scene.sample(0, false);
            CHECK(smooth.objects.size() == raw.objects.size() && raw.objects.size() >= 200);
            for (auto& obj : smooth.objects) {
                if (checked.insert(obj.asset).second) {
                    auto art = GameScene::sprite(*s, obj.asset);
                    CHECK(art.width == obj.size.width && art.height == obj.size.height);
                }
                if (obj.id.slot == 1 && obj.position.x != std::floor(obj.position.x))
                    ++subpixel;
            }
            CHECK(!std::memcmp(&s->state, &reference->state, sizeof(game)));
            CHECK(!std::memcmp(s->screen.pixels, reference->screen.pixels, PRESENT_PIXELS));
        }
        std::cout << mode << " scenes " << scenes << " fractional movement " << subpixel << " assets "
                  << checked.size() << std::endl;
        CHECK(scenes > 300 && subpixel > 10);
        settings_default(&cfg);
        cfg.video_mode = mode;
        s = std::make_unique<Session>(argv[1], cfg, fs::path{}, false);
        scene = {};
        for (int i = 0; i < 40; i++) {
            input.dir = i > 12 ? DIR_E : DIR_NONE;
            if (i == 10)
                input.key = 0x3920;
            s->step(input);
            s->apply_picture();
            if (s->out.key_taken || s->out.keyboard_flush)
                input.key = 0;
            scene.publish(*s);
        }
        CHECK(scene.ready() && s->state.mode == MODE_PLAY && s->screen.player_visible);
        s->steps += 5;
        s->out = {};
        scene.publish(*s);
        auto before = scene.sample(0, false);
        s->state.level.scroll_x++;
        s->screen.player_x -= 16;
        s->steps++;
        s->out = {};
        out_level_view(&s->out, &s->state);
        scene.publish(*s);
        auto half = scene.sample(.5, true);
        CHECK(half.camera.x == 8 && scene.sample(0, false).camera.x == 16);
        CHECK(half.objects.size() == before.objects.size() + 10);
        CHECK(half.objects.back().position == before.objects.back().position);
        s->screen.player_x += 80;
        s->out = {};
        scene.publish(*s);
        auto jump = scene.sample(0, true);
        CHECK(jump.objects.back().id == half.objects.back().id);
        CHECK(jump.objects.back().position.x == half.objects.back().position.x + 80);
        // A slot can be freed and reused before the next publication.
        auto& shot = s->state.shots[0];
        shot.active = 1;
        shot.x = 40;
        shot.y = 64;
        shot.owner = SHOT_OWNER_DAVE;
        scene.publish(*s);
        auto first = scene.sample(0, true).objects.back();
        CHECK(first.id.slot == 2 + MONSTER_COUNT);
        s->steps++;
        s->out.spawned_shots = 1;
        shot.x += 6;
        scene.publish(*s);
        auto second = scene.sample(0, true).objects.back();
        CHECK(first.id != second.id && second.position.x == first.position.x + 6);
        s->state.seq.menu.pc = 1;
        scene.publish(*s);
        CHECK(!scene.ready());
        s->state.seq.menu.pc = 0;
        scene.publish(*s);
        CHECK(scene.ready() && scene.sample(0, true).epoch != half.epoch);

        // A replacement may use any frame count. The game still owns the
        // original four-frame cycle and its 13-retrace timing.
        auto& explosion = s->state.explosions[0];
        explosion = {};
        explosion.active = 1;
        explosion.life = 110;
        explosion.anim = 13;
        explosion.frame = 0;
        explosion.x = 80;
        explosion.y = 80;
        s->out = {};
        s->out.spawned_explosions = 1;
        scene.publish(*s);
        auto initial = scene.sample(0, false);
        auto find_explosion = [&](const def::SceneSample& sample) -> const def::PresentedObject& {
            auto it = std::find_if(sample.objects.begin(), sample.objects.end(), [&](const auto& object) {
                return object.animation &&
                       object.animation->clip == GameScene::explosion_clip(s->screen.mode);
            });
            CHECK(it != sample.objects.end());
            return *it;
        };
        auto initial_phase = find_explosion(initial).animation.value();
        CHECK(initial_phase.cycles == 0 && initial_phase.instance != 0);
        s->steps++;
        explosion.life = 104;
        s->out = {};
        scene.publish(*s);
        auto half_phase = find_explosion(scene.sample(.5, true)).animation.value();
        CHECK(half_phase.instance == initial_phase.instance);
        CHECK(std::abs(half_phase.cycles - 3. / 52.) < 1e-12);
        CHECK(find_explosion(scene.sample(0, false)).animation->cycles == 6. / 52.);
    }
}
