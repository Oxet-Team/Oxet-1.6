#include "scope.h"
#include "crosshair.h"
#include "setting.h"

#include <algorithm>
#include <cmath>

namespace {
const cl_enginefunc_t *g_engine;

Setting gap{"scope_gap", "10", 0, 200, "space in the middle"};
Setting length{"scope_length", "100", 0, 100, "length of the lines, 100 reaches the edge of the scope"};
Setting thickness{"scope_thickness", "1", 1, 20, "thickness of the lines"};
Setting outline{"scope_outline", "0", 0, 5, "thickness of the black edge, 0 is none"};
Setting dot{"scope_dot", "0", 0, 20, "size of a dot in the middle, 0 is none"};
Setting tee{"scope_t", "0", 0, 1, "1 removes the top line"};
Setting red{"scope_red", "0", 0, 255, "colour"};
Setting green{"scope_green", "0", 0, 255, "colour"};
Setting blue{"scope_blue", "0", 0, 255, "colour"};
Setting alpha{"scope_alpha", "255", 0, 255, "0 is invisible, 255 is solid"};
Setting *const kAll[] = {&gap, &length, &thickness, &outline, &dot, &tee, &red, &green, &blue, &alpha};

float Now(const char *name) { const Setting *s = Setting::Find(name); return s ? s->Get() : 0; }

// ---------- spotting the game's lines ----------
// The game draws its scope with the functions its windows use: first the round picture, then four lines one pixel thick
// (top, bottom, left, right), then the black around it. While the game draws its HUD, Oxet looks at every box that goes by.
// It holds back the four lines and puts yours in their place, so the black still covers whatever is too long.
using ColourFn = void(__thiscall *)(void *, int, int, int, int);
using BoxFn = void(__thiscall *)(void *, int, int, int, int);
constexpr int kColour = 8, kBox = 9, kSlots = 109;   // places in the list of functions of VGUI_Surface026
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

// ---------- console ----------
void ShowSettings() {
    g_engine->pfnConsolePrint("\nThe crosshair in the scope of sniper rifles.\n\n");
    for (const Setting *s : kAll) s->Print(g_engine);
    g_engine->pfnConsolePrint("\n  scope_color          sets all three at once, for example: scope_color 0 255 0\n  scope_reset          puts everything back to normal\n\n");
}
void ResetSettings() {
    for (const Setting *s : kAll) s->Reset(g_engine);
    g_engine->pfnConsolePrint("Scope crosshair back to the game's own.\n");
}
void ColourCommand() { SetColour(g_engine, "scope_color", red, green, blue); }
}

int scope::Radius(int height) { return height / 2 - height / 16; }

void scope::Paint(const Value &value, int width, int height, const Fill &fill) {
    const auto whole = [&](const Setting &s) { return static_cast<int>(lroundf(value(s.name))); };
    crosshair::Look look;
    look.gap = static_cast<int>(value(gap.name) * height / 480);   // grows with the screen, the way the game's own does
    look.size = static_cast<int>(lroundf(std::max(0, Radius(height) + 1 - look.gap) * value(length.name) / 100));
    look.thickness = whole(thickness); look.outline = whole(outline); look.noTop = whole(tee) != 0;
    look.red = whole(red); look.green = whole(green); look.blue = whole(blue); look.alpha = whole(alpha);
    look.spreads = false;
    crosshair::Paint(look, width / 2, height / 2, 0, fill);
    if (!whole(dot)) return;
    look.size = 0; look.dot = true; look.thickness = whole(dot);
    crosshair::Paint(look, width / 2, height / 2, 0, fill);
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
    if (!surface || std::all_of(std::begin(kAll), std::end(kAll), [](const Setting *s) { return s->Get() == s->Normal(); }) || !g_engine->pfnGetScreenInfo(&screen)) return;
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
