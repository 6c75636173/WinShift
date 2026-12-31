// Fenêtres en verre. La fenêtre devient un peu transparente, et une fenêtre vide placée juste derrière elle floute ce qui se
// trouve dessous. Rien n'est chargé dans le logiciel, et tout revient à la normale en éteignant l'effet.
// Tout se passe dans un fil à part : le verre suit la fenêtre même quand le reste de l'appli est occupé. Inclus par appli.cpp.
#pragma once
#include <set>

struct Vitre { HWND flou = nullptr; HWINEVENTHOOK ev[4]{}; bool attend = false; RECT place{}; DWORD coin = 99; };
struct ReglagesVitre { bool on = false, lisere = false; int force = 72, coins = 0; std::set<std::wstring> exes; };
static std::map<HWND, Vitre> g_vitres;  // modifiée par le fil des vitres seulement
static SRWLOCK g_verrouVitres = SRWLOCK_INIT;
static ReglagesVitre g_rv;              // idem
static HWND g_chefVitres;
static HWINEVENTHOOK g_evDevant;
static const wchar_t kVitre[] = L"WinShiftVitre", kPropOpacite[] = L"WinShiftOpacite";
enum { EV_DETRUITE = 0x8001, EV_CACHEE = 0x8003, EV_DEPLACEE = 0x800B, EV_VOILEE = 0x8017, EV_DEVOILEE = 0x8018 };
enum { WM_VITRES = WM_APP + 1, WM_VITRE_NEUVE, WM_VITRE_PARTIE };

static bool estVitre(HWND h) {  // depuis l'interface
    AcquireSRWLockShared(&g_verrouVitres);
    bool oui = g_vitres.count(h) != 0;
    ReleaseSRWLockShared(&g_verrouVitres);
    return oui;
}

