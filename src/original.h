// The game's own client file, renamed to client_orig.dll and loaded from beside ours.
#pragma once
#include "sdk.h"

namespace original {
extern "C" void __cdecl LoadOriginal();   // safe to call as often as you like

using FFn = void (*)(void *);
using InitializeFn = int (*)(cl_enginefunc_t *, int);
using HudInitFn = void (*)();
using RedrawFn = int (*)(float, int);
using CalcRefdefFn = void (*)(ref_params_t *);
using StudioEventFn = void (*)(const mstudioevent_s *, const cl_entity_t *);
using StudioInterfaceFn = int (*)(int, r_studio_interface_t **, engine_studio_api_t *);

extern FFn F;
extern InitializeFn Initialize;
extern HudInitFn HudInit;
extern RedrawFn Redraw;
extern CalcRefdefFn CalcRefdef;
extern StudioEventFn StudioEvent;
extern StudioInterfaceFn StudioInterface;
extern HudInitFn DrawNormalTriangles;
extern HudInitFn CreateEntities;
extern HudInitFn HudShutdown;
extern void (*TxferLocalOverrides)(entity_state_s *, const clientdata_s *);
extern int (*UpdateClientData)(client_data_t *, float);
extern int (*IsThirdPerson)();
extern void (*ChatInputPosition)(int *, int *);
extern int (*KeyEvent)(int, int, const char *);
extern void (*CreateMove)(float, usercmd_s *, int);
}
