// Map radar: draws the real map where the game would draw its green radar, in the moments the game draws it.
#pragma once
#include "sdk.h"

namespace radar {
void SetEngine(const cl_enginefunc_t *engine);
void Register();                          // adds the console commands
void WrapEngine(cl_enginefunc_t *list);   // changes the list the original is about to get
void CalcRefdef(const ref_params_t *params);
}
