#include "hud.h"
#include "gl_2d.h"
#include "setting.h"

#include <algorithm>
#include <cmath>
#include <string>
#undef clamp   // the SDK has a macro with this name

using gl2d::gl;

namespace {
using namespace hud;
const cl_enginefunc_t *g_engine;

Setting style{"hud_style", "0", 0, 1, "0 is the game's own numbers, 1 is Oxet's"};
Setting size{"hud_scale", "1", .5f, 3, "size of everything"};
Setting background{"hud_background", "110", 0, 255, "dark plate behind each part of Oxet's, 0 is none"};
Setting same{"hud_same_color", "1", 0, 1, "1 uses the next three colours for every part"};
Setting red{"hud_red", "255", 0, 255, "colour"};
Setting green{"hud_green", "176", 0, 255, "colour"};
Setting blue{"hud_blue", "64", 0, 255, "colour"};

enum Field { kX, kY, kScale, kAlpha, kRed, kGreen, kBlue, kFields };
#define PART(name, x, y) { \
    {"hud_" name "_x", x, 0, 100, "place: 0 is left, 100 is right"}, {"hud_" name "_y", y, 0, 100, "place: 0 is top, 100 is bottom"}, \
    {"hud_" name "_scale", "1", .5f, 3, "size"}, {"hud_" name "_alpha", "255", 0, 255, "0 is invisible, 255 is solid"}, \
    {"hud_" name "_red", "255", 0, 255, "colour, with hud_same_color 0"}, {"hud_" name "_green", "176", 0, 255, "colour, with hud_same_color 0"}, {"hud_" name "_blue", "64", 0, 255, "colour, with hud_same_color 0"}}
Setting part[kParts][kFields] = {PART("health", "0", "100"), PART("armor", "20", "100"), PART("ammo", "100", "100"), PART("money", "100", "94"), PART("timer", "50", "100")};
#undef PART
constexpr const char *kNames[kParts] = {"health", "armor", "ammo", "money", "timer"};

template <class F> void Each(F f) {
    for (Setting *s : {&style, &size, &background, &same, &red, &green, &blue}) f(*s);
    for (auto &p : part) for (Setting &s : p) f(s);
}

// ---------- reading what the game draws ----------
// The game draws each part as an icon with numbers after it. Oxet knows which pictures those are from the game's own list,
// reads the numbers off them, and leaves them out. So its HUD shows exactly what the game would show, and only when it would.
// If you change the game's own HUD, Oxet holds the same pictures back and draws them again in their new place.
enum Thing { kDigit0, kDigit9 = 9, kCross, kSuit, kHelmet, kDollar, kPlus, kMinus, kStopwatch, kGrenadeIcon, kBombIcon, kOther };
struct Known { std::string file; rect_s at; Thing what; };
std::vector<Known> g_known, g_weapons;                 // from hud.txt, and from the weapons' own lists
std::vector<std::pair<HSPRITE, std::string>> g_files;  // which file each picture number is

cl_enginefunc_t g_next;    // what was in the list before us
enum { kOff, kOxet, kGame } g_mode;   // for this frame: nothing to do, draw Oxet's, or draw the game's own changed
Look g_look;
bool g_changed[kParts];    // the parts of the game's own HUD that Oxet has to draw
SCREENINFO g_screen;
State g_state;
struct { HSPRITE sprite; std::string file; int r, g, b; } g_held;
enum Group { kNone, kInHealth, kInArmor, kInAmmo, kInMoney, kInChange, kInTimer } g_group;
struct { bool any, clip, colon, done; int first, y; } g_ammo;
// One thing the game drew that belongs to the HUD: a picture, the line in the ammo, or the timer's colon.
struct Piece {
    Part part;
    bool change;            // it belongs to the "+300" next to the money
    enum { kPicture, kLine, kColon } kind;
    int x, y, w, h;
    HSPRITE sprite;
    int frame, r, g, b, a;
    rect_s from;
};
std::vector<Piece> g_pieces;
int g_digitTall = 25, g_timerY, g_moneyY, g_changeSign;

