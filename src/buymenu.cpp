#include "buymenu.h"
#include "engine_files.h"
#include "gl_2d.h"
#include "letters.h"
#include "setting.h"
#include "usercmd.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>
#undef clamp   // the SDK has a macro with this name

using gl2d::gl;

namespace {
using namespace buymenu;
constexpr float kPi = 3.14159265f;
const cl_enginefunc_t *g_engine;

Setting style{"buymenu_style", "0", 0, 3, "0 is CS 1.6, 1 a list for the number keys, 2 the CS:GO wheel, 3 the CS2 columns"};
Setting size{"buymenu_scale", "1", .6f, 1.5f, "size"};
Setting background{"buymenu_background", "200", 0, 255, "how dark the wheel and the columns are"};
Setting red{"buymenu_red", "255", 0, 255, "colour"};
Setting green{"buymenu_green", "176", 0, 255, "colour"};
Setting blue{"buymenu_blue", "0", 0, 255, "colour"};
Setting *const kAll[] = {&style, &size, &background, &red, &green, &blue};
float Now(const char *name) { const Setting *s = Setting::Find(name); return s ? s->Get() : 0; }

// ---------- what can be chosen ----------
struct Group { const char *name; std::vector<Kind> kinds; };
const std::vector<Group> &Groups(int which) {
    static const std::vector<Group> list = {{"Pistols", {kPistols}}, {"Shotguns", {kShotguns}}, {"Submachine guns", {kSmgs}}, {"Rifles", {kRifles}}, {"Machine guns", {kMachineGuns}}, {"Primary ammo", {kPrimaryAmmo}}, {"Secondary ammo", {kSecondaryAmmo}}, {"Equipment", {kEquipment, kGrenades}}};
    static const std::vector<Group> wheel = {{"Pistols", {kPistols}}, {"Heavy", {kShotguns, kMachineGuns}}, {"SMGs", {kSmgs}}, {"Rifles", {kRifles}}, {"Gear", {kEquipment}}, {"Grenades", {kGrenades}}};
    static const std::vector<Group> columns = {{"Equipment", {kEquipment, kPrimaryAmmo, kSecondaryAmmo}}, {"Pistols", {kPistols}}, {"Mid-tier", {kSmgs, kShotguns, kMachineGuns}}, {"Rifles", {kRifles}}, {"Grenades", {kGrenades}}};
    return which == kWheel ? wheel : which == kColumns ? columns : list;
}
std::vector<int> In(const Group &group, bool ct) {
    std::vector<int> out;
    const auto &all = Items();
    const auto add = [&](const auto &wanted) { for (size_t i = 0; i < all.size(); i++) if (wanted(all[i].kind) && (!all[i].team || all[i].team == (ct ? 2 : 1))) out.push_back(static_cast<int>(i)); };
    if (group.kinds.size() == 2 && group.kinds[0] == kEquipment) add([](Kind k) { return k == kEquipment || k == kGrenades; });   // the game mixes these, so its order counts
    else for (const Kind k : group.kinds) add([&](Kind is) { return is == k; });
    return out;
}

Colour Faded(Colour c, float a) { c.a *= a; return c; }
constexpr Colour kWhite{255, 255, 255, 1}, kDark{14, 14, 14, 1}, kGrey{158, 158, 158, 1}, kShort{255, 104, 88, 1}, kPlate{12, 14, 18, 1};
std::string Dollars(int n) { return "$" + std::to_string(n); }

struct Builder {
    Layout &out;
    float u;                              // one 768th of the screen's height, times the chosen size
    float shadow;
    int Tall(float units) const { return std::max(9, static_cast<int>(lroundf(units * u))); }
    void Box(float x, float y, float w, float h, Colour c) { out.pieces.push_back({Piece::kBox, roundf(x), roundf(y), roundf(w), roundf(h), c}); }
    void Ring(float x, float y, float inner, float outer, float from, float to, Colour c) { out.pieces.push_back({Piece::kRing, x, y, inner, outer, c, from, to}); }
    // side: 0 starts at x, .5 is around it, 1 ends there
    float Text(const std::string &t, float x, float y, int tall, Colour c, float side = 0, bool shaded = true) {
        const float w = static_cast<float>(letters::Width(t, tall));
        out.pieces.push_back({Piece::kText, roundf(x - w * side), roundf(y), w, static_cast<float>(tall), c, 0, 0, t, tall, shaded ? shadow : 0});
        return w;
    }
    void Picture(const Item &item, float x, float y, float w, float h, float solid) {
        Piece p{Piece::kPicture, x, y, w, h, {255, 255, 255, solid}};
        p.item = &item;
        if (item.picture) out.pieces.push_back(p);
    }
};

bool Under(const Spot &s, float x, float y) {
    if (!s.ring) return x >= s.x && y >= s.y && x < s.x + s.w && y < s.y + s.h;
    const float dx = x - s.x, dy = y - s.y, far_ = sqrtf(dx * dx + dy * dy);
    float around = atan2f(dx, -dy);
    if (around < s.from) around += 2 * kPi;
    return far_ >= s.w && around < s.to;   // also further out, so a big move of the mouse still chooses
}
bool Short(const Item &item, const State &state) { return state.money >= 0 && item.price > state.money; }

// Only words, on the left. You keep playing while it is open.
void ArrangeList(Builder &b, const Look &look, const State &state, float height) {
    const auto &groups = Groups(kList);
    const int tall = b.Tall(15);
    const float line = roundf(tall * 1.45f), left = roundf(std::max(44 * b.u, 48.f)), number = left + letters::Width("0. ", tall);
    struct Row { std::string text; const Item *item; Spot spot; };
    std::vector<Row> rows;
    const auto spot = [&](int does, int which, int key) { return Spot{static_cast<decltype(Spot::does)>(does), which, key}; };
    std::string title = "Buy item";
    if (state.group < 0) {
        for (size_t i = 0; i < groups.size(); i++) {
            const bool ammo = groups[i].kinds[0] == kPrimaryAmmo || groups[i].kinds[0] == kSecondaryAmmo;   // nothing to choose there
            rows.push_back({groups[i].name, nullptr, ammo ? spot(Spot::kBuy, In(groups[i], state.ct)[0], static_cast<int>(i) + 1) : spot(Spot::kOpen, static_cast<int>(i), static_cast<int>(i) + 1)});
        }
    } else {
        const Group &group = groups[state.group];
        title = std::string("Buy ") + group.name;
        title[4] = static_cast<char>(tolower(title[4]));
        int key = 0;
        for (const int i : In(group, state.ct)) {
            const Item &item = Items()[i];
            rows.push_back({strcmp(item.name, item.brief) ? std::string(item.name) + " (" + item.brief + ")" : item.name, &item, spot(Spot::kBuy, i, ++key)});
        }
    }
    float widest = 0;
    for (const Row &r : rows) widest = std::max(widest, static_cast<float>(letters::Width(r.text, tall)));
    const float end = number + widest + tall * 5;
    float y = roundf((height - line * (rows.size() + 4)) / 2);
    b.Text(title, left, y, tall, look.colour);
    y += line * 2;
    for (Row &r : rows) {
        const bool poor = r.item && Short(*r.item, state);
        b.Text(std::to_string(r.spot.key) + ".", left, y, tall, look.colour);
        b.Text(r.text, number, y, tall, poor ? kGrey : kWhite);
        if (r.item && r.item->price) b.Text(Dollars(r.item->price), end, y, tall, poor ? kShort : kWhite, 1);
        b.out.spots.push_back(r.spot);
        y += line;
    }
    y += line;
    b.Text("0.", left, y, tall, look.colour);
    b.Text(state.group < 0 ? "Exit" : "Back", number, y, tall, kWhite);
    b.out.spots.push_back(spot(Spot::kBack, 0, 0));
}

void ArrangeWheel(Builder &b, const Look &look, const State &state, float width, float height) {
    const auto &groups = Groups(kWheel);
    const float u = b.u, outer = 262 * u, inner = 116 * u, cx = roundf(width / 2), cy = roundf(height / 2 - 24 * u);
    std::vector<int> items;
    if (state.group >= 0) items = In(groups[state.group], state.ct);
    const int parts = static_cast<int>(state.group < 0 ? groups.size() : items.size()), n = std::max(parts, 3);
    const Colour plate = Faded(kPlate, look.background);
    const float each = 2 * kPi / n, gap = 2.f * u / outer;
    // First what can be chosen, so it is known what the pointer is over.
    for (int i = 0; i < parts; i++) b.out.spots.push_back({state.group < 0 ? Spot::kOpen : Spot::kBuy, state.group < 0 ? i : items[i], i + 1, true, cx, cy, inner, outer, (i - .5f) * each, (i + .5f) * each});
    const float foot = cy + outer + 14 * u, high = 28 * u;
    struct Foot { std::string text; int key; Spot spot; float w; };
    std::vector<Foot> feet;
    for (size_t i = 0; i < Items().size(); i++) if (Items()[i].kind == kPrimaryAmmo || Items()[i].kind == kSecondaryAmmo) feet.push_back({Items()[i].name, Items()[i].kind == kPrimaryAmmo ? 8 : 9, {Spot::kBuy, static_cast<int>(i)}, 0});
    feet.push_back({state.group < 0 ? "Close" : "Back", 0, {Spot::kBack, 0}, 0});
    const int small = b.Tall(12.5f);
    float all = -8 * u;
    for (Foot &f : feet) { f.w = roundf(letters::Width(f.text, small) + 40 * u); all += f.w + 8 * u; }
    float x = roundf(cx - all / 2);
    for (Foot &f : feet) { b.out.spots.push_back({f.spot.does, f.spot.which, f.key, false, x, foot, f.w, high}); x += f.w + roundf(8 * u); }
    auto &spots = b.out.spots;
    for (size_t i = spots.size(); i-- > 0;) if (Under(spots[i], state.x, state.y)) { b.out.over = static_cast<int>(i); break; }   // the ones below the wheel are last, and win

    b.Ring(cx, cy, 0, inner - 5 * u, 0, 2 * kPi, plate);
    const int name = b.Tall(13), money = b.Tall(24);
    for (int i = 0; i < n; i++) {
        const bool used = i < parts, over = used && b.out.over == i;
        const Item *item = used && state.group >= 0 ? &Items()[items[i]] : nullptr;
        const bool poor = item && Short(*item, state);
        b.Ring(cx, cy, inner, outer, (i - .5f) * each + gap, (i + .5f) * each - gap, over ? Faded(look.colour, poor ? .45f : .92f) : used ? plate : Faded(plate, .45f));
        if (!used) continue;
        const float s = sinf(i * each), c = -cosf(i * each), px = cx + s * 196 * u, py = cy + c * 196 * u;
        const Colour ink = over && !poor ? kDark : poor ? kGrey : kWhite;
        b.Picture(item ? *item : Items()[In(groups[i], state.ct)[0]], px - 48 * u, py - 38 * u, 96 * u, 36 * u, poor ? .4f : 1);
        b.Text(item ? item->brief : groups[i].name, px, py + 2 * u, name, ink, .5f, !over);
        if (item) b.Text(Dollars(item->price), px, py + 19 * u, small, poor ? kShort : over ? kDark : look.colour, .5f, !over);
        b.Text(std::to_string(i + 1), cx + s * 127 * u, cy + c * 127 * u - small * .6f, small, over ? kDark : look.colour, .5f, !over);
    }
    for (size_t i = 0; i < feet.size(); i++) {
        const Spot &s = spots[parts + i];
        const bool over = b.out.over == static_cast<int>(parts + i);
        b.Box(s.x, s.y, s.w, s.h, over ? Faded(look.colour, .92f) : plate);
        const float ty = s.y + (s.h - small * 1.2f) / 2;
        b.Text(std::to_string(s.key), s.x + 10 * u, ty, small, over ? kDark : look.colour, 0, !over);
        b.Text(feet[i].text, s.x + 28 * u, ty, small, over ? kDark : kWhite, 0, !over);
    }
    // In the middle: your money, or what you would have left.
    const Item *chosen = b.out.over >= 0 && b.out.over < parts && state.group >= 0 ? &Items()[items[b.out.over]] : nullptr;
    if (state.money >= 0) b.Text(Dollars(state.money), cx, cy - 26 * u, money, look.colour, .5f);
    std::string below = state.group < 0 ? "Choose a type" : groups[state.group].name;
    Colour ink = kWhite;
    if (chosen && state.money >= 0) {
        const int left = state.money - chosen->price;
        below = left < 0 ? Dollars(-left) + " short" : Dollars(left) + " left";
        if (left < 0) ink = kShort;
    }
    b.Text(below, cx, cy + 8 * u, name, ink, .5f);
}

void ArrangeColumns(Builder &b, const Look &look, const State &state, float width, float height) {
    const auto &groups = Groups(kColumns);
    const float u = b.u, wide = 164 * u, tall = 58 * u, space = 6 * u, edge = 14 * u, head = 40 * u, title = 26 * u, foot = 30 * u;
    size_t most = 0;
    std::vector<std::vector<int>> items;
    for (const Group &g : groups) { items.push_back(In(g, state.ct)); most = std::max(most, items.back().size()); }
    const float w = wide * groups.size() + space * (groups.size() - 1) + 2 * edge, h = head + title + most * (tall + space) + foot + edge;
    const float x0 = roundf((width - w) / 2), y0 = roundf((height - h) / 2);
    auto &spots = b.out.spots;
    const int name = b.Tall(12), small = b.Tall(11.5f), money = b.Tall(21);
    const std::string back = state.group < 0 ? "Close" : "Back";
    const float backWide = letters::Width(back, name) + 36 * u;
    spots.push_back({Spot::kBack, 0, 0, false, x0 + w - edge - backWide, y0 + 8 * u, backWide, 26 * u});
    for (size_t g = 0; g < groups.size(); g++) {
        const float x = x0 + edge + g * (wide + space);
        spots.push_back({Spot::kOpen, static_cast<int>(g), state.group < 0 ? static_cast<int>(g) + 1 : -1, false, x, y0 + head, wide, title - 3 * u});
        for (size_t i = 0; i < items[g].size(); i++) spots.push_back({Spot::kBuy, items[g][i], state.group == static_cast<int>(g) ? static_cast<int>(i) + 1 : -1, false, x, y0 + head + title + i * (tall + space), wide, tall});
    }
    for (size_t i = 0; i < spots.size(); i++) if (Under(spots[i], state.x, state.y)) b.out.over = static_cast<int>(i);

    b.Box(x0, y0, w, h, Faded(kPlate, look.background));
    if (state.money >= 0) b.Text(Dollars(state.money), x0 + edge, y0 + 9 * u, money, look.colour);
    int column = -1, row = 0;
    const Item *chosen = nullptr;
    for (size_t n = 0; n < spots.size(); n++) {
        const Spot &s = spots[n];
        const bool over = b.out.over == static_cast<int>(n);
        if (s.does == Spot::kBack) {
            if (over) b.Box(s.x, s.y, s.w, s.h, Faded(look.colour, .92f));
            b.Text("0", s.x + 10 * u, s.y + 5 * u, name, over ? kDark : look.colour, 0, !over);
            b.Text(back, s.x + 26 * u, s.y + 5 * u, name, over ? kDark : kWhite, 0, !over);
            continue;
        }
        if (s.does == Spot::kOpen) {
            column = s.which; row = 0;
            const bool open = state.group == column;
            if (over || open) b.Box(s.x, s.y, s.w, s.h, Faded(look.colour, over ? .92f : .25f));
            b.Text(std::to_string(column + 1), s.x + 8 * u, s.y + 4 * u, name, over ? kDark : look.colour, 0, !over);
            b.Text(groups[column].name, s.x + 24 * u, s.y + 4 * u, name, over ? kDark : kWhite, 0, !over);
            continue;
        }
        const Item &item = Items()[s.which];
        const bool poor = Short(item, state), rest = state.group >= 0 && state.group != column;   // you are choosing in another column
        const float solid = rest && !over ? .5f : 1;
        row++;
        if (over) chosen = &item;
        b.Box(s.x, s.y, s.w, s.h, over ? Faded(look.colour, poor ? .45f : .92f) : Faded({255, 255, 255, 1}, .09f * solid));
        const Colour ink = over && !poor ? kDark : poor ? kGrey : kWhite;
        b.Picture(item, s.x + 26 * u, s.y + 5 * u, s.w - 34 * u, 30 * u, (poor ? .4f : 1) * solid);
        b.Text(std::to_string(row), s.x + 8 * u, s.y + 5 * u, small, Faded(over ? kDark : look.colour, solid), 0, !over);
        b.Text(item.brief, s.x + 8 * u, s.y + s.h - 19 * u, small, Faded(ink, solid), 0, !over);
        if (item.price) b.Text(Dollars(item.price), s.x + s.w - 8 * u, s.y + s.h - 19 * u, small, Faded(poor ? kShort : over ? kDark : look.colour, solid), 1, !over);
    }
    std::string says = state.group < 0 ? "Press the number of a column, then of an item. Or click." : "Press the number of an item, or 0 to go back.";
    Colour ink = kWhite;
    if (chosen) {
        says = chosen->name;
        if (chosen->price && state.money >= 0) {
            const int left = state.money - chosen->price;
            says += left < 0 ? ", " + Dollars(-left) + " short" : ", " + Dollars(left) + " left after buying";
            if (left < 0) ink = kShort;
        }
    }
    b.Text(says, x0 + edge, y0 + h - foot + 1 * u, name, ink);
}

// How the game's own window looks, more or less. Only the example draws this. The real one is the game's.
void ArrangeGame(Builder &b, const State &state, float width, float height) {
    const Colour amber{255, 176, 0, 1};
    const float x = width * .08f, y = height * .1f, w = width * .84f, h = height * .76f, u = b.u;
    b.Box(x, y, w, h, {0, 0, 0, .62f});
    b.Text("Buy rifles", x + 24 * u, y + 16 * u, b.Tall(24), amber);
    b.Box(x + 24 * u, y + 56 * u, w - 48 * u, std::max(1.f, 1.5f * u), Faded(amber, .5f));
    int key = 0;
    const Item *shown = nullptr;
    for (const int i : In(Groups(kList)[3], state.ct)) {
        const Item &item = Items()[i];
        const float top = y + (76 + 38 * key++) * u;
        const bool over = key == 3;
        if (over) shown = &item;
        b.Box(x + 24 * u, top, 290 * u, 30 * u, over ? Faded(amber, .9f) : Colour{0, 0, 0, .45f});
        b.Text(std::to_string(key) + "  " + item.name, x + 36 * u, top + 6 * u, b.Tall(14), over ? kDark : Short(item, state) ? kGrey : amber, 0, false);
    }
    if (shown) { b.Picture(*shown, x + 350 * u, y + 90 * u, w - 400 * u, 130 * u, 1); b.Text("Price:  " + Dollars(shown->price), x + 370 * u, y + 250 * u, b.Tall(16), amber); }
}

// ---------- when it is open, and what it sends ----------
cl_enginefunc_t g_next;                   // what was in the list before us
void (*g_buy)();                          // the game's own buy command
struct { bool open = false, inZone = false; State state; } g_menu;
bool g_zone, g_held[256];                 // the sign with the shopping cart is showing. Keys that went to the menu
bool g_dead[33];
int g_teams[33], g_money = -1;
int g_width = 640, g_height = 480;

int Me() { const cl_entity_t *me = g_engine->GetLocalPlayer(); return me && me->index > 0 && me->index < 33 ? me->index : 0; }
// Without OpenGL only the list can be drawn.
Look Look_() { Look look = ReadLook(Now); if (look.style > kList && !gl2d::Context()) look.style = kList; return look; }
void Server(const char *command) { g_engine->pfnServerCmd(const_cast<char *>(command)); }

void Close(bool tell = true) {
    if (!g_menu.open) return;
    g_menu.open = false;
    if (tell) Server("client_buy_close\n");
}
void Open(int kind = -1) {
    const int which = Look_().style;
    g_menu.open = true; g_menu.inZone = g_zone;
    g_menu.state = {};
    g_menu.state.x = g_width / 2.f; g_menu.state.y = g_height / 2.f;
    const auto &groups = Groups(which);
    for (size_t i = 0; kind >= 0 && i < groups.size(); i++) if (std::find(groups[i].kinds.begin(), groups[i].kinds.end(), kind) != groups[i].kinds.end()) { g_menu.state.group = static_cast<int>(i); break; }
}
State Current() {
    State s = g_menu.state;
    s.money = g_money; s.ct = g_teams[Me()] == 2;
    return s;
}

// The same two things the game checks before it opens its own.
void OnBuy() {
    if (Now("buymenu_style") < .5f) { Close(); if (g_buy) g_buy(); return; }
    if (g_menu.open) { Close(); return; }
    if (!g_zone || g_dead[Me()]) return;
    Open();
    Server("client_buy_open\n");
}

void Choose(const Spot &spot) {
    switch (spot.does) {
    case Spot::kOpen: g_menu.state.group = g_menu.state.group == spot.which ? -1 : spot.which; break;
    case Spot::kBack: if (g_menu.state.group < 0) Close(); else g_menu.state.group = -1; break;
    case Spot::kBuy: {
        const Item &item = Items()[spot.which];
        // Without the money the server says so itself, like it always does. Then the list stays, so you can take something else.
        if (Look_().style == kList && !Short(item, Current())) Close();
        Server(item.command);
    }
    }
}

int AddCommand(char *name, void (*run)()) {
    if (!name || !run || strcmp(name, "buy")) return reinterpret_cast<int (*)(char *, void (*)())>(g_next.pfnAddCommand)(name, run);
    g_buy = run;
    return reinterpret_cast<int (*)(char *, void (*)())>(g_next.pfnAddCommand)(name, OnBuy);
}

constexpr const char *kMessages[] = {"InitHUD", "ResetHUD", "StatusIcon", "Money", "TeamInfo", "ScoreAttrib", "VGUIMenu", "ShowMenu", "BuyClose"};
pfnUserMsgHook g_originals[std::size(kMessages)];
bool Listen(int which, const uint8_t *data, int bytes) {   // false: the game's own must not see it
    const std::string name = kMessages[which];
    const auto text = [&](int at) { std::string s; while (at < bytes && data[at]) s += static_cast<char>(data[at++]); return s; };
    if (name == "InitHUD") { Close(false); g_zone = false; g_money = -1; for (bool &d : g_dead) d = false; }
    else if (name == "ResetHUD") g_zone = false;
    else if (name == "BuyClose") Close(false);
    else if (name == "StatusIcon" && bytes >= 2) { if (text(1) == "buyzone") g_zone = data[0] != 0; }
    else if (name == "Money" && bytes >= 4) { int m; memcpy(&m, data, 4); g_money = std::max(0, m); }
    else if (name == "TeamInfo" && bytes >= 2) { const std::string t = text(1); if (data[0] < 33) g_teams[data[0]] = t == "TERRORIST" ? 1 : t == "CT" ? 2 : 0; }
    else if (name == "ScoreAttrib" && bytes >= 2) { if (data[0] < 33) g_dead[data[0]] = data[1] & 1; }
    else if (name == "ShowMenu") Close();     // the number keys belong to that one now
    else if (name == "VGUIMenu" && bytes >= 1) {
        // A server can open the buy menu too: 28 is the start, 29 to 34 are its parts. buyequip does that.
        constexpr int kParts[] = {-1, kPistols, kShotguns, kRifles, kSmgs, kMachineGuns, kEquipment};
        if (data[0] >= 28 && data[0] <= 34 && Now("buymenu_style") >= .5f) { Open(kParts[data[0] - 28]); return false; }
        Close();
    }
    return true;
}
template <int N> int OnMessage(const char *name, int bytes, void *buffer) {
    if (!Listen(N, static_cast<const uint8_t *>(buffer), buffer ? bytes : 0)) return 1;
    return g_originals[N] ? g_originals[N](name, bytes, buffer) : 1;
}
template <size_t... N> pfnUserMsgHook HookOf(size_t which, std::index_sequence<N...>) { constexpr pfnUserMsgHook all[] = {OnMessage<static_cast<int>(N)>...}; return all[which]; }
int HookMessage(char *name, pfnUserMsgHook hook) {
    for (size_t i = 0; name && hook && i < std::size(kMessages); i++) if (!strcmp(name, kMessages[i])) {
        g_originals[i] = hook;
        return g_next.pfnHookUserMsg(name, HookOf(i, std::make_index_sequence<std::size(kMessages)>{}));
    }
    return g_next.pfnHookUserMsg(name, hook);
}

// ---------- drawing ----------
std::map<const Item *, std::pair<GLuint, Picture>> g_pictures;
HGLRC g_context;
const std::pair<GLuint, Picture> &Ready(const Item &item) {
    const auto [at, made] = g_pictures.try_emplace(&item);
    if (!made) return at->second;
    Picture &p = at->second.second;
    if (!ReadPicture(EngineLoader(g_engine), item, p)) return at->second;
    gl.glGenTextures(1, &at->second.first);
    gl2d::SmoothTexture(at->second.first);
    gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, p.width, p.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, p.pixels.data());
    p.pixels = {};   // the graphics card has them now
    return at->second;
}
void Ink(Colour c, float solid = 1) { const float a = c.a * solid; gl.glColor4f(c.r / 255 * a, c.g / 255 * a, c.b / 255 * a, a); }

