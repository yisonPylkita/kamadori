#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <d3d9.h>
#include <psapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HUD_W 360
#define HUD_H 118
#define HIST_MAX 600

typedef IDirect3D9 *(WINAPI *Direct3DCreate9_fn)(UINT);

typedef struct {
    float x, y, z, rhw;
    float u, v;
} HudVertex;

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
static int g_hud_visible = 1;
static int g_key_f10;
static int g_key_combo;
static IDirect3DTexture9 *g_overlay_tex;
static int g_tex_dirty = 1;
static LARGE_INTEGER g_qpf_freq;
static LARGE_INTEGER g_last_qpc;
static int g_have_last_qpc;
static float g_hist[HIST_MAX];
static int g_hist_count;
static int g_hist_idx;
static float g_last_frame_ms;
static float g_fps;
static float g_low1;
static float g_low01;
static int g_cpu_pct;
static int g_ram_mb;
static ULONGLONG g_prev_cpu;
static ULONGLONG g_prev_wall;
static int g_have_cpu;
static DWORD g_last_metrics_tick;
static HDC g_memdc;
static HBITMAP g_dib;
static void *g_bits;
static HGDIOBJ g_old_bm;
static HFONT g_font;
static HFONT g_font_bold;
static int g_logged_present;
static int g_logged_attach;
static wchar_t g_log_path[MAX_PATH];

static void write_log(const char *msg)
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

