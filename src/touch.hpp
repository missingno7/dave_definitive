#pragma once
#include <definitive/sdl_actions.hpp>
#include <definitive/sdl_touch_editor.hpp>
#include <definitive/settings_file.hpp>

namespace client {

// Touch publishes logical actions through the same frame sample as keyboard input.
class TouchControls {
public:
    enum class Action { left, right, up, down, jetpack, fire, menu, count };
    static constexpr std::size_t count = static_cast<std::size_t>(Action::count);
    using Input = def::sdl::Actions<Action, count>;

    explicit TouchControls(bool visible = false)
        : input_(bindings, def::sdl::Directions<Action>{Action::left, Action::right, Action::up, Action::down}),
          layout_({0, 0, 1000, 600}, {{32, 340, 250, 220}, {640, 380, 100, 100},
                                     {760, 420, 120, 120}, {850, 300, 120, 100},
                                     {830, 160, 120, 100}}), seen_(visible) {}

    void load(const std::filesystem::path& path) {
        const auto stored = def::read_text_file(path, 4096);
        if (stored.status == def::TextReadStatus::Loaded && !layout_.restore(stored.text))
            SDL_Log("Ignoring invalid touch layout");
    }

    bool save(const std::filesystem::path& path) const {
        return def::write_text_file_atomic(path, layout_.save()).status == def::TextWriteStatus::Written;
    }

    void project(def::Box area) {
        ui_area_ = area;
        layout_.project(area, 1.0);
        editor_.safe_area(area);
    }

    void pointer(const def::sdl::Pointer& event, bool menu) {
        seen_ |= event.finger;
        if (layout_.editing()) {
            if (event.phase == def::sdl::Phase::down)
                editor_pointer_ = event.id;
            if (editor_.pointer(layout_, event))
                save_requested_ = true;
            if (event.phase == def::sdl::Phase::up || event.phase == def::sdl::Phase::cancel)
                editor_pointer_.reset();
            return;
        }
        if (!event.finger)
            return;
        if (menu)
            return;
        const int radius = std::max(48, std::min(ui_area_.w, ui_area_.h) / 8);
        const def::sdl::FloatingStick floating{0, {ui_area_.x, ui_area_.y, ui_area_.w * 3 / 5, ui_area_.h}, radius};
        input_.pointer(event, layout_, controls, floating);
        if (input_.pressed(Action::menu)) {
            menu_requested_ = true;
            input_.clear();
        }
    }

    bool take_menu_request() { return std::exchange(menu_requested_, false); }
    bool take_save_request() { return std::exchange(save_requested_, false); }

    void clear() {
        input_.clear();
        if (editor_pointer_) {
            editor_.pointer(layout_, {def::sdl::Phase::cancel, *editor_pointer_, 0, 0, true});
            editor_pointer_.reset();
        }
        layout_.lost();
        menu_requested_ = save_requested_ = false;
    }

    bool editing() const { return layout_.editing(); }
    bool visible() const { return seen_ || editing(); }
    void begin_edit() {
        layout_.begin();
        input_.clear();
    }
    void cancel_edit() {
        layout_.finish(false);
        input_.clear();
        editor_pointer_.reset();
    }

    void draw(def::sdl::Overlay& ui) {
        if (!visible())
            return;
        static constexpr std::array<std::string_view, 5> labels{
            "Move", "Up", "Jetpack", "Fire", "Menu"};
        std::array<bool, 5> held{
            input_.held(Action::left) || input_.held(Action::right) || input_.held(Action::up) ||
                input_.held(Action::down),
            input_.held(Action::up), input_.held(Action::jetpack), input_.held(Action::fire),
            input_.held(Action::menu)};
        editor_.draw(ui, layout_, labels, held, input_.floating_stick(), true);
    }

    void apply(frame_input& sample) {
        auto held = [&](Action a) { return input_.held(a); };
        const bool left = held(Action::left), right = held(Action::right);
        const bool up = held(Action::up), down = held(Action::down);
        if (left || right || up || down) {
            sample.dir = left ? (up ? DIR_NW : down ? DIR_SW : DIR_W)
                              : right ? (up ? DIR_NE : down ? DIR_SE : DIR_E)
                                      : up ? DIR_N : DIR_S;
        }
        sample.jump |= held(Action::jetpack);
        sample.fire |= held(Action::fire);
        input_.consume();
    }

private:
    static constexpr std::array<def::sdl::ActionBinding, count> bindings{{
        {"Left", SDL_SCANCODE_UNKNOWN, SDL_SCANCODE_UNKNOWN, SDL_GAMEPAD_BUTTON_INVALID},
        {"Right", SDL_SCANCODE_UNKNOWN, SDL_SCANCODE_UNKNOWN, SDL_GAMEPAD_BUTTON_INVALID},
        {"Up", SDL_SCANCODE_UNKNOWN, SDL_SCANCODE_UNKNOWN, SDL_GAMEPAD_BUTTON_INVALID},
        {"Down", SDL_SCANCODE_UNKNOWN, SDL_SCANCODE_UNKNOWN, SDL_GAMEPAD_BUTTON_INVALID},
        {"Jetpack", SDL_SCANCODE_UNKNOWN, SDL_SCANCODE_UNKNOWN, SDL_GAMEPAD_BUTTON_INVALID},
        {"Fire", SDL_SCANCODE_UNKNOWN, SDL_SCANCODE_UNKNOWN, SDL_GAMEPAD_BUTTON_INVALID},
        {"Menu", SDL_SCANCODE_UNKNOWN, SDL_SCANCODE_UNKNOWN, SDL_GAMEPAD_BUTTON_INVALID},
    }};
    using Control = Input::Control;
    static constexpr std::array<Control, 5> controls{{
        def::sdl::Directions<Action>{Action::left, Action::right, Action::up, Action::down},
        Action::up, Action::jetpack, Action::fire, Action::menu
    }};
    Input input_;
    def::TouchLayout layout_;
    def::sdl::TouchEditor editor_{0};
    def::Box ui_area_{0, 0, 1, 1};
    std::optional<Uint64> editor_pointer_;
    bool seen_{}, menu_requested_{}, save_requested_{};
};

} // namespace client
