#include "lobby.hpp"

#include <charconv>
#include <string>
#include <vector>

#include <raylib.h>

#include "characters.hpp"

namespace {

constexpr std::size_t kMaxNameLength = 8;

// Phone text is UTF-8. Keep the letters our font can draw, drop the rest.
std::u32string clean_name(const std::string& utf8) {
    std::u32string name;
    int count = 0;
    int* letters = LoadCodepoints(utf8.c_str(), &count);
    for (int i = 0; i < count && name.size() < kMaxNameLength; ++i) {
        const int c = letters[i];
        if ((c >= 32 && c < 127) || (c >= 0xA1 && c < 0x180)) name += static_cast<char32_t>(c);
    }
    UnloadCodepoints(letters);
    return name;
}

std::string field(const net::FormInput& form, const std::string& id) {
    const auto it = form.values.find(id);
    return it == form.values.end() ? "" : it->second;
}

int number(const std::string& text) {
    int value = 0;
    std::from_chars(text.data(), text.data() + text.size(), value);  // stays 0 if not a number
    return value;
}

}  // namespace

net::Layout lobby_layout(const Look& look, bool is_host) {
    std::vector<std::string> characters, hats, colors;
    for (const auto& d : kDesigns) characters.push_back(to_utf8(d.face));
    for (const auto& h : kHats) hats.emplace_back(h.name);
    for (const auto& c : kColors) colors.emplace_back(c.name);

    net::Layout layout;
    layout.set_title("LOBBY")
        .text_field("name", "Name", to_utf8(look.name), static_cast<int>(kMaxNameLength))
        .choice("character", "Character", characters, look.design)
        .choice("color", "Colour", colors, look.color)
        .choice("hat", "Hat", hats, look.hat);
    if (is_host) layout.submit_button(kStartButton, "START", "#a0ff3c");
    return layout;
}

Look read_look(const net::FormInput& form) {
    return make_valid({clean_name(field(form, "name")), number(field(form, "character")),
                       number(field(form, "hat")), number(field(form, "color"))});
}
