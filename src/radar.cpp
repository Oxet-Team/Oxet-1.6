#include "radar.h"
#include "engine_files.h"
#include "radar_map.h"
#include "setting.h"

#include <GL/gl.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
const cl_enginefunc_t *g_engine;

constexpr float kReach = 2048;   // how far the game's own radar shows. Never further, so nobody learns more than before

Setting style{"radar_style", "0", 0, 1, "0 is the game's own, 1 shows the map"};
Setting scale{"radar_scale", "1", .5f, 3, "size, 1 is a fifth of the screen's height"};
Setting left{"radar_x", "0", 0, 100, "place: 0 is left, 100 is right"};
Setting down{"radar_y", "0", 0, 100, "place: 0 is top, 100 is bottom"};
Setting range{"radar_range", "1400", 400, kReach, "how far it shows, in game units"};
Setting turn{"radar_rotate", "1", 0, 1, "1 turns with you, 0 keeps the map still"};
Setting round_{"radar_round", "1", 0, 1, "1 is round, 0 is square"};
Setting alpha{"radar_alpha", "230", 0, 255, "0 leaves only the dots, 255 is solid"};
Setting *const kAll[] = {&style, &scale, &left, &down, &range, &turn, &round_, &alpha};

// ---------- what the server tells the game's own radar ----------
struct Blink {
    float start = 0, every = .15f;
    int times = 0;
    bool Running(float now) const { return now >= start && now < start + every * times; }
    bool Lit(float now) const { return Running(now) && !(static_cast<int>((now - start) / every) & 1); }
};
enum Team { kNone, kTerrorist, kCounter };
struct Player { Team team = kNone; bool dead = false, special = false, known = false, drawn = false; float at[3]{}, shown[3]{}; Blink radio; };
struct Hostage { bool known = false, dead = false; float at[3]{}; Blink blink; };
Player g_players[33];
Hostage g_hostages[25];
struct { bool there = false, planted = false; float at[3]{}, since = 0; } g_bomb;

float g_eye[3], g_yaw, g_time;

struct Reader {
    const uint8_t *data; int size, at = 0; bool bad = false;
    int Byte() { if (at + 1 > size) { bad = true; return 0; } return data[at++]; }
    float Coord() { if (at + 2 > size) { bad = true; return 0; } const auto v = static_cast<int16_t>(data[at] | data[at + 1] << 8); at += 2; return v / 8.f; }
    std::string Text() { std::string s; while (at < size && data[at]) s += static_cast<char>(data[at++]); at++; return s; }
};

void Listen(const char *name, int size, const void *buffer) {
    Reader r{static_cast<const uint8_t *>(buffer), size};
    const auto is = [&](const char *n) { return !strcmp(name, n); };
    const float now = g_engine->GetClientTime();
    float p[3];
    const auto place = [&] { for (float &v : p) v = r.Coord(); };
    if (is("InitHUD")) { g_bomb = {}; for (Hostage &h : g_hostages) h = {}; for (Player &q : g_players) q.known = q.drawn = false; }
    else if (is("BombPickup")) g_bomb = {};
    else if (is("BombDrop")) { place(); const bool planted = r.Byte() == 1; if (!r.bad) { g_bomb = {true, planted, {p[0], p[1], p[2]}, now}; } }
    else if (is("HostagePos")) {
        const bool first = r.Byte() == 1; const int i = r.Byte(); place();
        if (r.bad || i > 24) return;
        Hostage &h = g_hostages[i];
        h.known = true; h.dead = false; memcpy(h.at, p, sizeof p);
        if (first) h.blink = {};
    }
    else if (is("HostageK")) { const int i = r.Byte(); if (!r.bad && i <= 24) { g_hostages[i].dead = true; g_hostages[i].blink = {now, .15f, 15}; } }
    else {
        const int i = r.Byte();
        if (r.bad || i < 1 || i > 32) return;
        Player &q = g_players[i];
        if (is("Radar")) { place(); if (!r.bad) { q.known = true; memcpy(q.at, p, sizeof p); } }
        else if (is("ScoreAttrib")) { const int flags = r.Byte(); if (!r.bad) { q.dead = flags & 1; q.special = flags & 6; } }   // 2 has the bomb, 4 is the VIP
        else if (is("TeamInfo")) {
            const std::string t = r.Text();
            const Team team = t == "TERRORIST" ? kTerrorist : t == "CT" ? kCounter : kNone;
            if (team != q.team) q = {};
            q.team = team;
        }
        else if (is("SendAudio")) q.radio = {now, .15f, 22};
    }
}

