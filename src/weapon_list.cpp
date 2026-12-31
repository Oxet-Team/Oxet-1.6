#include "weapon_list.h"
#include "engine_files.h"
#include "gl_2d.h"
#include "hud.h"
#include "letters.h"
#include "setting.h"
#include "silhouettes.h"

#include <algorithm>
#include <cmath>
#include <map>
#undef clamp   // the SDK has a macro with this name

using gl2d::gl;

namespace {
using namespace weapon_list;
const cl_enginefunc_t *g_engine;

Setting style{"weapons_style", "0", 0, 2, "0 is the game's own list, 1 is like CS:GO, 2 is like CS2"};
Setting placeX{"weapons_x", "8", 0, 100, "place: 0 is left, 100 is right"};
Setting placeY{"weapons_y", "0", 0, 100, "place: 0 is top, 100 is bottom"};
Setting size{"weapons_scale", "1", .5f, 3, "size"};
Setting seconds{"weapons_time", "2", 0, 10, "seconds it shows after a switch. Not for the game's own"};
Setting always{"weapons_always", "0", 0, 1, "1 always shows it. Not for the game's own"};
Setting background{"weapons_background", "110", 0, 255, "dark strips behind it, 0 is none. Not for the game's own"};
Setting red{"weapons_red", "255", 0, 255, "colour"};
Setting green{"weapons_green", "160", 0, 255, "colour"};
Setting blue{"weapons_blue", "0", 0, 255, "colour"};

template <class F> void Each(F f) { for (Setting *s : {&style, &placeX, &placeY, &size, &seconds, &always, &background, &red, &green, &blue}) f(*s); }
float Now(const char *name) { const Setting *s = Setting::Find(name); return s ? s->Get() : 0; }

// ---------- what the server tells about your weapons ----------
// The same messages the game's own list is made from.
struct Weapon { std::string name; int ammo1 = -1, max1 = -1, ammo2 = -1, slot = 0, place = 0, flags = 0, clip = 0; };
Weapon g_weapons[32];
int g_ammo[256], g_bits, g_current, g_hidden;
float g_switched = -1000;
std::map<std::string, pfnUserMsgHook> g_hooks;

int OnMessage(const char *name, int bytes, void *data) {
    const auto *b = static_cast<const uint8_t *>(data);
    const auto small = [&](int i) { return static_cast<int>(static_cast<int8_t>(b[i])); };
    if (!strcmp(name, "WeaponList")) {
        const int end = static_cast<int>(strnlen(reinterpret_cast<const char *>(b), static_cast<size_t>(std::max(bytes, 0))));   // then: ammo, the most of it, both again, slot, place, number, flags
        if (bytes >= end + 9) {
            const int id = small(end + 7), slot = small(end + 5);
            if (id > 0 && id < 32 && slot >= 0 && slot < 5) {
                const std::string full(reinterpret_cast<const char *>(b), end);
                g_weapons[id] = {full.rfind("weapon_", 0) ? full : full.substr(7), small(end + 1), b[end + 2] == 255 ? -1 : b[end + 2], small(end + 3), slot, small(end + 6), b[end + 8]};
            }
        }
    } else if (!strcmp(name, "CurWeapon") && bytes >= 3) {
        const int id = small(1);
        if (id > 0 && id < 32) {
            g_weapons[id].clip = small(2);
            if (b[0] && id != g_current) { g_current = id; g_switched = g_engine->GetClientTime(); }
        } else if (id == -1) g_current = 0;   // dead
    } else if (!strcmp(name, "AmmoX") && bytes >= 2) g_ammo[b[0]] = b[1];
    else if (!strcmp(name, "HideWeapon") && bytes >= 1) g_hidden = b[0];
    else if (!strcmp(name, "ResetHUD")) g_hidden &= 64;
    const auto game = g_hooks.find(name);
    return game == g_hooks.end() ? 1 : game->second(name, bytes, data);
}
bool HasAmmo(const Weapon &w) {   // the game's own rule for what turns red
    const auto carried = [](int type) { return type >= 0 && g_ammo[type] != 0; };
    return w.max1 == -1 || w.ammo1 == -1 || w.clip > 0 || carried(w.ammo1) || carried(w.ammo2) || (w.flags & 1);
}

// ---------- reading what the game draws ----------
// Five numbers, and below each a column: pictures of the weapons in the one you are choosing from, boxes in the others.
struct Known { std::string file; rect_s at; enum What { kNumber, kFrame, kWeapon, kNone } what; int number; };
struct Drawn {
    enum { kPicture, kBox } kind;
    int x, y, w, h;
    HSPRITE sprite;
    int frame, r, g, b, a;
    rect_s from;
};
cl_enginefunc_t g_next;    // what was in the list before us
std::vector<Known> g_known;
std::map<std::string, std::vector<Known>> g_pictures;   // from each weapon's own list
SCREENINFO g_screen;
Look g_look;
bool g_on, g_open, g_listed;           // open: the game is in the middle of its list. listed: it drew one in this frame
struct { HSPRITE sprite; int r, g, b; } g_set;
std::vector<Drawn> g_drawn;
int g_numberX[5], g_boxW, g_boxH, g_row, g_nth, g_column;
int g_chosenSlot, g_chosenNth;         // -1 if there is none
bool g_pickups;                        // the game shows what you just picked up at the right side
bool g_showing;                        // Oxet's list is on the screen in this frame

client_sprite_t *GetList(char *path, int *count) {
    client_sprite_t *list = g_next.pfnSPR_GetList(path, count);
    if (!list || !count || !path) return list;
    const std::string name = path;
    const auto known = [](const client_sprite_t &s, Known::What what, int number) { return Known{std::string("sprites/") + s.szSprite + ".spr", {s.rc.left, s.rc.right, s.rc.top, s.rc.bottom}, what, number}; };
    if (name == "sprites/hud.txt") {
        g_known.clear();
        for (int i = 0; i < *count; i++) {
            const char *n = list[i].szName;
            if (!strncmp(n, "bucket", 6) && n[6] >= '1' && n[6] <= '5' && !n[7]) g_known.push_back(known(list[i], Known::kNumber, n[6] - '1'));
            else if (!strcmp(n, "selection")) g_known.push_back(known(list[i], Known::kFrame, 0));
        }
    } else if (name.rfind("sprites/weapon_", 0) == 0) {
        auto &to = g_pictures[name];
        to.clear();
        for (int i = 0; i < *count; i++) if (!strcmp(list[i].szName, "weapon") || !strcmp(list[i].szName, "weapon_s")) to.push_back(known(list[i], Known::kWeapon, 0));
    }
    return list;
}
Known::What Which(const rect_s &r, int &number) {
    const std::string &file = hud::FileOf(g_set.sprite);
    const auto same = [&](const Known &k) { return k.at.left == r.left && k.at.top == r.top && k.at.right == r.right && k.at.bottom == r.bottom && k.file == file; };
    for (const Known &k : g_known) if (same(k) && (k.what != Known::kFrame || g_open)) { number = k.number; return k.what; }
    for (const auto &w : g_pictures) for (const Known &k : w.second) if (same(k)) return Known::kWeapon;
    return Known::kNone;
}

void SetSprite(HSPRITE sprite, int r, int g, int b) { g_set = {sprite, r, g, b}; g_next.pfnSPR_Set(sprite, r, g, b); }
void DrawPicture(int frame, int x, int y, const rect_s *r) {
    if (!g_on || !r) { g_next.pfnSPR_DrawAdditive(frame, x, y, r); return; }
    const int w = r->right - r->left, h = r->bottom - r->top;
    int number = 0;
    const Known::What what = Which(*r, number);
    const auto hold = [&] { g_drawn.push_back({Drawn::kPicture, x, y, w, h, g_set.sprite, frame, g_set.r, g_set.g, g_set.b, 255, *r}); };
    if (what == Known::kNumber && y < g_screen.iHeight / 4) {
        if (number == 0) { g_open = g_listed = true; g_drawn.clear(); g_boxW = w; g_boxH = h; g_row = -1; g_nth = -1; g_column = -1; }
        if (g_open) { g_numberX[number] = x; hold(); return; }
    }
    if (g_open && x + w < g_screen.iWidth && what == Known::kWeapon) {
        for (int i = 0; i < 5; i++) if (g_numberX[i] == x) { if (g_column != i) { g_column = i; g_nth = -1; } break; }
        g_nth++; g_row = y;
        hold();
        return;
    }
    if (g_open && what == Known::kFrame && y == g_row) { g_chosenSlot = g_column; g_chosenNth = g_nth; hold(); return; }
    g_open = false;
    // What you just picked up comes in from the right side. A weapon is already in Oxet's list then.
    if (g_look.style != kGameStyle && x + w >= g_screen.iWidth && y > g_screen.iHeight / 5) {
        if (what == Known::kWeapon && (g_showing || g_listed)) return;
        g_pickups = true;
    }
    g_next.pfnSPR_DrawAdditive(frame, x, y, r);
}
void FillRGBA(int x, int y, int w, int h, int r, int g, int b, int a) {
    if (g_on && g_open) {
        const bool box = w == g_boxW && h == g_boxH && std::find(std::begin(g_numberX), std::end(g_numberX), x) != std::end(g_numberX), bar = g_row >= 0 && y == g_row + 3 && h <= 4 && w <= 20;
        if (box || bar) { g_drawn.push_back({Drawn::kBox, x, y, w, h, 0, 0, r, g, b, a, {}}); return; }
    }
    g_next.pfnFillRGBA(x, y, w, h, r, g, b, a);
}
int HookMessage(char *name, pfnUserMsgHook hook) {
    for (const char *ours : {"WeaponList", "CurWeapon", "AmmoX", "HideWeapon", "ResetHUD"}) if (name && hook && !strcmp(name, ours)) { g_hooks[name] = hook; return g_next.pfnHookUserMsg(name, OnMessage); }
    return g_next.pfnHookUserMsg(name, hook);
}

// ---------- drawing ----------
struct Ready { silhouettes::Shape shape; GLuint texture = 0; HGLRC context = nullptr; };
std::map<std::string, Ready> g_shapes;

void DrawGame(float width, float height) {
    // It is always as big as with one weapon next to four numbers, so it does not jump while you choose.
    float wide = width < 640 ? 80.f : 170.f, tall = 0;
    for (const Drawn &d : g_drawn) { if (d.kind == Drawn::kPicture) wide = std::max(wide, static_cast<float>(d.w)); tall = std::max(tall, static_cast<float>(d.y + d.h - g_drawn[0].y)); }
    const hud::Area box{static_cast<float>(g_drawn[0].x), static_cast<float>(g_drawn[0].y), 4.f * (g_boxW + 5) + wide, std::max(tall, g_boxH + (width < 640 ? 75.f : 150.f))};
    const hud::Move to = MoveGame(g_look, box, width, height);
    gl2d::Resized drawing(g_engine);
    for (const Drawn &d : g_drawn) {
        const Colour c = GameTint(g_look, d.r, d.g, d.b);
        const int r = lroundf(c.r), g = lroundf(c.g), b = lroundf(c.b);
        drawing.At(to.x + (d.x - box.x) * to.scale, to.y + (d.y - box.y) * to.scale, to.scale);
        if (d.kind == Drawn::kPicture) drawing.Picture(d.sprite, d.frame, d.from, r, g, b); else g_engine->pfnFillRGBA(0, 0, d.w, d.h, r, g, b, d.a);
    }
}

std::vector<Item> Mine() {
    std::vector<int> ids;
    for (int i = 1; i < 31; i++) if (g_bits & 1 << i && !g_weapons[i].name.empty()) ids.push_back(i);
    std::stable_sort(ids.begin(), ids.end(), [](int a, int b) { return std::pair{g_weapons[a].slot, g_weapons[a].place} < std::pair{g_weapons[b].slot, g_weapons[b].place}; });
    std::vector<Item> out;
    int nth = -1;
    const bool choosing = g_listed && g_chosenSlot >= 0;
    for (const int id : ids) {
        const Weapon &w = g_weapons[id];
        nth = !out.empty() && out.back().slot == w.slot ? nth + 1 : 0;
        out.push_back({w.name, w.slot, choosing ? w.slot == g_chosenSlot && nth == g_chosenNth : id == g_current, !HasAmmo(w), w.slot == 3 && w.ammo1 >= 0 ? g_ammo[w.ammo1] : 0});
    }
    return out;
}

void DrawOxet(float width, float height, float solid) {
    const std::vector<Item> items = Mine();
    if (items.empty()) return;
    const HGLRC context = gl2d::Context();
    // Making one takes a few thousandths of a second. All of them are ready before you see the first list.
    for (const Item &i : items) if (const auto [at, made] = g_shapes.try_emplace(i.weapon); made) at->second.shape = silhouettes::Make(EngineLoader(g_engine), i.weapon);
    Arranged list = Arrange(g_look, items, [](const std::string &w) { const auto &s = g_shapes[w].shape; return std::pair{s.wide, s.tall}; }, width, height);
    if (g_pickups && list.box.x + list.box.w > width - 130) for (Piece &p : list.pieces) p.x -= 130;   // next to what you picked up

    const gl2d::Screen drawing(static_cast<int>(width), static_cast<int>(height));
    letters::Prepare(context);
    for (const Piece &p : list.pieces) {
        if (p.what == Piece::kText) letters::Ready(p.text, p.tall);   // making a new one leaves its texture bound
        if (p.what != Piece::kShape) continue;
        Ready &r = g_shapes[p.text];
        if (r.context == context) continue;   // a new one has none of our pictures in it
        r.context = context;
        gl.glGenTextures(1, &r.texture);
        gl2d::SmoothTexture(r.texture);
        gl.glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_INTENSITY8, r.shape.width, r.shape.height, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, r.shape.ink.data());
    }
    for (const Piece &p : list.pieces) {
        Colour c = p.colour;
        c.a *= solid;
        if (p.what == Piece::kText) { gl.glEnable(GL_TEXTURE_2D); letters::Draw(letters::Ready(p.text, p.tall), p.x, p.y, std::max(1.f, roundf(p.tall / 16.f)), c); continue; }
        const auto quad = [&](float x, float y, float left, float right, Colour k) {
            const auto corner = [&](float u, float v, float a) { gl.glColor4f(k.r / 255 * a, k.g / 255 * a, k.b / 255 * a, a); gl.glTexCoord2f(u, v); gl.glVertex2f(x + u * p.w, y + v * p.h); };
            gl.glBegin(GL_QUADS);
            corner(0, 0, left); corner(1, 0, right); corner(1, 1, right); corner(0, 1, left);
            gl.glEnd();
        };
        if (p.what == Piece::kStrip) { gl.glDisable(GL_TEXTURE_2D); quad(p.x, p.y, p.fromLeft ? c.a : 0, p.fromLeft ? 0 : c.a, c); continue; }
        gl.glEnable(GL_TEXTURE_2D);
        gl.glBindTexture(GL_TEXTURE_2D, g_shapes[p.text].texture);
        const float away = std::max(1.f, roundf(height / 1080 * g_look.scale));
        quad(p.x + away, p.y + away, c.a * .6f, c.a * .6f, {0, 0, 0, 1});
        quad(p.x, p.y, c.a, c.a, c);
    }
}

