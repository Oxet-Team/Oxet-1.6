// Loads Oxet the way the engine does and checks what each console command really does.
#include "sdk.h"

#include <GL/gl.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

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

// The screen, as the engine's box drawing would leave it.
constexpr int kWide = 80, kHigh = 60;
struct Box { int x, y, w, h, r, g, b, a; bool operator==(const Box &) const = default; };
std::vector<Box> g_boxes;
void Fill(int x, int y, int w, int h, int r, int g, int b, int a) { g_boxes.push_back({x, y, w, h, r, g, b, a}); }
void FillBlend(int x, int y, int w, int h, int r, int g, int b, int a) { g_boxes.push_back({x, y, w, h, r, g, b, a}); }
int Screen(SCREENINFO *s) { s->iWidth = kWide; s->iHeight = kHigh; return 1; }
std::vector<std::string> g_typed;
int g_sprites, g_pictures;
std::map<std::string, pfnUserMsgHook> g_hooks;
// '.' empty, '#' coloured, 'o' black. Leaves out the boxes that are not the crosshair.
std::string Paint() {
    std::string s(kWide * kHigh, '.');
    for (const Box &b : g_boxes) if (b.g == 250) for (int y = b.y; y < b.y + b.h; y++) for (int x = b.x; x < b.x + b.w; x++) s.at(y * kWide + x) = '#';
        else if (!b.r && !b.g && !b.b) for (int y = b.y; y < b.y + b.h; y++) for (int x = b.x; x < b.x + b.w; x++) s.at(y * kWide + x) = 'o';
    return s;
}
// The picture around the centre, one row per line.
std::string Middle(const std::string &s, int half) {
    std::string out;
    for (int y = kHigh / 2 - half; y <= kHigh / 2 + half; y++) out += s.substr(y * kWide + kWide / 2 - half, half * 2 + 1) + "\n";
    return out;
}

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
    engine.pfnFillRGBA = Fill; engine.pfnFillRGBABlend = FillBlend; engine.pfnGetScreenInfo = Screen;
    engine.pfnSPR_Load = [](const char *) -> HSPRITE { return ++g_sprites; }; engine.pfnSPR_Set = [](HSPRITE, int, int, int) {};
    engine.pfnSPR_Draw = engine.pfnSPR_DrawHoles = engine.pfnSPR_DrawAdditive = [](int, int, int, const rect_s *) { g_pictures++; };
    engine.pfnHookUserMsg = [](char *name, pfnUserMsgHook hook) { g_hooks[name] = hook; return 1; };
    engine.pfnGetLevelName = []() -> const char * { return "maps/none.bsp"; }; engine.COM_LoadFile = [](char *, int, int *) -> byte * { return nullptr; };
    engine.GetClientTime = [] { return 1.f; }; engine.GetEntityByIndex = [](int) -> cl_entity_s * { return nullptr; }; engine.pfnGetPlayerInfo = [](int, hud_player_info_t *) {};
    engine.Cmd_Argc = [] { return static_cast<int>(g_typed.size()); };
    engine.Cmd_Argv = [](int i) { return const_cast<char *>(g_typed.at(i).c_str()); };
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

    // The crosshair.
    auto redraw = reinterpret_cast<int (*)(float, int)>(GetProcAddress(oxet, "HUD_Redraw"));
    auto &spread = *reinterpret_cast<int *>(GetProcAddress(orig, "g_spread")); auto &length = *reinterpret_cast<int *>(GetProcAddress(orig, "g_length")); auto &night = *reinterpret_cast<int *>(GetProcAddress(orig, "g_night"));
    auto hud = [&] { g_boxes.clear(); redraw(1, 0); return Paint(); };
    auto others = [&] { int n = 0; for (const Box &b : g_boxes) n += b.r == 255 || b.r == 1 || b.r == 2; return n; };
    Check(engine.pfnFillRGBA == Fill, "the engine's own list is left as it was");
    const std::string game = hud(); const std::vector<Box> gameBoxes = g_boxes;
    Check(g_boxes.size() == 8 && others() == 4, "crosshair_style 0 leaves the game's crosshair alone");
    set("crosshair_style", 2);
    Check(hud() == game && others() == 4, "style 2 with normal settings lands exactly on the game's crosshair, and the rest of the HUD stays");
    Check(g_boxes.front() == gameBoxes.front() && g_boxes.back() == gameBoxes.back(), "in the same order");
    set("crosshair_size", 3);
    const std::string still = hud(); spread = 9; const std::string wide = hud();
    Check(still != wide && wide.at(kHigh / 2 * kWide + kWide / 2 + 9) == '#' && wide.at(kHigh / 2 * kWide + kWide / 2 + 8) == '.', "style 2 spreads with the game's");
    set("crosshair_style", 1); const std::string one = hud(); spread = 4; Check(one == hud(), "style 1 stands still");
    set("crosshair_gap", 1); set("crosshair_size", 2);
    Check(Middle(hud(), 4) == ".........\n....#....\n....#....\n.........\n.##...##.\n.........\n....#....\n....#....\n.........\n", "size and gap");
    set("crosshair_dot", 1); set("crosshair_t", 1);
    Check(Middle(hud(), 4) == ".........\n.........\n.........\n.........\n.##.#.##.\n.........\n....#....\n....#....\n.........\n", "dot, and no top line");
    set("crosshair_size", 0); set("crosshair_outline", 1); set("crosshair_thickness", 2);
    Check(Middle(hud(), 3) == ".......\n.oooo..\n.o##o..\n.o##o..\n.oooo..\n.......\n.......\n", "outline, and an even thickness covers the exact middle");
    set("crosshair_size", 4); set("crosshair_thickness", 3); set("crosshair_t", 0); const std::string all = hud();
    bool even = true; for (int y = 1; y < kHigh; y++) for (int x = 1; x < kWide; x++) even &= all[y * kWide + x] == all[(kHigh - y) * kWide + kWide - x];
    Check(even, "it is the same on every side");
    night = 1; Check(hud() == all, "night vision too"); night = 0;
    length = 0; hud(); Check(g_boxes.size() == 4, "no crosshair from the game means none from Oxet"); length = 5;
    set("crosshair_alpha", 100); hud(); int faded = 0; for (const Box &b : g_boxes) faded += b.a == 100; Check(faded == 25, "alpha reaches every part");
    g_typed = {"crosshair_color", "0", "128", "255"}; g_commands.at("crosshair_color")();
    Check(g_vars["crosshair_red"].value == 0 && g_vars["crosshair_green"].value == 128 && g_vars["crosshair_blue"].value == 255, "crosshair_color sets all three");
    for (std::vector<std::string> bad : {std::vector<std::string>{"crosshair_color"}, {"crosshair_color", "1", "2"}, {"crosshair_color", "1", "x", "3"}, {"crosshair_color", "1", "2", "999"}, {"crosshair_color", "nan", "2", "3"}}) {
        g_typed = bad; g_console.clear(); g_commands.at("crosshair_color")();
        Check(g_vars["crosshair_red"].value == 0 && g_vars["crosshair_green"].value == 128 && !g_console.empty(), "a wrong colour explains itself and changes nothing");
    }
    g_console.clear(); g_commands.at("crosshair_help")(); puts(g_console.c_str());
    for (auto &v : g_vars) if (v.first.starts_with("crosshair_")) Check(g_console.find(v.first) != std::string::npos && v.second.flags & FCVAR_ARCHIVE, "crosshair_help lists every setting, and it is saved");
    g_commands.at("crosshair_reset")(); Check(hud() == game && g_vars["crosshair_style"].value == 0, "crosshair_reset gives back the game's own");
    Check(!g_clash, "no crosshair command clashes either");

    g_console.clear(); g_commands.at("scope_help")();
    for (auto &v : g_vars) if (v.first.starts_with("scope_")) Check(g_console.find(v.first) != std::string::npos && v.second.flags & FCVAR_ARCHIVE, "scope_help lists every setting, and it is saved");
    set("scope_gap_x", 3); g_boxes.clear(); redraw(1, 0); g_commands.at("scope_reset")(); Check(g_vars["scope_gap_x"].value == 10 && !g_clash, "without the engine's window functions nothing breaks, and scope_reset puts everything back");

    // The radar. How it looks is checked by radar_view.
    engine.pfnGetScreenInfo = [](SCREENINFO *s) { s->iWidth = 640; s->iHeight = 480; return 1; };
    auto radar = reinterpret_cast<void (*)(int)>(GetProcAddress(orig, "DrawRadar"));
    radar(1); g_pictures = 0; g_boxes.clear(); radar(0);
    Check(g_pictures == 2 && g_boxes.size() == 1, "radar_style 0 leaves the game's radar alone");
    set("radar_style", 1); g_pictures = 0; g_boxes.clear(); radar(0);
    Check(g_pictures == 1 && g_boxes.empty(), "radar_style 1 replaces it, and the rest of the HUD stays");
    char word[] = "\1CT"; g_hooks.at("TeamInfo")("TeamInfo", 4, word); g_hooks.at("Damage")("Damage", 4, word);
    Check(*reinterpret_cast<int *>(GetProcAddress(orig, "g_heard")) == 8, "the game still hears its messages");
    g_console.clear(); g_commands.at("radar_help")(); puts(g_console.c_str());
    for (auto &v : g_vars) if (v.first.starts_with("radar_")) Check(g_console.find(v.first) != std::string::npos && v.second.flags & FCVAR_ARCHIVE, "radar_help lists every setting, and it is saved");
    g_commands.at("radar_reset")(); Check(g_vars["radar_style"].value == 0 && !g_clash, "radar_reset gives back the game's own, and no name clashes");

    // The HUD. What it reads and how it looks is checked by hud_view, with the game's own file.
    Check(f.pHudRedrawFunc == reinterpret_cast<HUD_REDRAW_FUNC>(GetProcAddress(oxet, "HUD_Redraw")) && redraw(1, 0) == 1, "drawing the HUD still gives the original's answer");
    set("hud_style", 1); g_boxes.clear(); redraw(1, 0); const size_t drawn = g_boxes.size(); set("hud_style", 0); g_boxes.clear(); redraw(1, 0);
    Check(drawn == g_boxes.size(), "without the game's list of pictures, hud_style 1 changes nothing");
    g_console.clear(); g_commands.at("hud_help")();
    for (auto &v : g_vars) if (v.first.starts_with("hud_")) Check(g_console.find(v.first) != std::string::npos && v.second.flags & FCVAR_ARCHIVE, "hud_help lists every setting, and it is saved");
    set("hud_ammo_x", 3); g_commands.at("hud_reset")(); Check(g_vars["hud_ammo_x"].value == 100 && !g_clash, "hud_reset puts everything back, and no name clashes");

    // The killfeed too: hud_view checks how it looks.
    g_console.clear(); g_commands.at("killfeed_help")();
    int listed = 0; for (auto &v : g_vars) if (v.first.starts_with("killfeed_")) { listed++; Check(g_console.find(v.first) != std::string::npos && v.second.flags & FCVAR_ARCHIVE, "killfeed_help lists every setting, and it is saved"); }
    set("killfeed_x", 3); g_commands.at("killfeed_reset")(); Check(listed == 18 && g_vars["killfeed_x"].value == 100 && !g_clash, "killfeed_reset puts everything back, and no name clashes");

    // FPS and ping: hud_view checks how it looks and what it reads.
    g_console.clear(); g_commands.at("stats_help")();
    listed = 0; for (auto &v : g_vars) if (v.first.starts_with("stats_")) { listed++; Check(g_console.find(v.first) != std::string::npos && v.second.flags & FCVAR_ARCHIVE, "stats_help lists every setting, and it is saved"); }
    for (const char *n : {"stats_fps", "stats_ping", "stats_loss", "stats_choke"}) Check(g_vars[n].value == 0, "it is off until you turn it on");
    set("stats_fps", 1); set("stats_choke", 1); redraw(1, 0); redraw(1, 0); g_commands.at("stats_reset")(); Check(listed == 13 && g_vars["stats_fps"].value == 0 && !g_clash, "without the engine's network functions nothing breaks, and stats_reset turns it off");
    { entity_state_s copied{}; clientdata_s client{}; reinterpret_cast<void (*)(entity_state_s *, const clientdata_s *)>(GetProcAddress(oxet, "HUD_TxferLocalOverrides"))(&copied, &client);
      Check(*reinterpret_cast<int *>(GetProcAddress(orig, "g_copied")) == 1 && f.pTxferLocalOverrides != nullptr, "the original still gets what the server says about you"); }

    g_console.clear(); g_commands.at("effects_help")();
    for (const char *name : {"smoke_red", "smoke_green", "smoke_blue", "flash_red", "flash_green", "flash_blue"}) Check(g_console.find(name) != std::string::npos && g_vars[name].flags & FCVAR_ARCHIVE, "effects_help lists every setting, and it is saved");

    // Everything Oxet adds has to be written down.
    std::string manual;
    if (FILE *file = fopen(COMMANDS_MD, "rb")) { char part[4096]; for (size_t n; (n = fread(part, 1, sizeof part, file)) > 0;) manual.append(part, n); fclose(file); }
    auto written = [&](const std::string &name) { const bool ok = manual.find("`" + name + "`") != std::string::npos; if (!ok) printf("not in COMMANDS.md: %s\n", name.c_str()); Check(ok, "COMMANDS.md has every command"); };
    for (auto &v : g_vars) if (v.first != "cl_bob") written(v.first);
    for (auto &c : g_commands) written(c.first);

    g_console.clear(); if (g_commands.count("viewmodel_help")) g_commands["viewmodel_help"]();
    for (auto *n : names) Check(g_console.find(n) != std::string::npos, "viewmodel_help lists every setting");
    puts(g_console.c_str());
    g_commands.at("viewmodel_reset")();
    Check(g_vars["viewmodel_fov"].value == 90 && g_vars["viewmodel_bob"].value == 1, "viewmodel_reset restores the normal values");

    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}
