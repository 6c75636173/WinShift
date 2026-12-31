// Panneaux de la barre : lanceur, centre de contrôle, applis en arrière-plan, musique, calendrier et Discord.
// Chacun sort de son bouton comme une goutte. Inclus par barre.cpp.
#pragma once
enum { V_AUCUN, V_LANCEUR, V_CENTRE, V_FOND, V_MUSIQUE, V_CALENDRIER, V_DISCORD };

struct ZoneV { RECT r; std::function<void()> clic; std::function<void(float)> glisse; std::wstring nom; float v; };
static std::wstring g_nomV;  // nom et valeur de la prochaine zone, pour les lecteurs d'écran
static float g_valV = -1;
static void nommer(const std::wstring& n, float v = -1) { g_nomV = n; g_valV = v; }
struct Tuile { std::wstring nom, cible; Image ic; int etat = 0; };  // 0 : icône pas encore demandée, 1 : demandée, 2 : reçue
// Le verre d'un panneau, réuni à la barre tant qu'il bouge. Il survit au panneau le temps de rentrer dans son bouton.
struct Goutte {
    HWND w = nullptr;
    Dock* d = nullptr;
    Genre bulle = APP;            // bulle de la barre d'où sort le panneau
    float bx = 0, bl = 0;         // le bouton, à l'écran
    float ech = 1, op = -1;
    int m = 0, l = 0, h = 0, H = 0;  // marge, largeur, hauteur du moment, hauteur maximale
    POINT pos{};
    Image fond, plaque, calque, im;  // derrière, verre, contenu, résultat
    Dib* surface = nullptr;
    Elastique t;                  // 0 : dans le bouton, 1 : posé
    bool ferme = false, verreSale = true;
    ~Goutte() { delete surface; }
    int bas() const { return pos.y + m + H; }
    bool pose() const { return t.x == 1 && t.v == 0; }
};
static std::unique_ptr<Goutte> g_goutte;  // ouverte ou en train de rentrer
static struct {
    HWND w = nullptr, retour = nullptr;  // retour : fenêtre à remettre devant en fermant
    int quoi = 0, l = 0, h = 0, m = 0, H = 0, choix = 0, total = 0, foc = -1, nSons = 0;  // H : hauteur maximale, h : hauteur du moment
    int haut = 0;                 // où commence le panneau dans l'image
    float ech = 1, al = 1, dt = 0;
    bool sale = false, bouge = false;
    Ressort defil, pMusique, pLumiere, pSons;
    float butDefil = 0;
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
    int mois = 0;                 // décalage du calendrier
    int micro = -1;               // -1 : inconnu, 0 : ouvert, 1 : coupé
    ULONGLONG ferme = 0;
    int fermeQuoi = 0;
} V;
static std::vector<Tuile> g_applis;   // gardées d'une ouverture à l'autre ; les icônes sont rendues après une minute
static bool g_applisPretes = false;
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
        int m = microCoupe();
        auDessin([n, m] {
            if (!V.w || (V.quoi != V_CENTRE && V.quoi != V_DISCORD)) return;
            V.micro = m;
            if (V.nSons && (int)n->size() > V.nSons) n->resize(V.nSons);  // la place est déjà réservée
            if (!V.glisse && !n->empty()) V.sons = std::move(*n);
            afficherVolet();
        });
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
static const wchar_t* symbole(const wchar_t* s) { return V.sym ? s : L""; }  // police d'icônes de Windows 10 et 11
static void carteV(Image& im, float x, float y, float l, float h, float r, float plus = 0) { paveV(im, x, y, l, h, r, pal.trait, (pal.clair ? .06f : .075f) + plus, pal.clair ? .35f : .15f); }
// Bouton en verre : symbole au-dessus du texte s'il y a la place, sinon texte seul
static void boutonV(Image& im, RECT r, const wchar_t* s, const std::wstring& t, bool on, std::function<void()> f, COLORREF c = CLR_INVALID, const std::wstring& nom = L"") {
    float e = V.ech, x = (float)r.left, y = (float)r.top, l = (float)(r.right - r.left), h = (float)(r.bottom - r.top), sv = lueurV(r, nom.empty() ? t + s : nom);
    COLORREF tx = on ? BLANC : pal.texte;
    if (on) paveV(im, x, y, l, h, std::min(15 * e, h / 2), c == CLR_INVALID ? reg.survol : c, .92f + .08f * sv, .16f); else carteV(im, x, y, l, h, std::min(15 * e, h / 2), .10f * sv);
    bool sym = V.sym && *s, texte = !t.empty();
    if (sym) texteV(im, s, {r.left, r.top + (texte ? (LONG)(h * .14f) : 0), r.right, texte ? (LONG)(y + h * .60f) : r.bottom}, V.sym, tx, DT_CENTER);
    if (texte) texteV(im, t, {(LONG)(x + 2 * e), sym ? (LONG)(y + h * .56f) : r.top, (LONG)(x + l - 2 * e), sym ? (LONG)(y + h * .92f) : r.bottom}, V.petit, tx, DT_CENTER);
    nommer(nom.empty() ? t + (on && c == CLR_INVALID ? std::wstring(L", ") + tr(L"allumé") : L"") : nom);
    zoneV(r, f);
}
static RECT rectV(float x, float y, float l, float h) { return {(LONG)(x + .5f), (LONG)(y + .5f), (LONG)(x + l + .5f), (LONG)(y + h + .5f)}; }
static void alimentation(Image& im, float x, float y, float larg) {
    float e = V.ech, g = 8 * e, l = (larg - 3 * g) / 4;
    const wchar_t *N[] = {tr(L"Verrouiller"), tr(L"Veille"), tr(L"Redémarrer"), tr(L"Éteindre")}, *S[] = {L"\xE72E", L"\xE708", L"\xE777", L"\xE7E8"};
    for (int i = 0; i < 4; i++) boutonV(im, rectV(x + i * (l + g), y, l, 50 * e), S[i], N[i], false, [i] {
        fermerVolet();
        if (i == 0) LockWorkStation();
        if (i == 1) SetSuspendState(FALSE, FALSE, FALSE);
        if (i == 2 && confirmer(tr(L"Redémarrer le PC maintenant ?\nEnregistrez votre travail avant."))) lancer(L"shutdown.exe", L"/r /t 0");
        if (i == 3 && confirmer(tr(L"Éteindre le PC maintenant ?\nEnregistrez votre travail avant."))) lancer(L"shutdown.exe", L"/s /t 0");
    });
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
static void curseur(Image& im, float x, float y, float l, float h, float v, const wchar_t* s, std::function<void(float)> f) {
    COLORREF plein = pal.clair ? RGB(70, 78, 92) : RGB(244, 245, 247);
    paveV(im, x, y, l, h, h / 2, pal.trait, .13f, .08f);
    if (v > 0) paveV(im, x, y, std::max(h, l * v), h, h / 2, plein, .95f);
    if (V.sym && *s && h > 18 * V.ech) texteV(im, s, rectV(x + 5 * V.ech, y, h, h), V.sym, v * l > h ? (pal.clair ? BLANC : RGB(60, 64, 74)) : pal.grise, DT_CENTER);
    zoneV({(LONG)x, (LONG)(y - 3 * V.ech), (LONG)(x + l), (LONG)(y + h + 3 * V.ech)}, nullptr, f);
}
static const wchar_t* symboleSon() { return g_muet || g_volume <= 0 ? L"\xE74F" : g_volume < .34f ? L"\xE993" : g_volume < .67f ? L"\xE994" : L"\xE995"; }

// --------------------------------------------------------------- Lanceur
static const int kColonnes = 4;
static float ligneLanceur() { return 94 * V.ech; }
static void peindreLanceur(Image& im) {
    float e = V.ech, x = V.m + 16 * e, y = V.haut + 16 * e, l = V.l - 32 * e;
    COLORREF tx = pal.texte;
    carteV(im, x, y, l, 42 * e, 15 * e, .03f);
    float dt = V.sym ? 40 * e : 16 * e;
    if (V.sym) texteV(im, L"\xE721", rectV(x + 8 * e, y, 32 * e, 42 * e), V.sym, pal.grise, DT_CENTER);
    texteV(im, V.recherche.empty() ? tr(L"Rechercher une appli") : V.recherche, rectV(x + dt, y, l - dt - 16 * e, 42 * e), V.normal, V.recherche.empty() ? pal.grise : tx);
    paveV(im, x + dt + 1 * e + (V.recherche.empty() ? 0 : std::min((float)largeurTexte(V.recherche, V.normal), l - dt - 20 * e)), y + 12 * e, 1.5f * e, 18 * e, e, reg.survol, 1);
    y += 54 * e;
    int col = kColonnes, larg = (int)(l / col), haut = (int)ligneLanceur(), vis = (int)(V.haut + V.h - 80 * e - y);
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
        if (float s = lueurV(r, t.cible); s > 0 || ch) paveV(im, cx + 3 * e, cy + 2 * e, larg - 6 * e, haut - 4 * e, 16 * e, ch ? reg.survol : pal.trait, ch ? .55f : .13f * s, ch ? .16f : .16f * s);
        int c = (int)(44 * e);
        if (!t.etat && g_goutte && g_goutte->pose()) demanderIcone(t, c);  // une fois ouvert : l'ouverture reste fluide
        if (t.ic.l) collerLisse(im, t.ic, cx + (larg - c) / 2.f, cy + 12 * e, (float)c);
        else paveV(im, cx + (larg - c) / 2.f, cy + 12 * e, (float)c, (float)c, 12 * e, pal.trait, .10f);
        texteV(im, t.nom, {(LONG)(cx + 6 * e), (LONG)(cy + 61 * e), (LONG)(cx + larg - 6 * e), (LONG)(cy + 84 * e)}, V.petit, tx, DT_CENTER);
        std::wstring cb = t.cible;
        nommer(t.nom);
        zoneV(r, [cb] { fermerVolet(); lancer(cb); });
    }
    std::copy(dessus.begin(), dessus.end(), &im.p[(size_t)a0 * im.l]);
    std::copy(dessous.begin(), dessous.end(), &im.p[(size_t)bas0 * im.l]);
    // Le bord de la liste s'estompe au lieu d'être coupé net
    auto fondu = [&](int y0, int n, bool bas) { for (int j = 0; j < n; j++) { float f = (j + .5f) / n; uint32_t* o = &im.p[(size_t)(bas ? y0 - 1 - j : y0 + j) * im.l]; for (int i = (int)x; i < (int)(x + l); i++) if (o[i]) o[i] = estomper(o[i], f); } };
    if (defil < (int)max) fondu(bas0, (int)(34 * e), true);
    if (defil > 0) fondu(haut0, (int)(16 * e), false);
    if (V.vues.empty() && g_applisPretes) texteV(im, tr(L"Aucune appli ne correspond."), rectV(x, y, l, 40 * e), V.normal, pal.grise, DT_CENTER);
    if (V.total > vis) paveV(im, V.m + V.l - 10 * e, y + (vis - vis * vis / (float)V.total) * V.defil.x / std::max(1.f, max), 4 * e, vis * vis / (float)V.total, 2 * e, pal.trait, .30f);
    alimentation(im, x, V.haut + V.h - 66 * e, l);
}

