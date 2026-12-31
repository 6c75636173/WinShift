// Barre des tâches de WinShift. Tout se passe dans l'appli : aucun autre programme n'est modifié.
#include "systeme.cpp"
#include <powrprof.h>
#include <wininet.h>

#define WM_ZONE (WM_APP + 11)   // messages de la zone réservée
namespace barre {
static const COLORREF BLANC = RGB(255, 255, 255);

// ----------------------------------------------------------- Applis et fenêtres
struct App {
    std::wstring nom, exe, aumid, cible;
    bool epingle = false, alerte = false;
    std::vector<HWND> fen;
    Image nette, grande;  // taille au repos, taille au zoom
    float saut = 0;
    std::wstring famille;       // programme sans numéro de version, pour reconnaître ses fenêtres
    int cle = 0, voulue = 0;    // identité stable ; taille d'icône demandée au fil de travail
    bool part = false, sansIcone = false;
    Ressort place, glisse;      // 0..1 : place prise dans la barre ; décalage pendant un rangement
    float vue = 0;              // apparition de l'icône
};
static int g_cle = 0;
struct Ident { std::wstring exe, aumid, famille; };
static std::vector<App> apps;
static std::map<HWND, Ident> identites;
static HWND g_principale = nullptr, g_avant = nullptr;  // fenêtre au premier plan

static bool g_eco = false;  // sur batterie : pas de fond en direct, ni zoom, ni rebond
static bool actifB(const wchar_t* n) { return allume(n) && !(g_eco && (!wcscmp(n, L"dock.direct") || !wcscmp(n, L"dock.rebond"))); }
static int val(const wchar_t* n) { return _wtoi(lireValeur(n).c_str()); }
static int zoomR() { return g_eco ? 0 : val(L"dock.zoom"); }

// Le même logiciel peut porter plusieurs noms : dossier de version qui change, lanceur et fenêtre dans deux programmes...
static std::wstring familleDe(const std::wstring& exe) {
    static const struct { const wchar_t *programme, *famille; } MEMES[] = {{L"steamwebhelper.exe", L"steam.exe"}, {L"eadesktop.exe", L"ea"}, {L"ealauncher.exe", L"ea"}, {L"upc.exe", L"ubisoft"}, {L"ubisoftconnect.exe", L"ubisoft"},
        {L"riotclientux.exe", L"riot"}, {L"riotclientuxrender.exe", L"riot"}, {L"riotclientservices.exe", L"riot"}, {L"riot client.exe", L"riot"}, {L"battle.net launcher.exe", L"battle.net.exe"}};
    std::wstring e = minuscules(exe), nom = nomFichier(e), r;
    for (auto& m : MEMES) if (nom == m.programme) nom = m.famille;
    if (nom == L"steam.exe" || nom == L"battle.net.exe" || nom.find(L'.') == std::wstring::npos) return nom;
    for (size_t i = 0, j; i < e.size(); i = j + 1) {
        j = std::min(e.find(L'\\', i), e.size());
        std::wstring d = e.substr(i, j - i), n = d.rfind(L"app-", 0) == 0 ? d.substr(4) : d;
        bool version = j < e.size() && n.find(L'.') != std::wstring::npos && n.find_first_not_of(L"0123456789.") == std::wstring::npos;
        if (!version) r += (r.empty() ? L"" : L"\\") + d;
    }
    return r;
}

static bool visible(HWND h) {
    if (!IsWindowVisible(h) || GetWindowTextLengthW(h) == 0) return false;
    LONG ex = GetWindowLongW(h, GWL_EXSTYLE);
    if ((ex & WS_EX_TOOLWINDOW) || ((ex & WS_EX_NOACTIVATE) && !(ex & WS_EX_APPWINDOW)) || (GetWindow(h, GW_OWNER) && !(ex & WS_EX_APPWINDOW))) return false;
    DWORD c = 0;  // fenêtres d'un autre bureau virtuel, applis du Store en veille
    if (SUCCEEDED(DwmGetWindowAttribute(h, 14, &c, sizeof c)) && c) return false;
    wchar_t k[64] = L"";
    GetClassNameW(h, k, 64);
    return lstrcmpW(k, L"Progman") && lstrcmpW(k, L"Shell_TrayWnd");
}
static Ident identifier(HWND h) {
    auto it = identites.find(h);
    if (it != identites.end()) return it->second;
    Ident d;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    d.exe = exeDe(pid);
    Com<IPropertyStore> s;
    PROPVARIANT v;
    PropVariantInit(&v);
    if (SUCCEEDED(SHGetPropertyStoreForWindow(h, IIDP(s))) && s.p && SUCCEEDED(s->GetValue(kAumid, &v)) && v.vt == VT_LPWSTR && v.pwszVal) d.aumid = v.pwszVal;
    PropVariantClear(&v);
    if (d.aumid.empty() && minuscules(nomFichier(d.exe)) == L"explorer.exe") d.aumid = L"Microsoft.Windows.Explorer";
    d.famille = familleDe(d.exe);
    return identites[h] = d;
}
static bool pareil(const App& a, const Ident& d) {
    if (!a.aumid.empty() && !d.aumid.empty()) return !lstrcmpiW(a.aumid.c_str(), d.aumid.c_str());
    return !a.famille.empty() && a.famille == d.famille;
}
static void sauverEpingles() {
    std::wstring s;
    for (auto& a : apps) if (a.epingle && !a.part) s += (s.empty() ? L"" : L"|") + a.nom + L"\t" + a.cible + L"\t" + a.exe + L"\t" + a.aumid;
    ecrireValeur(L"dock.epingles", s.empty() ? L"-" : s);
}
static bool lireRaccourci(const std::wstring& lnk, App& a) {
    Com<IShellLinkW> l;
    Com<IPersistFile> f;
    Com<IPropertyStore> s;
    wchar_t b[MAX_PATH] = L"";
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IIDP(l))) || FAILED(l->QueryInterface(IIDP(f))) || FAILED(f->Load(lnk.c_str(), STGM_READ))) return false;
    if (SUCCEEDED(l->GetPath(b, MAX_PATH, nullptr, 0))) { wchar_t e[MAX_PATH] = L""; ExpandEnvironmentStringsW(b, e, MAX_PATH); a.exe = e; }
    PROPVARIANT v;
    PropVariantInit(&v);
    if (SUCCEEDED(l->QueryInterface(IIDP(s))) && SUCCEEDED(s->GetValue(kAumid, &v)) && v.vt == VT_LPWSTR && v.pwszVal) a.aumid = v.pwszVal;
    PropVariantClear(&v);
    a.cible = lnk;
    a.nom = nomFichier(lnk);
    a.nom = a.nom.substr(0, a.nom.rfind(L'.'));
    a.famille = familleDe(a.exe);
    if (minuscules(nomFichier(a.exe)) == L"update.exe") {  // Discord et d'autres passent par « Update.exe --processStart Discord.exe »
        wchar_t g[1024] = L"";
        l->GetArguments(g, 1024);
        std::wstring p = g;
        size_t i = minuscules(p).find(L"--processstart");
        if (i != std::wstring::npos) {
            i = p.find_first_not_of(L"= \"", i + 14);
            p = i == std::wstring::npos ? L"" : p.substr(i, p.find_first_of(L" \"", i) - i);
            if (!p.empty()) a.famille = familleDe(a.exe.substr(0, a.exe.rfind(L'\\') + 1) + p);
        }
    }
    return true;
}
static void chargerEpingles() {
    apps.clear();
    std::wstring s = lireValeur(L"dock.epingles");
    if (!s.empty()) {
        for (auto& l : decouperListe(s)) {
            std::vector<std::wstring> c(1);
            for (wchar_t k : l) if (k == L'\t') c.emplace_back(); else c.back() += k;
            if (c.size() < 4) continue;
            App a;
            a.nom = c[0]; a.cible = c[1]; a.exe = c[2]; a.aumid = c[3]; a.epingle = true;
            App lu;
            a.famille = minuscules(nomFichier(a.exe)) == L"update.exe" && lireRaccourci(a.cible, lu) ? lu.famille : familleDe(a.exe);
            apps.push_back(a);
        }
        return;
    }
    // Premier lancement : on reprend les épinglés de la barre de Windows
    PWSTR p = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &p))) {
        std::wstring d = std::wstring(p) + L"\\Microsoft\\Internet Explorer\\Quick Launch\\User Pinned\\TaskBar\\";
        CoTaskMemFree(p);
        WIN32_FIND_DATAW f;
        HANDLE h = FindFirstFileW((d + L"*.lnk").c_str(), &f);
        if (h != INVALID_HANDLE_VALUE) {
            do { App a; a.epingle = true; if (lireRaccourci(d + f.cFileName, a)) apps.push_back(a); } while (FindNextFileW(h, &f));
            FindClose(h);
        }
    }
    bool expl = false;
    for (auto& a : apps) if (a.exe.empty() ? a.aumid == L"Microsoft.Windows.Explorer" : minuscules(nomFichier(a.exe)) == L"explorer.exe") { expl = true; a.aumid = L"Microsoft.Windows.Explorer"; }
    if (!expl) {
        wchar_t w[MAX_PATH];
        GetWindowsDirectoryW(w, MAX_PATH);
        App a;
        a.nom = tr(L"Explorateur"); a.exe = a.cible = std::wstring(w) + L"\\explorer.exe"; a.aumid = L"Microsoft.Windows.Explorer"; a.epingle = true;
        apps.insert(apps.begin(), a);
    }
    sauverEpingles();
}
static Image iconeApp(const App& a, int cote) {
    Image i;
    if (a.aumid.find(L'!') != std::wstring::npos) i = iconeCoquille(L"shell:AppsFolder\\" + a.aumid, cote);
    if (!i.l && !a.exe.empty() && minuscules(nomFichier(a.exe)) != L"applicationframehost.exe" && minuscules(nomFichier(a.exe)) != L"update.exe") i = iconeFichier(a.exe, cote);
    if (!i.l && !a.cible.empty()) i = iconeCoquille(a.cible, cote);
    if (!i.l && !a.fen.empty()) i = iconeFenetre(a.fen[0], cote);
    if (!i.l && !a.exe.empty()) i = iconeFichier(a.exe, cote);
    return i;
}
static bool lister() {  // met à jour la liste ; vrai si quelque chose a changé
    std::vector<HWND> v;
    EnumWindows([](HWND h, LPARAM l) -> BOOL { if (visible(h)) ((std::vector<HWND>*)l)->push_back(h); return TRUE; }, (LPARAM)&v);
    for (auto i = identites.begin(); i != identites.end();) i = IsWindow(i->first) ? std::next(i) : identites.erase(i);
    bool change = false;
    for (auto& a : apps) {
        size_t n = a.fen.size();
        a.fen.erase(std::remove_if(a.fen.begin(), a.fen.end(), [&](HWND h) { return std::find(v.begin(), v.end(), h) == v.end(); }), a.fen.end());
        change |= n != a.fen.size();
    }
    for (HWND h : v) {
        bool la = false;
        for (auto& a : apps) la |= std::find(a.fen.begin(), a.fen.end(), h) != a.fen.end();
        if (la) continue;
        Ident d = identifier(h);
        App* c = nullptr;
        for (auto& a : apps) if (pareil(a, d)) { c = &a; break; }
        if (!c) {
            App a;
            a.exe = d.exe; a.aumid = d.aumid; a.famille = d.famille;
            bool store = d.aumid.find(L'!') != std::wstring::npos;
            a.cible = store ? L"shell:AppsFolder\\" + d.aumid : d.exe;
            if (store || d.exe.empty()) { wchar_t t[256] = L""; GetWindowTextW(h, t, 256); a.nom = t; }
            else {  // le vrai nom est dans le fichier : il arrive un instant plus tard
                a.nom = nomFichier(d.exe);
                a.nom = a.nom.substr(0, a.nom.rfind(L'.'));
                int k = g_cle + 1;
                std::wstring exe = d.exe;
                enFond([k, exe] { std::wstring n = nomJoli(exe); auDessin([k, n] { for (auto& a : apps) if (a.cle == k) a.nom = n; }); });
            }
            a.cle = ++g_cle;
            apps.push_back(a);
            c = &apps.back();
        }
        c->part = false;
        c->fen.push_back(h);
        change = true;
    }
    for (auto& a : apps) {
        if (!a.cle) a.cle = ++g_cle;
        bool part = !a.epingle && a.fen.empty();
        if (part != a.part) { a.part = part; change = true; }  // elle garde sa place le temps de disparaître
    }
    return change;
}

#include "icones.cpp"

// --------------------------------------------------------------- Barre Windows
static bool g_faireCacher = false;
static void barreWindows(bool montrer) {
    static bool cachee = false;
    HWND t = vraieBarre();
    g_faireCacher = !montrer;
    if (!t) return;
    APPBARDATA a{};
    a.cbSize = sizeof a;
    a.hWnd = t;
    if (!montrer) {
        if (!cachee) {  // on retient l'état d'origine, puis « masquage automatique » pour rendre la place
            if (lireValeur(L"dock.etatWindows").empty() || lireValeur(L"dock.etatWindows") == L"-") ecrireValeur(L"dock.etatWindows", std::to_wstring(SHAppBarMessage(ABM_GETSTATE, &a)));
            cachee = true;
        }
        a.lParam = ABS_AUTOHIDE;
        SHAppBarMessage(ABM_SETSTATE, &a);
    } else {
        cachee = false;
        std::wstring e = lireValeur(L"dock.etatWindows");
        if (!e.empty() && e != L"-") { a.lParam = _wtoi(e.c_str()); SHAppBarMessage(ABM_SETSTATE, &a); ecrireValeur(L"dock.etatWindows", L"-"); }
    }
    ShowWindow(t, montrer ? SW_SHOWNA : SW_HIDE);
    for (HWND s = nullptr; (s = FindWindowExW(nullptr, s, L"Shell_SecondaryTrayWnd", nullptr));) ShowWindow(s, montrer ? SW_SHOWNA : SW_HIDE);
}
static bool barreWindowsVisible() { HWND t = vraieBarre(); return t && IsWindowVisible(t); }
static ULONGLONG g_montrerWindows = 0;
// Windows remontre parfois sa barre de lui-même. Il nous prévient, on la recache aussitôt.
static void surveillerBarre(bool oui) {
    static HWINEVENTHOOK h;
    static HWND pour;
    HWND t = oui ? vraieBarre() : nullptr;
    if (t == pour) return;
    if (h) { UnhookWinEvent(h); h = nullptr; }
    pour = t;
    DWORD pid = 0, fil = t ? GetWindowThreadProcessId(t, &pid) : 0;
    if (fil) h = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW, nullptr, [](HWINEVENTHOOK, DWORD, HWND w, LONG o, LONG, DWORD, DWORD) {
        if (o == OBJID_WINDOW && w == pour && !g_montrerWindows && g_faireCacher) ShowWindow(w, SW_HIDE);
    }, pid, fil, WINEVENT_OUTOFCONTEXT);
}

// ------------------------------------------------------------------- Le dock
enum Genre { DEMARRER, APP, TRAIT, CORBEILLE, BUREAU, WINDOWS, SYSTEME, HORLOGE, POCHETTE, MORCEAU, PREC, LECTURE, SUIV, DISCORD, ICONE };
struct El { Genre g; int app; float x, l; int pil; };
struct Pil { float x, l; COLORREF teinte; bool perso; Genre g; Image plaque; int lp = 0, xp = 0; };
struct Dock {
    HWND w = nullptr, bord = nullptr;  // bord : fine bande qui rappelle la barre masquée
    HMONITOR ecran = nullptr;
    RECT mon{}, r{};
    int basZone = 0;
    float decRepos = 0;
    float ech = 0, ic = 40;
    Ressort zoom, sortie, recul;  // sortie : 0 affichée, 1 masquée ; recul : glissement quand l'ensemble se recentre
    int H = 0, haut = 0, bas = 0, m = 0;
    std::vector<El> el;
    std::vector<Pil> pil;
    std::vector<float> lueur;     // éclairage de chaque élément au survol
    Image fond, im;               // ce qu'il y a derrière, flouté ; dernière image dessinée
    Dib* surface = nullptr;
    int fx = 0, fy = 0;           // où commence « fond » sur l'écran
    float teinte = -1;            // force de la teinte, calculée une fois par fond
    std::wstring cleFond;
    int demandeFond = 0;
    int survol = -1, appui = -1, sourisX = -1;
    float xs = -1;                // souris lissée
    std::wstring nom;             // petit nom affiché au-dessus
    float nomX = 0, nomBas = 0, nomA = 0;
    bool plein = false, reserve = false, voulueCachee = false, glisse = false, affinite = false, saisie = false;
    ULONGLONG survolDepuis = 0;
    HFONT gras = nullptr, petit = nullptr, sym = nullptr;
    uint32_t empreinte = 0;
    bool sale = true;             // à redessiner à la prochaine image
    float appuiX = 0;             // où le bouton de la souris a été enfoncé
    HWND occupe = nullptr;        // fenêtre en plein écran devant cette barre
    int calme = 0;                // photos de suite sans changement (fond en direct)
    int zone = -1;  // hauteur réservée en bas de l'écran
    ~Dock() { delete surface; }
};
static std::vector<Dock*> docks;
static Reglages reg;
static Palette pal;
static ULONGLONG g_appelDepuis = 0, g_appelVu = 0;
static Ressort g_pMusique, g_pAppel;  // apparition des deux bulles
static bool g_reseau = true, g_cable = false;
static float g_volume = -1;
static bool g_muet = false, g_enMarche = false;
static const wchar_t kDock[] = L"WinShiftBarre", kBord[] = L"WinShiftBord", kVolet[] = L"WinShiftVolet", kApercu[] = L"WinShiftApercu";
static std::function<void()> ouvrirReglages;
static void ouvrirVolet(int quoi, Dock& d, float x);
static void fermerVolet();
static void afficherVolet();
static void fermerApercus();
static void ouvrirApercus(Dock& d, const El& e);
static int voletOuvert();
static HWND fenetreApercus();
static void preparerVolet(int quoi);
static bool cacheAuto() { return actifB(L"dock.autoMasque"); }

