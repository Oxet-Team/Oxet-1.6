// What Oxet's HUD looks like: turns numbers and settings into a list of small pictures to put on the screen.
// Both the real HUD and its example in the Oxet tab use this, so they always match.
#pragma once
#include <cstdint>
#include <vector>

namespace hud {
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
    float background = 0;               // 0 to 1
    struct { float x, y, scale, solid; Colour colour; } part[kParts];   // x and y from 0 to 1
};

// Everything that can be drawn, in one see-through picture. Only its opacity matters, colour comes later.
struct Atlas {
    static constexpr int kWide = 1024, kTall = 512;
    struct Spot { float x, y, w, h; };
    std::vector<uint8_t> pixels;
    Spot digit[10], dollar, colon, plus, minus, icon[8], round, solid;
};
const Atlas &GetAtlas();                // made the first time it is asked for

struct Quad { float x, y, w, h; Atlas::Spot from; Colour colour; };
// only: leave out the other parts, and put this one in the middle.
std::vector<Quad> Compose(const State &state, const Look &look, float width, float height, int only = -1);
}
