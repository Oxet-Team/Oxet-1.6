#include "stats.h"
#include "gl_2d.h"
#include "letters.h"
#include "net_api.h"
#include "setting.h"

#include <algorithm>
#include <cmath>
#include <utility>
#undef clamp   // the SDK has a macro with this name

using gl2d::gl;

namespace {
using namespace stats;
const cl_enginefunc_t *g_engine;

Setting show[kItems] = {
    {"stats_fps", "0", 0, 1, "1 shows frames per second"}, {"stats_ping", "0", 0, 1, "1 shows your ping"},
    {"stats_loss", "0", 0, 1, "1 shows lost updates in percent"}, {"stats_choke", "0", 0, 1, "1 shows choked updates in percent"}};
Setting stacked{"stats_stacked", "0", 0, 1, "0 is one row, 1 is below each other"};
Setting placeX{"stats_x", "50", 0, 100, "place: 0 is left, 100 is right"};
Setting placeY{"stats_y", "0", 0, 100, "place: 0 is top, 100 is bottom"};
Setting size{"stats_scale", "1", .5f, 3, "size"};
Setting background{"stats_background", "0", 0, 255, "dark plate behind it, 0 is none"};
Setting warn{"stats_warn", "1", 0, 1, "1 turns a bad number yellow or red"};
Setting red{"stats_red", "255", 0, 255, "colour"};
Setting green{"stats_green", "255", 0, 255, "colour"};
Setting blue{"stats_blue", "255", 0, 255, "colour"};

template <class F> void Each(F f) {
    for (Setting &s : show) f(s);
    for (Setting *s : {&stacked, &placeX, &placeY, &size, &background, &warn, &red, &green, &blue}) f(*s);
}
float Now(const char *name) { const Setting *s = Setting::Find(name); return s ? s->Get() : 0; }

Colour Tint(const Look &look, Item item, int number) {
    constexpr struct { int yellow, red; } kBad[kItems] = {{60, 30}, {80, 150}, {1, 5}, {5, 20}};
    if (!look.warn || number < 0) return look.colour;
    const auto reached = [&](int limit) { return item == kFps ? number < limit : number >= limit; };
    return reached(kBad[item].red) ? Colour{255, 70, 60, 1} : reached(kBad[item].yellow) ? Colour{255, 210, 50, 1} : look.colour;
}

Meter g_meter;
bool g_spectating;

double Seconds() {
    static const double each = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return 1. / f.QuadPart; }();
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return now.QuadPart * each;
}
Meter::Now Ask() {
    net_status_t status{};
    if (g_engine->pNetAPI && g_engine->pNetAPI->Status) g_engine->pNetAPI->Status(&status);
    static const Choke choke = [] {
        HMODULE file = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(g_engine->pfnConsolePrint), &file);
        return FindChoke(file);
    }();
    return {status.connected != 0, static_cast<float>(status.latency), g_engine->pfnGetCvarFloat ? g_engine->pfnGetCvarFloat(const_cast<char *>("cl_updaterate")) : 0, status.packet_loss, choke.Percent()};
}

// ---------- console ----------
void ShowSettings() {
    g_engine->pfnConsolePrint("\nFPS and ping, instead of net_graph. Type stats_fps 1 and stats_ping 1 to see them.\n\n");
    Each([](const Setting &s) { s.Print(g_engine); });
    g_engine->pfnConsolePrint("\n  stats_color          the colour, for example: stats_color 0 255 255\n  stats_reset          puts everything back to normal, which is off\n\n");
}
void ResetSettings() {
    Each([](const Setting &s) { s.Reset(g_engine); });
    g_engine->pfnConsolePrint("FPS and ping are off, with their normal settings.\n");
}
void ColourAll() { SetColour(g_engine, "stats_color", red, green, blue); }
}