constexpr const char *kMessages[] = {"InitHUD", "BombDrop", "BombPickup", "HostagePos", "HostageK", "Radar", "ScoreAttrib", "TeamInfo", "SendAudio"};
pfnUserMsgHook g_originals[std::size(kMessages)];

int OnMessage(const char *name, int size, void *buffer) {
    for (size_t i = 0; i < std::size(kMessages); i++) if (!strcmp(name, kMessages[i])) {
        if (buffer && size > 0 || i == 0 || i == 2) Listen(kMessages[i], buffer ? size : 0, buffer);
        return g_originals[i] ? g_originals[i](name, size, buffer) : 1;
    }
    return 1;
}

int HookUserMsg(char *name, pfnUserMsgHook hook) {
    for (size_t i = 0; i < std::size(kMessages); i++) if (!strcmp(name, kMessages[i]) && (!g_originals[i] || g_originals[i] == hook)) {
        g_originals[i] = hook;
        return g_engine->pfnHookUserMsg(name, OnMessage);
    }
    return g_engine->pfnHookUserMsg(name, hook);
}

// ---------- drawing ----------
// Called through pointers, so Oxet still loads when the game runs without OpenGL.
#define OLD_FUNCTIONS(X) X(glGetError) X(glGetIntegerv) X(glGetFloatv) X(glGenTextures) X(glDeleteTextures) X(glBindTexture) X(glTexParameteri) X(glTexImage2D) \
    X(glPushAttrib) X(glPopAttrib) X(glPushClientAttrib) X(glPopClientAttrib) X(glPixelStorei) X(glDisable) X(glEnable) X(glBlendFunc) X(glTexEnvi) X(glColorMask) \
    X(glPolygonMode) X(glShadeModel) X(glMatrixMode) X(glLoadIdentity) X(glLoadMatrixf) X(glOrtho) X(glBegin) X(glEnd) X(glVertex2f) X(glTexCoord2f) X(glColor4f)
struct {
#define X(name) decltype(&::name) name;
    OLD_FUNCTIONS(X)
#undef X
} gl;
void(APIENTRY *g_unit)(GLenum);
void(APIENTRY *g_program)(GLuint);

HGLRC g_context;
GLuint g_texture;
std::string g_level;
radar::Picture g_picture;   // without its pixels once the graphics card has them

bool HaveGl() {
    HMODULE dll = GetModuleHandleW(L"opengl32.dll");
    if (!dll) return false;
    static const auto current = reinterpret_cast<HGLRC(WINAPI *)()>(GetProcAddress(dll, "wglGetCurrentContext"));
    static const auto ask = reinterpret_cast<PROC(WINAPI *)(LPCSTR)>(GetProcAddress(dll, "wglGetProcAddress"));
    const HGLRC context = current && ask ? current() : nullptr;
    if (!context) return false;
    if (context == g_context) return true;
    bool ok = true;
#define X(name) ok = (gl.name = reinterpret_cast<decltype(&::name)>(GetProcAddress(dll, #name))) != nullptr && ok;
    OLD_FUNCTIONS(X)
#undef X
    if (!ok) return false;
    g_unit = reinterpret_cast<decltype(g_unit)>(ask("glActiveTexture"));
    g_program = reinterpret_cast<decltype(g_program)>(ask("glUseProgram"));
    g_context = context;   // a new one has none of our pictures in it
    g_texture = 0;
    g_level.clear();
    return true;
}