HSPRITE LoadSprite(const char *name) {
    const HSPRITE sprite = g_next.pfnSPR_Load(name);
    std::erase_if(g_files, [&](const auto &f) { return f.first == sprite; });
    if (sprite && name) g_files.emplace_back(sprite, name);
    return sprite;
}

client_sprite_t *GetList(char *path, int *count) {
    client_sprite_t *list = g_next.pfnSPR_GetList(path, count);
    if (!list || !count || !path) return list;
    const std::string name = path;
    const auto add = [](std::vector<Known> &to, const client_sprite_t &s, Thing what) { to.push_back({std::string("sprites/") + s.szSprite + ".spr", {s.rc.left, s.rc.right, s.rc.top, s.rc.bottom}, what}); };
    if (name == "sprites/hud.txt") {
        g_known.clear();
        const std::pair<const char *, Thing> icons[] = {{"cross", kCross}, {"suit_full", kSuit}, {"suit_empty", kSuit}, {"suithelmet_full", kHelmet}, {"suithelmet_empty", kHelmet}, {"dollar", kDollar}, {"plus", kPlus}, {"minus", kMinus}, {"stopwatch", kStopwatch}};
        for (int i = 0; i < *count; i++) {
            const char *n = list[i].szName;
            if (!strncmp(n, "number_", 7) && n[7] >= '0' && n[7] <= '9' && !n[8]) add(g_known, list[i], static_cast<Thing>(n[7] - '0'));
            for (const auto &icon : icons) if (!strcmp(n, icon.first)) add(g_known, list[i], icon.second);
        }
    } else for (const char *weapon : {"hegrenade", "flashbang", "smokegrenade", "c4"}) {
        if (name != std::string("sprites/weapon_") + weapon + ".txt") continue;
        for (int i = 0; i < *count; i++) if (!strcmp(list[i].szName, "ammo")) add(g_weapons, list[i], weapon[0] == 'c' ? kBombIcon : kGrenadeIcon);
    }
    return list;
}

Thing Which(const std::vector<Known> &from, const rect_s &r) {
    for (const Known &k : from) {
        if (k.file != g_held.file || r.left != k.at.left || r.right != k.at.right || r.bottom != k.at.bottom) continue;
        // The full suit is drawn over the empty one, cut off at the top, to show how much is left.
        if (r.top == k.at.top || ((k.what == kSuit || k.what == kHelmet) && r.top > k.at.top)) return k.what;
    }
    return kOther;
}

void Colouring(Reading &to) {
    to.mood = MoodOf(g_held.r, g_held.g, g_held.b);
    if (to.mood == Reading::kNormal) to.flash = (std::max({g_held.r, g_held.g, g_held.b}) - 100) / 155.f;   // from 100 up to 255 right after a change
}

bool Digit(int n, int y, int tall) {   // is it one of ours?
    const auto put = [&](int &to) { to = std::min(to * 10 + n, 99999999); };
    g_digitTall = tall;
    switch (g_group) {
    case kInHealth: put(g_state.part[kHealth].number); return true;
    case kInArmor: put(g_state.part[kArmor].number); return true;
    case kInMoney: put(g_state.part[kMoney].number); return true;
    case kInChange: put(g_state.change.number); return true;
    case kInTimer: if (g_ammo.colon) put(g_state.part[kTimer].second); else put(g_state.part[kTimer].number); return true;
    default: break;
    }
    // Numbers without an icon before them, low on the screen: the ammo, whose icon comes last.
    if (g_ammo.done || y < g_screen.iHeight - 4 * tall) return false;
    Reading &a = g_state.part[kAmmo];
    if (g_group != kInAmmo) { g_group = kInAmmo; g_ammo.y = y; a.shown = true; Colouring(a); }
    if (y != g_ammo.y) return false;
    put(a.second >= 0 ? a.second : a.number);
    return true;
}

