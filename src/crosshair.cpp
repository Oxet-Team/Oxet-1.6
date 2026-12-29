#include "crosshair.h"
#include "setting.h"

#include <cmath>

namespace {
const cl_enginefunc_t *g_engine;

Setting style{"crosshair_style", "0", 0, 2, "0 is the game's own, 1 stands still, 2 spreads like the game's"};
Setting size{"crosshair_size", "5", 0, 100, "length of the lines"};
Setting gap{"crosshair_gap", "4", 0, 50, "space in the middle"};
Setting thickness{"crosshair_thickness", "1", 1, 20, "thickness of the lines and the dot"};
Setting dot{"crosshair_dot", "0", 0, 1, "1 adds a dot in the middle"};
Setting tee{"crosshair_t", "0", 0, 1, "1 removes the top line"};
Setting outline{"crosshair_outline", "0", 0, 5, "thickness of the black edge, 0 is none"};
Setting red{"crosshair_red", "50", 0, 255, "colour"};
Setting green{"crosshair_green", "250", 0, 255, "colour"};
Setting blue{"crosshair_blue", "50", 0, 255, "colour"};
Setting alpha{"crosshair_alpha", "255", 0, 255, "0 is invisible, 255 is solid"};
Setting *const kAll[] = {&style, &size, &gap, &thickness, &dot, &tee, &outline, &red, &green, &blue, &alpha};

int Whole(const Setting &s) { return static_cast<int>(lroundf(s.Get())); }

struct Box { int x, y, w, h; };

crosshair::Look Chosen() {
    return {Whole(size), Whole(gap), Whole(thickness), Whole(outline), Whole(dot) != 0, Whole(tee) != 0, Whole(red), Whole(green), Whole(blue), Whole(alpha), Whole(style) == 2};
}

void Draw(int centreX, int centreY, int gameGap) {
    crosshair::Paint(Chosen(), centreX, centreY, gameGap, [](int x, int y, int w, int h, int r, int g, int b, int a) { g_engine->pfnFillRGBABlend(x, y, w, h, r, g, b, a); });
}

// ---------- spotting the game's crosshair ----------
// The game draws it as four boxes one pixel thick: left, right, top, bottom. Hold each one back until all four
// have come in the right places. If one does not fit, it was something else on the HUD, so draw what was held.
using FillFn = decltype(cl_enginefunc_t::pfnFillRGBA);
struct Call { FillFn fill; int x, y, w, h, r, g, b, a; };
Call g_held[4];
int g_count;

void Release() {
    for (int i = 0; i < g_count; i++) { const Call &c = g_held[i]; c.fill(c.x, c.y, c.w, c.h, c.r, c.g, c.b, c.a); }
    g_count = 0;
}

void Pass(const Call &c) {
    SCREENINFO screen{};
    screen.iSize = sizeof screen;
    if (!Whole(style) || !g_engine->pfnGetScreenInfo(&screen)) { Release(); c.fill(c.x, c.y, c.w, c.h, c.r, c.g, c.b, c.a); return; }
    const int cx = screen.iWidth / 2, cy = screen.iHeight / 2;

    for (;;) {
        const int length = g_count ? g_held[0].w : c.w, space = cx + 1 - length - (g_count ? g_held[0].x : c.x);
        const Box wanted[4] = {{cx - space - length + 1, cy, length, 1}, {cx + space, cy, length, 1}, {cx, cy - space - length + 1, 1, length}, {cx, cy + space, 1, length}};
        const Box &w = wanted[g_count];
        if (space >= 0 && c.x == w.x && c.y == w.y && c.w == w.w && c.h == w.h && (!g_count || c.fill == g_held[0].fill)) {
            g_held[g_count++] = c;
            if (g_count == 4) { g_count = 0; Draw(cx, cy, space); }
            return;
        }
        if (!g_count) break;
        Release();   // and look at this one again, as a possible first bar
    }
    c.fill(c.x, c.y, c.w, c.h, c.r, c.g, c.b, c.a);
}

void FillRGBA(int x, int y, int w, int h, int r, int g, int b, int a) { Pass({g_engine->pfnFillRGBA, x, y, w, h, r, g, b, a}); }
void FillRGBABlend(int x, int y, int w, int h, int r, int g, int b, int a) { Pass({g_engine->pfnFillRGBABlend, x, y, w, h, r, g, b, a}); }

// ---------- console ----------
void ShowSettings() {
    g_engine->pfnConsolePrint("\nCustom crosshair. Type crosshair_style 1 to switch it on.\n\n");
    for (const Setting *s : kAll) s->Print(g_engine);
    g_engine->pfnConsolePrint("\n  crosshair_color      sets all three at once, for example: crosshair_color 0 255 255\n  crosshair_reset      puts everything back to normal\n\n");
}

void ResetSettings() {
    for (const Setting *s : kAll) s->Reset(g_engine);
    g_engine->pfnConsolePrint("Crosshair back to the game's own.\n");
}

void SetColour() {
    float value[3];
    bool ok = g_engine->Cmd_Argc() == 4;
    for (int i = 0; ok && i < 3; i++) {
        const char *text = g_engine->Cmd_Argv(i + 1);
        char *end;
        value[i] = strtof(text, &end);
        ok = end != text && !*end && value[i] >= 0 && value[i] <= 255;
    }
    if (!ok) { g_engine->pfnConsolePrint("Type three numbers from 0 to 255: red, green, blue. For example: crosshair_color 0 255 255\n"); return; }
    Setting *const parts[] = {&red, &green, &blue};
    for (int i = 0; i < 3; i++) g_engine->Cvar_SetValue(const_cast<char *>(parts[i]->name), value[i]);
}
}

