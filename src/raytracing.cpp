#include "raytracing.h"
#include "rt_map.h"
#include "rt_shaders.h"
#include "setting.h"

#include <GL/gl.h>
#include <cmath>
#include <cstddef>
#include <cstring>

namespace {
const cl_enginefunc_t *g_engine;

Setting on{"rt", "0", 0, 1, "ray tracing: 1 is on, 0 is off"};
Setting shadows{"rt_shadows", "0.8", 0, 1, "sharp sun shadows"};
Setting corners{"rt_ao", "1", 0, 2, "soft shading where walls meet"};
Setting reflections{"rt_reflections", "1", 0, 2, "reflections on floors, walls and water"};
Setting quality{"rt_quality", "1", 1, 2, "1 is fast, 2 traces every pixel and costs about 4 times as much"};
Setting *const kAll[] = {&on, &shadows, &corners, &reflections, &quality};

// ---------- the newer OpenGL functions, which have to be asked for by name ----------
#define GL_FUNCTIONS(X)                                                              \
    X(GLuint, CreateShader, (GLenum)) X(void, ShaderSource, (GLuint, GLsizei, const char *const *, const GLint *)) \
    X(void, CompileShader, (GLuint)) X(void, GetShaderiv, (GLuint, GLenum, GLint *)) X(void, GetShaderInfoLog, (GLuint, GLsizei, GLsizei *, char *)) \
    X(GLuint, CreateProgram, ()) X(void, AttachShader, (GLuint, GLuint)) X(void, LinkProgram, (GLuint)) X(void, GetProgramiv, (GLuint, GLenum, GLint *)) \
    X(void, DeleteShader, (GLuint)) X(void, UseProgram, (GLuint)) X(GLint, GetUniformLocation, (GLuint, const char *)) \
    X(void, Uniform1i, (GLint, GLint)) X(void, Uniform1f, (GLint, GLfloat)) X(void, Uniform2f, (GLint, GLfloat, GLfloat)) \
    X(void, Uniform3f, (GLint, GLfloat, GLfloat, GLfloat)) X(void, UniformMatrix4fv, (GLint, GLsizei, GLboolean, const GLfloat *)) \
    X(void, ActiveTexture, (GLenum)) X(void, BindSampler, (GLuint, GLuint)) X(void, GenerateMipmap, (GLenum)) \
    X(void, TexImage3D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *)) \
    X(void, GenBuffers, (GLsizei, GLuint *)) X(void, BindBuffer, (GLenum, GLuint)) X(void, BufferData, (GLenum, ptrdiff_t, const void *, GLenum)) \
    X(void, BindBufferBase, (GLenum, GLuint, GLuint)) X(void, GenVertexArrays, (GLsizei, GLuint *)) X(void, BindVertexArray, (GLuint)) \
    X(void, GenFramebuffers, (GLsizei, GLuint *)) X(void, BindFramebuffer, (GLenum, GLuint)) \
    X(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint)) X(GLenum, CheckFramebufferStatus, (GLenum)) \
    X(void, BlitFramebuffer, (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum)) \
    X(void, DrawBuffers, (GLsizei, const GLenum *)) X(void, BlendFuncSeparate, (GLenum, GLenum, GLenum, GLenum)) X(void, BlendEquation, (GLenum))

#define X(type, name, args) using name##Fn = type(APIENTRY *) args; name##Fn gl##name;
GL_FUNCTIONS(X)
#undef X

