#include "chat.h"
#include "gl_2d.h"
#include "letters.h"
#include "setting.h"

#include <algorithm>
#include <cmath>
#include <utility>
#undef clamp   // the SDK has a macro with this name

using gl2d::gl;

namespace {
using namespace chat;
const cl_enginefunc_t *g_engine;

Setting placeX{"chat_x", "0", 0, 100, "place: 0 is left, 100 is right"};
Setting placeY{"chat_y", "100", 0, 100, "place: 0 is top, 100 is where the game has it"};
Setting size{"chat_scale", "1", .5f, 3, "size"};
Setting seconds{"chat_time", "5", 1, 60, "seconds until the oldest message goes"};
Setting background{"chat_background", "0", 0, 255, "dark plate behind the messages, 0 is none"};
Setting typing{"chat_typing", "0", 0, 1, "1 puts the line you type in above the messages"};
#define COLOUR(name, r, g, b) {{"chat_" name "red", r, 0, 255, "colour"}, {"chat_" name "green", g, 0, 255, "colour"}, {"chat_" name "blue", b, 0, 255, "colour"}}
Setting colours[3][3] = {COLOUR("", "255", "180", "30"), COLOUR("ct_", "153", "204", "255"), COLOUR("t_", "255", "64", "64")};
#undef COLOUR
enum { kText, kCt, kT };

template <class F> void Each(F f) {
    for (Setting *s : {&placeX, &placeY, &size, &seconds, &background, &typing}) f(*s);
    for (auto &c : colours) for (Setting &s : c) f(s);
}
float Now(const char *name) { const Setting *s = Setting::Find(name); return s ? s->Get() : 0; }
int Whole(float v) { return static_cast<int>(lroundf(v)); }

// ---------- reading what the game draws ----------
// The game starts its chat with an empty text at the left. Then come the messages, letter by letter: every part of a line
// first in black and then in its colour. A line starts at the left, and each part where the one before it ended.
constexpr int kLeft = 10;
struct Ink { float r = 0, g = 0, b = 0; bool set = false, fresh = false; };   // fresh: no letter has used it yet
struct Piece {
    std::wstring text;
    std::vector<int> at;   // where each letter starts
    int x, y, end;
    Ink ink;
};
cl_enginefunc_t g_next;    // what was in the list before us
void *g_surface;
SCREENINFO g_screen;
bool g_on, g_open;         // open: the game is drawing its chat right now
Look g_look;
Home g_home;               // with a step of 0 until the game has drawn its chat once
float g_top;               // where the first message is now, 0 without any
unsigned g_font;
Ink g_ink;
std::vector<std::vector<Piece>> g_lines;

// Two functions of VGUI_Surface026, the ones the game measures its letters with.
int LetterHeight(unsigned font) { return reinterpret_cast<int(__thiscall *)(void *, unsigned)>((*static_cast<void ***>(g_surface))[62])(g_surface, font); }
int LetterWidth(unsigned font, int letter) {
    int before = 0, wide = 0, after = 0;
    reinterpret_cast<void(__thiscall *)(void *, unsigned, int, int *, int *, int *)>((*static_cast<void ***>(g_surface))[63])(g_surface, font, letter, &before, &wide, &after);
    return before + wide + after;
}

void Close() {   // what comes now is not chat
    if (!g_open) return;
    g_open = false;
    if (g_ink.set) g_next.pfnDrawSetTextColor(g_ink.r, g_ink.g, g_ink.b);
}
void SetTextColour(float r, float g, float b) {
    if (g_open) g_ink = {r, g, b, true, true}; else g_next.pfnDrawSetTextColor(r, g, b);
}
int DrawText(int x, int y, char *text) {
    Close();
    const int end = g_next.pfnDrawConsoleString(x, y, text);
    if (text && !*text && x == kLeft && y > g_screen.iHeight * .4f && g_screen.iHeight > 0) {
        g_home.x = kLeft; g_home.y = static_cast<float>(y);
        g_open = g_on && g_lines.empty();
        g_ink = {};
    }
    return end;
}
bool Starts(int x, int y) {   // begins a new piece, if one can be here
    Piece *const last = g_lines.empty() ? nullptr : &g_lines.back().back();
    if (last && last->x == x && last->y == y && last->ink.r + last->ink.g + last->ink.b == 0) { *last = {{}, {}, x, y, x, g_ink}; return true; }   // the same again, on top of the black
    const int step = Whole(g_home.step), down = y - Whole(g_home.y);
    if (down < 0 || down % step || down / step >= kLines) return false;
    if (last && last->y == y && last->end == x) { g_lines.back().push_back({{}, {}, x, y, x, g_ink}); return true; }
    if (x != kLeft || (last && last->y >= y)) return false;
    g_lines.push_back({{{}, {}, x, y, x, g_ink}});
    return true;
}
int DrawLetter(int x, int y, int letter, unsigned font) {
    if (g_open) {
        if (g_ink.fresh && g_lines.empty()) { g_font = font; g_home.step = static_cast<float>(std::max(1, LetterHeight(font))); }
        bool ours = font == g_font && g_ink.set;
        if (ours && g_ink.fresh) ours = Starts(x, y);
        else if (ours) ours = !g_lines.empty() && g_lines.back().back().y == y && g_lines.back().back().end == x;
        if (ours) {
            g_ink.fresh = false;
            Piece &p = g_lines.back().back();
            const int wide = LetterWidth(font, letter);
            p.text += static_cast<wchar_t>(letter); p.at.push_back(x); p.end = x + wide;
            return wide;
        }
        Close();
    }
    return g_next.pfnVGUI2DrawCharacter(x, y, letter, font);
}

// How long a message stays is a number of the game's own that is not saved. While you have your own, it gets that.
void SetTime() {
    static bool ours;
    static float before;
    const cvar_t *const time = g_engine->pfnGetCvarPointer("hud_saytext_time");
    if (!time) return;
    const auto set = [&](float v) { if (time->value != v) g_engine->Cvar_SetValue(const_cast<char *>("hud_saytext_time"), v); };
    if (seconds.Get() != seconds.Normal()) {
        if (!std::exchange(ours, true)) before = time->value;
        set(seconds.Get());
    } else if (std::exchange(ours, false)) set(before);
}

// ---------- drawing ----------
Colour Tint(const Ink &ink) {
    const int r = Whole(ink.r * 255), g = Whole(ink.g * 255), b = Whole(ink.b * 255);
    const auto is = [&](int which) { return r == Whole(colours[which][0].Normal()) && g == Whole(colours[which][1].Normal()) && b == Whole(colours[which][2].Normal()); };
    if (is(kCt)) return g_look.ct;
    if (is(kT)) return g_look.t;
    // The colour of plain text is the console's, which players can change. Anything else is a colour the server chose.
    int own[3];
    const char *const console = g_engine->pfnGetCvarString(const_cast<char *>("con_color"));
    const bool plain = is(kText) || (console && sscanf(console, "%d %d %d", &own[0], &own[1], &own[2]) == 3 && own[0] == r && own[1] == g && own[2] == b);
    const bool changed = g_look.text.r != colours[kText][0].Normal() || g_look.text.g != colours[kText][1].Normal() || g_look.text.b != colours[kText][2].Normal();
    return plain && changed ? g_look.text : Colour{static_cast<float>(r), static_cast<float>(g), static_cast<float>(b), 1};
}

void Draw(float width) {
    const HGLRC context = gl2d::Context();
    const float scale = context ? g_look.scale : 1;   // moving and colouring also work without OpenGL
    const bool resized = scale != 1;
    const int tall = std::max(6, Whole(g_home.step * scale));
    std::vector<Row> rows;
    for (const auto &line : g_lines) {
        Row row;
        for (const Piece &p : line) row.bits.push_back({p.text, Tint(p.ink), static_cast<float>(p.end - p.x), static_cast<float>(p.x - line[0].x)});
        row.wide = static_cast<float>(line.back().end - line[0].x);
        rows.push_back(std::move(row));
    }
    if (resized) rows = Wrap(rows, Room(g_home, width), [&](const std::wstring &t) { return static_cast<float>(letters::Width(Utf8(t), tall)); });
    const size_t all = rows.size();
    g_top = Place(g_look, g_home, width, scale, rows);
    const size_t gone = all - rows.size();   // the oldest, when there is no room for them. Never at the normal size
    Plates(g_look, g_home, rows, scale, [](int x, int y, int w, int h, int r, int g, int b, int a) { g_engine->pfnFillRGBABlend(x, y, w, h, r, g, b, a); });

    if (!resized) {
        for (size_t i = 0; i < rows.size(); i++) for (size_t n = 0; n < rows[i].bits.size(); n++) {
            const Piece &p = g_lines[i + gone][n];
            const Colour c = rows[i].bits[n].colour;
            const int across = Whole(rows[i].x) - g_lines[i + gone][0].x, y = Whole(rows[i].y);
            for (const bool black : {true, false}) {   // the way the game does it
                g_engine->pfnDrawSetTextColor(black ? 0 : c.r / 255, black ? 0 : c.g / 255, black ? 0 : c.b / 255);
                for (size_t k = 0; k < p.text.size(); k++) g_engine->pfnVGUI2DrawCharacter(p.at[k] + across, y, p.text[k], g_font);
            }
        }
        g_engine->pfnDrawConsoleString(0, 0, const_cast<char *>(""));   // makes the engine go back to its normal colour
        return;
    }
    const gl2d::Screen drawing(g_screen.iWidth, g_screen.iHeight);
    letters::Prepare(context);
    for (const Row &row : rows) for (const Bit &b : row.bits) letters::Ready(Utf8(b.text), tall);   // making a new one leaves its texture bound
    gl.glEnable(GL_TEXTURE_2D);
    for (const Row &row : rows) for (const Bit &b : row.bits) letters::Draw(letters::Ready(Utf8(b.text), tall), row.x + b.x, row.y, std::max(1.f, roundf(scale)), b.colour);
}

// ---------- console ----------
void ShowSettings() {
    g_engine->pfnConsolePrint("\nThe chat. At normal values it is exactly the game's own.\n\n");
    Each([](const Setting &s) { s.Print(g_engine); });
    g_engine->pfnConsolePrint("\n  chat_color           the text, for example: chat_color 255 255 255\n  chat_ct_color        names of CTs\n  chat_t_color         names of Ts\n  chat_reset           puts everything back to normal\n\nTo hide the chat, use the game's own command: hud_saytext 0\n\n");
}
void ResetSettings() {
    Each([](const Setting &s) { s.Reset(g_engine); });
    g_engine->pfnConsolePrint("Chat back to the game's own.\n");
}
template <int C> void ColourOne() { SetColour(g_engine, g_engine->Cmd_Argv(0), colours[C][0], colours[C][1], colours[C][2]); }
}

