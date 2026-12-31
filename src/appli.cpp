// WinShift - appli de réglages
#define VL_APPLI
#define VERSION L"2.4"
#define DEPOT L"https://github.com/6c75636173/WinShift"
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
#include "langue.hpp"
#include "acces.cpp"
#include "barre.cpp"
static const COLORREF BLANC = RGB(255, 255, 255), GRIS = RGB(170, 177, 190), BLEU = RGB(61, 134, 255);

struct Zone { RECT r; std::function<void()> clic; std::function<void(int)> glisse; std::wstring nom, valeur; long role, etat; std::function<void(int)> pas; int groupe; RECT r0; };
// Description de la prochaine zone, pour le clavier et les lecteurs d'écran
static struct { std::wstring nom, valeur; long role = ROLE_SYSTEM_PUSHBUTTON, etat = 0; std::function<void(int)> pas; } g_desc;
static int g_groupe = 2;  // 0 : menu de gauche, 1 : en-tête, 2 : contenu
static std::wstring g_focus;  // zone choisie au clavier
static bool g_defilerFocus = false;
static void decrire(const std::wstring& nom, long role = ROLE_SYSTEM_PUSHBUTTON, long etat = 0, const std::wstring& valeur = L"", std::function<void(int)> pas = nullptr) { g_desc.nom = nom; g_desc.role = role; g_desc.etat = etat; g_desc.valeur = valeur; g_desc.pas = pas; }
static std::vector<Zone> zones;
static std::function<void(int)> enGlisse;
static std::map<std::wstring, float> anim;  // position animée des interrupteurs
static bool animEnCours = false;
static float tempsPasse = 0;  // secondes écoulées depuis l'image précédente ; 0 si l'on redessine pour une autre raison
static Ressort g_glisse;      // défilement en douceur
static float butDefil = 0;

// ---------------------------------------------------------------- Réglages
static bool actif(const wchar_t* n) { return allume(n); }
static void redessiner() { InvalidateRect(W, nullptr, FALSE); }
static void allerPage(int p) { if (p != page) alerte.clear(); page = p; defil = 0; redessiner(); }
static void majPartout();
static void majRaccourcisFenetres();
static void majVitres(bool arret = false);
static void majRaccourciLanceur();
static void remettreFenetres();
static void changement(const std::wstring& n) {  // ce qui se passe dans l'appli elle-même, sans le moteur
    if (n.rfind(L"dock.", 0) == 0) { barre::reglage(n, W); if (barre::g_enMarche) SetTimer(W, 4, 1000, nullptr); else KillTimer(W, 4); majRaccourciLanceur(); }
    if (n.rfind(L"fenetres.verre", 0) == 0 || n.rfind(L"cible.", 0) == 0) { majVitres(); return; }
    if (n.rfind(L"fenetres.", 0) == 0) { majPartout(); majVitres(); if (n == L"fenetres.raccourcis") majRaccourcisFenetres(); }
}
static void toutChanger() { for (auto n : {L"dock.", L"fenetres.raccourcis", L"fenetres.verre"}) changement(n); }
static void regler(const std::wstring& n, const std::wstring& v) { if (lireValeur(n) != v) { ecrireValeur(n, v); changement(n); } redessiner(); }
static int nbActifs() {
    int n = 0;
    for (auto e : kEffets) n += allume(e);
    return n;
}
static void toutCouper() {
    for (auto e : kEffets) ecrireValeur(e, !wcscmp(e, L"fenetres.matiere") ? L"aucune" : L"0");
    toutChanger();
    redessiner();
}
static bool besoinMoteur() {  // la barre et « Toutes les fenêtres » s'en passent
    if (allume(L"menus.actif") || allume(L"menus.classique")) return true;
    if (allume(L"fenetres.partout")) return false;
    for (auto e : kEffets) if (!wcsncmp(e, L"fenetres.", 9) && wcscmp(e, L"fenetres.verre") && allume(e)) return true;
    return false;
}
static void adapterMinuteur();
static bool enPause() { return lireValeur(L"appli.pause") == L"1"; }
static bool g_pauseManuelle = false, g_pauseJeu = false;
static void majPause() {
    const wchar_t* v = g_pauseManuelle || g_pauseJeu ? L"1" : L"0";
    if (lireValeur(L"appli.pause") != v) { ecrireValeur(L"appli.pause", v); majVitres(); redessiner(); }
}
static bool pleinEcran() {
    QUERY_USER_NOTIFICATION_STATE q;
    return SUCCEEDED(SHQueryUserNotificationState(&q)) && (q == QUNS_BUSY || q == QUNS_RUNNING_D3D_FULL_SCREEN || q == QUNS_PRESENTATION_MODE);
}

// ----------------------------------------------------- Logiciels surveillés
struct Cible { std::wstring exe, nom; };
static std::vector<Cible> cibles() {
    std::vector<Cible> c = {{L"explorer.exe", tr(L"Explorateur et bureau")}, {L"notepad.exe", tr(L"Bloc-notes")}, {L"mspaint.exe", tr(L"Paint")}, {L"winrar.exe", L"WinRAR"}, {L"7zfm.exe", L"7-Zip"}};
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
    dll = dll.substr(0, dll.rfind(L'\\')) + L"\\WinShift.dll";
    moteur = LoadLibraryW(dll.c_str());
    entree = moteur ? (HOOKPROC)(void*)GetProcAddress(moteur, "WinShiftEntree") : nullptr;
    if (!entree) { alerte = tr(L"WinShift.dll est introuvable ou bloqué : gardez-le à côté de l'appli."); redessiner(); }
    return entree != nullptr;
}
static void surveiller() {
    g_pauseJeu = actif(L"options.pauseJeu") && pleinEcran();
    majPause();
    SYSTEM_POWER_STATUS bat;
    bool eco = actif(L"options.ecoBatterie") && GetSystemPowerStatus(&bat) && bat.ACLineStatus == 0;
    if ((lireValeur(L"appli.eco") == L"1") != eco) { ecrireValeur(L"appli.eco", eco ? L"1" : L"0"); barre::g_eco = eco; changement(L"dock."); redessiner(); }
    if (page == 1) { std::wstring m = lireRegistre(L"menus.masquees"); if (m != lireValeur(L"menus.masquees")) { g_copie[L"menus.masquees"] = m; redessiner(); } }
    adapterMinuteur();
    if (allume(L"fenetres.verre")) majVitres();  // filet de sécurité : une fenêtre ouverte sans passer devant
    if (!besoinMoteur() && suivis.empty() && !IsWindowVisible(W)) return;  // rien à faire, on ne parcourt même pas les processus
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
                alerte = tr(L"Un logiciel s'est arrêté juste après l'activation. Tout a été coupé par sécurité.");
                notifier(tr(L"Effets coupés par sécurité"), tr(L"Un logiciel s'est arrêté juste après l'activation."));
            }
            if (s.crochet) UnhookWindowsHookEx(s.crochet);
            CloseHandle(s.proc);
            it = suivis.erase(it);
        } else ++it;
    }
    std::map<std::wstring, std::wstring> neuf;
    bool actifs = besoinMoteur();
    HANDLE sn = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof pe;
    DWORD session = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &session);
    std::vector<std::wstring> voulus;
    for (auto& c : cibles()) if (allume(L"cible." + c.exe)) voulus.push_back(c.exe);
    if (sn != INVALID_HANDLE_VALUE) {
        for (BOOL ok = Process32FirstW(sn, &pe); ok; ok = Process32NextW(sn, &pe)) {
            std::wstring exe = minuscules(pe.szExeFile);
            DWORD se = 0, pid = pe.th32ProcessID;
            if (std::find(voulus.begin(), voulus.end(), exe) == voulus.end() || !ProcessIdToSessionId(pid, &se) || se != session) continue;
            auto it = suivis.find(pid);
            const bool vitre = allume(L"fenetres.verre") && lireValeur(L"cible." + exe) != L"m";  // se passe du moteur
            const wchar_t* rien = vitre ? enPause() ? tr(L"En pause") : tr(L"Actif") : tr(L"Prêt, rien à y appliquer");
            if (it != suivis.end()) { neuf[exe] = !actifs ? rien : it->second.ancien ? tr(L"Ancienne version : redémarrez ce logiciel") : !it->second.pret ? tr(L"Connexion...") : enPause() ? tr(L"En pause") : tr(L"Actif"); continue; }
            if (!actifs) { neuf[exe] = rien; continue; }
            HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid);
            BOOL w32 = FALSE;
            if (!p) { neuf[exe] = tr(L"Lancé en administrateur : inaccessible"); continue; }
            if (IsWow64Process(p, &w32) && w32) { neuf[exe] = vitre ? tr(L"Logiciel 32 bits : fenêtres en verre seulement") : tr(L"Logiciel 32 bits : non pris en charge"); CloseHandle(p); continue; }
            HANDLE e = OpenEventW(SYNCHRONIZE, FALSE, nomEvenement(pid).c_str());  // déjà connecté par un lancement précédent
            DWORD fil = e ? 0 : filFenetre(pid);
            HHOOK h = fil && chargerMoteur() ? SetWindowsHookExW(WH_GETMESSAGE, entree, moteur, fil) : nullptr;
            if (h) PostThreadMessageW(fil, WM_NULL, 0, 0);
            if (e || h) { HANDLE v = e ? OpenEventW(SYNCHRONIZE, FALSE, nomVersion(pid).c_str()) : nullptr;
                bool ancien = e && !v;
                if (v) CloseHandle(v);
                if (ancien) alerte = tr(L"Mise à jour : redémarrez l'Explorateur (page Performances) pour finir.");
                suivis[pid] = {p, GetTickCount64(), h, e != nullptr, ancien}; neuf[exe] = e ? tr(L"Actif") : tr(L"Connexion..."); }
            else { CloseHandle(p); neuf[exe] = fil ? tr(L"Lancé en administrateur : inaccessible") : tr(L"En attente d'une fenêtre"); }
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

static void rond(float x, float y, float l, float h, float r, COLORREF c, float a, float lisere = 0) { paveVers(T->bits, T->l, T->h, x, y, l, h, r, c, a, lisere, E); }
static RECT rect(int x, int y, int l, int h) { return {x, y, x + l, y + h}; }
static bool sur(const RECT& r) { return PtInRect(&r, cur); }
static void texte(const std::wstring& t, RECT r, HFONT f, COLORREF c, UINT o = DT_LEFT) { ecrireVers(T->bits, T->l, T->h, t, r, f, c, o); }
static int largeur(const std::wstring& t, HFONT f) { return largeurTexte(t, f); }
static void zone(RECT r, std::function<void()> f, std::function<void(int)> g = nullptr) { zones.push_back({r, f, g, g_desc.nom, g_desc.valeur, g_desc.role, g_desc.etat, g_desc.pas, g_groupe, r}); decrire(L""); }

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

static void interrupteur(int x, int y, const std::wstring& cle, bool on, std::function<void()> f, const std::wstring& nom) {
    decrire(nom, ROLE_SYSTEM_CHECKBUTTON, on ? STATE_SYSTEM_CHECKED : 0, on ? tr(L"allumé") : tr(L"éteint"));
    auto it = anim.emplace(cle, on ? 1.f : 0.f).first;
    float& a = it->second, but = on ? 1.f : 0.f;
    a += (but - a) * (1 - std::exp(-tempsPasse / .045f));
    if (std::fabs(a - but) < .02f) a = but; else animEnCours = true;
    float l = 44 * E, h = 26 * E;
    rond((float)x, (float)y, l, h, h / 2, BLANC, .16f * (1 - a), .15f);
    if (a > 0) rond((float)x, (float)y, l, h, h / 2, BLEU, a, .2f);
    rond(x + 3 * E + a * 18 * E, y + 3 * E, 20 * E, 20 * E, 10 * E, BLANC, 1);
    if (f) zone(rect(x - S(8), y - S(8), S(60), S(42)), f);
}
static void menuComplet() {  // l'Explorateur de Windows 11 dessine son petit menu lui-même : seul le menu complet peut passer en verre
    if (allume(L"menus.classique") || !allume(L"cible.explorer.exe")) return;
    regler(L"menus.classique", L"1");
    alerte = tr(L"Menu complet allumé aussi : l'Explorateur en a besoin.");
}
static void bascule(const std::wstring& cle) {
    bool mat = cle == L"fenetres.matiere";
    regler(cle, allume(cle) ? (mat ? L"aucune" : L"0") : mat ? L"acrylique" : L"1");
    if (cle == L"menus.actif" && allume(cle)) menuComplet();
    surveiller();
}
static void verreLiquide(const std::wstring& ou) {  // remet l'apparence d'origine, sans toucher au reste
    for (auto k : {L"style", L"teinte", L"opacite", L"flou", L"saturation", L"liquide", L"lisere", L"arrondi", L"ombre", L"taille", L"zoom", L"espace", L"tuiles"}) {
        std::wstring n = ou + k;
        for (auto& d : kDefauts) if (n == d.nom) ecrireValeur(n, d.valeur);
    }
    changement(ou + L"style");
    redessiner();
}
static void carte(int x, int y, int l, int h) { rond((float)x, (float)y, (float)l, (float)h, 14 * E, BLANC, .07f, .10f); }
static int ligneBascule(int x, int y, int l, const wchar_t* cle, const wchar_t* t, const wchar_t* s) {
    carte(x, y, l, S(62));
    texte(t, rect(x + S(18), y + S(10), l - S(90), S(22)), fGras, BLANC);
    texte(s, rect(x + S(18), y + S(32), l - S(90), S(19)), fPetit, GRIS);
    interrupteur(x + l - S(62), y + S(18), cle, actif(cle), [cle] { bascule(cle); }, t);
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
        decrire(std::wstring(t) + L" : " + c[i].t, ROLE_SYSTEM_RADIOBUTTON, on ? STATE_SYSTEM_CHECKED : 0, on ? tr(L"choisi") : L"");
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
    decrire(t, ROLE_SYSTEM_SLIDER, 0, std::to_wstring(v) + unite, [=](int d) { regler(c, std::to_wstring(std::clamp(v + d * std::max(1, (max - min) / 50), min, max))); });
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
        decrire(std::wstring(t) + L" : " + h, ROLE_SYSTEM_RADIOBUTTON, on ? STATE_SYSTEM_CHECKED : 0);
        zone(rect(bx - S(3), by - S(3), S(32), S(32)), [k, val] { regler(k, val); });
        bx += S(37);
    }
    RECT r = rect(bx + S(2), by - S(1), S(vu ? 74 : 108), S(28));
    rond((float)r.left, (float)r.top, (float)(r.right - r.left), 28 * E, 8 * E, BLANC, sur(r) ? .2f : .11f, .12f);
    if (!vu) rond(r.left + 7 * E, r.top + 7 * E, 14 * E, 14 * E, 7 * E, lireCouleur(v, BLEU), 1);
    texte(tr(L"Autre..."), {r.left + (vu ? 0 : S(20)), r.top, r.right, r.bottom}, fPetit, BLANC, DT_CENTER);
    std::wstring k = cle;
    decrire(std::wstring(t) + L" : " + tr(L"Autre..."));
    zone(r, [k] { choisirCouleur(k); });
    return y + S(88);
}
static std::wstring g_contexte;  // précise un bouton répété, comme « Personnaliser : Menus en verre »
static void bouton(RECT r, const wchar_t* t, bool fort, std::function<void()> f) {
    rond((float)r.left, (float)r.top, (float)(r.right - r.left), (float)(r.bottom - r.top), 10 * E, fort ? BLEU : BLANC, fort ? (sur(r) ? .85f : 1.f) : (sur(r) ? .2f : .11f), .14f);
    decrire(g_contexte.empty() ? std::wstring(t) : t + (L" : " + g_contexte));
    g_contexte.clear();
    texte(t, r, fort ? fGras : r.bottom - r.top <= S(30) ? fPetit : fNormal, BLANC, DT_CENTER);
    zone(r, f);
}