void LoadPicture(const std::string &level) {
    g_level = level;
    if (g_texture) { gl.glDeleteTextures(1, &g_texture); g_texture = 0; }
    g_picture = {};
    const rt::Loader load = EngineLoader(g_engine);
    if (!radar::FromOverview(level, load, g_picture)) {
        g_picture = {};
        if (!radar::FromMap(level, load, g_picture)) { g_engine->pfnConsolePrint("The radar could not make a picture of this map, so it shows only the dots.\n"); return; }
    }
    GLint most = 0;   // only very old cards stop below 4096
    gl.glGetIntegerv(GL_MAX_TEXTURE_SIZE, &most);
    if (g_picture.width > most || g_picture.height > most) { g_picture.pixels = {}; return; }
    gl.glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    for (GLenum what : {GL_UNPACK_ROW_LENGTH, GL_UNPACK_SKIP_ROWS, GL_UNPACK_SKIP_PIXELS}) gl.glPixelStorei(what, 0);
    gl.glGenTextures(1, &g_texture);
    gl.glBindTexture(GL_TEXTURE_2D, g_texture);
    constexpr GLenum kMakeSmaller = 0x8191, kClampEdge = 0x812F;
    gl.glTexParameteri(GL_TEXTURE_2D, kMakeSmaller, GL_TRUE);   // the card makes the smaller copies itself
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, kClampEdge);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, kClampEdge);
    // An empty edge, so nothing smears outside the picture.
    const int w = g_picture.width, h = g_picture.height;
    for (int x = 0; x < w; x++) for (int y : {0, h - 1}) memset(&g_picture.pixels[(static_cast<size_t>(y) * w + x) * 4], 0, 4);
    for (int y = 0; y < h; y++) for (int x : {0, w - 1}) memset(&g_picture.pixels[(static_cast<size_t>(y) * w + x) * 4], 0, 4);
    gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, g_picture.pixels.data());
    g_picture.pixels = {};
}

struct Point { float x, y; };
struct Colour { float r, g, b, a; };
void Use(Colour c, float solid = 1) { const float a = c.a * solid; gl.glColor4f(c.r / 255 * a, c.g / 255 * a, c.b / 255 * a, a); }

// Fills a shape around a middle, with a soft edge one pixel wide so it never looks jagged.
template <class Before> void Shape(Point middle, const std::vector<Point> &edge, Colour c, Before before) {
    const auto put = [&](Point p) { before(p); gl.glVertex2f(p.x, p.y); };
    gl.glBegin(GL_TRIANGLE_FAN);
    Use(c); put(middle);
    for (size_t i = 0; i <= edge.size(); i++) put(edge[i % edge.size()]);
    gl.glEnd();
    gl.glBegin(GL_TRIANGLE_STRIP);
    for (size_t i = 0; i <= edge.size(); i++) {
        const Point p = edge[i % edge.size()];
        const float dx = p.x - middle.x, dy = p.y - middle.y, far_ = std::max(.01f, sqrtf(dx * dx + dy * dy));
        Use(c); put(p);
        Use(c, 0); put({p.x + dx / far_, p.y + dy / far_});
    }
    gl.glEnd();
}
void Shape(Point middle, const std::vector<Point> &edge, Colour c) { Shape(middle, edge, c, [](Point) {}); }

// Points around a middle, given as corners of a unit shape that gets turned and sized.
std::vector<Point> Around(Point m, std::initializer_list<Point> corners, float size, float angle = 0) {
    std::vector<Point> out;
    const float c = cosf(angle), s = sinf(angle);
    for (Point p : corners) out.push_back({m.x + (p.x * c - p.y * s) * size, m.y + (p.x * s + p.y * c) * size});
    return out;
}
std::vector<Point> Circle(Point m, float r, int parts) {
    std::vector<Point> out;
    for (int i = 0; i < parts; i++) { const float a = i * 6.2831853f / parts; out.push_back({m.x + cosf(a) * r, m.y + sinf(a) * r}); }
    return out;
}

enum class Mark { Dot, Square, Diamond, Arrow };
// The same mark twice: a dark one underneath, so it stands out on any map. Points up or down when it is well above or below you.
void Draw(Mark mark, Point m, float size, Colour c, float height = 0, float angle = 0) {
    const auto shape = [&](float s) {
        if (mark == Mark::Arrow) return Around(m, {{0, -1.5f}, {1.05f, 1.1f}, {0, .55f}, {-1.05f, 1.1f}}, s, angle);
        if (height > 128) return Around(m, {{0, -1.35f}, {1.25f, .9f}, {-1.25f, .9f}}, s);
        if (height < -128) return Around(m, {{0, 1.35f}, {-1.25f, -.9f}, {1.25f, -.9f}}, s);
        if (mark == Mark::Square) return Around(m, {{-.9f, -.9f}, {.9f, -.9f}, {.9f, .9f}, {-.9f, .9f}}, s);
        if (mark == Mark::Diamond) return Around(m, {{0, -1.35f}, {1.35f, 0}, {0, 1.35f}, {-1.35f, 0}}, s);
        return Circle(m, s, 20);
    };
    Shape(m, shape(size * 1.4f), {0, 0, 0, .75f * c.a});
    Shape(m, shape(size), c);
}