std::string chat::Utf8(const std::wstring &text) {
    std::string out(text.size() * 3 + 1, '\0');
    out.resize(static_cast<size_t>(WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), out.data(), static_cast<int>(out.size()), nullptr, nullptr)));
    return out;
}

// The sizes of the game's own letters, and its own sum for the height.
Home chat::UsualHome(float height) {
    const float step = height < 600 ? 12.f : height < 768 ? 13.f : height < 1024 ? 14.f : height < 1200 ? 20.f : 24.f;
    return {kLeft, floorf(height - 69 - 5.5f * step), step};
}

float chat::Room(const Home &home, float width) { return width - 2 * home.x; }

std::vector<Row> chat::Wrap(const std::vector<Row> &rows, float room, const Measure &measure) {
    std::vector<Row> out;
    for (Row row : rows) {
        row.wide = 0;
        for (Bit &b : row.bits) { b.wide = measure(b.text); b.x = row.wide; row.wide += b.wide; }
        if (row.wide <= room) { out.push_back(std::move(row)); continue; }
        Row now;
        size_t from = 0;   // which bit the last piece of this row came from
        const auto feed = [&] { out.push_back(std::exchange(now, {})); };
        const auto add = [&](const std::wstring &text, float wide, size_t source) {
            if (now.bits.empty() || from != source) now.bits.push_back({L"", row.bits[source].colour, 0, now.wide});
            now.bits.back().text += text; now.bits.back().wide += wide; now.wide += wide;
            from = source;
        };
        for (size_t n = 0; n < row.bits.size(); n++) {
            const std::wstring &text = row.bits[n].text;
            for (size_t i = 0; i < text.size();) {   // word by word, each with the spaces behind it
                const size_t end = std::min(text.find(L' ', i), text.size()), next = std::min(text.find_first_not_of(L' ', end), text.size());
                const float solid = measure(text.substr(i, end - i));
                if (now.wide > 0 && now.wide + solid > room) feed();
                if (solid > room) for (; i < end; i++) {   // longer than a whole row, such as a web address
                    const std::wstring one(1, text[i]);
                    const float wide = measure(one);
                    if (now.wide > 0 && now.wide + wide > room) feed();
                    add(one, wide, n);
                }
                if (next > i) { const std::wstring word = text.substr(i, next - i); add(word, measure(word), n); }
                i = next;
            }
        }
        if (!now.bits.empty()) feed();
    }
    return out;
}

