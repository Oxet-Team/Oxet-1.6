#include "effects.h"
#include "setting.h"
#include "screenfade.h"
#include "event_args.h"
#include "r_efx.h"

#include <algorithm>
#include <vector>
#undef clamp   // the SDK has a macro with this name

namespace {
const cl_enginefunc_t *g_engine;

Setting smokeRed{"smoke_red", "165", 0, 255, "colour of smoke grenades"};
Setting smokeGreen{"smoke_green", "165", 0, 255, "colour of smoke grenades"};
Setting smokeBlue{"smoke_blue", "165", 0, 255, "colour of smoke grenades"};
Setting flashRed{"flash_red", "255", 0, 255, "colour of flashbangs"};
Setting flashGreen{"flash_green", "255", 0, 255, "colour of flashbangs"};
Setting flashBlue{"flash_blue", "255", 0, 255, "colour of flashbangs"};
Setting *const kAll[] = {&smokeRed, &smokeGreen, &smokeBlue, &flashRed, &flashGreen, &flashBlue};

// ---------- smoke ----------
// A smoke grenade has two parts, and the server starts both with the same event: the big cloud, made of puffs from the game's
// particle library, and the thin stream out of the grenade, made of the engine's own temporary sprites. Oxet runs along with
// that event. It gives the sprites their colour, and remembers what kind of puff the game makes for the cloud: only smoke
// grenades use that kind. The library has one function that draws a puff, and there Oxet swaps the colour while it draws.
// The place of the colour comes from Valve's own description of a puff, in pman_triangleffect.h and particleman.h of the SDK.
constexpr int kNewPuff = 8, kDrawPuff = 11, kColour = 0xB0;
void **g_table;                       // the library's list of functions
using NewPuff = void *(__thiscall *)(void *library, int size);
using DrawPuff = void(__thiscall *)(void *library, void *puff);
NewPuff g_new;
DrawPuff g_draw;
void *g_lastPuff, *g_smokeKind;       // a kind of puff is known by its own list of functions, which is the first thing in it

cl_enginefunc_t g_next;
efx_api_t g_temporary;                // only the original sees this one
void (*g_smokeEvent)(event_args_s *);
bool g_inSmoke;
std::vector<TEMPENTITY *> g_stream;

bool Normal() { return smokeRed.Get() == smokeRed.Normal() && smokeGreen.Get() == smokeGreen.Normal() && smokeBlue.Get() == smokeBlue.Normal(); }
// The game gives everything its own grey, from 155 to 175. The new colour gets the same small differences.
float Coloured(const Setting &to, float grey) { return std::clamp(to.Get() * grey / smokeRed.Normal(), .01f, 255.f); }

void *__fastcall OnNew(void *library, void *, int size) {
    void *const puff = g_new(library, size);
    if (g_inSmoke && puff) g_lastPuff = puff;
    return puff;
}

void __fastcall OnDraw(void *library, void *, BYTE *puff) {
    auto *colour = reinterpret_cast<float *>(puff + kColour);
    const float grey = colour[0];
    if (!g_smokeKind || *reinterpret_cast<void **>(puff) != g_smokeKind || Normal() || !(grey >= 1 && grey <= 255) || colour[1] != grey || colour[2] != grey) { g_draw(library, puff); return; }
    colour[0] = Coloured(smokeRed, grey); colour[1] = Coloured(smokeGreen, grey); colour[2] = Coloured(smokeBlue, grey);
    g_draw(library, puff);
    colour[0] = colour[1] = colour[2] = grey;
}

TEMPENTITY *NewSprite(float *place, int sprite, float speed) {
    TEMPENTITY *const made = g_next.pEfxAPI->R_DefaultSprite(place, sprite, speed);
    if (g_inSmoke && made) g_stream.push_back(made);
    return made;
}

void OnSmoke(event_args_s *args) {
    g_lastPuff = nullptr; g_stream.clear();
    g_inSmoke = true; g_smokeEvent(args); g_inSmoke = false;
    if (g_lastPuff) g_smokeKind = *static_cast<void **>(g_lastPuff);
    if (Normal()) return;
    for (TEMPENTITY *t : g_stream) {
        color24 &c = t->entity.curstate.rendercolor;
        const byte grey = c.r;
        if (!grey || c.g != grey || c.b != grey) continue;
        c.r = static_cast<byte>(Coloured(smokeRed, grey)); c.g = static_cast<byte>(Coloured(smokeGreen, grey)); c.b = static_cast<byte>(Coloured(smokeBlue, grey));
    }
}

void HookEvent(char *name, void (*function)(event_args_s *)) {
    if (function && !strcmp(name, "events/createsmoke.sc")) { g_smokeEvent = function; function = OnSmoke; }
    g_next.pfnHookEvent(name, function);
}

bool PutInTable(int place, void *function) {
    DWORD old;
    if (!VirtualProtect(g_table + place, sizeof(void *), PAGE_READWRITE, &old)) return false;
    g_table[place] = function;
    VirtualProtect(g_table + place, sizeof(void *), old, &old);
    return true;
}

// ---------- console ----------
void ShowSettings() {
    g_engine->pfnConsolePrint("\nColours of smoke grenades and flashbangs. How thick, strong and long they are never changes.\n\n");
    for (const Setting *s : kAll) s->Print(g_engine);
    g_engine->pfnConsolePrint("\n  smoke_color          for example: smoke_color 90 60 160\n  flash_color          for example: flash_color 0 0 0\n  effects_reset        puts both back to normal\n\n");
}
void ResetSettings() {
    for (const Setting *s : kAll) s->Reset(g_engine);
    g_engine->pfnConsolePrint("Smoke and flash back to the game's own colours.\n");
}
void ColourSmokeCommand() { SetColour(g_engine, "smoke_color", smokeRed, smokeGreen, smokeBlue); }
void ColourFlashCommand() { SetColour(g_engine, "flash_color", flashRed, flashGreen, flashBlue); }
}

