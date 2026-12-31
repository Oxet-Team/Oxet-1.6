#include "messages.h"
#include "chat.h"
#include "gl_2d.h"
#include "letters.h"
#include "setting.h"

#include <algorithm>
#include <cmath>
#include <string>
#undef clamp   // the SDK has a macro with this name

using gl2d::gl;

namespace {
using namespace messages;
const cl_enginefunc_t *g_engine;

Setting placeX{"messages_x", "50", 0, 100, "place: 0 is left, 100 is right"};
Setting placeY{"messages_y", "35", 0, 100, "place: 0 is top, 100 is bottom"};
Setting size{"messages_scale", "1", .5f, 3, "size"};
Setting seconds{"messages_time", "2", .5f, 10, "how many seconds they stay"};
Setting background{"messages_background", "0", 0, 255, "dark plate behind them, 0 is none"};
Setting red{"messages_red", "255", 0, 255, "colour"};
Setting green{"messages_green", "180", 0, 255, "colour"};
Setting blue{"messages_blue", "30", 0, 255, "colour"};

template <class F> void Each(F f) { for (Setting *s : {&placeX, &placeY, &size, &seconds, &background, &red, &green, &blue}) f(*s); }
float Now(const char *name) { const Setting *s = Setting::Find(name); return s ? s->Get() : 0; }
int Whole(float v) { return static_cast<int>(lroundf(v)); }

// ---------- reading what the game draws ----------
// The game writes these letter by letter, line by line, each line first in black and then in its colour. The first line is
// always at 35 percent of the height, and the colour is always the same one. Anything that turns out to be something else is
// drawn after all, just as the game asked.
constexpr float kColour[] = {1, .70588f, .11765f};
struct Text { std::wstring letters; std::vector<int> at; int x, y, end; size_t coloured; };   // at: where each letter starts. coloured: how many came a second time
cl_enginefunc_t g_next;    // what was in the list before us
SCREENINFO g_screen;
letters::Measure g_measure;
bool g_on;
Look g_look;
float g_ink[3] = {1, 1, 1};
unsigned g_font;
int g_step;
std::vector<Text> g_lines;

bool Black() { return g_ink[0] + g_ink[1] + g_ink[2] == 0; }
bool Coloured() { return fabsf(g_ink[0] - kColour[0]) + fabsf(g_ink[1] - kColour[1]) + fabsf(g_ink[2] - kColour[2]) < .01f; }

void GiveBack() {   // it was something else
    for (const Text &t : g_lines) for (const bool black : {true, false}) {
        if (black) g_next.pfnDrawSetTextColor(0, 0, 0); else g_next.pfnDrawSetTextColor(kColour[0], kColour[1], kColour[2]);
        for (size_t i = 0; i < (black ? t.letters.size() : t.coloured); i++) g_next.pfnVGUI2DrawCharacter(t.at[i], t.y, t.letters[i], g_font);
    }
    g_lines.clear();
    g_next.pfnDrawSetTextColor(g_ink[0], g_ink[1], g_ink[2]);
}
void SetTextColour(float r, float g, float b) {
    g_ink[0] = r; g_ink[1] = g; g_ink[2] = b;
    g_next.pfnDrawSetTextColor(r, g, b);
}
int DrawLetter(int x, int y, int letter, unsigned font) {
    if (!g_on) return g_next.pfnVGUI2DrawCharacter(x, y, letter, font);
    Text *const last = g_lines.empty() ? nullptr : &g_lines.back();
    if (Black() && letter > 0 && letter < 0xFFFF) {
        if (last && !last->coloured && font == g_font && y == last->y && x == last->end) {   // the next letter
            last->letters += static_cast<wchar_t>(letter); last->at.push_back(x);
            return last->end = x + g_measure.Width(font, letter), last->end - x;
        }
        const bool first = !last && abs(y - static_cast<int>(g_screen.iHeight * .35)) <= 1;
        const bool next = last && last->coloured == last->letters.size() && font == g_font && y > last->y && !((y - last->y) % g_step) && y - last->y <= 6 * g_step;
        if (first || next) {
            if (first) { g_font = font; g_step = std::max(1, g_measure.Height(font)); }
            const int wide = g_measure.Width(font, letter);
            g_lines.push_back({std::wstring(1, static_cast<wchar_t>(letter)), {x}, x, y, x + wide, 0});
            return wide;
        }
    } else if (last && Coloured() && font == g_font && y == last->y && last->coloured < last->letters.size() && x == last->at[last->coloured] && letter == last->letters[last->coloured]) {
        last->coloured++;
        return g_measure.Width(font, letter);
    }
    if (last && last->coloured < last->letters.size()) GiveBack();
    return g_next.pfnVGUI2DrawCharacter(x, y, letter, font);
}
// How long they stay is a number of the engine's. The game asks for it with every message.
float GetNumber(char *name) {
    const float theirs = g_next.pfnGetCvarFloat(name);
    return name && !strcmp(name, "scr_centertime") && seconds.Get() != seconds.Normal() ? seconds.Get() : theirs;
}

// ---------- drawing ----------
void Draw(float width, float height) {
    const HGLRC context = gl2d::Context();
    Look look = g_look;
    if (!context) look.scale = 1;   // moving and colouring also work without OpenGL
    const auto tall = [&] { return std::max(6, Whole(g_step * look.scale)); };
    std::vector<Line> lines;
    const auto measure = [&] {
        lines.clear();
        float widest = 0;
        for (const Text &t : g_lines) { lines.push_back({look.scale == 1 ? static_cast<float>(t.end - t.x) : static_cast<float>(letters::Width(chat::Utf8(t.letters), tall())), (t.y - g_lines[0].y) / g_step}); widest = std::max(widest, lines.back().wide); }
        return widest;
    };
    const float widest = measure(), room = width * .96f;
    if (widest > room && look.scale > 1) { look.scale = std::max(1.f, look.scale * room / widest); measure(); }   // as big as fits
    const hud::Area plate = Place(look, width, height, static_cast<float>(g_step) * look.scale, lines);
    if (look.background > 0 && g_engine->pfnFillRGBABlend) g_engine->pfnFillRGBABlend(Whole(plate.x), Whole(plate.y), Whole(plate.w), Whole(plate.h), 12, 14, 18, Whole(look.background * 255));

    if (look.scale == 1) {
        const int down = look.y == look.homeY ? g_lines[0].y - Whole(lines[0].y) : 0;   // the game's own sum can come out a pixel different
        for (size_t i = 0; i < lines.size(); i++) {
            const Text &t = g_lines[i];
            const int across = look.x == .5f ? 0 : Whole(lines[i].x) - t.x, y = Whole(lines[i].y) + down;
            for (const bool black : {true, false}) {   // the way the game does it
                g_engine->pfnDrawSetTextColor(black ? 0 : look.colour.r / 255, black ? 0 : look.colour.g / 255, black ? 0 : look.colour.b / 255);
                for (size_t k = 0; k < t.letters.size(); k++) g_engine->pfnVGUI2DrawCharacter(t.at[k] + across, y, t.letters[k], g_font);
            }
        }
        g_engine->pfnDrawConsoleString(0, 0, const_cast<char *>(""));   // makes the engine go back to its normal colour
        return;
    }
    const gl2d::Screen drawing(g_screen.iWidth, g_screen.iHeight);
    letters::Prepare(context);
    for (const Text &t : g_lines) letters::Ready(chat::Utf8(t.letters), tall());   // making a new one leaves its texture bound
    gl.glEnable(GL_TEXTURE_2D);
    for (size_t i = 0; i < lines.size(); i++) letters::Draw(letters::Ready(chat::Utf8(g_lines[i].letters), tall()), lines[i].x, lines[i].y, std::max(1.f, roundf(look.scale)), look.colour);
}

// ---------- console ----------
void ShowSettings() {
    g_engine->pfnConsolePrint("\nThe messages in the middle, such as \"Terrorists Win!\". At normal values they are exactly the game's own.\n\n");
    Each([](const Setting &s) { s.Print(g_engine); });
    g_engine->pfnConsolePrint("\n  messages_color       the colour, for example: messages_color 255 255 255\n  messages_reset       puts everything back to normal\n\n");
}
void ResetSettings() {
    Each([](const Setting &s) { s.Reset(g_engine); });
    g_engine->pfnConsolePrint("Round messages back to the game's own.\n");
}
void ColourAll() { SetColour(g_engine, "messages_color", red, green, blue); }
}

