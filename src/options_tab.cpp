// The Options window belongs to the game's menu file, GameUI.dll, which has no way to ask for another tab.
// So Oxet calls the functions the menu uses to build its own tabs. Nothing in that file is changed, but the places of
// those functions are only right for one exact version of it. Oxet knows two: the one Steam gives everybody today, and
// the older one of steam_legacy. With any other version Oxet leaves the menu alone.
#include "options_tab.h"
#include "looks.h"
#include "preview.h"
#include "setting.h"
#include "setups.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#undef clamp   // the SDK has a macro with this name

namespace {
const cl_enginefunc_t *g_engine;
BYTE *g_menu;
UINT_PTR g_timer;

// What differs between the two versions of the menu.
struct Version {
    DWORD stamp, size;   // which file it is
    // Functions, by their distance from the start of the file.
    DWORD kNew, kNewMessage, kMessage, kGetHandle, kSetBounds, kGetSize, kGetPos, kChildren, kChild;
    DWORD kPage, kSheet, kLabel, kSlider, kCheck, kList, kButton, kChooser;   // these make a control. The chooser is a list you can also type in
    DWORD kDialogAddPage, kSliderEnds, kSliderChanged, kSliderReset, kListStart;
    DWORD kScale;        // 0 if this menu always has the same size
    // Things it remembers: what owns the Options window, what it draws with, and the window's own functions.
    DWORD kOwner, kSurface, kDialogTable;
    int kDialogHandle;   // where the owner keeps the window
    // Where a control keeps its values.
    int kSliderTouched, kCheckStart, kListChosen, kListBegan, kTabWidth;
    int kListAdd;        // the place of this function in the list's table
    int sizePage, sizeSheet, sizeLabel, sizeSlider, sizeCheck, sizeList, sizeButton, sizeChooser;
};
constexpr Version kVersions[] = {
    // steam_legacy
    {0x5F28CEFC, 0xE3000,
     0x7A483, 0x53BC0, 0x524F0, 0x48330, 0x437B0, 0x43780, 0x43720, 0x46260, 0x46280,
     0x655F0, 0x774F0, 0x40A80, 0x301C0, 0x30A90, 0x30FF0, 0x3F2D0, 0x58EF0,
     0x65F00, 0x67290, 0x305B0, 0x30550, 0x31350, 0,
     0xC3CA4, 0xCA2EC, 0x9B314, 0xCC,
     0xB7, 0x130, 0x168, 0x16C, 0x98, 221,
     0x100, 0xAC, 0xBC, 0x108, 0x134, 0x170, 0x108, 0x154},
    // the version Steam gives today. Its menu grows with the screen
    {0x670499B2, 0xDF000,
     0x88104, 0x44330, 0x442F0, 0x47EF0, 0x4C3C0, 0x487A0, 0x48310, 0x48020, 0x47FD0,
     0x71CD0, 0x854F0, 0x4CD30, 0x22690, 0x230C0, 0x2BD30, 0x4F0D0, 0x66A70,
     0x724C0, 0x737D0, 0x22A50, 0x22BD0, 0x2BFF0, 0x483F0,
     0xC30E0, 0xC6B5C, 0x9E898, 0x170,
     0xBB, 0x134, 0x16C, 0x170, 0xA0, 222,
     0x104, 0xB4, 0xC0, 0x10C, 0x138, 0x174, 0x10C, 0x154},
};
const Version *g_v;   // the one that is running
// The same for functions every control has, by their place in its table.
enum : int {
    kMessageName = 0, kGetName = 18, kOnMessage = 15, kDelete = 28, kSetVisible = 29, kPostSignal = 43, kPaint = 107, kOnCommand = 87, kPageReset = 158, kPageApply = 159, kPageSlots = 164,
    kPutText = 134, kGetText = 137, kLongest = 171, kSetCommand = 196, kAddItem = 196, kClearItems = 203,
    kSheetAddPage = 134, kSetText = 135, kSliderValue = 135, kSetCheck = 173, kCheckValue = 174,
    // and what the engine draws with
    kSetColour = 8, kSetPixels = 26, kSetTexture = 27, kDrawTexture = 29, kNewTexture = 31, kScreenSize = 32,
};

using Panel = void *;
template <class R = void, class... A> R Call(DWORD place, Panel self, A... a) { return reinterpret_cast<R(__thiscall *)(Panel, A...)>(g_menu + place)(self, a...); }
template <class R = void, class... A> R Virtual(int slot, Panel self, A... a) { return (*reinterpret_cast<R(__thiscall ***)(Panel, A...)>(self))[slot](self, a...); }
template <class T> T &At(Panel p, int offset) { return *reinterpret_cast<T *>(static_cast<BYTE *>(p) + offset); }
// The menu frees what it is given, so the memory has to come from the menu too. The sizes are the ones it uses itself.
template <class... A> Panel Make(DWORD place, size_t size, A... a) {
    void *memory = reinterpret_cast<void *(__cdecl *)(size_t)>(g_menu + g_v->kNew)(size);
    return memory ? Call<Panel>(place, memory, a...) : nullptr;
}

Panel Find(Panel in, const char *name) {
    for (int i = 0, n = Call<int>(g_v->kChildren, in); i < n; i++) {
        const Panel p = Call<Panel>(g_v->kChild, in, i);
        if (!p) continue;
        const char *its = Virtual<const char *>(kGetName, p);
        if (its && !_stricmp(its, name)) return p;
        if (const Panel deeper = Find(p, name)) return deeper;
    }
    return nullptr;
}
// From the sizes written here to the ones on the screen. "in" is anything inside the menu.
int Scaled(Panel in, int size) { return g_v->kScale ? Call<int>(g_v->kScale, in, size) : size; }
void Place(Panel p, int x, int y, int w, int h) { Call(g_v->kSetBounds, p, Scaled(p, x), Scaled(p, y), Scaled(p, w), Scaled(p, h)); }

enum class Kind { Slider, Check, List };
struct Control {
    int section, column;
    Kind kind;
    const char *setting, *text;
    int decimals;
    const char *choices[10];   // for a list: 0, 1, 2, ...
    int first;                // the number of the first choice
    int group;                // 0 always shows. 1, 2, ... only when that line is chosen in the list above it
};
// Lists that only change what the tab shows. They are not settings.
constexpr const char *kWhichPart = "OxetHudPart", *kWhichColour = "OxetKillfeedColor", *kWhichCrosshair = "OxetCrosshairPart", *kWhichChat = "OxetChatColor";
bool OnlyShows(const char *name) { return name == kWhichPart || name == kWhichColour || name == kWhichCrosshair || name == kWhichChat; }
// Where things go in each part, in the menu's pixels. An example is a picture of what your choices look like.
struct Section {
    const char *name;
    int left[2], top[2], width, step;
    bool hasExample = false;
    preview::Kind example{};
    int x = 0, y = 0, w = 0, h = 0;
};
const Section kSections[] = {
    {"Video", {20, 258}, {8, 8}, 216, 46},
    {"Crosshair", {12, 168}, {4, 4}, 148, 45, true, preview::Kind::Crosshair, 326, 12, 196, 196},
    {"Viewmodel", {12, 0}, {4, 0}, 170, 45, true, preview::Kind::Viewmodel, 194, 2, 328, 0},   // as tall as your screen's shape asks for
    {"Radar", {12, 190}, {4, 216}, 170, 45, true, preview::Kind::Radar, 194, 10, 328, 200},
    {"HUD", {12, 168}, {4, 4}, 148, 45, true, preview::Kind::Hud, 326, 12, 196, 196},
    {"Killfeed", {12, 168}, {4, 4}, 148, 45, true, preview::Kind::Killfeed, 326, 12, 196, 196},
    {"Chat", {12, 168}, {4, 4}, 148, 45, true, preview::Kind::Chat, 326, 12, 196, 196},
    {"Buy", {12, 0}, {4, 0}, 170, 45, true, preview::Kind::BuyMenu, 194, 10, 328, 0},
    {"Effects", {12, 168}, {8, 8}, 148, 46, true, preview::Kind::Effects, 326, 12, 196, 212},
    {"FPS", {12, 168}, {4, 4}, 148, 45, true, preview::Kind::Stats, 326, 12, 196, 212},
    {"Setups", {20, 290}, {8, 8}, 216, 46},
    {"Looks", {12, 0}, {4, 0}, 170, 45, true, preview::Kind::Screen, 194, 2, 328, 0},   // stands first, see AddTab
};
constexpr Control kControls[] = {
    {0, 0, Kind::Check, "rt", "Ray tracing"},
    {0, 0, Kind::List, "rt_quality", "Quality", 0, {"Fast", "Best, much slower"}, 1},
    {0, 0, Kind::Slider, "rt_shadows", "Sun shadows", 1},
    {0, 0, Kind::Slider, "rt_ao", "Soft shading in corners", 1},
    {0, 0, Kind::Slider, "rt_reflections", "Reflections", 1},
    {0, 1, Kind::Check, "firstperson_body", "See your own body"},
    {0, 1, Kind::Slider, "firstperson_body_back", "Body distance behind your eyes"},

    {1, 0, Kind::List, kWhichCrosshair, "Change", 0, {"Normal crosshair", "Sniper scope", "Scope dot"}},
    {1, 0, Kind::List, "crosshair_style", "Crosshair", 0, {"The game's own", "Oxet, stands still", "Oxet, spreads out"}, 0, 1},
    {1, 0, Kind::Slider, "crosshair_size", "Length", 0, {}, 0, 1},
    {1, 0, Kind::Slider, "crosshair_gap", "Gap", 0, {}, 0, 1},
    {1, 0, Kind::Slider, "crosshair_thickness", "Thickness", 0, {}, 0, 1},
    {1, 0, Kind::Slider, "crosshair_outline", "Black edge", 0, {}, 0, 1},
    {1, 1, Kind::Slider, "crosshair_red", "Red", 0, {}, 0, 1},
    {1, 1, Kind::Slider, "crosshair_green", "Green", 0, {}, 0, 1},
    {1, 1, Kind::Slider, "crosshair_blue", "Blue", 0, {}, 0, 1},
    {1, 1, Kind::Slider, "crosshair_alpha", "Opacity", 0, {}, 0, 1},
    {1, 1, Kind::Check, "crosshair_dot", "Dot in the middle", 0, {}, 0, 1},
    {1, 1, Kind::Check, "crosshair_t", "No top line", 0, {}, 0, 1},
    {1, 0, Kind::List, "scope_style", "Scope", 0, {"The game's own", "Only yours"}, 0, 2},
    {1, 0, Kind::Slider, "scope_length", "Length", 0, {}, 0, 2},
    {1, 0, Kind::Slider, "scope_gap_x", "Gap, left and right", 0, {}, 0, 2},
    {1, 0, Kind::Slider, "scope_gap_y", "Gap, top and bottom", 0, {}, 0, 2},
    {1, 0, Kind::Slider, "scope_thickness", "Thickness", 0, {}, 0, 2},
    {1, 1, Kind::Slider, "scope_red", "Red", 0, {}, 0, 2},
    {1, 1, Kind::Slider, "scope_green", "Green", 0, {}, 0, 2},
    {1, 1, Kind::Slider, "scope_blue", "Blue", 0, {}, 0, 2},
    {1, 1, Kind::Slider, "scope_alpha", "Opacity", 0, {}, 0, 2},
    {1, 1, Kind::Slider, "scope_outline", "Black edge", 0, {}, 0, 2},
    {1, 1, Kind::Check, "scope_t", "No top line", 0, {}, 0, 2},
    {1, 0, Kind::Slider, "scope_dot", "Size, 0 is none", 0, {}, 0, 3},
    {1, 0, Kind::Slider, "scope_dot_alpha", "Opacity", 0, {}, 0, 3},
    {1, 1, Kind::Slider, "scope_dot_red", "Red", 0, {}, 0, 3},
    {1, 1, Kind::Slider, "scope_dot_green", "Green", 0, {}, 0, 3},
    {1, 1, Kind::Slider, "scope_dot_blue", "Blue", 0, {}, 0, 3},

    {2, 0, Kind::Slider, "viewmodel_offset_x", "Left or right", 1},
    {2, 0, Kind::Slider, "viewmodel_offset_y", "Back or forward", 1},
    {2, 0, Kind::Slider, "viewmodel_offset_z", "Down or up", 1},
    {2, 0, Kind::Slider, "viewmodel_fov", "Viewmodel field of view"},
    {2, 0, Kind::Slider, "viewmodel_bob", "Walking movement", 1},
    {2, 0, Kind::Slider, "viewmodel_sway", "Sway when turning", 1},

    {3, 0, Kind::List, "radar_style", "Radar", 0, {"The game's own", "Oxet, shows the map"}},
    {3, 0, Kind::Slider, "radar_scale", "Size", 1},
    {3, 0, Kind::Slider, "radar_range", "Distance shown"},
    {3, 0, Kind::Slider, "radar_alpha", "Opacity"},
    {3, 0, Kind::Slider, "radar_x", "Place, left to right"},
    {3, 0, Kind::Slider, "radar_y", "Place, top to bottom"},
    {3, 1, Kind::Check, "radar_rotate", "Turns with you"},
    {3, 1, Kind::Check, "radar_round", "Round"},

    {4, 0, Kind::List, "hud_style", "HUD", 0, {"The game's own", "Oxet", "Like CS:GO", "Like CS2"}},
    {4, 0, Kind::List, kWhichPart, "Change", 0, {"Every part", "Health", "Armor", "Ammo", "Money", "Timer", "Damage direction", "Round messages", "Weapon list", "Scoreboard"}},
    {4, 0, Kind::Slider, "hud_scale", "Size", 1, {}, 0, 1},
    {4, 0, Kind::Slider, "hud_background", "Background", 0, {}, 0, 1},
    {4, 1, Kind::Check, "hud_same_color", "Same color for all", 0, {}, 0, 1},
    {4, 1, Kind::Slider, "hud_red", "Red", 0, {}, 0, 1},
    {4, 1, Kind::Slider, "hud_green", "Green", 0, {}, 0, 1},
    {4, 1, Kind::Slider, "hud_blue", "Blue", 0, {}, 0, 1},
    {4, 0, Kind::Slider, "hud_health_x", "Place, left to right", 0, {}, 0, 2},
    {4, 0, Kind::Slider, "hud_health_y", "Place, top to bottom", 0, {}, 0, 2},
    {4, 0, Kind::Slider, "hud_health_scale", "Size", 1, {}, 0, 2},
    {4, 0, Kind::Slider, "hud_health_alpha", "Opacity", 0, {}, 0, 2},
    {4, 1, Kind::Slider, "hud_health_red", "Red", 0, {}, 0, 2},
    {4, 1, Kind::Slider, "hud_health_green", "Green", 0, {}, 0, 2},
    {4, 1, Kind::Slider, "hud_health_blue", "Blue", 0, {}, 0, 2},
    {4, 0, Kind::Slider, "hud_armor_x", "Place, left to right", 0, {}, 0, 3},
    {4, 0, Kind::Slider, "hud_armor_y", "Place, top to bottom", 0, {}, 0, 3},
    {4, 0, Kind::Slider, "hud_armor_scale", "Size", 1, {}, 0, 3},
    {4, 0, Kind::Slider, "hud_armor_alpha", "Opacity", 0, {}, 0, 3},
    {4, 1, Kind::Slider, "hud_armor_red", "Red", 0, {}, 0, 3},
    {4, 1, Kind::Slider, "hud_armor_green", "Green", 0, {}, 0, 3},
    {4, 1, Kind::Slider, "hud_armor_blue", "Blue", 0, {}, 0, 3},
    {4, 0, Kind::Slider, "hud_ammo_x", "Place, left to right", 0, {}, 0, 4},
    {4, 0, Kind::Slider, "hud_ammo_y", "Place, top to bottom", 0, {}, 0, 4},
    {4, 0, Kind::Slider, "hud_ammo_scale", "Size", 1, {}, 0, 4},
    {4, 0, Kind::Slider, "hud_ammo_alpha", "Opacity", 0, {}, 0, 4},
    {4, 1, Kind::Slider, "hud_ammo_red", "Red", 0, {}, 0, 4},
    {4, 1, Kind::Slider, "hud_ammo_green", "Green", 0, {}, 0, 4},
    {4, 1, Kind::Slider, "hud_ammo_blue", "Blue", 0, {}, 0, 4},
    {4, 0, Kind::Slider, "hud_money_x", "Place, left to right", 0, {}, 0, 5},
    {4, 0, Kind::Slider, "hud_money_y", "Place, top to bottom", 0, {}, 0, 5},
    {4, 0, Kind::Slider, "hud_money_scale", "Size", 1, {}, 0, 5},
    {4, 0, Kind::Slider, "hud_money_alpha", "Opacity", 0, {}, 0, 5},
    {4, 1, Kind::Slider, "hud_money_red", "Red", 0, {}, 0, 5},
    {4, 1, Kind::Slider, "hud_money_green", "Green", 0, {}, 0, 5},
    {4, 1, Kind::Slider, "hud_money_blue", "Blue", 0, {}, 0, 5},
    {4, 0, Kind::Slider, "hud_timer_x", "Place, left to right", 0, {}, 0, 6},
    {4, 0, Kind::Slider, "hud_timer_y", "Place, top to bottom", 0, {}, 0, 6},
    {4, 0, Kind::Slider, "hud_timer_scale", "Size", 1, {}, 0, 6},
    {4, 0, Kind::Slider, "hud_timer_alpha", "Opacity", 0, {}, 0, 6},
    {4, 1, Kind::Slider, "hud_timer_red", "Red", 0, {}, 0, 6},
    {4, 1, Kind::Slider, "hud_timer_green", "Green", 0, {}, 0, 6},
    {4, 1, Kind::Slider, "hud_timer_blue", "Blue", 0, {}, 0, 6},
    {4, 0, Kind::List, "damage_style", "Marks", 0, {"The game's own", "Arcs"}, 0, 7},
    {4, 0, Kind::Slider, "damage_scale", "Size", 1, {}, 0, 7},
    {4, 0, Kind::Slider, "damage_distance", "Distance", 1, {}, 0, 7},
    {4, 0, Kind::Slider, "damage_alpha", "Opacity", 0, {}, 0, 7},
    {4, 1, Kind::Slider, "damage_red", "Red", 0, {}, 0, 7},
    {4, 1, Kind::Slider, "damage_green", "Green", 0, {}, 0, 7},
    {4, 1, Kind::Slider, "damage_blue", "Blue", 0, {}, 0, 7},
    {4, 0, Kind::Slider, "messages_x", "Place, left to right", 0, {}, 0, 8},
    {4, 0, Kind::Slider, "messages_y", "Place, top to bottom", 0, {}, 0, 8},
    {4, 0, Kind::Slider, "messages_scale", "Size", 1, {}, 0, 8},
    {4, 0, Kind::Slider, "messages_time", "Seconds shown", 1, {}, 0, 8},
    {4, 1, Kind::Slider, "messages_background", "Background", 0, {}, 0, 8},
    {4, 1, Kind::Slider, "messages_red", "Red", 0, {}, 0, 8},
    {4, 1, Kind::Slider, "messages_green", "Green", 0, {}, 0, 8},
    {4, 1, Kind::Slider, "messages_blue", "Blue", 0, {}, 0, 8},
    {4, 0, Kind::List, "weapons_style", "List", 0, {"The game's own", "Like CS:GO", "Like CS2"}, 0, 9},
    {4, 0, Kind::Slider, "weapons_x", "Place, left to right", 0, {}, 0, 9},
    {4, 0, Kind::Slider, "weapons_y", "Place, top to bottom", 0, {}, 0, 9},
    {4, 0, Kind::Slider, "weapons_scale", "Size", 1, {}, 0, 9},
    {4, 1, Kind::Slider, "weapons_red", "Red", 0, {}, 0, 9},
    {4, 1, Kind::Slider, "weapons_green", "Green", 0, {}, 0, 9},
    {4, 1, Kind::Slider, "weapons_blue", "Blue", 0, {}, 0, 9},
    {4, 1, Kind::Slider, "weapons_background", "Background", 0, {}, 0, 9},
    {4, 1, Kind::Slider, "weapons_time", "Seconds shown", 1, {}, 0, 9},
    {4, 1, Kind::Check, "weapons_always", "Always shown", 0, {}, 0, 9},
    {4, 0, Kind::List, "scoreboard_style", "Scoreboard", 0, {"The game's own", "Modern"}, 0, 10},
    {4, 0, Kind::Slider, "scoreboard_scale", "Size", 1, {}, 0, 10},
    {4, 0, Kind::Slider, "scoreboard_alpha", "Background", 0, {}, 0, 10},

    {5, 0, Kind::Slider, "killfeed_x", "Place, left to right"},
    {5, 0, Kind::Slider, "killfeed_y", "Place, top to bottom"},
    {5, 0, Kind::Slider, "killfeed_scale", "Size", 1},
    {5, 0, Kind::Slider, "killfeed_background", "Background"},
    {5, 0, Kind::Slider, "killfeed_time", "Seconds on screen"},
    {5, 1, Kind::Check, "killfeed_me", "Box your own kills"},
    {5, 1, Kind::List, kWhichColour, "Color of", 0, {"CT names", "T names", "Weapons", "The box"}},
    {5, 1, Kind::Slider, "killfeed_ct_red", "Red", 0, {}, 0, 1},
    {5, 1, Kind::Slider, "killfeed_ct_green", "Green", 0, {}, 0, 1},
    {5, 1, Kind::Slider, "killfeed_ct_blue", "Blue", 0, {}, 0, 1},
    {5, 1, Kind::Slider, "killfeed_t_red", "Red", 0, {}, 0, 2},
    {5, 1, Kind::Slider, "killfeed_t_green", "Green", 0, {}, 0, 2},
    {5, 1, Kind::Slider, "killfeed_t_blue", "Blue", 0, {}, 0, 2},
    {5, 1, Kind::Slider, "killfeed_icon_red", "Red", 0, {}, 0, 3},
    {5, 1, Kind::Slider, "killfeed_icon_green", "Green", 0, {}, 0, 3},
    {5, 1, Kind::Slider, "killfeed_icon_blue", "Blue", 0, {}, 0, 3},
    {5, 1, Kind::Slider, "killfeed_me_red", "Red", 0, {}, 0, 4},
    {5, 1, Kind::Slider, "killfeed_me_green", "Green", 0, {}, 0, 4},
    {5, 1, Kind::Slider, "killfeed_me_blue", "Blue", 0, {}, 0, 4},

    {6, 0, Kind::Slider, "chat_x", "Place, left to right"},
    {6, 0, Kind::Slider, "chat_y", "Place, top to bottom"},
    {6, 0, Kind::Slider, "chat_scale", "Size", 1},
    {6, 0, Kind::Slider, "chat_background", "Background"},
    {6, 0, Kind::Slider, "chat_time", "Seconds on screen"},
    {6, 1, Kind::Check, "chat_typing", "Type above it"},
    {6, 1, Kind::List, kWhichChat, "Color of", 0, {"Messages", "CT names", "T names"}},
    {6, 1, Kind::Slider, "chat_red", "Red", 0, {}, 0, 1},
    {6, 1, Kind::Slider, "chat_green", "Green", 0, {}, 0, 1},
    {6, 1, Kind::Slider, "chat_blue", "Blue", 0, {}, 0, 1},
    {6, 1, Kind::Slider, "chat_ct_red", "Red", 0, {}, 0, 2},
    {6, 1, Kind::Slider, "chat_ct_green", "Green", 0, {}, 0, 2},
    {6, 1, Kind::Slider, "chat_ct_blue", "Blue", 0, {}, 0, 2},
    {6, 1, Kind::Slider, "chat_t_red", "Red", 0, {}, 0, 3},
    {6, 1, Kind::Slider, "chat_t_green", "Green", 0, {}, 0, 3},
    {6, 1, Kind::Slider, "chat_t_blue", "Blue", 0, {}, 0, 3},

    {7, 0, Kind::List, "buymenu_style", "Buy menu", 0, {"CS 1.6 window", "List, number keys only", "CS:GO wheel", "CS2 columns"}},
    {7, 0, Kind::Slider, "buymenu_scale", "Size", 1},
    {7, 0, Kind::Slider, "buymenu_background", "Background"},
    {7, 0, Kind::Slider, "buymenu_red", "Red"},
    {7, 0, Kind::Slider, "buymenu_green", "Green"},
    {7, 0, Kind::Slider, "buymenu_blue", "Blue"},

    {8, 0, Kind::Slider, "smoke_red", "Smoke red"},
    {8, 0, Kind::Slider, "smoke_green", "Smoke green"},
    {8, 0, Kind::Slider, "smoke_blue", "Smoke blue"},
    {8, 1, Kind::Slider, "flash_red", "Flash red"},
    {8, 1, Kind::Slider, "flash_green", "Flash green"},
    {8, 1, Kind::Slider, "flash_blue", "Flash blue"},

    {9, 0, Kind::Check, "stats_fps", "Show FPS"},
    {9, 0, Kind::Check, "stats_ping", "Show ping"},
    {9, 0, Kind::Check, "stats_loss", "Show packet loss"},
    {9, 0, Kind::Check, "stats_choke", "Show choke"},
    {9, 0, Kind::List, "stats_stacked", "Shown", 0, {"In one row", "Below each other"}},
    {9, 0, Kind::Slider, "stats_x", "Place, left to right"},
    {9, 0, Kind::Slider, "stats_y", "Place, top to bottom"},
    {9, 1, Kind::Slider, "stats_scale", "Size", 1},
    {9, 1, Kind::Slider, "stats_background", "Background"},
    {9, 1, Kind::Slider, "stats_red", "Red"},
    {9, 1, Kind::Slider, "stats_green", "Green"},
    {9, 1, Kind::Slider, "stats_blue", "Blue"},
    {9, 1, Kind::Check, "stats_warn", "Warn with color"},
};
constexpr int kGroups = 11;   // one more than the highest
static_assert([] { for (const Control &c : kControls) if (c.group < 0 || c.group >= kGroups) return false; return true; }());
// Two parts have buttons in place of settings.
constexpr int kSetups = 10, kLooks = 11;
struct Button { int x, y, w; const char *command, *text; };
const Button kButtons[] = {
    {20, 66, 100, "OxetSave", "Save"}, {128, 66, 100, "OxetLoad", "Load"}, {20, 98, 208, "OxetFolder", "Open the folder"},
    {290, 32, 208, "OxetShare", "Copy my code"}, {290, 64, 208, "OxetPaste", "Use the copied code"},
    {290, 178, 208, "OxetUndo", "Bring them back"},
};
struct Words { int x, y, w, h; const char *text; };
const Words kWords[] = {
    {20, 8, 216, 20, "Name of your setup"},
    {20, 128, 266, 66, "Save keeps everything in Oxet. To share a\nsetup, send its file from the folder. To use\na friend's, put the file in there."},
    {290, 8, 216, 20, "Crosshair code"}, {290, 94, 230, 50, "A short code with only your crosshair,\nto send to a friend."},
    {290, 154, 230, 20, "Your settings from before you loaded"},
};
constexpr int kCount = sizeof kControls / sizeof *kControls, kPages = sizeof kSections / sizeof *kSections;

// What exists while the window is open. All of it belongs to the menu, which deletes it with the window.
Panel g_page, g_sections[kPages], g_examples[kPages], g_captions[kPages], g_controls[kCount], g_labels[kCount];
Panel g_name, g_result;                                  // the field for the name of a setup, and the line that says what happened
void **g_pageTable;                                      // the menu's own page functions
// The same, with ours in a few places. The menu also looks at the entry just before the first, so that one comes along.
struct Table { void *before, *slots[kPageSlots]; } g_outer, g_inner, g_example;
preview::Picture g_picture;
int g_texture;   // the engine's number for it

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

// What the player has chosen for a setting, saved or not.
float Chosen(const char *name) {
    for (int i = 0; i < kCount; i++) {
        if (!g_controls[i] || strcmp(kControls[i].setting, name)) continue;
        if (kControls[i].kind == Kind::Slider) return Rounded(i);
        if (kControls[i].kind == Kind::Check) return Virtual<bool>(kCheckValue, g_controls[i]) ? 1.f : 0.f;
        return static_cast<float>(At<int>(g_controls[i], g_v->kListChosen) + kControls[i].first);
    }
    const Setting *s = Setting::Find(name);
    return s ? s->Get() : 0;
}

// Only the HUD part being changed shows its sliders, and its colours only when it has its own.
void ShowGroups() {
    const int part = static_cast<int>(Chosen(kWhichPart)) + 1, colour = static_cast<int>(Chosen(kWhichColour)) + 1, crosshair = static_cast<int>(Chosen(kWhichCrosshair)) + 1, chat = static_cast<int>(Chosen(kWhichChat)) + 1;
    const bool same = Chosen("hud_same_color") >= .5f;
    for (int i = 0; i < kCount; i++) {
        const Control &c = kControls[i];
        if (!c.group) continue;
        bool show = c.section == 4 ? c.group == part && !(same && c.group > 1 && c.group < 7 && c.column == 1) : c.group == (c.section == 1 ? crosshair : c.section == 6 ? chat : colour);
        if (!strcmp(c.setting, "hud_background")) show = show && Chosen("hud_style") >= .5f;   // the game's own has none
        for (const char *n : {"weapons_background", "weapons_time", "weapons_always"}) if (!strcmp(c.setting, n)) show = show && Chosen("weapons_style") >= .5f;
        for (const char *n : {"scoreboard_scale", "scoreboard_alpha"}) if (!strcmp(c.setting, n)) show = show && Chosen("scoreboard_style") >= .5f;
        if (g_controls[i]) Virtual(kSetVisible, g_controls[i], show);
        if (g_labels[i]) Virtual(kSetVisible, g_labels[i], show);
    }
}

void WriteCaptions() {
    for (int s = 0; s < kPages; s++) {
        if (!g_captions[s]) continue;
        const char *text = "";
        if (s == 1) text = Chosen(kWhichCrosshair) >= .5f ? (Chosen("scope_style") < .5f ? "This is the game's own. In Sniper\nscope, choose Only yours." : "Top: the whole scope.\nBelow: the middle at its real size.") : Chosen("crosshair_style") < .5f ? "This is the game's own.\nChoose Oxet to use yours." : "Shown at its real size.";
        if (s == 2) text = "The AK-47 is an example. This changes every weapon.\nTo inspect your skin: bind v viewmodel_inspect";
        if (s == 3) text = Chosen("radar_style") < .5f ? "This is the game's own.\nChoose Oxet to use yours." : "";
        if (s == 4) {
            const float part = Chosen(kWhichPart);
            text = part >= 8.5f ? (Chosen("scoreboard_style") < .5f ? "This is the game's own.\nChoose Modern to change it." : "It shows the same things\nas the game's own.") : part >= 7.5f ? (Chosen("weapons_style") < .5f ? "The other two also show\nafter every switch." : Chosen("weapons_always") >= .5f ? "It stays on the screen." : "It has its own place and color,\nuntil you move a slider.") : part >= 6.5f ? "The text in the middle,\nsuch as Terrorists Win!" : part >= 5.5f ? "Where you were hit from:\nfront, right, back or left." : part >= .5f && Chosen("hud_same_color") >= .5f ? "Its color is set in Every part." : Chosen("hud_style") >= 1.5f ? "It has its own places and colors,\nuntil you move a slider." : "";
        }
        if (s == 7) {
            constexpr const char *kAbout[] = {"The game's own. Size and color are for the other three.", "Only the number keys. The mouse keeps aiming.", "Number keys or the mouse. It stays open after you buy.", "Number keys or the mouse. It stays open after you buy."};
            text = kAbout[std::clamp(static_cast<int>(Chosen("buymenu_style")), 0, 3)];
        }
        if (s == kLooks) text = "Your screen as it is now.\nThe crosshair is shown at its real size.";
        if (s == 8) text = "Only the color changes, not how\nthick or how long.";
        if (s == 9) text = Chosen("stats_fps") + Chosen("stats_ping") + Chosen("stats_loss") + Chosen("stats_choke") < .5f ? "Tick what you want to see." : "The numbers are an example.";
        Virtual(kSetText, g_captions[s], text);
    }
}

bool Changed(int i) {
    if (!g_controls[i] || OnlyShows(kControls[i].setting)) return false;
    const Panel p = g_controls[i];
    switch (kControls[i].kind) {
    case Kind::Slider: return Call<bool>(g_v->kSliderChanged, p);
    case Kind::Check: return Virtual<bool>(kCheckValue, p) != At<bool>(p, g_v->kCheckStart);
    default: return At<int>(p, g_v->kListChosen) != At<int>(p, g_v->kListBegan);
    }
}

void Choose(Panel list, int item) {
    Call(g_v->kListStart, list, item);
    At<int>(list, g_v->kListChosen) = At<int>(list, g_v->kListBegan) = item;
}

void Load() {
    for (int i = 0; i < kCount; i++) {
        const Setting *s = Setting::Find(kControls[i].setting);
        if (!g_controls[i] || !s) continue;
        switch (kControls[i].kind) {
        case Kind::Slider: Call(g_v->kSliderReset, g_controls[i]); At<bool>(g_controls[i], g_v->kSliderTouched) = false; break;
        case Kind::Check: Virtual(kSetCheck, g_controls[i], At<bool>(g_controls[i], g_v->kCheckStart) = s->Get() > 0); break;
        case Kind::List: Choose(g_controls[i], static_cast<int>(lroundf(s->Get())) - kControls[i].first); break;
        }
    }
    WriteLabels();
    WriteCaptions();
    ShowGroups();
}

void Save() {
    for (int i = 0; i < kCount; i++) {
        if (!Changed(i)) continue;
        const auto name = const_cast<char *>(kControls[i].setting);
        switch (kControls[i].kind) {
        case Kind::Slider: g_engine->Cvar_SetValue(name, Rounded(i)); break;
        case Kind::Check: g_engine->Cvar_SetValue(name, Virtual<bool>(kCheckValue, g_controls[i]) ? 1.f : 0.f); break;
        case Kind::List: g_engine->Cvar_SetValue(name, static_cast<float>(At<int>(g_controls[i], g_v->kListChosen) + kControls[i].first)); break;
        }
    }
    Load();
}

// ---------- setups ----------
void ListSetups(const char *name) {
    if (!g_name) return;
    Virtual(kClearItems, g_name);
    for (const std::string &n : setups::Names()) Virtual<int>(kAddItem, g_name, n.c_str(), static_cast<Panel>(nullptr));
    Virtual(kPutText, g_name, name);
}
void Press(const char *button) {
    if (!g_name || !g_result) return;
    char name[128] = "";
    Virtual(kGetText, g_name, static_cast<char *>(name), static_cast<int>(sizeof name));
    setups::Answer answer{};
    const bool save = !strcmp(button, "OxetSave"), share = !strcmp(button, "OxetShare");
    if (save || share) Save();   // what you see is what you save, also when you have not pressed Apply yet
    if (save) answer = setups::Save(name);
    else if (share) answer = setups::CopyCrosshair();
    else if (!strcmp(button, "OxetLoad")) answer = setups::Load(name);
    else if (!strcmp(button, "OxetPaste")) answer = setups::PasteCrosshair();
    else if (!strcmp(button, "OxetUndo")) answer = setups::Undo();
    else if (!strcmp(button, "OxetFolder")) answer = setups::OpenFolder();
    else return;
    if (!save && !share && answer.ok) Load();
    if (save || !strcmp(button, "OxetFolder")) ListSetups(name);
    Virtual(kSetText, g_result, answer.text.c_str());
}
void AddButton(Panel page, int x, int y, int w, const char *command, const char *text) {
    const Panel p = Make(g_v->kButton, g_v->sizeButton, page, command, text);
    if (!p) return;
    Place(p, x, y, w, 24);
    Virtual(kSetCommand, p, command);
}
void AddWords(Panel page, int x, int y, int w, int h, const char *text) { if (const Panel p = Make(g_v->kLabel, g_v->sizeLabel, page, "", text)) Place(p, x, y, w, h); }
void AddSetups(Panel page) {
    for (const Words &w : kWords) AddWords(page, w.x, w.y, w.w, w.h, w.text);
    for (const Button &b : kButtons) AddButton(page, b.x, b.y, b.w, b.command, b.text);
    g_name = Make(g_v->kChooser, g_v->sizeChooser, page, "OxetSetupName", 8, true);
    if (g_name) { Place(g_name, 20, 32, 208, 24); Virtual(kLongest, g_name, 32); }
    g_result = Make(g_v->kLabel, g_v->sizeLabel, page, "OxetSetupResult", "");
    if (g_result) Place(g_result, 20, 214, 500, 36);
    ListSetups("");
}

// ---------- complete looks ----------
constexpr const char *kLookPrefix = "OxetLook_", *kLookUndo = "OxetLookUndo";
void PressLook(const char *button) {
    setups::Answer answer{};
    if (!strcmp(button, kLookUndo)) answer = setups::Undo();
    else if (!strncmp(button, kLookPrefix, strlen(kLookPrefix))) answer = setups::UseLook(button + strlen(kLookPrefix));
    else return;
    if (answer.ok) Load();
    // Under the picture, in place of what it says there normally.
    std::string text = answer.text;
    for (size_t line = 0; text.size() - line > 52;) {
        const size_t gap = text.rfind(' ', line + 52);
        if (gap == std::string::npos || gap <= line) break;
        text[gap] = '\n';
        line = gap + 1;
    }
    if (g_captions[kLooks]) Virtual(kSetText, g_captions[kLooks], text.c_str());
}
void AddLooks(Panel page) {
    AddWords(page, 12, 4, 170, 18, "Choose a complete look");
    int y = 26;
    for (const looks::Look &look : looks::All()) { AddButton(page, 12, y, 154, (std::string(kLookPrefix) + look.key).c_str(), look.name); y += 30; }
    AddWords(page, 12, y + 4, 176, 50, "It also changes the\nscoreboard, buy menu\nand sniper scope.");
    AddButton(page, 12, y + 56, 154, kLookUndo, "Bring my settings back");
}

// Standing in for the page's own functions. __fastcall with an unused second argument is how a plain function takes "this".
void __fastcall OnReset(Panel, void *) { if (g_page) Load(); }
void __fastcall OnApply(Panel, void *) { if (g_page) Save(); }
void __fastcall OnCommand(Panel self, void *, const char *command) {
    if (g_page && g_sections[kSetups] == self && command) Press(command);
    if (g_page && g_sections[kLooks] == self && command) PressLook(command);
}
void __fastcall OnMessage(Panel self, void *, Panel message, unsigned from) {
    const char *name = Virtual<const char *>(kMessageName, message);
    if (g_page && name && !_stricmp(name, "SliderMoved")) WriteLabels();
    if (g_page && name && !_stricmp(name, "ControlModified")) {
        WriteLabels();
        WriteCaptions();
        ShowGroups();
        bool any = false;
        for (int i = 0; i < kCount; i++) any |= Changed(i);
        void *memory = any ? reinterpret_cast<void *(__cdecl *)(size_t)>(g_menu + g_v->kNewMessage)(0x18) : nullptr;
        if (memory) Virtual(kPostSignal, g_page, Call<Panel>(g_v->kMessage, memory, "ApplyButtonEnable"));
        return;
    }
    reinterpret_cast<void(__thiscall *)(Panel, Panel, unsigned)>(g_pageTable[kOnMessage])(self, message, from);
}
// The menu asks an example to paint itself, many times a second.
void __fastcall OnPaint(Panel self, void *) {
    const Panel surface = *reinterpret_cast<Panel *>(g_menu + g_v->kSurface);
    if (!g_page || !surface) return;
    for (int s = 0; s < kPages; s++) {
        if (g_examples[s] != self) continue;
        int w, h, screenWidth = 0, screenHeight = 0;
        Call(g_v->kGetSize, self, &w, &h);
        Virtual(kScreenSize, surface, &screenWidth, &screenHeight);
        preview::Draw(kSections[s].example, w, h, screenWidth, screenHeight, Chosen, GetTickCount64() / 1000., g_picture);
        if (!g_texture) g_texture = Virtual<int>(kNewTexture, surface, false);
        // Handed over every time, because the engine forgets its pictures when the game changes to another size.
        Virtual(kSetPixels, surface, g_texture, static_cast<const uint8_t *>(g_picture.pixels.data()), g_picture.wide, g_picture.tall, 0, true);
        Virtual(kSetTexture, surface, g_texture);
        Virtual(kSetColour, surface, 255, 255, 255, 255);
        Virtual(kDrawTexture, surface, 0, 0, g_picture.wide, g_picture.tall);   // the panel cuts off the empty rest
    }
}
void LetGo() {
    if (g_page) At<void **>(g_page, 0) = g_pageTable;
    for (Panel &p : g_examples) if (p) { At<void **>(p, 0) = g_pageTable; p = nullptr; }
    for (Panel &p : g_captions) p = nullptr;
    preview::Forget();
    for (Panel &p : g_sections) if (p) { At<void **>(p, 0) = g_pageTable; p = nullptr; }
    for (int i = 0; i < kCount; i++) g_controls[i] = g_labels[i] = nullptr;
    g_page = g_name = g_result = nullptr;
}
Panel __fastcall OnDelete(Panel self, void *, unsigned flags) {
    LetGo();
    return Virtual<Panel>(kDelete, self, flags);
}

Panel MakePage(Panel parent, const char *name, Table &table) {
    const Panel page = Make(g_v->kPage, g_v->sizePage, parent, name, false);
    if (!page) return nullptr;
    if (!g_pageTable) {
        g_pageTable = At<void **>(page, 0);
        for (Table *t : {&g_outer, &g_inner, &g_example}) memcpy(t, g_pageTable - 1, sizeof *t);
        g_outer.slots[kDelete] = reinterpret_cast<void *>(OnDelete);
        g_outer.slots[kPageReset] = reinterpret_cast<void *>(OnReset);
        g_outer.slots[kPageApply] = reinterpret_cast<void *>(OnApply);
        g_inner.slots[kOnMessage] = reinterpret_cast<void *>(OnMessage);
        g_inner.slots[kOnCommand] = reinterpret_cast<void *>(OnCommand);
        g_example.slots[kPaint] = reinterpret_cast<void *>(OnPaint);
    }
    At<void **>(page, 0) = table.slots;
    return page;
}

void AddTab(Panel dialog) {
    constexpr int kExtra = 128;   // room for one more tab, and for all of Oxet's own
    const int extra = Scaled(dialog, kExtra);
    int x, y, w, h;
    Call(g_v->kGetPos, dialog, &x, &y); Call(g_v->kGetSize, dialog, &w, &h);
    Call(g_v->kSetBounds, dialog, x - extra / 2, y, w + extra, h);

    g_page = MakePage(dialog, "OxetPage", g_outer);
    const Panel sheet = g_page ? Make(g_v->kSheet, g_v->sizeSheet, g_page, "OxetSections") : nullptr;
    if (!sheet) return;
    At<int>(sheet, g_v->kTabWidth) = Scaled(sheet, 36);   // the least a tab can be. The usual 64 leaves no room for all of them
    Call(g_v->kSetBounds, sheet, Scaled(sheet, 6), Scaled(sheet, 10), w + extra - Scaled(sheet, 14), h - Scaled(sheet, 100));
    int screenWidth = 4, screenHeight = 3;
    if (const Panel surface = *reinterpret_cast<Panel *>(g_menu + g_v->kSurface)) Virtual(kScreenSize, surface, &screenWidth, &screenHeight);
    for (int n = 0; n < kPages; n++) {
        const int s = (n + kLooks) % kPages;   // the looks first
        const Section &part = kSections[s];
        g_sections[s] = MakePage(sheet, part.name, g_inner);
        if (!g_sections[s]) continue;
        if (s == kSetups) AddSetups(g_sections[s]);
        if (s == kLooks) AddLooks(g_sections[s]);
        int down[2][kGroups];   // for each group, because they take each other's place
        for (int c = 0; c < 2; c++) for (int &from : down[c]) from = part.top[c];
        const int kWidth = part.width;
        for (int i = 0; i < kCount; i++) {
            const Control &c = kControls[i];
            const Setting *setting = Setting::Find(c.setting);
            if (c.section != s || (!setting && !OnlyShows(c.setting))) continue;
            const Panel parent = g_sections[s];
            const int left = part.left[c.column];
            const int top = down[c.column][c.group];
            for (int g = 0; g < kGroups; g++) if (!c.group || g == c.group) down[c.column][g] += c.kind == Kind::Check ? 28 : part.step;
            if (c.kind == Kind::Check) {
                g_controls[i] = Make(g_v->kCheck, g_v->sizeCheck, parent, c.setting, c.text, c.setting);
                if (g_controls[i]) Place(g_controls[i], left, top, kWidth, 24);
                continue;
            }
            g_labels[i] = Make(g_v->kLabel, g_v->sizeLabel, parent, "", c.text);
            if (g_labels[i]) Place(g_labels[i], left, top, kWidth + 8, 18);
            if (c.kind == Kind::Slider) {
                g_controls[i] = Make(g_v->kSlider, g_v->sizeSlider, parent, c.setting, c.text, setting->low, setting->high, c.setting, false);
                if (g_controls[i]) {
                    Call(g_v->kSliderEnds, g_controls[i], " ", " ");   // the label already says the number
                    Place(g_controls[i], left, top + 19, kWidth - 16, 26);
                }
            } else {
                g_controls[i] = Make(g_v->kList, g_v->sizeList, parent, c.setting);
                if (g_controls[i]) {
                    for (const char *choice : c.choices) if (choice) Virtual(g_v->kListAdd, g_controls[i], choice, "");
                    if (!setting) Choose(g_controls[i], 0);
                    Place(g_controls[i], left, top + 19, kWidth - 16, 22);
                }
            }
        }
        if (part.hasExample) {
            const int tall = part.h ? part.h : std::min(236, part.w * std::max(screenHeight, 1) / std::max(screenWidth, 1));
            g_examples[s] = MakePage(g_sections[s], "Example", g_example);
            if (g_examples[s]) Place(g_examples[s], part.x, part.y, part.w, tall);
            g_captions[s] = Make(g_v->kLabel, g_v->sizeLabel, g_sections[s], s == kLooks ? "OxetLookResult" : "", "");
            // Under the picture, or for the radar in the free corner to the right of it.
            if (g_captions[s]) { if (s == 3) Place(g_captions[s], 330, 218, 192, 34); else Place(g_captions[s], part.x, part.y + tall + 4, part.w, 34); }
        }
        Virtual(kSheetAddPage, sheet, g_sections[s], part.name);
    }
    Load();
    Call(g_v->kDialogAddPage, dialog, g_page, "Oxet");
    // Oxet has its own crosshair settings now, so the old ones leave the Multiplayer tab.
    for (const char *old : {"CrosshairLabel", "CrosshairImage", "CrosshairSizeComboBox", "CrosshairColorComboBox", "CrosshairTranslucencyCheckbox"})
        if (const Panel p = Find(dialog, old)) Virtual(kSetVisible, p, false);
}

BYTE *FindMenu() {
    auto *file = reinterpret_cast<BYTE *>(GetModuleHandleW(L"GameUI.dll"));
    if (!file) return nullptr;
    const auto *pe = reinterpret_cast<const IMAGE_NT_HEADERS32 *>(file + reinterpret_cast<const IMAGE_DOS_HEADER *>(file)->e_lfanew);
    for (const Version &v : kVersions) if (pe->FileHeader.TimeDateStamp == v.stamp && pe->OptionalHeader.SizeOfImage == v.size) { g_v = &v; return file; }
    static bool told = false;
    if (!told) g_engine->pfnConsolePrint("Oxet: this version of the game has a different menu, so there is no Oxet tab in Options. The console commands still work.\n");
    told = true;
    return nullptr;
}
void CALLBACK OnTimer(HWND, UINT, UINT_PTR, DWORD) { options_tab::Look(); }
}

void options_tab::SetEngine(const cl_enginefunc_t *engine) { g_engine = engine; preview::SetEngine(engine); }
void options_tab::Start() {
    if (!g_timer) g_timer = SetTimer(nullptr, 0, 15, OnTimer);
}
void options_tab::Look() {
    if (g_page) return;
    if (!g_menu && !(g_menu = FindMenu())) return;
    auto *owner = *reinterpret_cast<BYTE **>(g_menu + g_v->kOwner);
    const Panel dialog = owner ? Call<Panel>(g_v->kGetHandle, owner + g_v->kDialogHandle) : nullptr;
    if (!dialog || At<BYTE *>(dialog, 0) != g_menu + g_v->kDialogTable) return;
    if (!Find(dialog, "OxetPage")) AddTab(dialog);
}
void options_tab::Stop() {
    if (g_timer) KillTimer(nullptr, g_timer);
    g_timer = 0;
    if (GetModuleHandleW(L"GameUI.dll")) LetGo();
    g_page = nullptr;
}
