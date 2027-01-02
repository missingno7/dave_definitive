extern "C" {
#define _Static_assert static_assert
#include "internal.h"
#undef _Static_assert
}

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
std::vector<uint8_t> read(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("Could not read " + path.string());
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

struct Bundle {
    data_bundle data{};
    ~Bundle() { data_bundle_free(&data); }
};

void check_decoder_edges() {
    // One 256x255 VGA sprite. The packet crossing the decoder's bank
    // boundary emits a spare byte at 0xff00 before the next packet overwrites it.
    constexpr std::size_t boundary = 0xff00;
    std::vector<uint8_t> source(12 + 256 * 255);
    source[0] = 1;   // resource count
    source[4] = 8;   // first resource offset
    source[9] = 1;   // width, little-endian 0x0100
    source[10] = 255;
    for (std::size_t i = 12; i < source.size(); ++i)
        source[i] = uint8_t(i % 113);
    auto emitted = source;
    emitted.insert(emitted.begin() + boundary, 239);
    std::vector<uint8_t> compressed;
    for (unsigned shift = 0; shift < 32; shift += 8)
        compressed.push_back(uint8_t(source.size() >> shift));
    for (std::size_t at = 0; at < emitted.size();) {
        const auto end = at <= boundary ? boundary + 1 : emitted.size();
        const auto run = at == 0 ? 1u : std::min<std::size_t>(128, end - at);
        compressed.push_back(uint8_t(127 + run));
        compressed.insert(compressed.end(), emitted.begin() + at, emitted.begin() + at + run);
        at += run;
    }
    compressed.push_back(128); // the game stops before this incomplete packet
    struct Tileset {
        data_tileset data{};
        ~Tileset() { data_tileset_free(&data); }
    } tileset;
    char error[256]{};
    if (!data_decode_rle_tileset(compressed.data(), compressed.size(), 8, &tileset.data, error, sizeof error))
        throw std::runtime_error(error);
    if (tileset.data.resource_count != 1)
        throw std::runtime_error("Expected one synthetic tileset resource");
    const auto& sprite = tileset.data.resources[0];
    if (sprite.width != 256 || sprite.height != 255 ||
        !std::equal(source.begin() + 12, source.end(), sprite.pixels, sprite.pixels + sprite.pixel_count))
        throw std::runtime_error("VGA expansion lost the paragraph overwrite");

    const uint8_t short_bank[16] = {'S', 'P', 'K', 0, 16};
    data_soundbank sounds{};
    if (data_decode_sounds(short_bank, sizeof short_bank, &sounds, error, sizeof error)) {
        data_soundbank_free(&sounds);
        throw std::runtime_error("Accepted a speaker header without a directory");
    }

    // A neighbor of the collision table can have both the solid bit and high bits set.
    constexpr int spilled_tile = -7;
    constexpr unsigned word = 0x02cc + 2 * spilled_tile;
    std::vector<uint8_t> rule_image(65536);
    rule_image[word] = 1;
    rule_image[word + 1] = 1;
    data_layout layout{};
    layout.far[0] = {4096, 4096 + DEMO_BANK_BYTES};
    layout.far[1] = {4096 + DEMO_BANK_BYTES, 4096 + DEMO_BYTES};
    layout.levels_offset = 32768;
    resources rules{};
    if (!data_load_game_from_image(rule_image.data(), rule_image.size(), &layout, &rules, error, sizeof error))
        throw std::runtime_error(error);
    if (rules.collision[uint8_t(spilled_tile)] != 0x101)
        throw std::runtime_error("Collision decoder lost bits from the word beside the table");
}

void check_demo_streams(const resources& rules) {
    const auto& bytes = rules.demos;
    const unsigned count = bytes[0];
    // The random choice includes the word behind the last demo.
    for (unsigned demo = 0; demo <= count; ++demo) {
        const auto limit = demo == count ? DEMO_BYTES : DEMO_BANK_BYTES;
        int position = bytes[4 * demo + 4] | bytes[4 * demo + 5] << 8;
        if (position >= limit || bytes[position++] >= LEVEL_COUNT)
            throw std::runtime_error("Invalid demo start");
        while (position < limit && bytes[position] != '0')
            position += bytes[position] == ' ' ? 2 : 1;
        if (position >= limit)
            throw std::runtime_error("A demo runs past its data");
    }
}
}

int main(int argc, char** argv) try {
    if (argc == 2 && std::string_view(argv[1]) == "--synthetic") {
        check_decoder_edges();
        return 0;
    }
    if (argc != 3) throw std::runtime_error("Expected the packed and unpacked data folders");
    const auto packed = std::filesystem::path(argv[1]);
    const auto unpacked = std::filesystem::path(argv[2]);
    const auto program = read(packed / "DAVE.EXE");
    const auto ega = read(packed / "EGADAVE.DAV");
    auto raw = read(unpacked / "DAVE.EXE");
    const auto raw_ega = read(unpacked / "EGADAVE.DAV");
    Bundle first, second, corrupt;
    char error[256]{};
    if (!data_load_all(program.data(), program.size(), ega.data(), ega.size(), &first.data, error, sizeof error) ||
        !data_load_all(raw.data(), raw.size(), raw_ega.data(), raw_ega.size(), &second.data, error, sizeof error))
        throw std::runtime_error(error);
    if (!std::equal(raw.begin(), raw.end(), first.data.unpacked_exe,
                    first.data.unpacked_exe + first.data.unpacked_exe_size) || raw_ega != ega)
        throw std::runtime_error("The original editions decode to different inputs");
    check_demo_streams(first.data.game);
    raw.back() ^= 1;
    if (data_load_all(raw.data(), raw.size(), raw_ega.data(), raw_ega.size(), &corrupt.data, error, sizeof error))
        throw std::runtime_error("Accepted a changed load image");
    std::cout << "Both Dave editions have the same decoded executable and EGA data.\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
