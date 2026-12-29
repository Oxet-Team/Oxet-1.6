// Plays the part of the game and its client file, draws the radar over a real map, checks it and saves pictures.
//   radar_view <Half-Life folder> <map> <output name> [setting=value ...] [eye=x,y,z,yaw] [team=CT|TERRORIST] [nopicture=1]
#include "radar.h"

#include <GL/gl.h>
#include "rt_map.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {
std::string g_game, g_level;
std::map<std::string, cvar_t> g_vars;
std::map<std::string, pfnUserMsgHook> g_hooks;
std::map<std::string, void (*)()> g_commands;
int g_failed, g_sets, g_draws, g_boxes, g_heard, g_sprites;
float g_now = 100;
cl_entity_t g_entities[33];
void Check(bool ok, const char *what) { if (!ok) { g_failed++; printf("FAILED  %s\n", what); } }

bool g_noPicture;
bool Load(const std::string &path, std::vector<uint8_t> &out) {
    if (g_noPicture && !path.compare(0, 9, "overviews")) return false;
    for (const char *mod : {"/cstrike/", "/valve/"}) if (FILE *f = fopen((g_game + mod + path).c_str(), "rb")) {
        fseek(f, 0, SEEK_END); out.resize(ftell(f)); rewind(f);
        const size_t got = fread(out.data(), 1, out.size(), f); fclose(f);
        return got == out.size();
    }
    return false;
}
constexpr int W = 1920, H = 1080;
std::vector<uint8_t> Shot() { std::vector<uint8_t> p(W * H * 3); glPixelStorei(GL_PACK_ALIGNMENT, 1); glReadPixels(0, 0, W, H, GL_RGB, GL_UNSIGNED_BYTE, p.data()); return p; }
void Save(const std::string &name, const std::vector<uint8_t> &p, int size) {
    FILE *f = fopen(name.c_str(), "wb"); fprintf(f, "P6 %d %d 255\n", size, size);
    for (int y = H - 1; y >= H - size; y--) fwrite(&p[y * W * 3], 1, size * 3, f);
    fclose(f);
}
int Heard(const char *, int, void *) { g_heard++; return 1; }

struct Message {
    std::vector<uint8_t> data;
    Message &Byte(int v) { data.push_back(static_cast<uint8_t>(v)); return *this; }
    Message &Place(const float *p) { for (int i = 0; i < 3; i++) { const int v = static_cast<int>(p[i] * 8); Byte(v & 255); Byte(v >> 8 & 255); } return *this; }
    Message &Text(const char *t) { while (*t) Byte(*t++); return Byte(0); }
    void Send(const char *name) { g_hooks.at(name)(name, static_cast<int>(data.size()), data.empty() ? nullptr : data.data()); }
};
}

