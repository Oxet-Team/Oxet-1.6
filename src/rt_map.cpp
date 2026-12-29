#include "rt_map.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <sstream>

namespace rt {
namespace {
Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 operator*(Vec3 a, float b) { return {a.x * b, a.y * b, a.z * b}; }
float Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 Cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Vec3 Min(Vec3 a, Vec3 b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
Vec3 Max(Vec3 a, Vec3 b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }
float Axis(Vec3 v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }

std::string Lower(std::string s) { for (char &c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c))); return s; }

// The file layouts, as documented in Valve's bspfile.h and wadlib.h.
struct Lump { int32_t offset, length; };
struct Plane { Vec3 normal; float distance; int32_t type; };
struct TexInfo { float s[4], t[4]; int32_t texture, flags; };
struct FileFace { int16_t plane, side; int32_t firstEdge; int16_t edgeCount, texInfo; uint8_t styles[4]; int32_t light; };
struct Edge { uint16_t v[2]; };
struct Model { float low[3], high[3], origin[3]; int32_t heads[4], leafs, firstFace, faceCount; };
struct MipTex { char name[16]; uint32_t width, height, offsets[4]; };
struct WadEntry { int32_t offset, diskSize, size; char type, compression, pad[2]; char name[16]; };

// Every read is checked against the file's real size, because downloaded maps can be broken or hostile.
template <class T> std::vector<T> Read(const std::vector<uint8_t> &file, int64_t offset, int64_t count) {
    std::vector<T> out;
    if (offset < 0 || count <= 0 || offset + count * static_cast<int64_t>(sizeof(T)) > static_cast<int64_t>(file.size())) return out;
    out.resize(static_cast<size_t>(count));
    memcpy(out.data(), file.data() + offset, out.size() * sizeof(T));
    return out;
}
template <class T> std::vector<T> ReadLump(const std::vector<uint8_t> &file, const Lump &l) { return Read<T>(file, l.offset, l.length / static_cast<int64_t>(sizeof(T))); }

std::string Name(const char *raw) { return Lower(std::string(raw, strnlen(raw, 16))); }

std::vector<Entity> ParseEntities(const std::string &text) {
    std::vector<Entity> all;
    std::string key;
    bool haveKey = false;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] == '{') { all.emplace_back(); haveKey = false; }
        else if (text[i] == '"') {
            const size_t end = text.find('"', i + 1);
            if (end == std::string::npos) break;
            const std::string word = text.substr(i + 1, end - i - 1);
            if (!haveKey) key = Lower(word);
            else if (!all.empty()) all.back()[key] = word;
            haveKey = !haveKey;
            i = end;
        }
    }
    return all;
}

std::string Get(const Entity &e, const char *key) { auto it = e.find(key); return it == e.end() ? "" : it->second; }

// Shrinks or stretches a paletted texture to the one size every layer has.
bool Convert(const std::vector<uint8_t> &file, int64_t at, uint8_t *out) {
    const auto head = Read<MipTex>(file, at, 1);
    if (head.empty() || !head[0].offsets[0]) return false;
    const int64_t w = head[0].width, h = head[0].height;
    if (w < 1 || h < 1 || w > 4096 || h > 4096) return false;
    const auto pixels = Read<uint8_t>(file, at + head[0].offsets[0], w * h);
    const auto palette = Read<uint8_t>(file, at + head[0].offsets[3] + (w / 8) * (h / 8) + 2, 768);
    if (pixels.empty() || palette.empty()) return false;
    const int n = Map::kTextureSize;
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
        const int64_t x0 = x * w / n, x1 = std::max(x0 + 1, (x + 1) * w / n), y0 = y * h / n, y1 = std::max(y0 + 1, (y + 1) * h / n);
        int sum[3]{}, count = 0;
        for (int64_t v = y0; v < y1; v++) for (int64_t u = x0; u < x1; u++, count++)
            for (int c = 0; c < 3; c++) sum[c] += palette[pixels[static_cast<size_t>(v * w + u)] * 3 + c];
        uint8_t *p = out + (y * n + x) * 4;
        for (int c = 0; c < 3; c++) p[c] = static_cast<uint8_t>(sum[c] / count);
        p[3] = 255;
    }
    return true;
}

