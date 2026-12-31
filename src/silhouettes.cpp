#include "silhouettes.h"
#include "hud_look.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {
using namespace silhouettes;
constexpr int kFine = 6;                    // how many pixels of the picture one of the killfeed's is
struct P { float x, y; };
struct Flat { P at[3]; };

// ---------- the small picture in the killfeed ----------
struct Small { int w = 0, h = 0; std::vector<float> ink; };   // from 0 to 1, without the empty space around it
bool ReadSmall(const Loader &load, const std::string &weapon, Small &out) {
    Entry e;
    std::vector<uint8_t> f;
    if (!Find(load, "sprites/hud.txt", "d_" + (weapon == "hegrenade" ? "grenade" : weapon), 640, e) || !load("sprites/" + e.sprite + ".spr", f) || f.size() < 42 || memcmp(f.data(), "IDSP", 4)) return false;
    const size_t colours = f[40] | f[41] << 8, frame = 42 + colours * 3;
    int w = 0, h = 0;
    if (!colours || frame + 20 > f.size()) return false;
    memcpy(&w, &f[frame + 12], 4); memcpy(&h, &f[frame + 16], 4);
    if (w < 1 || h < 1 || w > 1024 || h > 1024 || frame + 20 + static_cast<size_t>(w) * h > f.size() || e.x < 0 || e.y < 0 || e.w < 1 || e.h < 1 || e.x + e.w > w || e.y + e.h > h) return false;
    std::vector<float> all;
    float most = 0;
    for (int y = 0; y < e.h; y++) for (int x = 0; x < e.w; x++) {
        const size_t c = 42 + std::min<size_t>(f[frame + 20 + static_cast<size_t>(e.y + y) * w + e.x + x], colours - 1) * 3;
        all.push_back(std::max({f[c], f[c + 1], f[c + 2]}) / 255.f);
        most = std::max(most, all.back());
    }
    if (most < .1f) return false;
    int x0 = e.w, y0 = e.h, x1 = 0, y1 = 0;
    for (int y = 0; y < e.h; y++) for (int x = 0; x < e.w; x++) if ((all[static_cast<size_t>(y) * e.w + x] /= most) > .3f) { x0 = std::min(x0, x); x1 = std::max(x1, x + 1); y0 = std::min(y0, y); y1 = std::max(y1, y + 1); }
    out.w = x1 - x0; out.h = y1 - y0;
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) out.ink.push_back(all[static_cast<size_t>(y) * e.w + x]);
    return out.w > 3 && out.h > 3;
}
// Bigger, with a sharp edge again.
Shape Sharpen(const Small &s) {
    Shape out{static_cast<float>(s.w), static_cast<float>(s.h), s.w * kFine, s.h * kFine, {}};
    const auto at = [&](int x, int y) { return x >= 0 && y >= 0 && x < s.w && y < s.h ? s.ink[static_cast<size_t>(y) * s.w + x] : 0.f; };
    for (int y = 0; y < out.height; y++) for (int x = 0; x < out.width; x++) {
        const float u = (x + .5f) / kFine - .5f, v = (y + .5f) / kFine - .5f, i = floorf(u), j = floorf(v), a = u - i, b = v - j;
        const int l = static_cast<int>(i), t = static_cast<int>(j);
        const float is = (at(l, t) * (1 - a) + at(l + 1, t) * a) * (1 - b) + (at(l, t + 1) * (1 - a) + at(l + 1, t + 1) * a) * b;
        out.ink.push_back(static_cast<uint8_t>(255 * std::clamp((is - .4f) / .15f, 0.f, 1.f)));
    }
    return out;
}

