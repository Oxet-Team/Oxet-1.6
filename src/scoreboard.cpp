#include "scoreboard.h"
#include "gl_2d.h"
#include "letters.h"
#include "setting.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>
#undef clamp   // the SDK has a macro with this name

using gl2d::gl;

namespace {
using namespace scoreboard;
const cl_enginefunc_t *g_engine;

Setting style{"scoreboard_style", "0", 0, 1, "0 is the game's own, 1 is a modern one"};
Setting size{"scoreboard_scale", "1", .5f, 2, "size of the modern one"};
Setting background{"scoreboard_alpha", "220", 0, 255, "background of the modern one: 0 is none, 255 is solid"};
template <class F> void Each(F f) { for (Setting *s : {&style, &size, &background}) f(*s); }
float Now(const char *name) { const Setting *s = Setting::Find(name); return s ? s->Get() : 0; }

// ---------- what the server says ----------
constexpr int kMost = 64;
int g_team[kMost], g_wins[3];
std::string g_server;
cl_enginefunc_t g_next;    // what was in the list before us
std::map<std::string, pfnUserMsgHook> g_hooks;

int OnMessage(const char *name, int bytes, void *data) {
    const auto *b = static_cast<const uint8_t *>(data);
    const auto text = [&](int from) { std::string s; for (int i = from; i < bytes && b[i]; i++) s += static_cast<char>(b[i]); return s; };
    const auto number = [&](int at) { return static_cast<int>(static_cast<int16_t>(b[at] | b[at + 1] << 8)); };
    const auto side = [](const std::string &t) { return t == "TERRORIST" ? 1 : t == "CT" ? 2 : 0; };
    if (!strcmp(name, "TeamInfo") && bytes >= 2) { if (b[0] < kMost) g_team[b[0]] = side(text(1)); }
    else if (!strcmp(name, "ScoreInfo") && bytes >= 9) { if (b[0] < kMost) g_team[b[0]] = number(7); }   // which player, score, deaths, class, team
    else if (!strcmp(name, "TeamScore") && bytes >= 3) { const std::string t = text(0); if (static_cast<int>(t.size()) + 3 <= bytes) if (const int s = side(t)) g_wins[s] = number(static_cast<int>(t.size()) + 1); }
    else if (!strcmp(name, "ServerName")) g_server = bytes > 0 ? text(0) : "";
    const auto game = g_hooks.find(name);
    return game == g_hooks.end() ? 1 : game->second(name, bytes, data);
}
int HookMessage(char *name, pfnUserMsgHook hook) {
    for (const char *ours : {"TeamInfo", "ScoreInfo", "TeamScore", "ServerName"}) if (name && hook && !strcmp(name, ours)) { g_hooks[name] = hook; return g_next.pfnHookUserMsg(name, OnMessage); }
    return g_next.pfnHookUserMsg(name, hook);
}

// ---------- the game's window ----------
// Where its functions are listed, how far from the start of the file. In versions we do not know, the game keeps its own.
struct Version { DWORD stamp, size, table, paint, row; };
constexpr Version kVersions[] = {{0x5F28CDE0, 0x15F000, 0xCC2A4, 0x77170, 0x2BCF0}, {0x657762F5, 0x153000, 0xCAA8C, 0x76830, 0x32070}};
constexpr int kPaint = 3, kVisible = 30, kRow = 190;
using PaintFn = void(__fastcall *)(void *, void *, bool, bool);
using RowFn = bool(__fastcall *)(void *, void *, int, void *);
void **g_table;
PaintFn g_paint;
void *g_window;
bool g_shown;              // the game wanted it on the screen in the last frame
int g_waiting;             // how often since Oxet last had the chance to draw

bool PutInTable(int place, void *function) {
    DWORD old;
    if (!VirtualProtect(g_table + place, sizeof(void *), PAGE_READWRITE, &old)) return false;
    g_table[place] = function;
    VirtualProtect(g_table + place, sizeof(void *), old, &old);
    return true;
}
void __fastcall OnPaint(void *self, void *, bool repaint, bool force) {
    const bool visible = reinterpret_cast<bool(__fastcall *)(void *, void *)>((*static_cast<void ***>(self))[kVisible])(self, nullptr);
    if (style.Get() < .5f || !visible || !gl2d::Context() || ++g_waiting > 3) { g_paint(self, nullptr, repaint, force); return; }
    g_window = self;
    g_shown = true;
}

// The game fills in a row by naming each value. This stands in for the list it writes them to.
struct Row {
    void **functions;
    Player *to;
};
void __fastcall SetText(Row *row, void *, const char *name, const char *value) {
    if (!name || !value) return;
    if (!strcmp(name, "ping")) row->to->ping = value;
    else if (!strcmp(name, "health")) row->to->health = value;
    else if (!strcmp(name, "account")) row->to->money = value;
    else if (!strcmp(name, "class")) row->to->mark = !strcmp(value, "#Cstrike_DEAD") ? Player::kDead : !strcmp(value, "#Cstrike_BOMB") ? Player::kBomb : !strcmp(value, "#Cstrike_VIP") ? Player::kVip : !strcmp(value, "#Cstrike_DEFUSE_KIT") ? Player::kKit : Player::kNone;
}
void __fastcall SetNumber(Row *row, void *, const char *name, int value) {
    if (!name) return;
    if (!strcmp(name, "frags")) row->to->score = value;
    else if (!strcmp(name, "deaths")) row->to->deaths = value;
    else if (!strcmp(name, "ping")) row->to->ping = std::to_string(value);
}

}

