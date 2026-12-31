#include "inspect.h"

#include "studio.h"
#include <cctype>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

// The engine keeps one animation number for the viewmodel. When it draws the weapon it copies that number and the time it
// started into the weapon itself, so the weapon always shows what was drawn last. A shot, a reload or another weapon
// replaces the number at once, and with that the inspect is over. Only the idle animation has to be held back: the game
// starts it a moment after every shot and reload, and it would cut the inspect short.
namespace {
const cl_enginefunc_t *g_engine;
const engine_studio_api_t *g_studio;
void (*g_play)(int, int);
bool g_spectating, g_zoomed;

struct {
    const model_s *model;     // the skin being inspected, or nothing
    int sequence, body;
    bool drawn;               // the engine has shown it at least once
    float asked, started, length;
    float startBefore;        // the start time of the animation from before
    int before;               // what the weapon did until then
    int idle, idleBody;       // the idle animation the game wanted in the meantime, or -1
} g_now;
const model_s *g_lastModel;
int g_lastSequence;           // so a skin with two of them shows them in turn

struct Animation { std::string name; float length; };

// The animations of a weapon model. Asked for again every time, because the engine can move a model in its memory.
std::vector<Animation> Read(model_s *model) {
    std::vector<Animation> list;
    if (!model || model->type != mod_studio || !g_studio || !g_studio->Mod_Extradata) return list;
    const auto *file = static_cast<const studiohdr_t *>(g_studio->Mod_Extradata(model));
    if (!file || file->numseq <= 0 || file->numseq > 1024 || file->seqindex <= 0) return list;
    const auto *s = reinterpret_cast<const mstudioseqdesc_t *>(reinterpret_cast<const byte *>(file) + file->seqindex);
    for (int i = 0; i < file->numseq; i++) {
        std::string name(s[i].label, strnlen(s[i].label, sizeof s[i].label));
        for (char &c : name) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
        list.push_back({name, s[i].fps > 0 && s[i].numframes > 1 ? (s[i].numframes - 1) / s[i].fps : 0});
    }
    return list;
}
bool Has(const std::string &name, const char *part) { return name.find(part) != std::string::npos; }
bool IsInspect(const std::string &name) { return Has(name, "inspect") || Has(name, "look"); }
bool IsIdle(const std::string &name) { return Has(name, "idle") && !IsInspect(name); }
bool NoSilencer(const std::string &name) { return Has(name, "unsil") || Has(name, "detach"); }

// Which one to play. The M4A1 and the USP can have one with and one without the silencer.
int Choose(const std::vector<Animation> &all, const model_s *model, int current) {
    std::vector<int> found, fitting;
    for (int i = 0; i < static_cast<int>(all.size()); i++) if (IsInspect(all[i].name)) found.push_back(i);
    for (int i : found) if (NoSilencer(all[i].name) == NoSilencer(all[current].name)) fitting.push_back(i);
    if (!fitting.empty()) found = fitting;
    if (found.empty()) return -1;
    if (model == g_lastModel) for (size_t i = 0; i < found.size(); i++) if (found[i] == g_lastSequence) return found[(i + 1) % found.size()];
    return found[0];
}

// Shooting, reloading, taking out a weapon: anything the game started that has not finished.
bool IsBusy(const Animation &a, float elapsed) {
    if (IsIdle(a.name) || IsInspect(a.name)) return false;
    // A shotgun is loaded shell by shell, with short pauses. A grenade is held after its pin is out.
    if (Has(a.name, "insert") || Has(a.name, "start_reload") || Has(a.name, "pullpin")) return true;
    return elapsed >= 0 && elapsed < a.length;
}

// Back to standing still. If the weapon was not doing that before either, its last picture stays, like after a shot.
void Finish(const std::vector<Animation> &all, bool early) {
    const auto now = g_now;
    g_now.model = nullptr;
    int next = now.idle >= 0 ? now.idle : now.before;
    const int count = static_cast<int>(all.size());
    if (next < 0 || next >= count || !IsIdle(all[next].name)) {
        next = -1;
        if (early) for (int i = 0; i < count && next < 0; i++) if (IsIdle(all[i].name) && NoSilencer(all[i].name) == NoSilencer(all[now.sequence].name)) next = i;
    }
    if (next >= 0) g_play(next, now.idle == next ? now.idleBody : now.body);
}

void Inspect() {
    cl_entity_t *view = g_engine->GetViewModel();
    if (!g_play || !view || !view->model || g_spectating || g_zoomed) return;
    const auto all = Read(view->model);
    const int current = view->curstate.sequence;
    if (current < 0 || current >= static_cast<int>(all.size())) return;
    const float time = g_engine->GetClientTime();
    const bool again = g_now.model == view->model;
    if (again && !g_now.drawn) return;   // pressed twice within one picture
    if (IsBusy(all[current], time - view->curstate.animtime)) return;
    const int chosen = Choose(all, view->model, current);
    if (chosen < 0) {
        g_engine->pfnConsolePrint("This weapon skin has no inspect animation.\n");
        return;
    }
    const int before = again ? g_now.before : current, idle = again ? g_now.idle : -1, idleBody = again ? g_now.idleBody : 0;
    g_now = {view->model, chosen, view->curstate.body, false, time, 0, all[chosen].length, view->curstate.animtime, before, idle, idleBody};
    g_lastModel = view->model;
    g_lastSequence = chosen;
    g_play(chosen, g_now.body);
}

// The game wants to start an animation.
void OnPlay(int sequence, int body) {
    cl_entity_t *view = g_engine->GetViewModel();
    if (g_now.model && view && view->model == g_now.model) {
        const auto all = Read(view->model);
        if (sequence >= 0 && sequence < static_cast<int>(all.size()) && IsIdle(all[sequence].name)) {
            g_now.idle = sequence;
            g_now.idleBody = body;
            return;
        }
    }
    g_now.model = nullptr;
    g_play(sequence, body);
}
}

void inspect::SetEngine(const cl_enginefunc_t *engine) { g_engine = engine; g_play = engine->pfnWeaponAnim; }
void inspect::SetStudio(const engine_studio_api_t *studio) { g_studio = studio; }
void inspect::SetPlayer(bool spectating, float fov) { g_spectating = spectating; g_zoomed = fov > 0 && fov < 90; }
void inspect::Register() { g_engine->pfnAddCommand(const_cast<char *>("viewmodel_inspect"), Inspect); }
void inspect::WrapEngine(cl_enginefunc_t *list) { if (g_play) list->pfnWeaponAnim = OnPlay; }

void inspect::Frame(bool intermission) {
    if (!g_now.model) return;
    cl_entity_t *view = g_engine->GetViewModel();
    if (!view || view->model != g_now.model || g_spectating || intermission) { g_now.model = nullptr; return; }
    const float time = g_engine->GetClientTime();
    const auto &state = view->curstate;
    if (!g_now.drawn) {
        // The weapon still shows the animation from before until the engine has drawn it once.
        if (state.sequence == g_now.sequence && state.animtime != g_now.startBefore) { g_now.drawn = true; g_now.started = state.animtime; }
        else if (fabsf(time - g_now.asked) > .5f) { Finish(Read(view->model), true); return; }   // it is not being drawn at all
    } else if (state.sequence != g_now.sequence || state.animtime != g_now.started) { g_now.model = nullptr; return; }   // the game started something else
    if (g_zoomed) Finish(Read(view->model), true);
    else if (g_now.drawn && time - g_now.started >= g_now.length) Finish(Read(view->model), false);
}
