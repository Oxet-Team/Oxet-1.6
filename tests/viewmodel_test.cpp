// Loads Oxet the way the engine does and checks what each console command really does.
#include "sdk.h"
#include "looks.h"
#include "fake_clipboard.h"

#include "studio.h"
#include <GL/gl.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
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

// The engine's side of weapon animations, the way hw.dll does it: one number, and a start time filled in by the next drawing.
int g_sequence;
float g_start, g_time = 1;
void PlayWeapon(int sequence, int body) { g_sequence = sequence; g_start = 0; g_view.curstate.body = body; }
void DrawWeapon() { if (!g_start) g_start = g_time; g_view.curstate.sequence = g_sequence; g_view.curstate.animtime = g_start; }
std::map<const model_s *, std::vector<byte>> g_files;
void *Extradata(model_s *m) { auto it = g_files.find(m); return it == g_files.end() ? nullptr : it->second.data(); }
struct Move { const char *name; int frames; float fps; };
// A model file with only animations in it.
std::vector<byte> MakeModel(const std::vector<Move> &moves) {
    std::vector<byte> file(sizeof(studiohdr_t) + moves.size() * sizeof(mstudioseqdesc_t));
    auto *head = reinterpret_cast<studiohdr_t *>(file.data());
    head->numseq = static_cast<int>(moves.size()); head->seqindex = sizeof *head;
    auto *s = reinterpret_cast<mstudioseqdesc_t *>(file.data() + sizeof *head);
    for (size_t i = 0; i < moves.size(); i++) { strcpy(s[i].label, moves[i].name); s[i].numframes = moves[i].frames; s[i].fps = moves[i].fps; }
    return file;
}

void MakeGl() {
    HWND w = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, 64, 64, nullptr, nullptr, nullptr, nullptr);
    HDC dc = GetDC(w);
    PIXELFORMATDESCRIPTOR p{sizeof p, 1, PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL, PFD_TYPE_RGBA, 24};
    SetPixelFormat(dc, ChoosePixelFormat(dc, &p), &p);
    wglMakeCurrent(dc, wglCreateContext(dc));
}
}

