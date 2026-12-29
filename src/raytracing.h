// Ray traced sun shadows, corner shading and reflections, drawn over the finished map.
#pragma once
#include "sdk.h"

namespace raytracing {
void SetEngine(const cl_enginefunc_t *engine);
void Register();   // adds the console commands
void Draw();       // call once the map and the solid models are drawn, before smoke and glass
}