// ---------------------------------------------------- Centre de contrôle
static bool modeSombre() { DWORD v = 1, t = sizeof v; RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &v, &t); return !v; }
static void basculerSombre() {
    DWORD v = modeSombre();
    for (auto n : {L"AppsUseLightTheme", L"SystemUsesLightTheme"}) RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", n, REG_DWORD, &v, sizeof v);
    DWORD_PTR r;
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"ImmersiveColorSet", SMTO_ABORTIFHUNG, 200, &r);
}
// Une section arrive : le panneau s'agrandit d'abord, elle s'éclaire ensuite
static float apparait(float t) { return std::clamp((t - .35f) / .65f, 0.f, 1.f); }
static void commandes(Image& im, float cx, float cy, float pas, float grand) {  // précédent, lecture, suivant
    float e = V.ech;
    auto mu = musique();
    for (int i = 0; i < 3; i++) {
        float X = cx + (i - 1) * pas, t = i == 1 ? grand : 15 * e;
        RECT r = rectV(X - std::max(t, 15 * e), cy - std::max(t, 16 * e), 2 * std::max(t, 15 * e), 2 * std::max(t, 16 * e));
        COLORREF c = pal.texte;
        nommer(i == 0 ? tr(L"Morceau précédent") : i == 1 ? tr(L"Lecture ou pause") : tr(L"Morceau suivant"));
        float s = lueurV(r, L"commande" + std::to_wstring(i));
        if (i == 1 && grand > 16 * e) { paveV(im, X - t, cy - t, 2 * t, 2 * t, t, pal.clair ? RGB(30, 33, 40) : BLANC, .92f + .08f * s); c = pal.clair ? BLANC : RGB(24, 26, 32); }
        else paveV(im, X - 15 * e, cy - 15 * e, 30 * e, 30 * e, 15 * e, pal.trait, .14f * s);
        float k = i == 1 && grand > 16 * e ? 1.25f : 1;
        if (i == 1 && mu->joue) { paveV(im, X - 5 * e * k, cy - 6 * e * k, 3.4f * e * k, 12 * e * k, e, c, 1); paveV(im, X + 1.6f * e * k, cy - 6 * e * k, 3.4f * e * k, 12 * e * k, e, c, 1); }
        else { triangle(im, X + (i == 1 ? e : 0), cy, (i == 1 ? 9 : 7) * e * k, i ? 1 : -1, c); if (i != 1) paveV(im, X + (i ? 4.5f : -6) * e, cy - 5 * e, 1.8f * e, 10 * e, e, c, 1); }
        zoneV(r, [i] { commanderMusique(i == 0 ? M_PRECEDENT : i == 1 ? M_LECTURE : M_SUIVANT); });
    }
}
static float hauteurCentre(float mu, float lu, float so) { return (16 + 58 + 8 + 56 + 8 + 66 + 8 + 50 + 16 + 74 * lu + 76 * mu + (V.nSons ? (V.nSons * 28 + 26) * so : 0)) * V.ech; }
static void peindreCentre(Image& im) {
    float e = V.ech, x = V.m + 16 * e, y = V.haut + 16 * e, l = V.l - 32 * e, g = 8 * e;
    COLORREF tx = pal.texte;
    auto grande = [&](int c, const wchar_t* s, const wchar_t* t, const std::wstring& d, bool on, const wchar_t* page) {
        float w = (l - g) / 2, X = x + c * (w + g), rond = 34 * e;
        RECT r = rectV(X, y, w, 58 * e);
        carteV(im, X, y, w, 58 * e, 17 * e, .09f * lueurV(r, t));
        paveV(im, X + 11 * e, y + 12 * e, rond, rond, rond / 2, on ? reg.survol : pal.trait, on ? 1 : .14f, .12f);
        if (V.sym) texteV(im, s, rectV(X + 11 * e, y + 12 * e, rond, rond), V.sym, on ? BLANC : tx, DT_CENTER);
        texteV(im, t, rectV(X + 53 * e, y + 11 * e, w - 58 * e, 20 * e), V.gras, tx);
        texteV(im, d, rectV(X + 53 * e, y + 29 * e, w - 58 * e, 18 * e), V.petit, pal.grise);
        nommer(std::wstring(t) + L", " + d);
        zoneV(r, [page] { fermerVolet(); lancer(page); });
    };
    grande(0, g_cable ? L"\xE839" : L"\xE701", tr(L"Réseau"), g_reseau ? tr(L"Connecté") : tr(L"Hors ligne"), g_reseau, L"ms-settings:network-status");
    grande(1, L"\xE702", tr(L"Bluetooth"), tr(L"Réglages"), false, L"ms-settings:bluetooth");
    y += 58 * e + g;
    float w = (l - 2 * g) / 3;
    boutonV(im, rectV(x, y, w, 56 * e), L"\xE708", tr(L"Sombre"), modeSombre(), [] { basculerSombre(); });
    boutonV(im, rectV(x + w + g, y, w, 56 * e), L"\xE722", tr(L"Capture"), false, [] { fermerVolet(); lancer(L"ms-screenclip:"); });
    boutonV(im, rectV(x + 2 * (w + g), y, w, 56 * e), L"\xE713", tr(L"Réglages"), false, [] { fermerVolet(); lancer(L"ms-settings:"); });
    y += 56 * e + g;
    auto mu = musique();
    V.al = apparait(V.pMusique.x);
    if (mu->la && V.al > 0) {
        carteV(im, x, y, l, 68 * e, 17 * e);
        float t0 = x + 14 * e;
        if (mu->pochette.l) { collerLisse(im, mu->pochette, x + 9 * e, y + 9 * e, 50 * e, V.al, 11 * e); t0 += 57 * e; }
        texteV(im, mu->titre, {(LONG)t0, (LONG)(y + 14 * e), (LONG)(x + l - 104 * e), (LONG)(y + 34 * e)}, V.gras, tx);
        texteV(im, mu->artiste, {(LONG)t0, (LONG)(y + 34 * e), (LONG)(x + l - 104 * e), (LONG)(y + 52 * e)}, V.petit, pal.grise);
        commandes(im, x + l - 52 * e, y + 34 * e, 31 * e, 15 * e);
        y += (68 * e + g) * V.pMusique.x;
    }
    V.al = 1;
    auto reglette = [&](const std::wstring& t, const std::wstring& nom, float v, const wchar_t* s, std::function<void(float)> f, std::function<void()> clic) {
        carteV(im, x, y, l, 66 * e, 17 * e);
        texteV(im, t, rectV(x + 14 * e, y + 7 * e, l - 80 * e, 20 * e), V.gras, tx);
        if (v < 0) return;
        texteV(im, std::to_wstring((int)(v * 100 + .5f)) + L" %", rectV(x + l - 80 * e, y + 7 * e, 66 * e, 20 * e), V.petit, pal.grise, DT_RIGHT);
        if (clic) { nommer(tr(L"Couper ou remettre le son")); zoneV(rectV(x, y, l, 27 * e), clic); }
        nommer(nom, v);
        curseur(im, x + 12 * e, y + 31 * e, l - 24 * e, 24 * e, clic && g_muet ? 0 : v, s, f);
    };
    reglette(g_volume < 0 ? tr(L"Aucune sortie audio") : g_muet ? tr(L"Son coupé") : tr(L"Volume"), tr(L"Volume"), g_volume, symboleSon(), [](float v) { changerVolume(v); }, [] { couperSon(); });
    y += 66 * e + g;
    V.al = apparait(V.pLumiere.x);
    if (V.al > 0) {
        reglette(tr(L"Luminosité"), tr(L"Luminosité"), std::max(0, g_lumiere.load()) / 100.f, L"\xE706", reglerLumiere, nullptr);
        y += (66 * e + g) * V.pLumiere.x;
    }
    V.al = apparait(V.pSons.x);
    if (!V.sons.empty() && V.al > 0) {
        float h = (V.sons.size() * 28 + 18) * e;
        carteV(im, x, y, l, h, 17 * e);
        for (size_t i = 0; i < V.sons.size(); i++) {
            float cy = y + (11 + i * 28) * e;
            texteV(im, V.sons[i].nom, rectV(x + 14 * e, cy, 112 * e, 23 * e), V.petit, tx);
            nommer(V.sons[i].nom, V.sons[i].volume);
            curseur(im, x + 130 * e, cy + 5 * e, l - 186 * e, 13 * e, V.sons[i].muet ? 0 : V.sons[i].volume, L"", [i](float v) { if (i < V.sons.size()) { V.sons[i].volume = v; V.sons[i].muet = false; reglerSon(V.sons[i].nom, v); } });
            texteV(im, std::to_wstring((int)(V.sons[i].volume * 100 + .5f)) + L" %", rectV(x + l - 52 * e, cy, 42 * e, 23 * e), V.petit, pal.grise, DT_RIGHT);
        }
        y += (h + g) * V.pSons.x;
    }
    V.al = 1;
    alimentation(im, x, V.haut + V.h - 66 * e, l);
}

