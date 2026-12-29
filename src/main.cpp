// The functions Oxet steps into. Everything else goes straight to the original, see original.cpp.
#include "original.h"
#include "raytracing.h"
#include "viewmodel.h"

#define OXET_VERSION "0.2.0-zaki"

extern "C" const char *OxetVersion() { return OXET_VERSION; }

namespace {
cl_enginefunc_t *g_engine;
}

extern "C" int Oxet_Initialize(cl_enginefunc_t *engine, int version) {
    original::LoadOriginal();
    g_engine = engine;
    viewmodel::SetEngine(engine);
    raytracing::SetEngine(engine);
    return original::Initialize(engine, version);
}

extern "C" void Oxet_HUD_Init() {
    original::LoadOriginal();
    original::HudInit();
    viewmodel::Register();
    raytracing::Register();
    g_engine->pfnConsolePrint("Oxet 1.6 version " OXET_VERSION " loaded. Type viewmodel_help or rt_help to see its commands.\n");
}

extern "C" void Oxet_V_CalcRefdef(ref_params_t *params) { viewmodel::CalcRefdef(params); }

// The map and the solid models are on screen now. Smoke and glass come after, so they stay on top.
extern "C" void Oxet_HUD_DrawNormalTriangles() {
    original::LoadOriginal();
    if (original::DrawNormalTriangles) original::DrawNormalTriangles();
    raytracing::Draw();
}

extern "C" void Oxet_HUD_StudioEvent(const mstudioevent_s *event, const cl_entity_t *entity) { viewmodel::StudioEvent(event, entity); }

extern "C" int Oxet_HUD_GetStudioModelInterface(int version, r_studio_interface_t **interface_, engine_studio_api_t *studio) {
    original::LoadOriginal();
    const int ok = original::StudioInterface ? original::StudioInterface(version, interface_, studio) : 0;
    if (ok) viewmodel::HookStudio(interface_, studio);
    return ok;
}

// Newer versions of the game ask for every function at once through F. Let the original fill in the list, then add ours.
extern "C" void Oxet_F(void *list) {
    original::LoadOriginal();
    if (!original::F) return;
    original::F(list);
    auto *f = static_cast<cldll_func_t *>(list);
    f->pInitFunc = Oxet_Initialize;
    f->pHudInitFunc = Oxet_HUD_Init;
    f->pCalcRefdef = Oxet_V_CalcRefdef;
    f->pDrawNormalTriangles = Oxet_HUD_DrawNormalTriangles;
    f->pStudioEvent = Oxet_HUD_StudioEvent;
    f->pStudioInterface = Oxet_HUD_GetStudioModelInterface;
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(self);
    return TRUE;
}