static Reglages lireReglages() {
    chargerReglages();
    Reglages r = reglages();
    r.style = lireValeur(L"dock.style");
    std::wstring t = lireValeur(L"dock.teinte");
    r.teintePerso = lireCouleur(t, 0) == lireCouleur(t, 1);
    r.teinte = lireCouleur(t, 0);
    r.opacite = val(L"dock.opacite"); r.flou = val(L"dock.flou"); r.saturation = val(L"dock.saturation"); r.liquide = val(L"dock.liquide");
    r.lisereMenu = val(L"dock.lisere"); r.arrondi = val(L"dock.arrondi"); r.ombre = actifB(L"dock.ombre"); r.ombreForce = 50; r.grain = 0;
    r.survol = lireCouleur(lireValeur(L"dock.couleur"), RGB(61, 134, 255));
    r.masquees.clear();
    r.molette = false;
    return r;
}
static std::wstring heure() {
    wchar_t b[32] = L"";
    GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, actifB(L"dock.secondes") ? 0 : TIME_NOSECONDS, nullptr, nullptr, b, 32);
    return b;
}
static std::wstring date() {
    wchar_t b[64] = L"";
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, nullptr, L"ddd d MMM", b, 64, nullptr);
    return b;
}
static std::wstring dureeAppel() {
    ULONGLONG s = (GetTickCount64() - g_appelDepuis) / 1000;
    wchar_t b[32];
    if (s >= 3600) wsprintfW(b, L"%d:%02d:%02d", (int)(s / 3600), (int)(s / 60 % 60), (int)(s % 60)); else wsprintfW(b, L"%d:%02d", (int)(s / 60), (int)(s % 60));
    return b;
}
static void polices(Dock& d) {
    for (HFONT* f : {&d.gras, &d.petit, &d.sym}) jeterPolice(*f);
    auto c = [&](float t, int p, const wchar_t* n) { return CreateFontW(-(int)(t * d.ech + .5f), 0, 0, 0, p, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, n); };
    d.gras = c(13, 600, L"Segoe UI");
    d.petit = c(11.5f, 400, L"Segoe UI");
    const wchar_t* s = policeExiste(L"Segoe Fluent Icons") ? L"Segoe Fluent Icons" : policeExiste(L"Segoe MDL2 Assets") ? L"Segoe MDL2 Assets" : nullptr;
    d.sym = s ? c(16, 400, s) : nullptr;
}

// Position de chaque élément. zoom = 0 : au repos.
static void disposer(Dock& d, float zoom, std::vector<El>& el, std::vector<Pil>& pil) {
    float e = d.ech, esp = val(L"dock.espace") * e, ic = d.ic, bord = 9 * e, x = 0;
    el.clear();
    pil.clear();
    auto debut = [&](Genre g, COLORREF t = 0, bool p = false) { Pil q; q.x = x; q.l = 0; q.teinte = t; q.perso = p; q.g = g; pil.push_back(std::move(q)); x += bord; };
    auto fin = [&] { x += bord; pil.back().l = x - pil.back().x; x += 10 * e; };
    auto mettre = [&](Genre g, float l, int app = -1) { el.push_back({g, app, x, l, (int)pil.size() - 1}); x += l; };
    float grossir = zoomR() / 100.f * zoom;
    auto k = [&](float centre) {  // zoom selon la distance à la souris, mesurée sur la disposition au repos
        if (grossir <= .0005f || d.xs < 0) return 1.f;
        float t = std::fabs(centre + d.decRepos - d.xs) / (ic * 2.6f);
        return t >= 1 ? 1.f : 1 + grossir * .5f * (1 + std::cos(t * 3.14159f));
    };
    float repos = 0;  // abscisse au repos, avant zoom
    auto mu = musique();
    if (actifB(L"dock.musique") && mu->la) {
        debut(MORCEAU);
        float lt = std::min(150 * e, (float)std::max(largeurTexte(mu->titre, d.gras), largeurTexte(mu->artiste, d.petit)) + 4 * e);
        if (mu->pochette.l) { mettre(POCHETTE, ic); x += 9 * e; }
        mettre(MORCEAU, lt); x += 6 * e;
        for (Genre g : {PREC, LECTURE, SUIV}) mettre(g, 24 * e);
        fin();
    }
    debut(APP);
    repos = x;
    auto icone = [&](Genre g, int app) {
        float p = app >= 0 ? apps[app].place.x : 1.f, z = k(repos + ic * p / 2) * p;
        repos += (ic + esp) * p;
        mettre(g, ic * z, app);
        x += esp * p;
    };
    auto trait = [&] { x -= esp / 2; mettre(TRAIT, 9 * e); x += esp / 2; repos += 9 * e; };
    if (lireValeur(L"dock.demarrer") != L"aucun") icone(DEMARRER, -1);
    bool fini = false;
    for (size_t i = 0; i < apps.size(); i++) {
        if (!apps[i].epingle && !fini) { fini = true; if (i) trait(); }
        icone(APP, (int)i);
    }
    if (actifB(L"dock.corbeille")) icone(CORBEILLE, -1);
    x -= esp;
    bool sys = actifB(L"dock.systeme"), hor = actifB(L"dock.horloge");
    auto ico = actifB(L"dock.icones") ? iconesVisibles() : std::vector<int>();
    bool dansBarre = lireValeur(L"dock.icones") == L"barre", fleche = (actifB(L"dock.barreWindows") && actifB(L"dock.masquerWindows")) || (dansBarre ? ico.size() > 10 : !ico.empty());
    if (sys || hor || fleche || (dansBarre && !ico.empty())) { x += esp; trait(); x -= esp / 2; }
    if (fleche) mettre(WINDOWS, 26 * e);
    if (dansBarre) for (size_t i = 0; i < ico.size() && i < 10; i++) mettre(ICONE, 27 * e, ico[i]);
    if (sys) {
        SYSTEM_POWER_STATUS b;
        bool bat = actifB(L"dock.batterie") && GetSystemPowerStatus(&b) && b.BatteryFlag != 128 && b.BatteryLifePercent <= 100;
        mettre(SYSTEME, (54 + (bat ? 58 : 0)) * e);
    }
    if (hor) {
        x += 4 * e;
        mettre(HORLOGE, std::max(largeurTexte(actifB(L"dock.secondes") ? L"00:00:00" : L"00:00", d.gras), actifB(L"dock.date") ? largeurTexte(date(), d.petit) : 0) + 12 * e);
    }
    if (actifB(L"dock.bureau")) mettre(BUREAU, 12 * e);
    fin();
    if (g_appelDepuis) {
        debut(DISCORD, RGB(18, 92, 58), true);
        mettre(DISCORD, ic * .62f + 9 * e + std::max(largeurTexte(tr(L"Discord"), d.gras), largeurTexte(L"0:00:00", d.petit)) + 4 * e);
        fin();
    }
    x -= 10 * e;
    float L = (float)(d.r.right - d.r.left), dec = lireValeur(L"dock.position") == L"gauche" ? d.m + 12 * e : lireValeur(L"dock.position") == L"droite" ? L - d.m - 12 * e - x : (L - x) / 2;
    dec = std::floor(std::max(dec, (float)d.m / 2));
    if (zoom == 0) d.decRepos = dec;
    if (&el == &d.el) dec += d.recul.x;
    for (auto& q : el) q.x += dec + (q.g == APP && &el == &d.el ? apps[q.app].glisse.x : 0);
    for (auto& q : pil) q.x += dec;
}
static bool iconesEnVolet() { return actifB(L"dock.icones") && (lireValeur(L"dock.icones") == L"volet" ? !iconesVisibles().empty() : iconesVisibles().size() > 10); }
static float largeurRepos(Dock& d) {  // au repos, en comptant ceux qui arrivent et ceux qui partent
    std::vector<El> e;
    std::vector<Pil> p;
    std::vector<float> avant;
    for (auto& a : apps) { avant.push_back(a.place.x); a.place.x = 1; }
    disposer(d, 0, e, p);
    for (size_t i = 0; i < apps.size(); i++) apps[i].place.x = avant[i];
    return p.empty() ? 0 : p.back().x + p.back().l - p.front().x;
}
static Dock* trouver(HWND w) { for (Dock* d : docks) if (d->w == w) return d; return nullptr; }
static void rafraichir(Dock& d) { d.sale = true; demanderImages(); }  // tous les changements d'une même image sont regroupés
// Le fond (papier peint découpé et flouté, ou photo de l'écran) se prépare dans le fil de travail.
static void chargerFond(Dock& d, bool forcer = false) {
    bool direct = actifB(L"dock.direct");
    int y = d.r.bottom - d.bas - d.H - d.m, flou = (int)(reg.flou * d.ech / 2 + .5f);
    RECT z = direct ? RECT{d.r.left, y, d.r.right, y + d.H + 2 * d.m} : RECT{d.mon.left, y, d.mon.right, y + d.H + 2 * d.m}, mon = d.mon;
    std::wstring cle = std::to_wstring(z.left) + L"," + std::to_wstring(z.top) + L"," + std::to_wstring(z.right) + L"," + std::to_wstring(z.bottom) + L"," + std::to_wstring(flou) + (direct ? L"d" : L"");
    if (!forcer && !direct && cle == d.cleFond) return;
    if (direct && d.demandeFond) return;  // une photo à la fois
    d.cleFond = cle;
    int n = direct ? 1 : (d.demandeFond = 0, GetTickCount64() & 0x3FFFFFFF);
    static std::atomic<int> derniere;
    d.demandeFond = n;
    if (!direct) derniere = n;
    HWND w = d.w;
    bool seul = docks.size() < 2;
    uint32_t avant = forcer ? 0 : d.empreinte;
    enFond([=] {
        if (!direct && seul && derniere != n) return;  // un curseur a déjà bougé depuis
        auto im = std::make_shared<Image>();
        uint32_t h = 0;
        if (direct) {
            Panneau p;  // la barre s'exclut elle-même des captures
            p.ecran = z; p.l = z.right - z.left; p.h = z.bottom - z.top; p.m = 0;
            if (!capturer(p, *im)) *im = Image();
            h = 2166136261u;
            for (size_t i = 0; i < im->p.size(); i += 61) h = (h ^ (im->p[i] & 0xFCFCFC)) * 16777619u;
            if (h == avant) *im = Image();
        } else *im = morceauFondEcran(mon, z);
        flouter(*im, flou);
        auDessin([=] {
            Dock* d = trouver(w);
            if (!d || d->demandeFond != n) return;
            d->demandeFond = 0;
            d->calme = im->l ? 0 : d->calme + 1;
            if (direct) SetTimer(d->w, 2, d->calme < 2 ? 33 : d->calme < 8 ? 90 : 250, nullptr);  // rien ne bouge derrière : on regarde moins souvent
            if (!im->l) return;
            d->empreinte = h;
            d->fond = std::move(*im);
            d->fx = z.left; d->fy = z.top;
            d->teinte = teinteLisible(d->fond, {d->r.left - z.left, d->m, d->r.right - z.left, d->m + d->H}, pal);
            for (auto& p : d->pil) p.lp = 0;
            rafraichir(*d);
        });
    }, direct);
}
static Image g_corbeille;
static int g_corbeilleVoulue = 0;
static void toutAfficher();
static void chargerIcones(Dock& d) {
    int a = (int)(d.ic + .5f), b = (int)(d.ic * (1 + zoomR() / 100.f) + .5f), t = a * 1000 + b;
    for (auto& p : apps) {
        if (p.voulue == t || p.part) continue;
        p.voulue = t;
        App q;
        q.exe = p.exe; q.aumid = p.aumid; q.cible = p.cible; q.fen = p.fen;
        int cle = p.cle;
        enFond([=] {
            auto n = std::make_shared<Image>(iconeApp(q, a)), g = std::make_shared<Image>(b > a ? iconeApp(q, b) : Image());
            auDessin([=] {
                for (auto& p : apps) if (p.cle == cle && p.voulue == t) { p.nette = std::move(*n); p.grande = std::move(*g); p.sansIcone = !p.nette.l; demanderImages(); toutAfficher(); break; }
            });
        });
    }
    if (actifB(L"dock.corbeille") && g_corbeilleVoulue != a) {
        g_corbeilleVoulue = a;
        enFond([a] { auto i = std::make_shared<Image>(iconeCoquille(L"shell:RecycleBinFolder", a)); auDessin([i] { g_corbeille = std::move(*i); toutAfficher(); }); });
    }
}
static void triangle(Image& im, float x, float y, float t, int sens, COLORREF c) {
    for (int j = (int)(y - t); j <= (int)(y + t); j++)
        for (int i = (int)(x - t); i <= (int)(x + t); i++) {
            float u = (i + .5f - x) * sens, v = std::fabs(j + .5f - y), k = std::clamp((t * .55f - u) * .55f - v + .5f + t * .25f, 0.f, 1.f) * std::clamp(u + t * .75f, 0.f, 1.f);
            if (k > 0 && i >= 0 && j >= 0 && i < im.l && j < im.h) im.en(i, j) = poser(im.en(i, j), pre(c, k));
        }
}
static void dessinerIcone(Image& im, Icone& k, float x, float y, float cote) {
    int c = (int)(cote + .5f);
    if (!k.brute.l) k.brute = imageDepuisIcone(k.ic, 32);
    if (k.im.l != c) k.im = reduire(k.brute, c);
    collerLisse(im, k.im, std::floor(x + .5f), std::floor(y + .5f), (float)c);
}
static void composerDock(Dock& d, Image& im) {
    im.taille(d.r.right - d.r.left, d.r.bottom - d.r.top);
    float e = d.ech, esp = val(L"dock.espace") * e;
    std::vector<Pil> anc = std::move(d.pil);
    disposer(d, d.zoom.x, d.el, d.pil);
    if (d.survol >= (int)d.el.size()) d.survol = -1;
    if (d.appui >= (int)d.el.size()) d.appui = -1;
    if (d.lueur.size() != d.el.size()) { d.lueur.assign(d.el.size(), 0); if (d.survol >= 0) d.lueur[d.survol] = 1; }
    int y0 = im.h - d.bas - d.H;
    float mil = y0 + d.H / 2.f;
    for (size_t i = 0; i < d.pil.size(); i++) {
        Pil& p = d.pil[i];
        int l = (int)(p.l + .5f), x = (int)(p.x + .5f);
        Palette q = pal;
        if (p.perso) { q.teinte = p.teinte; q.opacite = .82f; q.clair = false; q.texte = BLANC; q.trait = BLANC; q.cible = .5f; }
        bool garde = i < anc.size() && anc[i].lp == l && anc[i].xp == x && anc[i].perso == p.perso;
        if (garde) p.plaque = std::move(anc[i].plaque);
        else {
            if (i < anc.size()) p.plaque = std::move(anc[i].plaque);  // on réutilise sa mémoire
            verre(d.fond, p.plaque, d.m, l, d.H, e, reg, q, true, d.r.left + x - d.m - d.fx, 0, p.perso ? q.opacite : d.teinte);
        }
        p.lp = l;
        p.xp = x;
        collerDirect(im, p.plaque, x - d.m, y0 - d.m);
    }
    auto mu = musique();
    std::wstring ind = lireValeur(L"dock.indicateur");
    size_t nb = d.el.size(), tenue = d.glisse && d.appui >= 0 ? (size_t)d.appui : nb;  // l'icône tenue passe par-dessus les autres
    for (size_t n = 0; n < nb; n++) {
        size_t i = tenue == nb ? n : n == nb - 1 ? tenue : n < tenue ? n : n + 1;
        El& q = d.el[i];
        float sv = d.lueur[i];
        COLORREF tx = pal.texte;
        RECT r{(LONG)q.x, y0, (LONG)(q.x + q.l), y0 + d.H};
        float base = mil + d.ic / 2, haut = base - q.l;
        auto fondSurvol = [&](float g) { pave(im, q.x - g, y0 + 6 * e, q.l + 2 * g, d.H - 12 * e, 9 * e, pal.trait, .13f * sv); };
        switch (q.g) {
            case APP: {
                App& a = apps[q.app];
                haut -= std::fabs(std::sin(a.saut * 3.14159f)) * 14 * e;
                bool av = std::find(a.fen.begin(), a.fen.end(), g_avant) != a.fen.end();
                float p = std::clamp(a.place.x, 0.f, 1.f), f = std::max(av ? .16f : 0.f, .10f * sv * (1 - std::min(1.f, d.zoom.x * 3))) * p;
                pave(im, q.x - esp / 2 * p, y0 + 4 * e, q.l + esp * p, d.H - 8 * e, 10 * e, pal.trait, f, av ? .12f * p : 0, e);
                const Image& ic = q.l > d.ic + .6f && a.grande.l ? a.grande : a.nette;
                if (ic.l) collerLisse(im, ic, q.x, haut, q.l, ((int)i == d.appui && !d.glisse ? .7f : 1) * p * a.vue);
                else if (a.sansIcone) { pave(im, q.x, haut, q.l, q.l, q.l * .24f, RGB(90, 98, 118), p, .2f * p, e); ecrireImage(im, a.nom.substr(0, 1), {(LONG)q.x, (LONG)haut, (LONG)q.x + (LONG)q.l, (LONG)haut + (LONG)q.l}, d.gras, BLANC, DT_CENTER, p); }
                int n = std::min<int>(3, (int)a.fen.size());
                if (n && ind != L"aucun") {
                    COLORREF c = a.alerte ? RGB(255, 160, 60) : av ? reg.survol : pal.trait;
                    float cx = q.x + q.l / 2, by = y0 + d.H - 5.5f * e;
                    if (ind == L"traits") pave(im, cx - (av ? 9 : 5) * e, by, (av ? 18 : 10) * e, 3 * e, 1.5f * e, c, (av || a.alerte ? 1 : .6f) * p);
                    else for (int t = 0; t < n; t++) pave(im, cx + (t - (n - 1) / 2.f) * 6 * e - 2 * e, by - .5f * e, 4 * e, 4 * e, 2 * e, c, (av || a.alerte ? 1 : .65f) * p);
                }
                break;
            }
            case DEMARRER: {
                pave(im, q.x, haut, q.l, q.l, q.l * .25f, pal.trait, .13f + .09f * sv, .16f, e);
                float t = q.l * .115f;
                for (int b = 0; b < 3; b++) for (int a = 0; a < 3; a++) pave(im, q.x + q.l * (.27f + a * .23f) - t / 2, haut + q.l * (.27f + b * .23f) - t / 2, t, t, t * .35f, tx, .95f);
                break;
            }
            case CORBEILLE: {
                if (g_corbeille.l) collerLisse(im, g_corbeille, q.x, haut, q.l);
                else { pave(im, q.x + q.l * .24f, haut + q.l * .3f, q.l * .52f, q.l * .58f, 5 * e, tx, .8f); pave(im, q.x + q.l * .16f, haut + q.l * .17f, q.l * .68f, q.l * .08f, 2 * e, tx, .8f); }
                break;
            }
            case TRAIT: pave(im, q.x + q.l / 2 - .6f * e, y0 + d.H * .27f, 1.2f * e, d.H * .46f, .6f * e, pal.trait, .24f); break;
            case BUREAU: pave(im, q.x + q.l - 2 * e, y0 + d.H * .25f, 2 * e, d.H * .5f, e, pal.trait, .35f + .55f * sv); break;
            case WINDOWS: {
                fondSurvol(0);
                Dib t(1, 1);
                Couche c{im, t};
                float cx = q.x + q.l / 2;
                c.segment(cx - 4.5f * e, mil + 2.5f * e, cx, mil - 2 * e, 1.7f * e, tx);
                c.segment(cx, mil - 2 * e, cx + 4.5f * e, mil + 2.5f * e, 1.7f * e, tx);
                break;
            }
            case ICONE: {
                fondSurvol(0);
                if (q.app >= (int)icones.size()) break;
                dessinerIcone(im, icones[q.app], q.x + q.l / 2 - 9 * e, mil - 9 * e, 18 * e);
                break;
            }
            case SYSTEME: {
                fondSurvol(0);
                float x = q.x + 8 * e;
                bool net = g_reseau, fil = g_cable;
                if (d.sym) {
                    ecrireImage(im, !net ? L"\xEB55" : fil ? L"\xE774" : L"\xE701", {(LONG)x, y0, (LONG)(x + 18 * e), y0 + d.H}, d.sym, tx, DT_CENTER);
                    ecrireImage(im, g_volume < 0 || g_muet || g_volume == 0 ? L"\xE74F" : g_volume < .34f ? L"\xE993" : g_volume < .67f ? L"\xE994" : L"\xE995", {(LONG)(x + 21 * e), y0, (LONG)(x + 39 * e), y0 + d.H}, d.sym, tx, DT_CENTER);
                } else {  // sans la police d'icônes de Windows
                    for (int b = 0; b < 3; b++) pave(im, x + (2 + b * 5) * e, mil + (5 - 4 * (b + 1)) * e, 3 * e, 4 * (b + 1) * e, e, tx, net ? .95f : .3f);
                    pave(im, x + 23 * e, mil - 3 * e, 4 * e, 6 * e, e, tx, .95f);
                    triangle(im, x + 28 * e, mil, 6 * e, -1, tx);
                    if (!g_muet && g_volume > 0) pave(im, x + 34 * e, mil - 4 * e, 2 * e, 8 * e, e, tx, .8f);
                }
                SYSTEM_POWER_STATUS b;
                if (q.l > 60 * e && GetSystemPowerStatus(&b)) {
                    float bx = x + 45 * e, p = b.BatteryLifePercent / 100.f;
                    pave(im, bx, mil - 6 * e, 23 * e, 12 * e, 3.5f * e, tx, .28f);
                    pave(im, bx + 24 * e, mil - 2 * e, 2 * e, 4 * e, e, tx, .5f);
                    pave(im, bx + 2 * e, mil - 4 * e, std::max(2.f, 19 * e * p), 8 * e, 2 * e, b.ACLineStatus == 1 ? RGB(60, 200, 100) : p <= .2f ? RGB(240, 90, 80) : tx, 1);
                    ecrireImage(im, std::to_wstring(b.BatteryLifePercent), {(LONG)(bx + 29 * e), y0, (LONG)(q.x + q.l), y0 + d.H}, d.petit, tx);
                }
                break;
            }
            case HORLOGE: {
                fondSurvol(0);
                bool dt = actifB(L"dock.date");
                ecrireImage(im, heure(), {r.left, (LONG)(mil - (dt ? 17 : 10) * e), r.right, (LONG)(mil + (dt ? 1 : 10) * e)}, d.gras, tx, DT_CENTER);
                if (dt) ecrireImage(im, date(), {r.left, (LONG)mil, r.right, (LONG)(mil + 16 * e)}, d.petit, pal.grise, DT_CENTER);
                break;
            }
            case POCHETTE: collerLisse(im, mu->pochette, q.x, mil - q.l / 2, q.l, 1, 8 * e); break;
            case MORCEAU:
                ecrireImage(im, mu->titre, {r.left, (LONG)(mil - 17 * e), r.right, (LONG)(mil + e)}, d.gras, tx);
                ecrireImage(im, mu->artiste, {r.left, (LONG)mil, r.right, (LONG)(mil + 16 * e)}, d.petit, pal.grise);
                break;
            case PREC: case SUIV: {
                fondSurvol(0);
                float cx = q.x + q.l / 2;
                int s = q.g == SUIV ? 1 : -1;
                triangle(im, cx - s * e, mil, 7 * e, s, tx);
                pave(im, cx + s * 4 * e - e, mil - 5 * e, 2 * e, 10 * e, e, tx, 1);
                break;
            }
            case LECTURE: {
                fondSurvol(0);
                float cx = q.x + q.l / 2;
                if (mu->joue) { pave(im, cx - 5 * e, mil - 6 * e, 3.4f * e, 12 * e, e, tx, 1); pave(im, cx + 1.6f * e, mil - 6 * e, 3.4f * e, 12 * e, e, tx, 1); }
                else triangle(im, cx + e, mil, 9 * e, 1, tx);
                break;
            }
            case DISCORD: {
                float c = d.ic * .62f;
                const Image* ic = nullptr;
                for (auto& a : apps) if (minuscules(nomFichier(a.exe)).rfind(L"discord", 0) == 0 && a.nette.l) ic = &a.nette;
                if (ic) collerLisse(im, *ic, q.x, mil - c / 2, c);
                else pave(im, q.x, mil - c / 2, c, c, c / 2, RGB(70, 220, 130), 1);
                LONG x = (LONG)(q.x + c + 9 * e);
                ecrireImage(im, tr(L"Discord"), {x, (LONG)(mil - 17 * e), r.right, (LONG)(mil + e)}, d.gras, BLANC);
                ecrireImage(im, dureeAppel(), {x, (LONG)mil, r.right, (LONG)(mil + 16 * e)}, d.petit, RGB(200, 235, 215));
                break;
            }
        }
    }
    // Bulles de musique et d'appel : elles apparaissent en douceur
    for (auto& p : d.pil) {
        float a = p.g == MORCEAU ? g_pMusique.x : p.g == DISCORD ? g_pAppel.x : 1;
        if (a >= .999f) continue;
        for (int y = 0; y < im.h; y++) for (int x = std::max(0, (int)p.x - d.m); x < std::min(im.l, (int)(p.x + p.l) + d.m); x++) im.en(x, y) = estomper(im.en(x, y), a);
    }
    // Nom au survol
    if (d.survol >= 0) {
        El& q = d.el[d.survol];
        d.nomX = q.x + q.l / 2;
        d.nomBas = std::min((float)y0, mil + d.ic / 2 - q.l);
        d.nom = q.g == APP ? (apps[q.app].fen.size() > 1 ? apps[q.app].nom + L" (" + std::to_wstring(apps[q.app].fen.size()) + L")" : apps[q.app].nom) : q.g == DEMARRER ? tr(L"Applications") : q.g == CORBEILLE ? tr(L"Corbeille") :
            q.g == ICONE ? (q.app < (int)icones.size() ? icones[q.app].nom : L"") : q.g == WINDOWS ? (iconesEnVolet() ? tr(L"Icônes cachées") : tr(L"Barre de Windows, 10 s")) : q.g == BUREAU ? tr(L"Afficher le bureau") : q.g == SYSTEME ? (g_volume < 0 ? tr(L"Centre de contrôle") : tr(L"Volume ") + std::to_wstring((int)(g_volume * 100 + .5f)) + L" %") : L"";
    }
    if (d.nomA > .004f && !d.nom.empty()) {
        float l = std::min(280 * e, largeurTexte(d.nom, d.petit) + 20 * e), h = 25 * e, x = std::clamp(d.nomX - l / 2, 2.f, std::max(2.f, im.l - l - 2)), y = d.nomBas - h - (4 + 4 * d.nomA) * e;
        pave(im, x, y, l, h, 9 * e, pal.clair ? RGB(250, 251, 253) : RGB(26, 28, 36), .94f * d.nomA, .22f * d.nomA, e);
        LONG tx = (LONG)(x + 8 * e), ty = (LONG)y;
        ecrireImage(im, d.nom, {tx, ty, tx + (LONG)(l - 16 * e), ty + (LONG)h}, d.petit, pal.texte, DT_CENTER, d.nomA);
    }
}
static int descente(Dock& d) { return (int)(d.sortie.x * (d.H + d.bas + d.m) + .5f); }
static BLENDFUNCTION melange(Dock& d) { return {AC_SRC_OVER, 0, (BYTE)(255 * std::clamp(1.6f - 1.6f * d.sortie.x, 0.f, 1.f)), AC_SRC_ALPHA}; }
static void deplacer(Dock& d) {  // l'image est déjà prête : elle est seulement déplacée ou estompée
    if (!d.surface || !*d.surface) return;
    POINT s{}, p{d.r.left, d.r.top + descente(d)};
    SIZE z{d.surface->l, d.surface->h};
    BLENDFUNCTION f = melange(d);
    UpdateLayeredWindow(d.w, nullptr, &p, &z, d.surface->dc, &s, 0, &f, ULW_ALPHA);
}
static void afficher(Dock& d) {
    if (!d.fond.l || d.plein) return;
    d.sale = false;
    composerDock(d, d.im);
    if (!d.surface || d.surface->l != d.im.l || d.surface->h != d.im.h) { delete d.surface; d.surface = new Dib(d.im.l, d.im.h); }
    if (!*d.surface) return;
    std::copy(d.im.p.begin(), d.im.p.end(), d.surface->bits);
    GdiFlush();
    deplacer(d);
}
static void toutAfficher() { for (Dock* d : docks) rafraichir(*d); }
static void animer(Dock&) { demanderImages(); }

