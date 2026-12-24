#pragma once
// A Layout describes the controller a phone should show. Games build one and
// hand it to Server::set_layout(); the phone page draws it. The phone knows
// nothing about games: it only knows these control types.
//
//   server.set_layout(net::Layout{}
//                         .set_title("RED LIGHT")
//                         .button("walk", "HOLD TO WALK", net::ButtonStyle::Hold, net::Size::Huge));
//
// Inputs come back as ButtonInput / StickInput / FormInput events (events.hpp),
// tagged with the control's id.

#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace net {

enum class Orientation { Any, Portrait, Landscape };
enum class ButtonStyle { Tap, Hold };  // only changes the look/feel; both send down + up
enum class Size { Normal, Big, Huge };

struct ButtonSpec {
    std::string id;
    std::string label;
    ButtonStyle style = ButtonStyle::Tap;
    Size size = Size::Normal;
    std::string color;    // CSS colour like "#ff3caa"; empty = default
    bool submit = false;  // also sends a FormInput with every field's value
};

struct JoystickSpec {
    std::string id;
    std::string label;  // shown in the middle of the stick, may be empty
};

struct TextFieldSpec {
    std::string id;
    std::string label;
    std::string placeholder;
    int max_length = 12;
};

struct ChoiceSpec {
    std::string id;
    std::string label;
    std::vector<std::string> options;
    int selected = 0;
};

struct LabelSpec {
    std::string text;  // plain text shown on the phone
};

using Control = std::variant<ButtonSpec, JoystickSpec, TextFieldSpec, ChoiceSpec, LabelSpec>;

struct Layout {
    std::string title;
    Orientation orientation = Orientation::Any;
    std::vector<Control> controls;

    // Builder helpers: each returns *this so calls can be chained.
    Layout& set_title(std::string text) {
        title = std::move(text);
        return *this;
    }
    Layout& landscape() {
        orientation = Orientation::Landscape;
        return *this;
    }
    Layout& portrait() {
        orientation = Orientation::Portrait;
        return *this;
    }
    Layout& button(std::string id, std::string label, ButtonStyle style = ButtonStyle::Tap,
                   Size size = Size::Normal, std::string color = {}) {
        controls.emplace_back(
            ButtonSpec{std::move(id), std::move(label), style, size, std::move(color), false});
        return *this;
    }
    Layout& submit_button(std::string id, std::string label, std::string color = {}) {
        controls.emplace_back(ButtonSpec{std::move(id), std::move(label), ButtonStyle::Tap, Size::Big,
                                         std::move(color), true});
        return *this;
    }
    Layout& joystick(std::string id, std::string label = {}) {
        controls.emplace_back(JoystickSpec{std::move(id), std::move(label)});
        return *this;
    }
    Layout& text_field(std::string id, std::string label, std::string placeholder = {},
                       int max_length = 12) {
        controls.emplace_back(
            TextFieldSpec{std::move(id), std::move(label), std::move(placeholder), max_length});
        return *this;
    }
    Layout& choice(std::string id, std::string label, std::vector<std::string> options,
                   int selected = 0) {
        controls.emplace_back(
            ChoiceSpec{std::move(id), std::move(label), std::move(options), selected});
        return *this;
    }
    Layout& label(std::string text) {
        controls.emplace_back(LabelSpec{std::move(text)});
        return *this;
    }
};

}  // namespace net
