#include "scope.h"
#include "hud.h"
#include "setting.h"

#include <algorithm>
#include <cmath>

namespace {
const cl_enginefunc_t *g_engine;

Setting style{"scope_style", "0", 0, 1, "0 is the game's own, 1 is only yours"};
Setting length{"scope_length", "100", 0, 100, "length of the lines, 100 reaches the edge of the scope, 0 is none"};
Setting gapX{"scope_gap_x", "10", 0, 100, "space between left and right, 0 is none"};
Setting gapY{"scope_gap_y", "10", 0, 100, "space between top and bottom, 0 is none"};
Setting thickness{"scope_thickness", "1", 1, 20, "thickness of the lines"};
Setting outline{"scope_outline", "0", 0, 5, "thickness of the black edge, 0 is none"};
Setting tee{"scope_t", "0", 0, 1, "1 removes the top line"};
Setting red{"scope_red", "0", 0, 255, "colour of the lines"};
Setting green{"scope_green", "0", 0, 255, "colour of the lines"};
Setting blue{"scope_blue", "0", 0, 255, "colour of the lines"};
Setting alpha{"scope_alpha", "255", 0, 255, "0 is invisible, 255 is solid"};
Setting dot{"scope_dot", "0", 0, 20, "size of a dot in the middle, 0 is none"};
Setting dotRed{"scope_dot_red", "255", 0, 255, "colour of the dot"};
Setting dotGreen{"scope_dot_green", "0", 0, 255, "colour of the dot"};
Setting dotBlue{"scope_dot_blue", "0", 0, 255, "colour of the dot"};
Setting dotAlpha{"scope_dot_alpha", "255", 0, 255, "0 is invisible, 255 is solid"};
Setting *const kAll[] = {&style, &length, &gapX, &gapY, &thickness, &outline, &tee, &red, &green, &blue, &alpha, &dot, &dotRed, &dotGreen, &dotBlue, &dotAlpha};

float Now(const char *name) { const Setting *s = Setting::Find(name); return s ? s->Get() : 0; }

// ---------- spotting the game's lines ----------
// The game draws its scope with the functions its windows use: first the round picture, then four lines one pixel thick
// (top, bottom, left, right), then the black around it. While the game draws its HUD, Oxet looks at every box that goes by.
// It holds back the four lines and puts yours in their place, so the black still covers whatever is too long.
using ColourFn = void(__thiscall *)(void *, int, int, int, int);
using BoxFn = void(__thiscall *)(void *, int, int, int, int);
constexpr int kColour = 8, kBox = 9, kSlots = 116;   // places in the list of functions of VGUI_Surface026. steam_legacy has 109, today's game 116
void *g_surface;
void **g_own;                                        // its own list, while ours is in its place
struct { void *before, *slots[kSlots]; } g_table;    // the entry just before the first belongs to it too
struct Box { int x0, y0, x1, y1; bool operator==(const Box &) const = default; } g_held[4];
int g_count, g_width, g_height;

void Draw(const Box &b) { reinterpret_cast<BoxFn>(g_own[kBox])(g_surface, b.x0, b.y0, b.x1, b.y1); }
void Release() {
    for (int i = 0; i < g_count; i++) Draw(g_held[i]);
    g_count = 0;
}
void __fastcall OnBox(void *, void *, int x0, int y0, int x1, int y1) {
    const Box b{x0, y0, x1, y1};
    const int cx = g_width / 2, cy = g_height / 2;
    for (;;) {
        const int line = g_count ? g_held[0].x0 : x0, space = cy - (g_count ? g_held[0].y1 : y1);
        const Box wanted[4] = {{line, 0, line + 1, cy - space}, {line, cy + space, line + 1, g_height}, {0, cy + 1, cx - space, cy + 2}, {cx + space, cy + 1, g_width, cy + 2}};
        if ((line == cx || line == cx - 1) && space > 0 && space < cy && b == wanted[g_count]) {
            g_held[g_count++] = b;
            if (g_count < 4) return;
            g_count = 0;
            const auto colour = reinterpret_cast<ColourFn>(g_own[kColour]);
            scope::Paint(Now, g_width, g_height, [&](int x, int y, int w, int h, int r, int g, int bl, int a) { colour(g_surface, r, g, bl, a); Draw({x, y, x + w, y + h}); });
            colour(g_surface, 0, 0, 0, 255);   // the black around the scope comes next
            return;
        }
        if (!g_count) break;
        Release();   // and look at this one again, as a possible first line
    }
    Draw(b);
}

// ---------- the old picture ----------
// On top of those lines the engine shows one more crosshair: a picture of a black cross with a red dot. The game asks for it on every zoom.
struct { HSPRITE sprite; wrect_t from; int r, g, b; } g_picture;   // what the game asked for last
void (*g_setCrosshair)(HSPRITE, wrect_t, int, int, int);
bool g_ready, g_hidden;

void ShowPicture() {
    const std::string &file = hud::FileOf(g_picture.sprite);
    const bool old = file.find("sniper_scope") != std::string::npos || file.find("ch_sniper") != std::string::npos;
    g_hidden = old && g_ready && style.Get() >= .5f;
    if (g_hidden) g_setCrosshair(0, wrect_t{}, 0, 0, 0);
    else g_setCrosshair(g_picture.sprite, g_picture.from, g_picture.r, g_picture.g, g_picture.b);
}
void SetCrosshair(HSPRITE sprite, wrect_t from, int r, int g, int b) {
    g_picture = {sprite, from, r, g, b};
    ShowPicture();
}

// ---------- console ----------
void ShowSettings() {
    g_engine->pfnConsolePrint("\nThe crosshair in the scope of sniper rifles. Start with scope_style 1.\n\n");
    for (const Setting *s : kAll) s->Print(g_engine);
    g_engine->pfnConsolePrint("\n  scope_gap            sets both gaps at once, for example: scope_gap 0\n  scope_color          sets the colour of the lines, for example: scope_color 0 255 0\n  scope_dot_color      sets the colour of the dot\n  scope_reset          puts everything back to normal\n\n");
}
void ResetSettings() {
    for (const Setting *s : kAll) s->Reset(g_engine);
    g_engine->pfnConsolePrint("Scope crosshair back to the game's own.\n");
}
void ColourCommand() { SetColour(g_engine, "scope_color", red, green, blue); }
void DotColourCommand() { SetColour(g_engine, "scope_dot_color", dotRed, dotGreen, dotBlue); }
void GapCommand() {
    if (g_engine->Cmd_Argc() != 2) { g_engine->pfnConsolePrint("Type one number, for example: scope_gap 0\n"); return; }
    for (const Setting *s : {&gapX, &gapY}) g_engine->Cvar_SetValue(const_cast<char *>(s->name), strtof(g_engine->Cmd_Argv(1), nullptr));
}
}

