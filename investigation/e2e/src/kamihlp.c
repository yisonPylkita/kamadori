#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <stdint.h>

#ifndef PW_RENDERFULLCONTENT
#define PW_RENDERFULLCONTENT 0x00000002
#endif

typedef struct {
    char *data;
    size_t len;
    size_t cap;
} Buf;

static void buf_reserve(Buf *b, size_t extra) {
    if (b->len + extra + 1 > b->cap) {
        size_t nc = b->cap ? b->cap * 2 : 1024;
        while (nc < b->len + extra + 1) nc *= 2;
        b->data = (char *)realloc(b->data, nc);
        b->cap = nc;
    }
}

static void buf_add(Buf *b, const char *s, size_t n) {
    buf_reserve(b, n);
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = 0;
}

static void buf_str(Buf *b, const char *s) {
    buf_add(b, s, strlen(s));
}

static void buf_fmt(Buf *b, const char *fmt, ...) {
    char tmp[4096];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if ((size_t)n >= sizeof(tmp)) n = (int)sizeof(tmp) - 1;
    buf_add(b, tmp, (size_t)n);
}

static void buf_wjson(Buf *b, const wchar_t *w) {
    if (!w) w = L"";
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    if (n <= 0) {
        buf_str(b, "\"\"");
        return;
    }
    char *u = (char *)malloc((size_t)n);
    WideCharToMultiByte(CP_UTF8, 0, w, -1, u, n, NULL, NULL);
    buf_str(b, "\"");
    for (const unsigned char *p = (const unsigned char *)u; *p; p++) {
        unsigned char c = *p;
        if (c == '"') buf_str(b, "\\\"");
        else if (c == '\\') buf_str(b, "\\\\");
        else if (c == '\n') buf_str(b, "\\n");
        else if (c == '\r') buf_str(b, "\\r");
        else if (c == '\t') buf_str(b, "\\t");
        else if (c < 0x20) buf_fmt(b, "\\u%04x", (unsigned)c);
        else buf_add(b, (const char *)&c, 1);
    }
    buf_str(b, "\"");
    free(u);
}

static void out_buf(Buf *b) {
    DWORD written = 0;
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    WriteFile(h, b->data, (DWORD)b->len, &written, NULL);
}

static void print_error(const wchar_t *msg) {
    Buf b = {0};
    buf_str(&b, "{\"ok\":false,\"error\":");
    buf_wjson(&b, msg);
    buf_str(&b, "}\n");
    out_buf(&b);
    free(b.data);
}

static HWND parse_hwnd(const wchar_t *s) {
    if (!s) return NULL;
    if (wcsncmp(s, L"0x", 2) == 0 || wcsncmp(s, L"0X", 2) == 0) {
        return (HWND)(uintptr_t)wcstoull(s + 2, NULL, 16);
    }
    return (HWND)(uintptr_t)wcstoull(s, NULL, 10);
}

static void get_exe_for_pid(DWORD pid, wchar_t *out, DWORD cch) {
    out[0] = 0;
    HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hp) return;
    DWORD sz = cch;
    if (!QueryFullProcessImageNameW(hp, 0, out, &sz)) out[0] = 0;
    CloseHandle(hp);
}

static void get_desktop_name(HDESK hdesk, wchar_t *out, DWORD cch) {
    out[0] = 0;
    DWORD needed = 0;
    if (!GetUserObjectInformationW(hdesk, UOI_NAME, out, cch * (DWORD)sizeof(wchar_t), &needed)) {
        out[0] = 0;
    }
}

typedef struct {
    Buf *b;
    int count;
    HWND foreground;
    int include_children;
} EnumCtx;

static void append_window_common(Buf *b, HWND hwnd) {
    wchar_t cls[256] = L"";
    wchar_t title[1024] = L"";
    GetClassNameW(hwnd, cls, 256);
    GetWindowTextW(hwnd, title, 1024);
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    wchar_t exe[MAX_PATH] = L"";
    get_exe_for_pid(pid, exe, MAX_PATH);
    RECT wr = {0, 0, 0, 0};
    RECT cr = {0, 0, 0, 0};
    GetWindowRect(hwnd, &wr);
    GetClientRect(hwnd, &cr);
    POINT cp = {0, 0};
    ClientToScreen(hwnd, &cp);
    buf_str(b, "\"hwnd\":\"");
    buf_fmt(b, "0x%08llx", (unsigned long long)(uintptr_t)hwnd);
    buf_str(b, "\",\"pid\":");
    buf_fmt(b, "%lu", (unsigned long)pid);
    buf_str(b, ",\"tid\":");
    buf_fmt(b, "%lu", (unsigned long)GetWindowThreadProcessId(hwnd, NULL));
    buf_str(b, ",\"exe\":");
    buf_wjson(b, exe);
    buf_str(b, ",\"class\":");
    buf_wjson(b, cls);
    buf_str(b, ",\"title\":");
    buf_wjson(b, title);
    buf_fmt(b, ",\"rect\":{\"x\":%ld,\"y\":%ld,\"w\":%ld,\"h\":%ld}",
            (long)wr.left, (long)wr.top, (long)(wr.right - wr.left), (long)(wr.bottom - wr.top));
    buf_fmt(b, ",\"client\":{\"x\":%ld,\"y\":%ld,\"w\":%ld,\"h\":%ld}",
            (long)cp.x, (long)cp.y, (long)(cr.right - cr.left), (long)(cr.bottom - cr.top));
    buf_fmt(b, ",\"visible\":%s,\"enabled\":%s,\"iconic\":%s,\"style\":\"0x%08lx\",\"exstyle\":\"0x%08lx\"",
            IsWindowVisible(hwnd) ? "true" : "false",
            IsWindowEnabled(hwnd) ? "true" : "false",
            IsIconic(hwnd) ? "true" : "false",
            (unsigned long)GetWindowLongW(hwnd, GWL_STYLE), (unsigned long)GetWindowLongW(hwnd, GWL_EXSTYLE));
}

typedef struct {
    Buf *b;
    int count;
} ChildCtx;

static BOOL CALLBACK child_proc(HWND hwnd, LPARAM lp) {
    ChildCtx *c = (ChildCtx *)lp;
    if (c->count > 0) buf_str(c->b, ",");
    c->count++;
    buf_str(c->b, "{");
    append_window_common(c->b, hwnd);
    buf_str(c->b, "}");
    return TRUE;
}

static void append_children(Buf *b, HWND hwnd) {
    ChildCtx cc = {b, 0};
    buf_str(b, ",\"children\":[");
    EnumChildWindows(hwnd, child_proc, (LPARAM)&cc);
    buf_str(b, "]");
}

