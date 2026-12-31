#pragma once
#include <definitive/sdl_touch_editor.hpp>
#include <definitive/settings_file.hpp>
#include <definitive/touch_pad.hpp>
#include <definitive/touch_placement.hpp>

extern "C" {
#include "input.h"
}

namespace client {

// Keep the old control indices and reference sizes when reading a saved layout.
class TouchControls {
public:
    explicit TouchControls(bool visible = false) : seen_(visible) {}

    void load(const std::filesystem::path& path) {
        const auto stored = def::read_text_file(path, 4096);
        if (stored.status == def::TextReadStatus::Loaded) {
            customized_ = layout_.restore(stored.text);
            if (!customized_) SDL_Log("Ignoring invalid touch layout");
        }
    }

    bool save(const std::filesystem::path& path) const {
        return def::write_text_file_atomic(path, layout_.save()).status == def::TextWriteStatus::Written;
    }

    void project(def::Box area) { project(area, area, area); }

    void project(def::Box area, def::Box safe, def::Box picture) {
        layout_.project(area, 1.0);
        editor_.safe_area(safe);
        if (editing() || (area == area_ && safe == safe_ && picture == picture_)) return;
        area_ = area;
        safe_ = safe;
        picture_ = picture;
        if (!customized_) {
            constexpr std::array diameters{.21f, .15f, .15f};
            const auto buttons = def::touch::thumb_controls(safe, picture, diameters);
            if (buttons.size() != diameters.size()) return;
            const int size = std::max(1, std::min(safe.w, safe.h) / 8);
            const int padding = std::max(1, safe.h / 40);
            const int gutter = safe.x + safe.w - picture.x - picture.w;
            const int menu_size = gutter >= safe.h / 12 + padding ? std::min(size, gutter - padding) : size;
            automatic_.emplace(safe, std::vector<def::Box>{
                {safe.x + padding, safe.y + safe.h - 2 * size - padding, 2 * size, 2 * size},
                buttons[0], buttons[2], buttons[1],
                {safe.x + safe.w - menu_size - padding, safe.y + padding, menu_size, menu_size}});
        }
        pad_.reset();
        pad_.set_stick(def::touch::circle_in(bounds(stick)));
    }

    def::Box bounds(std::size_t control) const { return play_layout().screen(control); }

    void pointer(const def::sdl::Pointer& event, bool menu_open) {
        using def::sdl::Phase;
        seen_ |= event.finger;
        tapped_ |= event.finger && event.phase == Phase::down && !menu_open && !layout_.editing() &&
                   !bounds(menu).contains(event.x, event.y);
        if (layout_.editing()) {
            if (editor_.pointer(layout_, event)) {
                customized_ = true;
                save_requested_ = true;
                pad_.set_stick(def::touch::circle_in(bounds(stick)));
            }
            return;
        }
        if (!event.finger || menu_open) return;
        std::array<def::touch::Circle, count> targets{};
        std::array<bool, count> enabled{};
        for (std::size_t i = jump; i < count; ++i) {
            targets[i] = def::touch::circle_in(bounds(i));
            enabled[i] = !play_layout().hidden(i);
        }
        const auto home = bounds(stick);
        const auto side = def::touch::thumb_side(safe_, home.x + home.w * .5f);
        switch (event.phase) {
        case Phase::down:
            pad_.down(event.id, float(event.x), float(event.y), targets, enabled,
                      !play_layout().hidden(stick) && side.contains(event.x, event.y));
            break;
        case Phase::move: pad_.move(event.id, float(event.x), float(event.y), targets, enabled, 0); break;
        case Phase::up: pad_.up(event.id); break;
        case Phase::cancel: pad_.cancel(event.id); break;
        }
        if (pad_.held(menu)) {
            menu_requested_ = true;
            pad_.reset();
        }
    }

    // A finger anywhere but on Menu, for the screens where the original waits for any key.
    bool tapped() const { return tapped_; }
    void forget_tap() { tapped_ = false; }
    bool take_menu_request() { return std::exchange(menu_requested_, false); }
    bool take_save_request() { return std::exchange(save_requested_, false); }

    void clear() {
        pad_.reset();
        editor_.lost(layout_);
        menu_requested_ = save_requested_ = false;
    }

    bool editing() const { return layout_.editing(); }
    bool visible() const { return seen_ || editing(); }
    void begin_edit() { layout_.begin(); pad_.reset(); }
    void cancel_edit() { layout_.finish(false); editor_.lost(layout_); pad_.reset(); }

    void draw(def::sdl::Overlay& ui, bool flying = false) {
        if (!visible()) return;
        const std::array<std::string_view, count> labels{"Move", flying ? "UP" : "JUMP", "Jetpack", "Fire", "Menu"};
        const std::array<bool, count> held{
            pad_.stick_active(), pad_.held(jump), pad_.held(jetpack), pad_.held(fire), pad_.held(menu)};
        editor_.draw(ui, play_layout(), labels, held, pad_.stick_view(), true);
    }

    void apply(frame_input& sample, bool can_climb = false, bool flying = false) {
        const auto move = pad_.directions();
        const bool jumping = pad_.held(jump);
        const bool up = jumping || (move.up && (can_climb || flying));
        const bool down = !up && move.down;
        if (move.up && can_climb && !flying && !jumping) sample.dir = DIR_N;
        else if (move.left || move.right || up || down) {
            sample.dir = move.left ? (up ? DIR_NW : down ? DIR_SW : DIR_W)
                : move.right ? (up ? DIR_NE : down ? DIR_SE : DIR_E) : up ? DIR_N : DIR_S;
        }
        sample.jump |= pad_.held(jetpack);
        sample.fire |= pad_.held(fire);
        pad_.consume();
    }

private:
    enum Control { stick, jump, jetpack, fire, menu, count };
    def::TouchLayout& play_layout() { return automatic_ && !customized_ && !editing() ? *automatic_ : layout_; }
    const def::TouchLayout& play_layout() const { return automatic_ && !customized_ && !editing() ? *automatic_ : layout_; }

    def::TouchLayout layout_{{0, 0, 1000, 600}, {{32, 340, 250, 220}, {640, 380, 100, 100},
                                                  {760, 420, 120, 120}, {850, 300, 120, 100},
                                                  {830, 160, 120, 100}}};
    std::optional<def::TouchLayout> automatic_;
    def::touch::Pad<count> pad_;
    def::sdl::TouchEditor editor_{stick};
    def::Box area_{}, safe_{}, picture_{};
    bool tapped_{};
    bool seen_{}, customized_{}, menu_requested_{}, save_requested_{};
};

} // namespace client
