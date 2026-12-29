// One number the player can change in the console. The game saves it in config.cfg.
#pragma once
#include "sdk.h"

#include <cstdio>
#include <cstdlib>

struct Setting {
    const char *name, *standard;
    float low, high;
    const char *help;
    cvar_t *cvar;

    float Normal() const { return static_cast<float>(atof(standard)); }
    float Get() const {
        const float v = cvar ? cvar->value : Normal();
        return v >= low ? (v <= high ? v : high) : low;   // written so that "nan" ends up at low
    }
    void Register(const cl_enginefunc_t *engine) {
        cvar = engine->pfnRegisterVariable(const_cast<char *>(name), const_cast<char *>(standard), FCVAR_ARCHIVE);
    }
    void Print(const cl_enginefunc_t *engine) const {
        char line[256];
        snprintf(line, sizeof line, "  %-20s %-6g %s (%g to %g, normal %s)\n", name, Get(), help, low, high, standard);
        engine->pfnConsolePrint(line);
    }
    void Reset(const cl_enginefunc_t *engine) const { engine->Cvar_SetValue(const_cast<char *>(name), Normal()); }
};