void DrawEverything(const SCREENINFO &screen) {
    const float now = g_engine->GetClientTime(), passed = std::min(std::max(now - g_time, 0.f), .5f);
    g_time = now;

    const float tall = static_cast<float>(screen.iHeight), wide = static_cast<float>(screen.iWidth), space = floorf(tall / 90);
    const float radius = std::min(floorf(tall * scale.Get() / 10), std::min(wide, tall) / 2 - space);
    const Point middle{space + radius + (wide - 2 * (space + radius)) * left.Get() / 100, space + radius + (tall - 2 * (space + radius)) * down.Get() / 100};
    const float dot = std::max(3.f, tall / 270 * sqrtf(scale.Get())), pixel = range.Get() / radius;   // one pixel in game units

    // Which way in the world is up on the screen?
    const float up = (turn.Get() >= .5f ? g_yaw : g_picture.up) * 3.14159265f / 180, ux = cosf(up), uy = sinf(up);
    const auto world = [&](Point p) { const float r = (p.x - middle.x) * pixel, f = (middle.y - p.y) * pixel; return Point{g_eye[0] + ux * f + uy * r, g_eye[1] + uy * f - ux * r}; };
    const bool circle = round_.Get() >= .5f;
    const auto on = [&](const float *at) {   // things further away stay on the edge, like in the game
        const float dx = at[0] - g_eye[0], dy = at[1] - g_eye[1];
        Point p{(dx * uy - dy * ux) / pixel, -(dx * ux + dy * uy) / pixel};
        const float room = radius - dot * 1.4f, far_ = circle ? sqrtf(p.x * p.x + p.y * p.y) : std::max(fabsf(p.x), fabsf(p.y));
        if (far_ > room) { p.x *= room / far_; p.y *= room / far_; }
        return Point{middle.x + p.x, middle.y + p.y};
    };

    // The map, on a dark plate with a thin edge.
    const auto frame = [&](float r) { return circle ? Circle(middle, r, 96) : Around(middle, {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}}, r); };
    const float solid = alpha.Get() / 255;
    if (solid > 0) {
        gl.glDisable(GL_TEXTURE_2D);
        Shape(middle, frame(radius), {150, 155, 165, .55f * solid});
        Shape(middle, frame(radius - 1.5f), {14, 16, 20, .8f * solid});
        if (g_texture) {
            gl.glEnable(GL_TEXTURE_2D);
            gl.glBindTexture(GL_TEXTURE_2D, g_texture);
            Shape(middle, frame(radius - 1.5f), {255, 255, 255, solid}, [&](Point p) {
                const Point w = world(p);
                gl.glTexCoord2f(w.x * g_picture.u[0] + w.y * g_picture.u[1] + g_picture.u[2], w.x * g_picture.v[0] + w.y * g_picture.v[1] + g_picture.v[2]);
            });
        }
    }
    gl.glDisable(GL_TEXTURE_2D);

    // Only what the game's own radar shows: living teammates, hostages for the CTs, the bomb for the Ts.
    const cl_entity_t *me = g_engine->GetLocalPlayer();
    const int mine = me && me->index >= 1 && me->index <= 32 ? me->index : 0;
    const Team team = mine ? g_players[mine].team : kNone;
    constexpr Colour kBlue{95, 170, 255, 1}, kGold{255, 190, 70, 1}, kRed{255, 60, 45, 1}, kWhite{255, 255, 255, 1}, kHostage{120, 235, 235, 1};

    if (team == kCounter) for (const Hostage &h : g_hostages) {
        if (!h.known || (h.dead && !h.blink.Lit(now))) continue;
        Draw(Mark::Square, on(h.at), dot * .9f, h.dead ? kRed : kHostage, h.at[2] - g_eye[2]);
    }
    if (team != kNone) for (int i = 1; i <= 32; i++) {
        Player &p = g_players[i];
        if (i == mine || p.team != team || p.dead) { p.drawn = false; continue; }
        hud_player_info_t info{};
        g_engine->pfnGetPlayerInfo(i, &info);
        if (!info.name) { p.drawn = false; continue; }
        // The server sends places only once in a while. Glide between them, and use the real place when the teammate is near enough to be drawn.
        const cl_entity_t *body = g_engine->GetEntityByIndex(i);
        const bool live = body && body->player && body->curstate.messagenum == me->curstate.messagenum;
        if (live) { p.known = true; memcpy(p.at, body->origin, sizeof p.at); }
        if (!p.known) continue;
        const float jump = fabsf(p.at[0] - p.shown[0]) + fabsf(p.at[1] - p.shown[1]);
        const float step = live || !p.drawn || jump > 1000 ? 1 : 1 - expf(-passed * 5);
        for (int a = 0; a < 3; a++) p.shown[a] += (p.at[a] - p.shown[a]) * step;
        p.drawn = true;
        Draw(Mark::Dot, on(p.shown), dot, p.radio.Lit(now) ? kWhite : p.special ? kRed : team == kCounter ? kBlue : kGold, p.shown[2] - g_eye[2]);
    }
    if (team == kTerrorist && g_bomb.there) {
        const Blink blink{g_bomb.since, g_bomb.planted ? .15f : .35f, 1 << 30};
        if (blink.Lit(now)) Draw(g_bomb.planted ? Mark::Diamond : Mark::Square, on(g_bomb.at), dot * 1.1f, kRed, g_bomb.planted ? 0 : g_bomb.at[2] - g_eye[2]);
    }
    Draw(Mark::Arrow, middle, dot * 1.05f, kWhite, 0, turn.Get() >= .5f ? 0 : g_picture.up * 3.14159265f / 180 - g_yaw * 3.14159265f / 180);
}

