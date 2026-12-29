// Loads Oxet the way the engine does and checks what each console command really does.
#include "sdk.h"

#include <GL/gl.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

namespace {
int g_failed, g_checks;
void Check(bool ok, const char *what) { g_checks++; if (!ok) { g_failed++; printf("FAILED  %s\n", what); } }
bool Near(float a, float b) { return fabsf(a - b) < .002f; }
bool At(const float *v, float x, float y, float z) { return Near(v[0], x) && Near(v[1], y) && Near(v[2], z); }

std::map<std::string, cvar_t> g_vars;
std::map<std::string, void (*)()> g_commands;
std::string g_console;
cl_entity_t g_view, g_other, *g_current = &g_view;

cvar_t *Register(char *name, char *value, int flags) { cvar_t &c = g_vars[name]; c.name = name; c.string = value; c.flags = flags; c.value = static_cast<float>(atof(value)); return &c; }
cvar_t *Pointer(const char *name) { auto it = g_vars.find(name); return it == g_vars.end() ? nullptr : &it->second; }
void SetValue(char *name, float value) { g_vars.at(name).value = value; }
bool g_clash;
// The real engine has its own "viewmodel" command, and refuses a second one with the same name.
int AddCommand(char *name, void (*run)()) { if (!strcmp(name, "viewmodel") || g_commands.count(name)) { g_clash = true; return 0; } g_commands[name] = run; return 1; }
void Print(const char *text) { g_console += text; }
cl_entity_t *View() { return &g_view; }
cl_entity_t *Current() { return g_current; }
int Hardware() { return 1; }
int g_added, g_renderers;
cl_entity_t g_me;
model_s g_model;

void MakeGl() {
    HWND w = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, 64, 64, nullptr, nullptr, nullptr, nullptr);
    HDC dc = GetDC(w);
    PIXELFORMATDESCRIPTOR p{sizeof p, 1, PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL, PFD_TYPE_RGBA, 24};
    SetPixelFormat(dc, ChoosePixelFormat(dc, &p), &p);
    wglMakeCurrent(dc, wglCreateContext(dc));
}
}