// ------------------------------------------------ Applis en arrière-plan
static float hauteurFond() { return (16 + 26 + 40 * std::clamp<int>((int)iconesVisibles().size(), 1, 12) + 12) * V.ech; }
static void peindreFond(Image& im) {
    float e = V.ech, x = V.m + 10 * e, y = V.haut + 12 * e, l = V.l - 20 * e;
    texteV(im, tr(L"Applis en arrière-plan"), rectV(x + 10 * e, y, l - 20 * e, 22 * e), V.petit, pal.grise);
    y += 27 * e;
    paveV(im, x + 10 * e, y - 1 * e, l - 20 * e, 1 * e, 0, pal.trait, .12f);
    y += 3 * e;
    auto v = iconesVisibles();
    if (v.empty()) texteV(im, tr(L"Aucune icône pour l'instant."), rectV(x + 10 * e, y, l - 20 * e, 40 * e), V.petit, pal.grise);
    for (size_t k = 0; k < v.size() && k < 12; k++, y += 40 * e) {
        Icone& q = icones[v[k]];
        RECT r = rectV(x, y, l, 40 * e);
        float s = lueurV(r, L"fond" + std::to_wstring(v[k]));
        paveV(im, x, y + e, l, 38 * e, 13 * e, pal.trait, .13f * s, .12f * s);
        dessinerIcone(im, q, x + 12 * e, y + 10 * e, 20 * e);
        std::wstring nom = q.appli.empty() ? q.nom : q.appli, sous = q.nom.empty() || nom == q.nom || q.nom.rfind(nom, 0) == 0 ? L"" : q.nom;
        texteV(im, nom, rectV(x + 43 * e, y + (sous.empty() ? 0 : 3 * e), l - 52 * e, sous.empty() ? 40 * e : 19 * e), V.normal, pal.texte);
        if (!sous.empty()) texteV(im, sous, rectV(x + 43 * e, y + 20 * e, l - 52 * e, 16 * e), V.petit, pal.grise);
        int i = v[k];
        nommer(sous.empty() ? nom : nom + L", " + sous);
        zoneV(r, [i] { clicIcone(i, WM_LBUTTONUP); fermerVolet(); });
    }
}

