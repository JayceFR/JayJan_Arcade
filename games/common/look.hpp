#pragma once
// How a player looks, the same in every game.

#include <string>
#include <vector>

// Indexes into the tables in characters.hpp.
struct Look {
    std::u32string name;
    int design = 0;
    int hat = 0;
    int color = 0;
};

// A character and colour nobody in `taken` has yet, so newcomers look unique.
Look unused_look(const std::vector<Look>& taken);

// Looks come from phones, so never trust the numbers in them as array indexes.
// This makes them safe, and gives nameless players their character's name.
Look make_valid(Look look);
