#include "preview.h"
#include "buymenu.h"
#include "crosshair.h"
#include "damage.h"
#include "engine_files.h"
#include "hud.h"
#include "chat.h"
#include "killfeed.h"
#include "letters.h"
#include "messages.h"
#include "radar_map.h"
#include "scope.h"
#include "stats.h"
#include "studio.h"
#include "silhouettes.h"
#include "weapon_list.h"
#include "scoreboard.h"
#include "weapon_model.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#undef clamp   // the SDK has a macro with this name

namespace {
constexpr float kPi = 3.14159265f;
const cl_enginefunc_t *g_engine;

struct Colour { float r, g, b; };
Colour Mix(Colour a, Colour b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
struct Point { float x, y; };

struct Canvas {
    uint8_t *pixels;
    int width, height, stride;   // stride is how many pixels a row has in memory
    void Clear(int x, int y) { memset(pixels + (static_cast<size_t>(y) * stride + x) * 4, 0, 4); }   // see-through
    void Put(int x, int y, Colour c) {
        if (x < 0 || y < 0 || x >= width || y >= height) return;
        uint8_t *p = pixels + (static_cast<size_t>(y) * stride + x) * 4;
        p[0] = static_cast<uint8_t>(std::clamp(c.r, 0.f, 255.f)); p[1] = static_cast<uint8_t>(std::clamp(c.g, 0.f, 255.f)); p[2] = static_cast<uint8_t>(std::clamp(c.b, 0.f, 255.f)); p[3] = 255;
    }
    bool Shows(int x, int y) const { return pixels[(static_cast<size_t>(y) * stride + x) * 4 + 3] != 0; }   // false in the space between two pictures
    Colour Get(int x, int y) const { const uint8_t *p = pixels + (static_cast<size_t>(y) * stride + x) * 4; return {float(p[0]), float(p[1]), float(p[2])}; }
};

// A place to look at: sky, a brick wall and sand. x and y go from -1 to 1 across the width, turned is in degrees.
Colour Scene(float x, float y, float turned) {
    if (y > .2f) return Mix({150, 128, 92}, {196, 172, 128}, std::min(1.f, (y - .2f) * 1.6f));
    if (y < -.3f) return Mix({172, 196, 214}, {96, 138, 180}, std::min(1.f, (-.3f - y) * 1.6f));
    const float along = (x + turned / 45) * 5 + 100, up = (y + .3f) * 12, row = floorf(up);
    const float side = along + (static_cast<int>(row) & 1 ? .5f : 0), brick = floorf(side);
    if (up - row < .09f || side - brick < .045f) return {118, 98, 70};
    const int shade = (static_cast<int>(brick) * 7 + static_cast<int>(row) * 13) % 5;
    return {168.f + shade * 4, 143.f + shade * 4, 103.f + shade * 3};
}

// ---------- crosshair ----------
bool ReadSprite(const char *name, int &width, int &height, std::vector<uint8_t> &rgb);
struct { bool tried; int width, height; std::vector<uint8_t> rgb; } g_oldScope;

// Top: the whole scope. Below: its middle at its real size.
void DrawScope(Canvas &to, int screenHeight, const preview::Value &value) {
    constexpr int kClose = 64, space = 6;
    if (!g_oldScope.tried) { g_oldScope.tried = true; ReadSprite("sprites/sniper_scope.spr", g_oldScope.width, g_oldScope.height, g_oldScope.rgb); }
    constexpr float kZoom = .45f;   // the scene looks closer through a scope
    const int tall = to.height - kClose - space, below = tall + space, H = std::max(screenHeight, 1), W = H;
    const float small = static_cast<float>(tall) / H, radius = scope::Radius(H) * small, cx = to.width / 2.f, cy = tall / 2.f;
    const auto lines = [&](float middleX, float middleY, float scale, int top, int bottom) {
        const auto box = [&](int x, int y, int w, int h, int r, int g, int b, int a) {
            float x0 = middleX + (x - W / 2) * scale, y0 = middleY + (y - H / 2) * scale, x1 = x0 + w * scale, y1 = y0 + h * scale;
            // On the small screen a thin line would nearly vanish, so there it gets a whole pixel.
            if (x1 - x0 < 1) { x0 = floorf(x0); x1 = x0 + 1; }
            if (y1 - y0 < 1) { y0 = floorf(y0); y1 = y0 + 1; }
            for (int j = std::max(top, static_cast<int>(floorf(y0))); j < std::min(bottom, static_cast<int>(ceilf(y1))); j++) for (int i = std::max(0, static_cast<int>(floorf(x0))); i < std::min(to.width, static_cast<int>(ceilf(x1))); i++) {
                const float covered = (std::min(x1, i + 1.f) - std::max(x0, static_cast<float>(i))) * (std::min(y1, j + 1.f) - std::max(y0, static_cast<float>(j)));
                to.Put(i, j, Mix(to.Get(i, j), {float(r), float(g), float(b)}, std::clamp(covered, 0.f, 1.f) * a / 255));
            }
        };
        scope::Paint(value, W, H, box);
        if (value("scope_style") >= .5f) return;
        const auto &old = g_oldScope;   // the game's own has its picture on top. White is see-through
        if (!old.rgb.empty()) for (int y = 0; y < old.height; y++) for (int x = 0; x < old.width; x++) {
            const uint8_t *p = &old.rgb[(static_cast<size_t>(y) * old.width + x) * 3];
            if (p[0] + p[1] + p[2] < 750) box(W / 2 + x - old.width / 2, H / 2 + y - old.height / 2, 1, 1, p[0], p[1], p[2], 255);
        }
    };
    for (int y = 0; y < to.height; y++) for (int x = 0; x < to.width; x++) {
        if (y < tall) to.Put(x, y, Scene((x * 2.f - to.width) / to.width * kZoom, (y * 2.f - tall) / to.width * kZoom, 0));
        else if (y >= below) to.Put(x, y, Scene((x * 2.f - to.width) / to.width * kZoom * .3f, ((y - below) * 2.f - kClose) / to.width * kZoom * .3f, 0));
        else to.Clear(x, y);
    }
    lines(floorf(cx), floorf(cy), small, 0, tall);
    for (int y = 0; y < tall; y++) for (int x = 0; x < to.width; x++) {   // the black around it, over the ends of the lines
        const float dx = x + .5f - cx, dy = y + .5f - cy;
        to.Put(x, y, Mix(to.Get(x, y), {0, 0, 0}, std::clamp(sqrtf(dx * dx + dy * dy) - radius + .5f, 0.f, 1.f)));
    }
    lines(floorf(cx), below + kClose / 2.f, 1, below, below + kClose);
}

crosshair::Look CrosshairLook(const preview::Value &value) {
    crosshair::Look look;   // starts out the same as the game's own
    const auto whole = [&](const char *name) { return static_cast<int>(lroundf(value(name))); };
    const int style = whole("crosshair_style");
    if (style) look = {whole("crosshair_size"), whole("crosshair_gap"), whole("crosshair_thickness"), whole("crosshair_outline"), whole("crosshair_dot") != 0, whole("crosshair_t") != 0,
                       whole("crosshair_red"), whole("crosshair_green"), whole("crosshair_blue"), whole("crosshair_alpha")};
    look.spreads = style != 1;
    return look;
}
void DrawCrosshair(Canvas &to, int screenHeight, const preview::Value &value, double seconds) {
    if (value("OxetCrosshairPart") >= .5f) { DrawScope(to, screenHeight, value); return; }
    for (int y = 0; y < to.height; y++) for (int x = 0; x < to.width; x++)
        to.Put(x, y, Scene((x * 2.f - to.width) / to.width, (y * 2.f - to.height) / to.width, 0));
    int gameGap = 5;
    const int style = static_cast<int>(lroundf(value("crosshair_style")));
    const crosshair::Look look = CrosshairLook(value);
    if (style == 2) gameGap += static_cast<int>(lroundf(8 * std::clamp(static_cast<float>(sin(seconds * 2.2)) * 1.5f + .5f, 0.f, 1.f)));   // stand, walk, stand
    crosshair::Paint(look, to.width / 2, to.height / 2, gameGap, [&](int x, int y, int w, int h, int r, int g, int b, int a) {
        for (int j = std::max(y, 0); j < std::min(y + h, to.height); j++) for (int i = std::max(x, 0); i < std::min(x + w, to.width); i++)
            to.Put(i, j, Mix(to.Get(i, j), {float(r), float(g), float(b)}, a / 255.f));
    });
}

// ---------- viewmodel ----------
// The game's own AK-47, standing still.
using weapon_model::Corner; using weapon_model::Skin;
struct Weapon : weapon_model::Model { using Triangle = weapon_model::Triangle; bool tried = false; } g_weapon;

double g_moveUntil;       // the example walks and turns for a moment after you change one of those two settings
float g_lastMoves[2] = {-1, -1};

void DrawViewmodel(Canvas &to, const preview::Value &value, double seconds) {
    if (!g_weapon.tried) { g_weapon.tried = true; if (!g_engine || !weapon_model::Read(EngineLoader(g_engine), "models/v_ak47.mdl", g_weapon)) g_weapon.triangles.clear(); }

    // Walking and turning, worked out the way the game and Oxet do it.
    const float left_ = static_cast<float>(g_moveUntil - seconds), moving = std::clamp(left_, 0.f, 1.f), now = static_cast<float>(seconds - g_moveUntil);
    const float walk = (.75f + 1.75f * sinf(now * 2 * kPi / .8f)) * .4f * value("viewmodel_bob") * moving;
    constexpr float kTurns = 3, kFar = 25;   // turns this fast, this many degrees each way
    const float turned = kFar * sinf(now * kTurns) * moving, behind = kFar * kTurns / 12 * cosf(now * kTurns - atanf(kTurns / 12)) * moving;   // what a lag of 12 a second settles to
    const float lag = std::clamp(-behind, -10.f, 10.f) * value("viewmodel_sway") * .4f * kPi / 180, sy = sinf(lag), cy = cosf(lag);

    constexpr int kFine = 2;   // draws at twice the size, so edges come out smooth
    const int w = to.width * kFine, h = to.height * kFine;
    std::vector<float> depth(static_cast<size_t>(w) * h, 0.f);   // one divided by the distance
    std::vector<Colour> fine(static_cast<size_t>(w) * h);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) fine[static_cast<size_t>(y) * w + x] = Scene((x * 2.f - w) / w, (y * 2.f - h) / w, -turned);

    const float zoom = 1 / tanf(value("viewmodel_fov") * kPi / 360) * w / 2;
    const cvar_t *hand = g_engine ? g_engine->pfnGetCvarPointer("cl_righthand") : nullptr;
    const float mirror = !hand || hand->value != 0 ? -1.f : 1.f;   // the file has the weapon in the left hand
    for (const Weapon::Triangle &t : g_weapon.triangles) {
        struct { float x, y, d, light, s, t; } c[3];
        bool behindEye = false;
        for (int i = 0; i < 3; i++) {
            const float *p = t.corner[i].at, x = p[0], y = p[1] * mirror;
            const float forward = x * cy - y * sy + value("viewmodel_offset_y") + walk, left = x * sy + y * cy - value("viewmodel_offset_x"), up = p[2] - 1 + value("viewmodel_offset_z");
            if (forward < 1) { behindEye = true; break; }
            const float d = 1 / forward;
            c[i] = {w / 2.f - left * d * zoom, h / 2.f - up * d * zoom, d, t.corner[i].light * d, t.corner[i].s * d, t.corner[i].t * d};
        }
        if (behindEye) continue;
        const float area = (c[1].x - c[0].x) * (c[2].y - c[0].y) - (c[2].x - c[0].x) * (c[1].y - c[0].y);
        if (area * mirror >= 0) continue;   // seen from its back
        const Skin &skin = g_weapon.skins[t.skin];
        const int x0 = std::max(0, static_cast<int>(floorf(std::min({c[0].x, c[1].x, c[2].x})))), x1 = std::min(w - 1, static_cast<int>(ceilf(std::max({c[0].x, c[1].x, c[2].x}))));
        const int y0 = std::max(0, static_cast<int>(floorf(std::min({c[0].y, c[1].y, c[2].y})))), y1 = std::min(h - 1, static_cast<int>(ceilf(std::max({c[0].y, c[1].y, c[2].y}))));
        for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
            const float px = x + .5f, py = y + .5f;
            const float b1 = ((px - c[0].x) * (c[2].y - c[0].y) - (c[2].x - c[0].x) * (py - c[0].y)) / area, b2 = ((c[1].x - c[0].x) * (py - c[0].y) - (px - c[0].x) * (c[1].y - c[0].y)) / area, b0 = 1 - b1 - b2;
            if (b0 < 0 || b1 < 0 || b2 < 0) continue;
            const float d = c[0].d * b0 + c[1].d * b1 + c[2].d * b2;
            float &nearest = depth[static_cast<size_t>(y) * w + x];
            if (d <= nearest) continue;
            const auto even = [&](auto part) { return (c[0].*part * b0 + c[1].*part * b1 + c[2].*part * b2) / d; };
            using C = std::remove_reference_t<decltype(c[0])>;
            const int s = std::clamp(static_cast<int>(even(&C::s)), 0, skin.width - 1), v = std::clamp(static_cast<int>(even(&C::t)), 0, skin.height - 1);
            const uint8_t index = skin.pixels[v * skin.width + s], *rgb = skin.colours + index * 3;
            if (skin.holes && index == 255) continue;
            nearest = d;
            const float light = even(&C::light);
            fine[static_cast<size_t>(y) * w + x] = {std::min(rgb[0] * light, 255.f), std::min(rgb[1] * light, 255.f), std::min(rgb[2] * light, 255.f)};
        }
    }
    for (int y = 0; y < to.height; y++) for (int x = 0; x < to.width; x++) {
        Colour sum{};
        for (int j = 0; j < kFine; j++) for (int i = 0; i < kFine; i++) { const Colour &c = fine[static_cast<size_t>(y * kFine + j) * w + x * kFine + i]; sum = {sum.r + c.r, sum.g + c.g, sum.b + c.b}; }
        constexpr float k = 1.f / (kFine * kFine);
        to.Put(x, y, {sum.r * k, sum.g * k, sum.b * k});
    }
}