static void append_window(EnumCtx *c, HWND hwnd) {
    wchar_t cls[256] = L"";
    wchar_t title[1024] = L"";
    GetClassNameW(hwnd, cls, 256);
    GetWindowTextW(hwnd, title, 1024);
    if (!cls[0] && !title[0]) return;
    if (c->count > 0) buf_str(c->b, ",");
    c->count++;
    buf_str(c->b, "{");
    append_window_common(c->b, hwnd);
    buf_fmt(c->b, ",\"foreground\":%s", (c->foreground == hwnd) ? "true" : "false");
    if (c->include_children) append_children(c->b, hwnd);
    buf_str(c->b, "}");
}

static BOOL CALLBACK enum_proc(HWND hwnd, LPARAM lp) {
    append_window((EnumCtx *)lp, hwnd);
    return TRUE;
}

typedef struct {
    Buf *b;
    int count;
} DeskCtx;

static BOOL CALLBACK desktop_proc(LPWSTR name, LPARAM lp) {
    DeskCtx *c = (DeskCtx *)lp;
    if (c->count > 0) buf_str(c->b, ",");
    buf_wjson(c->b, name);
    c->count++;
    return TRUE;
}

static int cmd_desktops(void) {
    Buf b = {0};
    DeskCtx c = {&b, 0};
    buf_str(&b, "{\"ok\":true,\"desktops\":[");
    EnumDesktopsW(GetProcessWindowStation(), desktop_proc, (LPARAM)&c);
    buf_str(&b, "]}\n");
    out_buf(&b);
    free(b.data);
    return 0;
}

static int cmd_current_desktop(void) {
    wchar_t name[256] = L"";
    HDESK hd = GetThreadDesktop(GetCurrentThreadId());
    get_desktop_name(hd, name, 256);
    Buf b = {0};
    buf_str(&b, "{\"ok\":true,\"desktop\":");
    buf_wjson(&b, name);
    buf_str(&b, "}\n");
    out_buf(&b);
    free(b.data);
    return 0;
}

static int cmd_windows(int argc, wchar_t **argv) {
    const wchar_t *desk = NULL;
    int include_children = 0;
    for (int i = 2; i < argc; i++) {
        if (wcscmp(argv[i], L"--desktop") == 0 && i + 1 < argc) desk = argv[++i];
        else if (wcscmp(argv[i], L"--children") == 0) include_children = 1;
    }
    HDESK hdesk = NULL;
    wchar_t dname[256] = L"";
    if (desk) {
        hdesk = OpenDesktopW(desk, 0, FALSE, DESKTOP_ENUMERATE | DESKTOP_READOBJECTS);
        if (!hdesk) {
            print_error(L"cannot open desktop");
            return 1;
        }
        wcsncpy(dname, desk, 255);
    } else {
        get_desktop_name(GetThreadDesktop(GetCurrentThreadId()), dname, 256);
    }
    Buf b = {0};
    EnumCtx c = {&b, 0, GetForegroundWindow(), include_children};
    buf_str(&b, "{\"ok\":true,\"desktop\":");
    buf_wjson(&b, dname);
    buf_str(&b, ",\"windows\":[");
    if (hdesk) {
        EnumDesktopWindows(hdesk, enum_proc, (LPARAM)&c);
        CloseDesktop(hdesk);
    } else {
        EnumWindows(enum_proc, (LPARAM)&c);
    }
    buf_str(&b, "]}\n");
    out_buf(&b);
    free(b.data);
    return 0;
}

static int cmd_inspect(int argc, wchar_t **argv) {
    if (argc < 3) {
        print_error(L"usage: inspect HWND");
        return 2;
    }
    SetLastError(0);
    HWND hwnd = parse_hwnd(argv[2]);
    BOOL is_win = hwnd && IsWindow(hwnd);
    DWORD err = GetLastError();
    Buf b = {0};
    buf_fmt(&b, "{\"ok\":true,\"hwnd\":\"0x%08llx\",\"is_window\":%s,\"last_error\":%lu",
            (unsigned long long)(uintptr_t)hwnd, is_win ? "true" : "false", (unsigned long)err);
    if (is_win) {
        buf_str(&b, ",");
        append_window_common(&b, hwnd);
        buf_fmt(&b, ",\"is_foreground\":%s", GetForegroundWindow() == hwnd ? "true" : "false");
        append_children(&b, hwnd);
    }
    buf_str(&b, "}\n");
    out_buf(&b);
    free(b.data);
    return 0;
}

static int cmd_foreground(void) {
    HWND fg = GetForegroundWindow();
    wchar_t cls[256] = L"";
    wchar_t title[1024] = L"";
    if (fg) {
        GetClassNameW(fg, cls, 256);
        GetWindowTextW(fg, title, 1024);
    }
    DWORD pid = 0;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    wchar_t exe[MAX_PATH] = L"";
    if (pid) get_exe_for_pid(pid, exe, MAX_PATH);
    POINT pt = {0, 0};
    GetCursorPos(&pt);
    Buf b = {0};
    buf_fmt(&b, "{\"ok\":true,\"hwnd\":\"0x%08llx\",\"pid\":%lu,\"exe\":",
            (unsigned long long)(uintptr_t)fg, (unsigned long)pid);
    buf_wjson(&b, exe);
    buf_str(&b, ",\"class\":");
    buf_wjson(&b, cls);
    buf_str(&b, ",\"title\":");
    buf_wjson(&b, title);
    buf_fmt(&b, ",\"cursor\":{\"x\":%ld,\"y\":%ld}}\n", (long)pt.x, (long)pt.y);
    out_buf(&b);
    free(b.data);
    return 0;
}

static int cmd_screen(void) {
    POINT pt = {0, 0};
    GetCursorPos(&pt);
    wchar_t dname[256] = L"";
    get_desktop_name(GetThreadDesktop(GetCurrentThreadId()), dname, 256);
    Buf b = {0};
    buf_fmt(&b, "{\"ok\":true,\"desktop\":");
    buf_wjson(&b, dname);
    buf_fmt(&b, ",\"screen\":{\"w\":%d,\"h\":%d},\"virtual\":{\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d},\"cursor\":{\"x\":%ld,\"y\":%ld}}\n",
            GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN),
            GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
            GetSystemMetrics(SM_CXVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN),
            (long)pt.x, (long)pt.y);
    out_buf(&b);
    free(b.data);
    return 0;
}

