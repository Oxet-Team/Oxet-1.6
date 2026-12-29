#include "body.h"
#include "original.h"
#include "setting.h"

#include "entity_types.h"
#include "studio.h"

#include <cmath>
#include <cstring>

namespace {
const cl_enginefunc_t *g_engine;
engine_studio_api_t g_real, g_wrapped;
r_studio_interface_t g_hooked;
int (*g_drawPlayer)(int, entity_state_s *);

Setting on{"firstperson_body", "0", 0, 1, "your own torso and feet: 1 is on, 0 is off"};
Setting back{"firstperson_body_back", "10", 0, 32, "how far the body sits behind your eyes"};

// From the last time the camera was placed.
float g_origin[3], g_yaw, g_eye;
constexpr float kBelowEyes = 7;   // where the shoulders end
bool g_alive;

const studiohdr_t *g_header;
bool g_drawing, g_moved;

bool Wanted(const cl_entity_t *me) {
    return on.Get() >= 1 && g_alive && me && me->player && me->model && !me->curstate.iuser1 && !(original::IsThirdPerson && original::IsThirdPerson());
}

bool Has(const char *name, const char *part) { return strstr(name, part) != nullptr; }

// Runs after the game has posed the body and before it is drawn. Only the picture changes, not the player.
void MoveBones(const cl_entity_t *me) {
    if (!g_header || g_header->id != 'TSDI' || g_header->numbones < 1 || g_header->numbones > MAXSTUDIOBONES) return;
    auto *bones = reinterpret_cast<float(*)[3][4]>(g_real.StudioGetBoneTransform());
    if (!bones) return;
    const auto *info = reinterpret_cast<const mstudiobone_t *>(reinterpret_cast<const byte *>(g_header) + g_header->boneindex);

    // The game puts your eyes at chest height, so a normal body would be in the way. Stand the torso up straight,
    // lower the shoulders below the eyes, and shrink the head and arms to nothing. The legs stay as they are.
    int pelvis = -1, neck = -1;
    for (int i = 0; i < g_header->numbones; i++) {
        if (pelvis < 0 && Has(info[i].name, "Pelvis")) pelvis = i;
        if (neck < 0 && Has(info[i].name, "Bip01 Neck")) neck = i;
    }
    if (pelvis >= 0 && neck >= 0) {
        const float hips[3] = {bones[pelvis][0][3], bones[pelvis][1][3], bones[pelvis][2][3]};
        const float height = bones[neck][2][3] - hips[2], room = g_eye - g_origin[2] + me->origin[2] - kBelowEyes - hips[2];
        const float squash = height > 1 ? (room < height ? (room > height * .15f ? room / height : .15f) : 1) : 1;
        bool upper[MAXSTUDIOBONES]{};
        for (int i = 0; i < g_header->numbones; i++) {
            const int parent = info[i].parent;
            upper[i] = Has(info[i].name, "Spine") || (parent >= 0 && parent < i && upper[parent]);
            if (!upper[i]) continue;
            for (int r = 0; r < 2; r++) bones[i][r][3] = hips[r] + (bones[i][r][3] - hips[r]) * .15f;
            bones[i][2][3] = hips[2] + (bones[i][2][3] - hips[2]) * squash;
        }
    }
    int joint[MAXSTUDIOBONES];
    for (int i = 0; i < g_header->numbones; i++) {
        const int parent = info[i].parent;
        if (parent >= 0 && parent < i && joint[parent] >= 0) joint[i] = joint[parent];
        else joint[i] = Has(info[i].name, "Neck") || Has(info[i].name, "Head") || Has(info[i].name, "Clavicle") || Has(info[i].name, " Arm") ? i : -1;
        if (joint[i] < 0) continue;
        for (int r = 0; r < 3; r++) { bones[i][r][0] = bones[i][r][1] = bones[i][r][2] = 0; bones[i][r][3] = bones[joint[i]][r][3]; }
    }

    const float yaw = g_yaw * 3.14159265f / 180;
    const float shift[3] = {g_origin[0] - me->origin[0] - cosf(yaw) * back.Get(), g_origin[1] - me->origin[1] - sinf(yaw) * back.Get(), g_origin[2] - me->origin[2]};
    for (int i = 0; i < g_header->numbones; i++) for (int r = 0; r < 3; r++) bones[i][r][3] += shift[r];
}

void SetHeader(void *header) { g_header = static_cast<const studiohdr_t *>(header); g_real.StudioSetHeader(header); }

void SetupRenderer(int mode) {
    if (g_drawing && !g_moved) { g_moved = true; MoveBones(g_real.GetCurrentEntity()); }
    g_real.SetupRenderer(mode);
}

int DrawPlayer(int flags, entity_state_s *state) {
    cl_entity_t *me = g_engine->GetLocalPlayer();
    if (!state || g_real.GetCurrentEntity() != me || !Wanted(me) || g_real.IsHardware() != 1) return g_drawPlayer(flags, state);

    entity_state_t mine = *state;
    mine.weaponmodel = 0;   // the gun in your hands is drawn separately
    float angles[3], before[3];
    memcpy(angles, me->angles, sizeof angles);
    memcpy(before, me->latched.prevangles, sizeof before);
    me->angles[0] = 0;      // stand upright: bending down to look would push the chest into the camera
    g_drawing = true; g_moved = false;
    const int result = g_drawPlayer(flags & ~STUDIO_EVENTS, &mine);
    g_drawing = false;
    memcpy(me->angles, angles, sizeof angles);
    memcpy(me->latched.prevangles, before, sizeof before);
    return result;
}

void ShowSettings() {
    g_engine->pfnConsolePrint("\nYour own body in first person. Type firstperson_body 1 and look down.\n\n");
    on.Print(g_engine); back.Print(g_engine);
    g_engine->pfnConsolePrint("\n");
}
}

void body::SetEngine(const cl_enginefunc_t *engine) { g_engine = engine; }

void body::Register() {
    on.Register(g_engine); back.Register(g_engine);
    g_engine->pfnAddCommand(const_cast<char *>("firstperson_help"), ShowSettings);
}

void body::CalcRefdef(const ref_params_t *p) {
    memcpy(g_origin, p->simorg, sizeof g_origin);
    g_yaw = p->cl_viewangles[1];
    g_eye = p->simorg[2] + p->viewheight[2];
    g_alive = p->health > 0 && !p->spectator && !p->intermission;
}

void body::CreateEntities() {
    cl_entity_t *me = g_engine->GetLocalPlayer();
    if (g_drawPlayer && Wanted(me)) g_engine->CL_CreateVisibleEntity(ET_PLAYER, me);
}

engine_studio_api_t *body::WrapStudio(engine_studio_api_t *studio) {
    if (studio != &g_wrapped) g_real = *studio;
    g_wrapped = g_real;
    g_wrapped.StudioSetHeader = SetHeader;
    g_wrapped.SetupRenderer = SetupRenderer;
    return &g_wrapped;
}

void body::HookStudio(r_studio_interface_t **interface_) {
    if (!interface_ || !*interface_ || *interface_ == &g_hooked || !(*interface_)->StudioDrawPlayer) return;
    g_hooked = **interface_;
    g_drawPlayer = g_hooked.StudioDrawPlayer;
    g_hooked.StudioDrawPlayer = DrawPlayer;
    *interface_ = &g_hooked;
}