Look stats::ReadLook(const Value &value) {
    Look look{};
    for (int i = 0; i < kItems; i++) look.on[i] = value(show[i].name) >= .5f;
    look.stacked = value(stacked.name) >= .5f; look.warn = value(warn.name) >= .5f;
    look.x = value(placeX.name) / 100; look.y = value(placeY.name) / 100;
    look.scale = value(size.name); look.background = value(background.name) / 255;
    look.colour = {value(red.name), value(green.name), value(blue.name), 1};
    return look;
}

const std::vector<const char *> &stats::SettingNames() {
    static const std::vector<const char *> names = [] { std::vector<const char *> n; Each([&](const Setting &s) { n.push_back(s.name); }); return n; }();
    return names;
}

Layout stats::Arrange(const Look &look, const Reading &reading, float width, float height, float above, float below) {
    constexpr const char *kAfter[kItems] = {"FPS", "ms", "% loss", "% choke"};
    Layout out;
    out.tall = std::max(9, static_cast<int>(lroundf(std::max(11.f, height / 54) * look.scale)));
    out.shadow = std::max(1.f, roundf(look.scale));
    const float digit = static_cast<float>(letters::Width("0", out.tall)), space = roundf(out.tall * .3f), apart = roundf(out.tall * 1.1f), line = roundf(out.tall * 1.3f), pad = roundf(out.tall * .4f);
    float right = 0, bottom = 0, x = 0, y = 0;
    for (int i = 0; i < kItems; i++) {
        if (!look.on[i]) continue;
        // Always room for three digits, so nothing moves when a number gets longer.
        const std::string number = reading.number[i] < 0 ? "-" : std::to_string(std::min(reading.number[i], 9999));
        const float room = digit * std::max<size_t>(3, number.size());
        const Colour colour = Tint(look, static_cast<Item>(i), reading.number[i]);
        for (size_t n = 0; n < number.size(); n++) out.bits.push_back({std::string(1, number[n]), x + room - digit * (number.size() - n), y, colour});
        const float label = x + room + (kAfter[i][0] == '%' ? 0 : space);
        if (kAfter[i][0] == '%' && reading.number[i] < 0) out.bits.push_back({kAfter[i] + 2, label + letters::Width("% ", out.tall), y, colour});   // no number, no percent
        else out.bits.push_back({kAfter[i], label, y, colour});
        const float end = label + letters::Width(kAfter[i], out.tall);
        right = std::max(right, end); bottom = y + line;
        if (look.stacked) y += line; else x = end + apart;
    }
    if (out.bits.empty()) return out;
    const float edge = roundf(std::max(4.f, height / 120));
    out.w = right + 2 * pad; out.h = bottom + pad;
    out.x = roundf(edge + std::max(0.f, width - 2 * edge - out.w) * look.x);
    out.y = roundf(above + edge + std::max(0.f, height - above - below - 2 * edge - out.h) * look.y);
    for (Bit &b : out.bits) { b.x += out.x + pad; b.y += out.y + roundf(pad / 2); }
    return out;
}

bool stats::Meter::Frame(double seconds, const std::function<Now()> &ask) {
    const double gap = seconds - last_;
    last_ = seconds;
    if (start_ < 0 || gap < 0 || gap > 1) {   // the first frame, or the game was loading. That says nothing about your FPS
        start_ = seconds; frames_ = asked_ = 0; latency_ = 0; reading = {};
        return false;
    }
    frames_++;
    const Now now = ask();
    if (now.connected) { latency_ += now.latency; asked_++; }
    const double passed = seconds - start_;
    if (passed < .5) return false;
    reading.number[kFps] = static_cast<int>(lround(frames_ / passed));
    // The same sum as in net_graph: the time between two updates is not part of your ping.
    const float between = now.updates > .001f ? floorf(1000 / now.updates) : 0;
    reading.number[kPing] = asked_ ? static_cast<int>(std::clamp(latency_ / asked_ * 1000 - between, 0.f, 9999.f)) : -1;
    reading.number[kLoss] = now.connected ? now.loss : -1;
    reading.number[kChoke] = now.connected ? now.choke : -1;
    start_ = seconds; frames_ = asked_ = 0; latency_ = 0;
    return true;
}