Board scoreboard::Ask() {
    if (!g_table || !g_window) return {};
    static void *functions[32];
    functions[17] = reinterpret_cast<void *>(SetText);   // the only two the game uses here
    functions[18] = reinterpret_cast<void *>(SetNumber);
    Board board;
    board.server = g_server;
    std::copy(std::begin(g_wins), std::end(g_wins), board.wins);
    for (int i = 1; i < kMost && i <= g_engine->GetMaxClients(); i++) {
        hud_player_info_t info{};
        g_engine->pfnGetPlayerInfo(i, &info);
        if (!info.name || !*info.name) continue;
        Player p;
        p.name = info.name;
        p.team = g_team[i] == 1 || g_team[i] == 2 ? g_team[i] : 0;
        p.me = info.thisplayer != 0;
        p.delay = info.ping;
        Row row{functions, &p};
        reinterpret_cast<RowFn>(g_table[kRow])(g_window, nullptr, i, &row);
        board.players.push_back(std::move(p));
    }
    Sort(board);
    return board;
}

namespace {

// ---------- console ----------
void ShowSettings() {
    g_engine->pfnConsolePrint("\nThe scoreboard. Type scoreboard_style 1 for a modern one. It shows what the game's own does.\n\n");
    if (!g_table) g_engine->pfnConsolePrint("Oxet does not know this version of the game, so its own scoreboard stays.\n\n");
    Each([](const Setting &s) { s.Print(g_engine); });
    g_engine->pfnConsolePrint("\n  scoreboard_reset     puts everything back to normal\n\n");
}
void ResetSettings() {
    Each([](const Setting &s) { s.Reset(g_engine); });
    g_engine->pfnConsolePrint("Scoreboard back to the game's own.\n");
}

// Names can be long. This cuts between letters, also those that take more than one byte.
std::string Fit(std::string text, int tall, float room) {
    if (letters::Width(text, tall) <= room) return text;
    std::vector<size_t> ends{0};   // where it can be cut
    for (size_t i = 1; i < text.size(); i++) if ((text[i] & 0xC0) != 0x80) ends.push_back(i);
    const auto cut = [&](size_t n) { return text.substr(0, ends[n]) + "..."; };
    size_t low = 0, high = ends.size() - 1;
    while (low < high) { const size_t middle = (low + high + 1) / 2; if (letters::Width(cut(middle), tall) <= room) low = middle; else high = middle - 1; }
    return low ? cut(low) : "";
}
}

void scoreboard::Sort(Board &board) {
    std::stable_sort(board.players.begin(), board.players.end(), [](const Player &a, const Player &b) { return a.score != b.score ? a.score > b.score : a.deaths < b.deaths; });
}