static int write_bmp(const wchar_t *path, const unsigned char *bits, int w, int h) {
    DWORD row_bytes = (DWORD)w * 4;
    DWORD img_bytes = row_bytes * (DWORD)h;
    BITMAPFILEHEADER bf;
    BITMAPINFOHEADER bi;
    memset(&bf, 0, sizeof(bf));
    memset(&bi, 0, sizeof(bi));
    bf.bfType = 0x4D42;
    bf.bfOffBits = sizeof(bf) + sizeof(bi);
    bf.bfSize = bf.bfOffBits + img_bytes;
    bi.biSize = sizeof(bi);
    bi.biWidth = w;
    bi.biHeight = h;
    bi.biPlanes = 1;
    bi.biBitCount = 32;
    bi.biCompression = BI_RGB;
    bi.biSizeImage = img_bytes;
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    DWORD wr = 0;
    WriteFile(f, &bf, sizeof(bf), &wr, NULL);
    WriteFile(f, &bi, sizeof(bi), &wr, NULL);
    unsigned char *row = (unsigned char *)malloc(row_bytes);
    for (int y = h - 1; y >= 0; y--) {
        memcpy(row, bits + (size_t)y * row_bytes, row_bytes);
        for (int x = 0; x < w; x++) row[x * 4 + 3] = 0xFF;
        WriteFile(f, row, row_bytes, &wr, NULL);
    }
    free(row);
    CloseHandle(f);
    return 1;
}

static int cmd_screenshot(int argc, wchar_t **argv) {
    if (argc < 3) {
        print_error(L"usage: screenshot OUT.bmp [--window HWND] [--print HWND]");
        return 2;
    }
    const wchar_t *outpath = argv[2];
    HWND hwnd = NULL;
    int mode = 0;
    for (int i = 3; i < argc; i++) {
        if (wcscmp(argv[i], L"--window") == 0 && i + 1 < argc) {
            hwnd = parse_hwnd(argv[++i]);
            mode = 1;
        } else if (wcscmp(argv[i], L"--print") == 0 && i + 1 < argc) {
            hwnd = parse_hwnd(argv[++i]);
            mode = 2;
        }
    }
    int w = 0, h = 0, ox = 0, oy = 0;
    HDC src = NULL;
    if (mode == 0) {
        w = GetSystemMetrics(SM_CXSCREEN);
        h = GetSystemMetrics(SM_CYSCREEN);
        src = GetDC(NULL);
    } else {
        if (!hwnd || !IsWindow(hwnd)) {
            print_error(L"invalid window handle");
            return 1;
        }
        RECT r;
        GetWindowRect(hwnd, &r);
        w = r.right - r.left;
        h = r.bottom - r.top;
        ox = r.left;
        oy = r.top;
        src = GetWindowDC(hwnd);
    }
    if (w <= 0 || h <= 0) {
        print_error(L"invalid capture size");
        return 1;
    }
    HDC mem = CreateCompatibleDC(src);
    BITMAPINFO bmi;
    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void *bits = NULL;
    HBITMAP dib = CreateDIBSection(src, &bmi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!dib || !bits) {
        print_error(L"CreateDIBSection failed");
        return 1;
    }
    HGDIOBJ old = SelectObject(mem, dib);
    BOOL ok;
    if (mode == 2) {
        ok = PrintWindow(hwnd, mem, PW_RENDERFULLCONTENT);
        if (!ok) ok = PrintWindow(hwnd, mem, 0);
    } else {
        ok = BitBlt(mem, 0, 0, w, h, src, 0, 0, SRCCOPY | CAPTUREBLT);
    }
    DWORD last_err = GetLastError();
    int wrote = 0;
    if (ok) wrote = write_bmp(outpath, (const unsigned char *)bits, w, h);
    SelectObject(mem, old);
    DeleteObject(dib);
    DeleteDC(mem);
    if (mode == 0) ReleaseDC(NULL, src);
    else ReleaseDC(hwnd, src);
    Buf b = {0};
    if (!ok || !wrote) {
        buf_fmt(&b, "{\"ok\":false,\"stage\":\"%s\",\"gdi_error\":%lu}\n", ok ? "write" : "capture", (unsigned long)last_err);
        out_buf(&b);
        free(b.data);
        return 1;
    }
    buf_str(&b, "{\"ok\":true,\"path\":");
    buf_wjson(&b, outpath);
    buf_fmt(&b, ",\"width\":%d,\"height\":%d,\"origin\":{\"x\":%d,\"y\":%d},\"mode\":\"%s\"}\n",
            w, h, ox, oy, mode == 0 ? "screen" : (mode == 1 ? "window" : "print"));
    out_buf(&b);
    free(b.data);
    return 0;
}

static int parse_int(const wchar_t *s, int *out) {
    wchar_t *end = NULL;
    long v = wcstol(s, &end, 10);
    if (end == s || *end != 0) return 0;
    *out = (int)v;
    return 1;
}

static UINT g_si_ok;
static UINT g_si_total;
static DWORD g_si_err;

static void reset_si(void) {
    g_si_ok = 0;
    g_si_total = 0;
    g_si_err = 0;
}

static void do_send_input(UINT n, LPINPUT in) {
    SetLastError(0);
    UINT r = SendInput(n, in, sizeof(INPUT));
    g_si_total += n;
    g_si_ok += r;
    if (r != n) g_si_err = GetLastError();
}

static void send_mouse_move(int x, int y) {
    int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    int vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (vw <= 1) vw = GetSystemMetrics(SM_CXSCREEN);
    if (vh <= 1) vh = GetSystemMetrics(SM_CYSCREEN);
    INPUT in;
    memset(&in, 0, sizeof(in));
    in.type = INPUT_MOUSE;
    in.mi.dx = (LONG)(((long long)(x - vx) * 65535 + (vw - 1) / 2) / (vw - 1));
    in.mi.dy = (LONG)(((long long)(y - vy) * 65535 + (vh - 1) / 2) / (vh - 1));
    in.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
    do_send_input(1, &in);
}

static void send_mouse_button(DWORD down_flag, DWORD up_flag, int down) {
    INPUT in;
    memset(&in, 0, sizeof(in));
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = down ? down_flag : up_flag;
    do_send_input(1, &in);
}

static void send_mouse_wheel(int delta) {
    INPUT in;
    memset(&in, 0, sizeof(in));
    in.type = INPUT_MOUSE;
    in.mi.mouseData = (DWORD)delta;
    in.mi.dwFlags = MOUSEEVENTF_WHEEL;
    do_send_input(1, &in);
}

static int cmd_move(int argc, wchar_t **argv) {
    int x = 0, y = 0;
    if (argc < 4 || !parse_int(argv[2], &x) || !parse_int(argv[3], &y)) {
        print_error(L"usage: move X Y");
        return 2;
    }
    POINT before = {0, 0};
    GetCursorPos(&before);
    reset_si();
    send_mouse_move(x, y);
    Sleep(40);
    POINT pt = {0, 0};
    GetCursorPos(&pt);
    Buf b = {0};
    buf_fmt(&b, "{\"ok\":true,\"requested\":{\"x\":%d,\"y\":%d},\"cursor_before\":{\"x\":%ld,\"y\":%ld},\"cursor\":{\"x\":%ld,\"y\":%ld},\"sendinput_ok\":%u,\"sendinput_total\":%u,\"win32_error\":%lu}\n",
            x, y, (long)before.x, (long)before.y, (long)pt.x, (long)pt.y, g_si_ok, g_si_total, (unsigned long)g_si_err);
    out_buf(&b);
    free(b.data);
    return 0;
}

