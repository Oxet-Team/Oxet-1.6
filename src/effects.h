// Smoke grenades and flashbangs in another colour. Only the colour: how thick the smoke is, how strong the flash is
// and how long both last always stay exactly the game's own.
#pragma once
#include "sdk.h"

namespace effects {
void SetEngine(const cl_enginefunc_t *engine);
void Register();        // adds the console commands
void HookSmoke();       // once the original file has loaded the game's particle library
void UnhookSmoke();
void ColourFlash();     // every frame, before anything is drawn
}
