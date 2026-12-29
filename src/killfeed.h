// The killfeed: the lines in the corner that say who killed whom. Moved, resized, coloured, and with a box around your own kills.
#pragma once
#include "hud_look.h"
#include "sdk.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace killfeed {
void SetEngine(const cl_enginefunc_t *engine);
void Register();                          // adds the console commands
void WrapEngine(cl_enginefunc_t *list);   // the list the original file draws with. After the HUD's
void BeforeRedraw();
void AfterRedraw();

using hud::Colour;
using Value = std::function<float(const char *setting)>;
struct Look {
    float x, y, scale, background;        // x, y and background from 0 to 1
    bool mine;                            // a box around your own kills
    Colour ct, t, icon, me;
    bool plain;                           // everything as in the game
};
Look ReadLook(const Value &value);        // the look those settings give
const std::vector<const char *> &SettingNames();

// Both the real one and its example in the Oxet tab use these, so they always match.
constexpr int kLines = 4;                 // the game never shows more
struct Home { float top, side, step; };   // where the game has it: pixels from the top and the side, and from one line to the next
struct Line { float wide, tall; bool mine; float x = 0, y = 0; };
void Place(const Look &look, const Home &home, float width, float height, float scale, std::vector<Line> &lines);   // fills in x and y
using Fill = std::function<void(int x, int y, int w, int h, int r, int g, int b, int a)>;
void Plates(const Look &look, const Home &home, const std::vector<Line> &lines, float scale, const Fill &fill);   // what goes behind the lines

struct Words { int width = 0, height = 0; std::vector<uint8_t> ink; };   // how solid each pixel is
Words Write(const std::string &text, int tall);   // in the letters the game uses for names
}