void crosshair::Paint(const Look &look, int centreX, int centreY, int gameGap, const Fill &fill) {
    const auto box = [&](int x, int y, int w, int h, int r, int g, int b) { if (w > 0 && h > 0) fill(x, y, w, h, r, g, b, look.alpha); };
    const int thick = look.thickness, length = look.size, edge = look.outline;
    int space = look.gap;
    if (look.spreads) space += gameGap - 5;   // the normal gap of 4 lands exactly where the game's bars are
    if (space < 0) space = 0;

    const int x = centreX - thick / 2, y = centreY - thick / 2;   // the square in the middle
    Box boxes[5];
    int count = 0;
    if (length) {
        boxes[count++] = {x - space - length, y, length, thick};
        boxes[count++] = {x + thick + space, y, length, thick};
        boxes[count++] = {x, y + thick + space, thick, length};
        if (!look.noTop) boxes[count++] = {x, y - space - length, thick, length};
    }
    if (look.dot) boxes[count++] = {x, y, thick, thick};

    // Every edge first, so no edge covers a line. Hollow, so a see-through line does not show black beneath.
    if (edge) for (int i = 0; i < count; i++) {
        const Box &b = boxes[i];
        box(b.x - edge, b.y - edge, b.w + edge * 2, edge, 0, 0, 0);
        box(b.x - edge, b.y + b.h, b.w + edge * 2, edge, 0, 0, 0);
        box(b.x - edge, b.y, edge, b.h, 0, 0, 0);
        box(b.x + b.w, b.y, edge, b.h, 0, 0, 0);
    }
    for (int i = 0; i < count; i++) box(boxes[i].x, boxes[i].y, boxes[i].w, boxes[i].h, look.red, look.green, look.blue);
}

void crosshair::SetEngine(const cl_enginefunc_t *engine) { g_engine = engine; }

void crosshair::Register() {
    for (Setting *s : kAll) s->Register(g_engine);
    g_engine->pfnAddCommand(const_cast<char *>("crosshair_help"), ShowSettings);
    g_engine->pfnAddCommand(const_cast<char *>("crosshair_reset"), ResetSettings);
    g_engine->pfnAddCommand(const_cast<char *>("crosshair_color"), SetColour);
}

cl_enginefunc_t *crosshair::WrapEngine(cl_enginefunc_t *engine) {
    static cl_enginefunc_t copy;   // only the original sees this one. The engine's own list stays as it is
    copy = *engine;
    if (engine->pfnFillRGBA && engine->pfnFillRGBABlend && engine->pfnGetScreenInfo) {
        copy.pfnFillRGBA = FillRGBA;
        copy.pfnFillRGBABlend = FillRGBABlend;
    }
    return &copy;
}
