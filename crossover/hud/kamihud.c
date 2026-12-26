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

#define HIST_MAX 600
#define DISP_HIST 100
#define MAX_CORES 64
#define HUD_CLASS L"KamidoriHudOverlay"
#define WM_HUD_REFRESH (WM_APP + 1)
#define HUD_ALPHA 238

typedef IDirect3D9 *(WINAPI *Direct3DCreate9_fn)(UINT);
typedef NTSTATUS (WINAPI *NtQuerySystemInformation_fn)(SYSTEM_INFORMATION_CLASS, PVOID, ULONG, PULONG);

typedef struct {
    float fps;
    float frame_ms;
    float low1;
    float low01;
    int cpu_pct;
    int sys_pct;
    int core_count;
    int core_pct[MAX_CORES];
    int ram_mb;
    float hist[DISP_HIST];
    int hist_n;
    int visible;
    HWND game_hwnd;
} HudState;

typedef struct {
    int width;
    int height;
    int pad;
    int dpi;
    int title_y;
    int title_h;
    int line1_y;
    int line2_y;
    int body_h;
    int sep_y;
    int core_top;
    int core_cols;
    int core_rows;
    int core_label_h;
    int core_bar_h;
    int core_row_gap;
    int graph_top;
    int graph_h;
    HFONT font_title;
    HFONT font_body;
    HFONT font_small;
} HudLayout;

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
static float g_hist[HIST_MAX];
static int g_hist_count;
static int g_hist_idx;
static float g_last_frame_ms;
static float g_fps;
static float g_low1;
static float g_low01;
static int g_cpu_pct;
static int g_ram_mb;
static int g_sys_pct;
static int g_core_count;
static int g_core_pct[MAX_CORES];
static ULONGLONG g_prev_core_idle[MAX_CORES];
static ULONGLONG g_prev_core_kernel[MAX_CORES];
static ULONGLONG g_prev_core_user[MAX_CORES];
static int g_have_cores;
static ULONGLONG g_prev_cpu;
static ULONGLONG g_prev_wall;
static int g_have_cpu;
static DWORD g_last_metrics_tick;
static int g_hud_visible = 1;
static int g_key_f10;
static int g_key_combo;
static int g_logged_present;
static int g_logged_attach;
static wchar_t g_log_path[MAX_PATH];

static HINSTANCE g_inst;
static CRITICAL_SECTION g_state_lock;
static HudState g_state;
static volatile LONG g_thread_started;
static HWND g_overlay_hwnd;
static HWND g_game_hwnd;
static HWND g_last_hwnd;
static HWND g_owner_hwnd;
static int g_last_pos_x = INT_MIN;
static int g_last_pos_y = INT_MIN;
static int g_last_visible;
static HudLayout g_layout;
static HDC g_win_dc;
static HBITMAP g_win_bmp;
static int g_bmp_w;
static int g_bmp_h;
static HBRUSH g_bg_brush;
static HBRUSH g_track_brush;
static HBRUSH g_green_brush;
static HBRUSH g_yellow_brush;
static HBRUSH g_red_brush;
static HBRUSH g_border_brush;
static HPEN g_grid_pen;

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