void DrawRing(const Piece &p) {
    // Its edges fade out over one pixel, which makes them smooth.
    const float radius[] = {std::max(0.f, p.w - .5f), p.w + .5f, p.h - .5f, p.h + .5f}, across[] = {p.w > 0 ? 0.f : 1.f, 1, 1, 0};
    const bool whole = p.to - p.from > 2 * kPi - .001f;
    const int steps = std::max(8, static_cast<int>((p.to - p.from) * p.h / 6));
    const float soft = whole ? 0 : .5f / p.h;
    std::vector<std::pair<float, float>> around;   // the angle, and how solid it is there
    if (!whole) around.push_back({p.from - soft, 0.f});
    for (int i = 0; i <= steps; i++) around.push_back({p.from + soft + (p.to - p.from - 2 * soft) * i / steps, 1.f});
    if (!whole) around.push_back({p.to + soft, 0.f});
    gl.glBegin(GL_QUADS);
    for (size_t i = 0; i + 1 < around.size(); i++) for (int r = 0; r < 3; r++) {
        const auto corner = [&](size_t a, int q) { Ink(p.colour, around[a].second * across[q]); gl.glVertex2f(p.x + sinf(around[a].first) * radius[q], p.y - cosf(around[a].first) * radius[q]); };
        corner(i, r); corner(i + 1, r); corner(i + 1, r + 1); corner(i, r + 1);
    }
    gl.glEnd();
}

