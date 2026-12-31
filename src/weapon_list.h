// The list you see when you switch weapons. The game's own can be moved, resized and coloured, or one like CS:GO's or CS2's
// takes its place. Those also show for a moment after every switch, because with hud_fastswitch 1 the game mostly shows none.
// They only show your own weapons and ammo.
#pragma once
#include "hud_look.h"
#include "sdk.h"

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace weapon_list {
void SetEngine(const cl_enginefunc_t *engine);
void Register();                          // adds the console commands
void WrapEngine(cl_enginefunc_t *list);   // the list the original file draws with. After the HUD's
void SetWeapons(int bits);                // which weapons you have, as the engine tells the game every frame
void BeforeRedraw();
void AfterRedraw(bool intermission);

using hud::Colour;
using Value = std::function<float(const char *setting)>;
enum Style { kGameStyle, kCsgo, kCs2 };
struct Look {
    int style;
    float x, y;                           // from 0 to 1, or below 0 for where the style has it itself
    float scale, seconds, background;     // background from 0 to 1
    bool always;
    Colour colour;
    bool ownColour, plain;                // plain: exactly the game's own
    bool corner;                          // nothing else is in the bottom right corner
};
Look ReadLook(const Value &value);        // the look those settings give
const std::vector<const char *> &SettingNames();

// Both the real ones and their example in the Oxet tab use these, so they always match.
struct Item { std::string weapon; int slot; bool chosen = false, empty = false; int count = 0; };   // without its "weapon_". In the order of the list
struct Piece {
    enum What { kStrip, kShape, kText } what;
    float x, y, w, h;
    Colour colour;
    std::string text;                     // or which weapon
    int tall = 0;
    bool fromLeft = false;                // a strip fades away from its solid end
};
using Size = std::function<std::pair<float, float>(const std::string &weapon)>;   // how big its shape is, 0 if there is none
struct Arranged { std::vector<Piece> pieces; hud::Area box; };
Arranged Arrange(const Look &look, const std::vector<Item> &items, const Size &size, float width, float height);
hud::Move MoveGame(const Look &look, const hud::Area &box, float width, float height);   // where the game's own goes. box: where it is
Colour GameTint(const Look &look, int r, int g, int b);
}
