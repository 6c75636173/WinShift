// WinShiftSecours.exe : attend la fin de WinShift, puis répare ce qu'un arrêt brutal aurait laissé.
// Écrit sans bibliothèque C pour tenir en quelques Ko, sur le disque comme en mémoire.
#include <windows.h>
#include <shellapi.h>

typedef HRESULT(WINAPI* Attribut)(HWND, DWORD, LPCVOID, DWORD);
static Attribut attribut;

static BOOL CALLBACK reparer(HWND h, LPARAM l) {
    HANDLE m;
    (void)l;
    if (GetPropW(h, L"WinShiftOpacite")) {
        SetWindowLongW(h, GWL_EXSTYLE, GetWindowLongW(h, GWL_EXSTYLE) & ~WS_EX_LAYERED);
        RemovePropW(h, L"WinShiftOpacite");
    }
    if (GetPropW(h, L"WinShiftDevant")) {
        SetWindowPos(h, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        RemovePropW(h, L"WinShiftDevant");
    }
    m = GetPropW(h, L"WinShift");
    if (m && attribut) {  // coins, liseré, titre, texte, matière, mode sombre : valeurs de Windows
        DWORD zero = 0, defaut = 0xFFFFFFFF, sombre = m == (HANDLE)2;
        attribut(h, 33, &zero, 4);
        attribut(h, 34, &defaut, 4);
        attribut(h, 35, &defaut, 4);
        attribut(h, 36, &defaut, 4);
        attribut(h, 38, &zero, 4);
        attribut(h, 20, &sombre, 4);
        RemovePropW(h, L"WinShift");
    }
    return TRUE;
}
void entree(void) {
    const wchar_t* c = GetCommandLineW();
    DWORD pid = 0, t;
    wchar_t v[16], z[256];
    HANDLE p;
    HMODULE d;
    int i = lstrlenW(c);
    while (i > 0 && (c[i - 1] < L'0' || c[i - 1] > L'9')) i--;
    while (i > 0 && c[i - 1] >= L'0' && c[i - 1] <= L'9') i--;
    for (; c[i] >= L'0' && c[i] <= L'9'; i++) pid = pid * 10 + (c[i] - L'0');
    p = pid ? OpenProcess(SYNCHRONIZE, FALSE, pid) : NULL;
    if (p) {
        SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
        WaitForSingleObject(p, INFINITE);
        CloseHandle(p);
    }
    t = sizeof v;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\WinShift", L"dock.etatWindows", RRF_RT_REG_SZ, NULL, v, &t) == ERROR_SUCCESS && v[0] >= L'0' && v[0] <= L'9') {
        HWND h = FindWindowW(L"Shell_TrayWnd", NULL), s = NULL;
        APPBARDATA a;
        SecureZeroMemory(&a, sizeof a);
        a.cbSize = sizeof a;
        a.hWnd = h;
        a.lParam = v[0] - L'0';
        SHAppBarMessage(ABM_SETSTATE, &a);
        if (h) ShowWindow(h, SW_SHOWNA);
        while ((s = FindWindowExW(NULL, s, L"Shell_SecondaryTrayWnd", NULL)) != NULL) ShowWindow(s, SW_SHOWNA);
        RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\WinShift", L"dock.etatWindows", REG_SZ, L"-", 4);
    }
    t = sizeof z;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\WinShift", L"dock.zones", RRF_RT_REG_SZ, NULL, z, &t) == ERROR_SUCCESS) {  // la place réservée en bas de l'écran
        for (i = 0; z[i];) {
            ULONG_PTR n = 0;
            APPBARDATA a;
            while (z[i] && (z[i] < L'0' || z[i] > L'9')) i++;
            while (z[i] >= L'0' && z[i] <= L'9') n = n * 10 + (z[i++] - L'0');
            if (!n || IsWindow((HWND)n)) continue;
            SecureZeroMemory(&a, sizeof a);
            a.cbSize = sizeof a;
            a.hWnd = (HWND)n;
            SHAppBarMessage(ABM_REMOVE, &a);
        }
    }
    d = LoadLibraryW(L"dwmapi.dll");
    if (d) attribut = (Attribut)(void*)GetProcAddress(d, "DwmSetWindowAttribute");
    EnumWindows(reparer, 0);
    ExitProcess(0);
}
