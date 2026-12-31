// Runs Valve's own client file with a stand-in engine, lets Oxet's HUD read what it draws, checks every number and saves pictures.
//   hud_view "C:\Program Files (x86)\Steam\steamapps\common\Half-Life" <output name> [width height] [setting=value ...]
// It loads the game's real client_orig.dll, and works with the one from steam_legacy and the one from today's game. Nothing in the game's folder is changed.
#include "hud.h"
#include "buymenu.h"
#include "chat.h"
#include "damage.h"
#include "messages.h"
#include "killfeed.h"
#include "looks.h"
#include "letters.h"
#include "scope.h"
#include "scoreboard.h"
#include "stats.h"
#include "weapon_list.h"
#include "net_api.h"
#include "effects.h"
#include "gl_2d.h"
#include "setting.h"
#include "FileSystem.h"
#include "event_args.h"
#include "usercmd.h"
#include "triangleapi.h"
#include "r_efx.h"

#include <chrono>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <utility>

#undef clamp   // the SDK has a macro with this name

namespace {
std::string g_game;
int W = 1920, H = 1080, g_failed, g_checks;
void Check(bool ok, const std::string &what) { g_checks++; if (!ok) { g_failed++; printf("FAILED  %s\n", what.c_str()); } }
std::map<std::string, cvar_t> g_vars;
std::map<std::string, void (*)()> g_commands;
std::map<std::string, pfnUserMsgHook> g_hooks;
std::vector<std::string> g_typed;
char g_nothing[65536];
float g_now = 100;
// For the smoke: what the game asks the engine to draw.
std::map<std::string, void (*)(event_args_s *)> g_events;
model_s g_model;
TEMPENTITY g_stream[64];
int g_streams;
struct Ink { float r, g, b, a; };
std::vector<Ink> g_puffs;
cl_entity_t g_entities[33];
cvar_t *Var(const char *name, const char *value = "0") {
    const auto [it, made] = g_vars.try_emplace(name);
    if (made) { it->second.name = _strdup(name); it->second.string = _strdup(value); it->second.value = static_cast<float>(atof(value)); }
    return &it->second;
}

// ---------- the engine's pictures ----------
struct Picture { std::string name; int width = 256, height = 256; GLuint texture = 0; std::vector<Picture> frames; };   // frames: only for the hit marks, the others have one
std::vector<Picture> g_pictures(1);
struct { int sprite, r, g, b; } g_ink;
int g_drawn, g_lines, g_letters;   // what reached the engine
HSPRITE LoadSprite(const char *name) {
    for (size_t i = 1; i < g_pictures.size(); i++) if (g_pictures[i].name == name) return static_cast<HSPRITE>(i);
    Picture p; p.name = name;
    std::ifstream file(g_game + "/cstrike/" + name, std::ios::binary);
    std::vector<uint8_t> f((std::istreambuf_iterator<char>(file)), {});
    if (f.empty() && std::string(name).ends_with("_pain.spr")) {
        std::ifstream base(g_game + "/valve/" + name, std::ios::binary);
        f.assign((std::istreambuf_iterator<char>(base)), {});
        const size_t colours = f.size() > 42 ? f[40] | f[41] << 8 : 0;
        for (size_t at = 42 + colours * 3; at + 20 < f.size();) {
            Picture one; one.name = name; memcpy(&one.width, &f[at + 12], 4); memcpy(&one.height, &f[at + 16], 4); at += 20;
            std::vector<uint8_t> rgb;
            for (int i = 0; i < one.width * one.height; i++) { const auto *c = &f[42 + f[at + i] * 3]; rgb.insert(rgb.end(), c, c + 3); }
            glGenTextures(1, &one.texture); glBindTexture(GL_TEXTURE_2D, one.texture); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, one.width, one.height, 0, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
            at += static_cast<size_t>(one.width) * one.height;
            p.frames.push_back(one);
        }
        f.clear();
    }
    if (f.size() > 42) {
        const size_t colours = f[40] | f[41] << 8, frame = 42 + colours * 3;
        memcpy(&p.width, &f[frame + 12], 4); memcpy(&p.height, &f[frame + 16], 4);
        std::vector<uint8_t> rgb;
        for (int i = 0; i < p.width * p.height; i++) { const auto *c = &f[42 + f[frame + 20 + i] * 3]; rgb.insert(rgb.end(), c, c + 3); }
        glGenTextures(1, &p.texture); glBindTexture(GL_TEXTURE_2D, p.texture); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, p.width, p.height, 0, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
    }
    g_pictures.push_back(p);
    return static_cast<HSPRITE>(g_pictures.size()) - 1;
}
void Box(int x, int y, int w, int h) { glVertex2i(x, y); glVertex2i(x + w, y); glVertex2i(x + w, y + h); glVertex2i(x, y + h); }
struct Shown { int frame, x, y, r, g, b; bool operator==(const Shown &) const = default; };
std::vector<Shown> g_marks;        // the hit marks that reached the engine
const Picture &Frame(int sprite, int n) { const Picture &p = g_pictures[sprite]; return n >= 0 && n < static_cast<int>(p.frames.size()) ? p.frames[n] : p; }
void DrawSprite(int n, int x, int y, const rect_s *r) {
    const Picture &p = Frame(g_ink.sprite, n);
    const rect_s whole{0, p.width, 0, p.height};
    if (&p != &g_pictures[g_ink.sprite]) { g_marks.push_back({n, x, y, g_ink.r, g_ink.g, g_ink.b}); if (!r) r = &whole; }
    if (r && p.name.find("hud") != std::string::npos && (g_ink.r || g_ink.g || g_ink.b)) g_drawn++;
    if (!p.texture || !r) return;
    const float u0 = float(r->left) / p.width, v0 = float(r->top) / p.height, u1 = float(r->right) / p.width, v1 = float(r->bottom) / p.height;
    const int w = r->right - r->left, h = r->bottom - r->top;
    glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, p.texture); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE);
    glColor3ub(GLubyte(g_ink.r), GLubyte(g_ink.g), GLubyte(g_ink.b)); glBegin(GL_QUADS);
    glTexCoord2f(u0, v0); glVertex2i(x, y); glTexCoord2f(u1, v0); glVertex2i(x + w, y); glTexCoord2f(u1, v1); glVertex2i(x + w, y + h); glTexCoord2f(u0, v1); glVertex2i(x, y + h);
    glEnd(); glDisable(GL_TEXTURE_2D); glDisable(GL_BLEND);
}
void Fill(int x, int y, int w, int h, int r, int g, int b, int a) {
    if (w < 4 && y > H * 3 / 4) g_lines++;
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE); glColor4ub(GLubyte(r), GLubyte(g), GLubyte(b), GLubyte(a)); glBegin(GL_QUADS); Box(x, y, w, h); glEnd(); glDisable(GL_BLEND);
}
// The engine's letters. It forgets a colour after using it once.
struct Said { std::string text; int x, y, r, g, b; bool operator==(const Said &) const = default; };
std::vector<Said> g_said;
float g_textInk[3] = {1, 1, 1};
int TextTall() { return H < 600 ? 12 : H < 768 ? 13 : H < 1024 ? 14 : H < 1200 ? 20 : 24; }
void TextSize(const char *t, int *w, int *h) { *w = letters::Write(t, TextTall()).width - 2; *h = TextTall() + 1; }
int SayText(int x, int y, char *t) {
    const letters::Words words = letters::Write(t, TextTall());
    if (*t) g_said.push_back({t, x, y, int(lroundf(g_textInk[0] * 255)), int(lroundf(g_textInk[1] * 255)), int(lroundf(g_textInk[2] * 255))});
    for (int pass = 1; pass >= 0; pass--) {
        if (pass) glColor3f(0, 0, 0); else glColor3fv(g_textInk);
        glBegin(GL_QUADS); for (int j = 0; j < words.height; j++) for (int i = 0; i < words.width; i++) if (words.ink[size_t(j) * words.width + i] > 127) Box(x + i + pass, y + j + pass, 1, 1); glEnd();
    }
    g_textInk[0] = g_textInk[1] = g_textInk[2] = 1;
    return x + words.width - 2;
}
// The letters of the chat. These keep the last colour the engine was given.
struct Letter { int x, y, letter, r, g, b; bool operator==(const Letter &) const = default; };
std::vector<Letter> g_letters2;
const letters::Words &Glyph(int letter) {
    static std::map<int, letters::Words> known;
    const auto [at, made] = known.try_emplace(letter);
    if (made) at->second = letters::Write(chat::Utf8(std::wstring(1, static_cast<wchar_t>(letter))), TextTall());
    return at->second;
}
int DrawLetter(int x, int y, int letter, unsigned) {
    const letters::Words &w = Glyph(letter);
    g_letters2.push_back({x, y, letter, int(lroundf(g_textInk[0] * 255)), int(lroundf(g_textInk[1] * 255)), int(lroundf(g_textInk[2] * 255))});
    for (int pass = 1; pass >= 0; pass--) {
        if (pass) glColor3f(0, 0, 0); else glColor3fv(g_textInk);
        glBegin(GL_QUADS); for (int j = 0; j < w.height; j++) for (int i = 0; i < w.width; i++) if (w.ink[size_t(j) * w.width + i] > 127) Box(x + i + pass, y + j + pass, 1, 1); glEnd();
    }
    return w.width - 2;
}
int __fastcall LetterHeight(void *, void *, unsigned) { return TextTall(); }
void __fastcall LetterWidth(void *, void *, unsigned, int letter, int *before, int *wide, int *after) { *before = 0; *wide = Glyph(letter).width - 2; *after = 0; }
struct { const char *name; int team; } g_players[] = {{nullptr, 0}, {"You", 2}, {"Viktor", 1}, {"L\xC3\xA9on", 2}, {"xX_a_very_long_player_name_Xx", 1}, {"Watcher", 3}};
void __fastcall ScreenSize(void *, void *, int *w, int *h) { *w = W; *h = H; }
void __fastcall BaseSize(void *, void *, int *w, int *h) { *w = 640; *h = 480; }
void FillBlend(int x, int y, int w, int h, int r, int g, int b, int a) { glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); glColor4ub(GLubyte(r), GLubyte(g), GLubyte(b), GLubyte(a)); glBegin(GL_QUADS); Box(x, y, w, h); glEnd(); glDisable(GL_BLEND); }
client_sprite_t *List(char *path, int *count) {
    std::ifstream f(g_game + "/cstrike/" + path);
    std::vector<client_sprite_t> out;
    for (std::string line; std::getline(f, line);) {
        std::istringstream s(line.substr(0, line.find("//")));
        std::string name, sprite; int size, l, t, w, h;
        if (!(s >> name >> size >> sprite >> l >> t >> w >> h)) continue;
        client_sprite_t p{}; strcpy(p.szName, name.c_str()); strcpy(p.szSprite, sprite.c_str()); p.iRes = size; p.rc = {l, l + w, t, t + h};
        out.push_back(p);
    }
    *count = static_cast<int>(out.size());
    if (out.empty()) return nullptr;
    auto *copy = static_cast<client_sprite_t *>(malloc(out.size() * sizeof(client_sprite_t)));
    memcpy(copy, out.data(), out.size() * sizeof(client_sprite_t));
    return copy;
}

// ---------- everything else the file asks for ----------
template <int N> void *Nothing() { return g_nothing; }
template <int Slot, class... A> int __fastcall Quiet(void *, void *, A...) { return 0; }
template <int Slot, size_t... N> void *Pick(int count, std::index_sequence<N...>) {
    void *all[] = {[]<size_t... M>(std::index_sequence<M...>) { return reinterpret_cast<void *>(&Quiet<Slot, decltype((void)M, 0)...>); }(std::make_index_sequence<N>{})...};
    return all[count];
}
template <size_t... S> void FillTable(void **table, const char *counts, std::index_sequence<S...>) { ((table[S] = Pick<static_cast<int>(S)>(counts[S] - '0', std::make_index_sequence<10>{})), ...); }
// The two functions the scope's lines are drawn with.
struct { HSPRITE sprite; wrect_t from; } g_crosshair;   // the picture the engine shows in the middle
struct Rect { int x0, y0, x1, y1, r, g, b, a; bool operator==(const Rect &) const = default; };
std::vector<Rect> g_rects;
int g_rectInk[4];
void __fastcall RectColour(void *, void *, int r, int g, int b, int a) { g_rectInk[0] = r; g_rectInk[1] = g; g_rectInk[2] = b; g_rectInk[3] = a; }
void __fastcall FillRect_(void *, void *, int x0, int y0, int x1, int y1) { const int *c = g_rectInk; g_rects.push_back({x0, y0, x1, y1, c[0], c[1], c[2], c[3]}); FillBlend(x0, y0, x1 - x0, y1 - y0, c[0], c[1], c[2], c[3]); }
int g_asks;                 // how often someone asked if the scoreboard is open
void *g_isOpen;
bool __fastcall IsOpen(void *self, void *) { g_asks++; return reinterpret_cast<bool(__fastcall *)(void *, void *)>(g_isOpen)(self, nullptr); }
void *g_surfaceTable[116], **g_surface = g_surfaceTable;
void *Engine(const char *name, int *) { return strcmp(name, "VGUI_Surface026") ? nullptr : &g_surface; }
using Factory = void *(*)(const char *, int *);
Factory Load(const std::string &path) {
    HMODULE m = LoadLibraryExA(path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!m) { printf("%s did not load, error %lu\n", path.c_str(), GetLastError()); exit(1); }
    return reinterpret_cast<Factory>(GetProcAddress(m, "CreateInterface"));
}
LONG WINAPI Crashed(EXCEPTION_POINTERS *e) {
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) return EXCEPTION_CONTINUE_SEARCH;
    printf("CRASHED at client_orig.dll + %lX\n", e->ContextRecord->Eip - reinterpret_cast<DWORD>(GetModuleHandleA("client_orig.dll"))); fflush(stdout);
    TerminateProcess(GetCurrentProcess(), 3);
    return 0;
}
void Send(const char *name, const std::vector<int> &bytes) {
    std::vector<uint8_t> d;
    for (int b : bytes) d.push_back(static_cast<uint8_t>(b));
    if (g_hooks.count(name)) g_hooks[name](name, static_cast<int>(d.size()), d.data()); else Check(false, std::string("the game listens to ") + name);
}
}

// Where things are in Valve's client_orig.dll, and in hw.dll for the last three.
struct Version {
    DWORD stamp;
    const char *name;
    DWORD start, viewport, quiet[3], card, windows, team, letters, fov, engine;
    DWORD state, latency, loss, status;
    const char *surface;
    DWORD score, scoreFace, scoreMake, players, list, mine, columns;   // the scoreboard's list of functions, where its second one is, what makes it, what the game remembers of each player, the functions it gives its windows, your team, and where the board keeps two console settings
};
constexpr Version kVersions[] = {
    {0x5F28CDE0, "steam_legacy", 0x26890, 0x10067C, {0x28140, 0x28150, 0x28160}, 0x13D5A8, 0x145558, 0x12F44A, 0x125648, 0x121588, 0x125CC0,
     0x1059AE0, 0x16C9D0, 0x105DE10, 0x64940, "1000121144" "4431142221" "1021146114" "1122112212" "2261110020" "1110001010" "9115240410" "1111111212" "4420002222" "1101644201" "133011810", 0xCC2A4, 268, 0x2A360, 0x12EBF8, 0xE6010, 0x100DF4, 0x43C},
    {0x657762F5, "today's game", 0x2E630, 0x1101DC, {0x2E3E0, 0x2E3D0, 0x2E4A0}, 0x12EA18, 0x139F58, 0x125802, 0x11BC60, 0x117BA0, 0x117920,
     0x1408DE0, 0x32E5C8, 0x140E880, 0x1DAD60, "1000121144" "4431142221" "1021146114" "1122122212" "2261110020" "1110001010" "9115240410" "1111111212" "4420002222" "1101644201" "1112221133" "011810", 0xCAA8C, 276, 0x31410, 0x124FB8, 0xEE040, 0x11095C, 0x444}};