enum : GLenum {
    FRAGMENT_SHADER = 0x8B30, VERTEX_SHADER = 0x8B31, COMPILE_STATUS = 0x8B81, LINK_STATUS = 0x8B82, TEXTURE0 = 0x84C0, ACTIVE_TEXTURE = 0x84E0,
    TEXTURE_2D_ARRAY = 0x8C1A, STORAGE = 0x90D2, STATIC_DRAW = 0x88E4, READ_FB = 0x8CA8, DRAW_FB = 0x8CA9, READ_BINDING = 0x8CAA, DRAW_BINDING = 0x8CA6,
    COLOR0 = 0x8CE0, DEPTH_STENCIL_AT = 0x821A, DEPTH_AT = 0x8D00, COMPLETE = 0x8CD5, DEPTH24_STENCIL8 = 0x88F0, DEPTH_STENCIL = 0x84F9, UINT_24_8 = 0x84FA,
    DEPTH24 = 0x81A6, RGBA16F = 0x881A, RGBA32F = 0x8814, CLAMP_EDGE = 0x812F, PROGRAM = 0x8B8D, VERTEX_ARRAY = 0x85B5, FUNC_ADD_ = 0x8006, SRGB_FB = 0x8DB9,
    COMPARE_MODE = 0x884C,
};
constexpr int kFirstUnit = 8;   // texture slots the game does not use

HGLRC g_context;
bool g_broken, g_ready;
GLuint g_trace, g_blend, g_vertexArray, g_buffers[3], g_mapTextures[2], g_depthFb, g_traceFb, g_depth, g_targets[3];
int g_width, g_height, g_traceWidth, g_traceHeight;
bool g_plainDepth;   // the game's depth has no stencil part
rt::Map g_map;
std::string g_mapName;
bool g_mapReady;

void Say(const std::string &text) { g_engine->pfnConsolePrint((text + "\n").c_str()); }
void GiveUp(const std::string &why) { g_broken = true; Say("Ray tracing is off: " + why); }

HGLRC CurrentContext() {
    static const auto get = reinterpret_cast<HGLRC(WINAPI *)()>(GetProcAddress(GetModuleHandleW(L"opengl32.dll"), "wglGetCurrentContext"));
    return get ? get() : nullptr;
}

// The oldest functions are called through pointers too, so Oxet still loads when the game runs without OpenGL.
#define OLD_FUNCTIONS(X) X(glGetError) X(glGetIntegerv) X(glGetFloatv) X(glGenTextures) X(glBindTexture) X(glTexParameteri) X(glTexImage2D) \
    X(glDeleteTextures) X(glPushAttrib) X(glPopAttrib) X(glPushClientAttrib) X(glPopClientAttrib) X(glDisable) X(glEnable) X(glDepthMask) X(glColorMask) \
    X(glViewport) X(glDrawArrays) X(glCopyTexSubImage2D) X(glPixelStorei) X(glPolygonMode) X(glIsEnabled)
struct {
#define X(name) decltype(&::name) name;
    OLD_FUNCTIONS(X)
#undef X
} gl;

bool FindFunctions() {
    HMODULE dll = GetModuleHandleW(L"opengl32.dll");
    const auto ask = reinterpret_cast<PROC(WINAPI *)(LPCSTR)>(GetProcAddress(dll, "wglGetProcAddress"));
    bool ok = ask != nullptr;
    if (!ok) return false;
#define X(type, name, args) ok = (gl##name = reinterpret_cast<name##Fn>(ask("gl" #name))) != nullptr && ok;
    GL_FUNCTIONS(X)
#undef X
#define X(name) ok = (gl.name = reinterpret_cast<decltype(&::name)>(GetProcAddress(dll, #name))) != nullptr && ok;
    OLD_FUNCTIONS(X)
#undef X
    return ok;
}

GLuint Compile(const char *fragment) {
    const GLuint program = glCreateProgram();
    for (const auto &[kind, code] : {std::pair{VERTEX_SHADER, kVertexShader}, std::pair{FRAGMENT_SHADER, fragment}}) {
        const GLuint shader = glCreateShader(kind);
        glShaderSource(shader, 1, &code, nullptr);
        glCompileShader(shader);
        GLint ok = 0;
        glGetShaderiv(shader, COMPILE_STATUS, &ok);
        if (!ok) {
            char log[700]{};
            glGetShaderInfoLog(shader, sizeof log - 1, nullptr, log);
            GiveUp(std::string("your graphics driver refused the program.\n") + log);
            return 0;
        }
        glAttachShader(program, shader);
        glDeleteShader(shader);
    }
    glLinkProgram(program);
    GLint ok = 0;
    glGetProgramiv(program, LINK_STATUS, &ok);
    if (!ok) { GiveUp("your graphics driver refused the program."); return 0; }
    return program;
}