void DrawPointer(float x, float y, float s) {
    constexpr float kShape[][2] = {{0, 0}, {0, 17}, {4, 13.2f}, {6.8f, 19.4f}, {9.6f, 18.2f}, {6.9f, 12.2f}, {12, 12}};
    constexpr int kParts[][3] = {{0, 1, 2}, {0, 2, 5}, {0, 5, 6}, {2, 3, 4}, {2, 4, 5}};
    const auto draw = [&](float dx, float dy, float c) {
        gl.glColor4f(c, c, c, 1);
        gl.glBegin(GL_TRIANGLES);
        for (const auto &t : kParts) for (const int i : t) gl.glVertex2f(x + dx + kShape[i][0] * s, y + dy + kShape[i][1] * s);
        gl.glEnd();
    };
    for (int i = 0; i < 8; i++) draw(sinf(i * kPi / 4) * 1.4f * s, cosf(i * kPi / 4) * 1.4f * s, 0);   // a black edge
    draw(0, 0, 1);
}

void Draw(const Layout &all, bool pointer, HGLRC context) {
    const gl2d::Screen drawing(g_width, g_height);
    if (context != g_context) { g_context = context; g_pictures.clear(); }   // a new one has none of our pictures in it
    letters::Prepare(context);
    for (const Piece &p : all.pieces) {
        switch (p.what) {
        case Piece::kBox:
            gl.glDisable(GL_TEXTURE_2D); Ink(p.colour); gl.glBegin(GL_QUADS);
            gl.glVertex2f(p.x, p.y); gl.glVertex2f(p.x + p.w, p.y); gl.glVertex2f(p.x + p.w, p.y + p.h); gl.glVertex2f(p.x, p.y + p.h);
            gl.glEnd(); break;
        case Piece::kRing: gl.glDisable(GL_TEXTURE_2D); DrawRing(p); break;
        case Piece::kText: gl.glEnable(GL_TEXTURE_2D); letters::Draw(letters::Ready(p.text, p.tall), p.x, p.y, p.shadow, p.colour); break;
        case Piece::kPicture: {
            gl.glEnable(GL_TEXTURE_2D);
            const auto &[texture, picture] = Ready(*p.item);
            if (!texture) break;
            const hud::Area to = Fit(picture, p);
            gl.glBindTexture(GL_TEXTURE_2D, texture); Ink(p.colour); gl.glBegin(GL_QUADS);
            gl.glTexCoord2f(picture.left, picture.top); gl.glVertex2f(to.x, to.y); gl.glTexCoord2f(picture.right, picture.top); gl.glVertex2f(to.x + to.w, to.y);
            gl.glTexCoord2f(picture.right, picture.bottom); gl.glVertex2f(to.x + to.w, to.y + to.h); gl.glTexCoord2f(picture.left, picture.bottom); gl.glVertex2f(to.x, to.y + to.h);
            gl.glEnd(); break;
        }
        }
    }
    gl.glDisable(GL_TEXTURE_2D);
    if (pointer) DrawPointer(roundf(g_menu.state.x), roundf(g_menu.state.y), std::max(1.f, g_height / 1080.f));
}

