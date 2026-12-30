// The example pictures in the Oxet tab. Draws them in memory, so it knows nothing about the menu or OpenGL.
#pragma once
#include "sdk.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace preview {
enum class Kind { Crosshair, Viewmodel, Radar, Hud, Effects, Killfeed, Stats, Chat, BuyMenu };
constexpr int kWide = 512, kTall = 256;   // sizes every graphics card can take
struct Picture { std::vector<uint8_t> pixels; };   // RGBA, kWide by kTall. The example is in its top left corner
using Value = std::function<float(const char *setting)>;   // what the player has chosen in the tab, saved or not

void SetEngine(const cl_enginefunc_t *engine);
// Draws the example again if something changed. The screen's size is there so shapes and places are right.
void Draw(Kind kind, int width, int height, int screenWidth, int screenHeight, const Value &value, double seconds, Picture &out);
void Forget();   // gives back the memory of the files it read
}
