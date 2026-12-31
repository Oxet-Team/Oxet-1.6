#include "hud_look.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

namespace {
using namespace hud;
constexpr int kCell = 96, kEdge = 8;     // the height of a number and an icon in the picture, and the space around it
enum Icon { kCross, kShield, kHelmet, kBullets, kGrenade, kBomb, kClock, kSlash };

struct P { float x, y; };
bool Box(P p, float x0, float y0, float x1, float y1, float round = 0) {
    const float dx = std::max(std::max(x0 + round - p.x, p.x - x1 + round), 0.f), dy = std::max(std::max(y0 + round - p.y, p.y - y1 + round), 0.f);
    return round > 0 ? dx * dx + dy * dy <= round * round : p.x >= x0 && p.x <= x1 && p.y >= y0 && p.y <= y1;
}
bool Disc(P p, float x, float y, float r) { return (p.x - x) * (p.x - x) + (p.y - y) * (p.y - y) <= r * r; }
bool Line(P p, P a, P b, float half) {
    const float dx = b.x - a.x, dy = b.y - a.y, t = std::min(1.f, std::max(0.f, ((p.x - a.x) * dx + (p.y - a.y) * dy) / (dx * dx + dy * dy)));
    return Disc(p, a.x + dx * t, a.y + dy * t, half);
}

// The icons, in a square from 0 to 1.
bool Inside(Icon icon, P p) {
    switch (icon) {
    case kCross: return Box(p, .35f, .06f, .65f, .94f, .05f) || Box(p, .06f, .35f, .94f, .65f, .05f);
    case kShield: {
        const float side = fabsf(p.x - .5f);
        if (p.y < .05f + .16f * powf(side / .38f, 1.6f) || side > .38f) return false;   // dips towards the corners
        return p.y < .5f || side < .38f * sqrtf(std::max(0.f, 1 - powf((p.y - .5f) / .46f, 1.7f)));
    }
    case kHelmet: {
        const bool shell = (Disc(p, .48f, .5f, .42f) && p.y < .5f) || Box(p, .06f, .49f, .9f, .6f) || Box(p, .06f, .55f, .42f, .84f, .08f);   // dome, rim, ear guard
        return (shell && !Box(p, .06f, .505f, .94f, .545f)) || Box(p, .8f, .5f, .97f, .6f, .03f);
    }
    case kBullets:
        for (float x : {.06f, .38f, .7f}) {
            if (Box(p, x, .42f, x + .24f, .84f) || Box(p, x, .88f, x + .24f, .97f)) return true;
            const float up = (.4f - p.y) / .36f, side = fabsf(p.x - x - .12f);
            if (up >= 0 && up <= 1 && side < .12f * sqrtf(1 - up * up)) return true;
        }
        return false;
    case kGrenade: return (Disc(p, .44f, .64f, .32f) && p.y > .36f) || Box(p, .33f, .16f, .55f, .32f, .02f) || Line(p, {.52f, .12f}, {.78f, .2f}, .05f) || Line(p, {.78f, .2f}, {.85f, .5f}, .05f);
    case kBomb: return (Box(p, .05f, .3f, .95f, .88f, .06f) && !Box(p, .18f, .42f, .58f, .6f) && !Disc(p, .77f, .51f, .09f) && !Box(p, .18f, .7f, .82f, .76f)) || Line(p, {.22f, .27f}, {.36f, .12f}, .035f) || Line(p, {.36f, .12f}, {.7f, .14f}, .035f) || Line(p, {.7f, .14f}, {.78f, .27f}, .035f);
    case kClock: return (Disc(p, .5f, .55f, .41f) && !Disc(p, .5f, .55f, .31f)) || Box(p, .4f, .02f, .6f, .1f, .02f) || Line(p, {.5f, .55f}, {.5f, .34f}, .045f) || Line(p, {.5f, .55f}, {.64f, .62f}, .045f);
    case kSlash: return Line(p, {.7f, .08f}, {.3f, .92f}, .06f);
    }
    return false;
}

Atlas MakeAtlas() {
    Atlas a;
    a.pixels.assign(static_cast<size_t>(Atlas::kWide) * Atlas::kTall, 0);

    // Numbers from a font that comes with Windows.
    BITMAPINFO info{{sizeof(BITMAPINFOHEADER), Atlas::kWide, -256, 1, 32}};
    DWORD *ink = nullptr;
    const HDC dc = CreateCompatibleDC(nullptr);
    const HBITMAP picture = CreateDIBSection(dc, &info, DIB_RGB_COLORS, reinterpret_cast<void **>(&ink), nullptr, 0);
    const HFONT font = CreateFontW(-132, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, VARIABLE_PITCH | FF_SWISS, L"Bahnschrift");
    const HGDIOBJ oldPicture = SelectObject(dc, picture), oldFont = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(255, 255, 255));
    const auto draw = [&](wchar_t c) {   // where the letter's ink is
        RECT all{0, 0, Atlas::kWide, 256}, r{Atlas::kWide, 256, 0, 0};
        FillRect(dc, &all, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        TextOutW(dc, 300, 40, &c, 1); GdiFlush();
        for (LONG y = 0; y < 256; y++) for (LONG x = 0; x < Atlas::kWide; x++) if ((ink[y * Atlas::kWide + x] & 255) > 8) { r.left = std::min(r.left, x); r.right = std::max(r.right, x + 1); r.top = std::min(r.top, y); r.bottom = std::max(r.bottom, y + 1); }
        return r;
    };
    const RECT zero = ink ? draw(L'0') : RECT{0, 0, 60, 90};
    const float shrink = static_cast<float>(kCell) / std::max<LONG>(1, zero.bottom - zero.top);
    LONG widest = 1;
    if (ink) for (wchar_t c = L'0'; c <= L'9'; c++) { const RECT r = draw(c); widest = std::max(widest, r.right - r.left); }
    int left = kEdge;
    const auto letter = [&](wchar_t c, bool number) {
        const RECT r = ink ? draw(c) : RECT{};
        const float ownWidth = std::max<LONG>(1, r.right - r.left) * shrink, wide = number ? widest * shrink : ownWidth;   // every number as wide as the widest, so they never jump
        constexpr int over = 15;   // room above and below for the dollar's line
        const Atlas::Spot spot{static_cast<float>(left), 16.f + over, ceilf(wide), static_cast<float>(kCell)};
        const float middle = spot.x + spot.w / 2, from = (r.left + r.right) / 2.f;
        if (ink) for (int y = 0; y < kCell + 2 * over; y++) for (int x = -2; x < static_cast<int>(spot.w) + 2; x++) {
            int sum = 0;
            for (int k = 0; k < 16; k++) {
                const int sx = static_cast<int>(from + (spot.x + x + (k % 4 + .5f) / 4 - middle) / shrink), sy = static_cast<int>(zero.top + (y - over + (k / 4 + .5f) / 4) / shrink);
                if (sx >= 0 && sy >= 0 && sx < Atlas::kWide && sy < 256) sum += ink[sy * Atlas::kWide + sx] & 255;
            }
            a.pixels[static_cast<size_t>(16 + y) * Atlas::kWide + left + x] = static_cast<uint8_t>(sum / 16);
        }
        left += static_cast<int>(spot.w) + 13;   // all of them just fit next to each other
        return spot;
    };
    for (int i = 0; i < 10; i++) a.digit[i] = letter(static_cast<wchar_t>(L'0' + i), true);
    a.dollar = letter(L'$', false); a.colon = letter(L':', false);
    a.plus = letter(L'+', false); a.minus = letter(L'-', false);
    SelectObject(dc, oldFont); SelectObject(dc, oldPicture);
    DeleteObject(font); DeleteObject(picture); DeleteDC(dc);

    const auto shape = [&](int x0, int y0, int w, int h, auto inside) {
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            int sum = 0;
            for (int k = 0; k < 16; k++) sum += inside(P{(x + (k % 4 + .5f) / 4) / w, (y + (k / 4 + .5f) / 4) / h});
            a.pixels[static_cast<size_t>(y0 + y) * Atlas::kWide + x0 + x] = static_cast<uint8_t>(sum * 255 / 16);
        }
        return Atlas::Spot{static_cast<float>(x0), static_cast<float>(y0), static_cast<float>(w), static_cast<float>(h)};
    };
    for (int i = kCross; i <= kSlash; i++) a.icon[i] = shape(kEdge + i * (kCell + kEdge * 2), 200, kCell, kCell, [&](P p) { return Inside(static_cast<Icon>(i), p); });
    a.round = shape(kEdge, 340, 64, 64, [](P p) { return Disc(p, .5f, .5f, .5f); });
    a.solid = shape(120, 340, 64, 64, [](P) { return true; });
    a.solid = {a.solid.x + 24, a.solid.y + 24, 16, 16};   // away from its own edge
    // From solid to nothing, soft at both ends. A bit wider in the picture, so nothing from next to it gets in.
    const auto fade = [&](int x0, bool right) {
        constexpr int wide = 64, spare = 16;
        for (int y = 0; y < 64; y++) for (int x = 0; x < wide + 2 * spare; x++) {
            float v = std::clamp((x + .5f - spare) / wide, 0.f, 1.f);
            if (right) v = 1 - v;
            a.pixels[static_cast<size_t>(340 + y) * Atlas::kWide + x0 + x] = static_cast<uint8_t>(lroundf(255 * v * v * (3 - 2 * v)));
        }
        return Atlas::Spot{static_cast<float>(x0 + spare), 364, wide, 16};
    };
    a.fadeRight = fade(220, true); a.fadeLeft = fade(340, false);
    return a;
}
}

