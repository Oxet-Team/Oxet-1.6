// Your own HUD: health, armour, ammo, money and the round timer, each where and how you want it.
#pragma once
#include "hud_look.h"
#include "sdk.h"

#include <functional>
#include <string>

namespace hud {
void SetEngine(const cl_enginefunc_t *engine);
void Register();                          // adds the console commands
void WrapEngine(cl_enginefunc_t *list);   // the list the original file draws with
void BeforeRedraw();
void AfterRedraw();
const std::string &FileOf(HSPRITE sprite);   // which file the game loaded that picture from
const State &LastState();                 // what the last frame showed

using Value = std::function<float(const char *setting)>;
Look ReadLook(const Value &value);        // the look those settings give
const std::vector<const char *> &SettingNames();
}
