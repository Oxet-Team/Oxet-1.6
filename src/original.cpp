#include "original.h"

#include <cwchar>

namespace original {
FFn F;
InitializeFn Initialize;
HudInitFn HudInit;
RedrawFn Redraw;
CalcRefdefFn CalcRefdef;
StudioEventFn StudioEvent;
StudioInterfaceFn StudioInterface;
HudInitFn DrawNormalTriangles;
HudInitFn CreateEntities;
HudInitFn HudShutdown;
void (*TxferLocalOverrides)(entity_state_s *, const clientdata_s *);
int (*UpdateClientData)(client_data_t *, float);
int (*IsThirdPerson)();
void (*ChatInputPosition)(int *, int *);
int (*KeyEvent)(int, int, const char *);
void (*CreateMove)(float, usercmd_s *, int);
}

#define X(name) extern "C" void *original_##name;
#include "exports.inc"
#undef X

#define X(name) void *original_##name = nullptr;
#include "exports.inc"
#undef X

namespace {
[[noreturn]] void Stop(const wchar_t *message) {
    MessageBoxW(nullptr, message, L"Oxet 1.6", MB_ICONERROR | MB_SETFOREGROUND);
    ExitProcess(1);
}

// Which version of the game a file is from, by the time it was made: 1 is steam_legacy, 2 is today's, 0 is one we do not know.
int VersionOf(HMODULE dll) {
    const auto *file = reinterpret_cast<const BYTE *>(dll);
    switch (reinterpret_cast<const IMAGE_NT_HEADERS32 *>(file + reinterpret_cast<const IMAGE_DOS_HEADER *>(file)->e_lfanew)->FileHeader.TimeDateStamp) {
    case 0x5F28CDE0: case 0x5F3D8DCC: case 0x5F3D8DC6: return 1;   // client.dll, hw.dll, sw.dll
    case 0x657762F5: case 0x670493DA: case 0x67049263: return 2;
    default: return 0;
    }
}

template <class T> void Find(HMODULE dll, const char *name, T &out) {
    out = reinterpret_cast<T>(GetProcAddress(dll, name));
}
}

extern "C" void __cdecl original::LoadOriginal() {
    static bool loaded = false;
    if (loaded) return;

    // Look beside our own file, never in the search path, so the right copy is always used.
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&original::LoadOriginal), &self);
    static wchar_t path[4096];
    const DWORD length = GetModuleFileNameW(self, path, 4000);
    wchar_t *slash = length && length < 4000 ? wcsrchr(path, L'\\') : nullptr;
    if (!slash) Stop(L"Oxet could not work out where it is installed.");
    wcscpy_s(slash + 1, 90, L"client_orig.dll");

    // Steam puts its own client.dll back when you change the version of the game, but leaves client_orig.dll from the other one.
    // Looked at before it is loaded, because next to the wrong engine it often will not load at all.
    if (const HMODULE look = LoadLibraryExW(path, nullptr, LOAD_LIBRARY_AS_DATAFILE)) {
        const int version = VersionOf(reinterpret_cast<HMODULE>(reinterpret_cast<ULONG_PTR>(look) & ~ULONG_PTR(3)));   // Windows marks these in the lowest bits
        FreeLibrary(look);
        for (const wchar_t *name : {L"hw.dll", L"sw.dll"}) {
            const HMODULE engine = GetModuleHandleW(name);
            if (engine && version && VersionOf(engine) && VersionOf(engine) != version)
                Stop(L"client_orig.dll is from another version of the game. This happens when you change the version in Steam.\n\nDelete client.dll and client_orig.dll, let Steam verify the game files, then install Oxet again.");
        }
    }
    HMODULE dll = LoadLibraryW(path);
    if (!dll) Stop(L"client_orig.dll is missing or would not load.\n\nIt is the game's own client.dll, renamed. Install Oxet again to put it back.");
    if (GetProcAddress(dll, "OxetVersion")) Stop(L"client_orig.dll is a second copy of Oxet, not the game's own file.\n\nVerify the game files in Steam, then install Oxet again.");
#define X(name) original_##name = reinterpret_cast<void *>(GetProcAddress(dll, #name));
#include "exports.inc"
#undef X
    Find(dll, "F", F);
    Find(dll, "Initialize", Initialize);
    Find(dll, "HUD_Init", HudInit);
    Find(dll, "HUD_Redraw", Redraw);
    Find(dll, "V_CalcRefdef", CalcRefdef);
    Find(dll, "HUD_StudioEvent", StudioEvent);
    Find(dll, "HUD_GetStudioModelInterface", StudioInterface);
    Find(dll, "HUD_DrawNormalTriangles", DrawNormalTriangles);
    Find(dll, "HUD_CreateEntities", CreateEntities);
    Find(dll, "HUD_Shutdown", HudShutdown);
    Find(dll, "HUD_TxferLocalOverrides", TxferLocalOverrides);
    Find(dll, "HUD_UpdateClientData", UpdateClientData);
    Find(dll, "CL_IsThirdPerson", IsThirdPerson);
    Find(dll, "HUD_ChatInputPosition", ChatInputPosition);
    Find(dll, "HUD_Key_Event", KeyEvent);
    Find(dll, "CL_CreateMove", CreateMove);
    if (!Initialize || !HudInit || !CalcRefdef) Stop(L"This version of Counter-Strike is not supported: client_orig.dll is missing functions Oxet needs.");
    loaded = true;
}

// Each forwarder jumps straight to the original with every register and argument untouched,
// so Oxet does not need to know what the function takes or returns.
#define X(name)                                                  \
    extern "C" __declspec(naked) void Forward_##name() {         \
        __asm { pushad }                                         \
        __asm { call original::LoadOriginal }                    \
        __asm { popad }                                          \
        __asm { jmp dword ptr [original_##name] }                \
    }
#include "exports.inc"
#undef X
