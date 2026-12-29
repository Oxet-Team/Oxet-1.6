#include "radar_map.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <sstream>

namespace radar {
namespace {
std::string Lower(std::string s) { for (char &c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c))); return s; }
template <class T> T At(const std::vector<uint8_t> &f, size_t at) { T v{}; if (at + sizeof v <= f.size()) memcpy(&v, &f[at], sizeof v); return v; }

// A .bmp with a palette or with 24 bits. Pure green means "nothing here". Downloaded files can be broken, so check every size.
bool ReadBmp(const std::vector<uint8_t> &f, Picture &out) {
    if (f.size() < 54 || f[0] != 'B' || f[1] != 'M') return false;
    const uint32_t start = At<uint32_t>(f, 10), header = At<uint32_t>(f, 14);
    const int32_t w = At<int32_t>(f, 18), tall = At<int32_t>(f, 22);
    const int bits = At<uint16_t>(f, 28);
    if (w < 1 || w > 4096 || tall == 0 || tall < -4096 || tall > 4096 || (bits != 8 && bits != 24) || At<uint32_t>(f, 30) || header > 1024) return false;
    const int h = abs(tall);
    const size_t row = (static_cast<size_t>(w) * bits / 8 + 3) & ~size_t{3}, palette = 14 + static_cast<size_t>(header);
    if (start > f.size() || row * h > f.size() - start || (bits == 8 && palette + 1024 > f.size())) return false;
    out.width = w; out.height = h;
    out.pixels.assign(static_cast<size_t>(w) * h * 4, 0);
    for (int y = 0; y < h; y++) {
        const uint8_t *in = &f[start + row * (tall > 0 ? h - 1 - y : y)];
        uint8_t *p = &out.pixels[static_cast<size_t>(y) * w * 4];
        for (int x = 0; x < w; x++, p += 4) {
            const uint8_t *c = bits == 8 ? &f[palette + in[x] * 4] : in + x * 3;   // blue, green, red
            if (c[1] == 255 && !c[0] && !c[2]) continue;
            p[0] = c[2]; p[1] = c[1]; p[2] = c[0]; p[3] = 255;
        }
    }
    return true;
}

// Where the game lets a crouching player be. This knows about the invisible walls mappers put on roofs and edges.
struct Room {
    struct Plane { float normal[3], distance; int32_t type; };
    struct Split { int32_t plane; int16_t side[2]; };
    std::vector<Plane> planes;
    std::vector<Split> splits;
    int top = 0;

    explicit Room(const std::vector<uint8_t> &f) {
        const auto lump = [&](int i, auto &all) {
            const uint32_t at = At<uint32_t>(f, 4 + i * 8), size = At<uint32_t>(f, 8 + i * 8);
            if (at > f.size() || size > f.size() - at) return;
            all.resize(size / sizeof all[0]);
            if (!all.empty()) memcpy(all.data(), &f[at], all.size() * sizeof all[0]);
        };
        lump(1, planes);
        lump(9, splits);
        top = At<int32_t>(f, At<uint32_t>(f, 4 + 14 * 8) + 36 + 3 * 4);   // the first model is the map, and its fourth tree is for crouching
    }
    bool Fits(float x, float y, float z) const {
        int at = top;
        for (int steps = 0; at >= 0; steps++) {
            if (at >= static_cast<int>(splits.size()) || steps > 1000) return true;   // no data, so trust what can be seen
            const Split &s = splits[at];
            if (s.plane < 0 || s.plane >= static_cast<int>(planes.size())) return true;
            const Plane &p = planes[s.plane];
            at = s.side[x * p.normal[0] + y * p.normal[1] + z * p.normal[2] < p.distance];
        }
        return at != -2;   // -2 is solid
    }
};
}

bool FromOverview(const std::string &level, const rt::Loader &loader, Picture &out) {
    if (level.size() < 10 || level.compare(0, 5, "maps/") || level.compare(level.size() - 4, 4, ".bsp")) return false;
    std::vector<uint8_t> file;
    if (!loader("overviews/" + level.substr(5, level.size() - 9) + ".txt", file)) return false;

    // Words, with the // comments and quotes taken out.
    std::string text;
    std::istringstream lines(std::string(file.begin(), file.end()));
    for (std::string line; std::getline(lines, line);) text += line.substr(0, line.find("//")) + "\n";
    std::replace(text.begin(), text.end(), '"', ' ');
    std::istringstream words(text);
    float zoom = 1, x = 0, y = 0;
    int turned = 0;
    std::string image;
    for (std::string word; words >> word;) {
        word = Lower(word);
        std::string value;
        if (word == "zoom") { words >> value; zoom = static_cast<float>(atof(value.c_str())); }
        else if (word == "origin") { words >> value; x = static_cast<float>(atof(value.c_str())); words >> value; y = static_cast<float>(atof(value.c_str())); }
        else if (word == "rotated") { words >> value; turned = atoi(value.c_str()); }
        else if (word == "image" && image.empty()) words >> image;
    }
    if (!(zoom > .01f && zoom < 1000) || image.empty() || image.find("..") != std::string::npos || !loader(image, file) || !ReadBmp(file, out)) return false;

    // The game stretches every picture over the same area: 8192 units wide at zoom 1, and three quarters of that high.
    const float wide = 8192 / zoom, high = wide * .75f;
    if (turned) {   // right is +x, up is +y
        out.u[0] = 1 / wide; out.u[1] = 0; out.u[2] = .5f - x / wide;
        out.v[0] = 0; out.v[1] = -1 / high; out.v[2] = .5f + y / high;
        out.up = 90;
    }
    else {          // right is -y, up is +x
        out.u[0] = 0; out.u[1] = -1 / wide; out.u[2] = .5f + y / wide;
        out.v[0] = -1 / high; out.v[1] = 0; out.v[2] = .5f + x / high;
        out.up = 0;
    }
    return true;
}