void effects::SetEngine(const cl_enginefunc_t *engine) { g_engine = engine; }

void effects::Register() {
    for (Setting *s : kAll) s->Register(g_engine);
    const std::pair<const char *, void (*)()> commands[] = {{"effects_help", ShowSettings}, {"effects_reset", ResetSettings}, {"smoke_color", ColourSmokeCommand}, {"flash_color", ColourFlashCommand}};
    for (const auto &c : commands) g_engine->pfnAddCommand(const_cast<char *>(c.first), c.second);
}

void effects::WrapEngine(cl_enginefunc_t *list) {
    g_next = *list;
    if (!list->pfnHookEvent || !list->pEfxAPI) return;
    g_temporary = *list->pEfxAPI;
    g_temporary.R_DefaultSprite = NewSprite;
    list->pEfxAPI = &g_temporary;
    list->pfnHookEvent = HookEvent;
}

void effects::HookSmoke() {
    const HMODULE library = GetModuleHandleW(L"particleman.dll");
    if (g_table || !library) return;
    using Create = void *(*)(const char *, int *);
    const auto create = reinterpret_cast<Create>(GetProcAddress(library, "CreateInterface"));
    void **const particles = create ? static_cast<void **>(create("create_particleman", nullptr)) : nullptr;
    if (!particles) return;
    g_table = static_cast<void **>(*particles);
    g_new = reinterpret_cast<NewPuff>(g_table[kNewPuff]);
    g_draw = reinterpret_cast<DrawPuff>(g_table[kDrawPuff]);
    if (!PutInTable(kNewPuff, reinterpret_cast<void *>(OnNew)) || !PutInTable(kDrawPuff, reinterpret_cast<void *>(OnDraw))) UnhookSmoke();
}

void effects::UnhookSmoke() {
    if (g_table && GetModuleHandleW(L"particleman.dll")) {
        if (g_table[kNewPuff] == reinterpret_cast<void *>(OnNew)) PutInTable(kNewPuff, reinterpret_cast<void *>(g_new));
        if (g_table[kDrawPuff] == reinterpret_cast<void *>(OnDraw)) PutInTable(kDrawPuff, reinterpret_cast<void *>(g_draw));
    }
    g_table = nullptr; g_smokeKind = nullptr;
}

// A flashbang is a plain white that the server tells the engine to fade out over the whole screen.
void effects::ColourFlash() {
    if (!g_engine->pfnGetScreenFade || !g_engine->pfnSetScreenFade) return;
    const byte to[] = {static_cast<byte>(flashRed.Get()), static_cast<byte>(flashGreen.Get()), static_cast<byte>(flashBlue.Get())};
    if (to[0] == 255 && to[1] == 255 && to[2] == 255) return;
    constexpr int kModulate = 2;   // darkens the picture instead of covering it, so that is not a flash
    screenfade_t fade{};
    g_engine->pfnGetScreenFade(&fade);
    if (!fade.fadealpha || fade.fader != 255 || fade.fadeg != 255 || fade.fadeb != 255 || fade.fadeFlags & kModulate) return;
    fade.fader = to[0]; fade.fadeg = to[1]; fade.fadeb = to[2];
    g_engine->pfnSetScreenFade(&fade);
}