static void placer(Dock& d, bool refaireFond) {  // taille, position, zone réservée
    MONITORINFO mi{};
    mi.cbSize = sizeof mi;
    if (!GetMonitorInfoW(d.ecran, &mi)) return;
    UINT dx = 96, dy = 96;
    GetDpiForMonitor(d.ecran, MDT_EFFECTIVE_DPI, &dx, &dy);
    float ech = std::clamp(dx / 96.f, 1.f, 4.f);
    if (ech != d.ech) { d.ech = ech; polices(d); }
    d.mon = mi.rcMonitor;
    float avantX = -1;  // où commençait l'ensemble des applis, à l'écran
    int avantG = d.r.left;
    for (auto& p : d.pil) if (p.g == APP) avantX = d.r.left + p.x;
    d.m = (int)(22 * d.ech);
    d.ic = std::floor(std::clamp(val(L"dock.taille"), 24, 80) * d.ech);
    int L = d.mon.right - d.mon.left;
    d.r = {0, 0, L, 10};
    while (d.ic > 18 * d.ech && largeurRepos(d) > L - 2 * d.m) d.ic -= 2;  // trop d'icônes : on réduit
    d.H = (int)(d.ic + 18 * d.ech);
    int marge = (int)(std::clamp(val(L"dock.marge"), 0, 40) * d.ech), zoom = (int)(d.ic * zoomR() / 100.f);
    // Largeur arrondie avec de la marge : ouvrir une fenêtre ne force pas à relire le fond d'écran
    int pas = (int)(d.ic * 6), larg = std::min(L, ((int)(largeurRepos(d) + 2 * d.m + zoom * 3.4f + 24 * d.ech) + pas - 1) / pas * pas);
    bool auto_ = actifB(L"dock.autoMasque"), cache = actifB(L"dock.masquerWindows");
    int basY = cache || g_montrerWindows ? d.mon.bottom : mi.rcWork.bottom;
    bool veut = actifB(L"dock.reserver") && !auto_;
    APPBARDATA a{};
    a.cbSize = sizeof a;
    a.hWnd = d.w;
    a.uCallbackMessage = WM_ZONE;
    if (!d.reserve) { SHAppBarMessage(ABM_NEW, &a); d.reserve = true; }
    a.uEdge = ABE_BOTTOM;
    int zr = veut ? d.H + marge * 2 : 0;
    if (zr == d.zone) basY = zr || cache ? d.basZone : basY;
    else if (veut) {
        a.rc = d.mon;
        a.rc.top = a.rc.bottom - d.H - marge * 2;
        SHAppBarMessage(ABM_QUERYPOS, &a);
        a.rc.top = a.rc.bottom - d.H - marge * 2;
        SHAppBarMessage(ABM_SETPOS, &a);
        if (a.rc.bottom > d.mon.top + 100 && a.rc.bottom <= d.mon.bottom) basY = a.rc.bottom;
    } else {
        a.rc = {d.mon.left, d.mon.bottom, d.mon.right, d.mon.bottom};
        SHAppBarMessage(ABM_SETPOS, &a);
    }
    d.zone = zr;
    d.basZone = basY;
    d.bas = marge;
    d.haut = std::max(d.m, zoom + (int)(44 * d.ech));
    std::wstring pos = lireValeur(L"dock.position");
    int x = pos == L"gauche" ? d.mon.left : pos == L"droite" ? d.mon.right - larg : d.mon.left + (L - larg) / 2;
    d.r = {x, basY - d.bas - d.H - d.haut, x + larg, basY};
    if (bool dir = actifB(L"dock.direct"); dir != d.affinite) { d.affinite = dir; SetWindowDisplayAffinity(d.w, dir ? 0x11 : 0); }
    d.pil.clear();
    if (d.sourisX >= 0) d.sourisX += avantG - d.r.left;
    if (d.xs >= 0) d.xs += avantG - d.r.left;
    // La musique arrive, un réglage change : l'ensemble glisse vers sa nouvelle place au lieu d'y sauter
    if (avantX >= 0) {
        std::vector<El> e;
        std::vector<Pil> p;
        disposer(d, 0, e, p);
        if (d.zoom.x > 0) disposer(d, d.zoom.x, e, p);
        for (auto& q : p) if (q.g == APP) d.recul.x = std::fabs(d.r.left + q.x - avantX) < 600 * d.ech ? avantX - d.r.left - q.x : 0;
    }
    bool rien = !d.fond.l;
    chargerFond(d, refaireFond);
    d.teinte = d.fond.l ? teinteLisible(d.fond, {d.r.left - d.fx, d.m, d.r.right - d.fx, d.m + d.H}, pal) : -1;
    chargerIcones(d);
    if (rien && !d.fond.l) d.sortie.poser(1);  // première apparition : elle monte du bas de l'écran
    SetWindowPos(d.bord, HWND_TOPMOST, d.mon.left, d.mon.bottom - 2, L, 2, SWP_NOACTIVATE | (auto_ ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    if (!auto_) d.voulueCachee = false;
    if (!actifB(L"dock.direct")) KillTimer(d.w, 2);
    disposer(d, d.zoom.x, d.el, d.pil);  // la liste des applis a pu changer : un clic ne doit jamais viser l'ancienne
    if (d.survol >= (int)d.el.size()) d.survol = -1;
    if (d.appui >= (int)d.el.size()) d.appui = -1;
    if (d.survol >= 0) d.saisie = true;  // la souris n'est peut-être plus sur le même élément
    rafraichir(d);
    SetWindowPos(d.w, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | (d.plein ? SWP_HIDEWINDOW : SWP_SHOWWINDOW));
}
static void toutPlacer(bool fond = false) { reg = lireReglages(); pal = palette(reg); for (Dock* d : docks) placer(*d, fond); }

// ---------------------------------------------------------------- Actions
static void afficherVolet();
static ULONGLONG g_volumeTouche = 0;  // on vient de le changer ici : la valeur lue par Windows peut dater d'avant
static void changerVolume(float v) {
    g_volume = std::clamp(v, 0.f, 1.f);
    if (v > 0) g_muet = false;
    g_volumeTouche = GetTickCount64();
    demanderVolume(g_volume);
    toutAfficher();
    afficherVolet();
}
static void couperSon() {
    if (g_volume < 0) return;
    g_muet = !g_muet;
    g_volumeTouche = GetTickCount64();
    enFond([] { basculerMuet(); }, true);
    toutAfficher();
    afficherVolet();
}
static void activer(HWND h) {
    if (IsIconic(h)) ShowWindowAsync(h, SW_RESTORE);
    SetForegroundWindow(h);
}
static void lancerApp(App& a) {
    if (actifB(L"dock.rebond")) { a.saut = .001f; demanderImages(); }
    std::wstring c = a.cible;
    if (c.empty() || (c.find(L"shell:") != 0 && GetFileAttributesW(c.c_str()) == INVALID_FILE_ATTRIBUTES)) c = a.exe;
    if (!c.empty()) lancer(c);
}
static void clicApp(App& a) {
    a.alerte = false;
    if (a.fen.empty()) { lancerApp(a); return; }
    auto i = std::find(a.fen.begin(), a.fen.end(), g_avant);
    if (i == a.fen.end()) { activer(a.fen[0]); return; }
    if (a.fen.size() == 1) ShowWindowAsync(*i, SW_MINIMIZE);
    else activer(++i == a.fen.end() ? a.fen[0] : *i);  // fenêtre suivante du même logiciel
}
static bool g_menuOuvert = false;
static BOOL menuVerre(HMENU m, POINT p, HWND w) {
    Reglages r = lireReglages();
    r.ligne = 31; r.texte = 13; r.marge = 6; r.arrondi = 14; r.animation = true; r.vitesse = 45; r.icones = false; r.gras = false; r.delai = 180;
    r.styleSurvol = L"plein"; r.ouverture = L"fondu"; r.largeur = 190; r.sansRaccourcis = r.sansTraits = false; r.opacite = std::max(r.opacite, 55);
    SetForegroundWindow(w);
    g_menuOuvert = true;
    BOOL c = montrerMenu(m, TPM_RETURNCMD | TPM_NONOTIFY | TPM_BOTTOMALIGN | TPM_CENTERALIGN, p.x, p.y, w, nullptr, &r);
    g_menuOuvert = false;
    DestroyMenu(m);
    for (Dock* d : docks) { d->saisie = true; rafraichir(*d); }
    return c;
}
static void menuDock(Dock& d, int i) {
    fermerVolet();
    fermerApercus();
    HMENU m = CreatePopupMenu();
    El* q = i >= 0 && i < (int)d.el.size() ? &d.el[i] : nullptr;
    POINT p{};
    GetCursorPos(&p);
    p.y = d.r.bottom - d.bas - d.H - (int)(8 * d.ech);
    int cleApp = 0;
    auto l = [&](UINT id, const std::wstring& t, UINT f = 0) { AppendMenuW(m, f, id, t.c_str()); };
    auto trait = [&] { AppendMenuW(m, MF_SEPARATOR, 0, nullptr); };
    if (q && q->g == APP) {
        App& a = apps[q->app];
        cleApp = a.cle;
        p.x = d.r.left + (int)(q->x + q->l / 2);
        std::vector<HWND> f = a.fen;
        for (size_t k = 0; k < f.size() && k < 12; k++) {
            wchar_t t[80] = L"";
            GetWindowTextW(f[k], t, 80);
            std::wstring s = t;
            for (size_t z = 0; (z = s.find(L'&', z)) != std::wstring::npos; z += 2) s.insert(z, L"&");
            if (s.size() > 46) s = s.substr(0, 45) + L"…";
            l(100 + (UINT)k, s, f[k] == g_avant ? MF_CHECKED : 0);
        }
        if (!f.empty()) trait();
        l(1, a.nom.empty() ? tr(L"Ouvrir") : a.fen.empty() ? tr(L"Ouvrir") : tr(L"Nouvelle fenêtre"));
        l(2, a.epingle ? tr(L"Détacher de la barre") : tr(L"Épingler à la barre"));
        if (a.epingle) { l(3, tr(L"Déplacer à gauche")); l(4, tr(L"Déplacer à droite")); }
        if (!a.exe.empty()) l(5, tr(L"Ouvrir l'emplacement du fichier"));
        if (!f.empty()) { trait(); l(6, f.size() > 1 ? tr(L"Fermer toutes les fenêtres") : tr(L"Fermer")); }
        int c = menuVerre(m, p, d.w);
        size_t n = 0;
        while (n < apps.size() && apps[n].cle != cleApp) n++;  // la liste a pu bouger pendant que le menu était ouvert
        if (!c || n == apps.size()) return;
        App& b = apps[n];
        if (c >= 100 && c - 100 < (int)f.size() && IsWindow(f[c - 100])) activer(f[c - 100]);
        if (c == 1) lancerApp(b);
        if (c == 2) {
            b.epingle = !b.epingle;
            App t = b;
            apps.erase(apps.begin() + n);
            size_t k = 0;
            while (k < apps.size() && apps[k].epingle) k++;
            if (t.epingle || !t.fen.empty()) apps.insert(apps.begin() + k, t);
        }
        float pas = d.ic + val(L"dock.espace") * d.ech;
        if (c == 3 && n > 0) { apps[n].glisse.x += pas; apps[n - 1].glisse.x -= pas; std::swap(apps[n], apps[n - 1]); }
        if (c == 4 && n + 1 < apps.size() && apps[n + 1].epingle) { apps[n].glisse.x -= pas; apps[n + 1].glisse.x += pas; std::swap(apps[n], apps[n + 1]); }
        if (c == 5) lancer(L"explorer.exe", (L"/select,\"" + b.exe + L"\"").c_str());
        if (c == 6) for (HWND h : f) PostMessageW(h, WM_CLOSE, 0, 0);
        if (c >= 2 && c <= 4) { sauverEpingles(); toutPlacer(); }
        return;
    }
    if (q && q->g == CORBEILLE) l(20, tr(L"Vider la corbeille..."));
    if (q && q->g == DEMARRER) { l(21, tr(L"Menu Démarrer de Windows")); l(22, tr(L"Menu avancé de Windows")); trait(); }
    l(10, tr(L"Personnaliser la barre..."));
    l(11, tr(L"Gestionnaire des tâches"));
    l(12, tr(L"Afficher le bureau"));
    trait();
    l(13, tr(L"Masquage automatique"), actifB(L"dock.autoMasque") ? MF_CHECKED : 0);
    l(14, tr(L"Barre de Windows pendant 10 s"));
    l(15, tr(L"Éteindre la barre WinShift"));
    int c = menuVerre(m, p, d.w);
    if (c == 20) SHEmptyRecycleBinW(d.w, nullptr, 0);
    if (c == 21) toucheWindows(0);
    if (c == 22) toucheWindows('X');
    if (c == 10 && ouvrirReglages) ouvrirReglages();
    if (c == 11) lancer(L"taskmgr.exe");
    if (c == 12) toucheWindows('D');
    if (c == 13) { ecrireValeur(L"dock.autoMasque", actifB(L"dock.autoMasque") ? L"0" : L"1"); toutPlacer(); }
    if (c == 14) { g_montrerWindows = GetTickCount64() + 10000; barreWindows(true); for (Dock* k : docks) { k->voulueCachee = true; animer(*k); } }
    if (c == 15) ecrireValeur(L"dock.actif", L"0");
}
static void clic(Dock& d, int i) {
    if (i < 0 || i >= (int)d.el.size()) return;
    El q = d.el[i];
    if (q.g != DEMARRER && q.g != SYSTEME && q.g != WINDOWS) fermerVolet();
    fermerApercus();
    switch (q.g) {
        case APP: clicApp(apps[q.app]); break;
        case DEMARRER: if (lireValeur(L"dock.demarrer") == L"windows") toucheWindows(0); else ouvrirVolet(1, d, q.x + q.l / 2); break;
        case SYSTEME: ouvrirVolet(2, d, q.x + q.l / 2); break;
        case HORLOGE: toucheWindows('N'); break;
        case BUREAU: toucheWindows('D'); break;
        case CORBEILLE: lancer(L"explorer.exe", L"shell:RecycleBinFolder"); break;
        case ICONE: clicIcone(q.app, WM_LBUTTONUP); break;
        case WINDOWS: if (iconesEnVolet()) { ouvrirVolet(3, d, q.x + q.l / 2); break; }
            g_montrerWindows = GetTickCount64() + 10000; barreWindows(true); for (Dock* k : docks) { k->voulueCachee = true; animer(*k); } break;
        case PREC: commanderMusique(M_PRECEDENT); break;
        case LECTURE: commanderMusique(M_LECTURE); break;
        case SUIV: commanderMusique(M_SUIVANT); break;
        case POCHETTE: case MORCEAU: {
            std::wstring s = minuscules(musique()->source);
            for (auto& a : apps) if (!a.fen.empty() && (minuscules(a.aumid) == s || s.find(minuscules(nomFichier(a.exe))) != std::wstring::npos)) { activer(a.fen[0]); break; }
            break;
        }
        case DISCORD: for (auto& a : apps) if (!a.fen.empty() && minuscules(nomFichier(a.exe)).rfind(L"discord", 0) == 0) { activer(a.fen[0]); break; } break;
        default: break;
    }
}
static int sousSouris(Dock& d, int x, int y) {
    if (y < d.r.bottom - d.r.top - d.bas - d.H - (int)(d.ic * zoomR() / 100.f)) return -1;
    float esp = val(L"dock.espace") * d.ech / 2;
    for (size_t i = 0; i < d.el.size(); i++) if (d.el[i].g != TRAIT && x >= d.el[i].x - (d.el[i].g <= APP ? esp : 0) && x < d.el[i].x + d.el[i].l + (d.el[i].g <= APP ? esp : 0)) return (int)i;
    return -1;
}
static std::vector<ElementAcces> accesDock(Dock& d) {  // pour les lecteurs d'écran
    std::vector<ElementAcces> r;
    Dock* p = &d;
    for (size_t i = 0; i < d.el.size(); i++) {
        El& q = d.el[i];
        if (q.g == TRAIT || q.g == POCHETTE) continue;
        ElementAcces e;
        auto m = musique();
        e.nom = q.g == APP ? apps[q.app].nom : q.g == ICONE ? (q.app < (int)icones.size() ? icones[q.app].nom : L"") : q.g == DEMARRER ? tr(L"Applications") : q.g == CORBEILLE ? tr(L"Corbeille") : q.g == BUREAU ? tr(L"Afficher le bureau") :
            q.g == WINDOWS ? tr(L"Icônes cachées") : q.g == SYSTEME ? tr(L"Centre de contrôle") : q.g == HORLOGE ? heure() + L" " + date() : q.g == MORCEAU ? m->titre + L", " + m->artiste : q.g == PREC ? tr(L"Morceau précédent") : q.g == LECTURE ? tr(L"Lecture ou pause") :
            q.g == SUIV ? tr(L"Morceau suivant") : std::wstring(tr(L"Appel Discord")) + L" " + dureeAppel();
        if (q.g == APP && !apps[q.app].fen.empty()) e.valeur = std::to_wstring(apps[q.app].fen.size());
        if (q.g == APP && std::find(apps[q.app].fen.begin(), apps[q.app].fen.end(), g_avant) != apps[q.app].fen.end()) e.etat = STATE_SYSTEM_PRESSED;
        int y = d.r.bottom - d.bas - d.H;
        e.ecran = {d.r.left + (LONG)q.x, y, d.r.left + (LONG)(q.x + q.l), y + d.H};
        e.agir = [p, i] { clic(*p, (int)i); };
        r.push_back(e);
    }
    return r;
}
static void changerSurvol(Dock& d, int i) {
    d.survol = i;
    d.survolDepuis = GetTickCount64();
    animer(d);
    KillTimer(d.w, 4);
    if (i < 0) return;
    bool app = d.el[i].g == APP && !apps[d.el[i].app].fen.empty();
    if (d.el[i].g == ICONE) clicIcone(d.el[i].app, WM_MOUSEMOVE);
    if (d.el[i].g == DEMARRER && lireValeur(L"dock.demarrer") != L"windows") preparerVolet(1);
    if (d.el[i].g == SYSTEME) preparerVolet(2);
    if (g_menuOuvert) return;
    if (fenetreApercus()) { if (app) ouvrirApercus(d, d.el[i]); else fermerApercus(); }
    else if (app && actifB(L"dock.apercus")) SetTimer(d.w, 4, 380, nullptr);
}
// Un jeu ou une vidéo en plein écran : la barre se retire. Windows prévient parfois mal, on vérifie nous-mêmes.
static bool couvre(HWND h, const Dock& d) {
    if (!h || h == GetDesktopWindow() || h == GetShellWindow() || !IsWindowVisible(h) || IsIconic(h) || MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST) != d.ecran) return false;
    LONG_PTR s = GetWindowLongPtrW(h, GWL_STYLE), x = GetWindowLongPtrW(h, GWL_EXSTYLE);
    if ((s & WS_CAPTION) == WS_CAPTION || (s & WS_THICKFRAME) || (x & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT))) return false;
    wchar_t c[64] = L"";
    GetClassNameW(h, c, 64);
    for (auto n : {L"Progman", L"WorkerW", L"Windows.UI.Core.CoreWindow", L"XamlExplorerHostIslandWindow", L"ForegroundStaging", L"MultitaskingViewFrame"}) if (!wcscmp(c, n)) return false;
    RECT r;
    return GetWindowRect(h, &r) && r.left <= d.mon.left && r.top <= d.mon.top && r.right >= d.mon.right && r.bottom >= d.mon.bottom;
}
static void verifierPleinEcran() {
    HWND a = GetForegroundWindow();
    DWORD pid = 0;
    GetWindowThreadProcessId(a, &pid);
    for (Dock* d : docks) {
        if (pid != GetCurrentProcessId() && couvre(a, *d)) d->occupe = a;
        else if (d->occupe && (MonitorFromWindow(a, MONITOR_DEFAULTTONEAREST) == d->ecran || !couvre(d->occupe, *d))) d->occupe = nullptr;
        bool p = d->occupe != nullptr;
        if (p == d->plein) continue;
        d->plein = p;
        ShowWindow(d->w, p ? SW_HIDE : SW_SHOWNA);
        if (actifB(L"dock.autoMasque")) ShowWindow(d->bord, p ? SW_HIDE : SW_SHOWNA);
        if (p) { fermerApercus(); continue; }
        SetWindowPos(d->w, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        rafraichir(*d);
        if (actifB(L"dock.direct")) SetTimer(d->w, 2, 100, nullptr);
    }
}
static LRESULT CALLBACK procDock(HWND h, UINT m, WPARAM w, LPARAM l) {
    Dock* p = (Dock*)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (!p) return DefWindowProcW(h, m, w, l);
    Dock& d = *p;
    switch (m) {
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
        case WM_MOUSEMOVE: {
            int x = GET_X_LPARAM(l), i = sousSouris(d, x, GET_Y_LPARAM(l));
            TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0};
            TrackMouseEvent(&t);
            d.voulueCachee = false;
            if (d.appui >= 0 && d.appui < (int)d.el.size() && d.el[d.appui].g == APP && (w & MK_LBUTTON) && apps[d.el[d.appui].app].epingle && std::fabs(x - d.appuiX) > 6 * d.ech) {
                if (!d.glisse) fermerApercus();
                d.glisse = true;  // l'icône suit la souris, les autres s'écartent (voir ranger)
            }
            if (i != d.survol) changerSurvol(d, i);
            else if (x == d.sourisX) return 0;
            d.sourisX = x;
            if (zoomR() > 0 || d.glisse) animer(d);
            return 0;
        }
        case WM_MOUSELEAVE:
            if (d.glisse) return 0;
            d.appui = -1;
            if (actifB(L"dock.autoMasque") && !voletOuvert()) { d.voulueCachee = true; SetTimer(h, 3, 460, nullptr); }
            changerSurvol(d, -1);
            return 0;
        case WM_LBUTTONDOWN: d.appui = sousSouris(d, GET_X_LPARAM(l), GET_Y_LPARAM(l)); d.appuiX = (float)GET_X_LPARAM(l); d.glisse = false; if (d.appui >= 0 && d.el[d.appui].g == APP) SetCapture(h); rafraichir(d); return 0;
        case WM_CAPTURECHANGED: if (d.glisse) { d.glisse = false; d.appui = -1; sauverEpingles(); } d.saisie = true; rafraichir(d); return 0;
        case WM_LBUTTONUP: {
            int i = sousSouris(d, GET_X_LPARAM(l), GET_Y_LPARAM(l)), a = d.appui;
            bool g = d.glisse;
            if (GetCapture() == h) ReleaseCapture();
            d.appui = -1;
            if (!g && i >= 0 && i == a) clic(d, i);
            return 0;
        }
        case WM_MBUTTONUP: { int i = sousSouris(d, GET_X_LPARAM(l), GET_Y_LPARAM(l)); if (i >= 0 && d.el[i].g == ICONE) clicIcone(d.el[i].app, WM_MBUTTONUP); if (i >= 0 && d.el[i].g == APP) lancerApp(apps[d.el[i].app]); if (i >= 0 && d.el[i].g == SYSTEME) couperSon(); return 0; }
        case WM_RBUTTONUP: { int i = sousSouris(d, GET_X_LPARAM(l), GET_Y_LPARAM(l)); if (i >= 0 && d.el[i].g == ICONE) { fermerVolet(); clicIcone(d.el[i].app, WM_RBUTTONUP); } else menuDock(d, i); return 0; }
        case WM_LBUTTONDBLCLK: { int i = sousSouris(d, GET_X_LPARAM(l), GET_Y_LPARAM(l)); if (i >= 0 && d.el[i].g == ICONE) { clicIcone(d.el[i].app, WM_LBUTTONDBLCLK); return 0; } d.appui = i; return 0; }
        case WM_GETOBJECT: { LRESULT r; if (repondreAcces(h, w, l, tr(L"Barre des tâches"), [&d] { return accesDock(d); }, r)) return r; break; }
        case WM_MOUSEWHEEL: {
            POINT q{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            ScreenToClient(h, &q);
            int i = sousSouris(d, q.x, q.y), s = GET_WHEEL_DELTA_WPARAM(w) > 0 ? 1 : -1;
            if (i < 0) return 0;
            if (d.el[i].g == SYSTEME) { if (g_volume >= 0) changerVolume(g_volume + s * .02f); }
            else if (d.el[i].g >= POCHETTE && d.el[i].g <= SUIV) commanderMusique(s > 0 ? M_PRECEDENT : M_SUIVANT);
            else if (d.el[i].g == APP && !apps[d.el[i].app].fen.empty()) {
                auto& f = apps[d.el[i].app].fen;
                auto k = std::find(f.begin(), f.end(), g_avant);
                int n = k == f.end() ? 0 : ((int)(k - f.begin()) - s + (int)f.size()) % (int)f.size();
                activer(f[n]);
            }
            return 0;
        }
        case WM_TIMER:
            KillTimer(h, w);
            if (w == 2 && !d.plein && d.sortie.x < 1 && actifB(L"dock.direct")) chargerFond(d);
            if (w == 3) demanderImages();
            if (w == 4 && d.survol >= 0 && d.survol < (int)d.el.size() && d.el[d.survol].g == APP && !apps[d.el[d.survol].app].fen.empty() && !voletOuvert() && !fenetreApercus() && !g_menuOuvert && d.appui < 0) ouvrirApercus(d, d.el[d.survol]);
            return 0;
        case WM_ZONE:
            if (w == ABN_FULLSCREENAPP) verifierPleinEcran();
            return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static LRESULT CALLBACK procBord(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_MOUSEMOVE) if (Dock* d = (Dock*)GetWindowLongPtrW(h, GWLP_USERDATA)) {
        if (d->voulueCachee) {
            d->voulueCachee = false;
            SetWindowPos(d->w, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            animer(*d);
            // si la souris repart sans passer sur la barre, elle se recache
            SetTimer(h, 1, 1500, nullptr);
        }
    }
    if (m == WM_TIMER) if (Dock* d = (Dock*)GetWindowLongPtrW(h, GWLP_USERDATA)) {
        POINT p;
        GetCursorPos(&p);
        if (d->survol < 0 && !voletOuvert() && p.y < d->mon.bottom - 4) { KillTimer(h, 1); if (actifB(L"dock.autoMasque")) { d->voulueCachee = true; d->survolDepuis = 0; animer(*d); } }
    }
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    return DefWindowProcW(h, m, w, l);
}

// ------------------------------------------- Volets : lanceur et centre de contrôle
struct ZoneV { RECT r; std::function<void()> clic; std::function<void(float)> glisse; std::wstring nom; float v; };
static std::wstring g_nomV;  // nom et valeur de la prochaine zone, pour les lecteurs d'écran
static float g_valV = -1;
static void nommer(const std::wstring& n, float v = -1) { g_nomV = n; g_valV = v; }
struct Tuile { std::wstring nom, cible; Image ic; int etat = 0; };  // 0 : icône pas encore demandée, 1 : demandée, 2 : reçue
static struct {
    HWND w = nullptr, retour = nullptr;  // retour : fenêtre à remettre devant en fermant
    int quoi = 0, l = 0, h = 0, m = 0, H = 0, choix = 0, total = 0, foc = -1, nSons = 0;  // H : hauteur maximale, h : hauteur du moment
    int haut = 0;                 // où commence le panneau dans l'image
    float ech = 1, x = 0, al = 1, dt = 0;
    POINT pos{};
    bool sale = false, bouge = false;
    Ressort ouv, defil, pMusique, pLumiere, pSons;
    float butDefil = 0;
    Image fond, plaque, im;
    Dib* surface = nullptr;
    float teinte = -1;
    int hPlaque = 0;
    Reglages r;
    std::map<std::wstring, float> lueur;
    std::vector<ZoneV> z;
    std::function<void(float)> glisse;
    RECT rg{};
    POINT cur{-1, -1};
    std::wstring recherche;
    std::vector<int> vues;
    std::vector<SonAppli> sons;
    HFONT titre = nullptr, gras = nullptr, normal = nullptr, petit = nullptr, sym = nullptr;
    Dock* d = nullptr;
    ULONGLONG ferme = 0;
    int fermeQuoi = 0;
} V;
static std::vector<Tuile> g_applis;   // gardées d'une ouverture à l'autre ; les icônes sont rendues après une minute
static bool g_applisPretes = false;
struct Fantome { HWND w; POINT p; float x; std::shared_ptr<Dib> s; };  // panneau fermé, le temps de s'effacer
static std::vector<Fantome> fantomes;
static int voletOuvert() { return V.w ? V.quoi : 0; }

static std::vector<Tuile> lireApplis() {  // dans le fil de travail
    std::vector<Tuile> r;
    Com<IShellItem> dossier;
    Com<IEnumShellItems> en;
    if (SUCCEEDED(SHCreateItemFromParsingName(L"shell:AppsFolder", nullptr, IIDP(dossier))) && dossier.p && SUCCEEDED(dossier->BindToHandler(nullptr, BHID_EnumItems, IIDP(en))) && en.p) {
        Com<IShellItem> i;
        while (en->Next(1, &i, nullptr) == S_OK) {
            PWSTR n = nullptr, c = nullptr;
            if (SUCCEEDED(i->GetDisplayName(SIGDN_NORMALDISPLAY, &n)) && SUCCEEDED(i->GetDisplayName(SIGDN_PARENTRELATIVEPARSING, &c))) r.push_back({n, std::wstring(L"shell:AppsFolder\\") + c, {}, 0});
            CoTaskMemFree(n);
            CoTaskMemFree(c);
        }
    }
    if (r.empty()) {  // secours : raccourcis du menu Démarrer
        std::function<void(const std::wstring&, int)> lire = [&](const std::wstring& d, int prof) {
            WIN32_FIND_DATAW f;
            HANDLE h = FindFirstFileW((d + L"\\*").c_str(), &f);
            if (h == INVALID_HANDLE_VALUE) return;
            do {
                std::wstring n = f.cFileName;
                if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (n[0] != L'.' && prof < 4) lire(d + L"\\" + n, prof + 1); }
                else if (n.size() > 4 && minuscules(n.substr(n.size() - 4)) == L".lnk") r.push_back({n.substr(0, n.size() - 4), d + L"\\" + n, {}, 0});
            } while (FindNextFileW(h, &f));
            FindClose(h);
        };
        for (auto id : {&FOLDERID_Programs, &FOLDERID_CommonPrograms}) { PWSTR p = nullptr; if (SUCCEEDED(SHGetKnownFolderPath(*id, 0, nullptr, &p))) { lire(p, 0); CoTaskMemFree(p); } }
    }
    std::sort(r.begin(), r.end(), [](const Tuile& a, const Tuile& b) { return CompareStringEx(LOCALE_NAME_USER_DEFAULT, NORM_IGNORECASE, a.nom.c_str(), -1, b.nom.c_str(), -1, nullptr, nullptr, 0) == CSTR_LESS_THAN; });
    return r;
}
static void filtrer();
static void chargerApplis() {
    static ULONGLONG quand;
    if (quand && GetTickCount64() - quand < 5000) return;
    quand = GetTickCount64();
    enFond([] {
        auto n = std::make_shared<std::vector<Tuile>>(lireApplis());
        auDessin([n] {
            bool pareil = g_applisPretes && n->size() == g_applis.size();
            for (size_t i = 0; pareil && i < n->size(); i++) pareil = (*n)[i].cible == g_applis[i].cible && (*n)[i].nom == g_applis[i].nom;
            g_applisPretes = true;
            if (pareil) return;
            std::map<std::wstring, Tuile*> la;
            for (auto& t : g_applis) la[t.cible] = &t;
            for (auto& t : *n) if (auto i = la.find(t.cible); i != la.end()) { t.ic = std::move(i->second->ic); t.etat = i->second->etat; }
            g_applis = std::move(*n);
            if (voletOuvert() == 1) { filtrer(); afficherVolet(); }
        });
    }, true);
}
static void demanderIcone(Tuile& t, int c) {
    t.etat = 1;
    std::wstring cible = t.cible;
    enFond([cible, c] {
        auto i = std::make_shared<Image>(iconeCoquille(cible, c));
        App a;
        if (!i->l && cible.rfind(L"shell:", 0) != 0 && lireRaccourci(cible, a)) *i = iconeFichier(a.exe, c);
        auDessin([cible, i] {
            for (auto& t : g_applis) if (t.cible == cible && t.etat == 1) { t.ic = std::move(*i); t.etat = 2; break; }
            afficherVolet();
        });
    }, true);
}
static void oublierIcones() {
    if (voletOuvert() == 1 || !V.ferme || GetTickCount64() - V.ferme < 60000) return;
    V.ferme = 0;
    for (auto& t : g_applis) { t.ic = Image(); t.etat = 0; }
}
static void chargerSons() {
    enFond([] {
        auto n = std::make_shared<std::vector<SonAppli>>(sonsParAppli());
        auDessin([n] { if (voletOuvert() == 2 && !V.glisse && !n->empty()) { V.sons = std::move(*n); afficherVolet(); } });
    }, true);
}
static void preparerVolet(int quoi) { if (quoi == 1) chargerApplis(); }  // la souris approche du bouton : on prend de l'avance
static void filtrer() {
    V.vues.clear();
    std::wstring q = minuscules(V.recherche);
    for (int passe = 0; passe < 2; passe++)  // d'abord les noms qui commencent par la recherche
        for (size_t i = 0; i < g_applis.size(); i++) {
            size_t p = minuscules(g_applis[i].nom).find(q);
            if (passe == 0 ? p == 0 : p != std::wstring::npos && p > 0) V.vues.push_back((int)i);
        }
    V.choix = 0;
    V.butDefil = 0;
    V.defil.poser(0);
}
static bool surV(const RECT& r) { return PtInRect(&r, V.cur); }
static float lueurV(const RECT& r, const std::wstring& cle) {  // 0 à 1 : éclairage progressif au passage de la souris
    float but = surV(r) && !V.glisse ? 1.f : 0.f;
    auto i = V.lueur.find(cle);
    if (i == V.lueur.end()) { if (but == 0) return 0; i = V.lueur.emplace(cle, 0.f).first; }
    float& f = i->second;
    f += (but - f) * (1 - std::exp(-V.dt / (but > f ? .035f : .09f)));
    if (std::fabs(but - f) < .02f) f = but; else V.bouge = true;
    float v = f;
    if (v == 0) V.lueur.erase(i);
    return v;
}
static void paveV(Image& im, float x, float y, float l, float h, float r, COLORREF c, float a, float li = 0) { pave(im, x, y, l, h, r, c, a * V.al, li * V.al, V.ech); }
static void texteV(Image& im, const std::wstring& t, RECT r, HFONT f, COLORREF c, UINT o = DT_LEFT) { ecrireImage(im, t, r, f, c, o, V.al); }
static void zoneV(RECT r, std::function<void()> f, std::function<void(float)> g = nullptr) { V.z.push_back({r, f, g, g_nomV, g_valV}); nommer(L""); }
static void lancerChoix() { if (V.choix < (int)V.vues.size()) { std::wstring c = g_applis[V.vues[V.choix]].cible; fermerVolet(); lancer(c); } }
static bool confirmer(const wchar_t* t) { return MessageBoxW(nullptr, t, L"WinShift", MB_OKCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2 | MB_TOPMOST | MB_SETFOREGROUND) == IDOK; }
static void alimentation(Image& im, float x, float y, float larg, COLORREF tx) {
    float e = V.ech, l = (larg - 3 * 8 * e) / 4;
    const wchar_t *N[] = {tr(L"Verrouiller"), tr(L"Veille"), tr(L"Redémarrer"), tr(L"Éteindre")};
    for (int i = 0; i < 4; i++) {
        RECT r{(LONG)(x + i * (l + 8 * e)), (LONG)y, (LONG)(x + i * (l + 8 * e) + l), (LONG)(y + 34 * e)};
        paveV(im, (float)r.left, (float)r.top, l, 34 * e, 11 * e, pal.trait, .10f + .10f * lueurV(r, N[i]), .10f);
        ecrireImage(im, N[i], r, V.petit, tx, DT_CENTER);
        nommer(N[i]);
        zoneV(r, [i] {
            fermerVolet();
            if (i == 0) LockWorkStation();
            if (i == 1) SetSuspendState(FALSE, FALSE, FALSE);
            if (i == 2 && confirmer(tr(L"Redémarrer le PC maintenant ?\nEnregistrez votre travail avant."))) lancer(L"shutdown.exe", L"/r /t 0");
            if (i == 3 && confirmer(tr(L"Éteindre le PC maintenant ?\nEnregistrez votre travail avant."))) lancer(L"shutdown.exe", L"/s /t 0");
        });
    }
}
static void reglerSon(const std::wstring& nom, float v) {  // un seul envoi à la fois, avec la dernière valeur
    static CRITICAL_SECTION cs;
    static std::map<std::wstring, float> voulus;
    static bool pret;
    if (!pret) { pret = true; InitializeCriticalSection(&cs); }
    EnterCriticalSection(&cs);
    bool attend = !voulus.empty();
    voulus[nom] = v;
    LeaveCriticalSection(&cs);
    if (!attend) enFond([] {
        EnterCriticalSection(&cs);
        auto t = std::move(voulus);
        voulus.clear();
        LeaveCriticalSection(&cs);
        for (auto& s : t) reglerSonAppli(s.first, s.second);
    }, true);
}
static void curseur(Image& im, float x, float y, float l, float h, float v, COLORREF c, std::function<void(float)> f) {
    paveV(im, x, y, l, h, h / 2, pal.trait, .16f);
    if (v > 0) paveV(im, x, y, std::max(h, l * v), h, h / 2, c, .95f);
    zoneV({(LONG)x, (LONG)(y - 4 * V.ech), (LONG)(x + l), (LONG)(y + h + 4 * V.ech)}, nullptr, f);
}
static void peindreLanceur(Image& im) {
    float e = V.ech, x = V.m + 20 * e, y = V.haut + 18 * e, l = V.l - 40 * e;
    COLORREF tx = pal.texte;
    pave(im, x, y, l, 40 * e, 13 * e, pal.trait, .12f, .14f, e);
    ecrireImage(im, V.recherche.empty() ? tr(L"Rechercher une appli") : V.recherche, {(LONG)(x + 16 * e), (LONG)y, (LONG)(x + l - 16 * e), (LONG)(y + 40 * e)}, V.normal, V.recherche.empty() ? pal.grise : tx);
    if (!V.recherche.empty()) pave(im, x + 18 * e + std::min((float)largeurTexte(V.recherche, V.normal), l - 40 * e), y + 11 * e, 1.6f * e, 18 * e, e, reg.survol, 1);
    y += 54 * e;
    int col = 6, larg = (int)(l / col), haut = (int)(92 * e), vis = (int)(V.haut + V.h - 66 * e - y);
    V.total = ((int)V.vues.size() + col - 1) / col * haut;
    float max = (float)std::max(0, V.total - vis);
    V.butDefil = std::clamp(V.butDefil, 0.f, max);
    int defil = (int)(std::clamp(V.defil.x, 0.f, max) + .5f), haut0 = (int)y, bas0 = haut0 + vis;
    // Les tuiles à moitié sorties débordent : on garde ce qu'il y a au-dessus et au-dessous pour le remettre ensuite
    int a0 = std::max(0, haut0 - haut), b1 = std::min(im.h, bas0 + haut);
    std::vector<uint32_t> dessus(&im.p[(size_t)a0 * im.l], &im.p[0] + (size_t)haut0 * im.l), dessous(&im.p[(size_t)bas0 * im.l], &im.p[0] + (size_t)b1 * im.l);
    for (size_t k = 0; k < V.vues.size(); k++) {
        int cx = (int)x + (int)(k % col) * larg, cy = (int)y + (int)(k / col) * haut - defil;
        if (cy + haut <= haut0 || cy >= bas0) continue;

        Tuile& t = g_applis[V.vues[k]];
        RECT r{cx, std::max(cy, haut0), cx + larg, std::min(cy + haut, bas0)};
        bool ch = (int)k == V.choix && !V.recherche.empty();
        if (float s = lueurV(r, t.cible); s > 0 || ch) pave(im, cx + 3 * e, cy + 2 * e, larg - 6 * e, haut - 4 * e, 14 * e, ch ? reg.survol : pal.trait, ch ? .55f : .13f * s, ch ? .12f : .12f * s, e);
        int c = (int)(42 * e);
        if (!t.etat && V.ouv.x == 1) demanderIcone(t, c);  // une fois ouvert : l'ouverture reste fluide
        if (t.ic.l) collerLisse(im, t.ic, cx + (larg - c) / 2.f, cy + 12 * e, (float)c);
        else pave(im, cx + (larg - c) / 2.f, cy + 12 * e, (float)c, (float)c, 11 * e, pal.trait, .16f);
        ecrireImage(im, t.nom, {(LONG)(cx + 7 * e), (LONG)(cy + 59 * e), (LONG)(cx + larg - 7 * e), (LONG)(cy + 82 * e)}, V.petit, tx, DT_CENTER);
        std::wstring cb = t.cible;
        nommer(t.nom);
        zoneV(r, [cb] { fermerVolet(); lancer(cb); });
    }
    std::copy(dessus.begin(), dessus.end(), &im.p[(size_t)a0 * im.l]);
    std::copy(dessous.begin(), dessous.end(), &im.p[(size_t)bas0 * im.l]);
    if (V.vues.empty() && g_applisPretes) ecrireImage(im, tr(L"Aucune appli ne correspond."), {(LONG)x, (LONG)y, (LONG)(x + l), (LONG)(y + 40 * e)}, V.normal, pal.grise, DT_CENTER);
    if (V.total > vis) pave(im, V.m + V.l - 11 * e, y + (vis - vis * vis / (float)V.total) * V.defil.x / std::max(1, V.total - vis), 4 * e, vis * vis / (float)V.total, 2 * e, pal.trait, .35f);
    alimentation(im, x, V.haut + V.h - 52 * e, l, tx);
}
static bool modeSombre() { DWORD v = 1, t = sizeof v; RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &v, &t); return !v; }
static void basculerSombre() {
    DWORD v = modeSombre();
    for (auto n : {L"AppsUseLightTheme", L"SystemUsesLightTheme"}) RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", n, REG_DWORD, &v, sizeof v);
    DWORD_PTR r;
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"ImmersiveColorSet", SMTO_ABORTIFHUNG, 200, &r);
}
// Une section arrive : le panneau s'agrandit d'abord, elle s'éclaire ensuite
static float apparait(float t) { return std::clamp((t - .35f) / .65f, 0.f, 1.f); }
static void peindreCentre(Image& im) {
    float e = V.ech, x = V.m + 18 * e, y = V.haut + 18 * e, l = V.l - 36 * e, g = 10 * e;
    COLORREF tx = pal.texte;
    auto tuile = [&](int c, int n, float h, const wchar_t* t, const std::wstring& s, bool on, std::function<void()> f) {
        float w = (l - (n - 1) * g) / n, X = x + c * (w + g);
        RECT r{(LONG)X, (LONG)y, (LONG)(X + w), (LONG)(y + h)};
        paveV(im, X, y, w, h, 15 * e, on ? reg.survol : pal.trait, on ? .92f : .11f + .09f * lueurV(r, t), .13f);
        texteV(im, t, {(LONG)(X + 12 * e), (LONG)(y + (s.empty() ? 0 : 9 * e)), (LONG)(X + w - 8 * e), (LONG)(y + (s.empty() ? h : 29 * e))}, V.gras, on ? BLANC : tx, s.empty() ? DT_CENTER : DT_LEFT);
        nommer(s.empty() ? std::wstring(t) + (on ? std::wstring(L", ") + tr(L"allumé") : L"") : std::wstring(t) + L", " + s);
        if (!s.empty()) texteV(im, s, {(LONG)(X + 12 * e), (LONG)(y + 28 * e), (LONG)(X + w - 8 * e), (LONG)(y + 46 * e)}, V.petit, on ? BLANC : pal.grise);
        zoneV(r, f);
    };
    auto page = [](const wchar_t* u) { return [u] { fermerVolet(); lancer(u); }; };
    bool net = g_reseau;
    tuile(0, 2, 54 * e, tr(L"Réseau"), net ? tr(L"Connecté") : tr(L"Hors ligne"), net, page(L"ms-settings:network-status"));
    tuile(1, 2, 54 * e, tr(L"Bluetooth"), tr(L"Réglages"), false, page(L"ms-settings:bluetooth"));
    y += 54 * e + g;
    bool so = modeSombre();
    tuile(0, 3, 40 * e, tr(L"Sombre"), L"", so, [] { basculerSombre(); });
    tuile(1, 3, 40 * e, tr(L"Capture"), L"", false, page(L"ms-screenclip:"));
    tuile(2, 3, 40 * e, tr(L"Réglages"), L"", false, page(L"ms-settings:"));
    y += 40 * e + g;
    auto mu = musique();
    V.al = apparait(V.pMusique.x);
    if (mu->la && V.al > 0) {
        paveV(im, x, y, l, 66 * e, 15 * e, pal.trait, .11f, .13f);
        float tx0 = x + 12 * e;
        if (mu->pochette.l) { collerLisse(im, mu->pochette, x + 9 * e, y + 9 * e, 48 * e, V.al, 9 * e); tx0 += 56 * e; }
        texteV(im, mu->titre, {(LONG)tx0, (LONG)(y + 13 * e), (LONG)(x + l - 96 * e), (LONG)(y + 33 * e)}, V.gras, tx);
        texteV(im, mu->artiste, {(LONG)tx0, (LONG)(y + 33 * e), (LONG)(x + l - 96 * e), (LONG)(y + 51 * e)}, V.petit, pal.grise);
        for (int i = 0; i < 3; i++) {
            float cx = x + l - (78 - i * 29) * e, cy = y + 33 * e;
            if (i == 1 && mu->joue) { paveV(im, cx - 5 * e, cy - 6 * e, 3.4f * e, 12 * e, e, tx, 1); paveV(im, cx + 1.6f * e, cy - 6 * e, 3.4f * e, 12 * e, e, tx, 1); }
            else triangle(im, cx, cy, (i == 1 ? 9 : 7) * e, i ? 1 : -1, tx);
            nommer(i == 0 ? tr(L"Morceau précédent") : i == 1 ? tr(L"Lecture ou pause") : tr(L"Morceau suivant"));
            zoneV({(LONG)(cx - 14 * e), (LONG)(cy - 16 * e), (LONG)(cx + 14 * e), (LONG)(cy + 16 * e)}, [i] { commanderMusique(i == 0 ? M_PRECEDENT : i == 1 ? M_LECTURE : M_SUIVANT); });
        }
        y += (66 * e + g) * V.pMusique.x;
    }
    V.al = 1;
    paveV(im, x, y, l, 62 * e, 15 * e, pal.trait, .11f, .13f);
    texteV(im, g_volume < 0 ? tr(L"Aucune sortie audio") : g_muet ? tr(L"Son coupé") : tr(L"Volume"), {(LONG)(x + 14 * e), (LONG)(y + 8 * e), (LONG)(x + l - 60 * e), (LONG)(y + 28 * e)}, V.gras, tx);
    if (g_volume >= 0) {
        texteV(im, std::to_wstring((int)(g_volume * 100 + .5f)) + L" %", {(LONG)(x + l - 80 * e), (LONG)(y + 8 * e), (LONG)(x + l - 14 * e), (LONG)(y + 28 * e)}, V.petit, pal.grise, DT_RIGHT);
        nommer(tr(L"Couper ou remettre le son"));
        zoneV({(LONG)x, (LONG)y, (LONG)(x + l), (LONG)(y + 30 * e)}, [] { couperSon(); });
        nommer(tr(L"Volume"), g_volume);
        curseur(im, x + 14 * e, y + 36 * e, l - 28 * e, 14 * e, g_muet ? 0 : g_volume, reg.survol, [](float v) { changerVolume(v); });
    }
    y += 62 * e + g;
    V.al = apparait(V.pLumiere.x);
    if (V.al > 0) {
        int v = std::max(0, g_lumiere.load());
        paveV(im, x, y, l, 62 * e, 15 * e, pal.trait, .11f, .13f);
        texteV(im, tr(L"Luminosité"), {(LONG)(x + 14 * e), (LONG)(y + 8 * e), (LONG)(x + l - 60 * e), (LONG)(y + 28 * e)}, V.gras, tx);
        texteV(im, std::to_wstring(v) + L" %", {(LONG)(x + l - 80 * e), (LONG)(y + 8 * e), (LONG)(x + l - 14 * e), (LONG)(y + 28 * e)}, V.petit, pal.grise, DT_RIGHT);
        nommer(tr(L"Luminosité"), v / 100.f);
        curseur(im, x + 14 * e, y + 36 * e, l - 28 * e, 14 * e, v / 100.f, RGB(255, 190, 80), reglerLumiere);
        y += (62 * e + g) * V.pLumiere.x;
    }
    V.al = apparait(V.pSons.x);
    if (!V.sons.empty() && V.al > 0) {
        float h = (V.sons.size() * 27 + 16) * e;
        paveV(im, x, y, l, h, 15 * e, pal.trait, .11f, .13f);
        for (size_t i = 0; i < V.sons.size(); i++) {
            float cy = y + (10 + i * 27) * e;
            texteV(im, V.sons[i].nom, {(LONG)(x + 14 * e), (LONG)cy, (LONG)(x + 126 * e), (LONG)(cy + 22 * e)}, V.petit, tx);
            nommer(V.sons[i].nom, V.sons[i].volume);
            curseur(im, x + 132 * e, cy + 6 * e, l - 146 * e, 10 * e, V.sons[i].muet ? 0 : V.sons[i].volume, pal.clair ? RGB(90, 98, 112) : RGB(235, 238, 243), [i](float v) { if (i < V.sons.size()) { V.sons[i].volume = v; V.sons[i].muet = false; reglerSon(V.sons[i].nom, v); } });
        }
        y += (h + g) * V.pSons.x;
    }
    V.al = 1;
    alimentation(im, x, V.haut + V.h - 52 * e, l, tx);
}
static void peindreIcones(Image& im) {
    float e = V.ech, x = V.m + 12 * e, y = V.haut + 12 * e, c = 44 * e;
    auto v = iconesVisibles();
    std::wstring nom;
    for (size_t k = 0; k < v.size(); k++) {
        float cx = x + (k % 6) * c, cy = y + (k / 6) * c;
        RECT r{(LONG)cx, (LONG)cy, (LONG)(cx + c), (LONG)(cy + c)};
        float sv = lueurV(r, std::to_wstring(v[k]));
        pave(im, cx + 2 * e, cy + 2 * e, c - 4 * e, c - 4 * e, 11 * e, pal.trait, .16f * sv, .12f * sv, e);
        if (surV(r)) nom = icones[v[k]].nom;
        dessinerIcone(im, icones[v[k]], cx + c / 2 - 11 * e, cy + c / 2 - 11 * e, 22 * e);
        int i = v[k];
        nommer(icones[i].nom);
        zoneV(r, [i] { clicIcone(i, WM_LBUTTONUP); fermerVolet(); });
    }
    if (v.empty()) nom = tr(L"Aucune icône pour l'instant.");
    ecrireImage(im, nom, {(LONG)(x + 6 * e), (LONG)(V.haut + V.h - 34 * e), (LONG)(V.m + V.l - 14 * e), (LONG)(V.haut + V.h - 10 * e)}, V.petit, pal.grise);
}
static float hauteurCentre(float mu, float lu, float so) { return (36 + 54 + 10 + 40 + 10 + 62 + 10 + 34 + 72 * lu + 76 * mu + (V.nSons ? (V.nSons * 27 + 26) * so : 0)) * V.ech; }
static std::vector<ElementAcces> accesVolet() {
    std::vector<ElementAcces> r;
    RECT f;
    GetWindowRect(V.w, &f);
    for (size_t i = 0; i < V.z.size(); i++) {
        ZoneV& z = V.z[i];
        ElementAcces e;
        e.nom = z.nom;
        e.ecran = z.r;
        OffsetRect(&e.ecran, f.left, f.top);
        if (z.v >= 0) { e.role = ROLE_SYSTEM_SLIDER; e.valeur = std::to_wstring((int)(z.v * 100 + .5f)) + L" %"; }
        if ((int)i == V.foc) e.etat = STATE_SYSTEM_FOCUSED;
        e.agir = z.clic;
        r.push_back(e);
    }
    return r;
}
static void placerVolet() {  // position et transparence seules : rien à redessiner
    if (!V.surface || !*V.surface) return;
    POINT s{}, p{V.pos.x, V.pos.y + (LONG)((1 - V.ouv.x) * 16 * V.ech + .5f)};
    SIZE z{V.surface->l, V.surface->h};
    BLENDFUNCTION f{AC_SRC_OVER, 0, (BYTE)(255 * std::clamp(V.ouv.x, 0.f, 1.f)), AC_SRC_ALPHA};
    UpdateLayeredWindow(V.w, nullptr, &p, &z, V.surface->dc, &s, 0, &f, ULW_ALPHA);
}
static void afficherVolet() { if (V.w) { V.sale = true; demanderImages(); } }
static void dessinerVolet() {
    V.sale = V.bouge = false;
    if (V.quoi == 2) V.h = std::min((int)hauteurCentre(V.pMusique.x, V.pLumiere.x, V.pSons.x), V.H);
    V.haut = V.m + V.H - V.h;
    if (V.hPlaque != V.h) {  // l'ombre et le verre suivent la hauteur du panneau
        V.hPlaque = V.h;
        verre(V.fond, V.plaque, V.m, V.l, V.h, V.ech, V.r, palette(V.r), true, 0, V.H - V.h, V.teinte);
    }
    Image& im = V.im;
    im.taille(V.l + 2 * V.m, V.H + 2 * V.m);
    std::copy(V.plaque.p.begin(), V.plaque.p.end(), im.p.begin() + (size_t)(V.H - V.h) * im.l);
    V.z.clear();
    if (V.quoi == 1) peindreLanceur(im); else if (V.quoi == 3) peindreIcones(im); else peindreCentre(im);
    if (V.foc >= (int)V.z.size()) V.foc = -1;
    if (V.foc >= 0) {  // repère de la navigation au clavier
        RECT q = V.z[V.foc].r;
        for (int i = 0; i < 2; i++) pave(im, q.left - (1.f + i) * V.ech, q.top - (1.f + i) * V.ech, q.right - q.left + (2 + 2 * i) * V.ech, q.bottom - q.top + (2 + 2 * i) * V.ech, 12 * V.ech, BLANC, 0, .95f, V.ech);
    }
    if (!V.surface) V.surface = new Dib(im.l, im.h);
    if (!*V.surface) return;
    std::copy(im.p.begin(), im.p.end(), V.surface->bits);
    GdiFlush();
    placerVolet();
}
static bool avancerVolet(float dt) {
    if (!V.w) return false;
    bool encore = false, taille = false;
    if (V.ouv.avancer(1, dt, 26)) { encore = true; if (V.quoi == 1 && V.ouv.x == 1) V.sale = true; if (!V.sale) placerVolet(); }
    if (V.quoi == 1) { if (V.defil.avancer(V.butDefil, dt, 24, .3f)) { encore = true; V.sale = true; } }
    if (V.quoi == 2) {
        taille |= V.pMusique.avancer(musique()->la ? 1.f : 0.f, dt, 22);
        taille |= V.pLumiere.avancer(g_lumiere >= 0 ? 1.f : 0.f, dt, 22);
        if (V.sons.size() && !V.nSons) V.nSons = (int)V.sons.size();
        taille |= V.pSons.avancer(V.sons.empty() ? 0.f : 1.f, dt, 22);
    }
    V.dt = dt;
    if (V.sale || V.bouge || taille) dessinerVolet();
    return encore || taille || V.bouge;
}
static bool avancerFantomes(float dt) {
    for (size_t i = fantomes.size(); i-- > 0;) {
        Fantome& f = fantomes[i];
        f.x -= dt / .12f;
        if (f.x <= 0) { DestroyWindow(f.w); fantomes.erase(fantomes.begin() + i); continue; }
        BLENDFUNCTION b{AC_SRC_OVER, 0, (BYTE)(255 * f.x * f.x), AC_SRC_ALPHA};
        POINT s{}, p{f.p.x, f.p.y + (LONG)((1 - f.x) * 10)};
        SIZE z{f.s->l, f.s->h};
        UpdateLayeredWindow(f.w, nullptr, &p, &z, f.s->dc, &s, 0, &b, ULW_ALPHA);
    }
    return !fantomes.empty();
}
static void fermerVolet() {
    if (!V.w) return;
    HWND w = V.w;
    V.w = nullptr;
    V.ferme = GetTickCount64();
    V.fermeQuoi = V.quoi;
    if (GetCapture() == w) ReleaseCapture();
    if (GetForegroundWindow() == w && IsWindow(V.retour)) SetForegroundWindow(V.retour);
    SetWindowLongPtrW(w, GWL_EXSTYLE, GetWindowLongPtrW(w, GWL_EXSTYLE) | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE);
    if (V.ouv.x > .1f && V.surface && *V.surface) { fantomes.push_back({w, V.pos, std::min(1.f, V.ouv.x), std::shared_ptr<Dib>(V.surface)}); demanderImages(); }
    else { delete V.surface; DestroyWindow(w); }
    for (HFONT* f : {&V.titre, &V.gras, &V.normal, &V.petit, &V.sym}) jeterPolice(*f);
    V.plaque = Image(); V.fond = Image(); V.im = Image();  // mémoire rendue à Windows
    V.surface = nullptr;
    V.vues = {}; V.sons = {}; V.z = {}; V.glisse = nullptr;
    V.lueur.clear();
    V.recherche.clear();
    if (V.quoi == 2) suivreLumiere(false, nullptr, nullptr);
    if (V.d && actifB(L"dock.autoMasque") && V.d->survol < 0) { V.d->voulueCachee = true; V.d->survolDepuis = 0; animer(*V.d); }
}
static LRESULT CALLBACK procVolet(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (h != V.w) return DefWindowProcW(h, m, w, l);
    switch (m) {
        case WM_GETOBJECT: { LRESULT r; if (repondreAcces(h, w, l, V.quoi == 1 ? tr(L"Applications") : V.quoi == 3 ? tr(L"Icônes cachées") : tr(L"Centre de contrôle"), accesVolet, r)) return r; break; }
        case WM_RBUTTONUP: if (V.quoi == 3) { V.cur = {GET_X_LPARAM(l), GET_Y_LPARAM(l)}; auto v = iconesVisibles(); for (size_t k = 0; k < V.z.size() && k < v.size(); k++) if (surV(V.z[k].r)) { clicIcone(v[k], WM_RBUTTONUP); fermerVolet(); break; } } return 0;
        case WM_ACTIVATE: if (LOWORD(w) == WA_INACTIVE) PostMessageW(h, WM_APP, 0, 0); return 0;
        case WM_APP: fermerVolet(); return 0;
        case WM_MOUSEMOVE: {
            V.cur = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            if (V.glisse) { V.glisse(std::clamp((V.cur.x - V.rg.left) / (float)(V.rg.right - V.rg.left), 0.f, 1.f)); afficherVolet(); return 0; }
            TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0};
            TrackMouseEvent(&t);
            static int avant = -1;
            int i = -1;
            for (size_t k = 0; k < V.z.size(); k++) if (surV(V.z[k].r)) i = (int)k;
            if (i != avant) { avant = i; afficherVolet(); }
            return 0;
        }
        case WM_MOUSELEAVE: V.cur = {-1, -1}; afficherVolet(); return 0;
        case WM_LBUTTONDOWN:
            V.cur = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            for (size_t k = V.z.size(); k-- > 0;) if (surV(V.z[k].r) && V.z[k].glisse) { V.glisse = V.z[k].glisse; V.rg = V.z[k].r; SetCapture(h); SendMessageW(h, WM_MOUSEMOVE, w, l); break; }
            return 0;
        case WM_LBUTTONUP:
            V.cur = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            if (V.glisse) { V.glisse = nullptr; ReleaseCapture(); toutAfficher(); return 0; }
            for (size_t k = V.z.size(); k-- > 0;) if (surV(V.z[k].r) && V.z[k].clic) { auto f = V.z[k].clic; f(); afficherVolet(); break; }
            return 0;
        case WM_MOUSEWHEEL: V.butDefil = std::max(0.f, V.butDefil - GET_WHEEL_DELTA_WPARAM(w) * 92 * V.ech / 120); afficherVolet(); return 0;
        case WM_CHAR:
            if (V.quoi != 1) return 0;
            if (w == 8) { if (!V.recherche.empty()) V.recherche.pop_back(); }
            else if (w >= 32 && V.recherche.size() < 40) V.recherche += (wchar_t)w;
            else return 0;
            V.foc = -1;
            filtrer();
            afficherVolet();
            return 0;
        case WM_KEYDOWN: {
            if (w == VK_ESCAPE) { fermerVolet(); return 0; }
            if (w == VK_TAB && !V.z.empty()) {
                int n = (int)V.z.size(), p = GetKeyState(VK_SHIFT) < 0 ? -1 : 1;
                V.foc = V.foc < 0 ? (p > 0 ? 0 : n - 1) : (V.foc + p + n) % n;
                afficherVolet();
                NotifyWinEvent(EVENT_OBJECT_FOCUS, h, OBJID_CLIENT, V.foc + 1);
                return 0;
            }
            if (V.foc >= 0 && V.foc < (int)V.z.size()) {
                ZoneV z = V.z[V.foc];
                if ((w == VK_RETURN || (w == VK_SPACE && V.quoi != 1)) && z.clic) { z.clic(); afficherVolet(); return 0; }
                if (z.glisse && (w == VK_LEFT || w == VK_RIGHT)) { z.glisse(std::clamp(z.v + (w == VK_RIGHT ? .05f : -.05f), 0.f, 1.f)); afficherVolet(); toutAfficher(); return 0; }
            }
            if (V.quoi != 1) return 0;
            int n = (int)V.vues.size(), d = w == VK_RIGHT ? 1 : w == VK_LEFT ? -1 : w == VK_DOWN ? 6 : w == VK_UP ? -6 : 0;
            if (w == VK_RETURN) { lancerChoix(); return 0; }
            if (d && n) { V.choix = std::clamp(V.choix + d, 0, n - 1); int hl = (int)(92 * V.ech), y = V.choix / 6 * hl; V.butDefil = std::clamp(V.butDefil, y - 2.f * hl, (float)y); afficherVolet(); }
            return 0;
        }
    }
    return DefWindowProcW(h, m, w, l);
}
static void ouvrirVolet(int quoi, Dock& d, float x) {
    bool meme = V.w ? V.quoi == quoi : GetTickCount64() - V.ferme < 250 && V.fermeQuoi == quoi;  // reclic : on referme
    fermerVolet();
    fermerApercus();
    if (meme) { V.ferme = 0; return; }
    if (!fantomes.empty()) { for (auto& f : fantomes) DestroyWindow(f.w); fantomes.clear(); DwmFlush(); }  // l'ancien panneau ne doit pas être sur la photo
    HWND dev = GetForegroundWindow();
    V.retour = dev;
    V.quoi = quoi;
    V.d = &d;
    V.x = x;
    V.foc = -1;
    V.nSons = 0;
    if (quoi == 2) { suivreLumiere(true, d.ecran, g_principale); chargerSons(); }
    float e = V.ech = d.ech;
    auto c = [&](float t, int p) { return CreateFontW(-(int)(t * e + .5f), 0, 0, 0, p, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI"); };
    V.gras = c(13, 600); V.normal = c(14.5f, 400); V.petit = c(12, 400);
    V.m = (int)(26 * e);
    int place = (int)(d.r.bottom - d.bas - d.H - d.mon.top - 24 * e);
    if (quoi == 1) { V.l = (int)(640 * e); V.h = V.H = std::min(place, (int)(520 * e)); chargerApplis(); filtrer(); }
    else if (quoi == 3) { V.l = (int)(288 * e); V.h = V.H = std::min(place, (int)(((iconesVisibles().size() + 5) / 6 * 44 + 52) * e)); }
    else {
        V.l = (int)(350 * e);
        V.pMusique.poser(musique()->la ? 1.f : 0.f);
        V.pLumiere.poser(g_lumiere >= 0 ? 1.f : 0.f);
        V.pSons.poser(0);
        V.nSons = 5;  // de quoi accueillir la suite sans reprendre de photo de l'écran
        V.H = std::min(place, (int)hauteurCentre(1, 1, 1) + 1);
        V.nSons = 0;
        V.h = std::min(V.H, (int)hauteurCentre(V.pMusique.x, V.pLumiere.x, 0));
    }
    int X = std::clamp((int)(d.r.left + x) - V.l / 2, (int)(d.mon.left + 10 * e), (int)(d.mon.right - V.l - 10 * e)), Y = d.r.bottom - d.bas - d.H - (int)(12 * e) - V.H;
    Panneau p;
    p.ecran = {X, Y, X + V.l, Y + V.H};
    p.l = V.l; p.h = V.H; p.m = V.m;
    if (!capturer(p, V.fond)) V.fond.taille(V.l + 2 * V.m, V.H + 2 * V.m);
    V.r = reg;
    V.r.opacite = std::max(reg.opacite, 62); V.r.flou = std::max(reg.flou, 22); V.r.arrondi = 24; V.r.ombre = true;
    flouter(V.fond, (int)(V.r.flou * e / 2 + .5f));
    V.teinte = teinteLisible(V.fond, {V.m, V.m + V.H - V.h, V.m + V.l, V.m + V.H}, palette(V.r));
    V.hPlaque = 0;
    V.cur = {-1, -1};
    V.pos = {X - V.m, Y - V.m};
    V.ouv.poser(0);
    V.defil.poser(0);
    V.butDefil = 0;
    V.w = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, kVolet, L"WinShift", WS_POPUP, V.pos.x, V.pos.y, V.l + 2 * V.m, V.H + 2 * V.m, nullptr, nullptr, inst, nullptr);
    V.dt = 0;
    dessinerVolet();
    ShowWindow(V.w, SW_SHOW);
    SetForegroundWindow(V.w);
    demanderImages();
}

// --------------------------------------------------- Aperçus des fenêtres au survol
static struct {
    HWND w = nullptr;
    std::vector<HWND> f;
    std::vector<HTHUMBNAIL> t;
    float ech = 1;
    int l = 0, h = 0, haut = 0, survol = -1, cle = 0, X = 0, y = 0;
    Ressort x, monte, clarte;  // décalage horizontal, montée à l'ouverture, apparition des images
    HFONT p = nullptr;
    Dock* d = nullptr;
} A;
static HWND fenetreApercus() { return A.w; }
static void lacherMiniatures() { for (auto t : A.t) DwmUnregisterThumbnail(t); A.t.clear(); A.f.clear(); }
static void fermerApercus() {
    if (!A.w) return;
    lacherMiniatures();
    HWND w = A.w;
    A.w = nullptr;
    DestroyWindow(w);
    jeterPolice(A.p);
}
static bool avancerApercus(float dt) {
    if (!A.w) return false;
    bool b = A.x.avancer(0, dt, 30, .4f);
    b |= A.monte.avancer(0, dt, 30, .4f);
    if (b) SetWindowPos(A.w, nullptr, A.X + (int)std::lround(A.x.x), A.y + (int)std::lround(A.monte.x), 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    if (A.clarte.avancer(1, dt, 20)) {
        b = true;
        DWM_THUMBNAIL_PROPERTIES p{};
        p.dwFlags = DWM_TNP_OPACITY;
        p.opacity = (BYTE)(255 * std::clamp(A.clarte.x, 0.f, 1.f));
        for (auto t : A.t) DwmUpdateThumbnailProperties(t, &p);
    }
    return b;
}
static LRESULT CALLBACK procApercu(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (h != A.w) return DefWindowProcW(h, m, w, l);
    int marge = (int)(10 * A.ech), pas = A.l + marge;
    auto cible = [&](LPARAM q) { int i = (GET_X_LPARAM(q) - marge) / pas; return i >= 0 && i < (int)A.f.size() ? i : -1; };
    auto croix = [&](int i) { return RECT{marge + i * pas + A.l - (LONG)(24 * A.ech), marge, marge + i * pas + A.l, marge + A.haut}; };
    switch (m) {
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
        case WM_PAINT: {
            PAINTSTRUCT p;
            HDC ecran = BeginPaint(h, &p);
            RECT c;
            GetClientRect(h, &c);
            Dib image(std::max(1L, c.right), std::max(1L, c.bottom));  // tout est préparé à côté : pas de clignotement
            HDC dc = image.dc;
            HBRUSH b = CreateSolidBrush(RGB(26, 28, 36));
            FillRect(dc, &c, b);
            DeleteObject(b);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, BLANC);
            SelectObject(dc, A.p);
            for (size_t i = 0; i < A.f.size(); i++) {
                wchar_t t[128] = L"";
                GetWindowTextW(A.f[i], t, 128);
                RECT r{marge + (LONG)i * pas, marge, marge + (LONG)i * pas + A.l - (LONG)(26 * A.ech), marge + A.haut}, x = croix((int)i);
                if ((int)i == A.survol) { RECT q{marge + (LONG)i * pas - 4, marge - 4, marge + (LONG)i * pas + A.l + 4, c.bottom - marge + 4}; HBRUSH s = CreateSolidBrush(RGB(48, 54, 68)); FillRect(dc, &q, s); DeleteObject(s); }
                DrawTextW(dc, t, -1, &r, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
                DrawTextW(dc, L"×", 1, &x, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
            }
            BitBlt(ecran, 0, 0, c.right, c.bottom, dc, 0, 0, SRCCOPY);
            SelectObject(dc, GetStockObject(SYSTEM_FONT));
            EndPaint(h, &p);
            return 0;
        }
        case WM_ERASEBKGND: return 1;
        case WM_MOUSEMOVE: { int i = cible(l); if (i != A.survol) { A.survol = i; InvalidateRect(h, nullptr, FALSE); } return 0; }
        case WM_LBUTTONUP: {
            int i = cible(l);
            if (i < 0) return 0;
            HWND f = A.f[i];
            RECT x = croix(i);
            POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            if (PtInRect(&x, p)) PostMessageW(f, WM_CLOSE, 0, 0); else activer(f);
            fermerApercus();
            return 0;
        }
        case WM_TIMER: {  // fermeture quand la souris n'est plus ni sur l'aperçu ni sur la barre
            POINT p;
            RECT r;
            GetCursorPos(&p);
            GetWindowRect(h, &r);
            InflateRect(&r, (int)(12 * A.ech), (int)(14 * A.ech));
            if (!PtInRect(&r, p) && (!A.d || A.d->survol < 0)) fermerApercus();
            return 0;
        }
    }
    return DefWindowProcW(h, m, w, l);
}
static void ouvrirApercus(Dock& d, const El& q) {
    std::vector<HWND> f = apps[q.app].fen;
    if (f.empty()) { fermerApercus(); return; }
    if (A.w && A.cle == apps[q.app].cle && A.f == f) return;
    bool la = A.w != nullptr;  // déjà ouvert pour une autre appli : il glisse jusqu'ici
    lacherMiniatures();
    jeterPolice(A.p);
    A.cle = apps[q.app].cle;
    float e = A.ech = d.ech;
    int marge = (int)(10 * e), max = (int)((d.mon.right - d.mon.left - 40 * e) / (210 * e));
    if ((int)f.size() > max) f.resize(max);
    A.d = &d; A.f = f; A.l = (int)(200 * e); A.h = (int)(124 * e); A.haut = (int)(26 * e); A.survol = -1;
    A.p = CreateFontW(-(int)(12 * e), 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    int L = (int)f.size() * (A.l + marge) + marge, H = A.h + A.haut + 2 * marge;
    int x = std::clamp((int)(d.r.left + q.x + q.l / 2) - L / 2, (int)(d.mon.left + 8 * e), std::max((int)(d.mon.left + 8 * e), (int)(d.mon.right - L - 8 * e))), y = d.r.bottom - d.bas - d.H - (int)(d.ic * zoomR() / 100.f) - H - (int)(10 * e);
    if (la) {
        A.x.x += A.X - x;
        A.X = x; A.y = y;
        SetWindowPos(A.w, nullptr, x + (int)std::lround(A.x.x), y + (int)std::lround(A.monte.x), L, H, SWP_NOZORDER | SWP_NOACTIVATE);
        InvalidateRect(A.w, nullptr, FALSE);
    } else {
        A.X = x; A.y = y;
        A.x.poser(0);
        A.monte.poser(12 * e);
        A.w = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kApercu, L"", WS_POPUP, x, y + (int)A.monte.x, L, H, nullptr, nullptr, inst, nullptr);
        DWORD rond = 2, bordure = RGB(90, 96, 110);
        DwmSetWindowAttribute(A.w, 33, &rond, 4);
        DwmSetWindowAttribute(A.w, 34, &bordure, 4);
    }
    A.clarte.poser(0);
    for (size_t i = 0; i < f.size(); i++) {
        HTHUMBNAIL t = nullptr;
        if (FAILED(DwmRegisterThumbnail(A.w, f[i], &t))) continue;
        SIZE s{};
        DwmQueryThumbnailSourceSize(t, &s);
        float k = std::min(A.l / (float)std::max(1L, s.cx), A.h / (float)std::max(1L, s.cy));
        int w = (int)(s.cx * k), h = (int)(s.cy * k), X = marge + (int)i * (A.l + marge) + (A.l - w) / 2, Y = marge + A.haut + (A.h - h) / 2;
        DWM_THUMBNAIL_PROPERTIES p{};
        p.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE | DWM_TNP_OPACITY;
        p.rcDestination = {X, Y, X + w, Y + h};
        p.fVisible = TRUE;
        DwmUpdateThumbnailProperties(t, &p);
        A.t.push_back(t);
    }
    ShowWindow(A.w, SW_SHOWNOACTIVATE);
    SetTimer(A.w, 1, 150, nullptr);
    demanderImages();
}

// --------------------------------------------------------------- Une image
// Appelé à chaque rafraîchissement de l'écran tant que quelque chose bouge. Tout avance selon le temps écoulé.
static bool viser(float& a, float but, float dt, float duree, float fin = .01f) {
    if (a == but) return false;
    a += (but - a) * (1 - std::exp(-dt / duree));
    if (std::fabs(a - but) < fin) a = but;
    return true;
}
static void ranger(Dock& d) {  // une icône est glissée à la souris
    std::vector<El> e;
    std::vector<Pil> p;
    disposer(d, d.zoom.x, e, p);  // les places, sans les décalages
    if (d.appui < 0 || d.appui >= (int)e.size() || e[d.appui].g != APP) return;
    int de = e[d.appui].app;
    for (size_t i = 0; i < e.size(); i++) {
        if ((int)i == d.appui || e[i].g != APP || !apps[e[i].app].epingle || d.sourisX < e[i].x || d.sourisX >= e[i].x + e[i].l) continue;
        int vers = e[i].app, sens = vers > de ? 1 : -1;
        for (int k = de; k != vers; k += sens) { std::swap(apps[k], apps[k + sens]); apps[k].glisse.x += sens * (d.ic + val(L"dock.espace") * d.ech); }
        d.appui = (int)i;
        d.survol = (int)i;
        disposer(d, d.zoom.x, e, p);
        break;
    }
    El& q = e[d.appui];
    apps[q.app].glisse.poser(d.sourisX - q.x - q.l / 2);
}
static bool avancerDock(Dock& d, float dt) {
    if (d.plein) return false;
    bool encore = false, dessin = d.sale;
    if (d.saisie) {  // la disposition a changé sous la souris
        d.saisie = false;
        POINT p;
        GetCursorPos(&p);
        HWND f = WindowFromPoint(p);
        int i = f == d.w ? sousSouris(d, p.x - d.r.left, p.y - d.r.top) : -1;
        if (!d.glisse && i != d.survol) d.survol = i;
        if (f != d.w && f != d.bord && cacheAuto() && !voletOuvert() && !d.voulueCachee) { d.voulueCachee = true; d.survolDepuis = GetTickCount64(); SetTimer(d.w, 3, 460, nullptr); }
    }
    if (d.survol >= (int)d.el.size()) d.survol = -1;
    Genre g = d.survol >= 0 ? d.el[d.survol].g : TRAIT;
    if (d.sourisX >= 0) {  // l'effet loupe suit la souris avec un très léger retard qui gomme les à-coups
        if (d.xs < 0 || d.zoom.x < .02f) { if (d.xs != d.sourisX) { d.xs = (float)d.sourisX; dessin |= d.zoom.x > 0; } }
        else if (viser(d.xs, (float)d.sourisX, dt, .020f, .15f)) encore = dessin = true;
    }
    if (d.zoom.avancer(d.survol >= 0 && zoomR() > 0 && g <= CORBEILLE ? 1.f : 0.f, dt, 21)) encore = dessin = true;
    if (d.recul.avancer(0, dt, 17, .2f)) encore = dessin = true;
    if (d.lueur.size() != d.el.size()) d.lueur.assign(d.el.size(), 0);
    for (size_t i = 0; i < d.lueur.size(); i++) if (viser(d.lueur[i], (int)i == d.survol ? 1.f : 0.f, dt, (int)i == d.survol ? .030f : .080f, .02f)) encore = dessin = true;
    bool nom = d.survol >= 0 && g != HORLOGE && g != TRAIT && !(g >= POCHETTE && g <= DISCORD) && !voletOuvert() && !d.glisse && !g_menuOuvert && !(fenetreApercus() && g == APP);
    if (viser(d.nomA, nom ? 1.f : 0.f, dt, nom ? .045f : .055f, .02f)) encore = dessin = true;
    if (d.glisse) { ranger(d); dessin = true; }
    if (d.zoom.x == 0 && d.survol < 0) { d.sourisX = -1; d.xs = -1; }
    float but = d.voulueCachee ? 1.f : 0.f;
    if (d.voulueCachee && !g_montrerWindows && GetTickCount64() - d.survolDepuis < 450) but = d.sortie.x > .5f ? 1.f : 0.f;  // minuteur 3 : on attend un peu avant de partir
    bool bouge = d.fond.l && d.sortie.avancer(but, dt, 19);
    encore |= bouge;
    if (dessin && d.sortie.x < 1) afficher(d); else if (bouge) { if (dessin) afficher(d); else deplacer(d); }
    return encore;
}
static bool image(float dt) {  // réponse à WM_IMAGE ; vrai si quelque chose bouge encore
    bool encore = false, dessin = false, retirer = false;
    if (g_enMarche) {
        for (size_t i = 0; i < apps.size(); i++) {
            App& a = apps[i];
            if (a.place.avancer(a.part ? 0.f : 1.f, dt, 20, .004f)) dessin = true;
            retirer |= a.part && a.place.x == 0;
            bool tenue = false;
            for (Dock* d : docks) tenue |= d->glisse && d->appui >= 0 && d->appui < (int)d->el.size() && d->el[d->appui].g == APP && d->el[d->appui].app == (int)i;
            if (!tenue && a.glisse.avancer(0, dt, 24, .2f)) dessin = true;
            if ((a.nette.l || a.sansIcone) && viser(a.vue, 1, dt, .07f, .02f)) dessin = true;
            if (a.saut > 0) { a.saut += dt * 1.8f; if (a.saut >= 2) a.saut = 0; dessin = true; }
        }
        dessin |= g_pMusique.avancer(musique()->la ? 1.f : 0.f, dt, 12) | g_pAppel.avancer(g_appelDepuis ? 1.f : 0.f, dt, 12);
        encore = dessin;
        if (retirer) {
            apps.erase(std::remove_if(apps.begin(), apps.end(), [](const App& a) { return a.part && a.place.x == 0; }), apps.end());
            for (Dock* d : docks) if (d->glisse) { d->glisse = false; d->appui = -1; }
            toutPlacer();
        }
        for (Dock* d : docks) { d->sale |= dessin; encore |= avancerDock(*d, dt); }
        encore |= avancerApercus(dt);
        encore |= avancerVolet(dt);
        encore |= avancerFantomes(dt);
        for (Dock* d : docks) encore |= d->sale && d->fond.l && !d->plein && d->sortie.x < 1;
        encore |= V.w && V.sale;
    }
    return encore;
}

// -------------------------------------------------------------- Vie de la barre
static void creer(HMONITOR m) {
    Dock* d = new Dock;
    d->ecran = m;
    d->w = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kDock, L"WinShift", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, inst, nullptr);
    d->bord = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kBord, L"", WS_POPUP, 0, 0, 10, 2, nullptr, nullptr, inst, nullptr);
    SetLayeredWindowAttributes(d->bord, 0, 1, LWA_ALPHA);
    SetWindowLongPtrW(d->w, GWLP_USERDATA, (LONG_PTR)d);
    SetWindowLongPtrW(d->bord, GWLP_USERDATA, (LONG_PTR)d);
    docks.push_back(d);
}
static void detruire() {
    fermerVolet();
    fermerApercus();
    for (auto& f : fantomes) DestroyWindow(f.w);
    fantomes.clear();
    for (Dock* d : docks) {
        APPBARDATA a{};
        a.cbSize = sizeof a;
        a.hWnd = d->w;
        if (d->reserve) SHAppBarMessage(ABM_REMOVE, &a);
        SetWindowLongPtrW(d->w, GWLP_USERDATA, 0);
        SetWindowLongPtrW(d->bord, GWLP_USERDATA, 0);
        DestroyWindow(d->w);
        DestroyWindow(d->bord);
        for (HFONT* f : {&d->gras, &d->petit, &d->sym}) jeterPolice(*f);
        delete d;
    }
    docks.clear();
}
static void recreer() {
    detruire();
    if (actifB(L"dock.ecrans")) EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR m, HDC, LPRECT, LPARAM) -> BOOL { creer(m); return TRUE; }, 0);
    else creer(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY));
    toutPlacer();
}
static void lancerSecours() {
    // Tout petit programme à part : si WinShift s'arrête brutalement, il rend la barre de Windows
    static bool fait;
    if (fait) return;
    wchar_t e[1024];
    GetModuleFileNameW(nullptr, e, 1024);
    std::wstring d = e, p = d.substr(0, d.rfind(L'\\')) + L"\\WinShiftSecours.exe";
    std::wstring c = L"\"" + p + L"\" " + std::to_wstring(GetCurrentProcessId());
    STARTUPINFOW s{};
    s.cb = sizeof s;
    PROCESS_INFORMATION i{};
    if (!CreateProcessW(p.c_str(), &c[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &s, &i)) return;
    fait = true;
    CloseHandle(i.hThread);
    CloseHandle(i.hProcess);
}
static void arreter() {
    if (!g_enMarche) return;
    g_enMarche = false;
    suivreMusique(false, nullptr);
    detruire();
    ecouterIcones(false);
    surveillerBarre(false);
    barreWindows(true);
    apps = {};
    g_applis = {};
    g_applisPretes = false;
    g_corbeille = Image();
    g_corbeilleVoulue = 0;
    identites = {};
    g_appelDepuis = 0;
    HeapCompact(GetProcessHeap(), 0);
}
// Volume, réseau et appel Discord : interrogés dans le fil de travail, la barre n'attend jamais la réponse
static void appelVu(bool oui, DWORD quel) {
    ULONGLONG m = GetTickCount64();
    if (oui) {
        g_appelVu = m;
        if (g_appelDepuis) return;
        // Mémorisé avec le numéro du processus : un redémarrage de WinShift ne remet pas la durée à zéro
        std::wstring cle = std::to_wstring(quel) + L"/", s = lireValeur(L"dock.appel");
        g_appelDepuis = m;
        if (s.rfind(cle, 0) == 0) { ULONGLONG t = _wcstoui64(s.c_str() + cle.size(), nullptr, 10); if (t && t < m) g_appelDepuis = t; }
        ecrireValeur(L"dock.appel", cle + std::to_wstring(g_appelDepuis));
        g_pAppel.poser(0);
        toutPlacer();
    } else if (m - g_appelVu > 8000 && (g_appelDepuis || lireValeur(L"dock.appel") != L"-")) {
        bool la = g_appelDepuis != 0;
        g_appelDepuis = 0;
        ecrireValeur(L"dock.appel", L"-");
        if (la) toutPlacer();
    }
}
static void releverEtat() {
    static bool enRoute;
    if (enRoute) return;
    enRoute = true;
    bool discord = actifB(L"dock.discord");
    enFond([discord] {
        DWORD fl = 0, quel = 0;
        bool muet, net = InternetGetConnectedState(&fl, 0), appel = discord && appelDiscord(&quel);
        float v = lireVolume(&muet);
        ULONGLONG quand = GetTickCount64();
        auDessin([=] {
            enRoute = false;
            if (!g_enMarche) return;
            bool fil = (fl & 2) != 0, change = net != g_reseau || fil != g_cable;  // 2 : réseau local, câble ou Wi-Fi
            g_reseau = net;
            g_cable = fil;
            if (quand > g_volumeTouche + 700 && (v != g_volume || muet != g_muet)) { change = true; g_volume = v; g_muet = muet; }
            if (discord) appelVu(appel, quel);
            if (change) { toutAfficher(); if (voletOuvert() == 2) afficherVolet(); }
        });
    });
}
static void demarrer(HWND avertir) {
    static bool classes;
    static bool secours;
    if (!classes) {
        classes = true;
        struct { const wchar_t* n; WNDPROC p; } C[] = {{kDock, procDock}, {kBord, procBord}, {kVolet, procVolet}, {kApercu, procApercu}};
        for (auto& k : C) { WNDCLASSW c{}; c.lpfnWndProc = k.p; c.hInstance = inst; c.lpszClassName = k.n; c.style = k.p == procDock ? CS_DBLCLKS : 0; c.hCursor = LoadCursorW(nullptr, IDC_ARROW); RegisterClassW(&c); }
        enregistrerClasse();
    }
    if (!secours && actifB(L"dock.masquerWindows")) { secours = true; lancerSecours(); }
    g_enMarche = true;
    g_principale = avertir;
    RegisterShellHookWindow(avertir);
    chargerEpingles();
    g_avant = GetForegroundWindow();
    lister();
    for (auto& a : apps) a.place.poser(1);
    releverEtat();
    if (actifB(L"dock.masquerWindows")) { barreWindows(false); surveillerBarre(true); }
    suivreMusique(actifB(L"dock.musique"), avertir);
    ecouterIcones(actifB(L"dock.icones"));
    recreer();
}
static void maj(bool force = false) {  // après un changement de fenêtres
    if (!g_enMarche) return;
    HWND a = GetForegroundWindow();
    wchar_t k[32] = L"";
    GetClassNameW(a, k, 32);
    if (wcsncmp(k, L"WinShiftBarre", 13) && wcsncmp(k, L"WinShiftVolet", 13)) g_avant = a;
    verifierPleinEcran();
    for (auto& p : apps) if (std::find(p.fen.begin(), p.fen.end(), g_avant) != p.fen.end()) p.alerte = false;
    if (lister() || force) toutPlacer(); else toutAfficher();
}
static void coquille(WPARAM w, LPARAM l) {  // message de Windows : fenêtre créée, fermée, activée, clignotante
    if (!g_enMarche) return;
    if (w == 0x8006) for (auto& a : apps) if (std::find(a.fen.begin(), a.fen.end(), (HWND)l) != a.fen.end() && (HWND)l != g_avant) a.alerte = true;
    SetTimer(g_principale, 3, 60, nullptr);
}
// Appelé toutes les secondes tant que la barre est allumée. Tout le reste passe par des messages.
static void seconde() {
    if (!g_enMarche) return;
    static std::wstring avantH;
    static ULONGLONG t;
    t++;
    bool dessin = false;
    if (g_montrerWindows && GetTickCount64() > g_montrerWindows) { g_montrerWindows = 0; for (Dock* d : docks) { d->voulueCachee = actifB(L"dock.autoMasque"); animer(*d); } }
    garderIconesDevant();
    if (t % 5 == 0 && nettoyerIcones()) toutPlacer();
    if (!g_montrerWindows && actifB(L"dock.masquerWindows")) {
        if (barreWindowsVisible()) barreWindows(false);  // Windows la fait parfois réapparaître
        surveillerBarre(true);
    }
    std::wstring h = heure() + date();
    if (h != avantH) { avantH = h; dessin = true; }
    if (g_appelDepuis && !actifB(L"dock.discord")) { g_appelDepuis = 0; toutPlacer(); }
    if (t % 3 == 0) {
        releverEtat();
        oublierIcones();
        verifierPleinEcran();
        if (lister()) toutPlacer(); else if (GetForegroundWindow() != g_avant && !voletOuvert()) maj();
    }
    if (g_appelDepuis) dessin = true;
    if (t % 30 == 0) dessin = true;  // batterie
    if (dessin) toutAfficher();
}
static void lanceurClavier() {  // Ctrl + Alt + Espace
    if (docks.empty()) return;
    Dock& d = *docks[0];
    for (auto& q : d.el) if (q.g == DEMARRER) { ouvrirVolet(1, d, q.x + q.l / 2); return; }
    ouvrirVolet(1, d, (d.r.right - d.r.left) / 2.f);
}
static void reglage(const std::wstring& n, HWND avertir) {  // un réglage « dock. » vient de changer
    bool on = allume(L"dock.actif");
    if (on != g_enMarche) { if (on) demarrer(avertir); else arreter(); return; }
    if (!on) return;
    if (n == L"dock.masquerWindows") { arreter(); demarrer(avertir); return; }
    if (n == L"dock.ecrans") { recreer(); return; }
    suivreMusique(actifB(L"dock.musique"), avertir);
    ecouterIcones(actifB(L"dock.icones"));
    for (Dock* d : docks) d->zone = -1;
    toutPlacer(true);
}
}  // namespace barre
