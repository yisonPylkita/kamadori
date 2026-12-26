#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <winternl.h>
#include <d3d9.h>
#include <psapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hud.h"

#define FRAME_RING 2048
#define FPS_WINDOW_MS 1000.0
#define STATS_WINDOW_MS 10000.0
#define METRICS_INTERVAL_MS 200

typedef IDirect3D9 *(WINAPI *Direct3DCreate9_fn)(UINT);
typedef NTSTATUS (WINAPI *NtQuerySystemInformation_fn)(SYSTEM_INFORMATION_CLASS, PVOID, ULONG, PULONG);

typedef struct {
    float ms;
    double t_ms;
} FrameSample;

static HMODULE g_real_d3d9;
static Direct3DCreate9_fn g_real_create9;
static IDirect3D9ExVtbl g_d3d9_vtable;
static IDirect3DDevice9ExVtbl g_device_vtable;
static IDirect3DSwapChain9ExVtbl g_swapchain_vtable;
static HRESULT (STDMETHODCALLTYPE *g_orig_create_device)(IDirect3D9Ex *, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS *, IDirect3DDevice9 **);
static HRESULT (STDMETHODCALLTYPE *g_orig_create_device_ex)(IDirect3D9Ex *, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS *, D3DDISPLAYMODEEX *, IDirect3DDevice9Ex **);
static HRESULT (STDMETHODCALLTYPE *g_orig_present)(IDirect3DDevice9Ex *, const RECT *, const RECT *, HWND, const RGNDATA *);
static HRESULT (STDMETHODCALLTYPE *g_orig_present_ex)(IDirect3DDevice9Ex *, const RECT *, const RECT *, HWND, const RGNDATA *, DWORD);
static HRESULT (STDMETHODCALLTYPE *g_orig_get_swapchain)(IDirect3DDevice9Ex *, UINT, IDirect3DSwapChain9 **);
static HRESULT (STDMETHODCALLTYPE *g_orig_create_additional_swapchain)(IDirect3DDevice9Ex *, D3DPRESENT_PARAMETERS *, IDirect3DSwapChain9 **);
static HRESULT (STDMETHODCALLTYPE *g_orig_swapchain_present)(IDirect3DSwapChain9Ex *, const RECT *, const RECT *, HWND, const RGNDATA *, DWORD);
static int g_d3d9_hooked;

static LARGE_INTEGER g_qpf_freq;
static LARGE_INTEGER g_last_qpc;
static int g_have_last_qpc;
static FrameSample g_frames[FRAME_RING];
static int g_frame_head;
static int g_frame_count;
static double g_clock_ms;
static double g_last_frame_ms;
static double g_fps;
static double g_low1;
static double g_low01;
static int g_cpu_pct;
static int g_sys_pct;
static int g_ram_mb;
static unsigned long long g_sys_ram_used_mb;
static unsigned long long g_sys_ram_total_mb;
static int g_sys_ram_pct;
static int g_core_count;
static int g_core_pct[HUD_MAX_CORES];
static int g_max_core_idx;
static int g_max_core_pct;
static ULONGLONG g_prev_core_idle[HUD_MAX_CORES];
static ULONGLONG g_prev_core_kernel[HUD_MAX_CORES];
static ULONGLONG g_prev_core_user[HUD_MAX_CORES];
static int g_have_cores;
static NtQuerySystemInformation_fn g_qsi;
static int g_qsi_tried;
static ULONGLONG g_prev_cpu;
static ULONGLONG g_prev_wall;
static int g_have_cpu;
static DWORD g_last_metrics_tick;

static int g_hud_visible = 1;
static int g_hud_preset = HUD_PRESET_FULL;
static int g_key_f10;
static int g_key_f9;
static int g_key_combo_h;
static int g_key_combo_m;
static int g_logged_present;
static int g_logged_attach;
static int g_overlay_started;
static wchar_t g_log_path[MAX_PATH];
static HINSTANCE g_inst;
static HWND g_game_hwnd;

