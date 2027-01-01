extern "C" {
#define _Static_assert static_assert
#include "data.h"
#undef _Static_assert
}

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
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
}

int main(int argc, char** argv) try {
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
    raw.back() ^= 1;
    if (data_load_all(raw.data(), raw.size(), raw_ega.data(), raw_ega.size(), &corrupt.data, error, sizeof error))
        throw std::runtime_error("Accepted a changed load image");
    std::cout << "Both Dave editions have the same decoded executable and EGA data.\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
