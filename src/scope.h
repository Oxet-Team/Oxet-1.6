// The crosshair inside a sniper rifle's scope: the game's four thin black lines, the way you want them.
// Only the lines. The black around the scope stays the game's own, so nobody sees more than other players.
#pragma once
#include "sdk.h"

#include <functional>
#include <vector>

namespace scope {
void SetEngine(const cl_enginefunc_t *engine);
void Register();                    // adds the console commands
void *Surface();                    // what the game draws its scope with, or nothing if this engine has none
void BeforeRedraw(void *surface);
void AfterRedraw();

using Value = std::function<float(const char *setting)>;
using Fill = std::function<void(int x, int y, int w, int h, int r, int g, int b, int a)>;
int Radius(int height);             // how far the game's scope reaches from the middle of the screen
void Paint(const Value &value, int width, int height, const Fill &fill);   // the lines on a screen of that size. Its example uses this too
const std::vector<const char *> &SettingNames();
}
