// Poses a real player model the way the game does, lets Oxet change it, and saves what first person would look like.
//   body_view <player.mdl> <aim sequence> <leg sequence> <frame> <look down> <crouching 0/1> <output.ppm> [setting=value ...]
#include "body.h"
#include "original.h"
#include "studio.h"

#include <GL/gl.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace original {   // body.cpp only needs this one from the real loader
int (*IsThirdPerson)() = nullptr;
}

namespace {
constexpr int W = 1680, H = 1050;
constexpr float kRad = 3.14159265f / 180;
std::vector<byte> g_file;
studiohdr_t *g_head;
float g_bones[MAXSTUDIOBONES][3][4];
std::map<std::string, cvar_t> g_vars;
cl_entity_t g_me;
model_s g_model;
engine_studio_api_t *g_api;
std::vector<GLuint> g_skins;
std::string g_aim, g_legs;
int g_frame, g_added, g_seenWeapon = -1; float g_seenPitch = -1;

template <class T> T *At(int offset) { return reinterpret_cast<T *>(g_file.data() + offset); }

float Channel(const mstudiobone_t &b, const mstudioanim_t *a, int j, int frame) {
    if (!a->offset[j]) return b.value[j];
    const auto *v = reinterpret_cast<const mstudioanimvalue_t *>(reinterpret_cast<const byte *>(a) + a->offset[j]);
    while (v->num.total <= frame) { frame -= v->num.total; v += v->num.valid + 1; }
    return b.value[j] + v[v->num.valid > frame ? frame + 1 : v->num.valid].value * b.scale[j];
}

const mstudioseqdesc_t &Sequence(const std::string &name) {
    for (int i = 0; i < g_head->numseq; i++) if (At<mstudioseqdesc_t>(g_head->seqindex)[i].label == name) return At<mstudioseqdesc_t>(g_head->seqindex)[i];
    printf("no sequence %s\n", name.c_str()); exit(2);
}

void Pose() {
    const auto *info = At<mstudiobone_t>(g_head->boneindex);
    const auto &aim = Sequence(g_aim), &legs = Sequence(g_legs);
    bool low = true;
    for (int i = 0; i < g_head->numbones; i++) {
        // Legs come from the walking animation, everything above the pelvis from the aiming one.
        if (!strcmp(info[i].name, "Bip01 Spine")) low = false;
        else if (info[i].parent >= 0 && !strcmp(info[info[i].parent].name, "Bip01 Pelvis")) low = true;
        const auto &seq = low ? legs : aim;
        const auto *anim = At<mstudioanim_t>(seq.animindex) + (seq.numblends / 2) * g_head->numbones + i;
        float v[6]; for (int j = 0; j < 6; j++) v[j] = Channel(info[i], anim, j, g_frame % seq.numframes);
        if (i == 0) v[0] = v[1] = 0;
        const float sr = sinf(v[3]), cr = cosf(v[3]), sp = sinf(v[4]), cp = cosf(v[4]), sy = sinf(v[5]), cy = cosf(v[5]);
        const float m[3][4] = {{cp * cy, sr * sp * cy - cr * sy, cr * sp * cy + sr * sy, v[0]}, {cp * sy, sr * sp * sy + cr * cy, cr * sp * sy - sr * cy, v[1]}, {-sp, sr * cp, cr * cp, v[2]}};
        if (info[i].parent < 0) { memcpy(g_bones[i], m, sizeof m); for (int r = 0; r < 3; r++) g_bones[i][r][3] += g_me.origin[r]; continue; }
        const auto &p = g_bones[info[i].parent];
        for (int r = 0; r < 3; r++) for (int c = 0; c < 4; c++) g_bones[i][r][c] = p[r][0] * m[0][c] + p[r][1] * m[1][c] + p[r][2] * m[2][c] + (c == 3 ? p[r][3] : 0);
    }
}

void Mesh() {
    for (int b = 0; b < g_head->numbodyparts; b++) {
        const auto &part = At<mstudiobodyparts_t>(g_head->bodypartindex)[b];
        const auto &model = *At<mstudiomodel_t>(part.modelindex);
        const byte *vb = At<byte>(model.vertinfoindex), *nb = At<byte>(model.norminfoindex);
        const auto *v = At<vec3_t>(model.vertindex); const auto *n = At<vec3_t>(model.normindex);
        for (int k = 0; k < model.nummesh; k++) {
            const auto &mesh = At<mstudiomesh_t>(model.meshindex)[k];
            const int skin = At<short>(g_head->skinindex)[mesh.skinref]; const auto &tex = At<mstudiotexture_t>(g_head->textureindex)[skin];
            glBindTexture(GL_TEXTURE_2D, g_skins[skin]);
            for (const short *t = At<short>(mesh.triindex); int count = *t++;) {
                glBegin(count < 0 ? GL_TRIANGLE_FAN : GL_TRIANGLE_STRIP);
                for (int i = abs(count); i--; t += 4) {
                    const auto &m = g_bones[vb[t[0]]], &nm = g_bones[nb[t[1]]]; const float *p = v[t[0]], *q = n[t[1]];
                    const float up = nm[2][0] * q[0] + nm[2][1] * q[1] + nm[2][2] * q[2], side = nm[0][0] * q[0] + nm[0][1] * q[1] + nm[0][2] * q[2];
                    const float light = .65f + .25f * up + .1f * side; glColor3f(light, light, light);
                    glTexCoord2f(static_cast<float>(t[2]) / tex.width, static_cast<float>(t[3]) / tex.height);
                    glVertex3f(m[0][0] * p[0] + m[0][1] * p[1] + m[0][2] * p[2] + m[0][3], m[1][0] * p[0] + m[1][1] * p[1] + m[1][2] * p[2] + m[1][3], m[2][0] * p[0] + m[2][1] * p[1] + m[2][2] * p[2] + m[2][3]);
                }
                glEnd();
            }
        }
    }
}

int FakeDrawPlayer(int, entity_state_s *state) {   // the parts of Valve's StudioDrawPlayer that matter here, in its order
    g_seenWeapon = state->weaponmodel; g_seenPitch = g_me.angles[0];
    g_api->StudioSetHeader(g_head); Pose(); 
    if (g_vars.count("print")) for (int i = 0; i < g_head->numbones; i++) if (const char *n = At<mstudiobone_t>(g_head->boneindex)[i].name; strstr(n, "Spine") || strstr(n, "Pelvis") || strstr(n, "Neck") || strstr(n, "Clav") || strstr(n, "UpperArm") || strstr(n, "Thigh") || strstr(n, "Foot")) printf("  %-18s forward %5.1f left %5.1f up %5.1f\n", n, g_bones[i][0][3] - g_me.origin[0], g_bones[i][1][3], g_bones[i][2][3]);
    g_api->SetupRenderer(0); Mesh();
    g_me.angles[1] = 77;   // the real one leaves its own angles behind
    return 1;
}
}