// ---------- the mouse ----------
bool g_steering;
float g_view[3];
bool UsesMouse() { return g_menu.open && Look_().style > kList; }

// ---------- console ----------
void ShowSettings() {
    g_engine->pfnConsolePrint("\nThe buy menu. Type buymenu_style 1, 2 or 3 for another one. The number keys work in all of them.\n\n");
    for (const Setting *s : kAll) s->Print(g_engine);
    g_engine->pfnConsolePrint("\n  buymenu_color        the colour, for example: buymenu_color 0 255 255\n  buymenu_reset        puts everything back to normal, which is the game's own\n\n");
}
void ResetSettings() {
    for (const Setting *s : kAll) s->Reset(g_engine);
    g_engine->pfnConsolePrint("Buy menu back to the game's own.\n");
}
void ColourAll() { SetColour(g_engine, "buymenu_color", red, green, blue); }
}

const std::vector<Item> &buymenu::Items() {
    static const std::vector<Item> all = {
        {"glock", "9x19mm Sidearm", "Glock", "glock18", 400, kPistols}, {"usp", "K&M .45 Tactical", "USP", "usp45", 500, kPistols}, {"p228", "228 Compact", "P228", "p228", 600, kPistols},
        {"deagle", "Night Hawk .50C", "Desert Eagle", "deserteagle", 650, kPistols}, {"fn57", "ES Five-seveN", "Five-seveN", "fiveseven", 750, kPistols, 2}, {"elites", ".40 Dual Elites", "Dual Elites", "elites", 800, kPistols, 1},
        {"m3", "Leone 12 Gauge Super", "M3", "m3", 1700, kShotguns}, {"xm1014", "Leone YG1265 Auto Shotgun", "XM1014", "xm1014", 3000, kShotguns},
        {"tmp", "Schmidt Machine Pistol", "TMP", "tmp", 1250, kSmgs, 2}, {"mac10", "Ingram MAC-10", "MAC-10", "mac10", 1400, kSmgs, 1}, {"mp5", "K&M Sub-Machine Gun", "MP5", "mp5", 1500, kSmgs}, {"ump45", "K&M UMP45", "UMP45", "ump45", 1700, kSmgs}, {"p90", "ES C90", "P90", "p90", 2350, kSmgs},
        {"galil", "IDF Defender", "Galil", "galil", 2000, kRifles, 1}, {"famas", "Clarion 5.56", "FAMAS", "famas", 2250, kRifles, 2}, {"ak47", "CV-47", "AK-47", "ak47", 2500, kRifles, 1}, {"scout", "Schmidt Scout", "Scout", "scout", 2750, kRifles},
        {"m4a1", "Maverick M4A1 Carbine", "M4A1", "m4a1", 3100, kRifles, 2}, {"aug", "Bullpup", "AUG", "aug", 3500, kRifles, 2}, {"sg552", "Krieg 552", "SG 552", "sg552", 3500, kRifles, 1}, {"sg550", "Krieg 550 Commando", "SG 550", "sg550", 4200, kRifles, 2},
        {"awp", "Magnum Sniper Rifle", "AWP", "awp", 4750, kRifles}, {"g3sg1", "D3/AU-1", "G3SG1", "g3sg1", 5000, kRifles, 1},
        {"m249", "M249", "M249", "m249", 5750, kMachineGuns},
        {"primammo", "Primary ammo", "Primary ammo", nullptr, 0, kPrimaryAmmo}, {"secammo", "Secondary ammo", "Secondary ammo", nullptr, 0, kSecondaryAmmo},
        {"vest", "Kevlar", "Kevlar", "kevlar", 650, kEquipment}, {"vesthelm", "Kevlar + helmet", "Kevlar + helmet", "kevlar_helmet", 1000, kEquipment},
        {"flash", "Flashbang", "Flashbang", "flashbang", 200, kGrenades}, {"hegren", "HE grenade", "HE grenade", "hegrenade", 300, kGrenades}, {"sgren", "Smoke grenade", "Smoke grenade", "smokegrenade", 300, kGrenades},
        {"defuser", "Defuse kit", "Defuse kit", "defuser", 200, kEquipment, 2}, {"nvgs", "Night vision", "Night vision", "nightvision", 1250, kEquipment}, {"shield", "Tactical shield", "Shield", "shield", 2200, kEquipment, 2},
    };
    return all;
}

