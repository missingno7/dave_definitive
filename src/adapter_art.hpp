#pragma once
#include "session.hpp"
#include <array>
#include <definitive/pack.hpp>
#include <vector>

// Packs usually paint one adapter. The names of the three match one to one, so what no layer gives for EGA or CGA is
// taken from its VGA twin: lamps as they are, pictures reduced to the colours of the adapter. The result is one more
// layer that belongs below all others, where anything made for the adapter itself wins.
def::PackLayer adapter_lights(const def::PackCatalog& catalog, std::span<const def::PackLayer> layers);
// Adds the pictures of one adapter. Says whether there are any.
bool add_adapter_art(def::PackLayer& twins, const def::PackCatalog& catalog, std::span<const def::PackLayer> layers,
                     unsigned mode, const def::Palette& palette);

// The colours of an adapter laid out in an ordered pattern that looks like any colour from a distance.
class Inks {
public:
    // Two dots for each pixel of the game: finer ones cannot be told apart, and a window does not hit them evenly.
    static constexpr int fineness = 2;
    explicit Inks(std::span<const def::Color> inks) : inks_(inks.begin(), inks.end()), mixtures_(1 << 15), known_(1 << 15) {}
    def::Color operator()(def::Color color, int x, int y);
    // Whether a dot is seen in a light from 0 to 1. The dark takes the brightest inks first, so a little of it does much.
    static bool lit(float light, int x, int y) { return light * 1.25f * places > place(x, y) + .5f; }

private:
    static constexpr int side = 4, places = side * side;
    using Mixture = std::array<std::uint8_t, places>;
    std::vector<def::Color> inks_;
    std::vector<Mixture> mixtures_; // for five bits of each channel, filled when first asked for
    std::vector<bool> known_;
    static int place(int x, int y) {
        static constexpr int order[places]{0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
        return order[(y % side) * side + x % side];
    }
    std::uint8_t nearest(double r, double g, double b) const;
    const Mixture& mixture(def::Color color);
};
inline std::span<const def::Color> adapter_inks(const def::Palette& palette, unsigned mode) {
    return std::span<const def::Color>(palette).first(mode == DATA_MODE_CGA ? 4 : 16);
}
