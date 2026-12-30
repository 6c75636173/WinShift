// Verre liquide - appli de réglages
#define VL_APPLI
#define VERSION L"1.1"
#include "effets.cpp"
#include <shellapi.h>
#include <shlobj.h>
#include <commdlg.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <restartmanager.h>
#include <map>
#include <functional>

#define WM_BARRE (WM_APP + 1)
#define WM_MONTRER (WM_APP + 2)
static HWND W;
static float E = 1;
static int S(float v) { return (int)std::lround(v * E); }
static HFONT fTitre, fGros, fNormal, fGras, fPetit;
static int page = 0, defil = 0, hauteurPage = 0;
static POINT cur{-1, -1};
static NOTIFYICONDATAW nid{};
static UINT msgBarre;
static HINSTANCE inst;
static std::wstring alerte;
static const COLORREF BLANC = RGB(255, 255, 255), GRIS = RGB(170, 177, 190), BLEU = RGB(61, 134, 255);

struct Zone { RECT r; std::function<void()> clic; std::function<void(int)> glisse; };
static std::vector<Zone> zones;
static std::function<void(int)> enGlisse;
static std::map<std::wstring, float> anim;  // position animée des interrupteurs
static bool animEnCours = false;

// ---------------------------------------------------------------- Réglages
static bool actif(const wchar_t* n) { return allume(n); }
static void redessiner() { InvalidateRect(W, nullptr, FALSE); }
static void regler(const std::wstring& n, const std::wstring& v) { ecrireValeur(n, v); redessiner(); }
static int nbActifs() {
    int n = 0;
    for (auto e : kEffets) n += allume(e);
    return n;
}
static void toutCouper() {
    for (auto e : kEffets) ecrireValeur(e, !wcscmp(e, L"fenetres.matiere") ? L"aucune" : L"0");
    redessiner();
}
static void adapterMinuteur();
static bool enPause() { return lireValeur(L"appli.pause") == L"1"; }
static bool g_pauseManuelle = false, g_pauseJeu = false;
static void majPause() {
    const wchar_t* v = g_pauseManuelle || g_pauseJeu ? L"1" : L"0";
    if (lireValeur(L"appli.pause") != v) { ecrireValeur(L"appli.pause", v); redessiner(); }
}
static bool pleinEcran() {
    QUERY_USER_NOTIFICATION_STATE q;
    return SUCCEEDED(SHQueryUserNotificationState(&q)) && (q == QUNS_BUSY || q == QUNS_RUNNING_D3D_FULL_SCREEN || q == QUNS_PRESENTATION_MODE);
}

// ----------------------------------------------------- Logiciels surveillés
struct Cible { std::wstring exe, nom; };
static std::vector<Cible> cibles() {
    std::vector<Cible> c = {{L"explorer.exe", L"Explorateur et bureau"}, {L"notepad.exe", L"Bloc-notes"}, {L"mspaint.exe", L"Paint"}, {L"winrar.exe", L"WinRAR"}, {L"7zfm.exe", L"7-Zip"}};
    std::wstring s = lireValeur(L"cibles.ajoutees");
    for (size_t i = 0, j; i < s.size(); i = j + 1) {
        j = s.find(L'|', i);
        if (j == std::wstring::npos) j = s.size();
        if (j > i) c.push_back({s.substr(i, j - i), s.substr(i, j - i)});
    }
    return c;
}
struct Suivi { HANDLE proc; ULONGLONG depuis; HHOOK crochet; bool pret, ancien; };
static std::map<DWORD, Suivi> suivis;
static std::map<std::wstring, std::wstring> etats;
static HMODULE moteur;
static HOOKPROC entree;

static void notifier(const wchar_t* t, const wchar_t* m) {
    nid.uFlags = NIF_INFO;
    nid.dwInfoFlags = NIIF_USER;
    lstrcpynW(nid.szInfoTitle, t, 64);
    lstrcpynW(nid.szInfo, m, 256);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}
static DWORD filFenetre(DWORD pid) {
    struct R { DWORD pid, fil, secours; } r{pid, 0, 0};
    EnumWindows([](HWND h, LPARAM l) -> BOOL {
        R& r = *(R*)l;
        DWORD p = 0, t = GetWindowThreadProcessId(h, &p);
        if (p != r.pid) return TRUE;
        if (IsWindowVisible(h)) { r.fil = t; return FALSE; }
        r.secours = t;
        return TRUE;
    }, (LPARAM)&r);
    return r.fil ? r.fil : r.secours;
}
static bool chargerMoteur() {  // la DLL n'est chargée qu'au premier effet allumé
    if (entree) return true;
    wchar_t d[1024];
    GetModuleFileNameW(nullptr, d, 1024);
    std::wstring dll = d;
    dll = dll.substr(0, dll.rfind(L'\\')) + L"\\VerreLiquide.dll";
    moteur = LoadLibraryW(dll.c_str());
    entree = moteur ? (HOOKPROC)(void*)GetProcAddress(moteur, "VerreLiquideEntree") : nullptr;
    if (!entree) { alerte = L"VerreLiquide.dll est introuvable ou bloqué : garde-le à côté de l'appli."; redessiner(); }
    return entree != nullptr;
}
static void surveiller() {
    g_pauseJeu = actif(L"options.pauseJeu") && pleinEcran();
    majPause();
    adapterMinuteur();
    if (!nbActifs() && suivis.empty() && !IsWindowVisible(W)) return;  // rien à faire, on ne parcourt même pas les processus
    // Un logiciel suivi qui s'arrête juste après l'activation : par prudence on coupe tout.
    for (auto it = suivis.begin(); it != suivis.end();) {
        Suivi& s = it->second;
        if (!s.pret) {
            HANDLE e = OpenEventW(SYNCHRONIZE, FALSE, nomEvenement(it->first).c_str());
            if (e) { CloseHandle(e); s.pret = true; }
        }
        if (s.pret && s.crochet) { UnhookWindowsHookEx(s.crochet); s.crochet = nullptr; }
        DWORD code = 0;
        if (GetExitCodeProcess(s.proc, &code) && code != STILL_ACTIVE) {
            if ((code & 0xC0000000) == 0xC0000000 && GetTickCount64() - s.depuis < 60000 && nbActifs()) {
                toutCouper();
                alerte = L"Un logiciel s'est arrêté juste après l'activation. Tout a été coupé par sécurité.";
                notifier(L"Effets coupés par sécurité", L"Un logiciel s'est arrêté juste après l'activation.");
            }
            if (s.crochet) UnhookWindowsHookEx(s.crochet);
            CloseHandle(s.proc);
            it = suivis.erase(it);
        } else ++it;
    }
    std::map<std::wstring, std::wstring> neuf;
    bool actifs = nbActifs() > 0;
    HANDLE sn = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof pe;
    DWORD session = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &session);
    std::vector<std::wstring> voulus;
    for (auto& c : cibles()) if (lireValeur(L"cible." + c.exe) == L"1") voulus.push_back(c.exe);
    if (sn != INVALID_HANDLE_VALUE) {
        for (BOOL ok = Process32FirstW(sn, &pe); ok; ok = Process32NextW(sn, &pe)) {
            std::wstring exe = minuscules(pe.szExeFile);
            DWORD se = 0, pid = pe.th32ProcessID;
            if (std::find(voulus.begin(), voulus.end(), exe) == voulus.end() || !ProcessIdToSessionId(pid, &se) || se != session) continue;
            auto it = suivis.find(pid);
            if (it != suivis.end()) { neuf[exe] = !actifs ? L"Prêt, aucun effet allumé" : it->second.ancien ? L"Ancienne version : redémarre ce logiciel" : !it->second.pret ? L"Connexion..." : enPause() ? L"En pause" : L"Actif"; continue; }
            if (!actifs) { neuf[exe] = L"Prêt, aucun effet allumé"; continue; }
            HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid);
            BOOL w32 = FALSE;
            if (!p) { neuf[exe] = L"Lancé en administrateur : inaccessible"; continue; }
            if (IsWow64Process(p, &w32) && w32) { neuf[exe] = L"Logiciel 32 bits : non pris en charge"; CloseHandle(p); continue; }
            HANDLE e = OpenEventW(SYNCHRONIZE, FALSE, nomEvenement(pid).c_str());  // déjà connecté par un lancement précédent
            DWORD fil = e ? 0 : filFenetre(pid);
            HHOOK h = fil && chargerMoteur() ? SetWindowsHookExW(WH_GETMESSAGE, entree, moteur, fil) : nullptr;
            if (h) PostThreadMessageW(fil, WM_NULL, 0, 0);
            if (e || h) { HANDLE v = e ? OpenEventW(SYNCHRONIZE, FALSE, nomVersion(pid).c_str()) : nullptr;
                bool ancien = e && !v;
                if (v) CloseHandle(v);
                if (ancien) alerte = L"Mise à jour : redémarre l'Explorateur (page Performances) pour finir.";
                suivis[pid] = {p, GetTickCount64(), h, e != nullptr, ancien}; neuf[exe] = e ? L"Actif" : L"Connexion..."; }
            else { CloseHandle(p); neuf[exe] = fil ? L"Lancé en administrateur : inaccessible" : L"En attente d'une fenêtre"; }
            if (e) CloseHandle(e);
        }
        CloseHandle(sn);
    }
    if (neuf != etats) { etats = neuf; redessiner(); }
}