static int cmd_click(int argc, wchar_t **argv) {
    int x = 0, y = 0;
    if (argc < 4 || !parse_int(argv[2], &x) || !parse_int(argv[3], &y)) {
        print_error(L"usage: click X Y [left|right|middle] [double] [holdMs]");
        return 2;
    }
    DWORD down_flag = MOUSEEVENTF_LEFTDOWN, up_flag = MOUSEEVENTF_LEFTUP;
    int double_click = 0;
    int hold_ms = 40;
    for (int i = 4; i < argc; i++) {
        if (wcscmp(argv[i], L"right") == 0) {
            down_flag = MOUSEEVENTF_RIGHTDOWN;
            up_flag = MOUSEEVENTF_RIGHTUP;
        } else if (wcscmp(argv[i], L"middle") == 0) {
            down_flag = MOUSEEVENTF_MIDDLEDOWN;
            up_flag = MOUSEEVENTF_MIDDLEUP;
        } else if (wcscmp(argv[i], L"left") == 0) {
            down_flag = MOUSEEVENTF_LEFTDOWN;
            up_flag = MOUSEEVENTF_LEFTUP;
        } else if (wcscmp(argv[i], L"double") == 0) {
            double_click = 1;
        } else {
            int v = 0;
            if (parse_int(argv[i], &v) && v >= 0 && v < 5000) hold_ms = v;
        }
    }
    POINT before = {0, 0};
    GetCursorPos(&before);
    HWND fg_before = GetForegroundWindow();
    reset_si();
    send_mouse_move(x, y);
    Sleep(60);
    int clicks = double_click ? 2 : 1;
    for (int c = 0; c < clicks; c++) {
        send_mouse_button(down_flag, up_flag, 1);
        Sleep(hold_ms);
        send_mouse_button(down_flag, up_flag, 0);
        if (c + 1 < clicks) Sleep(90);
    }
    Sleep(60);
    POINT pt = {0, 0};
    GetCursorPos(&pt);
    HWND fg = GetForegroundWindow();
    wchar_t cls[256] = L"";
    wchar_t title[1024] = L"";
    if (fg) {
        GetClassNameW(fg, cls, 256);
        GetWindowTextW(fg, title, 1024);
    }
    Buf b = {0};
    buf_fmt(&b, "{\"ok\":true,\"requested\":{\"x\":%d,\"y\":%d},\"cursor_before\":{\"x\":%ld,\"y\":%ld},\"cursor\":{\"x\":%ld,\"y\":%ld},\"double\":%s,\"button\":\"%s\",\"hold_ms\":%d,\"sendinput_ok\":%u,\"sendinput_total\":%u,\"win32_error\":%lu,\"foreground_before_hwnd\":\"0x%08llx\",\"foreground_hwnd\":\"0x%08llx\",\"foreground_class\":",
            x, y, (long)before.x, (long)before.y, (long)pt.x, (long)pt.y, double_click ? "true" : "false",
            down_flag == MOUSEEVENTF_RIGHTDOWN ? "right" : (down_flag == MOUSEEVENTF_MIDDLEDOWN ? "middle" : "left"),
            hold_ms, g_si_ok, g_si_total, (unsigned long)g_si_err,
            (unsigned long long)(uintptr_t)fg_before, (unsigned long long)(uintptr_t)fg);
    buf_wjson(&b, cls);
    buf_str(&b, ",\"foreground_title\":");
    buf_wjson(&b, title);
    buf_str(&b, "}\n");
    out_buf(&b);
    free(b.data);
    return 0;
}

static int cmd_scroll(int argc, wchar_t **argv) {
    int x = 0, y = 0, delta = 0;
    if (argc < 5 || !parse_int(argv[2], &x) || !parse_int(argv[3], &y) || !parse_int(argv[4], &delta)) {
        print_error(L"usage: scroll X Y DELTA");
        return 2;
    }
    reset_si();
    send_mouse_move(x, y);
    Sleep(50);
    send_mouse_wheel(delta);
    Sleep(50);
    send_mouse_wheel(delta);
    Buf b = {0};
    buf_fmt(&b, "{\"ok\":true,\"x\":%d,\"y\":%d,\"delta\":%d,\"sendinput_ok\":%u,\"sendinput_total\":%u,\"win32_error\":%lu}\n",
            x, y, delta, g_si_ok, g_si_total, (unsigned long)g_si_err);
    out_buf(&b);
    free(b.data);
    return 0;
}

static int cmd_focus(int argc, wchar_t **argv) {
    if (argc < 3) {
        print_error(L"usage: focus HWND");
        return 2;
    }
    HWND hwnd = parse_hwnd(argv[2]);
    if (!hwnd || !IsWindow(hwnd)) {
        print_error(L"invalid window handle");
        return 1;
    }
    HWND fg = GetForegroundWindow();
    DWORD fg_tid = fg ? GetWindowThreadProcessId(fg, NULL) : 0;
    DWORD my_tid = GetCurrentThreadId();
    DWORD target_tid = GetWindowThreadProcessId(hwnd, NULL);
    if (fg_tid && fg_tid != my_tid) AttachThreadInput(my_tid, fg_tid, TRUE);
    if (target_tid && target_tid != my_tid) AttachThreadInput(my_tid, target_tid, TRUE);
    if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
    BOOL r1 = SetForegroundWindow(hwnd);
    BOOL r2 = BringWindowToTop(hwnd);
    HWND r3 = SetActiveWindow(hwnd);
    HWND r4 = SetFocus(hwnd);
    (void)r3;
    (void)r4;
    if (target_tid && target_tid != my_tid) AttachThreadInput(my_tid, target_tid, FALSE);
    if (fg_tid && fg_tid != my_tid) AttachThreadInput(my_tid, fg_tid, FALSE);
    Sleep(80);
    HWND now = GetForegroundWindow();
    Buf b = {0};
    buf_fmt(&b, "{\"ok\":true,\"requested\":\"0x%08llx\",\"foreground\":\"0x%08llx\",\"is_foreground\":%s,\"set_foreground\":%s,\"bring_to_top\":%s,\"set_active\":%s,\"set_focus\":%s}\n",
            (unsigned long long)(uintptr_t)hwnd, (unsigned long long)(uintptr_t)now,
            now == hwnd ? "true" : "false",
            r1 ? "true" : "false", r2 ? "true" : "false", r3 ? "true" : "false", r4 ? "true" : "false");
    out_buf(&b);
    free(b.data);
    return 0;
}

