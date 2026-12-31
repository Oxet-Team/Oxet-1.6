// Inspect: a key that plays the inspect animation of the weapon skin you are holding, only on your own screen.
#pragma once
#include "sdk.h"

namespace inspect {
void SetEngine(const cl_enginefunc_t *engine);
void Register();                                   // adds the console command
void WrapEngine(cl_enginefunc_t *list);            // the game's idle animation waits until the inspect is over
void SetStudio(const engine_studio_api_t *studio);
void SetPlayer(bool spectating, float fov);        // what the server last said about you
void Frame(bool intermission);                     // once for every picture, before the weapon is drawn
}
