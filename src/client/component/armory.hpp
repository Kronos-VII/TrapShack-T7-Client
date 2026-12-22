#pragma once

#include <game/game.hpp>

// Our own camos, calling cards and emblem pictures, listed in
// data/armory/armory.json. They take the places the game has but leaves empty.
namespace armory {
// Fills the empty rows as soon as the game looks a table up.
void add_rows(game::ddl::StringTable &table);

// Whether a camo number is one of ours.
bool is_camo(int id);

// Whether a calling card number is one of ours, or one the game leaves empty.
bool is_card(int id);
bool is_blank_card(int id);
} // namespace armory