bool FromMap(const std::string &level, const rt::Loader &loader, Picture &out) {
    rt::Map map;
    std::string error;
    std::vector<uint8_t> file;
    if (!map.Load(level, loader, error) || !loader(level, file)) return false;
    const Room space(file);

    // One square of the grid is one pixel of the picture.
    float low[2]{1e9f, 1e9f}, high[2]{-1e9f, -1e9f};
    for (const rt::Triangle &t : map.triangles) if (!(t.flags & rt::kSky)) for (int i = 0; i < 3; i++) {
        const rt::Vec3 e = i == 1 ? t.edge1 : i == 2 ? t.edge2 : rt::Vec3{};
        const float p[2]{t.corner.x + e.x, t.corner.y + e.y};
        for (int a = 0; a < 2; a++) { low[a] = std::min(low[a], p[a]); high[a] = std::max(high[a], p[a]); }
    }
    const float longest = std::max(high[0] - low[0], high[1] - low[1]);
    if (!(longest > 0 && longest < 70000)) return false;
    const float cell = std::max(8.f, longest / 1000);
    const int w = static_cast<int>((high[0] - low[0]) / cell) + 1, h = static_cast<int>((high[1] - low[1]) / cell) + 1;

    // Every floor and every ceiling above each square.
    struct Level { int square; float z; int triangle; bool seen; };
    std::vector<Level> floors, ceilings;
    for (int i = 0; i < static_cast<int>(map.triangles.size()); i++) {
        const rt::Triangle &t = map.triangles[i];
        const rt::Vec3 n = map.faces[t.face].normal;
        const bool floor = n.z > .7f;
        if (!floor && n.z > -.05f) continue;
        if (t.flags & rt::kSky) continue;
        const float ax = t.corner.x, ay = t.corner.y, bx = t.edge1.x, by = t.edge1.y, cx = t.edge2.x, cy = t.edge2.y, area = bx * cy - by * cx;
        if (fabsf(area) < 1e-3f) continue;
        const auto range = [&](float a, float b, float c, float start, int size) {
            return std::pair{std::max(0, static_cast<int>((a + std::min({0.f, b, c}) - start) / cell)), std::min(size - 1, static_cast<int>((a + std::max({0.f, b, c}) - start) / cell))};
        };
        const auto [x0, x1] = range(ax, bx, cx, low[0], w);
        const auto [y0, y1] = range(ay, by, cy, low[1], h);
        for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
            const float px = low[0] + (x + .5f) * cell - ax, py = low[1] + (y + .5f) * cell - ay;
            const float u = (px * cy - py * cx) / area, v = (bx * py - by * px) / area;
            if (u < 0 || v < 0 || u + v > 1) continue;
            (floor ? floors : ceilings).push_back({y * w + x, t.corner.z + t.edge1.z * u + t.edge2.z * v, i, false});
        }
    }
    const auto order = [](const Level &a, const Level &b) { return a.square != b.square ? a.square < b.square : a.z < b.z; };
    const auto index = [&](std::vector<Level> &all) {
        std::sort(all.begin(), all.end(), order);
        std::vector<int> first(static_cast<size_t>(w) * h + 1);
        for (const Level &l : all) first[l.square + 1]++;
        for (size_t i = 1; i < first.size(); i++) first[i] += first[i - 1];
        return first;
    };
    const std::vector<int> floorAt = index(floors), ceilingAt = index(ceilings);

    // Start where players, hostages and bomb sites are, and spread to every place you can walk, jump or drop to.
    std::vector<int> open;
    const auto visit = [&](int square, float from) {
        for (int i = floorAt[square]; i < floorAt[square + 1]; i++) {
            Level &f = floors[i];
            if (f.seen || f.z > from + 64) continue;
            if (i + 1 < floorAt[square + 1] && floors[i + 1].z <= from + 18) continue;   // you land on the one above
            bool room = false;   // on stairs and slopes a player stands a bit higher than the floor right below the middle
            for (float up = 19; !room && up < 55; up += 7) room = space.Fits(low[0] + (square % w + .5f) * cell, low[1] + (square / w + .5f) * cell, f.z + up);
            for (int c = ceilingAt[square]; room && c < ceilingAt[square + 1]; c++) room = ceilings[c].z < f.z + 1 || ceilings[c].z > f.z + 36;
            if (room) { f.seen = true; open.push_back(i); }
        }
    };
    for (const rt::Entity &e : map.entities) {
        const auto name = e.find("classname"), origin = e.find("origin");
        if (name == e.end() || origin == e.end()) continue;
        const std::string &n = name->second;
        if (n.rfind("info_player_", 0) && n != "hostage_entity" && n != "monster_scientist" && n != "info_bomb_target" && n != "info_hostage_rescue" && n != "info_vip_start") continue;
        float p[3]{};
        if (sscanf(origin->second.c_str(), "%f %f %f", &p[0], &p[1], &p[2]) != 3) continue;
        const int x = static_cast<int>(floorf((p[0] - low[0]) / cell)), y = static_cast<int>(floorf((p[1] - low[1]) / cell));
        if (x >= 0 && y >= 0 && x < w && y < h) visit(y * w + x, p[2]);
    }
    while (!open.empty()) {
        const Level f = floors[open.back()];
        open.pop_back();
        const int x = f.square % w, y = f.square / w;
        if (x) visit(f.square - 1, f.z);
        if (x + 1 < w) visit(f.square + 1, f.z);
        if (y) visit(f.square - w, f.z);
        if (y + 1 < h) visit(f.square + w, f.z);
    }

    // That is where the middle of a player can be. Add the 16 units from there to the walls.
    for (int ring = static_cast<int>(ceilf(16 / cell)); ring > 0; ring--) {
        std::vector<int> more;
        const auto spread = [&](int square, float z) {
            for (int i = floorAt[square]; i < floorAt[square + 1]; i++) if (!floors[i].seen && fabsf(floors[i].z - z) < 18) more.push_back(i);
        };
        for (const Level &f : floors) if (f.seen) {
            const int x = f.square % w, y = f.square / w;
            for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) if (x + dx >= 0 && x + dx < w && y + dy >= 0 && y + dy < h) spread(f.square + dy * w + dx, f.z);
        }
        for (int i : more) floors[i].seen = true;
    }

    // Paint the highest of those floors, in the colour of its texture and its light.
    std::vector<rt::Vec3> colours(map.textureCount);
    constexpr int texels = rt::Map::kTextureSize * rt::Map::kTextureSize;
    for (int i = 0; i < map.textureCount; i++) {
        double sum[3]{};
        for (int k = 0; k < texels; k++) for (int c = 0; c < 3; c++) sum[c] += map.textures[(static_cast<size_t>(i) * texels + k) * 4 + c];
        colours[i] = {static_cast<float>(sum[0] / texels), static_cast<float>(sum[1] / texels), static_cast<float>(sum[2] / texels)};
    }
    out.width = w; out.height = h;
    out.pixels.assign(static_cast<size_t>(w) * h * 4, 0);
    bool any = false;
    for (const Level &f : floors) if (f.seen) {
        any = true;
        const rt::Face &face = map.faces[map.triangles[f.triangle].face];
        const float px = low[0] + (f.square % w + .5f) * cell, py = low[1] + (f.square / w + .5f) * cell;
        float light = .9f;
        if (face.light[0] > -1e5f) {
            const int lx = static_cast<int>((px * face.s[0] + py * face.s[1] + f.z * face.s[2] + face.s[3]) / 16 + face.light[0]), ly = static_cast<int>((px * face.t[0] + py * face.t[1] + f.z * face.t[2] + face.t[3]) / 16 + face.light[1]);
            if (lx >= 0 && ly >= 0 && lx < rt::Map::kLightWidth && ly < map.lightHeight) {
                const uint8_t *l = &map.light[(static_cast<size_t>(ly) * rt::Map::kLightWidth + lx) * 4];
                light = .5f + .75f * (l[0] * .3f + l[1] * .59f + l[2] * .11f) / 255;   // never so dark that you cannot see the way
            }
        }
        uint8_t *p = &out.pixels[(static_cast<size_t>(h - 1 - f.square / w) * w + f.square % w) * 4];
        const rt::Vec3 c = colours[static_cast<int>(face.layer)];
        p[0] = static_cast<uint8_t>(std::min(255.f, c.x * light)); p[1] = static_cast<uint8_t>(std::min(255.f, c.y * light)); p[2] = static_cast<uint8_t>(std::min(255.f, c.z * light)); p[3] = 255;
    }
    if (!any) return false;
    const float wide = w * cell, tall = h * cell;
    out.u[0] = 1 / wide; out.u[1] = 0; out.u[2] = -low[0] / wide;
    out.v[0] = 0; out.v[1] = -1 / tall; out.v[2] = 1 + low[1] / tall;
    out.up = 90;
    return true;
}
}
