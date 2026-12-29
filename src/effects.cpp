#include "effects.h"
#include "setting.h"
#include "screenfade.h"

#include <algorithm>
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
// The game makes smoke out of puffs, drawn by its particle library. Each puff knows what it is called and which shade of grey
// it has, and the library has one function that draws a puff. Oxet steps in there and only swaps the colour while it draws.
// The places come from Valve's own description of a puff, in pman_triangleffect.h and particleman.h of the SDK.
constexpr int kDrawPuff = 11, kColour = 0xB0, kName = 0xC8;
void **g_table;                       // the library's list of functions
using DrawPuff = void(__thiscall *)(void *library, void *puff);
DrawPuff g_draw;

void __fastcall OnDraw(void *library, void *, BYTE *puff) {
    auto *colour = reinterpret_cast<float *>(puff + kColour);
    const float grey = colour[0];
    const Setting *const to[] = {&smokeRed, &smokeGreen, &smokeBlue};
    const bool normal = std::all_of(std::begin(to), std::end(to), [](const Setting *s) { return s->Get() == s->Normal(); });
    // The game gives every puff its own grey, from 155 to 175. The new colour gets the same small differences.
    if (normal || strncmp(reinterpret_cast<const char *>(puff + kName), "particle_smokegren", 32) || !(grey >= 1 && grey <= 255) || colour[1] != grey || colour[2] != grey) { g_draw(library, puff); return; }
    const float shade = grey / smokeRed.Normal();
    for (int i = 0; i < 3; i++) colour[i] = std::clamp(to[i]->Get() * shade, .01f, 255.f);
    g_draw(library, puff);
    for (int i = 0; i < 3; i++) colour[i] = grey;
}

bool PutInTable(void *function) {
    DWORD old;
    if (!VirtualProtect(g_table + kDrawPuff, sizeof(void *), PAGE_READWRITE, &old)) return false;
    g_table[kDrawPuff] = function;
    VirtualProtect(g_table + kDrawPuff, sizeof(void *), old, &old);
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

void effects::HookSmoke() {
    const HMODULE library = GetModuleHandleW(L"particleman.dll");
    if (g_table || !library) return;
    using Create = void *(*)(const char *, int *);
    const auto create = reinterpret_cast<Create>(GetProcAddress(library, "CreateInterface"));
    void **const particles = create ? static_cast<void **>(create("create_particleman", nullptr)) : nullptr;
    if (!particles) return;
    g_table = static_cast<void **>(*particles);
    g_draw = reinterpret_cast<DrawPuff>(g_table[kDrawPuff]);
    if (!PutInTable(reinterpret_cast<void *>(OnDraw))) g_table = nullptr;
}

void effects::UnhookSmoke() {
    if (g_table && GetModuleHandleW(L"particleman.dll") && g_table[kDrawPuff] == reinterpret_cast<void *>(OnDraw)) PutInTable(reinterpret_cast<void *>(g_draw));
    g_table = nullptr;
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