const Atlas &hud::GetAtlas() {
    static const Atlas atlas = MakeAtlas();
    return atlas;
}

namespace {
// One part from left to right, starting at nothing. y is the middle.
struct Piece { const Atlas::Spot *spot; float x, y, h, solid, box = 0; };   // box: how wide, for a plain box
struct Row { std::vector<Piece> pieces; float wide = 0; };
struct Writer {
    const Atlas &atlas;
    float u, middle;
    Row row{};
    void Add(const Atlas::Spot &s, float h, float solid, float after, float lower = 0) { row.pieces.push_back({&s, row.wide, middle + lower, h, solid}); row.wide += s.w * h / s.h + after; }
    void Box(float x, float y, float w, float h, float solid) { if (w > 0) row.pieces.push_back({&atlas.solid, x, y, h, solid, w}); }
    // slot: always takes as much room as this many numbers, and stands at the right of it.
    void Number(int n, float h, float solid, int least = 1, float lower = 0, int slot = 0) {
        char text[12];
        const int length = snprintf(text, sizeof text, "%0*d", least, std::max(n, 0));
        if (slot > length) row.wide += (slot - length) * (atlas.digit[0].w * h / atlas.digit[0].h + h * .1f);
        for (int k = 0; k < length; k++) Add(atlas.digit[text[k] - '0'], h, solid, k + 1 < length ? h * .1f : 0, lower);
    }
};
constexpr float kTall = 48, kBig = 26, kSmall = 18;   // at a screen height of 1080

Row Write(const Atlas &atlas, int part, const Reading &now, float u) {
    Writer w{atlas, u, kTall / 2 * u};
    w.row.wide = 12 * u;
    const auto icon = [&](int which) { w.Add(atlas.icon[which], 26 * u, .85f, 10 * u); };
    switch (part) {
    case kHealth: icon(kCross); w.Number(now.number, kBig * u, 1); break;
    case kArmor: icon(now.icon ? kHelmet : kShield); w.Number(now.number, kBig * u, 1); break;
    case kAmmo:
        icon(now.icon == 2 ? kBomb : now.icon ? kGrenade : kBullets);
        w.Number(now.number, kBig * u, 1);
        if (now.second < 0) break;
        w.row.wide += 9 * u;
        w.Box(w.row.wide, w.middle, std::max(1.f, 2 * u), 24 * u, .45f);   // the thin line
        w.row.wide += 11 * u;
        w.Number(now.second, kSmall * u, .75f, 1, (kBig - kSmall) / 2 * u);
        break;
    case kMoney: w.Add(atlas.dollar, kBig * u, .85f, 6 * u); w.Number(now.number, kBig * u, 1); break;
    case kTimer: icon(kClock); w.Number(now.number, kBig * u, 1); w.row.wide += 5 * u; w.Add(atlas.colon, kBig * u, 1, 5 * u); w.Number(std::max(now.second, 0), kBig * u, 1, 2); break;
    }
    w.row.wide += 12 * u;
    return w.row;
}

// The same in the style of CS:GO: big numbers with bars next to them, on dark strips.
Row WriteCsgo(const Atlas &atlas, int part, const Reading &now, float u, float tall) {
    Writer w{atlas, u, tall / 2};
    w.row.wide = 14 * u;
    switch (part) {
    case kHealth: case kArmor: {
        w.Add(atlas.icon[part == kHealth ? kCross : now.icon ? kHelmet : kShield], 22 * u, .8f, 10 * u);
        w.Number(now.number, 30 * u, 1, 1, 0, 3);
        w.row.wide += 12 * u;
        const float wide = 84 * u;
        w.Box(w.row.wide, w.middle, wide, 10 * u, .22f);
        w.Box(w.row.wide, w.middle, wide * std::clamp(now.number / 100.f, 0.f, 1.f), 10 * u, 1);
        w.row.wide += wide;
        break;
    }
    case kAmmo:
        w.Number(now.number, 30 * u, 1);
        if (now.second >= 0) { w.Add(atlas.icon[kSlash], 26 * u, .6f, 0); w.Number(now.second, 20 * u, .75f, 1, 5 * u); }
        w.row.wide += 12 * u;
        w.Add(atlas.icon[now.icon == 2 ? kBomb : now.icon ? kGrenade : kBullets], 22 * u, .8f, 0);
        break;
    case kMoney: w.Add(atlas.dollar, 24 * u, 1, 5 * u); w.Number(now.number, 24 * u, 1); break;
    case kTimer: w.Number(now.number, 26 * u, 1); w.row.wide += 5 * u; w.Add(atlas.colon, 26 * u, 1, 5 * u); w.Number(std::max(now.second, 0), 26 * u, 1, 2); break;
    }
    w.row.wide += 14 * u;
    return w.row;
}

// And of CS2: a thin bar under the numbers, and next to nothing behind them.
Row WriteCs2(const Atlas &atlas, int part, const Reading &now, float u, float tall) {
    const bool bar = part == kHealth || part == kArmor;
    Writer w{atlas, u, bar ? tall / 2 - 5 * u : tall / 2};
    w.row.wide = 12 * u;
    switch (part) {
    case kHealth: case kArmor: {
        const float from = w.row.wide;
        w.Add(atlas.icon[part == kHealth ? kCross : now.icon ? kHelmet : kShield], 18 * u, .8f, 8 * u);
        w.Number(now.number, 28 * u, 1, 1, 0, 3);
        const float wide = w.row.wide - from, y = w.middle + 23 * u;
        w.Box(from, y, wide, 4 * u, .25f);
        w.Box(from, y, wide * std::clamp(now.number / 100.f, 0.f, 1.f), 4 * u, 1);
        break;
    }
    case kAmmo:
        w.Number(now.number, 32 * u, 1);
        if (now.second >= 0) { w.row.wide += 2 * u; w.Add(atlas.icon[kSlash], 22 * u, .5f, 0, 3 * u); w.Number(now.second, 20 * u, .7f, 1, 6 * u); }
        if (now.icon) { w.row.wide += 10 * u; w.Add(atlas.icon[now.icon == 2 ? kBomb : kGrenade], 22 * u, .8f, 0); }
        break;
    case kMoney: w.Add(atlas.dollar, 26 * u, 1, 5 * u); w.Number(now.number, 26 * u, 1); break;
    case kTimer: w.Number(now.number, 28 * u, 1); w.row.wide += 5 * u; w.Add(atlas.colon, 28 * u, 1, 5 * u); w.Number(std::max(now.second, 0), 28 * u, 1, 2); break;
    }
    w.row.wide += 12 * u;
    return w.row;
}

float Tall(int style, int part, float u) {
    if (style == kCsgo) return roundf((part == kMoney || part == kTimer ? 40 : 44) * u);
    return style == kCs2 ? roundf(54 * u) : kTall * u;
}
Row WriteIn(int style, const Atlas &atlas, int part, const Reading &now, float u) {
    if (style != kCsgo && style != kCs2) return Write(atlas, part, now, u);
    Row row = style == kCsgo ? WriteCsgo(atlas, part, now, u, Tall(style, part, u)) : WriteCs2(atlas, part, now, u, Tall(style, part, u));
    row.wide = ceilf(row.wide);
    return row;
}
// The colours of the two styles, for when you have not chosen one.
Colour StyleColour(int style, int part) {
    if (style == kCsgo) return part == kMoney ? Colour{176, 212, 112, 1} : Colour{232, 230, 200, 1};
    return part == kMoney ? Colour{158, 208, 96, 1} : Colour{238, 240, 242, 1};
}
}

