#include "session.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>

#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr))                                                                                         \
            throw std::runtime_error(#expr);                                                                 \
    } while (0)

static void arbitration() {
    data_soundbank bank{};
    uint16_t tones[] = {200, 200, 200, 200};
    bank.sound_count = 2;
    for (unsigned i = 0; i < 2; ++i) {
        auto& sample = bank.sounds[i];
        sample.id = uint8_t(i + 1);
        sample.priority = uint8_t(2 - i);
        sample.rate = 2;
        sample.divisors = tones;
        sample.divisor_count = 4;
    }
    std::unique_ptr<sound_player, decltype(&sound_destroy)> speaker(sound_create(&bank, 48000),
                                                                    sound_destroy);
    CHECK(speaker);
    frame_output events{};
    auto apply = [&] {
        sound_apply(speaker.get(), &events);
        events.n_sounds = 0;
    };
    auto check = [&](int origin) {
        int16_t pcm{};
        DefSoundOrigin source{};
        CHECK(sound_render_located(speaker.get(), &pcm, &source, 1) == 1);
        CHECK(pcm != 0 && source.kind == DEF_SOUND_OBJECT && source.x == origin);
    };
    out_sound_at(&events, 1, def_sound_object(0, 0, 0, 0, 13, 0));
    out_sound(&events, SOUND_WAIT);
    apply();
    check(13);
    out_sound_at(&events, 2, def_sound_object(0, 0, 0, 0, 290, 0));
    out_sound(&events, SOUND_WAIT);
    apply();
    check(13); // lower priority ignored
    out_sound_at(&events, 1, def_sound_object(0, 0, 0, 0, 244, 0));
    apply();
    check(13); // old divisor still connected
    out_sound(&events, SOUND_WAIT);
    apply();
    check(244);
    out_sound(&events, SOUND_PAUSE);
    out_sound_at(&events, 2, def_sound_object(0, 0, 0, 0, 4, 0));
    out_sound(&events, SOUND_WAIT);
    apply();
    check(4);
    out_sound(&events, SOUND_RESUME);
    out_sound(&events, SOUND_WAIT);
    apply();
    check(244);
    out_sound(&events, 1);
    out_sound(&events, SOUND_WAIT);
    apply();
    int16_t pcm{};
    DefSoundOrigin origin{};
    CHECK(sound_render_located(speaker.get(), &pcm, &origin, 1) == 1 && pcm != 0 && origin.kind == DEF_SOUND_UNKNOWN);
}

int main(int argc, char** argv) {
    arbitration();
    if (argc == 1)
        return 0;
    settings cfg{};
    settings_default(&cfg);
    cfg.control[1] = 0;
    auto reference_cfg = cfg;
    auto a = std::make_unique<Session>(argv[1], cfg, fs::path{}, true);
    auto b = std::make_unique<Session>(argv[1], reference_cfg, fs::path{}, true);
    frame_input input{};
    input.dir = DIR_NONE;
    int left = 0, right = 0, center = 0;
    for (int tick = 0; tick < 4200; ++tick) {
        auto mono = a->step(input);
        auto reference = b->step(input);
        CHECK(std::equal(mono.begin(), mono.end(), reference.begin(), reference.end()));
        auto classic = b->stereo(false);
        auto spatial = a->stereo(true);
        CHECK(mono.size() == classic.size() && mono.size() == spatial.size());
        for (size_t i = 0; i < mono.size(); ++i) {
            float base = mono[i] / 32768.f;
            CHECK((classic[i] == def::Stereo{base, base}));
            auto l = std::abs(spatial[i].left), r = std::abs(spatial[i].right);
            CHECK(std::max(l, r) == std::abs(base));
            if (l > r)
                ++left;
            else if (l < r)
                ++right;
            else if (base != 0)
                ++center;
        }
        CHECK(std::memcmp(&a->state, &b->state, sizeof(game)) == 0);
        CHECK(std::memcmp(a->screen.pixels, b->screen.pixels, PRESENT_PIXELS) == 0);
    }
    std::cout << "positioned PCM frames left " << left << " right " << right << " centered " << center
              << std::endl;
    CHECK(left && right);
}
