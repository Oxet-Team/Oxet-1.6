// The two programs that run on the graphics card.
#pragma once

inline const char *const kVertexShader = R"(#version 430 compatibility
void main() { gl_Position = vec4(gl_VertexID == 1 ? 3 : -1, gl_VertexID == 2 ? 3 : -1, 0, 1); }
)";

// Step 1: for each pixel, find the wall behind it and send rays out from there.
inline const char *const kTraceShader = R"(#version 430 compatibility
struct Node { vec3 low; int first; vec3 high; int count; };
struct Triangle { vec3 corner; int face; vec3 edge1; int flags; vec3 edge2; float pad; };
struct Face { vec4 s, t, map, side; };
layout(std430, binding = 5) readonly buffer Nodes { Node nodes[]; };
layout(std430, binding = 6) readonly buffer Triangles { Triangle triangles[]; };
layout(std430, binding = 7) readonly buffer Faces { Face faces[]; };

uniform sampler2D depthMap, lightMap;
uniform sampler2DArray textures;
uniform mat4 unproject;
uniform vec3 eye, toSun, skyTop, skyLow;
uniform vec2 viewSize, depthRange;
uniform float scale, shade, shadows, corners, reflections;

layout(location = 0) out vec4 outColor;      // reflection, and how much of the picture to keep
layout(location = 1) out vec4 outPosition;
layout(location = 2) out vec4 outNormal;

const int SKY = 1, WATER = 2;
struct Hit { float t; int triangle; };

Hit trace(vec3 o, vec3 d, float most, int ignore) {
    Hit hit = Hit(most, -1);
    d = mix(d, vec3(1e-7), lessThan(abs(d), vec3(1e-7)));
    vec3 inv = 1 / d;
    int stack[32], top = 0, at = 0;
    for (int guard = 0; guard < 2048; guard++) {
        Node n = nodes[at];
        if (n.count == 0) {
            Node l = nodes[n.first], r = nodes[n.first + 1];
            vec3 a = (l.low - o) * inv, b = (l.high - o) * inv, lo = min(a, b), hi = max(a, b);
            float ln = max(max(lo.x, lo.y), max(lo.z, 0)), lf = min(min(hi.x, hi.y), min(hi.z, hit.t));
            a = (r.low - o) * inv; b = (r.high - o) * inv; lo = min(a, b); hi = max(a, b);
            float rn = max(max(lo.x, lo.y), max(lo.z, 0)), rf = min(min(hi.x, hi.y), min(hi.z, hit.t));
            bool left = ln <= lf, right = rn <= rf;
            if (left && right) {   // nearest first
                bool leftFirst = ln < rn;
                stack[top++] = leftFirst ? n.first + 1 : n.first;
                at = leftFirst ? n.first : n.first + 1;
                continue;
            }
            if (left || right) { at = left ? n.first : n.first + 1; continue; }
        }
        else for (int i = n.first; i < n.first + n.count; i++) {
            Triangle t = triangles[i];
            if ((t.flags & ignore) != 0) continue;
            vec3 p = cross(d, t.edge2);
            float det = dot(t.edge1, p);
            if (det < 1e-6) continue;
            vec3 s = o - t.corner, q = cross(s, t.edge1);
            float u = dot(s, p) / det, v = dot(d, q) / det, w = dot(t.edge2, q) / det;
            if (u >= 0 && v >= 0 && u + v <= 1 && w > 0 && w < hit.t) hit = Hit(w, i);
        }
        if (top == 0) break;
        at = stack[--top];
    }
    return hit;
}

vec2 texel(Face f, vec3 p) { return vec2(dot(p, f.s.xyz) + f.s.w, dot(p, f.t.xyz) + f.t.w); }
vec3 baked(Face f, vec3 p) { return f.map.x < -1e5 ? vec3(1) : textureLod(lightMap, (texel(f, p) / 16 + f.map.xy) / vec2(textureSize(lightMap, 0)), 0).rgb; }
vec3 paint(Face f, vec3 p, float distance) { return textureLod(textures, vec3(texel(f, p) * f.map.zw, f.side.w), clamp(log2(distance / 250), 0.0, 6.0)).rgb; }
vec3 sky(vec3 d) { return mix(skyLow, skyTop, smoothstep(0.0, .7, d.z)); }
float grey(vec3 c) { return dot(c, vec3(.3, .59, .11)); }

// Evenly spread numbers in a 4 by 4 pattern. They never change over time, so nothing flickers.
float spread(int i) {
    ivec2 p = ivec2(gl_FragCoord.xy) & 3;
    int order = ((p.x ^ p.y) & 1) << 3 | (p.y & 1) << 2 | ((p.x ^ p.y) & 2) | (p.y & 2) >> 1;
    return fract((order + .5) / 16 + i * .61803399);
}

