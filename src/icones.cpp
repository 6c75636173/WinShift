// Icônes près de l'horloge. Inclus par barre.cpp.
// Les logiciels envoient leurs icônes à la première fenêtre « Shell_TrayWnd » trouvée. Une fenêtre invisible du même nom
// les reçoit donc d'abord, en garde une copie, puis transmet tout à la barre de Windows, qui continue de fonctionner.
#pragma pack(push, 4)
struct DonneesIcone {  // format 32 bits, quel que soit le logiciel
    DWORD signature, message, cbSize, hWnd, uID, uFlags, uCallbackMessage, hIcon;
    WCHAR szTip[128];
    DWORD dwState, dwStateMask;
    WCHAR szInfo[256];
    DWORD uVersion;
    WCHAR szInfoTitle[64];
    DWORD dwInfoFlags;
    GUID guidItem;
    DWORD hBalloonIcon;
};
struct DemandePlace { DWORD signature, message, cbSize, vide, hWnd, uID; GUID guidItem; };  // « où est mon icône ? »
struct DemandeBord {  // place réservée au bord de l'écran, format commun à tous les logiciels
    DWORD cbSize, hWnd, uCallbackMessage, uEdge;
    RECT rc;
    LONGLONG lParam;
    DWORD message, vide;
    LONGLONG partage;  // mémoire partagée qui recevra la réponse
    DWORD processus, vide2;
};
#pragma pack(pop)

struct Icone { HWND h; UINT id, msg = 0, version = 0; bool aGuid = false, cachee = false; GUID g{}; std::wstring nom, appli; HICON ic = nullptr; Image brute, im; POINT vu{-1, -1}; };
static std::vector<Icone> icones;
static HWND g_faux, g_fauxNotif;
static bool g_iconesPlace = false;  // il faut refaire la mise en page, pas seulement redessiner
static ULONGLONG g_annonce = 0;  // dernier « TaskbarCreated » envoyé par nous