// --------------------------------------------------------------- Musique
static std::wstring duree(double s) {
    wchar_t b[32];
    int t = std::max(0, (int)s);
    if (t >= 3600) wsprintfW(b, L"%d:%02d:%02d", t / 3600, t / 60 % 60, t % 60); else wsprintfW(b, L"%d:%02d", t / 60, t % 60);
    return b;
}
static void allerAppliMusique() {
    std::wstring s = minuscules(musique()->source);
    if (s.empty()) return;
    for (auto& a : apps) if (!a.fen.empty() && (minuscules(a.aumid) == s || (!a.exe.empty() && s.find(minuscules(nomFichier(a.exe))) != std::wstring::npos) || (!a.exe.empty() && nomFichier(a.famille).rfind(s.substr(0, s.find(L'.')), 0) == 0))) { activer(a.fen[0]); return; }
}
static void peindreMusique(Image& im) {
    float e = V.ech, x = V.m + 18 * e, y = V.haut + 18 * e, l = V.l - 36 * e, c = 88 * e;
    auto mu = musique();
    if (mu->pochette.l) collerLisse(im, mu->pochette, x, y, c, 1, 16 * e); else { carteV(im, x, y, c, c, 16 * e, .05f); if (V.sym) texteV(im, L"\xE8D6", rectV(x, y, c, c), V.sym, pal.grise, DT_CENTER); }
    std::wstring appli = mu->source;
    for (auto& a : apps) if (!a.exe.empty() && minuscules(mu->source).find(minuscules(nomFichier(a.exe))) != std::wstring::npos) appli = a.nom;
    if (appli.size() > 4 && minuscules(appli.substr(appli.size() - 4)) == L".exe") appli.resize(appli.size() - 4);
    float t0 = x + c + 15 * e, tl = l - c - 15 * e;
    if (appli.find(L'!') == std::wstring::npos) texteV(im, appli, rectV(t0, y + 4 * e, tl, 18 * e), V.petit, pal.grise);
    texteV(im, mu->titre, rectV(t0, y + 24 * e, tl, 26 * e), V.titre, pal.texte);
    texteV(im, mu->artiste, rectV(t0, y + 51 * e, tl, 20 * e), V.normal, pal.grise);
    nommer(tr(L"Aller à l'appli"));
    zoneV(rectV(x, y, l, c), [] { fermerVolet(); allerAppliMusique(); });
    y += c + 16 * e;
    double ici = positionMusique(*mu);
    if (mu->duree > 1) {
        paveV(im, x, y, l, 5 * e, 2.5f * e, pal.trait, .16f);
        paveV(im, x, y, std::max(5 * e, l * (float)std::clamp(ici / mu->duree, 0., 1.)), 5 * e, 2.5f * e, pal.texte, .92f);
        texteV(im, duree(ici), rectV(x, y + 8 * e, 80 * e, 16 * e), V.petit, pal.grise);
        texteV(im, duree(mu->duree), rectV(x + l - 80 * e, y + 8 * e, 80 * e, 16 * e), V.petit, pal.grise, DT_RIGHT);
    }
    y += 52 * e;
    commandes(im, x + l / 2, y, 58 * e, 23 * e);
    y += 38 * e;
    if (g_volume >= 0) { nommer(tr(L"Volume"), g_volume); curseur(im, x, y, l, 24 * e, g_muet ? 0 : g_volume, symboleSon(), [](float v) { changerVolume(v); }); }
}