std::vector<Piece> scoreboard::Arrange(const Look &look, const Board &board, float width, float height) {
    std::vector<Piece> out;
    std::vector<const Player *> team[3];
    bool health = false, money = false;
    for (const Player &p : board.players) { team[p.team].push_back(&p); health |= !p.health.empty(); money |= !p.money.empty(); }
    const float u = std::max(height / 1080, .5f) * look.scale, margin = roundf(height * .06f), space = roundf(8 * u);
    const auto letter = [](float tall) { return std::max(8, static_cast<int>(lroundf(tall))); };
    const auto box = [&](float x, float y, float w, float h, Colour c) { if (c.a > 0) out.push_back({true, roundf(x), roundf(y), roundf(w), roundf(h), c}); };
    const auto text = [&](const std::string &t, int tall, float x, float middle, Colour c, int align = 0) {   // align: 0 starts at x, 1 ends there, 2 has it in the middle
        if (t.empty()) return;
        const float w = static_cast<float>(letters::Width(t, tall));
        out.push_back({false, roundf(align == 1 ? x - w : align == 2 ? x - w / 2 : x), roundf(middle - tall * .62f), w, static_cast<float>(tall), c, t, tall});
    };
    // Everything but the players keeps its size. They get smaller when there are many.
    const int most = static_cast<int>(std::max({team[1].size(), team[2].size(), size_t(1)}));
    const float title = board.server.empty() ? 0 : roundf(std::max(34 * u, 12.f)), head = roundf(std::max(62 * u, 26.f)), names = roundf(std::max(24 * u, 11.f)), foot = team[0].empty() ? 0 : roundf(std::max(32 * u, 12.f));
    const float row = std::max(std::min(roundf(32 * u), floorf((height - 2 * margin - title - head - names - foot) / most)), 7.f), tall = title + head + names + row * most + foot;
    float y = roundf(std::max(2.f, (height - tall) / 2));
    const float inside = roundf(std::max(10 * u, 4.f));
    // Each column is as wide as its name and the most it will hold. Health and money only if the server tells them.
    const int l = letter(std::min(17 * u, row * .62f)), label = std::min(letter(13 * u), l);
    const auto column = [&](const char *title, const char *longest) { return std::max(letters::Width(title, label), letters::Width(longest, l)) + std::max(roundf(l * .8f), 5.f); };
    const float columns[] = {health ? column("HP", "100") : 0, money ? column("Money", "$16000") : 0, column("Score", "999"), column("Deaths", "99"), column("Ping", "BOT")};
    float least = 2 * inside + 12 * l;   // room for a name
    for (const float c : columns) least += c;
    const float wide = roundf(std::min(width - 2 * std::max(6.f, roundf(width * .01f)), std::max(1280 * u, 2 * least + space))), half = floorf((wide - space) / 2), left = roundf((width - wide) / 2);
    const Colour dark{12, 14, 18, look.background}, white{255, 255, 255, 1}, grey{176, 182, 190, 1};

    if (title > 0) {
        box(left, y, wide, title, dark);
        const int big = letter(18 * u);
        text(Fit(board.server, big, wide - 2 * inside), big, width / 2, y + title / 2, white, 2);
        y += title;
    }
    for (int side = 1; side <= 2; side++) {
        const float x0 = side == 1 ? left : left + wide - half, x1 = x0 + half;
        const Colour own = side == 1 ? Colour{236, 188, 84, 1} : Colour{124, 172, 244, 1};
        box(x0, y, half, head + names + row * most, dark);
        box(x0, y, half, std::max(2.f, roundf(3 * u)), own);
        // The team: its name, how many there are and how fast their connection is, and the rounds it won.
        const int big = letter(34 * u), name = letter(22 * u), little = letter(14 * u);
        int delay = 0;
        for (const Player *p : team[side]) delay += p->delay;
        const int count = static_cast<int>(team[side].size());
        const std::string wins = std::to_string(board.wins[side]);
        const float room = half - 3 * inside - letters::Width(wins, big);
        text(wins, big, x1 - inside, y + head * .52f, white, 1);
        text(Fit(side == 1 ? "Terrorists" : "Counter-Terrorists", name, room), name, x0 + inside, y + head * .36f, own);
        std::string about = std::to_string(count) + (count == 1 ? " player" : " players");
        if (count && delay / count > 0) about += ", ping " + std::to_string(delay / count);
        text(Fit(about, little, room), little, x0 + inside, y + head * .74f, grey);

        // From the right: ping, deaths, score, and money and health if the server tells them.
        const float ping = x1 - inside, deaths = ping - columns[4], score = deaths - columns[3], cash = score - columns[2], life = cash - columns[1], mark = life - columns[0];
        const float at = y + head + names / 2;
        text("Ping", label, ping, at, grey, 1); text("Deaths", label, deaths, at, grey, 1); text("Score", label, score, at, grey, 1);
        if (money) text("Money", label, cash, at, grey, 1);
        if (health) text("HP", label, life, at, grey, 1);
        for (int i = 0; i < count; i++) {
            const Player &p = *team[side][i];
            const float top = y + head + names + row * i, middle = top + row / 2;
            if (p.me) box(x0, top, half, row, {own.r, own.g, own.b, .28f}); else if (i % 2 == 0) box(x0, top, half, row, {255, 255, 255, .045f});
            Colour ink = p.me ? white : Colour{226, 230, 235, 1};
            if (p.mark == Player::kDead) ink.a = .45f;
            constexpr const char *kMarks[] = {"", "Dead", "Bomb", "VIP", "Kit"};
            const std::string says = kMarks[p.mark];
            text(says, l, mark, middle, p.mark == Player::kDead ? Colour{255, 96, 84, .75f} : p.mark == Player::kKit ? Colour{120, 214, 130, 1} : Colour{255, 206, 72, 1}, 1);
            text(Fit(p.name, l, mark - (says.empty() ? 0 : letters::Width(says, l) + inside) - x0 - inside), l, x0 + inside, middle, ink);
            text(p.health, l, life, middle, ink, 1);
            text(p.money, l, cash, middle, ink, 1);
            text(std::to_string(p.score), l, score, middle, ink, 1);
            text(std::to_string(p.deaths), l, deaths, middle, ink, 1);
            text(p.ping, l, ping, middle, ink, 1);
        }
    }
    y += head + names + row * most;
    if (foot > 0) {
        box(left, y, wide, foot, dark);
        std::string who = "Spectators: ";
        for (const Player *p : team[0]) who += (p == team[0][0] ? "" : ", ") + p->name;
        const int little = letter(14 * u);
        text(Fit(who, little, wide - 2 * inside), little, left + inside, y + foot / 2, grey);
    }
    return out;
}

