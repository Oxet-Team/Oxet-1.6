#include "setups.h"
#include "looks.h"
#include "setting.h"

#include <shellapi.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <utility>

using namespace setups;
namespace fs = std::filesystem;

namespace {
const cl_enginefunc_t *g_engine;
constexpr const char *kStart = "oxet_setup", *kEnd = "oxet_end";
constexpr int kVersion = 1;                       // goes up only if older versions of Oxet could no longer read the file
constexpr size_t kLongestName = 32, kBiggestFile = 64 * 1024;

// ---------- numbers ----------
// The game keeps a setting with six decimals. Four are enough, and leave no rounding to trip over.
std::string Text(float v) {
    char text[32];
    snprintf(text, sizeof text, "%.4f", v);
    std::string s = text;
    s.erase(s.find_last_not_of('0') + 1);
    if (s.back() == '.') s.pop_back();
    return s == "-0" ? "0" : s;
}
bool Number(const std::string &text, float &v) {
    char *end;
    v = strtof(text.c_str(), &end);
    return !text.empty() && end == text.c_str() + text.size() && std::isfinite(v);   // to the very end, also past a hidden zero
}
float Inside(const Setting &s, float v) { return std::min(std::max(v, s.low), s.high); }

Values Now() {
    Values values;
    for (const Setting *s : Setting::all) if (s) values[s->name] = s->Get();
    return values;
}
// Every setting that is not in there goes back to normal: a setup is the whole look, also when it was made before Oxet had that setting.
void Use(const Values &values) {
    for (const Setting *s : Setting::all) {
        if (!s) continue;
        const auto at = values.find(s->name);
        const float v = Inside(*s, at == values.end() ? s->Normal() : at->second);
        if (Text(v) != Text(s->Get()) || (s->cvar && Text(s->cvar->value) != Text(v))) g_engine->Cvar_SetValue(const_cast<char *>(s->name), v);
    }
}
// Tells two setups apart. Read as they would be used, so one with a setting left out equals one that has it at normal.
std::string Mark(const Values &values) {
    uint32_t mark = 2166136261u;
    for (const Setting *s : Setting::all) {
        if (!s) continue;
        const auto at = values.find(s->name);
        for (const char c : s->name + (" " + Text(Inside(*s, at == values.end() ? s->Normal() : at->second)) + "\n")) mark = (mark ^ static_cast<uint8_t>(c)) * 16777619u;
    }
    char text[16];
    snprintf(text, sizeof text, "%08X", mark);
    return text;
}

// ---------- files ----------
// Next to the cl_dlls folder Oxet itself is in.
fs::path Folder() {
    HMODULE self = nullptr;
    wchar_t path[MAX_PATH] = L"";
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&Folder), &self);
    GetModuleFileNameW(self, path, MAX_PATH);
    return fs::path(path).parent_path().parent_path() / L"oxet";
}
// As the game's console and menu write text. Says if a letter could not be kept.
std::string Narrow(const std::wstring &wide, bool *lost = nullptr) {
    char text[1024];
    BOOL gone = FALSE;
    const int n = WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, wide.c_str(), static_cast<int>(wide.size()), text, sizeof text, nullptr, &gone);
    if (lost) *lost = gone || n <= 0;
    return std::string(text, std::max(n, 0));
}
fs::path UndoFile() { return Folder() / L"previous.undo"; }

