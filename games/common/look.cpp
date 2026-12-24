#include "look.hpp"

#include <algorithm>

#include "characters.hpp"

Look unused_look(const std::vector<Look>& taken) {
    // First value in [0, count) that nobody uses in this field
    auto first_unused = [&taken](std::size_t count, int Look::* field) {
        for (int i = 0; i < static_cast<int>(count); ++i) {
            if (std::none_of(taken.begin(), taken.end(), [&](const Look& l) { return l.*field == i; })) return i;
        }
        return 0;
    };
    Look look;
    look.design = first_unused(kDesigns.size(), &Look::design);
    look.color = first_unused(kColors.size(), &Look::color);
    return make_valid(look);
}

Look make_valid(Look look) {
    auto valid = [](int& index, std::size_t count) { index = std::clamp(index, 0, static_cast<int>(count) - 1); };
    valid(look.design, kDesigns.size());
    valid(look.hat, kHats.size());
    valid(look.color, kColors.size());
    if (look.name.empty()) look.name = kDesigns[static_cast<std::size_t>(look.design)].name;
    return look;
}
