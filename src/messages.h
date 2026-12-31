// The messages in the middle of the screen, such as "Terrorists Win!" and "The bomb has been planted!": moved, resized and
// coloured. It only changes what the game itself puts there. Text that the server writes straight to the screen, without
// the game's own file, stays where it is.
#pragma once
#include "hud_look.h"
#include "sdk.h"

#include <functional>
#include <vector>

namespace messages {
void SetEngine(const cl_enginefunc_t *engine);
void Register();                          // adds the console commands
void WrapEngine(cl_enginefunc_t *list);   // the list the original file draws with. After the chat's
void BeforeRedraw(void *surface);         // the surface knows how big letters are, see scope::Surface
void AfterRedraw();

using hud::Colour;
using Value = std::function<float(const char *setting)>;
struct Look {
    float x, y, homeY, scale, background; // from 0 to 1, but scale. homeY is where the game has them
    Colour colour;
    bool plain;                           // exactly the game's own
};
Look ReadLook(const Value &value);        // the look those settings give
const std::vector<const char *> &SettingNames();

// Both the real ones and their example in the Oxet tab use these, so they always match.
struct Line { float wide; int row = 0; float x = 0, y = 0; };   // row: empty ones count too
hud::Area Place(const Look &look, float width, float height, float step, std::vector<Line> &lines);   // fills in x and y, answers where the plate goes
}
