#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include "hud.h"

#define HUD_CLASS L"KamidoriHudOverlay"
#define WM_HUD_REFRESH (WM_APP + 1)
#define HUD_ALPHA 238
#define HUD_FONT_FAMILY L"Bitstream Vera Sans"

#define COL_BG RGB(13, 16, 22)
#define COL_CARD RGB(19, 24, 33)
#define COL_BORDER RGB(54, 64, 82)
#define COL_DIVIDER RGB(36, 44, 58)
#define COL_TEXT RGB(237, 242, 248)
#define COL_MUTED RGB(138, 150, 168)
#define COL_FAINT RGB(98, 110, 128)
#define COL_ACCENT RGB(232, 184, 109)
#define COL_GOOD RGB(94, 214, 138)
#define COL_WARN RGB(242, 201, 76)
#define COL_BAD RGB(255, 107, 107)
#define COL_TRACK RGB(33, 40, 52)
#define COL_TARGET RGB(104, 120, 146)
#define COL_GRAPH_GOOD RGB(45, 138, 92)
#define COL_GRAPH_WARN RGB(190, 152, 56)
#define COL_GRAPH_BAD RGB(206, 76, 76)

typedef struct {
    const wchar_t *text;
    HFONT font;
    COLORREF color;
    int gap;
    int extra;
} TextRun;

typedef struct {
    HFONT brand;
    HFONT hint;
    HFONT fps;
    HFONT fps_mini;
    HFONT stat;
    HFONT label;
    HFONT body;
    HFONT body_bold;
    HFONT small;
    HFONT small_bold;
} ThemeFonts;

typedef struct {
    int preset;
    int core_count;
    int width;
    int height;
    int dpi;
    int pad;
    int margin;
    int radius;
    int content_w;
    int header_y;
    int header_h;
    int div1_y;
    int hero_y;
    int hero_h;
    int div2_y;
    int cpu_y;
    int mem_y;
    int core_y;
    int core_cols;
    int core_rows;
    int core_label_h;
    int core_bar_h;
    int core_cell_h;
    int div3_y;
    int graph_label_y;
    int graph_y;
    int graph_h;
    int footer_y;
} HudLayout;

static HINSTANCE g_inst;
static CRITICAL_SECTION g_lock;
static HudState g_state;
static volatile LONG g_thread_started;
static HWND g_overlay_hwnd;
static HWND g_initial_game;
static HWND g_owner_hwnd;
static HWND g_last_hwnd;
static int g_last_x = INT_MIN;
static int g_last_y = INT_MIN;
static int g_last_w;
static int g_last_h;
static int g_last_visible;
static int g_display_w;
static int g_display_h;
static int g_refresh_hz;
static wchar_t g_display_info[64];
static HudLayout g_layout;
static ThemeFonts g_fonts;
static HDC g_memdc;
static HBITMAP g_membmp;
static int g_bmp_w;
static int g_bmp_h;
static HBRUSH g_brush_bg;
static HBRUSH g_brush_card;
static HBRUSH g_brush_track;
static HBRUSH g_brush_good;
static HBRUSH g_brush_warn;
static HBRUSH g_brush_bad;
static HBRUSH g_brush_accent;
static HBRUSH g_brush_divider;
static HBRUSH g_brush_target;
static HBRUSH g_brush_graph_good;
static HBRUSH g_brush_graph_warn;
static HBRUSH g_brush_graph_bad;
static HPEN g_pen_border;

static LRESULT CALLBACK overlay_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
static DWORD WINAPI overlay_thread(LPVOID param);
static void refresh_overlay(HWND hwnd);

static int S(int px)
{
    return MulDiv(px, g_layout.dpi, 96);
}

