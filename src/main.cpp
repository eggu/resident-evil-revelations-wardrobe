// RERev Wardrobe: RE5 Wardrobe ported to Resident Evil Revelations Steam (rerev.exe, build 13298487). Pick a
// costume variant from an in-game panel. Variants live in Wardrobe\<character>\<costume>\<variant>\*.arc and
// Wardrobe\_mods in the game folder (beside rerev.exe, wherever the ASI is: Revelations' mods load from scripts\).
// The game's own files are never changed: when the game opens an archive, the open is redirected to the selected
// variant's file of the same name, and a costume whose variant changed is read again at its next load (Refresh).
// Repaint changes a costume's colour maps on the running game (live_textures.cpp, tints.cpp).
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "MinHook.h"
#include "wardrobe.h"

const char *const kVersion = "RERev Wardrobe 1.2.0";

char iniPath[MAX_PATH];
static char logPath[MAX_PATH];
std::string gameRoot, costumeRoot;
CRITICAL_SECTION guiLock, redirectLock;
static CRITICAL_SECTION logLock;

void log_line(const char *line) {
    EnterCriticalSection(&logLock);
    FILE *f = fopen(logPath, "ab");
    if (f) {
        fprintf(f, "[%lu] %s\n", GetTickCount(), line);
        fclose(f);
    }
    LeaveCriticalSection(&logLock);
}
bool memory_readable(const void *p, size_t n) {
    const uintptr_t start = (uintptr_t)p;
    if (start < 0x10000 || n > UINTPTR_MAX - start)
        return false;
    // The unpacker can guard image pages. Keep those checks query-only.
    constexpr uintptr_t imageStart = 0x400000, imageEnd = imageStart + 0xe1a000;
    if (start >= imageEnd || start + n <= imageStart)
        return !IsBadReadPtr(p, n);
    MEMORY_BASIC_INFORMATION m;
    if (!VirtualQuery(p, &m, sizeof m) || m.State != MEM_COMMIT || (m.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
        return false;
    return start + n <= (uintptr_t)m.BaseAddress + m.RegionSize;
}

static DWORD WINAPI install(void *) {
    // The last session's log is kept as .prev: after a crash it is the one that matters.
    MoveFileExA(logPath, (std::string(logPath) + ".prev").c_str(), MOVEFILE_REPLACE_EXISTING);
    log_line(kVersion);
    if ((uintptr_t)GetModuleHandle(nullptr) != 0x400000)
        return log_line("Unsupported image base; disabled"), 0;
    load_settings();
    srand(GetTickCount());
    MH_STATUS status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED)
        return log_line("MinHook initialization failed"), 0;
    install_device_capture(); // first: the game creates its device soon after it starts
    create_folders();
    tints_init();
    body_shape_init();
    scan_costumes();
    scannedTree = costumes_signature();
    char line[64];
    snprintf(line, sizeof line, "%u archive redirects active", (unsigned)redirects.size());
    log_line(line);
    cache_init(); // after the redirect table: its files are in use
    // The redirect hooks kernel32, the panel hooks IDirect3D9::CreateDevice before the game makes its device, and
    // DirectInput; Refresh hooks the game's archive request once its code is unwrapped (SteamStub).
    if (!install_redirect())
        return 0;
    install_overlay();
    install_refresh(); // last: it waits for the game's code
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH)
        return TRUE;
    DisableThreadLibraryCalls(instance);
    InitializeCriticalSection(&guiLock);
    InitializeCriticalSection(&redirectLock);
    InitializeCriticalSection(&logLock);
    GetModuleFileNameA(instance, iniPath, MAX_PATH);
    char *slash = strrchr(iniPath, '\\');
    if (!slash)
        return FALSE;
    char exe[MAX_PATH];
    DWORD n = GetModuleFileNameA(nullptr, exe, MAX_PATH);
    char *exeSlash = n && n < MAX_PATH ? strrchr(exe, '\\') : nullptr;
    if (!exeSlash)
        return FALSE;
    gameRoot = std::string(exe, exeSlash + 1);
    costumeRoot = gameRoot + "Wardrobe";
    strcpy(slash + 1, "RERev.Wardrobe.ini");
    strcpy(logPath, iniPath);
    strcpy(strrchr(logPath, '\\') + 1, "RERev.Wardrobe.log");
    HANDLE thread = CreateThread(nullptr, 0, install, nullptr, 0, nullptr);
    if (!thread)
        return FALSE;
    CloseHandle(thread);
    return TRUE;
}