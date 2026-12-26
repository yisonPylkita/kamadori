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

typedef IDirect3D9 *(WINAPI *Direct3DCreate9_fn)(UINT);
typedef HRESULT (WINAPI *Direct3DCreate9Ex_fn)(UINT, IDirect3D9Ex **);

static HMODULE g_self;
static HMODULE g_real_d3d9;
static Direct3DCreate9_fn g_real_create9;
static Direct3DCreate9Ex_fn g_real_create9ex;
static wchar_t g_dir[MAX_PATH];
static int g_dir_loaded;
static IDirect3D9ExVtbl g_d3d9_vtable;
static IDirect3DDevice9ExVtbl g_device_vtable;
static IDirect3DSwapChain9ExVtbl g_swapchain_vtable;
static HRESULT (STDMETHODCALLTYPE *g_orig_create_device)(IDirect3D9Ex *, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS *, IDirect3DDevice9 **);
static HRESULT (STDMETHODCALLTYPE *g_orig_create_device_ex)(IDirect3D9Ex *, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS *, D3DDISPLAYMODEEX *, IDirect3DDevice9Ex **);
static HRESULT (STDMETHODCALLTYPE *g_orig_present)(IDirect3DDevice9Ex *, const RECT *, const RECT *, HWND, const RGNDATA *);
static HRESULT (STDMETHODCALLTYPE *g_orig_present_ex)(IDirect3DDevice9Ex *, const RECT *, const RECT *, HWND, const RGNDATA *, DWORD);
static HRESULT (STDMETHODCALLTYPE *g_orig_get_swapchain)(IDirect3DDevice9Ex *, UINT, IDirect3DSwapChain9 **);
static HRESULT (STDMETHODCALLTYPE *g_orig_create_additional_swapchain)(IDirect3DDevice9Ex *, D3DPRESENT_PARAMETERS *, IDirect3DSwapChain9 **);
static HRESULT (STDMETHODCALLTYPE *g_orig_endscene)(IDirect3DDevice9Ex *);
static HRESULT (STDMETHODCALLTYPE *g_orig_swapchain_present)(IDirect3DSwapChain9Ex *, const RECT *, const RECT *, HWND, const RGNDATA *, DWORD);
static int g_d3d9_hooked;
static DWORD g_last_req_check;
static DWORD g_last_latest_check;
static int g_logged_first_present;
static int g_logged_first_swapchain_present;
static int g_logged_endscene;
static int g_logged_present_ex;
static LONG g_exc_logged;
static PVOID g_veh_handle;

static void ensure_dir(void);

