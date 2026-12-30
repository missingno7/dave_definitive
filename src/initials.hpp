#pragma once
#include <definitive/sdl_overlay.hpp>
#include <definitive/virtual_keys.hpp>
#include <array>
#include <deque>

namespace client {
// The native cursor may wait five retraces before polling. Retain each
// virtual press until the game takes it, including Backspace and Enter.
class Initials {
    def::VirtualKeyGrid grid_{40, 10};
    std::deque<SDL_Scancode> pending_;
    bool visible_{};

public:
    bool visible() const { return visible_; }
    void reset() {
        pending_.clear();
        visible_ = false;
        grid_.select(0);
    }
    void reveal() { visible_ = true; }
    SDL_Scancode next() const { return pending_.empty() ? SDL_SCANCODE_UNKNOWN : pending_.front(); }
    void consume() { if (!pending_.empty()) pending_.pop_front(); }

    def::Box box(def::Box safe, def::Box view, int row) const {
        const int h = std::min(safe.h / 3, safe.w * 2 / 5);
        const int w = std::min(safe.w, h * 4);
        const int bottom = safe.y + safe.h - h;
        const int field = view.y + (11 + 2 * row) * 8 * view.h / 200;
        return {safe.x + (safe.w - w) / 2, field >= bottom ? safe.y : bottom, w, h};
    }
    void press(int i) {
        if (!grid_.select(i) || pending_.size() >= 16) return;
        SDL_Scancode scan;
        if (i < 26) scan = SDL_Scancode(SDL_SCANCODE_A + i);
        else if (i < 35) scan = SDL_Scancode(SDL_SCANCODE_1 + i - 26);
        else scan = std::array{SDL_SCANCODE_0, SDL_SCANCODE_MINUS, SDL_SCANCODE_SPACE,
                              SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_RETURN}[i - 35];
        pending_.push_back(scan);
    }
    void pointer(def::Box area, int x, int y) {
        if (visible_) {
            if (auto i = grid_.hit(area, x, y, 2)) press(*i);
        }
        reveal();
    }
    void pad(int button) {
        reveal();
        switch (button) {
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: grid_.move(-1, 0); break;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: grid_.move(1, 0); break;
        case SDL_GAMEPAD_BUTTON_DPAD_UP: grid_.move(0, -1); break;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: grid_.move(0, 1); break;
        case SDL_GAMEPAD_BUTTON_SOUTH: press(grid_.selected()); break;
        case SDL_GAMEPAD_BUTTON_EAST:
            if (pending_.size() < 16) pending_.push_back(SDL_SCANCODE_BACKSPACE);
            break;
        case SDL_GAMEPAD_BUTTON_START: press(39); break;
        }
    }
    void draw(def::sdl::Overlay& ui, def::Box area) const {
        constexpr std::string_view chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZ1234567890-";
        for (int i = 0; i < grid_.count(); ++i) {
            const auto cell = grid_.cell(area, i, 2);
            const auto label = i < 37 ? chars.substr(i, 1) : i == 37 ? "Space" : i == 38 ? "Del" : "OK";
            ui.fill(cell, i == grid_.selected() ? def::Color{43, 91, 139} : def::Color{22, 28, 40});
            ui.text(cell, label, std::max(1, std::min(cell.h / 2, cell.w / 3)), {249, 251, 255});
        }
    }
};
} // namespace client
