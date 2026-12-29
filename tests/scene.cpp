#include "scene.hpp"
#include <cstring>
#include <iostream>
#include <set>
#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr))                                                                                         \
            throw std::runtime_error(#expr);                                                                 \
    } while (0)

int main(int argc, char** argv) {
    if (argc != 2)
        return 2;
    for (int mode = 1; mode <= 3; mode++) {
        settings cfg{};
        settings_default(&cfg);
        cfg.video_mode = mode;
        cfg.control[1] = 0;
        auto create = [&] { return std::make_unique<Session>(argv[1], cfg, fs::path{}, false); };
        auto s = create(), reference = create();
        GameScene scene;
        frame_input input{};
        input.dir = DIR_NONE;
        std::set<uint64_t> checked;
        int scenes = 0, subpixel = 0;
        for (int i = 0; i < 4200; i++) {
            s->step(input);
            reference->step(input);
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
        s = create();
        scene = {};
        for (int i = 0; i < 40; i++) {
            input.dir = i > 12 ? DIR_E : DIR_NONE;
            if (i == 10)
                input.key = 0x3920;
            input.menu_key = input.key >> 8;
            s->step(input);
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
        CHECK(jump.objects.back().id != half.objects.back().id);
        CHECK(jump.objects.back().position.x == half.objects.back().position.x + 80);
        // A slot can be freed and reused before the next publication.
        auto& shot = s->state.shots[0];
        shot.active = 1;
        shot.x = 40;
        shot.y = 64;
        shot.kind = SHOT_KIND_DAVE;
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
    }
}
