#pragma once
#include <definitive/scene.hpp>
#include <definitive/overlay.hpp>
#include <definitive/media.hpp>
#include <string>

struct present;

// Logical screen-space draws persist until erased, even when a step
// produces no commands. Keep the two HUD bands separate from the camera.
struct PageArt {
    enum class Kind : unsigned { Status = 1, Digit, Border, Glyph, Picture, Title, Fuel, Warp, Masked };
    def::SceneSample hud, tiles, overlay;
    std::uint64_t epoch{};
    bool window{};
    def::Box panel{}; // the last text window over the field of play, also while a prompt below it is open

    void reset();
    void status(const present&, int set, int frame, int id, int x, int y);
    void digit(const present&, int id, int x, int y);
    void borders(unsigned mode);
    void tile(unsigned mode, int col, int row, int id);
    void glyph(unsigned mode, int x, int y, unsigned ch, bool inverse);
    void picture(const present&, unsigned id, int x, int y, bool title);
    void masked(const present&, int id, int mask, int x, int y);

    static bool owns(std::uint64_t asset) { return asset >> 56; }
    static std::uint64_t key(Kind kind, unsigned mode, unsigned id = 0);
    static def::Sprite sprite(const present&, std::uint64_t asset);
    static std::string stem(std::uint64_t asset);
    static bool transparent(std::uint64_t asset);
};