// True if this picture belongs to one of the parts.
bool Take(int x, int y, const rect_s *r) {
    if (!r) { g_group = kNone; return false; }
    const Thing what = Which(g_known, *r);
    if (what <= kDigit9) return Digit(what, y, r->bottom - r->top);
    const auto start = [&](Group group, Part p) {
        if (g_group != group) { g_state.part[p] = {}; g_state.part[p].shown = true; Colouring(g_state.part[p]); }
        g_group = group;
        return true;
    };
    if (g_group == kInAmmo && what == kOther) {
        g_group = kNone; g_ammo.done = true;
        if (abs(y - g_ammo.y) > g_digitTall || x < g_screen.iWidth / 2) return false;
        const Thing icon = Which(g_weapons, *r);
        g_state.part[kAmmo].icon = icon == kBombIcon ? 2 : icon == kGrenadeIcon ? 1 : 0;
        return true;
    }
    switch (what) {
    case kCross: return start(kInHealth, kHealth);
    case kSuit: case kHelmet: start(kInArmor, kArmor); g_state.part[kArmor].icon = what == kHelmet; return true;
    case kDollar: g_moneyY = y; return start(kInMoney, kMoney);
    case kStopwatch: g_timerY = y; g_ammo.colon = false; return start(kInTimer, kTimer);
    case kPlus: case kMinus:
        if (g_group != kInMoney) break;
        g_group = kInChange; g_changeSign = what == kPlus ? 1 : -1;
        g_state.change = {true, 0, std::max({g_held.r, g_held.g, g_held.b}) / 255.f};
        return true;
    default: break;
    }
    g_group = kNone;
    return false;
}

void SetSprite(HSPRITE sprite, int r, int g, int b) {
    if (g_mode != kOff) {
        const auto file = std::find_if(g_files.begin(), g_files.end(), [&](const auto &f) { return f.first == sprite; });
        g_held = {sprite, file == g_files.end() ? std::string() : file->second, r, g, b};
    }
    g_next.pfnSPR_Set(sprite, r, g, b);
}
Part PartOf(Group group) {
    switch (group) {
    case kInHealth: return kHealth;
    case kInArmor: return kArmor;
    case kInTimer: return kTimer;
    case kInMoney: case kInChange: return kMoney;
    default: return kAmmo;   // its icon comes last, and ends the group
    }
}
// True if the game's own picture is left out, for now or for good.
bool Hold(int frame, int x, int y, const rect_s *p) {
    if (g_mode == kOff || !Take(x, y, p)) return false;
    if (g_mode == kGame && !g_changed[PartOf(g_group)]) return false;
    if (g_mode == kGame) g_pieces.push_back({PartOf(g_group), g_group == kInChange, Piece::kPicture, x, y, p->right - p->left, p->bottom - p->top, g_held.sprite, frame, g_held.r, g_held.g, g_held.b, 255, *p});
    return true;
}
void DrawPlain(int f, int x, int y, const rect_s *p) { if (!Hold(f, x, y, p)) g_next.pfnSPR_Draw(f, x, y, p); }
void DrawHoles(int f, int x, int y, const rect_s *p) { if (!Hold(f, x, y, p)) g_next.pfnSPR_DrawHoles(f, x, y, p); }
void DrawAdditive(int f, int x, int y, const rect_s *p) { if (!Hold(f, x, y, p)) g_next.pfnSPR_DrawAdditive(f, x, y, p); }

// The thin line between the bullets in the gun and the ones you carry.
void FillRGBA(int x, int y, int w, int h, int r, int g, int b, int a) {
    if (g_mode != kOff && g_group == kInAmmo && y == g_ammo.y && w < h && g_state.part[kAmmo].second < 0) {
        g_state.part[kAmmo].second = 0;
        if (g_mode == kGame && g_changed[kAmmo]) g_pieces.push_back({kAmmo, false, Piece::kLine, x, y, w, h, 0, 0, r, g, b, a, {}});
        if (g_mode == kOxet || g_changed[kAmmo]) return;
    }
    g_next.pfnFillRGBA(x, y, w, h, r, g, b, a);
}
// The colon in the timer is a letter, not a picture.
int DrawText(int x, int y, const char *text, int r, int g, int b) {
    if (g_mode != kOff && g_group == kInTimer && !g_ammo.colon && text && !strcmp(text, ":")) {
        g_ammo.colon = true; g_state.part[kTimer].second = 0;
        if (g_mode == kGame && g_changed[kTimer]) g_pieces.push_back({kTimer, false, Piece::kColon, x, g_timerY, 8, g_digitTall, 0, 0, r, g, b, 255, {}});
        if (g_mode == kOxet || g_changed[kTimer]) return 8;   // how wide it is
    }
    return g_next.pfnDrawString(x, y, text, r, g, b);
}