int scope::Radius(int height) { return height / 2 - height / 16; }

void scope::Paint(const Value &value, int width, int height, const Fill &fill) {
    const bool own = value(style.name) >= .5f;
    const auto now = [&](const Setting &s) { return own ? value(s.name) : s.Normal(); };
    const auto whole = [&](const Setting &s) { return static_cast<int>(lroundf(now(s))); };
    const int reach = Radius(height) + 1, thick = whole(thickness), edge = whole(outline), left = width / 2 - thick / 2, top = height / 2 - thick / 2;   // left and top of the square in the middle
    const auto gap = [&](const Setting &s) { return std::min(reach, static_cast<int>(now(s) * height / 480)); };   // grows with the screen, the way the game's own does
    const auto lengthAfter = [&](int space) { return static_cast<int>(lroundf((reach - space) * now(length) / 100)); };
    const int sides = gap(gapX), ends = gap(gapY), across = lengthAfter(sides), down = lengthAfter(ends);

    // Without a gap the lines go on through the middle. They never lie on top of each other, so see-through ones are even everywhere.
    std::vector<Box> lines;
    const auto add = [&](int x, int y, int w, int h) { if (w > 0 && h > 0) lines.push_back({x, y, x + w, y + h}); };
    if (across && !sides) add(left - across, top, across * 2 + thick, thick);
    else { add(left - sides - across, top, across, thick); add(left + thick + sides, top, across, thick); }
    if (!whole(tee)) add(left, top - ends - down, thick, down);
    if (down && !ends && !(across && !sides)) add(left, top, thick, thick + down);
    else add(left, top + thick + ends, thick, down);

    // The black edge: around the lines, never under them, so a see-through line does not show black beneath.
    const auto draw = [&](const std::vector<Box> &boxes, int r, int g, int b, int a) {
        std::vector<Box> black;
        if (edge) for (const Box &l : boxes) {
            std::vector<Box> left = {{l.x0 - edge, l.y0 - edge, l.x1 + edge, l.y1 + edge}};
            const auto cut = [&](const Box &c) {
                std::vector<Box> rest;
                for (const Box &p : left) {
                    const Box in{std::max(p.x0, c.x0), std::max(p.y0, c.y0), std::min(p.x1, c.x1), std::min(p.y1, c.y1)};
                    if (in.x0 >= in.x1 || in.y0 >= in.y1) { rest.push_back(p); continue; }
                    for (const Box &q : {Box{p.x0, p.y0, p.x1, in.y0}, Box{p.x0, in.y1, p.x1, p.y1}, Box{p.x0, in.y0, in.x0, in.y1}, Box{in.x1, in.y0, p.x1, in.y1}}) if (q.x0 < q.x1 && q.y0 < q.y1) rest.push_back(q);
                }
                left = rest;
            };
            for (const Box &c : boxes) cut(c);
            for (const Box &c : std::vector<Box>(black)) cut(c);
            black.insert(black.end(), left.begin(), left.end());
        }
        for (const Box &e : black) fill(e.x0, e.y0, e.x1 - e.x0, e.y1 - e.y0, 0, 0, 0, a);
        for (const Box &l : boxes) fill(l.x0, l.y0, l.x1 - l.x0, l.y1 - l.y0, r, g, b, a);
    };
    draw(lines, whole(red), whole(green), whole(blue), whole(alpha));
    const int size = whole(dot), x = width / 2 - size / 2, y = height / 2 - size / 2;
    if (size) draw({{x, y, x + size, y + size}}, whole(dotRed), whole(dotGreen), whole(dotBlue), whole(dotAlpha));
}