// ------------------------------------------------------------------ Dessin
static Image fondFenetre, scene, rendu;
static std::wstring cleApercu;
static Dib *tampon, *T;  // tampon de la fenêtre
// Fenêtre fermée : plus aucune image en mémoire
static void libererApercu() { scene = Image(); rendu = Image(); cleApercu.clear(); }
static void liberer() {
    libererApercu();
    fondFenetre = Image();
    delete tampon;
    tampon = T = nullptr;
    zones = {};
    HeapCompact(GetProcessHeap(), 0);
}

static void rond(float x, float y, float l, float h, float r, COLORREF c, float a, float lisere = 0) {
    r = std::min(r, std::min(l, h) / 2);
    for (int j = std::max(0, (int)y); j < std::min(T->h, (int)(y + h) + 1); j++)
        for (int i = std::max(0, (int)x); i < std::min(T->l, (int)(x + l) + 1); i++) {
            float d = distance(i + .5f - x, j + .5f - y, l, h, r), k = couverture(d);
            if (k <= 0) continue;
            uint32_t& o = T->bits[(size_t)j * T->l + i];
            o = poser(o, pre(c, k * a));
            if (lisere > 0) o = poser(o, pre(BLANC, k * lisere * std::clamp(1.2f * E + d, 0.f, 1.f)));
        }
}
static RECT rect(int x, int y, int l, int h) { return {x, y, x + l, y + h}; }
static bool sur(const RECT& r) { return PtInRect(&r, cur); }
static void texte(const std::wstring& t, RECT r, HFONT f, COLORREF c, UINT o = DT_LEFT) {
    SelectObject(T->dc, f);
    SetBkMode(T->dc, TRANSPARENT);
    SetTextColor(T->dc, c);
    if (!(o & DT_WORDBREAK)) o |= DT_SINGLELINE | DT_VCENTER;
    DrawTextW(T->dc, t.c_str(), (int)t.size(), &r, o | DT_NOPREFIX | DT_END_ELLIPSIS);
    GdiFlush();
}
static int largeur(const std::wstring& t, HFONT f) {
    SelectObject(T->dc, f);
    SIZE z{};
    GetTextExtentPoint32W(T->dc, t.c_str(), (int)t.size(), &z);
    return z.cx;
}
static void zone(RECT r, std::function<void()> f, std::function<void(int)> g = nullptr) { zones.push_back({r, f, g}); }

static void paysage(Image& im, int l, int h) {  // fond coloré inventé, sert de décor et d'aperçu
    im.taille(l, h);
    static const struct { float x, y, r; COLORREF c; } B[] = {{.12f, .15f, .55f, RGB(72, 92, 210)}, {.9f, .1f, .5f, RGB(196, 84, 150)}, {.75f, .85f, .6f, RGB(240, 140, 84)}, {.15f, .95f, .5f, RGB(32, 150, 160)}};
    for (int y = 0; y < h; y++)
        for (int x = 0; x < l; x++) {
            float R = 24, G = 28, b = 48;
            for (auto& k : B) {
                float dx = (float)x / l - k.x, dy = (float)y / h - k.y, a = std::clamp(1 - std::sqrt(dx * dx + dy * dy) / k.r, 0.f, 1.f);
                a = a * a * (3 - 2 * a);
                R += (GetRValue(k.c) - R) * a; G += (GetGValue(k.c) - G) * a; b += (GetBValue(k.c) - b) * a;
            }
            im.en(x, y) = 0xFF000000 | ((uint32_t)R << 16) | ((uint32_t)G << 8) | (uint32_t)b;
        }
}
static void decor(int l, int h) {
    if (fondFenetre.l == l && fondFenetre.h == h) return;
    paysage(fondFenetre, l, h);
    for (auto& c : fondFenetre.p) c = poser(c, pre(RGB(17, 19, 26), .74f));
}

