#define WIN32_LEAN_AND_MEAN
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <stdio.h>
#include <wchar.h>

typedef HMODULE (WINAPI *LoadLibraryW_fn)(LPCWSTR);

static void log_msg(const wchar_t *msg)
{
    wchar_t tmp[MAX_PATH];
    DWORD n = GetTempPathW(MAX_PATH, tmp);
    if (n == 0 || n + 24 >= MAX_PATH) return;
    wchar_t path[MAX_PATH];
    swprintf(path, MAX_PATH, L"%s\\kamihud-launch.log", tmp);
    HANDLE f = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    char buf[1024];
    int len = WideCharToMultiByte(CP_UTF8, 0, msg, -1, buf, sizeof(buf) - 1, NULL, NULL);
    if (len > 0) {
        DWORD wr = 0;
        WriteFile(f, buf, (DWORD)(len - 1), &wr, NULL);
        WriteFile(f, "\r\n", 2, &wr, NULL);
    }
    CloseHandle(f);
}

int wmain(int argc, wchar_t **argv)
{
    wchar_t self[MAX_PATH];
    if (!GetModuleFileNameW(NULL, self, MAX_PATH)) return 1;
    wchar_t dll[MAX_PATH];
    wchar_t dir[MAX_PATH];
    wcsncpy(dir, self, MAX_PATH - 1);
    dir[MAX_PATH - 1] = 0;
    wchar_t *slash = wcsrchr(dir, L'\\');
    if (!slash) return 1;
    *slash = 0;
    swprintf(dll, MAX_PATH, L"%s\\kamihud.dll", dir);

    wchar_t exe[MAX_PATH];
    if (argc > 1) {
        wcsncpy(exe, argv[1], MAX_PATH - 1);
        exe[MAX_PATH - 1] = 0;
    } else {
        wchar_t cwd[MAX_PATH];
        DWORD n = GetCurrentDirectoryW(MAX_PATH, cwd);
        if (n == 0 || n + 10 >= MAX_PATH) return 1;
        swprintf(exe, MAX_PATH, L"%s\\age.exe", cwd);
    }
    if (GetFileAttributesW(exe) == INVALID_FILE_ATTRIBUTES) {
        log_msg(L"age.exe not found");
        return 1;
    }
    if (GetFileAttributesW(dll) == INVALID_FILE_ATTRIBUTES) {
        log_msg(L"kamihud.dll not found");
        return 1;
    }

    wchar_t cmdline[MAX_PATH + 16];
    swprintf(cmdline, MAX_PATH + 16, L"\"%s\"", exe);
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof(si));
    memset(&pi, 0, sizeof(pi));
    si.cb = sizeof(si);
    if (!CreateProcessW(NULL, cmdline, NULL, NULL, FALSE, CREATE_SUSPENDED, NULL, NULL, &si, &pi)) {
        log_msg(L"CreateProcessW failed");
        return 1;
    }

    size_t dll_bytes = (wcslen(dll) + 1) * sizeof(wchar_t);
    void *remote = VirtualAllocEx(pi.hProcess, NULL, dll_bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote) {
        log_msg(L"VirtualAllocEx failed");
        TerminateProcess(pi.hProcess, 1);
        return 1;
    }
    if (!WriteProcessMemory(pi.hProcess, remote, dll, dll_bytes, NULL)) {
        log_msg(L"WriteProcessMemory failed");
        TerminateProcess(pi.hProcess, 1);
        return 1;
    }
    HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
    LoadLibraryW_fn loadlib = k32 ? (LoadLibraryW_fn)(void *)GetProcAddress(k32, "LoadLibraryW") : NULL;
    if (!loadlib) {
        log_msg(L"LoadLibraryW address not found");
        TerminateProcess(pi.hProcess, 1);
        return 1;
    }
    HANDLE th = CreateRemoteThread(pi.hProcess, NULL, 0, (LPTHREAD_START_ROUTINE)(void *)loadlib, remote, 0, NULL);
    if (!th) {
        log_msg(L"CreateRemoteThread failed");
        TerminateProcess(pi.hProcess, 1);
        return 1;
    }
    WaitForSingleObject(th, 10000);
    DWORD mod = 0;
    GetExitCodeThread(th, &mod);
    CloseHandle(th);
    if (!mod) {
        log_msg(L"remote LoadLibrary failed");
        TerminateProcess(pi.hProcess, 1);
        return 1;
    }
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    return (int)code;
}
