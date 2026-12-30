// The chat: moved, resized and coloured. It only changes what the game itself puts on the screen,
// so messages the game hides from you, such as those of dead players, stay hidden.
#pragma once
#include "hud_look.h"
#include "sdk.h"

#include <functional>
#include <string>
#include <vector>

namespace chat {
void SetEngine(const cl_enginefunc_t *engine);
void Register();                          // adds the console commands
void WrapEngine(cl_enginefunc_t *list);   // the list the original file draws with. After the killfeed's
void BeforeRedraw(void *surface);         // the surface knows how big letters are, see scope::Surface
void AfterRedraw();
void PlaceTyping(int *x, int *y);         // where the line you type in goes, once the game has said where it wants it

using hud::Colour;
using Value = std::function<float(const char *setting)>;
struct Look {
    float x, y, scale, background;        // x, y and background from 0 to 1
    bool typing;                          // the line you type in sits above the messages
    Colour text, ct, t;
    bool plain;                           // the messages are as in the game
};
Look ReadLook(const Value &value);        // the look those settings give
const std::vector<const char *> &SettingNames();

// Both the real one and its example in the Oxet tab use these, so they always match.
constexpr int kLines = 5;                 // the game never shows more
struct Home { float x, y, step; };        // where the game has it: the first line, and from one line to the next
Home UsualHome(float height);             // for when the game has not shown any yet
struct Bit { std::wstring text; Colour colour; float wide = 0, x = 0; };   // x counts from the start of its row
struct Row { std::vector<Bit> bits; float wide = 0, x = 0, y = 0; };
using Measure = std::function<float(const std::wstring &text)>;
float Room(const Home &home, float width);   // how wide a row can be
std::vector<Row> Wrap(const std::vector<Row> &rows, float room, const Measure &measure);   // breaks rows that are too wide
float Place(const Look &look, const Home &home, float width, float scale, std::vector<Row> &rows);   // fills in x and y, answers where the first one is
struct Spot { float x, y; };
Spot Typing(const Look &look, const Home &home, float width, float top);
using Fill = std::function<void(int x, int y, int w, int h, int r, int g, int b, int a)>;
void Plates(const Look &look, const Home &home, const std::vector<Row> &rows, float scale, const Fill &fill);   // what goes behind the rows
std::string Utf8(const std::wstring &text);
}
