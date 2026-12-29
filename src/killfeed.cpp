#include "killfeed.h"
#include "gl_2d.h"
#include "hud.h"
#include "setting.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <utility>
#undef clamp   // the SDK has a macro with this name

using gl2d::gl;

namespace {
using namespace killfeed;
const cl_enginefunc_t *g_engine;

Setting placeX{"killfeed_x", "100", 0, 100, "place: 0 is left, 100 is right"};
Setting placeY{"killfeed_y", "0", 0, 100, "place: 0 is top, 100 is bottom"};
Setting size{"killfeed_scale", "1", .5f, 3, "size"};
Setting seconds{"killfeed_time", "6", 1, 20, "seconds each line stays"};
Setting background{"killfeed_background", "0", 0, 255, "dark plate behind each line, 0 is none"};
Setting mine{"killfeed_me", "0", 0, 1, "1 puts a box around your own kills"};
#define COLOUR(name, r, g, b) {{"killfeed_" name "_red", r, 0, 255, "colour"}, {"killfeed_" name "_green", g, 0, 255, "colour"}, {"killfeed_" name "_blue", b, 0, 255, "colour"}}
Setting colours[4][3] = {COLOUR("ct", "153", "204", "255"), COLOUR("t", "255", "64", "64"), COLOUR("icon", "255", "80", "0"), COLOUR("me", "255", "40", "40")};
#undef COLOUR
enum { kCt, kT, kIcon, kMe };

template <class F> void Each(F f) {
    for (Setting *s : {&placeX, &placeY, &size, &seconds, &background, &mine}) f(*s);
    for (auto &c : colours) for (Setting &s : c) f(s);
}
float Now(const char *name) { const Setting *s = Setting::Find(name); return s ? s->Get() : 0; }

// ---------- reading what the game draws ----------
// A line is the killer's name, a picture of the weapon, sometimes the headshot picture, and the victim's name.
// The pictures are the ones whose names start with "d_" in the game's own list, so a killfeed is easy to tell from other text.
struct Icon { std::string file; rect_s at; };
struct Piece {
    std::string text;   // empty for a picture
    int x, y, w, h, r, g, b;
    HSPRITE sprite = 0;
    int frame = 0;
    rect_s from{};
};
std::vector<Icon> g_icons;
std::vector<bool> g_kills;                // for the last few deaths the server told us about: was it your kill?
pfnUserMsgHook g_onDeath;

cl_enginefunc_t g_next;                   // what was in the list before us
bool g_on, g_open;                        // open: the line at the end still waits for its victim
Look g_look;
std::vector<std::vector<Piece>> g_lines;
std::optional<Piece> g_name;              // text that is a killer's name if a weapon comes next
struct { float r = 1, g = 1, b = 1; bool waiting = false; } g_ink;
struct { HSPRITE sprite; int r, g, b; } g_picture;
float g_step;                             // from one line to the next, once two have been seen

// The engine forgets a text colour after using it once. So it only gets one when it really draws.
void GiveInk() { if (g_ink.waiting) { g_next.pfnDrawSetTextColor(g_ink.r, g_ink.g, g_ink.b); g_ink.waiting = false; } }
void LetGo() {   // that text was something else
    if (!g_name) return;
    const Piece p = *std::exchange(g_name, std::nullopt);
    const auto later = g_ink;
    g_next.pfnDrawSetTextColor(p.r / 255.f, p.g / 255.f, p.b / 255.f);
    g_next.pfnDrawConsoleString(p.x, p.y, const_cast<char *>(p.text.c_str()));
    g_ink = later;
}

void SetTextColour(float r, float g, float b) {
    if (!g_on) { g_next.pfnDrawSetTextColor(r, g, b); return; }
    g_ink = {r, g, b, true};
}
int DrawText(int x, int y, char *text) {
    if (!g_on || !text || !*text || !g_ink.waiting) {   // names always have a colour
        LetGo(); g_open = false; GiveInk();
        return g_next.pfnDrawConsoleString(x, y, text);
    }
    int w = 0, h = 0;
    g_next.pfnDrawConsoleStringLen(text, &w, &h);
    Piece p{text, x, y, w, h, static_cast<int>(lroundf(g_ink.r * 255)), static_cast<int>(lroundf(g_ink.g * 255)), static_cast<int>(lroundf(g_ink.b * 255))};
    g_ink.waiting = false;
    LetGo();
    if (g_open && g_lines.back().back().y == y) g_lines.back().push_back(std::move(p)); else g_name = std::move(p);
    g_open = false;
    return x + w;
}
void SetSprite(HSPRITE sprite, int r, int g, int b) { g_picture = {sprite, r, g, b}; g_next.pfnSPR_Set(sprite, r, g, b); }
void DrawPicture(int frame, int x, int y, const rect_s *r) {
    const auto known = [&] {
        const std::string &file = hud::FileOf(g_picture.sprite);
        return std::any_of(g_icons.begin(), g_icons.end(), [&](const Icon &i) { return i.at.left == r->left && i.at.right == r->right && i.at.top == r->top && i.at.bottom == r->bottom && i.file == file; });
    };
    if (!g_on || !r || !known()) { LetGo(); g_open = false; g_next.pfnSPR_DrawAdditive(frame, x, y, r); return; }
    if (!g_open || g_lines.back().back().y != y) {
        if (g_name && g_name->y != y) LetGo();
        g_lines.emplace_back();
        if (g_name) g_lines.back().push_back(*std::exchange(g_name, std::nullopt));
    }
    g_lines.back().push_back({"", x, y, r->right - r->left, r->bottom - r->top, g_picture.r, g_picture.g, g_picture.b, g_picture.sprite, frame, *r});
    g_open = true;
}

client_sprite_t *GetList(char *path, int *count) {
    client_sprite_t *list = g_next.pfnSPR_GetList(path, count);
    if (!list || !count || !path || strcmp(path, "sprites/hud.txt")) return list;
    g_icons.clear();
    for (int i = 0; i < *count; i++) if (!strncmp(list[i].szName, "d_", 2)) g_icons.push_back({std::string("sprites/") + list[i].szSprite + ".spr", {list[i].rc.left, list[i].rc.right, list[i].rc.top, list[i].rc.bottom}});
    return list;
}
// The game asks how long a line stays each time someone dies.
float GetNumber(char *name) {
    if (name && seconds.Get() != seconds.Normal() && !strcmp(name, "hud_deathnotice_time")) return seconds.Get();
    return g_next.pfnGetCvarFloat(name);
}
int OnDeath(const char *name, int bytes, void *data) {
    if (bytes >= 2) {
        const auto *b = static_cast<const uint8_t *>(data);   // killer, victim, headshot, weapon
        const cl_entity_t *me = g_engine->GetLocalPlayer();
        if (g_kills.size() == kLines) g_kills.erase(g_kills.begin());
        g_kills.push_back(me && b[0] == me->index && b[0] != b[1]);
    }
    return g_onDeath(name, bytes, data);
}
int HookMessage(char *name, pfnUserMsgHook hook) {
    if (!name || !hook || strcmp(name, "DeathMsg")) return g_next.pfnHookUserMsg(name, hook);
    g_onDeath = hook;
    return g_next.pfnHookUserMsg(name, OnDeath);
}

// ---------- drawing ----------
struct Written { GLuint texture; int width, height; };
std::map<std::pair<std::string, int>, Written> g_written;   // names that are ready to draw, by their size
HGLRC g_context;
SCREENINFO g_screen;

const Written &Ready(const std::string &text, int tall) {
    const auto [at, made] = g_written.try_emplace({text, tall});
    Written &w = at->second;
    if (!made) return w;
    const Words words = Write(text, tall);
    w.width = words.width; w.height = words.height;
    gl.glGenTextures(1, &w.texture);
    gl2d::SmoothTexture(w.texture);
    gl.glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_INTENSITY8, w.width, w.height, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, words.ink.data());
    return w;
}

