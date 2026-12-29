// The Options window belongs to the game's menu file, GameUI.dll, which has no way to ask for another tab.
// So Oxet calls the functions the menu uses to build its own tabs. Nothing in that file is changed, but the places of
// those functions are only right for one exact version of it. With any other version Oxet leaves the menu alone.
#include "options_tab.h"
#include "setting.h"

#include <cmath>
#include <cstring>

namespace {
constexpr DWORD kStamp = 0x5F28CEFC, kSize = 0xE3000;   // the menu file of the game's steam_legacy version
const cl_enginefunc_t *g_engine;
BYTE *g_menu;
UINT_PTR g_timer;

// Functions, by their distance from the start of the file.
enum : DWORD {
    kNew = 0x7A483, kNewMessage = 0x53BC0, kMessage = 0x524F0,
    kGetHandle = 0x48330, kFindChild = 0x44100, kSetBounds = 0x437B0, kGetSize = 0x43780, kGetPos = 0x43720,
    kPage = 0x655F0, kSheet = 0x774F0, kLabel = 0x40A80, kSlider = 0x301C0, kCheck = 0x30A90, kList = 0x30FF0,
    kDialogAddPage = 0x65F00,
    kSliderEnds = 0x67290, kSliderChanged = 0x305B0, kSliderReset = 0x30550,
    kCheckChanged = 0x30D60, kCheckReset = 0x30D10, kCheckApply = 0x30CC0,
    kListStart = 0x31350, kListChanged = 0x314B0,
};
constexpr DWORD kMainPanel = 0xC3CA4, kDialogTable = 0x9B314;
constexpr int kDialogHandle = 0xCC, kSliderTouched = 0xB7, kListChosen = 0x168;
// The same for functions every control has, by their place in its table.
enum : int {
    kMessageName = 0, kOnMessage = 15, kDelete = 28, kSetVisible = 29, kPostSignal = 43, kPageReset = 158, kPageApply = 159, kPageSlots = 164,
    kSheetAddPage = 134, kSetText = 135, kSliderValue = 135, kListAdd = 221,
};

using Panel = void *;
template <class R = void, class... A> R Call(DWORD place, Panel self, A... a) { return reinterpret_cast<R(__thiscall *)(Panel, A...)>(g_menu + place)(self, a...); }
template <class R = void, class... A> R Virtual(int slot, Panel self, A... a) { return (*reinterpret_cast<R(__thiscall ***)(Panel, A...)>(self))[slot](self, a...); }
template <class T> T &At(Panel p, int offset) { return *reinterpret_cast<T *>(static_cast<BYTE *>(p) + offset); }
// The menu frees what it is given, so the memory has to come from the menu too. The sizes are the ones it uses itself.
template <class... A> Panel Make(DWORD place, size_t size, A... a) {
    void *memory = reinterpret_cast<void *(__cdecl *)(size_t)>(g_menu + kNew)(size);
    return memory ? Call<Panel>(place, memory, a...) : nullptr;
}

enum class Kind { Slider, Check, List };
struct Control {
    int section, column;
    Kind kind;
    const char *setting, *text;
    int decimals;
    const char *choices[3];   // for a list: 0, 1, 2, ...
    int first;                // the number of the first choice
};
const char *const kSections[] = {"Video", "Crosshair", "Viewmodel", "Radar"};
const Control kControls[] = {
    {0, 0, Kind::Check, "rt", "Ray tracing"},
    {0, 0, Kind::List, "rt_quality", "Quality", 0, {"Fast", "Best, much slower"}, 1},
    {0, 0, Kind::Slider, "rt_shadows", "Sun shadows", 1},
    {0, 0, Kind::Slider, "rt_ao", "Soft shading in corners", 1},
    {0, 0, Kind::Slider, "rt_reflections", "Reflections", 1},
    {0, 1, Kind::Check, "firstperson_body", "See your own body"},
    {0, 1, Kind::Slider, "firstperson_body_back", "Body distance behind your eyes"},

    {1, 0, Kind::List, "crosshair_style", "Crosshair", 0, {"The game's own", "Oxet, stands still", "Oxet, spreads as you move"}},
    {1, 0, Kind::Slider, "crosshair_size", "Length"},
    {1, 0, Kind::Slider, "crosshair_gap", "Gap"},
    {1, 0, Kind::Slider, "crosshair_thickness", "Thickness"},
    {1, 0, Kind::Slider, "crosshair_outline", "Black edge"},
    {1, 1, Kind::Slider, "crosshair_red", "Red"},
    {1, 1, Kind::Slider, "crosshair_green", "Green"},
    {1, 1, Kind::Slider, "crosshair_blue", "Blue"},
    {1, 1, Kind::Slider, "crosshair_alpha", "Opacity"},
    {1, 1, Kind::Check, "crosshair_dot", "Dot in the middle"},
    {1, 1, Kind::Check, "crosshair_t", "No top line"},

    {2, 0, Kind::Slider, "viewmodel_offset_x", "Left or right", 1},
    {2, 0, Kind::Slider, "viewmodel_offset_y", "Back or forward", 1},
    {2, 0, Kind::Slider, "viewmodel_offset_z", "Down or up", 1},
    {2, 1, Kind::Slider, "viewmodel_fov", "Viewmodel field of view"},
    {2, 1, Kind::Slider, "viewmodel_bob", "Movement when walking", 1},
    {2, 1, Kind::Slider, "viewmodel_sway", "Sway when turning", 1},

    {3, 0, Kind::List, "radar_style", "Radar", 0, {"The game's own", "Oxet, shows the map"}},
    {3, 0, Kind::Slider, "radar_scale", "Size", 1},
    {3, 0, Kind::Slider, "radar_range", "How much of the map it shows"},
    {3, 0, Kind::Slider, "radar_alpha", "Opacity"},
    {3, 1, Kind::Slider, "radar_x", "Place, left to right"},
    {3, 1, Kind::Slider, "radar_y", "Place, top to bottom"},
    {3, 1, Kind::Check, "radar_rotate", "Turns with you"},
    {3, 1, Kind::Check, "radar_round", "Round"},
};
constexpr int kCount = sizeof kControls / sizeof *kControls, kPages = sizeof kSections / sizeof *kSections;

// What exists while the window is open. All of it belongs to the menu, which deletes it with the window.
Panel g_page, g_sections[kPages], g_controls[kCount], g_labels[kCount];
void **g_pageTable;                                      // the menu's own page functions
void *g_outerTable[kPageSlots], *g_innerTable[kPageSlots];   // the same, with ours in a few places

float Shown(int i) { return Virtual<int>(kSliderValue, g_controls[i]) / 100.f; }
float Rounded(int i) { const float p = powf(10, static_cast<float>(kControls[i].decimals)); return roundf(Shown(i) * p) / p; }

void WriteLabels() {
    for (int i = 0; i < kCount; i++) {
        if (kControls[i].kind != Kind::Slider || !g_controls[i] || !g_labels[i]) continue;
        char text[96];
        const float v = Rounded(i);
        snprintf(text, sizeof text, "%s: %.*f", kControls[i].text, kControls[i].decimals, v == 0 ? 0.f : v);
        Virtual(kSetText, g_labels[i], static_cast<const char *>(text));
    }
}

bool Changed(int i) {
    if (!g_controls[i]) return false;
    const DWORD ask[] = {kSliderChanged, kCheckChanged, kListChanged};
    return Call<bool>(ask[static_cast<int>(kControls[i].kind)], g_controls[i]);
}

void Load() {
    for (int i = 0; i < kCount; i++) {
        const Setting *s = Setting::Find(kControls[i].setting);
        if (!g_controls[i] || !s) continue;
        switch (kControls[i].kind) {
        case Kind::Slider: Call(kSliderReset, g_controls[i]); At<bool>(g_controls[i], kSliderTouched) = false; break;
        case Kind::Check: Call(kCheckReset, g_controls[i]); break;
        case Kind::List: Call(kListStart, g_controls[i], static_cast<int>(lroundf(s->Get())) - kControls[i].first); break;
        }
    }
    WriteLabels();
}

void Save() {
    for (int i = 0; i < kCount; i++) {
        if (!Changed(i)) continue;
        const auto name = const_cast<char *>(kControls[i].setting);
        switch (kControls[i].kind) {
        case Kind::Slider: g_engine->Cvar_SetValue(name, Rounded(i)); break;
        case Kind::Check: Call(kCheckApply, g_controls[i]); break;
        case Kind::List: g_engine->Cvar_SetValue(name, static_cast<float>(At<int>(g_controls[i], kListChosen) + kControls[i].first)); break;
        }
    }
    Load();
}

// Standing in for the page's own functions. __fastcall with an unused second argument is how a plain function takes "this".
void __fastcall OnReset(Panel, void *) { if (g_page) Load(); }
void __fastcall OnApply(Panel, void *) { if (g_page) Save(); }
void __fastcall OnMessage(Panel self, void *, Panel message, unsigned from) {
    const char *name = Virtual<const char *>(kMessageName, message);
    if (g_page && name && !_stricmp(name, "SliderMoved")) WriteLabels();
    if (g_page && name && !_stricmp(name, "ControlModified")) {
        WriteLabels();
        bool any = false;
        for (int i = 0; i < kCount; i++) any |= Changed(i);
        void *memory = any ? reinterpret_cast<void *(__cdecl *)(size_t)>(g_menu + kNewMessage)(0x18) : nullptr;
        if (memory) Virtual(kPostSignal, g_page, Call<Panel>(kMessage, memory, "ApplyButtonEnable"));
        return;
    }
    reinterpret_cast<void(__thiscall *)(Panel, Panel, unsigned)>(g_pageTable[kOnMessage])(self, message, from);
}
void LetGo() {
    if (g_page) At<void **>(g_page, 0) = g_pageTable;
    for (Panel &p : g_sections) if (p) { At<void **>(p, 0) = g_pageTable; p = nullptr; }
    for (int i = 0; i < kCount; i++) g_controls[i] = g_labels[i] = nullptr;
    g_page = nullptr;
}
Panel __fastcall OnDelete(Panel self, void *, unsigned flags) {
    LetGo();
    return Virtual<Panel>(kDelete, self, flags);
}

Panel MakePage(Panel parent, const char *name, void **table) {
    const Panel page = Make(kPage, 0x100, parent, name, false);
    if (!page) return nullptr;
    if (!g_pageTable) {
        g_pageTable = At<void **>(page, 0);
        memcpy(g_outerTable, g_pageTable, sizeof g_outerTable);
        g_outerTable[kDelete] = reinterpret_cast<void *>(OnDelete);
        memcpy(g_innerTable, g_pageTable, sizeof g_innerTable);
        g_innerTable[kOnMessage] = reinterpret_cast<void *>(OnMessage);
        g_outerTable[kPageReset] = reinterpret_cast<void *>(OnReset);
        g_outerTable[kPageApply] = reinterpret_cast<void *>(OnApply);
    }
    At<void **>(page, 0) = table;
    return page;
}

void AddTab(Panel dialog) {
    constexpr int kExtra = 64, kColumn = 238, kWidth = 216;
    int x, y, w, h;
    Call(kGetPos, dialog, &x, &y); Call(kGetSize, dialog, &w, &h);
    Call(kSetBounds, dialog, x - kExtra / 2, y, w + kExtra, h);   // room for one more tab

    g_page = MakePage(dialog, "OxetPage", g_outerTable);
    const Panel sheet = g_page ? Make(kSheet, 0xAC, g_page, "OxetSections") : nullptr;
    if (!sheet) return;
    Call(kSetBounds, sheet, 12, 10, w + kExtra - 40, h - 100);
    for (int s = 0; s < kPages; s++) {
        g_sections[s] = MakePage(sheet, kSections[s], g_innerTable);
        if (!g_sections[s]) continue;
        int down[2] = {8, 8};
        for (int i = 0; i < kCount; i++) {
            const Control &c = kControls[i];
            const Setting *setting = Setting::Find(c.setting);
            if (c.section != s || !setting) continue;
            const Panel parent = g_sections[s];
            const int left = 20 + c.column * kColumn;
            int &top = down[c.column];
            if (c.kind == Kind::Check) {
                g_controls[i] = Make(kCheck, 0x134, parent, c.setting, c.text, c.setting);
                if (g_controls[i]) Call(kSetBounds, g_controls[i], left, top, kWidth, 24);
                top += 28;
                continue;
            }
            g_labels[i] = Make(kLabel, 0xBC, parent, "", c.text);
            if (g_labels[i]) Call(kSetBounds, g_labels[i], left, top, kWidth, 18);
            if (c.kind == Kind::Slider) {
                g_controls[i] = Make(kSlider, 0x108, parent, c.setting, c.text, setting->low, setting->high, c.setting, false);
                if (g_controls[i]) {
                    Call(kSliderEnds, g_controls[i], " ", " ");   // the label already says the number
                    Call(kSetBounds, g_controls[i], left, top + 19, kWidth - 16, 26);
                }
            } else {
                g_controls[i] = Make(kList, 0x170, parent, c.setting);
                if (g_controls[i]) {
                    for (const char *choice : c.choices) if (choice) Virtual(kListAdd, g_controls[i], choice, "");
                    Call(kSetBounds, g_controls[i], left, top + 19, kWidth - 16, 22);
                }
            }
            top += 46;
        }
        Virtual(kSheetAddPage, sheet, g_sections[s], kSections[s]);
    }
    Load();
    Call(kDialogAddPage, dialog, g_page, "Oxet");
    // Oxet has its own crosshair settings now, so the old ones leave the Multiplayer tab.
    for (const char *old : {"CrosshairLabel", "CrosshairImage", "CrosshairSizeComboBox", "CrosshairColorComboBox", "CrosshairTranslucencyCheckbox"})
        if (const Panel p = Call<Panel>(kFindChild, dialog, old, true)) Virtual(kSetVisible, p, false);
}

BYTE *FindMenu() {
    auto *file = reinterpret_cast<BYTE *>(GetModuleHandleW(L"GameUI.dll"));
    if (!file) return nullptr;
    const auto *pe = reinterpret_cast<const IMAGE_NT_HEADERS32 *>(file + reinterpret_cast<const IMAGE_DOS_HEADER *>(file)->e_lfanew);
    if (pe->FileHeader.TimeDateStamp == kStamp && pe->OptionalHeader.SizeOfImage == kSize) return file;
    static bool told = false;
    if (!told) g_engine->pfnConsolePrint("Oxet: this version of the game has a different menu, so there is no Oxet tab in Options. The console commands still work.\n");
    told = true;
    return nullptr;
}
void CALLBACK OnTimer(HWND, UINT, UINT_PTR, DWORD) { options_tab::Look(); }
}

void options_tab::SetEngine(const cl_enginefunc_t *engine) { g_engine = engine; }
void options_tab::Start() {
    if (!g_timer) g_timer = SetTimer(nullptr, 0, 15, OnTimer);
}
void options_tab::Look() {
    if (g_page) return;
    if (!g_menu && !(g_menu = FindMenu())) return;
    auto *main = *reinterpret_cast<BYTE **>(g_menu + kMainPanel);
    const Panel dialog = main ? Call<Panel>(kGetHandle, main + kDialogHandle) : nullptr;
    if (!dialog || At<BYTE *>(dialog, 0) != g_menu + kDialogTable) return;
    if (!Call<Panel>(kFindChild, dialog, "OxetPage", true)) AddTab(dialog);
}
void options_tab::Stop() {
    if (g_timer) KillTimer(nullptr, g_timer);
    g_timer = 0;
    if (GetModuleHandleW(L"GameUI.dll")) LetGo();
    g_page = nullptr;
}
