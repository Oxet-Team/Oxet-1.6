// Reads a Counter-Strike map file into what a ray tracer needs. Knows nothing about the engine or OpenGL.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace rt {
struct Vec3 { float x, y, z; };

enum { kSky = 1, kWater = 2 };

// These three match the shader's layout byte for byte.
struct Node { Vec3 low; int32_t first; Vec3 high; int32_t count; };       // count 0: first is the left child, right is next to it
struct Triangle { Vec3 corner; int32_t face; Vec3 edge1; int32_t flags; Vec3 edge2; float pad; };
struct Face {
    float s[4], t[4];               // position to texture pixels
    float light[2], size[2];        // where its light starts in the light sheet, and 1 / texture size
    Vec3 normal; float layer;
};

struct Hit { float distance; int triangle; };   // triangle -1: nothing

using Entity = std::map<std::string, std::string>;
using Loader = std::function<bool(const std::string &name, std::vector<uint8_t> &out)>;

struct Map {
    static constexpr int kTextureSize = 128, kLightWidth = 1024;

    std::vector<Node> nodes;
    std::vector<Triangle> triangles;
    std::vector<Face> faces;
    std::vector<uint8_t> textures;   // RGBA, kTextureSize square, one after another
    int textureCount = 0, texturesMissing = 0;
    std::vector<uint8_t> light;      // RGBA sheet of the map's own baked light
    int lightHeight = 0;
    std::vector<Entity> entities;

    bool hasSun = false;
    Vec3 toSun{};
    float shade = 0;                 // how bright this map's own sun shadows are, 0 to 1
    Vec3 skyTop{.35f, .5f, .75f}, skyLow{.7f, .7f, .7f};

    bool Load(const std::string &path, const Loader &loader, std::string &error);
    Hit Trace(Vec3 from, Vec3 direction, float most) const;
};
}