Look buymenu::ReadLook(const Value &value) {
    return {static_cast<int>(lroundf(value(style.name))), value(size.name), value(background.name) / 255, {value(red.name), value(green.name), value(blue.name), 1}};
}
const std::vector<const char *> &buymenu::SettingNames() {
    static const std::vector<const char *> names = [] { std::vector<const char *> n; for (const Setting *s : kAll) n.push_back(s->name); return n; }();
    return names;
}

Layout buymenu::Arrange(const Look &look, const State &now, float width, float height) {
    Layout out;
    State state = now;
    if (state.group >= static_cast<int>(Groups(look.style).size())) state.group = -1;   // the style was changed while it was open
    // Never bigger than the screen has room for, and never too small to read.
    const float room = look.style == kWheel ? std::min(height / 620, width / 560) : look.style == kColumns ? std::min(height / 580, width / 900) : look.style == kList ? height / 420 : width / 900;
    Builder b{out, std::min(std::max(height / 768 * look.scale, .7f), room), std::max(1.f, roundf(height / 900))};
    if (look.style == kWheel) ArrangeWheel(b, look, state, width, height);
    else if (look.style == kColumns) ArrangeColumns(b, look, state, width, height);
    else if (look.style == kList) ArrangeList(b, look, state, height);
    else ArrangeGame(b, state, width, height);
    return out;
}