static int clamp_int(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static int text_w(HDC dc, HFONT font, const wchar_t *s)
{
    HGDIOBJ old = SelectObject(dc, font);
    SIZE sz;
    sz.cx = 0;
    sz.cy = 0;
    GetTextExtentPoint32W(dc, s, (int)wcslen(s), &sz);
    SelectObject(dc, old);
    return sz.cx;
}

static void draw_text(HDC dc, HFONT font, COLORREF color, int x, int y, int w, int h, const wchar_t *s, UINT flags, int extra)
{
    HGDIOBJ old = SelectObject(dc, font);
    SetTextColor(dc, color);
    if (extra) SetTextCharacterExtra(dc, extra);
    RECT rc;
    rc.left = x;
    rc.top = y;
    rc.right = x + w;
    rc.bottom = y + h;
    DrawTextW(dc, s, -1, &rc, flags | DT_TOP | DT_SINGLELINE | DT_NOCLIP);
    if (extra) SetTextCharacterExtra(dc, 0);
    SelectObject(dc, old);
}

static int draw_runs(HDC dc, int x, int y, int h, const TextRun *runs, int count)
{
    for (int i = 0; i < count; i++) {
        if (!runs[i].text[0]) continue;
        draw_text(dc, runs[i].font, runs[i].color, x, y, 4000, h, runs[i].text, DT_LEFT, runs[i].extra);
        x += text_w(dc, runs[i].font, runs[i].text) + runs[i].gap;
    }
    return x;
}

static void draw_hline(HDC dc, int x0, int x1, int y, HBRUSH brush)
{
    RECT r;
    r.left = x0;
    r.top = y;
    r.right = x1;
    r.bottom = y + 1;
    FillRect(dc, &r, brush);
}

static void draw_vline(HDC dc, int x, int y0, int y1, HBRUSH brush)
{
    RECT r;
    r.left = x;
    r.top = y0;
    r.right = x + 1;
    r.bottom = y1;
    FillRect(dc, &r, brush);
}

static COLORREF fps_color(double fps, int refresh_hz)
{
    if (fps <= 0.1) return COL_MUTED;
    double hz = refresh_hz > 0 ? (double)refresh_hz : 60.0;
    if (fps >= hz * 0.93) return COL_GOOD;
    if (fps >= hz * 0.45) return COL_WARN;
    return COL_BAD;
}

static COLORREF frame_color(double ms, int refresh_hz)
{
    if (ms <= 0.0) return COL_MUTED;
    double target = 1000.0 / (refresh_hz > 0 ? (double)refresh_hz : 60.0);
    if (ms <= target * 1.08) return COL_GOOD;
    if (ms <= target * 1.5) return COL_WARN;
    return COL_BAD;
}

static COLORREF load_color(int pct)
{
    if (pct > 85) return COL_BAD;
    if (pct > 50) return COL_WARN;
    return COL_GOOD;
}

static HBRUSH load_brush(int pct)
{
    if (pct > 85) return g_brush_bad;
    if (pct > 50) return g_brush_warn;
    return g_brush_good;
}

static HFONT make_font(int dpi, int px, int weight)
{
    return CreateFontW(-MulDiv(px, dpi, 96), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, HUD_FONT_FAMILY);
}

static void create_theme(void)
{
    int dpi = g_layout.dpi;
    g_fonts.brand = make_font(dpi, 13, FW_BOLD);
    g_fonts.hint = make_font(dpi, 11, FW_NORMAL);
    g_fonts.fps = make_font(dpi, 42, FW_BOLD);
    g_fonts.fps_mini = make_font(dpi, 32, FW_BOLD);
    g_fonts.stat = make_font(dpi, 19, FW_BOLD);
    g_fonts.label = make_font(dpi, 10, FW_BOLD);
    g_fonts.body = make_font(dpi, 13, FW_NORMAL);
    g_fonts.body_bold = make_font(dpi, 13, FW_BOLD);
    g_fonts.small = make_font(dpi, 11, FW_NORMAL);
    g_fonts.small_bold = make_font(dpi, 11, FW_BOLD);
    g_brush_bg = CreateSolidBrush(COL_BG);
    g_brush_card = CreateSolidBrush(COL_CARD);
    g_brush_track = CreateSolidBrush(COL_TRACK);
    g_brush_good = CreateSolidBrush(COL_GOOD);
    g_brush_warn = CreateSolidBrush(COL_WARN);
    g_brush_bad = CreateSolidBrush(COL_BAD);
    g_brush_accent = CreateSolidBrush(COL_ACCENT);
    g_brush_divider = CreateSolidBrush(COL_DIVIDER);
    g_brush_target = CreateSolidBrush(COL_TARGET);
    g_brush_graph_good = CreateSolidBrush(COL_GRAPH_GOOD);
    g_brush_graph_warn = CreateSolidBrush(COL_GRAPH_WARN);
    g_brush_graph_bad = CreateSolidBrush(COL_GRAPH_BAD);
    g_pen_border = CreatePen(PS_SOLID, 1, COL_BORDER);
}

static void update_display_info(void)
{
    int w = GetSystemMetrics(SM_CXSCREEN);
    int h = GetSystemMetrics(SM_CYSCREEN);
    int hz = 0;
    DEVMODEW dm;
    memset(&dm, 0, sizeof(dm));
    dm.dmSize = sizeof(dm);
    if (EnumDisplaySettingsW(NULL, ENUM_CURRENT_SETTINGS, &dm)) {
        if (dm.dmPelsWidth > 0) w = (int)dm.dmPelsWidth;
        if (dm.dmPelsHeight > 0) h = (int)dm.dmPelsHeight;
        hz = (int)dm.dmDisplayFrequency;
    }
    if (hz <= 1) {
        HDC dc = GetDC(NULL);
        if (dc) {
            hz = GetDeviceCaps(dc, VREFRESH);
            ReleaseDC(NULL, dc);
        }
    }
    if (hz <= 1 || hz > 480) hz = 60;
    if (w <= 0) w = 1440;
    if (h <= 0) h = 900;
    g_display_w = w;
    g_display_h = h;
    g_refresh_hz = hz;
    swprintf(g_display_info, 64, L"D3D9 · %d×%d · %d Hz", w, h, hz);
}

static void build_layout(int preset, int core_count, int screen_w)
{
    g_layout.preset = preset;
    g_layout.core_count = core_count;
    int pad = S(12);
    int margin = S(12);
    g_layout.pad = pad;
    g_layout.margin = margin;
    g_layout.radius = S(12);
    if (preset == HUD_PRESET_MINIMAL) {
        int w = S(252);
        if (screen_w > 0 && w > screen_w - margin * 2) w = screen_w - margin * 2;
        g_layout.width = w;
        g_layout.height = S(64);
        g_layout.content_w = w - pad * 2;
        return;
    }
    int w = S(560);
    if (screen_w > 0 && w > screen_w - margin * 2) w = screen_w - margin * 2;
    g_layout.width = w;
    g_layout.content_w = w - pad * 2;
    int y = pad;
    g_layout.header_y = y;
    g_layout.header_h = S(16);
    y += g_layout.header_h + S(7);
    g_layout.div1_y = y;
    y += S(1) + S(8);
    g_layout.hero_y = y;
    g_layout.hero_h = S(44);
    y += g_layout.hero_h + S(8);
    g_layout.div2_y = y;
    if (preset == HUD_PRESET_FULL) {
        y += S(1) + S(8);
        g_layout.cpu_y = y;
        y += S(17) + S(1);
        g_layout.mem_y = y;
        y += S(17) + S(7);
        g_layout.core_y = y;
        int cols = core_count <= 0 ? 8 : (core_count <= 8 ? core_count : (core_count <= 12 ? 6 : 8));
        int rows = core_count <= 0 ? 1 : (core_count + cols - 1) / cols;
        g_layout.core_cols = cols;
        g_layout.core_rows = rows;
        g_layout.core_label_h = S(14);
        g_layout.core_bar_h = S(5);
        int row_gap = S(7);
        g_layout.core_cell_h = g_layout.core_label_h + g_layout.core_bar_h + row_gap;
        y += rows * g_layout.core_cell_h - row_gap + S(8);
        g_layout.div3_y = y;
        y += S(1) + S(7);
    } else {
        y += S(1) + S(7);
    }
    g_layout.graph_label_y = y;
    y += S(13) + S(3);
    g_layout.graph_y = y;
    g_layout.graph_h = S(56);
    y += g_layout.graph_h + S(7);
    g_layout.footer_y = y;
    y += S(12);
    g_layout.height = y + pad - S(2);
}

static void ensure_backbuffer(HDC target, int w, int h)
{
    if (g_memdc && g_bmp_w == w && g_bmp_h == h) return;
    if (!g_memdc) g_memdc = CreateCompatibleDC(target);
    if (!g_memdc) return;
    HBITMAP nb = CreateCompatibleBitmap(target, w, h);
    if (!nb) return;
    SelectObject(g_memdc, nb);
    if (g_membmp) DeleteObject(g_membmp);
    g_membmp = nb;
    g_bmp_w = w;
    g_bmp_h = h;
}

static void paint_minimal(HDC dc, const HudState *st, int w, int h)
{
    int pad = g_layout.pad;
    RECT accent;
    accent.left = pad;
    accent.top = pad + S(2);
    accent.right = pad + S(3);
    accent.bottom = h - pad - S(2);
    FillRect(dc, &accent, g_brush_accent);

    wchar_t buf[32];
    swprintf(buf, 32, L"%.1f", st->fps);
    COLORREF fc = fps_color(st->fps, g_refresh_hz);
    int x = pad + S(11);
    int y = pad - S(5);
    draw_text(dc, g_fonts.fps_mini, fc, x, y, w - x, h, buf, DT_LEFT, 0);
    int fw = text_w(dc, g_fonts.fps_mini, buf);
    draw_text(dc, g_fonts.label, COL_MUTED, x + fw + S(5), pad + S(19), S(36), S(14), L"FPS", DT_LEFT, S(1));

    int stat_w = S(84);
    int sx = w - pad - stat_w;
    draw_vline(dc, sx - S(8), pad + S(4), h - pad - S(4), g_brush_divider);
    swprintf(buf, 32, L"%.1f ms", st->frame_ms);
    draw_text(dc, g_fonts.stat, frame_color(st->frame_ms, g_refresh_hz), sx, pad + S(1), stat_w, S(22), buf, DT_LEFT, 0);
    draw_text(dc, g_fonts.label, COL_MUTED, sx, pad + S(24), stat_w, S(14), L"FRAME", DT_LEFT, S(1));
}

static void paint_graph(HDC dc, const HudState *st, int w)
{
    int pad = g_layout.pad;
    wchar_t buf[64];
    double target_ms = 1000.0 / (g_refresh_hz > 0 ? (double)g_refresh_hz : 60.0);

    draw_text(dc, g_fonts.label, COL_MUTED, pad, g_layout.graph_label_y, S(140), S(14), L"FRAMETIME", DT_LEFT, S(1));
    swprintf(buf, 64, L"target %.1f ms", target_ms);
    int tw = text_w(dc, g_fonts.hint, buf);
    draw_text(dc, g_fonts.hint, COL_MUTED, w - pad - tw, g_layout.graph_label_y - S(1), tw + S(4), S(14), buf, DT_LEFT, 0);

    int gx = pad;
    int gy = g_layout.graph_y;
    int gw = g_layout.content_w;
    int gh = g_layout.graph_h;
    RECT gbg;
    gbg.left = gx;
    gbg.top = gy;
    gbg.right = gx + gw;
    gbg.bottom = gy + gh;
    FillRect(dc, &gbg, g_brush_card);
    draw_hline(dc, gx, gx + gw, gy, g_brush_divider);
    draw_hline(dc, gx, gx + gw, gy + gh - 1, g_brush_divider);

    double scale_max = target_ms * 2.0;
    if (scale_max < 1.0) scale_max = 33.3;
    double good_ms = target_ms * 1.08;
    double warn_ms = target_ms * 1.5;
    int n = clamp_int(st->hist_n, 0, HUD_GRAPH_FRAMES);
    float slot = (float)gw / (float)HUD_GRAPH_FRAMES;
    int base = gy + gh - 1;
    int inner_h = gh - 2;
    for (int i = 0; i < n; i++) {
        int idx = HUD_GRAPH_FRAMES - n + i;
        int x0 = gx + (int)(idx * slot + 0.5f);
        int x1 = gx + (int)((idx + 1) * slot + 0.5f);
        if (x1 <= x0) x1 = x0 + 1;
        if (x1 > gx + gw) x1 = gx + gw;
        if (x0 >= gx + gw) break;
        double ms = st->hist_ms[i];
        if (ms < 0.0) ms = 0.0;
        if (ms > scale_max) ms = scale_max;
        int bh = (int)((ms / scale_max) * (double)inner_h + 0.5);
        if (bh < 1) bh = 1;
        RECT bar;
        bar.left = x0;
        bar.top = base - bh;
        bar.right = x1;
        bar.bottom = base;
        HBRUSH br = ms <= good_ms ? g_brush_graph_good : (ms <= warn_ms ? g_brush_graph_warn : g_brush_graph_bad);
        FillRect(dc, &bar, br);
    }

    int ty = base - (int)((target_ms / scale_max) * (double)inner_h + 0.5);
    for (int x = gx; x < gx + gw; x += S(7)) {
        int xe = x + S(4);
        if (xe > gx + gw) xe = gx + gw;
        RECT seg;
        seg.left = x;
        seg.top = ty;
        seg.right = xe;
        seg.bottom = ty + 1;
        FillRect(dc, &seg, g_brush_target);
    }
}

static void paint_standard(HDC dc, const HudState *st, int w)
{
    int pad = g_layout.pad;
    wchar_t buf[96];

    RECT accent;
    accent.left = pad;
    accent.top = g_layout.header_y + S(1);
    accent.right = pad + S(3);
    accent.bottom = g_layout.header_y + g_layout.header_h - S(1);
    FillRect(dc, &accent, g_brush_accent);

    TextRun brand[2];
    brand[0].text = L"KAMIDORI";
    brand[0].font = g_fonts.brand;
    brand[0].color = COL_TEXT;
    brand[0].gap = S(10);
    brand[0].extra = S(1);
    brand[1].text = L"HUD";
    brand[1].font = g_fonts.brand;
    brand[1].color = COL_ACCENT;
    brand[1].gap = 0;
    brand[1].extra = S(1);
    draw_runs(dc, pad + S(10), g_layout.header_y - S(1), g_layout.header_h, brand, 2);

    int dw = text_w(dc, g_fonts.hint, g_display_info);
    draw_text(dc, g_fonts.hint, COL_MUTED, w - pad - dw, g_layout.header_y - S(1), dw + S(2), g_layout.header_h, g_display_info, DT_LEFT, 0);
    draw_hline(dc, pad, w - pad, g_layout.div1_y, g_brush_divider);

    swprintf(buf, 96, L"%.1f", st->fps);
    COLORREF fc = fps_color(st->fps, g_refresh_hz);
    int fx = pad;
    int fy = g_layout.hero_y - S(7);
    draw_text(dc, g_fonts.fps, fc, fx, fy, w, g_layout.hero_h + S(14), buf, DT_LEFT, 0);
    int fw = text_w(dc, g_fonts.fps, buf);
    draw_text(dc, g_fonts.label, COL_MUTED, fx + fw + S(6), g_layout.hero_y + S(21), S(40), S(14), L"FPS", DT_LEFT, S(1));

    int cell_w = S(108);
    int stats_x = w - pad - cell_w * 3;
    wchar_t values[3][32];
    const wchar_t *labels[3] = { L"FRAME TIME", L"1% LOW", L"0.1% LOW" };
    COLORREF colors[3];
    swprintf(values[0], 32, L"%.1f ms", st->frame_ms);
    swprintf(values[1], 32, L"%.1f", st->low1);
    swprintf(values[2], 32, L"%.1f", st->low01);
    colors[0] = frame_color(st->frame_ms, g_refresh_hz);
    colors[1] = COL_TEXT;
    colors[2] = COL_TEXT;
    for (int i = 0; i < 3; i++) {
        int cx = stats_x + i * cell_w;
        if (i > 0) draw_vline(dc, cx - 1, g_layout.hero_y + S(3), g_layout.hero_y + g_layout.hero_h - S(3), g_brush_divider);
        draw_text(dc, g_fonts.stat, colors[i], cx + S(12), g_layout.hero_y - S(1), cell_w - S(12), S(24), values[i], DT_LEFT, 0);
        draw_text(dc, g_fonts.label, COL_MUTED, cx + S(12), g_layout.hero_y + S(24), cell_w - S(12), S(14), labels[i], DT_LEFT, S(1));
    }
    draw_hline(dc, pad, w - pad, g_layout.div2_y, g_brush_divider);

    if (st->preset == HUD_PRESET_FULL) {
        int label_col = S(46);
        draw_text(dc, g_fonts.label, COL_MUTED, pad, g_layout.cpu_y + S(1), S(42), S(14), L"CPU", DT_LEFT, S(1));
        wchar_t game[64], sys[64], peak[32];
        swprintf(game, 64, L"%.2fc (%d%%)", (double)st->cpu_pct / 100.0, st->cpu_pct);
        TextRun runs[8];
        int rc = 0;
        runs[rc].text = L"Game ";
        runs[rc].font = g_fonts.body;
        runs[rc].color = COL_MUTED;
        runs[rc].gap = S(4);
        runs[rc].extra = 0;
        rc++;
        runs[rc].text = game;
        runs[rc].font = g_fonts.body_bold;
        runs[rc].color = COL_TEXT;
        runs[rc].gap = S(16);
        runs[rc].extra = 0;
        rc++;
        runs[rc].text = L"System ";
        runs[rc].font = g_fonts.body;
        runs[rc].color = COL_MUTED;
        runs[rc].gap = S(4);
        runs[rc].extra = 0;
        rc++;
        if (st->core_count > 0) {
            swprintf(sys, 64, L"%d%% (%.2f/%dc)", st->sys_pct, (double)st->sys_pct * (double)st->core_count / 100.0, st->core_count);
            swprintf(peak, 32, L"C%d %d%%", st->max_core_idx, st->max_core_pct);
            runs[rc].text = sys;
            runs[rc].font = g_fonts.body_bold;
            runs[rc].color = COL_TEXT;
            runs[rc].gap = S(16);
            runs[rc].extra = 0;
            rc++;
            runs[rc].text = L"Peak ";
            runs[rc].font = g_fonts.body;
            runs[rc].color = COL_MUTED;
            runs[rc].gap = S(4);
            runs[rc].extra = 0;
            rc++;
            runs[rc].text = peak;
            runs[rc].font = g_fonts.body_bold;
            runs[rc].color = load_color(st->max_core_pct);
            runs[rc].gap = 0;
            runs[rc].extra = 0;
            rc++;
        } else {
            sys[0] = L'n';
            sys[1] = L'/';
            sys[2] = L'a';
            sys[3] = 0;
            runs[rc].text = sys;
            runs[rc].font = g_fonts.body_bold;
            runs[rc].color = COL_MUTED;
            runs[rc].gap = 0;
            runs[rc].extra = 0;
            rc++;
        }
        draw_runs(dc, pad + label_col, g_layout.cpu_y - S(1), S(17), runs, rc);

        draw_text(dc, g_fonts.label, COL_MUTED, pad, g_layout.mem_y + S(1), S(42), S(14), L"MEM", DT_LEFT, S(1));
        wchar_t pm[64], sm[96];
        swprintf(pm, 64, L"%d MB", st->ram_mb);
        TextRun mruns[6];
        int mc = 0;
        mruns[mc].text = L"Game ";
        mruns[mc].font = g_fonts.body;
        mruns[mc].color = COL_MUTED;
        mruns[mc].gap = S(4);
        mruns[mc].extra = 0;
        mc++;
        mruns[mc].text = pm;
        mruns[mc].font = g_fonts.body_bold;
        mruns[mc].color = COL_TEXT;
        mruns[mc].gap = S(16);
        mruns[mc].extra = 0;
        mc++;
        if (st->sys_ram_total_mb > 0) {
            if (st->sys_ram_total_mb >= 1024) {
                swprintf(sm, 96, L"%.1f / %.1f GB (%d%%)", (double)st->sys_ram_used_mb / 1024.0, (double)st->sys_ram_total_mb / 1024.0, st->sys_ram_pct);
            } else {
                swprintf(sm, 96, L"%llu / %llu MB (%d%%)", st->sys_ram_used_mb, st->sys_ram_total_mb, st->sys_ram_pct);
            }
            mruns[mc].text = L"System ";
            mruns[mc].font = g_fonts.body;
            mruns[mc].color = COL_MUTED;
            mruns[mc].gap = S(4);
            mruns[mc].extra = 0;
            mc++;
            mruns[mc].text = sm;
            mruns[mc].font = g_fonts.body_bold;
            mruns[mc].color = COL_TEXT;
            mruns[mc].gap = 0;
            mruns[mc].extra = 0;
            mc++;
        }
        draw_runs(dc, pad + label_col, g_layout.mem_y - S(1), S(17), mruns, mc);

        if (st->core_count > 0) {
            int cols = g_layout.core_cols > 0 ? g_layout.core_cols : 1;
            int cell_w = g_layout.content_w / cols;
            for (int i = 0; i < st->core_count && i < HUD_MAX_CORES; i++) {
                int r = i / cols;
                int c = i % cols;
                int cx = pad + c * cell_w;
                int cy = g_layout.core_y + r * g_layout.core_cell_h;
                int pct = clamp_int(st->core_pct[i], 0, 100);
                int is_peak = (i == st->max_core_idx && st->max_core_pct > 0);
                wchar_t cname[16], cpct[16];
                swprintf(cname, 16, L"C%d", i);
                swprintf(cpct, 16, L"%d%%", pct);
                draw_text(dc, is_peak ? g_fonts.small_bold : g_fonts.small, is_peak ? COL_ACCENT : COL_MUTED, cx, cy - S(1), S(40), g_layout.core_label_h, cname, DT_LEFT, 0);
                int pw = text_w(dc, g_fonts.small_bold, cpct);
                draw_text(dc, g_fonts.small_bold, load_color(pct), cx + cell_w - S(8) - pw, cy - S(1), pw + S(2), g_layout.core_label_h, cpct, DT_LEFT, 0);
                RECT tr;
                tr.left = cx;
                tr.top = cy + g_layout.core_label_h;
                tr.right = cx + cell_w - S(8);
                tr.bottom = tr.top + g_layout.core_bar_h;
                if (tr.right > tr.left) {
                    FillRect(dc, &tr, g_brush_track);
                    int fw = (tr.right - tr.left) * pct / 100;
                    if (fw > 0) {
                        RECT fr;
                        fr.left = tr.left;
                        fr.top = tr.top;
                        fr.right = tr.left + fw;
                        fr.bottom = tr.bottom;
                        FillRect(dc, &fr, load_brush(pct));
                    }
                }
            }
        } else {
            draw_text(dc, g_fonts.small, COL_FAINT, pad + label_col, g_layout.core_y - S(1), S(200), S(16), L"cores n/a", DT_LEFT, 0);
        }
        draw_hline(dc, pad, w - pad, g_layout.div3_y, g_brush_divider);
    }

    paint_graph(dc, st, w);

    draw_text(dc, g_fonts.hint, COL_FAINT, pad, g_layout.footer_y, S(300), S(12), L"FPS 1 s avg  ·  lows 10 s window", DT_LEFT, 0);
    int hint_w = S(220);
    draw_text(dc, g_fonts.hint, COL_FAINT, w - pad - hint_w, g_layout.footer_y, hint_w, S(12), L"F10 toggle  ·  F9 detail", DT_RIGHT, 0);
}

static void paint_overlay(HWND hwnd, HDC target)
{
    (void)hwnd;
    HudState st;
    EnterCriticalSection(&g_lock);
    st = g_state;
    LeaveCriticalSection(&g_lock);
    if (st.preset != g_layout.preset || st.core_count != g_layout.core_count) build_layout(st.preset, st.core_count, g_display_w);
    int w = g_layout.width;
    int h = g_layout.height;
    ensure_backbuffer(target, w, h);
    if (!g_memdc || !g_membmp) return;
    HDC dc = g_memdc;
    RECT full;
    full.left = 0;
    full.top = 0;
    full.right = w;
    full.bottom = h;
    FillRect(dc, &full, g_brush_bg);
    HGDIOBJ oldpen = SelectObject(dc, g_pen_border);
    HGDIOBJ oldbrush = SelectObject(dc, GetStockObject(HOLLOW_BRUSH));
    RoundRect(dc, 0, 0, w, h, g_layout.radius, g_layout.radius);
    SelectObject(dc, oldpen);
    SelectObject(dc, oldbrush);
    SetBkMode(dc, TRANSPARENT);
    if (st.preset == HUD_PRESET_MINIMAL) paint_minimal(dc, &st, w, h);
    else paint_standard(dc, &st, w);
    BitBlt(target, 0, 0, w, h, dc, 0, 0, SRCCOPY);
}

static void update_window_region(HWND hwnd, int w, int h)
{
    HRGN rgn = CreateRoundRectRgn(0, 0, w + 1, h + 1, g_layout.radius, g_layout.radius);
    if (rgn) {
        if (!SetWindowRgn(hwnd, rgn, TRUE)) DeleteObject(rgn);
    }
}

static void refresh_overlay(HWND hwnd)
{
    HudState st;
    EnterCriticalSection(&g_lock);
    st = g_state;
    LeaveCriticalSection(&g_lock);
    if (!st.visible) {
        if (IsWindowVisible(hwnd)) ShowWindow(hwnd, SW_HIDE);
        g_last_visible = 0;
        return;
    }
    if (st.preset != g_layout.preset || st.core_count != g_layout.core_count) build_layout(st.preset, st.core_count, g_display_w);
    int w = g_layout.width;
    int h = g_layout.height;
    int x = g_layout.margin;
    int y = g_layout.margin;
    HWND game = st.game_hwnd ? st.game_hwnd : g_initial_game;
    if (game && IsWindow(game)) {
        if (game != g_owner_hwnd) {
            SetWindowLongPtrW(hwnd, GWLP_HWNDPARENT, (LONG_PTR)game);
            g_owner_hwnd = game;
        }
        POINT pt;
        pt.x = 0;
        pt.y = 0;
        RECT rc;
        if (GetClientRect(game, &rc) && ClientToScreen(game, &pt)) {
            x = pt.x + g_layout.margin;
            y = pt.y + g_layout.margin;
        }
    }
    int resized = (w != g_last_w || h != g_last_h);
    if (!g_last_visible || hwnd != g_last_hwnd || x != g_last_x || y != g_last_y || resized) {
        if (resized || hwnd != g_last_hwnd) update_window_region(hwnd, w, h);
        SetWindowPos(hwnd, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        g_last_hwnd = hwnd;
        g_last_x = x;
        g_last_y = y;
        g_last_w = w;
        g_last_h = h;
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
    g_layout.dpi = screen ? GetDeviceCaps(screen, LOGPIXELSX) : 96;
    if (g_layout.dpi < 96) g_layout.dpi = 96;
    create_theme();
    update_display_info();
    build_layout(HUD_PRESET_FULL, 0, g_display_w);
    if (screen) ReleaseDC(NULL, screen);

    DWORD ex = WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT | WS_EX_LAYERED;
    HWND owner = g_initial_game;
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
    char buf[240];
    snprintf(buf, sizeof(buf), "overlay window=%p dpi=%d layered=%d size=%dx%d screen=%dx%d refresh=%d\r\n",
             (void *)hwnd, g_layout.dpi, layered, g_layout.width, g_layout.height, g_display_w, g_display_h, g_refresh_hz);
    hud_log(buf);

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

void hud_overlay_init(void)
{
    InitializeCriticalSection(&g_lock);
    memset(&g_state, 0, sizeof(g_state));
    g_state.visible = 1;
    g_state.preset = HUD_PRESET_FULL;
}

void hud_overlay_start(HINSTANCE inst, HWND game_hwnd)
{
    if (g_thread_started) return;
    if (InterlockedCompareExchange(&g_thread_started, 1, 0) != 0) return;
    g_inst = inst;
    g_initial_game = game_hwnd;
    HANDLE th = CreateThread(NULL, 0, overlay_thread, NULL, 0, NULL);
    if (th) CloseHandle(th);
    else InterlockedExchange(&g_thread_started, 0);
}

void hud_overlay_publish(const HudState *state)
{
    EnterCriticalSection(&g_lock);
    g_state = *state;
    LeaveCriticalSection(&g_lock);
    HWND hwnd = (HWND)InterlockedCompareExchangePointer((PVOID volatile *)&g_overlay_hwnd, NULL, NULL);
    if (hwnd) PostMessageW(hwnd, WM_HUD_REFRESH, 0, 0);
}
