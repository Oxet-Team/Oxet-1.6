#include "gl_2d.h"

#include <algorithm>

namespace gl2d {
Functions gl;
}
using gl2d::gl;

namespace {
void(APIENTRY *g_unit)(GLenum);
void(APIENTRY *g_program)(GLuint);
HGLRC g_context;
}

HGLRC gl2d::Context() {
    HMODULE dll = GetModuleHandleW(L"opengl32.dll");
    if (!dll) return nullptr;
    static const auto current = reinterpret_cast<HGLRC(WINAPI *)()>(GetProcAddress(dll, "wglGetCurrentContext"));
    static const auto ask = reinterpret_cast<PROC(WINAPI *)(LPCSTR)>(GetProcAddress(dll, "wglGetProcAddress"));
    const HGLRC context = current && ask ? current() : nullptr;
    if (!context || context == g_context) return context;
    bool ok = true;
#define X(name) ok = (gl.name = reinterpret_cast<decltype(&::name)>(GetProcAddress(dll, #name))) != nullptr && ok;
    GL2D_FUNCTIONS(X)
#undef X
    if (!ok) return nullptr;
    g_unit = reinterpret_cast<decltype(g_unit)>(ask("glActiveTexture"));
    g_program = reinterpret_cast<decltype(g_program)>(ask("glUseProgram"));
    return g_context = context;
}

gl2d::Screen::Screen(int width, int height) {
    gl.glGetIntegerv(GL_MATRIX_MODE, &mode_);
    gl.glGetFloatv(GL_PROJECTION_MATRIX, projection_);
    gl.glGetFloatv(GL_MODELVIEW_MATRIX, view_);
    gl.glPushAttrib(GL_ALL_ATTRIB_BITS);
    gl.glPushClientAttrib(GL_CLIENT_ALL_ATTRIB_BITS);
    if (g_program) { gl.glGetIntegerv(0x8B8D, &program_); if (program_) g_program(0); }
    if (g_unit) { g_unit(0x84C1); gl.glDisable(GL_TEXTURE_2D); g_unit(0x84C0); }
    for (GLenum what : {GLenum(GL_DEPTH_TEST), GLenum(GL_CULL_FACE), GLenum(GL_ALPHA_TEST), GLenum(GL_STENCIL_TEST), GLenum(GL_SCISSOR_TEST), GLenum(GL_FOG), GLenum(GL_LIGHTING), GLenum(GL_TEXTURE_1D)}) gl.glDisable(what);
    gl.glEnable(GL_BLEND);
    gl.glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    gl.glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    gl.glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    gl.glShadeModel(GL_SMOOTH);
    gl.glMatrixMode(GL_PROJECTION); gl.glLoadIdentity(); gl.glOrtho(0, width, height, 0, -1, 1);
    gl.glMatrixMode(GL_MODELVIEW); gl.glLoadIdentity();
}

gl2d::Screen::~Screen() {
    gl.glMatrixMode(GL_PROJECTION); gl.glLoadMatrixf(projection_);
    gl.glMatrixMode(GL_MODELVIEW); gl.glLoadMatrixf(view_);
    gl.glMatrixMode(mode_);
    if (program_) g_program(program_);
    gl.glPopClientAttrib();
    gl.glPopAttrib();
    for (int i = 0; i < 20 && gl.glGetError() != GL_NO_ERROR; i++) {}
}

gl2d::Resized::Resized(const cl_enginefunc_t *engine) : engine_(engine) {
    gl.glGetIntegerv(GL_MATRIX_MODE, &mode_);
    gl.glGetFloatv(GL_MODELVIEW_MATRIX, view_);
    gl.glMatrixMode(GL_MODELVIEW);
}

void gl2d::Resized::At(float x, float y, float scale) {
    float to[16];
    for (int i = 0; i < 4; i++) { to[i] = view_[i] * scale; to[4 + i] = view_[4 + i] * scale; to[8 + i] = view_[8 + i]; to[12 + i] = view_[i] * x + view_[4 + i] * y + view_[12 + i]; }
    gl.glLoadMatrixf(to);
    scale_ = scale;
}

void gl2d::Resized::Picture(HSPRITE sprite, int frame, const rect_s &from, int r, int g, int b) {
    if (scale_ != 1 && std::none_of(smoothed_.begin(), smoothed_.end(), [&](const Smoothed &s) { return s.sprite == sprite && s.frame == frame; })) {
        // Drawing it once in black changes nothing on the screen, but tells which texture it is.
        engine_->pfnSPR_Set(sprite, 0, 0, 0);
        engine_->pfnSPR_DrawAdditive(frame, 0, 0, &from);
        Smoothed s{sprite, frame, 0, GL_NEAREST, GL_NEAREST};
        gl.glGetIntegerv(GL_TEXTURE_BINDING_2D, &s.texture);
        gl.glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &s.smaller); gl.glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, &s.bigger);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        smoothed_.push_back(s);
    }
    // A smooth picture also shows a bit of what is next to it in its file, so its outermost pixels stay out.
    const int edge = scale_ != 1 && from.right - from.left > 4 && from.bottom - from.top > 4 ? 1 : 0;
    const rect_s inner{from.left + edge, from.right - edge, from.top + edge, from.bottom - edge};
    engine_->pfnSPR_Set(sprite, r, g, b);
    engine_->pfnSPR_DrawAdditive(frame, edge, edge, &inner);
}

gl2d::Resized::~Resized() {
    GLint bound;
    gl.glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    for (const Smoothed &s : smoothed_) {
        gl.glBindTexture(GL_TEXTURE_2D, s.texture);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, s.smaller); gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, s.bigger);
    }
    gl.glBindTexture(GL_TEXTURE_2D, bound);
    gl.glLoadMatrixf(view_);
    gl.glMatrixMode(mode_);
}

void gl2d::SmoothTexture(GLuint texture) {
    gl.glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    for (GLenum what : {GL_UNPACK_ROW_LENGTH, GL_UNPACK_SKIP_ROWS, GL_UNPACK_SKIP_PIXELS}) gl.glPixelStorei(what, 0);
    gl.glBindTexture(GL_TEXTURE_2D, texture);
    constexpr GLenum kMakeSmaller = 0x8191, kClampEdge = 0x812F;
    gl.glTexParameteri(GL_TEXTURE_2D, kMakeSmaller, GL_TRUE);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, kClampEdge);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, kClampEdge);
}
