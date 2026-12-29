// Draws a real map in a hidden window, runs Oxet's ray tracing over it and saves pictures from before and after.
//   rt_view <Half-Life folder> <map> <spawn number> <turn> <look down> <output name> [setting=value ...]
#include "raytracing.h"
#include "rt_map.h"

#include <GL/gl.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>

namespace {
std::string g_game, g_level;
std::map<std::string, cvar_t> g_vars;

bool Load(const std::string &path, std::vector<uint8_t> &out) {
    for (const char *mod : {"/cstrike/", "/valve/"}) if (FILE *f = fopen((g_game + mod + path).c_str(), "rb")) {
        fseek(f, 0, SEEK_END); out.resize(ftell(f)); rewind(f);
        const size_t got = fread(out.data(), 1, out.size(), f); fclose(f);
        return got == out.size();
    }
    return false;
}
byte *EngineLoad(char *path, int, int *length) {
    std::vector<uint8_t> data;
    if (!Load(path, data)) return nullptr;
    auto *copy = static_cast<byte *>(malloc(data.size() + 1)); memcpy(copy, data.data(), data.size()); *length = static_cast<int>(data.size());
    return copy;
}
cvar_t *Register(char *name, char *value, int) { cvar_t &c = g_vars[name]; c.name = name; c.value = static_cast<float>(atof(value)); return &c; }

constexpr int W = 1680, H = 1050;
GLuint g_flat; int g_samples; void(APIENTRY *g_bind)(GLenum, GLuint); void(APIENTRY *g_blit)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
void Flatten() { if (g_samples) { GLint fb; glGetIntegerv(0x8CA6, &fb); g_bind(0x8CA9, g_flat); g_blit(0, 0, W, H, 0, 0, W, H, GL_COLOR_BUFFER_BIT, GL_NEAREST); g_blit(0, 0, W, H, 0, 0, W, H, GL_DEPTH_BUFFER_BIT, GL_NEAREST); g_bind(0x8CA9, fb); g_bind(0x8CA8, g_flat); } }
void Unflatten() { if (g_samples) { GLint fb; glGetIntegerv(0x8CA6, &fb); g_bind(0x8CA8, fb); } }
std::vector<uint8_t> Shot() { std::vector<uint8_t> p(W * H * 3); Flatten(); glPixelStorei(GL_PACK_ALIGNMENT, 1); glReadPixels(0, 0, W, H, GL_RGB, GL_UNSIGNED_BYTE, p.data()); Unflatten(); return p; }
void Save(const std::string &name, const std::vector<uint8_t> &p) {
    FILE *f = fopen(name.c_str(), "wb"); fprintf(f, "P6 %d %d 255\n", W, H);
    for (int y = H - 1; y >= 0; y--) fwrite(&p[y * W * 3], 1, W * 3, f);
    fclose(f);
}
}

int main(int argc, char **argv) {
    if (argc < 7) { puts("rt_view <Half-Life folder> <map> <spawn number> <turn> <look down> <output name> [setting=value ...]"); return 2; }
    g_game = argv[1]; g_level = std::string("maps/") + argv[2] + ".bsp";
    rt::Map map; std::string error;
    const DWORD began = GetTickCount();
    if (!map.Load(g_level, Load, error)) { puts(error.c_str()); return 1; }
    printf("%s: %zu triangles, %zu boxes, %d textures (%d missing), light %dx%d, sun %d shade %.2f, sky %.2f %.2f %.2f, %lu ms\n", argv[2], map.triangles.size(), map.nodes.size(),
        map.textureCount, map.texturesMissing, rt::Map::kLightWidth, map.lightHeight, map.hasSun, map.shade, map.skyTop.x, map.skyTop.y, map.skyTop.z, GetTickCount() - began);

    // The tree must give the same answer as trying every triangle.
    std::mt19937 random(1); std::uniform_real_distribution<float> any(-1, 1);
    int wrong = 0, hits = 0; rt::Map flat; flat.triangles = map.triangles; flat.nodes = {{map.nodes[0].low, 0, map.nodes[0].high, static_cast<int>(map.triangles.size())}};
    for (int i = 0; i < 1000; i++) {
        const auto &t = map.triangles[random() % map.triangles.size()]; const auto &n = map.faces[t.face].normal;
        const rt::Vec3 from{t.corner.x + (t.edge1.x + t.edge2.x) / 3 + n.x, t.corner.y + (t.edge1.y + t.edge2.y) / 3 + n.y, t.corner.z + (t.edge1.z + t.edge2.z) / 3 + n.z}, d{any(random), any(random), any(random)};
        const rt::Hit a = map.Trace(from, d, 1e5f), b = flat.Trace(from, d, 1e5f);
        wrong += (a.triangle < 0) != (b.triangle < 0) || fabsf(a.distance - b.distance) > .01f; hits += a.triangle >= 0;
    }
    printf("ray check: %d of 1000 wrong, %d hit something\n", wrong, hits);

    HWND w = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, W, H, nullptr, nullptr, nullptr, nullptr);
    HDC dc = GetDC(w);
    PIXELFORMATDESCRIPTOR pf{sizeof pf, 1, PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER, PFD_TYPE_RGBA, 24}; pf.cDepthBits = 24; pf.cStencilBits = 8;
    SetPixelFormat(dc, ChoosePixelFormat(dc, &pf), &pf);
    wglMakeCurrent(dc, wglCreateContext(dc));
    printf("%s, %s\n", glGetString(GL_RENDERER), glGetString(GL_VERSION));