float Solid() {   // how much of Oxet's list there is to see when you are not choosing
    if (g_look.style == kGameStyle || !g_current || !(g_bits & 1 << 31) || !(g_bits & 0x7FFFFFFF) || (g_hidden & 5) || !g_engine->pfnGetCvarFloat(const_cast<char *>("hud_draw"))) return 0;
    if (g_look.always) return 1;
    const float ago = g_engine->GetClientTime() - g_switched;
    return ago < 0 ? 0 : std::clamp((g_look.seconds - ago) / .3f, 0.f, 1.f);   // the clock starts again on a new map
}

// ---------- console ----------
void ShowSettings() {
    g_engine->pfnConsolePrint("\nThe list you see when you switch weapons. Type weapons_style 1 for one like CS:GO's and 2 for one like CS2's.\nThose two have their own places and colors. What you change here goes before those.\n\n");
    Each([](const Setting &s) { s.Print(g_engine); });
    g_engine->pfnConsolePrint("\n  weapons_color        the colour, for example: weapons_color 0 255 255\n  weapons_reset        puts everything back to normal\n\n");
}
void ResetSettings() {
    Each([](const Setting &s) { s.Reset(g_engine); });
    g_engine->pfnConsolePrint("Weapon list back to the game's own.\n");
}
void ColourAll() { SetColour(g_engine, "weapons_color", red, green, blue); }

