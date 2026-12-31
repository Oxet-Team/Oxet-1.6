#include "weapon_model.h"
#include "sdk.h"
#include "studio.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#undef clamp   // the SDK has a macro with this name

namespace {
using namespace weapon_model;

// One of a bone's six numbers in the first frame of an animation.
float FirstFrame(const Model &w, const mstudiobone_t &bone, int animation, int j) {
    const auto *a = w.At<mstudioanim_t>(animation);
    if (!a || !a->offset[j]) return bone.value[j];
    const auto *v = w.At<mstudioanimvalue_t>(animation + a->offset[j], 2);
    return v && v->num.valid ? bone.value[j] + v[1].value * bone.scale[j] : bone.value[j];
}

}

bool weapon_model::Read(const Loader &load, const std::string &path, Model &w, bool shapeOnly) {
    if (!load(path, w.file)) return false;
    const auto *head = w.At<studiohdr_t>(0);
    if (!head || head->id != 0x54534449 || head->version != 10 || head->numbones < 1 || head->numbones > MAXSTUDIOBONES) return false;
    const auto *bones = w.At<mstudiobone_t>(head->boneindex, head->numbones);
    const auto *idle = w.At<mstudioseqdesc_t>(head->seqindex);
    const auto *textures = w.At<mstudiotexture_t>(head->textureindex, head->numtextures);
    const auto *refs = w.At<short>(head->skinindex, head->numskinref);
    if (!bones || !idle || idle->seqgroup || (!shapeOnly && (!textures || !refs))) return false;

    float place[MAXSTUDIOBONES][3][4];
    for (int i = 0; i < head->numbones; i++) {
        if (bones[i].parent >= i) return false;
        float v[6];
        for (int j = 0; j < 6; j++) v[j] = FirstFrame(w, bones[i], idle->animindex + i * static_cast<int>(sizeof(mstudioanim_t)), j);
        const float sr = sinf(v[3]), cr = cosf(v[3]), sp = sinf(v[4]), cp = cosf(v[4]), sy = sinf(v[5]), cy = cosf(v[5]);
        const float m[3][4] = {{cp * cy, sr * sp * cy - cr * sy, cr * sp * cy + sr * sy, v[0]}, {cp * sy, sr * sp * sy + cr * cy, cr * sp * sy - sr * cy, v[1]}, {-sp, sr * cp, cr * cp, v[2]}};
        if (bones[i].parent < 0) { memcpy(place[i], m, sizeof m); continue; }
        const auto &p = place[bones[i].parent];
        for (int r = 0; r < 3; r++) for (int c = 0; c < 4; c++) place[i][r][c] = p[r][0] * m[0][c] + p[r][1] * m[1][c] + p[r][2] * m[2][c] + (c == 3 ? p[r][3] : 0);
    }
    for (int i = 0; !shapeOnly && i < head->numtextures; i++) {
        const auto &t = textures[i];
        Skin s;
        if (t.width > 0 && t.height > 0 && t.width <= 1024 && t.height <= 1024) s.pixels = w.At<uint8_t>(t.index, t.width * t.height + 768);
        if (s.pixels) { s.width = t.width; s.height = t.height; s.colours = s.pixels + t.width * t.height; s.holes = (t.flags & 0x40) != 0; }
        w.skins.push_back(s);
    }
    const auto *parts = w.At<mstudiobodyparts_t>(head->bodypartindex, head->numbodyparts);
    if (!parts) return false;
    for (int b = 0; b < head->numbodyparts; b++) {
        const auto *model = w.At<mstudiomodel_t>(parts[b].modelindex);
        if (!model) return false;
        const auto *points = w.At<vec3_t>(model->vertindex, model->numverts), *normals = w.At<vec3_t>(model->normindex, model->numnorms);
        const auto *pointBones = w.At<uint8_t>(model->vertinfoindex, model->numverts), *normalBones = w.At<uint8_t>(model->norminfoindex, model->numnorms);
        const auto *meshes = w.At<mstudiomesh_t>(model->meshindex, model->nummesh);
        if (!points || !normals || !pointBones || !normalBones || !meshes) return false;
        for (int k = 0; k < model->nummesh; k++) {
            int skin = -1;
            if (!shapeOnly) {
                if (meshes[k].skinref < 0 || meshes[k].skinref >= head->numskinref) return false;
                skin = refs[meshes[k].skinref];
                if (skin < 0 || skin >= head->numtextures || !w.skins[skin].pixels) return false;
            }
            int at = meshes[k].triindex;
            for (;;) {
                const short *start = w.At<short>(at);
                if (!start) return false;
                const int count = abs(*start);
                if (!count) break;
                const bool fan = *start < 0;
                const short *t = w.At<short>(at + 2, count * 4);
                if (!t) return false;
                at += 2 + count * 8;
                std::vector<Corner> run;
                for (int i = 0; i < count; i++, t += 4) {
                    if (t[0] < 0 || t[0] >= model->numverts || t[1] < 0 || t[1] >= model->numnorms || pointBones[t[0]] >= head->numbones || normalBones[t[1]] >= head->numbones) return false;
                    const auto &m = place[pointBones[t[0]]], &nm = place[normalBones[t[1]]];
                    const float *p = points[t[0]], *n = normals[t[1]];
                    Corner c{};
                    float facing[3];
                    for (int r = 0; r < 3; r++) { c.at[r] = m[r][0] * p[0] + m[r][1] * p[1] + m[r][2] * p[2] + m[r][3]; facing[r] = nm[r][0] * n[0] + nm[r][1] * n[1] + nm[r][2] * n[2]; }
                    c.light = std::clamp(.75f + .35f * facing[2] - .15f * facing[0], .35f, 1.15f);   // light from above
                    c.s = t[2]; c.t = t[3];
                    run.push_back(c);
                }
                for (int i = 2; i < count; i++) w.triangles.push_back({{fan ? run[0] : run[i & 1 ? i - 1 : i - 2], fan ? run[i - 1] : run[i & 1 ? i - 2 : i - 1], run[i]}, skin});
            }
        }
    }
    return !w.triangles.empty();
}
