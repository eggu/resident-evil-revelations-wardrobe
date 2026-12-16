// Reloads the figure the viewer shows, so a mod whose model (or skeleton) differs shows on it at once. Both figure
// viewers (uIdViewer02 0xa6f830, uIdViewer12 0xa6fcf0: the figures and the secret figures) load a figure when one is
// confirmed in the list (state [0x14] 10, load step [0x15] 0 -> 0xa64dd0/0xa6e8a0 with the index [0x1e0]) and free
// it when the list comes back (0xa60b20/0xa631d0). On request this frees it while it is shown, waits until the freed
// actors and scheduler have left the unit lines (they are deleted a frame or more later, and until then they hold
// the model, which a load would get back from the resource cache), then sets the load step back to 0: the viewer
// loads the same figure again, opening its archives through the mod's redirect. The viewer's update is not run
// while it waits (its figure is gone), so the screen holds still for those frames.
#include "mod.h"
#include "MinHook.h"

namespace {
typedef void(__attribute__((thiscall)) *UpdateFn)(BYTE *);
const uintptr_t kUpdate[2] = {0xa6f830, 0xa6fcf0}, kFree[2] = {0xa60b20, 0xa631d0};
const unsigned char kUpdateCode[] = {0x53, 0x55, 0x56, 0x57, 0x6a, 0xff, 0x6a, 0xff, 0x8b, 0xf1}; // both
const unsigned char kFreeCode[2][7] = {{0x53, 0x55, 0x56, 0x8b, 0xf1, 0x57, 0x8d}, {0x53, 0x55, 0x56, 0x8b, 0xf1, 0x57, 0x8d}};
const unsigned kState = 0x14, kStep = 0x15, kIndex = 0x1e0, kLoaded = 0x1e4, kModels = 0x1e8, kModelCount = 32, kScheduler = 0x270,
               kShown = 0x30c, kFade = 0x310;
const uint8_t kViewing = 10;
const int kMinFrames = 3, kMaxFrames = 600;
UpdateFn original[2];
bool ready[2];
volatile LONG requested = 0; // panel -> game thread (the same thread, but set from the panel's code)
struct Wait {
    BYTE *viewer = nullptr;
    int phase = 0; // 0 idle, 1 waiting for the old figure to go, 2 waiting for the new one to load
    int frames = 0;
    std::vector<BYTE *> old;
} wait;
BYTE *shown = nullptr; // the viewer last seen showing a loaded figure
DWORD shownAt = 0;

bool viewing(BYTE *v) { return v[kState] == kViewing && v[kStep] >= 2 && v[kLoaded] == 1; }

template <int I>
void __attribute__((thiscall)) update(BYTE *v) {
    char line[160];
    if (wait.phase == 0 && viewing(v))
        shown = v, shownAt = GetTickCount();
    if (wait.phase == 0 && requested && viewing(v)) {
        InterlockedExchange(&requested, 0);
        wait = Wait();
        wait.viewer = v, wait.phase = 1;
        for (unsigned i = 0; i < kModelCount; i++)
            if (BYTE *unit = *(BYTE **)(v + kModels + i * 4))
                wait.old.push_back(unit);
        if (BYTE *scheduler = *(BYTE **)(v + kScheduler))
            wait.old.push_back(scheduler);
        ((UpdateFn)kFree[I])(v); // as the viewer's own way back to the list does
        v[kLoaded] = 0, v[kShown] = 0;
        snprintf(line, sizeof line, "Figure reload: viewer %d figure %u freed (%u units)", I, *(unsigned *)(v + kIndex), (unsigned)wait.old.size());
        log_line(line);
        return;
    }
    if (wait.phase == 1 && wait.viewer == v) {
        if (v[kState] != kViewing) { // left the viewer meanwhile
            wait.phase = 0;
            return original[I](v);
        }
        if (++wait.frames < kMinFrames || (units_alive(wait.old) && wait.frames < kMaxFrames))
            return;
        snprintf(line, sizeof line, "Figure reload: old figure gone after %d frames%s; loading figure %u again", wait.frames,
                 wait.frames >= kMaxFrames ? " (timed out)" : "", *(unsigned *)(v + kIndex));
        log_line(line);
        v[kStep] = 0, *(float *)(v + kFade) = 0;
        wait.phase = 2, wait.frames = 0;
    }
    original[I](v);
    if (wait.phase == 2 && wait.viewer == v && (v[kState] != kViewing || v[kLoaded] == 1 || ++wait.frames > kMaxFrames * 10)) {
        snprintf(line, sizeof line, "Figure reload: %s", v[kLoaded] == 1 ? "figure loaded" : "stopped waiting");
        log_line(line);
        wait.phase = 0;
        stockings_invalidate(), parts_invalidate(), tints_invalidate(); // the figure's textures are the archive's again
    }
}
bool hook(int i, void *detour) {
    bool okay = memory_readable((void *)kUpdate[i], sizeof kUpdateCode) && !memcmp((void *)kUpdate[i], kUpdateCode, sizeof kUpdateCode) &&
                memory_readable((void *)kFree[i], sizeof kFreeCode[i]) && !memcmp((void *)kFree[i], kFreeCode[i], sizeof kFreeCode[i]) &&
                MH_CreateHook((void *)kUpdate[i], detour, (void **)&original[i]) == MH_OK && MH_EnableHook((void *)kUpdate[i]) == MH_OK;
    log_line(okay ? "Figure reload: viewer hook ready" : "Figure reload: viewer hook unavailable (other game version?)");
    return okay;
}
} // namespace

void figure_reload_install() {
    ready[0] = hook(0, (void *)update<0>);
    ready[1] = hook(1, (void *)update<1>);
}
bool figure_reload_viewing() { return wait.phase != 0 || (shown && GetTickCount() - shownAt < 500); }
bool figure_reload_pending() { return requested || wait.phase != 0; }
bool figure_reload_request(const char *why) {
    if (!figure_reload_viewing() || !(ready[0] || ready[1]))
        return false;
    bool pending = figure_reload_pending();
    InterlockedExchange(&requested, 1);
    log_line((std::string("Figure reload requested: ") + why + (pending ? " (one is pending: they make one reload)" : "")).c_str());
    return true;
}