// A sprite file: ten numbers, its colours, then the first picture.
bool ReadSprite(const char *name, int &width, int &height, std::vector<uint8_t> &rgb) {
    std::vector<uint8_t> f;
    if (!g_engine || !EngineLoader(g_engine)(name, f) || f.size() < 42 || memcmp(f.data(), "IDSP", 4)) return false;
    const auto number = [&](size_t at) { int v = 0; if (at + 4 <= f.size()) memcpy(&v, f.data() + at, 4); return v; };
    const size_t colours = f[40] | f[41] << 8, frame = 42 + colours * 3;
    const int w = number(frame + 12), h = number(frame + 16);
    if (!colours || colours > 256 || w < 1 || h < 1 || w > 512 || h > 512 || frame + 20 + static_cast<size_t>(w) * h > f.size()) return false;
    for (int i = 0; i < w * h; i++) { const size_t c = std::min<size_t>(f[frame + 20 + i], colours - 1); rgb.insert(rgb.end(), &f[42 + c * 3], &f[42 + c * 3] + 3); }
    width = w; height = h;
    return true;
}

// ---------- radar ----------
struct Radar {
    bool tried = false;
    radar::Picture map;               // de_dust2 from above
    std::vector<radar::Picture> smaller;   // the same at half, a quarter, ... of the size
    int spriteWidth = 0, spriteHeight = 0;
    std::vector<uint8_t> sprite;      // the game's own radar, RGB
} g_radar;

void ReadRadar() {
    g_radar.tried = true;
    if (!g_engine) return;
    const rt::Loader load = EngineLoader(g_engine);
    if (!radar::FromOverview("maps/de_dust2.bsp", load, g_radar.map)) g_radar.map = {};
    const radar::Picture *from = &g_radar.map;
    g_radar.smaller.reserve(8);
    while (from->width >= 16 && from->height >= 16 && g_radar.smaller.size() < 6) {
        radar::Picture half = {};
        half.width = from->width / 2; half.height = from->height / 2;
        half.pixels.resize(static_cast<size_t>(half.width) * half.height * 4);
        for (int y = 0; y < half.height; y++) for (int x = 0; x < half.width; x++) for (int c = 0; c < 4; c++) {
            const auto one = [&](int i, int j) { return from->pixels[(static_cast<size_t>(y * 2 + j) * from->width + x * 2 + i) * 4 + c]; };
            half.pixels[(static_cast<size_t>(y) * half.width + x) * 4 + c] = static_cast<uint8_t>((one(0, 0) + one(1, 0) + one(0, 1) + one(1, 1)) / 4);
        }
        g_radar.smaller.push_back(std::move(half));
        from = &g_radar.smaller.back();
    }
    ReadSprite("sprites/radar640.spr", g_radar.spriteWidth, g_radar.spriteHeight, g_radar.sprite);
}

bool Inside(const std::vector<Point> &shape, float x, float y) {
    bool in = false;
    for (size_t i = 0, j = shape.size() - 1; i < shape.size(); j = i++)
        if ((shape[i].y > y) != (shape[j].y > y) && x < (shape[j].x - shape[i].x) * (y - shape[i].y) / (shape[j].y - shape[i].y) + shape[i].x) in = !in;
    return in;
}

// The radar as radar.cpp draws it, around a middle. dot is the size of a teammate.
void DrawOxetRadar(Canvas &to, Point middle, float radius, float dot, const preview::Value &value, float yaw) {
    constexpr float kEye[2] = {-300, 1150};   // the middle of the map
    constexpr float kMates[][2] = {{-520, 1700}, {180, 900}, {-1150, 1500}, {900, 2100}};
    const bool circle = value("radar_round") >= .5f, turns = value("radar_rotate") >= .5f;
    const float solid = value("radar_alpha") / 255, pixel = value("radar_range") / radius;
    const float up = (turns ? yaw : g_radar.map.up) * kPi / 180, ux = cosf(up), uy = sinf(up);

    struct Mark { Point at; float size; std::vector<Point> shape; Colour colour; };   // no shape is a dot
    std::vector<Mark> marks;
    for (const auto &mate : kMates) {
        const float dx = mate[0] - kEye[0], dy = mate[1] - kEye[1];
        Point p{(dx * uy - dy * ux) / pixel, -(dx * ux + dy * uy) / pixel};
        const float room = radius - dot * 1.4f, far_ = circle ? sqrtf(p.x * p.x + p.y * p.y) : std::max(fabsf(p.x), fabsf(p.y));
        if (far_ > room) { p.x *= room / far_; p.y *= room / far_; }
        for (float s : {1.4f, 1.f}) marks.push_back({{middle.x + p.x, middle.y + p.y}, dot * s, {}, s > 1 ? Colour{0, 0, 0} : Colour{95, 170, 255}});
    }
    const float angle = turns ? 0 : (g_radar.map.up - yaw) * kPi / 180, c = cosf(angle), s = sinf(angle);
    for (float size : {1.47f, 1.05f}) {
        Mark m{middle, 0, {}, size > 1.2f ? Colour{0, 0, 0} : Colour{255, 255, 255}};
        for (Point p : {Point{0, -1.5f}, {1.05f, 1.1f}, {0, .55f}, {-1.05f, 1.1f}}) m.shape.push_back({middle.x + (p.x * c - p.y * s) * size * dot, middle.y + (p.x * s + p.y * c) * size * dot});
        marks.push_back(m);
    }

    // The copy of the map whose pixels are about as big as ours.
    const radar::Picture *map = &g_radar.map;
    const float *u = g_radar.map.u, *v = g_radar.map.v;
    constexpr int kFine = 3;
    if (map->width) {
        const float step = pixel / kFine * sqrtf(u[0] * u[0] + u[1] * u[1]) * map->width;   // the big picture's pixels for each of our looks
        for (size_t i = 0; i < g_radar.smaller.size() && step > 1.5f * (1 << i); i++) map = &g_radar.smaller[i];
    }
    std::vector<const Mark *> near_;   // the ones that can touch the pixel at hand
    const int reach = static_cast<int>(radius) + 2;
    for (int y = static_cast<int>(middle.y) - reach; y <= static_cast<int>(middle.y) + reach; y++) for (int x = static_cast<int>(middle.x) - reach; x <= static_cast<int>(middle.x) + reach; x++) {
        if (x < 0 || y < 0 || x >= to.width || y >= to.height || !to.Shows(x, y)) continue;
        const Colour under = to.Get(x, y);
        const float cx = x + .5f - middle.x, cy = y + .5f - middle.y;
        if ((circle ? sqrtf(cx * cx + cy * cy) : std::max(fabsf(cx), fabsf(cy))) > radius + 1) continue;
        near_.clear();
        for (const Mark &m : marks) { const float reach_ = (m.shape.empty() ? m.size : dot * 2.3f) + 1; if (fabsf(x + .5f - m.at.x) < reach_ && fabsf(y + .5f - m.at.y) < reach_) near_.push_back(&m); }
        Colour sum{};
        for (int k = 0; k < kFine * kFine; k++) {
            const float px = x + (k % kFine + .5f) / kFine, py = y + (k / kFine + .5f) / kFine, dx = px - middle.x, dy = py - middle.y;
            const float out = circle ? sqrtf(dx * dx + dy * dy) : std::max(fabsf(dx), fabsf(dy));
            Colour at = under;
            if (out < radius) at = Mix(at, {150, 155, 165}, .55f * solid);
            if (out < radius - 1.5f) {
                at = Mix(at, {14, 16, 20}, .8f * solid);
                const float right = dx * pixel, forward = -dy * pixel, wx = kEye[0] + ux * forward + uy * right, wy = kEye[1] + uy * forward - ux * right;
                const float s_ = wx * u[0] + wy * u[1] + u[2], t_ = wx * v[0] + wy * v[1] + v[2];
                if (map->width && s_ >= 0 && t_ >= 0 && s_ < 1 && t_ < 1) {
                    const uint8_t *m = &map->pixels[(static_cast<size_t>(t_ * map->height) * map->width + static_cast<size_t>(s_ * map->width)) * 4];
                    const float keep = 1 - m[3] / 255.f * solid;
                    at = {at.r * keep + m[0] * solid, at.g * keep + m[1] * solid, at.b * keep + m[2] * solid};
                }
            }
            for (const Mark *one : near_) {
                const Mark &m = *one;
                const float mx = px - m.at.x, my = py - m.at.y;
                if (m.shape.empty() ? mx * mx + my * my < m.size * m.size : Inside(m.shape, px, py)) at = Mix(at, m.colour, m.colour.r + m.colour.g > 0 ? 1.f : .75f);
            }
            sum = {sum.r + at.r, sum.g + at.g, sum.b + at.b};
        }
        constexpr float k = 1.f / (kFine * kFine);
        to.Put(x, y, {sum.r * k, sum.g * k, sum.b * k});
    }
}