Colour Tint(const Piece &p) {
    const auto was = [&](int which) { return p.r == static_cast<int>(colours[which][0].Normal()) && p.g == static_cast<int>(colours[which][1].Normal()) && p.b == static_cast<int>(colours[which][2].Normal()); };
    if (p.text.empty()) return was(kIcon) ? g_look.icon : Colour{static_cast<float>(p.r), static_cast<float>(p.g), static_cast<float>(p.b), 1};   // killing a teammate stays green
    return was(kCt) ? g_look.ct : was(kT) ? g_look.t : Colour{static_cast<float>(p.r), static_cast<float>(p.g), static_cast<float>(p.b), 1};
}

void Draw(float width, float height) {
    const HGLRC context = gl2d::Context();
    const float scale = context ? g_look.scale : 1;   // moving and colouring also work without OpenGL
    const bool resized = scale != 1;
    const auto tall = [&](const Piece &p) { return static_cast<int>(lroundf((p.h - 1) * scale)); };   // without its shadow
    const auto drawn = [](const Piece &p) { return !p.text.empty(); };
    if (resized) {   // making a picture of a name must not disturb the game's drawing
        const gl2d::Screen quiet(g_screen.iWidth, g_screen.iHeight);
        if (context != g_context) { g_context = context; g_written.clear(); }   // a new one has none of our names in it
        if (g_written.size() > 64) { for (const auto &w : g_written) gl.glDeleteTextures(1, &w.second.texture); g_written.clear(); }
        for (const auto &line : g_lines) for (const Piece &p : line) if (drawn(p)) Ready(p.text, tall(p));
    }

    if (g_lines.size() > 1) g_step = static_cast<float>(g_lines[1][0].y - g_lines[0][0].y);
    Home home{static_cast<float>(g_lines[0][0].y), width, g_step};
    std::vector<Line> lines;
    for (size_t i = 0; i < g_lines.size(); i++) {
        Line to{0, 0, false};
        int end = g_lines[i][0].x;
        const int top = g_lines[i][0].y;
        for (Piece &p : g_lines[i]) {   // from here on a piece's place is counted from the start of its line
            const int gap = p.x - end;
            end = p.x + p.w;
            p.x = static_cast<int>(lroundf(to.wide + gap * scale));
            p.y = static_cast<int>(lroundf((p.y - top) * scale));
            to.wide = p.x + (resized && drawn(p) ? Ready(p.text, tall(p)).width : p.w * scale);
            to.tall = std::max(to.tall, p.y + p.h * scale);
        }
        home.side = std::min(home.side, std::max(0.f, width - end));
        const size_t fromLast = g_lines.size() - i;   // the game's last line is always the last death
        to.mine = fromLast <= g_kills.size() && g_kills[g_kills.size() - fromLast];
        lines.push_back(to);
    }
    if (home.step <= 0) home.step = floorf(height / 30);   // what the game uses
    Place(g_look, home, width, height, scale, lines);
    Plates(g_look, home, lines, scale, [](int x, int y, int w, int h, int r, int g, int b, int a) { g_engine->pfnFillRGBABlend(x, y, w, h, r, g, b, a); });

    const auto each = [&](bool names, const auto &draw) {
        for (size_t i = 0; i < g_lines.size(); i++) for (const Piece &p : g_lines[i]) if (drawn(p) == names) draw(p, static_cast<int>(lines[i].x) + p.x, static_cast<int>(lines[i].y) + p.y, Tint(p));
    };
    const auto whole = [](float v) { return static_cast<int>(lroundf(v)); };
    if (!resized) {
        each(false, [&](const Piece &p, int x, int y, Colour c) { g_engine->pfnSPR_Set(p.sprite, whole(c.r), whole(c.g), whole(c.b)); g_engine->pfnSPR_DrawAdditive(p.frame, x, y, &p.from); });
        each(true, [&](const Piece &p, int x, int y, Colour c) { g_engine->pfnDrawSetTextColor(c.r / 255, c.g / 255, c.b / 255); g_engine->pfnDrawConsoleString(x, y, const_cast<char *>(p.text.c_str())); });
    } else {
        {
            gl2d::Resized drawing(g_engine);
            each(false, [&](const Piece &p, int x, int y, Colour c) { drawing.At(static_cast<float>(x), static_cast<float>(y), scale); drawing.Picture(p.sprite, p.frame, p.from, whole(c.r), whole(c.g), whole(c.b)); });
        }
        const gl2d::Screen drawing(g_screen.iWidth, g_screen.iHeight);
        gl.glEnable(GL_TEXTURE_2D);
        each(true, [&](const Piece &p, int x, int y, Colour c) {
            const Written &w = Ready(p.text, tall(p));
            gl.glBindTexture(GL_TEXTURE_2D, w.texture);
            gl.glBegin(GL_QUADS);
            for (const float away : {std::max(1.f, roundf(scale)), 0.f}) {   // the shadow first
                const float x0 = x + away, y0 = y + away, x1 = x0 + w.width, y1 = y0 + w.height;
                if (away > 0) gl.glColor4f(0, 0, 0, 1); else gl.glColor4f(c.r / 255, c.g / 255, c.b / 255, 1);
                gl.glTexCoord2f(0, 0); gl.glVertex2f(x0, y0); gl.glTexCoord2f(1, 0); gl.glVertex2f(x1, y0);
                gl.glTexCoord2f(1, 1); gl.glVertex2f(x1, y1); gl.glTexCoord2f(0, 1); gl.glVertex2f(x0, y1);
            }
            gl.glEnd();
        });
    }
    if (g_picture.sprite) g_engine->pfnSPR_Set(g_picture.sprite, g_picture.r, g_picture.g, g_picture.b);
}