// ------------------------------------------------------- Aperçu en direct
static HMENU g_menuApercu;
static HMENU menuApercu() {
    HMENU& m = g_menuApercu;
    if (m) return m;
    m = CreatePopupMenu();
    HMENU s = CreatePopupMenu();
    AppendMenuW(s, 0, 9, L"x");
    AppendMenuW(m, 0, 1, tr(L"Ouvrir"));
    AppendMenuW(m, MF_POPUP, (UINT_PTR)s, tr(L"Affichage"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, 0, 2, tr(L"Copier\tCtrl+C"));
    AppendMenuW(m, MF_GRAYED, 3, tr(L"Coller\tCtrl+V"));
    AppendMenuW(m, 0, 4, tr(L"Renommer\tF2"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_CHECKED, 5, tr(L"Afficher la grille"));
    AppendMenuW(m, 0, 6, tr(L"Propriétés"));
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
        for (HFONT* q : {&s.police, &s.gras, &s.symboles}) jeterPolice(*q);
    }
    for (int j = 0; j < h; j++) for (int i = 0; i < l; i++) ecrire(i, j, rendu.en(i, j));
}

// ------------------------------------------------------------------- Pages
static std::wstring nomFichier2(const std::wstring& p) { return minuscules(nomFichier(p)); }
static bool risque(const std::wstring& chemin) {  // dossiers de jeux : jamais de moteur dedans
    std::wstring p = minuscules(chemin);
    for (auto d : {L"\\steamapps\\", L"\\epic games\\", L"\\riot games\\", L"\\ea games\\", L"\\battle.net\\", L"\\ubisoft", L"\\xboxgames\\", L"\\rockstar games\\", L"\\gog galaxy\\games\\", L"easyanticheat", L"battleye", L"vanguard"})
        if (p.find(d) != std::wstring::npos) return true;
    return false;
}
static void ajouterChemin(const std::wstring& f) {
    std::wstring e = nomFichier2(f);
    for (auto& c : cibles()) if (c.exe == e) return;
    if (risque(f)) { MessageBoxW(W, tr(L"Ce programme est dans un dossier de jeux. Un anti-triche pourrait sanctionner votre compte, WinShift ne l'ajoute donc pas."), L"WinShift", MB_ICONWARNING); return; }
    if (MessageBoxW(W, (tr(L"Ajouter ") + e + tr(L" ?\n\nSi c'est un jeu en ligne, cliquez sur Annuler : son anti-triche peut bloquer votre compte s'il détecte un programme modifié.")).c_str(), L"WinShift", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK) return;
    std::wstring s = lireValeur(L"cibles.ajoutees");
    ecrireValeur(L"cibles.ajoutees", s.empty() ? e : s + L"|" + e);
    regler(L"cible." + e, L"1");
    surveiller();
}
static void ajouterProgramme() {
    wchar_t f[MAX_PATH] = L"";
    OPENFILENAMEW o{};
    o.lStructSize = sizeof o; o.hwndOwner = W; o.lpstrFile = f; o.nMaxFile = MAX_PATH;
    o.lpstrFilter = L"Programmes\0*.exe\0"; o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&o)) ajouterChemin(f);
}
static std::vector<std::wstring> ouverts() {  // logiciels avec une fenêtre, relevés toutes les 2 s au plus
    static std::vector<std::wstring> r;
    static ULONGLONG quand;
    if (GetTickCount64() - quand < 2000) return r;
    quand = GetTickCount64();
    r.clear();
    EnumWindows([](HWND h, LPARAM) -> BOOL {
        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        if (!barre::visible(h) || pid == GetCurrentProcessId() || r.size() >= 10) return TRUE;
        std::wstring p = exeDe(pid), e = nomFichier2(p);
        if (p.empty() || risque(p) || e == L"applicationframehost.exe") return TRUE;
        for (auto& c : cibles()) if (c.exe == e) return TRUE;
        for (auto& k : r) if (nomFichier2(k) == e) return TRUE;
        r.push_back(p);
        return TRUE;
    }, 0);
    return r;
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
        alerte = tr(L"Ctrl + Alt + V est déjà pris par un autre logiciel.");
    }
}
static bool auDemarrage() { return RegGetValueW(HKEY_CURRENT_USER, kRun, L"WinShift", RRF_RT_REG_SZ, nullptr, nullptr, nullptr) == ERROR_SUCCESS; }
static void basculeDemarrage() {
    if (auDemarrage()) RegDeleteKeyValueW(HKEY_CURRENT_USER, kRun, L"WinShift");
    else {
        wchar_t p[1024];
        GetModuleFileNameW(nullptr, p, 1024);
        std::wstring s = L"\"" + std::wstring(p) + L"\" --discret";
        RegSetKeyValueW(HKEY_CURRENT_USER, kRun, L"WinShift", REG_SZ, s.c_str(), (DWORD)((s.size() + 1) * 2));
    }
    redessiner();
}
// ----------------------------------------------- Thèmes, partage, mémoire
struct Theme { const wchar_t* nom; COLORREF a, b; const wchar_t* v; };
static const Theme kThemes[] = {
    {L"Liquide", RGB(26, 29, 38), RGB(61, 134, 255), L"style=sombre;teinte=auto;opacite=70;flou=7;saturation=0;liquide=35;lisere=50;arrondi=14;couleur=#3D86FF;styleSurvol=plein"},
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
    texte(tr(L"Thèmes"), rect(x + S(18), y + S(8), l - S(36), S(24)), fGras, BLANC);
    int n = ARRAYSIZE(kThemes), w = (l - S(36) - (n - 1) * S(8)) / n;
    for (int i = 0; i < n; i++) {
        RECT r = rect(x + S(18) + i * (w + S(8)), y + S(36), w, S(56));
        rond((float)r.left, (float)r.top, (float)w, 34 * E, 9 * E, kThemes[i].a, 1, sur(r) ? .8f : .3f);
        rond(r.left + 8 * E, r.top + 13 * E, w - 16 * E, 8 * E, 4 * E, kThemes[i].b, 1);
        decrire(std::wstring(tr(L"Thèmes")) + L" : " + tr(kThemes[i].nom));
        texte(tr(kThemes[i].nom), {r.left, r.top + S(36), r.right, r.bottom + S(2)}, fPetit, sur(r) ? BLANC : GRIS, DT_CENTER);
        zone(r, [i] { appliquerTheme(kThemes[i]); });
    }
    return y + S(112);
}
static bool choisirFichier(bool ouvrir, wchar_t* f) {
    OPENFILENAMEW o{};
    o.lStructSize = sizeof o; o.hwndOwner = W; o.lpstrFile = f; o.nMaxFile = MAX_PATH; o.lpstrDefExt = L"winshift";
    o.lpstrFilter = L"Profil WinShift (*.winshift)\0*.winshift\0"; o.Flags = OFN_NOCHANGEDIR | (ouvrir ? OFN_FILEMUSTEXIST : OFN_OVERWRITEPROMPT);
    return ouvrir ? GetOpenFileNameW(&o) : GetSaveFileNameW(&o);
}
static void exporter() {
    wchar_t f[MAX_PATH] = L"mon-style.winshift";
    if (!choisirFichier(false, f)) return;
    std::string t = "; Profil WinShift\r\n";
    for (auto& d : kDefauts) {
        if (!wcscmp(d.nom, L"menus.masquees")) continue;  // propre à chaque PC
        std::wstring l = std::wstring(d.nom) + L"=" + lireValeur(d.nom) + L"\r\n";
        for (wchar_t c : l) t += (char)c;  // noms et valeurs sont en ASCII
    }
    HANDLE h = CreateFileW(f, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    DWORD n = 0;
    bool ok = h != INVALID_HANDLE_VALUE && WriteFile(h, t.data(), (DWORD)t.size(), &n, nullptr) && n == t.size();
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    if (!ok) MessageBoxW(W, tr(L"Impossible d'enregistrer ce fichier."), L"WinShift", MB_ICONERROR);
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
        if (e != std::wstring::npos && l.size() - e <= 64)
            for (auto& d : kDefauts) if (l.substr(0, e) == d.nom && l.substr(0, e) != L"menus.masquees") { ecrireValeur(d.nom, l.substr(e + 1)); lus++; }
        l.clear();
    }
    if (!lus) MessageBoxW(W, tr(L"Ce fichier n'est pas un profil WinShift."), L"WinShift", MB_ICONWARNING);
    toutChanger();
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
    if (v <= 0) return tr(L"indisponible");
    wchar_t b[32];
    int d = (int)(v * 10 + .5);
    wsprintfW(b, tr(L"%d,%d Mo"), d / 10, d % 10);
    return b;
}
static DWORD pidExplorateur() {
    DWORD p = 0;
    if (HWND h = barre::vraieBarre()) GetWindowThreadProcessId(h, &p);
    return p;
}
struct Gros { std::wstring nom, exe; double mo; int n; bool fermable; };
static std::vector<Gros>& gourmands() {  // regroupés par logiciel, relevés toutes les 3 s au plus
    static std::vector<Gros> r;
    static ULONGLONG quand;
    if (GetTickCount64() - quand < 3000 && !r.empty()) return r;
    quand = GetTickCount64();
    std::map<std::wstring, Gros> m;
    HANDLE sn = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof pe;
    if (sn != INVALID_HANDLE_VALUE) {
        for (BOOL ok = Process32FirstW(sn, &pe); ok; ok = Process32NextW(sn, &pe)) {
            double v = memoire(pe.th32ProcessID);
            if (v <= 0) continue;
            std::wstring e = minuscules(pe.szExeFile);
            Gros& g = m[e];
            if (!g.n) { g.exe = e; g.nom = pe.szExeFile; if (size_t p = g.nom.rfind(L'.'); p != std::wstring::npos) g.nom.resize(p); }
            g.mo += v;
            g.n++;
        }
        CloseHandle(sn);
    }
    r.clear();
    for (auto& g : m) r.push_back(g.second);
    std::sort(r.begin(), r.end(), [](const Gros& a, const Gros& b) { return a.mo > b.mo; });
    if (r.size() > 6) r.resize(6);
    EnumWindows([](HWND h, LPARAM) -> BOOL {
        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        if (!barre::visible(h) || pid == GetCurrentProcessId()) return TRUE;
        std::wstring e = nomFichier2(exeDe(pid));
        for (auto& g : r) if (g.exe == e && e != L"explorer.exe") g.fermable = true;
        return TRUE;
    }, 0);
    return r;
}
static void fermerLogiciel(const std::wstring& exe) {  // demande polie, comme la croix : le logiciel peut proposer d'enregistrer
    EnumWindows([](HWND h, LPARAM l) -> BOOL {
        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        if (barre::visible(h) && nomFichier2(exeDe(pid)) == *(const std::wstring*)l) PostMessageW(h, WM_CLOSE, 0, 0);
        return TRUE;
    }, (LPARAM)&exe);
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
    if (g_relance || MessageBoxW(W, tr(L"Redémarrer l'Explorateur ?\n\nLe bureau et la barre des tâches disparaissent quelques secondes. Les fenêtres de dossiers ouvertes peuvent se fermer, et une copie de fichiers en cours serait interrompue."), L"WinShift", MB_OKCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2) != IDOK) return;
    g_relance = true;
    if (HANDLE t = CreateThread(nullptr, 0, relancerExplorateur, nullptr, 0, nullptr)) CloseHandle(t); else g_relance = false;
    redessiner();
}
static int ligneBouton(int x, int y, int l, const wchar_t* t, const std::wstring& s, const wchar_t* b, std::function<void()> f) {
    carte(x, y, l, S(62));
    texte(t, rect(x + S(18), y + S(10), l - S(190), S(22)), fGras, BLANC);
    texte(s, rect(x + S(18), y + S(32), l - S(190), S(19)), fPetit, GRIS);
    g_contexte = t;
    bouton(rect(x + l - S(150), y + S(16), S(134), S(30)), b, false, f);
    return y + S(70);
}
static int section(int x, int y, int l, const wchar_t* t) {
    texte(t, rect(x + S(4), y + S(4), l, S(24)), fPetit, GRIS);
    return y + S(32);
}

