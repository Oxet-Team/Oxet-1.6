// FPS, ping, loss and choke as small text, where and how you want it. Instead of the game's net_graph.
#pragma once
#include "hud_look.h"
#include "sdk.h"

#include <functional>
#include <string>
#include <vector>

namespace stats {
void SetEngine(const cl_enginefunc_t *engine);
void Register();                          // adds the console commands
void SetSpectating(bool yes);             // then the game has a bar at the top and the bottom
void AfterRedraw();                       // once for every frame

using hud::Colour;
using Value = std::function<float(const char *setting)>;
enum Item { kFps, kPing, kLoss, kChoke, kItems };
struct Look {
    bool on[kItems];
    bool stacked, warn;                   // below each other instead of beside. Yellow and red when a number is bad
    float x, y, scale, background;        // x, y and background from 0 to 1
    Colour colour;
};
Look ReadLook(const Value &value);        // the look those settings give
const std::vector<const char *> &SettingNames();

struct Reading { int number[kItems] = {-1, -1, -1, -1}; };   // -1 is not known, and shows as a line
// Both the real one and its example in the Oxet tab use this, so they always match.
struct Bit { std::string text; float x, y; Colour colour; };
struct Layout { std::vector<Bit> bits; int tall = 0; float x = 0, y = 0, w = 0, h = 0, shadow = 1; };   // the box is the plate behind it
Layout Arrange(const Look &look, const Reading &reading, float width, float height, float above = 0, float below = 0);   // pixels to keep free at the top and bottom

// Counts frames and collects the rest. Twice a second there are new numbers, slow enough to read.
class Meter {
public:
    struct Now { bool connected; float latency, updates; int loss, choke; };   // latency in seconds, updates: how many a second you ask the server for
    bool Frame(double seconds, const std::function<Now()> &ask);   // true when there are new numbers
    Reading reading;
private:
    double start_ = -1, last_ = 0;
    int frames_ = 0, asked_ = 0;
    float latency_ = 0;
};

// The engine only tells net_graph about choke. Oxet looks up where the engine keeps it and reads it there. Nothing is changed.
// Every byte around that place has to be as expected. If not, the choke is not known.
struct Choke {
    const int *mask = nullptr;            // the engine remembers this many updates, minus one
    const BYTE *first = nullptr;          // whether the first of them was choked
    int step = 0;                         // from one to the next: the size of all it remembers of one
    int Percent() const;                  // -1 is not known
};
Choke FindChoke(HMODULE engine);
}