// The game's green radar, which adds its colour to what is behind it.
void DrawGameRadar(Canvas &to, float left, float top, float size) {
    if (g_radar.sprite.empty()) return;
    for (int y = static_cast<int>(top); y < top + size; y++) for (int x = static_cast<int>(left); x < left + size; x++) {
        const int s = static_cast<int>((x - left) / size * g_radar.spriteWidth), t = static_cast<int>((y - top) / size * g_radar.spriteHeight);
        if (x < 0 || y < 0 || x >= to.width || y >= to.height || s < 0 || t < 0 || s >= g_radar.spriteWidth || t >= g_radar.spriteHeight) continue;
        const uint8_t *p = &g_radar.sprite[(static_cast<size_t>(t) * g_radar.spriteWidth + s) * 3];
        const Colour c = to.Get(x, y);
        to.Put(x, y, {c.r + p[0] * 25 / 255.f, c.g + p[1] * 75 / 255.f, c.b + p[2] * 25 / 255.f});
    }
}

// How big the radar is and where its middle is, in the screen's pixels.
struct RadarSpot { float radius, dot; Point middle; };
RadarSpot SpotOf(float W, float H, const preview::Value &value) {
    const float edge = floorf(H / 90), scale = value("radar_scale"), radius = std::min(floorf(H * scale / 10), std::min(W, H) / 2 - edge);
    return {radius, std::max(3.f, H / 270 * sqrtf(scale)), {edge + radius + (W - 2 * (edge + radius)) * value("radar_x") / 100, edge + radius + (H - 2 * (edge + radius)) * value("radar_y") / 100}};
}

// Left: the radar up close. Right: your whole screen, with the radar where it will be and as big as it will be.
void DrawRadar(Canvas &to, int screenWidth, int screenHeight, const preview::Value &value, double seconds) {
    if (!g_radar.tried) ReadRadar();
    const float yaw = 90 + 40 * static_cast<float>(sin(seconds * .5));
    const int close = to.height, space = 8, wide = to.width - close - space, tall = std::min(to.height, wide * screenHeight / std::max(screenWidth, 1));
    for (int y = 0; y < to.height; y++) for (int x = 0; x < to.width; x++) {
        if (x < close) to.Put(x, y, Scene((x * 2.f - close) / close, (y * 2.f - close) / close, 0));
        else if (x >= close + space && y < tall) {
            const int sx = x - close - space;
            const bool edge = sx == 0 || y == 0 || sx == wide - 1 || y == tall - 1;
            to.Put(x, y, edge ? Colour{20, 22, 18} : Scene((sx * 2.f - wide) / wide, (y * 2.f - tall) / wide, 0));
        }
        else to.Clear(x, y);
    }
    const float small = static_cast<float>(wide) / screenWidth;
    if (value("radar_style") < .5f) {
        DrawGameRadar(to, 4, 4, close - 8.f);
        DrawGameRadar(to, close + space + 1.f, 1, g_radar.spriteWidth * small);
        return;
    }
    const auto [radius, dot, middle] = SpotOf(static_cast<float>(screenWidth), static_cast<float>(screenHeight), value);
    const float big = (close / 2.f - 6) / radius;
    DrawOxetRadar(to, {close / 2.f, close / 2.f}, radius * big, dot * big, value, yaw);
    DrawOxetRadar(to, {close + space + middle.x * small, middle.y * small}, radius * small, std::max(dot * small, .8f), value, yaw);
}

// ---------- HUD ----------
struct Sheet { bool tried = false; int width = 0, height = 0; std::vector<uint8_t> rgb; } g_numbers;   // the game's own numbers and icons

// Puts parts of the HUD on the example. scale is how many of our pixels one of the screen's is, left and top where the screen starts.
void PutQuads(Canvas &to, const std::vector<hud::Quad> &quads, float left, float top, float scale) {
    // Copies of the picture with the numbers at a half, a quarter, ... of the size, so small ones look smooth.
    struct Level { int w, h; std::vector<uint8_t> pixels; };
    static const std::vector<Level> levels = [] {
        std::vector<Level> all{{hud::Atlas::kWide, hud::Atlas::kTall, hud::GetAtlas().pixels}};
        while (all.size() < 6) {
            const Level &b = all.back();
            Level s{b.w / 2, b.h / 2, {}};
            for (int y = 0; y < s.h; y++) for (int x = 0; x < s.w; x++) s.pixels.push_back(static_cast<uint8_t>((b.pixels[(y * 2) * b.w + x * 2] + b.pixels[(y * 2) * b.w + x * 2 + 1] + b.pixels[(y * 2 + 1) * b.w + x * 2] + b.pixels[(y * 2 + 1) * b.w + x * 2 + 1]) / 4));
            all.push_back(std::move(s));
        }
        return all;
    }();
    for (const hud::Quad &q : quads) {
        float x0 = left + q.x * scale, y0 = top + q.y * scale, w = q.w * scale, h = q.h * scale;
        if (q.from.y >= hud::GetAtlas().round.y) {   // the pieces of a plate end on whole pixels, so no lines show between them
            const float x1 = roundf(x0 + w), y1 = roundf(y0 + h);
            x0 = roundf(x0); y0 = roundf(y0); w = x1 - x0; h = y1 - y0;
        }
        if (w <= 0 || h <= 0) continue;
        constexpr int kFine = 4;
        const float step = std::max(q.from.w / w, q.from.h / h) / kFine;
        size_t k = 0;
        while (k + 1 < levels.size() && step > 1.5f * (1 << k)) k++;
        const Level &l = levels[k];
        const float shrink = 1.f / (1 << k);
        for (int y = std::max(0, static_cast<int>(floorf(y0))); y < std::min(to.height, static_cast<int>(ceilf(y0 + h))); y++) for (int x = std::max(0, static_cast<int>(floorf(x0))); x < std::min(to.width, static_cast<int>(ceilf(x0 + w))); x++) {
            int sum = 0;
            for (int n = 0; n < kFine * kFine; n++) {
                const float u = (x + (n % kFine + .5f) / kFine - x0) / w, v = (y + (n / kFine + .5f) / kFine - y0) / h;
                if (u < 0 || v < 0 || u >= 1 || v >= 1) continue;
                const int s = std::clamp(static_cast<int>((q.from.x + u * q.from.w) * shrink), 0, l.w - 1), t = std::clamp(static_cast<int>((q.from.y + v * q.from.h) * shrink), 0, l.h - 1);
                sum += l.pixels[static_cast<size_t>(t) * l.w + s];
            }
            if (sum && to.Shows(x, y)) to.Put(x, y, Mix(to.Get(x, y), {q.colour.r, q.colour.g, q.colour.b}, q.colour.a * sum / (255.f * kFine * kFine)));
        }
    }
}