bool DrawRadar() {
    SCREENINFO screen{};
    screen.iSize = sizeof screen;
    const char *level = g_engine->pfnGetLevelName();
    if (!level || !*level || !g_engine->pfnGetScreenInfo(&screen) || screen.iHeight < 100 || !HaveGl()) return false;

    // Remember everything we touch, so the game never notices.
    GLint mode, program = 0;
    float projection[16], view[16];
    gl.glGetIntegerv(GL_MATRIX_MODE, &mode);
    gl.glGetFloatv(GL_PROJECTION_MATRIX, projection);
    gl.glGetFloatv(GL_MODELVIEW_MATRIX, view);
    gl.glPushAttrib(GL_ALL_ATTRIB_BITS);
    gl.glPushClientAttrib(GL_CLIENT_ALL_ATTRIB_BITS);
    if (g_program) { gl.glGetIntegerv(0x8B8D, &program); if (program) g_program(0); }
    if (g_unit) { g_unit(0x84C1); gl.glDisable(GL_TEXTURE_2D); g_unit(0x84C0); }
    for (GLenum what : {GLenum(GL_DEPTH_TEST), GLenum(GL_CULL_FACE), GLenum(GL_ALPHA_TEST), GLenum(GL_STENCIL_TEST), GLenum(GL_SCISSOR_TEST), GLenum(GL_FOG), GLenum(GL_LIGHTING), GLenum(GL_TEXTURE_1D)}) gl.glDisable(what);
    gl.glEnable(GL_BLEND);
    gl.glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    gl.glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    gl.glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    gl.glShadeModel(GL_SMOOTH);
    gl.glMatrixMode(GL_PROJECTION); gl.glLoadIdentity(); gl.glOrtho(0, screen.iWidth, screen.iHeight, 0, -1, 1);
    gl.glMatrixMode(GL_MODELVIEW); gl.glLoadIdentity();

    if (g_level != level) LoadPicture(level);
    DrawEverything(screen);

    gl.glMatrixMode(GL_PROJECTION); gl.glLoadMatrixf(projection);
    gl.glMatrixMode(GL_MODELVIEW); gl.glLoadMatrixf(view);
    gl.glMatrixMode(mode);
    if (program) g_program(program);
    gl.glPopClientAttrib();
    gl.glPopAttrib();
    for (int i = 0; i < 20 && gl.glGetError() != GL_NO_ERROR; i++) {}
    return true;
}

