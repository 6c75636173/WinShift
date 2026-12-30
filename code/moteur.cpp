// Moteur : chargé dans les logiciels choisis par l'utilisateur.
// Il suit les réglages en direct, et remet tout à l'état d'origine dès que l'appli est coupée ou quittée.
#define VL_MOTEUR
#include "effets.cpp"

static bool g_installe = false, g_enMarche = false;

static bool cibleActive() {
    wchar_t exe[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    const wchar_t* n = wcsrchr(exe, L'\\');
    return lireValeur(L"cible." + minuscules(n ? n + 1 : exe)) == L"1";
}
static void demarrer() {
    if (!g_installe) {
        if (MH_Initialize() != MH_OK || !Wh_ModInit()) return;
        g_installe = true;
    }
    g_arret = false;
    chargerReglages();
    if (!g_enMarche) MH_EnableHook(MH_ALL_HOOKS);
    g_enMarche = true;
    stylerTout(reglages());
}
static void arreter() {
    if (!g_enMarche) return;
    g_enMarche = false;
    Wh_ModBeforeUninit();
    g_menus = g_classique = false;
    MH_DisableHook(MH_ALL_HOOKS);
    // La DLL reste en mémoire, inactive : la décharger pendant qu'un menu est ouvert ferait planter le logiciel.
}
static DWORD WINAPI travail(void*) {
    HANDLE pret = CreateEventW(nullptr, TRUE, TRUE, nomEvenement(GetCurrentProcessId()).c_str());
    HKEY cle = nullptr;
    RegCreateKeyExW(HKEY_CURRENT_USER, kCle, 0, nullptr, 0, KEY_READ, nullptr, &cle, nullptr);
    HANDLE change = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!pret || !cle || !change) return 1;
    for (;;) {
        RegNotifyChangeKeyValue(cle, FALSE, REG_NOTIFY_CHANGE_LAST_SET, change, TRUE);
        DWORD pid = (DWORD)_wtoi(lireValeur(L"appli.pid").c_str());
        HANDLE appli = pid ? OpenProcess(SYNCHRONIZE, FALSE, pid) : nullptr;
        if (appli && WaitForSingleObject(appli, 0) == WAIT_TIMEOUT && cibleActive()) demarrer();
        else arreter();
        HANDLE h[] = {change, appli};
        bool fin = appli && WaitForMultipleObjects(2, h, FALSE, INFINITE) == WAIT_OBJECT_0 + 1;
        if (fin) arreter();
        if (!appli || fin) WaitForSingleObject(change, INFINITE);
        if (appli) CloseHandle(appli);
        Sleep(30);  // regroupe les réglages modifiés d'un coup
    }
}
extern "C" __declspec(dllexport) LRESULT CALLBACK VerreLiquideEntree(int code, WPARAM w, LPARAM l) {
    static std::atomic<bool> fait{false};
    if (code >= 0 && !fait.exchange(true)) {
        HMODULE m;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCWSTR)VerreLiquideEntree, &m);
        if (HANDLE t = CreateThread(nullptr, 0, travail, nullptr, 0, nullptr)) CloseHandle(t);
    }
    return CallNextHookEx(nullptr, code, w, l);
}