// ---------- console ----------
void ShowSettings() {
    g_engine->pfnConsolePrint("\nThe killfeed: who killed whom. Type killfeed_me 1 for a box around your own kills.\n\n");
    Each([](const Setting &s) { s.Print(g_engine); });
    g_engine->pfnConsolePrint("\n  killfeed_ct_color    names of CTs, for example: killfeed_ct_color 0 255 255\n  killfeed_t_color     names of Ts\n  killfeed_icon_color  the weapons\n  killfeed_me_color    the box around your own kills\n  killfeed_reset       puts everything back to normal\n\n");
}
void ResetSettings() {
    Each([](const Setting &s) { s.Reset(g_engine); });
    g_engine->pfnConsolePrint("Killfeed back to the game's own.\n");
}
template <int C> void ColourOne() { SetColour(g_engine, g_engine->Cmd_Argv(0), colours[C][0], colours[C][1], colours[C][2]); }
}

Words killfeed::Write(const std::string &text, int tall) {
    Words out;
    std::wstring wide(text.size() + 1, L'\0');
    wide.resize(MultiByteToWideChar(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), wide.data(), static_cast<int>(wide.size())));
    const HDC dc = CreateCompatibleDC(nullptr);
    const HFONT font = CreateFontW(tall, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, VARIABLE_PITCH | FF_SWISS, L"Verdana");
    const HGDIOBJ oldFont = SelectObject(dc, font);
    SIZE is{};
    GetTextExtentPoint32W(dc, wide.c_str(), static_cast<int>(wide.size()), &is);
    out.width = std::clamp<int>(is.cx + 2, 1, 2048); out.height = std::clamp<int>(is.cy, 1, 256);
    out.ink.assign(static_cast<size_t>(out.width) * out.height, 0);
    BITMAPINFO info{{sizeof(BITMAPINFOHEADER), out.width, -out.height, 1, 32}};
    DWORD *ink = nullptr;
    const HBITMAP picture = CreateDIBSection(dc, &info, DIB_RGB_COLORS, reinterpret_cast<void **>(&ink), nullptr, 0);
    if (picture && ink) {
        const HGDIOBJ oldPicture = SelectObject(dc, picture);
        SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(255, 255, 255));
        TextOutW(dc, 0, 0, wide.c_str(), static_cast<int>(wide.size()));
        GdiFlush();
        for (size_t i = 0; i < out.ink.size(); i++) out.ink[i] = static_cast<uint8_t>(ink[i] >> 8);
        SelectObject(dc, oldPicture);
    }
    if (picture) DeleteObject(picture);
    SelectObject(dc, oldFont);
    DeleteObject(font); DeleteDC(dc);
    return out;
}

