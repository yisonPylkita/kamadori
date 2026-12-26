#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <objbase.h>
#include <stdio.h>

int wmain(int argc, wchar_t **argv)
{
    if (argc < 4) return 2;
    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    IShellLinkW *sl = NULL;
    IPersistFile *pf = NULL;
    hr = CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&sl);
    if (FAILED(hr) || !sl) return 3;
    IShellLinkW_SetPath(sl, argv[1]);
    IShellLinkW_SetWorkingDirectory(sl, argv[2]);
    if (argc > 4) IShellLinkW_SetDescription(sl, argv[4]);
    IShellLinkW_SetIconLocation(sl, argc > 5 ? argv[5] : argv[1], 0);
    IShellLinkW_SetShowCmd(sl, SW_SHOWNORMAL);
    hr = IShellLinkW_QueryInterface(sl, &IID_IPersistFile, (void **)&pf);
    if (SUCCEEDED(hr) && pf) {
        hr = IPersistFile_Save(pf, argv[3], TRUE);
        IPersistFile_Release(pf);
    }
    IShellLinkW_Release(sl);
    CoUninitialize();
    wprintf(L"save hr=0x%08lx path=%ls\n", (unsigned long)hr, argv[3]);
    return SUCCEEDED(hr) ? 0 : 4;
}