#define GET(type, name) const auto name = reinterpret_cast<type>(wglGetProcAddress(#name))
    GET(void(APIENTRY *)(GLenum, GLsizei, GLenum, GLsizei, GLsizei), glRenderbufferStorageMultisample);
    for (int i = 7; i < argc; i++) if (!strncmp(argv[i], "samples=", 8)) g_samples = atoi(argv[i] + 8);   // the game's own anti-aliasing
    GET(void(APIENTRY *)(GLsizei, GLuint *), glGenFramebuffers); GET(void(APIENTRY *)(GLenum, GLuint), glBindFramebuffer);
    GET(void(APIENTRY *)(GLsizei, GLuint *), glGenRenderbuffers); GET(void(APIENTRY *)(GLenum, GLuint), glBindRenderbuffer);
    GET(void(APIENTRY *)(GLenum, GLenum, GLsizei, GLsizei), glRenderbufferStorage); GET(void(APIENTRY *)(GLenum, GLenum, GLenum, GLuint), glFramebufferRenderbuffer);
    GET(void(APIENTRY *)(GLenum), glActiveTexture); GET(void(APIENTRY *)(GLenum, GLfloat, GLfloat), glMultiTexCoord2f);
    g_bind = glBindFramebuffer; g_blit = reinterpret_cast<decltype(g_blit)>(wglGetProcAddress("glBlitFramebuffer"));
    const auto make = [&](int samples) {
        GLuint made, rb[2]; glGenFramebuffers(1, &made); glBindFramebuffer(0x8D40, made); glGenRenderbuffers(2, rb);
        glBindRenderbuffer(0x8D41, rb[0]); if (samples) glRenderbufferStorageMultisample(0x8D41, samples, GL_RGBA8, W, H); else glRenderbufferStorage(0x8D41, GL_RGBA8, W, H); glFramebufferRenderbuffer(0x8D40, 0x8CE0, 0x8D41, rb[0]);
        glBindRenderbuffer(0x8D41, rb[1]); if (samples) glRenderbufferStorageMultisample(0x8D41, samples, 0x88F0, W, H); else glRenderbufferStorage(0x8D41, 0x88F0, W, H); glFramebufferRenderbuffer(0x8D40, 0x821A, 0x8D41, rb[1]);
        return made;
    };
    g_flat = make(0); const GLuint fb = make(g_samples);

    std::vector<GLuint> names(map.textureCount); glGenTextures(map.textureCount, names.data());
    const auto upload = [](GLuint name, int width, int height, const uint8_t *data) { glBindTexture(GL_TEXTURE_2D, name); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); };
    for (int i = 0; i < map.textureCount; i++) upload(names[i], 128, 128, &map.textures[static_cast<size_t>(i) * 128 * 128 * 4]);
    GLuint light; glGenTextures(1, &light); glActiveTexture(0x84C1); upload(light, rt::Map::kLightWidth, map.lightHeight, map.light.data()); glActiveTexture(0x84C0);

    std::vector<const rt::Entity *> spawns;
    for (const auto &e : map.entities) if (auto it = e.find("classname"); it != e.end() && (it->second == "info_player_start" || it->second == "info_player_deathmatch")) spawns.push_back(&e);
    if (spawns.empty()) { puts("no spawns"); return 1; }
    const rt::Entity &spawn = *spawns[atoi(argv[3]) % spawns.size()];
    float at[3]{}, angles[3]{}; sscanf(spawn.at("origin").c_str(), "%f %f %f", &at[0], &at[1], &at[2]);
    if (spawn.count("angles")) sscanf(spawn.at("angles").c_str(), "%f %f %f", &angles[0], &angles[1], &angles[2]);
    at[2] += 17;

    glViewport(0, 0, W, H); glClearColor(map.skyTop.x, map.skyTop.y, map.skyTop.z, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glFrustum(-4, 4, -4.0 * H / W, 4.0 * H / W, 4, 8192);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity(); glRotatef(-90, 1, 0, 0); glRotatef(90, 0, 0, 1);
    glRotatef(-static_cast<float>(atof(argv[5])), 0, 1, 0); glRotatef(-(angles[1] + static_cast<float>(atof(argv[4]))), 0, 0, 1); glTranslatef(-at[0], -at[1], -at[2]);
    glEnable(GL_DEPTH_TEST); glEnable(GL_TEXTURE_2D); glActiveTexture(0x84C1); glEnable(GL_TEXTURE_2D); glActiveTexture(0x84C0);
    for (const auto &t : map.triangles) {
        if (t.flags & rt::kSky) continue;
        const rt::Face &f = map.faces[t.face]; glBindTexture(GL_TEXTURE_2D, names[static_cast<int>(f.layer)]); glBegin(GL_TRIANGLES);
        for (int i = 0; i < 3; i++) {
            const float *e = i == 1 ? &t.edge1.x : &t.edge2.x; float p[3]; for (int a = 0; a < 3; a++) p[a] = (&t.corner.x)[a] + (i ? e[a] : 0);
            const float s = p[0] * f.s[0] + p[1] * f.s[1] + p[2] * f.s[2] + f.s[3], v = p[0] * f.t[0] + p[1] * f.t[1] + p[2] * f.t[2] + f.t[3];
            glMultiTexCoord2f(0x84C0, s * f.size[0], v * f.size[1]);
            if (f.light[0] < -1e5f) glMultiTexCoord2f(0x84C1, .5f / rt::Map::kLightWidth, .5f / map.lightHeight);
            else glMultiTexCoord2f(0x84C1, (s / 16 + f.light[0]) / rt::Map::kLightWidth, (v / 16 + f.light[1]) / map.lightHeight);
            glVertex3fv(p);
        }
        glEnd();
    }
    // A stand-in player: a plain blue box 150 units ahead. Ray tracing must leave it exactly as it is.
    const float yaw = (angles[1] + static_cast<float>(atof(argv[4]))) * 3.14159265f / 180, bx = at[0] + cosf(yaw) * 150, by = at[1] + sinf(yaw) * 150, bz = at[2] - 17;
    glActiveTexture(0x84C1); glDisable(GL_TEXTURE_2D); glActiveTexture(0x84C0); glDisable(GL_TEXTURE_2D); glColor3ub(30, 60, 200);
    glBegin(GL_QUADS);
    for (int side = 0; side < 4; side++) for (int k = 0; k < 4; k++) { const float a = (side + (k == 1 || k == 2)) * 1.5707963f + .5f; glVertex3f(bx + cosf(a) * 16, by + sinf(a) * 16, bz + (k > 1 ? 36 : -36)); }
    glEnd(); glColor3f(1, 1, 1); glEnable(GL_TEXTURE_2D);
    const std::string out = argv[6]; const auto before = Shot(); Save(out + "_before.ppm", before);
    std::vector<float> depth(W * H), depthAfter(W * H); Flatten(); glReadPixels(0, 0, W, H, GL_DEPTH_COMPONENT, GL_FLOAT, depth.data()); Unflatten();

    static cl_enginefunc_t engine{};
    engine.pfnRegisterVariable = Register; engine.pfnAddCommand = [](char *, void (*)()) { return 1; };
    engine.pfnConsolePrint = [](const char *t) { printf("console: %s", t); }; engine.pfnGetLevelName = []() -> const char * { return g_level.c_str(); };
    engine.COM_LoadFile = EngineLoad; engine.COM_FreeFile = [](void *p) { free(p); };
    raytracing::SetEngine(&engine); raytracing::Register(); g_vars["rt"].value = 1;
    for (int i = 7; i < argc; i++) if (char *eq = strchr(argv[i], '=')) g_vars[std::string(argv[i], eq)].value = static_cast<float>(atof(eq + 1));

    raytracing::Draw(); const auto after = Shot(); Save(out + "_after.ppm", after);
    GLint state[4]; glGetIntegerv(0x8CA6, &state[0]); glGetIntegerv(0x8B8D, &state[1]); glGetIntegerv(0x84E0, &state[2]); glGetIntegerv(GL_TEXTURE_BINDING_2D, &state[3]);
    printf("game's state put back: %s\n", state[0] == static_cast<int>(fb) && !state[1] && state[2] == 0x84C0 && state[3] && glIsEnabled(GL_DEPTH_TEST) && !glIsEnabled(GL_BLEND) && glGetError() == 0 ? "yes" : "NO");
    Flatten(); glReadPixels(0, 0, W, H, GL_DEPTH_COMPONENT, GL_FLOAT, depthAfter.data()); Unflatten(); printf("depth untouched: %s\n", depth == depthAfter ? "yes" : "NO");
    int box = 0, touched = 0, changed = 0;
    for (int i = 0; i < W * H; i++) { const bool diff = memcmp(&before[i * 3], &after[i * 3], 3) != 0; changed += diff; if (before[i * 3] == 30 && before[i * 3 + 1] == 60 && before[i * 3 + 2] == 200) { box++; touched += diff; } }
    printf("changed %d%% of the picture; player pixels %d, changed %d\n", static_cast<int>(changed * 100ll / (W * H)), box, touched);
    LARGE_INTEGER f, a, b; QueryPerformanceFrequency(&f); glFinish(); QueryPerformanceCounter(&a);
    for (int i = 0; i < 60; i++) { raytracing::Draw(); glFinish(); }
    QueryPerformanceCounter(&b); printf("%.2f ms per frame\n", (b.QuadPart - a.QuadPart) * 1000.0 / f.QuadPart / 60);
    return wrong != 0;
}