const char *Called(const std::string &weapon) {
    static const std::map<std::string, const char *> names = {{"p228", "P228"}, {"scout", "Scout"}, {"hegrenade", "HE grenade"}, {"xm1014", "XM1014"}, {"c4", "C4"}, {"mac10", "MAC-10"}, {"aug", "AUG"}, {"smokegrenade", "Smoke grenade"}, {"elite", "Dual Elites"}, {"fiveseven", "Five-seveN"},
        {"ump45", "UMP45"}, {"sg550", "SG 550"}, {"galil", "Galil"}, {"famas", "FAMAS"}, {"usp", "USP"}, {"glock18", "Glock"}, {"awp", "AWP"}, {"mp5navy", "MP5"}, {"m249", "M249"}, {"m3", "M3"}, {"m4a1", "M4A1"}, {"tmp", "TMP"}, {"g3sg1", "G3SG1"},
        {"flashbang", "Flashbang"}, {"deagle", "Desert Eagle"}, {"sg552", "SG 552"}, {"ak47", "AK-47"}, {"knife", "Knife"}, {"p90", "P90"}};
    const auto at = names.find(weapon);
    return at == names.end() ? weapon.c_str() : at->second;
}
}

Arranged weapon_list::Arrange(const Look &look, const std::vector<Item> &items, const Size &sizeOf, float width, float height) {
    const bool csgo = look.style == kCsgo;
    const float u = std::max(height / 1080, .6f) * look.scale, margin = roundf(std::max(height / 1080, .6f) * 16), row = roundf((csgo ? 46 : 40) * u), pixel = (csgo ? 2.1f : 1.85f) * u;
    std::vector<std::vector<const Item *>> rows;   // grenades share one
    for (const Item &i : items) if (!rows.empty() && i.slot == 3 && rows.back()[0]->slot == 3) rows.back().push_back(&i); else rows.push_back({&i});
    Arranged out;
    hud::Area &box = out.box;
    box.w = roundf(155 * u); box.h = row * rows.size();
    const float x = look.x < 0 ? 1 : look.x, free = look.corner ? margin : std::max(100.f, roundf((csgo ? 150 : 110) * std::max(height / 1080, .6f)));
    box.x = roundf(margin + (width - 2 * margin - box.w) * x);
    box.y = roundf(std::max(margin, look.y < 0 ? height - free - box.h : margin + (height - 2 * margin - box.h) * look.y));
    const bool right = x >= .5f;   // on the left side everything is the other way around
    const float edge = right ? box.x + box.w : box.x;
    // From the edge inward: "from" is how far away it starts.
    const auto put = [&](Piece p, float from) { p.x = right ? edge - from - p.w : edge + from; out.pieces.push_back(std::move(p)); };
    const auto text = [&](const std::string &t, int tall, float from, float middle, Colour c) { put({Piece::kText, 0, roundf(middle - tall * .62f), static_cast<float>(letters::Width(t, tall)), static_cast<float>(tall), c, t, tall}, roundf(from)); };
    int before = -1;
    for (size_t r = 0; r < rows.size(); r++) {
        const float top = box.y + row * r, middle = top + row / 2;
        const bool chosen = std::any_of(rows[r].begin(), rows[r].end(), [](const Item *i) { return i->chosen; });
        const auto ink = [&](const Item &i) {
            const Colour own = look.ownColour ? look.colour : Colour{255, 255, 255, 1}, c = i.empty ? Colour{255, 74, 60, 1} : own;
            return Colour{c.r, c.g, c.b, i.chosen ? 1.f : csgo ? .55f : .45f};
        };
        const size_t strip = out.pieces.size();
        out.pieces.push_back({Piece::kStrip, 0, top + roundf(row * .04f), 0, row - 2 * roundf(row * .04f), {12, 14, 18, look.background * (chosen ? 1.5f : .6f)}, "", 0, !right});
        out.pieces[strip].colour.a = std::min(out.pieces[strip].colour.a, 1.f);

        const int slot = rows[r][0]->slot, digit = std::max(8, static_cast<int>(lroundf((csgo ? 19 : 16) * u)));
        if (slot != before) { Colour c = ink(*rows[r][0]); c.a = chosen ? 1.f : .6f; if (rows[r][0]->empty) c = {255, 255, 255, c.a}; text(std::to_string(slot + 1), digit, 6 * u, middle, c); }
        before = slot;

        float from = 28 * u;
        for (size_t k = 0; k < rows[r].size(); k++) {
            const Item &i = *(right ? rows[r][rows[r].size() - 1 - k] : rows[r][k]);
            const auto [wide, tall] = sizeOf(i.weapon);
            const float bigger = pixel * (i.chosen ? 1.22f : 1);
            const Colour c = ink(i);
            if (i.count > 1) { const std::string many = "x" + std::to_string(i.count); const int letter = std::max(8, static_cast<int>(lroundf(14 * u))); text(many, letter, from, middle + row * .2f, c); from += letters::Width(many, letter) + 3 * u; }
            if (wide > 0 && tall > 0) { put({Piece::kShape, 0, roundf(middle - tall * bigger / 2), wide * bigger, tall * bigger, c, i.weapon}, from); from += wide * bigger; }
            else { const int letter = std::max(9, static_cast<int>(lroundf(18 * u))); text(Called(i.weapon), letter, from, middle, c); from += letters::Width(Called(i.weapon), letter); }
            from += 10 * u;
        }
        if (csgo) for (const Item *i : rows[r]) if (i->chosen && sizeOf(i->weapon).first > 0) { const int letter = std::max(9, static_cast<int>(lroundf(18 * u))); text(Called(i->weapon), letter, from + 4 * u, middle, ink(*i)); from += 4 * u + letters::Width(Called(i->weapon), letter); }
        Piece &s = out.pieces[strip];
        const float beyond = std::min(margin, 8 * u);
        s.w = roundf(std::max(from + 70 * u, box.w) + beyond);
        s.x = right ? edge + beyond - s.w : edge - beyond;
    }
    return out;
}

