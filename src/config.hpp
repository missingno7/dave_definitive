#pragma once
#include "input.hpp"
#include <definitive/sdl_configuration.hpp>

namespace client {
struct Values {
    settings native{};
    def::Filter filter = def::Filter::Nearest, pack_filter = def::Filter::Linear;
    def::FrameScale frame_scale = def::FrameScale::fit;
    def::sdl::TouchControls touch = def::sdl::TouchControls::automatic;
    int volume = 100;
    bool fullscreen{}, interpolate{}, hd{}, lighting = true, spatial{}, muted{}, pack_sounds{};
};

inline Values defaults() {
    Values v;
    settings_default(&v.native);
    v.native.control[1] = 0;
    return v;
}

using def::sdl::Standard;
using def::sdl::standard_field;
using Field = def::SettingField<Values>;
using MenuField = def::sdl::MenuField<Values>;
inline constexpr const char* video_modes[]{"CGA", "EGA", "VGA"};
inline constexpr std::array fields{
    standard_field<Standard::fullscreen, &Values::fullscreen, Values>(),
    standard_field<Standard::filter, &Values::filter, Values>(),
    [] {
        auto item = standard_field<Standard::filter, &Values::pack_filter, Values>();
        item.standard = Standard::custom;
        item.field.key = "pack_filter";
        item.field.number = def::SettingNumber::choices_of(std::span(def::filter_keys).first(2));
        return item;
    }(),
    standard_field<Standard::scale, &Values::frame_scale, Values>(),
    standard_field<Standard::interpolation, &Values::interpolate, Values>(),
    standard_field<Standard::pack_artwork, &Values::hd, Values>(),
    MenuField{Standard::custom, {"lighting", "Lighting", {def::SettingNumber::toggle},
        [](const Values& v) { return int(v.lighting); },
        [](Values& v, int on) { v.lighting = on != 0; }, "Lamps, fire and shadows of the artwork pack"},
        def::sdl::SettingsPage::picture},
    standard_field<Standard::volume, &Values::volume, Values>(),
    standard_field<Standard::mute, &Values::muted, Values>(),
    standard_field<Standard::directional_sound, &Values::spatial, Values>(),
    standard_field<Standard::pack_sounds, &Values::pack_sounds, Values>(),
    standard_field<Standard::touch_controls, &Values::touch, Values>(),
    MenuField{Standard::hidden, {"video_mode", "Video mode", def::SettingNumber::choices_of(video_modes),
        [](const Values& v) { return int(v.native.video_mode) - 1; },
        [](Values& v, int mode) { v.native.video_mode = int16_t(mode + 1); }}},
    MenuField{Standard::custom, {"speaker", "PC speaker", {def::SettingNumber::toggle},
        [](const Values& v) { return int(v.native.sound_enabled); },
        [](Values& v, int on) { v.native.sound_enabled = int16_t(on); }, "Original speaker setting"},
        def::sdl::SettingsPage::sound},
};

inline constexpr std::array touch_controls{
    def::sdl::TouchControl{"move", "Move", true, .25f, def::TouchShape::round, true},
    def::sdl::TouchControl{"jump", "Jump"},
    def::sdl::TouchControl{"jetpack", "Jetpack"},
    def::sdl::TouchControl{"fire", "Fire"},
};

using def::sdl::ActionBinding;
inline constexpr auto no_button = SDL_GAMEPAD_BUTTON_INVALID;
inline constexpr auto no_key = SDL_SCANCODE_UNKNOWN;
inline constexpr std::array actions{
    ActionBinding{"Up", SDL_SCANCODE_UP, no_key, SDL_GAMEPAD_BUTTON_DPAD_UP, no_button, "up"},
    ActionBinding{"Up-right", SDL_SCANCODE_PAGEUP, no_key, no_button, no_button, "up_right", true, false},
    ActionBinding{"Right", SDL_SCANCODE_RIGHT, no_key, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, no_button, "right"},
    ActionBinding{"Down-right", SDL_SCANCODE_PAGEDOWN, no_key, no_button, no_button, "down_right", true, false},
    ActionBinding{"Down", SDL_SCANCODE_DOWN, no_key, SDL_GAMEPAD_BUTTON_DPAD_DOWN, no_button, "down"},
    ActionBinding{"Down-left", SDL_SCANCODE_END, no_key, no_button, no_button, "down_left", true, false},
    ActionBinding{"Left", SDL_SCANCODE_LEFT, no_key, SDL_GAMEPAD_BUTTON_DPAD_LEFT, no_button, "left"},
    ActionBinding{"Up-left", SDL_SCANCODE_HOME, no_key, no_button, no_button, "up_left", true, false},
    ActionBinding{"Fire", SDL_SCANCODE_LCTRL, no_key, SDL_GAMEPAD_BUTTON_WEST, no_button, "fire"},
    ActionBinding{"Jetpack", SDL_SCANCODE_LALT, no_key, SDL_GAMEPAD_BUTTON_EAST, no_button, "jetpack"},
    ActionBinding{"Jump", SDL_SCANCODE_UP, no_key, SDL_GAMEPAD_BUTTON_SOUTH, no_button, "jump", false},
    ActionBinding{"Confirm", SDL_SCANCODE_RETURN, no_key, SDL_GAMEPAD_BUTTON_NORTH, no_button, "confirm", false},
    ActionBinding{"Back", SDL_SCANCODE_ESCAPE, no_key, SDL_GAMEPAD_BUTTON_BACK, no_button, "back", false},
    ActionBinding{"Menu", no_key, no_key, SDL_GAMEPAD_BUTTON_START, no_button, "menu", false},
};

// The native panel and the system Keys sheet edit the same ten BIOS scans.
using PadBindings = def::sdl::Actions<std::size_t, actions.size(), 1>;
class Bindings : public PadBindings {
    settings* native_{};
public:
    Bindings() : PadBindings(actions) {}
    using PadBindings::bind;
    void use_values(Values& v) { native_ = &v.native; }
    ActionBinding binding(std::size_t i) const {
        auto row = PadBindings::binding(i);
        row.key = i < BIND_COUNT ? keyboard_scancode(native_->keys[i]) : no_key;
        return row;
    }
    bool bind(std::size_t i, std::size_t, SDL_Scancode code) {
        const auto scan = keyboard_scan(code);
        if (!scan) return false;
        auto& keys = native_->keys;
        const auto displaced = keys[i];
        std::ranges::replace(keys, scan, displaced);
        keys[i] = scan;
        return true;
    }
    bool unbind_key(std::size_t i, std::size_t) {
        native_->keys[i] = 0;
        return true;
    }
    void reset_keys() {
        const auto initial = defaults();
        std::ranges::copy(initial.native.keys, native_->keys);
    }
    bool load_bindings(std::span<const ActionBinding> rows) {
        if (rows.size() != count) return false;
        std::array<ActionBinding, count> pad;
        std::ranges::copy(rows, pad.begin());
        auto loaded = defaults().native;
        for (std::size_t i = 0; i < count; ++i) {
            if (i < BIND_COUNT) {
                const auto code = pad[i].key;
                const auto scan = keyboard_scan(code);
                if (scan || code == no_key) loaded.keys[i] = scan;
            }
            pad[i].key = pad[i].alternate = no_key;
        }
        if (!PadBindings::load_bindings(pad)) return false;
        std::ranges::copy(loaded.keys, native_->keys);
        return true;
    }
};

using Configuration = def::sdl::Configuration<Values, Bindings>;
} // namespace client