// ------------------------------------------------------------ Calendrier
static void peindreCalendrier(Image& im) {
    float e = V.ech, x = V.m + 18 * e, y = V.haut + 16 * e, l = V.l - 36 * e;
    SYSTEMTIME a;
    GetLocalTime(&a);
    wchar_t b[128] = L"";
    GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &a, nullptr, b, 128);
    texteV(im, b, rectV(x, y, l, 44 * e), V.titre, pal.texte);
    int lh = largeurTexte(b, V.titre);
    wsprintfW(b, L"%02d", a.wSecond);
    texteV(im, b, rectV(x + lh + 6 * e, y + 18 * e, 40 * e, 20 * e), V.petit, pal.grise);
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_LONGDATE, &a, nullptr, b, 128, nullptr);
    if (b[0]) CharUpperBuffW(b, 1);
    texteV(im, b, rectV(x, y + 44 * e, l, 18 * e), V.petit, pal.grise);
    y += 76 * e;
    int total = a.wYear * 12 + a.wMonth - 1 + V.mois;
    SYSTEMTIME p{};
    p.wYear = (WORD)(total / 12); p.wMonth = (WORD)(total % 12 + 1); p.wDay = 1;
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &p, L"MMMM yyyy", b, 128, nullptr);
    if (b[0]) CharUpperBuffW(b, 1);
    texteV(im, b, rectV(x, y, l - 70 * e, 28 * e), V.gras, pal.texte);
    const RECT titre = rectV(x, y, l - 70 * e, 28 * e);
    for (int i = 0; i < 2; i++) {
        RECT r = rectV(x + l - (i ? 28 : 60) * e, y, 28 * e, 28 * e);
        paveV(im, (float)r.left, (float)r.top, 28 * e, 28 * e, 14 * e, pal.trait, .06f + .12f * lueurV(r, i ? L"mois+" : L"mois-"));
        float cx = (r.left + r.right) / 2.f, cy = (r.top + r.bottom) / 2.f, s = i ? 1.f : -1.f;
        Dib t(1, 1);
        Couche k{im, t};
        k.segment(cx - s * 2 * e, cy - 4.5f * e, cx + s * 2.5f * e, cy, 1.6f * e, pal.texte);
        k.segment(cx + s * 2.5f * e, cy, cx - s * 2 * e, cy + 4.5f * e, 1.6f * e, pal.texte);
        nommer(i ? tr(L"Mois suivant") : tr(L"Mois précédent"));
        zoneV(r, [i] { V.mois += i ? 1 : -1; });
    }
    y += 34 * e;
    FILETIME f;
    SystemTimeToFileTime(&p, &f);
    FileTimeToSystemTime(&f, &p);  // calcule le jour de la semaine
    DWORD premier = 0;
    GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_IFIRSTDAYOFWEEK | LOCALE_RETURN_NUMBER, (LPWSTR)&premier, sizeof premier / sizeof(wchar_t));
    float c = l / 7;
    for (int i = 0; i < 7; i++) {
        GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_SSHORTESTDAYNAME1 + (premier + i) % 7, b, 128);
        texteV(im, b, rectV(x + i * c, y, c, 20 * e), V.petit, pal.grise, DT_CENTER);
    }
    y += 23 * e;
    int vide = ((p.wDayOfWeek + 6) % 7 - (int)premier + 7) % 7;  // 0 : lundi
    ULARGE_INTEGER t{{f.dwLowDateTime, f.dwHighDateTime}};
    for (int i = 0; i < 42; i++) {
        ULARGE_INTEGER u = t;
        u.QuadPart += (LONGLONG)(i - vide) * 864000000000LL;
        FILETIME g{u.LowPart, u.HighPart};
        SYSTEMTIME s;
        FileTimeToSystemTime(&g, &s);
        float X = x + (i % 7) * c, Y = y + (i / 7) * 33 * e;
        bool ici = s.wDay == a.wDay && s.wMonth == a.wMonth && s.wYear == a.wYear;
        if (ici) paveV(im, X + c / 2 - 16 * e, Y + .5f * e, 32 * e, 32 * e, 11 * e, pal.clair ? RGB(30, 33, 40) : BLANC, .94f);
        texteV(im, std::to_wstring(s.wDay), rectV(X, Y, c, 33 * e), ici ? V.gras : V.normal, ici ? (pal.clair ? BLANC : RGB(24, 26, 32)) : s.wMonth == p.wMonth ? pal.texte : pal.clair ? RGB(140, 145, 155) : RGB(96, 101, 112), DT_CENTER);
    }
    y += 6 * 33 * e + 10 * e;
    boutonV(im, rectV(x, y, l, 36 * e), L"", tr(L"Notifications de Windows"), false, [] { fermerVolet(); toucheWindows('N'); });
    if (V.mois) { nommer(tr(L"Revenir à aujourd'hui")); zoneV(titre, [] { V.mois = 0; }); }  // en dernier : les autres gardent leur rang au clavier
}