void killfeed::Place(const Look &look, const Home &home, float width, float height, float scale, std::vector<Line> &lines) {
    float tall = 0;
    for (const Line &l : lines) tall = std::max(tall, l.tall);
    // There is always room for as many lines as there can be, so nothing jumps when someone dies.
    const float step = home.step * scale, lowest = height - 16 - tall - step * (kLines - 1);
    const float top = home.top + std::max(0.f, lowest - home.top) * look.y;
    for (size_t i = 0; i < lines.size(); i++) {
        lines[i].x = roundf(home.side + (width - 2 * home.side - lines[i].wide) * look.x);
        lines[i].y = roundf(top + step * i);
    }
}

void killfeed::Plates(const Look &look, const Home &home, const std::vector<Line> &lines, float scale, const Fill &fill) {
    const int side = static_cast<int>(lroundf(std::min(6.f, home.side) * scale)), edge = std::max(1, static_cast<int>(lroundf(1.5f * scale)));
    for (const Line &l : lines) {
        const bool box = look.mine && l.mine;
        const float solid = box ? std::max(look.background, .55f) : look.background;   // so the box is easy to see everywhere
        const int over = static_cast<int>(std::clamp((home.step * scale - l.tall) / 2 - 1, 0.f, 4 * scale));   // never onto the next line
        const int x = static_cast<int>(l.x) - side, y = static_cast<int>(l.y) - over, w = static_cast<int>(ceilf(l.wide)) + 2 * side, h = static_cast<int>(ceilf(l.tall)) + 2 * over;
        if (solid > 0) fill(x, y, w, h, 12, 14, 18, static_cast<int>(lroundf(solid * 255)));
        if (!box) continue;
        const int r = static_cast<int>(look.me.r), g = static_cast<int>(look.me.g), b = static_cast<int>(look.me.b);
        fill(x, y, w, edge, r, g, b, 255); fill(x, y + h - edge, w, edge, r, g, b, 255);
        fill(x, y + edge, edge, h - 2 * edge, r, g, b, 255); fill(x + w - edge, y + edge, edge, h - 2 * edge, r, g, b, 255);
    }
}

