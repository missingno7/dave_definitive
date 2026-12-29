#include "session.hpp"
#include <cstring>
#include <definitive/settings_file.hpp>

int main(int argc, char** argv) {
    if (argc != 4)
        return 2;
    const fs::path dir = argv[1];
    settings cfg{};
    settings_default(&cfg);
    cfg.video_mode = int16_t(std::stoi(argv[2]));
    const int n = std::stoi(argv[3]);
    auto s = std::make_unique<Session>(dir, cfg, dir / "DSCORES.DAV", false);
    auto native = def::read_text_file(dir / "native.bin", PRESENT_PIXELS);
    auto client = def::read_text_file(dir / "engine.bin", PRESENT_PIXELS);
    if (native.text.size() != PRESENT_PIXELS || client.text.size() != PRESENT_PIXELS)
        return 3;
    auto& screen = s->screen;
    std::memcpy(screen.pixels, native.text.data(), PRESENT_PIXELS);
    // Replace the native C port's phase-zero tiles with the observed DOS phase.
    if (n > 6 && screen.mode != DATA_MODE_EGA) {
        const auto id = int16_t(6 + ((2 + (n - 1) / 6) % 4));
        for (auto cmd : {draw_cmd{DRAW_TILE, 8, 7, id, 0}, draw_cmd{DRAW_TILE, 13, 9, id, 0}})
            if (!present_apply(&screen, &cmd, nullptr))
                return 4;
    }
    return std::memcmp(screen.pixels, client.text.data(), PRESENT_PIXELS) != 0;
}
