// Flat drawing over the game's picture with OpenGL. The radar and the HUD use it.
#pragma once
#include "sdk.h"

#include <GL/gl.h>
#include <vector>

namespace gl2d {
// Called through pointers, so Oxet still loads when the game runs without OpenGL.
#define GL2D_FUNCTIONS(X) X(glGetError) X(glGetIntegerv) X(glGetFloatv) X(glGenTextures) X(glDeleteTextures) X(glBindTexture) X(glTexParameteri) X(glGetTexParameteriv) X(glTexImage2D) \
    X(glPushAttrib) X(glPopAttrib) X(glPushClientAttrib) X(glPopClientAttrib) X(glPixelStorei) X(glDisable) X(glEnable) X(glBlendFunc) X(glTexEnvi) X(glColorMask) \
    X(glPolygonMode) X(glShadeModel) X(glMatrixMode) X(glLoadIdentity) X(glLoadMatrixf) X(glOrtho) X(glBegin) X(glEnd) X(glVertex2f) X(glTexCoord2f) X(glColor4f)
struct Functions {
#define X(name) decltype(&::name) name;
    GL2D_FUNCTIONS(X)
#undef X
};
extern Functions gl;

// What the game draws with now, or nothing without OpenGL. A new one has none of our pictures in it.
HGLRC Context();

// Gets ready to draw in screen pixels from the top left, with colours already multiplied by their opacity.
// Remembers everything it touches and puts it back at the end, so the game never notices.
class Screen {
public:
    Screen(int width, int height);
    ~Screen();
    Screen(const Screen &) = delete;
    Screen &operator=(const Screen &) = delete;
private:
    GLint mode_ = 0, program_ = 0;
    float projection_[16], view_[16];
};

// Lets the engine draw its pictures and boxes anywhere, bigger or smaller. Needs OpenGL. Puts everything back at the end.
class Resized {
public:
    explicit Resized(const cl_enginefunc_t *engine);
    ~Resized();
    Resized(const Resized &) = delete;
    Resized &operator=(const Resized &) = delete;
    void At(float x, float y, float scale);   // whatever is drawn at 0, 0 from now on ends up there
    void Picture(HSPRITE sprite, int frame, const rect_s &from, int r, int g, int b);
private:
    struct Smoothed { HSPRITE sprite; int frame; GLint texture, smaller, bigger; };
    const cl_enginefunc_t *engine_;
    GLint mode_ = 0;
    float view_[16], scale_ = 1;
    std::vector<Smoothed> smoothed_;
};

// Settings for a picture that gets drawn smaller: smooth, and the card makes the smaller copies itself.
void SmoothTexture(GLuint texture);
}