// The same moment in the game's own HUD, in the places where the game puts it.
struct Own { int x, y, w, h, s, t; };   // where on the screen, and where in its picture. s is -1 for a plain box
std::vector<Own> GameHud(int part, int W, int H) {
    constexpr int kDigits[] = {0, 23, 47, 70, 95, 119, 144, 169, 192, 216};
    std::vector<Own> out;
    const auto digits = [&](int x, int y, const char *text) { for (; *text; text++, x += 20) out.push_back({x, y, 20, 25, kDigits[*text - '0'], 0}); };
    const int low = H - 37;
    switch (part) {
    case hud::kHealth: out.push_back({12, low, 24, 24, 48, 25}); digits(34, low, "100"); break;
    case hud::kArmor: out.push_back({W / 5, low, 24, 24, 0, 124}); digits(W / 5 + 24, low, "100"); break;
    case hud::kAmmo: digits(W - 164, low, "30"); out.push_back({W - 114, low, 2, 25, -1, 0}); digits(W - 82, low, "90"); out.push_back({W - 42, low - 3, 24, 24, 72, 72}); break;
    case hud::kMoney: out.push_back({W - 134, H - 75, 18, 25, 192, 25}); digits(W - 96, H - 75, "3450"); break;
    case hud::kTimer: out.push_back({W / 2 - 64, low, 24, 24, 144, 72}); digits(W / 2 - 20, low, "1"); out.push_back({W / 2 + 2, low + 7, 3, 3, -1, 0}); out.push_back({W / 2 + 2, low + 16, 3, 3, -1, 0}); digits(W / 2 + 8, low, "45"); break;
    }
    return out;
}
// Puts them on the example, with a point of the part at (left, top) and everything that much bigger.
void PutGameHud(Canvas &to, const std::vector<Own> &pieces, const hud::Look &look, int part, float left, float top, float scale) {
    if (g_numbers.rgb.empty()) return;
    const hud::Colour ink = hud::GameColour(look, part, 100, 62, 0);   // the shade the game uses when nothing just changed
    for (const Own &p : pieces) {
        const float x0 = left + p.x * scale, y0 = top + p.y * scale;
        for (int y = std::max(0, static_cast<int>(floorf(y0))); y < std::min(to.height, static_cast<int>(ceilf(y0 + p.h * scale))); y++) for (int x = std::max(0, static_cast<int>(floorf(x0))); x < std::min(to.width, static_cast<int>(ceilf(x0 + p.w * scale))); x++) {
            constexpr int kFine = 6;
            int sum[3]{};
            for (int n = 0; n < kFine * kFine; n++) {
                const float u = (x + (n % kFine + .5f) / kFine - x0) / scale, v = (y + (n / kFine + .5f) / kFine - y0) / scale;
                const int s = p.s + static_cast<int>(u), t = p.t + static_cast<int>(v);
                if (u < 0 || v < 0 || u >= p.w || v >= p.h || (p.s >= 0 && (s >= g_numbers.width || t >= g_numbers.height))) continue;
                for (int c = 0; c < 3; c++) sum[c] += p.s < 0 ? 200 : g_numbers.rgb[(static_cast<size_t>(t) * g_numbers.width + s) * 3 + c];
            }
            constexpr float k = 1.f / (kFine * kFine * 255);
            if (!to.Shows(x, y)) continue;
            const Colour under = to.Get(x, y);
            to.Put(x, y, {under.r + sum[0] * k * ink.r, under.g + sum[1] * k * ink.g, under.b + sum[2] * k * ink.b});   // added to what is behind it
        }
    }
}

// ---------- your whole screen, and something up close below it ----------
struct TwoViews { float small; int left, below; };   // small: how much smaller the screen is than the real one
TwoViews DrawTwoViews(Canvas &to, float W, float H, int close) {
    constexpr int space = 6;
    const float small = std::min(to.width / W, (to.height - close - space) / H);
    const int wide = static_cast<int>(W * small), tall = static_cast<int>(H * small), left = (to.width - wide) / 2, below = tall + space;
    for (int y = 0; y < to.height; y++) for (int x = 0; x < to.width; x++) {
        const int sx = x - left;
        if (y < tall && sx >= 0 && sx < wide) {
            const bool edge = sx == 0 || y == 0 || sx == wide - 1 || y == tall - 1;
            to.Put(x, y, edge ? Colour{20, 22, 18} : Scene((sx * 2.f - wide) / wide, (y * 2.f - tall) / wide, 0));
        }
        else if (y >= below && y < below + close) to.Put(x, y, Scene((x * 2.f - to.width) / to.width, .35f + (y - below) * .5f / close, 0));
        else to.Clear(x, y);
    }
    return {small, left, below};
}
// Draws with places in the screen's pixels. x0 and y0 are where the left top of the screen would be.
struct Shrunk {
    Canvas &to;
    float x0, y0, fit;
    template <class F> void Blend(float x, float y, float w, float h, hud::Colour c, const F &solid, bool add = false) const {   // solid: how much of each pixel, from its place in the box. add: on top of what is there, like light
        const float l = x0 + x * fit, t = y0 + y * fit;
        for (int j = std::max(0, static_cast<int>(floorf(t))); j < std::min(to.height, static_cast<int>(ceilf(t + h * fit))); j++) for (int i = std::max(0, static_cast<int>(floorf(l))); i < std::min(to.width, static_cast<int>(ceilf(l + w * fit))); i++) {
            constexpr int kFine = 4;
            float sum = 0;
            for (int n = 0; n < kFine * kFine; n++) {
                const float u = (i + (n % kFine + .5f) / kFine - l) / fit, v = (j + (n / kFine + .5f) / kFine - t) / fit;
                if (u >= 0 && v >= 0 && u < w && v < h) sum += solid(u, v);
            }
            if (!to.Shows(i, j)) continue;
            const Colour under = to.Get(i, j);
            const float k = sum / (kFine * kFine) * c.a;
            to.Put(i, j, add ? Colour{under.r + c.r * k, under.g + c.g * k, under.b + c.b * k} : Mix(under, {c.r, c.g, c.b}, k));
        }
    }
    void Box(float x, float y, float w, float h, hud::Colour c) const { Blend(x, y, w, h, c, [](float, float) { return 1.f; }); }
    void Text(const letters::Words &word, float x, float y, float shadow, hud::Colour colour) const {
        const auto ink = [&](float u, float v) { return word.ink[static_cast<size_t>(v) * word.width + static_cast<size_t>(u)] / 255.f; };
        const float w = static_cast<float>(word.width), h = static_cast<float>(word.height);
        Blend(x + shadow, y + shadow, w, h, {0, 0, 0, 1}, ink);
        Blend(x, y, w, h, colour, ink);
    }
};

// ---------- hit marks and round messages, on the HUD's page ----------
struct { bool tried = false; damage::Shapes shapes; } g_marks;

void PutHit(const Shrunk &on, const damage::Look &look, int side, float W, float H) {
    const hud::Colour c = damage::Tint(look, 255, 0, 0);
    if (look.arcs) {
        const damage::Ring ring = damage::RingOf(look, H);
        const float reach = ring.radius + ring.thick, turn = side * kPi / 2;
        const auto band = [&](float half) {
            return [&, half](float u, float v) {
                const float x = u - reach, y = v - reach;
                if (fabsf(sqrtf(x * x + y * y) - ring.radius) > half) return 0.f;
                float angle = atan2f(x, -y) - turn;
                if (angle < -kPi) angle += 2 * kPi;
                return fabsf(angle) < ring.half ? damage::Along(fabsf(angle) / ring.half) : 0.f;
            };
        };
        on.Blend(W / 2 - reach, H / 2 - reach, 2 * reach, 2 * reach, {0, 0, 0, c.a * .4f}, band(ring.thick / 2 + 1));
        on.Blend(W / 2 - reach, H / 2 - reach, 2 * reach, 2 * reach, c, band(ring.thick / 2));
        return;
    }
    if (!g_marks.tried) { g_marks.tried = true; if (g_engine) g_marks.shapes = damage::ReadShapes(EngineLoader(g_engine), "sprites/640_pain.spr"); }
    const damage::Shapes &all = g_marks.shapes;
    if (!all.side) return;
    const hud::Area at = damage::Mark(look, side, static_cast<float>(all.size[side].w), static_cast<float>(all.size[side].h), W, H);
    on.Blend(at.x, at.y, at.w, at.h, c, [&](float u, float v) {
        const int s = std::min(static_cast<int>(u / look.scale), all.size[side].w - 1) + (side & 1 ? all.side / 2 : 0), t = std::min(static_cast<int>(v / look.scale), all.size[side].h - 1) + (side & 2 ? all.side / 2 : 0);
        return all.pixels[static_cast<size_t>(t) * all.side + s] / 255.f;
    }, true);
}
// Top: hit from the front and from the left. Below: the one from the front at its real size, if it fits.
void DrawHits(Canvas &to, const Shrunk &screen, float below, float close, float W, float H, const preview::Value &value) {
    const damage::Look look = damage::ReadLook(value);
    for (const int side : {damage::kFront, damage::kLeft}) PutHit(screen, look, side, W, H);
    float wide, tall, middle;
    if (look.arcs) {
        const damage::Ring ring = damage::RingOf(look, H);
        const float in = (ring.radius - ring.thick / 2) * cosf(ring.half), out = ring.radius + ring.thick / 2;
        wide = 2 * out * sinf(ring.half); tall = out - in; middle = H / 2 - (in + out) / 2;
    } else {
        const hud::Area at = damage::Mark(look, damage::kFront, 128, 48, W, H);
        wide = at.w; tall = at.h; middle = at.y + at.h / 2;
    }
    const float fit = std::min({1.f, (to.width - 8) / wide, (close - 8) / tall});
    PutHit({to, to.width / 2.f - W / 2 * fit, below + close / 2 - middle * fit, fit}, look, damage::kFront, W, H);
}

// Top: a message in its place. Below: the same at its real size, if it fits.
void DrawMessage(Canvas &to, const Shrunk &screen, float below, float close, float W, float H, const preview::Value &value) {
    const messages::Look look = messages::ReadLook(value);
    const float step = chat::UsualHome(H).step * look.scale;
    const letters::Words words = letters::Write("Terrorists Win!", std::max(6, static_cast<int>(lroundf(step))));
    std::vector<messages::Line> lines{{static_cast<float>(words.width)}};
    const hud::Area plate = messages::Place(look, W, H, step, lines);
    const auto put = [&](const Shrunk &on) {
        if (look.background > 0) on.Box(plate.x, plate.y, plate.w, plate.h, {12, 14, 18, look.background});
        on.Text(words, lines[0].x, lines[0].y, std::max(1.f, roundf(look.scale)), look.colour);
    };
    put(screen);
    const float fit = std::min({1.f, (to.width - 8) / plate.w, (close - 8) / plate.h});
    put({to, roundf(to.width / 2.f - (plate.x + plate.w / 2) * fit), roundf(below + close / 2 - (plate.y + plate.h / 2) * fit), fit});
}

// ---------- the weapon list, on the same page ----------
std::map<std::string, silhouettes::Shape> g_shapes;
std::map<std::string, Sheet> g_sheets;   // the game's pictures of weapons