static void update_core_metrics(void)
{
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    NtQuerySystemInformation_fn qsi = ntdll ? (NtQuerySystemInformation_fn)(void *)GetProcAddress(ntdll, "NtQuerySystemInformation") : NULL;
    if (!qsi) return;
    SYSTEM_PROCESSOR_PERFORMANCE_INFORMATION spi[MAX_CORES];
    memset(spi, 0, sizeof(spi));
    ULONG retlen = 0;
    NTSTATUS st = qsi(SystemProcessorPerformanceInformation, spi, sizeof(spi), &retlen);
    if (st < 0) return;
    int n = (int)(retlen / sizeof(SYSTEM_PROCESSOR_PERFORMANCE_INFORMATION));
    if (n <= 0 || n > MAX_CORES) {
        n = 0;
        for (int i = 0; i < MAX_CORES; i++) {
            if (spi[i].KernelTime.QuadPart || spi[i].UserTime.QuadPart || spi[i].IdleTime.QuadPart) n = i + 1;
        }
    }
    if (n <= 0) return;
    int changed = 0;
    ULONGLONG total_busy = 0, total_all = 0;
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
            total_busy += dbusy;
            total_all += dall;
            changed = 1;
        }
        g_prev_core_idle[i] = idle;
        g_prev_core_kernel[i] = kernel;
        g_prev_core_user[i] = user;
    }
    g_core_count = n;
    if (changed && total_all > 0) {
        g_sys_pct = (int)((total_busy * 100ULL) / total_all);
        if (g_sys_pct > 100) g_sys_pct = 100;
    }
    g_have_cores = 1;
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
    for (int i = 0; i < g_core_count && i < MAX_CORES; i++) snap.core_pct[i] = g_core_pct[i];
    snap.ram_mb = g_ram_mb;
    int n = g_hist_count < DISP_HIST ? g_hist_count : DISP_HIST;
    for (int i = 0; i < n; i++) {
        int idx = (g_hist_idx - n + i + HIST_MAX * 2) % HIST_MAX;
        snap.hist[i] = g_hist[idx];
    }
    snap.hist_n = n;
    snap.visible = g_hud_visible;
    snap.game_hwnd = g_game_hwnd;
    EnterCriticalSection(&g_state_lock);
    g_state = snap;
    LeaveCriticalSection(&g_state_lock);
    HWND hwnd = g_overlay_hwnd;
    if (hwnd) PostMessageW(hwnd, WM_HUD_REFRESH, 0, 0);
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

    update_core_metrics();
    publish_state();
}

static int text_width(HDC dc, HFONT font, const wchar_t *s)
{
    HGDIOBJ old = SelectObject(dc, font);
    SIZE sz = { 0, 0 };
    GetTextExtentPoint32W(dc, s, (int)wcslen(s), &sz);
    SelectObject(dc, old);
    return sz.cx;
}

static void apply_core_count(int n)
{
    int cols = n <= 0 ? 8 : (n <= 8 ? n : (n <= 12 ? 6 : 8));
    int rows = n <= 0 ? 1 : (n + cols - 1) / cols;
    if (cols == g_layout.core_cols && rows == g_layout.core_rows) return;
    g_layout.core_cols = cols;
    g_layout.core_rows = rows;
    int cell_h = g_layout.core_label_h + g_layout.core_bar_h + g_layout.core_row_gap;
    int y = g_layout.core_top + rows * cell_h - g_layout.core_row_gap + MulDiv(8, g_layout.dpi, 96);
    g_layout.graph_top = y;
    g_layout.height = g_layout.graph_top + g_layout.graph_h + g_layout.pad;
}