hud::Move weapon_list::MoveGame(const Look &look, const hud::Area &box, float width, float height) {
    const float margin = 10, w = box.w * look.scale, h = box.h * look.scale;
    const float x = look.x < 0 ? std::max(0.f, std::min(box.x, width - margin - w)) : margin + std::max(0.f, width - 2 * margin - w) * look.x;
    const float y = look.y < 0 ? box.y : margin + std::max(0.f, height - 2 * margin - h) * look.y;
    return {roundf(x), roundf(y), look.scale};
}

Colour weapon_list::GameTint(const Look &look, int r, int g, int b) {
    if (!look.ownColour || r <= 0 || g * 5 < r) return {static_cast<float>(r), static_cast<float>(g), static_cast<float>(b), 1};   // red has no ammo left, and green is how much there is
    const float bright = r / 255.f;
    return {look.colour.r * bright, look.colour.g * bright, look.colour.b * bright, 1};
}

Look weapon_list::ReadLook(const Value &value) {
    const auto place = [&](const Setting &s) { const float v = value(s.name); return v == s.Normal() ? -1 : v / 100; };
    Look look{static_cast<int>(value(style.name) + .5f), place(placeX), place(placeY), value(size.name), value(seconds.name), value(background.name) / 255, value(always.name) >= .5f, {value(red.name), value(green.name), value(blue.name), 1}, false, false, false};
    look.ownColour = look.colour.r != red.Normal() || look.colour.g != green.Normal() || look.colour.b != blue.Normal();
    look.plain = look.style == kGameStyle && look.x < 0 && look.y < 0 && look.scale == 1 && !look.ownColour;
    look.corner = look.style == kCs2 && value("hud_style") >= 2.5f;   // CS2's ammo is in the middle
    return look;
}