// The game's own, in the places where the game puts it.
struct OwnPiece { float x, y, w, h; const Sheet *from; int s, t; float r, g, b, a; };
std::vector<OwnPiece> GameList() {
    std::vector<OwnPiece> out;
    const silhouettes::Loader load = EngineLoader(g_engine);
    const auto picture = [&](const std::string &list, const char *name, float x, float y, float bright) {
        silhouettes::Entry e;
        if (!silhouettes::Find(load, list, name, 640, e)) return std::pair{0.f, 0.f};
        Sheet &sheet = g_sheets[e.sprite];
        if (!sheet.tried) { sheet.tried = true; ReadSprite(("sprites/" + e.sprite + ".spr").c_str(), sheet.width, sheet.height, sheet.rgb); }
        const float w = static_cast<float>(e.w), h = static_cast<float>(e.h);
        if (e.x >= 0 && e.y >= 0 && e.x + e.w <= sheet.width && e.y + e.h <= sheet.height) out.push_back({x, y, w, h, &sheet, e.x, e.y, 255 * bright, 160 * bright, 0, 1});
        return std::pair{w, h};
    };
    float x = 138;
    for (int slot = 0; slot < 5; slot++) {
        const auto [w, h] = picture("sprites/hud.txt", ("bucket" + std::to_string(slot + 1)).c_str(), x, 10, 1);
        if (w <= 0) return {};
        float y = 10 + h + 10;
        if (slot == 0) {
            const float wide = picture("sprites/weapon_m4a1.txt", "weapon_s", x, y, .75f).first;
            picture("sprites/hud.txt", "selection", x, y, .75f);
            out.push_back({x, y + 3, 20, 4, nullptr, 0, 0, 0, 255, 0, 1});
            x += std::max(wide, w) + 5;
            continue;
        }
        for (int i = 0; i < (slot == 3 ? 2 : slot == 4 ? 0 : 1); i++, y += h + 5) out.push_back({x, y, w, h, nullptr, 0, 0, 255, 160, 0, .5f});
        x += w + 5;
    }
    return out;
}
// Top: the list in its place. Below: the weapon you are choosing, at its real size if it fits.
void DrawWeapons(Canvas &to, const Shrunk &screen, float below, float close, float W, float H, const preview::Value &value) {
    if (!g_engine) return;
    const weapon_list::Look look = weapon_list::ReadLook(value);
    if (look.style == weapon_list::kGameStyle) {
        const std::vector<OwnPiece> list = GameList();
        if (list.empty()) return;
        hud::Area box{list[0].x, list[0].y, 0, 170};
        for (const OwnPiece &p : list) box.w = std::max(box.w, p.x + p.w - box.x);
        const auto put = [&](float left, float top, float scale) {
            const Shrunk on{to, left - box.x * scale, top - box.y * scale, scale};
            for (const OwnPiece &p : list) {
                hud::Colour c = weapon_list::GameTint(look, static_cast<int>(p.r), static_cast<int>(p.g), static_cast<int>(p.b));
                c.a = p.a;
                if (!p.from) { on.Blend(p.x, p.y, p.w, p.h, c, [](float, float) { return 1.f; }, true); continue; }
                on.Blend(p.x, p.y, p.w, p.h, c, [&](float u, float v) { return p.from->rgb[(static_cast<size_t>(p.t + static_cast<int>(v)) * p.from->width + p.s + static_cast<int>(u)) * 3] / 255.f; }, true);
            }
        };
        const hud::Move at = weapon_list::MoveGame(look, box, W, H);
        put(screen.x0 + at.x * screen.fit, screen.y0 + at.y * screen.fit, at.scale * screen.fit);
        const float fit = std::min({look.scale, (to.width - 8) / box.w, (close - 8) / 75});   // as tall as one weapon and its number
        put(roundf(to.width / 2.f - box.w / 2 * fit), roundf(below + 4), fit);
        return;
    }
    const std::vector<weapon_list::Item> items{{"m4a1", 0, true}, {"usp", 1}, {"knife", 2}, {"hegrenade", 3}, {"flashbang", 3, false, false, 2}};
    for (const auto &i : items) if (const auto [at, made] = g_shapes.try_emplace(i.weapon); made) at->second = silhouettes::Make(EngineLoader(g_engine), i.weapon);
    const weapon_list::Arranged list = weapon_list::Arrange(look, items, [](const std::string &w) { const auto &s = g_shapes[w]; return std::pair{s.wide, s.tall}; }, W, H);
    const auto put = [&](const Shrunk &on) {
        for (const weapon_list::Piece &p : list.pieces) {
            if (p.what == weapon_list::Piece::kStrip) on.Blend(p.x, p.y, p.w, p.h, p.colour, [&](float u, float) { return p.fromLeft ? 1 - u / p.w : u / p.w; });
            else if (p.what == weapon_list::Piece::kText) on.Text(letters::Write(p.text, p.tall), p.x, p.y, std::max(1.f, roundf(p.tall / 16.f)), p.colour);
            else {
                const silhouettes::Shape &s = g_shapes[p.text];
                on.Blend(p.x, p.y, p.w, p.h, p.colour, [&](float u, float v) { return s.ink[static_cast<size_t>(std::min(static_cast<int>(v / p.h * s.height), s.height - 1)) * s.width + std::min(static_cast<int>(u / p.w * s.width), s.width - 1)] / 255.f; });
            }
        }
    };
    put(screen);
    if (close <= 0) return;
    const weapon_list::Piece &first = list.pieces[0];   // the strip of the chosen one
    const float fit = std::min({1.f, (to.width - 8) / first.w, (close - 8) / first.h});
    const Shrunk up{to, roundf(to.width / 2.f - (first.x + first.w / 2) * fit), roundf(below + close / 2 - (first.y + first.h / 2) * fit), fit};
    // Only what belongs on this part of the example.
    Canvas part{to.pixels + static_cast<size_t>(below) * to.stride * 4, to.width, static_cast<int>(close), to.stride};
    put({part, up.x0, up.y0 - below, fit});
}

// Top: the scoreboard in its place. Below: the start of one team, up close. The game's own is only drawn roughly.
void DrawScoreboard(Canvas &to, const Shrunk &screen, float below, float close, float W, float H, const preview::Value &value) {
    const scoreboard::Look look = scoreboard::ReadLook(value);
    if (look.own) {
        const float u = H / 480, x = W / 2 - 200 * u, y = 48 * u;
        const hud::Colour amber{255, 176, 0, .8f};
        screen.Box(x, y, 400 * u, 260 * u, {0, 0, 0, .6f});
        for (const float top : {30.f, 130.f}) {
            screen.Box(x + 12 * u, y + (top + 12) * u, 376 * u, 3 * u, amber);
            for (int i = 0; i < 5; i++) { screen.Box(x + 12 * u, y + (top + 22 + i * 14) * u, (70 + i * 17 % 40) * u, 6 * u, {amber.r, amber.g, amber.b, .5f}); screen.Box(x + 300 * u, y + (top + 22 + i * 14) * u, 80 * u, 6 * u, {amber.r, amber.g, amber.b, .5f}); }
        }
        const letters::Words words = letters::Write("The game's own", 14);
        const Shrunk plain{to, 0, 0, 1};
        plain.Text(words, roundf((to.width - words.width) / 2.f), roundf(below + (close - words.height) / 2), 1, {255, 255, 255, 1});
        return;
    }
    using P = scoreboard::Player;
    scoreboard::Board board{"Your server", {0, 9, 6}, {
        {"Viktor", 1, false, 14, 8, 41, "41"}, {"Ivan", 1, false, 11, 9, 55, "55", "", "", P::kDead}, {"Marek", 1, false, 7, 10, 38, "38"}, {"Pro100", 1, false, 4, 12, 72, "72"},
        {"You", 2, true, 16, 7, 24, "24"}, {"Leon", 2, false, 12, 9, 33, "33", "", "", P::kKit}, {"Kees", 2, false, 9, 11, 19, "19", "", "", P::kDead}, {"Marta", 2, false, 5, 10, 0, "BOT"}}};
    const std::vector<scoreboard::Piece> pieces = scoreboard::Arrange(look, board, W, H);
    const auto put = [&](const Shrunk &on) {
        for (const scoreboard::Piece &p : pieces) if (p.box) on.Box(p.x, p.y, p.w, p.h, p.colour); else on.Text(letters::Write(p.text, p.tall), p.x, p.y, std::max(1.f, roundf(p.tall / 18.f)), p.colour);
    };
    put(screen);
    // Your own team is the one on the right.
    const auto title = std::find_if(pieces.begin(), pieces.end(), [](const scoreboard::Piece &p) { return p.text == "Counter-Terrorists"; });
    if (title == pieces.end()) return;
    const float fit = std::min(1.f, 648 / H);
    Canvas part{to.pixels + static_cast<size_t>(below) * to.stride * 4, to.width, static_cast<int>(close), to.stride};
    put({part, roundf(8 - title->x * fit), roundf(6 - title->y * fit), fit});
}