static void copierDiagnostic() {
    wchar_t v[64] = L"?", n[64] = L"";
    DWORD t = sizeof v, u = 0, tu = sizeof u, tn = sizeof n;
    const wchar_t* k = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    RegGetValueW(HKEY_LOCAL_MACHINE, k, L"CurrentBuild", RRF_RT_REG_SZ, nullptr, v, &t);
    RegGetValueW(HKEY_LOCAL_MACHINE, k, L"DisplayVersion", RRF_RT_REG_SZ, nullptr, n, &tn);
    RegGetValueW(HKEY_LOCAL_MACHINE, k, L"UBR", RRF_RT_REG_DWORD, nullptr, &u, &tu);
    std::wstring s = L"WinShift " VERSION L"\r\nWindows " + std::wstring(n) + L" (" + v + L"." + std::to_wstring(u) + L")\r\nÉchelle : " + std::to_wstring((int)(E * 100)) + L" %, écrans : " + std::to_wstring(GetSystemMetrics(SM_CMONITORS)) + L"\r\nMoteur : " + (entree ? L"chargé" : L"non chargé") + L"\r\nEffets :";
    for (auto e : kEffets) if (allume(e)) s += L" " + std::wstring(e);
    s += L"\r\nProgrammes :";
    for (auto& e : etats) s += L"\r\n- " + e.first + L" : " + e.second;
    s += L"\r\nRéglages modifiés :";
    for (auto& d : kDefauts) if (lireValeur(d.nom) != d.valeur && wcscmp(d.nom, L"menus.masquees")) s += L"\r\n- " + std::wstring(d.nom) + L" = " + lireValeur(d.nom);
    if (HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, (s.size() + 1) * 2)) {
        memcpy(GlobalLock(g), s.c_str(), (s.size() + 1) * 2);
        GlobalUnlock(g);
        if (OpenClipboard(W)) { EmptyClipboard(); SetClipboardData(CF_UNICODETEXT, g); CloseClipboard(); alerte = tr(L"Diagnostic copié : collez-le dans votre signalement."); } else GlobalFree(g);
    }
    redessiner();
}

#include "vitre.cpp"