float chat::Place(const Look &look, const Home &home, float width, float scale, std::vector<Row> &rows) {
    const float step = home.step * scale, bottom = home.y + home.step * kLines, margin = home.x + (look.typing ? home.step + 4 : 0);
    while (rows.size() > 1 && rows.size() * step > bottom - margin) rows.erase(rows.begin());
    // Grows upwards from where the game's own ends, so it never covers your health.
    float top = margin + (std::max(margin, bottom - step * kLines) - margin) * look.y;
    top = std::max(margin, std::min(top, bottom - step * rows.size()));
    for (size_t i = 0; i < rows.size(); i++) {
        const float right = width - home.x - rows[i].wide;
        rows[i].x = roundf(std::max(home.x, std::min(home.x + Room(home, width) * look.x, right)));   // too long for what is left of the screen: it starts earlier
        rows[i].y = roundf(top + step * i);
    }
    return top;
}

Spot chat::Typing(const Look &look, const Home &home, float width, float top) {
    return {roundf(home.x + std::min(Room(home, width) * look.x, width * .6f)), roundf(top - home.step - 4)};   // with room for what you type
}

void chat::Plates(const Look &look, const Home &home, const std::vector<Row> &rows, float scale, const Fill &fill) {
    if (look.background <= 0) return;
    const int side = Whole(std::min(home.x, 5 * scale)), tall = Whole(home.step * scale);
    for (size_t i = 0; i < rows.size(); i++) {
        const int y = Whole(rows[i].y), end = i + 1 < rows.size() ? Whole(rows[i + 1].y) : y + tall;   // no gaps between them
        fill(Whole(rows[i].x) - side, y, Whole(rows[i].wide) + 2 * side, end - y, 12, 14, 18, Whole(look.background * 255));
    }
}