void hud_log(const char *msg)
{
    if (!g_log_path[0]) {
        wchar_t tmp[MAX_PATH];
        DWORD n = GetTempPathW(MAX_PATH, tmp);
        if (n == 0 || n + 16 >= MAX_PATH) return;
        swprintf(g_log_path, MAX_PATH, L"%s\\kamihud.log", tmp);
    }
    HANDLE f = CreateFileW(g_log_path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD wr = 0;
    WriteFile(f, msg, (DWORD)strlen(msg), &wr, NULL);
    CloseHandle(f);
}

static int cmp_desc(const void *a, const void *b)
{
    float fa = *(const float *)a;
    float fb = *(const float *)b;
    return (fa < fb) - (fa > fb);
}

static void update_core_metrics(void)
{
    if (!g_qsi_tried) {
        g_qsi_tried = 1;
        HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
        if (ntdll) g_qsi = (NtQuerySystemInformation_fn)(void *)GetProcAddress(ntdll, "NtQuerySystemInformation");
    }
    if (!g_qsi) return;
    SYSTEM_PROCESSOR_PERFORMANCE_INFORMATION spi[HUD_MAX_CORES];
    memset(spi, 0, sizeof(spi));
    ULONG retlen = 0;
    NTSTATUS st = g_qsi(SystemProcessorPerformanceInformation, spi, sizeof(spi), &retlen);
    if (st < 0) return;
    int n = (int)(retlen / sizeof(SYSTEM_PROCESSOR_PERFORMANCE_INFORMATION));
    if (n <= 0 || n > HUD_MAX_CORES) {
        n = 0;
        for (int i = 0; i < HUD_MAX_CORES; i++) {
            if (spi[i].KernelTime.QuadPart || spi[i].UserTime.QuadPart || spi[i].IdleTime.QuadPart) n = i + 1;
        }
    }
    if (n <= 0) return;
    int changed = 0;
    ULONGLONG total_busy = 0, total_all = 0;
    int max_idx = 0, max_pct = 0;
    for (int i = 0; i < n; i++) {
        ULONGLONG idle = (ULONGLONG)spi[i].IdleTime.QuadPart;
        ULONGLONG kernel = (ULONGLONG)spi[i].KernelTime.QuadPart;
        ULONGLONG user = (ULONGLONG)spi[i].UserTime.QuadPart;
        if (g_have_cores && g_core_count == n) {
            ULONGLONG didle = idle - g_prev_core_idle[i];
            ULONGLONG dkernel = kernel - g_prev_core_kernel[i];
            ULONGLONG duser = user - g_prev_core_user[i];
            ULONGLONG dall = dkernel + duser;
            ULONGLONG dbusy = (dall > didle) ? (dall - didle) : 0;
            int pct = dall > 0 ? (int)((dbusy * 100ULL) / dall) : 0;
            if (pct < 0) pct = 0;
            if (pct > 100) pct = 100;
            g_core_pct[i] = pct;
            if (pct > max_pct) {
                max_pct = pct;
                max_idx = i;
            }
            total_busy += dbusy;
            total_all += dall;
            changed = 1;
        }
        g_prev_core_idle[i] = idle;
        g_prev_core_kernel[i] = kernel;
        g_prev_core_user[i] = user;
    }
    g_core_count = n;
    if (changed) {
        if (total_all > 0) {
            g_sys_pct = (int)((total_busy * 100ULL) / total_all);
            if (g_sys_pct > 100) g_sys_pct = 100;
        }
        g_max_core_idx = max_idx;
        g_max_core_pct = max_pct;
    }
    g_have_cores = 1;
}

static void update_system_memory(void)
{
    MEMORYSTATUSEX ms;
    memset(&ms, 0, sizeof(ms));
    ms.dwLength = sizeof(ms);
    if (GlobalMemoryStatusEx(&ms) && ms.ullTotalPhys > 0) {
        g_sys_ram_total_mb = ms.ullTotalPhys / (1024ULL * 1024ULL);
        g_sys_ram_used_mb = (ms.ullTotalPhys - ms.ullAvailPhys) / (1024ULL * 1024ULL);
        g_sys_ram_pct = (int)ms.dwMemoryLoad;
    } else {
        g_sys_ram_total_mb = 0;
        g_sys_ram_used_mb = 0;
        g_sys_ram_pct = 0;
    }
}

static void publish_state(void)
{
    HudState snap;
    memset(&snap, 0, sizeof(snap));
    snap.fps = g_fps;
    snap.frame_ms = g_last_frame_ms;
    snap.low1 = g_low1;
    snap.low01 = g_low01;
    snap.cpu_pct = g_cpu_pct;
    snap.sys_pct = g_sys_pct;
    snap.core_count = g_core_count;
    for (int i = 0; i < g_core_count && i < HUD_MAX_CORES; i++) snap.core_pct[i] = g_core_pct[i];
    snap.max_core_idx = g_max_core_idx;
    snap.max_core_pct = g_max_core_pct;
    snap.ram_mb = g_ram_mb;
    snap.sys_ram_used_mb = g_sys_ram_used_mb;
    snap.sys_ram_total_mb = g_sys_ram_total_mb;
    snap.sys_ram_pct = g_sys_ram_pct;
    int n = g_frame_count < HUD_GRAPH_FRAMES ? g_frame_count : HUD_GRAPH_FRAMES;
    int start = (g_frame_head - n + FRAME_RING) % FRAME_RING;
    for (int i = 0; i < n; i++) {
        int idx = (start + i) % FRAME_RING;
        snap.hist_ms[i] = g_frames[idx].ms;
    }
    snap.hist_n = n;
    snap.visible = g_hud_visible;
    snap.preset = g_hud_preset;
    snap.game_hwnd = g_game_hwnd;
    hud_overlay_publish(&snap);
}

static void update_metrics(void)
{
    DWORD now = GetTickCount();
    if (g_last_metrics_tick && (DWORD)(now - g_last_metrics_tick) < METRICS_INTERVAL_MS) return;
    g_last_metrics_tick = now ? now : 1;

    if (g_frame_count > 0) {
        static float arr[FRAME_RING];
        int count = 0;
        int fps_count = 0;
        double cutoff = g_clock_ms - STATS_WINDOW_MS;
        double fps_cutoff = g_clock_ms - FPS_WINDOW_MS;
        double fps_sum = 0.0;
        int start = (g_frame_head - g_frame_count + FRAME_RING) % FRAME_RING;
        for (int i = 0; i < g_frame_count; i++) {
            int idx = (start + i) % FRAME_RING;
            double t = g_frames[idx].t_ms;
            if (t >= cutoff) arr[count++] = g_frames[idx].ms;
            if (t >= fps_cutoff) {
                fps_sum += g_frames[idx].ms;
                fps_count++;
            }
        }
        if (fps_count > 0) {
            double favg = fps_sum / (double)fps_count;
            g_fps = favg > 0.0 ? 1000.0 / favg : 0.0;
        }
        if (count > 0) {
            qsort(arr, (size_t)count, sizeof(float), cmp_desc);
            int k1 = (int)(count * 0.01);
            if (k1 < 1) k1 = 1;
            if (k1 > count) k1 = count;
            int k2 = (int)(count * 0.001);
            if (k2 < 1) k2 = 1;
            if (k2 > count) k2 = count;
            double s1 = 0.0, s2 = 0.0;
            for (int i = 0; i < k1; i++) s1 += arr[i];
            for (int i = 0; i < k2; i++) s2 += arr[i];
            double m1 = s1 / (double)k1;
            double m2 = s2 / (double)k2;
            g_low1 = m1 > 0.0 ? 1000.0 / m1 : 0.0;
            g_low01 = m2 > 0.0 ? 1000.0 / m2 : 0.0;
        }
    }

    FILETIME ctime, etime, ktime, utime;
    if (GetProcessTimes(GetCurrentProcess(), &ctime, &etime, &ktime, &utime)) {
        ULONGLONG k = ((ULONGLONG)ktime.dwHighDateTime << 32) | ktime.dwLowDateTime;
        ULONGLONG u = ((ULONGLONG)utime.dwHighDateTime << 32) | utime.dwLowDateTime;
        GetSystemTimeAsFileTime(&ctime);
        ULONGLONG wall = ((ULONGLONG)ctime.dwHighDateTime << 32) | ctime.dwLowDateTime;
        if (g_have_cpu && wall > g_prev_wall) {
            ULONGLONG dcpu = (k + u) - g_prev_cpu;
            ULONGLONG dwall = wall - g_prev_wall;
            g_cpu_pct = (int)((dcpu * 100ULL) / dwall);
        }
        g_prev_cpu = k + u;
        g_prev_wall = wall;
        g_have_cpu = 1;
    }

    PROCESS_MEMORY_COUNTERS pmc;
    memset(&pmc, 0, sizeof(pmc));
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
        g_ram_mb = (int)(pmc.WorkingSetSize / (1024 * 1024));
    }

    update_system_memory();
    update_core_metrics();
    publish_state();
}

