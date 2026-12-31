// What the HUD looks like. For Oxet's own: turns numbers and settings into a list of small pictures to put on the screen.
// For the game's own: says where each part of it moves to, and how big and in which colour.
// Both the real HUD and its example in the Oxet tab use this, so they always match.
#pragma once
#include <cstdint>
#include <vector>

namespace hud {
enum Style { kGameStyle, kOxetStyle, kCsgo, kCs2 };
enum Part { kHealth, kArmor, kAmmo, kMoney, kTimer, kParts };
struct Colour { float r, g, b, a; };   // 0 to 255, a from 0 to 1

// What the game says about one part right now.
struct Reading {
    bool shown = false;
    int number = 0, second = -1;        // second: ammo you carry, the timer's seconds. -1 is none
    enum Mood { kNormal, kRed, kGreen } mood = kNormal;   // the game's own warnings, such as low health
    float flash = 0;                    // 0 to 1, right after a number changed
    int icon = 0;                       // armour: 1 with a helmet. Ammo: 1 for a grenade, 2 for the bomb
};
struct State {
    Reading part[kParts];
    struct { bool shown = false; int number = 0; float solid = 1; } change;   // "+300" or "-1000", next to the money
    float above = 0, below = 0;         // pixels to keep free at the top and bottom, for the bars you see while spectating
};
struct Look {
    int style = kOxetStyle;
    float background = 0;               // 0 to 1
    float radarShare = 0, radarPixels = 0;   // how far down the radar reaches in the left top corner: a share of the screen's height and pixels. 0 if it is elsewhere
    struct {
        float x, y, scale, solid;       // x and y from 0 to 1
        Colour colour;
        float homeX, homeY;             // where it normally is
        bool plain;                     // the colour is the normal one
    } part[kParts];
};

// Everything that can be drawn, in one see-through picture. Only its opacity matters, colour comes later.
struct Atlas {
    static constexpr int kWide = 1024, kTall = 512;
    struct Spot { float x, y, w, h; };
    std::vector<uint8_t> pixels;
    Spot digit[10], dollar, colon, plus, minus, icon[8], round, solid, fadeRight, fadeLeft;   // fadeRight: solid at its left
};
const Atlas &GetAtlas();                // made the first time it is asked for

struct Quad { float x, y, w, h; Atlas::Spot from; Colour colour; };
// CS:GO's and CS2's style have places and colours of their own, for every setting that is at its normal value.
// only: leave out the other parts, and put this one in the middle.
std::vector<Quad> Compose(const State &state, const Look &look, float width, float height, int only = -1);

// The game's own HUD, changed. With normal settings everything stays exactly where the game has it.
struct Area { float x, y, w, h; };
struct Move { float x, y, scale; };     // the new top left corner, and how much bigger
void GameBoxes(float width, float height, Area (&box)[kParts]);   // where the game has each part
void MoveGame(const Look &look, const Area (&box)[kParts], float width, float height, bool spectating, Move (&move)[kParts]);
void Changed(const Look &look, float width, float height, bool (&changed)[kParts]);   // which parts can not stay as they are
Reading::Mood MoodOf(int r, int g, int b);   // what the game means with a colour
Colour GameColour(const Look &look, int part, int r, int g, int b);   // the colour to use in its place
}
