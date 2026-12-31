#include "damage.h"
#include "engine_files.h"
#include "gl_2d.h"
#include "hud.h"
#include "setting.h"

#include <algorithm>
#include <cmath>
#undef clamp   // the SDK has a macro with this name

using gl2d::gl;

namespace {
using namespace damage;
const cl_enginefunc_t *g_engine;

Setting style{"damage_style", "0", 0, 1, "0 is the game's own marks, 1 is arcs around the crosshair"};
Setting size{"damage_scale", "1", .5f, 3, "size"};
Setting distance{"damage_distance", "1", .3f, 3, "how far from the middle, 1 is where the game has them"};
Setting alpha{"damage_alpha", "255", 0, 255, "0 is invisible, 255 is solid"};
Setting red{"damage_red", "255", 0, 255, "colour"};
Setting green{"damage_green", "0", 0, 255, "colour"};
Setting blue{"damage_blue", "0", 0, 255, "colour"};

template <class F> void Each(F f) { for (Setting *s : {&style, &size, &distance, &alpha, &red, &green, &blue}) f(*s); }
float Now(const char *name) { const Setting *s = Setting::Find(name); return s ? s->Get() : 0; }

cl_enginefunc_t g_next;    // what was in the list before us
bool g_on;
Look g_look;
struct { HSPRITE sprite; int r, g, b; } g_set;
struct { std::string file; Shapes shapes; HGLRC context = nullptr; GLuint texture = 0; } g_own;   // for marks in a colour of your own
struct Hit { HSPRITE sprite; int side, r, g, b; };
std::vector<Hit> g_hits;

void SetSprite(HSPRITE sprite, int r, int g, int b) { g_set = {sprite, r, g, b}; g_next.pfnSPR_Set(sprite, r, g, b); }
void DrawAdditive(int frame, int x, int y, const rect_s *part) {
    if (g_on && !part && frame >= 0 && frame < kSides) {
        const std::string &file = hud::FileOf(g_set.sprite);
        if (file.size() >= 9 && !file.compare(file.size() - 9, 9, "_pain.spr")) { g_hits.push_back({g_set.sprite, frame, g_set.r, g_set.g, g_set.b}); return; }
    }
    g_next.pfnSPR_DrawAdditive(frame, x, y, part);
}

void DrawArcs(float width, float height) {
    const gl2d::Screen drawing(static_cast<int>(width), static_cast<int>(height));
    gl.glDisable(GL_TEXTURE_2D);
    const Ring arc = RingOf(g_look, height);
    constexpr int kSteps = 40;
    // From the inside to the outside, with a pixel at each edge where it fades.
    const auto band = [&](int side, float from, float to, Colour c) {
        const float across[] = {from - .5f, from + .5f, to - .5f, to + .5f};
        gl.glBegin(GL_QUADS);
        for (int i = 0; i < kSteps; i++) for (int k = 0; k < 3; k++) for (const auto &corner : {std::pair{i, k}, std::pair{i + 1, k}, std::pair{i + 1, k + 1}, std::pair{i, k + 1}}) {
            const float share = corner.first * 2.f / kSteps - 1, angle = side * 1.5707963f + share * arc.half, r = across[corner.second];
            const float a = corner.second == 1 || corner.second == 2 ? c.a * Along(fabsf(share)) : 0;
            gl.glColor4f(c.r / 255 * a, c.g / 255 * a, c.b / 255 * a, a);
            gl.glVertex2f(width / 2 + sinf(angle) * r, height / 2 - cosf(angle) * r);
        }
        gl.glEnd();
    };
    for (const Hit &h : g_hits) {
        const Colour c = Tint(g_look, h.r, h.g, h.b);
        band(h.side, arc.radius - arc.thick / 2 - 1.5f, arc.radius + arc.thick / 2 + 1.5f, {0, 0, 0, c.a * .4f});
        band(h.side, arc.radius - arc.thick / 2, arc.radius + arc.thick / 2, c);
    }
}

// In a colour of your own, added to what is behind it like the game does.
bool DrawTinted(float width, float height) {
    const std::string &file = hud::FileOf(g_hits[0].sprite);
    if (g_own.file != file) { g_own.file = file; g_own.shapes = ReadShapes(EngineLoader(g_engine), file); g_own.context = nullptr; }
    const Shapes &all = g_own.shapes;
    if (!all.side) return false;
    const HGLRC context = gl2d::Context();
    const gl2d::Screen drawing(static_cast<int>(width), static_cast<int>(height));
    gl.glEnable(GL_TEXTURE_2D);
    if (g_own.context != context) {   // a new one has none of our pictures in it
        g_own.context = context;
        gl.glGenTextures(1, &g_own.texture);
        gl2d::SmoothTexture(g_own.texture);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_INTENSITY8, all.side, all.side, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, all.pixels.data());
    }
    gl.glBindTexture(GL_TEXTURE_2D, g_own.texture);
    gl.glBlendFunc(GL_ONE, GL_ONE);
    gl.glBegin(GL_QUADS);
    for (const Hit &h : g_hits) {
        const float w = static_cast<float>(all.size[h.side].w), t = static_cast<float>(all.size[h.side].h), side = static_cast<float>(all.side);
        const hud::Area at = Mark(g_look, h.side, w, t, width, height);
        const Colour c = Tint(g_look, h.r, h.g, h.b);
        const float u = h.side & 1 ? .5f : 0, v = h.side & 2 ? .5f : 0;
        gl.glColor4f(c.r / 255 * c.a, c.g / 255 * c.a, c.b / 255 * c.a, 1);
        gl.glTexCoord2f(u, v); gl.glVertex2f(at.x, at.y);
        gl.glTexCoord2f(u + w / side, v); gl.glVertex2f(at.x + at.w, at.y);
        gl.glTexCoord2f(u + w / side, v + t / side); gl.glVertex2f(at.x + at.w, at.y + at.h);
        gl.glTexCoord2f(u, v + t / side); gl.glVertex2f(at.x, at.y + at.h);
    }
    gl.glEnd();
    return true;
}