bool buymenu::ReadPicture(const rt::Loader &loader, const Item &item, Picture &out) {
    std::vector<uint8_t> f;
    if (!item.picture || !loader(std::string("gfx/vgui/") + item.picture + ".tga", f) || f.size() < 18 || f[1] || (f[2] != 2 && f[2] != 10) || (f[16] != 32 && f[16] != 24)) return false;
    const int w = f[12] | f[13] << 8, h = f[14] | f[15] << 8;
    if (w < 1 || h < 1 || w > 1024 || h > 1024) return false;
    // Valve's pictures are plain. Those in weapon packs are often packed: a count, then one colour to repeat or that many different ones.
    const size_t bytes = f[16] / 8, all = static_cast<size_t>(w) * h;
    std::vector<uint8_t> plain;
    plain.reserve(all * 4);
    for (size_t at = 18 + f[0], n = 0; n < all;) {
        size_t count = all;
        bool repeat = false;
        if (f[2] == 10) {
            if (at >= f.size()) return false;
            repeat = f[at] & 128;
            count = std::min<size_t>((f[at++] & 127) + 1, all - n);
        }
        if (at + (repeat ? 1 : count) * bytes > f.size()) return false;
        for (size_t i = 0; i < count; i++) {
            const uint8_t *in = &f[at + (repeat ? 0 : i * bytes)];
            plain.insert(plain.end(), {in[0], in[1], in[2], bytes == 4 ? in[3] : uint8_t(255)});
        }
        at += (repeat ? 1 : count) * bytes;
        n += count;
    }
    out.width = w; out.height = h;
    out.pixels.resize(static_cast<size_t>(w) * h * 4);
    int left = w, top = h, right = 0, bottom = 0;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        const uint8_t *in = &plain[(static_cast<size_t>(f[17] & 32 ? y : h - 1 - y) * w + x) * 4];
        uint8_t *p = &out.pixels[(static_cast<size_t>(y) * w + x) * 4];
        const float a = in[3] / 255.f;
        // The game's pictures are nearly black, which is hard to see on a dark plate. So they get more light.
        for (int c = 0; c < 3; c++) p[c] = static_cast<uint8_t>(lroundf(255 * powf(in[2 - c] / 255.f, .55f) * a));
        p[3] = in[3];
        if (in[3] > 16) { left = std::min(left, x); top = std::min(top, y); right = std::max(right, x + 1); bottom = std::max(bottom, y + 1); }
    }
    if (right <= left) return false;
    out.left = static_cast<float>(left) / w; out.right = static_cast<float>(right) / w; out.top = static_cast<float>(top) / h; out.bottom = static_cast<float>(bottom) / h;
    return true;
}
hud::Area buymenu::Fit(const Picture &picture, const Piece &p) {
    const float w = (picture.right - picture.left) * picture.width, h = (picture.bottom - picture.top) * picture.height, by = std::min(p.w / w, p.h / h);
    return {p.x + (p.w - w * by) / 2, p.y + (p.h - h * by) / 2, w * by, h * by};
}

