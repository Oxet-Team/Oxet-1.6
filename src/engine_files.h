// Reads files the way the game does: from the mod folder, its downloads, or valve.
#pragma once
#include "sdk.h"
#include "rt_map.h"

inline rt::Loader EngineLoader(const cl_enginefunc_t *engine) {
    return [engine](const std::string &path, std::vector<uint8_t> &out) {
        int length = 0;
        auto *data = reinterpret_cast<uint8_t *>(engine->COM_LoadFile(const_cast<char *>(path.c_str()), 5, &length));
        if (!data) return false;
        out.assign(data, data + length);
        engine->COM_FreeFile(data);
        return true;
    };
}