static void interrupteur(int x, int y, const std::wstring& cle, bool on, std::function<void()> f) {
    auto it = anim.emplace(cle, on ? 1.f : 0.f).first;
    float& a = it->second, but = on ? 1.f : 0.f;
    a += (but - a) * .35f;
    if (std::fabs(a - but) < .02f) a = but; else animEnCours = true;
    float l = 44 * E, h = 26 * E;
    rond((float)x, (float)y, l, h, h / 2, BLANC, .16f * (1 - a), .15f);
    if (a > 0) rond((float)x, (float)y, l, h, h / 2, BLEU, a, .2f);
    rond(x + 3 * E + a * 18 * E, y + 3 * E, 20 * E, 20 * E, 10 * E, BLANC, 1);
    if (f) zone(rect(x - S(8), y - S(8), S(60), S(42)), f);
}
static void bascule(const std::wstring& cle) {
    bool mat = cle == L"fenetres.matiere";
    regler(cle, allume(cle) ? (mat ? L"aucune" : L"0") : mat ? L"acrylique" : L"1");
    surveiller();
}
static void carte(int x, int y, int l, int h) { rond((float)x, (float)y, (float)l, (float)h, 14 * E, BLANC, .07f, .10f); }
static int ligneBascule(int x, int y, int l, const wchar_t* cle, const wchar_t* t, const wchar_t* s) {
    carte(x, y, l, S(62));
    texte(t, rect(x + S(18), y + S(10), l - S(90), S(22)), fGras, BLANC);
    texte(s, rect(x + S(18), y + S(32), l - S(90), S(19)), fPetit, GRIS);
    interrupteur(x + l - S(62), y + S(18), cle, actif(cle), [cle] { bascule(cle); });
    return y + S(70);
}
struct Choix { const wchar_t *v, *t; };
static int ligneChoix(int x, int y, int l, const wchar_t* cle, const wchar_t* t, std::vector<Choix> c) {
    carte(x, y, l, S(80));
    texte(t, rect(x + S(18), y + S(8), l - S(36), S(24)), fGras, BLANC);
    std::wstring v = lireValeur(cle);
    int n = (int)c.size(), w = (l - S(36)) / n, bx = x + S(18), by = y + S(38);
    rond((float)bx, (float)by, (float)w * n, 30 * E, 9 * E, RGB(0, 0, 0), .28f);
    for (int i = 0; i < n; i++) {
        RECT r = rect(bx + i * w, by, w, S(30));
        bool on = v == c[i].v;
        if (on || sur(r)) rond(r.left + 2 * E, r.top + 2 * E, w - 4 * E, 26 * E, 7 * E, on ? BLEU : BLANC, on ? 1.f : .1f, on ? .15f : 0);
        texte(c[i].t, r, fPetit, on ? BLANC : GRIS, DT_CENTER);
        std::wstring val = c[i].v;
        zone(r, [cle, val] { regler(cle, val); surveiller(); });
    }
    return y + S(88);
}
static int ligneCurseur(int x, int y, int l, const wchar_t* cle, const wchar_t* t, int max, int min = 0, const wchar_t* unite = L"") {
    carte(x, y, l, S(62));
    int v = std::clamp(_wtoi(lireValeur(cle).c_str()), min, max), gx = x + S(18), gl = l - S(36);
    texte(t, rect(gx, y + S(7), gl, S(24)), fGras, BLANC);
    texte(std::to_wstring(v) + unite, rect(gx, y + S(7), gl, S(24)), fNormal, GRIS, DT_RIGHT);
    float p = (float)(v - min) / (max - min), cy = y + 44 * E, pos = gx + 8 * E + p * (gl - 16 * E);
    rond((float)gx, cy - 2.5f * E, (float)gl, 5 * E, 3 * E, BLANC, .18f);
    rond((float)gx, cy - 2.5f * E, pos - gx, 5 * E, 3 * E, BLEU, 1);
    rond(pos - 8 * E, cy - 8 * E, 16 * E, 16 * E, 8 * E, BLANC, 1);
    std::wstring c = cle;
    zone(rect(gx - S(6), (int)cy - S(14), gl + S(12), S(28)), nullptr, [=](int sx) {
        int n = min + (int)std::lround(std::clamp((sx - gx - 8 * E) / (gl - 16 * E), 0.f, 1.f) * (max - min));
        if (std::to_wstring(n) != lireValeur(c)) regler(c, std::to_wstring(n));
    });
    return y + S(70);
}
static void choisirCouleur(const std::wstring& cle) {
    static COLORREF perso[16];
    CHOOSECOLORW c{};
    c.lStructSize = sizeof c; c.hwndOwner = W; c.lpCustColors = perso; c.Flags = CC_FULLOPEN | CC_RGBINIT;
    c.rgbResult = lireCouleur(lireValeur(cle), BLEU);
    if (!ChooseColorW(&c)) return;
    wchar_t b[16];
    wsprintfW(b, L"#%02X%02X%02X", GetRValue(c.rgbResult), GetGValue(c.rgbResult), GetBValue(c.rgbResult));
    regler(cle, b);
}
static int ligneCouleur(int x, int y, int l, const wchar_t* cle, const wchar_t* t, std::vector<const wchar_t*> c) {
    carte(x, y, l, S(80));
    texte(t, rect(x + S(18), y + S(8), l - S(36), S(24)), fGras, BLANC);
    std::wstring v = lireValeur(cle);
    int bx = x + S(18), by = y + S(40);
    bool vu = false;
    for (auto h : c) {
        bool on = v == h;
        vu |= on;
        if (on) rond((float)bx - 3 * E, (float)by - 3 * E, 32 * E, 32 * E, 16 * E, BLANC, .95f);
        rond((float)bx, (float)by, 26 * E, 26 * E, 13 * E, lireCouleur(h, RGB(70, 74, 84)), 1, .25f);
        if (h[0] != L'#') texte(L"A", rect(bx, by, S(26), S(26)), fPetit, BLANC, DT_CENTER);  // automatique
        std::wstring val = h, k = cle;
        zone(rect(bx - S(3), by - S(3), S(32), S(32)), [k, val] { regler(k, val); });
        bx += S(37);
    }
    RECT r = rect(bx + S(2), by - S(1), S(vu ? 74 : 108), S(28));
    rond((float)r.left, (float)r.top, (float)(r.right - r.left), 28 * E, 8 * E, BLANC, sur(r) ? .2f : .11f, .12f);
    if (!vu) rond(r.left + 7 * E, r.top + 7 * E, 14 * E, 14 * E, 7 * E, lireCouleur(v, BLEU), 1);
    texte(L"Autre...", {r.left + (vu ? 0 : S(20)), r.top, r.right, r.bottom}, fPetit, BLANC, DT_CENTER);
    std::wstring k = cle;
    zone(r, [k] { choisirCouleur(k); });
    return y + S(88);
}
static void bouton(RECT r, const wchar_t* t, bool fort, std::function<void()> f) {
    rond((float)r.left, (float)r.top, (float)(r.right - r.left), (float)(r.bottom - r.top), 10 * E, fort ? BLEU : BLANC, fort ? (sur(r) ? .85f : 1.f) : (sur(r) ? .2f : .11f), .14f);
    texte(t, r, fort ? fGras : r.bottom - r.top <= S(30) ? fPetit : fNormal, BLANC, DT_CENTER);
    zone(r, f);
}

// ------------------------------------------------------- Aperçu en direct
static HMENU menuApercu() {
    static HMENU m;
    if (m) return m;
    m = CreatePopupMenu();
    HMENU s = CreatePopupMenu();
    AppendMenuW(s, 0, 9, L"x");
    AppendMenuW(m, 0, 1, L"Ouvrir");
    AppendMenuW(m, MF_POPUP, (UINT_PTR)s, L"Affichage");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, 0, 2, L"Copier\tCtrl+C");
    AppendMenuW(m, MF_GRAYED, 3, L"Coller\tCtrl+V");
    AppendMenuW(m, 0, 4, L"Renommer\tF2");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_CHECKED, 5, L"Afficher la grille");
    AppendMenuW(m, 0, 6, L"Propriétés");
    return m;
}
static void apercu(int x, int y, int l, int h) {
    if (scene.l != l || scene.h != h) {
        paysage(scene, l, h);
        for (int j = 0; j < h; j++)  // quelques formes nettes, pour voir le flou et la déformation
            for (int i = 0; i < l; i++) {
                float d = std::hypot(i - l * .72f, j - h * .3f) - 46 * E, k = couverture(d);
                if (k > 0) scene.en(i, j) = poser(scene.en(i, j), pre(RGB(255, 226, 150), k));
                if (i > S(18) && i < l * .62f && j > S(24) && (j - S(24)) % S(34) < S(5)) scene.en(i, j) = poser(scene.en(i, j), pre(BLANC, .75f));
            }
    }
    auto ecrire = [&](int i, int j, uint32_t c) {
        float k = couverture(distance(i + .5f, j + .5f, (float)l, (float)h, 16 * E));
        int X = x + i, Y = y + j;
        if (k > 0 && X >= 0 && Y >= 0 && X < T->l && Y < T->h) { uint32_t& o = T->bits[(size_t)Y * T->l + X]; o = poser(o, estomper(c, k)); }
    };
    // Le calcul du verre est gardé tant que rien ne change
    std::wstring& cle = cleApercu;
    std::wstring k = std::to_wstring(l) + L"/" + std::to_wstring(h);
    for (auto& d : kDefauts) if (!wcsncmp(d.nom, L"menus.", 6)) k += L"|" + lireValeur(d.nom);
    if (k != cle) {
        cle = k;
        rendu = scene;
        chargerReglages();
        Session s;
        s.reg = reglages();
        s.pal = palette(s.reg);
        s.ech = E;
        s.drapeaux = TPM_NONOTIFY;
        s.proprietaire = W;
        preparerPolices(s);
        Panneau p;
        p.menu = menuApercu();
        lireMenu(s, p);
        preparer(s, p);
        p.h = std::min(p.contenuH, h - S(20));
        p.m = S(26);
        int L = p.l + 2 * p.m, H = p.h + 2 * p.m, ox = (l - L) / 2, oy = (h - H) / 2;
        Image f;
        f.taille(L, H);
        for (int j = 0; j < H; j++) for (int i = 0; i < L; i++) f.en(i, j) = scene.lire(ox + i, oy + j);
        verre(f, p.plaque, p.m, p.l, p.h, E, s.reg, s.pal);
        p.chaud = 3;
        p.pilA = 1; p.pilY = (float)p.el[3].y; p.pilH = (float)p.el[3].h;
        std::vector<uint32_t> px((size_t)L * H);
        composer(s, p, px.data());
        for (int j = 0; j < H; j++)
            for (int i = 0; i < L; i++)
                if (ox + i >= 0 && oy + j >= 0 && ox + i < l && oy + j < h) { uint32_t& o = rendu.en(ox + i, oy + j); o = poser(o, px[(size_t)j * L + i]); }
        for (HFONT q : {s.police, s.gras, s.symboles}) if (q) DeleteObject(q);
    }
    for (int j = 0; j < h; j++) for (int i = 0; i < l; i++) ecrire(i, j, rendu.en(i, j));
}

