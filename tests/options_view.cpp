// Opens the game's own Options window outside the game, with Oxet's tab in it. Presses its controls and saves pictures.
//   options_view "C:\Program Files (x86)\Steam\steamapps\common\Half-Life" <folder for the pictures> [width height]
// It works with both versions of the game that Oxet knows: steam_legacy and the one Steam gives today.
// It loads the game's real menu files (GameUI.dll, vgui2.dll, FileSystem_Stdio.dll) and stands in for the engine that draws them.
// Pictures such as icons are left out, and nothing in the game's folder is changed.
#include "sdk.h"
#include "fake_clipboard.h"
#include "FileSystem.h"
#include "ivoicetweak.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace {
using Panel = void *;
int g_failed, g_checks;
void Check(bool ok, const char *what) { g_checks++; if (!ok) g_failed++; printf("%s  %s\n", ok ? "ok    " : "FAILED", what); fflush(stdout); }
BYTE *g_menu;
// Where things are in the two versions of the menu.
struct Version {
    DWORD stamp;
    DWORD start, engine, funcs, page, setBounds, owner, gameInfo, readGameInfo, open, getHandle, children, child, setTab, sliderEnds, sliderTable, checkTable, pageTable;
    int handle, sheet, apply, tabs, listItems, listChosen, funcsCount;
} constexpr kVersions[] = {
    {0x5F28CEFC, 0x3F0A0, 0xC3C9C, 0xC3C88, 0x655F0, 0x437B0, 0xC3CA4, 0x26120, 0x263F0, 0x2C930, 0x48330, 0x46260, 0x46280, 0x78860, 0x674D0, 0x97A3C, 0x97F9C, 0xA0D44, 0xCC, 0x110, 0x11C, 0x78, 0x154, 0x168, 6},
    {0x670499B2, 0x508A0, 0xC30C0, 0xC30C4, 0x71CD0, 0x4C3C0, 0xC30E0, 0x2F610, 0x2F3E0, 0x3F7C0, 0x47EF0, 0x48020, 0x47FD0, 0x85BA0, 0x72F60, 0x990B4, 0x99670, 0xAADA4, 0x170, 0x118, 0x124, 0x7C, 0x158, 0x16C, 5},
};
const Version *g_v;
bool Today() { return g_v == &kVersions[1]; }
template <class R = void, class... A> R Call(DWORD place, Panel self, A... a) { return reinterpret_cast<R(__thiscall *)(Panel, A...)>(g_menu + place)(self, a...); }
template <class R = void, class... A> R Virtual(int slot, Panel self, A... a) { return (*reinterpret_cast<R(__thiscall ***)(Panel, A...)>(self))[slot](self, a...); }

// The engine's side of the console.
std::map<std::string, cvar_t> g_vars;
std::string g_console, g_typed;
cvar_t *Register(char *name, char *value, int flags) { cvar_t &c = g_vars[name]; c.name = name; c.string = value; c.flags = flags; c.value = static_cast<float>(atof(value)); return &c; }
char g_nothing[4096];

// A list of functions that do nothing, each taking the right number of arguments off the stack.
template <int Slot, class... A> int __fastcall Quiet(void *, void *, A...) { return 0; }
template <int Slot, size_t... N> void *Pick(int count, std::index_sequence<N...>) {
    void *all[] = {[]<size_t... M>(std::index_sequence<M...>) { return reinterpret_cast<void *>(&Quiet<Slot, decltype((void)M, 0)...>); }(std::make_index_sequence<N>{})...};
    return all[count];
}
template <size_t... S> void Fill(void **table, const char *counts, std::index_sequence<S...>) {
    ((table[S] = Pick<static_cast<int>(S)>(counts[S] - '0', std::make_index_sequence<10>{})), ...);
}
void *g_surfaceTable[116], *g_funcsTable[10];
void **g_surface = g_surfaceTable, **g_funcs = g_funcsTable;

// The screen, painted with Windows' own text and boxes.
int kWide = 800, kHigh = 600;
HDC g_dc;
DWORD *g_pixels;
int g_x, g_y, g_penX, g_penY;
RECT g_clip;
BYTE g_colour[4], g_ink[4];
std::vector<HFONT> g_fonts{nullptr};
std::vector<bool> g_symbols{false};   // Marlett, the font with the ticks and arrows
int g_font;
Panel g_panels;   // vgui2's list of panels
unsigned g_root;
std::vector<unsigned> g_popups;