Choke stats::FindChoke(HMODULE engine) {
    const auto *file = reinterpret_cast<const BYTE *>(engine);
    if (!file || *reinterpret_cast<const WORD *>(file) != IMAGE_DOS_SIGNATURE) return {};
    const auto *pe = reinterpret_cast<const IMAGE_NT_HEADERS32 *>(file + reinterpret_cast<const IMAGE_DOS_HEADER *>(file)->e_lfanew);
    if (pe->Signature != IMAGE_NT_SIGNATURE || pe->FileHeader.Machine != IMAGE_FILE_MACHINE_I386) return {};
    const DWORD base = reinterpret_cast<DWORD>(file), whole = pe->OptionalHeader.SizeOfImage;
    const auto *sections = IMAGE_FIRST_SECTION(pe);
    const auto inside = [&](DWORD at, DWORD bytes, DWORD kind) {   // in a part of the file that is of that kind
        for (int i = 0; i < pe->FileHeader.NumberOfSections; i++) {
            const DWORD start = base + sections[i].VirtualAddress, long_ = sections[i].Misc.VirtualSize;
            if ((sections[i].Characteristics & kind) && at >= start && bytes <= long_ && at - start <= long_ - bytes) return true;
        }
        return false;
    };
    // The engine has a list of what a server can send: a number, a name, and the function for it. Choke is number 42.
    static constexpr char kName[] = "\0svc_choke";
    // That function, in steam_legacy and in today's game. -1 is an address, which can be anything.
    static constexpr short kOld[] = {0xA1, -1, -1, -1, -1, 0x8B, 0x0D, -1, -1, -1, -1, 0x23, 0xC1, 0x8D, 0x0C, 0xC0, 0xC1, 0xE1, 0x03, 0x2B, 0xC8, 0x8D, 0x0C, 0x49, 0x8D, 0x04, 0x48, 0x8D, 0x14, 0x80,
                                     0xC7, 0x04, 0xD5, -1, -1, -1, -1, 1, 0, 0, 0, 0xC3};
    static constexpr short kNew[] = {0xA1, -1, -1, -1, -1, 0x23, 0x05, -1, -1, -1, -1, 0x69, 0xC0, 0x18, 0x43, 0, 0, 0xC7, 0x80, -1, -1, -1, -1, 1, 0, 0, 0, 0xC3};
    static constexpr struct { const short *code; DWORD size; int first, step; } kKnown[] = {{kOld, sizeof kOld / sizeof *kOld, 33, 17080}, {kNew, sizeof kNew / sizeof *kNew, 19, 17176}};
    const auto check = [&](const BYTE *code) -> Choke {
        for (const auto &known : kKnown) {
            if (!inside(reinterpret_cast<DWORD>(code), known.size, IMAGE_SCN_CNT_CODE)) continue;
            bool same = true;
            for (DWORD n = 0; n < known.size && same; n++) same = known.code[n] < 0 || code[n] == known.code[n];
            if (!same) continue;
            const auto number = [&](int at) { DWORD v; memcpy(&v, code + at, 4); return v; };
            if (!inside(number(1), 4, IMAGE_SCN_MEM_WRITE) || !inside(number(known.first), 63 * known.step + 4, IMAGE_SCN_MEM_WRITE)) return {};   // there can be 64
            return {reinterpret_cast<const int *>(number(1)), reinterpret_cast<const BYTE *>(number(known.first)), known.step};
        }
        return {};
    };
    const auto each = [&](DWORD kind, const auto &look) {   // every part of the file with data in it
        for (int i = 0; i < pe->FileHeader.NumberOfSections; i++) {
            const DWORD filled = std::min(sections[i].SizeOfRawData, sections[i].Misc.VirtualSize);
            if ((sections[i].Characteristics & IMAGE_SCN_CNT_CODE) || !(sections[i].Characteristics & kind) || filled < 64 || sections[i].VirtualAddress + filled > whole) continue;
            look(file + sections[i].VirtualAddress, file + sections[i].VirtualAddress + filled);
        }
    };
    DWORD text = 0;
    each(IMAGE_SCN_MEM_READ, [&](const BYTE *start, const BYTE *end) {
        // Not std::search: in here the compiler made it miss a name that is there.
        for (const BYTE *p = start; !text && p + sizeof kName <= end; p++) if (p[1] == kName[1] && !memcmp(p, kName, sizeof kName)) text = reinterpret_cast<DWORD>(p) + 1;
    });
    Choke found;
    if (text) each(IMAGE_SCN_MEM_WRITE, [&](const BYTE *start, const BYTE *end) {
        for (const DWORD *p = reinterpret_cast<const DWORD *>(start) + 1; reinterpret_cast<const BYTE *>(p + 2) <= end && !found.mask; p++)
            if (p[0] == text && p[-1] == 42) found = check(reinterpret_cast<const BYTE *>(p[1]));
    });
    return found;
}