// ------------------------------------------------------------------- Pages
static void ajouterProgramme() {
    wchar_t f[MAX_PATH] = L"";
    OPENFILENAMEW o{};
    o.lStructSize = sizeof o; o.hwndOwner = W; o.lpstrFile = f; o.nMaxFile = MAX_PATH;
    o.lpstrFilter = L"Programmes\0*.exe\0"; o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&o)) return;
    const wchar_t* n = wcsrchr(f, L'\\');
    std::wstring e = minuscules(n ? n + 1 : f);
    for (auto& c : cibles()) if (c.exe == e) return;
    if (MessageBoxW(W, (L"Ajouter " + e + L" ?\n\nN'ajoute pas de jeux en ligne : leur anti-triche peut bloquer ton compte s'il détecte un programme modifié.").c_str(), L"Verre liquide", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK) return;
    std::wstring s = lireValeur(L"cibles.ajoutees");
    ecrireValeur(L"cibles.ajoutees", s.empty() ? e : s + L"|" + e);
    regler(L"cible." + e, L"1");
    surveiller();
}
static void retirerProgramme(const std::wstring& exe) {
    std::wstring r;
    for (auto& c : cibles()) if (c.nom == c.exe && c.exe != exe) r += (r.empty() ? L"" : L"|") + c.exe;
    ecrireValeur(L"cible." + exe, L"0");
    regler(L"cibles.ajoutees", r);
}
static const wchar_t* kRun = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static void majRaccourci() {
    UnregisterHotKey(W, 1);
    if (actif(L"options.raccourci") && !RegisterHotKey(W, 1, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'V')) {
        ecrireValeur(L"options.raccourci", L"0");
        alerte = L"Ctrl + Alt + V est déjà pris par un autre logiciel.";
    }
}
static bool auDemarrage() { return RegGetValueW(HKEY_CURRENT_USER, kRun, L"VerreLiquide", RRF_RT_REG_SZ, nullptr, nullptr, nullptr) == ERROR_SUCCESS; }
static void basculeDemarrage() {
    if (auDemarrage()) RegDeleteKeyValueW(HKEY_CURRENT_USER, kRun, L"VerreLiquide");
    else {
        wchar_t p[1024];
        GetModuleFileNameW(nullptr, p, 1024);
        std::wstring s = L"\"" + std::wstring(p) + L"\" --discret";
        RegSetKeyValueW(HKEY_CURRENT_USER, kRun, L"VerreLiquide", REG_SZ, s.c_str(), (DWORD)((s.size() + 1) * 2));
    }
    redessiner();
}
// ----------------------------------------------- Thèmes, partage, mémoire
struct Theme { const wchar_t* nom; COLORREF a, b; const wchar_t* v; };
static const Theme kThemes[] = {
    {L"Minuit", RGB(24, 28, 44), RGB(61, 134, 255), L"style=sombre;teinte=auto;opacite=62;flou=14;saturation=35;liquide=60;lisere=50;arrondi=14;couleur=#3D86FF;styleSurvol=plein"},
    {L"Givre", RGB(236, 241, 248), RGB(100, 116, 139), L"style=clair;teinte=auto;opacite=58;flou=22;saturation=50;liquide=40;lisere=70;arrondi=16;couleur=#3D86FF;styleSurvol=plein"},
    {L"Cristal", RGB(120, 170, 210), RGB(255, 255, 255), L"style=transparent;teinte=auto;opacite=30;flou=5;saturation=60;liquide=100;lisere=85;arrondi=20;couleur=#FFFFFF;styleSurvol=verre"},
    {L"Néon", RGB(30, 12, 48), RGB(236, 72, 153), L"style=sombre;teinte=#1E0C30;opacite=70;flou=18;saturation=90;liquide=70;lisere=80;arrondi=12;couleur=#EC4899;styleSurvol=contour"},
    {L"Léger", RGB(38, 41, 50), RGB(100, 116, 139), L"style=sombre;teinte=auto;opacite=88;flou=6;saturation=0;liquide=0;lisere=25;arrondi=8;couleur=#64748B;styleSurvol=plein"}};