static void layout_init(HDC screen_dc)
{
    HudLayout *L = &g_layout;
    memset(L, 0, sizeof(*L));
    int dpi = GetDeviceCaps(screen_dc, LOGPIXELSX);
    if (dpi < 96) dpi = 96;
    L->dpi = dpi;
    L->pad = MulDiv(12, dpi, 96);
    int sc = MulDiv(1, dpi, 96);
    L->font_title = CreateFontW(-MulDiv(15, dpi, 96), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Tahoma");
    L->font_body = CreateFontW(-MulDiv(14, dpi, 96), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Tahoma");
    L->font_small = CreateFontW(-MulDiv(12, dpi, 96), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Tahoma");
    L->title_h = MulDiv(20, dpi, 96);
    L->body_h = MulDiv(20, dpi, 96);
    L->core_label_h = MulDiv(17, dpi, 96);
    L->core_bar_h = MulDiv(10, dpi, 96);
    L->core_row_gap = MulDiv(4, dpi, 96);
    L->graph_h = MulDiv(44, dpi, 96);

    const wchar_t *t_title = L"Kamidori HUD   F10 / Ctrl+Shift+H toggle";
    const wchar_t *t_line1 = L"FPS 240.0   Frame 16.7 ms   1% low 240.0   0.1% low 240.0";
    const wchar_t *t_line2 = L"Game 12.00c (1200%)   System 100% (16.00/16c)   RAM 9999 MB";
    int w = text_width(screen_dc, L->font_title, t_title);
    int w1 = text_width(screen_dc, L->font_body, t_line1);
    int w2 = text_width(screen_dc, L->font_body, t_line2);
    if (w1 > w) w = w1;
    if (w2 > w) w = w2;
    int minw = MulDiv(480, dpi, 96);
    if (w < minw) w = minw;
    int screen_w = GetSystemMetrics(SM_CXSCREEN);
    int maxw = screen_w > 0 ? screen_w - L->pad * 2 : w;
    if (w > maxw) w = maxw;
    L->width = w + L->pad * 2;

    int y = L->pad;
    L->title_y = y;
    y += L->title_h + sc * 2;
    L->line1_y = y;
    y += L->body_h;
    L->line2_y = y;
    y += L->body_h + sc * 2;
    L->sep_y = y;
    y += sc * 6;
    L->core_top = y;
    apply_core_count(0);
}

static void draw_text(HDC dc, HFONT font, COLORREF color, int x, int y, int w, int h, const wchar_t *text)
{
    HGDIOBJ old = SelectObject(dc, font);
    SetTextColor(dc, color);
    RECT rc = { x, y, x + w, y + h };
    DrawTextW(dc, text, -1, &rc, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOCLIP);
    SelectObject(dc, old);
}

static void ensure_backbuffer(HWND hwnd, HDC target, int w, int h)
{
    if (g_win_dc && g_bmp_w == w && g_bmp_h == h) return;
    if (!g_win_dc) g_win_dc = CreateCompatibleDC(target);
    if (!g_win_dc) return;
    HBITMAP nb = CreateCompatibleBitmap(target, w, h);
    if (!nb) return;
    SelectObject(g_win_dc, nb);
    if (g_win_bmp) DeleteObject(g_win_bmp);
    g_win_bmp = nb;
    g_bmp_w = w;
    g_bmp_h = h;
}

static void paint_overlay(HWND hwnd, HDC target)
{
    HudState st;
    EnterCriticalSection(&g_state_lock);
    st = g_state;
    LeaveCriticalSection(&g_state_lock);
    apply_core_count(st.core_count);

    int w = g_layout.width;
    int h = g_layout.height;
    ensure_backbuffer(hwnd, target, w, h);
    if (!g_win_dc || !g_win_bmp) return;
    HDC dc = g_win_dc;
    int dpi = g_layout.dpi;
    int pad = g_layout.pad;
    int cw = w - pad * 2;

    RECT full = { 0, 0, w, h };
    FillRect(dc, &full, g_bg_brush);
    FrameRect(dc, &full, g_border_brush);
    SetBkMode(dc, TRANSPARENT);

    wchar_t line[240];
    draw_text(dc, g_layout.font_title, RGB(120, 220, 255), pad, g_layout.title_y, cw, g_layout.title_h, L"Kamidori HUD   F10 / Ctrl+Shift+H toggle");

    swprintf(line, 240, L"FPS %.1f   Frame %.1f ms   1%% low %.1f   0.1%% low %.1f", (double)st.fps, (double)st.frame_ms, (double)st.low1, (double)st.low01);
    draw_text(dc, g_layout.font_body, RGB(242, 244, 248), pad, g_layout.line1_y, cw, g_layout.body_h, line);

    if (st.core_count > 0) {
        swprintf(line, 240, L"Game %.2fc (%d%%)   System %d%% (%.2f/%dc)   RAM %d MB",
                 (double)st.cpu_pct / 100.0, st.cpu_pct, st.sys_pct,
                 (double)st.sys_pct * (double)st.core_count / 100.0, st.core_count, st.ram_mb);
    } else {
        swprintf(line, 240, L"Game %.2fc (%d%%)   System n/a   RAM %d MB",
                 (double)st.cpu_pct / 100.0, st.cpu_pct, st.ram_mb);
    }
    draw_text(dc, g_layout.font_body, RGB(224, 228, 234), pad, g_layout.line2_y, cw, g_layout.body_h, line);

    HGDIOBJ oldpen = SelectObject(dc, g_grid_pen);
    MoveToEx(dc, pad, g_layout.sep_y, NULL);
    LineTo(dc, w - pad, g_layout.sep_y);
    SelectObject(dc, oldpen);

    int cols = g_layout.core_cols;
    int cell_w = cols > 0 ? cw / cols : cw;
    int cell_h = g_layout.core_label_h + g_layout.core_bar_h + g_layout.core_row_gap;
    if (st.core_count > 0) {
        for (int i = 0; i < st.core_count && i < MAX_CORES; i++) {
            int r = i / cols;
            int c = i % cols;
            int x = pad + c * cell_w;
            int y = g_layout.core_top + r * cell_h;
            int pct = st.core_pct[i];
            if (pct < 0) pct = 0;
            if (pct > 100) pct = 100;
            COLORREF col = pct > 85 ? RGB(255, 105, 105) : (pct > 50 ? RGB(245, 215, 85) : RGB(115, 230, 145));
            HBRUSH fill = pct > 85 ? g_red_brush : (pct > 50 ? g_yellow_brush : g_green_brush);
            swprintf(line, 240, L"C%d %d%%", i, pct);
            draw_text(dc, g_layout.font_small, col, x, y, cell_w - 2, g_layout.core_label_h, line);
            RECT track = { x, y + g_layout.core_label_h, x + cell_w - MulDiv(4, dpi, 96), y + g_layout.core_label_h + g_layout.core_bar_h };
            if (track.right > track.left) {
                FillRect(dc, &track, g_track_brush);
                int tw = track.right - track.left;
                int fw = (tw * pct) / 100;
                if (fw > 0) {
                    RECT fillrc = { track.left, track.top, track.left + fw, track.bottom };
                    FillRect(dc, &fillrc, fill);
                }
            }
        }
    }

    int gx = pad, gy = g_layout.graph_top, gw = cw, gh = g_layout.graph_h;
    oldpen = SelectObject(dc, g_grid_pen);
    MoveToEx(dc, gx, gy, NULL);
    LineTo(dc, gx + gw, gy);
    MoveToEx(dc, gx, gy + gh, NULL);
    LineTo(dc, gx + gw, gy + gh);
    int y16 = gy + gh - (int)((16.7f / 33.0f) * (float)gh);
    MoveToEx(dc, gx, y16, NULL);
    LineTo(dc, gx + gw, y16);
    SelectObject(dc, oldpen);

    int bars = st.hist_n < DISP_HIST ? st.hist_n : DISP_HIST;
    float slot = (float)gw / 100.0f;
    for (int i = 0; i < bars; i++) {
        float ms = st.hist[i];
        if (ms < 0.0f) ms = 0.0f;
        if (ms > 33.0f) ms = 33.0f;
        int bh = (int)((ms / 33.0f) * (float)gh);
        if (bh < 1) bh = 1;
        int bx = gx + (int)((float)i * slot);
        int bw = (int)slot - 1;
        if (bw < 1) bw = 1;
        RECT bar = { bx, gy + gh - bh, bx + bw, gy + gh };
        HBRUSH br = ms <= 18.0f ? g_green_brush : (ms <= 25.0f ? g_yellow_brush : g_red_brush);
        FillRect(dc, &bar, br);
    }

    BitBlt(target, 0, 0, w, h, dc, 0, 0, SRCCOPY);
}

static void refresh_overlay(HWND hwnd)
{
    HudState st;
    EnterCriticalSection(&g_state_lock);
    st = g_state;
    LeaveCriticalSection(&g_state_lock);
    if (!st.visible) {
        if (IsWindowVisible(hwnd)) ShowWindow(hwnd, SW_HIDE);
        g_last_visible = 0;
        return;
    }
    apply_core_count(st.core_count);
    int w = g_layout.width;
    int h = g_layout.height;
    int x = g_layout.pad;
    int y = g_layout.pad;
    HWND game = st.game_hwnd ? st.game_hwnd : g_game_hwnd;
    if (game && IsWindow(game)) {
        if (game != g_owner_hwnd) {
            SetWindowLongPtrW(hwnd, GWLP_HWNDPARENT, (LONG_PTR)game);
            g_owner_hwnd = game;
        }
        POINT pt = { 0, 0 };
        RECT rc;
        if (GetClientRect(game, &rc) && ClientToScreen(game, &pt)) {
            x = pt.x + g_layout.pad;
            y = pt.y + g_layout.pad;
        }
    }
    if (!g_last_visible || hwnd != g_last_hwnd || x != g_last_pos_x || y != g_last_pos_y) {
        SetWindowPos(hwnd, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        g_last_hwnd = hwnd;
        g_last_pos_x = x;
        g_last_pos_y = y;
        g_last_visible = 1;
    } else {
        SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE);
    }
    InvalidateRect(hwnd, NULL, FALSE);
    UpdateWindow(hwnd);
}

static LRESULT CALLBACK overlay_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_NCHITTEST:
        return HTTRANSPARENT;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_HUD_REFRESH:
        refresh_overlay(hwnd);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        if (hdc) paint_overlay(hwnd, hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

static DWORD WINAPI overlay_thread(LPVOID param)
{
    (void)param;
    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = overlay_wndproc;
    wc.hInstance = g_inst;
    wc.lpszClassName = HUD_CLASS;
    RegisterClassW(&wc);

    HDC screen = GetDC(NULL);
    layout_init(screen);
    ReleaseDC(NULL, screen);

    g_bg_brush = CreateSolidBrush(RGB(16, 16, 18));
    g_track_brush = CreateSolidBrush(RGB(48, 50, 56));
    g_green_brush = CreateSolidBrush(RGB(115, 230, 145));
    g_yellow_brush = CreateSolidBrush(RGB(245, 215, 85));
    g_red_brush = CreateSolidBrush(RGB(255, 105, 105));
    g_border_brush = CreateSolidBrush(RGB(85, 88, 100));
    g_grid_pen = CreatePen(PS_SOLID, 1, RGB(70, 72, 80));

    DWORD ex = WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT | WS_EX_LAYERED;
    HWND owner = g_game_hwnd;
    HWND hwnd = CreateWindowExW(ex, HUD_CLASS, L"Kamidori HUD", WS_POPUP, 0, 0, g_layout.width, g_layout.height, owner, NULL, g_inst, NULL);
    if (owner) g_owner_hwnd = owner;
    int layered = 0;
    if (hwnd) {
        if (SetLayeredWindowAttributes(hwnd, 0, HUD_ALPHA, LWA_ALPHA)) {
            layered = 1;
        } else {
            LONG_PTR exs = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
            exs &= ~(LONG_PTR)WS_EX_LAYERED;
            SetWindowLongPtrW(hwnd, GWL_EXSTYLE, exs);
            SetWindowPos(hwnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }
    }
    char buf[200];
    snprintf(buf, sizeof(buf), "overlay window=%p dpi=%d layered=%d size=%dx%d screen=%dx%d\r\n",
             (void *)hwnd, g_layout.dpi, layered, g_layout.width, g_layout.height,
             GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
    write_log(buf);

    if (!hwnd) return 0;
    InterlockedExchangePointer((PVOID volatile *)&g_overlay_hwnd, hwnd);
    refresh_overlay(hwnd);
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    InterlockedExchangePointer((PVOID volatile *)&g_overlay_hwnd, NULL);
    return 0;
}

static void ensure_overlay_thread(void)
{
    if (g_thread_started) return;
    if (InterlockedCompareExchange(&g_thread_started, 1, 0) != 0) return;
    HANDLE th = CreateThread(NULL, 0, overlay_thread, NULL, 0, NULL);
    if (th) CloseHandle(th);
    else InterlockedExchange(&g_thread_started, 0);
}

static void check_hotkeys(void)
{
    int f10 = (GetAsyncKeyState(VK_F10) & 0x8000) != 0;
    int combo = ((GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0) &&
                ((GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0) &&
                ((GetAsyncKeyState((int)'H') & 0x8000) != 0);
    if ((f10 && !g_key_f10) || (combo && !g_key_combo)) {
        g_hud_visible = !g_hud_visible;
        write_log(g_hud_visible ? "hud shown\r\n" : "hud hidden\r\n");
        publish_state();
    }
    g_key_f10 = f10;
    g_key_combo = combo;
}

static void note_frame(void)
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
    ensure_overlay_thread();
    check_hotkeys();
    update_metrics();
}

static HRESULT STDMETHODCALLTYPE hook_present(IDirect3DDevice9Ex *This, const RECT *pSourceRect, const RECT *pDestRect, HWND hDestWindowOverride, const RGNDATA *pDirtyRegion)
{
    if (!g_logged_present) {
        g_logged_present = 1;
        write_log("first Present intercepted\r\n");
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
        write_log("kamihud attached\r\n");
    }
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        g_inst = inst;
        DisableThreadLibraryCalls(inst);
        InitializeCriticalSection(&g_state_lock);
        g_state.visible = 1;
        install_hooks();
    }
    return TRUE;
}
