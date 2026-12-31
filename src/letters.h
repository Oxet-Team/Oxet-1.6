// Text in the letters the game uses for names, in any size. The killfeed and the FPS and ping display use it.
#pragma once
#include "hud_look.h"
#include "sdk.h"

#include <GL/gl.h>
#include <cstdint>
#include <string>
#include <vector>

namespace letters {
struct Words { int width = 0, height = 0; std::vector<uint8_t> ink; };   // how solid each pixel is
Words Write(const std::string &text, int tall);
int Width(const std::string &text, int tall);   // how much room it takes. Remembered, so it can be asked every frame

// How big the game's own letters are: two functions of VGUI_Surface026, the ones the game measures them with.
struct Measure {
    void *surface = nullptr;
    int Height(unsigned font) const { return reinterpret_cast<int(__thiscall *)(void *, unsigned)>((*static_cast<void ***>(surface))[62])(surface, font); }
    int Width(unsigned font, int letter) const {
        int before = 0, wide = 0, after = 0;
        reinterpret_cast<void(__thiscall *)(void *, unsigned, int, int *, int *, int *)>((*static_cast<void ***>(surface))[63])(surface, font, letter, &before, &wide, &after);
        return before + wide + after;
    }
};

struct Written { GLuint texture; int width, height; };
void Prepare(HGLRC context);              // before the first Ready of a frame. Forgets old text when there is a lot of it
const Written &Ready(const std::string &text, int tall);   // makes the picture the first time. Only inside a gl2d::Screen
void Draw(const Written &w, float x, float y, float shadow, hud::Colour colour);   // shadow: how far away it falls, in pixels
}