// The average colour of part of a sky picture (.tga, plain or run-length packed).
bool Average(const std::vector<uint8_t> &f, Vec3 &out) {
    if (f.size() < 18 || (f[2] != 2 && f[2] != 10) || (f[16] != 24 && f[16] != 32)) return false;
    const size_t step = f[16] / 8, total = static_cast<size_t>(f[12] | f[13] << 8) * (f[14] | f[15] << 8);
    double sum[3]{};
    size_t at = 18 + f[0], done = 0;
    auto add = [&](size_t p, size_t times) { for (int c = 0; c < 3; c++) sum[c] += static_cast<double>(f[p + 2 - c]) * times; done += times; };
    while (done < total) {
        if (f[2] == 2) { if (at + step > f.size()) break; add(at, 1); at += step; continue; }
        if (at >= f.size()) break;
        const size_t run = (f[at] & 127) + 1; const bool packed = f[at++] & 128;
        if (at + (packed ? 1 : run) * step > f.size()) break;
        if (packed) { add(at, run); at += step; } else for (size_t i = 0; i < run; i++, at += step) add(at, 1);
    }
    if (!done) return false;
    out = Vec3{static_cast<float>(sum[0]), static_cast<float>(sum[1]), static_cast<float>(sum[2])} * (1.f / (255.f * done));
    return true;
}

// Sorts triangles into a tree of boxes, so a ray only has to look at a few of them.
struct Builder {
    std::vector<Node> &nodes;
    std::vector<Triangle> &triangles;

    static Vec3 Low(const Triangle &t) { return Min(t.corner, Min(t.corner + t.edge1, t.corner + t.edge2)); }
    static Vec3 High(const Triangle &t) { return Max(t.corner, Max(t.corner + t.edge1, t.corner + t.edge2)); }
    static float Area(Vec3 lo, Vec3 hi) { const Vec3 d = hi - lo; return d.x * d.y + d.y * d.z + d.z * d.x; }

    void Split(int index, int first, int count, int depth) {
        Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f}, clo = lo, chi = hi;
        for (int i = first; i < first + count; i++) {
            const Vec3 l = Low(triangles[i]), h = High(triangles[i]), c = (l + h) * .5f;
            lo = Min(lo, l); hi = Max(hi, h); clo = Min(clo, c); chi = Max(chi, c);
        }
        const Vec3 pad{.05f, .05f, .05f};   // flat walls still need a box with some thickness
        nodes[index] = {lo - pad, first, hi + pad, count};
        if (count <= 2 || depth >= 30) return;   // the shader's stack holds 32