// ------------------------------------------------------- Le flou, derrière
static void suivreVitre(HWND h, Vitre& v, bool vite = false);
static LRESULT CALLBACK procVitre(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_TIMER) {  // la fenêtre a fini de s'ouvrir
        KillTimer(h, 1);
        for (auto& p : g_vitres) if (p.second.flou == h) { p.second.attend = false; suivreVitre(p.first, p.second, true); break; }
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static HWND creerFlou() {  // une fenêtre sans contenu : c'est Windows qui floute ce qui est derrière elle
    static ATOM classe;
    if (!classe) { WNDCLASSW c{}; c.lpfnWndProc = procVitre; c.hInstance = inst; c.lpszClassName = kVitre; classe = RegisterClassW(&c); }
    HWND w = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | 0x00200000 /* aucune surface à elle */, kVitre, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
    if (!w) return nullptr;
    BOOL sans = TRUE;
    DwmSetWindowAttribute(w, 3, &sans, sizeof sans);  // pas d'animation d'ouverture
    struct { int etat, options; DWORD couleur; int animation; } effet{3, 0, 0, 0};  // 3 : flou derrière la fenêtre
    struct { int quoi; void* donnees; SIZE_T taille; } demande{19, &effet, sizeof effet};
    static auto appliquer = (BOOL(WINAPI*)(HWND, void*))(void*)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetWindowCompositionAttribute");
    if (appliquer) appliquer(w, &demande);
    return w;
}
static bool fenetresAnimees() {
    ANIMATIONINFO a{sizeof a, 1};
    SystemParametersInfoW(SPI_GETANIMATION, sizeof a, &a, 0);
    return a.iMinAnimate != 0;
}
static void suivreVitre(HWND h, Vitre& v, bool vite) {  // même place, même taille, juste dessous
    DWORD voilee = 0;
    DwmGetWindowAttribute(h, 14, &voilee, sizeof voilee);  // sur un autre bureau virtuel
    if (!IsWindowVisible(h) || IsIconic(h) || voilee) { if (IsWindowVisible(v.flou)) ShowWindow(v.flou, SW_HIDE); return; }
    if (!vite && !IsWindowVisible(v.flou) && fenetresAnimees()) {  // Windows anime l'ouverture : le flou attend que la fenêtre soit en place
        if (!v.attend) { v.attend = true; SetTimer(v.flou, 1, 180, nullptr); }
        return;
    }
    RECT r;
    if (FAILED(DwmGetWindowAttribute(h, 9, &r, sizeof r))) GetWindowRect(h, &r);  // cadre visible, sans les bords invisibles
    DWORD c = IsZoomed(h) ? 1 : g_rv.coins ? valeurCoins(g_rv.coins) : 2;
    if (c != v.coin) { DwmSetWindowAttribute(v.flou, ATTR_COINS, &c, sizeof c); v.coin = c; }
    SetWindowPos(v.flou, h, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOOWNERZORDER);
    v.place = r;
}

// ------------------------------------------------------------ Les fenêtres
static bool vitreVoulue(HWND h) {
    LONG st = GetWindowLongW(h, GWL_STYLE), ex = GetWindowLongW(h, GWL_EXSTYLE);
    if (!IsWindowVisible(h) || (st & WS_CHILD) || (st & WS_CAPTION) != WS_CAPTION || (ex & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE)) || GetWindow(h, GW_OWNER)) return false;
    if ((ex & WS_EX_LAYERED) && !GetPropW(h, kPropOpacite)) return false;  // le logiciel gère lui-même sa transparence
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId()) return false;
    std::wstring exe = minuscules(nomFichier(exeDe(pid)));
    if (!g_rv.exes.count(exe)) return false;
    if (exe != L"explorer.exe") return true;
    wchar_t c[64] = L"";  // l'Explorateur dessine aussi le bureau et des morceaux de Windows : seulement ses vraies fenêtres
    GetClassNameW(h, c, 64);
    for (auto n : {L"CabinetWClass", L"ExploreWClass", L"OperationStatusWindow", L"#32770"}) if (!lstrcmpiW(c, n)) return true;
    return false;
}
static void rendreOpaque(HWND h) {
    if (!IsWindow(h)) return;
    SetLayeredWindowAttributes(h, 0, 255, LWA_ALPHA);
    if (!IsHungAppWindow(h)) SetWindowLongW(h, GWL_EXSTYLE, GetWindowLongW(h, GWL_EXSTYLE) & ~WS_EX_LAYERED);
    RemovePropW(h, kPropOpacite);
    if (!g_rv.lisere) attribut(h, ATTR_LISERE, 0xFFFFFFFF);
    RedrawWindow(h, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
}
static void retirerVitre(HWND h) {
    auto i = g_vitres.find(h);
    if (i == g_vitres.end()) return;
    Vitre v = i->second;
    AcquireSRWLockExclusive(&g_verrouVitres);
    g_vitres.erase(i);
    ReleaseSRWLockExclusive(&g_verrouVitres);
    for (auto e : v.ev) if (e) UnhookWinEvent(e);
    if (v.flou) DestroyWindow(v.flou);
    rendreOpaque(h);
}
static void CALLBACK evenementVitre(HWINEVENTHOOK, DWORD e, HWND h, LONG o, LONG c, DWORD, DWORD) {
    if (o != OBJID_WINDOW || c || !h) return;
    auto i = g_vitres.find(h);
    if (i == g_vitres.end()) return;
    if (e == EV_DETRUITE) { ShowWindow(i->second.flou, SW_HIDE); PostMessageW(g_chefVitres, WM_VITRE_PARTIE, (WPARAM)h, 0); return; }  // on débranche une fois sorti d'ici
    RECT r;
    if (e == EV_DEPLACEE && !IsIconic(h) && IsWindowVisible(i->second.flou) && SUCCEEDED(DwmGetWindowAttribute(h, 9, &r, sizeof r)) && EqualRect(&r, &i->second.place)) return;  // déjà rattrapée
    suivreVitre(h, i->second);
}
static bool rendreTransparente(HWND h) {
    SetPropW(h, kPropOpacite, (HANDLE)(INT_PTR)g_rv.force);  // d'abord : WinShiftSecours s'y fie pour tout remettre
    return SetLayeredWindowAttributes(h, 0, (BYTE)(g_rv.force * 255 / 100), LWA_ALPHA);
}
static void ajouterVitre(HWND h) {
    if (g_vitres.count(h) || IsHungAppWindow(h)) return;
    LONG ex = GetWindowLongW(h, GWL_EXSTYLE);
    SetWindowLongW(h, GWL_EXSTYLE, ex | WS_EX_LAYERED);
    if (!(GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_LAYERED)) return;  // lancé en administrateur
    Vitre v;
    if (!rendreTransparente(h) || !(v.flou = creerFlou())) { rendreOpaque(h); return; }
    DWORD pid = 0, fil = GetWindowThreadProcessId(h, &pid);
    const DWORD E[4][2] = {{EV_DETRUITE, EV_CACHEE}, {EV_DEPLACEE, EV_DEPLACEE}, {EV_VOILEE, EV_DEVOILEE}, {EVENT_SYSTEM_MINIMIZESTART, EVENT_SYSTEM_MINIMIZEEND}};
    for (int i = 0; i < 4; i++) {
        v.ev[i] = SetWinEventHook(E[i][0], E[i][1], nullptr, evenementVitre, pid, fil, WINEVENT_OUTOFCONTEXT);
        if (!v.ev[i]) v.ev[i] = SetWinEventHook(E[i][0], E[i][1], nullptr, evenementVitre, pid, 0, WINEVENT_OUTOFCONTEXT);
    }
    AcquireSRWLockExclusive(&g_verrouVitres);
    g_vitres[h] = v;
    ReleaseSRWLockExclusive(&g_verrouVitres);
    if (!g_rv.lisere) attribut(h, ATTR_LISERE, RGB(92, 96, 106));  // le fin contour clair du verre
    suivreVitre(h, g_vitres[h]);
}
static void CALLBACK evenementDevant(HWINEVENTHOOK, DWORD, HWND h, LONG o, LONG c, DWORD, DWORD) {
    if (o != OBJID_WINDOW || c || !h) return;
    auto i = g_vitres.find(h);
    if (i != g_vitres.end()) suivreVitre(h, i->second); else if (vitreVoulue(h)) ajouterVitre(h);
}
static void chercherVitres() { EnumWindows([](HWND h, LPARAM) -> BOOL { if (!g_vitres.count(h) && vitreVoulue(h)) ajouterVitre(h); return TRUE; }, 0); }

// -------------------------------------------------------------- Le fil à part
static LRESULT CALLBACK procChef(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_VITRE_NEUVE) { SetTimer(h, 1, 150, nullptr); return 0; }  // on lui laisse le temps d'apparaître
    if (m == WM_TIMER) { KillTimer(h, w); if (g_rv.on) chercherVitres(); return 0; }
    if (m == WM_VITRE_PARTIE) { if (!IsWindow((HWND)w)) retirerVitre((HWND)w); return 0; }
    if (m != WM_VITRES) return DefWindowProcW(h, m, w, l);
    std::unique_ptr<ReglagesVitre> r((ReglagesVitre*)l);
    bool force = r->force != g_rv.force;
    g_rv = std::move(*r);
    std::vector<HWND> v;
    for (auto& p : g_vitres) v.push_back(p.first);
    for (HWND f : v) {
        if (!g_rv.on || !IsWindow(f) || (IsWindowVisible(f) && !vitreVoulue(f))) { retirerVitre(f); continue; }
        suivreVitre(f, g_vitres[f]);
        if (force) rendreTransparente(f);  // sinon on garde l'opacité choisie au clavier
    }
    if (!g_rv.on) { if (g_evDevant) UnhookWinEvent(g_evDevant); g_evDevant = nullptr; return 1; }
    if (!g_evDevant) g_evDevant = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, evenementDevant, 0, 0, WINEVENT_OUTOFCONTEXT);
    chercherVitres();
    return 1;
}
static DWORD WINAPI filVitres(void* pret) {
    WNDCLASSW c{};
    c.lpfnWndProc = procChef;
    c.hInstance = inst;
    c.lpszClassName = L"WinShiftVitres";
    RegisterClassW(&c);
    g_chefVitres = CreateWindowExW(0, c.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, inst, nullptr);
    SetEvent((HANDLE)pret);
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) DispatchMessageW(&m);
    return 0;
}
static void majVitres(bool arret) {  // depuis l'interface : le fil reçoit une copie des réglages
    bool on = !arret && allume(L"fenetres.verre") && lireValeur(L"appli.pause") != L"1";
    if (!g_chefVitres) {
        if (!on) return;
        barre::lancerSecours();
        HANDLE pret = CreateEventW(nullptr, TRUE, FALSE, nullptr), f = CreateThread(nullptr, 256 * 1024, filVitres, pret, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
        if (f) { SetThreadPriority(f, THREAD_PRIORITY_ABOVE_NORMAL); WaitForSingleObject(pret, 4000); CloseHandle(f); }
        CloseHandle(pret);
        RegisterShellHookWindow(W);  // prévient des nouvelles fenêtres
        if (!g_chefVitres) return;
    }
    auto* r = new ReglagesVitre;
    r->on = on;
    r->lisere = allume(L"fenetres.lisere");
    r->force = 100 - std::clamp(_wtoi(lireValeur(L"fenetres.verreForce").c_str()), 5, 60);  // en pourcentage d'opacité
    r->coins = _wtoi(lireValeur(L"fenetres.coins").c_str());
    for (auto& c : cibles()) { std::wstring p = lireValeur(L"cible." + c.exe); if (!p.empty() && p != L"0" && p != L"m") r->exes.insert(c.exe); }  // « m » : menus seulement
    DWORD_PTR x;
    if (arret) SendMessageTimeoutW(g_chefVitres, WM_VITRES, 0, (LPARAM)r, SMTO_NORMAL, 4000, &x);  // tout doit être remis avant de partir
    else if (!PostMessageW(g_chefVitres, WM_VITRES, 0, (LPARAM)r)) delete r;
}
static void vitreNeuve() { if (g_chefVitres) PostMessageW(g_chefVitres, WM_VITRE_NEUVE, 0, 0); }