static void ensure_gdi(void)
{
    if (g_memdc) return;
    BITMAPINFO bmi;
    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = HUD_W;
    bmi.bmiHeader.biHeight = -HUD_H;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    g_dib = CreateDIBSection(NULL, &bmi, DIB_RGB_COLORS, &g_bits, NULL, 0);
    if (!g_dib) return;
    g_memdc = CreateCompatibleDC(NULL);
    if (!g_memdc) return;
    g_old_bm = SelectObject(g_memdc, g_dib);
    g_font = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Tahoma");
    g_font_bold = CreateFontW(-14, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Tahoma");
}

static void update_metrics(void)
{
    DWORD now = GetTickCount();
    if (g_last_metrics_tick && (DWORD)(now - g_last_metrics_tick) < 200) return;
    g_last_metrics_tick = now ? now : 1;

    int n = g_hist_count;
    if (n > 0) {
        float arr[HIST_MAX];
        int count = n < HIST_MAX ? n : HIST_MAX;
        for (int i = 0; i < count; i++) {
            int idx = (g_hist_idx - count + i + HIST_MAX * 2) % HIST_MAX;
            arr[i] = g_hist[idx];
        }
        float sum = 0.0f;
        for (int i = 0; i < count; i++) sum += arr[i];
        float avg = sum / (float)count;
        g_fps = avg > 0.0f ? 1000.0f / avg : 0.0f;
        qsort(arr, (size_t)count, sizeof(float), cmp_desc);
        int k1 = count / 100;
        if (k1 < 1) k1 = 1;
        int k2 = count / 1000;
        if (k2 < 1) k2 = 1;
        float s1 = 0.0f, s2 = 0.0f;
        for (int i = 0; i < k1; i++) s1 += arr[i];
        for (int i = 0; i < k2; i++) s2 += arr[i];
        g_low1 = (s1 / (float)k1) > 0.0f ? 1000.0f / (s1 / (float)k1) : 0.0f;
        g_low01 = (s2 / (float)k2) > 0.0f ? 1000.0f / (s2 / (float)k2) : 0.0f;
    }

    FILETIME ctime, etime, ktime, utime;
    if (GetProcessTimes(GetCurrentProcess(), &ctime, &etime, &ktime, &utime)) {
        ULONGLONG k = ((ULONGLONG)ktime.dwHighDateTime << 32) | ktime.dwLowDateTime;
        ULONGLONG u = ((ULONGLONG)utime.dwHighDateTime << 32) | utime.dwLowDateTime;
        ULONGLONG wall = 0;
        GetSystemTimeAsFileTime(&ctime);
        wall = ((ULONGLONG)ctime.dwHighDateTime << 32) | ctime.dwLowDateTime;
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

    ensure_gdi();
    if (!g_memdc || !g_bits) return;

    DWORD *px = (DWORD *)g_bits;
    for (int i = 0; i < HUD_W * HUD_H; i++) px[i] = 0x00141414;

    RECT frame = { 0, 0, HUD_W, HUD_H };
    HBRUSH border = CreateSolidBrush(RGB(70, 70, 70));
    FrameRect(g_memdc, &frame, border);
    DeleteObject(border);
    SetBkMode(g_memdc, TRANSPARENT);

    wchar_t line[160];
    RECT rc;
    SelectObject(g_memdc, g_font_bold);
    SetTextColor(g_memdc, RGB(120, 220, 255));
    rc.left = 8; rc.top = 5; rc.right = HUD_W - 8; rc.bottom = 24;
    DrawTextW(g_memdc, L"Kamidori HUD   toggle: F10 / Ctrl+Shift+H", -1, &rc, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOCLIP);

    SelectObject(g_memdc, g_font);
    SetTextColor(g_memdc, RGB(240, 240, 240));
    swprintf(line, 160, L"FPS %.1f    Frame %.1f ms    CPU %d%%", g_fps, g_last_frame_ms, g_cpu_pct);
    rc.left = 8; rc.top = 24; rc.right = HUD_W - 8; rc.bottom = 42;
    DrawTextW(g_memdc, line, -1, &rc, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOCLIP);
    swprintf(line, 160, L"1%% low %.1f    0.1%% low %.1f    RAM %d MB", g_low1, g_low01, g_ram_mb);
    rc.left = 8; rc.top = 42; rc.right = HUD_W - 8; rc.bottom = 60;
    DrawTextW(g_memdc, line, -1, &rc, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOCLIP);

    int gx = 8, gy = 66, gw = HUD_W - 16, gh = 44;
    HPEN grid = CreatePen(PS_SOLID, 1, RGB(70, 70, 70));
    HGDIOBJ oldpen = SelectObject(g_memdc, grid);
    MoveToEx(g_memdc, gx, gy, NULL);
    LineTo(g_memdc, gx + gw, gy);
    MoveToEx(g_memdc, gx, gy + gh, NULL);
    LineTo(g_memdc, gx + gw, gy + gh);
    int y16 = gy + gh - (int)((16.7f / 33.0f) * (float)gh);
    MoveToEx(g_memdc, gx, y16, NULL);
    LineTo(g_memdc, gx + gw, y16);
    SelectObject(g_memdc, oldpen);
    DeleteObject(grid);

    HBRUSH green = CreateSolidBrush(RGB(80, 220, 120));
    HBRUSH yellow = CreateSolidBrush(RGB(240, 220, 80));
    HBRUSH red = CreateSolidBrush(RGB(240, 90, 90));
    int bars = g_hist_count < 100 ? g_hist_count : 100;
    for (int i = 0; i < bars; i++) {
        int idx = (g_hist_idx - bars + i + HIST_MAX * 2) % HIST_MAX;
        float ms = g_hist[idx];
        if (ms < 0.0f) ms = 0.0f;
        if (ms > 33.0f) ms = 33.0f;
        int bh = (int)((ms / 33.0f) * (float)gh);
        if (bh < 1) bh = 1;
        int bx = gx + (int)((float)i * ((float)gw / 100.0f));
        int bw = (int)((float)gw / 100.0f) - 1;
        if (bw < 1) bw = 1;
        RECT bar = { bx, gy + gh - bh, bx + bw, gy + gh };
        HBRUSH br = ms <= 18.0f ? green : (ms <= 25.0f ? yellow : red);
        FillRect(g_memdc, &bar, br);
    }
    DeleteObject(green);
    DeleteObject(yellow);
    DeleteObject(red);

    for (int i = 0; i < HUD_W * HUD_H; i++) px[i] = (px[i] & 0x00FFFFFF) | 0xE0000000;
    g_tex_dirty = 1;
}

static int ensure_texture(IDirect3DDevice9Ex *dev)
{
    if (g_overlay_tex) return 1;
    HRESULT hr = IDirect3DDevice9Ex_CreateTexture(dev, HUD_W, HUD_H, 1, D3DUSAGE_DYNAMIC, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &g_overlay_tex, NULL);
    if (FAILED(hr) || !g_overlay_tex) {
        g_overlay_tex = NULL;
        return 0;
    }
    g_tex_dirty = 1;
    return 1;
}

static void upload_texture(void)
{
    if (!g_overlay_tex || !g_bits) return;
    D3DLOCKED_RECT lr;
    if (FAILED(IDirect3DTexture9_LockRect(g_overlay_tex, 0, &lr, NULL, D3DLOCK_DISCARD))) return;
    const unsigned char *src = (const unsigned char *)g_bits;
    unsigned char *dst = (unsigned char *)lr.pBits;
    for (int y = 0; y < HUD_H; y++) {
        memcpy(dst + (size_t)y * (size_t)lr.Pitch, src + (size_t)y * HUD_W * 4, HUD_W * 4);
    }
    IDirect3DTexture9_UnlockRect(g_overlay_tex, 0);
    g_tex_dirty = 0;
}

static void draw_overlay(IDirect3DDevice9Ex *dev)
{
    if (!dev || !g_hud_visible) return;
    if (!ensure_texture(dev)) return;
    if (g_tex_dirty) upload_texture();

    IDirect3DSurface9 *oldrt = NULL;
    IDirect3DSurface9 *bb = NULL;
    if (FAILED(IDirect3DDevice9Ex_GetRenderTarget(dev, 0, &oldrt))) oldrt = NULL;
    if (FAILED(IDirect3DDevice9Ex_GetBackBuffer(dev, 0, 0, D3DBACKBUFFER_TYPE_MONO, &bb)) || !bb) {
        if (oldrt) IDirect3DSurface9_Release(oldrt);
        return;
    }
    IDirect3DDevice9Ex_SetRenderTarget(dev, 0, bb);
    D3DSURFACE_DESC bdesc;
    memset(&bdesc, 0, sizeof(bdesc));
    if (SUCCEEDED(IDirect3DSurface9_GetDesc(bb, &bdesc))) {
        static const D3DRENDERSTATETYPE states[] = {
            D3DRS_ALPHABLENDENABLE, D3DRS_SRCBLEND, D3DRS_DESTBLEND, D3DRS_ALPHATESTENABLE,
            D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_LIGHTING, D3DRS_CULLMODE,
            D3DRS_SCISSORTESTENABLE, D3DRS_STENCILENABLE, D3DRS_FOGENABLE, D3DRS_COLORWRITEENABLE,
            D3DRS_BLENDOP, D3DRS_SEPARATEALPHABLENDENABLE, D3DRS_SRGBWRITEENABLE
        };
        DWORD saved[sizeof(states) / sizeof(states[0])];
        for (size_t i = 0; i < sizeof(states) / sizeof(states[0]); i++) {
            IDirect3DDevice9Ex_GetRenderState(dev, states[i], &saved[i]);
        }
        static const D3DTEXTURESTAGESTATETYPE tstates[] = {
            D3DTSS_COLOROP, D3DTSS_COLORARG1, D3DTSS_COLORARG2,
            D3DTSS_ALPHAOP, D3DTSS_ALPHAARG1, D3DTSS_ALPHAARG2, D3DTSS_TEXCOORDINDEX
        };
        DWORD tsaved[sizeof(tstates) / sizeof(tstates[0])];
        for (size_t i = 0; i < sizeof(tstates) / sizeof(tstates[0]); i++) {
            IDirect3DDevice9Ex_GetTextureStageState(dev, 0, tstates[i], &tsaved[i]);
        }
        static const D3DSAMPLERSTATETYPE sstates[] = {
            D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER, D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV
        };
        DWORD ssaved[sizeof(sstates) / sizeof(sstates[0])];
        for (size_t i = 0; i < sizeof(sstates) / sizeof(sstates[0]); i++) {
            IDirect3DDevice9Ex_GetSamplerState(dev, 0, sstates[i], &ssaved[i]);
        }
        IDirect3DBaseTexture9 *oldtex = NULL;
        IDirect3DDevice9Ex_GetTexture(dev, 0, &oldtex);
        IDirect3DVertexShader9 *oldvs = NULL;
        IDirect3DPixelShader9 *oldps = NULL;
        IDirect3DDevice9Ex_GetVertexShader(dev, &oldvs);
        IDirect3DDevice9Ex_GetPixelShader(dev, &oldps);
        DWORD oldfvf = 0;
        IDirect3DDevice9Ex_GetFVF(dev, &oldfvf);
        D3DVIEWPORT9 oldvp;
        memset(&oldvp, 0, sizeof(oldvp));
        IDirect3DDevice9Ex_GetViewport(dev, &oldvp);
        D3DVIEWPORT9 vp;
        vp.X = 0; vp.Y = 0; vp.Width = bdesc.Width; vp.Height = bdesc.Height; vp.MinZ = 0.0f; vp.MaxZ = 1.0f;
        IDirect3DDevice9Ex_SetViewport(dev, &vp);

        IDirect3DDevice9Ex_SetVertexShader(dev, NULL);
        IDirect3DDevice9Ex_SetPixelShader(dev, NULL);
        IDirect3DDevice9Ex_SetRenderState(dev, D3DRS_ALPHABLENDENABLE, TRUE);
        IDirect3DDevice9Ex_SetRenderState(dev, D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        IDirect3DDevice9Ex_SetRenderState(dev, D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        IDirect3DDevice9Ex_SetRenderState(dev, D3DRS_ALPHATESTENABLE, FALSE);
        IDirect3DDevice9Ex_SetRenderState(dev, D3DRS_ZENABLE, FALSE);
        IDirect3DDevice9Ex_SetRenderState(dev, D3DRS_ZWRITEENABLE, FALSE);
        IDirect3DDevice9Ex_SetRenderState(dev, D3DRS_LIGHTING, FALSE);
        IDirect3DDevice9Ex_SetRenderState(dev, D3DRS_CULLMODE, D3DCULL_NONE);
        IDirect3DDevice9Ex_SetRenderState(dev, D3DRS_SCISSORTESTENABLE, FALSE);
        IDirect3DDevice9Ex_SetRenderState(dev, D3DRS_STENCILENABLE, FALSE);
        IDirect3DDevice9Ex_SetRenderState(dev, D3DRS_FOGENABLE, FALSE);
        IDirect3DDevice9Ex_SetRenderState(dev, D3DRS_COLORWRITEENABLE, 0x0F);
        IDirect3DDevice9Ex_SetRenderState(dev, D3DRS_BLENDOP, D3DBLENDOP_ADD);
        IDirect3DDevice9Ex_SetRenderState(dev, D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
        IDirect3DDevice9Ex_SetRenderState(dev, D3DRS_SRGBWRITEENABLE, FALSE);
        IDirect3DDevice9Ex_SetTextureStageState(dev, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
        IDirect3DDevice9Ex_SetTextureStageState(dev, 0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
        IDirect3DDevice9Ex_SetTextureStageState(dev, 0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
        IDirect3DDevice9Ex_SetTextureStageState(dev, 0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
        IDirect3DDevice9Ex_SetSamplerState(dev, 0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
        IDirect3DDevice9Ex_SetSamplerState(dev, 0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
        IDirect3DDevice9Ex_SetSamplerState(dev, 0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        IDirect3DDevice9Ex_SetSamplerState(dev, 0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
        IDirect3DDevice9Ex_SetTexture(dev, 0, (IDirect3DBaseTexture9 *)g_overlay_tex);
        IDirect3DDevice9Ex_SetFVF(dev, D3DFVF_XYZRHW | D3DFVF_TEX1);

        float x0 = 8.0f, y0 = 8.0f;
        float x1 = x0 + (float)HUD_W, y1 = y0 + (float)HUD_H;
        HudVertex verts[6] = {
            { x0, y0, 0.0f, 1.0f, 0.0f, 0.0f },
            { x1, y0, 0.0f, 1.0f, 1.0f, 0.0f },
            { x0, y1, 0.0f, 1.0f, 0.0f, 1.0f },
            { x1, y0, 0.0f, 1.0f, 1.0f, 0.0f },
            { x1, y1, 0.0f, 1.0f, 1.0f, 1.0f },
            { x0, y1, 0.0f, 1.0f, 0.0f, 1.0f }
        };
        IDirect3DDevice9Ex_DrawPrimitiveUP(dev, D3DPT_TRIANGLELIST, 2, verts, sizeof(HudVertex));

        IDirect3DDevice9Ex_SetFVF(dev, oldfvf);
        IDirect3DDevice9Ex_SetTexture(dev, 0, oldtex);
        if (oldtex) IDirect3DBaseTexture9_Release(oldtex);
        IDirect3DDevice9Ex_SetVertexShader(dev, oldvs);
        if (oldvs) IDirect3DVertexShader9_Release(oldvs);
        IDirect3DDevice9Ex_SetPixelShader(dev, oldps);
        if (oldps) IDirect3DPixelShader9_Release(oldps);
        for (size_t i = 0; i < sizeof(states) / sizeof(states[0]); i++) {
            IDirect3DDevice9Ex_SetRenderState(dev, states[i], saved[i]);
        }
        for (size_t i = 0; i < sizeof(tstates) / sizeof(tstates[0]); i++) {
            IDirect3DDevice9Ex_SetTextureStageState(dev, 0, tstates[i], tsaved[i]);
        }
        for (size_t i = 0; i < sizeof(sstates) / sizeof(sstates[0]); i++) {
            IDirect3DDevice9Ex_SetSamplerState(dev, 0, sstates[i], ssaved[i]);
        }
        IDirect3DDevice9Ex_SetViewport(dev, &oldvp);
    }
    if (oldrt) {
        IDirect3DDevice9Ex_SetRenderTarget(dev, 0, oldrt);
        IDirect3DSurface9_Release(oldrt);
    }
    IDirect3DSurface9_Release(bb);
}

static void check_hotkeys(void)
{
    int f10 = (GetAsyncKeyState(VK_F10) & 0x8000) != 0;
    int combo = ((GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0) &&
                ((GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0) &&
                ((GetAsyncKeyState((int)'H') & 0x8000) != 0);
    if ((f10 && !g_key_f10) || (combo && !g_key_combo)) {
        g_hud_visible = !g_hud_visible;
        g_tex_dirty = 1;
        write_log(g_hud_visible ? "hud shown\r\n" : "hud hidden\r\n");
    }
    g_key_f10 = f10;
    g_key_combo = combo;
}

static void note_frame(IDirect3DDevice9Ex *dev)
{
    if (!g_qpf_freq.QuadPart) QueryPerformanceFrequency(&g_qpf_freq);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (g_have_last_qpc && g_qpf_freq.QuadPart > 0) {
        double ms = (double)(now.QuadPart - g_last_qpc.QuadPart) * 1000.0 / (double)g_qpf_freq.QuadPart;
        if (ms > 0.0 && ms < 1000.0) {
            g_last_frame_ms = (float)ms;
            g_hist[g_hist_idx] = (float)ms;
            g_hist_idx = (g_hist_idx + 1) % HIST_MAX;
            if (g_hist_count < HIST_MAX) g_hist_count++;
        }
    }
    g_last_qpc = now;
    g_have_last_qpc = 1;
    check_hotkeys();
    update_metrics();
    draw_overlay(dev);
}

static HRESULT STDMETHODCALLTYPE hook_present(IDirect3DDevice9Ex *This, const RECT *pSourceRect, const RECT *pDestRect, HWND hDestWindowOverride, const RGNDATA *pDirtyRegion)
{
    if (!g_logged_present) {
        g_logged_present = 1;
        write_log("first Present intercepted\r\n");
    }
    note_frame(This);
    return g_orig_present(This, pSourceRect, pDestRect, hDestWindowOverride, pDirtyRegion);
}

static HRESULT STDMETHODCALLTYPE hook_present_ex(IDirect3DDevice9Ex *This, const RECT *pSourceRect, const RECT *pDestRect, HWND hDestWindowOverride, const RGNDATA *pDirtyRegion, DWORD flags)
{
    note_frame(This);
    return g_orig_present_ex(This, pSourceRect, pDestRect, hDestWindowOverride, pDirtyRegion, flags);
}

static HRESULT STDMETHODCALLTYPE hook_swapchain_present(IDirect3DSwapChain9Ex *This, const RECT *pSourceRect, const RECT *pDestRect, HWND hDestWindowOverride, const RGNDATA *pDirtyRegion, DWORD dwFlags)
{
    IDirect3DDevice9 *dev = NULL;
    if (SUCCEEDED(IDirect3DSwapChain9Ex_GetDevice(This, &dev)) && dev) {
        note_frame((IDirect3DDevice9Ex *)dev);
        IDirect3DDevice9_Release(dev);
    }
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

static HRESULT STDMETHODCALLTYPE hook_create_device(IDirect3D9Ex *This, UINT Adapter, D3DDEVTYPE DeviceType, HWND hFocusWindow, DWORD BehaviorFlags, D3DPRESENT_PARAMETERS *pPresentationParameters, IDirect3DDevice9 **ppReturnedDeviceInterface)
{
    HRESULT hr = g_orig_create_device(This, Adapter, DeviceType, hFocusWindow, BehaviorFlags, pPresentationParameters, ppReturnedDeviceInterface);
    if (SUCCEEDED(hr) && ppReturnedDeviceInterface && *ppReturnedDeviceInterface) hook_device(*ppReturnedDeviceInterface);
    return hr;
}

static HRESULT STDMETHODCALLTYPE hook_create_device_ex(IDirect3D9Ex *This, UINT Adapter, D3DDEVTYPE DeviceType, HWND hFocusWindow, DWORD BehaviorFlags, D3DPRESENT_PARAMETERS *pPresentationParameters, D3DDISPLAYMODEEX *pFullscreenDisplayMode, IDirect3DDevice9Ex **ppReturnedDeviceInterface)
{
    HRESULT hr = g_orig_create_device_ex(This, Adapter, DeviceType, hFocusWindow, BehaviorFlags, pPresentationParameters, pFullscreenDisplayMode, ppReturnedDeviceInterface);
    if (SUCCEEDED(hr) && ppReturnedDeviceInterface && *ppReturnedDeviceInterface) hook_device((IDirect3DDevice9 *)*ppReturnedDeviceInterface);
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
        write_log("kamihud attached\r\n");
    }
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(inst);
        install_hooks();
    }
    return TRUE;
}