        constexpr int kBins = 12;
        float best = Area(lo, hi) * count;
        int bestAxis = -1, bestBin = 0;
        for (int axis = 0; axis < 3; axis++) {
            const float start = Axis(clo, axis), size = Axis(chi, axis) - start;
            if (size < .01f) continue;
            struct { Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f}; int n = 0; } bins[kBins];
            for (int i = first; i < first + count; i++) {
                const Vec3 l = Low(triangles[i]), h = High(triangles[i]);
                auto &b = bins[Bin(l, h, axis, start, size)];
                b.lo = Min(b.lo, l); b.hi = Max(b.hi, h); b.n++;
            }
            for (int cut = 1; cut < kBins; cut++) {
                Vec3 al{1e9f, 1e9f, 1e9f}, ah{-1e9f, -1e9f, -1e9f}, bl = al, bh = ah;
                int an = 0, bn = 0;
                for (int i = 0; i < kBins; i++) {
                    if (i < cut) { al = Min(al, bins[i].lo); ah = Max(ah, bins[i].hi); an += bins[i].n; }
                    else { bl = Min(bl, bins[i].lo); bh = Max(bh, bins[i].hi); bn += bins[i].n; }
                }
                if (!an || !bn) continue;
                const float cost = Area(al, ah) * an + Area(bl, bh) * bn;
                if (cost < best) { best = cost; bestAxis = axis; bestBin = cut; }
            }
        }
        if (bestAxis < 0) return;
        const float start = Axis(clo, bestAxis), size = Axis(chi, bestAxis) - start;
        const auto middle = std::partition(triangles.begin() + first, triangles.begin() + first + count,
            [&](const Triangle &t) { return Bin(Low(t), High(t), bestAxis, start, size) < bestBin; });
        const int left = static_cast<int>(middle - triangles.begin()) - first;
        const int child = static_cast<int>(nodes.size());
        nodes.resize(nodes.size() + 2);
        nodes[index].first = child;
        nodes[index].count = 0;
        Split(child, first, left, depth + 1);
        Split(child + 1, first + left, count - left, depth + 1);
    }
    static int Bin(Vec3 l, Vec3 h, int axis, float start, float size) {
        return std::clamp(static_cast<int>(((Axis(l, axis) + Axis(h, axis)) * .5f - start) / size * 12), 0, 11);
    }
};

constexpr float kPi = 3.14159265f;

// The game brightens textures and light before it draws them. These are its curves at the normal
// settings (gamma 2.5, lightgamma 2.5, texgamma 2, brightness 1), so reflections match the real thing.
uint8_t Screen(float v) { return static_cast<uint8_t>(std::clamp(v * 255 + .5f, 0.f, 255.f)); }
uint8_t BrightenTexture(uint8_t v) { return Screen(powf(v / 255.f, 2 / 2.5f)); }
uint8_t BrightenLight(uint8_t v) {
    const float f = powf(v / 255.f, 2.5f), dark = .05f;
    return Screen(powf(f <= dark ? f / dark * .125f : .125f + (f - dark) / (1 - dark) * .875f, 1 / 2.5f));
}
}

Hit Map::Trace(Vec3 from, Vec3 d, float most) const {
    Hit hit{most, -1};
    if (nodes.empty()) return hit;
    for (float *v : {&d.x, &d.y, &d.z}) if (fabsf(*v) < 1e-7f) *v = 1e-7f;
    int stack[64], top = 0;
    stack[top++] = 0;
    while (top) {
        const Node &n = nodes[stack[--top]];
        float near_ = 0, far_ = hit.distance;
        for (int a = 0; a < 3; a++) {
            const float x = (Axis(n.low, a) - Axis(from, a)) / Axis(d, a), y = (Axis(n.high, a) - Axis(from, a)) / Axis(d, a);
            near_ = std::max(near_, std::min(x, y)); far_ = std::min(far_, std::max(x, y));
        }
        if (near_ > far_) continue;
        if (!n.count) { stack[top++] = n.first; stack[top++] = n.first + 1; continue; }
        for (int i = n.first; i < n.first + n.count; i++) {
            const Triangle &t = triangles[i];
            const Vec3 p = Cross(d, t.edge2);
            const float det = Dot(t.edge1, p);
            if (det < 1e-6f) continue;   // from behind
            const Vec3 s = from - t.corner, q = Cross(s, t.edge1);
            const float u = Dot(s, p) / det, v = Dot(d, q) / det, w = Dot(t.edge2, q) / det;
            if (u >= 0 && v >= 0 && u + v <= 1 && w > 0 && w < hit.distance) hit = {w, i};
        }
    }
    return hit;
}