// ---------- the model, seen from its side ----------
std::vector<Flat> Side(const weapon_model::Model &model) {   // weapons on the ground lie flat, so the thinnest way through is the side
    float low[3] = {1e9f, 1e9f, 1e9f}, high[3] = {-1e9f, -1e9f, -1e9f};
    for (const auto &t : model.triangles) for (const auto &c : t.corner) for (int i = 0; i < 3; i++) { low[i] = std::min(low[i], c.at[i]); high[i] = std::max(high[i], c.at[i]); }
    int thin = 0;
    for (int i = 1; i < 3; i++) if (high[i] - low[i] < high[thin] - low[thin]) thin = i;
    const int a = thin == 0 ? 1 : 0, b = thin == 2 ? 1 : 2;
    std::vector<Flat> out;
    for (const auto &t : model.triangles) out.push_back({{{t.corner[0].at[a], t.corner[0].at[b]}, {t.corner[1].at[a], t.corner[1].at[b]}, {t.corner[2].at[a], t.corner[2].at[b]}}});
    return out;
}
struct Turned { std::vector<Flat> shape; float w = 0, h = 0; };   // from 0, 0
Turned Turn(const std::vector<Flat> &flat, float angle, bool mirror) {
    Turned out{flat};
    const float c = cosf(angle), s = sinf(angle);
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (Flat &f : out.shape) for (P &p : f.at) {
        p = {(p.x * c - p.y * s) * (mirror ? -1 : 1), p.x * s + p.y * c};
        x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y);
    }
    for (Flat &f : out.shape) for (P &p : f.at) p = {p.x - x0, p.y - y0};
    out.w = x1 - x0; out.h = y1 - y0;
    return out;
}
std::vector<uint8_t> Fill(const Turned &t, int width, int height, float scale, float left, float top) {
    std::vector<uint8_t> out(static_cast<size_t>(width) * height);
    for (const Flat &f : t.shape) {
        P p[3];
        for (int i = 0; i < 3; i++) p[i] = {left + f.at[i].x * scale, top + f.at[i].y * scale};
        const int from = std::max(0, static_cast<int>(std::min({p[0].y, p[1].y, p[2].y}))), to = std::min(height - 1, static_cast<int>(std::max({p[0].y, p[1].y, p[2].y})));
        for (int y = from; y <= to; y++) {
            const float at = y + .5f;
            float a = 1e9f, b = -1e9f;
            for (int i = 0; i < 3; i++) {
                const P &m = p[i], &n = p[(i + 1) % 3];
                if ((m.y <= at) == (n.y <= at)) continue;
                const float x = m.x + (at - m.y) * (n.x - m.x) / (n.y - m.y);
                a = std::min(a, x); b = std::max(b, x);
            }
            for (int x = std::max(0, static_cast<int>(ceilf(a - .5f))); x < width && x + .5f < b; x++) out[static_cast<size_t>(y) * width + x] = 1;
        }
    }
    return out;
}
// How much of the two is the same, from 0 to 1.
float Alike(const Small &small, const Turned &t) {
    constexpr int kTwice = 2;
    const int w = small.w * kTwice, h = small.h * kTwice;
    const float scale = std::min(w / t.w, h / t.h);
    const std::vector<uint8_t> ink = Fill(t, w, h, scale, (w - t.w * scale) / 2, (h - t.h * scale) / 2);
    int both = 0, any = 0;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        const bool a = small.ink[static_cast<size_t>(y / kTwice) * small.w + x / kTwice] > .3f, b = ink[static_cast<size_t>(y) * w + x] != 0;
        both += a && b; any += a || b;
    }
    return any ? static_cast<float>(both) / any : 0;
}
// The small picture can not say it exactly. Held level, most of a weapon's long lines are too.
float Level(const Turned &t) {
    constexpr float kDegree = 3.14159265f / 180;
    float best = -1, turn = 0;
    for (int a = -28; a <= 28; a++) {
        float sum = 0;
        for (const Flat &f : t.shape) for (int i = 0; i < 3; i++) {
            const float x = f.at[(i + 1) % 3].x - f.at[i].x, y = f.at[(i + 1) % 3].y - f.at[i].y, long_ = sqrtf(x * x + y * y);
            if (long_ < t.w * .05f) continue;
            float off = atan2f(y, x) / kDegree + a / 4.f;
            off -= 180 * roundf(off / 180);
            sum += long_ * long_ * std::max(0.f, 1 - fabsf(off));
        }
        sum *= 1 - abs(a) * .005f;
        if (sum > best) { best = sum; turn = a / 4.f * kDegree; }
    }
    return turn;
}
bool FromModel(const Loader &load, const std::string &weapon, const Small &small, Shape &out) {
    weapon_model::Model model;
    if (!weapon_model::Read(load, "models/w_" + (weapon == "mp5navy" ? "mp5" : weapon) + ".mdl", model, true)) return false;
    const std::vector<Flat> flat = Side(model);
    // It can lie on the ground in any direction. The killfeed's picture says which way is up and which way is forward.
    constexpr float kDegree = 3.14159265f / 180;
    float best = 0, angle = 0;
    bool mirror = false;
    const auto look = [&](float a, bool m) { const Turned t = Turn(flat, a, m); if (t.w <= 0 || t.h <= 0) return; if (const float is = Alike(small, t); is > best) { best = is; angle = a; mirror = m; } };
    for (int m = 0; m < 2; m++) for (int a = 0; a < 360; a += 5) look(a * kDegree, m != 0);
    if (best < .45f) return false;
    angle += Level(Turn(flat, angle, mirror)) * (mirror ? -1 : 1);
    const Turned t = Turn(flat, angle, mirror);
    const float scale = std::min(small.w / t.w, small.h / t.h);
    out.wide = t.w * scale; out.tall = t.h * scale;
    out.width = std::max(1, static_cast<int>(ceilf(out.wide * kFine))) + 2; out.height = std::max(1, static_cast<int>(ceilf(out.tall * kFine))) + 2;
    constexpr int kSoft = 4;
    const std::vector<uint8_t> big = Fill(t, out.width * kSoft, out.height * kSoft, scale * kFine * kSoft, kSoft, kSoft);
    for (int y = 0; y < out.height; y++) for (int x = 0; x < out.width; x++) {
        int sum = 0;
        for (int k = 0; k < kSoft * kSoft; k++) sum += big[static_cast<size_t>(y * kSoft + k / kSoft) * out.width * kSoft + x * kSoft + k % kSoft];
        out.ink.push_back(static_cast<uint8_t>(sum * 255 / (kSoft * kSoft)));
    }
    out.wide = static_cast<float>(out.width) / kFine; out.tall = static_cast<float>(out.height) / kFine;
    return true;
}