static int key_down(int vk)
{
    return (GetAsyncKeyState(vk) & 0x8000) != 0;
}

static void check_hotkeys(void)
{
    int ctrl = key_down(VK_CONTROL);
    int shift = key_down(VK_SHIFT);
    int f10 = key_down(VK_F10);
    int combo_h = ctrl && shift && key_down((int)'H');
    int f9 = key_down(VK_F9);
    int combo_m = ctrl && shift && key_down((int)'M');
    if ((f10 && !g_key_f10) || (combo_h && !g_key_combo_h)) {
        g_hud_visible = !g_hud_visible;
        hud_log(g_hud_visible ? "hud shown\r\n" : "hud hidden\r\n");
        publish_state();
    }
    if ((f9 && !g_key_f9) || (combo_m && !g_key_combo_m)) {
        g_hud_preset = (g_hud_preset + 1) % HUD_PRESET_COUNT;
        if (g_hud_preset == HUD_PRESET_FULL) hud_log("preset full\r\n");
        else if (g_hud_preset == HUD_PRESET_COMPACT) hud_log("preset compact\r\n");
        else hud_log("preset minimal\r\n");
        publish_state();
    }
    g_key_f10 = f10;
    g_key_combo_h = combo_h;
    g_key_f9 = f9;
    g_key_combo_m = combo_m;
}