void Smooth(GLenum target, GLint small_, GLint large, GLint wrap) {
    gl.glTexParameteri(target, GL_TEXTURE_MIN_FILTER, small_);
    gl.glTexParameteri(target, GL_TEXTURE_MAG_FILTER, large);
    gl.glTexParameteri(target, GL_TEXTURE_WRAP_S, wrap);
    gl.glTexParameteri(target, GL_TEXTURE_WRAP_T, wrap);
}

void Start() {
    // A new context (first run, or the video settings changed) has none of our things in it.
    g_ready = g_mapReady = false;
    g_width = g_height = 0;
    g_mapName.clear();
    if (!FindFunctions()) return GiveUp("it needs a graphics card with OpenGL 4.3.");
    if (!(g_trace = Compile(kTraceShader)) || !(g_blend = Compile(kBlendShader))) return;
    glGenVertexArrays(1, &g_vertexArray);
    glGenBuffers(3, g_buffers);
    gl.glGenTextures(2, g_mapTextures);
    glGenFramebuffers(1, &g_depthFb);
    glGenFramebuffers(1, &g_traceFb);
    gl.glGenTextures(1, &g_depth);
    gl.glGenTextures(3, g_targets);
    g_ready = true;
}

void LoadMap(const std::string &name) {
    g_mapName = name;
    std::string error;
    const auto load = [](const std::string &path, std::vector<uint8_t> &out) {
        int length = 0;
        auto *data = reinterpret_cast<uint8_t *>(g_engine->COM_LoadFile(const_cast<char *>(path.c_str()), 5, &length));
        if (!data) return false;
        out.assign(data, data + length);
        g_engine->COM_FreeFile(data);
        return true;
    };
    g_mapReady = g_map.Load(name, load, error);
    if (!g_mapReady) return Say("No ray tracing on this map: " + error);

    const auto fill = [](int i, const void *data, size_t size) { glBindBuffer(STORAGE, g_buffers[i]); glBufferData(STORAGE, static_cast<ptrdiff_t>(size), data, STATIC_DRAW); };
    fill(0, g_map.nodes.data(), g_map.nodes.size() * sizeof(rt::Node));
    fill(1, g_map.triangles.data(), g_map.triangles.size() * sizeof(rt::Triangle));
    fill(2, g_map.faces.data(), g_map.faces.size() * sizeof(rt::Face));
    glBindBuffer(STORAGE, 0);

    gl.glBindTexture(TEXTURE_2D_ARRAY, g_mapTextures[0]);
    glTexImage3D(TEXTURE_2D_ARRAY, 0, GL_RGBA8, rt::Map::kTextureSize, rt::Map::kTextureSize, g_map.textureCount, 0, GL_RGBA, GL_UNSIGNED_BYTE, g_map.textures.data());
    Smooth(TEXTURE_2D_ARRAY, GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_REPEAT);
    glGenerateMipmap(TEXTURE_2D_ARRAY);
    gl.glBindTexture(GL_TEXTURE_2D, g_mapTextures[1]);
    gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, rt::Map::kLightWidth, g_map.lightHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, g_map.light.data());
    Smooth(GL_TEXTURE_2D, GL_LINEAR, GL_LINEAR, CLAMP_EDGE);
    if (gl.glGetError() != GL_NO_ERROR) { g_mapReady = false; return Say("No ray tracing on this map: the graphics card ran out of room."); }
    Say("Ray tracing ready: " + std::to_string(g_map.triangles.size()) + " triangles" + (g_map.hasSun ? "" : ", no sun on this map") + ".");
    g_map.textures = {}; g_map.light = {};   // the graphics card has them now
}

