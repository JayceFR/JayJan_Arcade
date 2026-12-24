#include "protocol.hpp"

#include <algorithm>
#include <nlohmann/json.hpp>

namespace net::protocol {

using nlohmann::json;

namespace {

constexpr std::size_t kMaxString = 64;  // phones are untrusted: cap what we accept

std::string clip(std::string text) {
    if (text.size() > kMaxString) text.resize(kMaxString);
    return text;
}

const char* to_string(Orientation o) {
    switch (o) {
        case Orientation::Portrait: return "portrait";
        case Orientation::Landscape: return "landscape";
        default: return "any";
    }
}

const char* to_string(Size s) {
    switch (s) {
        case Size::Big: return "big";
        case Size::Huge: return "huge";
        default: return "normal";
    }
}

// One overload per control type; std::visit picks the right one.
json to_json(const ButtonSpec& b) {
    return {{"kind", "button"},
            {"id", b.id},
            {"label", b.label},
            {"style", b.style == ButtonStyle::Hold ? "hold" : "tap"},
            {"size", to_string(b.size)},
            {"color", b.color},
            {"submit", b.submit}};
}
json to_json(const JoystickSpec& j) { return {{"kind", "joystick"}, {"id", j.id}, {"label", j.label}}; }
json to_json(const TextFieldSpec& t) {
    return {{"kind", "text"},
            {"id", t.id},
            {"label", t.label},
            {"placeholder", t.placeholder},
            {"maxLength", t.max_length}};
}
json to_json(const ChoiceSpec& c) {
    return {{"kind", "choice"},
            {"id", c.id},
            {"label", c.label},
            {"options", c.options},
            {"selected", c.selected}};
}
json to_json(const LabelSpec& l) { return {{"kind", "label"}, {"text", l.text}}; }

}  // namespace

std::string layout_message(const Layout& layout) {
    json controls = json::array();
    for (const Control& control : layout.controls) {
        controls.push_back(std::visit([](const auto& c) { return to_json(c); }, control));
    }
    return json{{"type", "layout"},
                {"title", layout.title},
                {"orientation", to_string(layout.orientation)},
                {"controls", controls}}
        .dump();
}

std::string status_message(std::string_view text) {
    return json{{"type", "status"}, {"text", text}}.dump();
}

std::string vibrate_message(int milliseconds) {
    return json{{"type", "vibrate"}, {"ms", std::clamp(milliseconds, 0, 2000)}}.dump();
}

std::optional<Event> parse_phone_message(PlayerId id, std::string_view text) {
    const json msg = json::parse(text, nullptr, /*allow_exceptions=*/false);
    if (msg.is_discarded() || !msg.is_object()) return std::nullopt;

    try {  // .at() / .get() throw if a field is missing or the wrong type
        const std::string type = msg.at("type").get<std::string>();

        if (type == "button") {
            return ButtonInput{id, clip(msg.at("id").get<std::string>()), msg.at("down").get<bool>()};
        }
        if (type == "stick") {
            const float x = std::clamp(msg.at("x").get<float>(), -1.0f, 1.0f);
            const float y = std::clamp(msg.at("y").get<float>(), -1.0f, 1.0f);
            return StickInput{id, clip(msg.at("id").get<std::string>()), x, y};
        }
        if (type == "form") {
            FormInput form{id, clip(msg.at("id").get<std::string>()), {}};
            const json& values = msg.at("values");
            if (!values.is_object()) return std::nullopt;
            for (const auto& [key, value] : values.items()) {
                if (form.values.size() >= 16) break;
                form.values[clip(key)] = clip(value.is_string() ? value.get<std::string>() : value.dump());
            }
            return form;
        }
    } catch (const json::exception&) {
        // fall through: malformed message
    }
    return std::nullopt;
}

}  // namespace net::protocol