int main(int argc, char **argv) {
    if (argc < 3) { puts("hud_view <Half-Life folder> <output name> [width height] [setting=value ...]"); return 2; }
    AddVectoredExceptionHandler(1, Crashed);
    g_game = argv[1]; const std::string out = argv[2];
    int next = 3;
    if (argc > 4 && isdigit(static_cast<unsigned char>(*argv[3]))) { W = atoi(argv[3]); H = atoi(argv[4]); next = 5; }

    HWND window = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, W, H, nullptr, nullptr, nullptr, nullptr);
    HDC dc = GetDC(window);
    PIXELFORMATDESCRIPTOR pf{sizeof pf, 1, PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER, PFD_TYPE_RGBA, 24};
    SetPixelFormat(dc, ChoosePixelFormat(dc, &pf), &pf);
    wglMakeCurrent(dc, wglCreateContext(dc));
    const auto gen = reinterpret_cast<void(APIENTRY *)(GLsizei, GLuint *)>(wglGetProcAddress("glGenFramebuffers")); const auto bind = reinterpret_cast<void(APIENTRY *)(GLenum, GLuint)>(wglGetProcAddress("glBindFramebuffer"));
    const auto genR = reinterpret_cast<void(APIENTRY *)(GLsizei, GLuint *)>(wglGetProcAddress("glGenRenderbuffers")); const auto bindR = reinterpret_cast<void(APIENTRY *)(GLenum, GLuint)>(wglGetProcAddress("glBindRenderbuffer"));
    const auto store = reinterpret_cast<void(APIENTRY *)(GLenum, GLenum, GLsizei, GLsizei)>(wglGetProcAddress("glRenderbufferStorage")); const auto attach = reinterpret_cast<void(APIENTRY *)(GLenum, GLenum, GLenum, GLuint)>(wglGetProcAddress("glFramebufferRenderbuffer"));
    GLuint fb, rb; gen(1, &fb); bind(0x8D40, fb); genR(1, &rb); bindR(0x8D41, rb); store(0x8D41, GL_RGBA8, W, H); attach(0x8D40, 0x8CE0, 0x8D41, rb);
    glViewport(0, 0, W, H); glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0, W, H, 0, -1, 1); glMatrixMode(GL_MODELVIEW); glLoadIdentity(); glTranslatef(0, 0, .25f);

    SetDllDirectoryA(g_game.c_str());
    auto *dll = reinterpret_cast<BYTE *>(LoadLibraryA((g_game + "/cstrike/cl_dlls/client_orig.dll").c_str()));
    if (!dll) { printf("client_orig.dll did not load, error %lu\n", GetLastError()); return 1; }
    const DWORD stamp = reinterpret_cast<const IMAGE_NT_HEADERS32 *>(dll + reinterpret_cast<const IMAGE_DOS_HEADER *>(dll)->e_lfanew)->FileHeader.TimeDateStamp; const Version *known = nullptr;
    for (const Version &one : kVersions) if (one.stamp == stamp) known = &one;
    if (!known) { puts("a version of the game this does not know"); return 1; }
    const Version &v_ = *known; printf("%s\n", v_.name);
    const auto get = [&](const char *n) { return GetProcAddress(reinterpret_cast<HMODULE>(dll), n); };

    static cl_enginefunc_t engine;
    for (void **p = reinterpret_cast<void **>(&engine), **end = p + sizeof engine / 4; p < end; p++) *p = reinterpret_cast<void *>(Nothing<0>);
    // The functions for smoke. Real ones, because the game uses what they answer.
    static triangleapi_t triangles; static efx_api_t temporary;
    for (void **p = reinterpret_cast<void **>(&triangles), **end = p + sizeof triangles / 4; p < end; p++) *p = reinterpret_cast<void *>(Nothing<2>);
    for (void **p = reinterpret_cast<void **>(&temporary), **end = p + sizeof temporary / 4; p < end; p++) *p = reinterpret_cast<void *>(Nothing<3>);
    triangles.Color4f = [](float r, float g, float b, float a) { g_puffs.push_back({r * 255, g * 255, b * 255, a * 255}); };
    triangles.LightAtPoint = [](float *, float *v) { v[0] = v[1] = v[2] = 120; }; triangles.BoxInPVS = [](float *, float *) { return 1; };
    // A camera in the middle of the world that looks along x. Puffs outside its view are not drawn.
    triangles.GetMatrix = [](const int which, float *m) {
        const float view[] = {0, 0, -1, 0, -1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1}, lens[] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1.002f, -1, 0, 0, -8.008f, 0};
        memcpy(m, which == GL_PROJECTION_MATRIX ? lens : view, sizeof view);
    };
    temporary.R_DefaultSprite = [](float *, int, float) -> TEMPENTITY * { return g_streams < 64 ? &g_stream[g_streams++] : nullptr; };
    engine.pfnHookEvent = [](char *n, void (*f)(event_args_s *)) { g_events[n] = f; };
    engine.GetSpritePointer = [](HSPRITE s) -> const model_s * { strcpy(g_model.name, g_pictures[s].name.c_str()); g_model.numframes = 2; return &g_model; };
    engine.COM_ExpandFilename = [](const char *name, char *out, int size) { snprintf(out, size, "%s\\valve\\%s", g_game.c_str(), name); return GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES ? 1 : 0; };
    engine.pfnAngleVectors = [](const float *, float *f, float *r, float *u) { const float x[] = {1, 0, 0}, y[] = {0, -1, 0}, z[] = {0, 0, 1}; if (f) memcpy(f, x, 12); if (r) memcpy(r, y, 12); if (u) memcpy(u, z, 12); };
    engine.pfnRandomFloat = [](float a, float b) { return a + (b - a) * rand() / RAND_MAX; }; engine.pfnRandomLong = reinterpret_cast<decltype(engine.pfnRandomLong)>(+[](int a, int b) { return a + rand() % (b - a + 1); });
    static void *api[128]; for (void *&p : api) p = reinterpret_cast<void *>(Nothing<1>);
    static void *demo[8]; for (void *&p : demo) p = reinterpret_cast<void *>(+[] { return 0; });   // no demo is playing
    engine.pTriAPI = &triangles; engine.pEfxAPI = &temporary; engine.pEventAPI = reinterpret_cast<event_api_s *>(api); engine.pDemoAPI = reinterpret_cast<demo_api_s *>(demo); engine.pNetAPI = reinterpret_cast<net_api_s *>(api);
    engine.pfnRegisterVariable = [](char *n, char *v, int) { return Var(n, v); }; engine.pfnGetCvarPointer = [](const char *n) { return Var(n); };
    engine.pfnGetCvarFloat = [](char *n) { return Var(n)->value; }; engine.pfnGetCvarString = [](char *n) { return Var(n)->string; };
    engine.Cvar_SetValue = [](char *n, float v) { Var(n)->value = v; };
    engine.pfnAddCommand = reinterpret_cast<decltype(engine.pfnAddCommand)>(+[](char *n, void (*f)()) { g_commands[n] = f; return 1; });
    engine.Cmd_Argc = [] { return static_cast<int>(g_typed.size()); }; engine.Cmd_Argv = [](int i) { return const_cast<char *>(g_typed.at(i).c_str()); };
    engine.pfnSPR_Load = LoadSprite; engine.pfnSPR_GetList = List;
    engine.pfnSPR_Frames = [](HSPRITE) { return 8; }; engine.pfnSPR_Height = [](HSPRITE s, int n) { return Frame(s, n).height; }; engine.pfnSPR_Width = [](HSPRITE s, int n) { return Frame(s, n).width; };
    engine.pfnSPR_Set = [](HSPRITE s, int r, int g, int b) { g_ink = {s, r, g, b}; };
    engine.pfnSPR_Draw = engine.pfnSPR_DrawHoles = engine.pfnSPR_DrawAdditive = DrawSprite;
    engine.pfnSetCrosshair = [](HSPRITE s, wrect_t from, int, int, int) { g_crosshair = {s, from}; };
    engine.pfnFillRGBA = Fill; engine.pfnFillRGBABlend = FillBlend;
    engine.pfnDrawString = [](int x, int y, const char *t, int r, int g, int b) { g_letters++; if (!strcmp(t, ":")) { glColor3ub(GLubyte(r), GLubyte(g), GLubyte(b)); glBegin(GL_QUADS); Box(x + 2, y + 6, 4, 4); Box(x + 2, y + 15, 4, 4); glEnd(); } return 8; };
    engine.pfnDrawConsoleString = SayText; engine.pfnDrawConsoleStringLen = TextSize; engine.pfnDrawSetTextColor = [](float r, float g, float b) { g_textInk[0] = r; g_textInk[1] = g; g_textInk[2] = b; };
    engine.pfnVGUI2DrawCharacter = DrawLetter;
    engine.pfnGetScreenInfo = [](SCREENINFO *s) { s->iWidth = W; s->iHeight = H; s->iFlags = 1; s->iCharHeight = 16; for (short &w : s->charWidths) w = 8; return 1; };
    engine.pfnHookUserMsg = [](char *n, pfnUserMsgHook f) { g_hooks[n] = f; return 1; };
    engine.GetClientTime = [] { return g_now; }; engine.GetLocalPlayer = [] { return &g_entities[1]; }; engine.GetEntityByIndex = [](int i) { return &g_entities[i & 31]; };
    engine.pfnGetPlayerInfo = [](int i, hud_player_info_t *p) { memset(p, 0, sizeof *p); if (i < 6) p->name = const_cast<char *>(g_players[i].name); p->thisplayer = i == 1; };
    engine.pfnGetGameDirectory = []() -> const char * { return "cstrike"; }; engine.pfnGetLevelName = []() -> const char * { return "maps/de_dust2.bsp"; };
    engine.GetMaxClients = [] { return 32; }; engine.IsSpectateOnly = [] { return 0; };
    engine.COM_LoadFile = [](char *, int, int *n) -> byte * { if (n) *n = 0; return nullptr; };
    engine.COM_ParseFile = [](char *, char *t) -> char * { *t = 0; return nullptr; };
    static std::string console; engine.pfnConsolePrint = [](const char *t) { console += t; };
    g_entities[1].index = 1; g_entities[1].player = 1;
    Var("hud_draw", "1"); Var("crosshair", "1");

    static cl_enginefunc_t list; list = engine;
    effects::SetEngine(&engine); effects::Register();
    hud::SetEngine(&engine); hud::Register(); hud::WrapEngine(&list);
    killfeed::SetEngine(&engine); killfeed::Register(); killfeed::WrapEngine(&list); chat::SetEngine(&engine); chat::Register(); chat::WrapEngine(&list); damage::SetEngine(&engine); damage::Register(); damage::WrapEngine(&list); messages::SetEngine(&engine); messages::Register(); messages::WrapEngine(&list); weapon_list::SetEngine(&engine); weapon_list::Register(); weapon_list::WrapEngine(&list); scoreboard::SetEngine(&engine); scoreboard::Register(); scoreboard::WrapEngine(&list); effects::WrapEngine(&list); scope::WrapEngine(&list); buymenu::SetEngine(&engine); buymenu::Register(); buymenu::WrapEngine(&list); scope::SetEngine(&engine); scope::Register(); stats::SetEngine(&engine); stats::Register();
    reinterpret_cast<int (*)(cl_enginefunc_t *, int)>(get("Initialize"))(&list, CLDLL_INTERFACE_VERSION);
    effects::HookSmoke(); scoreboard::Hook();

    // The file wants the game's menu library to be there. Its own windows are not needed here, so what it asks of them answers with nothing.
    if (strlen(v_.surface) == 109) FillTable(g_surfaceTable, v_.surface, std::make_index_sequence<109>{}); else FillTable(g_surfaceTable, v_.surface, std::make_index_sequence<116>{});
    g_surfaceTable[32] = reinterpret_cast<void *>(ScreenSize);   // the killfeed's places depend on both
    g_surfaceTable[8] = reinterpret_cast<void *>(RectColour); g_surfaceTable[9] = reinterpret_cast<void *>(FillRect_);
    g_surfaceTable[62] = reinterpret_cast<void *>(LetterHeight); g_surfaceTable[63] = reinterpret_cast<void *>(LetterWidth);
    g_surfaceTable[82] = reinterpret_cast<void *>(BaseSize);
    SetCurrentDirectoryA(g_game.c_str());
    const Factory files = Load(g_game + "\\FileSystem_Stdio.dll"), vgui = Load(g_game + "\\vgui2.dll"), menu = Load(g_game + "\\valve\\cl_dlls\\GameUI.dll");
    auto *fs = static_cast<IFileSystem *>(files("VFileSystem009", nullptr)); fs->Mount();
    fs->AddSearchPath((g_game + "\\cstrike").c_str(), "GAME"); fs->AddSearchPath((g_game + "\\valve").c_str(), "DEFAULTGAME"); fs->AddSearchPath((g_game + "\\platform").c_str(), "PLATFORM");
    Factory all[] = {Engine, vgui, files, menu};
    reinterpret_cast<void(__fastcall *)(void *, void *, Factory *, int)>(dll + v_.start)(dll + v_.viewport, nullptr, all, 4);
    for (DWORD at : v_.quiet) { DWORD old; VirtualProtect(dll + at, 8, PAGE_EXECUTE_READWRITE, &old); memcpy(dll + at, "\x31\xC0\xC3", 3); }
    *reinterpret_cast<void **>(dll + v_.card) = reinterpret_cast<void *>(+[]() -> void * { return nullptr; });
    reinterpret_cast<void (*)()>(get("HUD_Init"))();
    reinterpret_cast<int (*)()>(get("HUD_VidInit"))();
    void *&windows = *reinterpret_cast<void **>(dll + v_.windows);
    void *const gameWindows = windows;
    windows = *reinterpret_cast<void **>(dll + v_.windows + 4) = nullptr;
    static void *quiet[100], **quietTable = quiet; for (void *&q : quiet) q = reinterpret_cast<void *>(&Quiet<0>);
    quiet[3] = reinterpret_cast<void *>(+[] { return 1; });   // "yes, text may be drawn now"
    quiet[5] = reinterpret_cast<void *>(&Quiet<0, int, int>);   // told about every death

    client_data_t me{}; me.iWeaponBits = 1u << 31; me.fov = 90;
    using Pixels = std::vector<uint8_t>;
    const auto redraw = [&] {
        g_now += .02f; reinterpret_cast<int (*)(client_data_t *, float)>(get("HUD_UpdateClientData"))(&me, g_now);
        // Sky, a wall and sand, so the picture has bright and dark places.
        glClearColor(.42f, .47f, .52f, 1); glClear(GL_COLOR_BUFFER_BIT); glBegin(GL_QUADS);
        glColor3f(.62f, .53f, .38f); Box(0, H / 3, W / 2, H / 3); glColor3f(.28f, .24f, .2f); Box(W / 2, H / 3, W / 2, H / 3); glColor3f(.76f, .67f, .5f); Box(0, H * 2 / 3, W / 3, H / 3); glColor3f(.5f, .43f, .31f); Box(W / 3, H * 2 / 3, W / 3, H / 3); glColor3f(.16f, .15f, .14f); Box(W * 2 / 3, H * 2 / 3, W, H / 3); glEnd();
        g_drawn = g_lines = g_letters = 0; g_said.clear(); g_letters2.clear(); g_rects.clear(); g_marks.clear(); windows = &quietTable;
        hud::BeforeRedraw(); killfeed::BeforeRedraw(); chat::BeforeRedraw(&g_surface); damage::BeforeRedraw(); messages::BeforeRedraw(&g_surface); weapon_list::SetWeapons(me.iWeaponBits); weapon_list::BeforeRedraw(); scope::BeforeRedraw(&g_surface); reinterpret_cast<int (*)(float, int)>(get("HUD_Redraw"))(g_now, 0); scope::AfterRedraw(); damage::AfterRedraw(); hud::AfterRedraw(); killfeed::AfterRedraw(); chat::AfterRedraw(); messages::AfterRedraw(); weapon_list::AfterRedraw(false); stats::AfterRedraw(); buymenu::AfterRedraw(0); scoreboard::AfterRedraw();
        if (g_crosshair.sprite) { const wrect_t &r = g_crosshair.from; const auto ink = g_ink; g_ink = {g_crosshair.sprite, 255, 255, 255}; DrawSprite(0, (W - (r.right - r.left)) / 2, (H - (r.bottom - r.top)) / 2, &g_crosshair.from); g_ink = ink; }   // the engine shows this one
        windows = nullptr;
        Pixels p(static_cast<size_t>(W) * H * 3); glPixelStorei(GL_PACK_ALIGNMENT, 1); glReadPixels(0, 0, W, H, GL_RGB, GL_UNSIGNED_BYTE, p.data());
        return p;
    };
    const auto save = [&](const char *name, const Pixels &p) {
        if (FILE *f = fopen((out + "_" + name + ".ppm").c_str(), "wb")) { fprintf(f, "P6 %d %d 255\n", W, H); for (int y = H - 1; y >= 0; y--) fwrite(&p[static_cast<size_t>(y) * W * 3], 1, static_cast<size_t>(W) * 3, f); fclose(f); }
    };
    const auto weapon = [&](const char *name, int ammo, int slot, int id, int carried, int clip) {
        std::vector<int> w(name, name + strlen(name)); for (int b : {0, ammo, 200, 255, 255, slot, 1, id, 0}) w.push_back(b);
        Send("WeaponList", w); me.iWeaponBits |= 1 << id; redraw();
        if (ammo != 255) Send("AmmoX", {ammo, carried});
        Send("CurWeapon", {1, id, clip});
    };
    const auto money = [&](int m, int show) { Send("Money", {m & 255, m >> 8 & 255, 0, 0, show}); };
    using namespace hud;
    const auto is = [](const Reading &r, int number, int second = -1) { return r.shown && r.number == number && r.second == second; };

    redraw(); Send("InitHUD", {}); Send("ResetHUD", {}); redraw();
    Send("Health", {100}); Send("Battery", {75, 0}); Send("ArmorType", {1}); money(3450, 0); Send("RoundTime", {105, 0}); Send("ShowTimer", {});
    weapon("weapon_ak47", 2, 0, 28, 90, 30);
    g_now += 10;
    save("game", redraw());
    const int theirs = g_drawn;
    Check(theirs >= 18 && g_lines == 1 && g_letters == 1, "hud_style 0 leaves the game's HUD alone");
    Check(!LastState().part[kHealth].shown, "and reads nothing");

    // The game's own HUD, changed. Moving one part must leave every other pixel of the screen alone.
    const auto set = [&](const char *n, float v) { Check(g_vars.count(n) != 0, std::string("there is a setting ") + n); g_vars[n].value = v; };
    const auto box = [&](const Pixels &x, const Pixels &y) {   // where the lowest part of two pictures differs: left, top, right, bottom
        std::array<int, 4> r{W, H, 0, 0};
        for (int j = H * 3 / 4; j < H; j++) for (int i = 0; i < W; i++) if (memcmp(&x[(size_t(H - 1 - j) * W + i) * 3], &y[(size_t(H - 1 - j) * W + i) * 3], 3)) r = {std::min(r[0], i), std::min(r[1], j), std::max(r[2], i + 1), std::max(r[3], j + 1)};
        return r;
    };
    const auto still = [&] { g_now -= .02f; return redraw(); };   // the same moment again
    for (int i = 0; i < 100; i++) { g_now += .1f; redraw(); }   // until nothing glows any more
    const Pixels own = still();
    const auto standard = [&] { for (const char *n : SettingNames()) g_vars[n].value = Setting::Find(n)->Normal(); };
    Var("hud_draw")->value = 0; const Pixels empty = still(); Var("hud_draw")->value = 1;
    {
        set("hud_health_alpha", 254); const Pixels same = still(); int most = 0; for (size_t i = 0; i < own.size(); i++) most = std::max(most, abs(own[i] - same[i]));
        Check(most <= 6, "held back and drawn again, it looks the same, off by " + std::to_string(most)); standard();
        set("hud_health_x", 70); const Pixels moved = still(); save("game_moved", moved); auto r = box(own, moved);
        Check(r[0] >= 12 && r[0] < 18, "health is gone from its old place, " + std::to_string(r[0]) + " " + std::to_string(r[1]) + " " + std::to_string(r[2])); if (W > 1000) Check(r[2] > W * .6f && r[2] < W * .8f && r[1] > H - 50, "and is to the right now, " + std::to_string(r[2])); standard();
        set("hud_ammo_scale", 2); const Pixels before = still(); set("hud_ammo_red", 0); set("hud_ammo_green", 200); set("hud_ammo_blue", 255); set("hud_same_color", 0); const Pixels big = still(); save("game_big", big); r = box(empty, big);
        r = box(empty, big); Check(r[3] <= H - 6, "bigger ammo stays on the screen, " + std::to_string(r[2]) + " " + std::to_string(r[3])); Check(before != big, "and has its own colour");
        Check(box(own, big)[0] > W - 420 && box(own, big)[1] > H - 160, "changing the ammo touches nothing else"); standard(); set("hud_red", 80); set("hud_green", 255); set("hud_blue", 120); set("hud_scale", 1.6f); set("hud_money_x", 50); set("hud_money_y", 0); set("hud_timer_x", 50); set("hud_timer_y", 0); set("hud_health_y", 90); money(5200, 1); redraw(); save("game_all", still());
        g_now += 20; money(3450, 0); redraw(); g_now += 20; standard();
        set("hud_timer_alpha", 0); r = box(own, redraw()); Check(LastState().part[kTimer].shown, "an invisible part is still read"); standard();
        Check(glGetError() == 0, "no drawing errors");
        redraw(); Check(g_drawn == theirs && g_lines == 1 && g_letters == 1, "back to normal settings, the game draws its HUD itself again");
    }

    Send("RoundTime", {105, 0}); redraw();
    Var("hud_style")->value = 1;
    for (int i = next; i < argc; i++) if (char *eq = strchr(argv[i], '=')) { const std::string n(argv[i], eq); if (!g_vars.count(n)) { printf("no setting %s\n", n.c_str()); return 2; } g_vars[n].value = static_cast<float>(atof(eq + 1)); }
    GLuint before; glGenTextures(1, &before); glBindTexture(GL_TEXTURE_2D, before);
    const Pixels normal = redraw(); save("oxet", normal);
    const State &now = LastState();
    GLint bound, mode; float matrix[16]; glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound); glGetIntegerv(GL_MATRIX_MODE, &mode); glGetFloatv(GL_MODELVIEW_MATRIX, matrix);
    Check(mode == GL_MODELVIEW && matrix[14] == .25f && !glIsEnabled(GL_BLEND) && glGetError() == 0, "the game's drawing state is put back");
    Check(g_drawn == 1 && !g_lines && !g_letters, "the game's numbers are gone, and its flashlight stays");
    Check(is(now.part[kHealth], 100) && now.part[kHealth].mood == Reading::kNormal, "health");
    Check(is(now.part[kArmor], 75) && now.part[kArmor].icon == 1, "armour with a helmet");
    Check(is(now.part[kAmmo], 30, 90) && now.part[kAmmo].icon == 0, "ammo");
    Check(is(now.part[kMoney], 3450) && !now.change.shown, "money");
    Check(now.part[kTimer].shown && now.part[kTimer].number == 1 && now.part[kTimer].second >= 20 && now.part[kTimer].second < 60, "timer");

    Send("ArmorType", {0}); redraw(); Check(now.part[kArmor].icon == 0, "armour without a helmet");
    Send("Health", {9}); Send("Battery", {0, 0}); money(1950, 1); redraw(); const Pixels hurt = redraw(); save("hurt", hurt);
    Check(is(now.part[kHealth], 9) && now.part[kHealth].mood == Reading::kRed, "low health is red");
    Check(is(now.part[kArmor], 0) && now.part[kArmor].flash > .3f, "a number that just changed is brighter");
    Check(now.change.shown && now.change.number == -1500 && now.part[kMoney].number == 1950, "money you spent");
    money(5200, 1); redraw(); save("earned", redraw()); Check(now.change.shown && now.change.number == 3250 && now.part[kMoney].number == 5200, "money you got");
    g_now += 20; redraw(); Check(!now.change.shown && now.part[kArmor].flash < .05f, "both go away again");
    g_now += 55; bool red = false, plain = false; for (int i = 0; i < 40; i++) { redraw(); g_now += .05f; (now.part[kTimer].mood == Reading::kRed ? red : plain) = true; }
    Check(now.part[kTimer].number == 0 && now.part[kTimer].second > 0 && red && plain, "the timer blinks red at the end, like the game's");
    Send("RoundTime", {65, 0}); redraw(); Check(now.part[kTimer].number == 1 && now.part[kTimer].second <= 5, "1:05 and not 1:5");

    weapon("weapon_hegrenade", 12, 3, 4, 1, 255); redraw(); save("grenade", redraw()); Check(is(now.part[kAmmo], 1) && now.part[kAmmo].icon == 1, "a grenade");
    weapon("weapon_c4", 14, 4, 6, 1, 255); redraw(); Check(is(now.part[kAmmo], 1) && now.part[kAmmo].icon == 2, "the bomb");
    weapon("weapon_knife", 255, 2, 29, 0, 255); redraw(); Check(!now.part[kAmmo].shown && now.part[kHealth].shown, "the knife has no ammo");
    weapon("weapon_m249", 3, 0, 20, 200, 100); redraw(); Check(is(now.part[kAmmo], 100, 200), "three numbers on both sides");
    Send("CurWeapon", {1, 20, 0}); redraw(); Check(is(now.part[kAmmo], 0, 200), "an empty gun");
    Send("HideWeapon", {8 | 16 | 32}); redraw(); Check(!now.part[kHealth].shown && !now.part[kArmor].shown && !now.part[kTimer].shown && !now.part[kMoney].shown, "what the server hides stays hidden"); Send("HideWeapon", {0});
    Var("hud_draw")->value = 0; redraw(); Check(!now.part[kHealth].shown && !now.part[kAmmo].shown, "hud_draw 0 hides Oxet's HUD too"); Var("hud_draw")->value = 1;
    const unsigned bits = me.iWeaponBits; me.iWeaponBits = 0; redraw(); Check(!now.part[kHealth].shown && now.part[kTimer].shown && now.above > 0 && now.below > 0, "spectating leaves room for the two bars"); me.iWeaponBits = bits;

    // A smoke grenade, set off by the game itself. A puff made by hand is not enough: the real ones carry another name.
    {
        const auto smoke = [&](const char *event, int burst, float x, float y, float z) {
            *reinterpret_cast<void **>(dll + v_.card) = reinterpret_cast<void *>(+[] { return 1; });   // "yes, a graphics card draws this"
            event_args_t args{}; args.origin[0] = x; args.origin[1] = y; args.origin[2] = z; args.iparam1 = 4; args.iparam2 = burst;
            srand(5); g_streams = 0; for (TEMPENTITY &t : g_stream) t = {};
            Check(g_events.count(event) != 0, std::string("the game listens to ") + event); g_events[event](&args);
            g_puffs.clear(); for (int i = 0; i < 3; i++) { g_now += .1f; reinterpret_cast<void (*)()>(get("HUD_DrawTransparentTriangles"))(); }
            *reinterpret_cast<void **>(dll + v_.card) = reinterpret_cast<void *>(+[]() -> void * { return nullptr; });
        };
        const char *const grenade = "events/createsmoke.sc";
        const auto grey = [](float r, float g, float b) { return r > 150 && r < 180 && fabsf(r - g) < 1 && fabsf(r - b) < 1; };
        const auto purple = [](float r, float g, float b) { return fabsf(r - 200) < 16 && fabsf(g - 30) < 4 && fabsf(b - 240) < 17; };
        const auto each = [&](auto is) { return !g_puffs.empty() && std::all_of(g_puffs.begin(), g_puffs.end(), [&](const Ink &i) { return is(i.r, i.g, i.b); }); };
        const auto eachStream = [&](auto is) { return g_streams > 0 && std::all_of(g_stream, g_stream + g_streams, [&](const TEMPENTITY &t) { const auto &c = t.entity.curstate.rendercolor; return is(c.r, c.g, c.b); }); };
        smoke(grenade, 1, 400, 0, 0); printf("a grenade makes %zu puffs, the first is %.0f %.0f %.0f\n", g_puffs.size(), g_puffs.empty() ? 0 : g_puffs[0].r, g_puffs.empty() ? 0 : g_puffs[0].g, g_puffs.empty() ? 0 : g_puffs[0].b);
        Check(each(grey), "the cloud is grey by default");
        smoke(grenade, 0, 400, 0, 0); Check(eachStream(grey), "the stream is grey by default");
        g_vars["smoke_red"].value = 200; g_vars["smoke_green"].value = 30; g_vars["smoke_blue"].value = 240;
        const auto draw = [&] { g_puffs.clear(); reinterpret_cast<void (*)()>(get("HUD_DrawTransparentTriangles"))(); std::vector<float> thick; for (const Ink &i : g_puffs) thick.push_back(i.a); return thick; };
        const auto coloured = draw(); Check(each(purple), "a cloud that is already there gets the new colour");
        g_vars["smoke_red"].value = g_vars["smoke_green"].value = g_vars["smoke_blue"].value = 165;
        Check(draw() == coloured && each(grey), "and is exactly as thick as without it");
        g_vars["smoke_red"].value = 200; g_vars["smoke_green"].value = 30; g_vars["smoke_blue"].value = 240;
        smoke(grenade, 1, 400, 0, 0); Check(each(purple), "a new cloud too");
        smoke(grenade, 0, 400, 0, 0); Check(eachStream(purple), "and the stream");
        smoke("events/createexplo.sc", 0, 0, 0, 0); Check(eachStream(grey), "smoke of an explosion stays grey");
        g_commands.at("effects_reset")();
    }

    const auto area = [&](const Pixels &x, const Pixels &y) {
        std::array<int, 4> r{W, H, 0, 0};
        for (int j = 0; j < H; j++) for (int i = 0; i < W; i++) if (memcmp(&x[(size_t(H - 1 - j) * W + i) * 3], &y[(size_t(H - 1 - j) * W + i) * 3], 3)) r = {std::min(r[0], i), std::min(r[1], j), std::max(r[2], i + 1), std::max(r[3], j + 1)};
        return r;
    };
    const auto show = [](const char *what, const std::array<int, 4> &r) { printf("%s: %d to %d across, %d to %d down\n", what, r[0], r[2], r[1], r[3]); };
    // The killfeed: real deaths, sent to the game the way a server does.
    {
        for (int i = 1; i <= 5; i++) *reinterpret_cast<short *>(dll + v_.team + i * 116) = static_cast<short>(g_players[i].team);
        const auto kill = [&](int killer, int victim, bool head, const char *with) {
            std::vector<int> d{killer, victim, head}; for (const char *c = with; ; c++) { d.push_back(*c); if (!*c) break; }
            windows = &quietTable; Send("DeathMsg", d); windows = nullptr;
        };
        const auto normal_ = [&] { for (const char *n : killfeed::SettingNames()) g_vars[n].value = Setting::Find(n)->Normal(); };
        const auto count = [&](const Pixels &p, const std::array<int, 4> &r, int red, int green, int blue) { int n = 0; for (int j = r[1]; j < r[3]; j++) for (int i = r[0]; i < r[2]; i++) { const uint8_t *c = &p[(size_t(H - 1 - j) * W + i) * 3]; n += abs(c[0] - red) < 3 && abs(c[1] - green) < 3 && abs(c[2] - blue) < 3; } return n; };
        g_now += 30; normal_(); redraw(); const Pixels none = still();
        kill(2, 3, false, "awp"); kill(1, 2, true, "ak47"); kill(3, 3, false, "grenade"); kill(1, 4, false, "m4a1");
        const Pixels theirsFeed = still(); save("feed_game", theirsFeed); const std::vector<Said> said = g_said; const auto at = area(none, theirsFeed); show("the game's killfeed", at);
        for (const Said &s : said) printf("  %-30s %d %d  %d %d %d\n", s.text.c_str(), s.x, s.y, s.r, s.g, s.b);
        Check(said.size() == 7, "the game shows four lines, one without a killer");
        set("killfeed_background", 1); const Pixels held = still(); set("killfeed_background", 0);
        Check(g_said == said, "held back and drawn again, every name is where it was and in its own colour");
        set("killfeed_me", 1); set("killfeed_me_red", 10); set("killfeed_me_green", 255); set("killfeed_me_blue", 20); const Pixels boxed = still(); save("feed_me", boxed);
        Check(g_said == said, "a box around your kills moves nothing");
        { std::vector<int> has; for (const Said &s : said) if (s.text != "You") { const std::array<int, 4> line{at[0] - 12, s.y, W, s.y + TextTall()}; has.push_back(count(boxed, line, 10, 255, 20) > 40); }
          Check(has == std::vector<int>({0, 0, 1, 0, 1}), "only your own kills have a box, not other kills or a suicide"); }
        normal_(); set("killfeed_ct_red", 1); set("killfeed_ct_green", 2); set("killfeed_ct_blue", 3); set("killfeed_t_red", 4); still();
        for (const Said &s : g_said) Check(s.text == "Viktor" || s.text[0] == 'x' ? s.r == 4 && s.g == 64 : s.r == 1 && s.g == 2 && s.b == 3, "each team has its colour, " + s.text);
        normal_(); set("killfeed_x", 0); const auto left = area(none, still()); show("left", left); Check(left[0] < 40 && left[2] < W / 2 + 60, "it moves to the left, and nothing stays behind");
        set("killfeed_x", 50); set("killfeed_y", 100); const auto down = area(none, still()); show("down", down); Check(down[3] < H && down[3] > H * 3 / 4 && abs(down[0] + down[2] - W) < 8, "it moves to the bottom, in the middle");
        normal_(); set("killfeed_scale", 1.5f); set("killfeed_me", 1); const Pixels big = still(); save("feed_big", big); const auto bigger = area(none, big); show("bigger", bigger); Check(g_said.empty() && bigger[2] <= W && (bigger[3] - bigger[1]) > 1.35f * (at[3] - at[1]) && bigger[1] >= 0, "bigger, and still on the screen");
        Check(glGetError() == 0, "no drawing errors in the killfeed");
        set("killfeed_scale", 2.5f); set("killfeed_y", 50); set("killfeed_background", 120); save("feed_huge", still());
        normal_(); set("killfeed_scale", .7f); save("feed_small", still());
        // Other text on the screen has to stay, with its own colour and nobody else's.
        normal_(); set("killfeed_me", 1);
        { killfeed::BeforeRedraw(); g_said.clear(); char a[] = "a chat line", b[] = "more of it"; list.pfnDrawSetTextColor(1, 0, 0); const int end = list.pfnDrawConsoleString(10, 300, a); list.pfnDrawConsoleString(end, 300, b); killfeed::AfterRedraw();
          Check(g_said.size() == 2 && g_said[0].text == a && g_said[0].r == 255 && g_said[0].g == 0 && g_said[1].g == 255 && g_said[1].x == end, "other text is drawn as always"); }
        // How long a line stays.
        g_now += 30; normal_(); redraw(); kill(2, 3, false, "awp"); g_now += 5; redraw(); const size_t early = g_said.size(); g_now += 2; redraw(); Check(early == 2 && g_said.empty(), "a line stays six seconds");
        set("killfeed_time", 12); kill(2, 3, false, "awp"); g_now += 10; redraw(); const size_t late = g_said.size(); g_now += 3; redraw(); Check(late == 2 && g_said.empty(), "or as long as you say");
        // Your kill has gone, and someone else's is the only one left.
        normal_(); g_now += 30; redraw(); kill(1, 2, false, "ak47"); g_now += 4; redraw(); kill(2, 3, false, "awp"); g_now += 3; set("killfeed_me", 1); set("killfeed_me_red", 10); set("killfeed_me_green", 255); set("killfeed_me_blue", 20);
        const Pixels one = redraw(); Check(g_said.size() == 2 && count(one, {W / 2, 0, W, H / 4}, 10, 255, 20) == 0, "the box goes away with your kill");
        kill(1, 5, false, "teammate"); kill(0, 1, false, "world"); const Pixels odd = still(); save("feed_odd", odd); Check(g_said.size() == 5, "killing a teammate and falling to your death are shown too");
        g_typed = {"killfeed_t_color", "9", "8", "7"}; g_commands.at("killfeed_t_color")(); Check(Var("killfeed_t_red")->value == 9 && Var("killfeed_t_blue")->value == 7, "killfeed_t_color sets all three");
        g_commands.at("killfeed_reset")(); Check(Var("killfeed_t_red")->value == 255 && Var("killfeed_me")->value == 0, "killfeed_reset");
        g_now += 30; redraw();
    }

    // The chat: real messages, sent the way a server does.
    {
        *reinterpret_cast<unsigned *>(dll + v_.letters) = 5;   // the game's letters. It got none, because there is no menu here
        Var("con_color", "255 180 30");
        const auto say = [&](int who, const std::string &format, const std::string &text) {
            std::vector<int> d{who}; for (const std::string &part : {format, std::string(), text, std::string(), std::string()}) { for (char c : part) d.push_back(static_cast<unsigned char>(c)); d.push_back(0); }
            windows = &quietTable; Send("SayText", d); windows = nullptr;
        };
        const std::string everyone = "\x02%s1 :  %s2", team = "\x01(Terrorist) \x03%s1\x01 :  %s2";
        const auto normal_ = [&] { for (const char *n : chat::SettingNames()) g_vars[n].value = Setting::Find(n)->Normal(); };
        const auto quietNow = [&] { for (int i = 0; i < 8; i++) { g_now += 70; redraw(); } };
        const auto words = [&] {   // the letters on the screen as lines, without the black ones below them
            std::vector<Said> out;
            for (const Letter &l : g_letters2) {
                if (!l.r && !l.g && !l.b) continue;
                if (out.empty() || out.back().y != l.y || out.back().r != l.r || out.back().g != l.g || out.back().b != l.b) out.push_back({"", l.x, l.y, l.r, l.g, l.b});
                out.back().text += chat::Utf8(std::wstring(1, static_cast<wchar_t>(l.letter)));
            }
            return out;
        };
        normal_(); quietNow(); Check(g_letters2.empty(), "no chat yet"); const Pixels none = still();
        say(1, everyone, "nice shot"); say(2, everyone, "rush B, no stop"); say(4, team, "\xD0\xBF\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82"); say(3, "\x04[Server]\x01 Round draw, %s2", "money back");
        const Pixels theirChat = still(); save("chat_game", theirChat); const std::vector<Letter> game = g_letters2; const std::vector<Said> lines = words(); const auto at = area(none, theirChat); show("the game's chat", at);
        for (const Said &l : lines) printf("  %-34s %d %d  %d %d %d\n", l.text.c_str(), l.x, l.y, l.r, l.g, l.b);
        Check(lines.size() == 9 && lines[0].text == "You" && lines[0].r == 153 && lines[2].text == "Viktor" && lines[2].g == 64, "the game shows its chat with names in team colours");
        // How it was found: a killfeed that is not the game's own kept the colours of the chat to itself.
        g_vars["killfeed_me"].value = 1; still(); Check(g_letters2 == game, "a changed killfeed leaves the chat's colours alone"); g_vars["killfeed_me"].value = 0;
        set("chat_background", 1); still(); Check(g_letters2 == game, "held back and drawn again, every letter is where it was and in its own colour");
        g_vars["killfeed_me"].value = 1; still(); Check(g_letters2 == game, "also together with a changed killfeed"); g_vars["killfeed_me"].value = 0;
        set("chat_background", 140); save("chat_plate", still()); normal_();
        set("chat_red", 1); set("chat_green", 2); set("chat_blue", 3); still(); { bool ok = true; const auto now2 = words(); for (size_t i = 0; i < lines.size() && i < now2.size(); i++) ok &= lines[i].r == 255 && lines[i].g == 180 ? now2[i].r == 1 && now2[i].g == 2 && now2[i].b == 3 : now2[i] == lines[i]; Check(ok && now2.size() == lines.size(), "chat_color changes the text, and not names or colours a server chose"); }
        Var("con_color")->string = _strdup("10 20 30"); still(); { const auto now2 = words(); Check(now2.size() == lines.size() && now2[1].r == 1 && now2[0] == lines[0], "also when the console has another colour"); } normal_(); set("chat_background", 1); still(); { const auto now2 = words(); Check(now2.size() == lines.size() && now2[1].r == 10 && now2[1].b == 30, "which stays when you choose none"); } Var("con_color")->string = _strdup("255 180 30");
        normal_(); set("chat_t_red", 7); set("chat_ct_blue", 8); still(); { const auto now2 = words(); Check(now2.size() == lines.size() && now2[2].r == 7 && now2[0].b == 8 && now2[1] == lines[1], "names have the colours you choose"); }
        // Places.
        normal_(); set("chat_y", 0); const auto up = area(none, still()); show("top", up); Check(up[1] >= 10 && up[1] < 20 && up[0] < 20 && up[3] < H / 3, "it moves to the top, and nothing stays behind");
        set("chat_x", 100); const auto right = area(none, still()); show("right", right); Check(right[2] <= W && right[2] > W - 20 && right[0] > W / 3, "and to the right"); { const auto now2 = words(); bool ok = now2.size() == lines.size(); for (size_t i = 0; ok && i < lines.size(); i++) ok = now2[i].text == lines[i].text; Check(ok, "with all of its text"); }
        const std::string novel = "this is a very long message that goes on and on, because some people like to explain every detail of the last round to everyone who still wants to read it, and even to those who do not";
        say(3, everyone, novel); say(2, everyone, std::string(180, 'W'));
        normal_(); const Pixels longs = still(); save("chat_long", longs); show("long messages, the game's own", area(none, longs));
        set("chat_x", 50); const auto middle = area(none, still()); show("long messages from the middle", middle); Check(middle[0] >= 0 && middle[2] <= W, "a long message still fits");
        for (const float big : {.5f, 1.5f, 3.f}) {
            normal_(); set("chat_scale", big); const Pixels p = still(); save(big < 1 ? "chat_small" : big < 2 ? "chat_big" : "chat_huge", p); const auto a2 = area(none, p); show("resized", a2);
            Check(g_letters2.empty() && a2[0] >= 5 && a2[2] <= W && a2[1] >= 5 && a2[3] <= at[1] + 5 * TextTall() + 4, "another size stays on the screen and above your health, " + std::to_string(big));
        }
        set("chat_scale", 1.5f); set("chat_x", 100); set("chat_y", 30); set("chat_background", 120); save("chat_moved", still());
        Check(glGetError() == 0, "no drawing errors in the chat");
        // Text of something else, right after the chat, must go through with its own colour.
        normal_(); quietNow(); say(1, everyone, "hi"); set("chat_red", 9);
        { int x = 0, y = 0; still(); const auto now2 = words(); if (!now2.empty()) { x = now2[0].x; y = now2[0].y; } g_letters2.clear(); chat::BeforeRedraw(&g_surface); char empty_[] = "";
          list.pfnDrawConsoleString(10, y, empty_); list.pfnDrawSetTextColor(0, 0, 0); int end = x; for (const char *c = "hi"; *c; c++) end += list.pfnVGUI2DrawCharacter(end, y, *c, 5); list.pfnDrawSetTextColor(1, 1, 1); end = x; for (const char *c = "hi"; *c; c++) end += list.pfnVGUI2DrawCharacter(end, y, *c, 5);
          list.pfnDrawSetTextColor(0, 1, 0); list.pfnVGUI2DrawCharacter(64, 128, 'Z', 5); const size_t passed = g_letters2.size(); const Letter z = passed ? g_letters2[0] : Letter{}; chat::AfterRedraw();
          Check(passed == 1 && z == Letter{64, 128, 'Z', 0, 255, 0} && g_letters2.size() == 5, "other letters after the chat go straight through"); }
        // The line you type in.
        const auto typed = [&] { int x = 8, y = 0; chat::PlaceTyping(&x, &y); return std::pair(x, y); };
        normal_(); still(); Check(typed() == std::pair(8, 0), "the line you type in stays where the game has it"); set("chat_typing", 1); still(); { const auto [x, y] = typed(); printf("typing at %d %d, messages at %d\n", x, y, at[1]); Check(x == 10 && y < words()[0].y - TextTall() && y > words()[0].y - 2 * TextTall(), "or right above the messages"); Check(g_letters2.size() == game.size() || !g_letters2.empty(), "which stay as they are"); }
        set("chat_y", 0); set("chat_x", 100); still(); { const auto [x, y] = typed(); Check(y >= 5 && y < words()[0].y - TextTall() && x < W * .65f, "it comes along, with room to type"); }
        // How long they stay.
        normal_(); quietNow(); say(1, everyone, "one"); say(1, everyone, "two"); g_now += 4; redraw(); const size_t early = words().size(); g_now += 2; redraw(); const size_t later = words().size(); Check(early == 4 && later == 2, "the oldest goes after five seconds, " + std::to_string(early) + " " + std::to_string(later));
        quietNow(); set("chat_time", 20); redraw(); say(1, everyone, "one"); g_now += 18; redraw(); const size_t stays = words().size(); g_now += 3; redraw(); Check(stays == 2 && words().empty(), "or as long as you say");
        Var("hud_saytext_time")->value = 5; set("chat_time", 5); redraw(); Check(Var("hud_saytext_time")->value == 5, "and back to the game's own");
        // What the game hides stays hidden.
        say(1, everyone, "secret"); set("chat_red", 9); Var("hud_saytext")->value = Var("hud_saytext_internal")->value = 0; still(); Check(g_letters2.empty(), "hud_saytext 0 hides the chat, whatever you set"); Var("hud_saytext")->value = Var("hud_saytext_internal")->value = 1; still(); Check(!g_letters2.empty(), "and 1 shows it again");
        g_typed = {"chat_ct_color", "9", "8", "7"}; g_commands.at("chat_ct_color")(); Check(Var("chat_ct_red")->value == 9 && Var("chat_ct_blue")->value == 7, "chat_ct_color sets all three");
        g_commands.at("chat_reset")(); Check(Var("chat_ct_red")->value == 153 && Var("chat_red")->value == 255, "chat_reset"); quietNow();
    }

    // Where you were hit from. The game works out the side from where you look and where it came from.
    {
        const auto normal_ = [&] { for (const char *n : damage::SettingNames()) g_vars[n].value = Setting::Find(n)->Normal(); };
        const auto hit = [&](int x, int y) {   // from there, in steps of an eighth
            std::vector<int> d{0, 40, 2, 0, 0, 0}; for (int v : {x * 8, y * 8, 0}) { d.push_back(v & 255); d.push_back(v >> 8 & 255); }
            Send("Damage", d);
        };
        const auto quietNow = [&] { for (int i = 0; i < 60; i++) { g_now += .1f; redraw(); } };
        const auto freshly = [&](int x, int y) { quietNow(); hit(x, y); return still(); };
        const auto before_ = engine.COM_LoadFile;
        engine.COM_LoadFile = [](char *name, int, int *n) -> byte * {
            std::ifstream file(g_game + "/valve/" + name, std::ios::binary); if (!file) return nullptr;
            const std::vector<char> f((std::istreambuf_iterator<char>(file)), {}); byte *b = static_cast<byte *>(malloc(f.size() + 1)); memcpy(b, f.data(), f.size()); if (n) *n = static_cast<int>(f.size()); return b;
        };
        engine.COM_FreeFile = [](void *b) { free(b); };
        Send("Health", {100}); normal_(); quietNow(); Check(g_marks.empty(), "no hit marks before you are hit"); const Pixels none = still();
        constexpr int kFrom[4][2] = {{900, 0}, {0, -900}, {-900, 0}, {0, 900}};   // in front, right, behind, left
        std::vector<Shown> theirs_[4];
        for (int i = 0; i < 20; i++) { g_now += .1f; redraw(); }
        for (int s = 0; s < 4; s++) { const Pixels p = freshly(kFrom[s][0], kFrom[s][1]); theirs_[s] = g_marks; if (!s) { save("hit_game", p); show("the game's mark in front", area(none, p)); } for (const Shown &m : g_marks) printf("  side %d: picture %d at %d %d, %d %d %d\n", s, m.frame, m.x, m.y, m.r, m.g, m.b); Check(g_marks.size() == 1 && g_marks[0].frame == s, "the game shows one mark, on the right side"); }
        // Held back and drawn again must be the same. 254 is as good as solid.
        set("damage_alpha", 254); for (int s = 0; s < 4; s++) { const Pixels p = freshly(kFrom[s][0], kFrom[s][1]); int most = 0; normal_(); const Pixels own_ = freshly(kFrom[s][0], kFrom[s][1]); set("damage_alpha", 254); for (size_t i = 0; i < p.size(); i++) most = std::max(most, abs(p[i] - own_[i])); Check(most <= 6 && area(none, p) == area(none, own_), "held back and drawn again, a mark looks the same, off by " + std::to_string(most)); }
        normal_(); set("damage_distance", .5f); { const auto a = area(none, freshly(900, 0)); show("closer", a); Check(a[3] > H / 2 - 60 && a[3] <= H / 2, "closer to the middle"); }
        normal_(); set("damage_scale", 2); set("damage_red", 0); set("damage_green", 120); set("damage_blue", 255); { const Pixels p = freshly(0, 900); save("hit_big", p); const auto a = area(none, p); show("bigger, from the left", a); Check(a[2] < W / 2 && a[3] - a[1] > 180, "twice as big and on the same side"); int blue_ = 0, red_ = 0; for (size_t i = 0; i < p.size(); i += 3) { blue_ += p[i + 2] > none[i + 2] + 60; red_ += p[i] > none[i]; } Check(blue_ > 500 && !red_, "and in your colour"); }
        // The same red, once from the game's picture and once from Oxet's copy of it.
        normal_(); set("damage_scale", 1); { const Pixels a = freshly(900, 0); set("damage_blue", 1); const Pixels b = freshly(900, 0); int most = 0; for (size_t i = 0; i < a.size(); i++) most = std::max(most, abs(a[i] - b[i])); Check(area(none, b)[2] > 0 && most <= 8, "Oxet's copy looks like the game's picture, off by " + std::to_string(most)); }
        normal_(); set("damage_alpha", 0); Check(area(none, freshly(900, 0))[2] == 0, "invisible");
        normal_(); set("damage_style", 1);
        for (int s = 0; s < 4; s++) { const Pixels p = freshly(kFrom[s][0], kFrom[s][1]); const auto a = area(none, p); if (!s) save("hit_arc", p); show("an arc", a); const int cx = (a[0] + a[2]) / 2 - W / 2, cy = (a[1] + a[3]) / 2 - H / 2; Check(g_marks.empty() && (s == 0 ? cy < 0 && abs(cx) < 3 : s == 1 ? cx > 0 && abs(cy) < 3 : s == 2 ? cy > 0 && abs(cx) < 3 : cx < 0 && abs(cy) < 3), "an arc on the right side, in place of the game's"); }
        quietNow(); hit(900, 0); hit(0, -900); hit(-900, 0); hit(0, 900); set("damage_scale", 1.5f); save("hit_arcs", still()); int turns = 0; while (area(none, redraw())[2] > 0 && turns < 200) { g_now += .01f; turns++; } Check(turns > 3 && turns < 60, "arcs go away like the game's, after " + std::to_string(turns)); { normal_(); quietNow(); hit(900, 0); int t2 = 0; do { redraw(); g_now += .01f; t2++; } while (!g_marks.empty() && t2 < 200); Check(abs(t2 - turns) <= 3, "after the same time, " + std::to_string(t2)); }
        normal_(); quietNow(); Check(still() == none && glGetError() == 0, "nothing stays behind, and no drawing errors in the hit marks");
        set("damage_style", 1); Var("hud_draw")->value = 0; hit(900, 0); still(); Check(g_marks.empty(), "hud_draw 0 hides them too"); Var("hud_draw")->value = 1;
        g_typed = {"damage_color", "9", "8", "7"}; g_commands.at("damage_color")(); Check(Var("damage_red")->value == 9 && Var("damage_blue")->value == 7, "damage_color sets all three");
        g_commands.at("damage_reset")(); Check(Var("damage_red")->value == 255 && Var("damage_style")->value == 0, "damage_reset"); quietNow(); engine.COM_LoadFile = before_;
    }

    // The messages in the middle: sent the way a server does.
    {
        Var("scr_centertime", "2");
        const auto normal_ = [&] { for (const char *n : messages::SettingNames()) g_vars[n].value = Setting::Find(n)->Normal(); };
        const auto tell = [&](const std::string &text) { std::vector<int> d{4}; for (char c : text) d.push_back(static_cast<unsigned char>(c)); for (int i = 0; i < 5; i++) d.push_back(0); windows = &quietTable; Send("TextMsg", d); windows = nullptr; };
        const auto quietNow = [&] { for (int i = 0; i < 4; i++) { g_now += 20; redraw(); } };
        normal_(); quietNow(); g_letters2.clear(); const Pixels none = still(); Check(g_letters2.empty(), "no message yet");
        tell("Terrorists Win!"); const Pixels own_ = still(); save("said_game", own_); const std::vector<Letter> game = g_letters2; const auto at = area(none, own_); show("the game's message", at);
        Check(game.size() == 30 && game[0].letter == 'T' && !game[0].r && game[15].r == 255 && game[15].g == 180 && game[15].b == 30 && abs(game[0].y - H * 35 / 100) <= 1, "the game's message, first in black and then in orange");
        set("messages_background", 1); still(); Check(g_letters2 == game, "held back and drawn again, every letter is where it was and in its own colour");
        g_vars["chat_red"].value = 9; g_vars["killfeed_me"].value = 1; still(); Check(g_letters2 == game, "also together with a changed chat and killfeed"); g_vars["chat_red"].value = 255; g_vars["killfeed_me"].value = 0;
        normal_(); set("messages_red", 1); set("messages_green", 2); set("messages_blue", 3); still(); Check(g_letters2.size() == 30 && g_letters2[0] == game[0] && g_letters2[15] == Letter{game[15].x, game[15].y, 'T', 1, 2, 3}, "another colour");
        normal_(); set("messages_y", 0); { const auto a = area(none, still()); show("top", a); Check(a[1] < H / 40 && abs(a[0] + a[2] - W) < 8, "at the top, in the middle"); }
        set("messages_y", 100); set("messages_x", 100); { const auto a = area(none, still()); show("bottom right", a); Check(a[3] <= H && a[3] > H * .95f && a[2] <= W && a[2] > W * .95f && a[0] > W / 2, "in the bottom right corner, and nothing stays behind"); }
        normal_(); set("messages_scale", 2); set("messages_background", 130); { const Pixels p = still(); save("said_big", p); const auto a = area(none, p); show("bigger", a); Check(g_letters2.empty() && a[3] - a[1] > 1.7f * (at[3] - at[1]) && abs(a[0] + a[2] - W) < 8, "twice as big, in the middle"); }
        // More lines, and more than fits.
        normal_(); tell("The bomb has been planted!\rSecond line\r\rfourth"); const Pixels lines = still(); save("said_lines", lines); const std::vector<Letter> many = g_letters2; set("messages_background", 1); still(); Check(many.size() == 86 && g_letters2 == many, "more lines, also with an empty one, stay where they were, " + std::to_string(many.size()) + " " + std::to_string(g_letters2.size()));
        tell(std::string(110, 'W')); set("messages_scale", 3); { const auto a = area(none, still()); show("too wide", a); Check(W < 1300 || (a[0] >= 0 && a[2] <= W), "a very long message gets smaller until it fits"); }
        // Other text there, with other colours, has to go through.
        normal_(); set("messages_red", 9); g_letters2.clear(); messages::BeforeRedraw(&g_surface); const int y = H * 35 / 100; list.pfnDrawSetTextColor(0, 0, 0); int x = 50; x += list.pfnVGUI2DrawCharacter(x, y, 'A', 5); list.pfnVGUI2DrawCharacter(x, y, 'B', 5); list.pfnDrawSetTextColor(0, 1, 0); list.pfnVGUI2DrawCharacter(50, y, 'A', 5); list.pfnVGUI2DrawCharacter(x, y, 'B', 5); messages::AfterRedraw();
        Check(g_letters2 == std::vector<Letter>({{50, y, 'A', 0, 0, 0}, {x, y, 'B', 0, 0, 0}, {50, y, 'A', 0, 255, 0}, {x, y, 'B', 0, 255, 0}}), "other text at the same height is drawn as always");
        // How long they stay.
        normal_(); quietNow(); tell("one"); g_now += 1.8f; still(); const bool there = !g_letters2.empty(); g_now += .5f; still(); Check(there && g_letters2.empty(), "a message goes after two seconds");
        set("messages_time", 6); tell("two"); g_now += 5.5f; still(); const bool longer = !g_letters2.empty(); g_now += 1; still(); Check(longer && g_letters2.empty(), "or as long as you say"); Check(Var("scr_centertime")->value == 2, "without changing the game's own number");
        normal_(); quietNow(); Check(glGetError() == 0, "no drawing errors in the messages");
        g_typed = {"messages_color", "9", "8", "7"}; g_commands.at("messages_color")(); Check(Var("messages_red")->value == 9 && Var("messages_blue")->value == 7, "messages_color sets all three");
        g_commands.at("messages_reset")(); Check(Var("messages_red")->value == 255 && Var("messages_y")->value == 35, "messages_reset"); quietNow();
    }

    // The two other styles of Oxet's HUD.
    {
        const auto normal_ = [&] { for (const char *n : SettingNames()) g_vars[n].value = Setting::Find(n)->Normal(); };
        Send("Health", {100}); Send("Battery", {75, 0}); Send("ArmorType", {1}); money(3450, 0); weapon("weapon_ak47", 2, 0, 28, 90, 30); Send("RoundTime", {105, 0}); for (int i = 0; i < 100; i++) { g_now += .1f; redraw(); } Send("RoundTime", {105, 0}); redraw();
        normal_(); for (const char *n : {"health", "armor", "ammo", "money", "timer"}) set((std::string("hud_") + n + "_alpha").c_str(), 0); set("hud_style", 2); const Pixels nothing = still();
        const auto only = [&](Part part) { static constexpr const char *names[] = {"health", "armor", "ammo", "money", "timer"}; for (const char *n : names) set((std::string("hud_") + n + "_alpha").c_str(), !strcmp(n, names[part]) ? 255.f : 0.f); const auto a = area(nothing, still()); return a; };
        for (const int s : {2, 3}) {
            const std::string name = s == 2 ? "csgo" : "cs2";
            normal_(); set("hud_style", static_cast<float>(s)); save(("style_" + name).c_str(), still());
            Check(is(LastState().part[kHealth], 100) && g_drawn == 1 && !g_letters, name + ": the game's numbers are gone");
            std::array<int, 4> at[kParts]; for (int i = 0; i < kParts; i++) { at[i] = only(static_cast<Part>(i)); show((name + " part " + std::to_string(i)).c_str(), at[i]); }
            for (int i = 0; i < kParts; i++) for (int k = 0; k < i; k++) Check(at[i][0] + 50 * std::max(H, 1080) / 1080 >= at[k][2] || at[k][0] + 50 * std::max(H, 1080) / 1080 >= at[i][2] || at[i][1] >= at[k][3] || at[k][1] >= at[i][3], name + ": parts do not cover each other, " + std::to_string(i) + " " + std::to_string(k));
            for (const auto &a : at) Check(a[0] >= 0 && a[1] >= 0 && a[2] <= W && a[3] <= H && a[2] > a[0], name + ": on the screen");
            Check(at[kTimer][1] < 10 && abs(at[kTimer][0] + at[kTimer][2] - W) < 6, name + ": the timer is at the top in the middle");
            if (s == 2) Check(at[kHealth][0] < 4 && at[kHealth][3] >= H - 2 && at[kAmmo][2] >= W - 2 && at[kAmmo][3] >= H - 2 && at[kMoney][0] < 4 && at[kMoney][1] >= 128 && at[kMoney][3] < H / 2, "csgo: health in the left corner, ammo in the right one, money under the radar");
            else Check(at[kHealth][2] < W / 2 && at[kArmor][2] < W / 2 && at[kAmmo][0] > W / 2 && at[kAmmo][2] < W * (W < 1000 ? 5 : 4) / (W < 1000 ? 6 : 5) && at[kHealth][0] > W / 12 && at[kMoney][0] < W / 20 && at[kMoney][1] > (W < 1000 ? H / 2 : H * 3 / 4), "cs2: health and armor left of the middle, ammo right of it, money at the bottom left");
            normal_(); set("hud_style", static_cast<float>(s)); set("hud_health_x", 60); set("hud_health_y", 50); const auto moved = only(kHealth); show("moved", moved); Check(moved[1] > H / 3 && moved[3] < H * 2 / 3 && moved[0] > W / 3, name + ": a part goes where you put it"); Check(only(kAmmo) == at[kAmmo], name + ": and the others stay");
            normal_(); set("hud_style", static_cast<float>(s)); set("hud_scale", 3); for (int i = 0; i < kParts; i++) { const auto a = only(static_cast<Part>(i)); Check(a[0] >= 0 && a[2] <= W && a[1] >= 0 && a[3] <= H && a[2] > a[0], name + ": the biggest size stays on the screen, " + std::to_string(i) + ": " + std::to_string(a[0]) + " " + std::to_string(a[2]) + ", " + std::to_string(a[1]) + " " + std::to_string(a[3])); }
            normal_(); set("hud_style", static_cast<float>(s)); set("hud_red", 0); set("hud_green", 200); set("hud_blue", 255); save(("style_" + name + "_blue").c_str(), still());
            normal_(); set("hud_style", static_cast<float>(s)); const unsigned held = me.iWeaponBits; me.iWeaponBits = 0; redraw(); save(("style_" + name + "_dead").c_str(), still()); { const auto a = only(kTimer); Check(a[1] >= 10, name + ": spectating leaves room for the bar at the top"); } me.iWeaponBits = held; redraw();
        }
        normal_(); Var("hud_style")->value = 1; Check(glGetError() == 0, "no drawing errors in the other styles");
    }

    // Commands.
    g_typed = {"hud_color", "0", "200", "255"}; g_commands.at("hud_color")(); Check(Var("hud_red")->value == 0 && Var("hud_blue")->value == 255 && Var("hud_same_color")->value == 1, "hud_color sets every part");
    g_typed = {"hud_ammo_color", "255", "0", "0"}; g_commands.at("hud_ammo_color")();
    Check(Var("hud_same_color")->value == 0 && Var("hud_ammo_red")->value == 255 && Var("hud_health_red")->value == 0 && Var("hud_timer_blue")->value == 255, "a colour for one part leaves the others as they were");
    g_typed = {"hud_money_color", "255"}; console.clear(); g_commands.at("hud_money_color")(); Check(Var("hud_money_red")->value == 0 && !console.empty(), "a wrong colour explains itself and changes nothing");
    save("colours", redraw());
    LARGE_INTEGER f, a, b; QueryPerformanceFrequency(&f); redraw(); glFinish(); QueryPerformanceCounter(&a);
    for (int i = 0; i < 300; i++) { hud::BeforeRedraw(); windows = &quietTable; reinterpret_cast<int (*)(float, int)>(get("HUD_Redraw"))(g_now, 0); windows = nullptr; hud::AfterRedraw(); }
    glFinish(); QueryPerformanceCounter(&b);
    const double cost = (b.QuadPart - a.QuadPart) * 1000. / f.QuadPart / 300;
    console.clear(); g_commands.at("hud_help")(); puts(console.c_str());
    g_commands.at("hud_reset")(); redraw(); Check(Var("hud_style")->value == 0 && g_lines == 1 && g_letters == 1, "hud_reset gives back the game's own");
    // The scope of a sniper rifle.
    {
        int &fov = *reinterpret_cast<int *>(dll + v_.fov);
        const auto card = [&](bool yes) { *reinterpret_cast<void **>(dll + v_.card) = yes ? reinterpret_cast<void *>(+[] { return 1; }) : reinterpret_cast<void *>(+[]() -> void * { return nullptr; }); };
        const auto normal_ = [&] { for (const char *n : scope::SettingNames()) g_vars[n].value = Setting::Find(n)->Normal(); };
        const auto zoomIn = [&](int zoom) { Send("SetFOV", {zoom}); Send("CurWeapon", {1, 18, 10}); };
        const auto look = [&](int zoom) { zoomIn(zoom); const Pixels p = still(); const int seen = fov; Check(seen == zoom, "the zoom stays"); return p; };
        const auto old = [] { return g_crosshair.sprite > 0 && g_pictures[g_crosshair.sprite].name.find("sniper_scope") != std::string::npos; };
        weapon("weapon_awp", 1, 0, 18, 30, 10); set("scope_red", 255); set("scope_style", 1);
        look(90); Check(g_rects.empty() && !old(), "without a scope there are no lines"); look(55); Check(g_rects.empty(), "and none on rifles that only zoom a little"); normal_();
        for (const bool yes : {true, false}) {
            card(yes); normal_(); set("scope_red", 40);
            const Pixels game = look(40); save("scope_game", game); const std::vector<Rect> own_ = g_rects;
            Check(own_.size() == 8, "the game draws four lines and four black boxes, " + std::to_string(own_.size())); Check(old(), "and its old picture on top");
            if (own_.size() != 8) continue;
            const std::vector<Rect> black(own_.begin() + 4, own_.end());
            const auto ours = [&] { Check(g_rects.size() >= 4 && std::equal(black.begin(), black.end(), g_rects.end() - 4), "the black around the scope is exactly the game's"); return std::vector<Rect>(g_rects.begin(), g_rects.end() - 4); };
            set("scope_style", 1); save("scope_yours", still()); Check(!old(), "with yours the old picture goes, even while zoomed in");
            std::vector<Rect> l = ours(); Check(l.size() == 4 && l[0].r == 40, "four lines in your colour");
            const auto near_ = [](int p, int q) { return abs(p - q) <= 1; };
            for (const Rect &r : own_) if (&r - own_.data() < 4) Check(std::any_of(l.begin(), l.end(), [&](const Rect &m) { return r.x1 - r.x0 == 1 ? near_(m.x0, r.x0) && m.x1 - m.x0 == 1 && (r.y0 ? near_(m.y0, r.y0) : near_(m.y1, r.y1)) : near_(m.y0, r.y0) && m.y1 - m.y0 == 1 && (r.x0 ? near_(m.x0, r.x0) : near_(m.x1, r.x1)); }), "a line is within a pixel of where the game has it");
            look(90); look(40); Check(!old(), "it stays away after zooming again"); set("scope_style", 0); Check(still() == game && old(), "and the game's own comes back exactly");

            // Gaps. No gap means no hole, and nothing twice, so see-through lines are even.
            set("scope_style", 1); set("scope_thickness", 3); set("scope_alpha", 100);
            const auto covered = [&](const std::vector<Rect> &rects, int x, int y) { int n = 0; for (const Rect &r : rects) n += x >= r.x0 && x < r.x1 && y >= r.y0 && y < r.y1; return n; };
            for (const int gx : {0, 10}) for (const int gy : {0, 10}) for (const int tee : {0, 1}) for (const int edge : {0, 2}) {
                set("scope_gap_x", float(gx)); set("scope_gap_y", float(gy)); set("scope_t", float(tee)); set("scope_outline", float(edge)); still(); l = ours();
                bool once = true; for (int y = H / 2 - 60; y < H / 2 + 60; y++) for (int x = W / 2 - 60; x < W / 2 + 60; x++) once &= covered(l, x, y) <= 1;
                Check(once, "no spot is drawn twice");
                Check((covered(l, W / 2, H / 2) == 1) == (!gx || !gy), "without a gap the lines go through the middle");
                Check(covered(l, W / 2 - 5, H / 2) == (gx ? 0 : 1) && covered(l, W / 2 + 5, H / 2) == (gx ? 0 : 1), "the gap at the sides is yours"); Check(covered(l, W / 2, H / 2 + 5) == (gy ? 0 : 1), "and the one below");
                Check(covered(l, W / 2, H / 2 - 5) == (gy || tee ? 0 : 1), "and the one above");
                if (!tee && edge && !gx && !gy) save("scope_nogap", still());
            }
            // The dot has its own colour. Without lines it is all that is left.
            set("scope_length", 0); still(); Check(ours().empty(), "no lines and no dot: nothing at all");
            set("scope_dot", 6); set("scope_outline", 0); set("scope_dot_red", 10); set("scope_dot_green", 200); set("scope_dot_blue", 250); still(); l = ours();
            Check(l.size() == 1 && l[0] == Rect{W / 2 - 3, H / 2 - 3, W / 2 + 3, H / 2 + 3, 10, 200, 250, 255}, "only the dot, exactly in the middle, in its own colour");
            set("scope_length", 50); set("scope_outline", 1); set("scope_alpha", 255); set("scope_gap_x", 30); set("scope_gap_y", 5); save("scope_all", still());
            Check(g_surface == g_surfaceTable, "the engine has its own functions back");
        }
        // Something else that starts like the first line.
        Send("SetFOV", {90}); normal_(); set("scope_style", 1); g_rects.clear(); scope::BeforeRedraw(&g_surface); const auto box_ = [&](int a, int b, int c, int d) { reinterpret_cast<void(__thiscall *)(void *, int, int, int, int)>(g_surface[9])(&g_surface, a, b, c, d); };
        box_(W / 2, 0, W / 2 + 1, 100); box_(5, 5, 9, 9); box_(W / 2, 0, W / 2 + 1, 50); Check(g_rects.size() == 2, "other boxes are drawn as always"); scope::AfterRedraw(); Check(g_rects.size() == 3 && g_rects[2].y1 == 50, "and none gets lost");
        g_typed = {"scope_color", "1", "2", "3"}; g_commands.at("scope_color")(); Check(Var("scope_green")->value == 2, "scope_color sets all three"); g_typed = {"scope_dot_color", "4", "5", "6"}; g_commands.at("scope_dot_color")(); Check(Var("scope_dot_blue")->value == 6 && Var("scope_blue")->value == 3, "scope_dot_color only the dot's");
        g_typed = {"scope_gap", "0"}; g_commands.at("scope_gap")(); Check(!Var("scope_gap_x")->value && !Var("scope_gap_y")->value, "scope_gap sets both gaps");
        g_commands.at("scope_reset")(); Check(Var("scope_green")->value == 0 && Var("scope_gap_y")->value == 10, "scope_reset"); card(false); Send("CurWeapon", {1, 28, 30}); redraw();
    }

    // FPS and ping. First counting, with a clock of our own.
    {
        using namespace stats;
        const auto run = [](Meter &m, double from, double to, double fps, Meter::Now now) { int fresh = 0; for (int i = 0; from + i / fps < to; i++) fresh += m.Frame(from + i / fps, [&] { return now; }); return fresh; };
        Meter m; Check(run(m, 5, 5.4, 100, {true, .05f, 100, 0, 0}) == 0 && m.reading.number[kFps] == -1, "nothing is shown before it is known");
        const int fresh = run(m, 5.4, 9, 100, {true, .05f, 100, 2, 7}); Check(m.reading.number[kFps] >= 99 && m.reading.number[kFps] <= 101 && fresh >= 6 && fresh <= 8, "100 frames a second is 100 FPS, twice a second a new number, " + std::to_string(m.reading.number[kFps]) + " " + std::to_string(fresh));
        Check(m.reading.number[kPing] >= 39 && m.reading.number[kPing] <= 40 && m.reading.number[kLoss] == 2 && m.reading.number[kChoke] == 7, "ping without the time between two updates, like net_graph, " + std::to_string(m.reading.number[kPing]));
        run(m, 9, 12, 100, {true, .004f, 20, 0, -1}); Check(m.reading.number[kPing] == 0 && m.reading.number[kChoke] == -1, "ping is never below 0");
        Check(!m.Frame(40, [] { return Meter::Now{}; }) && m.reading.number[kFps] == -1, "loading a map is not a low FPS");
        run(m, 40.004, 42, 250, {false, 0, 0, 0, 0}); Check(m.reading.number[kFps] >= 248 && m.reading.number[kFps] <= 252 && m.reading.number[kPing] == -1, "without a server there is no ping");

        // The engine itself, both the one with OpenGL and the one without. It is only mapped, none of it runs except the one function that answers.
        for (const char *name : {"\\hw.dll", "\\sw.dll"}) {
            auto *file = reinterpret_cast<BYTE *>(LoadLibraryExA((g_game + name).c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES)); Check(file != nullptr, std::string("maps ") + name); if (!file) continue;
            const Choke c = FindChoke(reinterpret_cast<HMODULE>(file)); Check(c.mask && *c.mask == 63 && c.Percent() == 0, std::string("choke is found in ") + name); if (!c.mask) continue;
            // Let the engine's own function mark an update as choked, and see that Oxet notices. Its two other numbers: which update, and how many are kept.
            const bool old_ = c.step == 17080; const int size_ = old_ ? 42 : 28, one_ = size_ - 5;
            BYTE *code = nullptr; for (BYTE *p = file + 0x1000; p < file + 0x2A0000 && !code; p++) if (*p == 0xA1 && *reinterpret_cast<const int **>(p + 1) == c.mask && p[size_ - 1] == 0xC3 && p[one_] == 1 && !memcmp(p + (old_ ? 30 : 17), old_ ? "\xC7\x04" : "\xC7\x80", 2)) code = p;
            Check(code != nullptr, "and its function"); if (!code) continue;
            int *update = *reinterpret_cast<int **>(code + 7); for (int i = 0; i < 16; i++) { *update = 1000 + i; reinterpret_cast<void (*)()>(code)(); }
            Check(c.Percent() == 25, "16 of 64 choked updates are 25%, " + std::to_string(c.Percent()));
            DWORD old; VirtualProtect(code + one_, 1, PAGE_EXECUTE_READWRITE, &old); code[one_] ^= 2; Check(!FindChoke(reinterpret_cast<HMODULE>(file)).mask, "one different byte, and it is left alone"); code[one_] ^= 2;
            if (!strcmp(name, "\\hw.dll")) {
                const auto at = [&](DWORD a) { return file + a; };
                *reinterpret_cast<int *>(at(v_.state)) = 5; *reinterpret_cast<double *>(at(v_.latency)) = .035; *reinterpret_cast<float *>(at(v_.loss)) = 3;
                net_status_t s{}; reinterpret_cast<void (*)(net_status_t *)>(at(v_.status))(&s); Check(s.connected && s.latency == .035 && s.packet_loss == 3, "the engine answers with ping and loss");
            }
        }
        Check(!FindChoke(nullptr).mask && !FindChoke(GetModuleHandleA(nullptr)).mask, "in any other file nothing is found");

        // Drawing.
        static net_api_s net{}; net.Status = [](net_status_s *s) { *s = {}; s->connected = 1; s->latency = .045; s->packet_loss = 0; }; engine.pNetAPI = &net; Var("cl_updaterate")->value = 100;
        const auto normal_ = [&] { for (const char *n : stats::SettingNames()) g_vars[n].value = Setting::Find(n)->Normal(); };
        const auto settle = [&] { for (int i = 0; i < 70; i++) { still(); Sleep(10); } return still(); };
        normal_(); g_now += 30; redraw(); const Pixels none = settle(); Check(none == still(), "off, nothing is drawn");
        set("stats_warn", 0); set("stats_fps", 1); set("stats_ping", 1); const Pixels both = settle(); save("stats", both); const auto top = area(none, both); show("FPS and ping", top);
        Check(top[1] >= 0 && top[3] < H / 12 && abs(top[0] + top[2] - W) < W / 20, "at the top in the middle"); Check(glGetError() == 0, "no drawing errors");
        glGetIntegerv(GL_MATRIX_MODE, &mode); Check(mode == GL_MODELVIEW && !glIsEnabled(GL_BLEND) && !glIsEnabled(GL_TEXTURE_2D), "the game's drawing state is put back");
        set("stats_loss", 1); set("stats_choke", 1); set("stats_background", 120); set("stats_stacked", 1); set("stats_x", 100); set("stats_y", 50); const Pixels four = settle(); save("stats_stacked", four); const auto side = area(none, four); show("all four, stacked", side);
        Check(side[2] <= W && side[2] > W - 40 && side[1] > H / 4 && side[3] < H * 3 / 4, "on the right, half way down");
        set("stats_scale", 2); set("stats_x", 0); set("stats_y", 100); const Pixels big = settle(); save("stats_big", big); const auto low = area(none, big); show("bigger", low); Check(low[0] >= 0 && low[0] < 40 && low[3] <= H && low[3] - low[1] > 1.7f * (side[3] - side[1]), "bigger, in the lower left corner, and still on the screen");
        stats::SetSpectating(true); const auto over = area(none, still()); Check(over[3] <= H - 50, "spectating, it stays clear of the bar"); set("stats_y", 0); Check(area(none, still())[1] >= 42, "and of the one at the top"); stats::SetSpectating(false);
        Var("hud_draw")->value = 0; for (const char *n : {"stats_fps", "stats_ping", "stats_loss", "stats_choke"}) set(n, 0); const Pixels bare = still(); for (const char *n : {"stats_fps", "stats_ping"}) set(n, 1); Check(bare == still(), "hud_draw 0 hides it too"); Var("hud_draw")->value = 1;

        // Where everything goes.
        const auto look = [] { return stats::ReadLook([](const char *n) { return Setting::Find(n)->Get(); }); };
        const auto text = [](const Layout &l) { std::string t; for (const Bit &b : l.bits) t += b.text; return t; };
        normal_(); Check(Arrange(look(), {}, 1920, 1080).bits.empty(), "off, there is nothing to show"); for (int i = 0; i < 4; i++) set(stats::SettingNames()[i], 1);
        const Layout a_ = Arrange(look(), {{60, 5, 0, 0}}, 1920, 1080), b_ = Arrange(look(), {{240, 125, 10, 100}}, 1920, 1080), c_ = Arrange(look(), {}, 1920, 1080);
        Check(text(a_) == "60FPS5ms0% loss0% choke" && text(c_) == "-FPS-ms-loss-choke", "numbers, and a line for what is not known: " + text(a_) + " " + text(c_)); Check(a_.w == b_.w && a_.x == b_.x && a_.bits.back().x == b_.bits.back().x, "longer numbers move nothing");
        const auto ink = [&](stats::Reading r, size_t bit) { const Colour c = Arrange(look(), r, 1920, 1080).bits[bit].colour; return c.g > 200 && c.b > 200 ? 'w' : c.g > 200 ? 'y' : 'r'; };
        Check(ink({{60, 79, 0, 4}}, 0) == 'w' && ink({{59, 0, 0, 0}}, 0) == 'y' && ink({{29, 0, 0, 0}}, 0) == 'r', "low FPS turns yellow, then red");
        const auto last = [&](stats::Reading r) { return ink(r, Arrange(look(), r, 1920, 1080).bits.size() - 1); }; Check(last({{99, 9, 0, 4}}) == 'w' && last({{99, 9, 0, 5}}) == 'y' && last({{99, 9, 0, 20}}) == 'r', "high choke too"); set("stats_warn", 0); Check(last({{99, 9, 0, 99}}) == 'w', "unless you turn that off");
        for (const float w : {640.f, 1024.f, 2560.f}) for (const float s : {.5f, 1.f, 3.f}) for (const float p : {0.f, 100.f}) for (const float under : {0.f, 1.f}) { set("stats_scale", s); set("stats_x", p); set("stats_y", p); set("stats_stacked", under); const Layout l = Arrange(look(), {{999, 999, 100, 100}}, w, w * .75f); if (s < 3 || under) Check(l.x >= 0 && l.y >= 0 && l.x + l.w <= w && l.y + l.h <= w * .75f, "it always fits on the screen"); }
        g_typed = {"stats_color", "1", "2", "3"}; g_commands.at("stats_color")(); Check(Var("stats_green")->value == 2, "stats_color sets all three"); g_commands.at("stats_reset")(); Check(Var("stats_green")->value == 255 && !Var("stats_fps")->value, "stats_reset turns it off");
        set("stats_fps", 1); set("stats_ping", 1); set("stats_loss", 1); set("stats_choke", 1); settle(); QueryPerformanceCounter(&a); for (int i = 0; i < 2000; i++) stats::AfterRedraw(); glFinish(); QueryPerformanceCounter(&b); printf("FPS and ping: %.4f ms per frame\n", (b.QuadPart - a.QuadPart) * 1000. / f.QuadPart / 2000); g_commands.at("stats_reset")();
    }

    // The buy menu. First the game's own, to see when it opens and what it sends. Oxet's has to do the same.
    {
        using namespace buymenu;
        using State = buymenu::State; using Look = buymenu::Look; using Layout = buymenu::Layout;
        static std::vector<std::string> sent; static std::vector<int> opened; static float view[3];
        engine.pfnServerCmd = [](char *c) { sent.push_back(c); return 1; };
        *reinterpret_cast<void **>(dll + v_.engine + offsetof(cl_enginefunc_t, pfnServerCmd)) = reinterpret_cast<void *>(engine.pfnServerCmd);   // the game made its own copy of the list at the start
        quiet[13] = reinterpret_cast<void *>(static_cast<void(__fastcall *)(void *, void *, int)>([](void *, void *, int which) { opened.push_back(which); }));
        const auto icon = [&](int on) { std::vector<int> m{on}; for (const char *c = "buyzone"; *c; c++) m.push_back(*c); for (int v : {0, 0, 160, 0}) m.push_back(v); Send("StatusIcon", m); };
        const auto team = [&](const char *name) { std::vector<int> m{1}; for (const char *c = name; *c; c++) m.push_back(*c); m.push_back(0); Send("TeamInfo", m); };
        const auto dead = [&](int yes) { Send("ScoreAttrib", {1, yes}); };
        const auto buy = [&] { sent.clear(); opened.clear(); windows = &quietTable; g_commands.at("buy")(); windows = nullptr; };
        const auto close = [&] { for (int i = 0; i < 3 && buymenu::IsOpen(); i++) { KeyEvent(1, 27); KeyEvent(0, 27); } sent.clear(); };
        const auto press = [&](int key) { sent.clear(); const bool used = KeyEvent(1, key); KeyEvent(0, key); return used; };
        using Words = std::vector<std::string>;
        g_commands.at("buymenu_reset")(); team("CT"); money(16000, 0);
        struct Moment { const char *what; int zone, dead, reset; } const moments[] = {{"in the buy zone", 1, 0, 0}, {"outside it", 0, 0, 0}, {"dead", 1, 1, 0}, {"after a new round starts", 1, 0, 1}, {"back in it", 1, 0, 0}};
        for (const Moment &m : moments) {
            icon(m.zone); dead(m.dead); if (m.reset) Send("ResetHUD", {});
            set("buymenu_style", 0); buy(); const bool games = opened == std::vector<int>{28}; const Words says = sent; Check(!buymenu::IsOpen(), "style 0 leaves it to the game");
            set("buymenu_style", 1); buy(); Check(buymenu::IsOpen() == games && opened.empty() && sent == says, std::string("Oxet's opens exactly when the game's own does: ") + m.what + (games ? ", open" : ", not open") + (sent == says ? "" : ", the game sends " + (says.empty() ? "nothing" : says[0]))); close();
        }
        icon(1); dead(0); set("buymenu_style", 0); buy(); Check(opened.size() == 1 && sent == Words{"client_buy_open\n"}, "and that is what the game tells the server");

        // Everything on sale is what the game's own files say.
        for (const char *side : {"CT", "TER"}) {
            std::vector<std::pair<std::string, int>> theirs_, ours;
            for (const char *part : {"Pistols", "Shotguns", "SubMachineguns", "Rifles", "Machineguns", "Equipment"}) {
                std::ifstream list_(g_game + "/cstrike/resource/UI/Buy" + part + "_" + side + ".res"); std::string word, last, command; Check(static_cast<bool>(list_), std::string("reads the game's list of ") + part);
                for (std::string line; std::getline(list_, line);) { std::vector<std::string> q; for (size_t n = 0; (n = line.find('"', n)) != std::string::npos;) { const size_t e = line.find('"', n + 1); if (e == std::string::npos) break; q.push_back(line.substr(n + 1, e - n - 1)); n = e + 1; }
                    if (q.size() == 2 && !_stricmp(q[0].c_str(), "command")) command = q[1]; if (q.size() == 2 && !_stricmp(q[0].c_str(), "cost")) theirs_.push_back({command, atoi(q[1].c_str())}); }
            }
            for (int g : {0, 1, 2, 3, 4, 7}) { State s; s.group = g; s.ct = !strcmp(side, "CT"); int key = 0; for (const Spot &p : Arrange({kList, 1, 0, {}}, s, 1024, 768).spots) if (p.does == Spot::kBuy) { ours.push_back({Items()[p.which].command, Items()[p.which].price}); Check(p.key == ++key, "numbers in order"); } }
            Check(!theirs_.empty() && ours == theirs_, std::string("the same things, order and prices as the game has for ") + side);
            if (ours != theirs_) for (size_t i = 0; i < std::max(ours.size(), theirs_.size()); i++) printf("  %s %d | %s %d\n", i < ours.size() ? ours[i].first.c_str() : "-", i < ours.size() ? ours[i].second : 0, i < theirs_.size() ? theirs_[i].first.c_str() : "-", i < theirs_.size() ? theirs_[i].second : 0);
        }
        // In the wheel and the columns nothing is missing or there twice.
        for (int which : {kWheel, kColumns}) for (bool ct : {false, true}) {
            std::map<int, int> found; for (int g = 0; g < 6; g++) { State s; s.group = g; s.ct = ct; const Layout l = Arrange({which, 1, 1, {}}, s, 1920, 1080); if (which == kColumns && g) break; for (const Spot &p : l.spots) if (p.does == Spot::kBuy) { if (which == kWheel && !p.ring && g) continue; found[p.which]++; } }
            int wanted = 0; bool once = true; for (size_t i = 0; i < Items().size(); i++) if (!Items()[i].team || Items()[i].team == (ct ? 2 : 1)) { wanted++; once = once && found[static_cast<int>(i)] == 1; } Check(once && static_cast<int>(found.size()) == wanted, "everything is there once, style " + std::to_string(which));
        }

        // The list, with the number keys.
        set("buymenu_style", 1); redraw(); const Pixels shut = still(); buy(); const Pixels start = still(); save("buy_list", start); show("the list", area(shut, start)); Check(area(shut, start)[2] < W / 2, "the list stays on the left");
        Check(press('4') && sent.empty() && buymenu::IsOpen(), "4 opens the rifles"); money(3300, 0); const Pixels rifles = still(); save("buy_list_rifles", rifles);
        Check(!press('w') && !press(241) && !press(13), "every other key and the mouse still belong to the game"); Check(press('9') && sent.empty(), "a number without anything does nothing");
        Check(press('6') && sent == Words{"awp"} && buymenu::IsOpen(), "without the money the server gets to say so, and the list stays"); Check(press('3') && sent == Words{"client_buy_close\n", "m4a1"} && !buymenu::IsOpen(), "3 buys the M4A1 and closes, in the order the game does it");
        Check(!KeyEvent(1, '3') && !KeyEvent(0, '3'), "closed, the numbers choose weapons again");
        buy(); KeyEvent(1, '6'); Check(sent.back() == "primammo" && !buymenu::IsOpen() && KeyEvent(0, '6'), "ammo is bought at once, and letting go of the key also stays here");
        KeyEvent(1, 241); KeyEvent(0, 241); set("buymenu_style", 3); KeyEvent(1, 241); buy(); Check(!KeyEvent(0, 241), "a button that was down before the menu opened is let go in the game"); close(); set("buymenu_style", 1);
        buy(); press('8'); Check(press('0') && buymenu::IsOpen() && press('0') && !buymenu::IsOpen() && sent == Words{"client_buy_close\n"}, "0 goes back, then closes"); buy(); buy(); Check(!buymenu::IsOpen() && sent == Words{"client_buy_close\n"}, "the buy key closes it too");
        // What closes it by itself.
        buy(); icon(0); still(); Check(!buymenu::IsOpen(), "leaving the buy zone"); icon(1); buy(); dead(1); still(); Check(!buymenu::IsOpen(), "dying"); dead(0); buy(); Send("BuyClose", {}); Check(!buymenu::IsOpen(), "the server");
        buy(); std::vector<int> menu_{1, 2, 255, 0, 'h', 'i', 0}; Send("ShowMenu", menu_); Check(!buymenu::IsOpen(), "a menu of the server's own, which needs the number keys"); Send("ShowMenu", {0, 0, 0, 0, 0}); buy(); set("buymenu_style", 0); still(); Check(!buymenu::IsOpen(), "choosing the game's own");
        // A server can open it as well.
        set("buymenu_style", 1); sent.clear(); Send("VGUIMenu", {34, 255, 1, 255, 0, 0}); Check(buymenu::IsOpen() && sent.empty() && press('2') && sent.back() == "vesthelm", "buyequip opens the equipment"); close();

        // The wheel and the columns.
        engine.GetViewAngles = [](float *a) { memcpy(a, view, 12); }; engine.SetViewAngles = [](float *a) { memcpy(view, a, 12); };
        Var("sensitivity")->value = 3; Var("m_yaw")->value = .022f; Var("m_pitch")->value = .022f;
        const auto mouse = [&](float x, float y) {   // the hand moves this far, the game turns the view, and the menu gets it instead
            usercmd_s c{}; BeforeMove(1); view[1] -= x * .066f; view[0] = std::clamp(view[0] + y * .066f, -89.f, 89.f); memcpy(c.viewangles, view, 12); AfterMove(&c); return c;
        };
        engine.COM_LoadFile = [](char *name, int, int *n) -> byte * {
            std::ifstream file(g_game + "/cstrike/" + name, std::ios::binary); std::vector<char> d((std::istreambuf_iterator<char>(file)), {}); if (n) *n = static_cast<int>(d.size()); if (d.empty()) return nullptr;
            auto *copy = static_cast<byte *>(malloc(d.size() + 1)); memcpy(copy, d.data(), d.size()); copy[d.size()] = 0; return copy; };
        engine.COM_FreeFile = [](void *p) { free(p); };
        const auto lookNow = [] { return buymenu::ReadLook([](const char *n) { return Setting::Find(n)->Get(); }); };
        const float big = std::max(1.f, H / 1080.f);
        for (int which : {kWheel, kColumns}) {
            const std::string name = which == kWheel ? "wheel" : "columns"; set("buymenu_style", static_cast<float>(which)); money(3300, 0); close(); view[0] = 88; view[1] = -179.9f; view[2] = 0;
            buy(); const Pixels first = still(); save(("buy_" + name).c_str(), first); show(name.c_str(), area(shut, first));
            const usercmd_s c = mouse(40, -30); Check(view[0] == 88 && view[1] == -179.9f && c.viewangles[0] == 88 && c.viewangles[1] == -179.9f, "the mouse no longer turns your view in the " + name); mouse(-40, 30);
            press('4'); Check(buymenu::IsOpen(), "4 opens the rifles");
            State s; s.ct = true; s.group = 3; s.money = 3300; const Layout l = Arrange(lookNow(), s, static_cast<float>(W), static_cast<float>(H)); const Spot *m4 = nullptr, *awp = nullptr; for (const Spot &p : l.spots) if (p.does == Spot::kBuy) { if (!strcmp(Items()[p.which].command, "m4a1")) m4 = &p; if (!strcmp(Items()[p.which].command, "awp")) awp = &p; }
            Check(m4 && awp && m4->key == 3 && awp->key == 6, "the same number keys as the game"); if (!m4 || !awp) continue;
            const auto middle = [&](const Spot &p, float *at) { if (p.ring) { const float a_ = (p.from + p.to) / 2, r = (p.w + p.h) / 2; at[0] = p.x + sinf(a_) * r; at[1] = p.y - cosf(a_) * r; } else { at[0] = p.x + p.w / 2; at[1] = p.y + p.h / 2; } };
            float at[2], from[2] = {W / 2.f, H / 2.f}; middle(*m4, at); mouse((at[0] - from[0]) / big, (at[1] - from[1]) / big); const Pixels over = still(); save(("buy_" + name + "_rifles").c_str(), over);
            Check(press(241) && sent == Words{"m4a1"} && buymenu::IsOpen(), "a click buys what the pointer is over, and the " + name + " stays open"); Check(press('1') && sent == Words{"famas"}, "the number keys work too"); Check(press(240) && sent.empty(), "the mouse wheel does not change your weapon"); Check(!press('w'), "you can still walk");
            Check(press(242) && buymenu::IsOpen() && press(242) && !buymenu::IsOpen(), "the right button goes back, then closes");
            Check(glGetError() == 0, "no drawing errors"); glGetIntegerv(GL_MATRIX_MODE, &mode); Check(mode == GL_MODELVIEW && !glIsEnabled(GL_BLEND) && !glIsEnabled(GL_TEXTURE_2D), "the game's drawing state is put back");
            mouse(10, 0); Check(view[1] != -179.9f, "closed, the mouse turns your view again"); view[1] = 0;
            team("TERRORIST"); money(16000, 0); buy(); press('5'); save(("buy_" + name + "_t").c_str(), still()); close(); team("CT");
            buy(); still(); QueryPerformanceCounter(&a); for (int i = 0; i < 1000; i++) buymenu::AfterRedraw(0); glFinish(); QueryPerformanceCounter(&b); printf("the %s: %.4f ms per frame\n", name.c_str(), (b.QuadPart - a.QuadPart) * 1000. / f.QuadPart / 1000); close();
        }
        // The game's own function for moving, with the key for turning held down.
        {
            const auto at = [&](DWORD place, void *to) { *reinterpret_cast<void **>(dll + place) = to; };
            at(v_.engine + offsetof(cl_enginefunc_t, GetViewAngles), reinterpret_cast<void *>(engine.GetViewAngles)); at(v_.engine + offsetof(cl_enginefunc_t, SetViewAngles), reinterpret_cast<void *>(engine.SetViewAngles));
            const auto move = [&] { usercmd_s c{}; BeforeMove(1); windows = &quietTable; reinterpret_cast<void (*)(float, usercmd_s *, int)>(get("CL_CreateMove"))(.05f, &c, 1); windows = nullptr; AfterMove(&c); return c; };
            view[0] = 10; view[1] = 50; view[2] = 0; g_typed = {"+left", "65"}; if (g_commands.count("+left")) g_commands.at("+left")(); set("buymenu_style", 3);
            const usercmd_s c1 = move(); const float turned = view[1]; Check(turned > 50.5f && c1.viewangles[1] == turned, "the game's own function turns the view, " + std::to_string(turned)); buy(); const usercmd_s c2 = move(); Check(view[1] == turned && c2.viewangles[1] == turned && view[0] == c1.viewangles[0], "and with the menu open it stays where it was"); close(); g_typed = {"-left", "65"}; g_commands.at("-left")();
        }
        // Pictures: Valve's simple ones, and the packed ones that weapon packs have.
        {
            std::vector<uint8_t> file; const Item &item = Items().front(); buymenu::Picture straight, packed, noAlpha;
            const rt::Loader give = [&](const std::string &, std::vector<uint8_t> &out) { out = file; return true; };
            const auto head = [&](int kind, int bits) { file.assign(18, 0); file[2] = uint8_t(kind); file[12] = 40; file[14] = 3; file[16] = uint8_t(bits); file[17] = 32; };
            const auto dot = [&](int x, bool alpha) { const int v = x < 25 ? 9 : x; for (int c : {v, v + 1, v + 2}) file.push_back(uint8_t(c)); if (alpha) file.push_back(uint8_t(x < 25 ? 200 : 255)); };
            head(2, 32); for (int y = 0; y < 3; y++) for (int x = 0; x < 40; x++) dot(x, true);
            Check(ReadPicture(give, item, straight) && straight.width == 40 && straight.height == 3, "a plain picture is read");
            head(10, 32); for (int y = 0; y < 3; y++) { file.push_back(128 | 24); dot(0, true); file.push_back(14); for (int x = 25; x < 40; x++) dot(x, true); }
            Check(ReadPicture(give, item, packed) && packed.pixels == straight.pixels, "and a packed one gives the same");
            file.resize(file.size() - 5); Check(!ReadPicture(give, item, packed), "half a packed picture is refused"); file.resize(18); Check(!ReadPicture(give, item, packed), "an empty one too");
            head(10, 32); for (int i = 0; i < 9; i++) { file.push_back(255); dot(0, true); } Check(ReadPicture(give, item, packed) && packed.pixels.size() == 480, "one that goes on too long stops at the end");
            head(2, 24); for (int i = 0; i < 120; i++) dot(i % 40, false); Check(ReadPicture(give, item, noAlpha) && noAlpha.pixels[3] == 255, "one without see-through parts is solid");
            int read = 0, all_ = 0; const rt::Loader disk = [](const std::string &name, std::vector<uint8_t> &out) { std::ifstream in(g_game + "/cstrike/" + name, std::ios::binary); out.assign(std::istreambuf_iterator<char>(in), {}); return !out.empty(); };
            for (const Item &one : Items()) if (one.picture) { all_++; buymenu::Picture p; if (ReadPicture(disk, one, p)) read++; else printf("  no picture for %s\n", one.picture); }
            Check(read == all_, "every picture in the game's folder is read, " + std::to_string(read) + " of " + std::to_string(all_));
        }
        // It fits on every screen, at every size, and nothing overlaps.
        for (const auto [w, h] : {std::pair{640.f, 480.f}, {800.f, 600.f}, {1024.f, 768.f}, {1280.f, 1024.f}, {1920.f, 1080.f}, {2560.f, 1440.f}, {3440.f, 1440.f}}) for (int which = 1; which < 4; which++) for (float scale : {.6f, 1.f, 1.5f}) for (int g = -1; g < static_cast<int>(which == 1 ? 8 : which == 2 ? 6 : 5); g++) for (bool ct : {false, true}) {
            State s; s.group = g; s.ct = ct; s.money = 800; bool fits = true, apart = true; const Layout l = Arrange({which, scale, 1, {}}, s, w, h);
            for (const Piece &p : l.pieces) { const float x0 = p.what == Piece::kRing ? p.x - p.h : p.x, y0 = p.what == Piece::kRing ? p.y - p.h : p.y, x1 = p.what == Piece::kRing ? p.x + p.h : p.x + p.w, y1 = p.what == Piece::kRing ? p.y + p.h : p.y + p.h; fits = fits && x0 >= 0 && y0 >= 0 && x1 <= w && y1 <= h; }
            for (size_t i = 0; i < l.pieces.size(); i++) for (size_t j = i + 1; j < l.pieces.size(); j++) { const Piece &p = l.pieces[i], &q = l.pieces[j]; if (p.what == Piece::kText && q.what == Piece::kText && p.x < q.x + q.w - 1 && q.x < p.x + p.w - 1 && p.y < q.y + q.h - 1 && q.y < p.y + p.h - 1) { if (apart) printf("  \"%s\" over \"%s\" at %.0fx%.0f, style %d, size %.1f\n", p.text.c_str(), q.text.c_str(), w, h, which, scale); apart = false; } }
            Check(fits, "it fits on a screen of " + std::to_string(int(w)) + "x" + std::to_string(int(h)) + ", style " + std::to_string(which)); Check(apart, "no words over each other");
        }
        g_typed = {"buymenu_color", "0", "255", "255"}; g_commands.at("buymenu_color")(); Check(Var("buymenu_green")->value == 255, "buymenu_color sets all three"); g_commands.at("buymenu_reset")(); Check(Var("buymenu_green")->value == 176 && !Var("buymenu_style")->value, "buymenu_reset goes back to the game's own");
    }

    // The list of your weapons.
    {
        namespace wl = weapon_list;
        const auto normal_ = [&] { for (const char *n : wl::SettingNames()) g_vars[n].value = Setting::Find(n)->Normal(); };
        const auto have = [&](const char *name, int ammo, int most, int slot, int place, int id, int flags = 0) {
            std::vector<int> w(name, name + strlen(name)); for (int b : {0, ammo, most, 255, 255, slot, place, id, flags}) w.push_back(b);
            Send("WeaponList", w); me.iWeaponBits |= 1 << id;
        };
        const auto press = [&](const char *command) { Check(g_commands.count(command) != 0, std::string("the game has the command ") + command); if (g_commands.count(command)) g_commands.at(command)(); };
        const auto frozen = [&] { g_now -= .02f; return redraw(); };
        const auto differs = [&](const Pixels &x, const Pixels &y) {
            std::array<int, 4> r{W, H, 0, 0};
            for (int j = 0; j < H; j++) for (int i = 0; i < W; i++) if (memcmp(&x[(size_t(H - 1 - j) * W + i) * 3], &y[(size_t(H - 1 - j) * W + i) * 3], 3)) r = {std::min(r[0], i), std::min(r[1], j), std::max(r[2], i + 1), std::max(r[3], j + 1)};
            return r;
        };
        const auto print = [](const char *what, const std::array<int, 4> &r) { printf("  %-12s %d %d %d %d\n", what, r[0], r[1], r[2], r[3]); };
        const auto text = [](const std::array<int, 4> &r) { return std::to_string(r[0]) + " " + std::to_string(r[1]) + " " + std::to_string(r[2]) + " " + std::to_string(r[3]); };
        const auto wait = [&] { for (int i = 0; i < 60; i++) { g_now += .5f; redraw(); } };
        for (const char *n : hud::SettingNames()) g_vars[n].value = Setting::Find(n)->Normal();
        g_commands.at("messages_reset")(); g_commands.at("killfeed_reset")(); g_commands.at("damage_reset")();
        Send("HideWeapon", {0}); Send("Health", {100}); me.iWeaponBits = 1u << 31; redraw(); Send("ResetHUD", {}); redraw();
        have("weapon_m4a1", 4, 90, 0, 6, 22); have("weapon_awp", 5, 30, 0, 2, 18); have("weapon_usp", 6, 100, 1, 4, 16); have("weapon_deagle", 8, 35, 1, 1, 26);
        have("weapon_knife", 255, 255, 2, 1, 29); have("weapon_hegrenade", 12, 1, 3, 1, 4, 24); have("weapon_flashbang", 11, 2, 3, 2, 25, 24); have("weapon_smokegrenade", 13, 1, 3, 3, 9, 24); have("weapon_c4", 14, 1, 4, 3, 6, 24);
        for (const auto &kind : {std::pair{4, 90}, {5, 0}, {6, 24}, {8, 35}, {12, 1}, {11, 2}, {13, 1}, {14, 1}}) Send("AmmoX", {kind.first, kind.second});
        Send("CurWeapon", {0, 18, 0}); Send("CurWeapon", {0, 16, 12}); Send("CurWeapon", {0, 26, 7}); Send("CurWeapon", {1, 22, 30});
        Var("hud_fastswitch")->value = 0; normal_(); wait();
        const Pixels none = frozen();
        press("slot1"); redraw(); const Pixels game = frozen(); save("wl_game", game); const auto place = differs(none, game); print("the game's", place);
        Check(place[2] > place[0] && place[1] >= 8 && place[1] < 14, "the game shows its list at the top, " + text(place));

        // The game's own, changed.
        set("weapons_red", 254); const Pixels same = frozen(); int most = 0; for (size_t i = 0; i < game.size(); i++) most = std::max(most, abs(game[i] - same[i]));
        Check(most <= 6, "held back and drawn again, it looks the same, off by " + std::to_string(most)); normal_();
        set("weapons_x", 100); const auto right = differs(none, frozen()); print("right", right); Check(right[2] <= W && right[2] > W - 60 && right[0] > place[0] && right[1] == place[1], "it moves to the right, " + text(right)); normal_();
        set("weapons_y", 100); const auto low = differs(none, frozen()); print("bottom", low); Check(low[3] <= H && low[1] > H / 3 && low[0] == place[0], "and down, " + text(low)); normal_();
        set("weapons_scale", 1.5f); const Pixels bigPicture = frozen(); const auto big = differs(none, bigPicture); print("bigger", big); save("wl_game_big", bigPicture); Check(big[2] <= W && big[3] <= H && big[3] - big[1] > (place[3] - place[1]) * 1.3f, "it gets bigger, " + text(big)); normal_();
        set("weapons_red", 0); set("weapons_green", 200); set("weapons_blue", 255); set("weapons_x", 50); const Pixels blue = frozen(); save("wl_game_blue", blue); Check(differs(none, blue)[2] <= W, "it gets a colour"); normal_();
        Check(frozen() == game, "back to normal it is exactly the game's again");
        std::array<int, 4> boxes[3]; set("weapons_x", 100); int at = 0; for (const char *key : {"slot1", "slot2", "slot5"}) { press(key); redraw(); boxes[at++] = differs(none, frozen()); }
        Check(abs(boxes[0][0] - boxes[1][0]) <= 1 && abs(boxes[1][0] - boxes[2][0]) <= 1, "choosing another weapon does not move the list, " + std::to_string(boxes[0][0]) + " " + std::to_string(boxes[1][0]) + " " + std::to_string(boxes[2][0])); normal_();
        press("cancelselect"); redraw(); Check(frozen() == none, "and it goes away when the game's does");

        for (int style = 1; style <= 2; style++) {
            const std::string n = style == 1 ? "csgo" : "cs2";
            normal_(); set("weapons_style", static_cast<float>(style)); wait();
            Check(frozen() == none, "the " + n + " list is not there when you do nothing");
            press("slot1"); redraw(); const Pixels one = frozen(); save(("wl_" + n).c_str(), one); auto r = differs(none, one); print(n.c_str(), r);
            Check(r[2] > W - 40 && r[3] < H - 40 && r[1] > H / 5 && r[0] > W / 3, "choosing shows it at the right side, and nothing at the top, " + text(r));
            press("slot1"); redraw(); const Pixels two = frozen(); save(("wl_" + n + "_next").c_str(), two); Check(two != one, "the next weapon in the same slot is lit");
            press("slot4"); redraw(); const Pixels nades = frozen(); save(("wl_" + n + "_nades").c_str(), nades); Check(nades != two, "and a grenade");
            press("cancelselect"); wait(); Check(frozen() == none, "it goes away after you cancel");
            Var("hud_fastswitch")->value = 1; press("invnext"); redraw(); Send("CurWeapon", {1, 16, 12}); redraw(); r = differs(none, frozen());
            Check(r[2] > W - 40, "a fast switch shows it too, " + text(r)); g_now += 1; redraw(); Check(differs(none, frozen())[2] > 0, "still there after a second"); g_now += 3; redraw();
            set("weapons_style", 0); const Pixels gone = frozen(); set("weapons_style", static_cast<float>(style)); Check(frozen() == gone, "and gone after two");
            Send("CurWeapon", {1, 16, 11}); redraw(); set("weapons_style", 0); const Pixels shot = frozen(); set("weapons_style", static_cast<float>(style)); Check(frozen() == shot, "shooting does not show it");
            set("weapons_always", 1); redraw(); const Pixels always = frozen(); Check(always != shot, "weapons_always keeps it");
            save(("wl_" + n + "_always").c_str(), always);
            Send("HideWeapon", {1}); redraw(); const Pixels hidden = frozen(); set("weapons_style", 0); Check(frozen() == hidden, "but not when the server hides your weapons"); set("weapons_style", static_cast<float>(style)); Send("HideWeapon", {0});
            Var("hud_draw")->value = 0; const Pixels off = frozen(); set("weapons_style", 0); Check(frozen() == off, "nor with hud_draw 0"); Var("hud_draw")->value = 1; set("weapons_style", static_cast<float>(style));
            const int owned = me.iWeaponBits; me.iWeaponBits = 1u << 31; redraw(); const Pixels bare = frozen(); set("weapons_style", 0); Check(frozen() == bare, "nor without weapons"); me.iWeaponBits = owned; set("weapons_style", static_cast<float>(style));
            set("weapons_x", 0); set("weapons_y", 50); set("weapons_red", 0); set("weapons_green", 200); set("weapons_blue", 255); redraw(); save(("wl_" + n + "_left").c_str(), frozen());
            Check(glGetError() == 0, "no drawing errors"); glGetIntegerv(GL_MATRIX_MODE, &mode); Check(mode == GL_MODELVIEW && !glIsEnabled(GL_BLEND) && !glIsEnabled(GL_TEXTURE_2D), "the game's drawing state is put back");
            set("weapons_x", 8); set("weapons_y", 0); LARGE_INTEGER from, to, second; QueryPerformanceFrequency(&second); redraw(); QueryPerformanceCounter(&from); for (int i = 0; i < 1000; i++) { weapon_list::BeforeRedraw(); weapon_list::AfterRedraw(false); } glFinish(); QueryPerformanceCounter(&to); printf("the %s list: %.4f ms per frame\n", n.c_str(), (to.QuadPart - from.QuadPart) * 1000. / second.QuadPart / 1000);
            Var("hud_fastswitch")->value = 0; Send("CurWeapon", {1, 22, 30}); wait();
            // What you just picked up comes in from the same side.
            g_commands.at("weapons_reset")(); set("weapons_style", static_cast<float>(style)); redraw(); const Pixels before_ = frozen();
            Send("WeapPickup", {22}); redraw(); r = differs(before_, frozen()); Check(r[2] > W - 20, "a weapon you pick up is shown by the game, " + text(r));
            set("weapons_always", 1); redraw(); const Pixels once = frozen(); wait(); redraw(); r = differs(once, frozen()); Check(r[2] <= r[0], "or it is just in the list, if that is there, " + text(r));
            Send("AmmoPickup", {4, 30}); redraw(); save(("wl_" + n + "_pickup").c_str(), frozen()); const auto beside = differs(once, frozen()); Check(beside[2] > W - 30, "ammo you pick up is next to the list, " + text(beside)); wait(); Check(frozen() == once, "and the list goes back after it");
            normal_(); wait();
        }
        // It fits on every screen, wherever it is.
        const wl::Size size = [](const std::string &w) { return w == "hegrenade" || w == "flashbang" || w == "smokegrenade" ? std::pair{10.f, 14.f} : std::pair{48.f, 14.f}; };
        std::vector<wl::Item> mine; for (const char *w : {"awp", "m4a1"}) mine.push_back({w, 0}); for (const char *w : {"deagle", "elite"}) mine.push_back({w, 1}); mine.push_back({"knife", 2}); mine.push_back({"hegrenade", 3, true}); mine.push_back({"flashbang", 3, false, false, 2}); mine.push_back({"smokegrenade", 3}); mine.push_back({"c4", 4});
        for (const auto [w, h] : {std::pair{640.f, 480.f}, {800.f, 600.f}, {1024.f, 768.f}, {1280.f, 1024.f}, {1920.f, 1080.f}, {2560.f, 1440.f}, {3440.f, 1440.f}}) for (int which = 1; which < 3; which++) for (float scale : {.5f, 1.f, 1.5f}) for (float x : {-1.f, 0.f, .5f, 1.f}) for (float y : {-1.f, 0.f, 1.f}) {
            wl::Look look{}; look.style = which; look.x = x; look.y = y; look.scale = scale; look.background = .4f; const wl::Arranged l = wl::Arrange(look, mine, size, w, h);
            bool fits = true; for (const wl::Piece &p : l.pieces) fits = fits && p.x >= -1 && p.y >= -1 && p.x + p.w <= w + 1 && p.y + p.h <= h + 1;
            Check(fits, "it fits on " + std::to_string(int(w)) + "x" + std::to_string(int(h)) + ", style " + std::to_string(which) + ", size " + std::to_string(scale) + ", at " + std::to_string(x) + " " + std::to_string(y));
            bool apart = true; for (size_t i = 0; i < l.pieces.size(); i++) for (size_t j = i + 1; j < l.pieces.size(); j++) { const auto &p = l.pieces[i], &q = l.pieces[j]; if (p.what != wl::Piece::kStrip && q.what != wl::Piece::kStrip && p.x < q.x + q.w - 1 && q.x < p.x + p.w - 1 && p.y < q.y + q.h - 1 && q.y < p.y + p.h - 1) apart = false; }
            Check(apart, "nothing over each other");
        }
        g_typed = {"weapons_color", "0", "255", "250"}; g_commands.at("weapons_color")(); Check(Var("weapons_blue")->value == 250, "weapons_color sets all three"); g_commands.at("weapons_reset")(); Check(Var("weapons_green")->value == 160 && !Var("weapons_style")->value, "weapons_reset goes back to the game's own");
    }

    // The scoreboard. This is the game's real window, with its own rules for what is in it.
    {
        namespace sb = scoreboard;
        const auto normal_ = [&] { for (const char *n : sb::SettingNames()) g_vars[n].value = Setting::Find(n)->Normal(); };
        // The test does without the rest of the game's windows, so this one is made on its own.
        windows = gameWindows;
        reinterpret_cast<void(__fastcall *)(void *, void *, void *)>((*static_cast<void ***>(windows))[1])(windows, nullptr, dll + v_.list);
        void **const board = static_cast<void **>(calloc(1, 0x1000));
        reinterpret_cast<void(__fastcall *)(void *, void *, void *)>(dll + v_.scoreMake)(board, nullptr, nullptr);
        board[v_.columns / 4] = Var("scoreboard_showhealth", "1"); board[v_.columns / 4 + 2] = Var("scoreboard_showmoney", "1");   // it looks these up when a map starts
        windows = nullptr;
        Check(*board == dll + v_.score, "the game makes its scoreboard");
        {
            static std::vector<std::string> names; names.clear();
            static int count; count = 10;
            for (const char *n : {"You", "Viktor", "L\xC3\xA9on", "xX_a_very_long_player_name_Xx", "Watcher", "Marta", "ivan [ru]", "Kees", "<3 dust2", "Pro100"}) names.push_back(n);
            engine.pfnGetPlayerInfo = [](int i, hud_player_info_t *p) { memset(p, 0, sizeof *p); if (i <= count) { p->name = names[i - 1].data(); p->ping = static_cast<short>(i == 6 ? 0 : 12 + i * 7); } p->thisplayer = i == 1; };
            list.pfnGetPlayerInfo = engine.pfnGetPlayerInfo;
            *reinterpret_cast<decltype(engine.pfnGetPlayerInfo) *>(dll + v_.engine + offsetof(cl_enginefunc_t, pfnGetPlayerInfo)) = engine.pfnGetPlayerInfo;
            engine.PlayerInfo_ValueForKey = [](int i, const char *k) -> const char * { return i == 6 && !strcmp(k, "*bot") ? "1" : ""; };
            *reinterpret_cast<decltype(engine.PlayerInfo_ValueForKey) *>(dll + v_.engine + offsetof(cl_enginefunc_t, PlayerInfo_ValueForKey)) = engine.PlayerInfo_ValueForKey;
            const auto word = [&](const char *t) { std::vector<int> b; for (const char *c = t; *c; c++) b.push_back(*c); b.push_back(0); return b; };
            const auto team = [&](int who, const char *t) { std::vector<int> b = word(t); b.insert(b.begin(), who); Send("TeamInfo", b); };
            const auto score = [&](int who, int s, int d, int side) { Send("ScoreInfo", {who, s & 255, s >> 8 & 255, d, 0, 0, 0, side, 0}); };
            const auto wins = [&](const char *t, int n) { std::vector<int> b = word(t); b.insert(b.end(), {n, 0}); Send("TeamScore", b); };
            // What the game's windows keep of each player. Without the rest of those windows its messages do not get there.
            struct Known { int score, deaths, side; bool dead, bomb, vip, kit; int health = -1, money = -1; };
            const auto know = [&](int who, const Known &k) {
                BYTE *at = dll + v_.team + who * 116;
                const auto small = [&](int o, int v) { *reinterpret_cast<short *>(at + o) = static_cast<short>(v); };
                const auto big = [&](int o, int v) { *reinterpret_cast<int *>(at + o) = v; };
                small(-0x2A, k.score); small(-0x28, k.deaths); small(0, k.side); at[0x12] = k.dead; big(-0x22, k.bomb); big(-0x1E, k.vip); big(0x46, k.kit); big(0x3E, k.health); big(0x42, k.money);
            };
            const auto mine = [&](int side) { *reinterpret_cast<int *>(dll + v_.mine) = side; };
            const auto with = [&](auto &&does) { windows = gameWindows; for (int i = 1; i < 64; i++) engine.pfnGetPlayerInfo(i, reinterpret_cast<hud_player_info_t *>(dll + v_.players) + i); does(); windows = nullptr; };   // the game updates this list before it updates the board
            void **const table = *reinterpret_cast<void ***>(board);
            const auto open = [&](bool yes) { with([&] { reinterpret_cast<void(__fastcall *)(void *, void *, bool)>(table[29])(board, nullptr, yes); }); };
            const auto paint = [&] { with([&] { reinterpret_cast<void(__fastcall *)(void *, void *, bool, bool)>(table[3])(board, nullptr, true, true); }); };
            // The game's own drawing starts by asking if the window is open. Oxet asks that once before.
            g_isOpen = table[30];
            const auto asked = [&] {
                DWORD old; VirtualProtect(table + 30, 4, PAGE_READWRITE, &old); g_asks = 0;
                table[30] = reinterpret_cast<void *>(IsOpen);
                paint(); table[30] = g_isOpen; VirtualProtect(table + 30, 4, old, &old);
                return g_asks;
            };
            const auto visible = [&] { return reinterpret_cast<bool(__fastcall *)(void *, void *)>(table[30])(board, nullptr); };
            const auto frozen = [&] { g_now -= .02f; return redraw(); };
            const auto ask = [&] { sb::Board b; with([&] { b = sb::Ask(); }); return b; };
            for (int i = 1; i <= 10; i++) {
                const int side = i == 5 ? 0 : i == 2 || i == 4 || i == 7 || i == 9 ? 1 : 2, points = i == 7 ? -2 : side == 1 ? i * 5 % 17 : i * 3 % 13;
                team(i, side == 1 ? "TERRORIST" : side == 2 ? "CT" : "SPECTATOR"); score(i, points, i, side);
                know(i, {points, i, side, i == 4 || i == 8, i == 2, i == 3, i == 10});
            }
            wins("CT", 7); wins("TERRORIST", 11); Send("ServerName", word("Dust2 only | 100 tick")); mine(2);
            normal_(); g_now += 30; redraw(); const Pixels none = frozen();
            open(true); Check(visible(), "the game opens it");
            const int theirs_ = asked(); Check(theirs_ > 1, "with scoreboard_style 0 the game draws it"); Check(frozen() == none, "and Oxet draws nothing");
            set("scoreboard_style", 1); Check(asked() == 1 && visible(), "with 1 the game's window stays open but is not drawn");
            sb::Board told = ask();
            const auto who = [&](const char *n) { for (const sb::Player &p : told.players) if (p.name == n) return p; return sb::Player{}; };
            for (const sb::Player &p : told.players) printf("  %d %-30s %3d %3d  ping '%s' hp '%s' money '%s' mark %d%s\n", p.team, p.name.c_str(), p.score, p.deaths, p.ping.c_str(), p.health.c_str(), p.money.c_str(), p.mark, p.me ? " (you)" : "");
            Check(told.players.size() == 10 && told.wins[1] == 11 && told.wins[2] == 7, "everyone is there, with the rounds won");
            Check(who("You").me && who("You").team == 2 && who("Viktor").team == 1 && who("Watcher").team == 0, "in the right team");
            Check(who("You").score == 3 && who("You").deaths == 1 && who("ivan [ru]").score == -2, "with their score, also below zero");
            Check(who("Marta").ping == "BOT" && who("You").ping == "19", "bots are called BOT, others have a ping");
            Check(who("xX_a_very_long_player_name_Xx").mark == sb::Player::kDead, "the dead are marked");
            Check(who("Viktor").mark == sb::Player::kNone, "a Counter-Terrorist is not told who has the bomb");
            Check(who("L\xC3\xA9on").mark == sb::Player::kVip && who("Pro100").mark == sb::Player::kKit, "but is told who is the VIP and who has a kit");
            Check(told.server == "Dust2 only | 100 tick", "and the name of the server");
            mine(1); told = ask(); Check(who("Viktor").mark == sb::Player::kBomb && who("L\xC3\xA9on").mark == sb::Player::kNone && who("Pro100").mark == sb::Player::kNone, "a Terrorist is told the opposite");
            mine(2);
            const Pixels modern = frozen(); save("sb_modern", modern); Check(modern != none, "and Oxet's is");
            Check(frozen() == none, "when the game stops showing it, it is gone");
            open(false); paint(); Check(!visible() && frozen() == none, "and when the game closes it");
            open(true);
            // Money and health, which only some servers tell.
            know(1, {3, 1, 2, false, false, false, false, 87, 16000}); know(3, {9, 3, 2, false, false, false, true, 100, 800}); know(8, {11, 8, 2, true, false, false, false, 0, 2750});
            told = ask(); Check(who("You").money == "$16000" && who("You").health == "87" && who("Kees").health.empty(), "money and health, but no health for the dead");
            paint(); save("sb_money", frozen());
            Var("scoreboard_showmoney")->value = 0; Var("scoreboard_showhealth")->value = 0;
            told = ask(); Check(who("You").money.empty() && who("You").health.empty(), "the game's own scoreboard_showmoney and scoreboard_showhealth still count");
            Var("scoreboard_showmoney")->value = 1; Var("scoreboard_showhealth")->value = 1;
            // A full server.
            count = 32; names.resize(10); for (int i = 11; i <= 32; i++) names.push_back(i % 4 ? "Player " + std::to_string(i) : "[clan] WWWWWWWWWWWWWWWWWWWWWWWW" + std::to_string(i));
            for (int i = 11; i <= 32; i++) { team(i, i % 2 ? "TERRORIST" : "CT"); know(i, {i % 9, i % 7, i % 2 ? 1 : 2, i % 5 == 0, false, false, false, 100, i * 100}); }
            told = ask(); Check(told.players.size() == 32, "32 players");
            paint(); const Pixels full = redraw(); save("sb_full", full);
            double took[2];
            for (const int shown : {0, 1}) {
                const auto began = std::chrono::steady_clock::now();
                for (int i = 0; i < 100; i++) { if (shown) paint(); redraw(); }
                const std::chrono::duration<double, std::milli> passed = std::chrono::steady_clock::now() - began;
                took[shown] = passed.count() / 100;
            }
            printf("  a full scoreboard: %.2f ms per frame\n", took[1] - took[0]);
            const auto inside = [&](const sb::Board &b, float scale) {
                std::vector<sb::Piece> all = sb::Arrange({false, scale, .86f}, b, float(W), float(H));
                bool ok = !all.empty();
                for (const sb::Piece &q : all) ok = ok && q.x >= 0 && q.y >= -2 && q.x + q.w <= W + .5f && q.y + q.h <= H + 2;
                // No text over another one.
                for (size_t i = 0; i < all.size(); i++) for (size_t j = i + 1; j < all.size(); j++) { const sb::Piece &p1 = all[i], &p2 = all[j]; if (!p1.box && !p2.box && p1.y == p2.y && p1.x < p2.x + p2.w - 1 && p2.x < p1.x + p1.w - 1) { if (ok) printf("  '%s' over '%s'\n", p1.text.c_str(), p2.text.c_str()); ok = false; } }
                return ok;
            };
            for (const float scale : {.5f, 1.f, 2.f}) Check(inside(told, scale), "32 players fit at size " + std::to_string(scale).substr(0, 3));
            sb::Board lopsided = told; for (sb::Player &q : lopsided.players) q.team = 1; for (const float scale : {.5f, 1.f, 2.f}) Check(inside(lopsided, scale), "and all 32 in one team at size " + std::to_string(scale).substr(0, 3));
            Check(inside({}, 1), "an empty server");
            set("scoreboard_scale", .7f); paint(); save("sb_small", frozen()); set("scoreboard_scale", 1);
            count = 0; Check(ask().players.empty(), "someone who left is gone");
            open(false);
        }
        normal_();
    }

    // The complete looks: everything on the screen at once, and nothing over something else.
    // The radar itself is not in this test, but the HUD leaves room for it, so its settings have to be there.
    static Setting radar_[] = {{"radar_style", "0", 0, 1, ""}, {"radar_scale", "1", .5f, 3, ""}, {"radar_x", "0", 0, 100, ""}, {"radar_y", "0", 0, 100, ""}};
    for (Setting &s : radar_) s.Register(&engine);
    for (const looks::Look &look : looks::All()) {
        for (const Setting *s : Setting::all) if (s) g_vars[s->name].value = s->Normal();
        for (const looks::Value &v : look.values) if (g_vars.count(v.setting)) g_vars[v.setting].value = v.number;
        const std::string name = look.key;
        g_commands.at(Var("radar_style")->value < .5f ? "drawradar" : "hideradar")();
        for (int i = 0; i < 6; i++) { g_now += 30; redraw(); }
        Send("HideWeapon", {0}); Send("Health", {100}); Send("Battery", {100, 0}); Send("ArmorType", {1}); money(3450, 0); Send("RoundTime", {105, 0});
        weapon("weapon_knife", 255, 2, 29, 0, 255); weapon("weapon_usp", 6, 1, 16, 100, 12); weapon("weapon_hegrenade", 12, 3, 4, 1, 255); weapon("weapon_ak47", 2, 0, 28, 90, 30); redraw();
        const bool own_ = Var("weapons_style")->value < .5f;
        Var("weapons_always")->value = own_ ? 0.f : 1.f; for (int i = 0; i < 100; i++) { g_now += .1f; redraw(); }   // until the crosshair has closed and nothing glows any more
        const Pixels hudOnly = still(); Var("hud_draw")->value = 0; const Pixels nothing = still(); Var("hud_draw")->value = 1;
        const auto bytes = [](const std::vector<std::string> &parts, std::vector<int> d) { for (const std::string &part : parts) { for (char c : part) d.push_back(static_cast<unsigned char>(c)); d.push_back(0); } return d; };
        const auto send = [&](const char *what, const std::vector<int> &d) { windows = &quietTable; Send(what, d); windows = nullptr; };
        redraw(); const Pixels before_ = still();
        for (const char *text : {"they are at A", "need backup", "one mid, low, and he has the awp so be careful there", "nice shot", "rush B"}) send("SayText", bytes({"\x02%s1 :  %s2", "", text, "", ""}, {2}));
        const Pixels chatting = still();
        send("DeathMsg", bytes({"awp"}, {2, 3, 0})); send("DeathMsg", bytes({"ak47"}, {1, 2, 1})); send("DeathMsg", bytes({"m4a1"}, {1, 4, 0}));
        const Pixels killing = still();
        send("TextMsg", bytes({"Terrorists Win!", "", "", "", ""}, {4}));
        Pixels whole = still();
        // Which pixels each of them changed. A pixel that two of them changed is one over the other.
        const float edge = floorf(H / 90.f), radius = floorf(H * Var("radar_scale")->value / 10);
        int covered = 0, onRadar = 0;
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
            const size_t at = (size_t(H - 1 - y) * W + x) * 3;
            const auto differs = [&](const Pixels &a, const Pixels &b) { return abs(a[at] - b[at]) + abs(a[at + 1] - b[at + 1]) + abs(a[at + 2] - b[at + 2]) > 24; };
            const int parts = differs(hudOnly, nothing) + differs(chatting, before_) + differs(killing, chatting) + differs(whole, killing);
            if (parts > 1 && ++covered < 4) printf("  %s, two things at %d %d: %d %d %d %d\n", name.c_str(), x, y, differs(hudOnly, nothing), differs(chatting, before_), differs(killing, chatting), differs(whole, killing));
            const float dx = x + .5f - edge - radius, dy = y + .5f - edge - radius;
            if (Var("radar_style")->value < .5f || dx * dx + dy * dy > radius * radius) continue;
            onRadar += parts > 0;
            for (int c = 0; c < 3; c++) whole[at + c] = static_cast<uint8_t>(whole[at + c] / 3);   // where the radar goes, for the picture
        }
        save(("look_" + name).c_str(), whole);
        Check(covered == 0, "nothing covers something else in " + name + ", " + std::to_string(covered) + " pixels"); Check(!onRadar, "and nothing is on the radar in " + name + ", " + std::to_string(onRadar));
        Check(name == "classic" || whole != nothing, "it shows");
    }

    printf("%d checks, %d failed, %.3f ms per frame with the game's own part\n", g_checks, g_failed, cost);
    fflush(stdout); TerminateProcess(GetCurrentProcess(), g_failed != 0);
}