namespace {
void Separate(Area (&places)[kParts], float height, float space) {
    for (int i = 1; i < kParts; i++) {
        Area &p = places[i];
        const bool rises = p.y + p.h / 2 > height / 2;
        for (int k = 0; k < i; k++) {
            const Area &o = places[k];
            if (p.x >= o.x + o.w || o.x >= p.x + p.w || p.y >= o.y + o.h || o.y >= p.y + p.h) continue;
            p.y = roundf(rises ? o.y - p.h - space : o.y + o.h + space);
            k = -1;   // the new place could touch another one. It only ever moves one way, so this ends
        }
        p.y = std::clamp(p.y, 0.f, std::max(0.f, height - p.h));   // no room left for all of them: better on top of another one than gone
    }
}
}

std::vector<Quad> hud::Compose(const State &state, const Look &look, float width, float height, int only) {
    const Atlas &atlas = GetAtlas();
    std::vector<Quad> out;
    const float base = std::max(height / 1080, .7f);   // small screens get a bit more, so the numbers stay readable
    const float margin = floorf(12 * base);
    const bool csgo = look.style == kCsgo, cs2 = look.style == kCs2, styled = csgo || cs2;

    // Where each part goes. If two would touch, the second moves towards the middle of the screen until it is free.
    // This looks at the widest numbers a part can have, so nothing jumps around when a number changes.
    Area places[kParts];
    float side[kParts];   // where in its place a shorter number stands: 0 is at the left, 1 at the right
    constexpr int kWidest[kParts][2] = {{888, -1}, {888, -1}, {888, 888}, {88888, -1}, {8, 88}};
    if (only < 0) {
        for (int i = 0; i < kParts; i++) {
            const auto &chosen = look.part[i];
            const float u = base * chosen.scale, wide = WriteIn(look.style, atlas, i, {true, kWidest[i][0], kWidest[i][1]}, u).wide, tall = Tall(look.style, i, u);
            const float top = margin + state.above, room = height - top - margin - state.below - tall;
            places[i] = {margin + (width - 2 * margin - wide) * chosen.x, roundf(top + room * chosen.y), wide, tall};
            side[i] = chosen.x;
        }
        if (styled) for (int i = 0; i < kParts; i++) {
            const auto &chosen = look.part[i];
            const float wide = places[i].w, tall = places[i].h, low = height - state.below, middle = 90 * base, between = 10 * base;
            float x = 0, y = low - tall, stands = 0;
            if (i == kTimer) { x = (width - wide) / 2; y = state.above; stands = .5f; }
            else if (csgo) {   // everything against the edges of the screen
                if (i == kArmor) x = places[kHealth].w;
                if (i == kAmmo) { x = width - wide; stands = 1; }
                if (i == kMoney) y = state.above > 0 ? state.above : std::max(look.radarShare * height + look.radarPixels, margin);
            } else {           // health and armour left of the middle, ammo right of it
                if (i == kHealth) x = width / 2 - middle - places[kArmor].w - between - wide;
                if (i == kArmor) x = width / 2 - middle - wide;
                if (i == kAmmo) x = width / 2 + middle;
                y -= floorf(6 * base);
                if (i == kMoney) x = floorf(6 * base);
            }
            if (chosen.x == chosen.homeX) { places[i].x = std::clamp(x, 0.f, std::max(0.f, width - wide)); side[i] = stands; }
            if (chosen.y == chosen.homeY) places[i].y = roundf(y);
            places[i].x = roundf(places[i].x);
        }
        Separate(places, height, margin / 2);
    }
    // In CS:GO the strips of health and armour are one.
    const auto home = [&](int i) { return look.part[i].x == look.part[i].homeX && look.part[i].y == look.part[i].homeY; };
    const bool joined = csgo && only < 0 && state.part[kArmor].shown && look.part[kArmor].solid == look.part[kHealth].solid && home(kHealth) && home(kArmor) && places[kHealth].h == places[kArmor].h && places[kHealth].y == places[kArmor].y;

    for (int i = 0; i < kParts; i++) {
        const Reading &now = state.part[i];
        const auto &chosen = look.part[i];
        if (!now.shown || (only >= 0 && only != i)) continue;
        const float u = base * chosen.scale, tall = Tall(look.style, i, u);

        Colour colour = now.mood == Reading::kRed ? Colour{255, 72, 52, 1} : now.mood == Reading::kGreen ? Colour{96, 232, 110, 1} : styled && chosen.plain ? StyleColour(look.style, i) : chosen.colour;
        const float bright = .4f * std::clamp(now.flash, 0.f, 1.f);
        colour = {colour.r + (255 - colour.r) * bright, colour.g + (255 - colour.g) * bright, colour.b + (255 - colour.b) * bright, chosen.solid};

        const Row row = WriteIn(look.style, atlas, i, now, u);
        const float left = roundf(only >= 0 ? (width - row.wide) / 2 : styled ? places[i].x + (places[i].w - row.wide) * side[i] : margin + (width - 2 * margin - row.wide) * chosen.x);
        const float up = only >= 0 ? roundf((height - tall) / 2) : places[i].y;

        if (look.background > 0 && styled) {
            const float x = only >= 0 ? left : places[i].x, w = only >= 0 ? row.wide : places[i].w, h = roundf(tall), half = roundf(w / 2);
            const Colour plate{8, 10, 12, std::min(1.f, look.background * (csgo ? 1.35f : 1.2f)) * chosen.solid};
            const auto box = [&](float from, float wide, const Atlas::Spot &spot) { out.push_back({from, up, wide, h, spot, plate}); };
            if (csgo && ((i == kHealth && joined) || i == kTimer)) box(x, w, atlas.solid);
            else if (csgo && (only >= 0 || (side[i] > .25f && side[i] < .75f))) { const float end = roundf(20 * u); box(x - end, end, atlas.fadeLeft); box(x, w, atlas.solid); box(x + w, end, atlas.fadeRight); }
            else if (csgo) {   // solid at the edge of the screen, and going away towards the middle
                const float whole = roundf(w * .75f);
                const bool right = side[i] > .5f;
                box(right ? x + w - whole : x, whole, atlas.solid);
                box(right ? x - roundf(44 * u) : x + whole, w - whole + roundf(44 * u), right ? atlas.fadeLeft : atlas.fadeRight);
            }
            else { const float more = roundf(16 * u); box(x - more, half + more, atlas.fadeLeft); box(x + half, w - half + more, atlas.fadeRight); }
        }
        // The plate: four round corners, and three boxes between them.
        else if (look.background > 0) {
            const Colour plate{12, 14, 18, look.background * chosen.solid};
            const float r = roundf(8 * u), w = roundf(row.wide), h = roundf(tall);
            const Atlas::Spot &c = atlas.round;
            const float half = c.w / 2;
            for (int k = 0; k < 4; k++) out.push_back({left + (k & 1 ? w - r : 0), up + (k & 2 ? h - r : 0), r, r, {c.x + (k & 1 ? half : 0), c.y + (k & 2 ? half : 0), half, half}, plate});
            out.push_back({left + r, up, w - 2 * r, h, atlas.solid, plate});
            out.push_back({left, up + r, r, h - 2 * r, atlas.solid, plate});
            out.push_back({left + w - r, up + r, r, h - 2 * r, atlas.solid, plate});
        }
        // Everything twice: a soft shadow first, so numbers stay readable on bright walls.
        const auto put = [&](const Row &what, float px, Colour c) {
            for (const float away : {std::max(1.f, 1.5f * u), 0.f}) for (const Piece &p : what.pieces) {
                const bool box = p.box > 0;
                const float h = p.h, w = box ? p.box : p.spot->w * h / p.spot->h;
                const Colour tint = away > 0 ? Colour{0, 0, 0, .55f * c.a * p.solid} : Colour{c.r, c.g, c.b, c.a * p.solid};
                // The dollar's line reaches above and below, so every letter takes a little more of the picture along.
                const float extra = box ? 0.f : .15f, beside = box ? 0.f : 2 * h / p.spot->h;
                const Atlas::Spot from = box ? *p.spot : Atlas::Spot{p.spot->x - 2, p.spot->y - p.spot->h * extra, p.spot->w + 4, p.spot->h * (1 + 2 * extra)};
                out.push_back({px + p.x - beside + away * .5f, up + p.y - h / 2 - h * extra + away, w + 2 * beside, h * (1 + 2 * extra), from, tint});
            }
        };
        put(row, left, colour);

        if (i == kMoney && state.change.shown && only < 0) {
            const bool less = state.change.number < 0;
            Writer w{atlas, u, tall / 2};
            w.Add(less ? atlas.minus : atlas.plus, kSmall * u, 1, 4 * u);
            w.Number(abs(state.change.number), kSmall * u, 1);
            const Colour c = less ? Colour{255, 72, 52, 1} : Colour{96, 232, 110, 1};
            // Next to the money, on the side with more room, so it never covers the part above or below.
            put(w.row, (styled ? side[i] : chosen.x) > .5f ? left - w.row.wide - 12 * u : left + row.wide + 12 * u, {c.r, c.g, c.b, chosen.solid * std::clamp(state.change.solid, 0.f, 1.f)});
        }
    }
    return out;
}