void buymenu::SetEngine(const cl_enginefunc_t *engine) { g_engine = engine; }
bool buymenu::IsOpen() { return g_menu.open; }

void buymenu::Register() {
    for (Setting *s : kAll) s->Register(g_engine);
    const std::pair<const char *, void (*)()> commands[] = {{"buymenu_help", ShowSettings}, {"buymenu_reset", ResetSettings}, {"buymenu_color", ColourAll}};
    for (const auto &c : commands) g_engine->pfnAddCommand(const_cast<char *>(c.first), c.second);
}

void buymenu::WrapEngine(cl_enginefunc_t *list) {
    g_next = *list;
    if (!list->pfnAddCommand || !list->pfnHookUserMsg || !list->pfnServerCmd) return;
    list->pfnAddCommand = reinterpret_cast<decltype(list->pfnAddCommand)>(AddCommand);
    list->pfnHookUserMsg = HookMessage;
}

bool buymenu::KeyEvent(int down, int key) {
    constexpr int kEscape = 27, kWheelDown = 239, kLeft = 241, kRight = 242;
    if (key < 0 || key > 255) return false;
    if (!down) return std::exchange(g_held[key], false);   // whoever saw it go down also sees it come up
    if (!g_menu.open) return false;
    const bool mouse = UsesMouse(), digit = key >= '0' && key <= '9';
    if (!digit && key != kEscape && !(mouse && key >= kWheelDown && key <= kRight)) return false;
    g_held[key] = true;
    if (key == kEscape) Close();
    else if (key == kRight) Choose({Spot::kBack, 0, 0});
    else if (digit || key == kLeft) {
        const Layout all = Arrange(Look_(), Current(), static_cast<float>(g_width), static_cast<float>(g_height));
        if (key == kLeft) { if (all.over >= 0) Choose(all.spots[all.over]); }
        else for (const Spot &s : all.spots) if (s.key == key - '0') { Choose(s); break; }
    }
    return true;
}