// ---------- grenades and the bomb ----------
// Their models are plain boxes, so these are Oxet's own.
template <class F> Shape Draw(int wide, int tall, const F &inside) {   // inside: with places in the killfeed's pixels
    Shape out{static_cast<float>(wide), static_cast<float>(tall), wide * kFine, tall * kFine, {}};
    for (int y = 0; y < out.height; y++) for (int x = 0; x < out.width; x++) {
        int sum = 0;
        for (int k = 0; k < 16; k++) sum += inside((x + (k % 4 + .5f) / 4) / kFine, (y + (k / 4 + .5f) / 4) / kFine);
        out.ink.push_back(static_cast<uint8_t>(sum * 255 / 16));
    }
    return out;
}
bool Box(float x, float y, float x0, float y0, float x1, float y1, float round = 0) {
    const float dx = std::max({x0 + round - x, x - x1 + round, 0.f}), dy = std::max({y0 + round - y, y - y1 + round, 0.f});
    return dx * dx + dy * dy <= round * round;
}
bool Oval(float x, float y, float cx, float cy, float rx, float ry) { x = (x - cx) / rx; y = (y - cy) / ry; return x * x + y * y <= 1; }
bool Fuse(float x, float y, float cx, float top) {   // the part you hold down, on top of all three
    return Box(x, y, cx - 1.4f, top, cx + 1.4f, top + 2.6f, .4f) || Box(x, y, cx - 1.4f, top, cx + 3.6f, top + 1, .4f) || Box(x, y, cx + 2.7f, top, cx + 3.7f, top + 6.5f, .4f);
}
}