void DrawMarks(float width, float height) {
    if (g_look.ownColour && DrawTinted(width, height)) return;
    gl2d::Resized drawing(g_engine);
    for (const Hit &h : g_hits) {
        const int w = g_engine->pfnSPR_Width(h.sprite, h.side), t = g_engine->pfnSPR_Height(h.sprite, h.side);
        if (w < 1 || t < 1) continue;
        const hud::Area at = Mark(g_look, h.side, static_cast<float>(w), static_cast<float>(t), width, height);
        const Colour c = Tint(g_look, h.r, h.g, h.b);
        drawing.At(at.x, at.y, g_look.scale);
        drawing.Picture(h.sprite, h.side, {0, w, 0, t}, lroundf(c.r * c.a), lroundf(c.g * c.a), lroundf(c.b * c.a));   // it is added to what is behind it, so darker is more see-through
    }
}

// ---------- console ----------
void ShowSettings() {
    g_engine->pfnConsolePrint("\nThe marks that show where you were hit from. At normal values they are exactly the game's own.\n\n");
    Each([](const Setting &s) { s.Print(g_engine); });
    g_engine->pfnConsolePrint("\n  damage_color         the colour, for example: damage_color 255 60 60\n  damage_reset         puts everything back to normal\n\n");
}
void ResetSettings() {
    Each([](const Setting &s) { s.Reset(g_engine); });
    g_engine->pfnConsolePrint("Hit marks back to the game's own.\n");
}
void ColourAll() { SetColour(g_engine, "damage_color", red, green, blue); }
}

hud::Area damage::Mark(const Look &look, int side, float w, float h, float width, float height) {
    // The game puts the middle of every picture two and a half times its short side away from the middle of the screen.
    const float away = std::min(w, h) * 2.5f * look.distance;
    const float x = width / 2 + (side == kRight ? away : side == kLeft ? -away : 0), y = height / 2 + (side == kBack ? away : side == kFront ? -away : 0);
    return {roundf(x - w * look.scale / 2), roundf(y - h * look.scale / 2), w * look.scale, h * look.scale};
}

Ring damage::RingOf(const Look &look, float height) {
    const float u = std::max(height / 1080, .6f);
    return {120 * u * look.distance, 9 * u * look.scale, std::min(.46f * look.scale, .74f)};
}

float damage::Along(float share) {
    const float v = std::clamp((1 - share) / .55f, 0.f, 1.f);
    return v * v * (3 - 2 * v);
}