typedef struct {
    const wchar_t *name;
    WORD vk;
    int extended;
} KeyDef;

static const KeyDef KEY_TABLE[] = {
    {L"enter", VK_RETURN, 0},
    {L"return", VK_RETURN, 0},
    {L"space", VK_SPACE, 0},
    {L"esc", VK_ESCAPE, 0},
    {L"escape", VK_ESCAPE, 0},
    {L"tab", VK_TAB, 0},
    {L"backspace", VK_BACK, 0},
    {L"up", VK_UP, 1},
    {L"down", VK_DOWN, 1},
    {L"left", VK_LEFT, 1},
    {L"right", VK_RIGHT, 1},
    {L"home", VK_HOME, 1},
    {L"end", VK_END, 1},
    {L"pgup", VK_PRIOR, 1},
    {L"pgdn", VK_NEXT, 1},
    {L"insert", VK_INSERT, 1},
    {L"delete", VK_DELETE, 1},
    {L"shift", VK_SHIFT, 0},
    {L"ctrl", VK_CONTROL, 0},
    {L"control", VK_CONTROL, 0},
    {L"alt", VK_MENU, 0},
    {L"lshift", VK_LSHIFT, 0},
    {L"rshift", VK_RSHIFT, 0},
    {L"lctrl", VK_LCONTROL, 0},
    {L"rctrl", VK_RCONTROL, 1},
    {L"lalt", VK_LMENU, 0},
    {L"ralt", VK_RMENU, 1},
    {L"capslock", VK_CAPITAL, 0},
    {L"numlock", VK_NUMLOCK, 1},
    {L"pause", VK_PAUSE, 0},
    {L"printscreen", VK_SNAPSHOT, 1},
    {L"f1", VK_F1, 0},
    {L"f2", VK_F2, 0},
    {L"f3", VK_F3, 0},
    {L"f4", VK_F4, 0},
    {L"f5", VK_F5, 0},
    {L"f6", VK_F6, 0},
    {L"f7", VK_F7, 0},
    {L"f8", VK_F8, 0},
    {L"f9", VK_F9, 0},
    {L"f10", VK_F10, 0},
    {L"f11", VK_F11, 0},
    {L"f12", VK_F12, 0},
    {NULL, 0, 0}
};

static int lookup_key(const wchar_t *name, WORD *vk, int *ext, int *shift) {
    *shift = 0;
    for (int i = 0; KEY_TABLE[i].name; i++) {
        if (_wcsicmp(KEY_TABLE[i].name, name) == 0) {
            *vk = KEY_TABLE[i].vk;
            *ext = KEY_TABLE[i].extended;
            return 1;
        }
    }
    if (wcslen(name) == 1) {
        wchar_t ch = name[0];
        if (ch >= L'a' && ch <= L'z') {
            *vk = (WORD)(ch - L'a' + 'A');
            *ext = 0;
            return 1;
        }
        if ((ch >= L'0' && ch <= L'9') || ch == L' ') {
            *vk = (WORD)ch;
            *ext = 0;
            return 1;
        }
        SHORT sh = VkKeyScanW(ch);
        if (sh != -1) {
            *vk = (WORD)(sh & 0xFF);
            *ext = 0;
            *shift = (sh & 0x100) ? 1 : 0;
            return 1;
        }
    }
    return 0;
}

static void send_key_event(WORD vk, int extended, int up) {
    INPUT in;
    memset(&in, 0, sizeof(in));
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = vk;
    in.ki.wScan = (WORD)MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    DWORD flags = 0;
    if (extended) flags |= KEYEVENTF_EXTENDEDKEY;
    if (up) flags |= KEYEVENTF_KEYUP;
    in.ki.dwFlags = flags;
    do_send_input(1, &in);
}

static int send_combo(const wchar_t *combo, int keyup_only, int keydown_only, int hold_ms) {
    wchar_t copy[256];
    wcsncpy(copy, combo, 255);
    copy[255] = 0;
    WORD vks[16];
    int exts[16];
    int shifts[16];
    int n = 0;
    wchar_t *save = NULL;
    for (wchar_t *tok = wcstok(copy, L"+", &save); tok; tok = wcstok(NULL, L"+", &save)) {
        if (n >= 16) break;
        if (!lookup_key(tok, &vks[n], &exts[n], &shifts[n])) return 0;
        n++;
    }
    if (n == 0) return 0;
    if (!keyup_only) {
        for (int i = 0; i < n; i++) {
            if (shifts[i]) send_key_event(VK_SHIFT, 0, 0);
            send_key_event(vks[i], exts[i], 0);
            Sleep(15);
            if (shifts[i]) {
                send_key_event(vks[i], exts[i], 1);
                send_key_event(VK_SHIFT, 0, 1);
                if (i + 1 < n) Sleep(15);
                continue;
            }
        }
        if (hold_ms > 0) Sleep(hold_ms);
    }
    if (!keydown_only) {
        for (int i = n - 1; i >= 0; i--) {
            if (shifts[i]) continue;
            send_key_event(vks[i], exts[i], 1);
            Sleep(15);
        }
    }
    return 1;
}

static int cmd_key(int argc, wchar_t **argv) {
    if (argc < 3) {
        print_error(L"usage: key KEY [KEY...] [hold=N]");
        return 2;
    }
    int hold_ms = 30;
    reset_si();
    Buf b = {0};
    buf_str(&b, "{\"ok\":true,\"sent\":[");
    int count = 0;
    for (int i = 2; i < argc; i++) {
        if (wcsncmp(argv[i], L"hold=", 5) == 0) {
            int v = 0;
            if (parse_int(argv[i] + 5, &v)) hold_ms = v;
            continue;
        }
        if (!send_combo(argv[i], 0, 0, hold_ms)) {
            free(b.data);
            print_error(L"unknown key");
            return 1;
        }
        if (count > 0) buf_str(&b, ",");
        buf_wjson(&b, argv[i]);
        count++;
        Sleep(25);
    }
    buf_fmt(&b, "],\"hold_ms\":%d,\"sendinput_ok\":%u,\"sendinput_total\":%u,\"win32_error\":%lu}\n", hold_ms, g_si_ok, g_si_total, (unsigned long)g_si_err);
    out_buf(&b);
    free(b.data);
    return 0;
}