int main(int argc, char **argv) {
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
    engine.GetClientTime = [] { return g_time; }; engine.pfnWeaponAnim = PlayWeapon; engine.GetEntityByIndex = [](int) -> cl_entity_s * { return nullptr; }; engine.pfnGetPlayerInfo = [](int, hud_player_info_t *) {};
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

    // Setups: every setting under a name, and back. The files go next to this test.
    {
        namespace fs = std::filesystem;
        const fs::path folder = fs::path(path).parent_path().parent_path() / "oxet"; fs::remove_all(folder);
        Check(fake::Install(oxet) == 6, "the test has its own clipboard");
        for (auto &v : g_vars) if (v.second.flags & FCVAR_ARCHIVE) v.second.value = static_cast<float>(atof(v.second.string));
        const auto run = [&](const char *command, const std::vector<std::string> &words = {}) { g_typed = {command}; g_typed.insert(g_typed.end(), words.begin(), words.end()); g_console.clear(); g_commands.at(command)(); return g_console; };
        const auto everything = [&] { std::map<std::string, float> all; for (auto &v : g_vars) all[v.first] = v.second.value; return all; };
        const auto put = [&](const std::map<std::string, float> &all) { for (auto &v : all) g_vars[v.first].value = v.second; };
        const auto write = [&](const char *name, const std::string &text) { std::ofstream(folder / name, std::ios::binary) << text; };
        const auto read = [&](const char *name) { std::ifstream f(folder / name, std::ios::binary); return std::string(std::istreambuf_iterator<char>(f), {}); };
        const auto has = [](const std::string &all, const char *part) { return all.find(part) != std::string::npos; };
        g_vars["cl_bob"].value = .3f; const float bob = g_vars["cl_bob"].value; const auto plain = everything();
        Check(has(run("oxet_load"), "not saved a setup yet") && has(run("oxet_undo"), "nothing to bring back") && has(run("oxet_save"), "Type a name"), "with nothing saved the commands explain themselves");

        // Every setting gets a value of its own, is saved, and comes back.
        int n = 0; for (auto &v : g_vars) if (v.second.flags & FCVAR_ARCHIVE) if (++n % 3) v.second.value += v.second.value >= 10 ? -.5f : v.first == "rt_shadows" || v.first == "hud_same_color" || v.first == "radar_rotate" || v.first == "radar_round" || v.first == "stats_warn" ? -.25f : .25f;
        g_vars["crosshair_style"].value = 1; const auto mine = everything(); Check(run("oxet_save", {"zaki"}) == "Saved as zaki.\n", "oxet_save"); const std::string file = read("zaki.txt");
        for (auto &v : g_vars) if (v.second.flags & FCVAR_ARCHIVE) Check(has(file, ("\n" + v.first + " ").c_str()), ("the file has " + v.first).c_str()); Check(!has(file, "cl_bob"), "and nothing of the game's");
        put(plain); g_vars["cl_bob"].value = bob; Check(has(run("oxet_load"), "  zaki\n"), "oxet_load alone lists it"); Check(has(run("oxet_load", {"ZAKI"}), "Loaded zaki."), "oxet_load");
        for (auto &v : mine) if (g_vars[v.first].flags & FCVAR_ARCHIVE) Check(Near(g_vars[v.first].value, v.second), (v.first + " comes back").c_str());
        Check(run("oxet_load", {"zaki"}) == "These are already your settings.\n", "loading it twice says so");
        Check(has(run("oxet_undo"), "are back") && everything() == plain, "oxet_undo brings back what was there"); run("oxet_undo"); Check(Near(g_vars["hud_scale"].value, mine.at("hud_scale")), "and again goes forward"); run("oxet_undo"); Check(everything() == plain, "and back");

        // Trying one friend's setup after another never pushes your own out.
        put(plain); g_vars["hud_red"].value = 11; const auto own = everything(); write("a.txt", "oxet_setup 1\nhud_red 21\noxet_end\n"); write("b.txt", "oxet_setup 1\nhud_red 22\noxet_end\n"); write("c.txt", "oxet_setup 1\nhud_red 23\noxet_end\n");
        for (const char *f_ : {"a", "b", "c"}) run("oxet_load", {f_}); Check(g_vars["hud_red"].value == 23, "three in a row"); run("oxet_undo"); Check(everything() == own, "your own come back, not the one before");
        run("oxet_undo"); Check(g_vars["hud_red"].value == 23, "back to the last"); run("oxet_load", {"a"}); run("oxet_undo"); Check(everything() == own, "also after going back and forth");
        run("oxet_load", {"a"}); g_vars["hud_red"].value = 99; run("oxet_load", {"b"}); run("oxet_undo"); Check(g_vars["hud_red"].value == 99, "but once you change something, it is yours");
        put(plain);

        // Saving over one asks first.
        g_vars["hud_red"].value = 7; Check(has(run("oxet_save", {"zaki"}), "Save once more") && read("zaki.txt") == file, "it asks before it replaces one"); run("oxet_save", {"other"}); Check(has(run("oxet_save", {"zaki"}), "Save once more"), "only straight after"); run("oxet_save", {"zaki"}); Check(has(read("zaki.txt"), "hud_red 7\n"), "the second time it does");
        for (const char *bad : {"..\\evil", "../evil", "c:\\evil", "a.b", "con", "COM1", "a%s", "x*", "1234567890123456789012345678901234"}) Check(has(run("oxet_save", {bad}), "Use only letters"), "a name that could be a place is refused"); Check(run("oxet_save", {"two", "words"}) == "Saved as two words.\n" && fs::exists(folder / "two words.txt"), "spaces are fine");
        size_t files = 0; for (auto &e : fs::directory_iterator(folder)) { files++; Check(e.path().extension() == ".txt" || e.path().extension() == ".undo", "nothing half written stays behind"); } Check(files == 7, "only these files are made");
        for (const char *bad : {"..\\cl_dlls\\client", "previous", "previous.undo", "nothing"}) Check(has(run("oxet_load", {bad}), "There is no setup"), "only setups in the folder can be loaded"); Check(has(run("oxet_load", {"a.txt"}), "Loaded a."), "with .txt behind it is fine too"); put(plain);

        // Files from a stranger.
        fs::copy_file(folder / "zaki.txt", folder / "100%n (1).txt"); Check(!has(run("oxet_load"), "%"), "a % never reaches the console"); Check(has(run("oxet_load", {"100%n (1)"}), "Loaded 100"), "a copy with (1) behind its name works"); put(plain);
        const auto refused = [&](const std::string &text, const char *why) { write("bad.txt", text); const auto was = everything(); const std::string says = run("oxet_load", {"bad"}); Check(has(says, "was not loaded") && has(says, why) && everything() == was, (std::string("changes nothing: ") + why).c_str()); };
        refused("", "not an Oxet setup"); refused("bind w kill\n", "not an Oxet setup"); refused(file.substr(0, file.find("\n", file.size() / 2) + 1), "the end is missing"); refused(file.substr(0, file.size() / 2), ""); refused("oxet_setup 1\nhud_red 5; quit\noxet_end\n", "not a name and a number"); refused("oxet_setup 1\nhud_red nan\noxet_end\n", "not a name and a number"); refused("oxet_setup 1\nhud_red inf\noxet_end\n", "not a name and a number"); refused("oxet_setup 1\nhud_red\noxet_end\n", "not a name and a number"); refused("oxet_setup 2\nhud_red 5\noxet_end\n", "newer version"); refused("oxet_setup 1\nhud_red 5\noxet_end\nquit\n", "behind its end"); refused(std::string("oxet_setup 1\nhud_red 5\0quit\noxet_end\n", 37), "not a name and a number");
        write("big.txt", std::string(70000, '/')); Check(has(run("oxet_load", {"big"}), "could not be read"), "a huge file is not read");
        write("limits.txt", "\xEF\xBB\xBFoxet_setup 1\r\nhud_red 9999\r\nhud_scale -5\r\ncl_bob 1\r\nsv_cheats 1\r\nrt 1\r\noxet_end\r\n"); const std::string limits = run("oxet_load", {"limits"});
        Check(g_vars["hud_red"].value == 255 && g_vars["hud_scale"].value == .5f, "values stop at their limits"); Check(g_vars["cl_bob"].value == bob && !g_vars.count("sv_cheats") && has(limits, "newer version"), "the game's own settings cannot be touched"); Check(has(limits, "ray tracing"), "it says when ray tracing goes on");
        put(plain); g_vars["buymenu_style"].value = 2; write("old.txt", "oxet_setup 1\nhud_red 40\noxet_end\n"); run("oxet_load", {"old"}); Check(g_vars["buymenu_style"].value == 0 && g_vars["hud_red"].value == 40, "one from an older Oxet leaves what it did not know at normal"); put(plain);

        // Crosshair codes.
        Check(has(run("crosshair_share"), "Choose Oxet's first"), "the game's own crosshair has no code"); g_vars["crosshair_style"].value = 2; g_vars["crosshair_size"].value = 12; g_vars["crosshair_red"].value = 255; g_vars["crosshair_dot"].value = 1; const auto cross = everything();
        run("crosshair_share"); const std::string code = fake::g_copied; printf("a crosshair code: %s, %zu letters\n", code.c_str(), code.size()); Check(has(g_console, code.c_str()) && code.starts_with("OXET-") && code.size() < 40, "crosshair_share shows and copies a short code");
        put(plain); g_vars["scope_red"].value = 77; Check(has(run("crosshair_load", {code}), "now use that crosshair"), "crosshair_load"); for (auto &v : cross) if (v.first.starts_with("crosshair_")) Check(Near(g_vars[v.first].value, v.second), "every part of the crosshair arrives"); Check(g_vars["scope_red"].value == 77, "the rest stays");
        run("oxet_undo"); Check(g_vars["crosshair_style"].value == 0, "oxet_undo works for a crosshair too"); std::string low = code; for (char &c : low) c = static_cast<char>(tolower(c)); Check(has(run("crosshair_load", {"look:", low, "nice"}), "now use"), "small letters and words around it are fine"); put(plain);
        // This one was made by the first version that had codes. It has to keep working for ever.
        Check(has(run("crosshair_load", {"OXET-0410R-10104-001ZZ-T6BZM-XN0"}), "now use") && g_vars["crosshair_size"].value == 12 && g_vars["crosshair_red"].value == 255 && g_vars["crosshair_style"].value == 2, "an old code still works"); put(plain);
        int slipped = 0; for (size_t at = 5; at < code.size(); at++) for (const char *c = "0123456789ABCDEFGHJKMNPQRSTVWXYZ"; *c; c++) { if (code[at] == '-' || code[at] == *c) continue; std::string wrong = code; wrong[at] = *c; slipped += !has(run("crosshair_load", {wrong}), "Nothing was changed"); } Check(!slipped, "one wrong letter is always noticed");
        for (size_t size = 0; size < code.size(); size++) slipped += !has(run("crosshair_load", {code.substr(0, size) + " "}), size ? "Nothing was changed" : "Paste a code"); Check(!slipped && everything() == plain, "and so is a code that was cut off"); for (const char *more : {"0", "00", "ABCDE", "%s%n"}) Check(has(run("crosshair_load", {code + more}), "Nothing was changed") || !strcmp(more, "%s%n"), "or has something behind it"); put(plain);
        srand(1); for (int i = 0; i < 20000; i++) { std::string junk = i % 2 ? "OXET-" : "oxet_setup 1\n"; for (int k = rand() % 60; k > 0; k--) junk += static_cast<char>(rand() % 255 + 1); if (i % 2) slipped += !has(run("crosshair_load", {junk}), "Nothing was changed"); else if (i % 40 == 0) { write("bad.txt", junk); slipped += !has(run("oxet_load", {"bad"}), "was not loaded"); } } Check(!slipped && everything() == plain, "20000 kinds of nonsense change nothing");
        fake::g_busy = true; g_vars["crosshair_style"].value = 1; Check(has(run("crosshair_share"), "could not be copied") && has(g_console, "OXET-"), "without a clipboard you still see the code"); fake::g_busy = false;
        g_console.clear(); run("oxet_help"); puts(g_console.c_str()); for (auto &c : g_commands) if (c.first.starts_with("oxet_") || c.first == "crosshair_share" || c.first == "crosshair_load" || (c.first.ends_with("_help") && c.first != "oxet_help")) Check(has(g_console, c.first.c_str()) || c.first == "oxet_help", "oxet_help lists them all");
        // When the folder cannot be made, nothing changes.
        // Complete looks.
        {
            const char *const kKeys[] = {"csgo", "cs2", "minimal"};
            const auto stays = [](const std::string &n) { return n == "rt" || n.starts_with("rt_") || n.starts_with("smoke_") || n.starts_with("flash_") || n.starts_with("firstperson_") || n.starts_with("stats_"); };
            fs::remove_all(folder); put(plain); for (auto &[name, v] : g_vars) if (name.starts_with("crosshair_") || name == "rt_ao" || name == "smoke_red" || name == "stats_fps") v.value = 1; g_vars["hud_scale"].value = 2; const auto mine_ = everything();
            const std::string list = run("oxet_look"); Check(everything() == mine_, "oxet_look alone changes nothing"); for (const char *key : {"classic", "csgo", "cs2", "minimal"}) Check(has(list, (std::string("  ") + key + " ").c_str()), "and lists the looks");
            std::vector<decltype(everything())> looks_;
            for (const char *key : kKeys) {
                Check(has(run("oxet_look", {key}), "You now have the "), "oxet_look puts on a look"); const auto now = everything(); looks_.push_back(now); bool same = true; for (const auto &[name, v] : now) if (stays(name) && v != mine_.at(name)) same = false; Check(same, "ray tracing, effects, body and FPS stay");
                for (const char *on : {"hud_style", "radar_style", "crosshair_style", "weapons_style", "scoreboard_style", "buymenu_style", "scope_style", "damage_style"}) Check(now.at(on) >= 1, "every part of it is on"); Check(now.at("hud_scale") != 2, "and nothing of yours is left in it");
            }
            Check(looks_[0] != looks_[1] && looks_[1] != looks_[2], "the looks differ"); Check(has(run("oxet_look", {"classic"}), "Classic"), "and Classic"); bool normal = true; for (const auto &[name, v] : everything()) if (!stays(name) && v != plain.at(name)) { normal = false; printf("not normal: %s\n", name.c_str()); } Check(normal, "is exactly the normal game");
            run("oxet_undo"); Check(everything() == mine_, "after four looks oxet_undo still brings back your own"); Check(has(run("oxet_look", {"CS:GO"}), "You now have the CS:GO look."), "the name works too"); Check(has(run("oxet_look", {"csgo"}), "already"), "twice says so"); run("oxet_undo"); Check(everything() == mine_, "and back");
            Check(has(run("oxet_look", {"cs3%s"}), "There is no look called cs3_s.") && everything() == mine_, "an unknown one changes nothing"); Check(has(run("oxet_reset"), "back to normal") && everything() == plain, "oxet_reset puts everything back"); Check(has(run("oxet_reset"), "already"), "twice says so"); run("oxet_undo"); Check(everything() == mine_, "and that can be undone too");
            // A look can only name settings that exist, and numbers they allow. What is written is what you get.
            for (const looks::Look &look : looks::All()) { put(plain); run("oxet_look", {look.key}); for (const auto &[name, v] : look.values) { Check(g_vars.count(name) && looks::Belongs(name), (std::string("a look names a real setting: ") + name).c_str()); if (g_vars.count(name)) Check(Near(g_vars[name].value, v), (std::string("within its limits: ") + name).c_str()); } }
        }
        put(plain); fs::remove_all(folder); { std::ofstream(folder) << "in the way"; } Check(has(run("oxet_save", {"x"}), "could not be saved") && has(run("crosshair_load", {code}), "nothing was changed") && everything() == plain, "without a place to keep your settings nothing is changed"); fs::remove_all(folder);
        g_vars["cl_bob"].value = .01f;
    }

    // ---------- inspect ----------
    {
        studio.Mod_Extradata = Extradata;
        const auto has = [](const std::string &all, const char *part) { return all.find(part) != std::string::npos; };
        const auto plays = reinterpret_cast<void (*)(int, int)>(GetProcAddress(orig, "PlayAnimation"));
        const auto server = reinterpret_cast<void (*)(entity_state_s *, const clientdata_s *)>(GetProcAddress(oxet, "HUD_TxferLocalOverrides"));
        const auto say = [&](int spectating, float fov) { entity_state_s s{}; clientdata_s c{}; c.iuser1 = spectating; c.fov = fov; server(&s, &c); };
        const auto run = [&](float seconds) { for (const float end = g_time + seconds; g_time < end;) { g_time += .01f; frame(); DrawWeapon(); } };
        const auto press = [&] { g_console.clear(); g_commands.at("viewmodel_inspect")(); run(.02f); return g_sequence; };
        model_s rifle{}, silenced{}, plain{}, shotgun{}, knife{};
        for (model_s *m : {&rifle, &silenced, &plain, &shotgun, &knife}) m->type = mod_studio;
        g_files[&rifle] = MakeModel({{"idle", 2, 30}, {"reload", 74, 30}, {"draw", 31, 30}, {"shoot1", 16, 20}, {"Inspect", 121, 30}});
        g_files[&silenced] = MakeModel({{"idle", 2, 30}, {"shoot1", 9, 20}, {"idle_unsil", 2, 30}, {"shoot1_unsil", 9, 20}, {"add_silencer", 61, 30}, {"detach_silencer", 61, 30}, {"inspect", 61, 30}, {"inspect_unsil", 61, 30}});
        g_files[&plain] = MakeModel({{"idle1", 61, 16}, {"shoot1", 31, 35}});
        g_files[&shotgun] = MakeModel({{"idle", 2, 30}, {"insert", 13, 30}, {"start_reload", 13, 30}, {"after_reload", 13, 30}, {"inspect", 61, 30}});
        g_files[&knife] = MakeModel({{"idle", 240, 30}, {"draw", 31, 30}, {"inspect_1", 61, 30}, {"inspect_2", 31, 30}});
        const auto hold = [&](model_s *m, int sequence) { g_view.model = m; plays(sequence, 0); run(.05f); };

        g_view.model = nullptr; press(); Check(g_sequence == 0 && g_console.empty(), "without a weapon the inspect key does nothing");
        hold(&rifle, 0); g_view.curstate.body = 3; Check(press() == 4 && g_view.curstate.body == 3, "the key plays the inspect animation, and the weapon keeps its parts");
        run(3.8f); Check(g_sequence == 4, "it plays to the end"); run(.3f); Check(g_sequence == 0, "then the weapon stands still again");
        hold(&rifle, 3); Check(press() == 3 && g_console.empty(), "not while shooting"); run(.8f); Check(press() == 4, "but right after"); plays(0, 5); run(.05f); Check(g_sequence == 4, "the game's idle animation does not cut it off"); run(4); Check(g_sequence == 0 && g_view.curstate.body == 5, "it comes afterwards");
        hold(&rifle, 1); run(1); Check(press() == 1, "not while reloading"); hold(&rifle, 2); Check(press() == 2, "not while taking out a weapon"); run(1);
        press(); plays(3, 0); run(.05f); Check(g_sequence == 3, "a shot ends it at once"); run(.8f); plays(0, 0); Check(g_sequence == 0, "and idle is the game's own again"); run(.05f); Check(press() == 4, "a new one can start"); run(.5f); plays(1, 0); run(5); Check(g_sequence == 1, "a reload ends it, and nothing comes after");
        // Shots start inside the engine, where Oxet does not see them coming.
        hold(&rifle, 0); press(); PlayWeapon(3, 0); run(.05f); plays(0, 0); Check(g_sequence == 0, "a shot from the engine ends it too");
        run(.05f); press(); run(1); const float first = g_start; press(); Check(g_sequence == 4 && g_start > first, "pressing again starts over"); run(3.5f); Check(g_sequence == 4, "for its whole length"); run(.6f); Check(g_sequence == 0, "and still ends standing still");
        g_commands.at("viewmodel_inspect")(); g_commands.at("viewmodel_inspect")(); run(5); Check(g_sequence == 0, "pressing twice at the same moment is fine");
        // Zoomed in, dead, spectating.
        say(0, 40); Check(press() == 0, "not while zoomed in"); say(0, 90); Check(press() == 4, "90 is not zoomed in"); run(.2f); say(0, 40); run(.05f); Check(g_sequence == 0, "zooming in ends it"); say(0, 0); Check(press() == 4, "neither is 0"); run(5); say(4, 90); Check(press() == 0, "not someone else's weapon"); say(0, 90);
        hold(&rifle, 3); run(.8f); press(); say(0, 40); run(.05f); Check(g_sequence == 0, "zooming in soon after a shot leaves the weapon standing still"); say(0, 90);
        // Another weapon.
        hold(&rifle, 0); press(); run(.2f); g_view.model = &plain; plays(0, 0); run(.05f); Check(g_sequence == 0, "another weapon ends it"); run(.1f); press(); Check(g_sequence == 0 && has(g_console, "no inspect animation"), "a skin without one says so"); g_view.model = &rifle; run(.05f); plays(0, 0); Check(g_sequence == 0, "nothing is left of it when you switch back");
        // Not drawn at all, for example with r_drawviewmodel 0.
        g_commands.at("viewmodel_inspect")(); for (int i = 0; i < 100; i++) { g_time += .01f; frame(); } run(.05f); Check(g_sequence == 0, "it does not wait for ever when the weapon is hidden");
        // With and without the silencer.
        hold(&silenced, 0); Check(press() == 6, "with the silencer on"); Check(press() == 6, "and again"); run(3); hold(&silenced, 2); Check(press() == 7, "without it"); run(3); Check(g_sequence == 2, "back to the weapon without a silencer"); hold(&silenced, 5); run(2.1f); Check(press() == 7, "just taken off"); hold(&silenced, 4); run(2.1f); Check(press() == 6, "just put on");
        hold(&shotgun, 2); run(.6f); Check(press() == 2, "not between the shells"); plays(1, 0); run(.6f); Check(press() == 1, "nor after one"); plays(3, 0); run(.6f); Check(press() == 4, "but when it is loaded");
        hold(&knife, 0); Check(press() == 2, "a knife with two shows the first"); run(3); Check(press() == 3, "then the second"); Check(press() == 2, "then the first again"); run(3); Check(g_sequence == 0, "and goes back to its long idle");
        // Broken or missing files.
        model_s none{}, wall{}, empty{}; none.type = empty.type = mod_studio; wall.type = mod_brush; g_files[&empty] = MakeModel({}); for (model_s *m : {&none, &wall, &empty}) { g_view.model = m; plays(0, 0); run(.05f); Check(press() == 0, "a model without animations is left alone"); }
        hold(&rifle, 0); g_view.curstate.sequence = 900; g_commands.at("viewmodel_inspect")(); Check(g_sequence == 0, "nor is a number the model does not have"); plays(900, 1); Check(g_sequence == 900 && g_view.curstate.body == 1, "what the game asks for always goes through");

        // The skins that are really in the game folder, when it is given.
        if (argc > 1) for (auto &e : std::filesystem::directory_iterator(std::filesystem::path(argv[1]) / "cstrike/models")) {
            const std::string file = e.path().filename().string(); if (!file.starts_with("v_") || e.path().extension() != ".mdl") continue;
            model_s real{}; real.type = mod_studio; std::ifstream in(e.path(), std::ios::binary); g_files[&real] = {std::istreambuf_iterator<char>(in), {}};
            const auto *head = reinterpret_cast<const studiohdr_t *>(g_files[&real].data()); const auto *s = reinterpret_cast<const mstudioseqdesc_t *>(g_files[&real].data() + head->seqindex);
            printf("%-20s", file.c_str()); std::string seen;
            for (int from = 0; from < head->numseq; from++) {
                if (!strstr(s[from].label, "idle")) continue;
                hold(&real, from); const int got = press(); if (got == from) { Check(has(g_console, "no inspect animation"), "a real skin without one says so"); printf(" %s: none", s[from].label); continue; }
                printf(" %s: %s", s[from].label, s[got].label); Check(strstr(s[got].label, "inspect") != nullptr, "a real skin plays its inspect"); plays(from, 0);
                run((s[got].numframes - 1) / s[got].fps - .1f); Check(g_sequence == got, "to its end"); run(.2f); Check(g_sequence == from, "and goes back");
            }
            puts(""); g_files.erase(&real); g_view.model = nullptr;
        }
        g_view.model = nullptr; g_view.curstate = {}; say(0, 0);
    }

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
