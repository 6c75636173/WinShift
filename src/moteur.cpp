// Moteur : chargé dans les logiciels choisis par l'utilisateur.
// Il suit les réglages en direct, et remet tout à l'état d'origine dès que l'appli est coupée ou quittée.
#define VL_MOTEUR
#include "effets.cpp"

static bool g_installe = false, g_fenetres = false;

static bool cibleActive() {
    wchar_t exe[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    const wchar_t* n = wcsrchr(exe, L'\\');
    std::wstring p = lireValeur(L"cible." + minuscules(n ? n + 1 : exe));
    g_porteeMenus = p != L"f";
    g_porteeFenetres = p != L"m";
    return p == L"1" || p == L"m" || p == L"f";
}
// On ne branche que les fonctions utiles aux effets allumés : le reste du logiciel n'est pas touché.
static void brancher(bool menus, bool classique, bool fenetres) {
    auto un = [](void* f, bool on) { if (f) on ? MH_QueueEnableHook(f) : MH_QueueDisableHook(f); };
    un((void*)TrackPopupMenu, menus);
    un((void*)TrackPopupMenuEx, menus);
    un((void*)EndMenu, menus);
    un((void*)CreateWindowExW, fenetres);
    un((void*)DwmSetWindowAttribute, fenetres);
    if (g_explorateur) {
        un((void*)SystemParametersInfoW, menus);
        HMODULE sh = GetModuleHandleW(L"shcore.dll");
        un(sh ? (void*)GetProcAddress(sh, "IUnknown_QueryService") : nullptr, classique);
    }
    MH_ApplyQueued();
}
static void demarrer() {
    if (!g_installe) {
        if (MH_Initialize() != MH_OK || !Wh_ModInit()) return;
        g_installe = true;
    }
    g_arret = false;
    chargerReglages();
    Reglages r = reglages();
    brancher(r.menus, r.classique, r.fenetres);
    if (r.fenetres || g_fenetres) stylerTout(r);
    g_fenetres = r.fenetres;
}
static void arreter() {
    if (!g_installe || g_arret) return;
    Wh_ModBeforeUninit();
    g_menus = g_classique = g_fenetres = false;
    brancher(false, false, false);
    // La DLL reste en mémoire, inactive : la décharger pendant qu'un menu est ouvert ferait planter le logiciel.
}
static DWORD WINAPI travail(void*) {
    CreateEventW(nullptr, TRUE, TRUE, nomVersion(GetCurrentProcessId()).c_str());
    HANDLE pret = CreateEventW(nullptr, TRUE, TRUE, nomEvenement(GetCurrentProcessId()).c_str());
    HKEY cle = nullptr;
    RegCreateKeyExW(HKEY_CURRENT_USER, kCle, 0, nullptr, 0, KEY_READ, nullptr, &cle, nullptr);
    HANDLE change = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!pret || !cle || !change) return 1;
    for (;;) {
        RegNotifyChangeKeyValue(cle, FALSE, REG_NOTIFY_CHANGE_LAST_SET, change, TRUE);
        DWORD pid = (DWORD)_wtoi(lireValeur(L"appli.pid").c_str());
        HANDLE appli = pid ? OpenProcess(SYNCHRONIZE, FALSE, pid) : nullptr;
        if (appli && WaitForSingleObject(appli, 0) == WAIT_TIMEOUT && lireValeur(L"appli.pause") != L"1" && cibleActive()) demarrer();
        else arreter();
        HANDLE h[] = {change, appli};
        bool fin = appli && WaitForMultipleObjects(2, h, FALSE, INFINITE) == WAIT_OBJECT_0 + 1;
        if (fin) arreter();
        if (!appli || fin) WaitForSingleObject(change, INFINITE);
        if (appli) CloseHandle(appli);
        Sleep(30);  // regroupe les réglages modifiés d'un coup
    }
}
extern "C" __declspec(dllexport) LRESULT CALLBACK WinShiftEntree(int code, WPARAM w, LPARAM l) {
    static std::atomic<bool> fait{false};
    if (code >= 0 && !fait.exchange(true)) {
        HMODULE m;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCWSTR)WinShiftEntree, &m);
        if (HANDLE t = CreateThread(nullptr, 64 * 1024, travail, nullptr, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr)) CloseHandle(t);
    }
    return CallNextHookEx(nullptr, code, w, l);
}
