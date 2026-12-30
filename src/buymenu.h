// Three more buy menus next to the game's own: a list for the number keys, a wheel, and columns with everything at once.
// They open when the game's own would and send the same commands, so the server decides everything, as always.
#pragma once
#include "hud_look.h"
#include "rt_map.h"
#include "sdk.h"

#include <functional>
#include <string>
#include <vector>

struct usercmd_s;

namespace buymenu {
void SetEngine(const cl_enginefunc_t *engine);
void Register();                          // adds the console commands
void WrapEngine(cl_enginefunc_t *list);   // lets the game's buy command and what the server says pass through here
bool KeyEvent(int down, int key);         // true if the menu used this key, so nothing else may
void BeforeMove(int active);              // around the function where the game turns your view with the mouse
void AfterMove(usercmd_s *command);
void AfterRedraw(int intermission);       // once for every frame
bool IsOpen();

using hud::Colour;
using Value = std::function<float(const char *setting)>;
enum Style { kGame, kList, kWheel, kColumns };
struct Look { int style; float scale, background; Colour colour; };
Look ReadLook(const Value &value);        // the look those settings give
const std::vector<const char *> &SettingNames();

enum Kind { kPistols, kShotguns, kSmgs, kRifles, kMachineGuns, kPrimaryAmmo, kSecondaryAmmo, kEquipment, kGrenades, kKinds };
struct Item {
    const char *command, *name, *brief, *picture;   // name is what the game calls it, brief is what everyone else does
    int price;                            // 0 depends on your weapon
    Kind kind;
    int team;                             // 0 both, 1 only Ts, 2 only CTs
};
const std::vector<Item> &Items();         // in the order of the game's own menu

struct State { int group = -1, money = -1; bool ct = false; float x = -1, y = -1; };   // group: what is open, -1 is the start. x and y: the pointer
// Both the real menu and its example in the Oxet tab use this, so they always match.
struct Piece {
    enum { kBox, kRing, kText, kPicture } what;
    float x, y, w, h;                     // a ring's middle, and then its inner and outer edge
    Colour colour;
    float from = 0, to = 0;               // a ring's part: 0 is up, then clockwise
    std::string text;
    int tall = 0;
    float shadow = 0;
    const Item *item = nullptr;
};
struct Spot { enum { kBuy, kOpen, kBack } does; int which, key; bool ring; float x, y, w, h, from, to; };   // something to choose. key -1 has none right now
struct Layout { std::vector<Piece> pieces; std::vector<Spot> spots; int over = -1; };   // over: the spot under the pointer
Layout Arrange(const Look &look, const State &state, float width, float height);

struct Picture { int width = 0, height = 0; std::vector<uint8_t> pixels; float left = 0, top = 0, right = 1, bottom = 1; };   // colours already multiplied by their opacity, and where there is something
bool ReadPicture(const rt::Loader &loader, const Item &item, Picture &out);
hud::Area Fit(const Picture &picture, const Piece &piece);   // as big as fits, in the middle
}
