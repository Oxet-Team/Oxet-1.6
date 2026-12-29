// The picture of a map seen from above. Knows nothing about the engine or OpenGL.
#pragma once
#include "rt_map.h"

namespace radar {
struct Picture {
    int width = 0, height = 0;
    std::vector<uint8_t> pixels;   // RGBA, top row first, colours already multiplied by how solid they are
    float u[3]{}, v[3]{};          // place in the world to place in the picture (0 to 1): x * [0] + y * [1] + [2]
    float up = 90;                 // the direction in the world that is up in the picture, in degrees
};

// Both take the level's name as the engine gives it, for example maps/de_dust2.bsp
bool FromOverview(const std::string &level, const rt::Loader &loader, Picture &out);   // the picture made for the game's spectators
bool FromMap(const std::string &level, const rt::Loader &loader, Picture &out);        // for maps that came without one: every place you can walk to
}
