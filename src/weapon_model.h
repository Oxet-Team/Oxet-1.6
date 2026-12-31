// Reads the model of a weapon from the game's files: standing still, as a list of triangles. For the example of the
// viewmodel, and for the silhouettes in the weapon list.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace weapon_model {
struct Corner { float at[3], light, s, t; };   // forward, left, up
struct Skin { int width = 0, height = 0; const uint8_t *pixels = nullptr, *colours = nullptr; bool holes = false; };
struct Triangle { Corner corner[3]; int skin; };
struct Model {
    std::vector<uint8_t> file;
    std::vector<Skin> skins;
    std::vector<Triangle> triangles;
    // Files can be broken, so every look into this one is checked.
    template <class T> const T *At(int offset, int count = 1) const {
        if (offset < 0 || count < 0 || static_cast<uint64_t>(offset) + static_cast<uint64_t>(count) * sizeof(T) > file.size()) return nullptr;
        return reinterpret_cast<const T *>(file.data() + offset);
    }
};
using Loader = std::function<bool(const std::string &path, std::vector<uint8_t> &out)>;
bool Read(const Loader &load, const std::string &path, Model &out, bool shapeOnly = false);   // shapeOnly: without its skins
}