int main(int argc, char **argv) {
    if (argc < 8) { puts("body_view <player.mdl> <aim sequence> <leg sequence> <frame> <look down> <crouching 0/1> <output.ppm> [setting=value ...]"); return 2; }
    FILE *f = fopen(argv[1], "rb"); if (!f) { puts("no such model"); return 2; }
    fseek(f, 0, SEEK_END); g_file.resize(ftell(f)); rewind(f); fread(g_file.data(), 1, g_file.size(), f); fclose(f);
    g_head = At<studiohdr_t>(0); g_aim = argv[2]; g_legs = argv[3]; g_frame = atoi(argv[4]);
    const float pitch = static_cast<float>(atof(argv[5])); const bool crouch = atoi(argv[6]) != 0;

    HWND w = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, W, H, nullptr, nullptr, nullptr, nullptr); HDC dc = GetDC(w);
    PIXELFORMATDESCRIPTOR pf{sizeof pf, 1, PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER, PFD_TYPE_RGBA, 24}; pf.cDepthBits = 24;
    SetPixelFormat(dc, ChoosePixelFormat(dc, &pf), &pf); wglMakeCurrent(dc, wglCreateContext(dc));
    const auto gen = reinterpret_cast<void(APIENTRY *)(GLsizei, GLuint *)>(wglGetProcAddress("glGenFramebuffers")), genR = reinterpret_cast<void(APIENTRY *)(GLsizei, GLuint *)>(wglGetProcAddress("glGenRenderbuffers"));
    const auto bind = reinterpret_cast<void(APIENTRY *)(GLenum, GLuint)>(wglGetProcAddress("glBindFramebuffer")), bindR = reinterpret_cast<void(APIENTRY *)(GLenum, GLuint)>(wglGetProcAddress("glBindRenderbuffer"));
    const auto store = reinterpret_cast<void(APIENTRY *)(GLenum, GLenum, GLsizei, GLsizei)>(wglGetProcAddress("glRenderbufferStorage")); const auto attach = reinterpret_cast<void(APIENTRY *)(GLenum, GLenum, GLenum, GLuint)>(wglGetProcAddress("glFramebufferRenderbuffer"));
    GLuint fb, rb[2]; gen(1, &fb); bind(0x8D40, fb); genR(2, rb);
    bindR(0x8D41, rb[0]); store(0x8D41, GL_RGBA8, W, H); attach(0x8D40, 0x8CE0, 0x8D41, rb[0]); bindR(0x8D41, rb[1]); store(0x8D41, 0x81A6, W, H); attach(0x8D40, 0x8D00, 0x8D41, rb[1]);
    for (int i = 0; i < g_head->numtextures; i++) {
        const auto &t = At<mstudiotexture_t>(g_head->textureindex)[i]; const byte *px = At<byte>(t.index), *pal = px + t.width * t.height;
        std::vector<byte> rgb; for (int k = 0; k < t.width * t.height; k++) for (int c = 0; c < 3; c++) rgb.push_back(static_cast<byte>(255 * powf(pal[px[k] * 3 + c] / 255.f, .8f)));
        GLuint name; glGenTextures(1, &name); g_skins.push_back(name); glBindTexture(GL_TEXTURE_2D, name); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, t.width, t.height, 0, GL_RGB, GL_UNSIGNED_BYTE, rgb.data()); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    }

    static cl_enginefunc_t engine{};
    engine.pfnRegisterVariable = [](char *name, char *value, int) { cvar_t &c = g_vars[name]; c.name = name; c.value = static_cast<float>(atof(value)); return &c; };
    engine.pfnAddCommand = [](char *, void (*)()) { return 1; }; engine.GetLocalPlayer = [] { return &g_me; };
    engine.CL_CreateVisibleEntity = [](int, cl_entity_s *) { return ++g_added; };
    body::SetEngine(&engine); body::Register(); g_vars["firstperson_body"].value = 1;
    for (int i = 8; i < argc; i++) if (char *eq = strchr(argv[i], '=')) g_vars[std::string(argv[i], eq)].value = static_cast<float>(atof(eq + 1));

    static engine_studio_api_t real{};
    real.GetCurrentEntity = [] { return &g_me; }; real.IsHardware = [] { return 1; }; real.StudioSetHeader = [](void *) {}; real.SetupRenderer = [](int) {};
    real.StudioGetBoneTransform = [] { return reinterpret_cast<float ****>(g_bones); };
    g_api = body::WrapStudio(&real);
    static r_studio_interface_t studio{1, nullptr, FakeDrawPlayer}; r_studio_interface_t *draw = &studio; body::HookStudio(&draw);

    const float eye = crouch ? 12.f : 17.f, floor_ = crouch ? -18.f : -36.f;
    g_me.player = 1; g_me.model = &g_model; g_me.angles[0] = -pitch / 3; g_me.origin[0] = 5;   // the drawn player lags a little behind the camera
    ref_params_t view{}; view.health = 100; view.cl_viewangles[0] = pitch; view.viewheight[2] = eye; body::CalcRefdef(&view);
    body::CreateEntities();

    glViewport(0, 0, W, H); glClearColor(.55f, .7f, .85f, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); glEnable(GL_DEPTH_TEST);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glFrustum(-4, 4, -4.0 * H / W, 4.0 * H / W, 4, 4096);   // the game's own near distance
    glMatrixMode(GL_MODELVIEW); glLoadIdentity(); glRotatef(-90, 1, 0, 0); glRotatef(90, 0, 0, 1); glRotatef(-pitch, 0, 1, 0); glTranslatef(0, 0, -eye);
    glBegin(GL_QUADS); for (int x = -12; x < 40; x++) for (int y = -20; y < 20; y++) { const float c = (x + y) & 1 ? .62f : .55f; glColor3f(c, c * .9f, c * .7f); for (int k = 0; k < 4; k++) glVertex3f((x + (k == 1 || k == 2)) * 16.f, (y + (k > 1)) * 16.f, floor_); } glEnd();
    glEnable(GL_TEXTURE_2D);
    entity_state_t state{}; state.weaponmodel = 9; draw->StudioDrawPlayer(3, &state);
    printf("asked to draw: %d; gun hidden: %s; upright: %s; angles put back: %s; caller's state untouched: %s\n", g_added, g_seenWeapon ? "NO" : "yes", g_seenPitch ? "NO" : "yes", g_me.angles[1] == 0 && g_me.angles[0] == -pitch / 3 ? "yes" : "NO", state.weaponmodel == 9 ? "yes" : "NO");
    view.health = 0; body::CalcRefdef(&view); g_added = 0; body::CreateEntities(); printf("drawn when dead: %d\n", g_added);

    std::vector<byte> out(W * H * 3); glPixelStorei(GL_PACK_ALIGNMENT, 1); glReadPixels(0, 0, W, H, GL_RGB, GL_UNSIGNED_BYTE, out.data());
    f = fopen(argv[7], "wb"); fprintf(f, "P6 %d %d 255\n", W, H); for (int y = H - 1; y >= 0; y--) fwrite(&out[y * W * 3], 1, W * 3, f); fclose(f);
    return 0;
}
