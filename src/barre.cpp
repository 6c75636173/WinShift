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
};
struct Ident { std::wstring exe, aumid; };
static std::vector<App> apps;
static std::map<HWND, Ident> identites;
static HWND g_principale = nullptr, g_avant = nullptr;  // fenêtre au premier plan

static bool g_eco = false;  // sur batterie : pas de fond en direct, ni zoom, ni rebond
static bool actifB(const wchar_t* n) { return allume(n) && !(g_eco && (!wcscmp(n, L"dock.direct") || !wcscmp(n, L"dock.rebond"))); }
static int val(const wchar_t* n) { return _wtoi(lireValeur(n).c_str()); }
static int zoomR() { return g_eco ? 0 : val(L"dock.zoom"); }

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
    return identites[h] = d;
}
static bool pareil(const App& a, const Ident& d) {
    if (!a.aumid.empty() && !d.aumid.empty()) return !lstrcmpiW(a.aumid.c_str(), d.aumid.c_str());
    return !a.exe.empty() && !lstrcmpiW(a.exe.c_str(), d.exe.c_str());
}
static void sauverEpingles() {
    std::wstring s;
    for (auto& a : apps) if (a.epingle) s += (s.empty() ? L"" : L"|") + a.nom + L"\t" + a.cible + L"\t" + a.exe + L"\t" + a.aumid;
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
            a.exe = d.exe; a.aumid = d.aumid;
            bool store = d.aumid.find(L'!') != std::wstring::npos;
            a.cible = store ? L"shell:AppsFolder\\" + d.aumid : d.exe;
            if (store || d.exe.empty()) { wchar_t t[256] = L""; GetWindowTextW(h, t, 256); a.nom = t; } else a.nom = nomJoli(d.exe);
            apps.push_back(a);
            c = &apps.back();
        }
        c->fen.push_back(h);
        change = true;
    }
    size_t n = apps.size();
    apps.erase(std::remove_if(apps.begin(), apps.end(), [](const App& a) { return !a.epingle && a.fen.empty(); }), apps.end());
    return change || n != apps.size();
}

#include "icones.cpp"

