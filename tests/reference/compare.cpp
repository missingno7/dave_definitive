#include "session.hpp"
#include <algorithm>
#include <iostream>

extern "C" int reference_init(const data_bundle*, unsigned);
extern "C" const uint8_t* reference_frame(const frame_output*);

int main(int argc, char** argv) {
    if (argc != 2)
        return 2;
    auto source = std::make_unique<Assets>(argv[1]);
    for (int mode = 1; mode <= 3; ++mode) {
        settings cfg{};
        settings_default(&cfg);
        cfg.video_mode = mode;
        cfg.control[1] = 0;
        auto s = std::make_unique<Session>(argv[1], cfg, fs::path{}, false);
        if (!reference_init(&source->data, mode - 1) || !reference_frame(&s->out))
            return 3;
        frame_input input{};
        input.dir = DIR_NONE;
        for (int i = 1; i <= 20000; ++i) {
            s->step(input);
            s->apply_picture();
            const auto* expect = reference_frame(&s->out);
            if (!expect)
                return 4;
            const auto* pixels = s->screen.pixels;
            auto [actual, original] = std::mismatch(pixels, pixels + PRESENT_PIXELS, expect);
            if (actual != pixels + PRESENT_PIXELS) {
                std::cerr << "Mode " << mode << " retrace " << i << " index " << (actual - pixels)
                          << " expected " << int(*original) << " got " << int(*actual) << '\n';
                return 1;
            }
        }
        std::cout << "Mode " << mode << ": 20000 matching retraces\n";
    }
}