const std::vector<const char *> &scope::SettingNames() {
    static const std::vector<const char *> names = [] { std::vector<const char *> n; for (const Setting *s : kAll) n.push_back(s->name); return n; }();
    return names;
}

void scope::SetEngine(const cl_enginefunc_t *engine) { g_engine = engine; }

void scope::Register() {
    for (Setting *s : kAll) s->Register(g_engine);
    g_engine->pfnAddCommand(const_cast<char *>("scope_help"), ShowSettings);
    g_engine->pfnAddCommand(const_cast<char *>("scope_reset"), ResetSettings);
    g_engine->pfnAddCommand(const_cast<char *>("scope_color"), ColourCommand);
    g_engine->pfnAddCommand(const_cast<char *>("scope_dot_color"), DotColourCommand);
    g_engine->pfnAddCommand(const_cast<char *>("scope_gap"), GapCommand);
}

void scope::WrapEngine(cl_enginefunc_t *list) {
    g_setCrosshair = list->pfnSetCrosshair;
    if (g_setCrosshair) list->pfnSetCrosshair = SetCrosshair;
}

void *scope::Surface() {
    static void *const surface = []() -> void * {
        for (const wchar_t *name : {L"hw.dll", L"sw.dll"}) {   // the engine, with and without a graphics card
            const HMODULE file = GetModuleHandleW(name);
            const auto make = file ? reinterpret_cast<void *(*)(const char *, int *)>(GetProcAddress(file, "CreateInterface")) : nullptr;
            if (make) return make("VGUI_Surface026", nullptr);
        }
        return nullptr;
    }();
    return surface;
}

void scope::BeforeRedraw(void *surface) {
    SCREENINFO screen{};
    screen.iSize = sizeof screen;
    g_ready = surface && g_engine->pfnGetScreenInfo(&screen);
    const bool own = g_ready && style.Get() >= .5f;
    if (g_picture.sprite && own != g_hidden) ShowPicture();   // the player changed it while looking through the scope
    if (!own) return;
    g_width = screen.iWidth; g_height = screen.iHeight;
    g_surface = surface;
    g_own = *static_cast<void ***>(surface);
    memcpy(&g_table, g_own - 1, sizeof g_table);
    g_table.slots[kBox] = reinterpret_cast<void *>(OnBox);
    *static_cast<void ***>(surface) = g_table.slots;
}

void scope::AfterRedraw() {
    if (!g_own) return;
    Release();
    *static_cast<void ***>(g_surface) = g_own;
    g_own = nullptr;
}