static LONG CALLBACK veh_handler(PEXCEPTION_POINTERS ep) {
    DWORD code = ep->ExceptionRecord->ExceptionCode;
    if (code != 0xe06d7363 && code != 0x40000015 && code != 0xc0000005 && code != 0xc000001d && code != 0x80000003) return EXCEPTION_CONTINUE_SEARCH;
    if (InterlockedIncrement(&g_exc_logged) > 48) return EXCEPTION_CONTINUE_SEARCH;
    ensure_dir();
    if (!g_dir[0]) return EXCEPTION_CONTINUE_SEARCH;
    wchar_t path[MAX_PATH + 64];
    swprintf(path, MAX_PATH + 64, L"%s\\exception.log", g_dir);
    HANDLE f = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return EXCEPTION_CONTINUE_SEARCH;
    char *buf = (char *)malloc(32768);
    if (!buf) {
        CloseHandle(f);
        return EXCEPTION_CONTINUE_SEARCH;
    }
    int n = 0;
    CONTEXT *ctx = ep->ContextRecord;
    EXCEPTION_RECORD *er = ep->ExceptionRecord;
    n += snprintf(buf + n, 32768 - n, "EXC code=0x%08lx flags=0x%lx addr=%p thread=%lu tick=%lu params=%lu",
                  (unsigned long)code, (unsigned long)er->ExceptionFlags, er->ExceptionAddress,
                  (unsigned long)GetCurrentThreadId(), (unsigned long)GetTickCount(), (unsigned long)er->NumberParameters);
    for (DWORD i = 0; i < er->NumberParameters && i < 8; i++) n += snprintf(buf + n, 32768 - n, " p%lu=0x%08lx", (unsigned long)i, (unsigned long)er->ExceptionInformation[i]);
    n += snprintf(buf + n, 32768 - n, "\n  eip=0x%08lx esp=0x%08lx ebp=0x%08lx eax=0x%08lx ebx=0x%08lx ecx=0x%08lx edx=0x%08lx esi=0x%08lx edi=0x%08lx\n",
                  (unsigned long)ctx->Eip, (unsigned long)ctx->Esp, (unsigned long)ctx->Ebp, (unsigned long)ctx->Eax, (unsigned long)ctx->Ebx, (unsigned long)ctx->Ecx, (unsigned long)ctx->Edx, (unsigned long)ctx->Esi, (unsigned long)ctx->Edi);
    DWORD ebp = ctx->Ebp;
    DWORD frame_ebps[16];
    int frame_count = 0;
    n += snprintf(buf + n, 32768 - n, "  ebp_chain:\n");
    for (int depth = 0; depth < 40 && n < 8000; depth++) {
        MEMORY_BASIC_INFORMATION mbi;
        if (ebp < 0x10000 || ebp > 0x7fff0000) break;
        if (!VirtualQuery((LPCVOID)ebp, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT) break;
        if (((ULONG_PTR)ebp & 3) != 0) break;
        DWORD *frame = (DWORD *)ebp;
        DWORD prev = frame[0], ret = frame[1];
        n += snprintf(buf + n, 32768 - n, "    [%02d] ebp=0x%08lx ret=0x%08lx prev=0x%08lx\n", depth, (unsigned long)ebp, (unsigned long)ret, (unsigned long)prev);
        if (frame_count < 16) frame_ebps[frame_count++] = ebp;
        if (prev <= ebp || prev - ebp > 0x20000) break;
        ebp = prev;
    }
    n += snprintf(buf + n, 32768 - n, "  frame_strings:\n");
    for (int fidx = 0; fidx < frame_count && fidx < 10 && n < 26000; fidx++) {
        DWORD base = frame_ebps[fidx];
        for (int off = -0x180; off <= 0x28 && n < 26000; off += 4) {
            DWORD slot = base + off;
            MEMORY_BASIC_INFORMATION mbi;
            if (slot < 0x10000 || !VirtualQuery((LPCVOID)slot, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT) continue;
            if (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) continue;
            DWORD v = *(DWORD *)slot;
            if (v < 0x10000 || v > 0x7fff0000) continue;
            MEMORY_BASIC_INFORMATION mbi2;
            if (!VirtualQuery((LPCVOID)v, &mbi2, sizeof(mbi2)) || mbi2.State != MEM_COMMIT) continue;
            if (mbi2.Protect & (PAGE_NOACCESS | PAGE_GUARD)) continue;
            char tmp[80];
            int ok = 1, len = 0;
            for (; len < 64; len++) {
                unsigned char c = ((unsigned char *)v)[len];
                if (c == 0) break;
                if (c < 0x20 || c == 0x7f) {
                    ok = 0;
                    break;
                }
                tmp[len] = (char)c;
            }
            if (ok && len >= 2 && len < 64) {
                tmp[len] = 0;
                int has_alpha = 0;
                for (int k = 0; k < len; k++) if ((tmp[k] >= 'A' && tmp[k] <= 'Z') || (tmp[k] >= 'a' && tmp[k] <= 'z') || (unsigned char)tmp[k] >= 0x80) has_alpha = 1;
                if (has_alpha && n < 26000) {
                    n += snprintf(buf + n, 32768 - n, "    f%02d[%+05x] ptr=0x%08lx str=", fidx, off, (unsigned long)v);
                    for (int k = 0; k < len && n < 32700; k++) {
                        unsigned char c = (unsigned char)tmp[k];
                        if (c >= 0x20 && c < 0x7f) buf[n++] = (char)c;
                        else n += snprintf(buf + n, 32768 - n, "\\x%02x", c);
                    }
                    n += snprintf(buf + n, 32768 - n, "\n");
                }
            }
            if (mbi2.RegionSize >= 0x3c && n < 26000) {
                unsigned char *p = (unsigned char *)v;
                char fn[40];
                int fl = 0, fok = 1;
                for (; fl < 32; fl++) {
                    unsigned char c = p[0x1c + fl];
                    if (c == 0) break;
                    if (c < 0x20 || c == 0x7f) {
                        fok = 0;
                        break;
                    }
                    fn[fl] = (char)c;
                }
                if (fok && fl >= 2 && fl < 32) {
                    fn[fl] = 0;
                    int falpha = 0;
                    for (int k = 0; k < fl; k++) if ((fn[k] >= 'A' && fn[k] <= 'Z') || (fn[k] >= 'a' && fn[k] <= 'z') || (unsigned char)fn[k] >= 0x80) falpha = 1;
                    int lfheight = *(int *)v;
                    unsigned char lfcharset = p[0x17];
                    if (falpha && lfheight > -500 && lfheight < 500) {
                        n += snprintf(buf + n, 32768 - n, "    f%02d[%05x] ptr=0x%08lx logfont height=%d weight=%d charset=0x%02x face=", fidx, off & 0xfffff, (unsigned long)v, lfheight, (int)*(int *)(p + 0x10), (unsigned)lfcharset);
                        for (int k = 0; k < fl && n < 32700; k++) {
                            unsigned char c = (unsigned char)fn[k];
                            if (c >= 0x20 && c < 0x7f) buf[n++] = (char)c;
                            else n += snprintf(buf + n, 32768 - n, "\\x%02x", c);
                        }
                        n += snprintf(buf + n, 32768 - n, "\n");
                    }
                }
            }
        }
    }
    n += snprintf(buf + n, 32768 - n, "  stack_scan esp=0x%08lx:\n", (unsigned long)ctx->Esp);
    for (DWORD i = 0; i < 1536; i++) {
        if (n > 30000) break;
        DWORD addr = ctx->Esp + i * 4;
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery((LPCVOID)addr, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT) break;
        DWORD v = *(DWORD *)addr;
        if ((v >= 0x401000 && v < 0x700000) || (v >= 0x6f000000 && v < 0x7c000000) || (v >= 0x7c000000 && v < 0x7f000000)) {
            if (v >= 0x401000 && v < 0x700000) {
                n += snprintf(buf + n, 32768 - n, "    [esp+0x%04x] 0x%08lx\n", (unsigned)(i * 4), (unsigned long)v);
            }
        }
    }
    n += snprintf(buf + n, 32768 - n, "\n");
    DWORD wr = 0;
    WriteFile(f, buf, (DWORD)n, &wr, NULL);
    CloseHandle(f);
    free(buf);
    return EXCEPTION_CONTINUE_SEARCH;
}

static void ensure_dir(void) {
    if (g_dir_loaded) return;
    g_dir_loaded = 1;
    g_dir[0] = 0;
    DWORD n = GetEnvironmentVariableW(L"KAMI_CAPTURE_DIR", g_dir, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) g_dir[0] = 0;
}

static void write_log(const char *msg) {
    ensure_dir();
    if (!g_dir[0]) return;
    wchar_t path[MAX_PATH + 64];
    swprintf(path, MAX_PATH + 64, L"%s\\hook.log", g_dir);
    HANDLE f = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    SetFilePointer(f, 0, NULL, FILE_END);
    char line[512];
    int n = snprintf(line, sizeof(line), "[%lu] ", (unsigned long)GetTickCount());
    size_t mlen = strlen(msg);
    if (n + mlen >= sizeof(line)) mlen = sizeof(line) - 1 - (size_t)n;
    memcpy(line + n, msg, mlen);
    DWORD wr = 0;
    WriteFile(f, line, (DWORD)(n + mlen), &wr, NULL);
    CloseHandle(f);
}

static void write_capture_error(const char *msg) {
    ensure_dir();
    if (!g_dir[0]) return;
    wchar_t path[MAX_PATH + 64];
    swprintf(path, MAX_PATH + 64, L"%s\\capture.err", g_dir);
    HANDLE f = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD wr = 0;
    WriteFile(f, msg, (DWORD)strlen(msg), &wr, NULL);
    CloseHandle(f);
}

static int write_bmp(const wchar_t *path, const unsigned char *bgra, int w, int h) {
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
    BOOL ok = WriteFile(f, &bf, sizeof(bf), &wr, NULL);
    ok = ok && WriteFile(f, &bi, sizeof(bi), &wr, NULL);
    unsigned char *row = (unsigned char *)malloc(row_bytes);
    if (!row) {
        CloseHandle(f);
        return 0;
    }
    for (int y = h - 1; y >= 0 && ok; y--) {
        memcpy(row, bgra + (size_t)y * row_bytes, row_bytes);
        ok = WriteFile(f, row, row_bytes, &wr, NULL);
    }
    free(row);
    CloseHandle(f);
    return ok ? 1 : 0;
}

static void convert_row(const unsigned char *src, unsigned char *dst, int w, D3DFORMAT fmt) {
    int i;
    switch (fmt) {
    case D3DFMT_A8R8G8B8:
    case D3DFMT_X8R8G8B8:
        memcpy(dst, src, (size_t)w * 4);
        for (i = 0; i < w; i++) dst[i * 4 + 3] = 0xFF;
        break;
    case D3DFMT_A8B8G8R8:
    case D3DFMT_X8B8G8R8:
        for (i = 0; i < w; i++) {
            dst[i * 4 + 0] = src[i * 4 + 2];
            dst[i * 4 + 1] = src[i * 4 + 1];
            dst[i * 4 + 2] = src[i * 4 + 0];
            dst[i * 4 + 3] = 0xFF;
        }
        break;
    case D3DFMT_R5G6B5:
        for (i = 0; i < w; i++) {
            unsigned int v = src[i * 2] | (src[i * 2 + 1] << 8);
            unsigned int r = (v >> 11) & 0x1F;
            unsigned int g = (v >> 5) & 0x3F;
            unsigned int b = v & 0x1F;
            dst[i * 4 + 0] = (unsigned char)((b << 3) | (b >> 2));
            dst[i * 4 + 1] = (unsigned char)((g << 2) | (g >> 4));
            dst[i * 4 + 2] = (unsigned char)((r << 3) | (r >> 2));
            dst[i * 4 + 3] = 0xFF;
        }
        break;
    case D3DFMT_A1R5G5B5:
    case D3DFMT_X1R5G5B5:
        for (i = 0; i < w; i++) {
            unsigned int v = src[i * 2] | (src[i * 2 + 1] << 8);
            unsigned int r = (v >> 10) & 0x1F;
            unsigned int g = (v >> 5) & 0x1F;
            unsigned int b = v & 0x1F;
            dst[i * 4 + 0] = (unsigned char)((b << 3) | (b >> 2));
            dst[i * 4 + 1] = (unsigned char)((g << 3) | (g >> 2));
            dst[i * 4 + 2] = (unsigned char)((r << 3) | (r >> 2));
            dst[i * 4 + 3] = 0xFF;
        }
        break;
    case D3DFMT_R8G8B8:
        for (i = 0; i < w; i++) {
            dst[i * 4 + 0] = src[i * 3 + 0];
            dst[i * 4 + 1] = src[i * 3 + 1];
            dst[i * 4 + 2] = src[i * 3 + 2];
            dst[i * 4 + 3] = 0xFF;
        }
        break;
    default:
        memcpy(dst, src, (size_t)w * 4);
        for (i = 0; i < w; i++) dst[i * 4 + 3] = 0xFF;
        break;
    }
}

static int capture_frame(IDirect3DDevice9Ex *dev, const wchar_t *final_path) {
    IDirect3DSurface9 *bb = NULL;
    IDirect3DSurface9 *sys = NULL;
    HRESULT hr = IDirect3DDevice9Ex_GetBackBuffer(dev, 0, 0, D3DBACKBUFFER_TYPE_MONO, &bb);
    if (FAILED(hr) || !bb) {
        char msg[128];
        snprintf(msg, sizeof(msg), "GetBackBuffer failed hr=0x%08lx\r\n", (unsigned long)hr);
        write_capture_error(msg);
        return 0;
    }
    D3DSURFACE_DESC desc;
    memset(&desc, 0, sizeof(desc));
    hr = IDirect3DSurface9_GetDesc(bb, &desc);
    if (FAILED(hr) || desc.Width == 0 || desc.Height == 0) {
        char msg[128];
        snprintf(msg, sizeof(msg), "GetDesc failed hr=0x%08lx\r\n", (unsigned long)hr);
        write_capture_error(msg);
        IDirect3DSurface9_Release(bb);
        return 0;
    }
    hr = IDirect3DDevice9Ex_CreateOffscreenPlainSurface(dev, desc.Width, desc.Height, desc.Format, D3DPOOL_SYSTEMMEM, &sys, NULL);
    if (FAILED(hr) || !sys) {
        char msg[160];
        snprintf(msg, sizeof(msg), "CreateOffscreenPlainSurface failed hr=0x%08lx fmt=%lu %lux%lu\r\n", (unsigned long)hr, (unsigned long)desc.Format, (unsigned long)desc.Width, (unsigned long)desc.Height);
        write_capture_error(msg);
        IDirect3DSurface9_Release(bb);
        return 0;
    }
    hr = IDirect3DDevice9Ex_GetRenderTargetData(dev, bb, sys);
    if (FAILED(hr)) {
        char msg[160];
        snprintf(msg, sizeof(msg), "GetRenderTargetData failed hr=0x%08lx fmt=%lu %lux%lu\r\n", (unsigned long)hr, (unsigned long)desc.Format, (unsigned long)desc.Width, (unsigned long)desc.Height);
        write_capture_error(msg);
        IDirect3DSurface9_Release(sys);
        IDirect3DSurface9_Release(bb);
        return 0;
    }
    D3DLOCKED_RECT lr;
    memset(&lr, 0, sizeof(lr));
    hr = IDirect3DSurface9_LockRect(sys, &lr, NULL, D3DLOCK_READONLY);
    if (FAILED(hr) || !lr.pBits) {
        char msg[128];
        snprintf(msg, sizeof(msg), "LockRect failed hr=0x%08lx\r\n", (unsigned long)hr);
        write_capture_error(msg);
        IDirect3DSurface9_Release(sys);
        IDirect3DSurface9_Release(bb);
        return 0;
    }
    int w = (int)desc.Width, h = (int)desc.Height;
    unsigned char *buf = (unsigned char *)malloc((size_t)w * (size_t)h * 4);
    if (!buf) {
        write_capture_error("out of memory\r\n");
        IDirect3DSurface9_UnlockRect(sys);
        IDirect3DSurface9_Release(sys);
        IDirect3DSurface9_Release(bb);
        return 0;
    }
    for (int y = 0; y < h; y++) {
        const unsigned char *src = (const unsigned char *)lr.pBits + (size_t)y * (size_t)lr.Pitch;
        convert_row(src, buf + (size_t)y * (size_t)w * 4, w, desc.Format);
    }
    IDirect3DSurface9_UnlockRect(sys);
    IDirect3DSurface9_Release(sys);
    IDirect3DSurface9_Release(bb);
    wchar_t part_path[MAX_PATH + 64];
    swprintf(part_path, MAX_PATH + 64, L"%s.part", final_path);
    int ok = write_bmp(part_path, buf, w, h);
    free(buf);
    if (!ok) {
        write_capture_error("write_bmp failed\r\n");
        return 0;
    }
    if (!MoveFileExW(part_path, final_path, MOVEFILE_REPLACE_EXISTING)) {
        write_capture_error("MoveFileEx failed\r\n");
        return 0;
    }
    return 1;
}

static void write_latest_meta(void) {
    wchar_t path[MAX_PATH + 64];
    swprintf(path, MAX_PATH + 64, L"%s\\latest.meta", g_dir);
    HANDLE f = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    char buf[128];
    int n = snprintf(buf, sizeof(buf), "tick=%lu\r\n", (unsigned long)GetTickCount());
    DWORD wr = 0;
    WriteFile(f, buf, (DWORD)n, &wr, NULL);
    CloseHandle(f);
}

static void maybe_capture(IDirect3DDevice9Ex *dev) {
    ensure_dir();
    if (!g_dir[0]) return;
    DWORD now = GetTickCount();
    if ((DWORD)(now - g_last_req_check) >= 40) {
        g_last_req_check = now;
        wchar_t req[MAX_PATH + 64];
        swprintf(req, MAX_PATH + 64, L"%s\\capture.req", g_dir);
        if (GetFileAttributesW(req) != INVALID_FILE_ATTRIBUTES) {
            HANDLE f = CreateFileW(req, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
            if (f != INVALID_HANDLE_VALUE) {
                char name[256];
                DWORD rd = 0;
                BOOL rok = ReadFile(f, name, sizeof(name) - 1, &rd, NULL);
                CloseHandle(f);
                DeleteFileW(req);
                if (!rok || rd == 0) {
                    write_capture_error("empty request\r\n");
                } else {
                    name[rd] = 0;
                    while (rd > 0 && (name[rd - 1] == '\r' || name[rd - 1] == '\n' || name[rd - 1] == ' ')) name[--rd] = 0;
                    if (rd > 0) {
                        wchar_t wname[256];
                        MultiByteToWideChar(CP_UTF8, 0, name, -1, wname, 256);
                        if (wcschr(wname, L'\\') || wcschr(wname, L'/') || wcschr(wname, L':')) {
                            write_capture_error("invalid request name\r\n");
                        } else {
                            wchar_t final_path[MAX_PATH + 64];
                            swprintf(final_path, MAX_PATH + 64, L"%s\\%s", g_dir, wname);
                            capture_frame(dev, final_path);
                        }
                    }
                }
            }
        }
    }
    if ((DWORD)(now - g_last_latest_check) >= 250) {
        g_last_latest_check = now;
        wchar_t on[MAX_PATH + 64];
        swprintf(on, MAX_PATH + 64, L"%s\\latest.on", g_dir);
        if (GetFileAttributesW(on) != INVALID_FILE_ATTRIBUTES) {
            wchar_t final_path[MAX_PATH + 64];
            swprintf(final_path, MAX_PATH + 64, L"%s\\latest.bmp", g_dir);
            if (capture_frame(dev, final_path)) write_latest_meta();
        }
    }
}

static HRESULT STDMETHODCALLTYPE hook_present(IDirect3DDevice9Ex *This, const RECT *pSourceRect, const RECT *pDestRect, HWND hDestWindowOverride, const RGNDATA *pDirtyRegion) {
    if (!g_logged_first_present) {
        g_logged_first_present = 1;
        write_log("first Present intercepted\r\n");
    }
    maybe_capture(This);
    return g_orig_present(This, pSourceRect, pDestRect, hDestWindowOverride, pDirtyRegion);
}

static HRESULT STDMETHODCALLTYPE hook_present_ex(IDirect3DDevice9Ex *This, const RECT *pSourceRect, const RECT *pDestRect, HWND hDestWindowOverride, const RGNDATA *pDirtyRegion, DWORD flags) {
    if (!g_logged_present_ex) {
        g_logged_present_ex = 1;
        write_log("first PresentEx intercepted\r\n");
    }
    maybe_capture(This);
    return g_orig_present_ex(This, pSourceRect, pDestRect, hDestWindowOverride, pDirtyRegion, flags);
}

static HRESULT STDMETHODCALLTYPE hook_swapchain_present(IDirect3DSwapChain9Ex *This, const RECT *pSourceRect, const RECT *pDestRect, HWND hDestWindowOverride, const RGNDATA *pDirtyRegion, DWORD dwFlags) {
    if (!g_logged_first_swapchain_present) {
        g_logged_first_swapchain_present = 1;
        write_log("first swapchain Present intercepted\r\n");
    }
    IDirect3DDevice9 *dev = NULL;
    if (SUCCEEDED(IDirect3DSwapChain9Ex_GetDevice(This, &dev)) && dev) {
        maybe_capture((IDirect3DDevice9Ex *)dev);
        IDirect3DDevice9_Release(dev);
    }
    return g_orig_swapchain_present(This, pSourceRect, pDestRect, hDestWindowOverride, pDirtyRegion, dwFlags);
}

static void hook_swapchain(IDirect3DSwapChain9 *sc) {
    if (!sc) return;
    IDirect3DSwapChain9Ex *ex = (IDirect3DSwapChain9Ex *)sc;
    if (ex->lpVtbl == &g_swapchain_vtable) return;
    memcpy(&g_swapchain_vtable, ex->lpVtbl, sizeof(g_swapchain_vtable));
    g_orig_swapchain_present = g_swapchain_vtable.Present;
    g_swapchain_vtable.Present = hook_swapchain_present;
    ex->lpVtbl = &g_swapchain_vtable;
    write_log("swapchain vtable hooked\r\n");
}

static HRESULT STDMETHODCALLTYPE hook_get_swapchain(IDirect3DDevice9Ex *This, UINT index, IDirect3DSwapChain9 **swapchain) {
    HRESULT hr = g_orig_get_swapchain(This, index, swapchain);
    if (SUCCEEDED(hr) && swapchain && *swapchain) hook_swapchain(*swapchain);
    return hr;
}

static HRESULT STDMETHODCALLTYPE hook_create_additional_swapchain(IDirect3DDevice9Ex *This, D3DPRESENT_PARAMETERS *pp, IDirect3DSwapChain9 **swapchain) {
    write_log("CreateAdditionalSwapChain called\r\n");
    HRESULT hr = g_orig_create_additional_swapchain(This, pp, swapchain);
    if (SUCCEEDED(hr) && swapchain && *swapchain) hook_swapchain(*swapchain);
    return hr;
}

static HRESULT STDMETHODCALLTYPE hook_endscene(IDirect3DDevice9Ex *This) {
    if (!g_logged_endscene) {
        g_logged_endscene = 1;
        write_log("first EndScene intercepted\r\n");
    }
    return g_orig_endscene(This);
}

static void hook_device(IDirect3DDevice9 *dev) {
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
    g_orig_endscene = g_device_vtable.EndScene;
    g_device_vtable.EndScene = hook_endscene;
    ex->lpVtbl = &g_device_vtable;
    write_log("device vtable hooked\r\n");
}

static HRESULT STDMETHODCALLTYPE hook_create_device(IDirect3D9Ex *This, UINT Adapter, D3DDEVTYPE DeviceType, HWND hFocusWindow, DWORD BehaviorFlags, D3DPRESENT_PARAMETERS *pPresentationParameters, IDirect3DDevice9 **ppReturnedDeviceInterface) {
    write_log("CreateDevice called\r\n");
    HRESULT hr = g_orig_create_device(This, Adapter, DeviceType, hFocusWindow, BehaviorFlags, pPresentationParameters, ppReturnedDeviceInterface);
    if (SUCCEEDED(hr) && ppReturnedDeviceInterface && *ppReturnedDeviceInterface) {
        write_log("CreateDevice returned ok\r\n");
        hook_device(*ppReturnedDeviceInterface);
    } else {
        char msg[96];
        snprintf(msg, sizeof(msg), "CreateDevice failed hr=0x%08lx\r\n", (unsigned long)hr);
        write_log(msg);
    }
    return hr;
}

static HRESULT STDMETHODCALLTYPE hook_create_device_ex(IDirect3D9Ex *This, UINT Adapter, D3DDEVTYPE DeviceType, HWND hFocusWindow, DWORD BehaviorFlags, D3DPRESENT_PARAMETERS *pPresentationParameters, D3DDISPLAYMODEEX *pFullscreenDisplayMode, IDirect3DDevice9Ex **ppReturnedDeviceInterface) {
    write_log("CreateDeviceEx called\r\n");
    HRESULT hr = g_orig_create_device_ex(This, Adapter, DeviceType, hFocusWindow, BehaviorFlags, pPresentationParameters, pFullscreenDisplayMode, ppReturnedDeviceInterface);
    if (SUCCEEDED(hr) && ppReturnedDeviceInterface && *ppReturnedDeviceInterface) {
        write_log("CreateDeviceEx returned ok\r\n");
        hook_device((IDirect3DDevice9 *)*ppReturnedDeviceInterface);
    }
    return hr;
}

static void hook_d3d9(IDirect3D9 *d3d) {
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

static IDirect3D9 *WINAPI Hook_Direct3DCreate9(UINT sdk_version) {
    ensure_dir();
    write_log("Hook_Direct3DCreate9 called\r\n");
    if (!g_real_create9) {
        if (!g_real_d3d9) g_real_d3d9 = LoadLibraryW(L"d3d9.dll");
        if (g_real_d3d9) {
            g_real_create9 = (Direct3DCreate9_fn)(void *)GetProcAddress(g_real_d3d9, "Direct3DCreate9");
            g_real_create9ex = (Direct3DCreate9Ex_fn)(void *)GetProcAddress(g_real_d3d9, "Direct3DCreate9Ex");
        }
    }
    if (!g_real_create9) {
        write_log("failed to resolve real Direct3DCreate9\r\n");
        return NULL;
    }
    IDirect3D9 *d3d = g_real_create9(sdk_version);
    if (!d3d) {
        write_log("real Direct3DCreate9 returned NULL\r\n");
        return NULL;
    }
    write_log("real Direct3DCreate9 returned\r\n");
    hook_d3d9(d3d);
    write_log("d3d9 vtable hooked\r\n");
    return d3d;
}

static void patch_iat_module(HMODULE mod, ULONG_PTR real_target, void *hook) {
    if (!mod) return;
    unsigned char *base = (unsigned char *)mod;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return;
    IMAGE_NT_HEADERS32 *nt = (IMAGE_NT_HEADERS32 *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return;
    DWORD rva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (!rva) return;
    IMAGE_IMPORT_DESCRIPTOR *desc = (IMAGE_IMPORT_DESCRIPTOR *)(base + rva);
    char modname[MAX_PATH];
    GetModuleBaseNameA(GetCurrentProcess(), mod, modname, MAX_PATH);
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
                    char msg[256];
                    snprintf(msg, sizeof(msg), "IAT patched module=%s index=%d\r\n", modname, i);
                    write_log(msg);
                } else {
                    char msg[256];
                    snprintf(msg, sizeof(msg), "VirtualProtect failed module=%s err=%lu\r\n", modname, (unsigned long)GetLastError());
                    write_log(msg);
                }
            }
        }
    }
}

static void install_hooks(void) {
    HMODULE d3d9 = GetModuleHandleW(L"d3d9.dll");
    ULONG_PTR target = 0;
    if (d3d9) {
        g_real_d3d9 = d3d9;
        g_real_create9 = (Direct3DCreate9_fn)(void *)GetProcAddress(d3d9, "Direct3DCreate9");
        g_real_create9ex = (Direct3DCreate9Ex_fn)(void *)GetProcAddress(d3d9, "Direct3DCreate9Ex");
        target = (ULONG_PTR)g_real_create9;
    }
    char msg[160];
    snprintf(msg, sizeof(msg), "kamihook attached pid=%lu d3d9=%p target=%p\r\n", (unsigned long)GetCurrentProcessId(), (void *)d3d9, (void *)target);
    write_log(msg);
    HMODULE mods[256];
    DWORD needed = 0;
    write_log("module_map:");
    if (EnumProcessModules(GetCurrentProcess(), mods, sizeof(mods), &needed)) {
        DWORD count = needed / sizeof(HMODULE);
        if (count > 256) count = 256;
        for (DWORD i = 0; i < count; i++) {
            char mname[MAX_PATH];
            if (GetModuleBaseNameA(GetCurrentProcess(), mods[i], mname, MAX_PATH)) {
                char line[320];
                snprintf(line, sizeof(line), " %s=0x%08lx", mname, (unsigned long)(ULONG_PTR)mods[i]);
                write_log(line);
            }
        }
        write_log("\r\n");
        for (DWORD i = 0; i < count; i++) patch_iat_module(mods[i], target, (void *)Hook_Direct3DCreate9);
    } else {
        patch_iat_module(GetModuleHandleW(NULL), target, (void *)Hook_Direct3DCreate9);
        patch_iat_module(GetModuleHandleW(L"agerc.dll"), target, (void *)Hook_Direct3DCreate9);
    }
    write_log("kamihook install done\r\n");
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = inst;
        DisableThreadLibraryCalls(inst);
        ensure_dir();
        g_veh_handle = AddVectoredExceptionHandler(1, veh_handler);
        install_hooks();
    }
    return TRUE;
}