bool silhouettes::Find(const Loader &load, const std::string &list, const std::string &name, int size, Entry &out) {
    std::vector<uint8_t> f;
    if (!load(list, f)) return false;
    const std::string text(f.begin(), f.end());
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find('\n', at), text.size());
        char is[64], sprite[64];
        int s = 0;
        if (sscanf(text.substr(at, end - at).c_str(), "%63s %d %63s %d %d %d %d", is, &s, sprite, &out.x, &out.y, &out.w, &out.h) == 7 && s == size && name == is) { out.sprite = sprite; return true; }
        at = end + 1;
    }
    return false;
}

Shape silhouettes::Make(const Loader &load, const std::string &weapon) {
    if (weapon == "hegrenade") return Draw(10, 14, [](float x, float y) { return Fuse(x, y, 4.6f, .3f) || (Oval(x, y, 4.6f, 8.6f, 4.3f, 5.1f) && !Box(x, y, 0, 8.2f, 10, 8.8f)); });
    if (weapon == "flashbang") return Draw(10, 14, [](float x, float y) { return Fuse(x, y, 4.6f, .3f) || Box(x, y, 1.2f, 3.3f, 8, 4.6f, .4f) || (Box(x, y, 1.8f, 4.9f, 7.4f, 12, 0) && !Oval(x, y, 3.4f, 6.7f, .65f, .9f) && !Oval(x, y, 5.8f, 6.7f, .65f, .9f) && !Oval(x, y, 3.4f, 10.1f, .65f, .9f) && !Oval(x, y, 5.8f, 10.1f, .65f, .9f)) || Box(x, y, 1.2f, 12.3f, 8, 13.6f, .4f); });
    if (weapon == "smokegrenade") return Draw(10, 14, [](float x, float y) { return Fuse(x, y, 4.6f, .3f) || (Box(x, y, 1.5f, 3.3f, 7.7f, 13.7f, .9f) && !Box(x, y, 0, 5.3f, 10, 5.9f) && !Box(x, y, 0, 11.3f, 10, 11.9f)); });
    if (weapon == "c4") return Draw(18, 14, [](float x, float y) { return (Box(x, y, .5f, 3, 17.5f, 13.5f, 1.2f) && !Box(x, y, 2.5f, 5, 10, 8.2f) && !Box(x, y, 12, 5, 15.6f, 5.9f) && !Box(x, y, 12, 7.2f, 15.6f, 8.1f) && !Box(x, y, 2.5f, 10.2f, 15.6f, 11.2f)) || Box(x, y, 3.5f, .6f, 14.5f, 1.5f, .4f) || Box(x, y, 3.5f, .6f, 4.4f, 3.2f) || Box(x, y, 13.6f, .6f, 14.5f, 3.2f); });
    if (weapon == "elite") {   // two pistols, back to back
        const Shape one = Make(load, "p228");
        const int space = 2 * kFine;
        Shape both{one.wide * 2 + 2, one.tall, 2 * one.width + space, one.height, {}};
        if (one.ink.empty()) return one;
        both.ink.resize(static_cast<size_t>(both.width) * both.height);
        for (int y = 0; y < one.height; y++) for (int x = 0; x < one.width; x++) both.ink[static_cast<size_t>(y) * both.width + one.width - 1 - x] = both.ink[static_cast<size_t>(y) * both.width + one.width + space + x] = one.ink[static_cast<size_t>(y) * one.width + x];
        return both;
    }
    Small small;
    Shape out;
    if (!ReadSmall(load, weapon, small)) return out;
    if (FromModel(load, weapon, small, out)) return out;
    // Its model lies in a way that is hard to recognize.
    if (weapon == "mac10") return Draw(23, 16, [](float x, float y) { return Box(x, y, .5f, 2.4f, 18.5f, 7.6f, .5f) || Box(x, y, 18, 3.6f, 22.5f, 6, .3f) || Box(x, y, 9.6f, .8f, 11.6f, 3, .4f) || Box(x, y, 7.8f, 7, 11.6f, 15.6f, .3f) || (Box(x, y, 11, 7, 15.8f, 10.8f, .8f) && !Box(x, y, 11.6f, 7.6f, 14.9f, 9.9f, .5f)); });
    return Sharpen(small);
}