// ---------- spotting the game's radar ----------
// It draws one of its radar pictures in the corner, then a few small boxes for the dots, which always have one of two strengths.
cl_enginefunc_t g_next;   // what was in the list before us
std::vector<HSPRITE> g_radarSprites;
struct { HSPRITE sprite; int r, g, b; } g_held;
bool g_isRadar, g_hiding;

HSPRITE LoadSprite(const char *name) {
    const HSPRITE sprite = g_next.pfnSPR_Load(name);
    std::erase(g_radarSprites, sprite);
    if (sprite && name && !strncmp(name, "sprites/radar", 13)) g_radarSprites.push_back(sprite);
    return sprite;
}

void SetSprite(HSPRITE sprite, int r, int g, int b) {
    g_hiding = false;
    g_isRadar = style.Get() >= .5f && std::find(g_radarSprites.begin(), g_radarSprites.end(), sprite) != g_radarSprites.end();
    g_held = {sprite, r, g, b};
    if (!g_isRadar) g_next.pfnSPR_Set(sprite, r, g, b);
}

using DrawFn = decltype(cl_enginefunc_t::pfnSPR_Draw);
void DrawSprite(DrawFn draw, int frame, int x, int y, const rect_s *part) {
    if (g_isRadar) {
        g_isRadar = false;
        if (DrawRadar()) { g_hiding = true; return; }
        g_next.pfnSPR_Set(g_held.sprite, g_held.r, g_held.g, g_held.b);
    }
    else g_hiding = false;
    draw(frame, x, y, part);
}
void DrawPlain(int f, int x, int y, const rect_s *p) { DrawSprite(g_next.pfnSPR_Draw, f, x, y, p); }
void DrawHoles(int f, int x, int y, const rect_s *p) { DrawSprite(g_next.pfnSPR_DrawHoles, f, x, y, p); }
void DrawAdditive(int f, int x, int y, const rect_s *p) { DrawSprite(g_next.pfnSPR_DrawAdditive, f, x, y, p); }

void FillRGBA(int x, int y, int w, int h, int r, int g, int b, int a) {
    if (g_hiding && (a == 0xEB || a == 0xF5) && x >= -8 && y >= -40 && x + w <= 168 && y + h <= 168) return;
    g_hiding = false;
    g_next.pfnFillRGBA(x, y, w, h, r, g, b, a);
}

// ---------- console ----------
void ShowSettings() {
    g_engine->pfnConsolePrint("\nMap radar. Type radar_style 1 to switch it on.\n\n");
    for (const Setting *s : kAll) s->Print(g_engine);
    g_engine->pfnConsolePrint("\n  radar_reset          puts everything back to normal\n\n");
}

void ResetSettings() {
    for (const Setting *s : kAll) s->Reset(g_engine);
    g_engine->pfnConsolePrint("Radar back to the game's own.\n");
}
}

void radar::SetEngine(const cl_enginefunc_t *engine) { g_engine = engine; }

void radar::Register() {
    for (Setting *s : kAll) s->Register(g_engine);
    g_engine->pfnAddCommand(const_cast<char *>("radar_help"), ShowSettings);
    g_engine->pfnAddCommand(const_cast<char *>("radar_reset"), ResetSettings);
}

void radar::WrapEngine(cl_enginefunc_t *list) {
    g_next = *list;
    if (!list->pfnSPR_Load || !list->pfnSPR_Set || !list->pfnSPR_Draw || !list->pfnSPR_DrawHoles || !list->pfnSPR_DrawAdditive || !list->pfnFillRGBA || !list->pfnHookUserMsg) return;
    list->pfnSPR_Load = LoadSprite;
    list->pfnSPR_Set = SetSprite;
    list->pfnSPR_Draw = DrawPlain;
    list->pfnSPR_DrawHoles = DrawHoles;
    list->pfnSPR_DrawAdditive = DrawAdditive;
    list->pfnFillRGBA = FillRGBA;
    list->pfnHookUserMsg = HookUserMsg;
}

void radar::CalcRefdef(const ref_params_t *p) {
    memcpy(g_eye, p->simorg, sizeof g_eye);
    g_yaw = p->cl_viewangles[1];
}