Colour damage::Tint(const Look &look, int r, int g, int b) {
    // The game counts down from 255 to about half, and then stops.
    const float bright = std::max({r, g, b, 1}) / 255.f;
    // It asks for orange, but its picture has only red in it, so red is what you always see. The arcs are red too then.
    const Colour theirs{r / bright, g / bright, b / bright, 1}, c = look.ownColour || look.arcs ? look.colour : theirs;
    return {c.r, c.g, c.b, look.solid * (look.arcs ? std::clamp((bright - .35f) / .65f, 0.f, 1.f) : bright)};
}

Shapes damage::ReadShapes(const Loader &load, const std::string &file) {
    std::vector<uint8_t> f;
    Shapes out;
    if (!load(file, f) || f.size() < 42 || memcmp(f.data(), "IDSP", 4)) return out;
    const size_t colours = f[40] | f[41] << 8;
    size_t at = 42 + colours * 3, from[kSides];
    int most = 0;
    for (int s = 0; s < kSides; s++) {
        int w = 0, h = 0, group = 1;
        if (at + 20 > f.size()) return out;
        memcpy(&group, &f[at], 4); memcpy(&w, &f[at + 12], 4); memcpy(&h, &f[at + 16], 4);
        from[s] = at += 20;
        if (group || w < 1 || h < 1 || w > 510 || h > 510 || at + static_cast<size_t>(w) * h > f.size()) return out;
        at += static_cast<size_t>(w) * h;
        out.size[s] = {w, h}; most = std::max({most, w, h});
    }
    int half = 32;
    while (half < most + 2) half *= 2;   // with some room, so none gets into the next one
    out.pixels.assign(static_cast<size_t>(half) * half * 4, 0);
    for (int s = 0; s < kSides; s++) for (int y = 0; y < out.size[s].h; y++) for (int x = 0; x < out.size[s].w; x++) {
        const size_t c = std::min<size_t>(f[from[s] + static_cast<size_t>(y) * out.size[s].w + x], std::max<size_t>(colours, 1) - 1) * 3 + 42;
        out.pixels[static_cast<size_t>(y + (s & 2 ? half : 0)) * half * 2 + x + (s & 1 ? half : 0)] = std::max({f[c], f[c + 1], f[c + 2]});
    }
    out.side = half * 2;
    return out;
}

Look damage::ReadLook(const Value &value) {
    Look look{value(style.name) >= .5f, value(size.name), value(distance.name), value(alpha.name) / 255, {value(red.name), value(green.name), value(blue.name), 1}, false, true};
    look.ownColour = look.colour.r != red.Normal() || look.colour.g != green.Normal() || look.colour.b != blue.Normal();
    Each([&](const Setting &s) { if (value(s.name) != s.Normal()) look.plain = false; });
    return look;
}

const std::vector<const char *> &damage::SettingNames() {
    static const std::vector<const char *> names = [] { std::vector<const char *> n; Each([&](const Setting &s) { n.push_back(s.name); }); return n; }();
    return names;
}

void damage::SetEngine(const cl_enginefunc_t *engine) { g_engine = engine; }

void damage::Register() {
    Each([](Setting &s) { s.Register(g_engine); });
    const std::pair<const char *, void (*)()> commands[] = {{"damage_help", ShowSettings}, {"damage_reset", ResetSettings}, {"damage_color", ColourAll}};
    for (const auto &c : commands) g_engine->pfnAddCommand(const_cast<char *>(c.first), c.second);
}

void damage::WrapEngine(cl_enginefunc_t *list) {
    g_next = *list;
    if (!list->pfnSPR_Set || !list->pfnSPR_DrawAdditive || !list->pfnSPR_Width || !list->pfnSPR_Height) return;
    list->pfnSPR_Set = SetSprite;
    list->pfnSPR_DrawAdditive = DrawAdditive;
}

void damage::BeforeRedraw() {
    g_look = ReadLook(Now);
    g_hits.clear();
    g_on = !g_look.plain && gl2d::Context();
}

void damage::AfterRedraw() {
    const bool on = g_on;
    g_on = false;
    SCREENINFO screen{};
    screen.iSize = sizeof screen;
    if (!on || g_hits.empty() || g_look.solid <= 0 || !g_engine->pfnGetScreenInfo(&screen)) return;
    if (g_look.arcs) DrawArcs(static_cast<float>(screen.iWidth), static_cast<float>(screen.iHeight));
    else DrawMarks(static_cast<float>(screen.iWidth), static_cast<float>(screen.iHeight));
    if (g_set.sprite) g_engine->pfnSPR_Set(g_set.sprite, g_set.r, g_set.g, g_set.b);
}
