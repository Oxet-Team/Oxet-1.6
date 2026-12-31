// The outline of each weapon in white, for the weapon list. Made from the models and killfeed pictures in the player's own
// files, so it follows weapon packs, and it is sharp at any size.
#pragma once
#include "weapon_model.h"

namespace silhouettes {
using weapon_model::Loader;
struct Shape {
    float wide = 0, tall = 0;               // as big as in the killfeed, in its pixels
    int width = 0, height = 0;              // of the picture, which is a lot bigger
    std::vector<uint8_t> ink;               // how solid each pixel is. Empty if there is nothing to make it from
};
Shape Make(const Loader &load, const std::string &weapon);   // without its "weapon_"

// One line of the game's lists of pictures, such as sprites/hud.txt.
struct Entry { std::string sprite; int x, y, w, h; };
bool Find(const Loader &load, const std::string &list, const std::string &name, int size, Entry &out);
}