std::string Lower(std::string s) { for (char &c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c))); return s; }
std::string Trim(const std::string &s) {
    const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
// A name for a new file. Without dots and slashes it can never leave the folder.
bool GoodName(const std::string &name) {
    if (name.empty() || name.size() > kLongestName) return false;
    for (const char c : name) if (!isalnum(static_cast<unsigned char>(c)) && c != ' ' && c != '-' && c != '_') return false;
    const std::string low = Lower(name);   // names Windows keeps for itself
    for (const char *taken : {"con", "prn", "aux", "nul"}) if (low == taken) return false;
    return !(low.size() == 4 && (low.starts_with("com") || low.starts_with("lpt")) && isdigit(static_cast<unsigned char>(low[3])));
}

struct Saved { std::string name; fs::path file; };
std::vector<Saved> List() {
    std::vector<Saved> list;
    std::error_code e;
    for (fs::directory_iterator at(Folder(), e), end; !e && at != end; at.increment(e)) {
        if (_wcsicmp(at->path().extension().c_str(), L".txt")) continue;
        bool lost;
        const std::string name = Narrow(at->path().stem().wstring(), &lost);
        if (!lost) list.push_back({name, at->path()});
    }
    std::sort(list.begin(), list.end(), [](const Saved &a, const Saved &b) { return Lower(a.name) < Lower(b.name); });
    return list;
}
// Only files that are really in the folder can be found, whatever the name says.
const Saved *Find(const std::vector<Saved> &list, const std::string &name) {
    std::string low = Lower(name);
    for (int i = 0; i < 2; i++) {
        for (const Saved &s : list) if (Lower(s.name) == low) return &s;
        if (!low.ends_with(".txt")) break;
        low.resize(low.size() - 4);
    }
    return nullptr;
}
bool ReadAll(const fs::path &file, std::string &text) {
    std::error_code e;
    const auto size = fs::file_size(file, e);
    if (e || size > kBiggestFile) return false;
    std::ifstream f(file, std::ios::binary);
    if (!f) return false;
    text.assign(std::istreambuf_iterator<char>(f), {});
    return !f.bad();
}
// First to a new file, then in its place. If something goes wrong half way, the old one is still whole.
bool WriteAll(const fs::path &file, const std::string &text) {
    std::error_code e;
    fs::create_directories(file.parent_path(), e);
    fs::path fresh = file;
    fresh += L".new";
    {
        std::ofstream f(fresh, std::ios::binary | std::ios::trunc);
        f.write(text.data(), static_cast<std::streamsize>(text.size()));
        f.flush();
        if (!f) { f.close(); fs::remove(fresh, e); return false; }
    }
    if (MoveFileExW(fresh.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
    fs::remove(fresh, e);
    return false;
}

// ---------- your previous settings ----------
// They are kept in one file, with two notes. "in use" is the mark of what was put in their place: as long as you change
// nothing about that, loading one more thing does not push your own settings out. "loaded" says they were not yours either.
struct Previous { bool there = false, loaded = false; std::string inUse; Setup setup; };
Previous ReadPrevious() {
    Previous p;
    std::string text;
    if (!ReadAll(UndoFile(), text)) return p;
    p.setup = Read(text);
    p.there = p.setup.ok;
    p.loaded = text.find("\n// loaded") != std::string::npos;
    const std::string note = "\n// in use ";
    if (const size_t at = text.find(note); at != std::string::npos) p.inUse = text.substr(at + note.size(), 8);
    return p;
}
bool WritePrevious(const Values &values, bool loaded, const std::string &inUse) {
    return WriteAll(UndoFile(), Write(values) + (loaded ? "// loaded\n" : "") + (inUse.empty() ? "" : "// in use " + inUse + "\n"));
}
// Keeps what you have now, then changes to the new one.
bool Change(const Values &to) {
    const Values now = Now();
    const Previous p = ReadPrevious();
    const bool notYours = p.there && !p.inUse.empty() && p.inUse == Mark(now);
    if (!WritePrevious(notYours ? p.setup.values : now, notYours && p.loaded, Mark(to))) return false;
    Use(to);
    return true;
}
const char *const kCannotKeep = "Your present settings could not be kept, so nothing was changed. Is the game's folder read-only?";

// ---------- the crosshair's code ----------
// One byte each, in this order. Never change the order: old codes have to keep working. New settings go at the end, and a
// code without them leaves those at normal.
constexpr const char *kCrosshair[] = {"crosshair_style", "crosshair_size", "crosshair_gap", "crosshair_thickness", "crosshair_dot", "crosshair_t", "crosshair_outline", "crosshair_red", "crosshair_green", "crosshair_blue", "crosshair_alpha"};
constexpr uint8_t kCodeVersion = 1;
constexpr const char *kLetters = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";   // without I, L, O and U, which are easy to mix up
constexpr const char *kPrefix = "OXET-";
constexpr int kGroup = 5;

uint16_t Sum(const std::vector<uint8_t> &bytes, size_t count) {   // CRC-16. A mistyped letter never goes unnoticed
    uint16_t sum = 0xFFFF;
    for (size_t i = 0; i < count; i++) {
        sum ^= static_cast<uint16_t>(bytes[i] << 8);
        for (int b = 0; b < 8; b++) sum = static_cast<uint16_t>(sum & 0x8000 ? sum << 1 ^ 0x1021 : sum << 1);
    }
    return static_cast<uint16_t>(~sum);   // turned around, or a 0 behind the code would go unnoticed
}
int Letter(char c) {
    c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    if (c == 'O') c = '0';
    if (c == 'I' || c == 'L') c = '1';
    const char *at = c ? strchr(kLetters, c) : nullptr;
    return at ? static_cast<int>(at - kLetters) : -1;
}

// ---------- the clipboard ----------
bool Copy(const std::string &text) {
    if (!OpenClipboard(nullptr)) return false;
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, text.size() + 1);
    bool ok = false;
    if (memory) {
        if (void *to = GlobalLock(memory)) { memcpy(to, text.c_str(), text.size() + 1); GlobalUnlock(memory); }
        EmptyClipboard();
        ok = SetClipboardData(CF_TEXT, memory) != nullptr;
        if (!ok) GlobalFree(memory);
    }
    CloseClipboard();
    return ok;
}
std::string Paste() {
    if (!OpenClipboard(nullptr)) return "";
    std::string text;
    if (HANDLE memory = GetClipboardData(CF_TEXT)) if (const auto *from = static_cast<const char *>(GlobalLock(memory))) {
        text.assign(from, strnlen(from, std::min<size_t>(GlobalSize(memory), 4096)));
        GlobalUnlock(memory);
    }
    CloseClipboard();
    return text;
}

// ---------- console commands ----------
std::string g_asked;   // the name that is waiting for a second "save", because it already exists
std::string Typed() {
    std::string all;
    for (int i = 1; i < g_engine->Cmd_Argc(); i++) all += (i > 1 ? " " : "") + std::string(g_engine->Cmd_Argv(i));
    return Trim(all);
}
// A file's name can hold a %, which must never reach the engine's printing: it could take it for a place to fill in.
void Say(std::string text) {
    std::replace(text.begin(), text.end(), '%', '_');
    g_engine->pfnConsolePrint((text + "\n").c_str());
}
void SaveCommand() {
    const std::string name = Typed();
    Say(name.empty() ? "Type a name behind it. For example: oxet_save awp" : Save(name).text);
}
void LoadCommand() {
    const std::string name = Typed();
    if (!name.empty()) { Say(Load(name).text); return; }
    const auto names = Names();
    if (names.empty()) { Say("You have not saved a setup yet. Type oxet_save and a name."); return; }
    Say("Type one of these names behind it:");
    for (const std::string &n : names) Say("  " + n);
}
void LookCommand() {
    const std::string name = Typed();
    if (!name.empty()) { Say(UseLook(name).text); return; }
    Say("Type one of these names behind it. For example: oxet_look cs2");
    for (const looks::Look &look : looks::All()) {
        std::string key = look.key;
        key.resize(10, ' ');
        Say("  " + key + look.about);
    }
}
void ResetCommand() { Say(Reset().text); }
void UndoCommand() { Say(Undo().text); }
void ShareCommand() { Say(CopyCrosshair().text); }
void CrosshairCommand() {
    const std::string code = Typed();
    Say(code.empty() ? "Paste a code behind it. For example: crosshair_load OXET-..." : LoadCrosshair(code).text);
}
void ShowHelp() {
    Say("Oxet's setups:\n"
        "  oxet_save <name>        saves every Oxet setting under a name\n"
        "  oxet_load <name>        loads it. Without a name it lists what you have saved\n"
        "  oxet_look <name>        a complete look: classic, csgo, cs2 or minimal\n"
        "  oxet_undo               brings back your settings from before you loaded something\n"
        "  oxet_reset              puts everything in Oxet back to normal\n"
        "  crosshair_share         shows your crosshair as a short code and copies it\n"
        "  crosshair_load <code>   uses the crosshair from a code\n"
        "To share a setup, send its file. To use one, put the file in this folder:");
    Say("  " + Narrow(Folder().wstring()));
    Say("Each part of Oxet lists its own commands with: viewmodel_help, crosshair_help, scope_help, hud_help, killfeed_help, chat_help, damage_help, messages_help, weapons_help, scoreboard_help, buymenu_help, stats_help, radar_help, effects_help, firstperson_help, rt_help");
}
}

// ---------- reading and writing ----------
std::string setups::Write(const Values &values) {
    std::string text = "// A setup for Oxet 1.6. To use it, put this file in the folder cstrike\\oxet and type oxet_load and its name.\n" + (kStart + (" " + std::to_string(kVersion))) + "\n";
    for (const auto &[name, value] : values) text += name + " " + Text(value) + "\n";
    return text + kEnd + "\n";
}
Setup setups::Read(const std::string &text) {
    Setup out;
    const auto fail = [&](const char *why) { out = {}; out.why = why; return out; };
    bool started = false, ended = false;
    for (size_t at = text.starts_with("\xEF\xBB\xBF") ? 3 : 0; at < text.size();) {   // Notepad may put three bytes in front
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        const std::string line = Trim(text.substr(at, end - at));
        at = end + 1;
        if (line.empty() || line.starts_with("//")) continue;
        if (ended) return fail("it has something behind its end");
        if (line == kEnd && started) { ended = true; continue; }
        const size_t gap = line.find_first_of(" \t");
        const std::string name = line.substr(0, gap);
        float value = 0;
        const bool number = gap != std::string::npos && Number(Trim(line.substr(gap)), value);
        if (!started) {
            if (name != kStart || !number) return fail("it is not an Oxet setup");
            if (value > kVersion) return fail("it needs a newer version of Oxet");
            started = true;
            continue;
        }
        if (!number) return fail("one of its lines is not a name and a number");
        const Setting *s = Setting::Find(name.c_str());
        if (s) out.values[s->name] = Inside(*s, value); else out.unknown++;
    }
    if (!started) return fail("it is not an Oxet setup");
    if (!ended) return fail("the end is missing");
    out.ok = true;
    return out;
}

std::string setups::CrosshairCode(const Values &values) {
    std::vector<uint8_t> bytes{kCodeVersion};
    for (const char *name : kCrosshair) {
        const auto at = values.find(name);
        const Setting *s = Setting::Find(name);
        bytes.push_back(static_cast<uint8_t>(lroundf(at != values.end() ? at->second : s ? s->Normal() : 0)));
    }
    const uint16_t sum = Sum(bytes, bytes.size());
    bytes.push_back(static_cast<uint8_t>(sum >> 8));
    bytes.push_back(static_cast<uint8_t>(sum));
    std::string code = kPrefix;
    int letters = 0;
    for (size_t bit = 0; bit < bytes.size() * 8; bit += 5) {
        int five = 0;
        for (size_t b = bit; b < bit + 5; b++) five = five << 1 | (b < bytes.size() * 8 ? bytes[b / 8] >> (7 - b % 8) & 1 : 0);
        if (letters && letters % kGroup == 0) code += '-';
        code += kLetters[five];
        letters++;
    }
    return code;
}
bool setups::ReadCrosshairCode(const std::string &text, Values &values) {
    std::string big = text;
    for (char &c : big) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    const size_t start = big.find(kPrefix);
    if (start == std::string::npos) return false;
    std::vector<uint8_t> bytes;
    int held = 0, bits = 0;
    for (size_t i = start + strlen(kPrefix); i < big.size() && (big[i] == '-' || isalnum(static_cast<unsigned char>(big[i]))); i++) {
        if (big[i] == '-') continue;
        const int five = Letter(big[i]);
        if (five < 0 || bytes.size() > 200) return false;
        held = (held << 5 | five) & 0xFFFF;
        if ((bits += 5) >= 8) { bits -= 8; bytes.push_back(static_cast<uint8_t>(held >> bits)); }
    }
    if (bits >= 5 || (held & ((1 << bits) - 1))) return false;   // a letter too many
    if (bytes.size() < 4 || bytes[0] != kCodeVersion) return false;
    const uint16_t sum = Sum(bytes, bytes.size() - 2);
    if (bytes[bytes.size() - 2] != sum >> 8 || bytes.back() != (sum & 0xFF)) return false;
    Values found;
    for (size_t i = 0; i < std::size(kCrosshair); i++) {
        const Setting *s = Setting::Find(kCrosshair[i]);
        if (s) found[s->name] = i + 1 < bytes.size() - 2 ? Inside(*s, bytes[i + 1]) : s->Normal();
    }
    values = std::move(found);
    return true;
}

// ---------- what the player can do ----------
std::vector<std::string> setups::Names() {
    std::vector<std::string> names;
    for (const Saved &s : List()) names.push_back(s.name);
    return names;
}
Answer setups::Save(const std::string &wanted) {
    const std::string name = Trim(wanted), asked = std::exchange(g_asked, "");
    if (name.empty()) return {false, "Type a name first."};
    if (!GoodName(name)) return {false, "Use only letters, numbers, spaces, - and _ in the name, 32 at most."};
    const auto list = List();
    const Saved *old = Find(list, name);
    if (old && asked != Lower(name)) {
        g_asked = Lower(name);
        return {false, "You already have " + old->name + ". Save once more to replace it."};
    }
    if (!WriteAll(old ? old->file : Folder() / (name + ".txt"), Write(Now()))) return {false, "It could not be saved. Is the game's folder read-only?"};
    return {true, "Saved as " + name + "."};
}
Answer setups::Load(const std::string &wanted) {
    g_asked.clear();
    const std::string name = Trim(wanted);
    if (name.empty()) return {false, "Choose a setup first."};
    const auto list = List();
    const Saved *file = Find(list, name);
    if (!file) return {false, "There is no setup called " + name.substr(0, 64) + "."};
    std::string text;
    if (!ReadAll(file->file, text)) return {false, file->name + " could not be read. Nothing was changed."};
    const Setup setup = Read(text);
    if (!setup.ok) return {false, file->name + " was not loaded: " + setup.why + ". Nothing was changed."};
    if (Mark(setup.values) == Mark(Now())) return {true, "These are already your settings."};
    const Setting *rays = Setting::Find("rt");
    const bool before = rays && rays->Get() >= .5f;
    if (!Change(setup.values)) return {false, kCannotKeep};
    std::string say = "Loaded " + file->name + ".";
    if (rays && !before && rays->Get() >= .5f) say += " It turns on ray tracing.";
    if (setup.unknown) say += " Some of it needs a newer version of Oxet.";
    return {true, say};
}
Answer setups::UseLook(const std::string &wanted) {
    g_asked.clear();
    const looks::Look *look = looks::Find(wanted);
    if (!look) return {false, "There is no look called " + wanted.substr(0, 64) + ". Choose classic, csgo, cs2 or minimal."};
    const Values now = Now();
    Values to;   // what does not belong to a look stays
    for (const looks::Value &v : look->values) to[v.setting] = v.number;
    for (const auto &[name, value] : now) if (!looks::Belongs(name)) to[name] = value;
    if (Mark(to) == Mark(now)) return {true, std::string("You already have the ") + look->name + " look."};
    if (!Change(to)) return {false, kCannotKeep};
    return {true, std::string("You now have the ") + look->name + " look."};
}
Answer setups::Reset() {
    g_asked.clear();
    if (Mark({}) == Mark(Now())) return {true, "Everything in Oxet is already normal."};
    if (!Change({})) return {false, kCannotKeep};
    return {true, "Everything in Oxet is back to normal."};
}
Answer setups::Undo() {
    g_asked.clear();
    const Previous p = ReadPrevious();
    if (!p.there) return {false, "There is nothing to bring back yet."};
    const Values now = Now();
    if (Mark(p.setup.values) == Mark(now)) return {true, "These are already your settings."};
    const bool notYours = !p.inUse.empty() && p.inUse == Mark(now);
    if (!WritePrevious(now, notYours, p.loaded ? Mark(p.setup.values) : "")) return {false, kCannotKeep};
    Use(p.setup.values);
    return {true, "Your previous settings are back."};
}
Answer setups::CopyCrosshair() {
    g_asked.clear();
    const Values now = Now();
    if (now.at("crosshair_style") < .5f) return {false, "You use the game's own crosshair. Choose Oxet's first."};
    const std::string code = CrosshairCode(now);
    return {true, code + (Copy(code) ? "\nCopied. Paste it anywhere." : "\nIt could not be copied.")};
}
Answer setups::LoadCrosshair(const std::string &text) {
    g_asked.clear();
    Values crosshair;
    if (!ReadCrosshairCode(text, crosshair)) return {false, "That is not a whole crosshair code. Nothing was changed."};
    Values all = Now();
    for (const auto &[name, value] : crosshair) all[name] = value;
    if (Mark(all) == Mark(Now())) return {true, "That is already your crosshair."};
    if (!Change(all)) return {false, kCannotKeep};
    return {true, "You now use that crosshair."};
}
Answer setups::PasteCrosshair() {
    Values crosshair;
    const std::string text = Paste();
    if (!ReadCrosshairCode(text, crosshair)) { g_asked.clear(); return {false, "You have not copied a crosshair code."}; }
    return LoadCrosshair(text);
}
Answer setups::OpenFolder() {
    g_asked.clear();
    std::error_code e;
    fs::create_directories(Folder(), e);
    const bool ok = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", Folder().c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32;
    return {ok, ok ? "Each setup is one file. Send it, or put a friend's in there." : "The folder could not be opened."};
}

void setups::SetEngine(const cl_enginefunc_t *engine) { g_engine = engine; }
void setups::Register() {
    const std::pair<const char *, void (*)()> commands[] = {{"oxet_help", ShowHelp}, {"oxet_save", SaveCommand}, {"oxet_load", LoadCommand}, {"oxet_undo", UndoCommand}, {"oxet_look", LookCommand}, {"oxet_reset", ResetCommand}, {"crosshair_share", ShareCommand}, {"crosshair_load", CrosshairCommand}};
    for (const auto &[name, run] : commands) g_engine->pfnAddCommand(const_cast<char *>(name), run);
}