// ---------- drawing ----------
HGLRC g_context;
GLuint g_texture;

float Now(const char *name) { const Setting *s = Setting::Find(name); return s ? s->Get() : 0; }

// Spectating, the game keeps the timer and the money clear of two bars.
bool Spectating() {
    const Reading *p = g_state.part;
    return (p[kTimer].shown && g_timerY < g_screen.iHeight / 2) || (p[kMoney].shown && g_moneyY < g_screen.iHeight - 4 * g_digitTall);
}

void DrawOxet() {
    if (std::none_of(std::begin(g_state.part), std::end(g_state.part), [](const Reading &r) { return r.shown; })) return;
    const HGLRC context = gl2d::Context();
    if (!context) return;
    if (Spectating()) {
        const Reading *p = g_state.part;
        g_state.above = p[kTimer].shown && g_timerY < g_screen.iHeight / 2 ? static_cast<float>(g_timerY) : 42;
        g_state.below = 50;
    }
    const std::vector<Quad> quads = Compose(g_state, g_look, static_cast<float>(g_screen.iWidth), static_cast<float>(g_screen.iHeight));

    const gl2d::Screen drawing(g_screen.iWidth, g_screen.iHeight);
    gl.glEnable(GL_TEXTURE_2D);
    if (context != g_context) {   // a new one has none of our pictures in it
        g_context = context;
        gl.glGenTextures(1, &g_texture);
        gl2d::SmoothTexture(g_texture);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_INTENSITY8, Atlas::kWide, Atlas::kTall, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, GetAtlas().pixels.data());
    }
    gl.glBindTexture(GL_TEXTURE_2D, g_texture);
    gl.glBegin(GL_QUADS);
    for (const Quad &q : quads) {
        const float a = q.colour.a, u0 = q.from.x / Atlas::kWide, v0 = q.from.y / Atlas::kTall, u1 = (q.from.x + q.from.w) / Atlas::kWide, v1 = (q.from.y + q.from.h) / Atlas::kTall;
        gl.glColor4f(q.colour.r / 255 * a, q.colour.g / 255 * a, q.colour.b / 255 * a, a);
        gl.glTexCoord2f(u0, v0); gl.glVertex2f(q.x, q.y);
        gl.glTexCoord2f(u1, v0); gl.glVertex2f(q.x + q.w, q.y);
        gl.glTexCoord2f(u1, v1); gl.glVertex2f(q.x + q.w, q.y + q.h);
        gl.glTexCoord2f(u0, v1); gl.glVertex2f(q.x, q.y + q.h);
    }
    gl.glEnd();
}