void main() {
    outColor = vec4(0, 0, 0, 1); outPosition = vec4(0); outNormal = vec4(0);
    ivec2 pixel = ivec2(gl_FragCoord.xy * scale);
    float depth = texelFetch(depthMap, pixel, 0).r;
    vec4 h = unproject * vec4((vec2(pixel) + .5) / viewSize * 2 - 1, (depth - depthRange.x) / (depthRange.y - depthRange.x) * 2 - 1, 1);
    vec3 p = h.xyz / h.w, look = p - eye;
    float distance = length(look);
    if (distance > 8000) return;
    look /= distance;

    // Is this pixel really the map? Players, guns and doors are not, and are left alone.
    float slack = .5 + distance * distance * 2e-6;
    Hit here = trace(p - look * slack, look, slack * 2, 0);
    if (here.triangle < 0 || (triangles[here.triangle].flags & SKY) != 0) return;
    Face f = faces[triangles[here.triangle].face];
    bool water = (triangles[here.triangle].flags & WATER) != 0;
    vec3 n = f.side.xyz, start = p - look * slack + look * here.t + n * .15;
    outPosition = vec4(p, 1); outNormal = vec4(n, 0);
    float keep = 1;

    // Soft shading where walls meet.
    if (corners > 0 && !water) {
        const float reach = 72;
        vec3 side = normalize(abs(n.z) < .9 ? cross(n, vec3(0, 0, 1)) : cross(n, vec3(1, 0, 0))), other = cross(n, side);
        float closed = 0;
        for (int i = 0; i < 4; i++) {
            float r = (i + spread(i)) / 4, a = 6.2831853 * (spread(7) + i * .25);
            vec3 d = side * cos(a) * sqrt(r) + other * sin(a) * sqrt(r) + n * sqrt(1 - r);
            Hit b = trace(start, d, reach, WATER);
            if (b.triangle >= 0 && (triangles[b.triangle].flags & SKY) == 0) closed += 1 - b.t / reach;
        }
        keep *= max(1 - closed / 4 * corners, .25);
    }

    // Sharp sun shadows, only where the map's own blurry light still says "sunny".
    float light = grey(baked(f, start));
    if (shadows > 0 && !water && dot(n, toSun) > .05 && light > shade) {
        float a = 6.2831853 * spread(3), r = .006 * sqrt(spread(5));
        Hit b = trace(start, normalize(toSun + vec3(cos(a), sin(a), cos(a + 2)) * r), 20000, WATER);
        if (b.triangle >= 0 && (triangles[b.triangle].flags & SKY) == 0) keep *= mix(1.0, max(shade / light, .3), shadows);
    }

    // Mirror images: strongest at low angles, on floors and on water.
    vec3 mirror = vec3(0);
    if (reflections > 0) {
        vec3 bent = n;
        if (!water) {   // let the texture's own grain roughen the mirror
            vec2 st = texel(f, start); float fade = clamp(1 - distance / 900, 0.0, 1.0);
            float c = grey(paint(f, start, distance));
            float ds = grey(textureLod(textures, vec3((st + vec2(2, 0)) * f.map.zw, f.side.w), 1).rgb) - c, dt = grey(textureLod(textures, vec3((st + vec2(0, 2)) * f.map.zw, f.side.w), 1).rgb) - c;
            bent = normalize(n - (normalize(f.s.xyz) * ds + normalize(f.t.xyz) * dt) * .25 * fade);
        }
        vec3 d = reflect(look, bent);
        if (dot(d, n) < .01) d = normalize(d + n * (.02 - dot(d, n)));
        float edge = pow(1 - clamp(dot(-look, bent), 0.0, 1.0), 5.0);
        float strength = (water ? .15 + .85 * edge : (.07 + .75 * edge) * (n.z > .7 ? 1 : .4)) * min(reflections, 2.0);
        if (strength > .01) {
            Hit b = trace(start, d, 4000, 0);
            vec3 seen = sky(d);
            if (b.triangle >= 0 && (triangles[b.triangle].flags & SKY) == 0) {
                Face g = faces[triangles[b.triangle].face]; vec3 q = start + d * b.t;
                seen = paint(g, q, distance + b.t) * baked(g, q);
            }
            strength = min(strength, .9);
            // Things in deep shade must not glow.
            mirror = seen * strength * (water ? 1 : clamp(light * 1.5 + .1, 0.0, 1.0));
            keep *= 1 - strength * .6;
        }
    }
    outColor = vec4(mirror, keep);
}
)";

// Step 2: smooth out the grain without smearing across edges, and lay it over the game's picture.
inline const char *const kBlendShader = R"(#version 430 compatibility
uniform sampler2D depthMap, colorMap, positionMap, normalMap;
uniform mat4 unproject;
uniform vec2 viewSize, viewStart, depthRange;
uniform float scale;
out vec4 color;

void main() {
    vec2 pixel = gl_FragCoord.xy - viewStart;
    float depth = texelFetch(depthMap, ivec2(pixel), 0).r;
    vec4 h = unproject * vec4(pixel / viewSize * 2 - 1, (depth - depthRange.x) / (depthRange.y - depthRange.x) * 2 - 1, 1);
    vec3 p = h.xyz / h.w;
    vec2 at = pixel / scale;
    ivec2 base = ivec2(floor(at - .5)), last = textureSize(colorMap, 0) - 1;
    vec3 mirror = vec3(0); float keep = 0, all = 0, close = 0;
    for (int y = -1; y <= 2; y++) for (int x = -1; x <= 2; x++) {
        ivec2 q = clamp(base + ivec2(x, y), ivec2(0), last);
        vec4 place = texelFetch(positionMap, q, 0);
        if (place.w == 0) continue;
        vec3 between = p - place.xyz;
        float off = abs(dot(texelFetch(normalMap, q, 0).xyz, between));
        float same = exp(-off * off * 4) * step(length(between), 24 + depth * 200);
        vec4 c = texelFetch(colorMap, q, 0);
        keep += c.a * same; all += same;
        vec2 d = max(1 - abs(at - .5 - vec2(q)), 0);
        float w = same * d.x * d.y;
        mirror += c.rgb * w; close += w;
    }
    if (all < .5) { color = vec4(0, 0, 0, 1); return; }
    color = vec4(close > .001 ? mirror / close : vec3(0), keep / all);
}
)";