void MakeDepth() {
    gl.glBindTexture(GL_TEXTURE_2D, g_depth);
    if (g_plainDepth) gl.glTexImage2D(GL_TEXTURE_2D, 0, DEPTH24, g_width, g_height, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    else gl.glTexImage2D(GL_TEXTURE_2D, 0, DEPTH24_STENCIL8, g_width, g_height, 0, DEPTH_STENCIL, UINT_24_8, nullptr);
    Smooth(GL_TEXTURE_2D, GL_NEAREST, GL_NEAREST, CLAMP_EDGE);
    gl.glTexParameteri(GL_TEXTURE_2D, COMPARE_MODE, GL_NONE);
    glBindFramebuffer(DRAW_FB, g_depthFb);
    glFramebufferTexture2D(DRAW_FB, DEPTH_STENCIL_AT, GL_TEXTURE_2D, 0, 0);
    glFramebufferTexture2D(DRAW_FB, g_plainDepth ? DEPTH_AT : DEPTH_STENCIL_AT, GL_TEXTURE_2D, g_depth, 0);
    const GLenum none = GL_NONE;
    glDrawBuffers(1, &none);
}

void Resize(int width, int height, int scale) {
    if (width != g_width || height != g_height) { g_width = width; g_height = height; g_traceWidth = 0; MakeDepth(); }
    const int w = (width + scale - 1) / scale, h = (height + scale - 1) / scale;
    if (w == g_traceWidth && h == g_traceHeight) return;
    g_traceWidth = w; g_traceHeight = h;
    glBindFramebuffer(DRAW_FB, g_traceFb);
    for (int i = 0; i < 3; i++) {
        gl.glBindTexture(GL_TEXTURE_2D, g_targets[i]);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, i == 1 ? RGBA32F : RGBA16F, w, h, 0, GL_RGBA, GL_FLOAT, nullptr);
        Smooth(GL_TEXTURE_2D, GL_NEAREST, GL_NEAREST, CLAMP_EDGE);
        glFramebufferTexture2D(DRAW_FB, COLOR0 + i, GL_TEXTURE_2D, g_targets[i], 0);
    }
    const GLenum all[] = {COLOR0, COLOR0 + 1, COLOR0 + 2};
    glDrawBuffers(3, all);
    if (glCheckFramebufferStatus(DRAW_FB) != COMPLETE) GiveUp("the graphics card could not make the pictures it needs.");
}

// Copies the game's depth, also when it uses anti-aliasing. Its exact format is only known by trying.
bool CopyDepth(const GLint *view) {
    for (int attempt = 0; attempt < 2; attempt++) {
        while (gl.glGetError() != GL_NO_ERROR) {}
        glBindFramebuffer(DRAW_FB, g_depthFb);
        glBlitFramebuffer(view[0], view[1], view[0] + view[2], view[1] + view[3], 0, 0, view[2], view[3], GL_DEPTH_BUFFER_BIT, GL_NEAREST);
        if (gl.glGetError() == GL_NO_ERROR) return true;
        g_plainDepth = !g_plainDepth;
        MakeDepth();
    }
    return false;
}

void Multiply(const float *a, const float *b, double *out) {
    for (int c = 0; c < 4; c++) for (int r = 0; r < 4; r++) { out[c * 4 + r] = 0; for (int k = 0; k < 4; k++) out[c * 4 + r] += static_cast<double>(a[k * 4 + r]) * b[c * 4 + k]; }
}

bool Invert(const double *m, float *out) {
    double a[4][8]{};
    for (int r = 0; r < 4; r++) { for (int c = 0; c < 4; c++) a[r][c] = m[c * 4 + r]; a[r][4 + r] = 1; }
    for (int i = 0; i < 4; i++) {
        int best = i;
        for (int r = i + 1; r < 4; r++) if (fabs(a[r][i]) > fabs(a[best][i])) best = r;
        if (fabs(a[best][i]) < 1e-12) return false;
        for (int c = 0; c < 8; c++) std::swap(a[i][c], a[best][c]);
        const double d = a[i][i];
        for (double &v : a[i]) v /= d;
        for (int r = 0; r < 4; r++) if (r != i) { const double f = a[r][i]; for (int c = 0; c < 8; c++) a[r][c] -= f * a[i][c]; }
    }
    for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) out[c * 4 + r] = static_cast<float>(a[r][4 + c]);
    return true;
}

