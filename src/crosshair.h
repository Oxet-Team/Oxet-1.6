// Custom crosshair: replaces the game's four bars with your own, in the moments the game draws them.
#pragma once
#include "sdk.h"

namespace crosshair {
void SetEngine(const cl_enginefunc_t *engine);
void Register();                                  // adds the console commands
cl_enginefunc_t *WrapEngine(cl_enginefunc_t *engine);   // the engine's functions, with the box drawing passing through here
}