int main() {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    wcscpy(wcsrchr(path, L'\\') + 1, L"cl_dlls\\client.dll");
    MakeGl();
    HMODULE oxet = LoadLibraryW(path);
    if (!oxet) { printf("client.dll did not load, error %lu\n", GetLastError()); return 1; }

#define X(name) Check(GetProcAddress(oxet, #name) != nullptr, "exports " #name);
#include "exports.inc"
#undef X

    // Start through the forwarder first: nothing has been loaded yet at this point.
    Check(reinterpret_cast<int (*)()>(GetProcAddress(oxet, "CL_IsThirdPerson"))() == 42, "a forwarded call loads the original and returns its answer");
    HMODULE orig = GetModuleHandleW(L"client_orig.dll");
    double sum = 0;
    reinterpret_cast<void (*)(double *, int, int, int, double, unsigned)>(GetProcAddress(oxet, "HUD_PostRunCmd"))(&sum, 1, 20, 300, 4000.5, 50000);
    Check(sum == 54321.5, "forwarded arguments arrive unchanged");

    cldll_func_t f{};
    reinterpret_cast<void (*)(void *)>(GetProcAddress(oxet, "F"))(&f);
    Check(f.pInitFunc == reinterpret_cast<INITIALIZE_FUNC>(GetProcAddress(oxet, "Initialize")), "F hands out Oxet's own functions");
    Check(f.pCL_IsThirdPerson() == 42, "F keeps the original's other functions");

    static cl_enginefunc_t engine{};
    engine.pfnRegisterVariable = Register; engine.pfnGetCvarPointer = Pointer; engine.Cvar_SetValue = SetValue;
    engine.pfnAddCommand = reinterpret_cast<decltype(engine.pfnAddCommand)>(AddCommand);
    engine.pfnConsolePrint = Print; engine.GetViewModel = View;
    engine.GetLocalPlayer = [] { return &g_me; }; engine.CL_CreateVisibleEntity = [](int, cl_entity_s *) { return ++g_added; };
    Check(f.pInitFunc(&engine, CLDLL_INTERFACE_VERSION) == 1, "Initialize returns the original's answer");
    f.pHudInitFunc();
    const char *names[] = {"viewmodel_offset_x", "viewmodel_offset_y", "viewmodel_offset_z", "viewmodel_fov", "viewmodel_bob", "viewmodel_sway"};
    for (auto *n : names) Check(g_vars.count(n) && g_vars[n].flags & FCVAR_ARCHIVE, "every setting exists and is saved");

    ref_params_t p{};
    p.simorg[0] = 100; p.viewheight[2] = 17; p.time = 1; p.frametime = .01f;
    auto frame = [&] { p.time += .01f; f.pCalcRefdef(&p); };
    auto set = [&](const char *n, float v) { g_vars.at(n).value = v; };
    auto seenBob = reinterpret_cast<float *>(GetProcAddress(orig, "g_seenBob"));

    g_console.clear(); f.pDrawNormalTriangles();
    Check(*reinterpret_cast<int *>(GetProcAddress(orig, "g_triangles")) == 1 && g_vars["rt"].value == 0 && g_console.empty(), "ray tracing starts off, and the original still draws its triangles");

    frame();
    Check(At(g_view.origin, 100, 0, 16) && At(g_view.angles, 0, 0, 0), "with normal settings the viewmodel is exactly where the game put it");
    set("viewmodel_offset_x", 2); frame();
    Check(At(g_view.origin, 100, -2, 16), "offset_x moves it right");
    set("viewmodel_offset_x", 0); set("viewmodel_offset_y", 3); frame();
    Check(At(g_view.origin, 103, 0, 16), "offset_y moves it forward");
    set("viewmodel_offset_y", 0); set("viewmodel_offset_z", -4); frame();
    Check(At(g_view.origin, 100, 0, 12) && At(g_view.curstate.origin, 100, 0, 12) && At(g_view.latched.prevorigin, 100, 0, 12), "offset_z moves it down, in every copy the game keeps");
    set("viewmodel_offset_z", 0); set("viewmodel_offset_x", 2); p.cl_viewangles[1] = 90; frame();
    Check(At(g_view.origin, 102, 0, 16), "offsets turn with the player");
    p.cl_viewangles[1] = 0; p.cl_viewangles[0] = 90; set("viewmodel_offset_x", 0); set("viewmodel_offset_y", 3); frame();
    Check(At(g_view.origin, 100, 0, 13), "forward follows the player looking down");
    p.cl_viewangles[0] = 0; frame();
    Check(At(p.vieworg, 100, 0, 17), "the camera itself never moves");
    p.paused = 1; for (int i = 0; i < 50; i++) frame();
    Check(At(g_view.origin, 103, 0, 16), "it does not drift while paused");
    set("viewmodel_offset_y", 0); frame();
    Check(At(g_view.origin, 100, 0, 16), "a change while paused shows at once");
    p.paused = 0;
    set("viewmodel_offset_x", 5000); frame(); Check(At(g_view.origin, 100, -10, 16), "a value that is too big stops at the limit");
    set("viewmodel_offset_x", NAN); frame(); Check(At(g_view.origin, 100, 10, 16), "a broken value stays inside the limits");
    set("viewmodel_offset_x", 0);

    frame(); Check(Near(*seenBob, .01f), "normal walking movement by default");
    set("viewmodel_bob", 0); frame();
    Check(*seenBob == 0 && Near(g_vars["cl_bob"].value, .01f), "viewmodel_bob 0 stops it, and the player's own cl_bob is untouched");
    set("viewmodel_bob", 1);

    set("viewmodel_sway", 1); frame(); frame();
    p.cl_viewangles[1] = -5; frame();
    Check(g_view.angles[1] > -5 && g_view.angles[1] < 0, "turning right leaves the viewmodel trailing to the left");
    for (int i = 0; i < 200; i++) frame();
    Check(Near(g_view.angles[1], -5), "it catches up when you stop");
    p.cl_viewangles[0] = 5; frame();
    Check(g_view.angles[0] > -5 && g_view.angles[0] < 0, "looking down leaves it trailing above");
    for (int i = 0; i < 200; i++) frame();
    p.cl_viewangles[0] = 0; p.cl_viewangles[1] = 179; for (int i = 0; i < 200; i++) frame();
    p.cl_viewangles[1] = -179; frame();
    Check(fabsf(g_view.angles[1] + 179) < 1, "turning past the back does not make it spin");
    set("viewmodel_sway", 0); p.cl_viewangles[1] = 0; frame();
    Check(At(g_view.angles, 0, 0, 0), "sway 0 is off");

    engine_studio_api_t studio{};
    studio.GetCurrentEntity = Current; studio.IsHardware = Hardware; studio.SetupRenderer = [](int) { g_renderers++; };
    r_studio_interface_t *draw = nullptr;
    Check(f.pStudioInterface(1, &draw, &studio) == 1 && draw, "the drawing interface is passed on");
    auto projection = reinterpret_cast<float *>(GetProcAddress(orig, "g_projection"));
    auto flash = reinterpret_cast<float *>(GetProcAddress(orig, "g_flash"));
    float before[16], after[16];
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glFrustum(-1, 1, -.75, .75, 1, 4096); glMatrixMode(GL_MODELVIEW);
    glGetFloatv(GL_PROJECTION_MATRIX, before);
    Check(draw->StudioDrawModel(STUDIO_RENDER) == 7 && !memcmp(projection, before, sizeof before), "normal size draws exactly as the game does");
    set("viewmodel_fov", 60); draw->StudioDrawModel(STUDIO_RENDER);
    const float bigger = 1 / tanf(30 * 3.14159265f / 180);
    Check(Near(projection[0], before[0] * bigger) && Near(projection[5], before[5] * bigger) && projection[10] == before[10], "viewmodel_fov 60 draws it 1.73 times bigger, with depth unchanged");
    GLint mode; glGetIntegerv(GL_MATRIX_MODE, &mode); glGetFloatv(GL_PROJECTION_MATRIX, after);
    Check(mode == GL_MODELVIEW && !memcmp(after, before, sizeof before), "the world's view is put back afterwards");
    g_current = &g_other; draw->StudioDrawModel(STUDIO_RENDER);
    Check(!memcmp(projection, before, sizeof before), "other models are never resized");
    g_current = &g_view;

    frame();
    g_view.attachment[0][0] = 130; g_view.attachment[0][1] = -4; g_view.attachment[0][2] = 15;
    f.pStudioEvent(nullptr, &g_view);
    Check(At(flash, 130, -4 * bigger, 17 - 2 * bigger), "the muzzle flash follows the resized barrel");
    Check(At(g_view.attachment[0], 130, -4, 15), "and the real barrel position is left alone");

    Check(!g_clash, "no command clashes with one of the game's own");
    auto &third = *reinterpret_cast<int *>(GetProcAddress(orig, "g_third")); auto &weapon = *reinterpret_cast<int *>(GetProcAddress(orig, "g_weapon"));
    g_me.player = 1; g_me.model = &g_model; p.health = 100; third = 0; frame();
    f.pCreateEntities(); Check(g_added == 0 && *reinterpret_cast<int *>(GetProcAddress(orig, "g_created")) == 1, "the body starts off, and the original still adds its own things");
    set("firstperson_body", 1); f.pCreateEntities(); Check(g_added == 1, "firstperson_body 1 draws you");
    third = 1; f.pCreateEntities(); third = 0; Check(g_added == 1, "but not in third person, where the game already does");
    p.health = 0; frame(); f.pCreateEntities(); p.health = 100; frame(); Check(g_added == 1, "and not when dead");
    entity_state_t state{}; state.weaponmodel = 5; g_current = &g_me;
    Check(draw->StudioDrawPlayer(STUDIO_RENDER, &state) == 8 && weapon == 0 && state.weaponmodel == 5 && g_renderers == 1, "your body is drawn without a second gun");
    g_current = &g_other; draw->StudioDrawPlayer(STUDIO_RENDER, &state); Check(weapon == 5, "other players keep theirs");
    g_current = &g_view;

    g_console.clear(); if (g_commands.count("viewmodel_help")) g_commands["viewmodel_help"]();
    for (auto *n : names) Check(g_console.find(n) != std::string::npos, "viewmodel_help lists every setting");
    puts(g_console.c_str());
    g_commands.at("viewmodel_reset")();
    Check(g_vars["viewmodel_fov"].value == 90 && g_vars["viewmodel_bob"].value == 1, "viewmodel_reset restores the normal values");

    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}