void Bind(int unit, GLenum target, GLuint texture) { glActiveTexture(TEXTURE0 + kFirstUnit + unit); gl.glBindTexture(target, texture); glBindSampler(kFirstUnit + unit, 0); }

void DrawPasses(const GLint *view, GLuint target) {
    const int scale = quality.Get() >= 2 ? 1 : 2;
    Resize(view[2], view[3], scale);
    if (g_broken) return;
    if (!CopyDepth(view)) return GiveUp("the game's depth picture could not be read.");

    float projection[16], model[16], range[2], unproject[16], back[16];
    double both[16], alone[16];
    gl.glGetFloatv(GL_PROJECTION_MATRIX, projection);
    gl.glGetFloatv(GL_MODELVIEW_MATRIX, model);
    gl.glGetFloatv(GL_DEPTH_RANGE, range);
    Multiply(projection, model, both);
    for (int i = 0; i < 16; i++) alone[i] = model[i];
    if (range[0] == range[1] || !Invert(both, unproject) || !Invert(alone, back)) return;

    for (GLenum what : {GLenum(GL_DEPTH_TEST), GLenum(GL_CULL_FACE), GLenum(GL_ALPHA_TEST), GLenum(GL_STENCIL_TEST), GLenum(GL_SCISSOR_TEST), GLenum(GL_BLEND), GLenum(GL_FOG), GLenum(SRGB_FB)}) gl.glDisable(what);
    gl.glDepthMask(GL_FALSE);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl.glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glBindVertexArray(g_vertexArray);

    const auto at = [](GLuint program, const char *name) { return glGetUniformLocation(program, name); };
    const auto common = [&](GLuint p) {
        glUseProgram(p);
        glUniform1i(at(p, "depthMap"), kFirstUnit);
        glUniformMatrix4fv(at(p, "unproject"), 1, GL_FALSE, unproject);
        glUniform2f(at(p, "viewSize"), static_cast<float>(view[2]), static_cast<float>(view[3]));
        glUniform2f(at(p, "depthRange"), range[0], range[1]);
        glUniform1f(at(p, "scale"), static_cast<float>(scale));
    };

    common(g_trace);
    Bind(0, GL_TEXTURE_2D, g_depth); Bind(1, TEXTURE_2D_ARRAY, g_mapTextures[0]); Bind(2, GL_TEXTURE_2D, g_mapTextures[1]);
    glUniform1i(at(g_trace, "textures"), kFirstUnit + 1);
    glUniform1i(at(g_trace, "lightMap"), kFirstUnit + 2);
    glUniform3f(at(g_trace, "eye"), back[12], back[13], back[14]);
    glUniform3f(at(g_trace, "toSun"), g_map.toSun.x, g_map.toSun.y, g_map.toSun.z);
    glUniform3f(at(g_trace, "skyTop"), g_map.skyTop.x, g_map.skyTop.y, g_map.skyTop.z);
    glUniform3f(at(g_trace, "skyLow"), g_map.skyLow.x, g_map.skyLow.y, g_map.skyLow.z);
    glUniform1f(at(g_trace, "shade"), g_map.shade);
    glUniform1f(at(g_trace, "shadows"), g_map.hasSun ? shadows.Get() : 0);
    glUniform1f(at(g_trace, "corners"), corners.Get());
    glUniform1f(at(g_trace, "reflections"), reflections.Get());
    for (int i = 0; i < 3; i++) glBindBufferBase(STORAGE, 5 + i, g_buffers[i]);
    glBindFramebuffer(DRAW_FB, g_traceFb);
    gl.glViewport(0, 0, g_traceWidth, g_traceHeight);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    for (int i = 0; i < 3; i++) glBindBufferBase(STORAGE, 5 + i, 0);

    common(g_blend);
    glUniform2f(at(g_blend, "viewStart"), static_cast<float>(view[0]), static_cast<float>(view[1]));
    const char *names[] = {"colorMap", "positionMap", "normalMap"};
    for (int i = 0; i < 3; i++) { Bind(3 + i, GL_TEXTURE_2D, g_targets[i]); glUniform1i(at(g_blend, names[i]), kFirstUnit + 3 + i); }
    glBindFramebuffer(DRAW_FB, target);
    gl.glViewport(view[0], view[1], view[2], view[3]);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    gl.glEnable(GL_BLEND);
    glBlendEquation(FUNC_ADD_);
    glBlendFuncSeparate(GL_ONE, GL_SRC_ALPHA, GL_ZERO, GL_ONE);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
}