// --------------------------------------------------------------- Discord
static void allerDiscord() { for (auto& a : apps) if (!a.fen.empty() && nomFichier(a.famille).rfind(L"discord", 0) == 0) { activer(a.fen[0]); return; } }
static void peindreDiscord(Image& im) {
    float e = V.ech, x = V.m + 16 * e, y = V.haut + 16 * e, l = V.l - 32 * e, c = 42 * e;
    const Image* ic = nullptr;
    for (auto& a : apps) if (nomFichier(a.famille).rfind(L"discord", 0) == 0 && a.nette.l) ic = a.grande.l ? &a.grande : &a.nette;
    if (ic) collerLisse(im, *ic, x, y, c); else paveV(im, x, y, c, c, c / 2, RGB(88, 101, 242), 1);
    texteV(im, tr(L"Discord"), rectV(x + c + 12 * e, y + 2 * e, l - c - 12 * e, 20 * e), V.gras, pal.texte);
    paveV(im, x + c + 12 * e, y + 28 * e, 7 * e, 7 * e, 3.5f * e, RGB(70, 220, 130), 1);
    texteV(im, dureeAppel(), rectV(x + c + 25 * e, y + 22 * e, l - c - 25 * e, 18 * e), V.petit, pal.clair ? RGB(24, 130, 70) : RGB(120, 230, 165));
    y += c + 14 * e;
    float w = (l - 8 * e) / 2;
    boutonV(im, rectV(x, y, w, 62 * e), V.micro == 1 ? L"\xF781" : L"\xE720", V.micro == 1 ? tr(L"Micro coupé") : tr(L"Couper le micro"), V.micro == 1, [] {
        if (V.micro < 0) return;
        int m = V.micro = !V.micro;
        enFond([m] { couperMicro(m != 0); }, true);
    }, RGB(214, 70, 70));
    boutonV(im, rectV(x + w + 8 * e, y, w, 62 * e), L"\xE717", tr(L"Revenir à l'appel"), true, [] { fermerVolet(); allerDiscord(); }, RGB(38, 158, 88));
    y += 62 * e + 14 * e;
    for (size_t i = 0; i < V.sons.size(); i++) if (minuscules(V.sons[i].nom).find(L"discord") != std::wstring::npos) {
        nommer(tr(L"Volume de Discord"), V.sons[i].volume);
        curseur(im, x, y, l - 52 * e, 24 * e, V.sons[i].volume, L"\xE995", [i](float v) { if (i < V.sons.size()) { V.sons[i].volume = v; reglerSon(V.sons[i].nom, v); } });
        texteV(im, std::to_wstring((int)(V.sons[i].volume * 100 + .5f)) + L" %", rectV(x + l - 46 * e, y, 46 * e, 24 * e), V.petit, pal.grise, DT_RIGHT);
        return;
    }
    texteV(im, tr(L"Micro et volume réglés dans Windows"), rectV(x, y, l, 24 * e), V.petit, pal.grise, DT_CENTER);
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
// ----------------------------------------------------------------- Goutte
static Goutte* goutteDe(const Dock* d) { return g_goutte && g_goutte->d == d ? g_goutte.get() : nullptr; }
static bool trouDe(const Dock& d, int& a, int& b) {
    Goutte* g = goutteDe(&d);
    if (!g) return false;
    a = g->pos.x - d.r.left;
    b = a + g->im.l;
    return true;
}
static void verrePerime(const Dock& d) { if (Goutte* g = goutteDe(&d)) { g->verreSale = true; demanderImages(); } }
static void afficherVolet() { if (V.w) { V.sale = true; demanderImages(); } }
// Place du panneau dans l'image, selon son avancée
static Forme formePanneau(const Goutte& g) {
    float e = std::max(0.f, g.t.x), px = (float)(g.d->r.bottom - g.d->bas - g.d->H);
    float haut = e < 1 ? 1 - std::pow(1 - e, 1.5f) : e, large = e < 1 ? std::pow(haut, 1.35f) : e;
    float y0 = (float)(g.bas() - g.h), y1 = (float)g.bas(), cx = g.pos.x + g.m + g.l / 2.f;
    Forme f;
    f.l = melanger(g.bl * .92f, (float)g.l, large);
    f.x = melanger(g.bx + g.bl / 2, cx, large) - f.l / 2;
    f.y = melanger(px + 6 * g.ech, y0, haut);
    f.h = std::max(2.f, melanger(px + g.d->H * .45f, y1, marche(.35f, .85f, e)) - f.y);
    if (g.pose()) { f.x = (float)(g.pos.x + g.m); f.y = y0; f.l = (float)g.l; f.h = y1 - y0; }
    f.r = std::min(27 * g.ech, std::min(f.l, f.h) / 2);
    f.teinte = pal.teinte;
    f.op = g.op;
    return f;
}
static void dessinerVerre(Goutte& g, const Forme& p) {  // le panneau et le bout de barre qui se trouve dessous
    Dock& d = *g.d;
    const float e = g.ech, pilY = (float)(d.r.bottom - d.bas - d.H), bosse = d.bosse.empty() ? 0 : *std::max_element(d.bosse.begin(), d.bosse.end());
    g.plaque.taille(g.im.l, g.im.h);
    // Tant que le panneau touche la barre, ils ne font qu'un. En s'éloignant, un filet de verre les relie encore, puis cède.
    float vide = std::max(0.f, pilY - p.y - p.h), k = std::max(0.f, 20 * e - 2 * vide), fil = g.bl * .8f * (1 - marche(.74f, 1, g.t.x));
    Forme cou;
    cou.l = fil; cou.r = fil / 2; cou.y = p.y + p.h - 16 * e; cou.h = std::max(2.f, pilY + 12 * e - cou.y);
    cou.x = std::clamp(g.bx + g.bl / 2, p.x + p.r, p.x + p.l - p.r) - fil / 2;
    cou.teinte = p.teinte; cou.op = p.op;
    bool fait = false, touche = pilY - bosse < g.bas() + 5 * e;  // la bosse de la barre atteint le panneau posé : ils se rejoignent aussi
    for (auto& q : d.pil) {
        Forme f = formePil(d, q);
        if (f.x > g.pos.x + g.im.l + d.m || f.x + f.l < g.pos.x - d.m) continue;
        if (!fait && (g.pose() ? q.g == APP && touche : q.g == g.bulle)) {
            Forme deux[] = {p, f};
            peindreVerre(g.plaque, g.pos.x, g.pos.y, {&g.fond, g.pos.x, g.pos.y}, deux, 2, g.pose() ? 9 * e : k, e, reg, !g.pose() && fil > 1.5f * e && vide > 0 ? &cou : nullptr);
            fait = true;
        } else peindreVerre(g.plaque, g.pos.x, g.pos.y, {&d.fond, d.fx, d.fy}, &f, 1, 0, e, reg);
    }
    if (!fait) peindreVerre(g.plaque, g.pos.x, g.pos.y, {&g.fond, g.pos.x, g.pos.y}, &p, 1, 0, e, reg);
    g.verreSale = false;
}
static void montrerGoutte(Goutte& g) {
    Forme p = formePanneau(g);
    if (g.verreSale) dessinerVerre(g, p);
    if (!g.surface) g.surface = new Dib(g.im.l, g.im.h);
    if (!*g.surface) return;
    const Image& c = g.calque;
    const float a = g.pose() ? 1 : marche(g.ferme ? .55f : .42f, g.ferme ? 1.f : .92f, g.t.x), s = std::min(1.f, p.l / g.l), X = p.x - g.pos.x, Y = p.y - g.pos.y;
    const int h0 = g.m + g.H - g.h, dy = (int)std::lround(Y) - h0, L = g.im.l;
    const bool droit = s > .992f;  // à sa taille : simple superposition ; sinon le contenu grandit avec la goutte
    const int b0 = std::max(0, (int)Y + 1), b1 = std::min(g.im.h, (int)(Y + std::min(p.h, g.h * s))), a0 = std::max(0, (int)X + 1), a1 = std::min(L, (int)(X + p.l));
    parBandes(0, g.im.h, L * g.im.h, [&](int j0, int j1) {
        for (int j = j0; j < j1; j++) {
            uint32_t* o = &g.im.p[(size_t)j * L];
            memcpy(o, &g.plaque.p[(size_t)j * L], (size_t)L * 4);
            if (a > 0 && c.l) {
                if (droit) {
                    if (j - dy >= 0 && j - dy < c.h) {
                        const uint32_t* q = &c.p[(size_t)(j - dy) * c.l];
                        for (int i = 0; i < c.l; i++) if (q[i]) o[i] = poser(o[i], a < 1 ? estomper(q[i], a) : q[i]);
                    }
                } else if (j >= b0 && j < b1) {
                    float v = (j + .5f - Y) / s + h0;
                    for (int i = a0; i < a1; i++) if (uint32_t q = bilineaire(c, (i + .5f - X) / s + g.m, v)) o[i] = poser(o[i], estomper(q, a));
                }
            }
            memcpy(g.surface->bits + (size_t)j * L, o, (size_t)L * 4);
        }
    });
    POINT z0{}, ou = g.pos;
    SIZE z{L, g.im.h};
    BLENDFUNCTION f{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    GdiFlush();
    UpdateLayeredWindow(g.w, nullptr, &ou, &z, g.surface->dc, &z0, 0, &f, ULW_ALPHA);
}
static void peindreVolet() {  // le contenu, sur une couche transparente
    Goutte& g = *g_goutte;
    V.sale = V.bouge = false;
    if (V.quoi == V_FOND) V.h = std::min((int)hauteurFond(), V.H);
    if (V.quoi == V_CENTRE) V.h = std::min((int)hauteurCentre(V.pMusique.x, V.pLumiere.x, V.pSons.x), V.H);
    V.haut = V.m + V.H - V.h;
    if (g.h != V.h) { g.h = V.h; g.verreSale = true; }
    Image& im = g.calque;
    im.taille(V.l + 2 * V.m, V.H + 2 * V.m);
    V.z.clear();
    V.al = 1;
    switch (V.quoi) {
        case V_LANCEUR: peindreLanceur(im); break;
        case V_CENTRE: peindreCentre(im); break;
        case V_FOND: peindreFond(im); break;
        case V_MUSIQUE: peindreMusique(im); break;
        case V_CALENDRIER: peindreCalendrier(im); break;
        case V_DISCORD: peindreDiscord(im); break;
    }
    if (V.foc >= (int)V.z.size()) V.foc = -1;
    if (V.foc >= 0) {  // repère de la navigation au clavier
        RECT q = V.z[V.foc].r;
        for (int i = 0; i < 2; i++) pave(im, q.left - (1.f + i) * V.ech, q.top - (1.f + i) * V.ech, q.right - q.left + (2 + 2 * i) * V.ech, q.bottom - q.top + (2 + 2 * i) * V.ech, 12 * V.ech, BLANC, 0, .95f, V.ech);
    }
}
static std::unique_ptr<Goutte> lacherGoutte() {  // la barre reprend d'abord son morceau de verre, puis la fenêtre disparaît
    if (!g_goutte) return nullptr;
    auto g = std::move(g_goutte);
    if (std::find(docks.begin(), docks.end(), g->d) != docks.end()) afficher(*g->d);
    DestroyWindow(g->w);
    return g;
}
static bool avancerVolet(float dt) {
    if (!g_goutte) return false;
    Goutte& g = *g_goutte;
    bool encore = false, taille = false, montrer = g.verreSale;
    if (g.t.avancer(g.ferme ? 0.f : 1.f, dt, g.ferme ? 25.f : 19.f, g.ferme ? 1.f : .74f)) {
        encore = g.verreSale = montrer = true;
        if (g.ferme && g.t.x < .025f) { lacherGoutte(); return false; }
        if (g.pose() && V.quoi == V_LANCEUR) V.sale = true;  // les icônes manquantes se chargent une fois le panneau posé
    }
    if (V.w) {
        if (V.quoi == V_LANCEUR && V.defil.avancer(V.butDefil, dt, 24, .3f)) encore = V.sale = true;
        if (V.quoi == V_CENTRE) {
            taille |= V.pMusique.avancer(musique()->la ? 1.f : 0.f, dt, 22);
            taille |= V.pLumiere.avancer(g_lumiere >= 0 ? 1.f : 0.f, dt, 22);
            if (V.sons.size() && !V.nSons) {
                int place = (int)((V.H - hauteurCentre(musique()->la, g_lumiere >= 0, 0)) / V.ech - 26) / 28;  // petit écran : seulement ce qui tient
                if ((int)V.sons.size() > place) V.sons.resize(std::max(0, place));
                V.nSons = (int)V.sons.size();
            }
            taille |= V.pSons.avancer(V.sons.empty() ? 0.f : 1.f, dt, 22);
        }
        V.dt = dt;
        if (V.sale || V.bouge || taille) { peindreVolet(); montrer = true; }
        encore |= taille || V.bouge;
    }
    if (montrer) montrerGoutte(g);
    return encore;
}
static void fermerVolet() {
    if (!V.w || !g_goutte) return;
    HWND w = V.w;
    Goutte& g = *g_goutte;
    V.w = nullptr;
    V.ferme = GetTickCount64();
    V.fermeQuoi = V.quoi;
    KillTimer(w, 1);
    if (GetCapture() == w) ReleaseCapture();
    if (GetForegroundWindow() == w && IsWindow(V.retour)) SetForegroundWindow(V.retour);
    SetWindowLongPtrW(w, GWL_EXSTYLE, GetWindowLongPtrW(w, GWL_EXSTYLE) | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE);
    g.ferme = true;
    if (g.t.x < .08f) lacherGoutte(); else demanderImages();
    for (HFONT* f : {&V.titre, &V.gras, &V.normal, &V.petit, &V.sym}) jeterPolice(*f);
    V.vues = {}; V.sons = {}; V.z = {}; V.glisse = nullptr;
    V.lueur.clear();
    V.recherche.clear();
    if (V.quoi == V_CENTRE) suivreLumiere(false, nullptr, nullptr);
    if (V.d && actifB(L"dock.autoMasque") && V.d->survol < 0) { V.d->voulueCachee = true; V.d->survolDepuis = 0; }
    if (V.d) animer(*V.d);
}
static const wchar_t* nomVolet() { return V.quoi == V_LANCEUR ? tr(L"Applications") : V.quoi == V_FOND ? tr(L"Applis en arrière-plan") : V.quoi == V_MUSIQUE ? tr(L"Musique") : V.quoi == V_CALENDRIER ? tr(L"Calendrier") : V.quoi == V_DISCORD ? tr(L"Appel Discord") : tr(L"Centre de contrôle"); }
static LRESULT CALLBACK procVolet(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_WINDOWPOSCHANGING && g_goutte) {  // toujours juste sous la barre, même une fois active
        WINDOWPOS* p = (WINDOWPOS*)l;
        if (!(p->flags & SWP_NOZORDER) && g_goutte->d) p->hwndInsertAfter = g_goutte->d->w;
        return 0;
    }
    if (h != V.w) return DefWindowProcW(h, m, w, l);
    switch (m) {
        case WM_GETOBJECT: { LRESULT r; if (repondreAcces(h, w, l, nomVolet(), accesVolet, r)) return r; break; }
        case WM_RBUTTONUP: if (V.quoi == V_FOND) { V.cur = {GET_X_LPARAM(l), GET_Y_LPARAM(l)}; auto v = iconesVisibles(); for (size_t k = 0; k < V.z.size() && k < v.size(); k++) if (surV(V.z[k].r)) { clicIcone(v[k], WM_RBUTTONUP); fermerVolet(); break; } } return 0;
        case WM_ACTIVATE: if (LOWORD(w) == WA_INACTIVE) PostMessageW(h, WM_APP, 0, 0); return 0;
        case WM_APP: fermerVolet(); return 0;
        case WM_TIMER: afficherVolet(); return 0;  // l'heure, l'avancée du morceau, la durée de l'appel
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
        case WM_MOUSEWHEEL:
            if (V.quoi == V_CALENDRIER) V.mois += GET_WHEEL_DELTA_WPARAM(w) > 0 ? -1 : 1;
            else if (V.quoi == V_MUSIQUE && g_volume >= 0) changerVolume(g_volume + (GET_WHEEL_DELTA_WPARAM(w) > 0 ? .02f : -.02f));
            else V.butDefil = std::max(0.f, V.butDefil - GET_WHEEL_DELTA_WPARAM(w) * ligneLanceur() / 120);
            afficherVolet();
            return 0;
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
            int n = (int)V.vues.size(), d = w == VK_RIGHT ? 1 : w == VK_LEFT ? -1 : w == VK_DOWN ? kColonnes : w == VK_UP ? -kColonnes : 0;
            if (w == VK_RETURN) { lancerChoix(); return 0; }
            if (d && n) { V.choix = std::clamp(V.choix + d, 0, n - 1); int hl = (int)ligneLanceur(), y = V.choix / kColonnes * hl; V.butDefil = std::clamp(V.butDefil, y - 2.f * hl, (float)y); afficherVolet(); }
            return 0;
        }
    }
    return DefWindowProcW(h, m, w, l);
}
static void nommerFond() {  // le vrai nom des logiciels, lu dans leur fichier
    for (auto& k : icones) if (k.appli.empty()) {
        HWND h = k.h;
        UINT id = k.id;
        enFond([h, id] {
            DWORD pid = 0;
            GetWindowThreadProcessId(h, &pid);
            std::wstring e = pid ? exeDe(pid) : L"", n = e.empty() ? L"" : nomJoli(e);
            auDessin([h, id, n] { for (auto& k : icones) if (k.h == h && k.id == id && !n.empty()) k.appli = n; if (voletOuvert() == V_FOND) afficherVolet(); });
        }, true);
    }
}
static void ouvrirVolet(int quoi, Dock& d, const El& q) {
    bool meme = V.w ? V.quoi == quoi : GetTickCount64() - V.ferme < 250 && V.fermeQuoi == quoi;  // reclic : on referme
    fermerVolet();
    if (fenetreApercus()) { fermerApercus(); DwmFlush(); DwmFlush(); }  // qu'ils ne soient pas sur la photo
    if (meme) { V.ferme = 0; return; }
    auto ancienne = lacherGoutte();
    V.retour = GetForegroundWindow();
    V.quoi = quoi;
    V.d = &d;
    V.foc = -1;
    V.nSons = V.mois = 0;
    V.micro = -1;
    if (quoi == V_CENTRE) suivreLumiere(true, d.ecran, g_principale);
    if (quoi == V_CENTRE || quoi == V_DISCORD) chargerSons();
    if (quoi == V_FOND) nommerFond();
    float e = V.ech = d.ech;
    auto c = [&](float t, int p, const wchar_t* n = L"Segoe UI") { return CreateFontW(-(int)(t * e + .5f), 0, 0, 0, p, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, n); };
    V.gras = c(13.5f, 600); V.normal = c(14, 400); V.petit = c(12, 400);
    V.titre = quoi == V_CALENDRIER ? c(33, 300) : c(17, 600);
    const wchar_t* s = policeSymboles();
    V.sym = s ? c(17, 400, s) : nullptr;
    V.m = (int)(28 * e);
    int place = (int)(d.r.bottom - d.bas - d.H - d.mon.top - 28 * e), ecart = (int)(13 * e);
    float L = 0, H = 0;
    if (quoi == V_LANCEUR) { L = 446; H = 600 * e; chargerApplis(); filtrer(); }
    if (quoi == V_FOND) { L = 280; H = hauteurFond() + 80 * e; }
    if (quoi == V_MUSIQUE) { L = 356; H = 256 * e; }
    if (quoi == V_CALENDRIER) { L = 322; H = 411 * e; }
    if (quoi == V_DISCORD) { L = 300; H = 190 * e; }
    if (quoi == V_CENTRE) {
        L = 356;
        V.pMusique.poser(musique()->la ? 1.f : 0.f);
        V.pLumiere.poser(g_lumiere >= 0 ? 1.f : 0.f);
        V.pSons.poser(0);
        V.nSons = 5;  // de quoi accueillir la suite sans reprendre de photo de l'écran
        H = hauteurCentre(1, 1, 1) + 1;
        V.nSons = 0;
    }
    V.l = (int)(L * e);
    V.h = V.H = std::min(place, (int)H);
    if (quoi == V_CENTRE) V.h = std::min(V.H, (int)hauteurCentre(V.pMusique.x, V.pLumiere.x, 0));
    if (quoi == V_FOND) V.h = std::min(V.H, (int)hauteurFond());
    int pilY = d.r.bottom - d.bas - d.H;
    int X = std::clamp((int)(d.r.left + q.x + q.l / 2) - V.l / 2, (int)(d.mon.left + 10 * e), (int)(d.mon.right - V.l - 10 * e)), Y = pilY - ecart - V.H;
    g_goutte = std::make_unique<Goutte>();
    Goutte& g = *g_goutte;
    g.d = &d;
    g.bulle = q.pil >= 0 && q.pil < (int)d.pil.size() ? d.pil[q.pil].g : APP;
    g.bx = d.r.left + q.x; g.bl = std::min(q.l, 90 * e);
    if (q.l > g.bl) g.bx += (q.l - g.bl) / 2;
    g.ech = e;
    g.m = V.m; g.l = V.l; g.h = V.h; g.H = V.H;
    g.pos = {X - V.m, Y - V.m};
    g.im.taille(V.l + 2 * V.m, V.m + V.H + ecart + d.H + d.bas);
    Panneau p;
    p.ecran = {g.pos.x, g.pos.y, g.pos.x + g.im.l, g.pos.y + g.im.h};
    p.l = g.im.l; p.h = g.im.h; p.m = 0;
    if (!capturer(p, g.fond)) g.fond.taille(g.im.l, g.im.h);
    if (d.nomA > 0) {  // l'étiquette de l'icône est sur la photo : on comble avec ce qui l'entoure
        RECT z{d.nomR.left + d.r.left - g.pos.x, d.nomR.top + d.r.top - g.pos.y, d.nomR.right + d.r.left - g.pos.x, d.nomR.bottom + d.r.top - g.pos.y};
        InflateRect(&z, (int)(5 * e), (int)(5 * e));
        for (int x = std::max<int>(0, z.left); x < std::min<int>(g.fond.l, z.right); x++) {
            uint32_t a = g.fond.lire(x, z.top - 1), b = g.fond.lire(x, z.bottom);
            for (int y = std::max<int>(0, z.top); y < std::min<int>(g.fond.h, z.bottom); y++) g.fond.en(x, y) = moyenne(a, b, (float)(y - z.top) / (z.bottom - z.top));
        }
    }
    flouter(g.fond, (int)(reg.flou * e / 2 + .5f));
    if (ancienne) {  // l'ancien panneau aussi, mais on sait déjà ce qu'il y avait derrière
        const Goutte& a = *ancienne;
        for (int y = std::max(0, (int)(a.pos.y - g.pos.y)); y < std::min(g.fond.h, (int)(a.pos.y - g.pos.y) + a.fond.h); y++)
            for (int x = std::max(0, (int)(a.pos.x - g.pos.x)); x < std::min(g.fond.l, (int)(a.pos.x - g.pos.x) + a.fond.l); x++) g.fond.en(x, y) = a.fond.p[(size_t)(y + g.pos.y - a.pos.y) * a.fond.l + x + g.pos.x - a.pos.x];
        ancienne.reset();
    }
    // La photo contient la barre elle-même : on remet à sa place ce qu'il y a derrière elle
    float bosse = d.bosse.empty() ? 0 : *std::max_element(d.bosse.begin(), d.bosse.end());
    auto remettre = [&](RECT z) {
        for (int y = std::max<int>(z.top, g.pos.y); y < std::min<int>(z.bottom, g.pos.y + g.im.h); y++) for (int x = std::max<int>(z.left, g.pos.x); x < std::min<int>(z.right, g.pos.x + g.im.l); x++) g.fond.en(x - g.pos.x, y - g.pos.y) = d.fond.lire(x - d.fx, y - d.fy);
    };
    remettre({g.pos.x, (LONG)(pilY - bosse - 12 * e), g.pos.x + g.im.l, g.pos.y + g.im.h});
    g.op = teinteLisible(g.fond, {V.m, V.m + V.H - V.h, V.m + V.l, V.m + V.H}, pal);
    V.cur = {-1, -1};
    V.defil.poser(0);
    V.butDefil = 0;
    V.dt = 0;
    g.w = V.w = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, kVolet, L"WinShift", WS_POPUP, g.pos.x, g.pos.y, g.im.l, g.im.h, nullptr, nullptr, inst, nullptr);
    if (d.affinite) SetWindowDisplayAffinity(V.w, 0x11);  // fond en direct : le panneau ne doit pas se photographier lui-même
    peindreVolet();
    montrerGoutte(g);
    ShowWindow(V.w, SW_SHOW);
    afficher(d);  // la barre laisse au panneau le verre qui se trouve sous lui
    SetForegroundWindow(V.w);
    if (quoi == V_CALENDRIER || quoi == V_DISCORD) SetTimer(V.w, 1, 1000, nullptr);
    if (quoi == V_MUSIQUE) SetTimer(V.w, 1, 500, nullptr);
    demanderImages();
}