int stats::Choke::Percent() const {
    if (!mask) return -1;
    const int last = *mask;
    if (last < 0 || last > 63 || (last & (last + 1))) return -1;
    int choked = 0;
    for (int i = 0; i <= last; i++) choked += *reinterpret_cast<const int *>(first + i * step) != 0;
    return choked * 100 / (last + 1);
}

void stats::SetEngine(const cl_enginefunc_t *engine) { g_engine = engine; }
void stats::SetSpectating(bool yes) { g_spectating = yes; }

void stats::Register() {
    Each([](Setting &s) { s.Register(g_engine); });
    const std::pair<const char *, void (*)()> commands[] = {{"stats_help", ShowSettings}, {"stats_reset", ResetSettings}, {"stats_color", ColourAll}};
    for (const auto &c : commands) g_engine->pfnAddCommand(const_cast<char *>(c.first), c.second);
}

void stats::AfterRedraw() {
    const Look look = ReadLook(Now);
    if (std::none_of(std::begin(look.on), std::end(look.on), [](bool on) { return on; })) return;
    g_meter.Frame(Seconds(), Ask);
    SCREENINFO screen{};
    screen.iSize = sizeof screen;
    const cvar_t *draw = g_engine->pfnGetCvarPointer ? g_engine->pfnGetCvarPointer("hud_draw") : nullptr;
    if ((draw && !draw->value) || !g_engine->pfnGetScreenInfo(&screen) || screen.iHeight < 100) return;
    const Layout all = Arrange(look, g_meter.reading, static_cast<float>(screen.iWidth), static_cast<float>(screen.iHeight), g_spectating ? 42.f : 0.f, g_spectating ? 50.f : 0.f);
    const int plate = static_cast<int>(lroundf(look.background * 255));
    if (plate && g_engine->pfnFillRGBABlend) g_engine->pfnFillRGBABlend(static_cast<int>(all.x), static_cast<int>(all.y), static_cast<int>(all.w), static_cast<int>(all.h), 12, 14, 18, plate);
    if (const HGLRC context = gl2d::Context()) {
        const gl2d::Screen drawing(screen.iWidth, screen.iHeight);
        gl.glEnable(GL_TEXTURE_2D);
        letters::Prepare(context);
        for (const Bit &b : all.bits) letters::Draw(letters::Ready(b.text, all.tall), b.x, b.y, all.shadow, b.colour);
    } else for (const Bit &b : all.bits) {   // without OpenGL the engine writes it, in its own size
        g_engine->pfnDrawSetTextColor(b.colour.r / 255, b.colour.g / 255, b.colour.b / 255);
        g_engine->pfnDrawConsoleString(static_cast<int>(b.x), static_cast<int>(b.y), const_cast<char *>(b.text.c_str()));
    }
}
