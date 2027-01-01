#pragma once
#include <definitive/sdl_pointer.hpp>
#include <definitive/touch_layout.hpp>
#include <definitive/touch_pad.hpp>
#include <definitive/touch_placement.hpp>

extern "C" {
#include "input.h"
}

namespace client {
class TouchControls {
public:
    enum Control { stick, jump, jetpack, fire, count };

    void layout(const def::TouchLayout& model, def::Box safe) {
        stick_box_ = model.screen(stick);
        fixed_ = model.fixed_stick();
        safe_ = safe;
        for (std::size_t i = 0; i < count; ++i) {
            enabled_[i] = !model.hidden(i);
            targets_[i] = def::touch::circle_in(model.screen(i));
        }
        pad_.set_stick(targets_[stick]);
    }

    void pointer(const def::sdl::Pointer& event) {
        using def::sdl::Phase;
        if (!event.finger) return;
        const auto area = fixed_ ? stick_box_ : def::touch::thumb_side(safe_, targets_[stick].x);
        switch (event.phase) {
        case Phase::down: {
            auto buttons = enabled_;
            buttons[stick] = false;
            pad_.down(event.id, float(event.x), float(event.y), targets_, buttons,
                      enabled_[stick] && area.contains(event.x, event.y), fixed_);
            break;
        }
        case Phase::move: pad_.move(event.id, float(event.x), float(event.y), targets_, enabled_, 0); break;
        case Phase::up: pad_.up(event.id); break;
        case Phase::cancel: pad_.cancel(event.id); break;
        }
    }

    bool tapped() const { return tapped_; }
    void tap_picture() { tapped_ = true; }
    bool held(std::size_t control) const { return pad_.held(control); }
    void forget_tap() { tapped_ = false; }
    void clear() { pad_.reset(); tapped_ = false; }
    def::touch::StickView stick_view() const { return pad_.stick_view(); }

    void sample(frame_input& sample, bool can_climb = false, bool flying = false) const {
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
    }

    void consume() { pad_.consume(); }

private:
    def::touch::Pad<count> pad_;
    def::Box stick_box_{};
    std::array<def::touch::Circle, count> targets_{};
    std::array<bool, count> enabled_{};
    def::Box safe_{};
    bool fixed_{}, tapped_{};
};
} // namespace client