int main(int argc, char **argv) {
    if (argc < 4) { puts("radar_view <Half-Life folder> <map> <output name> [setting=value ...] [eye=x,y,z,yaw] [team=CT|TERRORIST]"); return 2; }
    g_game = argv[1]; g_level = std::string("maps/") + argv[2] + ".bsp";
    const std::string out = argv[3];
    rt::Map map; std::string error;
    if (!map.Load(g_level, Load, error)) { puts(error.c_str()); return 1; }

    HWND window = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, W, H, nullptr, nullptr, nullptr, nullptr);
    HDC dc = GetDC(window);
    PIXELFORMATDESCRIPTOR pf{sizeof pf, 1, PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER, PFD_TYPE_RGBA, 24}; pf.cDepthBits = 24;
    SetPixelFormat(dc, ChoosePixelFormat(dc, &pf), &pf);
    wglMakeCurrent(dc, wglCreateContext(dc));
    const auto gen = reinterpret_cast<void(APIENTRY *)(GLsizei, GLuint *)>(wglGetProcAddress("glGenFramebuffers")); const auto bind = reinterpret_cast<void(APIENTRY *)(GLenum, GLuint)>(wglGetProcAddress("glBindFramebuffer"));
    const auto genR = reinterpret_cast<void(APIENTRY *)(GLsizei, GLuint *)>(wglGetProcAddress("glGenRenderbuffers")); const auto bindR = reinterpret_cast<void(APIENTRY *)(GLenum, GLuint)>(wglGetProcAddress("glBindRenderbuffer"));
    const auto store = reinterpret_cast<void(APIENTRY *)(GLenum, GLenum, GLsizei, GLsizei)>(wglGetProcAddress("glRenderbufferStorage")); const auto attach = reinterpret_cast<void(APIENTRY *)(GLenum, GLenum, GLenum, GLuint)>(wglGetProcAddress("glFramebufferRenderbuffer"));
    GLuint fb, rb; gen(1, &fb); bind(0x8D40, fb); genR(1, &rb); bindR(0x8D41, rb); store(0x8D41, GL_RGBA8, W, H); attach(0x8D40, 0x8CE0, 0x8D41, rb);
    glViewport(0, 0, W, H);

    static cl_enginefunc_t engine{};
    engine.pfnRegisterVariable = [](char *name, char *value, int) { cvar_t &c = g_vars[name]; c.name = name; c.value = static_cast<float>(atof(value)); return &c; };
    engine.pfnAddCommand = [](char *n, void (*f)()) { g_commands[n] = f; return 1; };
    engine.Cvar_SetValue = [](char *n, float v) { g_vars.at(n).value = v; };
    engine.pfnConsolePrint = [](const char *t) { printf("console: %s", t); };
    engine.pfnGetLevelName = []() -> const char * { return g_level.c_str(); };
    engine.COM_LoadFile = [](char *path, int, int *length) -> byte * {
        std::vector<uint8_t> data; if (!Load(path, data)) return nullptr;
        auto *copy = static_cast<byte *>(malloc(data.size() + 1)); memcpy(copy, data.data(), data.size()); *length = static_cast<int>(data.size()); return copy; };
    engine.COM_FreeFile = [](void *p) { free(p); };
    engine.pfnSPR_Load = [](const char *) -> HSPRITE { return ++g_sprites; };
    engine.pfnSPR_Set = [](HSPRITE, int, int, int) { g_sets++; };
    engine.pfnSPR_Draw = engine.pfnSPR_DrawHoles = engine.pfnSPR_DrawAdditive = [](int, int, int, const rect_s *) { g_draws++; };
    engine.pfnFillRGBA = [](int, int, int, int, int, int, int, int) { g_boxes++; };
    engine.pfnHookUserMsg = [](char *name, pfnUserMsgHook f) { g_hooks[name] = f; return 1; };
    engine.pfnGetScreenInfo = [](SCREENINFO *s) { s->iWidth = W; s->iHeight = H; return 1; };
    engine.GetClientTime = [] { return g_now; };
    engine.GetLocalPlayer = [] { return &g_entities[1]; };
    engine.GetEntityByIndex = [](int i) { return &g_entities[i]; };
    engine.pfnGetPlayerInfo = [](int i, hud_player_info_t *p) { p->name = i <= 12 ? const_cast<char *>("someone") : nullptr; };
    g_entities[1].index = 1; g_entities[1].player = 1; g_entities[1].curstate.messagenum = 7;

    static cl_enginefunc_t list; list = engine;
    radar::SetEngine(&engine); radar::Register(); radar::WrapEngine(&list);
    const char *messages[] = {"InitHUD", "BombDrop", "BombPickup", "HostagePos", "HostageK", "Radar", "ScoreAttrib", "TeamInfo", "SendAudio", "Damage"};
    for (const char *m : messages) list.pfnHookUserMsg(const_cast<char *>(m), Heard);
    const HSPRITE other = list.pfnSPR_Load("sprites/640hud7.spr"), green = list.pfnSPR_Load("sprites/radar640.spr"), opaque = list.pfnSPR_Load("sprites/radaropaque640.spr");

    // Everyone starts at the map's own spawn points.
    float eye[4]{};
    const char *team = "CT";
    std::vector<std::array<float, 3>> cts, ts;
    for (const auto &e : map.entities) {
        const auto name = e.find("classname"), origin = e.find("origin"); std::array<float, 3> p{};
        if (name == e.end() || origin == e.end() || sscanf(origin->second.c_str(), "%f %f %f", &p[0], &p[1], &p[2]) != 3) continue;
        if (name->second == "info_player_start") cts.push_back(p); else if (name->second == "info_player_deathmatch") ts.push_back(p);
    }
    if (cts.empty() || ts.empty()) { puts("no spawns"); return 1; }
    for (int i = 0; i < 3; i++) eye[i] = cts[0][i];
    for (int i = 4; i < argc; i++) if (char *eq = strchr(argv[i], '=')) {
        const std::string n(argv[i], eq);
        if (n == "eye") sscanf(eq + 1, "%f,%f,%f,%f", &eye[0], &eye[1], &eye[2], &eye[3]); else if (n == "team") team = eq + 1; else if (n == "nopicture") g_noPicture = true; else g_vars.at(n).value = static_cast<float>(atof(eq + 1));
    }
    const bool ct = !strcmp(team, "CT");
    const char *enemy = ct ? "TERRORIST" : "CT";
    ref_params_t view{}; memcpy(view.simorg, eye, 12); view.cl_viewangles[1] = eye[3]; radar::CalcRefdef(&view);

    const auto frame = [&](HSPRITE sprite = 0) {
        glClearColor(.42f, .47f, .52f, 1); glClear(GL_COLOR_BUFFER_BIT);
        g_sets = g_draws = g_boxes = 0;
        list.pfnSPR_Set(sprite ? sprite : green, 25, 75, 25); (sprite == opaque ? list.pfnSPR_DrawHoles : list.pfnSPR_DrawAdditive)(0, 0, 0, nullptr);
        list.pfnFillRGBA(60, 40, 2, 2, 250, 0, 0, 235); list.pfnFillRGBA(20, 90, 1, 6, 250, 0, 0, 235); list.pfnFillRGBA(18, 96, 5, 1, 230, 110, 25, 245);
        list.pfnSPR_Set(other, 255, 160, 0); list.pfnSPR_DrawAdditive(0, 10, 700, nullptr);
        list.pfnFillRGBA(10, 20, 30, 4, 255, 160, 0, 235);   // not the radar any more
        return Shot();
    };
    const auto offset = [&](float forward, float right, float up) { const float a = eye[3] * 3.14159265f / 180; return std::array<float, 3>{eye[0] + cosf(a) * forward + sinf(a) * right, eye[1] + sinf(a) * forward - cosf(a) * right, eye[2] + up}; };

    Check(frame() == frame() && g_sets == 2 && g_draws == 2 && g_boxes == 4, "radar_style 0 leaves the game's radar alone");
    g_vars["radar_style"].value = 1;
    GLuint before; glGenTextures(1, &before); glBindTexture(GL_TEXTURE_2D, before); glMatrixMode(GL_MODELVIEW); glLoadIdentity(); glTranslatef(3, 4, 5);
    const auto empty = frame();
    Check(g_sets == 1 && g_draws == 1 && g_boxes == 1, "the green radar and its dots are gone, and nothing else is");
    GLint bound, mode; float matrix[16]; glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound); glGetIntegerv(GL_MATRIX_MODE, &mode); glGetFloatv(GL_MODELVIEW_MATRIX, matrix);
    Check(bound == static_cast<GLint>(before) && mode == GL_MODELVIEW && matrix[12] == 3 && !glIsEnabled(GL_BLEND) && glGetError() == 0, "the game's drawing state is put back");
    Check(frame(opaque) == empty && g_draws == 1, "the game's solid radar is replaced too");

    Message().Byte(1).Text(team).Send("TeamInfo");
    for (int i = 2; i <= 6; i++) Message().Byte(i).Text(enemy).Send("TeamInfo");
    for (int i = 2; i <= 6; i++) { const auto p = offset(200.f * i - 500, 300, 0); Message().Byte(i).Place(p.data()).Send("Radar"); g_entities[i].player = 1; g_entities[i].curstate.messagenum = 7; memcpy(&g_entities[i].origin, p.data(), 12); }
    Check(frame() == empty, "enemies never appear, not even right beside you");
    const auto bomb = offset(500, -300, 0);
    Message().Place(bomb.data()).Byte(0).Send("BombDrop"); for (int i = 0; i < 6; i++) { g_now += .1f; if (ct) Check(frame() == empty, "a CT never sees the bomb"); }
    if (!ct) { g_now += 7; bool seen = false; for (int i = 0; i < 10; i++) { g_now += .1f; seen |= frame() != empty; } Check(seen, "a T sees the dropped bomb"); }
    Message().Send("BombPickup"); Check(frame() == empty, "and it goes away when picked up");
    const auto hostage = offset(-400, 500, 0);
    Message().Byte(1).Byte(1).Place(hostage.data()).Send("HostagePos"); Check((frame() == empty) != ct, "only CTs see hostages");
    Message().Byte(1).Send("HostageK"); g_now += 10; Check(frame() == empty, "a dead hostage goes away");

    Message().Byte(7).Text(team).Send("TeamInfo"); Check(frame() == empty, "a teammate whose place is not known yet is left out");
    const auto mate = offset(600, 100, 0); Message().Byte(7).Place(mate.data()).Send("Radar"); const auto withMate = frame();
    Check(withMate != empty, "a teammate appears");
    // Where exactly? 600 ahead and 100 to the right, turned the way you look.
    if (g_vars["radar_rotate"].value == 1 && g_vars["radar_x"].value == 0 && g_vars["radar_y"].value == 0) {
        double sx = 0, sy = 0; int n = 0;
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) if (const size_t i = (static_cast<size_t>(H - 1 - y) * W + x) * 3; memcmp(&withMate[i], &empty[i], 3)) { sx += x + .5; sy += y + .5; n++; }
        const float r = floorf(H * g_vars["radar_scale"].value / 10), px = r / g_vars["radar_range"].value;
        Check(n && fabs(sx / n - (12 + r + 100 * px)) < 1 && fabs(sy / n - (12 + r - 600 * px)) < 1, "in the right place");
    }
    Message().Byte(7).Byte(1).Send("ScoreAttrib"); Check(frame() == empty, "and not when dead"); Message().Byte(7).Byte(0).Send("ScoreAttrib");
    const auto farAway = offset(9000, 0, 0); Message().Byte(7).Place(farAway.data()).Send("Radar"); g_now += 5; const auto edge = frame(); Check(edge != empty, "far away stays on the edge");
    for (std::vector<uint8_t> cut : {std::vector<uint8_t>{}, {7}, {7, 1, 2}}) for (const char *m : messages) { Message broken; broken.data = cut; broken.Send(m); }
    g_heard = 0; for (const char *m : messages) Message().Byte(1).Send(m); Check(g_heard == 10, "the game still hears every message");
    Message().Byte(1).Text(team).Send("TeamInfo"); Message().Byte(1).Byte(0).Send("ScoreAttrib");

    // A picture with a bit of everything.
    const struct { float forward, right, up; int flags; } friends[] = {{500, 350, 0, 0}, {-250, -420, 200, 0}, {150, -700, -200, 0}, {5000, 2000, 0, 0}, {-500, 200, 0, ct ? 4 : 2}};
    for (int i = 0; i < 5; i++) { const auto p = offset(friends[i].forward, friends[i].right, friends[i].up); Message().Byte(8 + i).Text(team).Send("TeamInfo"); Message().Byte(8 + i).Byte(friends[i].flags).Send("ScoreAttrib"); Message().Byte(8 + i).Place(p.data()).Send("Radar"); }
    Message().Byte(7).Text(enemy).Send("TeamInfo");
    if (ct) Message().Byte(1).Byte(2).Place(hostage.data()).Send("HostagePos"); else Message().Place(bomb.data()).Byte(1).Send("BombDrop");
    g_now += .31f; Save(out + ".ppm", frame(), 480);
    LARGE_INTEGER f, a, b; QueryPerformanceFrequency(&f); glFinish(); QueryPerformanceCounter(&a);
    for (int i = 0; i < 200; i++) { list.pfnSPR_Set(green, 25, 75, 25); list.pfnSPR_DrawAdditive(0, 0, 0, nullptr); }
    glFinish(); QueryPerformanceCounter(&b);
    printf("%s: %d failed, %.3f ms per frame\n", argv[2], g_failed, (b.QuadPart - a.QuadPart) * 1000.0 / f.QuadPart / 200);
    return g_failed != 0;
}
