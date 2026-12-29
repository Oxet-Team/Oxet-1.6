#include "viewmodel.h"
#include "original.h"

#include <GL/gl.h>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {
constexpr float kPi = 3.14159265f;
constexpr float kNormalFov = 90.f;   // what the game draws the viewmodel with

const cl_enginefunc_t *g_engine;
const engine_studio_api_t *g_studio;

struct Setting {
    const char *name, *standard;
    float low, high;
    const char *help;
    cvar_t *cvar;

    float Get() const {
        const float v = cvar ? cvar->value : static_cast<float>(atof(standard));
        return v >= low ? (v <= high ? v : high) : low;   // written so that "nan" ends up at low
    }
};

Setting offsetX{"viewmodel_offset_x", "0", -10, 10, "right (+) or left (-)"};
Setting offsetY{"viewmodel_offset_y", "0", -10, 10, "forward (+) or back (-)"};
Setting offsetZ{"viewmodel_offset_z", "0", -10, 10, "up (+) or down (-)"};
Setting fov{"viewmodel_fov", "90", 54, 120, "size: a lower number makes it bigger. The world does not change"};
Setting bob{"viewmodel_bob", "1", 0, 2, "movement when walking: 0 is still, 1 is normal"};
Setting sway{"viewmodel_sway", "0", 0, 2, "how far it trails when you turn: 0 is off"};
Setting *const kAll[] = {&offsetX, &offsetY, &offsetZ, &fov, &bob, &sway};

// Where the game put the viewmodel, and where we moved it to.
float g_base[3], g_moved[3];
bool g_isMoved;

// The camera as last drawn. The muzzle flash needs it.
float g_eye[3], g_forward[3], g_right[3], g_up[3];

float g_lag[2], g_lastAngles[2], g_lastTime = -1;

void Copy(const float *from, float *to) { memcpy(to, from, sizeof(float) * 3); }
float Dot(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
float Limit(float v, float most) { return v > most ? most : v < -most ? -most : v; }
float Turn(float degrees) { return std::remainder(degrees, 360.f); }

void Axes(const float *angles, float *forward, float *right, float *up) {
    const float p = angles[0] * kPi / 180, y = angles[1] * kPi / 180, r = angles[2] * kPi / 180;
    const float sp = sinf(p), cp = cosf(p), sy = sinf(y), cy = cosf(y), sr = sinf(r), cr = cosf(r);
    forward[0] = cp * cy; forward[1] = cp * sy; forward[2] = -sp;
    right[0] = -sr * sp * cy + cr * sy; right[1] = -sr * sp * sy - cr * cy; right[2] = -sr * cp;
    up[0] = cr * sp * cy + sr * sy; up[1] = cr * sp * sy - sr * cy; up[2] = cr * cp;
}

// The game keeps the position in three places and draws from any of them.
void Place(cl_entity_t *view, const float *origin) {
    Copy(origin, view->origin);
    Copy(origin, view->curstate.origin);
    Copy(origin, view->latched.prevorigin);
}

// How much bigger or smaller than normal the viewmodel is drawn.
float Zoom() { return fov.Get() == kNormalFov ? 1.f : tanf(kNormalFov * kPi / 360) / tanf(fov.Get() * kPi / 360); }

void UpdateSway(const ref_params_t *params) {
    const float dt = params->time - g_lastTime;
    if (dt == 0) return;   // the same frame drawn again
    const float pitch = Turn(params->cl_viewangles[0] - g_lastAngles[0]), yaw = Turn(params->cl_viewangles[1] - g_lastAngles[1]);
    if (g_lastTime < 0 || dt < 0 || dt > .25f) g_lag[0] = g_lag[1] = 0;   // new map, respawn or a long pause
    else {
        const float keep = expf(-dt * 12);
        g_lag[0] = Limit((g_lag[0] - pitch) * keep, 10);
        g_lag[1] = Limit((g_lag[1] - yaw) * keep, 10);
    }
    g_lastAngles[0] = params->cl_viewangles[0];
    g_lastAngles[1] = params->cl_viewangles[1];
    g_lastTime = params->time;
}

// ---------- size: draw only the viewmodel through a different lens ----------
struct Gl {
    decltype(&glGetFloatv) getFloat;
    decltype(&glGetIntegerv) getInt;
    decltype(&glLoadMatrixf) load;
    decltype(&glMatrixMode) mode;
    bool ok;
} g_gl;

void FindGl() {
    // Only if the game already uses OpenGL. In software mode the size setting does nothing.
    HMODULE dll = GetModuleHandleW(L"opengl32.dll");
    if (!dll) return;
    g_gl.getFloat = reinterpret_cast<decltype(g_gl.getFloat)>(GetProcAddress(dll, "glGetFloatv"));
    g_gl.getInt = reinterpret_cast<decltype(g_gl.getInt)>(GetProcAddress(dll, "glGetIntegerv"));
    g_gl.load = reinterpret_cast<decltype(g_gl.load)>(GetProcAddress(dll, "glLoadMatrixf"));
    g_gl.mode = reinterpret_cast<decltype(g_gl.mode)>(GetProcAddress(dll, "glMatrixMode"));
    g_gl.ok = g_gl.getFloat && g_gl.getInt && g_gl.load && g_gl.mode;
}

r_studio_interface_t g_hooked;
int (*g_drawModel)(int);

int DrawModel(int flags) {
    const float zoom = Zoom();
    if (!(flags & STUDIO_RENDER) || zoom == 1 || !g_gl.ok || g_studio->GetCurrentEntity() != g_engine->GetViewModel())
        return g_drawModel(flags);

    float normal[16], scaled[16];
    GLint mode = GL_MODELVIEW;
    g_gl.getInt(GL_MATRIX_MODE, &mode);
    g_gl.getFloat(GL_PROJECTION_MATRIX, normal);
    memcpy(scaled, normal, sizeof scaled);
    for (int i = 0; i < 16; i += 4) { scaled[i] *= zoom; scaled[i + 1] *= zoom; }
    g_gl.mode(GL_PROJECTION); g_gl.load(scaled); g_gl.mode(mode);
    const int result = g_drawModel(flags);
    g_gl.mode(GL_PROJECTION); g_gl.load(normal); g_gl.mode(mode);
    return result;
}

// ---------- console ----------
void ShowSettings() {
    char line[256];
    g_engine->pfnConsolePrint("\nViewmodel position. Type a name and a number, for example: viewmodel_offset_x 2\n\n");
    for (const Setting *s : kAll) {
        snprintf(line, sizeof line, "  %-20s %-6g %s (%g to %g, normal %s)\n", s->name, s->Get(), s->help, s->low, s->high, s->standard);
        g_engine->pfnConsolePrint(line);
    }
    g_engine->pfnConsolePrint("\n  viewmodel_reset      puts everything back to normal\n\n");
}

void ResetSettings() {
    for (const Setting *s : kAll) g_engine->Cvar_SetValue(const_cast<char *>(s->name), static_cast<float>(atof(s->standard)));
    g_engine->pfnConsolePrint("Viewmodel back to normal.\n");
}
}