void ShowSettings() {
    g_engine->pfnConsolePrint("\nRay tracing. Type rt 1 to switch it on.\n\n");
    for (const Setting *s : kAll) s->Print(g_engine);
    g_engine->pfnConsolePrint("\n  rt_reset             puts everything back to normal\n\n");
}

void ResetSettings() {
    for (const Setting *s : kAll) s->Reset(g_engine);
    g_engine->pfnConsolePrint("Ray tracing back to normal, which is off.\n");
}
}

void raytracing::SetEngine(const cl_enginefunc_t *engine) { g_engine = engine; }

void raytracing::Register() {
    for (Setting *s : kAll) s->Register(g_engine);
    g_engine->pfnAddCommand(const_cast<char *>("rt_help"), ShowSettings);
    g_engine->pfnAddCommand(const_cast<char *>("rt_reset"), ResetSettings);
}

void raytracing::Draw() {
    if (on.Get() < 1) { g_broken = false; return; }   // switching it off and on again retries
    if (g_broken) return;
    if (!GetModuleHandleW(L"opengl32.dll")) return GiveUp("the game is not using OpenGL.");
    const HGLRC context = CurrentContext();
    if (!context) return GiveUp("the game is not using OpenGL.");
    const char *level = g_engine->pfnGetLevelName();
    if (!level || !*level) return;
    if (context != g_context || !g_ready) { g_context = context; Start(); if (g_broken) return; }

    // Remember everything we touch, so the game never notices.
    GLint view[4], readFb, drawFb, program, vertexArray, unit;
    gl.glGetIntegerv(GL_VIEWPORT, view);
    if (view[2] < 16 || view[3] < 16) return;
    gl.glGetIntegerv(READ_BINDING, &readFb);
    gl.glGetIntegerv(DRAW_BINDING, &drawFb);
    gl.glGetIntegerv(PROGRAM, &program);
    gl.glGetIntegerv(VERTEX_ARRAY, &vertexArray);
    gl.glGetIntegerv(ACTIVE_TEXTURE, &unit);
    gl.glPushAttrib(GL_ALL_ATTRIB_BITS);
    gl.glPushClientAttrib(GL_CLIENT_ALL_ATTRIB_BITS);
    const bool srgb = gl.glIsEnabled(SRGB_FB);
    glActiveTexture(TEXTURE0 + kFirstUnit);
    for (GLenum what : {GL_UNPACK_ROW_LENGTH, GL_UNPACK_SKIP_ROWS, GL_UNPACK_SKIP_PIXELS}) gl.glPixelStorei(what, 0);
    gl.glPixelStorei(GL_UNPACK_ALIGNMENT, 4);

    if (g_mapName != level) LoadMap(level);
    if (g_mapReady) {
        glBindFramebuffer(READ_FB, drawFb);
        DrawPasses(view, drawFb);
    }

    glUseProgram(program);
    glBindVertexArray(vertexArray);
    for (int i = 0; i < 6; i++) { Bind(i, GL_TEXTURE_2D, 0); gl.glBindTexture(TEXTURE_2D_ARRAY, 0); }
    glBindFramebuffer(READ_FB, readFb);
    glBindFramebuffer(DRAW_FB, drawFb);
    gl.glPopClientAttrib();
    gl.glPopAttrib();
    if (srgb) gl.glEnable(SRGB_FB);
    glActiveTexture(unit);
    while (gl.glGetError() != GL_NO_ERROR) {}
}
