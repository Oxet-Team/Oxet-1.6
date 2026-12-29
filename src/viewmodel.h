// Viewmodel position: console commands that move, resize and steady the weapon on screen.
#pragma once
#include "sdk.h"

namespace viewmodel {
void SetEngine(const cl_enginefunc_t *engine);
void Register();                                        // adds the console commands
void CalcRefdef(ref_params_t *params);                  // runs the original, then moves the viewmodel
void StudioEvent(const mstudioevent_s *event, const cl_entity_t *entity);
void HookStudio(r_studio_interface_t **interface_, const engine_studio_api_t *studio);
}