static void appliquerTheme(const Theme& t) {
    std::wstring s = std::wstring(t.v) + L";";
    for (size_t i = 0, j; (j = s.find(L';', i)) != std::wstring::npos; i = j + 1) {
        size_t e = s.find(L'=', i);
        ecrireValeur(L"menus." + s.substr(i, e - i), s.substr(e + 1, j - e - 1));
    }
    redessiner();
}
static int ligneThemes(int x, int y, int l) {
    carte(x, y, l, S(104));
    texte(L"Thèmes", rect(x + S(18), y + S(8), l - S(36), S(24)), fGras, BLANC);
    int n = ARRAYSIZE(kThemes), w = (l - S(36) - (n - 1) * S(8)) / n;
    for (int i = 0; i < n; i++) {
        RECT r = rect(x + S(18) + i * (w + S(8)), y + S(36), w, S(56));
        rond((float)r.left, (float)r.top, (float)w, 34 * E, 9 * E, kThemes[i].a, 1, sur(r) ? .8f : .3f);
        rond(r.left + 8 * E, r.top + 13 * E, w - 16 * E, 8 * E, 4 * E, kThemes[i].b, 1);
        texte(kThemes[i].nom, {r.left, r.top + S(36), r.right, r.bottom + S(2)}, fPetit, sur(r) ? BLANC : GRIS, DT_CENTER);
        zone(r, [i] { appliquerTheme(kThemes[i]); });
    }
    return y + S(112);
}
static bool choisirFichier(bool ouvrir, wchar_t* f) {
    OPENFILENAMEW o{};
    o.lStructSize = sizeof o; o.hwndOwner = W; o.lpstrFile = f; o.nMaxFile = MAX_PATH; o.lpstrDefExt = L"verre";
    o.lpstrFilter = L"Profil Verre liquide (*.verre)\0*.verre\0"; o.Flags = OFN_NOCHANGEDIR | (ouvrir ? OFN_FILEMUSTEXIST : OFN_OVERWRITEPROMPT);
    return ouvrir ? GetOpenFileNameW(&o) : GetSaveFileNameW(&o);
}
static void exporter() {
    wchar_t f[MAX_PATH] = L"mon-style.verre";
    if (!choisirFichier(false, f)) return;
    std::string t = "; Profil Verre liquide\r\n";
    for (auto& d : kDefauts) {
        std::wstring l = std::wstring(d.nom) + L"=" + lireValeur(d.nom) + L"\r\n";
        for (wchar_t c : l) t += (char)c;  // noms et valeurs sont en ASCII
    }
    HANDLE h = CreateFileW(f, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    DWORD n = 0;
    bool ok = h != INVALID_HANDLE_VALUE && WriteFile(h, t.data(), (DWORD)t.size(), &n, nullptr) && n == t.size();
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    if (!ok) MessageBoxW(W, L"Impossible d'enregistrer ce fichier.", L"Verre liquide", MB_ICONERROR);
}
static void importer() {
    wchar_t f[MAX_PATH] = L"";
    if (!choisirFichier(true, f)) return;
    HANDLE h = CreateFileW(f, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    char b[16384];
    DWORD n = 0;
    if (h != INVALID_HANDLE_VALUE) { ReadFile(h, b, sizeof b, &n, nullptr); CloseHandle(h); }
    std::wstring t(b, b + n), l;
    int lus = 0;
    for (size_t i = 0; i <= t.size(); i++) {
        if (i < t.size() && t[i] != L'\n' && t[i] != L'\r') { l += t[i]; continue; }
        size_t e = l.find(L'=');
        // Seuls les réglages connus sont repris : un profil ne peut ni ajouter de programme, ni toucher au démarrage
        if (e != std::wstring::npos && l.size() - e <= 20)
            for (auto& d : kDefauts) if (l.substr(0, e) == d.nom) { ecrireValeur(d.nom, l.substr(e + 1)); lus++; }
        l.clear();
    }
    if (!lus) MessageBoxW(W, L"Ce fichier n'est pas un profil Verre liquide.", L"Verre liquide", MB_ICONWARNING);
    surveiller();
    redessiner();
}
static double memoire(DWORD pid) {  // mémoire privée, en Mo
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    if (!p) return 0;
    PROCESS_MEMORY_COUNTERS_EX m{};
    m.cb = sizeof m;
    bool ok = GetProcessMemoryInfo(p, (PROCESS_MEMORY_COUNTERS*)&m, sizeof m);
    CloseHandle(p);
    return ok ? std::max(m.PrivateUsage, m.PagefileUsage) / 1048576. : 0;
}
static std::wstring enMo(double v) {
    if (v <= 0) return L"indisponible";
    wchar_t b[32];
    int d = (int)(v * 10 + .5);
    wsprintfW(b, L"%d,%d Mo", d / 10, d % 10);
    return b;
}
static DWORD pidExplorateur() {
    DWORD p = 0;
    if (HWND h = FindWindowW(L"Shell_TrayWnd", nullptr)) GetWindowThreadProcessId(h, &p);
    return p;
}
static std::atomic<bool> g_relance{false};
static DWORD WINAPI relancerExplorateur(void*) {
    // Gestionnaire de redémarrage de Windows : arrêt propre, puis relance
    DWORD pid = pidExplorateur(), s = 0;
    WCHAR cle[CCH_RM_SESSION_KEY + 1] = L"";
    HANDLE p = pid ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) : nullptr;
    FILETIME c, f1, f2, f3;
    if (p && GetProcessTimes(p, &c, &f1, &f2, &f3) && RmStartSession(&s, 0, cle) == ERROR_SUCCESS) {
        RM_UNIQUE_PROCESS u{pid, c};
        if (RmRegisterResources(s, 0, nullptr, 1, &u, 0, nullptr) == ERROR_SUCCESS && RmShutdown(s, 0, nullptr) == ERROR_SUCCESS) RmRestart(s, 0, nullptr);
        RmEndSession(s);
    }
    if (p) CloseHandle(p);
    for (int i = 0; i < 25 && !pidExplorateur(); i++) Sleep(200);
    if (!pidExplorateur()) ShellExecuteW(nullptr, L"open", L"explorer.exe", nullptr, nullptr, SW_SHOWNORMAL);  // filet de sécurité
    g_relance = false;
    redessiner();
    return 0;
}
static void demanderRelance() {
    if (g_relance || MessageBoxW(W, L"Redémarrer l'Explorateur ?\n\nLe bureau et la barre des tâches disparaissent quelques secondes. Les fenêtres de dossiers ouvertes peuvent se fermer, et une copie de fichiers en cours serait interrompue.", L"Verre liquide", MB_OKCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2) != IDOK) return;
    g_relance = true;
    if (HANDLE t = CreateThread(nullptr, 0, relancerExplorateur, nullptr, 0, nullptr)) CloseHandle(t); else g_relance = false;
    redessiner();
}
static int ligneBouton(int x, int y, int l, const wchar_t* t, const std::wstring& s, const wchar_t* b, std::function<void()> f) {
    carte(x, y, l, S(62));
    texte(t, rect(x + S(18), y + S(10), l - S(190), S(22)), fGras, BLANC);
    texte(s, rect(x + S(18), y + S(32), l - S(190), S(19)), fPetit, GRIS);
    bouton(rect(x + l - S(150), y + S(16), S(134), S(30)), b, false, f);
    return y + S(70);
}
static int section(int x, int y, int l, const wchar_t* t) {
    texte(t, rect(x + S(4), y + S(4), l, S(24)), fPetit, GRIS);
    return y + S(32);
}

static int contenu(int x, int y, int l) {
    if (page == 0) {
        struct { const wchar_t *cle, *t, *s; int p; } M[] = {
            {L"menus.actif", L"Menus en verre", L"Le clic droit en verre liquide.", 1},
            {L"menus.classique", L"Menu complet de Windows 11", L"Toutes les entrées du clic droit, sans « Afficher plus d'options ».", 1},
            {L"fenetres.coins", L"Forme des coins", L"Arrondis, petits arrondis ou carrés.", 2},
            {L"fenetres.lisere", L"Liseré des fenêtres", L"Un fin contour, dans la couleur de ton choix.", 2},
            {L"fenetres.matiere", L"Barre de titre en verre", L"Verre dépoli ou Mica derrière la barre de titre.", 2},
            {L"fenetres.titre", L"Barre de titre en couleur", L"Une couleur unie, texte adapté tout seul.", 2},
            {L"fenetres.sombre", L"Barre de titre sombre", L"Même si Windows est en thème clair.", 2}};
        for (auto& m : M) {
            carte(x, y, l, S(66));
            texte(m.t, rect(x + S(18), y + S(11), l - S(220), S(23)), fGras, BLANC);
            texte(m.s, rect(x + S(18), y + S(35), l - S(220), S(19)), fPetit, GRIS);
            int p = m.p;
            bouton(rect(x + l - S(190), y + S(18), S(110), S(30)), L"Personnaliser", false, [p] { page = p; defil = 0; redessiner(); });
            std::wstring c = m.cle;
            interrupteur(x + l - S(62), y + S(20), c, actif(m.cle), [c] { bascule(c); });
            y += S(74);
        }
    } else if (page == 1) {
        int droite = S(300), g = l - droite - S(18), ap = x + g + S(18), y0 = y;
        y = ligneBascule(x, y, g, L"menus.actif", L"Menus en verre", L"Allume ou éteint l'effet");
        y = ligneBascule(x, y, g, L"menus.classique", L"Menu complet de Windows 11", L"Sans « Afficher plus d'options »");
        y = ligneThemes(x, y, g);
        y = section(x, y, g, L"VERRE");
        y = ligneChoix(x, y, g, L"menus.style", L"Style", {{L"sombre", L"Sombre"}, {L"clair", L"Clair"}, {L"transparent", L"Transparent"}, {L"auto", L"Auto"}});
        y = ligneCouleur(x, y, g, L"menus.teinte", L"Couleur du verre", {L"auto", L"#1E0C30", L"#0B2A3A", L"#12301F", L"#3A1414", L"#F3E8D8"});
        y = ligneCurseur(x, y, g, L"menus.opacite", L"Force de la teinte", 100);
        y = ligneCurseur(x, y, g, L"menus.flou", L"Flou", 40);
        y = ligneCurseur(x, y, g, L"menus.saturation", L"Éclat des couleurs derrière", 100);
        y = ligneCurseur(x, y, g, L"menus.liquide", L"Effet liquide des bords", 100);
        y = ligneCurseur(x, y, g, L"menus.lisere", L"Liseré lumineux", 100);
        y = ligneCurseur(x, y, g, L"menus.arrondi", L"Arrondi des coins", 24);
        y = section(x, y, g, L"SURVOL");
        y = ligneChoix(x, y, g, L"menus.styleSurvol", L"Style du survol", {{L"plein", L"Couleur"}, {L"verre", L"Verre"}, {L"contour", L"Contour"}});
        y = ligneCouleur(x, y, g, L"menus.couleur", L"Couleur du survol", {L"#3D86FF", L"#8B5CF6", L"#EC4899", L"#F97316", L"#22A35A", L"#64748B"});
        y = section(x, y, g, L"MISE EN PAGE");
        y = ligneChoix(x, y, g, L"menus.taille", L"Hauteur des lignes", {{L"compact", L"Compacte"}, {L"normal", L"Normale"}, {L"grand", L"Grande"}});
        y = ligneCurseur(x, y, g, L"menus.texte", L"Taille du texte", 20, 10);
        y = ligneCurseur(x, y, g, L"menus.marge", L"Marge intérieure", 14, 2);
        y = ligneBascule(x, y, g, L"menus.icones", L"Icônes au trait", L"Pour Copier, Coller, Supprimer...");
        y = ligneBascule(x, y, g, L"menus.sansRaccourcis", L"Masquer les raccourcis", L"Cache Ctrl+C, Suppr, F2...");
        y = ligneBascule(x, y, g, L"menus.sansTraits", L"Masquer les séparateurs", L"Un menu plus épuré");
        y = section(x, y, g, L"MOUVEMENT");
        y = ligneBascule(x, y, g, L"menus.ombre", L"Ombre", L"Détache le menu du fond");
        y = ligneBascule(x, y, g, L"menus.animation", L"Animations", L"Ouverture et survol en douceur");
        y = ligneCurseur(x, y, g, L"menus.vitesse", L"Vitesse des animations", 100, 1);
        y = ligneCurseur(x, y, g, L"menus.delai", L"Délai des sous-menus", 600, 0, L" ms");
        y = ligneBascule(x, y, g, L"menus.ctrl", L"Secours : Ctrl + clic droit", L"Ouvre le menu normal de Windows");
        int ya = y0 + defil;  // l'aperçu reste visible pendant le défilement
        apercu(ap, ya, droite, S(380));
        texte(actif(L"menus.actif") ? L"Aperçu en direct" : L"Aperçu (effet éteint pour l'instant)", rect(ap, ya + S(386), droite, S(22)), fPetit, GRIS, DT_CENTER);
    } else if (page == 2) {
        y = ligneChoix(x, y, l, L"fenetres.coins", L"Forme des coins", {{L"0", L"Éteint"}, {L"1", L"Arrondis"}, {L"2", L"Petits arrondis"}, {L"3", L"Carrés"}});
        y = ligneBascule(x, y, l, L"fenetres.lisere", L"Liseré des fenêtres", L"Un fin contour autour de chaque fenêtre");
        y = ligneCouleur(x, y, l, L"fenetres.couleurLisere", L"Couleur du liseré", {L"#8A8F99", L"#FFFFFF", L"#3D86FF", L"#8B5CF6", L"#EC4899", L"#22A35A"});
        y = ligneChoix(x, y, l, L"fenetres.matiere", L"Matière de la barre de titre", {{L"aucune", L"Éteint"}, {L"acrylique", L"Verre dépoli"}, {L"mica", L"Mica"}, {L"micaalt", L"Mica renforcé"}});
        y = ligneBascule(x, y, l, L"fenetres.titre", L"Barre de titre en couleur", L"Remplace la matière par une couleur unie");
        y = ligneCouleur(x, y, l, L"fenetres.couleurTitre", L"Couleur de la barre de titre", {L"#1F2230", L"#0B2A3A", L"#2A1440", L"#3A1414", L"#12301F", L"#E9EDF3"});
        y = ligneBascule(x, y, l, L"fenetres.sombre", L"Barre de titre sombre", L"Même si Windows est en thème clair");
        texte(L"Ces effets demandent Windows 11. La matière demande la version 22H2 ou plus récente.", rect(x + S(4), y, l, S(26)), fPetit, GRIS);
        y += S(26);
    } else if (page == 3) {
        for (auto& c : cibles()) {
            carte(x, y, l, S(62));
            bool on = lireValeur(L"cible." + c.exe) == L"1", ajoute = c.nom == c.exe;
            auto e = etats.find(c.exe);
            texte(c.nom, rect(x + S(18), y + S(10), l - S(190), S(22)), fGras, BLANC);
            texte(!on ? L"Éteint" : e == etats.end() ? L"Pas lancé" : e->second, rect(x + S(18), y + S(32), l - S(190), S(19)), fPetit, GRIS);
            std::wstring x2 = c.exe;
            if (ajoute) bouton(rect(x + l - S(160), y + S(16), S(80), S(30)), L"Retirer", false, [x2] { retirerProgramme(x2); });
            interrupteur(x + l - S(62), y + S(18), L"cible." + c.exe, on, [x2] { bascule(L"cible." + x2); });
            y += S(70);
        }
        bouton(rect(x, y + S(4), S(210), S(38)), L"Ajouter un programme...", true, ajouterProgramme);
        texte(L"Pas de jeux en ligne, à cause des anti-triches.", rect(x + S(226), y + S(4), l - S(226), S(38)), fPetit, GRIS);
        y += S(52);
    } else if (page == 4) {
        // relevé toutes les 2 s au plus, seulement quand cette page est affichée
        static ULONGLONG quand;
        static double moi, expl;
        if (GetTickCount64() - quand > 2000) { quand = GetTickCount64(); moi = memoire(GetCurrentProcessId()); expl = memoire(pidExplorateur()); }
        int w = (l - S(12)) / 2;
        struct { const wchar_t* t; double v; const wchar_t* s; } C[] = {{L"Verre liquide", moi, L"fenêtre ouverte ; moins une fois fermée"}, {L"Explorateur Windows", expl, L"bureau, barre des tâches et dossiers"}};
        for (int i = 0; i < 2; i++) {
            int cx = x + i * (w + S(12));
            carte(cx, y, w, S(112));
            texte(C[i].t, rect(cx + S(18), y + S(12), w - S(36), S(22)), fPetit, GRIS);
            texte(enMo(C[i].v), rect(cx + S(18), y + S(34), w - S(36), S(40)), fTitre, BLANC);
            texte(C[i].s, rect(cx + S(18), y + S(78), w - S(36), S(20)), fPetit, GRIS);
        }
        y += S(122);
        y = ligneBascule(x, y, l, L"options.pauseJeu", L"Pause en plein écran", L"Débranche tous les effets pendant un jeu ou une vidéo en plein écran");
        y = ligneBouton(x, y, l, L"Tout au plus léger", L"Thème Léger, sans ombre, sans animation ni icônes", L"Appliquer", [] {
            appliquerTheme(kThemes[4]);
            for (auto k : {L"menus.ombre", L"menus.animation", L"menus.icones"}) ecrireValeur(k, L"0");
        });
        y = ligneBouton(x, y, l, L"Redémarrer l'Explorateur", g_relance ? L"Redémarrage en cours..." : L"Utile s'il a gonflé ou s'il rame. Inutile à faire tous les jours.", L"Redémarrer", demanderRelance);
        RECT r = rect(x + S(4), y + S(4), l - S(8), S(66));
        texte(L"Fermer l'Explorateur pour gagner de la RAM n'apporte presque rien : tu perds le bureau et la barre des tâches, et Windows libère déjà cette mémoire quand un logiciel en a besoin.", r, fPetit, GRIS, DT_WORDBREAK);
        y += S(70);
    } else {
        carte(x, y, l, S(62));
        texte(L"Lancer avec Windows", rect(x + S(18), y + S(10), l - S(90), S(22)), fGras, BLANC);
        texte(L"Discrètement, près de l'horloge", rect(x + S(18), y + S(32), l - S(90), S(19)), fPetit, GRIS);
        interrupteur(x + l - S(62), y + S(18), L"demarrage", auDemarrage(), basculeDemarrage);
        y += S(70);
        carte(x, y, l, S(62));
        texte(L"Raccourci Ctrl + Alt + V", rect(x + S(18), y + S(10), l - S(90), S(22)), fGras, BLANC);
        texte(L"Met les effets en pause, ou les reprend, depuis n'importe où", rect(x + S(18), y + S(32), l - S(90), S(19)), fPetit, GRIS);
        interrupteur(x + l - S(62), y + S(18), L"options.raccourci", actif(L"options.raccourci"), [] { bascule(L"options.raccourci"); majRaccourci(); });
        y += S(70);
        y = ligneBouton(x, y, l, L"Enregistrer mon style", L"Un petit fichier .verre à garder ou à partager", L"Enregistrer...", exporter);
        y = ligneBouton(x, y, l, L"Charger un style", L"Remplace tes réglages actuels par ceux du fichier", L"Charger...", importer);
        y = ligneBouton(x, y, l, L"Remettre à zéro", L"Éteint tous les effets et efface tes personnalisations", L"Remettre à zéro", [] {
            if (MessageBoxW(W, L"Éteindre tous les effets et effacer tes personnalisations ?", L"Verre liquide", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
            for (auto& d : kDefauts) ecrireValeur(d.nom, d.valeur);
            redessiner();
        });
        y = ligneBouton(x, y, l, L"Quitter Verre liquide", L"Windows retrouve aussitôt son apparence normale", L"Quitter", [] { DestroyWindow(W); });
        texte(L"Verre liquide " VERSION, rect(x + S(4), y, l, S(26)), fPetit, GRIS);
        y += S(26);
    }
    return y;
}
static void peindre(HDC ecran, int l, int h) {
    if (!tampon || tampon->l != l || tampon->h != h) { delete tampon; tampon = new Dib(l, h); }
    if (!*tampon) return;
    T = tampon;
    zones.clear();
    animEnCours = false;
    if (page != 1 && scene.l) libererApercu();
    decor(l, h);
    std::copy(fondFenetre.p.begin(), fondFenetre.p.end(), T->bits);
    int g = S(216), x = g + S(30), larg = l - x - S(30), haut = S(108);
    int fin = contenu(x, haut - defil, larg);
    hauteurPage = fin + defil + S(16);
    // l'en-tête recouvre ce qui défile
    for (int y = 0; y < std::min(haut - S(6), h); y++) std::copy(&fondFenetre.p[(size_t)y * l], &fondFenetre.p[(size_t)y * l] + l, T->bits + (size_t)y * l);
    for (auto& z : zones) z.r.top = std::max(z.r.top, (LONG)(haut - S(6)));
    if (hauteurPage > h) {
        float v = (float)(h - haut), t = v * v / (hauteurPage - haut), p = (v - t) * defil / std::max(1, hauteurPage - h);
        rond(l - 12 * E, haut + p, 5 * E, t, 3 * E, BLANC, .25f);
    }
    static const wchar_t* N[] = {L"Accueil", L"Menus", L"Fenêtres", L"Programmes", L"Performances", L"Options"};
    int n = nbActifs();
    std::wstring sous[] = {n ? std::to_wstring(n) + (n > 1 ? L" effets allumés" : L" effet allumé") : L"Tout est éteint. Allume ce que tu veux.", L"Personnalise le clic droit.", L"Barres de titre et contours.", L"Où les effets s'appliquent.", L"Mémoire et mode jeu.", L"Démarrage, partage et remise à zéro."};
    if (enPause()) sous[0] = g_pauseJeu ? L"En pause : une appli est en plein écran." : L"En pause : Ctrl + Alt + V pour reprendre.";
    bool couper = page == 0 && n;
    texte(page ? N[page] : L"Tes effets", rect(x, S(24), larg - (couper ? S(150) : 0), S(38)), fTitre, BLANC);
    texte(alerte.empty() ? sous[page] : alerte, rect(x, S(62), larg - (couper ? S(150) : 0), S(24)), fNormal, alerte.empty() ? GRIS : RGB(255, 180, 120));
    if (couper) bouton(rect(x + larg - S(130), S(34), S(130), S(36)), L"Tout couper", false, [] { alerte.clear(); toutCouper(); });
    rond(10 * E, 10 * E, g - 10 * E, h - 20 * E, 18 * E, BLANC, .06f, .12f);
    texte(L"Verre liquide", rect(S(30), S(26), g - S(40), S(34)), fGros, BLANC);
    for (int i = 0; i < 6; i++) {
        RECT r = rect(S(22), S(82 + i * 44), g - S(34), S(38));
        if (i == page || sur(r)) rond((float)r.left, (float)r.top, (float)(r.right - r.left), 38 * E, 11 * E, i == page ? BLEU : BLANC, i == page ? .95f : .08f, i == page ? .2f : 0);
        texte(N[i], rect(r.left + S(14), r.top, S(150), S(38)), i == page ? fGras : fNormal, i == page ? BLANC : GRIS);
        zone(r, [i] { page = i; defil = 0; redessiner(); });
    }
    BitBlt(ecran, 0, 0, l, h, T->dc, 0, 0, SRCCOPY);
    SetTimer(W, 2, 15, nullptr);
    if (!animEnCours) KillTimer(W, 2);
}

// ----------------------------------------------------------------- Fenêtre
static void polices() {
    for (HFONT f : {fTitre, fGros, fNormal, fGras, fPetit}) if (f) DeleteObject(f);
    auto c = [](float t, int p) { return CreateFontW(-S(t), 0, 0, 0, p, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"); };
    fTitre = c(27, 600); fGros = c(20, 600); fNormal = c(14.5f, 400); fGras = c(14.5f, 600); fPetit = c(12.5f, 400);
}
static void icone() {
    nid.cbSize = sizeof nid; nid.hWnd = W; nid.uID = 1; nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP; nid.uCallbackMessage = WM_BARRE;
    nid.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    lstrcpyW(nid.szTip, L"Verre liquide");
    Shell_NotifyIconW(NIM_ADD, &nid);
}
static void adapterMinuteur() {
    // Surveillance rapide fenêtre ouverte, lente ensuite, arrêtée s'il n'y a rien à surveiller
    static UINT avant = 0;
    UINT t = IsWindowVisible(W) ? 1500 : nbActifs() || !suivis.empty() || actif(L"options.pauseJeu") ? 4000 : 0;
    if (t == avant) return;
    avant = t;
    if (t) SetTimer(W, 1, t, nullptr); else KillTimer(W, 1);
}
static void montrer() { ShowWindow(W, IsIconic(W) ? SW_RESTORE : SW_SHOW); SetForegroundWindow(W); surveiller(); }
static LRESULT CALLBACK procAppli(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == msgBarre && m) { icone(); return 0; }
    switch (m) {
        case WM_PAINT: {
            PAINTSTRUCT p;
            HDC dc = BeginPaint(h, &p);
            RECT c;
            GetClientRect(h, &c);
            if (c.right > S(300) && c.bottom > S(150)) peindre(dc, c.right, c.bottom);
            EndPaint(h, &p);
            return 0;
        }
        case WM_ERASEBKGND: return 1;
        case WM_MOUSEMOVE: {
            cur = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            if (enGlisse) { enGlisse(cur.x); return 0; }
            static int avant = -1;
            int ici = -1;
            for (size_t i = 0; i < zones.size(); i++) if (sur(zones[i].r)) ici = (int)i;
            SetCursor(LoadCursorW(nullptr, ici >= 0 ? IDC_HAND : IDC_ARROW));
            TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0};
            TrackMouseEvent(&t);
            if (ici != avant) { avant = ici; redessiner(); }
            return 0;
        }
        case WM_MOUSELEAVE: cur = {-1, -1}; redessiner(); return 0;
        case WM_LBUTTONDOWN:
            cur = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            for (size_t i = zones.size(); i-- > 0;) if (sur(zones[i].r) && zones[i].glisse) { enGlisse = zones[i].glisse; SetCapture(h); enGlisse(cur.x); break; }
            return 0;
        case WM_CAPTURECHANGED: enGlisse = nullptr; return 0;
        case WM_LBUTTONUP:
            cur = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            if (enGlisse) { ReleaseCapture(); return 0; }
            for (size_t i = zones.size(); i-- > 0;) if (sur(zones[i].r)) { auto f = zones[i].clic; if (f) f(); break; }
            return 0;
        case WM_MOUSEWHEEL: case WM_KEYDOWN: {
            RECT c;
            GetClientRect(h, &c);
            int d = m == WM_MOUSEWHEEL ? -GET_WHEEL_DELTA_WPARAM(w) * S(80) / 120 : w == VK_DOWN ? S(60) : w == VK_UP ? -S(60) : w == VK_NEXT ? S(400) : w == VK_PRIOR ? -S(400) : 0;
            defil = std::clamp(defil + d, 0, std::max(0, hauteurPage - (int)c.bottom));
            redessiner();
            return 0;
        }
        case WM_SIZE:
            if (w == SIZE_MINIMIZED) { liberer(); return 0; }
            defil = 0; redessiner(); return 0;
        case WM_GETMINMAXINFO: ((MINMAXINFO*)l)->ptMinTrackSize = {S(900), S(560)}; return 0;
        case WM_DPICHANGED: { E = LOWORD(w) / 96.f; polices(); RECT* r = (RECT*)l; SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER); return 0; }
        case WM_TIMER:
            if (w == 1) { surveiller(); if (page == 4 && IsWindowVisible(h)) redessiner(); } else redessiner();
            return 0;
        case WM_HOTKEY: g_pauseManuelle = !g_pauseManuelle; majPause(); return 0;
        case WM_MONTRER: montrer(); return 0;
        case WM_BARRE:
            if (l == WM_LBUTTONUP || l == NIN_BALLOONUSERCLICK) montrer();
            if (l == WM_RBUTTONUP) {
                HMENU u = CreatePopupMenu();
                AppendMenuW(u, 0, 1, L"Ouvrir");
                AppendMenuW(u, g_pauseManuelle ? MF_CHECKED : 0, 4, L"En pause");
                AppendMenuW(u, nbActifs() ? 0 : MF_GRAYED, 2, L"Tout couper");
                AppendMenuW(u, MF_SEPARATOR, 0, nullptr);
                AppendMenuW(u, 0, 3, L"Quitter");
                POINT p;
                GetCursorPos(&p);
                SetForegroundWindow(h);
                int c = TrackPopupMenu(u, TPM_RETURNCMD | TPM_NONOTIFY, p.x, p.y, 0, h, nullptr);
                DestroyMenu(u);
                if (c == 1) montrer();
                if (c == 4) { g_pauseManuelle = !g_pauseManuelle; majPause(); }
                if (c == 2) toutCouper();
                if (c == 3) DestroyWindow(h);
            }
            return 0;
        case WM_CLOSE: {
            ShowWindow(h, SW_HIDE);
            KillTimer(h, 2);
            liberer();
            adapterMinuteur();
            static bool dit;
            if (!dit) { dit = true; notifier(L"Verre liquide reste actif", L"Clic droit sur l'icône près de l'horloge pour quitter."); }
            return 0;
        }
        case WM_ENDSESSION: if (w) ecrireValeur(L"appli.pid", L"0"); return 0;
        case WM_DESTROY:
            ecrireValeur(L"appli.pid", L"0");  // les logiciels reviennent à la normale
            for (auto& s : suivis) if (s.second.crochet) UnhookWindowsHookEx(s.second.crochet);
            Shell_NotifyIconW(NIM_DELETE, &nid);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

int WINAPI wWinMain(HINSTANCE i, HINSTANCE, PWSTR, int) {
    inst = i;
    bool discret = wcsstr(GetCommandLineW(), L"--discret") != nullptr;
    CreateMutexW(nullptr, FALSE, L"Local\\VerreLiquide_unique");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND h = FindWindowW(L"VerreLiquideAppli", nullptr)) { DWORD p; GetWindowThreadProcessId(h, &p); AllowSetForegroundWindow(p); PostMessageW(h, WM_MONTRER, 0, 0); }
        return 0;
    }
    if (lireValeur(L"cible.explorer.exe").empty()) ecrireValeur(L"cible.explorer.exe", L"1");
    ecrireValeur(L"appli.pause", L"0");
    ecrireValeur(L"appli.pid", std::to_wstring(GetCurrentProcessId()));
    HDC e = GetDC(nullptr);
    E = GetDeviceCaps(e, LOGPIXELSX) / 96.f;
    ReleaseDC(nullptr, e);
    polices();
    msgBarre = RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSEXW c{};
    c.cbSize = sizeof c; c.lpfnWndProc = procAppli; c.hInstance = i; c.lpszClassName = L"VerreLiquideAppli"; c.hIcon = c.hIconSm = LoadIconW(i, MAKEINTRESOURCEW(1));
    RegisterClassExW(&c);
    W = CreateWindowExW(0, L"VerreLiquideAppli", L"Verre liquide", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, S(1040), S(720), nullptr, nullptr, i, nullptr);
    BOOL sombre = TRUE;
    DwmSetWindowAttribute(W, 20, &sombre, sizeof sombre);
    icone();
    if (!discret) montrer();
    majRaccourci();
    surveiller();
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    return 0;
}