void Box(int x0, int y0, int x1, int y1) {
    GdiFlush();
    for (int y = std::max<int>(y0 + g_y, g_clip.top); y < std::min<int>(y1 + g_y, g_clip.bottom); y++)
        for (int x = std::max<int>(x0 + g_x, g_clip.left); x < std::min<int>(x1 + g_x, g_clip.right); x++) {
            auto *p = reinterpret_cast<BYTE *>(g_pixels + y * kWide + x);
            for (int i = 0; i < 3; i++) p[2 - i] = static_cast<BYTE>((p[2 - i] * (255 - g_colour[3]) + g_colour[i] * g_colour[3]) / 255);
        }
}
#define ON(name, ...) int __fastcall name(void *, void *, ##__VA_ARGS__)
ON(Begin, unsigned panel, bool insets) {
    int in[4]{}, clip[4]{};
    Virtual(10, g_panels, panel, &g_x, &g_y);
    if (insets) Virtual(13, g_panels, panel, &in[0], &in[1], &in[2], &in[3]);
    Virtual(11, g_panels, panel, &clip[0], &clip[1], &clip[2], &clip[3]);
    g_x += in[0]; g_y += in[1];
    g_clip = {std::max(clip[0], 0), std::max(clip[1], 0), std::min(clip[2], kWide), std::min(clip[3], kHigh)};
    const HRGN r = CreateRectRgnIndirect(&g_clip); SelectClipRgn(g_dc, r); DeleteObject(r);
    return 0;
}
ON(Colour1, unsigned c) { memcpy(g_colour, &c, 4); return 0; }
ON(Colour4, int r, int g, int b, int a) { g_colour[0] = BYTE(r); g_colour[1] = BYTE(g); g_colour[2] = BYTE(b); g_colour[3] = BYTE(a); return 0; }
ON(Filled, int a, int b, int c, int d) { Box(a, b, c, d); return 0; }
ON(Outlined, int a, int b, int c, int d) { Box(a, b, c, b + 1); Box(a, d - 1, c, d); Box(a, b, a + 1, d); Box(c - 1, b, c, d); return 0; }
ON(Font, int f) { g_font = f; return 0; }
ON(Ink1, unsigned c) { memcpy(g_ink, &c, 4); return 0; }
ON(Ink4, int r, int g, int b, int a) { g_ink[0] = BYTE(r); g_ink[1] = BYTE(g); g_ink[2] = BYTE(b); g_ink[3] = BYTE(a); return 0; }
ON(PenTo, int x, int y) { g_penX = x; g_penY = y; return 0; }
ON(PenAt, int *x, int *y) { *x = g_penX; *y = g_penY; return 0; }
void Text(const wchar_t *s, int n) {
    SelectObject(g_dc, g_fonts.at(g_font)); SetBkMode(g_dc, TRANSPARENT); SetTextColor(g_dc, RGB(g_ink[0], g_ink[1], g_ink[2]));
    SIZE size{};
    for (int i = 0; i < n; i++) { const wchar_t c = g_symbols[g_font] && s[i] < 256 ? wchar_t(0xF000 + s[i]) : s[i]; if (g_ink[3]) TextOutW(g_dc, g_penX + g_x, g_penY + g_y, &c, 1); GetTextExtentPoint32W(g_dc, &c, 1, &size); g_penX += size.cx; }
}
ON(Print, const wchar_t *s, int n) { Text(s, n); return 0; }
ON(PrintOne, wchar_t c) { Text(&c, 1); return 0; }
ON(NewTexture, int) { static int n; return ++n; }
struct Texture { std::vector<BYTE> rgba; int w = 0, h = 0; bool operator==(const Texture &) const = default; };
std::vector<Texture> g_textures(64);
int g_texture, g_uploads;
ON(SetPixels, int id, const BYTE *rgba, int w, int h, int, bool) { if (w >= 512 && h >= 256) { g_textures.at(id) = {{rgba, rgba + w * h * 4}, w, h}; g_uploads++; } return 0; }
ON(UseTexture, int id) { g_texture = id; return 0; }
ON(DrawTexture, int x0, int y0, int x1, int y1) {
    const auto &t = g_textures.at(g_texture);
    if (t.rgba.empty() || x1 - x0 != t.w || y1 - y0 != t.h) return 0;
    for (int y = 0; y < t.h; y++) for (int x = 0; x < t.w; x++) {
        const BYTE *p = &t.rgba[(y * t.w + x) * 4];
        g_colour[0] = p[0]; g_colour[1] = p[1]; g_colour[2] = p[2]; g_colour[3] = p[3];
        const int sx = x + x0 + g_x, sy = y + y0 + g_y;
        if (p[3] && sx >= g_clip.left && sx < g_clip.right && sy >= g_clip.top && sy < g_clip.bottom) g_pixels[sy * kWide + sx] = p[0] << 16 | p[1] << 8 | p[2];
    }
    return 0;
}
ON(TextureSize, int, int *w, int *h) { *w = *h = 16; return 0; }
ON(ScreenSize, int *w, int *h) { *w = kWide; *h = kHigh; return 0; }
ON(SmallBase, int *w, int *h) { *w = 640; *h = 480; return 0; }   // the sizes today's menu grows from
ON(Base, int *w, int *h) { *w = std::min(1280, kWide); *h = std::min(720, kHigh); return 0; }
ON(Popup, unsigned p, bool, bool, bool, bool, bool) { g_popups.push_back(p); Virtual(24, g_panels, p, true); return 0; }
ON(Gone, unsigned p) { std::erase(g_popups, p); return 0; }
ON(PopupCount) { return static_cast<int>(g_popups.size()); }
ON(PopupAt, int i) { return static_cast<int>(g_popups.at(i)); }
ON(Yes1, unsigned) { return 1; }
ON(NewFont) { g_fonts.push_back(nullptr); g_symbols.push_back(false); return static_cast<int>(g_fonts.size()) - 1; }
ON(Glyphs, int font, const char *name, int tall, int weight, int, int, int flags, int, int) {
    if (!_stricmp(name, "Marlett")) g_symbols.at(font) = true;
    if (!g_fonts.at(font)) g_fonts[font] = CreateFontA(tall, 0, 0, 0, weight, (flags & 1) != 0, 0, 0, !_stricmp(name, "Marlett") ? SYMBOL_CHARSET : DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, name);
    return 1;
}
ON(FontTall, int f) { TEXTMETRICW t; SelectObject(g_dc, g_fonts.at(f)); GetTextMetricsW(g_dc, &t); return t.tmHeight; }
int Width(int f, wchar_t c) { if (g_symbols.at(f) && c < 256) c += 0xF000; SIZE s{}; SelectObject(g_dc, g_fonts.at(f)); GetTextExtentPoint32W(g_dc, &c, 1, &s); return s.cx; }
ON(CharAbc, int f, int c, int *a, int *b, int *d) { *a = *d = 0; *b = Width(f, wchar_t(c)); return 0; }
ON(CharWidth, int f, int c) { return Width(f, wchar_t(c)); }
ON(TextSize, int f, const wchar_t *s, int *w, int *h) { int x = 0; for (; *s; s++) x += Width(f, *s); *w = x; *h = FontTall(nullptr, nullptr, f); return 0; }
ON(PaintChild, unsigned p) { return !Virtual<bool>(23, g_panels, p); }
void Every(unsigned panel, int slot, bool flag) {   // the panel and everything inside it
    if (flag) Virtual(slot, g_panels, panel, false, true); else Virtual(slot, g_panels, panel);
    for (int i = 0; i < Virtual<int>(17, g_panels, panel); i++) Every(Virtual<unsigned>(18, g_panels, panel, i), slot, flag);
}
ON(Solve, unsigned panel, bool) { Every(panel, 40, false); Every(panel, 39, false); Every(panel, 35, false); return 0; }
ON(Workspace, int *a, int *b, int *c, int *d) { *a = *b = 0; *c = kWide; *d = kHigh; return 0; }
ON(Root) { return static_cast<int>(g_root); }
ON(Modes, void **list, int *count) { *list = nullptr; *count = 0; return 0; }

void *Engine(const char *name, int *code) {
    if (code) *code = 0;
    if (!strcmp(name, "VGUI_Surface026")) return &g_surface;
    return nullptr;
}
using Factory = void *(*)(const char *, int *);
Factory Load(const std::string &path) {
    HMODULE dll = LoadLibraryExA(path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!dll) { printf("%s did not load, error %lu\n", path.c_str(), GetLastError()); exit(1); }
    return reinterpret_cast<Factory>(GetProcAddress(dll, "CreateInterface"));
}
void SavePicture(const std::string &path) {
    GdiFlush();
    BITMAPFILEHEADER f{0x4D42, static_cast<DWORD>(54 + kWide * kHigh * 4), 0, 0, 54};
    BITMAPINFOHEADER b{sizeof b, kWide, -kHigh, 1, 32};
    if (FILE *file = fopen(path.c_str(), "wb")) { fwrite(&f, 14, 1, file); fwrite(&b, 40, 1, file); fwrite(g_pixels, 4, kWide * kHigh, file); fclose(file); }
}
}

