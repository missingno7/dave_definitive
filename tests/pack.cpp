#include "window.hpp"
#include <chrono>
#include <cstring>
#include <iostream>

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while (0)

namespace {
std::vector<def::Color> render(client::Window& window) {
    constexpr int width = 320, height = 240;
    window.draw_picture({0, 0, width, height});
    const SDL_Rect bounds{0, 0, width, height};
    const auto frame = def::sdl::read_pixels(window.display.renderer(), &bounds);
    std::vector<def::Color> pixels(width * height);
    CHECK(frame && frame->w == width && frame->h == height);
    CHECK(SDL_ConvertPixels(width, height, frame->format, frame->pixels, frame->pitch, SDL_PIXELFORMAT_RGBA32,
                            pixels.data(), width * 4));
    return pixels;
}

void compare(class Session& base, class Session& layered, std::span<const int16_t> pcm,
             std::span<const int16_t> layered_pcm, bool exact) {
    CHECK(std::ranges::equal(base.screen.pixels, layered.screen.pixels));
    CHECK(std::memcmp(&base.state, &layered.state, sizeof base.state) == 0);
    CHECK(base.out.n_draws == layered.out.n_draws && base.out.n_sounds == layered.out.n_sounds);
    CHECK(std::memcmp(base.out.draws, layered.out.draws, base.out.n_draws * sizeof(draw_cmd)) == 0);
    CHECK(std::ranges::equal(std::span(base.out.sounds).first(base.out.n_sounds),
                             std::span(layered.out.sounds).first(layered.out.n_sounds)));
    if (exact)
        CHECK(std::ranges::equal(pcm, layered_pcm));
}
} // namespace

int main(int argc, char** argv) try {
    CHECK(argc == 2);
    def::sdl::Runtime runtime{SDL_INIT_VIDEO | SDL_INIT_AUDIO};
    const auto work = fs::current_path() /
        ("named-pack-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    CHECK(fs::create_directory(work));
    struct Fixture {
        fs::path directory;
        ~Fixture() {
            std::error_code error;
            fs::remove_all(directory, error);
        }
    } fixture{work};
    Options base_opts;
    base_opts.data = argv[1];
    base_opts.frames = 0;
    client::Window base(base_opts, std::nullopt);
    auto catalog = dave_pack(*base.session, true);
    CHECK(catalog.find("vga/pickup/crystal-blue") && catalog.find("sound/jump"));
    dave_pack_views(catalog, base_opts.data);
    CHECK(!catalog.views.empty());
    const auto original = work / "original";
    def::export_pack(catalog, original);
    CHECK(fs::is_regular_file(original / "index.html"));
    const auto loaded = def::load_pack(catalog, original, def::sdl::read_pack_png);
    CHECK(loaded.contains_original_art && loaded.checks.size() == catalog.items().size());
    CHECK(loaded.replacements.empty());
    for (const auto& entry : loaded.checks) {
        const auto* item = catalog.find(entry.name);
        CHECK(item);
        if (entry.status != def::PackStatus::identical ||
            (!entry.original_pixels && item->kind != def::PackKind::layer))
            throw std::runtime_error(entry.name + " failed the export round trip: " + entry.detail);
    }

    def::PackCatalog sample("dave");
    auto brick = *catalog.find("vga/tile/empty");
    brick.period_ms = 250;
    brick.place_phase = true;
    const auto image = [&](def::Color color) {
        return std::make_shared<def::Image>(brick.width, brick.height,
                                            std::vector<def::Color>(brick.width * brick.height, color));
    };
    brick.frames = {image({48, 96, 80}), image({176, 88, 104})};
    const auto early = def::pack_animation(brick, 0., 1);
    const auto late = def::pack_animation(brick, .125, 1);
    const auto other = def::pack_animation(brick, 0., 2);
    CHECK(early && late && other && early->cycles != other->cycles);
    CHECK(def::ClipTimeline{}.frame(early->cycles, 2) != def::ClipTimeline{}.frame(late->cycles, 2));
    const auto brick_key = brick.binding;
    sample.add(std::move(brick));
    for (unsigned id = 1; id <= 12; ++id) {
        auto item = *catalog.find(sound_binding(id));
        item.sound.pcm.assign(Session::rate / 10, 1234);
        sample.add(std::move(item));
    }
    const auto changes = work / "changes";
    def::export_pack(sample, changes);
    const auto changed = def::load_pack(catalog, changes, def::sdl::read_pack_png);
    CHECK(changed.replacements.size() == 13 && changed.replacements.contains(brick_key));

    Options exact_opts = base_opts;
    exact_opts.pack_dirs = {changes, original};
    client::Window exact(exact_opts, changes / ".");
    CHECK(exact.pack_layers.size() == 2 && !exact.has_pack_art() && !exact.session->has_pack_audio());
    Options changed_opts = base_opts;
    changed_opts.pack_dirs = {changes};
    client::Window custom(changed_opts, original);
    CHECK(custom.pack_layers.size() == 2 && custom.has_pack_art() && custom.session->has_pack_audio());

    const auto broken = work / "broken";
    CHECK(fs::create_directories(broken / "layer-2"));
    def::export_pack(sample, broken / "layer-1");
    using enum def::TextWriteStatus;
    CHECK(def::write_text_file_atomic(broken / "pack-layers.txt", "layer-1\nlayer-2\n").status == Written);
    const auto manifest = broken / "layer-2/pack.json";
    CHECK(def::write_text_file_atomic(manifest, "{").status == Written);
    const auto empty = work / "empty";
    CHECK(fs::create_directory(empty));
    CHECK(def::write_text_file_atomic(empty / "pack-layers.txt", "").status == Written);
    Options recovering = base_opts;
    recovering.pack_dirs = {original};
    for (const auto& installed : {work / "missing", manifest / "not-a-directory", empty, broken}) {
        client::Window recovered(recovering, installed);
        CHECK(recovered.pack_layers.size() == 1 && !recovered.has_pack_art() && !recovered.session->has_pack_audio());
    }
    recovering.pack_dirs = {broken};
    bool rejected = false;
    try {
        client::Window invalid(recovering, std::nullopt);
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    CHECK(rejected);
    bool different_picture = false, different_sound = false, non_silent = false;
    frame_input input{};
    input.dir = DIR_NONE;
    for (unsigned tick = 0; tick < 2400; ++tick) {
        const auto pcm = base.session->step(input);
        const auto exact_pcm = exact.session->step(input, true, true);
        const auto custom_pcm = custom.session->step(input, true, true);
        base.session->apply_picture();
        exact.session->apply_picture();
        custom.session->apply_picture();
        compare(*base.session, *exact.session, pcm, exact_pcm, true);
        compare(*base.session, *custom.session, pcm, custom_pcm, false);
        different_sound |= !std::ranges::equal(pcm, custom_pcm);
        non_silent |= std::ranges::any_of(pcm, [](int16_t s) { return s != 0; });
        if (tick % 15 == 0) {
            base.publish();
            exact.publish();
            custom.publish();
            custom.presentation_seconds = tick * custom.session->period();
            const auto faithful = render(base);
            CHECK(faithful == render(exact));
            different_picture |= faithful != render(custom);
        } else {
            custom.publish();
        }
    }
    CHECK(non_silent && different_sound && different_picture);
    std::cout << catalog.items().size() << " items and " << catalog.views.size()
              << " captured contexts. Exported media, SDL pixels and native PCM match.\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