static void note_frame(void)
{
    if (!g_qpf_freq.QuadPart) QueryPerformanceFrequency(&g_qpf_freq);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (g_have_last_qpc && g_qpf_freq.QuadPart > 0) {
        double ms = (double)(now.QuadPart - g_last_qpc.QuadPart) * 1000.0 / (double)g_qpf_freq.QuadPart;
        if (ms > 0.0 && ms < 1000.0) {
            g_last_frame_ms = ms;
            g_clock_ms += ms;
            g_frames[g_frame_head].ms = (float)ms;
            g_frames[g_frame_head].t_ms = g_clock_ms;
            g_frame_head = (g_frame_head + 1) % FRAME_RING;
            if (g_frame_count < FRAME_RING) g_frame_count++;
        }
    }
    g_last_qpc = now;
    g_have_last_qpc = 1;
    if (!g_overlay_started) {
        g_overlay_started = 1;
        hud_overlay_start(g_inst, g_game_hwnd);
    }
    check_hotkeys();
    update_metrics();
}

static HRESULT STDMETHODCALLTYPE hook_present(IDirect3DDevice9Ex *This, const RECT *pSourceRect, const RECT *pDestRect, HWND hDestWindowOverride, const RGNDATA *pDirtyRegion)
{
    if (!g_logged_present) {
        g_logged_present = 1;
        hud_log("first Present intercepted\r\n");
    }
    note_frame();
    return g_orig_present(This, pSourceRect, pDestRect, hDestWindowOverride, pDirtyRegion);
}

static HRESULT STDMETHODCALLTYPE hook_present_ex(IDirect3DDevice9Ex *This, const RECT *pSourceRect, const RECT *pDestRect, HWND hDestWindowOverride, const RGNDATA *pDirtyRegion, DWORD flags)
{
    note_frame();
    return g_orig_present_ex(This, pSourceRect, pDestRect, hDestWindowOverride, pDirtyRegion, flags);
}

static HRESULT STDMETHODCALLTYPE hook_swapchain_present(IDirect3DSwapChain9Ex *This, const RECT *pSourceRect, const RECT *pDestRect, HWND hDestWindowOverride, const RGNDATA *pDirtyRegion, DWORD dwFlags)
{
    note_frame();
    return g_orig_swapchain_present(This, pSourceRect, pDestRect, hDestWindowOverride, pDirtyRegion, dwFlags);
}

static void hook_swapchain(IDirect3DSwapChain9 *sc)
{
    if (!sc) return;
    IDirect3DSwapChain9Ex *ex = (IDirect3DSwapChain9Ex *)sc;
    if (ex->lpVtbl == &g_swapchain_vtable) return;
    memcpy(&g_swapchain_vtable, ex->lpVtbl, sizeof(g_swapchain_vtable));
    g_orig_swapchain_present = g_swapchain_vtable.Present;
    g_swapchain_vtable.Present = hook_swapchain_present;
    ex->lpVtbl = &g_swapchain_vtable;
}