// Top: your whole screen with every part in its place. Below: the part you are changing, at its real size if it fits.
// over, here and below: only draw on top of a whole screen that is already there.
void DrawHud(Canvas &to, int screenWidth, int screenHeight, const preview::Value &value, bool over = false) {
    if (!g_numbers.tried) { g_numbers.tried = true; ReadSprite("sprites/640hud7.spr", g_numbers.width, g_numbers.height, g_numbers.rgb); }
    constexpr int kClose = 64, space = 6;
    const float W = static_cast<float>(std::max(screenWidth, 1)), H = static_cast<float>(std::max(screenHeight, 1));
    const float small = over ? to.width / W : std::min(to.width / W, (to.height - kClose - space) / H);
    const int wide = static_cast<int>(W * small), tall = static_cast<int>(H * small), left = over ? 0 : (to.width - wide) / 2, below = tall + space;
    if (!over) for (int y = 0; y < to.height; y++) for (int x = 0; x < to.width; x++) {
        const int sx = x - left;
        if (y < tall && sx >= 0 && sx < wide) {
            const bool edge = sx == 0 || y == 0 || sx == wide - 1 || y == tall - 1;
            to.Put(x, y, edge ? Colour{20, 22, 18} : Scene((sx * 2.f - wide) / wide, (y * 2.f - tall) / wide, 0));
        }
        else if (y >= below && y < below + kClose) to.Put(x, y, Scene((x * 2.f - to.width) / to.width, .35f + (y - below) * .5f / kClose, 0));
        else to.Clear(x, y);
    }
    const int page = static_cast<int>(value("OxetHudPart")), chosen = std::clamp(page - 1, 0, hud::kParts - 1);
    const auto others = [&] {   // the last four in the list are not parts of the HUD itself
        if (page <= hud::kParts) return false;
        const Shrunk screen{to, static_cast<float>(left), 0, small};
        (page == hud::kParts + 1 ? DrawHits : page == hud::kParts + 2 ? DrawMessage : page == hud::kParts + 3 ? DrawWeapons : DrawScoreboard)(to, screen, static_cast<float>(below), kClose, W, H, value);
        return true;
    };
    const hud::Look look = hud::ReadLook(value);
    if (value("hud_style") < .5f) {
        hud::Area box[hud::kParts];
        hud::Move move[hud::kParts];
        hud::GameBoxes(W, H, box);
        hud::MoveGame(look, box, W, H, false, move);
        for (int i = 0; i < hud::kParts; i++) PutGameHud(to, GameHud(i, screenWidth, screenHeight), look, i, left + (move[i].x - box[i].x * move[i].scale) * small, (move[i].y - box[i].y * move[i].scale) * small, move[i].scale * small);
        if (over || others()) return;
        const std::vector<Own> one = GameHud(chosen, screenWidth, screenHeight);
        int x0 = one[0].x, x1 = 0;
        for (const Own &p : one) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x + p.w); }
        const float fit = std::min({move[chosen].scale, (to.width - 8.f) / (x1 - x0), (kClose - 8.f) / box[chosen].h});
        PutGameHud(to, one, look, chosen, roundf(to.width / 2.f - (x0 + x1) / 2.f * fit), roundf(below + kClose / 2.f - (box[chosen].y + box[chosen].h / 2) * fit), fit);
        return;
    }
    hud::State state;
    state.part[hud::kHealth] = {true, 100}; state.part[hud::kArmor] = {true, 100}; state.part[hud::kArmor].icon = 1;
    state.part[hud::kAmmo] = {true, 30, 90}; state.part[hud::kMoney] = {true, 3450}; state.part[hud::kTimer] = {true, 1, 45};
    PutQuads(to, hud::Compose(state, look, W, H), static_cast<float>(left), 0, small);
    if (over || others()) return;
    // Around the middle of a screen of the real size, so everything keeps its real size too.
    const std::vector<hud::Quad> one = hud::Compose(state, look, W, H, chosen);
    float x0 = W, x1 = 0, y0 = H, y1 = 0;
    for (const hud::Quad &q : one) { x0 = std::min(x0, q.x); x1 = std::max(x1, q.x + q.w); y0 = std::min(y0, q.y); y1 = std::max(y1, q.y + q.h); }
    const float fit = std::min({1.f, (to.width - 8) / std::max(x1 - x0, 1.f), (kClose - 8) / std::max(y1 - y0, 1.f)});
    PutQuads(to, one, to.width / 2.f - W / 2 * fit, below + kClose / 2.f - H / 2 * fit, fit);
}

// ---------- killfeed ----------
Sheet g_weapons;   // the game's own little pictures of the weapons

// Top: your whole screen with the killfeed in its place. Below: two of its lines up close.
void DrawKillfeed(Canvas &to, int screenWidth, int screenHeight, const preview::Value &value, bool over = false) {
    if (!g_weapons.tried) { g_weapons.tried = true; ReadSprite("sprites/640hud1.spr", g_weapons.width, g_weapons.height, g_weapons.rgb); }
    constexpr int kClose = 64, space = 6;
    const float W = static_cast<float>(std::max(screenWidth, 1)), H = static_cast<float>(std::max(screenHeight, 1));
    const float small = over ? to.width / W : std::min(to.width / W, (to.height - kClose - space) / H);
    const int wide = static_cast<int>(W * small), tall = static_cast<int>(H * small), left = over ? 0 : (to.width - wide) / 2, below = tall + space;
    if (!over) for (int y = 0; y < to.height; y++) for (int x = 0; x < to.width; x++) {
        const int sx = x - left;
        if (y < tall && sx >= 0 && sx < wide) {
            const bool edge = sx == 0 || y == 0 || sx == wide - 1 || y == tall - 1;
            to.Put(x, y, edge ? Colour{20, 22, 18} : Scene((sx * 2.f - wide) / wide, (y * 2.f - tall) / wide, 0));
        }
        else if (y >= below && y < below + kClose) to.Put(x, y, Scene((x * 2.f - to.width) / to.width, .35f + (y - below) * .5f / kClose, 0));
        else to.Clear(x, y);
    }

    const killfeed::Look look = killfeed::ReadLook(value);
    // The sizes the game uses, in the screen's pixels.
    const float unit = H / 480;
    const int letterTall = H < 600 ? 12 : H < 768 ? 13 : H < 1024 ? 14 : H < 1200 ? 20 : 24;
    const killfeed::Home home{floorf(32 * unit), floorf(12 * unit), floorf(16 * unit)};
    struct Death { const char *killer; bool killerCt; int s, t, w; bool head; const char *victim; bool victimCt, mine; };
    constexpr Death kDeaths[] = {{"Viktor", false, 192, 128, 48, false, "Leon", true, false}, {"You", true, 192, 80, 48, true, "Viktor", false, true}, {"Marek", true, 192, 96, 48, false, "Ivan", false, false}};
    struct Bit { float x; const letters::Words *words; int s, t, w; hud::Colour colour; };   // words, or a picture

    // Draws lines whose places are in the screen's pixels.
    const auto put = [&](const std::vector<killfeed::Line> &lines, const std::vector<std::vector<Bit>> &bits, float x0, float y0, float fit) {
        const auto blend = [&](float x, float y, float w, float h, hud::Colour c, const auto &solid) {   // solid: how much of each pixel, from its place in the box
            const float l = x0 + x * fit, t = y0 + y * fit;
            for (int j = std::max(0, static_cast<int>(floorf(t))); j < std::min(to.height, static_cast<int>(ceilf(t + h * fit))); j++) for (int i = std::max(0, static_cast<int>(floorf(l))); i < std::min(to.width, static_cast<int>(ceilf(l + w * fit))); i++) {
                constexpr int kFine = 4;
                float sum[3]{};
                for (int n = 0; n < kFine * kFine; n++) {
                    const float u = (i + (n % kFine + .5f) / kFine - l) / fit, v = (j + (n / kFine + .5f) / kFine - t) / fit;
                    if (u < 0 || v < 0 || u >= w || v >= h) continue;
                    const Colour s = solid(u, v);
                    sum[0] += s.r; sum[1] += s.g; sum[2] += s.b;
                }
                constexpr float k = 1.f / (kFine * kFine);
                if (!to.Shows(i, j)) continue;
                const Colour under = to.Get(i, j);
                if (c.a > 0) to.Put(i, j, Mix(under, {c.r, c.g, c.b}, sum[0] * k * c.a));
                else to.Put(i, j, {under.r + sum[0] * k * c.r, under.g + sum[1] * k * c.g, under.b + sum[2] * k * c.b});   // the game adds its pictures to what is behind them
            }
        };
        killfeed::Plates(look, home, lines, look.scale, [&](int x, int y, int w, int h, int r, int g, int b, int a) {
            // On the small screen a thin edge would nearly vanish, so there it gets a whole pixel.
            const float least = 1 / fit;
            blend(static_cast<float>(x), static_cast<float>(y), a == 255 ? std::max(static_cast<float>(w), least) : w, a == 255 ? std::max(static_cast<float>(h), least) : h, {float(r), float(g), float(b), a / 255.f}, [](float, float) { return Colour{1, 1, 1}; });
        });
        for (size_t i = 0; i < lines.size(); i++) for (const Bit &b : bits[i]) {
            if (!b.words) {
                if (g_weapons.rgb.empty()) continue;
                blend(lines[i].x + b.x, lines[i].y, b.w * look.scale, 16 * look.scale, {b.colour.r, b.colour.g, b.colour.b, 0}, [&](float u, float v) {
                    const int s = b.s + static_cast<int>(u / look.scale), t = b.t + static_cast<int>(v / look.scale);
                    if (s >= g_weapons.width || t >= g_weapons.height) return Colour{};
                    const uint8_t *p = &g_weapons.rgb[(static_cast<size_t>(t) * g_weapons.width + s) * 3];
                    return Colour{p[0] / 255.f, p[1] / 255.f, p[2] / 255.f};
                });
                continue;
            }
            const auto ink = [&](float u, float v) { const float s = b.words->ink[static_cast<size_t>(v) * b.words->width + static_cast<size_t>(u)] / 255.f; return Colour{s, s, s}; };
            const float w = static_cast<float>(b.words->width), h = static_cast<float>(b.words->height), away = std::max(1.f, roundf(look.scale));
            blend(lines[i].x + b.x + away, lines[i].y + away, w, h, {0, 0, 0, 1}, ink);
            blend(lines[i].x + b.x, lines[i].y, w, h, b.colour, ink);
        }
    };

    std::vector<letters::Words> words;
    words.reserve(std::size(kDeaths) * 2);
    std::vector<killfeed::Line> lines;
    std::vector<std::vector<Bit>> bits;
    const float gap = floorf(5 * unit) * look.scale;
    const int size = static_cast<int>(lroundf(letterTall * look.scale));
    for (const Death &d : kDeaths) {
        std::vector<Bit> line;
        float x = 0;
        const auto name = [&](const char *who, bool ct) { words.push_back(letters::Write(who, size)); line.push_back({x, &words.back(), 0, 0, 0, ct ? look.ct : look.t}); x += words.back().width; };
        const auto picture = [&](int s, int t, int w) { line.push_back({x, nullptr, s, t, w, look.icon}); x += w * look.scale + gap; };
        name(d.killer, d.killerCt); x += gap;
        picture(d.s, d.t, d.w);
        if (d.head) picture(0, 240, 36);
        name(d.victim, d.victimCt);
        lines.push_back({x, std::max(letterTall + 1, 16) * look.scale, d.mine});
        bits.push_back(line);
    }
    killfeed::Place(look, home, W, H, look.scale, lines);
    put(lines, bits, static_cast<float>(left), 0, small);
    if (over) return;

    // Up close: the first two lines, as big as they really are if they fit.
    lines.pop_back(); bits.pop_back();
    const float widest = std::max(lines[0].wide, lines[1].wide), step = home.step * look.scale;
    for (size_t i = 0; i < 2; i++) { lines[i].x = roundf((widest - lines[i].wide) * look.x); lines[i].y = roundf(step * i); }
    const float high = step + lines[0].tall, fit = std::min({1.f, (to.width - 16) / (widest + 12 * look.scale), (kClose - 8) / (high + 8 * look.scale)});
    put(lines, bits, (to.width - widest * fit) / 2, below + (kClose - high * fit) / 2, fit);
}