// ---------- the game's own HUD, changed ----------
void hud::GameBoxes(float width, float height, Area (&box)[kParts]) {
    const float low = height - 37;
    const Area own[kParts] = {{12, low, 82, 25}, {floorf(width / 5), low, 84, 25}, {width - 184, low - 3, 166, 28}, {width - 134, height - 75, 118, 25}, {floorf(width / 2) - 64, low, 112, 25}};
    std::copy(std::begin(own), std::end(own), box);
}

void hud::Changed(const Look &look, float width, float height, bool (&changed)[kParts]) {
    Area box[kParts];
    Move move[kParts];
    GameBoxes(width, height, box);
    MoveGame(look, box, width, height, false, move);   // a part can also have to make room for another
    for (int i = 0; i < kParts; i++) changed[i] = move[i].x != box[i].x || move[i].y != box[i].y || move[i].scale != 1 || look.part[i].solid != 1 || !look.part[i].plain;
}

void hud::MoveGame(const Look &look, const Area (&box)[kParts], float width, float height, bool spectating, Move (&move)[kParts]) {
    constexpr float kMargin = 12;
    // A slider goes from one edge of the screen to the other, and at its normal value it is exactly the game's own place.
    const auto along = [](float v, float home, float own, float size, float scale, float screen) {
        const float at = own + size * home, end = screen - kMargin;
        const float to = v == home ? at : v < home ? kMargin + (at - kMargin) * v / home : at + (end - at) * (v - home) / (1 - home);
        return roundf(to - size * scale * v);
    };
    Area places[kParts];
    for (int i = 0; i < kParts; i++) {
        const auto &p = look.part[i];
        // While spectating the game keeps the money and the timer clear of two bars, so they only move sideways.
        const float y = spectating ? (i == kTimer ? 0.f : 1.f) : p.y, homeY = spectating ? y : p.homeY;
        move[i] = {along(p.x, p.homeX, box[i].x, box[i].w, p.scale, width), along(y, homeY, box[i].y, box[i].h, p.scale, height), p.scale};
        places[i] = {move[i].x, move[i].y, box[i].w * p.scale, box[i].h * p.scale};
        if (i == kAmmo && box[i].w < 166) {   // make room for the widest numbers, so nothing jumps when you switch weapons
            const float wide = 166 * p.scale;
            places[i].x -= (wide - places[i].w) * p.x; places[i].w = wide;
        }
    }
    Separate(places, height, 6);
    for (int i = 0; i < kParts; i++) move[i].y = places[i].y;
}

Reading::Mood hud::MoodOf(int r, int g, int b) {
    const int most = std::max({r, g, b});
    // Normally this is a shade of 255 160 0.
    if (r == most && g * 100 < most * 40) return Reading::kRed;
    return g == most && r * 100 < most * 80 ? Reading::kGreen : Reading::kNormal;
}

Colour hud::GameColour(const Look &look, int part, int r, int g, int b) {
    const auto &p = look.part[part];
    Colour c{static_cast<float>(r), static_cast<float>(g), static_cast<float>(b), 1};
    if (!p.plain && MoodOf(r, g, b) == Reading::kNormal) { const float bright = std::max({c.r, c.g, c.b}) / 255; c = {p.colour.r * bright, p.colour.g * bright, p.colour.b * bright, 1}; }
    return {c.r * p.solid, c.g * p.solid, c.b * p.solid, 1};
}