static HRESULT STDMETHODCALLTYPE hook_get_swapchain(IDirect3DDevice9Ex *This, UINT index, IDirect3DSwapChain9 **swapchain)
{
    HRESULT hr = g_orig_get_swapchain(This, index, swapchain);
    if (SUCCEEDED(hr) && swapchain && *swapchain) hook_swapchain(*swapchain);
    return hr;
}

static HRESULT STDMETHODCALLTYPE hook_create_additional_swapchain(IDirect3DDevice9Ex *This, D3DPRESENT_PARAMETERS *pp, IDirect3DSwapChain9 **swapchain)
{
    HRESULT hr = g_orig_create_additional_swapchain(This, pp, swapchain);
    if (SUCCEEDED(hr) && swapchain && *swapchain) hook_swapchain(*swapchain);
    return hr;
}

static void hook_device(IDirect3DDevice9 *dev)
{
    if (!dev) return;
    IDirect3DDevice9Ex *ex = (IDirect3DDevice9Ex *)dev;
    if (ex->lpVtbl == &g_device_vtable) return;
    memcpy(&g_device_vtable, ex->lpVtbl, sizeof(g_device_vtable));
    g_orig_present = g_device_vtable.Present;
    g_device_vtable.Present = hook_present;
    g_orig_present_ex = g_device_vtable.PresentEx;
    g_device_vtable.PresentEx = hook_present_ex;
    g_orig_get_swapchain = g_device_vtable.GetSwapChain;
    g_device_vtable.GetSwapChain = hook_get_swapchain;
    g_orig_create_additional_swapchain = g_device_vtable.CreateAdditionalSwapChain;
    g_device_vtable.CreateAdditionalSwapChain = hook_create_additional_swapchain;
    ex->lpVtbl = &g_device_vtable;
}

static void note_game_window(HWND focus, D3DPRESENT_PARAMETERS *pp)
{
    HWND w = (pp && pp->hDeviceWindow) ? pp->hDeviceWindow : focus;
    if (w) g_game_hwnd = w;
}

static HRESULT STDMETHODCALLTYPE hook_create_device(IDirect3D9Ex *This, UINT Adapter, D3DDEVTYPE DeviceType, HWND hFocusWindow, DWORD BehaviorFlags, D3DPRESENT_PARAMETERS *pPresentationParameters, IDirect3DDevice9 **ppReturnedDeviceInterface)
{
    HRESULT hr = g_orig_create_device(This, Adapter, DeviceType, hFocusWindow, BehaviorFlags, pPresentationParameters, ppReturnedDeviceInterface);
    if (SUCCEEDED(hr) && ppReturnedDeviceInterface && *ppReturnedDeviceInterface) {
        note_game_window(hFocusWindow, pPresentationParameters);
        hook_device(*ppReturnedDeviceInterface);
    }
    return hr;
}

static HRESULT STDMETHODCALLTYPE hook_create_device_ex(IDirect3D9Ex *This, UINT Adapter, D3DDEVTYPE DeviceType, HWND hFocusWindow, DWORD BehaviorFlags, D3DPRESENT_PARAMETERS *pPresentationParameters, D3DDISPLAYMODEEX *pFullscreenDisplayMode, IDirect3DDevice9Ex **ppReturnedDeviceInterface)
{
    HRESULT hr = g_orig_create_device_ex(This, Adapter, DeviceType, hFocusWindow, BehaviorFlags, pPresentationParameters, pFullscreenDisplayMode, ppReturnedDeviceInterface);
    if (SUCCEEDED(hr) && ppReturnedDeviceInterface && *ppReturnedDeviceInterface) {
        note_game_window(hFocusWindow, pPresentationParameters);
        hook_device((IDirect3DDevice9 *)*ppReturnedDeviceInterface);
    }
    return hr;
}

static void hook_d3d9(IDirect3D9 *d3d)
{
    IDirect3D9Ex *ex = (IDirect3D9Ex *)d3d;
    if (!g_d3d9_hooked) {
        memcpy(&g_d3d9_vtable, ex->lpVtbl, sizeof(g_d3d9_vtable));
        g_orig_create_device = g_d3d9_vtable.CreateDevice;
        g_d3d9_vtable.CreateDevice = hook_create_device;
        g_orig_create_device_ex = g_d3d9_vtable.CreateDeviceEx;
        g_d3d9_vtable.CreateDeviceEx = hook_create_device_ex;
        g_d3d9_hooked = 1;
    }
    ex->lpVtbl = &g_d3d9_vtable;
}

