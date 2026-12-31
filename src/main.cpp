// The functions Oxet steps into. Everything else goes straight to the original, see original.cpp.
#include "original.h"
#include "body.h"
#include "buymenu.h"
#include "chat.h"
#include "crosshair.h"
#include "damage.h"
#include "effects.h"
#include "hud.h"
#include "inspect.h"
#include "killfeed.h"
#include "messages.h"
#include "options_tab.h"
#include "radar.h"
#include "raytracing.h"
#include "scope.h"
#include "scoreboard.h"
#include "setups.h"
#include "stats.h"
#include "viewmodel.h"
#include "weapon_list.h"

#define OXET_VERSION "0.21.0"

extern "C" const char *OxetVersion() { return OXET_VERSION; }

namespace {
cl_enginefunc_t *g_engine;
}

extern "C" int Oxet_Initialize(cl_enginefunc_t *engine, int version) {
    original::LoadOriginal();
    g_engine = engine;
    viewmodel::SetEngine(engine);
    inspect::SetEngine(engine);
    raytracing::SetEngine(engine);
    body::SetEngine(engine);
    crosshair::SetEngine(engine);
    scope::SetEngine(engine);
    radar::SetEngine(engine);
    hud::SetEngine(engine);
    killfeed::SetEngine(engine);
    chat::SetEngine(engine);
    damage::SetEngine(engine);
    messages::SetEngine(engine);
    weapon_list::SetEngine(engine);
    scoreboard::SetEngine(engine);
    buymenu::SetEngine(engine);
    stats::SetEngine(engine);
    effects::SetEngine(engine);
    setups::SetEngine(engine);
    options_tab::SetEngine(engine);
    cl_enginefunc_t *list = crosshair::WrapEngine(engine);
    radar::WrapEngine(list);
    hud::WrapEngine(list);
    killfeed::WrapEngine(list);
    chat::WrapEngine(list);
    damage::WrapEngine(list);
    messages::WrapEngine(list);
    weapon_list::WrapEngine(list);
    scoreboard::WrapEngine(list);
    effects::WrapEngine(list);
    scope::WrapEngine(list);
    buymenu::WrapEngine(list);
    inspect::WrapEngine(list);
    const int ok = original::Initialize(list, version);
    effects::HookSmoke();
    return ok;
}

extern "C" void Oxet_HUD_Init() {
    original::LoadOriginal();
    original::HudInit();
    viewmodel::Register();
    inspect::Register();
    raytracing::Register();
    body::Register();
    crosshair::Register();
    scope::Register();
    radar::Register();
    hud::Register();
    killfeed::Register();
    chat::Register();
    damage::Register();
    messages::Register();
    weapon_list::Register();
    scoreboard::Register();
    scoreboard::Hook();
    buymenu::Register();
    stats::Register();
    effects::Register();
    setups::Register();
    options_tab::Start();
    g_engine->pfnConsolePrint("Oxet 1.6 version " OXET_VERSION " loaded. Its settings are in Options, under Oxet. Or type oxet_help to see its commands.\n");
}

extern "C" void Oxet_V_CalcRefdef(ref_params_t *params) {
    effects::ColourFlash();
    inspect::Frame(params->intermission != 0);
    viewmodel::CalcRefdef(params);
    body::CalcRefdef(params);
    radar::CalcRefdef(params);
}

extern "C" int Oxet_HUD_Redraw(float time, int intermission) {
    original::LoadOriginal();
    hud::BeforeRedraw();
    killfeed::BeforeRedraw();
    chat::BeforeRedraw(scope::Surface());
    damage::BeforeRedraw();
    messages::BeforeRedraw(scope::Surface());
    weapon_list::BeforeRedraw();
    scope::BeforeRedraw(scope::Surface());
    const int answer = original::Redraw ? original::Redraw(time, intermission) : 0;
    scope::AfterRedraw();
    damage::AfterRedraw();
    hud::AfterRedraw();
    killfeed::AfterRedraw();
    chat::AfterRedraw();
    messages::AfterRedraw();
    weapon_list::AfterRedraw(intermission != 0);
    stats::AfterRedraw();
    buymenu::AfterRedraw(intermission);
    scoreboard::AfterRedraw();
    return answer;
}

