// One number the player can change in the console. The game saves it in config.cfg.
#pragma once
#include "sdk.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

struct Setting {
    const char *name, *standard;
    float low, high;
    const char *help;
    cvar_t *cvar;
    static inline Setting *all[64];   // every setting that has been registered

    float Normal() const { return static_cast<float>(atof(standard)); }
    float Get() const {
        const float v = cvar ? cvar->value : Normal();
        return v >= low ? (v <= high ? v : high) : low;   // written so that "nan" ends up at low
    }
    static const Setting *Find(const char *name) {
        for (const Setting *s : all) if (s && !strcmp(s->name, name)) return s;
        return nullptr;
    }
    void Register(const cl_enginefunc_t *engine) {
        for (Setting *&s : all) if (!s || s == this) { s = this; break; }
        cvar = engine->pfnRegisterVariable(const_cast<char *>(name), const_cast<char *>(standard), FCVAR_ARCHIVE);
    }
    void Print(const cl_enginefunc_t *engine) const {
        char line[256];
        snprintf(line, sizeof line, "  %-20s %-6g %s (%g to %g, normal %s)\n", name, Get(), help, low, high, standard);
        engine->pfnConsolePrint(line);
    }
    void Reset(const cl_enginefunc_t *engine) const { engine->Cvar_SetValue(const_cast<char *>(name), Normal()); }
};
