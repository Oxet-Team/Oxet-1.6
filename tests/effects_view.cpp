// Draws smoke puffs with the game's own particle library and checks that Oxet changes their colour and nothing else. Also checks the flash.
//   effects_view "C:\\Program Files (x86)\\Steam\\steamapps\\common\\Half-Life"
#include "effects.h"
#include "setting.h"
#include "screenfade.h"
#include "triangleapi.h"
#include "event_args.h"
#include "r_efx.h"

#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace {
// The start of a puff the way the SDK describes it (pman_triangleffect.h), with plain types.
struct Puff {
    void **table;
    int renderFlags; float nextCheck; bool visible; int collision; float distance;
    float size, scaleSpeed, contractSpeed, stretchX, stretchY, brightness, fadeSpeed, created, dies, gravity, laterGravity, damping, dampingTime;
    int framerate, frames, frame, mode;
    float origin[3], angles[3], turning[3], velocity[3], corners[9], colour[3], mass;
    model_s *texture;
    float bounce;
    char name[32];
    char rest[64];
};
int g_checks, g_failed;
void Check(bool ok, const std::string &what) { g_checks++; if (!ok) { g_failed++; printf("FAILED  %s\n", what.c_str()); } }
std::map<std::string, cvar_t> g_vars;
std::map<std::string, void (*)()> g_commands;
std::vector<std::string> g_typed;
std::vector<float> g_said;   // every number the library hands to the engine, in order
screenfade_t g_fade;
template <class... A> void Nothing(A...) {}
void *g_smokeTable[16], *g_dustTable[16];   // what makes one kind of puff different from another
void **g_particles;
std::map<std::string, void (*)(event_args_s *)> g_events;
}