// The game's own HUD again, with every piece moved, resized and coloured. The engine still draws the pictures,
// so this also works with a HUD the player has downloaded. Only the way from its place to the screen is different.
void DrawGame() {
    if (g_pieces.empty() || !gl2d::Context()) return;
    const float width = static_cast<float>(g_screen.iWidth), height = static_cast<float>(g_screen.iHeight);
    Area box[kParts];
    GameBoxes(width, height, box);
    for (int i = 0; i < kParts; i++) {
        float x0 = width, y0 = height, x1 = 0, y1 = 0;
        for (const Piece &p : g_pieces) if (p.part == i && !p.change) {
            x0 = std::min(x0, static_cast<float>(p.x)); x1 = std::max(x1, static_cast<float>(p.x + p.w));
            y0 = std::min(y0, static_cast<float>(p.y)); y1 = std::max(y1, static_cast<float>(p.y + p.h));
        }
        if (x1 > x0) box[i] = {x0, y0, x1 - x0, y1 - y0};
    }
    Move move[kParts];
    MoveGame(g_look, box, width, height, Spectating(), move);

    GLint mode;
    float view[16];
    gl.glGetIntegerv(GL_MATRIX_MODE, &mode);
    gl.glGetFloatv(GL_MODELVIEW_MATRIX, view);
    gl.glMatrixMode(GL_MODELVIEW);
    struct Smoothed { HSPRITE sprite; GLint texture, smaller, bigger; };
    std::vector<Smoothed> smoothed;
    for (const Piece &p : g_pieces) {
        const Move &m = move[p.part];
        const Area &b = box[p.part];
        const Colour c = GameColour(g_look, p.part, p.r, p.g, p.b);
        const int cr = lroundf(c.r), cg = lroundf(c.g), cb = lroundf(c.b);
        float x = m.x - b.x * m.scale, y = m.y - b.y * m.scale;
        if (p.change && m.y + (p.y - b.y) * m.scale < 0) {   // no room above the money, so what you got or spent goes beside it
            const float beside = (b.w + 12) * m.scale;
            x += m.x > width / 2 ? -beside : beside;
            y += (b.y - p.y) * m.scale;
        }
        float to[16];
        for (int i = 0; i < 4; i++) { to[i] = view[i] * m.scale; to[4 + i] = view[4 + i] * m.scale; to[8 + i] = view[8 + i]; to[12 + i] = view[i] * x + view[4 + i] * y + view[12 + i]; }
        gl.glLoadMatrixf(to);
        if (p.kind == Piece::kPicture) {
            if (m.scale != 1 && std::none_of(smoothed.begin(), smoothed.end(), [&](const Smoothed &s) { return s.sprite == p.sprite; })) {
                // Drawing it once in black changes nothing on the screen, but tells which texture it is.
                g_engine->pfnSPR_Set(p.sprite, 0, 0, 0);
                g_engine->pfnSPR_DrawAdditive(p.frame, p.x, p.y, &p.from);
                Smoothed s{p.sprite, 0, GL_NEAREST, GL_NEAREST};
                gl.glGetIntegerv(GL_TEXTURE_BINDING_2D, &s.texture);
                gl.glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &s.smaller); gl.glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, &s.bigger);
                gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                smoothed.push_back(s);
            }
            // A smooth picture also shows a bit of what is next to it in its file, so its outermost pixels stay out.
            const int edge = m.scale != 1 && p.w > 4 && p.h > 4 ? 1 : 0;
            const rect_s from{p.from.left + edge, p.from.right - edge, p.from.top + edge, p.from.bottom - edge};
            g_engine->pfnSPR_Set(p.sprite, cr, cg, cb);
            g_engine->pfnSPR_DrawAdditive(p.frame, p.x + edge, p.y + edge, &from);
        } else if (p.kind == Piece::kLine) g_engine->pfnFillRGBA(p.x, p.y, p.w, p.h, cr, cg, cb, p.a);
        else for (const int down : {7, 16}) g_engine->pfnFillRGBA(p.x + 2, p.y + down, 3, 3, cr, cg, cb, 255);
    }
    GLint bound;
    gl.glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    for (const Smoothed &s : smoothed) {
        gl.glBindTexture(GL_TEXTURE_2D, s.texture);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, s.smaller); gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, s.bigger);
    }
    gl.glBindTexture(GL_TEXTURE_2D, bound);
    gl.glLoadMatrixf(view);
    gl.glMatrixMode(mode);
    if (g_held.sprite) g_engine->pfnSPR_Set(g_held.sprite, g_held.r, g_held.g, g_held.b);
}

// ---------- console ----------
void ShowSettings() {
    g_engine->pfnConsolePrint("\nYour own HUD. Everything here works with the game's own numbers. Type hud_style 1 for Oxet's.\n\n");
    Each([](const Setting &s) { s.Print(g_engine); });
    g_engine->pfnConsolePrint("\n  hud_color            one colour for every part, for example: hud_color 0 255 255\n  hud_health_color     a colour for one part. The same for armor, ammo, money and timer\n  hud_reset            puts everything back to normal\n\n");
}
void ResetSettings() {
    Each([](const Setting &s) { s.Reset(g_engine); });
    g_engine->pfnConsolePrint("HUD back to the game's own.\n");
}
void SetSame(float on) { g_engine->Cvar_SetValue(const_cast<char *>(same.name), on); }
void ColourAll() { if (SetColour(g_engine, "hud_color", red, green, blue)) SetSame(1); }
// The first part with its own colour starts from what every part has now, so the others do not change.
template <int P> void ColourOne() {
    static const std::string name = std::string("hud_") + kNames[P] + "_color";
    if (!SetColour(g_engine, name.c_str(), part[P][kRed], part[P][kGreen], part[P][kBlue]) || same.Get() < .5f) return;
    for (int i = 0; i < kParts; i++) if (i != P) for (int c = 0; c < 3; c++) g_engine->Cvar_SetValue(const_cast<char *>(part[i][kRed + c].name), (c == 0 ? red : c == 1 ? green : blue).Get());
    SetSame(0);
}
}

