// Saving every Oxet setting under a name, loading it again, and sharing a crosshair as a short code.
// A setup is a small text file in the game's folder: cstrike\oxet\<name>.txt. It can come from a stranger, so it is only
// ever read as names and numbers. Nothing in it is run, and only Oxet's own settings can change.
#pragma once
#include "sdk.h"

#include <map>
#include <string>
#include <vector>

namespace setups {
void SetEngine(const cl_enginefunc_t *engine);
void Register();   // adds the console commands

struct Answer { bool ok; std::string text; };   // the text is for the player
Answer Save(const std::string &name);           // asks again before it replaces one that is already there
Answer Load(const std::string &name);
Answer Undo();                                  // your settings from before the last time you loaded something. Again: back
Answer UseLook(const std::string &name);        // one of the looks that come with Oxet. Undo works for these too
Answer Reset();                                 // everything in Oxet back to normal
Answer CopyCrosshair();                         // its code, to the clipboard as well
Answer LoadCrosshair(const std::string &text);  // the text may have more in it than the code
Answer PasteCrosshair();
Answer OpenFolder();
std::vector<std::string> Names();               // what is saved, in alphabetical order

// The parts that need no game, for the tests.
using Values = std::map<std::string, float>;    // the name of a setting and its number
struct Setup { bool ok = false; Values values; int unknown = 0; std::string why; };
Setup Read(const std::string &text);
std::string Write(const Values &values);
std::string CrosshairCode(const Values &values);
bool ReadCrosshairCode(const std::string &text, Values &values);
}