static int cmd_key_state(int argc, wchar_t **argv, int is_down) {
    if (argc < 3) {
        print_error(is_down ? L"usage: keydown KEY" : L"usage: keyup KEY");
        return 2;
    }
    reset_si();
    if (!send_combo(argv[2], !is_down, is_down, 0)) {
        print_error(L"unknown key");
        return 1;
    }
    Buf b = {0};
    buf_str(&b, "{\"ok\":true,\"key\":");
    buf_wjson(&b, argv[2]);
    buf_fmt(&b, is_down ? ",\"state\":\"down\",\"sendinput_ok\":%u,\"sendinput_total\":%u,\"win32_error\":%lu}\n" : ",\"state\":\"up\",\"sendinput_ok\":%u,\"sendinput_total\":%u,\"win32_error\":%lu}\n",
            g_si_ok, g_si_total, (unsigned long)g_si_err);
    out_buf(&b);
    free(b.data);
    return 0;
}

static int cmd_type(int argc, wchar_t **argv) {
    if (argc < 3) {
        print_error(L"usage: type TEXT");
        return 2;
    }
    const wchar_t *text = argv[2];
    reset_si();
    for (const wchar_t *p = text; *p; p++) {
        wchar_t ch = *p;
        if (ch == L'\n') {
            send_key_event(VK_RETURN, 0, 0);
            Sleep(20);
            send_key_event(VK_RETURN, 0, 1);
            Sleep(30);
            continue;
        }
        INPUT in[2];
        memset(in, 0, sizeof(in));
        in[0].type = INPUT_KEYBOARD;
        in[0].ki.wVk = 0;
        in[0].ki.wScan = (WORD)ch;
        in[0].ki.dwFlags = KEYEVENTF_UNICODE;
        in[1].type = INPUT_KEYBOARD;
        in[1].ki.wVk = 0;
        in[1].ki.wScan = (WORD)ch;
        in[1].ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
        do_send_input(2, in);
        Sleep(25);
    }
    Buf b = {0};
    buf_str(&b, "{\"ok\":true,\"length\":");
    buf_fmt(&b, "%d,\"sendinput_ok\":%u,\"sendinput_total\":%u,\"win32_error\":%lu}\n", (int)wcslen(text), g_si_ok, g_si_total, (unsigned long)g_si_err);
    out_buf(&b);
    free(b.data);
    return 0;
}

static int cmd_processes(int argc, wchar_t **argv) {
    const wchar_t *filter = NULL;
    for (int i = 2; i < argc; i++) {
        if (wcscmp(argv[i], L"--filter") == 0 && i + 1 < argc) filter = argv[++i];
    }
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    Buf b = {0};
    buf_str(&b, "{\"ok\":true,\"self_pid\":");
    buf_fmt(&b, "%lu", (unsigned long)GetCurrentProcessId());
    buf_str(&b, ",\"processes\":[");
    int count = 0;
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W pe;
        memset(&pe, 0, sizeof(pe));
        pe.dwSize = sizeof(pe);
        if (Process32FirstW(snap, &pe)) {
            do {
                if (filter && _wcsicmp(pe.szExeFile, filter) != 0) continue;
                if (count > 0) buf_str(&b, ",");
                count++;
                buf_str(&b, "{\"pid\":");
                buf_fmt(&b, "%lu,\"ppid\":%lu,\"threads\":%lu,\"exe\":", (unsigned long)pe.th32ProcessID, (unsigned long)pe.th32ParentProcessID, (unsigned long)pe.cntThreads);
                buf_wjson(&b, pe.szExeFile);
                PROCESS_MEMORY_COUNTERS pmc;
                memset(&pmc, 0, sizeof(pmc));
                pmc.cb = sizeof(pmc);
                HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, pe.th32ProcessID);
                if (hp) {
                    if (GetProcessMemoryInfo(hp, &pmc, sizeof(pmc))) {
                        buf_fmt(&b, ",\"rss_bytes\":%llu,\"peak_rss_bytes\":%llu", (unsigned long long)pmc.WorkingSetSize, (unsigned long long)pmc.PeakWorkingSetSize);
                    }
                    CloseHandle(hp);
                }
                buf_str(&b, "}");
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
    }
    buf_str(&b, "]}\n");
    out_buf(&b);
    free(b.data);
    return 0;
}

static DWORD find_process_by_name(const wchar_t *name) {
    DWORD pid = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W pe;
    memset(&pe, 0, sizeof(pe));
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, name) == 0 && pe.th32ProcessID != GetCurrentProcessId()) {
                pid = pe.th32ProcessID;
                break;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return pid;
}

static int inject_into_process(HANDLE hp, DWORD pid, const wchar_t *dllpath, DWORD *out_tid, DWORD *out_exitcode, DWORD *out_err, ULONG_PTR *out_k32, void **out_remote_ll) {
    HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
    ULONG_PTR ll_offset = (ULONG_PTR)(void *)GetProcAddress(k32, "LoadLibraryW") - (ULONG_PTR)k32;
    ULONG_PTR target_k32 = (ULONG_PTR)k32;
    HMODULE tmods[512];
    DWORD needed = 0;
    if (EnumProcessModules(hp, tmods, sizeof(tmods), &needed)) {
        DWORD nmods = needed / sizeof(HMODULE);
        if (nmods > 512) nmods = 512;
        for (DWORD i = 0; i < nmods; i++) {
            wchar_t mname[MAX_PATH] = L"";
            if (GetModuleBaseNameW(hp, tmods[i], mname, MAX_PATH) && _wcsicmp(mname, L"kernel32.dll") == 0) {
                target_k32 = (ULONG_PTR)tmods[i];
                break;
            }
        }
    }
    void *remote_ll = (void *)(target_k32 + ll_offset);
    if (out_k32) *out_k32 = target_k32;
    if (out_remote_ll) *out_remote_ll = remote_ll;
    SIZE_T bytes = (wcslen(dllpath) + 1) * sizeof(wchar_t);
    void *remote_mem = VirtualAllocEx(hp, NULL, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote_mem) {
        if (out_err) *out_err = GetLastError();
        return 0;
    }
    SIZE_T written = 0;
    BOOL wok = WriteProcessMemory(hp, remote_mem, dllpath, bytes, &written);
    DWORD tid = 0;
    HANDLE th = NULL;
    if (wok) th = CreateRemoteThread(hp, NULL, 0, (LPTHREAD_START_ROUTINE)remote_ll, remote_mem, 0, &tid);
    DWORD err = GetLastError();
    DWORD exitcode = 0;
    int waited = 0;
    if (th) {
        waited = (WaitForSingleObject(th, 5000) == WAIT_OBJECT_0);
        if (waited) GetExitCodeThread(th, &exitcode);
        CloseHandle(th);
    }
    VirtualFreeEx(hp, remote_mem, 0, MEM_RELEASE);
    if (out_tid) *out_tid = tid;
    if (out_exitcode) *out_exitcode = exitcode;
    if (out_err) *out_err = err;
    return th && waited && exitcode != 0;
}