// --------------------------------------------------------------- Barre Windows
static void barreWindows(bool montrer) {
    static bool cachee = false;
    HWND t = vraieBarre();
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

// ------------------------------------------------------------------- Le dock
enum Genre { DEMARRER, APP, TRAIT, CORBEILLE, BUREAU, WINDOWS, SYSTEME, HORLOGE, POCHETTE, MORCEAU, PREC, LECTURE, SUIV, DISCORD, ICONE };
struct El { Genre g; int app; float x, l; int pil; };
struct Pil { float x, l; COLORREF teinte; bool perso; Image plaque; int lp = 0; };
struct Dock {
    HWND w = nullptr, bord = nullptr;  // bord : fine bande qui rappelle la barre masquée
    HMONITOR ecran = nullptr;
    RECT mon{}, r{}, place{};
    int basZone = 0;
    float decRepos = 0;
    float ech = 1, ic = 40, zoomA = 0, sortie = 0;  // sortie : 0 affichée, 1 masquée
    int H = 0, haut = 0, bas = 0, m = 0;
    std::vector<El> el;
    std::vector<Pil> pil;
    Image fond;
    int survol = -1, appui = -1, sourisX = -1;
    bool plein = false, reserve = false, voulueCachee = false, glisse = false;
    ULONGLONG survolDepuis = 0;
    HFONT gras = nullptr, petit = nullptr, sym = nullptr;
    uint32_t empreinte = 0;
    int zone = -1;  // hauteur réservée en bas de l'écran
};
static std::vector<Dock*> docks;
static Reglages reg;
static Palette pal;
static ULONGLONG g_appelDepuis = 0, g_appelVu = 0, g_montrerWindows = 0;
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
    for (HFONT f : {d.gras, d.petit, d.sym}) if (f) DeleteObject(f);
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
    auto debut = [&](COLORREF t = 0, bool p = false) { Pil q; q.x = x; q.l = 0; q.teinte = t; q.perso = p; pil.push_back(std::move(q)); x += bord; };
    auto fin = [&] { x += bord; pil.back().l = x - pil.back().x; x += 10 * e; };
    auto mettre = [&](Genre g, float l, int app = -1) { el.push_back({g, app, x, l, (int)pil.size() - 1}); x += l; };
    float grossir = zoomR() / 100.f * zoom;
    auto k = [&](float centre) {  // zoom selon la distance à la souris, mesurée sur la disposition au repos
        if (grossir <= 0 || d.sourisX < 0) return 1.f;
        float t = std::fabs(centre + d.decRepos - d.sourisX) / (ic * 2.6f);
        return t >= 1 ? 1.f : 1 + grossir * .5f * (1 + std::cos(t * 3.14159f));
    };
    float repos = 0;  // abscisse au repos, avant zoom
    Musique mu = actifB(L"dock.musique") ? musique() : Musique();
    if (mu.la) {
        debut();
        float lt = std::min(150 * e, (float)std::max(largeurTexte(mu.titre, d.gras), largeurTexte(mu.artiste, d.petit)) + 4 * e);
        if (mu.pochette.l) { mettre(POCHETTE, ic); x += 9 * e; }
        mettre(MORCEAU, lt); x += 6 * e;
        for (Genre g : {PREC, LECTURE, SUIV}) mettre(g, 24 * e);
        fin();
    }
    debut();
    repos = x;
    auto icone = [&](Genre g, int app) {
        float z = k(repos + ic / 2);
        repos += ic + esp;
        mettre(g, ic * z, app);
        x += esp;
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
        debut(RGB(18, 92, 58), true);
        mettre(DISCORD, ic * .62f + 9 * e + std::max(largeurTexte(tr(L"Discord"), d.gras), largeurTexte(L"0:00:00", d.petit)) + 4 * e);
        fin();
    }
    x -= 10 * e;
    float L = (float)(d.r.right - d.r.left), dec = lireValeur(L"dock.position") == L"gauche" ? d.m + 12 * e : lireValeur(L"dock.position") == L"droite" ? L - d.m - 12 * e - x : (L - x) / 2;
    dec = std::floor(std::max(dec, (float)d.m / 2));
    if (zoom == 0) d.decRepos = dec;
    for (auto& q : el) q.x += dec;
    for (auto& q : pil) q.x += dec;
}
static bool iconesEnVolet() { return actifB(L"dock.icones") && (lireValeur(L"dock.icones") == L"volet" ? !iconesVisibles().empty() : iconesVisibles().size() > 10); }
static float largeurRepos(Dock& d) {
    std::vector<El> e;
    std::vector<Pil> p;
    int s = d.sourisX;
    d.sourisX = -1;
    disposer(d, 0, e, p);
    d.sourisX = s;
    return p.empty() ? 0 : p.back().x + p.back().l - p.front().x;
}
static void chargerFond(Dock& d) {
    RECT z = d.r;
    if (actifB(L"dock.direct")) {
        Panneau p;  // même capture que les menus ; la barre s'exclut elle-même des captures
        p.ecran = z; p.l = z.right - z.left; p.h = z.bottom - z.top; p.m = 0;
        Image im;
        if (capturer(p, im)) {
            uint32_t h = 2166136261u;
            for (size_t i = 0; i < im.p.size(); i += 97) h = (h ^ (im.p[i] & 0xFCFCFC)) * 16777619u;
            if (h == d.empreinte && d.fond.l) return;
            d.empreinte = h;
            d.fond = std::move(im);
        }
    } else d.fond = morceauFondEcran(d.mon, z);
    flouter(d.fond, (int)(reg.flou * d.ech / 2 + .5f));
    for (auto& p : d.pil) p.lp = 0;
}
static void chargerIcones(Dock& d) {
    int a = (int)(d.ic + .5f), b = (int)(d.ic * (1 + zoomR() / 100.f) + .5f);
    for (auto& p : apps) {
        if (p.nette.l == a && (b == a ? !p.grande.l : p.grande.l == b)) continue;
        p.nette = iconeApp(p, a);
        p.grande = b > a ? iconeApp(p, b) : Image();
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
    if (k.im.l != c) k.im = reduire(imageDepuisIcone(k.ic, 32), c);
    collerLisse(im, k.im, std::floor(x + .5f), std::floor(y + .5f), (float)c);
}
static void composerDock(Dock& d, Image& im) {
    im.taille(d.r.right - d.r.left, d.r.bottom - d.r.top);
    float e = d.ech, esp = val(L"dock.espace") * e;
    std::vector<Pil> anc = std::move(d.pil);
    disposer(d, d.zoomA, d.el, d.pil);
    int y0 = im.h - d.bas - d.H;
    float mil = y0 + d.H / 2.f;
    for (size_t i = 0; i < d.pil.size(); i++) {
        Pil& p = d.pil[i];
        int l = (int)(p.l + .5f), x = (int)(p.x + .5f);
        Palette q = pal;
        if (p.perso) { q.teinte = p.teinte; q.opacite = .82f; q.clair = false; q.texte = BLANC; q.trait = BLANC; q.cible = .5f; }
        bool garde = i < anc.size() && anc[i].lp == l && anc[i].perso == p.perso && (int)(anc[i].x + .5f) == x;
        if (garde) p.plaque = std::move(anc[i].plaque);
        else {
            Image f;
            f.taille(l + 2 * d.m, d.H + 2 * d.m);
            for (int b = 0; b < f.h; b++) for (int a = 0; a < f.l; a++) f.en(a, b) = d.fond.lire(x - d.m + a, y0 - d.m + b);
            verre(f, p.plaque, d.m, l, d.H, e, reg, q, true);
        }
        p.lp = l;
        for (int b = 0; b < p.plaque.h; b++) for (int a = 0; a < p.plaque.l; a++) {
            int u = x - d.m + a, v = y0 - d.m + b;
            if (u >= 0 && v >= 0 && u < im.l && v < im.h) im.en(u, v) = poser(im.en(u, v), p.plaque.en(a, b));
        }
    }
    Musique mu = musique();
    std::wstring ind = lireValeur(L"dock.indicateur");
    for (size_t i = 0; i < d.el.size(); i++) {
        El& q = d.el[i];
        bool sv = (int)i == d.survol;
        COLORREF tx = pal.texte;
        RECT r{(LONG)q.x, y0, (LONG)(q.x + q.l), y0 + d.H};
        float base = mil + d.ic / 2, haut = base - q.l;
        auto fondSurvol = [&](float g) { if (sv) pave(im, q.x - g, y0 + 6 * e, q.l + 2 * g, d.H - 12 * e, 9 * e, pal.trait, .13f); };
        switch (q.g) {
            case APP: {
                App& a = apps[q.app];
                haut -= std::fabs(std::sin(a.saut * 3.14159f)) * 14 * e;
                bool av = std::find(a.fen.begin(), a.fen.end(), g_avant) != a.fen.end();
                if (av || (sv && d.zoomA < .05f)) pave(im, q.x - esp / 2, y0 + 4 * e, q.l + esp, d.H - 8 * e, 10 * e, pal.trait, av ? .16f : .10f, av ? .12f : 0, e);
                const Image& ic = q.l > d.ic + .6f && a.grande.l ? a.grande : a.nette;
                if (ic.l) collerLisse(im, ic, q.x, haut, q.l, (int)i == d.appui ? .7f : 1);
                else { pave(im, q.x, haut, q.l, q.l, q.l * .24f, RGB(90, 98, 118), 1, .2f, e); ecrireImage(im, a.nom.substr(0, 1), {(LONG)q.x, (LONG)haut, (LONG)(q.x + q.l), (LONG)base}, d.gras, BLANC, DT_CENTER); }
                int n = std::min<int>(3, (int)a.fen.size());
                if (n && ind != L"aucun") {
                    COLORREF c = a.alerte ? RGB(255, 160, 60) : av ? reg.survol : pal.trait;
                    float cx = q.x + q.l / 2, by = y0 + d.H - 5.5f * e;
                    if (ind == L"traits") pave(im, cx - (av ? 9 : 5) * e, by, (av ? 18 : 10) * e, 3 * e, 1.5f * e, c, av || a.alerte ? 1 : .6f);
                    else for (int t = 0; t < n; t++) pave(im, cx + (t - (n - 1) / 2.f) * 6 * e - 2 * e, by - .5f * e, 4 * e, 4 * e, 2 * e, c, av || a.alerte ? 1 : .65f);
                }
                break;
            }
            case DEMARRER: {
                pave(im, q.x, haut, q.l, q.l, q.l * .25f, pal.trait, sv ? .22f : .13f, .16f, e);
                float t = q.l * .115f;
                for (int b = 0; b < 3; b++) for (int a = 0; a < 3; a++) pave(im, q.x + q.l * (.27f + a * .23f) - t / 2, haut + q.l * (.27f + b * .23f) - t / 2, t, t, t * .35f, tx, .95f);
                break;
            }
            case CORBEILLE: {
                static Image c;
                if (c.l != (int)(d.ic + .5f)) c = iconeCoquille(L"shell:RecycleBinFolder", (int)(d.ic + .5f));
                if (c.l) collerLisse(im, c, q.x, haut, q.l);
                else { pave(im, q.x + q.l * .24f, haut + q.l * .3f, q.l * .52f, q.l * .58f, 5 * e, tx, .8f); pave(im, q.x + q.l * .16f, haut + q.l * .17f, q.l * .68f, q.l * .08f, 2 * e, tx, .8f); }
                break;
            }
            case TRAIT: pave(im, q.x + q.l / 2 - .6f * e, y0 + d.H * .27f, 1.2f * e, d.H * .46f, .6f * e, pal.trait, .24f); break;
            case BUREAU: pave(im, q.x + q.l - 2 * e, y0 + d.H * .25f, 2 * e, d.H * .5f, e, pal.trait, sv ? .9f : .35f); break;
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
                DWORD fl = 0;
                bool net = InternetGetConnectedState(&fl, 0);
                bool fil = (fl & 2) != 0;  // réseau local, câble ou Wi-Fi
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
            case POCHETTE: collerLisse(im, mu.pochette, q.x, mil - q.l / 2, q.l, 1, 8 * e); break;
            case MORCEAU:
                ecrireImage(im, mu.titre, {r.left, (LONG)(mil - 17 * e), r.right, (LONG)(mil + e)}, d.gras, tx);
                ecrireImage(im, mu.artiste, {r.left, (LONG)mil, r.right, (LONG)(mil + 16 * e)}, d.petit, pal.grise);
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
                if (mu.joue) { pave(im, cx - 5 * e, mil - 6 * e, 3.4f * e, 12 * e, e, tx, 1); pave(im, cx + 1.6f * e, mil - 6 * e, 3.4f * e, 12 * e, e, tx, 1); }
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
    // Nom au survol
    if (d.survol >= 0 && d.survol < (int)d.el.size() && actifB(L"dock.libelles") && !voletOuvert() && !fenetreApercus()) {
        El& q = d.el[d.survol];
        std::wstring t = q.g == APP ? (apps[q.app].fen.size() > 1 ? apps[q.app].nom + L" (" + std::to_wstring(apps[q.app].fen.size()) + L")" : apps[q.app].nom) : q.g == DEMARRER ? tr(L"Applications") : q.g == CORBEILLE ? tr(L"Corbeille") :
            q.g == ICONE ? (q.app < (int)icones.size() ? icones[q.app].nom : L"") : q.g == WINDOWS ? (iconesEnVolet() ? tr(L"Icônes cachées") : tr(L"Barre de Windows, 10 s")) : q.g == BUREAU ? tr(L"Afficher le bureau") : q.g == SYSTEME ? (g_volume < 0 ? tr(L"Centre de contrôle") : tr(L"Volume ") + std::to_wstring((int)(g_volume * 100 + .5f)) + L" %") : L"";
        if (!t.empty()) {
            float l = std::min(280 * e, largeurTexte(t, d.petit) + 20 * e), h = 25 * e, x = std::clamp(q.x + q.l / 2 - l / 2, 2.f, im.l - l - 2), y = std::min((float)y0, mil + d.ic / 2 - q.l) - h - 8 * e;
            pave(im, x, y, l, h, 9 * e, pal.clair ? RGB(250, 251, 253) : RGB(26, 28, 36), .94f, .22f, e);
            ecrireImage(im, t, {(LONG)(x + 8 * e), (LONG)y, (LONG)(x + l - 8 * e), (LONG)(y + h)}, d.petit, pal.texte, DT_CENTER);
        }
    }
}
static void afficher(Dock& d) {
    if (!d.fond.l || d.plein) return;
    Image im;
    composerDock(d, im);
    Dib b(im.l, im.h);
    if (!b) return;
    std::copy(im.p.begin(), im.p.end(), b.bits);
    POINT s{}, p{d.r.left, d.r.top + (int)(d.sortie * (d.H + d.bas + d.m))};
    SIZE z{im.l, im.h};
    BLENDFUNCTION f{AC_SRC_OVER, 0, (BYTE)(255 * std::clamp(1.6f - 1.6f * d.sortie, 0.f, 1.f)), AC_SRC_ALPHA};
    GdiFlush();
    UpdateLayeredWindow(d.w, nullptr, &p, &z, b.dc, &s, 0, &f, ULW_ALPHA);
}
static void toutAfficher() { for (Dock* d : docks) afficher(*d); }
static void animer(Dock& d) { SetTimer(d.w, 1, 15, nullptr); }

static void placer(Dock& d, bool refaireFond) {  // taille, position, zone réservée
    MONITORINFO mi{};
    mi.cbSize = sizeof mi;
    if (!GetMonitorInfoW(d.ecran, &mi)) return;
    UINT dx = 96, dy = 96;
    GetDpiForMonitor(d.ecran, MDT_EFFECTIVE_DPI, &dx, &dy);
    d.ech = std::clamp(dx / 96.f, 1.f, 4.f);
    d.mon = mi.rcMonitor;
    polices(d);
    d.m = (int)(22 * d.ech);
    d.ic = std::floor(std::clamp(val(L"dock.taille"), 24, 80) * d.ech);
    int L = d.mon.right - d.mon.left;
    d.r = {0, 0, L, 10};
    while (d.ic > 18 * d.ech && largeurRepos(d) > L - 2 * d.m) d.ic -= 2;  // trop d'icônes : on réduit
    d.H = (int)(d.ic + 18 * d.ech);
    int marge = (int)(std::clamp(val(L"dock.marge"), 0, 40) * d.ech), zoom = (int)(d.ic * zoomR() / 100.f);
    // Largeur arrondie avec de la marge : ouvrir une fenêtre ne force pas à relire le fond d'écran
    int pas = (int)(d.ic * 6), larg = std::min(L, ((int)(largeurRepos(d) + 2 * d.m + zoom * 3.4f + 24 * d.ech) + pas - 1) / pas * pas);
    RECT avantR = d.fond.l ? d.place : RECT{};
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
    SetWindowDisplayAffinity(d.w, actifB(L"dock.direct") ? 0x11 : 0);
    d.pil.clear();
    d.place = d.r;
    if (refaireFond || !EqualRect(&avantR, &d.r)) { d.empreinte = 0; chargerFond(d); }
    chargerIcones(d);
    SetWindowPos(d.bord, HWND_TOPMOST, d.mon.left, d.mon.bottom - 2, L, 2, SWP_NOACTIVATE | (auto_ ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    if (!auto_) { d.voulueCachee = false; d.sortie = 0; }
    if (actifB(L"dock.direct")) SetTimer(d.w, 2, 70, nullptr); else KillTimer(d.w, 2);
    afficher(d);
    SetWindowPos(d.w, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | (d.plein ? SWP_HIDEWINDOW : SWP_SHOWWINDOW));
}
static void toutPlacer(bool fond = false) { reg = lireReglages(); pal = palette(reg); fermerApercus(); for (Dock* d : docks) placer(*d, fond); }

// ---------------------------------------------------------------- Actions
static void activer(HWND h) {
    if (IsIconic(h)) ShowWindowAsync(h, SW_RESTORE);
    SetForegroundWindow(h);
}
static void lancerApp(App& a) {
    if (actifB(L"dock.rebond")) { a.saut = .001f; for (Dock* d : docks) animer(*d); }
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
static BOOL menuVerre(HMENU m, POINT p, HWND w) {
    Reglages r = lireReglages();
    r.ligne = 31; r.texte = 13; r.marge = 6; r.arrondi = 14; r.animation = true; r.vitesse = 45; r.icones = false; r.gras = false; r.delai = 180;
    r.styleSurvol = L"plein"; r.ouverture = L"fondu"; r.largeur = 190; r.sansRaccourcis = r.sansTraits = false; r.opacite = std::max(r.opacite, 55);
    SetForegroundWindow(w);
    BOOL c = montrerMenu(m, TPM_RETURNCMD | TPM_NONOTIFY | TPM_BOTTOMALIGN | TPM_CENTERALIGN, p.x, p.y, w, nullptr, &r);
    DestroyMenu(m);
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
    auto l = [&](UINT id, const std::wstring& t, UINT f = 0) { AppendMenuW(m, f, id, t.c_str()); };
    auto trait = [&] { AppendMenuW(m, MF_SEPARATOR, 0, nullptr); };
    if (q && q->g == APP) {
        std::wstring cle = apps[q->app].cible;
        App& a = apps[q->app];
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
        while (n < apps.size() && apps[n].cible != cle) n++;  // la liste a pu bouger pendant que le menu était ouvert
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
        if (c == 3 && n > 0) std::swap(apps[n], apps[n - 1]);
        if (c == 4 && n + 1 < apps.size() && apps[n + 1].epingle) std::swap(apps[n], apps[n + 1]);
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
            std::wstring s = minuscules(musique().source);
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
        Musique m;
        if (q.g == MORCEAU) m = musique();
        e.nom = q.g == APP ? apps[q.app].nom : q.g == ICONE ? (q.app < (int)icones.size() ? icones[q.app].nom : L"") : q.g == DEMARRER ? tr(L"Applications") : q.g == CORBEILLE ? tr(L"Corbeille") : q.g == BUREAU ? tr(L"Afficher le bureau") :
            q.g == WINDOWS ? tr(L"Icônes cachées") : q.g == SYSTEME ? tr(L"Centre de contrôle") : q.g == HORLOGE ? heure() + L" " + date() : q.g == MORCEAU ? m.titre + L", " + m.artiste : q.g == PREC ? tr(L"Morceau précédent") : q.g == LECTURE ? tr(L"Lecture ou pause") :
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
            if (d.appui >= 0 && d.appui < (int)d.el.size() && d.el[d.appui].g == APP && (w & MK_LBUTTON)) {  // glisser pour réordonner
                int de = d.el[d.appui].app;
                if (i >= 0 && i != d.appui && d.el[i].g == APP && apps[de].epingle && apps[d.el[i].app].epingle) {
                    App a = apps[de];
                    int vers = d.el[i].app;
                    apps.erase(apps.begin() + de);
                    apps.insert(apps.begin() + vers, a);
                    d.appui = i;
                    d.glisse = true;
                }
            }
            bool zoom = zoomR() > 0;
            if (i != d.survol) { d.survol = i; if (i >= 0 && d.el[i].g == ICONE) clicIcone(d.el[i].app, WM_MOUSEMOVE); d.survolDepuis = GetTickCount64(); if (fenetreApercus()) { if (i >= 0 && d.el[i].g == APP && !apps[d.el[i].app].fen.empty()) ouvrirApercus(d, d.el[i]); else fermerApercus(); } }
            else if (!zoom || x == d.sourisX) return 0;
            d.sourisX = x;
            animer(d);
            return 0;
        }
        case WM_MOUSELEAVE:
            d.survol = -1;
            d.appui = -1;
            if (actifB(L"dock.autoMasque") && !voletOuvert()) d.voulueCachee = true;
            d.survolDepuis = GetTickCount64();
            animer(d);
            return 0;
        case WM_LBUTTONDOWN: d.appui = sousSouris(d, GET_X_LPARAM(l), GET_Y_LPARAM(l)); d.glisse = false; afficher(d); return 0;
        case WM_LBUTTONUP: {
            int i = sousSouris(d, GET_X_LPARAM(l), GET_Y_LPARAM(l)), a = d.appui;
            d.appui = -1;
            if (d.glisse) { d.glisse = false; sauverEpingles(); toutAfficher(); }
            else if (i >= 0 && i == a) clic(d, i);
            afficher(d);
            return 0;
        }
        case WM_MBUTTONUP: { int i = sousSouris(d, GET_X_LPARAM(l), GET_Y_LPARAM(l)); if (i >= 0 && d.el[i].g == ICONE) clicIcone(d.el[i].app, WM_MBUTTONUP); if (i >= 0 && d.el[i].g == APP) lancerApp(apps[d.el[i].app]); if (i >= 0 && d.el[i].g == SYSTEME) { basculerMuet(); g_volume = lireVolume(&g_muet); afficher(d); } return 0; }
        case WM_RBUTTONUP: { int i = sousSouris(d, GET_X_LPARAM(l), GET_Y_LPARAM(l)); if (i >= 0 && d.el[i].g == ICONE) { fermerVolet(); clicIcone(d.el[i].app, WM_RBUTTONUP); } else menuDock(d, i); return 0; }
        case WM_LBUTTONDBLCLK: { int i = sousSouris(d, GET_X_LPARAM(l), GET_Y_LPARAM(l)); if (i >= 0 && d.el[i].g == ICONE) { clicIcone(d.el[i].app, WM_LBUTTONDBLCLK); return 0; } d.appui = i; return 0; }
        case WM_GETOBJECT: { LRESULT r; if (repondreAcces(h, w, l, tr(L"Barre des tâches"), [&d] { return accesDock(d); }, r)) return r; break; }
        case WM_MOUSEWHEEL: {
            POINT q{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            ScreenToClient(h, &q);
            int i = sousSouris(d, q.x, q.y), s = GET_WHEEL_DELTA_WPARAM(w) > 0 ? 1 : -1;
            if (i < 0) return 0;
            if (d.el[i].g == SYSTEME) { if (g_volume >= 0) { reglerVolume(g_volume + s * .02f); g_volume = lireVolume(&g_muet); afficher(d); } }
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
            if (w == 2) { if (!d.plein && d.sortie < 1) { uint32_t e = d.empreinte; chargerFond(d); if (e != d.empreinte) afficher(d); } return 0; }
            if (w == 1) {
                bool bouge = false;
                auto vers = [&](float& a, float b, float v) { if (a == b) return; a += (b - a) * v; if (std::fabs(a - b) < .01f) a = b; else bouge = true; };
                vers(d.zoomA, d.survol >= 0 && zoomR() > 0 && d.el[d.survol].g <= CORBEILLE ? 1.f : 0.f, .28f);
                if (!d.voulueCachee || GetTickCount64() - d.survolDepuis > 450 || g_montrerWindows) vers(d.sortie, d.voulueCachee ? 1.f : 0.f, .26f); else bouge = true;
                for (auto& a : apps) if (a.saut > 0) { a.saut += .028f; if (a.saut >= 2) a.saut = 0; else bouge = true; }
                bool ap = actifB(L"dock.apercus") && d.survol >= 0 && d.el[d.survol].g == APP && !apps[d.el[d.survol].app].fen.empty() && !voletOuvert() && !fenetreApercus() && d.appui < 0;
                if (ap && GetTickCount64() - d.survolDepuis > 380) ouvrirApercus(d, d.el[d.survol]); else bouge |= ap;
                if (!bouge) { KillTimer(h, 1); if (d.zoomA == 0) d.sourisX = -1; }
                afficher(d);
            }
            return 0;
        case WM_ZONE:
            if (w == ABN_FULLSCREENAPP) {
                HMONITOR f = MonitorFromWindow(GetForegroundWindow(), MONITOR_DEFAULTTOPRIMARY);
                d.plein = l && f == d.ecran;
                ShowWindow(h, d.plein ? SW_HIDE : SW_SHOWNA);
                if (!d.plein) { SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); afficher(d); }
            }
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
struct Tuile { std::wstring nom, cible; Image ic; bool vue = false; };
static struct {
    HWND w = nullptr;
    int quoi = 0, l = 0, h = 0, m = 0, defil = 0, choix = 0, total = 0, foc = -1;
    float ech = 1, x = 0;
    bool lumiere = false;
    Image plaque;
    std::vector<ZoneV> z;
    std::function<void(float)> glisse;
    RECT rg{};
    POINT cur{-1, -1};
    std::wstring recherche;
    std::vector<Tuile> applis;
    std::vector<int> vues;
    std::vector<SonAppli> sons;
    HFONT titre = nullptr, gras = nullptr, normal = nullptr, petit = nullptr, sym = nullptr;
    Dock* d = nullptr;
    ULONGLONG ferme = 0;
    int fermeQuoi = 0;
} V;
static int voletOuvert() { return V.w ? V.quoi : 0; }

static void chargerApplis() {
    Com<IShellItem> dossier;
    Com<IEnumShellItems> en;
    if (SUCCEEDED(SHCreateItemFromParsingName(L"shell:AppsFolder", nullptr, IIDP(dossier))) && dossier.p && SUCCEEDED(dossier->BindToHandler(nullptr, BHID_EnumItems, IIDP(en))) && en.p) {
        Com<IShellItem> i;
        while (en->Next(1, &i, nullptr) == S_OK) {
            PWSTR n = nullptr, c = nullptr;
            if (SUCCEEDED(i->GetDisplayName(SIGDN_NORMALDISPLAY, &n)) && SUCCEEDED(i->GetDisplayName(SIGDN_PARENTRELATIVEPARSING, &c))) V.applis.push_back({n, std::wstring(L"shell:AppsFolder\\") + c, {}, false});
            CoTaskMemFree(n);
            CoTaskMemFree(c);
        }
    }
    if (V.applis.empty()) {  // secours : raccourcis du menu Démarrer
        std::function<void(const std::wstring&, int)> lire = [&](const std::wstring& d, int prof) {
            WIN32_FIND_DATAW f;
            HANDLE h = FindFirstFileW((d + L"\\*").c_str(), &f);
            if (h == INVALID_HANDLE_VALUE) return;
            do {
                std::wstring n = f.cFileName;
                if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (n[0] != L'.' && prof < 4) lire(d + L"\\" + n, prof + 1); }
                else if (n.size() > 4 && minuscules(n.substr(n.size() - 4)) == L".lnk") V.applis.push_back({n.substr(0, n.size() - 4), d + L"\\" + n, {}, false});
            } while (FindNextFileW(h, &f));
            FindClose(h);
        };
        for (auto id : {&FOLDERID_Programs, &FOLDERID_CommonPrograms}) { PWSTR p = nullptr; if (SUCCEEDED(SHGetKnownFolderPath(*id, 0, nullptr, &p))) { lire(p, 0); CoTaskMemFree(p); } }
    }
    std::sort(V.applis.begin(), V.applis.end(), [](const Tuile& a, const Tuile& b) { return CompareStringEx(LOCALE_NAME_USER_DEFAULT, NORM_IGNORECASE, a.nom.c_str(), -1, b.nom.c_str(), -1, nullptr, nullptr, 0) == CSTR_LESS_THAN; });
}
static void filtrer() {
    V.vues.clear();
    std::wstring q = minuscules(V.recherche);
    for (int passe = 0; passe < 2; passe++)  // d'abord les noms qui commencent par la recherche
        for (size_t i = 0; i < V.applis.size(); i++) {
            size_t p = minuscules(V.applis[i].nom).find(q);
            if (passe == 0 ? p == 0 : p != std::wstring::npos && p > 0) V.vues.push_back((int)i);
        }
    V.choix = 0;
    V.defil = 0;
}
static bool surV(const RECT& r) { return PtInRect(&r, V.cur); }
static void zoneV(RECT r, std::function<void()> f, std::function<void(float)> g = nullptr) { V.z.push_back({r, f, g, g_nomV, g_valV}); nommer(L""); }
static void lancerChoix() { if (V.choix < (int)V.vues.size()) { std::wstring c = V.applis[V.vues[V.choix]].cible; fermerVolet(); lancer(c); } }
static bool confirmer(const wchar_t* t) { return MessageBoxW(nullptr, t, L"WinShift", MB_OKCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2 | MB_TOPMOST | MB_SETFOREGROUND) == IDOK; }
static void alimentation(Image& im, float x, float y, float larg, COLORREF tx) {
    float e = V.ech, l = (larg - 3 * 8 * e) / 4;
    const wchar_t *N[] = {tr(L"Verrouiller"), tr(L"Veille"), tr(L"Redémarrer"), tr(L"Éteindre")};
    for (int i = 0; i < 4; i++) {
        RECT r{(LONG)(x + i * (l + 8 * e)), (LONG)y, (LONG)(x + i * (l + 8 * e) + l), (LONG)(y + 34 * e)};
        pave(im, (float)r.left, (float)r.top, l, 34 * e, 11 * e, pal.trait, surV(r) ? .2f : .10f, .10f, e);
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
static void curseur(Image& im, float x, float y, float l, float h, float v, COLORREF c, std::function<void(float)> f) {
    pave(im, x, y, l, h, h / 2, pal.trait, .16f);
    if (v > 0) pave(im, x, y, std::max(h, l * v), h, h / 2, c, .95f);
    zoneV({(LONG)x, (LONG)(y - 4 * V.ech), (LONG)(x + l), (LONG)(y + h + 4 * V.ech)}, nullptr, f);
}
static void peindreLanceur(Image& im) {
    float e = V.ech, x = V.m + 20 * e, y = V.m + 18 * e, l = V.l - 40 * e;
    COLORREF tx = pal.texte;
    pave(im, x, y, l, 40 * e, 13 * e, pal.trait, .12f, .14f, e);
    ecrireImage(im, V.recherche.empty() ? tr(L"Rechercher une appli") : V.recherche, {(LONG)(x + 16 * e), (LONG)y, (LONG)(x + l - 16 * e), (LONG)(y + 40 * e)}, V.normal, V.recherche.empty() ? pal.grise : tx);
    if (!V.recherche.empty()) pave(im, x + 18 * e + std::min((float)largeurTexte(V.recherche, V.normal), l - 40 * e), y + 11 * e, 1.6f * e, 18 * e, e, reg.survol, 1);
    y += 54 * e;
    int col = 6, larg = (int)(l / col), haut = (int)(92 * e), vis = (int)(V.m + V.h - 66 * e - y);
    V.total = ((int)V.vues.size() + col - 1) / col * haut;
    V.defil = std::clamp(V.defil, 0, std::max(0, V.total - vis));
    int charge = 0;
    for (size_t k = 0; k < V.vues.size(); k++) {
        int cx = (int)x + (int)(k % col) * larg, cy = (int)y + (int)(k / col) * haut - V.defil;
        if (cy < y - 4 || cy + haut > y + vis + 4 * e) continue;
        Tuile& t = V.applis[V.vues[k]];
        RECT r{cx, cy, cx + larg, cy + haut};
        bool ch = (int)k == V.choix && !V.recherche.empty();
        if (surV(r) || ch) pave(im, cx + 3 * e, cy + 2 * e, larg - 6 * e, haut - 4 * e, 14 * e, ch ? reg.survol : pal.trait, ch ? .55f : .13f, .12f, e);
        int c = (int)(42 * e);
        if (!t.vue && charge < 8) { t.vue = true; charge++; t.ic = iconeCoquille(t.cible, c); App a; if (!t.ic.l && t.cible.rfind(L"shell:", 0) != 0 && lireRaccourci(t.cible, a)) t.ic = iconeFichier(a.exe, c); }
        if (t.ic.l) collerLisse(im, t.ic, cx + (larg - c) / 2.f, cy + 12 * e, (float)c);
        else pave(im, cx + (larg - c) / 2.f, cy + 12 * e, (float)c, (float)c, 11 * e, pal.trait, .16f);
        ecrireImage(im, t.nom, {(LONG)(cx + 7 * e), (LONG)(cy + 59 * e), (LONG)(cx + larg - 7 * e), (LONG)(cy + 82 * e)}, V.petit, tx, DT_CENTER);
        std::wstring cb = t.cible;
        nommer(t.nom);
        zoneV(r, [cb] { fermerVolet(); lancer(cb); });
    }
    if (charge) SetTimer(V.w, 1, 10, nullptr); else KillTimer(V.w, 1);  // les icônes arrivent par petits groupes
    if (V.vues.empty()) ecrireImage(im, tr(L"Aucune appli ne correspond."), {(LONG)x, (LONG)y, (LONG)(x + l), (LONG)(y + 40 * e)}, V.normal, pal.grise, DT_CENTER);
    if (V.total > vis) pave(im, V.m + V.l - 11 * e, y + (vis - vis * vis / (float)V.total) * V.defil / std::max(1, V.total - vis), 4 * e, vis * vis / (float)V.total, 2 * e, pal.trait, .35f);
    alimentation(im, x, V.m + V.h - 52 * e, l, tx);
}
static bool modeSombre() { DWORD v = 1, t = sizeof v; RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &v, &t); return !v; }
static void basculerSombre() {
    DWORD v = modeSombre();
    for (auto n : {L"AppsUseLightTheme", L"SystemUsesLightTheme"}) RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", n, REG_DWORD, &v, sizeof v);
    DWORD_PTR r;
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"ImmersiveColorSet", SMTO_ABORTIFHUNG, 200, &r);
}
static void peindreCentre(Image& im) {
    float e = V.ech, x = V.m + 18 * e, y = V.m + 18 * e, l = V.l - 36 * e, g = 10 * e;
    COLORREF tx = pal.texte;
    auto tuile = [&](int c, int n, float h, const wchar_t* t, const std::wstring& s, bool on, std::function<void()> f) {
        float w = (l - (n - 1) * g) / n, X = x + c * (w + g);
        RECT r{(LONG)X, (LONG)y, (LONG)(X + w), (LONG)(y + h)};
        pave(im, X, y, w, h, 15 * e, on ? reg.survol : pal.trait, on ? .92f : surV(r) ? .2f : .11f, .13f, e);
        ecrireImage(im, t, {(LONG)(X + 12 * e), (LONG)(y + (s.empty() ? 0 : 9 * e)), (LONG)(X + w - 8 * e), (LONG)(y + (s.empty() ? h : 29 * e))}, V.gras, on ? BLANC : tx, s.empty() ? DT_CENTER : DT_LEFT);
        nommer(s.empty() ? std::wstring(t) + (on ? std::wstring(L", ") + tr(L"allumé") : L"") : std::wstring(t) + L", " + s);
        if (!s.empty()) ecrireImage(im, s, {(LONG)(X + 12 * e), (LONG)(y + 28 * e), (LONG)(X + w - 8 * e), (LONG)(y + 46 * e)}, V.petit, on ? BLANC : pal.grise);
        zoneV(r, f);
    };
    auto page = [](const wchar_t* u) { return [u] { fermerVolet(); lancer(u); }; };
    DWORD fl = 0;
    bool net = InternetGetConnectedState(&fl, 0);
    tuile(0, 2, 54 * e, tr(L"Réseau"), net ? tr(L"Connecté") : tr(L"Hors ligne"), net, page(L"ms-settings:network-status"));
    tuile(1, 2, 54 * e, tr(L"Bluetooth"), tr(L"Réglages"), false, page(L"ms-settings:bluetooth"));
    y += 54 * e + g;
    bool so = modeSombre();
    tuile(0, 3, 40 * e, tr(L"Sombre"), L"", so, [] { basculerSombre(); });
    tuile(1, 3, 40 * e, tr(L"Capture"), L"", false, page(L"ms-screenclip:"));
    tuile(2, 3, 40 * e, tr(L"Réglages"), L"", false, page(L"ms-settings:"));
    y += 40 * e + g;
    Musique mu = musique();
    if (mu.la) {
        pave(im, x, y, l, 66 * e, 15 * e, pal.trait, .11f, .13f, e);
        float tx0 = x + 12 * e;
        if (mu.pochette.l) { collerLisse(im, mu.pochette, x + 9 * e, y + 9 * e, 48 * e, 1, 9 * e); tx0 += 56 * e; }
        ecrireImage(im, mu.titre, {(LONG)tx0, (LONG)(y + 13 * e), (LONG)(x + l - 96 * e), (LONG)(y + 33 * e)}, V.gras, tx);
        ecrireImage(im, mu.artiste, {(LONG)tx0, (LONG)(y + 33 * e), (LONG)(x + l - 96 * e), (LONG)(y + 51 * e)}, V.petit, pal.grise);
        for (int i = 0; i < 3; i++) {
            float cx = x + l - (78 - i * 29) * e, cy = y + 33 * e;
            if (i == 1 && mu.joue) { pave(im, cx - 5 * e, cy - 6 * e, 3.4f * e, 12 * e, e, tx, 1); pave(im, cx + 1.6f * e, cy - 6 * e, 3.4f * e, 12 * e, e, tx, 1); }
            else triangle(im, cx, cy, (i == 1 ? 9 : 7) * e, i ? 1 : -1, tx);
            nommer(i == 0 ? tr(L"Morceau précédent") : i == 1 ? tr(L"Lecture ou pause") : tr(L"Morceau suivant"));
            zoneV({(LONG)(cx - 14 * e), (LONG)(cy - 16 * e), (LONG)(cx + 14 * e), (LONG)(cy + 16 * e)}, [i] { commanderMusique(i == 0 ? M_PRECEDENT : i == 1 ? M_LECTURE : M_SUIVANT); });
        }
        y += 66 * e + g;
    }
    pave(im, x, y, l, 62 * e, 15 * e, pal.trait, .11f, .13f, e);
    ecrireImage(im, g_volume < 0 ? tr(L"Aucune sortie audio") : g_muet ? tr(L"Son coupé") : tr(L"Volume"), {(LONG)(x + 14 * e), (LONG)(y + 8 * e), (LONG)(x + l - 60 * e), (LONG)(y + 28 * e)}, V.gras, tx);
    if (g_volume >= 0) {
        ecrireImage(im, std::to_wstring((int)(g_volume * 100 + .5f)) + L" %", {(LONG)(x + l - 80 * e), (LONG)(y + 8 * e), (LONG)(x + l - 14 * e), (LONG)(y + 28 * e)}, V.petit, pal.grise, DT_RIGHT);
        nommer(tr(L"Couper ou remettre le son"));
        zoneV({(LONG)x, (LONG)y, (LONG)(x + l), (LONG)(y + 30 * e)}, [] { basculerMuet(); g_volume = lireVolume(&g_muet); });
        nommer(tr(L"Volume"), g_volume);
        curseur(im, x + 14 * e, y + 36 * e, l - 28 * e, 14 * e, g_muet ? 0 : g_volume, reg.survol, [](float v) { reglerVolume(v); g_volume = lireVolume(&g_muet); });
    }
    y += 62 * e + g;
    if (V.lumiere) {
        int v = std::max(0, g_lumiere.load());
        pave(im, x, y, l, 62 * e, 15 * e, pal.trait, .11f, .13f, e);
        ecrireImage(im, tr(L"Luminosité"), {(LONG)(x + 14 * e), (LONG)(y + 8 * e), (LONG)(x + l - 60 * e), (LONG)(y + 28 * e)}, V.gras, tx);
        ecrireImage(im, std::to_wstring(v) + L" %", {(LONG)(x + l - 80 * e), (LONG)(y + 8 * e), (LONG)(x + l - 14 * e), (LONG)(y + 28 * e)}, V.petit, pal.grise, DT_RIGHT);
        nommer(tr(L"Luminosité"), v / 100.f);
        curseur(im, x + 14 * e, y + 36 * e, l - 28 * e, 14 * e, v / 100.f, RGB(255, 190, 80), reglerLumiere);
        y += 62 * e + g;
    }
    if (!V.sons.empty()) {
        float h = (V.sons.size() * 27 + 16) * e;
        pave(im, x, y, l, h, 15 * e, pal.trait, .11f, .13f, e);
        for (size_t i = 0; i < V.sons.size(); i++) {
            float cy = y + (10 + i * 27) * e;
            ecrireImage(im, V.sons[i].nom, {(LONG)(x + 14 * e), (LONG)cy, (LONG)(x + 126 * e), (LONG)(cy + 22 * e)}, V.petit, tx);
            nommer(V.sons[i].nom, V.sons[i].volume);
            curseur(im, x + 132 * e, cy + 6 * e, l - 146 * e, 10 * e, V.sons[i].muet ? 0 : V.sons[i].volume, pal.clair ? RGB(90, 98, 112) : RGB(235, 238, 243), [i](float v) { if (i < V.sons.size()) { V.sons[i].volume = v; V.sons[i].muet = false; V.sons[i].ctl->SetMasterVolume(v, nullptr); V.sons[i].ctl->SetMute(FALSE, nullptr); } });
        }
        y += h + g;
    }
    alimentation(im, x, y, l, tx);
}
static void peindreIcones(Image& im) {
    float e = V.ech, x = V.m + 12 * e, y = V.m + 12 * e, c = 44 * e;
    auto v = iconesVisibles();
    std::wstring nom;
    for (size_t k = 0; k < v.size(); k++) {
        float cx = x + (k % 6) * c, cy = y + (k / 6) * c;
        RECT r{(LONG)cx, (LONG)cy, (LONG)(cx + c), (LONG)(cy + c)};
        if (surV(r)) { pave(im, cx + 2 * e, cy + 2 * e, c - 4 * e, c - 4 * e, 11 * e, pal.trait, .16f, .12f, e); nom = icones[v[k]].nom; }
        dessinerIcone(im, icones[v[k]], cx + c / 2 - 11 * e, cy + c / 2 - 11 * e, 22 * e);
        int i = v[k];
        nommer(icones[i].nom);
        zoneV(r, [i] { clicIcone(i, WM_LBUTTONUP); fermerVolet(); });
    }
    if (v.empty()) nom = tr(L"Aucune icône pour l'instant.");
    ecrireImage(im, nom, {(LONG)(x + 6 * e), (LONG)(V.m + V.h - 34 * e), (LONG)(V.m + V.l - 14 * e), (LONG)(V.m + V.h - 10 * e)}, V.petit, pal.grise);
}
static void rouvrirCentre() {  // la luminosité vient d'être trouvée : on lui fait de la place
    if (!V.w || V.quoi != 2 || g_lumiere < 0) return;
    if (V.lumiere) { afficherVolet(); return; }
    Dock* d = V.d;
    float x = V.x;
    fermerVolet();
    V.ferme = 0;
    ouvrirVolet(2, *d, x);
}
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
static void afficherVolet() {
    if (!V.w) return;
    V.z.clear();
    Image im = V.plaque;
    if (V.quoi == 1) peindreLanceur(im); else if (V.quoi == 3) peindreIcones(im); else peindreCentre(im);
    if (V.foc >= (int)V.z.size()) V.foc = -1;
    if (V.foc >= 0) {  // repère de la navigation au clavier
        RECT q = V.z[V.foc].r;
        for (int i = 0; i < 2; i++) pave(im, q.left - (1.f + i) * V.ech, q.top - (1.f + i) * V.ech, q.right - q.left + (2 + 2 * i) * V.ech, q.bottom - q.top + (2 + 2 * i) * V.ech, 12 * V.ech, BLANC, 0, .95f, V.ech);
    }
    Dib b(im.l, im.h);
    if (!b) return;
    std::copy(im.p.begin(), im.p.end(), b.bits);
    POINT s{};
    SIZE z{im.l, im.h};
    BLENDFUNCTION f{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    GdiFlush();
    UpdateLayeredWindow(V.w, nullptr, nullptr, &z, b.dc, &s, 0, &f, ULW_ALPHA);
}
static void fermerVolet() {
    if (!V.w) return;
    HWND w = V.w;
    V.w = nullptr;
    V.ferme = GetTickCount64();
    V.fermeQuoi = V.quoi;
    DestroyWindow(w);
    for (HFONT* f : {&V.titre, &V.gras, &V.normal, &V.petit, &V.sym}) if (*f) { DeleteObject(*f); *f = nullptr; }
    V.plaque = Image();  // icônes et images rendues à Windows
    V.applis = {}; V.vues = {}; V.sons = {}; V.z = {}; V.glisse = nullptr;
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
        case WM_TIMER: afficherVolet(); return 0;
        case WM_MOUSEMOVE: {
            V.cur = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            if (V.glisse) { V.glisse(std::clamp((V.cur.x - V.rg.left) / (float)(V.rg.right - V.rg.left), 0.f, 1.f)); afficherVolet(); return 0; }
            static int avant = -1;
            int i = -1;
            for (size_t k = 0; k < V.z.size(); k++) if (surV(V.z[k].r)) i = (int)k;
            if (i != avant) { avant = i; afficherVolet(); }
            return 0;
        }
        case WM_LBUTTONDOWN:
            V.cur = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            for (size_t k = V.z.size(); k-- > 0;) if (surV(V.z[k].r) && V.z[k].glisse) { V.glisse = V.z[k].glisse; V.rg = V.z[k].r; SetCapture(h); SendMessageW(h, WM_MOUSEMOVE, w, l); break; }
            return 0;
        case WM_LBUTTONUP:
            V.cur = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            if (V.glisse) { V.glisse = nullptr; ReleaseCapture(); toutAfficher(); return 0; }
            for (size_t k = V.z.size(); k-- > 0;) if (surV(V.z[k].r) && V.z[k].clic) { auto f = V.z[k].clic; f(); afficherVolet(); break; }
            return 0;
        case WM_MOUSEWHEEL: V.defil -= GET_WHEEL_DELTA_WPARAM(w) * (int)(92 * V.ech) / 120; afficherVolet(); return 0;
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
            if (d && n) { V.choix = std::clamp(V.choix + d, 0, n - 1); int hl = (int)(92 * V.ech), y = V.choix / 6 * hl; V.defil = std::clamp(V.defil, y - 2 * hl, y); afficherVolet(); }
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
    V.quoi = quoi;
    V.d = &d;
    V.x = x;
    V.foc = -1;
    V.lumiere = quoi == 2 && g_lumiere >= 0;
    if (quoi == 2) suivreLumiere(true, d.ecran, g_principale);
    float e = V.ech = d.ech;
    auto c = [&](float t, int p) { return CreateFontW(-(int)(t * e + .5f), 0, 0, 0, p, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI"); };
    V.gras = c(13, 600); V.normal = c(14.5f, 400); V.petit = c(12, 400);
    V.m = (int)(26 * e);
    g_volume = lireVolume(&g_muet);
    if (quoi == 1) { V.l = (int)(640 * e); V.h = (int)(520 * e); chargerApplis(); filtrer(); }
    else if (quoi == 3) { V.l = (int)(288 * e); V.h = (int)(((iconesVisibles().size() + 5) / 6 * 44 + 52) * e); }
    else {
        V.sons = sonsParAppli();
        V.l = (int)(350 * e);
        V.h = (int)((36 + 54 + 10 + 40 + 10 + 62 + 10 + 34 + (V.lumiere ? 72 : 0) + (musique().la ? 76 : 0) + (V.sons.empty() ? 0 : V.sons.size() * 27 + 26)) * e);
    }
    V.h = std::min(V.h, (int)(d.r.bottom - d.bas - d.H - d.mon.top - 24 * e));
    int X = std::clamp((int)(d.r.left + x) - V.l / 2, (int)(d.mon.left + 10 * e), (int)(d.mon.right - V.l - 10 * e)), Y = d.r.bottom - d.bas - d.H - (int)(12 * e) - V.h;
    Panneau p;
    p.ecran = {X, Y, X + V.l, Y + V.h};
    p.l = V.l; p.h = V.h; p.m = V.m;
    Image f;
    if (!capturer(p, f)) f.taille(V.l + 2 * V.m, V.h + 2 * V.m);
    Reglages r = reg;
    r.opacite = std::max(r.opacite, 62); r.flou = std::max(r.flou, 22); r.arrondi = 24; r.ombre = true;
    verre(f, V.plaque, V.m, V.l, V.h, e, r, palette(r));
    V.cur = {-1, -1};
    V.w = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, kVolet, L"WinShift", WS_POPUP, X - V.m, Y - V.m, V.l + 2 * V.m, V.h + 2 * V.m, nullptr, nullptr, inst, nullptr);
    afficherVolet();
    ShowWindow(V.w, SW_SHOW);
    SetForegroundWindow(V.w);
}

// --------------------------------------------------- Aperçus des fenêtres au survol
static struct { HWND w = nullptr; std::vector<HWND> f; std::vector<HTHUMBNAIL> t; float ech = 1; int l = 0, h = 0, haut = 0, survol = -1; HFONT p = nullptr; Dock* d = nullptr; } A;
static HWND fenetreApercus() { return A.w; }
static void fermerApercus() {
    if (!A.w) return;
    for (auto t : A.t) DwmUnregisterThumbnail(t);
    A.t.clear(); A.f.clear();
    HWND w = A.w;
    A.w = nullptr;
    DestroyWindow(w);
    if (A.p) { DeleteObject(A.p); A.p = nullptr; }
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
            HDC dc = BeginPaint(h, &p);
            RECT c;
            GetClientRect(h, &c);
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
            EndPaint(h, &p);
            return 0;
        }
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
    fermerApercus();
    if (f.empty()) return;
    float e = A.ech = d.ech;
    int marge = (int)(10 * e), max = (int)((d.mon.right - d.mon.left - 40 * e) / (210 * e));
    if ((int)f.size() > max) f.resize(max);
    A.d = &d; A.f = f; A.l = (int)(200 * e); A.h = (int)(124 * e); A.haut = (int)(26 * e); A.survol = -1;
    A.p = CreateFontW(-(int)(12 * e), 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    int L = (int)f.size() * (A.l + marge) + marge, H = A.h + A.haut + 2 * marge;
    int x = std::clamp((int)(d.r.left + q.x + q.l / 2) - L / 2, (int)(d.mon.left + 8 * e), std::max((int)(d.mon.left + 8 * e), (int)(d.mon.right - L - 8 * e))), y = d.r.bottom - d.bas - d.H - (int)(d.ic * zoomR() / 100.f) - H - (int)(10 * e);
    A.w = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kApercu, L"", WS_POPUP, x, y, L, H, nullptr, nullptr, inst, nullptr);
    DWORD rond = 2, bordure = RGB(90, 96, 110);
    DwmSetWindowAttribute(A.w, 33, &rond, 4);
    DwmSetWindowAttribute(A.w, 34, &bordure, 4);
    for (size_t i = 0; i < f.size(); i++) {
        HTHUMBNAIL t = nullptr;
        if (FAILED(DwmRegisterThumbnail(A.w, f[i], &t))) continue;
        SIZE s{};
        DwmQueryThumbnailSourceSize(t, &s);
        float k = std::min(A.l / (float)std::max(1L, s.cx), A.h / (float)std::max(1L, s.cy));
        int w = (int)(s.cx * k), h = (int)(s.cy * k), X = marge + (int)i * (A.l + marge) + (A.l - w) / 2, Y = marge + A.haut + (A.h - h) / 2;
        DWM_THUMBNAIL_PROPERTIES p{};
        p.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE;
        p.rcDestination = {X, Y, X + w, Y + h};
        p.fVisible = TRUE;
        DwmUpdateThumbnailProperties(t, &p);
        A.t.push_back(t);
    }
    ShowWindow(A.w, SW_SHOWNOACTIVATE);
    SetTimer(A.w, 1, 150, nullptr);
    toutAfficher();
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
    for (Dock* d : docks) {
        APPBARDATA a{};
        a.cbSize = sizeof a;
        a.hWnd = d->w;
        if (d->reserve) SHAppBarMessage(ABM_REMOVE, &a);
        SetWindowLongPtrW(d->w, GWLP_USERDATA, 0);
        SetWindowLongPtrW(d->bord, GWLP_USERDATA, 0);
        DestroyWindow(d->w);
        DestroyWindow(d->bord);
        for (HFONT f : {d->gras, d->petit, d->sym}) if (f) DeleteObject(f);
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
    barreWindows(true);
    apps = {};
    identites = {};
    g_appelDepuis = 0;
    HeapCompact(GetProcessHeap(), 0);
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
    g_volume = lireVolume(&g_muet);
    if (actifB(L"dock.masquerWindows")) barreWindows(false);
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
    if (!g_montrerWindows && actifB(L"dock.masquerWindows") && barreWindowsVisible()) barreWindows(false);  // Windows la fait parfois réapparaître
    std::wstring h = heure() + date();
    if (h != avantH) { avantH = h; dessin = true; }
    if (t % 3 == 0) {
        if (actifB(L"dock.discord")) {
            ULONGLONG m = GetTickCount64();
            DWORD quel = 0;
            if (appelDiscord(&quel)) {
                g_appelVu = m;
                // Mémorisé avec le numéro du processus : un redémarrage de WinShift ne remet pas la durée à zéro
                std::wstring cle = std::to_wstring(quel) + L"/", s = lireValeur(L"dock.appel");
                if (!g_appelDepuis) { g_appelDepuis = m; if (s.rfind(cle, 0) == 0) { ULONGLONG t = _wcstoui64(s.c_str() + cle.size(), nullptr, 10); if (t && t < m) g_appelDepuis = t; } ecrireValeur(L"dock.appel", cle + std::to_wstring(g_appelDepuis)); toutPlacer(); }
            }
            else if (m - g_appelVu > 8000 && (g_appelDepuis || lireValeur(L"dock.appel") != L"-")) { bool la = g_appelDepuis != 0; g_appelDepuis = 0; ecrireValeur(L"dock.appel", L"-"); if (la) toutPlacer(); }
        } else if (g_appelDepuis) { g_appelDepuis = 0; toutPlacer(); }
        bool mu;
        float v = lireVolume(&mu);
        if (v != g_volume || mu != g_muet) { g_volume = v; g_muet = mu; dessin = true; }
        if (lister()) toutPlacer(); else if (GetForegroundWindow() != g_avant && !voletOuvert()) maj();
    }
    if (g_appelDepuis) dessin = true;
    if (t % 30 == 0) dessin = true;  // batterie, réseau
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