// ------------------------------------------- Fenêtres, depuis l'appli seule
static HWINEVENTHOOK g_evA, g_evB;
static HWND g_active;
static void marquerActive(HWND h) {
    Reglages r = reglages();
    if (g_active && IsWindow(g_active) && fenetreNormale(g_active)) attribut(g_active, ATTR_LISERE, r.lisere ? (DWORD)r.couleurLisere : 0xFFFFFFFF);
    g_active = nullptr;
    if (h && allume(L"fenetres.lisereActif") && fenetreNormale(h)) { g_active = h; attribut(h, ATTR_LISERE, lireCouleur(lireValeur(L"fenetres.couleurActif"), BLEU)); }
}
static void CALLBACK evenement(HWINEVENTHOOK, DWORD e, HWND h, LONG o, LONG c, DWORD, DWORD) {
    if (o != OBJID_WINDOW || c || !h || GetAncestor(h, GA_ROOT) != h) return;
    if (e == EVENT_SYSTEM_FOREGROUND) marquerActive(h);
    else { styler(h, reglages()); if (h == g_active) marquerActive(h); }
}
static void majPartout() {
    chargerReglages();
    Reglages r = reglages();
    bool on = allume(L"fenetres.partout") && r.fenetres;
    if (!on && !g_evA) return;
    if (!on) { r.fenetres = false; if (g_active) attribut(g_active, ATTR_LISERE, 0xFFFFFFFF); g_active = nullptr; }
    EnumWindows([](HWND h, LPARAM l) -> BOOL { if (IsWindowVisible(h)) styler(h, *(const Reglages*)l); return TRUE; }, (LPARAM)&r);
    if (on && !g_evA) {
        barre::lancerSecours();
        g_evA = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, evenement, 0, 0, WINEVENT_OUTOFCONTEXT);
        g_evB = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW, nullptr, evenement, 0, 0, WINEVENT_OUTOFCONTEXT);
    }
    if (!on) { UnhookWinEvent(g_evA); UnhookWinEvent(g_evB); g_evA = g_evB = nullptr; }
    else marquerActive(GetForegroundWindow());
}
static void majRaccourciLanceur() {
    static bool pris;
    bool on = actif(L"dock.raccourci") && barre::g_enMarche;
    if (on == pris) return;
    if (!on) { UnregisterHotKey(W, 20); pris = false; return; }
    pris = RegisterHotKey(W, 20, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_SPACE);
    if (!pris) { ecrireValeur(L"dock.raccourci", L"0"); alerte = tr(L"Ctrl + Alt + Espace est déjà pris par un autre logiciel."); }
}
static void majRaccourcisFenetres() {
    static const UINT K[] = {'T', 'C', VK_PRIOR, VK_NEXT};
    bool pris = false;
    for (int i = 0; i < 4; i++) {
        UnregisterHotKey(W, 10 + i);
        if (actif(L"fenetres.raccourcis")) pris |= !RegisterHotKey(W, 10 + i, MOD_CONTROL | MOD_ALT, K[i]);
    }
    if (actif(L"fenetres.raccourcis")) barre::lancerSecours(); else remettreFenetres();
    if (pris) alerte = tr(L"Un des raccourcis de fenêtre est déjà pris par un autre logiciel.");
}
static void remettreFenetres() {  // opacité et premier plan réglés au clavier
    EnumWindows([](HWND h, LPARAM) -> BOOL {
        if (GetPropW(h, L"WinShiftOpacite") && !estVitre(h)) { SetWindowLongW(h, GWL_EXSTYLE, GetWindowLongW(h, GWL_EXSTYLE) & ~WS_EX_LAYERED); RemovePropW(h, L"WinShiftOpacite"); }
        if (GetPropW(h, L"WinShiftDevant")) { SetWindowPos(h, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); RemovePropW(h, L"WinShiftDevant"); }
        return TRUE;
    }, 0);
}
static void raccourciFenetre(int i) {
    HWND h = GetForegroundWindow();
    if (!h || (!fenetreNormale(h) && !(GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_LAYERED))) return;
    LONG ex = GetWindowLongW(h, GWL_EXSTYLE);
    if (i == 0) { SetWindowPos(h, ex & WS_EX_TOPMOST ? HWND_NOTOPMOST : HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); if (ex & WS_EX_TOPMOST) RemovePropW(h, L"WinShiftDevant"); else SetPropW(h, L"WinShiftDevant", (HANDLE)1); }
    if (i == 1 && !IsZoomed(h)) {
        MONITORINFO m{};
        m.cbSize = sizeof m;
        RECT r;
        GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &m);
        GetWindowRect(h, &r);
        SetWindowPos(h, nullptr, (m.rcWork.left + m.rcWork.right - r.right + r.left) / 2, (m.rcWork.top + m.rcWork.bottom - r.bottom + r.top) / 2, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    if (i >= 2) {  // de 30 à 100 %
        bool nous = GetPropW(h, L"WinShiftOpacite") != nullptr;
        if ((ex & WS_EX_LAYERED) && !nous) return;  // le logiciel gère lui-même sa transparence
        int o = nous ? (int)(INT_PTR)GetPropW(h, L"WinShiftOpacite") : 100;
        o = std::clamp(o + (i == 2 ? 10 : -10), 30, 100);
        if (o == 100 && !estVitre(h)) { SetWindowLongW(h, GWL_EXSTYLE, ex & ~WS_EX_LAYERED); RemovePropW(h, L"WinShiftOpacite"); return; }
        SetWindowLongW(h, GWL_EXSTYLE, ex | WS_EX_LAYERED);
        SetLayeredWindowAttributes(h, 0, (BYTE)(o * 255 / 100), LWA_ALPHA);
        SetPropW(h, L"WinShiftOpacite", (HANDLE)(INT_PTR)o);
    }
}

static int contenu(int x, int y, int l) {
    if (page == 6) {
        y = ligneBascule(x, y, l, L"dock.actif", tr(L"Barre des tâches en verre"), tr(L"Elle apparaît en bas de l'écran dès que vous l'allumez"));
        y = section(x, y, l, tr(L"PLACE"));
        y = ligneBascule(x, y, l, L"dock.masquerWindows", tr(L"Masquer la barre de Windows"), tr(L"Elle revient dès que vous éteignez WinShift"));
        y = ligneBascule(x, y, l, L"dock.autoMasque", tr(L"Masquage automatique"), tr(L"La barre glisse hors de l'écran et revient au bord bas"));
        y = ligneBascule(x, y, l, L"dock.reserver", tr(L"Garder sa place"), tr(L"Les fenêtres agrandies s'arrêtent au-dessus de la barre"));
        y = ligneBascule(x, y, l, L"dock.ecrans", tr(L"Sur tous les écrans"), tr(L"Une barre par écran"));
        y = ligneChoix(x, y, l, L"dock.position", tr(L"Alignement"), {{L"gauche", tr(L"Gauche")}, {L"centre", tr(L"Centre")}, {L"droite", tr(L"Droite")}});
        y = ligneCurseur(x, y, l, L"dock.taille", tr(L"Taille des icônes"), 72, 28);
        y = ligneCurseur(x, y, l, L"dock.espace", tr(L"Espace entre les icônes"), 20, 2);
        y = ligneCurseur(x, y, l, L"dock.marge", tr(L"Distance du bord"), 40);
        y = section(x, y, l, tr(L"VERRE"));
        y = ligneBouton(x, y, l, tr(L"Verre liquide"), tr(L"Le réglage d'origine : sombre, transparent, à peine flouté"), tr(L"Appliquer"), [] { verreLiquide(L"dock."); });
        y = ligneBouton(x, y, l, tr(L"Même style que les menus"), tr(L"Copie le style, la teinte, le flou et les couleurs"), tr(L"Copier"), [] {
            for (auto k : {L"style", L"teinte", L"opacite", L"flou", L"saturation", L"liquide", L"lisere", L"couleur"}) ecrireValeur(std::wstring(L"dock.") + k, lireValeur(std::wstring(L"menus.") + k));
            changement(L"dock.style");
            redessiner();
        });
        y = ligneChoix(x, y, l, L"dock.style", tr(L"Style"), {{L"sombre", tr(L"Sombre")}, {L"clair", tr(L"Clair")}, {L"transparent", tr(L"Transparent")}, {L"auto", tr(L"Auto")}});
        y = ligneCouleur(x, y, l, L"dock.teinte", tr(L"Couleur du verre"), {L"auto", L"#1E0C30", L"#0B2A3A", L"#12301F", L"#3A1414", L"#F3E8D8"});
        y = ligneCurseur(x, y, l, L"dock.opacite", tr(L"Force de la teinte"), 100);
        y = ligneCurseur(x, y, l, L"dock.flou", tr(L"Flou"), 40);
        y = ligneCurseur(x, y, l, L"dock.saturation", tr(L"Éclat des couleurs derrière"), 100);
        y = ligneCurseur(x, y, l, L"dock.liquide", tr(L"Effet liquide des bords"), 100);
        y = ligneCurseur(x, y, l, L"dock.lisere", tr(L"Liseré lumineux"), 100);
        y = ligneCurseur(x, y, l, L"dock.arrondi", tr(L"Arrondi"), 40);
        y = ligneBascule(x, y, l, L"dock.ombre", tr(L"Ombre"), tr(L"Détache la barre du fond"));
        y = ligneBascule(x, y, l, L"dock.direct", tr(L"Fond en direct"), tr(L"Montre aussi les fenêtres et vidéos derrière. Consomme plus, et cache la barre des captures d'écran"));
        y = section(x, y, l, tr(L"ICÔNES"));
        y = ligneBascule(x, y, l, L"dock.tuiles", tr(L"Icônes sur verre"), tr(L"Chaque icône posée sur une petite plaque de verre"));
        y = ligneCurseur(x, y, l, L"dock.zoom", tr(L"Zoom au survol"), 100, 0, L" %");
        y = ligneChoix(x, y, l, L"dock.indicateur", tr(L"Applis ouvertes"), {{L"points", tr(L"Points")}, {L"traits", tr(L"Traits")}, {L"aucun", tr(L"Rien")}});
        y = ligneCouleur(x, y, l, L"dock.couleur", tr(L"Couleur de l'appli active"), {L"#3D86FF", L"#8B5CF6", L"#EC4899", L"#F97316", L"#22A35A", L"#FFFFFF"});
        y = ligneBascule(x, y, l, L"dock.libelles", tr(L"Nom au survol"), tr(L"Une petite bulle au-dessus de l'icône"));
        y = ligneBascule(x, y, l, L"dock.apercus", tr(L"Aperçus des fenêtres"), tr(L"Miniatures en direct au survol, avec une croix pour fermer"));
        y = ligneBascule(x, y, l, L"dock.rebond", tr(L"Rebond au lancement"), tr(L"L'icône saute quand l'appli s'ouvre"));
        y = section(x, y, l, tr(L"CONTENU"));
        y = ligneChoix(x, y, l, L"dock.demarrer", tr(L"Bouton Applications"), {{L"winshift", tr(L"Lanceur WinShift")}, {L"windows", tr(L"Menu de Windows")}, {L"aucun", tr(L"Masqué")}});
        y = ligneBascule(x, y, l, L"dock.horloge", tr(L"Heure"), tr(L"Un clic ouvre le calendrier et les notifications"));
        y = ligneBascule(x, y, l, L"dock.date", tr(L"Date"), tr(L"Sous l'heure"));
        y = ligneBascule(x, y, l, L"dock.secondes", tr(L"Secondes"), tr(L"Redessine la barre chaque seconde"));
        y = ligneBascule(x, y, l, L"dock.systeme", tr(L"Réseau et volume"), tr(L"Molette pour le son, clic pour le centre de contrôle"));
        y = ligneBascule(x, y, l, L"dock.batterie", tr(L"Batterie"), tr(L"Sur les portables"));
        y = ligneChoix(x, y, l, L"dock.icones", tr(L"Icônes près de l'horloge"), {{L"0", tr(L"Éteint")}, {L"volet", tr(L"Dans un volet")}, {L"barre", tr(L"Dans la barre")}});
        y = ligneBascule(x, y, l, L"dock.barreWindows", tr(L"Accès à la barre de Windows"), tr(L"La flèche la montre 10 s"));
        y = ligneBascule(x, y, l, L"dock.corbeille", tr(L"Corbeille"), tr(L"Avec le clic droit pour la vider"));
        y = ligneBascule(x, y, l, L"dock.bureau", tr(L"Afficher le bureau"), tr(L"Un trait au bout de la barre"));
        y = ligneBascule(x, y, l, L"dock.raccourci", tr(L"Raccourci Ctrl + Alt + Espace"), tr(L"Ouvre le lanceur d'applis depuis n'importe où"));
        y = section(x, y, l, tr(L"BULLES"));
        y = ligneBascule(x, y, l, L"dock.musique", tr(L"Musique"), tr(L"Titre, pochette et commandes, pour Spotify, YouTube et les autres"));
        y = ligneBascule(x, y, l, L"dock.musiqueBoutons", tr(L"Boutons de musique dans la barre"), tr(L"Précédent, lecture et suivant, à la place des petites barres animées"));
        y = ligneBascule(x, y, l, L"dock.discord", tr(L"Appel Discord"), tr(L"Une bulle verte avec la durée, quand Discord utilise votre micro"));
    } else if (page == 0) {
        struct { const wchar_t *cle, *t, *s; int p; } M[] = {
            {L"dock.actif", tr(L"Barre des tâches en verre"), tr(L"Vos applis, un lanceur, un centre de contrôle, la musique."), 6},
            {L"menus.actif", tr(L"Menus en verre"), tr(L"Le clic droit en verre liquide."), 1},
            {L"menus.classique", tr(L"Menu complet de Windows 11"), tr(L"Toutes les entrées du clic droit, sans « Afficher plus d'options »."), 1},
            {L"fenetres.verre", tr(L"Fenêtres en verre"), tr(L"L'Explorateur de fichiers en entier, transparent et flouté."), 2},
            {L"fenetres.coins", tr(L"Forme des coins"), tr(L"Arrondis, petits arrondis ou carrés."), 2},
            {L"fenetres.lisere", tr(L"Liseré des fenêtres"), tr(L"Un fin contour, dans la couleur de votre choix."), 2},
            {L"fenetres.matiere", tr(L"Barre de titre en verre"), tr(L"Verre dépoli ou Mica derrière la barre de titre."), 2},
            {L"fenetres.titre", tr(L"Barre de titre en couleur"), tr(L"Une couleur unie, texte adapté tout seul."), 2},
            {L"fenetres.sombre", tr(L"Barre de titre sombre"), tr(L"Même si Windows est en thème clair."), 2}};
        for (auto& m : M) {
            carte(x, y, l, S(61));
            texte(m.t, rect(x + S(18), y + S(9), l - S(220), S(23)), fGras, BLANC);
            texte(m.s, rect(x + S(18), y + S(32), l - S(220), S(19)), fPetit, GRIS);
            int p = m.p;
            g_contexte = m.t;
            bouton(rect(x + l - S(190), y + S(15), S(110), S(30)), tr(L"Personnaliser"), false, [p] { allerPage(p); });
            std::wstring c = m.cle;
            interrupteur(x + l - S(62), y + S(17), c, actif(m.cle), [c] { bascule(c); }, m.t);
            y += S(69);
        }
    } else if (page == 1) {
        int droite = S(300), g = l - droite - S(18), ap = x + g + S(18), y0 = y;
        y = ligneBascule(x, y, g, L"menus.actif", tr(L"Menus en verre"), tr(L"Allume ou éteint l'effet"));
        y = ligneBascule(x, y, g, L"menus.classique", tr(L"Menu complet de Windows 11"), tr(L"Indispensable au verre dans l'Explorateur"));
        y = ligneThemes(x, y, g);
        y = section(x, y, g, tr(L"VERRE"));
        y = ligneChoix(x, y, g, L"menus.style", tr(L"Style"), {{L"sombre", tr(L"Sombre")}, {L"clair", tr(L"Clair")}, {L"transparent", tr(L"Transparent")}, {L"auto", tr(L"Auto")}});
        y = ligneCouleur(x, y, g, L"menus.teinte", tr(L"Couleur du verre"), {L"auto", L"#1E0C30", L"#0B2A3A", L"#12301F", L"#3A1414", L"#F3E8D8"});
        y = ligneCurseur(x, y, g, L"menus.opacite", tr(L"Force de la teinte"), 100);
        y = ligneCurseur(x, y, g, L"menus.flou", tr(L"Flou"), 40);
        y = ligneCurseur(x, y, g, L"menus.saturation", tr(L"Éclat des couleurs derrière"), 100);
        y = ligneCurseur(x, y, g, L"menus.liquide", tr(L"Effet liquide des bords"), 100);
        y = ligneCurseur(x, y, g, L"menus.lisere", tr(L"Liseré lumineux"), 100);
        y = ligneCurseur(x, y, g, L"menus.arrondi", tr(L"Arrondi des coins"), 24);
        y = ligneCurseur(x, y, g, L"menus.grain", tr(L"Grain du verre"), 100);
        y = section(x, y, g, tr(L"SURVOL"));
        y = ligneChoix(x, y, g, L"menus.styleSurvol", tr(L"Style du survol"), {{L"plein", tr(L"Couleur")}, {L"verre", tr(L"Verre")}, {L"contour", tr(L"Contour")}});
        y = ligneCouleur(x, y, g, L"menus.couleur", tr(L"Couleur du survol"), {L"#3D86FF", L"#8B5CF6", L"#EC4899", L"#F97316", L"#22A35A", L"#64748B"});
        y = section(x, y, g, tr(L"MISE EN PAGE"));
        y = ligneChoix(x, y, g, L"menus.taille", tr(L"Hauteur des lignes"), {{L"compact", tr(L"Compacte")}, {L"normal", tr(L"Normale")}, {L"grand", tr(L"Grande")}});
        y = ligneCurseur(x, y, g, L"menus.texte", tr(L"Taille du texte"), 20, 10);
        y = ligneChoix(x, y, g, L"menus.police", tr(L"Police"), {{L"windows", tr(L"Windows")}, {L"Segoe UI Variable Text", tr(L"Variable")}, {L"Bahnschrift", tr(L"Bahn")}, {tr(L"Consolas"), tr(L"Consolas")}});
        y = ligneBascule(x, y, g, L"menus.gras", tr(L"Texte plus épais"), tr(L"Plus lisible sur un fond chargé"));
        y = ligneCurseur(x, y, g, L"menus.largeur", tr(L"Largeur minimale"), 400, 120);
        y = ligneCurseur(x, y, g, L"menus.marge", tr(L"Marge intérieure"), 14, 2);
        y = ligneBascule(x, y, g, L"menus.icones", tr(L"Icônes au trait"), tr(L"Pour Copier, Coller, Supprimer..."));
        y = ligneBascule(x, y, g, L"menus.sansRaccourcis", tr(L"Masquer les raccourcis"), tr(L"Cache Ctrl+C, Suppr, F2..."));
        y = ligneBascule(x, y, g, L"menus.sansTraits", tr(L"Masquer les séparateurs"), tr(L"Un menu plus épuré"));
        y = section(x, y, g, tr(L"TRI DES ENTRÉES"));
        y = ligneBascule(x, y, g, L"menus.molette", tr(L"Clic molette pour masquer"), tr(L"Sur une entrée du menu, pour ne plus la voir"));
        for (auto& t : decouperListe(lireValeur(L"menus.masquees"))) {
            carte(x, y, g, S(44));
            texte(t, rect(x + S(18), y, g - S(130), S(44)), fNormal, BLANC);
            std::wstring v = t;
            g_contexte = t;
            bouton(rect(x + g - S(100), y + S(7), S(86), S(30)), tr(L"Remettre"), false, [v] {
                std::wstring r;
                for (auto& k : decouperListe(lireValeur(L"menus.masquees"))) if (k != v) r += (r.empty() ? L"" : L"|") + k;
                regler(L"menus.masquees", r);
            });
            y += S(52);
        }
        y = section(x, y, g, tr(L"MOUVEMENT"));
        y = ligneBascule(x, y, g, L"menus.ombre", tr(L"Ombre"), tr(L"Détache le menu du fond"));
        y = ligneCurseur(x, y, g, L"menus.ombreForce", tr(L"Force de l'ombre"), 100);
        y = ligneChoix(x, y, g, L"menus.ouverture", tr(L"Ouverture"), {{L"glisse", tr(L"Glissement")}, {L"fondu", tr(L"Fondu")}});
        y = ligneBascule(x, y, g, L"menus.animation", tr(L"Animations"), tr(L"Ouverture et survol en douceur"));
        y = ligneCurseur(x, y, g, L"menus.vitesse", tr(L"Vitesse des animations"), 100, 1);
        y = ligneCurseur(x, y, g, L"menus.delai", tr(L"Délai des sous-menus"), 600, 0, L" ms");
        y = ligneBascule(x, y, g, L"menus.ctrl", tr(L"Secours : Ctrl + clic droit"), tr(L"Ouvre le menu normal de Windows"));
        int ya = y0 + defil;  // l'aperçu reste visible pendant le défilement
        apercu(ap, ya, droite, S(380));
        texte(actif(L"menus.actif") ? tr(L"Aperçu en direct") : tr(L"Aperçu (effet éteint pour l'instant)"), rect(ap, ya + S(386), droite, S(22)), fPetit, GRIS, DT_CENTER);
    } else if (page == 2) {
        y = ligneBascule(x, y, l, L"fenetres.verre", tr(L"Fenêtres en verre"), tr(L"L'Explorateur et les logiciels choisis laissent voir le fond, flouté"));
        y = ligneCurseur(x, y, l, L"fenetres.verreForce", tr(L"Transparence"), 60, 5, L" %");
        y = section(x, y, l, tr(L"CADRE"));
        y = ligneChoix(x, y, l, L"fenetres.coins", tr(L"Forme des coins"), {{L"0", tr(L"Éteint")}, {L"1", tr(L"Arrondis")}, {L"2", tr(L"Petits arrondis")}, {L"3", tr(L"Carrés")}});
        y = ligneBascule(x, y, l, L"fenetres.lisere", tr(L"Liseré des fenêtres"), tr(L"Un fin contour autour de chaque fenêtre"));
        y = ligneCouleur(x, y, l, L"fenetres.couleurLisere", tr(L"Couleur du liseré"), {L"#8A8F99", L"#FFFFFF", L"#3D86FF", L"#8B5CF6", L"#EC4899", L"#22A35A"});
        y = ligneChoix(x, y, l, L"fenetres.matiere", tr(L"Matière de la barre de titre"), {{L"aucune", tr(L"Éteint")}, {L"acrylique", tr(L"Verre dépoli")}, {L"mica", tr(L"Mica")}, {L"micaalt", tr(L"Mica renforcé")}});
        y = ligneBascule(x, y, l, L"fenetres.titre", tr(L"Barre de titre en couleur"), tr(L"Remplace la matière par une couleur unie"));
        y = ligneCouleur(x, y, l, L"fenetres.couleurTitre", tr(L"Couleur de la barre de titre"), {L"#1F2230", L"#0B2A3A", L"#2A1440", L"#3A1414", L"#12301F", L"#E9EDF3"});
        y = ligneBascule(x, y, l, L"fenetres.sombre", tr(L"Barre de titre sombre"), tr(L"Même si Windows est en thème clair"));
        y = section(x, y, l, tr(L"PORTÉE"));
        y = ligneBascule(x, y, l, L"fenetres.partout", tr(L"Toutes les fenêtres"), tr(L"Tous les logiciels, sans rien charger dans les programmes"));
        y = ligneBascule(x, y, l, L"fenetres.lisereActif", tr(L"Repérer la fenêtre active"), tr(L"Son liseré change de couleur. Demande « Toutes les fenêtres »"));
        y = ligneCouleur(x, y, l, L"fenetres.couleurActif", tr(L"Couleur de la fenêtre active"), {L"#3D86FF", L"#8B5CF6", L"#EC4899", L"#F97316", L"#22A35A", L"#FFFFFF"});
        y = section(x, y, l, tr(L"RACCOURCIS"));
        y = ligneBascule(x, y, l, L"fenetres.raccourcis", tr(L"Raccourcis de fenêtre"), tr(L"Ctrl + Alt + T : premier plan   ·   C : centrer   ·   Page haut / bas : opacité"));
        texte(tr(L"Ces effets demandent Windows 11. La matière demande la version 22H2 ou plus récente."), rect(x + S(4), y, l, S(26)), fPetit, GRIS);
        y += S(26);
    } else if (page == 3) {
        for (auto& c : cibles()) {
            carte(x, y, l, S(62));
            std::wstring portee = lireValeur(L"cible." + c.exe);
            bool on = allume(L"cible." + c.exe), ajoute = c.nom == c.exe;
            auto e = etats.find(c.exe);
            texte(c.nom, rect(x + S(18), y + S(10), l - S(190), S(22)), fGras, BLANC);
            texte(!on ? tr(L"Éteint") : e == etats.end() ? tr(L"Pas lancé") : e->second, rect(x + S(18), y + S(32), l - S(190), S(19)), fPetit, GRIS);
            std::wstring x2 = c.exe;
            if (on) {  // tout, menus seulement ou fenêtres seulement
                const Choix P[] = {{L"1", tr(L"Tout")}, {L"m", tr(L"Menus")}, {L"f", tr(L"Fenêtres")}};
                int bx = x + l - S(ajoute ? 366 : 282);
                rond((float)bx, y + 16 * E, 204 * E, 30 * E, 9 * E, RGB(0, 0, 0), .28f);
                for (int k = 0; k < 3; k++) {
                    RECT r = rect(bx + S(68.f * k), y + S(16), S(68), S(30));
                    bool ch = portee == P[k].v;
                    if (ch || sur(r)) rond(r.left + 2 * E, r.top + 2 * E, 64 * E, 26 * E, 7 * E, ch ? BLEU : BLANC, ch ? 1.f : .1f);
                    texte(P[k].t, r, fPetit, ch ? BLANC : GRIS, DT_CENTER);
                    std::wstring pv = P[k].v;
                    decrire(c.nom + L" : " + P[k].t, ROLE_SYSTEM_RADIOBUTTON, ch ? STATE_SYSTEM_CHECKED : 0);
                    zone(r, [x2, pv] { regler(L"cible." + x2, pv); surveiller(); });
                }
            }
            g_contexte = c.nom;
            if (!ajoute) g_contexte.clear();
            if (ajoute) bouton(rect(x + l - S(152), y + S(16), S(76), S(30)), tr(L"Retirer"), false, [x2] { retirerProgramme(x2); });
            interrupteur(x + l - S(62), y + S(18), L"cible." + c.exe, on, [x2] { bascule(L"cible." + x2); }, c.nom);
            y += S(70);
        }
        bouton(rect(x, y + S(4), S(210), S(38)), tr(L"Choisir un fichier..."), true, ajouterProgramme);
        texte(tr(L"Les jeux en ligne sont refusés, à cause des anti-triches."), rect(x + S(226), y + S(4), l - S(226), S(38)), fPetit, GRIS);
        y += S(52);
        auto o = ouverts();
        if (!o.empty()) y = section(x, y, l, tr(L"OUVERTS EN CE MOMENT"));
        for (auto& p : o) {
            carte(x, y, l, S(48));
            texte(nomFichier(p), rect(x + S(18), y, l - S(150), S(48)), fNormal, BLANC);
            std::wstring v = p;
            g_contexte = nomFichier(p);
            bouton(rect(x + l - S(110), y + S(9), S(94), S(30)), tr(L"Ajouter"), false, [v] { ajouterChemin(v); });
            y += S(56);
        }
    } else if (page == 4) {
        // relevé toutes les 2 s au plus, seulement quand cette page est affichée
        static ULONGLONG quand;
        static double moi, expl;
        if (GetTickCount64() - quand > 2000) { quand = GetTickCount64(); moi = memoire(GetCurrentProcessId()); expl = memoire(pidExplorateur()); }
        int w = (l - S(12)) / 2;
        struct { const wchar_t* t; double v; const wchar_t* s; } C[] = {{L"WinShift", moi, tr(L"fenêtre ouverte ; moins une fois fermée")}, {tr(L"Explorateur Windows"), expl, tr(L"bureau, barre des tâches et dossiers")}};
        for (int i = 0; i < 2; i++) {
            int cx = x + i * (w + S(12));
            carte(cx, y, w, S(112));
            texte(C[i].t, rect(cx + S(18), y + S(12), w - S(36), S(22)), fPetit, GRIS);
            texte(enMo(C[i].v), rect(cx + S(18), y + S(34), w - S(36), S(40)), fTitre, BLANC);
            texte(C[i].s, rect(cx + S(18), y + S(78), w - S(36), S(20)), fPetit, GRIS);
        }
        y += S(122);
        MEMORYSTATUSEX ms{};
        ms.dwLength = sizeof ms;
        GlobalMemoryStatusEx(&ms);
        double go = 1073741824., tot = ms.ullTotalPhys / go, pris = tot - ms.ullAvailPhys / go;
        carte(x, y, l, S(74));
        wchar_t tm[64];
        wsprintfW(tm, tr(L"%d,%d Go sur %d Go"), (int)pris, (int)(pris * 10) % 10, (int)(tot + .5));
        texte(tr(L"Mémoire du PC"), rect(x + S(18), y + S(9), l - S(36), S(24)), fGras, BLANC);
        texte(tm, rect(x + S(18), y + S(9), l - S(36), S(24)), fNormal, GRIS, DT_RIGHT);
        rond((float)x + 18 * E, y + 44 * E, l - 36 * E, 12 * E, 6 * E, BLANC, .14f);
        rond((float)x + 18 * E, y + 44 * E, std::max(12 * E, (l - 36 * E) * ms.dwMemoryLoad / 100.f), 12 * E, 6 * E, ms.dwMemoryLoad > 85 ? RGB(240, 100, 80) : BLEU, 1);
        y += S(84);
        y = section(x, y, l, tr(L"LES PLUS GOURMANDS"));
        auto& g = gourmands();
        for (auto& p : g) {
            carte(x, y, l, S(46));
            float part = (float)(p.mo / std::max(1., g[0].mo));
            rond((float)x, (float)y, std::max(28 * E, l * part), 46 * E, 14 * E, BLEU, .16f);
            texte(p.nom + (p.n > 1 ? L"  ×" + std::to_wstring(p.n) : L""), rect(x + S(18), y, l - S(250), S(46)), fNormal, BLANC);
            texte(enMo(p.mo), rect(x + l - S(240), y, S(120), S(46)), fNormal, GRIS, DT_RIGHT);
            std::wstring n = p.exe;
            g_contexte = p.nom;
            if (!p.fermable) g_contexte.clear();
            if (p.fermable) bouton(rect(x + l - S(100), y + S(8), S(84), S(30)), tr(L"Fermer"), false, [n] { fermerLogiciel(n); });
            y += S(54);
        }
        y = section(x, y, l, tr(L"ÉCONOMIES"));
        y = ligneBascule(x, y, l, L"options.ecoBatterie", tr(L"Économie sur batterie"), tr(L"Sans animation, zoom ni fond en direct quand le PC est débranché"));
        y = ligneBascule(x, y, l, L"options.pauseJeu", tr(L"Pause en plein écran"), tr(L"Débranche tous les effets pendant un jeu ou une vidéo en plein écran"));
        y = ligneBouton(x, y, l, tr(L"Tout au plus léger"), tr(L"Thème Léger, sans ombre, animation, zoom ni aperçus"), tr(L"Appliquer"), [] {
            appliquerTheme(kThemes[4]);
            for (auto k : {L"menus.ombre", L"menus.animation", L"menus.icones", L"dock.zoom", L"dock.direct", L"dock.rebond", L"dock.apercus"}) regler(k, L"0");
        });
        y = ligneBouton(x, y, l, tr(L"Redémarrer l'Explorateur"), g_relance ? tr(L"Redémarrage en cours...") : tr(L"Utile s'il a gonflé ou s'il rame. Inutile à faire tous les jours."), tr(L"Redémarrer"), demanderRelance);
        RECT r = rect(x + S(4), y + S(4), l - S(8), S(66));
        texte(tr(L"Fermer l'Explorateur pour gagner de la RAM n'apporte presque rien : vous perdez le bureau et la barre des tâches, et Windows libère déjà cette mémoire quand un logiciel en a besoin."), r, fPetit, GRIS, DT_WORDBREAK);
        y += S(70);
    } else {
        static std::wstring avant = lireValeur(L"options.langue");
        y = ligneChoix(x, y, l, L"options.langue", tr(L"Langue"), {{L"", tr(L"Auto")}, {L"fr", tr(L"Français")}, {L"en", tr(L"English")}});
        if (lireValeur(L"options.langue") != avant) {
            avant = lireValeur(L"options.langue");
            choisirLangue(avant);
            if (g_menuApercu) { DestroyMenu(g_menuApercu); g_menuApercu = nullptr; }
            etats.clear();
            redessiner();
        }
        carte(x, y, l, S(62));
        texte(tr(L"Lancer avec Windows"), rect(x + S(18), y + S(10), l - S(90), S(22)), fGras, BLANC);
        texte(tr(L"Discrètement, près de l'horloge"), rect(x + S(18), y + S(32), l - S(90), S(19)), fPetit, GRIS);
        interrupteur(x + l - S(62), y + S(18), L"demarrage", auDemarrage(), basculeDemarrage, tr(L"Lancer avec Windows"));
        y += S(70);
        carte(x, y, l, S(62));
        texte(tr(L"Raccourci Ctrl + Alt + V"), rect(x + S(18), y + S(10), l - S(90), S(22)), fGras, BLANC);
        texte(tr(L"Met les effets en pause, ou les reprend, depuis n'importe où"), rect(x + S(18), y + S(32), l - S(90), S(19)), fPetit, GRIS);
        interrupteur(x + l - S(62), y + S(18), L"options.raccourci", actif(L"options.raccourci"), [] { bascule(L"options.raccourci"); majRaccourci(); }, tr(L"Raccourci Ctrl + Alt + V"));
        y += S(70);
        y = ligneBouton(x, y, l, tr(L"Enregistrer mon style"), tr(L"Un petit fichier .winshift à garder ou à partager"), tr(L"Enregistrer..."), exporter);
        y = ligneBouton(x, y, l, tr(L"Charger un style"), tr(L"Remplace vos réglages actuels par ceux du fichier"), tr(L"Charger..."), importer);
        y = ligneBouton(x, y, l, tr(L"Copier un diagnostic"), tr(L"Version de Windows, effets allumés et programmes, pour signaler un problème"), tr(L"Copier"), copierDiagnostic);
        y = ligneBouton(x, y, l, tr(L"Page du projet"), tr(L"Nouvelles versions et code source, dans votre navigateur"), tr(L"Ouvrir"), [] { lancer(DEPOT); });
        y = ligneBouton(x, y, l, tr(L"Remettre à zéro"), tr(L"Éteint tous les effets et efface vos personnalisations"), tr(L"Remettre à zéro"), [] {
            if (MessageBoxW(W, tr(L"Éteindre tous les effets et effacer vos personnalisations ?"), L"WinShift", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
            for (auto& d : kDefauts) ecrireValeur(d.nom, d.valeur);
            toutChanger();
            redessiner();
        });
        y = ligneBouton(x, y, l, tr(L"Quitter WinShift"), tr(L"Windows retrouve aussitôt son apparence normale"), tr(L"Quitter"), [] { DestroyWindow(W); });
        texte(L"WinShift " VERSION, rect(x + S(4), y, l, S(26)), fPetit, GRIS);
        y += S(26);
    }
    return y;
}
static std::wstring cleZone(const Zone& z) { return std::to_wstring(z.groupe) + z.nom; }
static std::vector<int> ordreClavier() {
    std::vector<int> r;
    for (int g = 0; g < 3; g++) for (size_t i = 0; i < zones.size(); i++) if (zones[i].groupe == g && !zones[i].nom.empty()) r.push_back((int)i);
    return r;
}
static bool clavier(WPARAM w) {  // vrai si la touche a servi à la navigation
    bool maj = GetKeyState(VK_SHIFT) < 0, ctrl = GetKeyState(VK_CONTROL) < 0;
    auto o = ordreClavier();
    int k = -1;
    for (size_t i = 0; i < o.size(); i++) if (cleZone(zones[o[i]]) == g_focus) k = (int)i;
    if (w == VK_TAB && ctrl) {
        static const int P[] = {0, 6, 1, 2, 3, 4, 5};
        int i = (int)(std::find(P, P + 7, page) - P);
        allerPage(P[(i + (maj ? 6 : 1)) % 7]);
        g_focus.clear();
    } else if (w == VK_TAB && !o.empty()) {
        int n = (int)o.size();
        k = k < 0 ? (maj ? n - 1 : 0) : (k + (maj ? n - 1 : 1)) % n;
        g_focus = cleZone(zones[o[k]]);
        g_defilerFocus = true;
        NotifyWinEvent(EVENT_OBJECT_FOCUS, W, OBJID_CLIENT, o[k] + 1);
    } else if (w == VK_ESCAPE && k >= 0) g_focus.clear();
    else if (k >= 0 && (w == VK_SPACE || w == VK_RETURN) && zones[o[k]].clic) {
        auto f = zones[o[k]].clic;
        int id = o[k] + 1;
        f();
        NotifyWinEvent(EVENT_OBJECT_STATECHANGE, W, OBJID_CLIENT, id);
    } else if (k >= 0 && (w == VK_LEFT || w == VK_RIGHT) && zones[o[k]].pas) {
        auto f = zones[o[k]].pas;
        int id = o[k] + 1;
        f(w == VK_RIGHT ? 1 : -1);
        NotifyWinEvent(EVENT_OBJECT_VALUECHANGE, W, OBJID_CLIENT, id);
    } else return false;
    redessiner();
    return true;
}
static std::vector<ElementAcces> accesAppli() {
    std::vector<ElementAcces> r;
    POINT o{};
    ClientToScreen(W, &o);
    for (auto& z : zones) {
        ElementAcces e;
        e.nom = z.nom; e.valeur = z.valeur; e.role = z.role; e.etat = z.etat; e.ecran = z.r; e.agir = z.clic;
        if (z.r.bottom <= z.r.top) e.etat |= STATE_SYSTEM_OFFSCREEN;
        if (cleZone(z) == g_focus) e.etat |= STATE_SYSTEM_FOCUSED;
        OffsetRect(&e.ecran, o.x, o.y);
        r.push_back(e);
    }
    return r;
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
    g_groupe = 2;
    int fin = contenu(x, haut - defil, larg);
    hauteurPage = fin + defil + S(16);
    // l'en-tête recouvre ce qui défile
    for (int y = 0; y < std::min(haut - S(6), h); y++) std::copy(&fondFenetre.p[(size_t)y * l], &fondFenetre.p[(size_t)y * l] + l, T->bits + (size_t)y * l);
    for (auto& z : zones) z.r.top = std::max(z.r.top, (LONG)(haut - S(6)));
    if (hauteurPage > h) {
        float v = (float)(h - haut), t = v * v / (hauteurPage - haut), p = (v - t) * defil / std::max(1, hauteurPage - h);
        rond(l - 12 * E, haut + p, 5 * E, t, 3 * E, BLANC, .25f);
    }
    const wchar_t* N[] = {tr(L"Accueil"), tr(L"Menus"), tr(L"Fenêtres"), tr(L"Programmes"), tr(L"Performances"), tr(L"Options"), tr(L"Barre des tâches")};
    static const int ORDRE[] = {0, 6, 1, 2, 3, 4, 5};
    int n = nbActifs();
    std::wstring sous[] = {n ? std::to_wstring(n) + (n > 1 ? tr(L" effets allumés") : tr(L" effet allumé")) : tr(L"Tout est éteint. Allumez ce que vous voulez."), tr(L"Personnalisez le clic droit."), tr(L"Verre, barres de titre et contours."), tr(L"Où les effets s'appliquent."), tr(L"Mémoire et mode jeu."), tr(L"Démarrage, partage et remise à zéro."), tr(L"Remplace celle de Windows, ou s'ajoute à elle.")};
    if (enPause()) sous[0] = g_pauseJeu ? tr(L"En pause : une appli est en plein écran.") : tr(L"En pause : Ctrl + Alt + V pour reprendre.");
    bool couper = page == 0 && n;
    g_groupe = 1;
    texte(page ? N[page] : tr(L"Vos effets"), rect(x, S(24), larg - (couper ? S(150) : 0), S(38)), fTitre, BLANC);
    texte(alerte.empty() ? sous[page] : alerte, rect(x, S(62), larg - (couper ? S(150) : 0), S(24)), fNormal, alerte.empty() ? GRIS : RGB(255, 180, 120));
    if (couper) bouton(rect(x + larg - S(130), S(34), S(130), S(36)), tr(L"Tout couper"), false, [] { alerte.clear(); toutCouper(); });
    g_groupe = 0;
    rond(10 * E, 10 * E, g - 10 * E, h - 20 * E, 18 * E, BLANC, .06f, .12f);
    texte(L"WinShift", rect(S(30), S(26), g - S(40), S(34)), fGros, BLANC);
    for (int k = 0; k < 7; k++) {
        int i = ORDRE[k];
        RECT r = rect(S(22), S(82 + k * 44), g - S(34), S(38));
        if (i == page || sur(r)) rond((float)r.left, (float)r.top, (float)(r.right - r.left), 38 * E, 11 * E, i == page ? BLEU : BLANC, i == page ? .95f : .08f, i == page ? .2f : 0);
        texte(N[i], rect(r.left + S(14), r.top, S(150), S(38)), i == page ? fGras : fNormal, i == page ? BLANC : GRIS);
        decrire(N[i], ROLE_SYSTEM_PAGETAB, i == page ? STATE_SYSTEM_SELECTED : 0);
        zone(r, [i] { allerPage(i); });
    }
    if (!g_focus.empty()) for (size_t i = 0; i < zones.size(); i++) {
        Zone& z = zones[i];
        if (cleZone(z) != g_focus) continue;
        if (g_defilerFocus && z.groupe == 2) {  // amène la commande choisie dans la partie visible
            g_defilerFocus = false;
            int d = z.r0.top < haut + S(20) ? z.r0.top - haut - S(20) : z.r0.bottom > h - S(30) ? z.r0.bottom - h + S(30) : 0, n2 = std::clamp(defil + d, 0, std::max(0, hauteurPage - h));
            if (n2 != defil) { defil = n2; redessiner(); }
        }
        if (z.r.bottom > z.r.top) for (int k = 0; k < 2; k++) rond(z.r.left - (2.f + k) * E, z.r.top - (2.f + k) * E, z.r.right - z.r.left + (4 + 2 * k) * E, z.r.bottom - z.r.top + (4 + 2 * k) * E, 11 * E, BLANC, 0, 1);
        break;
    }
    BitBlt(ecran, 0, 0, l, h, T->dc, 0, 0, SRCCOPY);
    tempsPasse = 0;
    if (animEnCours) demanderImages();
}

static void defiler(int d) {
    RECT c;
    GetClientRect(W, &c);
    if ((int)std::lround(g_glisse.x) != defil) { g_glisse.poser((float)defil); butDefil = (float)defil; }  // la page a changé entre-temps
    butDefil = std::clamp(butDefil + d, 0.f, (float)std::max(0, hauteurPage - (int)c.bottom));
    demanderImages();
}
static bool image(float dt) {  // réponse à WM_IMAGE pour la fenêtre de réglages
    if (!IsWindowVisible(W) || IsIconic(W)) return false;
    bool bouge = false;
    if ((int)std::lround(g_glisse.x) != defil) { g_glisse.poser((float)defil); butDefil = (float)defil; }
    if (g_glisse.avancer(butDefil, dt, 24, .3f)) { bouge = true; defil = (int)std::lround(g_glisse.x); }
    if (!bouge && !animEnCours) return false;
    tempsPasse = dt;
    redessiner();
    UpdateWindow(W);
    return bouge || animEnCours;
}

// ----------------------------------------------------------------- Fenêtre
static void polices() {
    for (HFONT* f : {&fTitre, &fGros, &fNormal, &fGras, &fPetit}) jeterPolice(*f);
    auto c = [](float t, int p) { return CreateFontW(-S(t), 0, 0, 0, p, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI"); };
    fTitre = c(27, 600); fGros = c(20, 600); fNormal = c(14.5f, 400); fGras = c(14.5f, 600); fPetit = c(12.5f, 400);
}
static void icone() {
    nid.cbSize = sizeof nid; nid.hWnd = W; nid.uID = 1; nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP; nid.uCallbackMessage = WM_BARRE;
    nid.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    lstrcpyW(nid.szTip, L"WinShift");
    Shell_NotifyIconW(NIM_ADD, &nid);
}
static void adapterMinuteur() {
    // Surveillance rapide fenêtre ouverte, lente ensuite, arrêtée s'il n'y a rien à surveiller
    static UINT avant = 0;
    UINT t = IsWindowVisible(W) ? 1500 : besoinMoteur() || !suivis.empty() || allume(L"fenetres.verre") || actif(L"options.pauseJeu") || actif(L"options.ecoBatterie") ? 4000 : 0;
    if (t == avant) return;
    avant = t;
    if (t) SetTimer(W, 1, t, nullptr); else KillTimer(W, 1);
}
static void montrer() { ShowWindow(W, IsIconic(W) ? SW_RESTORE : SW_SHOW); SetForegroundWindow(W); surveiller(); }
static LRESULT CALLBACK procAppli(HWND h, UINT m, WPARAM w, LPARAM l) {
    static UINT msgCoquille = RegisterWindowMessageW(L"SHELLHOOK");
    if (m == msgBarre && m) { icone(); if (barre::g_enMarche && GetTickCount64() - barre::g_annonce > 5000) { barre::arreter(); barre::reglage(L"dock.actif", h); } return 0; }
    if (m == msgCoquille && m) { if (w == 1) vitreNeuve(); barre::coquille(w, l); return 0; }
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
            g_focus.clear();
            cur = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            for (size_t i = zones.size(); i-- > 0;) if (sur(zones[i].r) && zones[i].glisse) { enGlisse = zones[i].glisse; SetCapture(h); enGlisse(cur.x); break; }
            return 0;
        case WM_CAPTURECHANGED: enGlisse = nullptr; return 0;
        case WM_LBUTTONUP:
            cur = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            if (enGlisse) { ReleaseCapture(); return 0; }
            for (size_t i = zones.size(); i-- > 0;) if (sur(zones[i].r)) { auto f = zones[i].clic; if (f) f(); break; }
            return 0;
        case WM_GETOBJECT: { LRESULT r; if (repondreAcces(h, w, l, tr(L"Réglages WinShift"), accesAppli, r)) return r; break; }
        case WM_MOUSEWHEEL: case WM_KEYDOWN: {
            if (m == WM_KEYDOWN && clavier(w)) return 0;
            int d = m == WM_MOUSEWHEEL ? -GET_WHEEL_DELTA_WPARAM(w) * S(80) / 120 : w == VK_DOWN ? S(60) : w == VK_UP ? -S(60) : w == VK_NEXT ? S(400) : w == VK_PRIOR ? -S(400) : 0;
            if (d) defiler(d);
            return 0;
        }
        case WM_SIZE:
            if (w == SIZE_MINIMIZED) { liberer(); return 0; }
            defil = 0; redessiner(); return 0;
        case WM_GETMINMAXINFO: ((MINMAXINFO*)l)->ptMinTrackSize = {S(900), S(560)}; return 0;
        case WM_DPICHANGED: { E = LOWORD(w) / 96.f; polices(); RECT* r = (RECT*)l; SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER); return 0; }
        case WM_TIMER:
            if (w == 3) { KillTimer(h, 3); barre::maj(); return 0; }
            if (w == 4) { barre::seconde(); return 0; }
            if (w == 7) { KillTimer(h, 7); if (barre::g_enMarche) { if (barre::g_iconesPlace) barre::toutPlacer(); else barre::toutAfficher(); barre::g_iconesPlace = false; if (barre::voletOuvert() == 3) barre::afficherVolet(); } return 0; }
            if (w == 5) { KillTimer(h, 5); if (barre::g_enMarche) barre::recreer(); return 0; }
            if (w == 6) { KillTimer(h, 6); if (barre::g_enMarche) barre::toutPlacer(true); return 0; }
            if (w == 1) { surveiller(); if (page == 4 && IsWindowVisible(h)) redessiner(); }
            return 0;
        case WM_IMAGE: { float dt = tempsImage(); bool b = barre::image(dt), a = image(dt); finImage(a || b); return 0; }
        case WM_RETOUR: executerRetour(l); return 0;
        case WM_MUSIQUE: if (barre::g_enMarche) { barre::toutPlacer(); barre::afficherVolet(); } return 0;
        case WM_LUMIERE: barre::afficherVolet(); return 0;
        case WM_DISPLAYCHANGE: SetTimer(h, 5, 600, nullptr); return 0;
        case WM_SETTINGCHANGE: if (w == SPI_SETDESKWALLPAPER || (l && !lstrcmpW((LPCWSTR)l, L"ImmersiveColorSet"))) SetTimer(h, 6, 700, nullptr); return 0;
        case WM_HOTKEY: if (w == 20) { barre::lanceurClavier(); return 0; }
            if (w >= 10) { raccourciFenetre((int)w - 10); return 0; }
            g_pauseManuelle = !g_pauseManuelle; majPause(); return 0;
        case WM_MONTRER: montrer(); return 0;
        case WM_BARRE:
            if (l == WM_LBUTTONUP || l == NIN_BALLOONUSERCLICK) montrer();
            if (l == WM_RBUTTONUP) {
                HMENU u = CreatePopupMenu();
                AppendMenuW(u, 0, 1, tr(L"Ouvrir"));
                AppendMenuW(u, g_pauseManuelle ? MF_CHECKED : 0, 4, tr(L"En pause"));
                AppendMenuW(u, nbActifs() ? 0 : MF_GRAYED, 2, tr(L"Tout couper"));
                AppendMenuW(u, MF_SEPARATOR, 0, nullptr);
                AppendMenuW(u, 0, 3, tr(L"Quitter"));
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
            liberer();
            adapterMinuteur();
            static bool dit;
            if (!dit) { dit = true; notifier(tr(L"WinShift reste actif"), tr(L"Clic droit sur l'icône près de l'horloge pour quitter.")); }
            return 0;
        }
        case WM_ENDSESSION: if (w) { majVitres(true); barre::arreter(); ecrireValeur(L"appli.pid", L"0"); } return 0;
        case WM_DESTROY: {
            majVitres(true);
            barre::arreter();
            remettreFenetres();
            Reglages r = reglages();
            r.fenetres = false;
            if (g_evA) EnumWindows([](HWND f, LPARAM p) -> BOOL { styler(f, *(const Reglages*)p); return TRUE; }, (LPARAM)&r);
            ecrireValeur(L"appli.pid", L"0");  // les logiciels reviennent à la normale
            for (auto& s : suivis) if (s.second.crochet) UnhookWindowsHookEx(s.second.crochet);
            Shell_NotifyIconW(NIM_DELETE, &nid);
            PostQuitMessage(0);
            return 0;
        }
    }
    return DefWindowProcW(h, m, w, l);
}

static void reprendreAnciens() {  // réglages de la 1.x, quand le projet s'appelait Verre liquide
    HKEY a, n;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kCle, 0, KEY_READ, &n) == ERROR_SUCCESS) { RegCloseKey(n); return; }
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\VerreLiquide", 0, KEY_READ, &a) != ERROR_SUCCESS) return;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kCle, 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &n, nullptr) == ERROR_SUCCESS) { RegCopyTreeW(a, nullptr, n); RegCloseKey(n); }
    RegCloseKey(a);
    RegDeleteKeyValueW(HKEY_CURRENT_USER, kRun, L"VerreLiquide");
}

int WINAPI wWinMain(HINSTANCE i, HINSTANCE, PWSTR, int) {
    inst = i;
    choisirLangue(lireRegistre(L"options.langue"));
    if (FindWindowW(L"VerreLiquideAppli", nullptr)) { MessageBoxW(nullptr, tr(L"L'ancienne version, Verre liquide, est encore ouverte.\nQuittez-la et redémarrez le PC avant de lancer WinShift."), L"WinShift", MB_ICONWARNING); return 0; }
    OleInitialize(nullptr);
    reprendreAnciens();
    bool discret = wcsstr(GetCommandLineW(), L"--discret") != nullptr;
    CreateMutexW(nullptr, FALSE, L"Local\\WinShift_unique");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND h = FindWindowW(L"WinShiftAppli", nullptr)) { DWORD p; GetWindowThreadProcessId(h, &p); AllowSetForegroundWindow(p); PostMessageW(h, WM_MONTRER, 0, 0); }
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
    c.cbSize = sizeof c; c.lpfnWndProc = procAppli; c.hInstance = i; c.lpszClassName = L"WinShiftAppli"; c.hIcon = c.hIconSm = LoadIconW(i, MAKEINTRESOURCEW(1));
    RegisterClassExW(&c);
    W = CreateWindowExW(0, L"WinShiftAppli", L"WinShift", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, S(1040), S(720), nullptr, nullptr, i, nullptr);
    g_cadenceVers = W;
    BOOL sombre = TRUE;
    DwmSetWindowAttribute(W, 20, &sombre, sizeof sombre);
    icone();
    if (!discret) montrer();
    majRaccourci();
    barre::ouvrirReglages = [] { page = 6; defil = 0; montrer(); };
    if (lireValeur(L"dock.etatWindows") != L"-" && !allume(L"dock.actif") && !lireValeur(L"dock.etatWindows").empty()) barre::barreWindows(true);
    if (lireRegistre(L"appli.version") != VERSION) {  // première ouverture après une mise à jour
        bool ancienne = !lireRegistre(L"appli.pid").empty() && lireRegistre(L"appli.version").empty() && !lireRegistre(L"dock.epingles").empty();
        ecrireValeur(L"appli.version", VERSION);
        if (ancienne) verreLiquide(L"dock.");  // la barre a changé de verre : on repart de sa nouvelle apparence
        if (allume(L"menus.actif")) menuComplet();
    }
    toutChanger();
    surveiller();
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    return 0;
}