hud::Area messages::Place(const Look &look, float width, float height, float step, std::vector<Line> &lines) {
    const float margin = floorf(height / 90), all = step * (lines.empty() ? 0 : lines.back().row + 1), side = roundf(step * .6f), above = roundf(step * .25f), end = std::max(margin, height - margin - all);
    float wide = 0;
    for (const Line &l : lines) wide = std::max(wide, l.wide);
    const float home = floorf(height * look.homeY);
    const float top = roundf(std::min(end, look.y == look.homeY ? home : look.y < look.homeY ? margin + (home - margin) * look.y / look.homeY : home + (end - home) * (look.y - look.homeY) / (1 - look.homeY)));
    const float left = margin + side + (width - 2 * (margin + side) - wide) * look.x;
    for (size_t i = 0; i < lines.size(); i++) { lines[i].x = roundf(left + (wide - lines[i].wide) * look.x); lines[i].y = roundf(top + step * lines[i].row); }
    return {roundf(left - side), top - above, roundf(wide + 2 * side), roundf(all + 2 * above)};
}

Look messages::ReadLook(const Value &value) {
    Look look{value(placeX.name) / 100, value(placeY.name) / 100, placeY.Normal() / 100, value(size.name), value(background.name) / 255, {value(red.name), value(green.name), value(blue.name), 1}, true};
    Each([&](const Setting &s) { if (&s != &seconds && value(s.name) != s.Normal()) look.plain = false; });
    return look;
}

