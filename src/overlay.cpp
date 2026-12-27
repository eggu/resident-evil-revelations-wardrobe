// D3D9 overlay and input: the panel drawn with Dear ImGui in the game's Present, and the game's keyboard and mouse
// input held back while the panel is open. Follows RE5 Annotated Map.
#include <windows.h>
#include <d3d9.h>
#include <dinput.h>
#include "MinHook.h"
#include "imgui.h"
#include "imgui_impl_dx9.h"
#include "imgui_impl_win32.h"
#include "hook_chain.h"
#include "lang.h"
#include "wardrobe.h"
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

HWND gameWindow;
static WNDPROC oldWndProc;
static bool guiReady = false, guiAttempted = false, inputReady = false;

// ---- Input capture while the panel is open ----
typedef HRESULT(WINAPI *StateFn)(IDirectInputDevice8A *, DWORD, LPVOID);
typedef HRESULT(WINAPI *DataFn)(IDirectInputDevice8A *, DWORD, LPDIDEVICEOBJECTDATA, LPDWORD, DWORD);
static StateFn originalState[2];
static DataFn originalData[2];
// The mouse goes on to the game while it is off the panel (ImGui does not want it: the figure viewer turns the model
// by dragging), and so does the keyboard unless a text field of the panel is being typed in (copy, paste, a colour
// code). Set after each panel frame.
static volatile LONG mouseOnPanel = 1, typing = 0;
static bool mouse_device(IDirectInputDevice8A *d) { // keyboard and mouse may share these hooks: asked once per device
    static IDirectInputDevice8A *known[8];
    static bool mouse[8];
    for (int i = 0; i < 8; i++)
        if (known[i] == d)
            return mouse[i];
    DIDEVCAPS caps = {};
    caps.dwSize = sizeof caps;
    bool is = SUCCEEDED(d->GetCapabilities(&caps)) && GET_DIDEVICE_TYPE(caps.dwDevType) == DI8DEVTYPE_MOUSE;
    for (int i = 0; i < 8; i++)
        if (!known[i]) {
            known[i] = d, mouse[i] = is;
            break;
        }
    return is;
}
static bool held_back(IDirectInputDevice8A *d) { return capturing() && (mouseOnPanel || (typing && !mouse_device(d))); }
template <int I> static HRESULT WINAPI input_state(IDirectInputDevice8A *d, DWORD size, LPVOID data) {
    HRESULT hr = originalState[I](d, size, data);
    if (SUCCEEDED(hr) && held_back(d) && data)
        memset(data, 0, size);
    return hr;
}
template <int I>
static HRESULT WINAPI input_data(IDirectInputDevice8A *d, DWORD size, LPDIDEVICEOBJECTDATA data, LPDWORD count, DWORD flags) {
    HRESULT hr = originalData[I](d, size, data, count, flags);
    if (SUCCEEDED(hr) && held_back(d) && count)
        *count = 0;
    return hr;
}
static bool install_input() {
    IDirectInput8A *di = nullptr;
    if (FAILED(DirectInput8Create(GetModuleHandle(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8A, (void **)&di, nullptr)))
        return false;
    void *seenState = nullptr, *seenData = nullptr;
    bool okay = true;
    for (int i = 0; i < 2 && okay; i++) {
        IDirectInputDevice8A *device = nullptr;
        if (FAILED(di->CreateDevice(i ? GUID_SysMouse : GUID_SysKeyboard, &device, nullptr))) {
            okay = false;
            break;
        }
        void **v = *(void ***)device;
        if (v[9] != seenState) {
            okay = MH_CreateHook(v[9], i ? (void *)input_state<1> : (void *)input_state<0>, (void **)&originalState[i]) == MH_OK;
            if (okay)
                MH_QueueEnableHook(seenState = v[9]);
        }
        if (okay && v[10] != seenData) {
            okay = MH_CreateHook(v[10], i ? (void *)input_data<1> : (void *)input_data<0>, (void **)&originalData[i]) == MH_OK;
            if (okay)
                MH_QueueEnableHook(seenData = v[10]);
        }
        device->Release();
    }
    di->Release();
    if (okay)
        okay = MH_ApplyQueued() == MH_OK;
    log_line(okay ? "DirectInput keyboard and mouse capture ready" : "DirectInput capture unavailable; panel unavailable");
    return okay;
}
static LRESULT CALLBACK window_proc(HWND window, UINT msg, WPARAM wp, LPARAM lp) {
    if (inputReady && guiReady && (msg == WM_KEYUP || msg == WM_KEYDOWN) && wp == panelKey && !typing)
        return 0;
    if (capturing()) {
        EnterCriticalSection(&guiLock);
        ImGui_ImplWin32_WndProcHandler(window, msg, wp, lp);
        LeaveCriticalSection(&guiLock);
        bool mouse = msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST, keys = msg >= WM_KEYFIRST && msg <= WM_KEYLAST;
        if (((keys || msg == WM_INPUT) && (mouseOnPanel || typing)) || (mouse && mouseOnPanel))
            return 0;
    }
    return CallWindowProc(oldWndProc, window, msg, wp, lp);
}

// ---- D3D9 overlay ----
// ImGui works in window-client pixels; under Wine the window can be larger than the back buffer, which is then
// stretched to the window. Draw in back-buffer pixels so the overlay is stretched the same way.
static void to_back_buffer(ImDrawData *data, int width, int height) {
    if (width <= 0 || height <= 0 || data->DisplaySize.x <= 0 || data->DisplaySize.y <= 0 ||
        (data->DisplaySize.x == width && data->DisplaySize.y == height))
        return;
    ImVec2 scale(width / data->DisplaySize.x, height / data->DisplaySize.y);
    for (ImDrawList *list : data->CmdLists)
        for (ImDrawVert &v : list->VtxBuffer)
            v.pos.x *= scale.x, v.pos.y *= scale.y;
    data->ScaleClipRects(scale);
    data->DisplaySize = ImVec2((float)width, (float)height);
}
static void draw_frame(IDirect3DDevice9 *device) {
    if (!panel && !note_showing())
        return;
    // ImGui runs on a clean FPU; the game's x87/SSE state is restored before returning.
    alignas(16) static unsigned char fpu[512];
    __asm__ volatile("fxsave %0\n\tfninit" : "=m"(fpu));
    ImGui_ImplDX9_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    if (panel)
        draw_panel();
    if (note_showing())
        draw_note();
    ImGui::Render();
    // ImGui_ImplDX9_RenderDrawData saves and restores the device state itself; only the targets are swapped here.
    IDirect3DSurface9 *back = nullptr, *target = nullptr, *depth = nullptr;
    if (SUCCEEDED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back))) {
        D3DSURFACE_DESC desc;
        if (SUCCEEDED(back->GetDesc(&desc)))
            to_back_buffer(ImGui::GetDrawData(), (int)desc.Width, (int)desc.Height);
        device->GetRenderTarget(0, &target);
        device->GetDepthStencilSurface(&depth);
        device->SetRenderTarget(0, back);
        device->SetDepthStencilSurface(nullptr);
        if (SUCCEEDED(device->BeginScene())) {
            ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
            device->EndScene();
        }
        if (target) {
            device->SetRenderTarget(0, target);
            target->Release();
        }
        device->SetDepthStencilSurface(depth);
        if (depth)
            depth->Release();
    }
    if (back)
        back->Release();
    __asm__ volatile("fxrstor %0" ::"m"(fpu));
}

