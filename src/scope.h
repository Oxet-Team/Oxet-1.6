// The crosshair inside a sniper rifle's scope. The game has two there: four thin lines, and a picture of a cross with a red dot.
// With scope_style 1 both make way for yours.
// Only the crosshair. The black around the scope stays the game's own, so nobody sees more than other players.
#pragma once
#include "sdk.h"

#include <functional>
#include <vector>

namespace scope {
void SetEngine(const cl_enginefunc_t *engine);
void Register();                    // adds the console commands
void WrapEngine(cl_enginefunc_t *list);   // lets the old picture pass through here
void *Surface();                    // what the game draws its scope with, or nothing if this engine has none
void BeforeRedraw(void *surface);
void AfterRedraw();

using Value = std::function<float(const char *setting)>;
using Fill = std::function<void(int x, int y, int w, int h, int r, int g, int b, int a)>;
int Radius(int height);             // how far the game's scope reaches from the middle of the screen
void Paint(const Value &value, int width, int height, const Fill &fill);   // the lines on a screen of that size. Its example uses this too
const std::vector<const char *> &SettingNames();
}