static IDirect3D9 *WINAPI Hook_Direct3DCreate9(UINT sdk_version)
{
    if (!g_real_create9) {
        if (!g_real_d3d9) g_real_d3d9 = LoadLibraryW(L"d3d9.dll");
        if (g_real_d3d9) g_real_create9 = (Direct3DCreate9_fn)(void *)GetProcAddress(g_real_d3d9, "Direct3DCreate9");
    }
    if (!g_real_create9) return NULL;
    IDirect3D9 *d3d = g_real_create9(sdk_version);
    if (!d3d) return NULL;
    hook_d3d9(d3d);
    return d3d;
}

static void patch_iat_module(HMODULE mod, ULONG_PTR real_target, void *hook)
{
    if (!mod) return;
    unsigned char *base = (unsigned char *)mod;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return;
    IMAGE_NT_HEADERS32 *nt = (IMAGE_NT_HEADERS32 *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return;
    DWORD rva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (!rva) return;
    IMAGE_IMPORT_DESCRIPTOR *desc = (IMAGE_IMPORT_DESCRIPTOR *)(base + rva);
    for (; desc->Name; desc++) {
        const char *dllname = (const char *)(base + desc->Name);
        if (_stricmp(dllname, "d3d9.dll") != 0) continue;
        IMAGE_THUNK_DATA32 *oft = desc->OriginalFirstThunk ? (IMAGE_THUNK_DATA32 *)(base + desc->OriginalFirstThunk) : NULL;
        IMAGE_THUNK_DATA32 *ft = (IMAGE_THUNK_DATA32 *)(base + desc->FirstThunk);
        for (int i = 0; ft[i].u1.Function; i++) {
            const char *name = NULL;
            if (oft && !(oft[i].u1.Ordinal & IMAGE_ORDINAL_FLAG32)) {
                IMAGE_IMPORT_BY_NAME *ibn = (IMAGE_IMPORT_BY_NAME *)(base + oft[i].u1.AddressOfData);
                name = (const char *)ibn->Name;
            }
            int match = 0;
            if (name) {
                if (strcmp(name, "Direct3DCreate9") == 0) match = 1;
            } else if (real_target) {
                if (ft[i].u1.Function == real_target) match = 1;
            } else if (oft == NULL && i == 0) {
                match = 1;
            }
            if (match) {
                DWORD oldp = 0;
                if (VirtualProtect(&ft[i].u1.Function, sizeof(ULONG_PTR), PAGE_READWRITE, &oldp)) {
                    ft[i].u1.Function = (ULONG_PTR)hook;
                    DWORD tmp = 0;
                    VirtualProtect(&ft[i].u1.Function, sizeof(ULONG_PTR), oldp, &tmp);
                }
            }
        }
    }
}

static void install_hooks(void)
{
    HMODULE d3d9 = GetModuleHandleW(L"d3d9.dll");
    ULONG_PTR target = 0;
    if (d3d9) {
        g_real_d3d9 = d3d9;
        g_real_create9 = (Direct3DCreate9_fn)(void *)GetProcAddress(d3d9, "Direct3DCreate9");
        target = (ULONG_PTR)g_real_create9;
    }
    HMODULE mods[256];
    DWORD needed = 0;
    if (EnumProcessModules(GetCurrentProcess(), mods, sizeof(mods), &needed)) {
        DWORD count = needed / sizeof(HMODULE);
        if (count > 256) count = 256;
        for (DWORD i = 0; i < count; i++) patch_iat_module(mods[i], target, (void *)Hook_Direct3DCreate9);
    } else {
        patch_iat_module(GetModuleHandleW(NULL), target, (void *)Hook_Direct3DCreate9);
        patch_iat_module(GetModuleHandleW(L"agerc.dll"), target, (void *)Hook_Direct3DCreate9);
    }
    if (!g_logged_attach) {
        g_logged_attach = 1;
        hud_log("kamihud attached\r\n");
    }
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        g_inst = inst;
        DisableThreadLibraryCalls(inst);
        hud_overlay_init();
        install_hooks();
    }
    return TRUE;
}