typedef HRESULT(WINAPI *PresentFn)(IDirect3DDevice9 *, const RECT *, const RECT *, HWND, const RGNDATA *);
typedef HRESULT(WINAPI *ResetFn)(IDirect3DDevice9 *, D3DPRESENT_PARAMETERS *);
static PresentFn originalPresent;
static ResetFn originalReset;
// The built-in 13 px font at scale 1, with Hangul merged in from the first Windows font that has it.
static void load_fonts() {
    ImFontAtlas *fonts = ImGui::GetIO().Fonts;
    fonts->AddFontDefault();
    char folder[MAX_PATH];
    if (!GetWindowsDirectoryA(folder, sizeof folder))
        return;
    for (const char *name : {"malgun.ttf", "NanumGothic.ttf", "gulim.ttc"}) {
        const std::string path = std::string(folder) + "\\Fonts\\" + name;
        ImFontConfig config;
        config.MergeMode = true, config.OversampleH = 1, config.PixelSnapH = true;
        if (GetFileAttributesA(path.c_str()) == INVALID_FILE_ATTRIBUTES || !fonts->AddFontFromFileTTF(path.c_str(), 15, &config, fonts->GetGlyphRangesKorean()))
            continue;
        koreanFont = true;
        return log_line(("Korean font: " + path).c_str());
    }
    log_line("No Korean font in the Windows Fonts folder: the panel stays English");
}
static void init_gui(IDirect3DDevice9 *device) {
    guiAttempted = true;
    D3DDEVICE_CREATION_PARAMETERS p{};
    if (FAILED(device->GetCreationParameters(&p)))
        return;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::StyleColorsDark();
    load_fonts();
    gameWindow = p.hFocusWindow;
    if (!ImGui_ImplWin32_Init(gameWindow) || !ImGui_ImplDX9_Init(device))
        return log_line("ImGui initialization failed");
    SetLastError(0);
    oldWndProc = (WNDPROC)SetWindowLongPtr(gameWindow, GWLP_WNDPROC, (LONG_PTR)window_proc);
    guiReady = oldWndProc != nullptr;
    log_line(guiReady ? "ImGui D3D9 overlay ready" : "Window procedure hook failed");
}
static HRESULT WINAPI present(IDirect3DDevice9 *device, const RECT *src, const RECT *dst, HWND window, const RGNDATA *dirty) {
    EnterCriticalSection(&guiLock);
    if (!guiAttempted)
        init_gui(device);
    if (guiReady) {
        if (inputReady)
            poll_keys();
        ImGui::GetIO().MouseDrawCursor = capturing();
        liveDevice = device;
        release_retired();
        live_frame();
        shape_frame();
        stockings_frame(tree);
        parts_frame(tree);
        tints_frame(tree);
        presets_frame(costumeRoot, tree);
        figures_frame();
        figures_presets_frame(costumeRoot, tree);
        draw_frame(device);
        InterlockedExchange(&mouseOnPanel, !capturing() || ImGui::GetIO().WantCaptureMouse); // closed: held back from the first frame it opens
        InterlockedExchange(&typing, capturing() && ImGui::GetIO().WantTextInput);
        liveDevice = nullptr;
    }
    LeaveCriticalSection(&guiLock);
    return originalPresent(device, src, dst, window, dirty);
}
static HRESULT WINAPI reset(IDirect3DDevice9 *device, D3DPRESENT_PARAMETERS *p) {
    EnterCriticalSection(&guiLock);
    if (guiReady)
        ImGui_ImplDX9_InvalidateDeviceObjects();
    HRESULT hr = originalReset(device, p);
    if (guiReady && SUCCEEDED(hr))
        ImGui_ImplDX9_CreateDeviceObjects();
    LeaveCriticalSection(&guiLock);
    return hr;
}
static bool replace_slot(void **slot, void *expected, void *next) {
    DWORD old, tmp;
    if (!VirtualProtect(slot, sizeof(void *), PAGE_READWRITE, &old))
        return false;
    bool okay = InterlockedCompareExchangePointer(slot, next, expected) == expected;
    VirtualProtect(slot, sizeof(void *), old, &tmp);
    return okay;
}
// The game's device. Revelations 2 keeps it in a renderer not traced yet, so the device the game creates is taken from
// IDirect3D9::CreateDevice, hooked before the game makes it (install_device_capture, at the start of the ASI's thread;
// rerev.exe imports Direct3DCreate9).
typedef HRESULT(WINAPI *CreateDeviceFn)(IDirect3D9 *, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS *, IDirect3DDevice9 **);
static CreateDeviceFn originalCreateDevice;
static IDirect3DDevice9 *volatile createdDevice;
static HRESULT WINAPI create_device(IDirect3D9 *d3d, UINT adapter, D3DDEVTYPE type, HWND window, DWORD flags, D3DPRESENT_PARAMETERS *p,
                                    IDirect3DDevice9 **out) {
    HRESULT hr = originalCreateDevice(d3d, adapter, type, window, flags, p, out);
    if (SUCCEEDED(hr) && out && *out) {
        createdDevice = *out;
        log_line("D3D9 device created by the game");
    }
    return hr;
}
void install_device_capture() {
    IDirect3D9 *d3d = Direct3DCreate9(D3D_SDK_VERSION);
    if (!d3d)
        return log_line("Direct3DCreate9 failed; panel unavailable");
    void *target = (*(void ***)d3d)[16]; // IDirect3D9::CreateDevice, shared by every IDirect3D9 of d3d9.dll
    d3d->Release();
    bool okay = MH_CreateHook(target, (void *)create_device, (void **)&originalCreateDevice) == MH_OK && MH_EnableHook(target) == MH_OK;
    log_line(okay ? "D3D9 device capture ready" : "D3D9 device capture unavailable; panel unavailable");
}
static IDirect3DDevice9 *game_device() {
    IDirect3DDevice9 *device = createdDevice;
    return device && readable(device, 4) && readable(*(void **)device, 119 * 4) ? device : nullptr;
}
static void install_gui() {
    bool resetChained = false, presentChained = false;
    void **target = nullptr;
    void *seenReset = nullptr, *seenPresent = nullptr;
    unsigned conflicts = 0;
    for (unsigned i = 0; i < 2400; i++, Sleep(50)) {
        IDirect3DDevice9 *device = game_device();
        if (!device)
            continue;
        void **v = *(void ***)device;
        if (resetChained && v != target) {
            log_line("D3D9 device table changed while chaining; panel unavailable");
            return; // the old Reset chain may still call us: its predecessor must stay valid
        }
        target = v;
        // Let the other overlays finish their startup writes before joining their chain.
        if (!resetChained && (seenReset != v[16] || seenPresent != v[17])) {
            seenReset = v[16], seenPresent = v[17];
            continue;
        }
        bool resetOkay = chain_once((ResetFn)v[16], reset, originalReset, resetChained,
            [&](ResetFn expected, ResetFn hook) { return replace_slot(&v[16], (void *)expected, (void *)hook); });
        bool presentOkay = resetOkay && chain_once((PresentFn)v[17], present, originalPresent, presentChained,
            [&](PresentFn expected, PresentFn hook) { return replace_slot(&v[17], (void *)expected, (void *)hook); });
        if (presentOkay)
            return log_line("D3D9 Present/Reset chained");
        if (++conflicts == 1 || conflicts % 100 == 0) {
            char line[200];
            snprintf(line, sizeof line, "D3D9 chain retry %u: Reset %s, Present pending (slots %p/%p, error %lu)",
                     conflicts, resetChained ? "chained" : "pending", v[16], v[17], GetLastError());
            log_line(line);
        }
    }
    log_line("D3D9 device/chain unavailable after retries; panel disabled");
}
void install_overlay() {
    inputReady = install_input();
    install_gui();
}