// Says where it went wrong: the file and the place in it, and the calls that led there.
LONG WINAPI Crashed(EXCEPTION_POINTERS *e) {
    const auto say = [](DWORD at) {
        HMODULE m = nullptr; char name[MAX_PATH]{};
        if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(at), &m)) return false;
        GetModuleFileNameA(m, name, MAX_PATH);
        printf("  %s + %lX\n", strrchr(name, '\\') + 1, at - reinterpret_cast<DWORD>(m));
        return true;
    };
    printf("CRASHED, code %lX at %lX\n", e->ExceptionRecord->ExceptionCode, e->ContextRecord->Eip); say(e->ContextRecord->Eip);
    const auto *stack = reinterpret_cast<const DWORD *>(e->ContextRecord->Esp);
    for (int i = 0, n = 0; i < 400 && n < 24 && !IsBadReadPtr(stack + i, 4); i++) n += say(stack[i]);
    TerminateProcess(GetCurrentProcess(), 3);
    return 0;
}

int main(int argc, char **argv) {
    // Windows hides a crash inside a timer, so catch it before Windows does.
    AddVectoredExceptionHandler(1, [](EXCEPTION_POINTERS *e) -> LONG { return e->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION || e->ExceptionRecord->ExceptionCode == EXCEPTION_STACK_OVERFLOW ? Crashed(e) : EXCEPTION_CONTINUE_SEARCH; });
    if (argc < 3) { puts("options_view <folder with hl.exe> <folder for the pictures> [width height]"); return 2; }
    if (argc > 4) { kWide = atoi(argv[3]); kHigh = atoi(argv[4]); }
    setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string game = argv[1], out = argv[2];
    char here[MAX_PATH]; GetModuleFileNameA(nullptr, here, MAX_PATH); *strrchr(here, '\\') = 0;
    BITMAPINFO info{{sizeof(BITMAPINFOHEADER), kWide, -kHigh, 1, 32}};
    g_dc = CreateCompatibleDC(nullptr);
    SelectObject(g_dc, CreateDIBSection(g_dc, &info, DIB_RGB_COLORS, reinterpret_cast<void **>(&g_pixels), nullptr, 0));

    SetCurrentDirectoryA(game.c_str());
    const Factory files = Load(game + "\\FileSystem_Stdio.dll"), vgui = Load(game + "\\vgui2.dll"), menu = Load(game + "\\valve\\cl_dlls\\GameUI.dll");
    g_menu = reinterpret_cast<BYTE *>(GetModuleHandleA("GameUI.dll"));
    for (const Version &v : kVersions) if (reinterpret_cast<const IMAGE_NT_HEADERS32 *>(g_menu + reinterpret_cast<const IMAGE_DOS_HEADER *>(g_menu)->e_lfanew)->FileHeader.TimeDateStamp == v.stamp) g_v = &v;
    if (!g_v) { puts("this is a version of the game the test does not know"); return 2; }
    printf("%s, %dx%d\n", Today() ? "the version Steam gives today" : "steam_legacy", kWide, kHigh);
    if (Today()) Fill(g_surfaceTable, "1000121144" "4431142221" "1021146114" "1122122212" "2261110020" "1110001010" "9115240410" "1111111212" "4420002222" "1101644201" "1112221133" "011810", std::make_index_sequence<116>{});
    else Fill(g_surfaceTable, "1000121144" "4431142221" "1021146114" "1122112212" "2261110020" "1110001010" "9115240410" "1111111212" "4420002222" "1101644201" "133011810", std::make_index_sequence<109>{});
    const std::pair<int, void *> ours[] = {{4, reinterpret_cast<void *>(Yes1)}, {3, (void *)Root}, {5, (void *)Begin}, {7, (void *)Colour1}, {8, (void *)Colour4}, {9, (void *)Filled}, {10, (void *)Outlined}, {13, (void *)Font},
        {14, (void *)Ink1}, {15, (void *)Ink4}, {16, (void *)PenTo}, {17, (void *)PenAt}, {18, (void *)Print}, {19, (void *)PrintOne}, {20, (void *)PrintOne}, {28, (void *)TextureSize}, {26, (void *)SetPixels}, {27, (void *)UseTexture}, {29, (void *)DrawTexture}, {31, (void *)NewTexture}, {32, (void *)ScreenSize},
        {42, (void *)Popup}, {59, (void *)NewFont}, {60, (void *)Glyphs}, {62, (void *)FontTall}, {63, (void *)CharAbc}, {64, (void *)CharWidth}, {65, (void *)TextSize}, {74, (void *)Gone}, {69, (void *)PopupCount}, {70, (void *)PopupAt},
        {71, (void *)PaintChild}, {77, (void *)Solve}, {80, (void *)Workspace}, {30, (void *)Yes1}, {48, (void *)Quiet<0, int, int>}};
    for (auto &o : ours) g_surfaceTable[o.first] = o.second;
    if (Today()) { g_surfaceTable[82] = (void *)SmallBase; g_surfaceTable[104] = (void *)Base; }
    Fill(g_funcsTable, Today() ? "1211123501" : "1211123601", std::make_index_sequence<10>{});
    g_funcsTable[5] = (void *)Modes;

    auto *fs = static_cast<IFileSystem *>(files("VFileSystem009", nullptr));
    fs->Mount();
    for (const char *folder : {"\\cstrike", "\\valve", "\\platform"}) fs->AddSearchPath((game + folder).c_str(), folder[1] == 'c' ? "GAME" : folder[1] == 'v' ? "DEFAULTGAME" : "PLATFORM");
    puts("files ready");

    Factory all[] = {menu, Engine, vgui, files};
    Check(reinterpret_cast<bool(__cdecl *)(const char *, Factory *, int)>(g_menu + g_v->start)("GameUI", all, 4), "the menu file accepts the stand-in engine");
    g_panels = vgui("VGUI_Panel007", nullptr);
    const Panel ivgui = vgui("VGUI_ivgui006", nullptr), scheme = vgui("VGUI_Scheme009", nullptr), words = vgui("VGUI_Localize003", nullptr);
    Virtual<int>(1, scheme, "Resource/TrackerScheme.res", "BaseUI");
    for (const char *f : {"resource/platform_english.txt", "resource/vgui_english.txt", "resource/gameui_english.txt", "resource/valve_english.txt", "resource/cstrike_english.txt"}) Virtual<bool>(1, words, static_cast<void *>(fs), f);

    // Oxet starts the way the engine starts it.
    static cl_enginefunc_t engine;
    for (void **p = reinterpret_cast<void **>(&engine), **end = p + sizeof engine / 4; p < end; p++) *p = reinterpret_cast<void *>(+[]() -> void * { return g_nothing; });
    engine.pfnRegisterVariable = Register;
    engine.pfnGetCvarPointer = [](const char *n) -> cvar_t * { auto it = g_vars.find(n); return it == g_vars.end() ? nullptr : &it->second; };
    engine.pfnGetCvarFloat = [](char *n) { auto it = g_vars.find(n); return it == g_vars.end() ? 0.f : it->second.value; };
    engine.pfnGetCvarString = [](char *n) { auto it = g_vars.find(n); return it == g_vars.end() ? g_nothing : it->second.string; };
    engine.Cvar_SetValue = [](char *n, float v) { g_vars[n].value = v; };
    engine.COM_LoadFile = [](char *path, int, int *length) -> byte * {
        for (const char *folder : {"cstrike\\", "valve\\"}) if (FILE *f = fopen((std::string(folder) + path).c_str(), "rb")) {
            fseek(f, 0, SEEK_END); const long n = ftell(f); rewind(f);
            auto *data = static_cast<byte *>(malloc(n + 1)); fread(data, 1, n, f); data[n] = 0; fclose(f);
            if (length) *length = n;
            return data;
        }
        return nullptr;
    };
    engine.COM_FreeFile = [](void *p) { free(p); };
    engine.pfnConsolePrint = [](const char *t) { g_console += t; };
    engine.pfnClientCmd = [](char *t) { g_typed += t; return 1; };
    engine.pfnGetGameDirectory = []() -> const char * { return "cstrike"; };
    static IVoiceTweak voice{[] { return 0; }, [] {}, [](VoiceTweakControl, float) {}, [](VoiceTweakControl) { return .5f; }, [] { return 0; }};
    engine.pVoiceTweak = &voice;
    engine.COM_ParseFile = [](char *text, char *word) -> char * {
        *word = 0;
        while (text && *text && *text <= ' ') text++;
        while (text && text[0] == '/' && text[1] == '/') { while (*text && *text != '\n') text++; while (*text && *text <= ' ') text++; }
        if (!text || !*text) return nullptr;
        const bool quoted = *text == '"';
        if (quoted) text++;
        while (*text && (quoted ? *text != '"' : *text > ' ')) *word++ = *text++;
        *word = 0;
        return *text && quoted ? text + 1 : text;
    };
    if (!Today()) memcpy(g_menu + 0xC3A68, &engine, 0x87 * 4);   // this one also uses its own copy
    *reinterpret_cast<void **>(g_menu + g_v->engine) = Today() ? static_cast<void *>(&engine) : g_menu + 0xC3A68;
    *reinterpret_cast<void **>(g_menu + g_v->funcs) = &g_funcs;
    if (Today()) *reinterpret_cast<void **>(g_menu + 0xC2FB4) = reinterpret_cast<void *>(+[]() -> const char * { return "cstrike"; });   // the menu asks which game this is
    HMODULE oxet = LoadLibraryA((std::string(here) + "\\cl_dlls\\client.dll").c_str());
    Check(fake::Install(oxet) == 6, "the test has its own clipboard");
    reinterpret_cast<int (*)(cl_enginefunc_t *, int)>(GetProcAddress(oxet, "Initialize"))(&engine, CLDLL_INTERFACE_VERSION);
    reinterpret_cast<void (*)()>(GetProcAddress(oxet, "HUD_Init"))();
    puts("Oxet ready");

    // The panel that owns the windows. The real one also has the menu buttons, which this does not need.
    auto *main = static_cast<BYTE *>(calloc(1, 0x200));
    Call<Panel>(g_v->page, main, static_cast<Panel>(nullptr), "Main", false);
    Call(g_v->setBounds, main, 0, 0, kWide, kHigh);
    memset(main + (Today() ? 0x160 : 0xC0), 0xFF, Today() ? 0x30 : 0x40);   // no windows yet
    g_root = Virtual<unsigned>(0, main);
    if (Today()) {   // here it lies in the engine's panel, and what is in it grows with the screen
        const Panel screen = calloc(1, 0x200);
        Call<Panel>(g_v->page, screen, static_cast<Panel>(nullptr), "Screen", false);
        Call(g_v->setBounds, screen, 0, 0, kWide, kHigh);
        g_root = Virtual<unsigned>(0, screen);
        Virtual(36, main, g_root);
        Virtual(29, screen, true);
        Call(0x4C560, main, 1);
    }
    Virtual(29, main, true);
    *reinterpret_cast<void **>(g_menu + g_v->owner) = main;
    Call(g_v->readGameInfo, reinterpret_cast<Panel(__cdecl *)()>(g_menu + g_v->gameInfo)());   // reads which game this is

    auto frame = [&](int n = 3) {
        for (int i = 0; i < n; i++) {
            Sleep(20);
            for (MSG m; PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);) DispatchMessageW(&m);   // the engine's loop does this too
            Virtual(6, ivgui);
            for (unsigned p : std::vector<unsigned>(g_popups)) if (Virtual<bool>(15, g_panels, p)) Solve(nullptr, nullptr, p, true);
        }
    };
    frame();
    const auto options = [&] { if (Today()) Call(g_v->open, main, "OpenOptionsDialog"); else Call(g_v->open, main); };
    options();
    const Panel dialog = Call<Panel>(g_v->getHandle, main + g_v->handle);
    Check(dialog != nullptr, "the Options window opens");
    if (!dialog) return 1;
    frame(8);
    std::function<Panel(Panel, const char *)> findIn = [&](Panel in, const char *name) -> Panel {
        for (int i = 0, n = Call<int>(g_v->children, in); i < n; i++) {
            const Panel p = Call<Panel>(g_v->child, in, i);
            if (!_stricmp(Virtual<const char *>(18, p), name)) return p;
            if (const Panel deeper = findIn(p, name)) return deeper;
        }
        return nullptr;
    };
    auto find = [&](const char *name) { return findIn(dialog, name); };
    double painted = 0;   // milliseconds the last picture took
    auto picture = [&](const char *name) {
        frame(4);
        g_clip = {0, 0, kWide, kHigh}; SelectClipRgn(g_dc, nullptr); for (int i = 0; i < kWide * kHigh; i++) g_pixels[i] = 0x202830;
        LARGE_INTEGER a, b, f; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a);
        Virtual(41, g_panels, Virtual<unsigned>(0, dialog), true, true);
        QueryPerformanceCounter(&b); painted = (b.QuadPart - a.QuadPart) * 1000. / f.QuadPart;
        SavePicture(out + "\\options_" + name + ".bmp");
    };
    const Panel page = find("OxetPage");
    Check(page != nullptr, "Oxet's tab is in it");
    if (!page) { puts(g_console.c_str()); return 1; }
    const Panel sheet = *reinterpret_cast<Panel *>(static_cast<BYTE *>(dialog) + g_v->sheet), sections = find("OxetSections");
    const int tabs = *reinterpret_cast<int *>(static_cast<BYTE *>(sheet) + g_v->tabs);
    Call(g_v->setTab, sheet, 4); picture("game_video");   // one of the game's own, to compare with
    Call(g_v->setTab, sheet, 0); picture("multiplayer");
    for (const char *old : {"CrosshairLabel", "CrosshairImage", "CrosshairSizeComboBox", "CrosshairColorComboBox", "CrosshairTranslucencyCheckbox"}) {
        const Panel p = find(old); Check(p && !Virtual<bool>(30, p), (std::string(old) + " is hidden").c_str());
    }
    Call(g_v->setTab, sheet, tabs - 1);
    const char *names[] = {"video", "crosshair", "viewmodel", "radar", "hud", "killfeed", "chat", "buy", "effects", "stats", "setups"};
    const auto section = [&](int i) { Call(g_v->setTab, sections, i + 1); };   // the looks stand before the first
    picture("looks");
    for (int i = 0; i < 11; i++) { section(i); picture(names[i]); }

    const Panel apply = *reinterpret_cast<Panel *>(static_cast<BYTE *>(dialog) + g_v->apply);
    int shown = 0;
    for (auto &v : g_vars) if (v.second.flags & FCVAR_ARCHIVE) { const bool there = find(v.first.c_str()) != nullptr; shown += there; if (!there) printf("not in the tab: %s\n", v.first.c_str()); Check(there, (v.first + " has a control").c_str()); }
    printf("%d settings, %d tabs\n", shown, tabs);

    std::map<std::string, float> before; for (auto &v : g_vars) before[v.first] = v.second.value;
    auto press = [&] { Virtual(87, dialog, "Apply"); frame(); };
    press();
    for (auto &v : g_vars) if (v.second.flags & FCVAR_ARCHIVE) Check(v.second.value == before[v.first], (v.first + " keeps its value when nothing was changed").c_str());
    Check(!Virtual<bool>(48, apply), "Apply is grey at first");
    const char *const kNames[] = {"video", "crosshair", "viewmodel", "radar", "hud", "killfeed", "chat", "buy", "effects", "stats", "setups"};
    // The examples follow what you choose, before Apply.
    const auto slide = [&](const char *name, float to) { Virtual(134, find(name), static_cast<int>(to * 100), true); };
    const auto pick = [&](const char *name, int item) { Virtual(207, find(name), *reinterpret_cast<int *>(*reinterpret_cast<BYTE **>(static_cast<BYTE *>(find(name)) + g_v->listItems) + 0x204 * item + 0x200)); };
    const auto example = [&](const char *name) { picture(name); return g_textures; };
    section(1);
    const auto own = example("example_crosshair_own");
    pick("crosshair_style", 1); slide("crosshair_red", 0); slide("crosshair_green", 255); slide("crosshair_blue", 255); slide("crosshair_size", 12); slide("crosshair_thickness", 2); slide("crosshair_outline", 1);
    Check(example("example_crosshair") != own, "the crosshair example changes with the sliders");
    pick("crosshair_style", 2); const auto spread = example("example_spread"); bool spreads = false; for (int i = 0; i < 5 && !spreads; i++) { Sleep(400); spreads = example("example_spread2") != spread; } Check(spreads, "a crosshair that spreads moves in its example");
    const auto visible = [&](const char *name) { return Virtual<bool>(30, find(name)); };
    Check(visible("crosshair_size") && !visible("scope_dot"), "at first the sliders are for the normal crosshair");
    pick("OxetCrosshairPart", 1); frame(); Check(!visible("crosshair_size") && !visible("crosshair_style") && visible("scope_style") && visible("scope_t") && !visible("scope_dot"), "the list switches to the sniper scope");
    const auto scoped = example("example_scope"); slide("scope_red", 255); Check(example("example_scope0") == scoped, "it shows the game's own until you choose yours"); pick("scope_style", 1); Check(example("example_scope1") != scoped, "yours shows up"); slide("scope_thickness", 3); slide("scope_outline", 1); slide("scope_gap_x", 0); slide("scope_gap_y", 0); const auto joined = example("example_scope2");
    slide("scope_gap_x", 30); slide("scope_length", 50); example("example_scope3"); pick("OxetCrosshairPart", 2); frame(); Check(visible("scope_dot") && visible("scope_dot_red") && !visible("scope_red") && !visible("crosshair_red"), "the dot has its own page");
    slide("scope_dot", 6); slide("scope_dot_green", 255); Check(example("example_scope4") != joined, "the dot shows in the example"); pick("OxetCrosshairPart", 0); frame();
    section(2);
    const auto held = example("example_viewmodel"); Sleep(100); Check(example("example_viewmodel") == held, "the weapon stands still");
    slide("viewmodel_bob", 2); const auto walking = example("example_walk"); Sleep(200); Check(example("example_walk2") != walking, "it moves for a moment when you change the walking movement");
    slide("viewmodel_bob", 1); slide("viewmodel_offset_x", -3); slide("viewmodel_offset_z", -2); slide("viewmodel_fov", 70); Sleep(4200); Check(example("example_viewmodel2") != held, "the weapon moves with the sliders");
    section(3);
    pick("radar_style", 1); const auto map = example("example_radar"); Sleep(100); Check(example("example_radar") != map, "the radar turns");
    slide("radar_x", 100); slide("radar_scale", 2); slide("radar_range", 2048); example("example_radar2");
    // The HUD: one list chooses which part the sliders are for.
    section(4);
    const auto seen = [&](const char *name) { return Virtual<bool>(30, find(name)); };
    Check(seen("hud_scale") && seen("hud_red") && !seen("hud_health_x") && !seen("hud_timer_red"), "at first the HUD shows what every part shares");
    Check(!seen("hud_background"), "the game's own HUD has no background to change");
    pick("OxetHudPart", 3); const auto ownAmmo = example("example_hud_own_ammo"); slide("hud_ammo_x", 40); slide("hud_ammo_scale", 1.5f); Check(example("example_hud_own_moved") != ownAmmo, "the game's own HUD can be moved too");
    slide("hud_ammo_x", 100); slide("hud_ammo_scale", 1); Check(example("example_hud_own_back") == ownAmmo, "and put back"); pick("OxetHudPart", 0);
    slide("hud_red", 90); slide("hud_green", 255); slide("hud_blue", 130); example("example_hud_own_green"); slide("hud_red", 255); slide("hud_green", 176); slide("hud_blue", 64);
    const auto gameHud = example("example_hud_own"); pick("hud_style", 1); const auto oxetHud = example("example_hud"); Check(gameHud != oxetHud, "the HUD example shows your choice");
    pick("OxetHudPart", 3); const auto ammo = example("example_hud_ammo"); Check(ammo != oxetHud && seen("hud_ammo_x") && !seen("hud_ammo_red") && !seen("hud_scale") && !seen("hud_money_x"), "choosing ammo shows the sliders for ammo");
    slide("hud_ammo_x", 50); slide("hud_ammo_scale", 2); Check(example("example_hud_moved") != ammo, "and they move it");
    pick("OxetHudPart", 0); Virtual(173, find("hud_same_color"), false); frame(); pick("OxetHudPart", 3); frame(); Check(seen("hud_ammo_red"), "with its own colour it gets colour sliders");
    slide("hud_ammo_green", 0); slide("hud_ammo_blue", 0); example("example_hud_red");
    Virtual(173, find("hud_same_color"), true); pick("OxetHudPart", 0);
    const auto oxetBefore = example("example_hud_before"); pick("hud_style", 2); const auto csgo = example("example_hud_csgo"); pick("hud_style", 3); const auto cs2 = example("example_hud_cs2"); Check(csgo != oxetHud && cs2 != csgo && cs2 != oxetHud && seen("hud_background"), "each HUD style looks different");
    pick("OxetHudPart", 1); example("example_hud_cs2_health"); pick("hud_style", 2); example("example_hud_csgo_health"); pick("hud_style", 0);
    pick("OxetHudPart", 6); const auto marks = example("example_hits"); Check(marks != gameHud && seen("damage_scale") && seen("damage_red") && !seen("messages_x") && !seen("hud_scale") && !seen("hud_timer_x"), "damage direction has its own sliders");
    slide("damage_blue", 255); Check(example("example_hits_blue") != marks, "the marks change colour"); slide("damage_blue", 0); pick("damage_style", 1); const auto arcs = example("example_hits_arcs"); Check(arcs != marks, "arcs look different"); slide("damage_scale", 2); slide("damage_distance", .5f); Check(example("example_hits_arcs2") != arcs, "and change with the sliders");
    slide("damage_scale", 1); slide("damage_distance", 1); pick("damage_style", 0); Check(example("example_hits_back") == marks, "and back to the game's own");
    pick("OxetHudPart", 7); const auto message = example("example_message"); Check(message != marks && seen("messages_x") && seen("messages_blue") && !seen("damage_scale"), "round messages have their own sliders");
    slide("messages_scale", 2); slide("messages_y", 10); slide("messages_background", 140); slide("messages_blue", 200); Check(example("example_message2") != message, "and the example follows them");
    slide("messages_scale", 1); slide("messages_y", 35); slide("messages_background", 0); slide("messages_blue", 30);
    pick("OxetHudPart", 8); const auto weapons = example("example_weapons"); Check(weapons != message && seen("weapons_x") && seen("weapons_red") && !seen("messages_x") && !seen("weapons_time") && !seen("weapons_always"), "the weapon list has its own sliders");
    slide("weapons_x", 60); slide("weapons_scale", 1.4f); slide("weapons_red", 80); Check(example("example_weapons_moved") != weapons, "and the example follows them"); slide("weapons_x", 8); slide("weapons_scale", 1); slide("weapons_red", 255); Check(example("example_weapons_back") == weapons, "and goes back");
    pick("weapons_style", 1); const auto likeCsgo = example("example_weapons_csgo"); Check(likeCsgo != weapons && seen("weapons_time") && seen("weapons_always") && seen("weapons_background"), "like CS:GO, with more to change"); pick("weapons_style", 2); Check(example("example_weapons_cs2") != likeCsgo, "and like CS2"); pick("weapons_style", 0);
    pick("OxetHudPart", 9); const auto board = example("example_board"); Check(board != weapons && seen("scoreboard_style") && !seen("scoreboard_scale") && !seen("weapons_x"), "the scoreboard starts as the game's own, with nothing to change");
    pick("scoreboard_style", 1); const auto modern = example("example_board_modern"); Check(modern != board && seen("scoreboard_scale") && seen("scoreboard_alpha"), "the modern one can be changed");
    slide("scoreboard_scale", 1.5f); slide("scoreboard_alpha", 90); Check(example("example_board_moved") != modern, "and the example follows"); slide("scoreboard_scale", 1); slide("scoreboard_alpha", 220); Check(example("example_board_back") == modern, "and goes back"); pick("scoreboard_style", 0);
    pick("OxetHudPart", 0); pick("hud_style", 1); Check(example("example_hud_back") == oxetBefore, "the HUD is as before");
    // The killfeed: one list chooses what the colour sliders are for.
    section(5);
    const auto feed = example("example_killfeed"); Check(seen("killfeed_ct_red") && !seen("killfeed_t_red") && !seen("killfeed_me_blue") && seen("killfeed_time"), "at first the colour sliders are for CT names");
    Virtual(173, find("killfeed_me"), true); frame(); const auto boxed = example("example_killfeed_me"); Check(boxed != feed, "the example shows the box around your own kill");
    pick("OxetKillfeedColor", 3); frame(); Check(!seen("killfeed_ct_red") && seen("killfeed_me_red"), "the list switches to the box"); slide("killfeed_me_green", 255); Check(example("example_killfeed_colour") != boxed, "and its colour changes");
    slide("killfeed_scale", 2); slide("killfeed_x", 0); slide("killfeed_y", 100); slide("killfeed_background", 150); example("example_killfeed_moved"); pick("OxetKillfeedColor", 0); frame();
    slide("killfeed_scale", 1); slide("killfeed_x", 100); slide("killfeed_y", 0); slide("killfeed_background", 0);
    // The chat: one list chooses what the colour sliders are for.
    section(6);
    const auto chat = example("example_chat"); Check(seen("chat_red") && !seen("chat_ct_red") && !seen("chat_t_blue") && seen("chat_time"), "at first the colour sliders are for the messages");
    slide("chat_red", 255); slide("chat_green", 255); slide("chat_blue", 255); Check(example("example_chat_white") != chat, "the example shows the colour of the messages"); pick("OxetChatColor", 2); frame(); Check(!seen("chat_red") && seen("chat_t_red"), "the list switches to T names");
    slide("chat_scale", 2); slide("chat_x", 100); slide("chat_y", 40); slide("chat_background", 150); Virtual(173, find("chat_typing"), true); frame(); example("example_chat_moved");
    slide("chat_scale", 1); slide("chat_x", 0); slide("chat_y", 100); slide("chat_background", 0); slide("chat_green", 180); slide("chat_blue", 30); Virtual(173, find("chat_typing"), false); pick("OxetChatColor", 0); frame(); Check(example("example_chat_back") == chat, "and everything can be put back");
    // The buy menu: every style has its own example.
    section(7);
    const auto shop = example("example_buy_game"); pick("buymenu_style", 1); const auto shopList = example("example_buy_list"); pick("buymenu_style", 2); const auto shopWheel = example("example_buy_wheel"); pick("buymenu_style", 3); const auto shopColumns = example("example_buy_columns");
    Check(shop != shopList && shopList != shopWheel && shopWheel != shopColumns, "each buy menu has its own example"); slide("buymenu_red", 0); slide("buymenu_blue", 255); slide("buymenu_background", 90); Check(example("example_buy_blue") != shopColumns, "in the chosen colour");
    slide("buymenu_red", 255); slide("buymenu_blue", 0); slide("buymenu_background", 200); pick("buymenu_style", 0); frame(); Check(example("example_buy_back") == shop, "and it can be put back");
    section(8);
    const auto grey = example("example_effects"); slide("smoke_red", 120); slide("smoke_green", 70); slide("smoke_blue", 200); slide("flash_red", 20); slide("flash_green", 20); slide("flash_blue", 30);
    Check(example("example_effects_colours") != grey, "the smoke and flash example shows your choice");
    // FPS and ping.
    section(9);
    const auto off = example("example_stats_off"); Virtual(173, find("stats_fps"), true); Virtual(173, find("stats_ping"), true); frame(); const auto two = example("example_stats"); Check(two != off, "the example shows what you tick");
    Virtual(173, find("stats_loss"), true); Virtual(173, find("stats_choke"), true); frame(); const auto row = example("example_stats_all"); pick("stats_stacked", 1); slide("stats_x", 0); slide("stats_background", 130); slide("stats_scale", 1.5f); slide("stats_blue", 90); Check(example("example_stats_stacked") != row, "and where and how");
    for (const char *n : {"stats_fps", "stats_ping", "stats_loss", "stats_choke"}) Virtual(173, find(n), false);
    pick("stats_stacked", 0); slide("stats_x", 50); slide("stats_background", 0); slide("stats_scale", 1); slide("stats_blue", 255);
    // Saving, loading and sharing. The files go next to the test, not in the game.
    section(10);
    {
        const std::filesystem::path folder = std::filesystem::path(here) / "oxet"; std::filesystem::remove_all(folder);
        const auto click = [&](const char *name) { Virtual(182, find(name)); frame(); char said[300] = ""; Virtual(137, find("OxetSetupResult"), said, 300); return std::string(said); };
        const auto type = [&](const char *name) { Virtual(134, find("OxetSetupName"), name); };
        const auto typed_ = [&] { char t[100] = ""; Virtual(137, find("OxetSetupName"), t, 100); return std::string(t); };
        picture("setups_empty"); Check(click("OxetSave") == "Type a name first.", "Save needs a name"); Check(click("OxetUndo") == "There is nothing to bring back yet.", "nothing to bring back at first");
        slide("crosshair_size", 33); pick("crosshair_style", 1); type("my setup"); Check(click("OxetSave") == "Saved as my setup." && std::filesystem::exists(folder / "my setup.txt"), "Save makes a file"); Check(g_vars["crosshair_size"].value == 33, "with what you see, also before Apply");
        Check(click("OxetSave").find("Save once more") != std::string::npos && click("OxetSave") == "Saved as my setup.", "it asks before it replaces one"); type("second one"); click("OxetSave"); picture("setups_saved");
        const Panel names_ = find("OxetSetupName"), menu_ = Virtual<Panel>(213, names_); Virtual(217, names_); frame(); Check(Virtual<bool>(30, menu_) && Virtual<int>(197, names_) == 2, "the list opens with both names in it"); Virtual(215, names_); frame();
        type(""); Virtual(207, names_, 0); frame(); Check(typed_() == "my setup" || typed_() == "second one", "choosing one fills in its name");
        slide("crosshair_size", 70); press(); Check(g_vars["crosshair_size"].value == 70, "changed after that"); type("my setup"); Check(click("OxetLoad") == "Loaded my setup." && g_vars["crosshair_size"].value == 33 && Virtual<int>(135, find("crosshair_size")) == 3300, "Load brings it back, and the sliders show it");
        Check(click("OxetUndo") == "Your previous settings are back." && g_vars["crosshair_size"].value == 70 && Virtual<int>(135, find("crosshair_size")) == 7000, "and that can be undone");
        const std::string shared = click("OxetShare"); picture("setups_code"); Check(shared.starts_with("OXET-") && shared.starts_with(fake::g_copied) && !fake::g_copied.empty(), "Copy my code copies it"); slide("crosshair_size", 5); press();
        Check(click("OxetPaste") == "You now use that crosshair." && g_vars["crosshair_size"].value == 70, "and it works when it comes back"); fake::g_copied = "hello"; Check(click("OxetPaste") == "You have not copied a crosshair code.", "something else on the clipboard changes nothing");
        { std::ofstream(folder / "from a friend.txt") << "exec evil.cfg"; } click("OxetFolder"); Check(fake::g_opened.ends_with("\\oxet"), "the button opens the folder"); type("from a friend"); Check(click("OxetLoad").find("was not loaded") != std::string::npos, "a file that is something else is refused"); picture("setups_refused"); Check(typed_() == "from a friend", "the name stays");
        for (auto &v : g_vars) v.second.value = before[v.first]; Virtual(158, page); frame(); std::filesystem::remove_all(folder);
    }
    // Complete looks: one click, and the picture and every slider follow.
    {
        section(-1);
        const std::filesystem::path folder = std::filesystem::path(here) / "oxet"; std::filesystem::remove_all(folder);
        const auto click = [&](const char *name) { Virtual(182, find(name)); frame(); char said[300] = ""; Virtual(137, find("OxetLookResult"), said, 300); return std::string(said); };
        g_vars["crosshair_size"].value = 21; g_vars["rt_ao"].value = .5f; g_vars["stats_fps"].value = 1; g_vars["hud_scale"].value = 1.5f; Virtual(158, page); frame(); press(); Check(!Virtual<bool>(48, apply), "Apply is grey before the first look");
        const auto mine = example("example_look_mine"); Check(click("OxetLookUndo") == "There is nothing to bring back yet.", "no look to undo at first");
        std::vector<decltype(g_textures)> seen_{mine};
        for (const auto &[key, name] : {std::pair{"csgo", "CS:GO"}, {"cs2", "CS2"}, {"minimal", "Minimal"}, {"classic", "Classic"}}) {
            Check(click((std::string("OxetLook_") + key).c_str()) == std::string("You now have the ") + name + " look.", (std::string(name) + " with one click").c_str());
            const auto now = example((std::string("example_look_") + key).c_str()); for (const auto &s : seen_) Check(now != s, "each look has its own picture"); seen_.push_back(now);
            printf("the whole screen: %.1f ms\n", painted);
            Check(g_vars["rt_ao"].value == .5f && g_vars["stats_fps"].value == 1, "what is not part of a look stays"); Check(!Virtual<bool>(48, apply), "and there is nothing left to apply");
            Check(Virtual<int>(135, find("crosshair_size")) == lroundf(g_vars["crosshair_size"].value * 100), "the sliders show it");
        }
        Check(click("OxetLook_classic") == "You already have the Classic look.", "a second click says so");
        Check(click("OxetLookUndo") == "Your previous settings are back." && g_vars["crosshair_size"].value == 21 && example("example_look_undo") == mine, "one click brings back what you had before the first look");
        for (auto &v : g_vars) v.second.value = before[v.first]; Virtual(158, page); frame(); std::filesystem::remove_all(folder);
    }
    // The time to draw one, without the time this program needs for the rest of the window.
    for (int part = 1; part < 10; part++) {
        section(part);
        const char *move[] = {"", "crosshair_gap", "viewmodel_offset_y", "radar_y", "hud_scale", "killfeed_scale", "chat_scale", "buymenu_scale", "smoke_red", "stats_scale"};
        double changed = 0, still = 0;
        if (part == 1) pick("crosshair_style", 1);
        for (int i = 0; i < 10; i++) { slide(move[part], static_cast<float>(i % 5)); picture("example_time"); changed += painted; if (part == 3) Virtual(173, find("radar_rotate"), false); picture("example_time"); still += painted; }
        printf("%s: %.1f ms to draw the window with a new example, %.1f ms without\n", kNames[part], changed / 10, still / 10);
    }
    for (const char *name : {"viewmodel_fov", "viewmodel_offset_x"}) g_vars[name].value = before[name];
    // Move every slider, tick every box and choose the second item of every list.
    std::map<std::string, float> want;
    for (auto &v : g_vars) {
        const Panel p = (v.second.flags & FCVAR_ARCHIVE) ? find(v.first.c_str()) : nullptr;
        if (!p) continue;
        BYTE *table = *reinterpret_cast<BYTE **>(p);
        if (table == g_menu + g_v->sliderTable) {
            int low, high; Call(g_v->sliderEnds, p, &low, &high);
            int to = low + (high - low) / 3 + 3;
            if (fabsf(to / 100.f - v.second.value) < .06f) to = low + (high - low) * 3 / 4;   // that is where it was already
            Virtual(134, p, to, true); want[v.first] = -1;
        } else if (table == g_menu + g_v->checkTable) { Virtual(173, p, v.second.value == 0); want[v.first] = v.second.value == 0; }
        else { Virtual(207, p, *reinterpret_cast<int *>(*reinterpret_cast<BYTE **>(static_cast<BYTE *>(p) + g_v->listItems) + 0x204 + 0x200)); want[v.first] = v.first == "rt_quality" ? 2.f : 1.f; }
    }
    frame();
    Check(Virtual<bool>(48, apply), "a change wakes up Apply");
    Check(g_vars["viewmodel_fov"].value == 90, "nothing changes before Apply");
    for (int i = 0; i < 11; i++) { section(i); picture((std::string(names[i]) + "_changed").c_str()); }
    press();
    for (auto &w : want) {
        const float v = g_vars[w.first].value;
        printf("  %-24s %g -> %g\n", w.first.c_str(), before[w.first], v);
        Check(w.second < 0 ? v != before[w.first] && fabsf(v * 10 - roundf(v * 10)) < .001f : v == w.second, (w.first + " is saved").c_str());
    }
    // Cancel throws changes away, and a change made in the console shows up the next time.
    g_vars["crosshair_size"].value = 42; frame();
    Virtual(134, find("crosshair_size"), 100, true); frame(); Virtual(87, dialog, "Cancel"); frame(8);
    Check(g_vars["crosshair_size"].value == 42, "Cancel changes nothing");
    Check(!Call<Panel>(g_v->getHandle, main + g_v->handle), "Cancel closes the window");
    g_vars["crosshair_style"].value = 2;
    options();
    const Panel again = Call<Panel>(g_v->getHandle, main + g_v->handle); frame(8);
    auto findAgain = [&](const char *name) { return again ? findIn(again, name) : nullptr; };
    Check(findAgain("OxetPage"), "the tab is there again after closing and opening");
    if (findAgain("crosshair_size")) Check(Virtual<int>(135, findAgain("crosshair_size")) == 4200 && *reinterpret_cast<int *>(static_cast<BYTE *>(findAgain("crosshair_style")) + g_v->listChosen) == 2, "and it shows what the console set");

    reinterpret_cast<void (*)()>(GetProcAddress(oxet, "HUD_Shutdown"))();
    const Panel left = findAgain("OxetPage");
    Check(left && *reinterpret_cast<BYTE **>(left) == g_menu + g_v->pageTable, "closing the game leaves nothing of Oxet behind in the menu");
    FreeLibrary(oxet); frame();
    printf("%d checks, %d failed\n", g_checks, g_failed); fflush(stdout);
    TerminateProcess(GetCurrentProcess(), g_failed != 0);
}