Look killfeed::ReadLook(const Value &value) {
    const auto colour = [&](int which) { return Colour{value(colours[which][0].name), value(colours[which][1].name), value(colours[which][2].name), 1}; };
    Look look{value(placeX.name) / 100, value(placeY.name) / 100, value(size.name), value(background.name) / 255, value(mine.name) >= .5f, colour(kCt), colour(kT), colour(kIcon), colour(kMe), true};
    Each([&](const Setting &s) { if (&s != &seconds && strncmp(s.name, "killfeed_me_", 12) && value(s.name) != s.Normal()) look.plain = false; });
    return look;
}

const std::vector<const char *> &killfeed::SettingNames() {
    static const std::vector<const char *> names = [] { std::vector<const char *> n; Each([&](const Setting &s) { n.push_back(s.name); }); return n; }();
    return names;
}

void killfeed::SetEngine(const cl_enginefunc_t *engine) { g_engine = engine; }

void killfeed::Register() {
    Each([](Setting &s) { s.Register(g_engine); });
    const std::pair<const char *, void (*)()> commands[] = {{"killfeed_help", ShowSettings}, {"killfeed_reset", ResetSettings}, {"killfeed_ct_color", ColourOne<kCt>}, {"killfeed_t_color", ColourOne<kT>}, {"killfeed_icon_color", ColourOne<kIcon>}, {"killfeed_me_color", ColourOne<kMe>}};
    for (const auto &c : commands) g_engine->pfnAddCommand(const_cast<char *>(c.first), c.second);
}

void killfeed::WrapEngine(cl_enginefunc_t *list) {
    g_next = *list;
    if (!list->pfnSPR_GetList || !list->pfnSPR_Set || !list->pfnSPR_DrawAdditive || !list->pfnDrawConsoleString || !list->pfnDrawSetTextColor || !list->pfnDrawConsoleStringLen || !list->pfnFillRGBABlend || !list->pfnHookUserMsg || !list->pfnGetCvarFloat) return;
    list->pfnSPR_GetList = GetList;
    list->pfnSPR_Set = SetSprite;
    list->pfnSPR_DrawAdditive = DrawPicture;
    list->pfnDrawConsoleString = DrawText;
    list->pfnDrawSetTextColor = SetTextColour;
    list->pfnGetCvarFloat = GetNumber;
    list->pfnHookUserMsg = HookMessage;
}

void killfeed::BeforeRedraw() {
    g_screen = {};
    g_screen.iSize = sizeof g_screen;
    g_look = ReadLook(Now);
    g_lines.clear(); g_name.reset(); g_ink = {}; g_open = false;
    g_on = !g_look.plain && !g_icons.empty() && g_engine->pfnGetScreenInfo(&g_screen) && g_screen.iHeight >= 100;
}

void killfeed::AfterRedraw() {
    if (!g_on) return;
    LetGo(); GiveInk();
    g_on = false;
    if (!g_lines.empty()) Draw(static_cast<float>(g_screen.iWidth), static_cast<float>(g_screen.iHeight));
}