// The game turns your view with the mouse in here. With a pointer on the screen, what it turned moves the pointer, and your view goes back.
void buymenu::BeforeMove(int active) {
    g_steering = active && UsesMouse() && g_engine->GetViewAngles && g_engine->SetViewAngles;
    if (!g_steering) return;
    g_engine->GetViewAngles(g_view);
    float level[3] = {0, g_view[1], g_view[2]};   // looking straight ahead, so there is room to move both ways
    g_engine->SetViewAngles(level);
}
void buymenu::AfterMove(usercmd_s *command) {
    if (!g_steering) return;
    float now[3];
    g_engine->GetViewAngles(now);
    g_engine->SetViewAngles(g_view);
    if (command) for (int i = 0; i < 3; i++) command->viewangles[i] = g_view[i];
    const auto number = [&](const char *name) { return g_engine->pfnGetCvarFloat(const_cast<char *>(name)); };
    const float speed = number("sensitivity"), yaw = number("m_yaw") * speed, pitch = number("m_pitch") * speed, big = std::max(1.f, g_height / 1080.f);
    float turned = now[1] - g_view[1];
    turned -= 360 * roundf(turned / 360);
    State &s = g_menu.state;
    if (fabsf(yaw) > .0001f) s.x = std::clamp(s.x - turned / yaw * big, 0.f, g_width - 1.f);
    if (fabsf(pitch) > .0001f) s.y = std::clamp(s.y + now[0] / pitch * big, 0.f, g_height - 1.f);
}

void buymenu::AfterRedraw(int intermission) {
    SCREENINFO screen{};
    screen.iSize = sizeof screen;
    if (!g_engine->pfnGetScreenInfo(&screen) || screen.iHeight < 100) return;
    if (g_width != screen.iWidth || g_height != screen.iHeight) { g_width = screen.iWidth; g_height = screen.iHeight; g_menu.state.x = g_width / 2.f; g_menu.state.y = g_height / 2.f; }
    if (!g_menu.open) return;
    const Look look = Look_();
    if (intermission || look.style == kGame || g_dead[Me()] || (g_menu.inZone && !g_zone)) { Close(); return; }
    // Only worked out again when something changed.
    static Layout all;
    static std::vector<float> made;
    const State s = Current();
    std::vector<float> now = {float(look.style), look.scale, look.background, look.colour.r, look.colour.g, look.colour.b, float(s.group), float(s.money), s.ct ? 1.f : 0.f, s.x, s.y, float(g_width), float(g_height)};
    if (now != made) { all = Arrange(look, s, static_cast<float>(g_width), static_cast<float>(g_height)); made = std::move(now); }
    if (const HGLRC context = gl2d::Context()) { Draw(all, look.style > kList, context); return; }
    for (const Piece &p : all.pieces) if (p.what == Piece::kText) {   // without OpenGL the engine writes it, in its own size
        g_engine->pfnDrawSetTextColor(p.colour.r / 255, p.colour.g / 255, p.colour.b / 255);
        g_engine->pfnDrawConsoleString(static_cast<int>(p.x), static_cast<int>(p.y), const_cast<char *>(p.text.c_str()));
    }
}
