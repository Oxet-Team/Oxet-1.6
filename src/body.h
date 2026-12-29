// Your own torso, legs and feet when you look down in first person.
#pragma once
#include "sdk.h"

namespace body {
void SetEngine(const cl_enginefunc_t *engine);
void Register();                                       // adds the console commands
void CalcRefdef(const ref_params_t *params);           // call after the original has placed the camera
void CreateEntities();                                 // asks the game to draw the local player too
engine_studio_api_t *WrapStudio(engine_studio_api_t *studio);   // what the original gets instead of the engine's own list
void HookStudio(r_studio_interface_t **interface_);
}