// ---------- FPS and ping ----------
// Top: your whole screen with the numbers in their place. Below: the same at its real size, if it fits.
void DrawStats(Canvas &to, int screenWidth, int screenHeight, const preview::Value &value, bool over = false) {
    const float W = static_cast<float>(std::max(screenWidth, 1)), H = static_cast<float>(std::max(screenHeight, 1));
    const stats::Look look = stats::ReadLook(value);
    const int close = look.stacked ? 88 : 64;
    const TwoViews views = over ? TwoViews{to.width / W, 0, 0} : DrawTwoViews(to, W, H, close);
    const stats::Layout all = stats::Arrange(look, {{144, 35, 0, 8}}, W, H);   // numbers as they could be
    if (all.bits.empty()) return;
    std::vector<letters::Words> words;
    for (const stats::Bit &b : all.bits) words.push_back(letters::Write(b.text, all.tall));
    const auto put = [&](const Shrunk &on) {
        if (look.background > 0) on.Box(all.x, all.y, all.w, all.h, {12, 14, 18, look.background});
        for (size_t n = 0; n < words.size(); n++) on.Text(words[n], all.bits[n].x, all.bits[n].y, all.shadow, all.bits[n].colour);
    };
    put({to, static_cast<float>(views.left), 0, views.small});
    if (over) return;
    const float fit = std::min({1.f, (to.width - 12) / all.w, (close - 8) / all.h});
    put({to, roundf((to.width - all.w * fit) / 2) - all.x * fit, roundf(views.below + (close - all.h * fit) / 2) - all.y * fit, fit});
}

// ---------- chat ----------
// Top: your whole screen with the chat in its place. Below: two of its messages up close.
void DrawChat(Canvas &to, int screenWidth, int screenHeight, const preview::Value &value, bool over = false) {
    constexpr int kClose = 64;
    const float W = static_cast<float>(std::max(screenWidth, 1)), H = static_cast<float>(std::max(screenHeight, 1));
    const chat::Look look = chat::ReadLook(value);
    const TwoViews views = over ? TwoViews{to.width / W, 0, 0} : DrawTwoViews(to, W, H, kClose);
    const chat::Home home = chat::UsualHome(H);
    const int tall = std::max(6, static_cast<int>(lroundf(home.step * look.scale)));
    const float shadow = std::max(1.f, roundf(look.scale));
    std::vector<chat::Row> rows = {
        {{{L"Ivan", look.t}, {L" :  they are at A", look.text}}}, {{{L"Leon", look.ct}, {L" :  need backup", look.text}}}, {{{L"Marek", look.ct}, {L" :  one mid, low", look.text}}},
        {{{L"You", look.ct}, {L" :  nice shot", look.text}}}, {{{L"Viktor", look.t}, {L" :  rush B", look.text}}},
    };
    const auto put = [&](const std::vector<chat::Row> &all, const Shrunk &on) {
        chat::Plates(look, home, all, look.scale, [&](int x, int y, int w, int h, int r, int g, int b, int a) { on.Box(static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h), {static_cast<float>(r), static_cast<float>(g), static_cast<float>(b), a / 255.f}); });
        for (const chat::Row &row : all) for (const chat::Bit &b : row.bits) on.Text(letters::Write(chat::Utf8(b.text), tall), row.x + b.x, row.y, shadow, b.colour);
    };
    rows = chat::Wrap(rows, chat::Room(home, W), [&](const std::wstring &t) { return static_cast<float>(letters::Width(chat::Utf8(t), tall)); });
    const float top = chat::Place(look, home, W, look.scale, rows);
    const Shrunk screen{to, static_cast<float>(views.left), 0, views.small};
    put(rows, screen);
    if (over) return;
    if (look.typing) {
        const chat::Spot spot = chat::Typing(look, home, W, top);
        screen.Text(letters::Write("say :  hello_", static_cast<int>(home.step)), spot.x, spot.y, 1, look.text.r == 255 && look.text.g == 180 ? look.text : hud::Colour{255, 180, 30, 1});   // the engine draws it, so it keeps the console's colour
    }
    std::vector<chat::Row> last(rows.end() - 2, rows.end());
    const float widest = std::max(last[0].wide, last[1].wide), step = home.step * look.scale;
    for (size_t i = 0; i < 2; i++) { last[i].x = roundf((widest - last[i].wide) * (look.x > .5f ? look.x * 2 - 1 : 0)); last[i].y = roundf(step * i); }
    const float fit = std::min({1.f, (to.width - 8) / (widest + 10 * look.scale), (kClose - 8) / (step * 2)});
    put(last, {to, roundf((to.width - widest * fit) / 2), roundf(views.below + (kClose - step * 2 * fit) / 2), fit});
}

// ---------- buy menu ----------
std::map<const buymenu::Item *, buymenu::Picture> g_shop;

// Your whole screen with the menu open, a few thousand dollars, and the pointer over the M4A1.
void DrawBuyMenu(Canvas &to, int screenWidth, int screenHeight, const preview::Value &value) {
    const float W = static_cast<float>(std::max(screenWidth, 1)), H = static_cast<float>(std::max(screenHeight, 1)), fit = std::min(to.width / W, to.height / H);
    for (int y = 0; y < to.height; y++) for (int x = 0; x < to.width; x++) to.Put(x, y, Scene((x * 2.f - to.width) / to.width, (y * 2.f - to.height) / to.width, 0));
    const buymenu::Look look = buymenu::ReadLook(value);
    buymenu::State state;
    state.ct = true; state.money = 3300; state.group = 3;
    for (const buymenu::Spot &s : buymenu::Arrange(look, state, W, H).spots) {
        if (look.style < buymenu::kWheel || s.does != buymenu::Spot::kBuy || strcmp(buymenu::Items()[s.which].command, "m4a1")) continue;
        const float middle = (s.from + s.to) / 2, away = (s.w + s.h) / 2;
        state.x = s.ring ? s.x + sinf(middle) * away : s.x + s.w / 2; state.y = s.ring ? s.y - cosf(middle) * away : s.y + s.h / 2;
        break;
    }
    const Shrunk on{to, roundf((to.width - W * fit) / 2), roundf((to.height - H * fit) / 2), fit};
    using Piece = buymenu::Piece;
    for (const Piece &p : buymenu::Arrange(look, state, W, H).pieces) {
        const float x0 = on.x0 + p.x * fit, y0 = on.y0 + p.y * fit;
        const auto each = [&](float left, float top, float right, float bottom, const auto &draw) {
            for (int j = std::max(0, static_cast<int>(floorf(top))); j < std::min(to.height, static_cast<int>(ceilf(bottom))); j++) for (int i = std::max(0, static_cast<int>(floorf(left))); i < std::min(to.width, static_cast<int>(ceilf(right))); i++) draw(i, j);
        };
        switch (p.what) {
        case Piece::kBox: on.Box(p.x, p.y, p.w, p.h, p.colour); break;
        case Piece::kText: on.Text(letters::Write(p.text, p.tall), p.x, p.y, p.shadow, p.colour); break;
        case Piece::kRing: {
            const float inner = p.w * fit, outer = p.h * fit;
            each(x0 - outer - 1, y0 - outer - 1, x0 + outer + 1, y0 + outer + 1, [&](int i, int j) {
                const float dx = i + .5f - x0, dy = j + .5f - y0, away = sqrtf(dx * dx + dy * dy);
                float solid = std::clamp(outer - away + .5f, 0.f, 1.f) * (inner > 0 ? std::clamp(away - inner + .5f, 0.f, 1.f) : 1.f);
                if (solid <= 0) return;
                if (p.to - p.from < 2 * kPi - .001f) {
                    float off = atan2f(dx, -dy) - (p.from + p.to) / 2;   // how far from the middle of its part
                    off -= 2 * kPi * roundf(off / (2 * kPi));
                    solid *= std::clamp(((p.to - p.from) / 2 - fabsf(off)) * away + .5f, 0.f, 1.f);
                }
                to.Put(i, j, Mix(to.Get(i, j), {p.colour.r, p.colour.g, p.colour.b}, solid * p.colour.a));
            });
            break;
        }
        case Piece::kPicture: {
            const auto [at, made] = g_shop.try_emplace(p.item);
            if (made && g_engine) buymenu::ReadPicture(EngineLoader(g_engine), *p.item, at->second);
            const buymenu::Picture &picture = at->second;
            if (picture.pixels.empty()) break;
            const hud::Area place = buymenu::Fit(picture, p);
            const float left = on.x0 + place.x * fit, top = on.y0 + place.y * fit, w = place.w * fit, h = place.h * fit;
            each(left, top, left + w, top + h, [&](int i, int j) {
                constexpr int kFine = 5;
                float sum[4]{};
                for (int n = 0; n < kFine * kFine; n++) {
                    const float u = (i + (n % kFine + .5f) / kFine - left) / w, v = (j + (n / kFine + .5f) / kFine - top) / h;
                    if (u < 0 || v < 0 || u >= 1 || v >= 1) continue;
                    const int s = std::min(picture.width - 1, static_cast<int>((picture.left + (picture.right - picture.left) * u) * picture.width)), t = std::min(picture.height - 1, static_cast<int>((picture.top + (picture.bottom - picture.top) * v) * picture.height));
                    for (int c = 0; c < 4; c++) sum[c] += picture.pixels[(static_cast<size_t>(t) * picture.width + s) * 4 + c];
                }
                const float k = p.colour.a / (kFine * kFine), rest = 1 - sum[3] * k / 255;
                const Colour under = to.Get(i, j);
                to.Put(i, j, {under.r * rest + sum[0] * k, under.g * rest + sum[1] * k, under.b * rest + sum[2] * k});
            });
            break;
        }
        }
    }
}

