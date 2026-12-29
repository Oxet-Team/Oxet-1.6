// The Oxet tab in the game's own Options window.
#pragma once
#include "sdk.h"

namespace options_tab {
void SetEngine(const cl_enginefunc_t *engine);
void Start();   // watches for the Options window and adds the tab when it opens
void Look();    // one look now, instead of waiting for the next one
void Stop();    // before the client file is unloaded
}
