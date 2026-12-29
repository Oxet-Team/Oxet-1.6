// Makes the radar's map pictures and checks that they line up with the real map.
//   radar_map_view <Half-Life folder> <output folder> <map> [map ...]
#include "radar_map.h"

#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cstdio>

int main(int argc, char **argv) {
    if (argc < 4) { puts("radar_map_view <Half-Life folder> <output folder> <map> [map ...]"); return 2; }
    const auto load = [&](const std::string &path, std::vector<uint8_t> &out) {
        for (const char *mod : {"/cstrike/", "/valve/"}) if (FILE *f = fopen((argv[1] + (mod + path)).c_str(), "rb")) {
            fseek(f, 0, SEEK_END); out.resize(ftell(f)); rewind(f);
            const size_t got = fread(out.data(), 1, out.size(), f); fclose(f);
            return got == out.size();
        }
        return false;
    };
    const auto save = [&](const std::string &name, const radar::Picture &p) {
        FILE *f = fopen((std::string(argv[2]) + "/" + name + ".ppm").c_str(), "wb"); fprintf(f, "P6 %d %d 255\n", p.width, p.height);
        for (size_t i = 0; i < p.pixels.size(); i += 4) fwrite(&p.pixels[i], 1, 3, f);
        fclose(f);
    };
    const auto solid = [](const radar::Picture &p, float x, float y) {
        const float u = x * p.u[0] + y * p.u[1] + p.u[2], v = x * p.v[0] + y * p.v[1] + p.v[2];
        if (u < 0 || v < 0 || u >= 1 || v >= 1) return false;
        return p.pixels[(static_cast<size_t>(v * p.height) * p.width + static_cast<size_t>(u * p.width)) * 4 + 3] != 0;
    };
    int bad = 0;
    for (int i = 3; i < argc; i++) {
        const std::string level = std::string("maps/") + argv[i] + ".bsp";
        radar::Picture drawn, made;
        const bool a = radar::FromOverview(level, load, drawn);
        const DWORD began = GetTickCount();
        const bool b = radar::FromMap(level, load, made);
        const DWORD took = GetTickCount() - began;
        if (a) save(std::string(argv[i]) + "_overview", drawn);
        if (b) save(std::string(argv[i]) + "_made", made);
        if (!a || !b) { printf("%-14s overview %d, made %d\n", argv[i], a, b); bad++; continue; }
        // Of the places you can walk, how many are on the game's picture? Also with the picture put on in the seven wrong ways.
        float share[8]{};
        const float cx = (made.u[2] ? (.5f - made.u[2]) / made.u[0] : 0), cy = (.5f - made.v[2]) / made.v[1];
        int total = 0;
        for (int y = 2; y < made.height; y += 5) for (int x = 2; x < made.width; x += 5) {
            if (!made.pixels[(static_cast<size_t>(y) * made.width + x) * 4 + 3]) continue;
            total++;
            const float wx = ((x + .5f) / made.width - made.u[2]) / made.u[0], wy = ((y + .5f) / made.height - made.v[2]) / made.v[1], dx = wx - cx, dy = wy - cy;
            const float ways[8][2]{{dx, dy}, {-dx, dy}, {dx, -dy}, {-dx, -dy}, {dy, dx}, {-dy, dx}, {dy, -dx}, {-dy, -dx}};
            for (int k = 0; k < 8; k++) share[k] += solid(drawn, cx + ways[k][0], cy + ways[k][1]);
        }
        int there = 0, found = 0;   // and how much of the picture did we find a way to?
        for (int y = 2; y < drawn.height; y += 5) for (int x = 2; x < drawn.width; x += 5) {
            if (!drawn.pixels[(static_cast<size_t>(y) * drawn.width + x) * 4 + 3]) continue;
            const float pu = (x + .5f) / drawn.width - drawn.u[2], pv = (y + .5f) / drawn.height - drawn.v[2], det = drawn.u[0] * drawn.v[1] - drawn.u[1] * drawn.v[0];
            there++; found += solid(made, (pu * drawn.v[1] - drawn.u[1] * pv) / det, (drawn.u[0] * pv - pu * drawn.v[0]) / det);
        }
        int best = 0; for (int k = 1; k < 8; k++) if (share[k] > share[best]) best = k;
        const bool ok = best == 0 && share[0] > total * .85f;
        bad += !ok;
        printf("%-14s %s %5.1f%% of the walkable map is on the picture (next best way round %5.1f%%), %5.1f%% of the picture is walkable, %dx%d made in %lu ms\n", argv[i], ok ? "ok " : "BAD", 100 * share[0] / total, 100 * *std::max_element(share + 1, share + 8) / total, 100.f * found / there, made.width, made.height, took);
    }
    return bad != 0;
}