// ---------- smoke and flash ----------
struct Puff { bool tried = false; int width = 0, height = 0; std::vector<uint8_t> rgb; } g_puff;

// Top: a smoke grenade that has gone off. Below: the same place while a flashbang fades away.
void DrawEffects(Canvas &to, const preview::Value &value) {
    if (!g_puff.tried) { g_puff.tried = true; ReadSprite("sprites/gas_puff_01.spr", g_puff.width, g_puff.height, g_puff.rgb); }
    constexpr int space = 6;
    const int tall = (to.height - space) / 2, below = tall + space;
    for (int y = 0; y < to.height; y++) for (int x = 0; x < to.width; x++) {
        const int down = y < tall ? y : y - below;
        if (down < 0) to.Clear(x, y);
        else to.Put(x, y, Scene((x * 2.f - to.width) / to.width, (down * 2.f - tall) / to.width, 0));
    }
    const Colour smoke{value("smoke_red"), value("smoke_green"), value("smoke_blue")}, flash{value("flash_red"), value("flash_green"), value("flash_blue")};
    // The game's own puffs: big, turned a little, over each other. Each has its own shade, like in the game.
    if (!g_puff.rgb.empty()) for (int n = 0; n < 9; n++) {
        const float around = n * 2.4f, away = n ? 14.f + n * 2.5f : 0.f, size = 78, turn = n * 1.7f, shade = 1 + (n * 5 % 9 - 4) * .015f;
        const float cx = to.width * .5f + cosf(around) * away * 1.5f, cy = tall * .55f + sinf(around) * away * .6f, c = cosf(turn), s = sinf(turn);
        for (int y = std::max(0, static_cast<int>(cy - size)); y < std::min(tall, static_cast<int>(cy + size)); y++) for (int x = std::max(0, static_cast<int>(cx - size)); x < std::min(to.width, static_cast<int>(cx + size)); x++) {
            const float dx = (x - cx) / size, dy = (y - cy) / size, u = (dx * c + dy * s + .5f) * g_puff.width - .5f, v = (dy * c - dx * s + .5f) * g_puff.height - .5f;
            if (u < 0 || v < 0 || u >= g_puff.width - 1 || v >= g_puff.height - 1) continue;
            const int i = static_cast<int>(u), j = static_cast<int>(v);
            const float a = u - i, b = v - j;
            const auto thick = [&](int p, int q) { return static_cast<float>(g_puff.rgb[(static_cast<size_t>(q) * g_puff.width + p) * 3]); };
            const float solid = (thick(i, j) * (1 - a) + thick(i + 1, j) * a) * (1 - b) + (thick(i, j + 1) * (1 - a) + thick(i + 1, j + 1) * a) * b;
            to.Put(x, y, Mix(to.Get(x, y), {std::min(smoke.r * shade, 255.f), std::min(smoke.g * shade, 255.f), std::min(smoke.b * shade, 255.f)}, solid / 255));
        }
    }
    for (int y = below; y < below + tall; y++) for (int x = 0; x < to.width; x++) to.Put(x, y, Mix(to.Get(x, y), flash, .75f));
}

// ---------- everything at once ----------
// Your screen while you play. The weapon list is only there if it is Oxet's, because the game's own hides between switches.
void DrawScreen(Canvas &all, int screenWidth, int screenHeight, const preview::Value &value) {
    const float W = static_cast<float>(std::max(screenWidth, 1)), H = static_cast<float>(std::max(screenHeight, 1)), small = std::min(all.width / W, all.height / H);
    const int wide = std::max(1, static_cast<int>(W * small)), tall = std::max(1, static_cast<int>(H * small)), left = (all.width - wide) / 2;
    for (int y = 0; y < all.height; y++) for (int x = 0; x < all.width; x++) all.Clear(x, y);
    Canvas to{all.pixels + static_cast<size_t>(left) * 4, wide, tall, all.stride};
    DrawViewmodel(to, value, g_moveUntil + 10);   // standing still
    const float fit = wide / W;
    if (!g_radar.tried) ReadRadar();
    if (value("radar_style") < .5f) DrawGameRadar(to, 0, 0, g_radar.spriteWidth * fit);
    else { const RadarSpot spot = SpotOf(W, H, value); DrawOxetRadar(to, {spot.middle.x * fit, spot.middle.y * fit}, spot.radius * fit, std::max(spot.dot * fit, .8f), value, 90); }
    DrawHud(to, screenWidth, screenHeight, value, true);
    DrawKillfeed(to, screenWidth, screenHeight, value, true);
    DrawChat(to, screenWidth, screenHeight, value, true);
    if (value("weapons_style") >= .5f) DrawWeapons(to, {to, 0, 0, fit}, 0, 0, W, H, value);
    DrawStats(to, screenWidth, screenHeight, value, true);
    // As small as the rest it would be a speck, so the crosshair keeps its real size.
    const Shrunk middle{to, floorf(wide / 2.f), floorf(tall / 2.f), 1};
    crosshair::Paint(CrosshairLook(value), 0, 0, 5, [&](int x, int y, int w, int h, int r, int g, int b, int a) { middle.Box(static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h), {static_cast<float>(r), static_cast<float>(g), static_cast<float>(b), a / 255.f}); });
}

const std::vector<const char *> &SettingsOf(preview::Kind kind) {
    static const std::vector<const char *> all[] = {
        [] { std::vector<const char *> n = {"crosshair_style", "crosshair_size", "crosshair_gap", "crosshair_thickness", "crosshair_outline", "crosshair_dot", "crosshair_t", "crosshair_red", "crosshair_green", "crosshair_blue", "crosshair_alpha", "OxetCrosshairPart"}; n.insert(n.end(), scope::SettingNames().begin(), scope::SettingNames().end()); return n; }(),
        {"viewmodel_offset_x", "viewmodel_offset_y", "viewmodel_offset_z", "viewmodel_fov", "viewmodel_bob", "viewmodel_sway"},
        {"radar_style", "radar_scale", "radar_range", "radar_alpha", "radar_x", "radar_y", "radar_rotate", "radar_round"},
        [] { std::vector<const char *> n = hud::SettingNames(); for (const auto *more : {&damage::SettingNames(), &messages::SettingNames(), &weapon_list::SettingNames(), &scoreboard::SettingNames()}) n.insert(n.end(), more->begin(), more->end()); n.insert(n.end(), {"OxetHudPart", "radar_style", "radar_scale", "radar_x", "radar_y"}); return n; }(),
        {"smoke_red", "smoke_green", "smoke_blue", "flash_red", "flash_green", "flash_blue"},
        killfeed::SettingNames(),
        stats::SettingNames(),
        chat::SettingNames(),
        buymenu::SettingNames(),
    };
    static const std::vector<const char *> screen = [] {
        std::vector<const char *> n;
        for (const preview::Kind k : {preview::Kind::Crosshair, preview::Kind::Viewmodel, preview::Kind::Radar, preview::Kind::Hud, preview::Kind::Killfeed, preview::Kind::Stats, preview::Kind::Chat}) n.insert(n.end(), all[static_cast<int>(k)].begin(), all[static_cast<int>(k)].end());
        return n;
    }();
    if (kind == preview::Kind::Screen) return screen;
    return all[static_cast<int>(kind)];
}
std::vector<float> g_drawn;
int g_drawnKind = -1;
double g_drawnAt;
}

void preview::SetEngine(const cl_enginefunc_t *engine) { g_engine = engine; }

void preview::Draw(Kind kind, int width, int height, int screenWidth, int screenHeight, const Value &value, double seconds, Picture &out) {
    const int k = static_cast<int>(kind);
    std::vector<float> now;
    for (const char *name : SettingsOf(kind)) now.push_back(value(name));
    if (kind == Kind::Viewmodel) {
        if (g_lastMoves[0] >= 0 && (now[4] != g_lastMoves[0] || now[5] != g_lastMoves[1])) g_moveUntil = seconds + 4;
        g_lastMoves[0] = now[4]; g_lastMoves[1] = now[5];
    }
    const bool moves = kind == Kind::Crosshair ? now[0] >= 1.5f : kind == Kind::Radar ? now[0] >= .5f : kind == Kind::Viewmodel && g_drawnAt < g_moveUntil;
    int wide = 512, tall = 256;   // sizes every graphics card can take
    while (wide < width && wide < 2048) wide *= 2;
    while (tall < height && tall < 2048) tall *= 2;
    const bool same = g_drawnKind == k && out.wide == wide && out.tall == tall && !out.pixels.empty() && now == g_drawn;
    if (same && (!moves || (seconds - g_drawnAt < .033 && seconds >= g_drawnAt))) return;
    out.wide = wide; out.tall = tall;
    out.pixels.resize(static_cast<size_t>(wide) * tall * 4);
    Canvas to{out.pixels.data(), std::min(width, wide), std::min(height, tall), wide};
    switch (kind) {
    case Kind::Crosshair: DrawCrosshair(to, screenHeight, value, seconds); break;
    case Kind::Viewmodel: DrawViewmodel(to, value, seconds); break;
    case Kind::Radar: DrawRadar(to, screenWidth, screenHeight, value, seconds); break;
    case Kind::Hud: DrawHud(to, screenWidth, screenHeight, value); break;
    case Kind::Effects: DrawEffects(to, value); break;
    case Kind::Killfeed: DrawKillfeed(to, screenWidth, screenHeight, value); break;
    case Kind::Stats: DrawStats(to, screenWidth, screenHeight, value); break;
    case Kind::Chat: DrawChat(to, screenWidth, screenHeight, value); break;
    case Kind::BuyMenu: DrawBuyMenu(to, screenWidth, screenHeight, value); break;
    case Kind::Screen: DrawScreen(to, screenWidth, screenHeight, value); break;
    }
    g_drawn = std::move(now); g_drawnKind = k; g_drawnAt = seconds;
}

void preview::Forget() {
    g_weapon = {}; g_radar = {}; g_numbers = {}; g_weapons = {}; g_puff = {}; g_marks = {};
    g_shapes.clear(); g_sheets.clear();
    g_shop.clear();
    g_drawnKind = -1; g_lastMoves[0] = g_lastMoves[1] = -1; g_moveUntil = 0;
}