const std::vector<const char *> &weapon_list::SettingNames() {
    static const std::vector<const char *> names = [] { std::vector<const char *> n; Each([&](const Setting &s) { n.push_back(s.name); }); return n; }();
    return names;
}

void weapon_list::SetEngine(const cl_enginefunc_t *engine) { g_engine = engine; }
void weapon_list::SetWeapons(int bits) { g_bits = bits; }

void weapon_list::Register() {
    Each([](Setting &s) { s.Register(g_engine); });
    const std::pair<const char *, void (*)()> commands[] = {{"weapons_help", ShowSettings}, {"weapons_reset", ResetSettings}, {"weapons_color", ColourAll}};
    for (const auto &c : commands) g_engine->pfnAddCommand(const_cast<char *>(c.first), c.second);
}

void weapon_list::WrapEngine(cl_enginefunc_t *list) {
    g_next = *list;
    if (!list->pfnSPR_GetList || !list->pfnSPR_Set || !list->pfnSPR_DrawAdditive || !list->pfnFillRGBA || !list->pfnHookUserMsg || !list->GetClientTime || !list->pfnGetCvarFloat) return;
    list->pfnSPR_GetList = GetList;
    list->pfnSPR_Set = SetSprite;
    list->pfnSPR_DrawAdditive = DrawPicture;
    list->pfnFillRGBA = FillRGBA;
    list->pfnHookUserMsg = HookMessage;
}

void weapon_list::BeforeRedraw() {
    g_screen = {};
    g_screen.iSize = sizeof g_screen;
    g_look = ReadLook(Now);
    g_open = g_listed = g_pickups = false;
    g_chosenSlot = g_chosenNth = -1;
    g_drawn.clear();
    g_on = !g_look.plain && !g_known.empty() && g_engine->pfnGetScreenInfo(&g_screen) && g_screen.iHeight >= 100 && gl2d::Context();
    g_showing = g_on && Solid() > 0;
}

void weapon_list::AfterRedraw(bool intermission) {
    if (!g_on) return;
    g_on = false;
    const float width = static_cast<float>(g_screen.iWidth), height = static_cast<float>(g_screen.iHeight);
    if (g_look.style == kGameStyle) { if (!g_drawn.empty()) DrawGame(width, height); }
    else if (const float solid = g_listed ? 1 : intermission ? 0 : Solid(); solid > 0) DrawOxet(width, height, solid);
    if (g_set.sprite) g_engine->pfnSPR_Set(g_set.sprite, g_set.r, g_set.g, g_set.b);
}