void viewmodel::SetEngine(const cl_enginefunc_t *engine) { g_engine = engine; }

void viewmodel::Register() {
    // FCVAR_ARCHIVE makes the game save the value in config.cfg by itself.
    for (Setting *s : kAll) s->cvar = g_engine->pfnRegisterVariable(const_cast<char *>(s->name), const_cast<char *>(s->standard), FCVAR_ARCHIVE);
    // Not plain "viewmodel": the engine already has a command with that name.
    g_engine->pfnAddCommand(const_cast<char *>("viewmodel_help"), ShowSettings);
    g_engine->pfnAddCommand(const_cast<char *>("viewmodel_reset"), ResetSettings);
}

void viewmodel::CalcRefdef(ref_params_t *params) {
    cl_entity_t *view = g_engine->GetViewModel();

    // The game leaves the viewmodel alone while paused. Undo our move first, or it would drift further every frame.
    if (view && g_isMoved && !memcmp(view->origin, g_moved, sizeof g_moved)) Place(view, g_base);
    g_isMoved = false;

    // Walking movement: the game works it out from cl_bob, so scale that just while it does.
    cvar_t *gameBob = g_engine->pfnGetCvarPointer("cl_bob");
    const float normalBob = gameBob ? gameBob->value : 0;
    if (gameBob) gameBob->value = normalBob * bob.Get();
    original::CalcRefdef(params);
    if (gameBob) gameBob->value = normalBob;

    if (!view || params->intermission) return;
    Copy(params->vieworg, g_eye);
    Axes(params->viewangles, g_forward, g_right, g_up);

    if (!params->paused) {
        UpdateSway(params);
        if (const float amount = sway.Get() * .4f; amount > 0) {
            view->angles[0] -= g_lag[0] * amount;   // the viewmodel's pitch runs the other way to the camera's
            view->angles[1] += g_lag[1] * amount;
            Copy(view->angles, view->curstate.angles);
            Copy(view->angles, view->latched.prevangles);
        }
    }

    const float x = offsetX.Get(), y = offsetY.Get(), z = offsetZ.Get();
    if (x == 0 && y == 0 && z == 0) return;
    Copy(view->origin, g_base);
    for (int i = 0; i < 3; i++) g_moved[i] = g_base[i] + g_right[i] * x + g_forward[i] * y + g_up[i] * z;
    Place(view, g_moved);
    g_isMoved = true;
}

void viewmodel::StudioEvent(const mstudioevent_s *event, const cl_entity_t *entity) {
    const float zoom = Zoom();
    if (zoom == 1 || !g_gl.ok || entity != g_engine->GetViewModel()) return original::StudioEvent(event, entity);

    // The muzzle flash is drawn at the normal size, so aim it at where the barrel now appears.
    auto *view = const_cast<cl_entity_t *>(entity);
    float saved[4][3];
    memcpy(saved, view->attachment, sizeof saved);
    for (auto &point : view->attachment) {
        const float d[3] = {point[0] - g_eye[0], point[1] - g_eye[1], point[2] - g_eye[2]};
        const float right = Dot(d, g_right) * (zoom - 1), up = Dot(d, g_up) * (zoom - 1);
        for (int i = 0; i < 3; i++) point[i] += g_right[i] * right + g_up[i] * up;
    }
    original::StudioEvent(event, entity);
    memcpy(view->attachment, saved, sizeof saved);
}

void viewmodel::HookStudio(r_studio_interface_t **interface_, const engine_studio_api_t *studio) {
    if (!interface_ || !*interface_ || *interface_ == &g_hooked || !(*interface_)->StudioDrawModel) return;
    g_studio = studio;
    if (studio->IsHardware() == 1) FindGl();
    g_hooked = **interface_;
    g_drawModel = g_hooked.StudioDrawModel;
    g_hooked.StudioDrawModel = DrawModel;
    *interface_ = &g_hooked;
}
