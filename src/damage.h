// The marks that show which side you were hit from: moved, resized, coloured, or drawn as arcs around the crosshair.
// They show what the game's own marks show and nothing more: front, right, back or left, for as long and as bright.
#pragma once
#include "hud_look.h"
#include "sdk.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace damage {
void SetEngine(const cl_enginefunc_t *engine);
void Register();                          // adds the console commands
void WrapEngine(cl_enginefunc_t *list);   // the list the original file draws with. After the HUD's
void BeforeRedraw();
void AfterRedraw();

using hud::Colour;
using Value = std::function<float(const char *setting)>;
struct Look {
    bool arcs;
    float scale, distance, solid;         // solid from 0 to 1
    Colour colour;
    bool ownColour, plain;                // plain: exactly the game's own
};
Look ReadLook(const Value &value);        // the look those settings give
const std::vector<const char *> &SettingNames();

// Both the real ones and their example in the Oxet tab use these, so they always match.
enum Side { kFront, kRight, kBack, kLeft, kSides };   // the pictures in the game's file, in its order
hud::Area Mark(const Look &look, int side, float pictureWidth, float pictureHeight, float width, float height);   // where the game's picture goes
struct Ring { float radius, thick, half; };            // half: how far it goes to each side, in radians
Ring RingOf(const Look &look, float height);
float Along(float share);                 // how solid an arc is, from 0 in its middle to 1 at its end
Colour Tint(const Look &look, int r, int g, int b);   // from the colour the game wants. Its brightness says how long ago it was
// The shapes in the game's file, without their colour. That is red, and nothing could make it blue.
// All four in one square: the first two next to each other at the top, the others below them.
struct Shapes { int side = 0; struct { int w, h; } size[kSides]{}; std::vector<uint8_t> pixels; };
using Loader = std::function<bool(const std::string &path, std::vector<uint8_t> &out)>;
Shapes ReadShapes(const Loader &load, const std::string &file);   // side is 0 if it can not be read
}