const std::vector<const char *> &messages::SettingNames() {
    static const std::vector<const char *> names = [] { std::vector<const char *> n; Each([&](const Setting &s) { n.push_back(s.name); }); return n; }();
    return names;
}

void messages::SetEngine(const cl_enginefunc_t *engine) { g_engine = engine; }

void messages::Register() {
    Each([](Setting &s) { s.Register(g_engine); });
    const std::pair<const char *, void (*)()> commands[] = {{"messages_help", ShowSettings}, {"messages_reset", ResetSettings}, {"messages_color", ColourAll}};
    for (const auto &c : commands) g_engine->pfnAddCommand(const_cast<char *>(c.first), c.second);
}

void messages::WrapEngine(cl_enginefunc_t *list) {
    g_next = *list;
    if (list->pfnGetCvarFloat) list->pfnGetCvarFloat = GetNumber;
    if (!list->pfnDrawConsoleString || !list->pfnDrawSetTextColor || !list->pfnVGUI2DrawCharacter) return;
    list->pfnDrawSetTextColor = SetTextColour;
    list->pfnVGUI2DrawCharacter = DrawLetter;
}

void messages::BeforeRedraw(void *surface) {
    g_screen = {};
    g_screen.iSize = sizeof g_screen;
    const bool known = g_engine->pfnGetScreenInfo(&g_screen) && g_screen.iHeight >= 100;
    g_look = ReadLook(Now);
    g_measure = {surface};
    g_lines.clear();
    g_ink[0] = g_ink[1] = g_ink[2] = 1;
    g_on = known && surface && !g_look.plain;
}

void messages::AfterRedraw() {
    if (!g_on) return;
    g_on = false;
    if (g_lines.empty()) return;
    if (g_lines.back().coloured < g_lines.back().letters.size()) GiveBack();
    else Draw(static_cast<float>(g_screen.iWidth), static_cast<float>(g_screen.iHeight));
}
