// Custom crosshair: replaces the game's four bars with your own, in the moments the game draws them.
#pragma once
#include "sdk.h"

#include <functional>

namespace crosshair {
void SetEngine(const cl_enginefunc_t *engine);
void Register();                                  // adds the console commands

// What a crosshair looks like. Starts out the same as the game's own.
struct Look {
    int size = 5, gap = 4, thickness = 1, outline = 0;
    bool dot = false, noTop = false;
    int red = 50, green = 250, blue = 50, alpha = 255;
    bool spreads = true;   // moves out together with the game's own
};
using Fill = std::function<void(int x, int y, int w, int h, int r, int g, int b, int a)>;
// centre is the pixel the game itself aims with. gameGap is how far out its own bars are right now.
void Paint(const Look &look, int centreX, int centreY, int gameGap, const Fill &fill);

cl_enginefunc_t *WrapEngine(cl_enginefunc_t *engine);   // the engine's functions, with the box drawing passing through here
}