int main(int argc, char **argv) {
    if (argc < 2) { puts("effects_view <Half-Life folder>"); return 2; }
    HMODULE library = LoadLibraryA((std::string(argv[1]) + "\\valve\\cl_dlls\\particleman.dll").c_str());
    if (!library) { printf("particleman.dll did not load, error %lu\n", GetLastError()); return 1; }

    static cl_enginefunc_t engine;
    for (void **p = reinterpret_cast<void **>(&engine), **end = p + sizeof engine / 4; p < end; p++) *p = reinterpret_cast<void *>(+[] { return 0; });
    static triangleapi_t draw;
    draw.RenderMode = [](int m) { g_said.push_back(float(m)); }; draw.Begin = [](int) {}; draw.End = [] {};
    draw.Color4f = [](float r, float g, float b, float a) { g_said.insert(g_said.end(), {r * 255, g * 255, b * 255, a * 255}); };
    draw.TexCoord2f = [](float, float) {}; draw.Vertex3fv = [](float *v) { g_said.insert(g_said.end(), v, v + 3); };
    draw.CullFace = [](TRICULLSTYLE) {}; draw.SpriteTexture = [](model_s *, int f) { g_said.push_back(float(f)); return 1; }; draw.LightAtPoint = [](float *, float *v) { v[0] = v[1] = v[2] = 120; };
    engine.pTriAPI = &draw;
    engine.GetClientTime = [] { return 5.f; };
    engine.pfnAngleVectors = [](const float *, float *f, float *r, float *u) { f[0] = r[1] = u[2] = 1; f[1] = f[2] = r[0] = r[2] = u[0] = u[1] = 0; };
    engine.pfnRegisterVariable = [](char *n, char *v, int) { g_vars[n].value = static_cast<float>(atof(v)); return &g_vars[n]; };
    engine.Cvar_SetValue = [](char *n, float v) { g_vars[n].value = v; };
    engine.pfnAddCommand = reinterpret_cast<decltype(engine.pfnAddCommand)>(+[](char *n, void (*f)()) { g_commands[n] = f; return 1; });
    engine.Cmd_Argc = [] { return static_cast<int>(g_typed.size()); }; engine.Cmd_Argv = [](int i) { return const_cast<char *>(g_typed.at(i).c_str()); };
    engine.pfnConsolePrint = [](const char *t) { fputs(t, stdout); };
    engine.pfnGetScreenFade = [](screenfade_s *f) { *f = g_fade; }; engine.pfnSetScreenFade = [](screenfade_s *f) { g_fade = *f; };
    static efx_api_t temporary; engine.pEfxAPI = &temporary;
    engine.pfnHookEvent = [](char *n, void (*f)(event_args_s *)) { g_events[n] = f; };
    effects::SetEngine(&engine); effects::Register();
    static cl_enginefunc_t list; list = engine; effects::WrapEngine(&list);

    void **particles = static_cast<void **>(reinterpret_cast<void *(*)(const char *, int *)>(GetProcAddress(library, "CreateInterface"))("create_particleman", nullptr));
    void **table = static_cast<void **>(*particles);
    reinterpret_cast<void(__thiscall *)(void *, cl_enginefunc_t *)>(table[1])(particles, &engine);
    g_particles = particles;
    static_assert(offsetof(Puff, colour) == 0xB0 && offsetof(Puff, name) == 0xC8);

    const auto show = [&](void **kind, float r, float g, float b) {
        Puff p{}; p.table = kind;
        p.renderFlags = 0x11C; p.size = 190; p.stretchX = p.stretchY = 1; p.brightness = 200; p.dies = 20; p.mode = 4; p.frame = 1;
        p.colour[0] = r; p.colour[1] = g; p.colour[2] = b; strcpy(p.name, "particle");
        g_said.clear();
        reinterpret_cast<void(__thiscall *)(void *, void *)>(table[11])(particles, &p);
        Check(p.colour[0] == r && p.colour[1] == g && p.colour[2] == b, "a puff keeps its own colour afterwards");
        return g_said;
    };
    const auto type = [](std::vector<std::string> t) { g_typed = std::move(t); g_commands.at(g_typed[0])(); };
    const auto before = show(g_smokeTable, 165, 165, 165), dust = show(g_dustTable, 165, 165, 165), lighter = show(g_smokeTable, 175, 175, 175);
    Check(before.size() > 10, "the library draws a puff");
    int at = -1; for (size_t i = 0; i + 3 < before.size() && at < 0; i++) if (fabsf(before[i] - 165) < .1f && fabsf(before[i + 1] - 165) < .1f && fabsf(before[i + 2] - 165) < .1f) at = static_cast<int>(i);
    Check(at >= 0, "and its colour is where the SDK says");
    if (at < 0) return 1;

    void *const theirs = table[11];
    effects::HookSmoke();
    Check(table[11] != theirs, "Oxet steps into the library");
    // The game makes a puff of its own kind when a smoke grenade goes off.
    list.pfnHookEvent(const_cast<char *>("events/createsmoke.sc"), [](event_args_s *) { *static_cast<void **>(reinterpret_cast<void *(__thiscall *)(void *, int)>((*reinterpret_cast<void ***>(g_particles))[8])(g_particles, 0x130)) = g_smokeTable; });
    reinterpret_cast<void(__thiscall *)(void *, unsigned long)>(table[6])(particles, 0x130); g_events.at("events/createsmoke.sc")(nullptr);
    Check(show(g_smokeTable, 165, 165, 165) == before && show(g_smokeTable, 175, 175, 175) == lighter, "normal settings change nothing at all");
    type({"smoke_color", "255", "40", "0"});
    auto after = show(g_smokeTable, 165, 165, 165);
    Check(fabsf(after[at] - 255) < .1f && fabsf(after[at + 1] - 40) < .1f && fabsf(after[at + 2]) < .1f, "smoke gets the new colour");
    Check(after[at + 3] == before[at + 3], "and stays just as thick");
    for (int i = 0; i < 3; i++) after[at + i] = before[at + i];
    Check(after == before, "nothing else about it changes");
    Check(show(g_dustTable, 165, 165, 165) == dust, "dust in the wind keeps its colour");
    type({"smoke_color", "0", "0", "0"}); after = show(g_smokeTable, 165, 165, 165); Check(after[at] < 1 && after[at + 3] == before[at + 3], "black smoke is black and just as thick");

    const auto flash = [&](byte r, byte g, byte b, byte a, int flags) { g_fade = {3, 9, 12, 4, r, g, b, a, flags}; const screenfade_t was = g_fade; effects::ColourFlash(); screenfade_t now = g_fade; now.fader = was.fader; now.fadeg = was.fadeg; now.fadeb = was.fadeb; Check(!memcmp(&now, &was, sizeof was), "a flash keeps its strength and its time"); return g_fade.fader << 16 | g_fade.fadeg << 8 | g_fade.fadeb; };
    Check(flash(255, 255, 255, 255, 0) == 0xFFFFFF, "a flash is white by default");
    type({"flash_color", "10", "20", "30"});
    Check(flash(255, 255, 255, 255, 0) == 0x0A141E && flash(255, 255, 255, 200, 0) == 0x0A141E, "a flash gets the new colour, also a weak one");
    Check(flash(255, 0, 0, 100, 0) == 0xFF0000 && flash(0, 0, 0, 255, 0) == 0 && flash(255, 255, 255, 0, 0) == 0xFFFFFF && flash(255, 255, 255, 255, 2) == 0xFFFFFF, "other fades stay as they are");

    type({"effects_help"}); type({"effects_reset"});
    Check(g_vars["smoke_red"].value == 165 && g_vars["flash_blue"].value == 255 && show(g_smokeTable, 175, 175, 175) == lighter, "effects_reset puts both back");
    effects::UnhookSmoke(); Check(table[11] == theirs, "leaving puts the library back");
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}
