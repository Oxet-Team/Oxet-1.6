// Stands in for Valve's client file. It places the viewmodel the way the SDK's own view code does.
#include "sdk.h"

#include <cstring>

namespace {
cl_enginefunc_t g_engine;
cvar_t *g_bob;
}
#define EXPORT extern "C" __declspec(dllexport)

EXPORT int Initialize(cl_enginefunc_t *engine, int version) { g_engine = *engine; return version == CLDLL_INTERFACE_VERSION; }
EXPORT void HUD_Init() { g_bob = g_engine.pfnRegisterVariable(const_cast<char *>("cl_bob"), const_cast<char *>("0.01"), 0); }
EXPORT float g_seenBob = -1;
EXPORT void V_CalcRefdef(ref_params_t *p) {
    if (p->paused) return;   // like the real one, it touches nothing while paused
    g_seenBob = g_bob->value;
    cl_entity_t *view = g_engine.GetViewModel();
    for (int i = 0; i < 3; i++) {
        p->vieworg[i] = p->simorg[i] + p->viewheight[i];
        p->viewangles[i] = p->cl_viewangles[i];
        view->origin[i] = p->vieworg[i];
        view->angles[i] = i ? p->cl_viewangles[i] : -p->cl_viewangles[i];
    }
    view->origin[2] -= 1;
    memcpy(view->curstate.origin, view->origin, 12);
    memcpy(view->latched.prevorigin, view->origin, 12);
}
// The HUD: some other boxes, then the crosshair exactly as the real file draws it.
EXPORT int g_spread = 4, g_length = 5, g_night = 0;
EXPORT int HUD_Redraw(float, int) {
    SCREENINFO s{}; s.iSize = sizeof s; g_engine.pfnGetScreenInfo(&s);
    const int cx = s.iWidth / 2, cy = s.iHeight / 2, gap = g_spread, len = g_length;
    auto fill = g_night ? g_engine.pfnFillRGBABlend : g_engine.pfnFillRGBA;
    g_engine.pfnFillRGBA(2, 2, 10, 3, 255, 160, 0, 128);                   // a health bar
    g_engine.pfnFillRGBA(0, cy, s.iWidth, 1, 1, 1, 1, 255);               // a line right across the middle
    g_engine.pfnFillRGBA(cx - gap - len + 1, cy, len, 1, 2, 2, 2, 255);   // the same as a first bar, but nothing follows
    if (len) {
        fill(cx - gap - len + 1, cy, len, 1, 50, 250, 50, 200); fill(cx + gap, cy, len, 1, 50, 250, 50, 200);
        fill(cx, cy - gap - len + 1, 1, len, 50, 250, 50, 200); fill(cx, cy + gap, 1, len, 50, 250, 50, 200);
    }
    g_engine.pfnFillRGBA(2, 40, 10, 3, 255, 160, 0, 128);
    return 1;
}
// The radar as the real file draws it: its picture in the corner, then small boxes for the dots.
EXPORT int g_heard = 0;
EXPORT void DrawRadar(int load) {
    static HSPRITE sprite;
    if (load) {
        sprite = g_engine.pfnSPR_Load("sprites/radar640.spr");
        for (const char *name : {"TeamInfo", "Damage"}) g_engine.pfnHookUserMsg(const_cast<char *>(name), [](const char *, int size, void *) { g_heard += size; return 1; });
        return;
    }
    g_engine.pfnSPR_Set(sprite, 25, 75, 25); g_engine.pfnSPR_DrawAdditive(0, 0, 0, nullptr);
    g_engine.pfnFillRGBA(50, 40, 2, 2, 250, 0, 0, 235);
    g_engine.pfnSPR_Set(sprite + 1, 255, 160, 0); g_engine.pfnSPR_DrawAdditive(0, 9, 9, nullptr);
}
EXPORT int g_triangles = 0;
EXPORT void HUD_DrawNormalTriangles() { g_triangles++; }
EXPORT int g_copied = 0;
EXPORT void HUD_TxferLocalOverrides(entity_state_s *state, const clientdata_s *client) { g_copied += state != nullptr && client != nullptr; }
EXPORT int g_third = 42;
EXPORT int CL_IsThirdPerson() { return g_third; }
EXPORT int g_created = 0;
EXPORT void HUD_CreateEntities() { g_created++; }
// The game starting an animation of the weapon.
EXPORT void PlayAnimation(int sequence, int body) { g_engine.pfnWeaponAnim(sequence, body); }
// Arguments of mixed sizes, to prove the forwarders pass the stack on untouched.
EXPORT void HUD_PostRunCmd(local_state_s *a, local_state_s *b, usercmd_s *c, int d, double e, unsigned f) { *reinterpret_cast<double *>(a) = reinterpret_cast<int>(b) + reinterpret_cast<int>(c) + d + e + f; }
EXPORT float g_flash[3]{};
EXPORT void HUD_StudioEvent(const mstudioevent_s *, const cl_entity_t *entity) { memcpy(g_flash, entity->attachment[0], 12); }

EXPORT float g_projection[16]{};
void(APIENTRY *g_getFloat)(unsigned, float *);
int Draw(int) { if (g_getFloat) g_getFloat(0x0BA7, g_projection); return 7; }
engine_studio_api_t g_api;
EXPORT int g_weapon = -1;
int DrawPlayer(int, entity_state_s *state) { g_weapon = state->weaponmodel; g_api.SetupRenderer(0); return 8; }
r_studio_interface_t g_studio{1, Draw, DrawPlayer};
EXPORT int HUD_GetStudioModelInterface(int, r_studio_interface_t **out, engine_studio_api_t *api) {
    g_api = *api;
    g_getFloat = reinterpret_cast<decltype(g_getFloat)>(GetProcAddress(GetModuleHandleW(L"opengl32.dll"), "glGetFloatv"));
    *out = &g_studio;
    return 1;
}
EXPORT void F(void *list) {
    auto *f = static_cast<cldll_func_t *>(list);
    memset(f, 0, sizeof *f);
    f->pInitFunc = Initialize; f->pHudInitFunc = HUD_Init; f->pCalcRefdef = V_CalcRefdef; f->pCL_IsThirdPerson = CL_IsThirdPerson;
    f->pDrawNormalTriangles = HUD_DrawNormalTriangles; f->pCreateEntities = HUD_CreateEntities; f->pStudioEvent = HUD_StudioEvent; f->pStudioInterface = HUD_GetStudioModelInterface;
}
