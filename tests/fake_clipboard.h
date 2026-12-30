// A clipboard and a folder window that exist only in a test, so running one never touches what you have copied.
// Changes the list of Windows functions a loaded file uses, for that one file.
#pragma once
#include <windows.h>

#include <cstring>
#include <string>

namespace fake {
inline std::string g_copied, g_opened;
inline bool g_busy;   // as when another program holds the clipboard
inline HGLOBAL g_given;

inline BOOL WINAPI Open(HWND) { return !g_busy; }
inline BOOL WINAPI Close() { return TRUE; }
inline BOOL WINAPI Empty() { g_copied.clear(); return TRUE; }
inline HANDLE WINAPI Set(UINT, HANDLE memory) { g_copied = static_cast<const char *>(GlobalLock(memory)); GlobalUnlock(memory); GlobalFree(memory); return memory; }
inline HANDLE WINAPI Get(UINT) {
    if (g_given) GlobalFree(g_given);
    g_given = GlobalAlloc(GMEM_MOVEABLE, g_copied.size() + 1);
    memcpy(GlobalLock(g_given), g_copied.c_str(), g_copied.size() + 1);
    GlobalUnlock(g_given);
    return g_given;
}
inline HINSTANCE WINAPI Shell(HWND, LPCWSTR, LPCWSTR file, LPCWSTR, LPCWSTR, INT) { g_opened.clear(); for (; *file; file++) g_opened += static_cast<char>(*file); return reinterpret_cast<HINSTANCE>(42); }

// Returns how many of the six it replaced.
inline int Install(HMODULE file) {
    const std::pair<const char *, void *> ours[] = {{"OpenClipboard", (void *)Open}, {"CloseClipboard", (void *)Close}, {"EmptyClipboard", (void *)Empty}, {"SetClipboardData", (void *)Set}, {"GetClipboardData", (void *)Get}, {"ShellExecuteW", (void *)Shell}};
    auto *base = reinterpret_cast<BYTE *>(file);
    const auto *pe = reinterpret_cast<const IMAGE_NT_HEADERS *>(base + reinterpret_cast<const IMAGE_DOS_HEADER *>(base)->e_lfanew);
    int replaced = 0;
    for (auto *from = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR *>(base + pe->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress); from->Name; from++) {
        const auto *name = reinterpret_cast<const IMAGE_THUNK_DATA *>(base + from->OriginalFirstThunk);
        for (auto *place = reinterpret_cast<IMAGE_THUNK_DATA *>(base + from->FirstThunk); name->u1.AddressOfData; name++, place++) {
            if (IMAGE_SNAP_BY_ORDINAL(name->u1.Ordinal)) continue;
            const char *function = reinterpret_cast<const char *>(reinterpret_cast<const IMAGE_IMPORT_BY_NAME *>(base + name->u1.AddressOfData)->Name);
            for (const auto &o : ours) if (!strcmp(function, o.first)) {
                DWORD old;
                VirtualProtect(place, sizeof *place, PAGE_READWRITE, &old);
                place->u1.Function = reinterpret_cast<ULONG_PTR>(o.second);
                VirtualProtect(place, sizeof *place, old, &old);
                replaced++;
            }
        }
    }
    return replaced;
}
}