bool Map::Load(const std::string &path, const Loader &loader, std::string &error) {
    *this = {};
    std::vector<uint8_t> file;
    if (!loader(path, file)) { error = "could not open " + path; return false; }
    const auto version = Read<int32_t>(file, 0, 1);
    const auto lumps = Read<Lump>(file, 4, 15);
    if (version.empty() || version[0] != 30 || lumps.empty()) { error = path + " is not a Counter-Strike map"; return false; }

    const auto text = ReadLump<char>(file, lumps[0]);
    entities = ParseEntities({text.begin(), text.end()});
    const auto planes = ReadLump<Plane>(file, lumps[1]);
    const auto vertices = ReadLump<Vec3>(file, lumps[3]);
    const auto texInfos = ReadLump<TexInfo>(file, lumps[6]);
    const auto fileFaces = ReadLump<FileFace>(file, lumps[7]);
    const auto lighting = ReadLump<uint8_t>(file, lumps[8]);
    const auto edges = ReadLump<Edge>(file, lumps[12]);
    const auto surfEdges = ReadLump<int32_t>(file, lumps[13]);
    const auto models = ReadLump<Model>(file, lumps[14]);
    if (models.empty() || entities.empty()) { error = path + " is damaged"; return false; }

    // ----- textures: some are inside the map, the rest in the .wad files it names -----
    struct Source { std::string name; float width = 64, height = 64; bool found = false; };
    std::vector<Source> sources;
    const auto count = Read<int32_t>(file, lumps[2].offset, 1);
    const auto offsets = count.empty() ? std::vector<int32_t>{} : Read<int32_t>(file, lumps[2].offset + 4ll, std::clamp(count[0], 0, 2048));
    sources.resize(offsets.size());
    textureCount = std::max<int>(1, static_cast<int>(offsets.size()));
    const size_t layerBytes = kTextureSize * kTextureSize * 4;
    textures.assign(layerBytes * textureCount, 128);
    size_t missing = 0;
    for (size_t i = 0; i < offsets.size(); i++) {
        const int64_t at = static_cast<int64_t>(lumps[2].offset) + offsets[i];
        const auto head = offsets[i] < 0 ? std::vector<MipTex>{} : Read<MipTex>(file, at, 1);
        if (head.empty()) { sources[i].found = true; continue; }
        sources[i] = {Name(head[0].name), std::max(1.f, static_cast<float>(head[0].width)), std::max(1.f, static_cast<float>(head[0].height)), false};
        sources[i].found = Convert(file, at, &textures[layerBytes * i]);
        if (!sources[i].found) missing++;
    }
    std::stringstream wads(Get(entities[0], "wad"));
    for (std::string wad; missing && std::getline(wads, wad, ';');) {
        wad = wad.substr(wad.find_last_of("\\/") + 1);
        std::vector<uint8_t> data;
        if (wad.empty() || !loader(wad, data)) continue;
        const auto head = Read<int32_t>(data, 0, 3);
        if (head.empty() || memcmp(data.data(), "WAD3", 4)) continue;
        for (const WadEntry &e : Read<WadEntry>(data, head[2], std::clamp(head[1], 0, 65536))) {
            if (e.type != 0x43 || e.compression) continue;
            const std::string name = Name(e.name);
            for (size_t i = 0; i < sources.size(); i++)
                if (!sources[i].found && sources[i].name == name && Convert(data, e.offset, &textures[layerBytes * i])) { sources[i].found = true; missing--; }
        }
    }
    texturesMissing = static_cast<int>(missing);
    for (size_t i = 0; i < textures.size(); i++) if (i % 4 != 3) textures[i] = BrightenTexture(textures[i]);

    // ----- walls: the map itself plus the solid pieces that never move -----
    std::vector<std::pair<int, int>> ranges{{models[0].firstFace, models[0].faceCount}};
    for (const Entity &e : entities) {
        const std::string model = Get(e, "model");
        if (Get(e, "classname") != "func_wall" || model.size() < 2 || model[0] != '*' || atoi(Get(e, "rendermode").c_str())) continue;
        const int m = atoi(model.c_str() + 1);
        if (m > 0 && m < static_cast<int>(models.size())) ranges.push_back({models[m].firstFace, models[m].faceCount});
    }

    // The first light pixel is plain white, for surfaces that have no light of their own.
    int penX = 1, penY = 0, rowHeight = 1;
    auto grow = [&](int height) { if (height > lightHeight) { lightHeight = height; light.resize(static_cast<size_t>(kLightWidth) * height * 4, 255); } };
    grow(1);
    for (const auto &[firstFace, faceCount] : ranges) for (int64_t f = firstFace; f < static_cast<int64_t>(firstFace) + faceCount; f++) {
        if (f < 0 || f >= static_cast<int64_t>(fileFaces.size())) break;
        const FileFace &in = fileFaces[static_cast<size_t>(f)];
        if (in.texInfo < 0 || in.texInfo >= static_cast<int>(texInfos.size()) || static_cast<uint16_t>(in.plane) >= planes.size() || in.edgeCount < 3 || in.edgeCount > 256) continue;
        const TexInfo &info = texInfos[in.texInfo];
        if (info.texture < 0 || info.texture >= static_cast<int>(sources.size())) continue;
        const Source &source = sources[info.texture];
        const std::string &name = source.name;
        if (name.empty() || name[0] == '{' || name == "aaatrigger" || name == "clip" || name == "null" || name == "origin" || name == "hint" || name == "skip") continue;
        const int flags = name == "sky" ? kSky : name[0] == '!' || name[0] == '*' ? kWater : 0;

        std::vector<Vec3> shape;
        for (int i = 0; i < in.edgeCount; i++) {
            const int64_t at = static_cast<int64_t>(in.firstEdge) + i;
            if (at < 0 || at >= static_cast<int64_t>(surfEdges.size())) break;
            const int64_t e = surfEdges[static_cast<size_t>(at)], edge = e < 0 ? -e : e;
            if (edge >= static_cast<int64_t>(edges.size())) break;
            const uint16_t v = edges[static_cast<size_t>(edge)].v[e < 0];
            if (v >= vertices.size()) break;
            shape.push_back(vertices[v]);
        }
        if (shape.size() != static_cast<size_t>(in.edgeCount)) continue;

        Face out{};
        memcpy(out.s, info.s, sizeof out.s);
        memcpy(out.t, info.t, sizeof out.t);
        out.size[0] = 1 / source.width; out.size[1] = 1 / source.height;
        out.normal = in.side ? planes[static_cast<uint16_t>(in.plane)].normal * -1 : planes[static_cast<uint16_t>(in.plane)].normal;
        out.layer = static_cast<float>(info.texture);

        // One light pixel for every 16 texture pixels, lined up the way the game's compiler does it.
        float low[2]{1e9f, 1e9f}, high[2]{-1e9f, -1e9f};
        for (const Vec3 &v : shape) {
            const float st[2]{Dot(v, {info.s[0], info.s[1], info.s[2]}) + info.s[3], Dot(v, {info.t[0], info.t[1], info.t[2]}) + info.t[3]};
            for (int a = 0; a < 2; a++) { low[a] = std::min(low[a], st[a]); high[a] = std::max(high[a], st[a]); }
        }
        const int minS = static_cast<int>(floorf(low[0] / 16)), minT = static_cast<int>(floorf(low[1] / 16));
        const int w = static_cast<int>(ceilf(high[0] / 16)) - minS + 1, h = static_cast<int>(ceilf(high[1] / 16)) - minT + 1;
        const bool sized = w > 0 && h > 0 && w <= 256 && h <= 256;
        if (!(info.flags & 1) && !flags && sized && in.light >= 0 && static_cast<int64_t>(in.light) + w * h * 3 <= static_cast<int64_t>(lighting.size())) {
            if (penX + w > kLightWidth) { penX = 0; penY += rowHeight; rowHeight = 0; }
            rowHeight = std::max(rowHeight, h);
            grow(penY + rowHeight);
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) for (int c = 0; c < 3; c++)
                light[(static_cast<size_t>(penY + y) * kLightWidth + penX + x) * 4 + c] = BrightenLight(lighting[in.light + (y * w + x) * 3 + c]);
            out.light[0] = penX - minS + .5f; out.light[1] = penY - minT + .5f;
            penX += w;
        }
        else out.light[0] = -1e6f;   // the shader reads this as "no light of its own"

        const int face = static_cast<int>(faces.size());
        faces.push_back(out);
        for (size_t i = 1; i + 1 < shape.size(); i++) {
            Triangle t{shape[0], face, shape[i] - shape[0], flags, shape[i + 1] - shape[0], 0};
            if (Dot(Cross(t.edge1, t.edge2), out.normal) < 0) std::swap(t.edge1, t.edge2);
            triangles.push_back(t);
        }
    }
    if (triangles.empty()) { error = path + " has no walls"; return false; }
    nodes.resize(1);
    Builder{nodes, triangles}.Split(0, 0, static_cast<int>(triangles.size()), 0);

    // ----- sky and sun -----
    std::string sky = Get(entities[0], "skyname");
    if (sky.empty()) sky = "desert";
    std::vector<uint8_t> picture;
    if (loader("gfx/env/" + sky + "up.tga", picture)) Average(picture, skyTop);
    if (loader("gfx/env/" + sky + "ft.tga", picture)) Average(picture, skyLow);

    for (const Entity &e : entities) {
        if (Get(e, "classname") != "light_environment") continue;
        float angles[3]{};
        sscanf_s(Get(e, "angles").c_str(), "%f %f %f", &angles[0], &angles[1], &angles[2]);
        float pitch = static_cast<float>(atof(Get(e, "pitch").c_str())), yaw = angles[1];
        if (pitch == 0) pitch = angles[0];
        if (const std::string angle = Get(e, "angle"); !angle.empty() && atof(angle.c_str()) > 0) yaw = static_cast<float>(atof(angle.c_str()));
        pitch *= kPi / 180; yaw *= kPi / 180;
        toSun = {-cosf(yaw) * cosf(pitch), -sinf(yaw) * cosf(pitch), -sinf(pitch)};
        hasSun = toSun.z > .05f;
    }
    if (!hasSun) return true;

    // Measure how dark the map's own shadows are, so the traced ones match them.
    std::vector<float> dark, bright;
    const size_t step = std::max<size_t>(1, triangles.size() / 3000);
    for (size_t i = 0; i < triangles.size(); i += step) {
        const Triangle &t = triangles[i];
        const Face &f = faces[t.face];
        if (t.flags || f.light[0] < -1e5f || Dot(f.normal, toSun) < .3f) continue;
        const Vec3 p = t.corner + (t.edge1 + t.edge2) * (1 / 3.f);
        const int x = static_cast<int>((Dot(p, {f.s[0], f.s[1], f.s[2]}) + f.s[3]) / 16 + f.light[0]);
        const int y = static_cast<int>((Dot(p, {f.t[0], f.t[1], f.t[2]}) + f.t[3]) / 16 + f.light[1]);
        if (x < 0 || y < 0 || x >= kLightWidth || y >= lightHeight) continue;
        const uint8_t *l = &light[(static_cast<size_t>(y) * kLightWidth + x) * 4];
        const Hit hit = Trace(p + f.normal * .1f, toSun, 1e5f);
        const bool lit = hit.triangle < 0 || triangles[hit.triangle].flags & kSky;
        (lit ? bright : dark).push_back((l[0] * .3f + l[1] * .59f + l[2] * .11f) / 255);
    }
    auto middle = [](std::vector<float> &v) { if (v.empty()) return 0.f; std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end()); return v[v.size() / 2]; };
    shade = middle(dark);
    if (dark.empty() || bright.empty() || middle(bright) < shade * 1.2f) hasSun = false;   // a sun you can hardly see
    return true;
}
}