static HWND vraieBarre() {  // celle de l'Explorateur, jamais la nôtre
    for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, L"Shell_TrayWnd", nullptr));) {
        DWORD p = 0;
        GetWindowThreadProcessId(h, &p);
        if (p != GetCurrentProcessId()) return h;
    }
    return nullptr;
}
static bool iconeWindows(const GUID& g) { return (g.Data1 & 0xFFFFFFF0) == 0x7820AE70; }  // volume, réseau, batterie : déjà dans la barre
static void enleverIcone(size_t i) { if (icones[i].ic) DestroyIcon(icones[i].ic); icones.erase(icones.begin() + i); }
static bool nettoyerIcones() {  // logiciels fermés sans retirer leur icône
    size_t n = icones.size();
    for (size_t i = n; i-- > 0;) if (!IsWindow(icones[i].h)) enleverIcone(i);
    return n != icones.size();
}
enum { RIEN = 0, CONNUE = 1, IMAGE = 2, PLACE = 4 };  // PLACE : une icône apparaît, disparaît ou change de nom
static int recevoirIcone(const DonneesIcone& d, bool connueDeWindows = false) {
    const DWORD base = 6 * 4;  // jusqu'à hIcon inclus
    if (d.signature != 0x34753423 || d.cbSize < base) return RIEN;
    HWND h = (HWND)(ULONG_PTR)d.hWnd;
    bool complet = d.cbSize >= base + 256 + 8 + 512 + 4 + 128 + 4;
    bool aGuid = complet && d.cbSize >= base + 256 + 8 + 512 + 4 + 128 + 4 + 16 && (d.uFlags & NIF_GUID);
    if (aGuid && iconeWindows(d.guidItem)) return RIEN;
    size_t i = 0;
    while (i < icones.size() && !(aGuid && icones[i].aGuid ? IsEqualGUID(icones[i].g, d.guidItem) : icones[i].h == h && icones[i].id == d.uID)) i++;
    bool la = i < icones.size();
    if (d.message == NIM_DELETE) { if (la) enleverIcone(i); return la ? CONNUE | PLACE : RIEN; }
    if (d.message == NIM_SETVERSION) { if (la) icones[i].version = d.uVersion; return la ? CONNUE : RIEN; }
    if (d.message != NIM_ADD && d.message != NIM_MODIFY) return RIEN;
    if (!la) {
        if ((d.message == NIM_MODIFY && !(connueDeWindows && (d.uFlags & 3) == 3)) || !IsWindow(h) || icones.size() >= 64) return RIEN;
        icones.push_back({});
        icones[i].h = h;
        icones[i].id = d.uID;
        icones[i].aGuid = aGuid;
        if (aGuid) icones[i].g = d.guidItem;
    }
    Icone& k = icones[i];
    int change = la ? CONNUE : CONNUE | PLACE;
    if (d.uFlags & NIF_MESSAGE) k.msg = d.uCallbackMessage;
    if ((d.uFlags & NIF_TIP) && d.cbSize >= base + 128) {
        size_t max = complet ? 128 : 64;
        std::wstring t(d.szTip, wcsnlen(d.szTip, max));
        for (auto& c : t) if (c == L'\n' || c == L'\r') c = L' ';
        if (t != k.nom) change |= IMAGE;
        k.nom = t;
    }
    if (d.uFlags & NIF_ICON) {
        if (HICON n = CopyIcon((HICON)(ULONG_PTR)d.hIcon)) {
            bool avant = k.ic != nullptr;
            if (k.ic) DestroyIcon(k.ic);
            k.ic = n;
            Image b = imageDepuisIcone(n, 32);  // certains logiciels renvoient la même image chaque seconde
            if (b.p != k.brute.p) { k.brute = std::move(b); k.im = Image(); change |= avant ? IMAGE : PLACE; }
        }
    }
    if (complet && (d.uFlags & NIF_STATE) && (d.dwStateMask & NIS_HIDDEN)) { bool c = (d.dwState & NIS_HIDDEN) != 0; if (c != k.cachee) change |= PLACE; k.cachee = c; }
    return change;
}
static std::vector<int> iconesVisibles() {
    std::vector<int> r;
    for (size_t i = 0; i < icones.size(); i++) if (!icones[i].cachee && icones[i].ic) r.push_back((int)i);
    return r;
}
static void clicIcone(size_t i, UINT m) {  // le logiciel reçoit exactement ce que la barre de Windows lui enverrait
    if (i >= icones.size() || !icones[i].msg) return;
    Icone& k = icones[i];
    if (!IsWindow(k.h)) return;
    DWORD pid = 0;
    GetWindowThreadProcessId(k.h, &pid);
    AllowSetForegroundWindow(pid);
    POINT p;
    GetCursorPos(&p);
    k.vu = p;
    auto envoyer = [&](UINT n) {
        if (k.version >= 4) SendNotifyMessageW(k.h, k.msg, MAKEWPARAM(p.x, p.y), MAKELPARAM(n, k.id));
        else SendNotifyMessageW(k.h, k.msg, k.id, n);
    };
    if (m == WM_LBUTTONUP) { envoyer(WM_LBUTTONDOWN); envoyer(WM_LBUTTONUP); if (k.version >= 3) envoyer(NIN_SELECT); }
    else if (m == WM_RBUTTONUP) { envoyer(WM_RBUTTONDOWN); envoyer(WM_RBUTTONUP); if (k.version >= 3) envoyer(WM_CONTEXTMENU); }
    else if (m == WM_MBUTTONUP) { envoyer(WM_MBUTTONDOWN); envoyer(WM_MBUTTONUP); }
    else envoyer(m);
}
// La vraie barre reçoit la même chose, dans le même ordre, mais depuis le fil de travail : le dessin ne l'attend jamais.
static void transmettrePlusTard(HWND v, WPARAM w, const COPYDATASTRUCT& c) {
    auto o = std::make_shared<std::vector<BYTE>>((const BYTE*)c.lpData, (const BYTE*)c.lpData + c.cbData);
    DonneesIcone* d = (DonneesIcone*)o->data();
    HICON i = nullptr;
    if ((d->uFlags & NIF_ICON) && (i = CopyIcon((HICON)(ULONG_PTR)d->hIcon))) d->hIcon = (DWORD)(ULONG_PTR)i;  // le logiciel peut détruire la sienne dès notre réponse
    enFond([v, w, o, i] {
        COPYDATASTRUCT c{1, (DWORD)o->size(), o->data()};
        DWORD_PTR r;
        SendMessageTimeoutW(v, WM_COPYDATA, w, (LPARAM)&c, SMTO_ABORTIFHUNG, 3000, &r);
        if (i) DestroyIcon(i);
    });
}
// Windows répond aux demandes de place dans une mémoire partagée au nom de la barre visée, donc de WinShift ici.
// L'Explorateur ne saurait pas l'ouvrir : on lui en prête une à son nom, puis on recopie sa réponse.
static LRESULT transmettreBord(HWND v, WPARAM w, const COPYDATASTRUCT& c) {
    using Allouer = HANDLE(WINAPI*)(const void*, DWORD, DWORD);
    using Ouvrir = void*(WINAPI*)(HANDLE, DWORD);
    using Fermer = BOOL(WINAPI*)(void*);
    using Rendre = BOOL(WINAPI*)(HANDLE, DWORD);
    static HMODULE m = GetModuleHandleW(L"shlwapi.dll");
    static Allouer allouer = (Allouer)(void*)GetProcAddress(m, "SHAllocShared");
    static Ouvrir ouvrir = (Ouvrir)(void*)GetProcAddress(m, "SHLockShared");
    static Fermer fermer = (Fermer)(void*)GetProcAddress(m, "SHUnlockShared");
    static Rendre rendre = (Rendre)(void*)GetProcAddress(m, "SHFreeShared");
    DemandeBord d = *(const DemandeBord*)c.lpData;
    DWORD eux = 0, nous = GetCurrentProcessId(), taille = offsetof(DemandeBord, message);
    GetWindowThreadProcessId(v, &eux);
    HANDLE pret = nullptr;
    void* reponse = d.partage && allouer && ouvrir && fermer && rendre ? ouvrir((HANDLE)(LONG_PTR)d.partage, d.processus ? d.processus : nous) : nullptr;
    if (reponse) pret = allouer(reponse, taille, eux);
    if (pret) { d.partage = (LONG_PTR)pret; d.processus = eux; }
    COPYDATASTRUCT k{0, sizeof d, &d};
    DWORD_PTR r = 0;
    SendMessageTimeoutW(v, WM_COPYDATA, w, (LPARAM)&k, SMTO_ABORTIFHUNG, 1000, &r);
    if (pret) {
        if (void* q = ouvrir(pret, eux)) { memcpy(reponse, q, taille); fermer(q); }
        rendre(pret, eux);
    }
    if (reponse) fermer(reponse);
    return (LRESULT)r;
}
static LRESULT CALLBACK procFaux(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_CLOSE) return 0;  // aucun autre logiciel ne doit la fermer
    if (m == WM_COPYDATA || m == WM_COMMAND || (m >= WM_USER && m < 0xC000)) {
        HWND v = vraieBarre();
        const COPYDATASTRUCT* c = m == WM_COPYDATA ? (const COPYDATASTRUCT*)l : nullptr;
        if (c && c->dwData == 0 && c->cbData == sizeof(DemandeBord) && c->lpData && v) return transmettreBord(v, w, *c);
        if (c && c->dwData == 1 && c->lpData && c->cbData >= 8 + 6 * 4) {
            DonneesIcone d{};
            memcpy(&d, c->lpData, std::min<size_t>(sizeof d, c->cbData));
            d.szTip[127] = 0;
            d.cbSize = std::min(d.cbSize, c->cbData - 8);  // ne jamais croire une taille plus grande que ce qui est reçu
            int e = recevoirIcone(d);
            if ((e & CONNUE) && v) transmettrePlusTard(v, w, *c);
            DWORD_PTR r = TRUE;
            if (!(e & CONNUE)) {  // inconnue ici : c'est la vraie barre qui décide
                r = 0;
                if (v) SendMessageTimeoutW(v, m, w, l, SMTO_ABORTIFHUNG, 1000, &r);
                if (r) e = recevoirIcone(d, true);
            }
            if (e & PLACE) g_iconesPlace = true;
            if (e & (PLACE | IMAGE)) SetTimer(g_principale, 7, 40, nullptr);
            return (LRESULT)r;
        }
        if (c && c->dwData == 3 && c->lpData && c->cbData >= sizeof(DemandePlace)) {  // le logiciel veut ouvrir sa fenêtre près de son icône
            const DemandePlace& q = *(const DemandePlace*)c->lpData;
            for (auto& k : icones) if (k.h == (HWND)(ULONG_PTR)q.hWnd && k.id == q.uID && k.vu.x != -1) {
                if (q.message == 1) return MAKELRESULT(k.vu.x - 12, k.vu.y - 12);
                if (q.message == 2) return MAKELRESULT(24, 24);
            }
        }
        DWORD_PTR r = 0;
        if (v) SendMessageTimeoutW(v, m, w, l, SMTO_ABORTIFHUNG, 1000, &r);
        return (LRESULT)r;
    }
    return DefWindowProcW(h, m, w, l);
}
static void ecouterIcones(bool oui) {
    if (oui == (g_faux != nullptr)) return;
    static ATOM a;
    if (!a) {
        WNDCLASSW c{};
        c.lpfnWndProc = procFaux;
        c.hInstance = inst;
        c.lpszClassName = L"Shell_TrayWnd";
        a = RegisterClassW(&c);
        c.lpfnWndProc = DefWindowProcW;
        c.lpszClassName = L"TrayNotifyWnd";
        RegisterClassW(&c);
    }
    if (oui) {
        g_faux = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"Shell_TrayWnd", L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, inst, nullptr);
        g_fauxNotif = CreateWindowExW(0, L"TrayNotifyWnd", L"", WS_CHILD, 0, 0, 1, 1, g_faux, nullptr, inst, nullptr);
        ChangeWindowMessageFilterEx(g_faux, WM_COPYDATA, MSGFLT_ALLOW, nullptr);
    } else {
        DestroyWindow(g_faux);
        g_faux = g_fauxNotif = nullptr;
        while (!icones.empty()) enleverIcone(icones.size() - 1);
        icones = {};
        return;
    }
    // Les logiciels déjà ouverts renvoient leur icône quand on annonce une nouvelle barre
    g_annonce = GetTickCount64();
    SendNotifyMessageW(HWND_BROADCAST, RegisterWindowMessageW(L"TaskbarCreated"), 0, 0);
}
static void garderIconesDevant() {  // rester la première fenêtre de ce nom
    if (g_faux && FindWindowW(L"Shell_TrayWnd", nullptr) != g_faux) SetWindowPos(g_faux, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}