static void emit_result(Buf *b, const wchar_t *result_path) {
    if (!result_path || !result_path[0]) {
        out_buf(b);
        return;
    }
    HANDLE f = CreateFileW(result_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        DWORD wr = 0;
        WriteFile(f, b->data, (DWORD)b->len, &wr, NULL);
        CloseHandle(f);
        out_buf(b);
    } else {
        out_buf(b);
    }
}

static int cmd_launch(int argc, wchar_t **argv) {
    const wchar_t *dllpath = NULL;
    const wchar_t *cwd = NULL;
    const wchar_t *result_path = NULL;
    int start = -1;
    for (int i = 2; i < argc; i++) {
        if (wcscmp(argv[i], L"--dll") == 0 && i + 1 < argc) dllpath = argv[++i];
        else if (wcscmp(argv[i], L"--cwd") == 0 && i + 1 < argc) cwd = argv[++i];
        else if (wcscmp(argv[i], L"--result") == 0 && i + 1 < argc) result_path = argv[++i];
        else if (wcscmp(argv[i], L"--") == 0) {
            start = i + 1;
            break;
        }
    }
    if (!dllpath || start < 0 || start >= argc) {
        print_error(L"usage: launch --dll PATH [--cwd DIR] -- EXE [ARGS...]");
        return 2;
    }
    Buf cmdbuf = {0};
    for (int i = start; i < argc; i++) {
        if (i > start) buf_str(&cmdbuf, " ");
        int need_quotes = wcschr(argv[i], L' ') != NULL || argv[i][0] == 0;
        if (need_quotes) buf_str(&cmdbuf, "\"");
        for (const wchar_t *p = argv[i]; *p; p++) {
            if (*p == L'"') buf_str(&cmdbuf, "\\\"");
            else {
                char utf8[8];
                int n = WideCharToMultiByte(CP_UTF8, 0, p, 1, utf8, sizeof(utf8), NULL, NULL);
                if (n > 0) buf_add(&cmdbuf, utf8, (size_t)n);
            }
        }
        if (need_quotes) buf_str(&cmdbuf, "\"");
    }
    wchar_t *cmdline = (wchar_t *)malloc((cmdbuf.len + 2) * sizeof(wchar_t));
    MultiByteToWideChar(CP_UTF8, 0, cmdbuf.data ? cmdbuf.data : "", -1, cmdline, (int)cmdbuf.len + 1);
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof(si));
    memset(&pi, 0, sizeof(pi));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    BOOL ok = CreateProcessW(NULL, cmdline, NULL, NULL, TRUE, CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT, NULL, cwd, &si, &pi);
    DWORD create_err = ok ? 0 : GetLastError();
    Buf b = {0};
    if (!ok) {
        buf_fmt(&b, "{\"ok\":false,\"error\":\"CreateProcessW\",\"win32_error\":%lu,\"command_line\":", (unsigned long)create_err);
        buf_wjson(&b, cmdline);
        buf_str(&b, "}\n");
        emit_result(&b, result_path);
        free(b.data);
        free(cmdbuf.data);
        free(cmdline);
        return 1;
    }
    DWORD tid = 0, exitcode = 0, inject_err = 0;
    ULONG_PTR tk32 = 0;
    void *remote_ll = NULL;
    int injected = inject_into_process(pi.hProcess, pi.dwProcessId, dllpath, &tid, &exitcode, &inject_err, &tk32, &remote_ll);
    DWORD suspend_count = ResumeThread(pi.hThread);
    DWORD resume_err = GetLastError();
    buf_fmt(&b, "{\"ok\":%s,\"pid\":%lu,\"inject_tid\":%lu,\"module_base\":%lu,\"inject_ok\":%s,\"inject_error\":%lu,\"remote_loadlibrary\":\"%p\",\"remote_kernel32\":\"%p\",\"resume_prev_suspend\":%lu,\"resume_error\":%lu}\n",
            injected ? "true" : "false", (unsigned long)pi.dwProcessId, (unsigned long)tid, (unsigned long)exitcode,
            injected ? "true" : "false", (unsigned long)inject_err, remote_ll, (void *)tk32,
            (unsigned long)suspend_count, (unsigned long)resume_err);
    emit_result(&b, result_path);
    free(b.data);
    free(cmdbuf.data);
    free(cmdline);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return injected ? 0 : 1;
}

static int cmd_inject(int argc, wchar_t **argv) {
    const wchar_t *procname = L"age.exe";
    const wchar_t *dllpath = NULL;
    int timeout_ms = 10000;
    for (int i = 2; i < argc; i++) {
        if (wcscmp(argv[i], L"--process") == 0 && i + 1 < argc) procname = argv[++i];
        else if (wcscmp(argv[i], L"--dll") == 0 && i + 1 < argc) dllpath = argv[++i];
        else if (wcscmp(argv[i], L"--timeout") == 0 && i + 1 < argc) {
            int v = 0;
            if (parse_int(argv[++i], &v)) timeout_ms = v;
        }
    }
    if (!dllpath) {
        print_error(L"usage: inject --process NAME --dll PATH [--timeout MS]");
        return 2;
    }
    DWORD t0 = GetTickCount();
    DWORD pid = 0;
    int attempts = 0;
    while ((DWORD)(GetTickCount() - t0) < (DWORD)timeout_ms) {
        attempts++;
        pid = find_process_by_name(procname);
        if (pid) break;
        Sleep(15);
    }
    if (!pid) {
        print_error(L"process not found");
        return 1;
    }
    HANDLE hp = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ, FALSE, pid);
    if (!hp) {
        DWORD err = GetLastError();
        Buf b = {0};
        buf_fmt(&b, "{\"ok\":false,\"error\":\"OpenProcess\",\"pid\":%lu,\"win32_error\":%lu}\n", (unsigned long)pid, (unsigned long)err);
        out_buf(&b);
        free(b.data);
        return 1;
    }
    DWORD tid = 0, exitcode = 0, err = 0;
    ULONG_PTR target_k32 = 0;
    void *remote_ll = NULL;
    int injected = inject_into_process(hp, pid, dllpath, &tid, &exitcode, &err, &target_k32, &remote_ll);
    CloseHandle(hp);
    DWORD elapsed = GetTickCount() - t0;
    Buf b = {0};
    if (!injected) {
        buf_fmt(&b, "{\"ok\":false,\"error\":\"CreateRemoteThread\",\"pid\":%lu,\"module_base\":%lu,\"win32_error\":%lu,\"attempts\":%d,\"elapsed_ms\":%lu}\n",
                (unsigned long)pid, (unsigned long)exitcode, (unsigned long)err, attempts, (unsigned long)elapsed);
        out_buf(&b);
        free(b.data);
        return 1;
    }
    buf_fmt(&b, "{\"ok\":true,\"pid\":%lu,\"tid\":%lu,\"remote_loadlibrary\":\"%p\",\"remote_kernel32\":\"%p\",\"module_base\":%lu,\"attempts\":%d,\"elapsed_ms\":%lu}\n",
            (unsigned long)pid, (unsigned long)tid, remote_ll, (void *)target_k32, (unsigned long)exitcode, attempts, (unsigned long)elapsed);
    out_buf(&b);
    free(b.data);
    return 0;
}

