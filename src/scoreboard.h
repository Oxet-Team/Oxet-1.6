// The scoreboard: the game's own, or a modern one in its place. The game still opens, closes and updates its window. Oxet
// only leaves out how that looks, and asks the game what is in each row. So it never shows more than the game would.
#pragma once
#include "hud_look.h"
#include "sdk.h"

#include <functional>
#include <string>
#include <vector>

namespace scoreboard {
void SetEngine(const cl_enginefunc_t *engine);
void Register();                          // adds the console commands
void WrapEngine(cl_enginefunc_t *list);   // hears which team everyone is in
void Hook();                              // once the game's file is loaded
void Unhook();                            // before the game closes
void AfterRedraw();                       // last, because it goes over everything

using hud::Colour;
using Value = std::function<float(const char *setting)>;
struct Look { bool own; float scale, background; };   // own: the game's. background from 0 to 1
Look ReadLook(const Value &value);
const std::vector<const char *> &SettingNames();

struct Player {
    std::string name;
    int team = 0;                         // 1 Terrorists, 2 Counter-Terrorists, 0 watches or has not chosen
    bool me = false;
    int score = 0, deaths = 0, delay = 0; // delay: the ping as a number
    std::string ping, health, money;      // as the game writes them. Empty if it shows nothing
    enum Mark { kNone, kDead, kBomb, kVip, kKit } mark = kNone;
};
struct Board { std::string server; int wins[3]{}; std::vector<Player> players; };
Board Ask();                              // what the game would show now, best players first
void Sort(Board &board);                  // the best on top, like the game

// Both the real one and its example in the Oxet tab use this, so they always match.
struct Piece {
    bool box;
    float x, y, w, h;
    Colour colour;
    std::string text;
    int tall = 0;
};
std::vector<Piece> Arrange(const Look &look, const Board &board, float width, float height);
}
