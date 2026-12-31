// Luminosité : écran du portable par WMI, écrans externes par le câble (DDC/CI). Inclus par systeme.cpp.
#include <wbemidl.h>
#include <physicalmonitorenumerationapi.h>
#include <highlevelmonitorconfigurationapi.h>
#define WM_LUMIERE (WM_APP + 12)

struct Texte {  // BSTR libéré tout seul
    BSTR s;
    Texte(const wchar_t* t) : s(SysAllocString(t)) {}
    ~Texte() { SysFreeString(s); }
};
static Com<IWbemServices> wmi() {
    Com<IWbemLocator> l;
    Com<IWbemServices> s;
    if (SUCCEEDED(CoCreateInstance(__uuidof(WbemLocator), nullptr, CLSCTX_INPROC_SERVER, IIDP(l))) && SUCCEEDED(l->ConnectServer(Texte(L"ROOT\\WMI").s, nullptr, nullptr, nullptr, 0x80, nullptr, nullptr, &s)))
        CoSetProxyBlanket(s, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr, RPC_C_AUTHN_LEVEL_CALL, RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);
    return s;
}
static Com<IWbemClassObject> premier(IWbemServices* s, const wchar_t* q) {
    Com<IEnumWbemClassObject> e;
    Com<IWbemClassObject> o;
    ULONG n = 0;
    if (SUCCEEDED(s->ExecQuery(Texte(L"WQL").s, Texte(q).s, WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr, &e))) {
        CoSetProxyBlanket(e, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr, RPC_C_AUTHN_LEVEL_CALL, RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);
        e->Next(1500, 1, &o, &n);
    }
    return o;
}
static int lumierePortable(IWbemServices* s, int voulu) {  // voulu = -1 : lire. Renvoie -1 si l'écran ne le permet pas
    if (!s) return -1;
    VARIANT v;
    VariantInit(&v);
    if (voulu < 0) {
        auto o = premier(s, L"SELECT CurrentBrightness FROM WmiMonitorBrightness WHERE Active=TRUE");
        int r = o.p && SUCCEEDED(o->Get(L"CurrentBrightness", 0, &v, nullptr, nullptr)) && v.vt == VT_UI1 ? v.bVal : -1;
        VariantClear(&v);
        return r;
    }
    auto o = premier(s, L"SELECT * FROM WmiMonitorBrightnessMethods WHERE Active=TRUE");
    Com<IWbemClassObject> c, def, in;
    int r = -1;
    if (o.p && SUCCEEDED(o->Get(L"__PATH", 0, &v, nullptr, nullptr)) && v.vt == VT_BSTR && SUCCEEDED(s->GetObject(Texte(L"WmiMonitorBrightnessMethods").s, 0, nullptr, &c, nullptr)) &&
        SUCCEEDED(c->GetMethod(L"WmiSetBrightness", 0, &def, nullptr)) && SUCCEEDED(def->SpawnInstance(0, &in))) {
        VARIANT t, b;
        t.vt = VT_I4; t.lVal = 0;
        b.vt = VT_UI1; b.bVal = (BYTE)voulu;
        in->Put(L"Timeout", 0, &t, CIM_UINT32);
        in->Put(L"Brightness", 0, &b, 0);
        if (SUCCEEDED(s->ExecMethod(v.bstrVal, Texte(L"WmiSetBrightness").s, 0, nullptr, in, nullptr, nullptr))) r = voulu;
    }
    VariantClear(&v);
    return r;
}
static int lumiereExterne(HMONITOR m, int voulu) {
    DWORD n = 0;
    int r = -1;
    if (!GetNumberOfPhysicalMonitorsFromHMONITOR(m, &n) || !n) return -1;
    std::vector<PHYSICAL_MONITOR> p(n);
    if (!GetPhysicalMonitorsFromHMONITOR(m, n, p.data())) return -1;
    for (auto& e : p) {
        DWORD a = 0, c = 0, b = 0;
        if (GetMonitorBrightness(e.hPhysicalMonitor, &a, &c, &b) && b > a) {
            if (voulu >= 0) { SetMonitorBrightness(e.hPhysicalMonitor, a + (b - a) * voulu / 100); r = voulu; }
            else if (r < 0) r = (int)((c - a) * 100 / (b - a));
        }
    }
    DestroyPhysicalMonitors(n, p.data());
    return r;
}
// Un fil à part, seulement tant que le centre de contrôle est ouvert : certains écrans mettent du temps à répondre.
static std::atomic<int> g_lumiere{-1}, g_lumiereVoulue{-1};
enum { L_AUCUN, L_ACTIF, L_ARRET };
static std::atomic<int> g_etatLumiere{L_AUCUN};
static HANDLE g_evLumiere;
struct DemandeLumiere { HMONITOR m; HWND h; };
static DWORD WINAPI filLumiere(void* d) {
    DemandeLumiere q = *(DemandeLumiere*)d;
    delete (DemandeLumiere*)d;
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) { g_etatLumiere = L_AUCUN; return 1; }
    {
        auto s = wmi();
        int v = lumierePortable(s, -1);
        bool portable = v >= 0;
        if (!portable) v = lumiereExterne(q.m, -1);
        g_lumiere = v;
        PostMessageW(q.h, WM_LUMIERE, 0, 0);
        for (;;) {
            if (v < 0) { g_etatLumiere = L_AUCUN; break; }
            int n = g_lumiereVoulue.exchange(-1);  // avant l'arrêt, pour ne pas perdre le dernier réglage
            if (n >= 0) { if (portable) lumierePortable(s, n); else lumiereExterne(q.m, n); continue; }
            int fin = L_ARRET;  // en une seule opération : une réouverture au même moment garde ce fil ou en crée un autre
            if (g_etatLumiere.compare_exchange_strong(fin, L_AUCUN)) break;
            WaitForSingleObject(g_evLumiere, INFINITE);
        }
    }
    CoUninitialize();
    return 0;
}
static void suivreLumiere(bool oui, HMONITOR m, HWND h) {
    if (!g_evLumiere) g_evLumiere = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    int e = oui ? L_ARRET : L_ACTIF;
    if (g_etatLumiere.compare_exchange_strong(e, oui ? L_ACTIF : L_ARRET)) { SetEvent(g_evLumiere); return; }
    if (!oui || e == L_ACTIF) return;
    g_etatLumiere = L_ACTIF;
    HANDLE f = CreateThread(nullptr, 256 * 1024, filLumiere, new DemandeLumiere{m, h}, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    if (f) CloseHandle(f); else g_etatLumiere = L_AUCUN;
}
static void reglerLumiere(float f) { g_lumiere = std::clamp((int)(f * 100 + .5f), 1, 100); g_lumiereVoulue = g_lumiere.load(); SetEvent(g_evLumiere); }  // jamais 0 : l'écran resterait noir