Look scoreboard::ReadLook(const Value &value) { return {value(style.name) < .5f, value(size.name), value(background.name) / 255}; }

const std::vector<const char *> &scoreboard::SettingNames() {
    static const std::vector<const char *> names = [] { std::vector<const char *> n; Each([&](const Setting &s) { n.push_back(s.name); }); return n; }();
    return names;
}

void scoreboard::SetEngine(const cl_enginefunc_t *engine) { g_engine = engine; }

void scoreboard::Register() {
    Each([](Setting &s) { s.Register(g_engine); });
    g_engine->pfnAddCommand(const_cast<char *>("scoreboard_help"), ShowSettings);
    g_engine->pfnAddCommand(const_cast<char *>("scoreboard_reset"), ResetSettings);
}

void scoreboard::WrapEngine(cl_enginefunc_t *list) {
    g_next = *list;
    if (list->pfnHookUserMsg) list->pfnHookUserMsg = HookMessage;
}

void scoreboard::Hook() {
    auto *file = reinterpret_cast<BYTE *>(GetModuleHandleW(L"client_orig.dll"));
    if (g_table || !file || !g_engine->pfnGetPlayerInfo || !g_engine->GetMaxClients || !g_engine->pfnGetScreenInfo) return;
    const auto *pe = reinterpret_cast<const IMAGE_NT_HEADERS32 *>(file + reinterpret_cast<const IMAGE_DOS_HEADER *>(file)->e_lfanew);
    for (const Version &v : kVersions) {
        if (pe->FileHeader.TimeDateStamp != v.stamp || pe->OptionalHeader.SizeOfImage != v.size) continue;
        auto **table = reinterpret_cast<void **>(file + v.table);
        if (table[kPaint] != file + v.paint || table[kRow] != file + v.row) return;
        g_table = table;
        g_paint = reinterpret_cast<PaintFn>(table[kPaint]);
        if (!PutInTable(kPaint, reinterpret_cast<void *>(OnPaint))) g_table = nullptr;
        return;
    }
}

void scoreboard::Unhook() {
    if (g_table && GetModuleHandleW(L"client_orig.dll") && g_table[kPaint] == reinterpret_cast<void *>(OnPaint)) PutInTable(kPaint, reinterpret_cast<void *>(g_paint));
    g_table = nullptr;
    g_shown = false;
}

void scoreboard::AfterRedraw() {
    g_waiting = 0;
    if (!std::exchange(g_shown, false) || !g_table) return;
    SCREENINFO screen{};
    screen.iSize = sizeof screen;
    const HGLRC context = gl2d::Context();
    if (!context || !g_engine->pfnGetScreenInfo(&screen) || screen.iHeight < 100) return;
    const std::vector<Piece> pieces = Arrange(ReadLook(Now), Ask(), static_cast<float>(screen.iWidth), static_cast<float>(screen.iHeight));
    const gl2d::Screen drawing(screen.iWidth, screen.iHeight);
    letters::Prepare(context);
    for (const Piece &p : pieces) if (!p.box) letters::Ready(p.text, p.tall);   // making a new one leaves its texture bound
    for (const Piece &p : pieces) {
        if (!p.box) { gl.glEnable(GL_TEXTURE_2D); letters::Draw(letters::Ready(p.text, p.tall), p.x, p.y, std::max(1.f, roundf(p.tall / 18.f)), p.colour); continue; }
        const Colour &c = p.colour;
        gl.glDisable(GL_TEXTURE_2D);
        gl.glColor4f(c.r / 255 * c.a, c.g / 255 * c.a, c.b / 255 * c.a, c.a);
        gl.glBegin(GL_QUADS);
        gl.glVertex2f(p.x, p.y); gl.glVertex2f(p.x + p.w, p.y); gl.glVertex2f(p.x + p.w, p.y + p.h); gl.glVertex2f(p.x, p.y + p.h);
        gl.glEnd();
    }
}