Look hud::ReadLook(const Value &value) {
    Look look;
    look.background = value(background.name) / 255;
    const bool one = value(same.name) >= .5f;
    for (int i = 0; i < kParts; i++) {
        const auto of = [&](Field f) { return value(part[i][f].name); };
        look.part[i] = {of(kX) / 100, of(kY) / 100, of(kScale) * value(size.name), of(kAlpha) / 255,
                        one ? Colour{value(red.name), value(green.name), value(blue.name), 1} : Colour{of(kRed), of(kGreen), of(kBlue), 1}, part[i][kX].Normal() / 100, part[i][kY].Normal() / 100, false};
        const Colour &c = look.part[i].colour;
        look.part[i].plain = c.r == red.Normal() && c.g == green.Normal() && c.b == blue.Normal();
    }
    return look;
}

const std::vector<const char *> &hud::SettingNames() {
    static const std::vector<const char *> names = [] { std::vector<const char *> n; Each([&](const Setting &s) { n.push_back(s.name); }); return n; }();
    return names;
}

void hud::SetEngine(const cl_enginefunc_t *engine) { g_engine = engine; }

void hud::Register() {
    Each([](Setting &s) { s.Register(g_engine); });
    const std::pair<const char *, void (*)()> commands[] = {{"hud_help", ShowSettings}, {"hud_reset", ResetSettings}, {"hud_color", ColourAll},
        {"hud_health_color", ColourOne<kHealth>}, {"hud_armor_color", ColourOne<kArmor>}, {"hud_ammo_color", ColourOne<kAmmo>}, {"hud_money_color", ColourOne<kMoney>}, {"hud_timer_color", ColourOne<kTimer>}};
    for (const auto &c : commands) g_engine->pfnAddCommand(const_cast<char *>(c.first), c.second);
}

void hud::WrapEngine(cl_enginefunc_t *list) {
    g_next = *list;
    if (!list->pfnSPR_Load || !list->pfnSPR_GetList || !list->pfnSPR_Set || !list->pfnSPR_Draw || !list->pfnSPR_DrawHoles || !list->pfnSPR_DrawAdditive || !list->pfnFillRGBA || !list->pfnDrawString) return;
    list->pfnSPR_Load = LoadSprite;
    list->pfnSPR_GetList = GetList;
    list->pfnSPR_Set = SetSprite;
    list->pfnSPR_Draw = DrawPlain;
    list->pfnSPR_DrawHoles = DrawHoles;
    list->pfnSPR_DrawAdditive = DrawAdditive;
    list->pfnFillRGBA = FillRGBA;
    list->pfnDrawString = DrawText;
}

const State &hud::LastState() { return g_state; }

void hud::BeforeRedraw() {
    g_screen = {};
    g_screen.iSize = sizeof g_screen;
    g_look = ReadLook(Now);
    g_mode = kOff;
    if (!g_known.empty() && g_engine->pfnGetScreenInfo(&g_screen) && g_screen.iHeight >= 100 && gl2d::Context()) {
        Changed(g_look, static_cast<float>(g_screen.iWidth), static_cast<float>(g_screen.iHeight), g_changed);
        if (style.Get() >= .5f) g_mode = kOxet;
        else if (std::any_of(std::begin(g_changed), std::end(g_changed), [](bool c) { return c; })) g_mode = kGame;
    }
    g_pieces.clear(); g_held = {};
    g_state = {}; g_group = kNone; g_ammo = {}; g_changeSign = 1;
}

void hud::AfterRedraw() {
    if (g_mode == kOff) return;
    const bool oxet = g_mode == kOxet;
    g_mode = kOff;   // whatever the game draws outside its HUD is not ours
    g_state.change.number *= g_changeSign;
    if (oxet) DrawOxet(); else DrawGame();
}