static int cmd_envcheck(void) {
    Buf b = {0};
    buf_str(&b, "{\"ok\":true");
    buf_fmt(&b, ",\"acp\":%u,\"oemcp\":%u,\"system_lcid\":\"0x%04lx\",\"system_langid\":\"0x%04lx\",\"user_lcid\":\"0x%04lx\",\"thread_lcid\":\"0x%04lx\"",
            (unsigned)GetACP(), (unsigned)GetOEMCP(), (unsigned long)GetSystemDefaultLCID(), (unsigned long)GetSystemDefaultLangID(), (unsigned long)GetUserDefaultLCID(), (unsigned long)GetThreadLocale());
    const wchar_t *names[] = {
        L"MS Gothic", L"MS PGothic", L"MS UI Gothic", L"MS Mincho", L"MS PMincho",
        L"\xFF2D\xFF33 \x30B4\x30B7\x30C3\x30AF", L"\xFF2D\xFF33 \x660E\x671D",
        L"\xFF2D\xFF33 \xFF30\x30B4\x30B7\x30C3\x30AF", L"\xFF2D\xFF33 \xFF30\x660E\x671D",
        L"\xFF2D\xFF33 UI\x30B4\x30B7\x30C3\x30AF", L"\xFF2D\xFF33 \xFF35\xFF29\x30B4\x30B7\x30C3\x30AF",
        L"\xFF2D\xFF33\x3000\x30B4\x30B7\x30C3\x30AF", L"\xFF2D\xFF33\x3000\x660E\x671D",
        L"IPAexGothic", L"IPAexMincho", L"Yu Gothic", L"Meiryo", L"\x30E1\x30A4\x30EA\x30AA", NULL
    };
    HDC dc = CreateCompatibleDC(NULL);
    buf_str(&b, ",\"fonts\":[");
    for (int i = 0; names[i]; i++) {
        HFONT hf = CreateFontW(-20, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH | FF_DONTCARE, names[i]);
        HGDIOBJ old = SelectObject(dc, hf);
        wchar_t face[256] = L"";
        GetTextFaceW(dc, 256, face);
        WORD glyphs[4] = {0, 0, 0, 0};
        DWORD gcount = GetGlyphIndicesW(dc, L"\x795E\x63A1\x308A", 3, glyphs, GGI_MARK_NONEXISTING_GLYPHS);
        TEXTMETRICW tm;
        memset(&tm, 0, sizeof(tm));
        GetTextMetricsW(dc, &tm);
        const wchar_t *sample = L"Using power and magic passed down through the ages, a growing";
        SIZE ext = {0, 0};
        GetTextExtentPoint32W(dc, sample, (int)wcslen(sample), &ext);
        SelectObject(dc, old);
        DeleteObject(hf);
        if (i > 0) buf_str(&b, ",");
        buf_str(&b, "{\"requested\":");
        buf_wjson(&b, names[i]);
        buf_str(&b, ",\"selected\":");
        buf_wjson(&b, face);
        buf_fmt(&b, ",\"glyphs_jp\":[%u,%u,%u],\"glyph_count\":%lu,\"tm_height\":%ld,\"tm_ascent\":%ld,\"tm_descent\":%ld,\"tm_internal_leading\":%ld,\"tm_external_leading\":%ld,\"tm_ave_char_width\":%ld,\"tm_max_char_width\":%ld,\"sample_extent\":{\"w\":%ld,\"h\":%ld}}",
                (unsigned)glyphs[0], (unsigned)glyphs[1], (unsigned)glyphs[2], (unsigned long)gcount,
                (long)tm.tmHeight, (long)tm.tmAscent, (long)tm.tmDescent, (long)tm.tmInternalLeading, (long)tm.tmExternalLeading, (long)tm.tmAveCharWidth, (long)tm.tmMaxCharWidth, (long)ext.cx, (long)ext.cy);
    }
    buf_str(&b, "]}\n");
    DeleteDC(dc);
    out_buf(&b);
    free(b.data);
    return 0;
}

int wmain(int argc, wchar_t **argv) {
    if (argc < 2) {
        print_error(L"usage: kamihlp COMMAND [ARGS...]");
        return 2;
    }
    const wchar_t *cmd = argv[1];
    if (wcscmp(cmd, L"envcheck") == 0) return cmd_envcheck();
    if (wcscmp(cmd, L"fonts") == 0) return cmd_envcheck();
    if (wcscmp(cmd, L"processes") == 0) return cmd_processes(argc, argv);
    if (wcscmp(cmd, L"inject") == 0) return cmd_inject(argc, argv);
    if (wcscmp(cmd, L"launch") == 0) return cmd_launch(argc, argv);
    if (wcscmp(cmd, L"desktops") == 0) return cmd_desktops();
    if (wcscmp(cmd, L"current-desktop") == 0) return cmd_current_desktop();
    if (wcscmp(cmd, L"windows") == 0) return cmd_windows(argc, argv);
    if (wcscmp(cmd, L"inspect") == 0) return cmd_inspect(argc, argv);
    if (wcscmp(cmd, L"foreground") == 0) return cmd_foreground();
    if (wcscmp(cmd, L"screen") == 0) return cmd_screen();
    if (wcscmp(cmd, L"screenshot") == 0) return cmd_screenshot(argc, argv);
    if (wcscmp(cmd, L"move") == 0) return cmd_move(argc, argv);
    if (wcscmp(cmd, L"click") == 0) return cmd_click(argc, argv);
    if (wcscmp(cmd, L"scroll") == 0) return cmd_scroll(argc, argv);
    if (wcscmp(cmd, L"focus") == 0) return cmd_focus(argc, argv);
    if (wcscmp(cmd, L"key") == 0) return cmd_key(argc, argv);
    if (wcscmp(cmd, L"keydown") == 0) return cmd_key_state(argc, argv, 1);
    if (wcscmp(cmd, L"keyup") == 0) return cmd_key_state(argc, argv, 0);
    if (wcscmp(cmd, L"type") == 0) return cmd_type(argc, argv);
    print_error(L"unknown command");
    return 2;
}