// What the server says about you. Only looked at, to know when you are spectating or looking through a scope.
extern "C" void Oxet_HUD_TxferLocalOverrides(entity_state_s *state, const clientdata_s *client) {
    original::LoadOriginal();
    if (original::TxferLocalOverrides) original::TxferLocalOverrides(state, client);
    if (!client) return;
    stats::SetSpectating(client->iuser1 != 0);
    inspect::SetPlayer(client->iuser1 != 0, client->fov);
}

// Every frame the engine tells the game which weapons you have.
extern "C" int Oxet_HUD_UpdateClientData(client_data_t *data, float time) {
    original::LoadOriginal();
    if (data) weapon_list::SetWeapons(data->iWeaponBits);
    return original::UpdateClientData ? original::UpdateClientData(data, time) : 0;
}

// The engine asks where the line you type in goes.
extern "C" void Oxet_HUD_ChatInputPosition(int *x, int *y) {
    original::LoadOriginal();
    if (original::ChatInputPosition) original::ChatInputPosition(x, y);
    chat::PlaceTyping(x, y);
}

// Every key and mouse button comes by here before the game acts on it.
extern "C" int Oxet_HUD_Key_Event(int down, int key, const char *binding) {
    original::LoadOriginal();
    if (buymenu::KeyEvent(down, key)) return 0;
    return original::KeyEvent ? original::KeyEvent(down, key, binding) : 1;
}

extern "C" void Oxet_CL_CreateMove(float frametime, usercmd_s *command, int active) {
    original::LoadOriginal();
    buymenu::BeforeMove(active);
    if (original::CreateMove) original::CreateMove(frametime, command, active);
    buymenu::AfterMove(command);
}

extern "C" void Oxet_HUD_Shutdown() {
    options_tab::Stop();
    effects::UnhookSmoke();
    scoreboard::Unhook();
    original::LoadOriginal();
    if (original::HudShutdown) original::HudShutdown();
}

extern "C" void Oxet_HUD_CreateEntities() {
    original::LoadOriginal();
    if (original::CreateEntities) original::CreateEntities();
    body::CreateEntities();
}

// The map and the solid models are on screen now. Smoke and glass come after, so they stay on top.
extern "C" void Oxet_HUD_DrawNormalTriangles() {
    original::LoadOriginal();
    if (original::DrawNormalTriangles) original::DrawNormalTriangles();
    raytracing::Draw();
}

extern "C" void Oxet_HUD_StudioEvent(const mstudioevent_s *event, const cl_entity_t *entity) { viewmodel::StudioEvent(event, entity); }

extern "C" int Oxet_HUD_GetStudioModelInterface(int version, r_studio_interface_t **interface_, engine_studio_api_t *studio) {
    original::LoadOriginal();
    const int ok = original::StudioInterface ? original::StudioInterface(version, interface_, body::WrapStudio(studio)) : 0;
    if (ok) {
        viewmodel::HookStudio(interface_, studio);
        inspect::SetStudio(studio);
        body::HookStudio(interface_);
    }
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
    f->pHudRedrawFunc = Oxet_HUD_Redraw;
    f->pCalcRefdef = Oxet_V_CalcRefdef;
    f->pDrawNormalTriangles = Oxet_HUD_DrawNormalTriangles;
    f->pCreateEntities = Oxet_HUD_CreateEntities;
    f->pShutdown = Oxet_HUD_Shutdown;
    f->pKeyEvent = Oxet_HUD_Key_Event;
    f->pCL_CreateMove = Oxet_CL_CreateMove;
    f->pChatInputPosition = Oxet_HUD_ChatInputPosition;
    f->pHudUpdateClientDataFunc = Oxet_HUD_UpdateClientData;
    f->pTxferLocalOverrides = Oxet_HUD_TxferLocalOverrides;
    f->pStudioEvent = Oxet_HUD_StudioEvent;
    f->pStudioInterface = Oxet_HUD_GetStudioModelInterface;
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(self);
    return TRUE;
}