Look chat::ReadLook(const Value &value) {
    const auto colour = [&](int which) { return Colour{value(colours[which][0].name), value(colours[which][1].name), value(colours[which][2].name), 1}; };
    Look look{value(placeX.name) / 100, value(placeY.name) / 100, value(size.name), value(background.name) / 255, value(typing.name) >= .5f, colour(kText), colour(kCt), colour(kT), true};
    Each([&](const Setting &s) { if (&s != &seconds && &s != &typing && value(s.name) != s.Normal()) look.plain = false; });
    return look;
}

const std::vector<const char *> &chat::SettingNames() {
    static const std::vector<const char *> names = [] { std::vector<const char *> n; Each([&](const Setting &s) { n.push_back(s.name); }); return n; }();
    return names;
}

void chat::SetEngine(const cl_enginefunc_t *engine) { g_engine = engine; }

void chat::Register() {
    Each([](Setting &s) { s.Register(g_engine); });
    const std::pair<const char *, void (*)()> commands[] = {{"chat_help", ShowSettings}, {"chat_reset", ResetSettings}, {"chat_color", ColourOne<kText>}, {"chat_ct_color", ColourOne<kCt>}, {"chat_t_color", ColourOne<kT>}};
    for (const auto &c : commands) g_engine->pfnAddCommand(const_cast<char *>(c.first), c.second);
}

void chat::WrapEngine(cl_enginefunc_t *list) {
    g_next = *list;
    if (!list->pfnDrawConsoleString || !list->pfnDrawSetTextColor || !list->pfnVGUI2DrawCharacter || !list->pfnFillRGBABlend || !list->pfnGetCvarString) return;
    list->pfnDrawConsoleString = DrawText;
    list->pfnDrawSetTextColor = SetTextColour;
    list->pfnVGUI2DrawCharacter = DrawLetter;
}

void chat::BeforeRedraw(void *surface) {
    g_screen = {};
    g_screen.iSize = sizeof g_screen;
    const bool known = g_engine->pfnGetScreenInfo(&g_screen) && g_screen.iHeight >= 100;
    SetTime();
    g_surface = surface;
    g_look = ReadLook(Now);
    g_lines.clear(); g_ink = {}; g_open = false; g_top = 0;
    g_on = known && surface && !g_look.plain;
}

void chat::AfterRedraw() {
    Close();
    if (!g_on) return;
    g_on = false;
    if (!g_lines.empty()) Draw(static_cast<float>(g_screen.iWidth));
}

void chat::PlaceTyping(int *x, int *y) {
    if (!x || !y || typing.Get() < .5f || g_screen.iHeight < 100) return;
    const Look look = ReadLook(Now);
    const float width = static_cast<float>(g_screen.iWidth);
    Home home = UsualHome(static_cast<float>(g_screen.iHeight));
    if (g_home.y > 0) { home.y = g_home.y; if (g_home.step > 0) home.step = g_home.step; }
    std::vector<Row> none;
    const Spot spot = Typing(look, home, width, g_top > 0 ? g_top : Place(look, home, width, gl2d::Context() ? look.scale : 1, none));
    *x = Whole(spot.x); *y = Whole(spot.y);
}
