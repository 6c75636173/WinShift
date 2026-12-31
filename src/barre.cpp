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
#include "liquide.cpp"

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
enum Genre { DEMARRER, APP, TRAIT, CORBEILLE, BUREAU, WINDOWS, SYSTEME, BATTERIE, HORLOGE, POCHETTE, MORCEAU, ONDES, PREC, LECTURE, SUIV, DISCORD, ICONE };
struct El { Genre g; int app; float x, l; int pil; };
struct Pil { float x, l; COLORREF teinte; bool perso; Genre g; Image plaque; int lp = 0, xp = 0, hp = 0; };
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
    std::vector<float> bosse;     // la barre se bombe au-dessus des icônes agrandies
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
    RECT nomR{};
    uint64_t forme = 0;           // empreinte des bulles : le panneau ouvert suit leurs changements
    RECT ondes{};                 // petites barres de la musique
    bool plein = false, reserve = false, voulueCachee = false, glisse = false, affinite = false, saisie = false, seCache = false;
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
static void ouvrirVolet(int quoi, Dock& d, const El& q);
static bool trouDe(const Dock& d, int& a, int& b);  // colonnes dont le verre est peint par un panneau ouvert
static void verrePerime(const Dock& d);
struct Goutte;
static std::unique_ptr<Goutte> lacherGoutte();
static void fermerVolet();
static void afficherVolet();
static void fermerApercus();
static void ouvrirApercus(Dock& d, const El& e);
static int voletOuvert();
static HWND fenetreApercus();
static void preparerVolet(int quoi);
static bool tuiles() { return actifB(L"dock.tuiles"); }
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
static const wchar_t* policeSymboles() {
    static const wchar_t* s = policeExiste(L"Segoe Fluent Icons") ? L"Segoe Fluent Icons" : policeExiste(L"Segoe MDL2 Assets") ? L"Segoe MDL2 Assets" : nullptr;
    return s;
}
static void polices(Dock& d) {
    for (HFONT* f : {&d.gras, &d.petit, &d.sym}) jeterPolice(*f);
    auto c = [&](float t, int p, const wchar_t* n) { return CreateFontW(-(int)(t * d.ech + .5f), 0, 0, 0, p, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, n); };
    d.gras = c(13.5f, 600, L"Segoe UI");
    d.petit = c(12, 400, L"Segoe UI");
    const wchar_t* s = policeSymboles();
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
        if (mu->pochette.l) { mettre(POCHETTE, ic * .9f); x += 11 * e; }
        mettre(MORCEAU, lt); x += 8 * e;
        if (actifB(L"dock.musiqueBoutons")) for (Genre g : {PREC, LECTURE, SUIV}) mettre(g, 24 * e);
        else { mettre(ONDES, 19 * e); x += 6 * e; }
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
    if (fleche) mettre(WINDOWS, 30 * e);
    if (dansBarre) for (size_t i = 0; i < ico.size() && i < 10; i++) mettre(ICONE, 27 * e, ico[i]);
    if (sys) {
        SYSTEM_POWER_STATUS b;
        if (actifB(L"dock.batterie") && GetSystemPowerStatus(&b) && b.BatteryFlag != 128 && b.BatteryLifePercent <= 100) mettre(BATTERIE, 32 * e + largeurTexte(L"000", d.petit) + 14 * e);
        mettre(SYSTEME, 56 * e);
    }
    if (hor) {
        x += 4 * e;
        mettre(HORLOGE, std::max(largeurTexte(actifB(L"dock.secondes") ? L"00:00:00" : L"00:00", d.gras), actifB(L"dock.date") ? largeurTexte(date(), d.petit) : 0) + 16 * e);
    }
    if (actifB(L"dock.bureau")) mettre(BUREAU, 12 * e);
    fin();
    if (g_appelDepuis) {
        debut(DISCORD, RGB(30, 112, 62), true);
        x += 6 * e;
        mettre(DISCORD, 17 * e + ic * .62f + 11 * e + std::max(largeurTexte(tr(L"Discord"), d.gras), largeurTexte(L"0:00:00", d.petit)) + 4 * e);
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
static float forceTeinte(Dock& d) { int y = d.r.bottom - d.bas - d.H - d.fy; return teinteLisible(d.fond, {d.r.left - d.fx, y, d.r.right - d.fx, y + d.H}, pal); }
static Dock* trouver(HWND w) { for (Dock* d : docks) if (d->w == w) return d; return nullptr; }
static void rafraichir(Dock& d) { d.sale = true; demanderImages(); }  // tous les changements d'une même image sont regroupés
// Le fond (papier peint découpé et flouté, ou photo de l'écran) se prépare dans le fil de travail.
static void chargerFond(Dock& d, bool forcer = false) {
    bool direct = actifB(L"dock.direct");
    int flou = (int)(reg.flou * d.ech / 2 + .5f);
    RECT z = direct ? d.r : RECT{d.mon.left, d.r.top, d.mon.right, d.r.bottom}, mon = d.mon;
    IntersectRect(&z, &z, &mon);  // un morceau hors de l'écran donnerait une couleur unie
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
            verrePerime(*d);
            d->teinte = forceTeinte(*d);
            for (auto& p : d->pil) p.lp = 0;
            rafraichir(*d);
        });
    }, direct);
}
static Image g_corbeille;
static int g_corbeilleVoulue = 0;
static void toutAfficher();
static void rythmerOndes(Dock& d);
static void chargerIcones(Dock& d) {
    float taille = d.ic * (tuiles() ? .74f : 1);
    int a = (int)(taille + .5f), b = (int)(taille * (1 + zoomR() / 100.f) + .5f), t = a * 1000 + b;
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
static std::wstring etatBatterie() {
    SYSTEM_POWER_STATUS b;
    if (!GetSystemPowerStatus(&b)) return tr(L"Batterie");
    std::wstring t = std::wstring(tr(L"Batterie")) + L" " + std::to_wstring(b.BatteryLifePercent) + L" %";
    if (b.ACLineStatus == 1) return t + L", " + tr(L"branchée");
    if (b.BatteryLifeTime != (DWORD)-1) { wchar_t d[32]; wsprintfW(d, L", %d h %02d", (int)(b.BatteryLifeTime / 3600), (int)(b.BatteryLifeTime / 60 % 60)); t += d; }
    return t;
}
static void peindreOndes(Dock& d, Image& im, bool joue) {  // quatre barres qui ondulent tant que la musique joue
    float e = d.ech, x = (float)d.ondes.left, bas = (d.ondes.top + d.ondes.bottom) / 2.f + 6 * e;
    double t = GetTickCount64() / 1000.;
    for (int i = 0; i < 4; i++) {
        float h = joue && !g_eco ? (float)(3 + 11 * std::fabs(std::sin(t * (2.1 + i * .7) + i * 1.9) * std::sin(t * (1.3 + i * .31) + i))) : 3;
        pave(im, x + i * 5 * e, bas - h * e, 3 * e, h * e, 1.5f * e, reg.survol, .85f);
    }
}
static void bougerOndes(Dock& d) {  // ne touche qu'à ce petit rectangle, sans redessiner la barre
    RECT z = d.ondes;
    auto mu = musique();
    if (d.plein || d.sortie.x > 0 || d.sale || !d.surface || !*d.surface || z.left >= z.right || z.left < 0 || z.right > d.im.l || z.bottom > d.im.h || d.surface->l != d.im.l || g_pMusique.x < 1) return;
    for (auto& p : d.pil) if (p.g == MORCEAU && p.lp) {
        int ox = p.xp - d.m, oy = d.im.h - d.bas - d.H - d.m - p.hp, t0, t1;
        bool trou = trouDe(d, t0, t1);
        for (int y = z.top; y < z.bottom; y++) for (int x = z.left; x < z.right; x++) d.im.en(x, y) = trou && x >= t0 && x < t1 ? 0x01000000 : p.plaque.lire(x - ox, y - oy);
        peindreOndes(d, d.im, mu->joue);
        for (int y = z.top; y < z.bottom; y++) memcpy(d.surface->bits + (size_t)y * d.im.l + z.left, &d.im.en(z.left, y), (size_t)(z.right - z.left) * 4);
        GdiFlush();
        POINT s{}, ou{d.r.left, d.r.top};
        SIZE t{d.im.l, d.im.h};
        BLENDFUNCTION f{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UPDATELAYEREDWINDOWINFO u{sizeof u, nullptr, &ou, &t, d.surface->dc, &s, 0, &f, ULW_ALPHA, &z};
        UpdateLayeredWindowIndirect(d.w, &u);
    }
}
static void bomber(Dock& d) {  // le dessus de la barre suit la hauteur des icônes agrandies
    d.bosse.clear();
    float haut = 0, centre = 0, poids = 0;
    for (auto& q : d.el) if (q.g <= CORBEILLE) { float g = std::max(0.f, q.l - d.ic), w = g * g * g; haut = std::max(haut, g); centre += w * (q.x + q.l / 2); poids += w; }
    if (haut < .3f || poids <= 0) return;
    centre /= poids;
    for (auto& p : d.pil) if (p.g == APP) {
        float R = d.ic * 2.7f + haut;
        d.bosse.resize((size_t)std::max(1.f, p.l + .5f));
        for (size_t i = 0; i < d.bosse.size(); i++) {
            float t = std::fabs((int)(p.x + .5f) + i + .5f - centre) / R, bout = std::min(1.f, std::min(i + .5f, d.bosse.size() - i - .5f) / (d.ic * .45f));
            d.bosse[i] = t < 1 ? haut * .5f * (1 + std::cos(t * 3.14159f)) * std::sqrt(bout) : 0;
        }
    }
}
static Forme formePil(Dock& d, const Pil& p) {
    Forme f;
    f.x = (float)(d.r.left + (int)(p.x + .5f)); f.y = (float)(d.r.bottom - d.bas - d.H); f.l = (float)(int)(p.l + .5f); f.h = (float)d.H;
    f.r = std::min(reg.arrondi * d.ech, std::min(f.l, f.h) / 2);
    f.teinte = p.perso ? p.teinte : pal.teinte;
    f.op = p.perso ? .80f : d.teinte;
    if (p.g == APP && !d.bosse.empty()) f.bosse = &d.bosse;
    return f;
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
    float mil = y0 + d.H / 2.f - (tuiles() ? e : 0);
    bomber(d);
    for (size_t i = 0; i < d.pil.size(); i++) {
        Pil& p = d.pil[i];
        int l = (int)(p.l + .5f), x = (int)(p.x + .5f), h = p.g == APP && !d.bosse.empty() ? (int)std::ceil(*std::max_element(d.bosse.begin(), d.bosse.end())) + 1 : 0;
        bool garde = !h && i < anc.size() && !anc[i].hp && anc[i].lp == l && anc[i].xp == x && anc[i].g == p.g;
        if (i < anc.size()) p.plaque = std::move(anc[i].plaque);  // on réutilise au moins sa mémoire
        int ox = d.r.left + x - d.m, oy = d.r.top + y0 - d.m - h;
        if (!garde) {
            Forme f = formePil(d, p);
            p.plaque.taille(l + 2 * d.m, d.H + 2 * d.m + h);
            peindreVerre(p.plaque, ox, oy, {&d.fond, d.fx, d.fy}, &f, 1, 0, e, reg);
        }
        p.lp = l;
        p.xp = x;
        p.hp = h;
        // Sous un panneau ouvert, c'est lui qui peint le verre. On y laisse un voile invisible pour que la souris reste sur la barre.
        int t0, t1;
        if (!trouDe(d, t0, t1)) { collerDirect(im, p.plaque, x - d.m, y0 - d.m - h); continue; }
        for (int j = std::max(0, y0 - d.m - h); j < std::min(im.h, y0 - d.m - h + p.plaque.h); j++) {
            const uint32_t* s = &p.plaque.p[(size_t)(j - y0 + d.m + h) * p.plaque.l];
            uint32_t* o = &im.p[(size_t)j * im.l];
            for (int i = std::max(0, x - d.m); i < std::min(im.l, x - d.m + p.plaque.l); i++) {
                if (i < t0 || i >= t1) { if (s[i - x + d.m]) o[i] = poser(o[i], s[i - x + d.m]); }
                else if (!o[i] && s[i - x + d.m] >> 24 == 255) o[i] = 0x01000000;
            }
        }
    }
    uint64_t em = 14695981039346656037ull;
    auto mel = [&](uint64_t v) { em = (em ^ v) * 1099511628211ull; };
    for (auto& p : d.pil) { mel((uint64_t)(p.xp + 9999)); mel((uint64_t)p.lp); mel((uint64_t)p.hp); }
    for (size_t i = 0; i < d.bosse.size(); i += 16) mel((uint64_t)(d.bosse[i] * 8));
    if (em != d.forme) { d.forme = em; verrePerime(d); }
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
        auto fondSurvol = [&](float g) { pave(im, q.x - g, y0 + 8 * e, q.l + 2 * g, d.H - 16 * e, 14 * e, pal.trait, .12f * sv, .10f * sv, e); };
        switch (q.g) {
            case APP: {
                App& a = apps[q.app];
                haut -= std::fabs(std::sin(a.saut * 3.14159f)) * 14 * e;
                bool av = std::find(a.fen.begin(), a.fen.end(), g_avant) != a.fen.end();
                float p = std::clamp(a.place.x, 0.f, 1.f), taille = tuiles() ? .74f : 1, dedans = q.l * taille, bord = (q.l - dedans) / 2;
                if (taille < 1) tuile(im, q.x, haut, q.l, 1 + (av ? .55f : 0) + .35f * sv, e, pal, p);
                else pave(im, q.x - esp / 2 * p, y0 + 4 * e, q.l + esp * p, d.H - 8 * e, 10 * e, pal.trait, std::max(av ? .16f : 0.f, .10f * sv * (1 - std::min(1.f, d.zoom.x * 3))) * p, av ? .12f * p : 0, e);
                const Image& ic = q.l > d.ic + .6f && a.grande.l ? a.grande : a.nette;
                if (ic.l) collerLisse(im, ic, q.x + bord, haut + bord, dedans, ((int)i == d.appui && !d.glisse ? .7f : 1) * p * a.vue);
                else if (a.sansIcone) { pave(im, q.x, haut, q.l, q.l, q.l * .24f, RGB(90, 98, 118), p, .2f * p, e); ecrireImage(im, a.nom.substr(0, 1), {(LONG)q.x, (LONG)haut, (LONG)q.x + (LONG)q.l, (LONG)haut + (LONG)q.l}, d.gras, BLANC, DT_CENTER, p); }
                int n = std::min<int>(3, (int)a.fen.size());
                if (n && ind != L"aucun") {
                    COLORREF c = a.alerte ? RGB(255, 160, 60) : av ? reg.survol : pal.trait;
                    float cx = q.x + q.l / 2, by = y0 + d.H - (tuiles() ? 6.2f : 5.5f) * e;
                    if (tuiles() && ind == L"points") {  // un point par appli ouverte, une pastille pour celle qui est devant
                        float w = av ? 13 * e : 4 * e;
                        pave(im, cx - w / 2, by - .5f * e, w, 4 * e, 2 * e, a.alerte ? c : pal.trait, (av || a.alerte ? .98f : .85f) * p);
                        break;
                    }
                    if (ind == L"traits") pave(im, cx - (av ? 9 : 5) * e, by, (av ? 18 : 10) * e, 3 * e, 1.5f * e, c, (av || a.alerte ? 1 : .6f) * p);
                    else for (int t = 0; t < n; t++) pave(im, cx + (t - (n - 1) / 2.f) * 6 * e - 2 * e, by - .5f * e, 4 * e, 4 * e, 2 * e, c, (av || a.alerte ? 1 : .65f) * p);
                }
                break;
            }
            case DEMARRER: {
                if (tuiles()) tuile(im, q.x, haut, q.l, .8f + .35f * sv, e, pal); else pave(im, q.x, haut, q.l, q.l, q.l * .25f, pal.trait, .13f + .09f * sv, .16f, e);
                float t = q.l * .115f;
                for (int b = 0; b < 3; b++) for (int a = 0; a < 3; a++) pave(im, q.x + q.l * (.27f + a * .23f) - t / 2, haut + q.l * (.27f + b * .23f) - t / 2, t, t, t * .35f, tx, .95f);
                break;
            }
            case CORBEILLE: {
                float bord = tuiles() ? q.l * .13f : 0;
                if (bord > 0) tuile(im, q.x, haut, q.l, 1 + .35f * sv, e, pal);
                if (g_corbeille.l) collerLisse(im, g_corbeille, q.x + bord, haut + bord, q.l - 2 * bord);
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
                    ecrireImage(im, !net ? L"\xEB55" : fil ? L"\xE839" : L"\xE701", {(LONG)x, y0, (LONG)(x + 18 * e), y0 + d.H}, d.sym, tx, DT_CENTER);
                    ecrireImage(im, g_volume < 0 || g_muet || g_volume == 0 ? L"\xE74F" : g_volume < .34f ? L"\xE993" : g_volume < .67f ? L"\xE994" : L"\xE995", {(LONG)(x + 21 * e), y0, (LONG)(x + 39 * e), y0 + d.H}, d.sym, tx, DT_CENTER);
                } else {  // sans la police d'icônes de Windows
                    for (int b = 0; b < 3; b++) pave(im, x + (2 + b * 5) * e, mil + (5 - 4 * (b + 1)) * e, 3 * e, 4 * (b + 1) * e, e, tx, net ? .95f : .3f);
                    pave(im, x + 23 * e, mil - 3 * e, 4 * e, 6 * e, e, tx, .95f);
                    triangle(im, x + 28 * e, mil, 6 * e, -1, tx);
                    if (!g_muet && g_volume > 0) pave(im, x + 34 * e, mil - 4 * e, 2 * e, 8 * e, e, tx, .8f);
                }
                break;
            }
            case BATTERIE: {
                fondSurvol(0);
                SYSTEM_POWER_STATUS b;
                if (!GetSystemPowerStatus(&b)) break;
                float bx = q.x + 7 * e, p = std::min<int>(b.BatteryLifePercent, 100) / 100.f;
                COLORREF c = b.ACLineStatus == 1 ? RGB(64, 200, 104) : p <= .2f ? RGB(240, 90, 80) : p <= .4f ? RGB(250, 190, 70) : tx;
                pave(im, bx, mil - 6.5f * e, 25 * e, 13 * e, 4.2f * e, tx, .16f, .34f, e);
                pave(im, bx + 26 * e, mil - 2.2f * e, 2 * e, 4.4f * e, e, tx, .5f);
                pave(im, bx + 2 * e, mil - 4.5f * e, std::max(3 * e, 21 * e * p), 9 * e, 2.6f * e, c, 1);
                ecrireImage(im, std::to_wstring(b.BatteryLifePercent), {(LONG)(bx + 32 * e), y0, (LONG)(q.x + q.l), (LONG)(2 * mil - y0)}, d.gras, tx);
                break;
            }
            case HORLOGE: {
                fondSurvol(0);
                bool dt = actifB(L"dock.date");
                ecrireImage(im, heure(), {r.left, (LONG)(mil - (dt ? 17 : 10) * e), r.right, (LONG)(mil + (dt ? 1 : 10) * e)}, d.gras, tx, DT_CENTER);
                if (dt) ecrireImage(im, date(), {r.left, (LONG)mil, r.right, (LONG)(mil + 16 * e)}, d.petit, pal.grise, DT_CENTER);
                break;
            }
            case POCHETTE: {
                collerLisse(im, mu->pochette, q.x, mil - q.l / 2, q.l, 1, q.l * .27f);
                std::wstring s = minuscules(mu->source);
                for (auto& a : apps) if (a.nette.l && !a.exe.empty() && s.find(minuscules(nomFichier(a.exe))) != std::wstring::npos) {  // d'où vient la musique
                    float c = q.l * .46f, bx = q.x + q.l - c * .78f, by = mil + q.l / 2 - c * .80f;
                    pave(im, bx - e, by - e, c + 2 * e, c + 2 * e, c / 2 + e, pal.teinte, .85f);
                    collerLisse(im, a.nette, bx, by, c, 1, c / 2);
                    break;
                }
                break;
            }
            case ONDES:
                d.ondes = {(LONG)q.x, (LONG)(mil - 11 * e), (LONG)(q.x + q.l + e), (LONG)(mil + 12 * e)};
                peindreOndes(d, im, mu->joue);
                break;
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
                float c = d.ic * .62f, px = q.x + 5 * e;
                const Image* ic = nullptr;
                for (auto& a : apps) if (nomFichier(a.famille).rfind(L"discord", 0) == 0 && a.nette.l) ic = &a.nette;
                pave(im, px - 4 * e, mil - 8 * e, 16 * e, 16 * e, 8 * e, RGB(110, 255, 160), .16f);
                pave(im, px, mil - 4 * e, 8 * e, 8 * e, 4 * e, RGB(110, 255, 160), 1);
                if (ic) collerLisse(im, *ic, q.x + 19 * e, mil - c / 2, c);
                else pave(im, q.x + 19 * e, mil - c / 2, c, c, c / 2, RGB(88, 101, 242), 1);
                LONG x = (LONG)(q.x + 19 * e + c + 10 * e);
                ecrireImage(im, tr(L"Discord"), {x, (LONG)(mil - 18 * e), r.right, (LONG)(mil + e)}, d.gras, BLANC);
                ecrireImage(im, dureeAppel(), {x, (LONG)mil, r.right, (LONG)(mil + 17 * e)}, d.petit, RGB(214, 240, 224));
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
        d.nomBas = y0 - (d.bosse.empty() ? 0 : *std::max_element(d.bosse.begin(), d.bosse.end()));
        d.nom = q.g == APP ? (apps[q.app].fen.size() > 1 ? apps[q.app].nom + L" (" + std::to_wstring(apps[q.app].fen.size()) + L")" : apps[q.app].nom) : q.g == DEMARRER ? tr(L"Applications") : q.g == CORBEILLE ? tr(L"Corbeille") :
            q.g == ICONE ? (q.app < (int)icones.size() ? icones[q.app].nom : L"") : q.g == WINDOWS ? (iconesEnVolet() ? tr(L"Applis en arrière-plan") : tr(L"Barre de Windows, 10 s")) : q.g == BUREAU ? tr(L"Afficher le bureau") : q.g == BATTERIE ? etatBatterie() : q.g == SYSTEME ? (g_volume < 0 ? tr(L"Centre de contrôle") : tr(L"Volume ") + std::to_wstring((int)(g_volume * 100 + .5f)) + L" %") : L"";
    }
    if (d.nomA > .004f && !d.nom.empty()) {
        float l = std::min(280 * e, largeurTexte(d.nom, d.petit) + 20 * e), h = 25 * e, x = std::clamp(d.nomX - l / 2, 2.f, std::max(2.f, im.l - l - 2)), y = d.nomBas - h - (4 + 4 * d.nomA) * e;
        pave(im, x, y, l, h, 9 * e, pal.clair ? RGB(250, 251, 253) : RGB(26, 28, 36), .94f * d.nomA, .22f * d.nomA, e);
        LONG tx = (LONG)(x + 8 * e), ty = (LONG)y;
        d.nomR = {(LONG)x, (LONG)y, (LONG)(x + l), (LONG)(y + h)};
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

// Windows garde la place d'une barre dont le programme s'est arrêté brutalement : on note les nôtres pour pouvoir la rendre
static void noterZones() {
    std::wstring s;
    for (Dock* d : docks) if (d->reserve) s += std::to_wstring((ULONG_PTR)d->w) + L" ";
    ecrireValeur(L"dock.zones", s.empty() ? L"-" : s);
}
static void rendreZones() {  // celles d'un lancement précédent
    std::wstring s = lireRegistre(L"dock.zones");
    for (const wchar_t* p = s.c_str(); *p; p++) {
        if (*p < L'0' || *p > L'9') continue;
        wchar_t* fin;
        APPBARDATA a{};
        a.cbSize = sizeof a;
        a.hWnd = (HWND)(ULONG_PTR)wcstoull(p, &fin, 10);
        if (!IsWindow(a.hWnd)) SHAppBarMessage(ABM_REMOVE, &a);
        p = fin - 1;
    }
}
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
    d.H = (int)(d.ic + 20 * d.ech);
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
    if (!d.reserve) { SHAppBarMessage(ABM_NEW, &a); d.reserve = true; noterZones(); }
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
    d.teinte = d.fond.l ? forceTeinte(d) : -1;
    chargerIcones(d);
    if (rien && !d.fond.l) d.sortie.poser(1);  // première apparition : elle monte du bas de l'écran
    SetWindowPos(d.bord, HWND_TOPMOST, d.mon.left, d.mon.bottom - 2, L, 2, SWP_NOACTIVATE | (auto_ ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    if (!auto_) d.voulueCachee = false;
    if (auto_ && !d.seCache) SetTimer(d.bord, 1, 1800, nullptr);  // elle se montre un instant, puis se cache
    d.seCache = auto_;
    if (!actifB(L"dock.direct")) KillTimer(d.w, 2);
    rythmerOndes(d);
    disposer(d, d.zoom.x, d.el, d.pil);  // la liste des applis a pu changer : un clic ne doit jamais viser l'ancienne
    if (d.survol >= (int)d.el.size()) d.survol = -1;
    if (d.appui >= (int)d.el.size()) d.appui = -1;
    if (d.survol >= 0) d.saisie = true;  // la souris n'est peut-être plus sur le même élément
    rafraichir(d);
    SetWindowPos(d.w, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | (d.plein ? SWP_HIDEWINDOW : SWP_SHOWWINDOW));
}
static void revoirZone(Dock& d) {  // une autre barre est arrivée ou partie
    if (d.zone <= 0) return;
    APPBARDATA a{};
    a.cbSize = sizeof a;
    a.hWnd = d.w;
    a.uEdge = ABE_BOTTOM;
    a.rc = d.mon;
    a.rc.top = a.rc.bottom - d.zone;
    SHAppBarMessage(ABM_QUERYPOS, &a);
    if (a.rc.bottom == d.basZone) return;
    d.zone = -1;
    placer(d, false);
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
    bool panneau = q.g == DEMARRER || q.g == SYSTEME || q.g == WINDOWS || q.g == HORLOGE || q.g == POCHETTE || q.g == MORCEAU || q.g == ONDES || q.g == DISCORD;
    if (!panneau) fermerVolet();
    fermerApercus();
    switch (q.g) {
        case APP: clicApp(apps[q.app]); break;
        case DEMARRER: if (lireValeur(L"dock.demarrer") == L"windows") toucheWindows(0); else ouvrirVolet(1, d, q); break;
        case SYSTEME: ouvrirVolet(2, d, q); break;
        case BATTERIE: lancer(L"ms-settings:batterysaver"); break;
        case HORLOGE: ouvrirVolet(5, d, q); break;
        case BUREAU: toucheWindows('D'); break;
        case CORBEILLE: lancer(L"explorer.exe", L"shell:RecycleBinFolder"); break;
        case ICONE: clicIcone(q.app, WM_LBUTTONUP); break;
        case WINDOWS: if (iconesEnVolet()) { ouvrirVolet(3, d, q); break; }
            g_montrerWindows = GetTickCount64() + 10000; barreWindows(true); for (Dock* k : docks) { k->voulueCachee = true; animer(*k); } break;
        case PREC: commanderMusique(M_PRECEDENT); break;
        case LECTURE: commanderMusique(M_LECTURE); break;
        case SUIV: commanderMusique(M_SUIVANT); break;
        case POCHETTE: case MORCEAU: case ONDES: ouvrirVolet(4, d, q); break;
        case DISCORD: ouvrirVolet(6, d, q); break;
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
        if (q.g == TRAIT || q.g == POCHETTE || q.g == ONDES) continue;
        ElementAcces e;
        auto m = musique();
        e.nom = q.g == APP ? apps[q.app].nom : q.g == ICONE ? (q.app < (int)icones.size() ? icones[q.app].nom : L"") : q.g == DEMARRER ? tr(L"Applications") : q.g == CORBEILLE ? tr(L"Corbeille") : q.g == BUREAU ? tr(L"Afficher le bureau") :
            q.g == WINDOWS ? (iconesEnVolet() ? tr(L"Applis en arrière-plan") : tr(L"Barre de Windows, 10 s")) : q.g == BATTERIE ? etatBatterie() : q.g == SYSTEME ? tr(L"Centre de contrôle") : q.g == HORLOGE ? heure() + L" " + date() : q.g == MORCEAU ? m->titre + L", " + m->artiste : q.g == PREC ? tr(L"Morceau précédent") : q.g == LECTURE ? tr(L"Lecture ou pause") :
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
static void rythmerOndes(Dock& d) {  // le minuteur ne tourne que si les barres bougent vraiment
    bool oui = !g_eco && !d.plein && musique()->joue && actifB(L"dock.musique") && !actifB(L"dock.musiqueBoutons");
    if (oui) SetTimer(d.w, 5, 80, nullptr); else KillTimer(d.w, 5);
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
        rythmerOndes(*d);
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
            if (w == 5) { bougerOndes(d); rythmerOndes(d); }
            if (w == 6) revoirZone(d);
            if (w == 4 && d.survol >= 0 && d.survol < (int)d.el.size() && d.el[d.survol].g == APP && !apps[d.el[d.survol].app].fen.empty() && !voletOuvert() && !fenetreApercus() && !g_menuOuvert && d.appui < 0) ouvrirApercus(d, d.el[d.survol]);
            return 0;
        case WM_ZONE:
            if (w == ABN_FULLSCREENAPP) verifierPleinEcran();
            if (w == ABN_POSCHANGED) SetTimer(h, 6, 300, nullptr);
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

#include "volets.cpp"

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
            HBRUSH b = CreateSolidBrush(RGB(20, 22, 29));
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
    int t0, t1;
    float but = d.voulueCachee && !trouDe(d, t0, t1) ? 1.f : 0.f;  // un panneau ouvert ou qui rentre retient la barre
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
        for (Dock* d : docks) encore |= d->sale && d->fond.l && !d->plein && d->sortie.x < 1;
        encore |= g_goutte && (g_goutte->verreSale || (V.w && V.sale));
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
    if (g_goutte) { DestroyWindow(g_goutte->w); g_goutte.reset(); }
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
    if (!docks.empty()) { docks.clear(); noterZones(); }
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
    if (!classes) {
        classes = true;
        struct { const wchar_t* n; WNDPROC p; } C[] = {{kDock, procDock}, {kBord, procBord}, {kVolet, procVolet}, {kApercu, procApercu}};
        for (auto& k : C) { WNDCLASSW c{}; c.lpfnWndProc = k.p; c.hInstance = inst; c.lpszClassName = k.n; c.style = k.p == procDock ? CS_DBLCLKS : 0; c.hCursor = LoadCursorW(nullptr, IDC_ARROW); RegisterClassW(&c); }
        enregistrerClasse();
    }
    if (actifB(L"dock.masquerWindows") || actifB(L"dock.reserver")) lancerSecours();
    rendreZones();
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
    for (auto& q : d.el) if (q.g == DEMARRER) { ouvrirVolet(1, d, q); return; }
    ouvrirVolet(1, d, El{DEMARRER, -1, (d.r.right - d.r.left) / 2.f - 20 * d.ech, 40 * d.ech, -1});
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
