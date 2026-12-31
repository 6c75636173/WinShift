// Effets de WinShift : menus et fenêtres. Inclus par moteur.cpp (dans les logiciels visés) et par appli.cpp (aperçu).
// Le passage par IUnknown_QueryService pour écarter le nouveau menu de Windows 11
// vient du mod « Classic context menu on Windows 11 » de m417z, et l'astuce
// SPI_GETSCREENREADER du mod « Disable Immersive Context Menus ». Merci à eux.

#include "config.hpp"

#include <windows.h>
#include <dwmapi.h>
#include <shellscalingapi.h>
#include <windowsx.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <emmintrin.h>
#include <string>
#include <vector>

// ---------------------------------------------------------------- Réglages

enum class Style { Sombre, Clair, Transparent };

struct Reglages {
    bool menus, classique, icones, ombre, animation, ctrl, sansRaccourcis, sansTraits, gras, molette;
    std::wstring police, ouverture;
    std::vector<std::wstring> masquees;
    int grain, ombreForce, largeur;
    std::wstring style, styleSurvol;
    int opacite, flou, liquide, arrondi, ligne, lisereMenu, saturation, texte, marge, delai, vitesse;
    COLORREF survol, teinte;
    bool teintePerso;
    bool fenetres, lisere, sombre, titre;
    COLORREF couleurLisere, couleurTitre;
    int coins, matiere;
};

static Reglages g_reg;
static SRWLOCK g_verrou = SRWLOCK_INIT;
static std::atomic<bool> g_menus{false}, g_classique{false}, g_ctrl{false}, g_arret{false};
static std::atomic<int> g_sessions{0};
static bool g_explorateur = false;

static Reglages reglages() {
    AcquireSRWLockShared(&g_verrou);
    Reglages r = g_reg;
    ReleaseSRWLockShared(&g_verrou);
    return r;
}

static std::wstring texteReglage(PCWSTR nom) {
    PCWSTR p = Wh_GetStringSetting(nom);
    std::wstring s = p ? p : L"";
    Wh_FreeStringSetting(p);
    return s;
}

static COLORREF lireCouleur(const std::wstring& s, COLORREF defaut) {
    size_t i = !s.empty() && s[0] == L'#' ? 1 : 0;
    if (s.size() - i != 6 || s.find_first_not_of(L"0123456789abcdefABCDEF", i) != std::wstring::npos) return defaut;
    unsigned long v = wcstoul(s.c_str() + i, nullptr, 16);
    return RGB((v >> 16) & 255, (v >> 8) & 255, v & 255);
}

static std::vector<std::wstring> decouperListe(const std::wstring& s) {
    std::vector<std::wstring> r;
    for (size_t i = 0, j; i < s.size(); i = j + 1) {
        j = std::min(s.find(L'|', i), s.size());
        if (j > i) r.push_back(s.substr(i, j - i));
    }
    return r;
}

static COLORREF accentWindows() {
    DWORD c = 0, t = sizeof c;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\DWM", L"AccentColor", RRF_RT_REG_DWORD, nullptr, &c, &t) == ERROR_SUCCESS)
        return c & 0xFFFFFF;
    return RGB(61, 134, 255);
}

static void chargerReglages() {
    Reglages r{};
    r.menus = Wh_GetIntSetting(L"menus.actif") != 0;
    r.classique = Wh_GetIntSetting(L"menus.classique") != 0;
    r.icones = Wh_GetIntSetting(L"menus.icones") != 0;
    r.ombre = Wh_GetIntSetting(L"menus.ombre") != 0;
    r.animation = Wh_GetIntSetting(L"menus.animation") != 0;
    r.ctrl = Wh_GetIntSetting(L"menus.ctrl") != 0;
    r.style = texteReglage(L"menus.style");
    r.opacite = std::clamp(Wh_GetIntSetting(L"menus.opacite"), 0, 100);
    r.flou = std::clamp(Wh_GetIntSetting(L"menus.flou"), 0, 40);
    r.liquide = std::clamp(Wh_GetIntSetting(L"menus.liquide"), 0, 100);
    r.arrondi = std::clamp(Wh_GetIntSetting(L"menus.arrondi"), 0, 24);
    std::wstring t = texteReglage(L"menus.taille");
    auto borne = [](PCWSTR n, int a, int b) { return std::clamp(Wh_GetIntSetting(n), a, b); };
    r.texte = borne(L"menus.texte", 10, 20);
    r.ligne = std::max(t == L"compact" ? 26 : t == L"grand" ? 38 : 31, r.texte + 12);
    r.lisereMenu = borne(L"menus.lisere", 0, 100);
    r.saturation = borne(L"menus.saturation", 0, 100);
    r.marge = borne(L"menus.marge", 2, 14);
    r.delai = borne(L"menus.delai", 0, 600);
    r.vitesse = borne(L"menus.vitesse", 1, 100);
    r.sansRaccourcis = Wh_GetIntSetting(L"menus.sansRaccourcis") != 0;
    r.sansTraits = Wh_GetIntSetting(L"menus.sansTraits") != 0;
    r.styleSurvol = texteReglage(L"menus.styleSurvol");
    r.gras = Wh_GetIntSetting(L"menus.gras") != 0;
    r.molette = Wh_GetIntSetting(L"menus.molette") != 0;
    r.police = texteReglage(L"menus.police");
    r.ouverture = texteReglage(L"menus.ouverture");
    r.grain = borne(L"menus.grain", 0, 100);
    r.ombreForce = borne(L"menus.ombreForce", 0, 100);
    r.largeur = borne(L"menus.largeur", 120, 400);
    r.masquees = decouperListe(texteReglage(L"menus.masquees"));
    if (lireValeur(L"appli.eco") == L"1") { r.animation = r.ombre = false; r.grain = 0; r.flou = std::min(r.flou, 6); }  // sur batterie
    t = texteReglage(L"menus.teinte");
    r.teintePerso = lireCouleur(t, 0) == lireCouleur(t, 1);  // vrai seulement si le code couleur est valide
    r.teinte = lireCouleur(t, 0);
    r.survol = lireCouleur(texteReglage(L"menus.couleur"), accentWindows());
    r.fenetres = Wh_GetIntSetting(L"fenetres.actif") != 0;
    r.coins = borne(L"fenetres.coins", 0, 3);
    r.titre = Wh_GetIntSetting(L"fenetres.titre") != 0;
    r.couleurTitre = lireCouleur(texteReglage(L"fenetres.couleurTitre"), RGB(31, 34, 48));
    r.lisere = Wh_GetIntSetting(L"fenetres.lisere") != 0;
    r.sombre = Wh_GetIntSetting(L"fenetres.sombre") != 0;
    r.couleurLisere = lireCouleur(texteReglage(L"fenetres.couleurLisere"), RGB(138, 143, 153));
    t = texteReglage(L"fenetres.matiere");
    r.matiere = t == L"acrylique" ? 3 : t == L"mica" ? 2 : t == L"micaalt" ? 4 : 0;
    AcquireSRWLockExclusive(&g_verrou);
    g_reg = r;
    ReleaseSRWLockExclusive(&g_verrou);
    g_menus = r.menus;
    g_classique = r.classique;
    g_ctrl = r.ctrl;
}

// ------------------------------------------------------- Dessin (pixels BGRA)

struct Image {
    int l = 0, h = 0;
    std::vector<uint32_t> p;
    void taille(int a, int b) { l = a; h = b; p.assign((size_t)a * b, 0); }
    uint32_t& en(int x, int y) { return p[(size_t)y * l + x]; }
    uint32_t lire(int x, int y) const { return p[(size_t)std::clamp(y, 0, h - 1) * l + std::clamp(x, 0, l - 1)]; }
};

struct Dib {  // image GDI 32 bits
    HDC dc = nullptr;
    HBITMAP bmp = nullptr;
    HGDIOBJ ancien = nullptr;
    uint32_t* bits = nullptr;
    int l, h;
    Dib(int a, int b) : l(a), h(b) {
        BITMAPINFO i{};
        i.bmiHeader = {sizeof(BITMAPINFOHEADER), a, -b, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        dc = CreateCompatibleDC(nullptr);
        bmp = dc ? CreateDIBSection(dc, &i, DIB_RGB_COLORS, (void**)&bits, nullptr, 0) : nullptr;
        if (bmp) ancien = SelectObject(dc, bmp);
    }
    ~Dib() {
        if (bmp) { SelectObject(dc, ancien); DeleteObject(bmp); }
        if (dc) DeleteDC(dc);
    }
    Dib(const Dib&) = delete;
    Dib& operator=(const Dib&) = delete;
    explicit operator bool() const { return bits != nullptr; }
    void remplir(uint32_t c) { std::fill(bits, bits + (size_t)l * h, c); GdiFlush(); }
};

static uint32_t pre(COLORREF c, float a) {
    a = std::clamp(a, 0.f, 1.f);
    auto k = [&](int v) { return (uint32_t)(v * a + .5f); };
    return ((uint32_t)(a * 255 + .5f) << 24) | (k(GetRValue(c)) << 16) | (k(GetGValue(c)) << 8) | k(GetBValue(c));
}
static uint32_t estomper(uint32_t c, float f) {
    uint32_t m = (uint32_t)(std::clamp(f, 0.f, 1.f) * 256);
    return ((((c >> 8) & 0xFF00FF) * m) & 0xFF00FF00) | ((((c & 0xFF00FF) * m) >> 8) & 0xFF00FF);
}
// "s" posé sur "d", les deux en alpha prémultiplié. Deux couleurs à la fois, sans division.
static inline uint32_t poser(uint32_t d, uint32_t s) {
    uint32_t a = s >> 24;
    if (a == 255 || !d) return s;
    if (!s) return d;
    uint32_t i = 255 - a, rb = (d & 0xFF00FF) * i + 0x800080, ag = ((d >> 8) & 0xFF00FF) * i + 0x800080;
    rb = ((rb + ((rb >> 8) & 0xFF00FF)) >> 8) & 0xFF00FF;
    ag = (ag + ((ag >> 8) & 0xFF00FF)) & 0xFF00FF00;
    return s + (rb | ag);
}
static inline uint32_t bilineaire(const Image& s, float x, float y) {
    x = std::clamp(x - .5f, 0.f, s.l - 1.f);
    y = std::clamp(y - .5f, 0.f, s.h - 1.f);
    int i = (int)x, j = (int)y, fx = (int)((x - i) * 256), fy = (int)((y - j) * 256), i1 = i + 1 < s.l ? i + 1 : i;
    const uint32_t *a = &s.p[(size_t)j * s.l], *b = j + 1 < s.h ? a + s.l : a;
    __m128i z = _mm_setzero_si128(), r = _mm_set1_epi16(128);
    auto lire = [&](uint32_t c) { return _mm_unpacklo_epi8(_mm_cvtsi32_si128((int)c), z); };
    auto mel = [&](__m128i u, __m128i v, int f) { return _mm_srli_epi16(_mm_add_epi16(_mm_add_epi16(_mm_mullo_epi16(u, _mm_set1_epi16((short)(256 - f))), _mm_mullo_epi16(v, _mm_set1_epi16((short)f))), r), 8); };
    __m128i c = mel(mel(lire(a[i]), lire(a[i1]), fx), mel(lire(b[i]), lire(b[i1]), fx), fy);
    return (uint32_t)_mm_cvtsi128_si32(_mm_packus_epi16(c, c));
}

// ------------------------------------------------------------- Mouvements
// Tout avance selon le temps écoulé, jamais selon le nombre d'images : même vitesse à 60 comme à 240 Hz.
static double millisecondes() {
    static const double k = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return 1000. / f.QuadPart; }();
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart * k;
}
struct Ressort {  // rejoint sa cible sans rebond ; garde son élan si la cible change en route
    float x = 0, v = 0;
    bool avancer(float but, float dt, float raideur, float fin = .002f) {  // dt en secondes ; vrai si ça bouge encore
        if (x == but && v == 0) return false;
        float d = x - but, t = v + raideur * d, e = std::exp(-raideur * dt);
        x = but + (d + t * dt) * e;
        v = (v - raideur * t * dt) * e;
        if (std::fabs(x - but) < fin && std::fabs(v) < fin * 20) { x = but; v = 0; }
        return true;
    }
    void poser(float a) { x = a; v = 0; }
};
// Attend le prochain rafraîchissement de l'écran. Faux si Windows ne sait pas le dire : à l'appelant de patienter.
static bool attendreImage() {
    double a = millisecondes();
    return SUCCEEDED(DwmFlush()) && millisecondes() - a > .8;
}

// Distance signée à un rectangle arrondi (négative à l'intérieur), avec la normale
static float distance(float x, float y, float l, float h, float r, float* nx = nullptr, float* ny = nullptr) {
    float cx = x - l / 2, cy = y - h / 2, qx = std::fabs(cx) - l / 2 + r, qy = std::fabs(cy) - h / 2 + r;
    float ax = std::max(qx, 0.f), ay = std::max(qy, 0.f), n = std::sqrt(ax * ax + ay * ay);
    if (nx) {
        float gx, gy;
        if (n > 0.001f) { gx = ax / n; gy = ay / n; }
        else { gx = qx > qy ? 1.f : 0.f; gy = 1.f - gx; }
        *nx = cx < 0 ? -gx : gx;
        *ny = cy < 0 ? -gy : gy;
    }
    return n + std::min(std::max(qx, qy), 0.f) - r;
}
static float couverture(float d) { return std::clamp(.5f - d, 0.f, 1.f); }

static void flouLigne(const uint32_t* s, uint32_t* d, int n, int pasS, int pasD, int r) {
    uint32_t b = 0, g = 0, v = 0, t = 2 * r + 1;
    auto lire = [&](int i) { return s[(ptrdiff_t)std::clamp(i, 0, n - 1) * pasS]; };
    for (int i = -r; i <= r; i++) { uint32_t c = lire(i); b += c & 255; g += (c >> 8) & 255; v += (c >> 16) & 255; }
    for (int i = 0; i < n; i++) {
        d[(ptrdiff_t)i * pasD] = 0xFF000000 | ((v / t) << 16) | ((g / t) << 8) | (b / t);
        uint32_t a = lire(i + r + 1), z = lire(i - r);
        b += (a & 255) - (z & 255);
        g += ((a >> 8) & 255) - ((z >> 8) & 255);
        v += ((a >> 16) & 255) - ((z >> 16) & 255);
    }
}
static void flouter(Image& im, int r) {
    if (r < 1 || im.p.empty()) return;
    // Un grand flou n'a pas besoin de tous les pixels : on réduit d'abord, on agrandit en douceur ensuite
    int s = r >= 10 ? 4 : r >= 4 ? 2 : 1;
    if (im.l < 4 * s || im.h < 4 * s) s = 1;
    Image q;
    Image& c = s > 1 ? q : im;
    if (s > 1) {
        q.taille((im.l + s - 1) / s, (im.h + s - 1) / s);
        for (int y = 0; y < q.h; y++)
            for (int x = 0; x < q.l; x++) {
                uint32_t b = 0, g = 0, v = 0, n = 0;
                for (int j = y * s; j < std::min(im.h, y * s + s); j++)
                    for (int i = x * s; i < std::min(im.l, x * s + s); i++, n++) { uint32_t k = im.p[(size_t)j * im.l + i]; b += k & 255; g += (k >> 8) & 255; v += (k >> 16) & 255; }
                q.en(x, y) = 0xFF000000 | ((v / n) << 16) | ((g / n) << 8) | (b / n);
            }
        r = std::max(1, (r + s / 2) / s);
    }
    std::vector<uint32_t> t(c.p.size());
    for (int passe = 0; passe < 3; passe++) {
        for (int y = 0; y < c.h; y++) flouLigne(&c.p[(size_t)y * c.l], &t[(size_t)y * c.l], c.l, 1, 1, r);
        for (int x = 0; x < c.l; x++) flouLigne(&t[x], &c.p[x], c.h, c.l, c.l, r);
    }
    if (s > 1) for (int y = 0; y < im.h; y++) for (int x = 0; x < im.l; x++) im.en(x, y) = bilineaire(q, (x + .5f) / s, (y + .5f) / s);
}

struct Palette {
    COLORREF teinte, texte, grise, trait;
    float opacite, cible;  // cible : luminosité limite du fond pour rester lisible
    bool clair;
};
static Palette palette(const Reglages& r) {
    Style s = r.style == L"clair" ? Style::Clair : r.style == L"transparent" ? Style::Transparent : Style::Sombre;
    if (r.style == L"auto") {
        DWORD v = 1, t = sizeof v;
        RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &v, &t);
        s = v ? Style::Clair : Style::Sombre;
    }
    float o = r.opacite / 100.f;
    if (r.teintePerso) {  // la couleur du texte suit la teinte choisie
        COLORREF c = r.teinte;
        bool clair = (GetRValue(c) * .299f + GetGValue(c) * .587f + GetBValue(c) * .114f) > 140;
        s = clair ? Style::Clair : s == Style::Clair ? Style::Sombre : s;
    }
    COLORREF t = r.teintePerso ? r.teinte : s == Style::Clair ? RGB(246, 248, 251) : RGB(15, 17, 23);
    if (s == Style::Clair) return {t, RGB(24, 27, 33), RGB(104, 110, 121), RGB(0, 0, 0), o, .70f, true};
    return {t, RGB(255, 255, 255), RGB(172, 178, 188), RGB(255, 255, 255), s == Style::Transparent ? o * .35f : o, s == Style::Transparent ? .48f : .36f, false};
}

static float luminance(uint32_t c) { return (((c >> 16) & 255) * .299f + ((c >> 8) & 255) * .587f + (c & 255) * .114f) / 255; }

// Force de la teinte : renforcée si l'arrière-plan est trop proche de la couleur du texte.
static float teinteLisible(const Image& fond, RECT z, const Palette& pal) {
    std::vector<float> lum;
    for (int y = z.top; y < z.bottom; y += 6)
        for (int x = z.left; x < z.right; x += 6) lum.push_back(luminance(fond.lire(x, y)));
    if (lum.empty()) return pal.opacite;
    size_t k = pal.clair ? lum.size() / 10 : lum.size() * 9 / 10;
    std::nth_element(lum.begin(), lum.begin() + k, lum.end());
    float f = lum[k], t = luminance(((uint32_t)GetRValue(pal.teinte) << 16) | (GetGValue(pal.teinte) << 8) | GetBValue(pal.teinte));
    if (pal.clair ? f >= pal.cible : f <= pal.cible) return pal.opacite;
    return std::max(pal.opacite, std::clamp((f - pal.cible) / (std::fabs(f - t) < .02f ? .02f : f - t), 0.f, .94f));
}

// Fabrique la plaque de verre. « fond » est la capture de l'écran, avec une marge « m » autour du panneau l x h.
// « ox, oy » : où commence la plaque (marge comprise) dans une capture plus grande. « op » : force de teinte déjà connue, sinon -1.
static void verre(Image& fond, Image& sortie, int m, int l, int h, float ech, const Reglages& r, const Palette& pal, bool dejaFlou = false, int ox = 0, int oy = 0, float op = -1) {
    if (!dejaFlou) flouter(fond, (int)(r.flou * ech / 2 + .5f));
    if (op < 0) op = teinteLisible(fond, {ox + m, oy + m, ox + m + l, oy + m + h}, pal);
    float sat = 1 + r.saturation / 100.f, bordClair = r.lisereMenu / 50.f;
    float ray = std::min(r.arrondi * ech, std::min(l, h) / 2.f), bande = 16 * ech, force = r.liquide / 100.f * 26 * ech;
    sortie.taille(l + 2 * m, h + 2 * m);
    // Calcul couleur : quatre valeurs d'un coup (bleu, vert, rouge, rien)
    const __m128 T = _mm_set_ps(0, GetRValue(pal.teinte), GetGValue(pal.teinte), GetBValue(pal.teinte)), OP = _mm_set1_ps(op), RESTE = _mm_set1_ps(1 - op), SAT = _mm_set1_ps(sat);
    const __m128 ZERO = _mm_setzero_ps(), PLEIN = _mm_set1_ps(255), PR = _mm_set1_ps(.299f), PG = _mm_set1_ps(.587f), PB = _mm_set1_ps(.114f);
    auto teinter = [&](uint32_t q, __m128 a, float grain) {
        __m128i z = _mm_setzero_si128();
        __m128 v = _mm_cvtepi32_ps(_mm_unpacklo_epi16(_mm_unpacklo_epi8(_mm_cvtsi32_si128((int)q), z), z));
        __m128 g = _mm_add_ps(_mm_add_ps(_mm_mul_ps(_mm_shuffle_ps(v, v, 0xAA), PR), _mm_mul_ps(_mm_shuffle_ps(v, v, 0x55), PG)), _mm_mul_ps(_mm_shuffle_ps(v, v, 0), PB));
        v = _mm_min_ps(_mm_max_ps(_mm_add_ps(g, _mm_mul_ps(_mm_sub_ps(v, g), SAT)), ZERO), PLEIN);
        v = _mm_add_ps(_mm_mul_ps(v, RESTE), _mm_mul_ps(T, OP));
        if (grain != 0) v = _mm_min_ps(_mm_max_ps(_mm_add_ps(v, _mm_set1_ps(grain)), ZERO), PLEIN);
        v = _mm_add_ps(v, _mm_mul_ps(_mm_sub_ps(PLEIN, v), a));
        __m128i i = _mm_cvttps_epi32(v);
        i = _mm_packs_epi32(i, i);
        return ((uint32_t)_mm_cvtsi128_si32(_mm_packus_epi16(i, i)) & 0xFFFFFF) | 0xFF000000;
    };
    // Ce que vaut un point du verre : sa forme, son ombre, son reflet et ce qu'il va chercher derrière
    struct Point { float c, a, dx, dy; uint32_t ombre; };
    auto point = [&](float px, float py) {
        Point p{};
        float nx, ny, d = distance(px, py, (float)l, (float)h, ray, &nx, &ny);
        if (r.ombre && d > -1.5f) {
            float ds = distance(px, py - 5 * ech, (float)l, (float)h, ray), k = std::clamp(1 - ds / (m - 6 * ech), 0.f, 1.f);
            p.ombre = pre(RGB(0, 0, 0), k * k * .0068f * r.ombreForce);
        }
        p.c = couverture(d);
        if (p.c <= 0) return p;
        if (force > 0 && d > -bande) {  // le bord agit comme une lentille
            float e = 1 + std::min(d, 0.f) / bande;
            e = e * e * force;
            p.dx = -nx * e;
            p.dy = -ny * e;
        }
        // liseré fin et régulier, un peu plus vif en bas, et une lueur douce juste à l'intérieur
        float lis = std::clamp(1.4f * ech + d, 0.f, 1.f), g = std::clamp(1 + d / (11 * ech), 0.f, 1.f);
        p.a = std::min(1.f, bordClair * (lis * (.215f + .03f * std::fabs(ny) + .09f * std::max(0.f, ny)) + g * g * .055f));
        return p;
    };
    auto colorer = [&](const Point& p, uint32_t q, int x, int y) {
        float g = 0;
        if (r.grain) {  // grain discret, comme un verre sablé
            uint32_t u = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
            u = (u ^ (u >> 13)) * 1274126177u;
            g = ((int)((u >> 16) & 255) - 128) * r.grain * .0016f;
        }
        uint32_t c = teinter(q, _mm_set1_ps(p.a), g);
        return p.c >= 1 ? c : poser(p.ombre, estomper(c, p.c));
    };
    // Loin des deux bouts, toute une ligne a la même forme : on ne la calcule qu'une fois
    int bout = m + (int)std::ceil(std::max(ray, bande)) + 1, x1 = bout, x2 = sortie.l - bout;
    if (x2 <= x1) x1 = x2 = sortie.l;
    for (int y = 0; y < sortie.h; y++) {
        float py = y - m + .5f;
        uint32_t* o = &sortie.p[(size_t)y * sortie.l];
        for (int x = 0; x < sortie.l; x++) {
            if (x == x1 && x2 > x1) {
                Point p = point(l / 2.f, py);
                if (p.c <= 0) std::fill(o + x1, o + x2, p.ombre);
                else {
                    const uint32_t* f = &fond.p[(size_t)std::clamp((int)(y + p.dy + .5f) + oy, 0, fond.h - 1) * fond.l];
                    for (int i = x1; i < x2; i++) o[i] = colorer(p, f[std::clamp(i + ox, 0, fond.l - 1)], i, y);
                }
                x = x2;
                if (x >= sortie.l) break;
            }
            Point p = point(x - m + .5f, py);
            o[x] = p.c <= 0 ? p.ombre : colorer(p, fond.lire((int)(x + p.dx + .5f) + ox, (int)(y + p.dy + .5f) + oy), x, y);
        }
    }
}

// --------------------------------------------------------- Contenu des menus

struct Element {
    UINT pos = 0, id = 0, etat = 0, type = 0;
    HMENU sous = nullptr;
    ULONG_PTR donnee = 0;
    std::wstring texte, raccourci;
    wchar_t lettre = 0, glyphe = 0;
    HBITMAP bmp = nullptr;
    bool trait = false, proprio = false;
    int y = 0, h = 0;
    SIZE dim{};
    bool grise() const { return (etat & MFS_DISABLED) != 0; }
};

struct Panneau {
    HMENU menu = nullptr;
    HWND hwnd = nullptr;
    std::vector<Element> el;
    int l = 0, h = 0, m = 0, marge = 0, contenuH = 0, defil = 0;
    RECT ecran{};
    Image plaque, texte, texteChaud;
    int chaud = -1, ouvert = -1;
    float pilY = 0, pilH = 0, pilA = 0, alpha = 0;
    bool sale = true, fondu = false;  // à redessiner ; à déplacer ou estomper seulement
    int vu0 = 0, vu1 = -1, defilVu = -1;  // lignes touchées par la pastille à l'image précédente
    Dib* surface = nullptr;
    ~Panneau() { delete surface; }
};

struct Session {
    Reglages reg;
    Palette pal;
    HWND proprietaire = nullptr;
    HMENU racine = nullptr;
    UINT drapeaux = 0;
    float ech = 1;
    HFONT police = nullptr, gras = nullptr, symboles = nullptr;
    std::vector<Panneau*> pile;
    bool fini = false, clavier = false, interne = false;  // interne : menu ouvert par WinShift lui-même
    Element choisi;
    HMENU menuChoisi = nullptr;
    ULONGLONG debut = 0, survolDepuis = 0;
    double image = 0;  // heure de la dernière image
    int survolNiveau = -1, survolElement = -1;
    POINT dernier{-32000, -32000};
    int px(float v) const { return (int)(v * ech + .5f); }
    bool notifier() const { return !(drapeaux & TPM_NONOTIFY); }
};

static thread_local Session* t_session = nullptr;
static const wchar_t kClasse[] = L"WinShiftMenu";
static HINSTANCE g_module = nullptr;

static std::wstring minuscules(std::wstring s) {
    if (!s.empty()) CharLowerBuffW(&s[0], (DWORD)s.size());
    return s;
}

// Icônes au trait de Windows (Segoe Fluent Icons / Segoe MDL2 Assets)
static wchar_t glyphePour(const std::wstring& texte) {
    static const struct { const wchar_t* debut; wchar_t g; } T[] = {
        {L"couper", 0xE8C6}, {L"cut", 0xE8C6}, {L"copier en tant que chemin", 0xE71B}, {L"copier le chemin", 0xE71B}, {L"copy as path", 0xE71B},
        {L"copier", 0xE8C8}, {L"copy", 0xE8C8}, {L"coller", 0xE77F}, {L"paste", 0xE77F}, {L"supprimer", 0xE74D}, {L"delete", 0xE74D},
        {L"renommer", 0xE8AC}, {L"rename", 0xE8AC}, {L"actualiser", 0xE72C}, {L"refresh", 0xE72C}, {L"annuler", 0xE7A7}, {L"undo", 0xE7A7},
        {L"rétablir", 0xE7A6}, {L"redo", 0xE7A6}, {L"affichage", 0xE890}, {L"view", 0xE890}, {L"trier par", 0xE8CB}, {L"sort by", 0xE8CB},
        {L"nouveau", 0xE710}, {L"new", 0xE710}, {L"propriétés", 0xE946}, {L"properties", 0xE946}, {L"partager", 0xE72D}, {L"share", 0xE72D},
        {L"paramètres d'affichage", 0xE7F4}, {L"display settings", 0xE7F4}, {L"personnaliser", 0xE771}, {L"personalize", 0xE771},
        {L"épingler", 0xE718}, {L"pin to", 0xE718}, {L"détacher", 0xE77A}, {L"unpin", 0xE77A}, {L"ouvrir dans une nouvelle fenêtre", 0xE8A7},
        {L"open in new window", 0xE8A7}, {L"ouvrir dans le terminal", 0xE756}, {L"open in terminal", 0xE756}, {L"envoyer vers", 0xE724}, {L"send to", 0xE724},
        {L"imprimer", 0xE749}, {L"print", 0xE749}, {L"ouvrir", 0xE8E5}, {L"open", 0xE8E5}, {L"modifier", 0xE70F}, {L"edit", 0xE70F}};
    std::wstring s = minuscules(texte);
    for (auto& c : s) if (c == 0x2019) c = L'\'';
    for (auto& e : T) {
        size_t n = wcslen(e.debut);
        if (s.compare(0, n, e.debut) == 0 && (s.size() == n || !IsCharAlphaNumericW(s[n]))) return e.g;
    }
    return 0;
}

static void lireMenu(Session& s, Panneau& p) {
    int n = GetMenuItemCount(p.menu);
    for (int i = 0; i < n; i++) {
        wchar_t buf[1024];
        buf[0] = 0;
        MENUITEMINFOW m{};
        m.cbSize = sizeof m;
        m.fMask = MIIM_FTYPE | MIIM_STATE | MIIM_ID | MIIM_SUBMENU | MIIM_DATA | MIIM_BITMAP;
        if (!GetMenuItemInfoW(p.menu, i, TRUE, &m)) continue;
        Element e;
        e.pos = i; e.id = m.wID; e.etat = m.fState; e.type = m.fType; e.sous = m.hSubMenu; e.donnee = m.dwItemData; e.bmp = m.hbmpItem;
        e.trait = (m.fType & MFT_SEPARATOR) != 0;
        if (e.trait) {
            if (p.el.empty() || p.el.back().trait) continue;
        } else {
            m.fMask = MIIM_STRING;
            m.dwTypeData = buf;
            m.cch = ARRAYSIZE(buf);
            GetMenuItemInfoW(p.menu, i, TRUE, &m);
            buf[ARRAYSIZE(buf) - 1] = 0;
            std::wstring t = buf;
            size_t tab = t.find(L'\t');
            if (tab != std::wstring::npos) { e.raccourci = t.substr(tab + 1); t.resize(tab); }
            std::wstring nu;
            for (size_t k = 0; k < t.size(); k++) {
                if (t[k] == L'&' && k + 1 < t.size()) { if (t[++k] != L'&' && !e.lettre) e.lettre = minuscules(std::wstring(1, t[k]))[0]; }
                nu += t[k];
            }
            e.texte = nu;
            if (!s.reg.masquees.empty() && !nu.empty() && std::find(s.reg.masquees.begin(), s.reg.masquees.end(), nu) != s.reg.masquees.end()) continue;
            if (s.reg.sansRaccourcis) e.raccourci.clear();
            e.proprio = nu.empty() && (e.type & MFT_OWNERDRAW);
            if (s.reg.icones && !e.bmp) e.glyphe = glyphePour(nu);
        }
        p.el.push_back(e);
    }
    while (!p.el.empty() && p.el.back().trait) p.el.pop_back();
}

// Dessin confié au logiciel propriétaire (icônes de 7-Zip, WinRAR...), exécuté sur fond noir puis blanc pour retrouver la transparence.
static bool dessinProprio(Session& s, Panneau& p, const Element& e, int l, int h, Image& out, bool opaque) {
    Dib d(l, h);
    if (!d || l < 1 || h < 1) return false;
    auto peindre = [&](uint32_t fond) {
        d.remplir(fond);
        DRAWITEMSTRUCT di{};
        di.CtlType = ODT_MENU;
        di.itemID = e.id;
        di.itemAction = ODA_DRAWENTIRE;
        di.itemState = e.grise() ? ODS_GRAYED | ODS_DISABLED : 0;
        di.hwndItem = (HWND)p.menu;
        di.hDC = d.dc;
        di.rcItem = {0, 0, l, h};
        di.itemData = e.donnee;
        int etat = SaveDC(d.dc);
        SelectObject(d.dc, s.police);
        SendMessageW(s.proprietaire, WM_DRAWITEM, 0, (LPARAM)&di);
        RestoreDC(d.dc, etat);
        GdiFlush();
    };
    out.taille(l, h);
    if (opaque) {
        COLORREF c = GetSysColor(COLOR_MENU);
        peindre(0xFF000000 | (GetRValue(c) << 16) | (GetGValue(c) << 8) | GetBValue(c));
        for (size_t i = 0; i < out.p.size(); i++) out.p[i] = d.bits[i] | 0xFF000000;
        return true;
    }
    peindre(0);
    std::vector<uint32_t> noir(d.bits, d.bits + (size_t)l * h);
    peindre(0xFFFFFF);
    bool vu = false;
    for (size_t i = 0; i < noir.size(); i++) {
        uint32_t a = noir[i], b = d.bits[i];
        int ecart = 0;
        for (int k = 0; k < 24; k += 8) ecart = std::max(ecart, (int)((b >> k) & 255) - (int)((a >> k) & 255));
        uint32_t al = 255 - std::clamp(ecart, 0, 255), v = al << 24;
        for (int k = 0; k < 24; k += 8) v |= std::min(al, (a >> k) & 255) << k;
        out.p[i] = v;
        vu |= al > 8;
    }
    return vu;
}

static bool lireBitmap(HBITMAP b, Image& out) {
    BITMAP i{};
    if ((ULONG_PTR)b <= 16 || !GetObjectW(b, sizeof i, &i) || i.bmWidth < 1 || i.bmHeight < 1 || i.bmWidth > 512 || i.bmHeight > 512) return false;
    out.taille(i.bmWidth, i.bmHeight);
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), i.bmWidth, -i.bmHeight, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    HDC dc = GetDC(nullptr);
    int ok = GetDIBits(dc, b, 0, i.bmHeight, out.p.data(), &bi, DIB_RGB_COLORS);
    ReleaseDC(nullptr, dc);
    if (!ok) return false;
    bool alpha = false, droit = false;
    for (uint32_t c : out.p) {
        uint32_t a = c >> 24;
        alpha |= a != 0;
        droit |= ((c >> 16) & 255) > a || ((c >> 8) & 255) > a || (c & 255) > a;
    }
    for (uint32_t& c : out.p) {
        if (!alpha || i.bmBitsPixel < 32) c |= 0xFF000000;
        else if (droit) c = pre(RGB((c >> 16) & 255, (c >> 8) & 255, c & 255), (c >> 24) / 255.f);
    }
    return true;
}

// Colle une image dans un carré, en réduisant par moyenne si besoin
static void collerIcone(Image& d, const Image& s, int x, int y, int cote, float a) {
    float k = std::max(1.f, std::max(s.l, s.h) / (float)cote);
    int l = (int)(s.l / k), h = (int)(s.h / k);
    x += (cote - l) / 2;
    y += (cote - h) / 2;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < l; i++) {
            if (x + i < 0 || y + j < 0 || x + i >= d.l || y + j >= d.h) continue;
            int x0 = (int)(i * k), x1 = std::max(x0 + 1, (int)((i + 1) * k)), y0 = (int)(j * k), y1 = std::max(y0 + 1, (int)((j + 1) * k));
            uint32_t v[4]{}, n = 0;
            for (int yy = y0; yy < y1; yy++)
                for (int xx = x0; xx < x1; xx++, n++) { uint32_t c = s.lire(xx, yy); for (int q = 0; q < 4; q++) v[q] += (c >> (q * 8)) & 255; }
            uint32_t c = (v[0] / n) | ((v[1] / n) << 8) | ((v[2] / n) << 16) | ((v[3] / n) << 24);
            uint32_t& o = d.en(x + i, y + j);
            o = poser(o, estomper(c, a));
        }
}

struct Couche {  // calque de texte : GDI fournit la forme, on applique la couleur ensuite
    Image& im;
    Dib& d;
    void ecrire(const std::wstring& t, RECT r, HFONT f, COLORREF c, UINT o, float a = 1) {
        if (t.empty()) return;
        HGDIOBJ v = SelectObject(d.dc, f);
        SetBkMode(d.dc, TRANSPARENT);
        SetTextColor(d.dc, RGB(255, 255, 255));
        DrawTextW(d.dc, t.c_str(), (int)t.size(), &r, o | DT_SINGLELINE | DT_VCENTER);
        SelectObject(d.dc, v);
        GdiFlush();
        for (int y = std::max(0L, r.top); y < std::min((LONG)im.h, r.bottom); y++)
            for (int x = std::max(0L, r.left); x < std::min((LONG)im.l, r.right); x++) {
                uint32_t& q = d.bits[(size_t)y * d.l + x];
                uint32_t k = (q >> 8) & 255;
                if (k) im.en(x, y) = poser(im.en(x, y), pre(c, k / 255.f * a));
                q = 0;
            }
    }
    void segment(float x0, float y0, float x1, float y1, float ep, COLORREF c, float a = 1) {
        for (int y = (int)(std::min(y0, y1) - ep - 1); y <= (int)(std::max(y0, y1) + ep + 1); y++)
            for (int x = (int)(std::min(x0, x1) - ep - 1); x <= (int)(std::max(x0, x1) + ep + 1); x++) {
                if (x < 0 || y < 0 || x >= im.l || y >= im.h) continue;
                float dx = x1 - x0, dy = y1 - y0, px = x + .5f - x0, py = y + .5f - y0;
                float t = std::clamp((px * dx + py * dy) / std::max(.001f, dx * dx + dy * dy), 0.f, 1.f);
                float k = couverture(std::hypot(px - t * dx, py - t * dy) - ep / 2);
                if (k > 0) im.en(x, y) = poser(im.en(x, y), pre(c, k * a));
            }
    }
};

static void preparer(Session& s, Panneau& p) {
    int bord = s.px((float)s.reg.marge), ligne = s.px((float)s.reg.ligne), icone = s.px(16), lt = 0, lr = 0;
    bool gauche = false, fleche = false;
    HDC dc = CreateCompatibleDC(nullptr);
    for (auto& e : p.el) {
        if (e.trait) continue;
        gauche |= e.glyphe || e.bmp || (e.etat & MFS_CHECKED);
        fleche |= e.sous != nullptr;
        if (e.proprio || e.bmp == HBMMENU_CALLBACK) {
            MEASUREITEMSTRUCT mi{};
            mi.CtlType = ODT_MENU; mi.itemID = e.id; mi.itemData = e.donnee;
            mi.itemWidth = icone; mi.itemHeight = icone;
            SendMessageW(s.proprietaire, WM_MEASUREITEM, 0, (LPARAM)&mi);
            e.dim = {(LONG)std::clamp(mi.itemWidth, 1u, 800u), (LONG)std::clamp(mi.itemHeight, 1u, 200u)};
            if (e.proprio) { lt = std::max(lt, (int)e.dim.cx); continue; }
        }
        SelectObject(dc, (e.etat & MFS_DEFAULT) ? s.gras : s.police);
        RECT r{};
        DrawTextW(dc, e.texte.c_str(), (int)e.texte.size(), &r, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
        lt = std::max(lt, (int)r.right);
        SelectObject(dc, s.police);
        SIZE z{};
        GetTextExtentPoint32W(dc, e.raccourci.c_str(), (int)e.raccourci.size(), &z);
        lr = std::max(lr, (int)z.cx);
    }
    DeleteDC(dc);
    int xt = bord + s.px(12) + (gauche ? icone + s.px(11) : 0), fin = s.px(14) + (fleche ? s.px(18) : 0);
    p.l = std::clamp(xt + lt + (lr ? lr + s.px(28) : 0) + fin + bord, s.px((float)s.reg.largeur), std::max(s.px(620), s.px((float)s.reg.largeur)));
    int y = bord;
    for (auto& e : p.el) {
        e.y = y;
        e.h = e.trait ? s.px(s.reg.sansTraits ? 5.f : 9.f) : e.proprio ? std::max(ligne, (int)e.dim.cy) : ligne;
        y += e.h;
    }
    p.contenuH = y + bord;

    p.texte.taille(p.l, p.contenuH);
    p.texteChaud.taille(p.l, p.contenuH);
    Dib d(p.l, p.contenuH);
    if (!d) return;
    d.remplir(0);
    // Texte sur la pastille : blanc, ou sombre si la couleur choisie est claire
    COLORREF sv = s.reg.survol, surPastille = GetRValue(sv) * .299f + GetGValue(sv) * .587f + GetBValue(sv) * .114f > 170 ? RGB(20, 22, 28) : RGB(255, 255, 255);
    for (int chaud = 0; chaud < 2; chaud++) {
        Couche c{chaud ? p.texteChaud : p.texte, d};
        for (auto& e : p.el) {
            float mil = e.y + e.h / 2.f;
            if (e.trait) {
                if (s.reg.sansTraits) continue;
                for (int x = bord + s.px(10); x < p.l - bord - s.px(10); x++) c.im.en(x, (int)mil) = pre(s.pal.trait, .16f);
                continue;
            }
            if (e.proprio) {
                Image im;
                int l = p.l - 2 * bord;
                if (dessinProprio(s, p, e, l, e.h, im, true))
                    for (int j = 0; j < e.h; j++)
                        for (int i = 0; i < l; i++) c.im.en(bord + i, e.y + j) = estomper(im.lire(i, j), couverture(distance(i + .5f, j + .5f, (float)l, (float)e.h, 6 * s.ech)));
                continue;
            }
            COLORREF col = e.grise() ? s.pal.grise : chaud ? surPastille : s.pal.texte;
            float a = e.grise() ? .62f : 1.f;
            int xi = bord + s.px(12), yi = (int)(mil - icone / 2.f + .5f);
            if (e.etat & MFS_CHECKED) {
                float x = (float)xi, u = s.ech;
                if (e.type & MFT_RADIOCHECK) c.segment(x + 8 * u, mil, x + 8 * u, mil + .01f, 6 * u, col, a);
                else { c.segment(x + 3 * u, mil + .5f * u, x + 6.5f * u, mil + 4 * u, 1.7f * u, col, a); c.segment(x + 6.5f * u, mil + 4 * u, x + 13 * u, mil - 4 * u, 1.7f * u, col, a); }
            } else if (e.bmp) {
                Image im;
                bool ok = e.bmp == HBMMENU_CALLBACK ? dessinProprio(s, p, e, std::min((int)e.dim.cx, 256), std::min((int)e.dim.cy, 256), im, false) : lireBitmap(e.bmp, im);
                if (ok) collerIcone(c.im, im, xi, yi, icone, e.grise() ? .45f : 1.f);
            } else if (e.glyphe && s.symboles) {
                c.ecrire(std::wstring(1, e.glyphe), {xi - s.px(4), e.y, xi + icone + s.px(4), e.y + e.h}, s.symboles, col, DT_CENTER | DT_NOPREFIX, a);
            }
            RECT r{xt, e.y, p.l - bord - fin, e.y + e.h};
            if (!e.raccourci.empty()) c.ecrire(e.raccourci, r, s.police, chaud && !e.grise() ? surPastille : s.pal.grise, DT_RIGHT | DT_NOPREFIX, e.grise() ? .62f : .9f);
            if (lr) r.right -= lr + s.px(20);
            c.ecrire(e.texte, r, (e.etat & MFS_DEFAULT) ? s.gras : s.police, col, DT_LEFT | DT_END_ELLIPSIS | DT_NOPREFIX, a);
            if (e.sous) {
                float x = (float)(p.l - bord - s.px(16)), u = s.ech;
                c.segment(x, mil - 4 * u, x + 4 * u, mil, 1.5f * u, col, a);
                c.segment(x + 4 * u, mil, x, mil + 4 * u, 1.5f * u, col, a);
            }
        }
    }
}

static void composer(Session& s, Panneau& p, uint32_t* bits, int y0 = 0, int y1 = 1 << 20) {  // de la ligne y0 à y1 seulement
    y1 = std::min(y1, p.h);
    int L = p.l + 2 * p.m, bord = s.px((float)s.reg.marge);
    bool plein = s.reg.styleSurvol != L"verre" && s.reg.styleSurvol != L"contour", contour = s.reg.styleSurvol == L"contour";
    size_t c0 = y0 <= 0 ? 0 : (size_t)(y0 + p.m) * L, c1 = y1 >= p.h ? p.plaque.p.size() : (size_t)(y1 + p.m) * L;
    std::copy(p.plaque.p.begin() + c0, p.plaque.p.begin() + c1, bits + c0);
    float ry = p.pilY - p.defil, rl = (float)(p.l - 2 * bord), ray = std::min((float)std::max(4 * s.ech, s.reg.arrondi * s.ech - bord), p.pilH / 2);
    bool gris = p.chaud >= 0 && p.el[p.chaud].grise();
    for (int y = std::max(0, y0); y < y1; y++) {
        int yc = y + p.defil;
        // fondu en haut et en bas quand la liste défile
        float f = 1;
        if (p.defil > 0) f = std::min(f, (y - 2 * s.ech) / (20 * s.ech));
        if (p.defil < p.contenuH - p.h) f = std::min(f, (p.h - y - 2 * s.ech) / (20 * s.ech));
        for (int x = 0; x < p.l; x++) {
            uint32_t& o = bits[(size_t)(y + p.m) * L + x + p.m];
            float k = 0;
            if (p.pilA > .01f && y + 1 > ry && y < ry + p.pilH && x >= bord && x < p.l - bord) {
                float dd = distance(x - bord + .5f, y - ry + .5f, rl, p.pilH, ray);
                k = couverture(dd) * p.pilA;
                if (k > 0) {
                    if (gris) o = poser(o, pre(s.pal.trait, k * .08f));
                    else if (!plein) {
                        float ring = std::clamp((contour ? 1.6f : 1.1f) * s.ech + dd, 0.f, 1.f);
                        o = poser(o, pre(contour ? s.reg.survol : s.pal.trait, k * (contour ? .14f : s.pal.clair ? .10f : .17f)));
                        o = poser(o, pre(contour ? s.reg.survol : RGB(255, 255, 255), k * ring * (contour ? .95f : .38f)));
                    } else {
                        float haut = 1 - (y - ry) / p.pilH;
                        o = poser(o, pre(s.reg.survol, k * .92f));
                        o = poser(o, pre(RGB(255, 255, 255), k * (haut * .12f + std::clamp(1.2f * s.ech + dd, 0.f, 1.f) * .22f)));
                    }
                }
            }
            if (yc >= p.contenuH) continue;
            uint32_t t = p.texte.en(x, yc);
            if (k > 0 && plein) {
                uint32_t c = p.texteChaud.en(x, yc);
                if (t | c) t = estomper(t, 1 - k) + estomper(c, k);
            }
            if (t) o = poser(o, f < 1 ? estomper(t, f) : t);
        }
    }
}

static void presenter(Session& s, Panneau& p) {
    int L = p.l + 2 * p.m, H = p.h + 2 * p.m;
    bool neuf = !p.surface;
    if (neuf) p.surface = new Dib(L, H);
    Dib& d = *p.surface;
    if (!d) return;
    float g = p.alpha;
    POINT src{}, pos{p.ecran.left - p.m, p.ecran.top - p.m + (int)std::floor((s.reg.ouverture == L"fondu" ? 0 : (1 - g) * -9 * s.ech) + .5f)};
    SIZE z{L, H};
    BLENDFUNCTION b{AC_SRC_OVER, 0, (BYTE)(g * 255 + .5f), AC_SRC_ALPHA};
    if (p.sale || neuf) {
        // Seules les lignes où passe la pastille changent, sauf si la liste défile
        int a = (int)(p.pilY - p.defil) - 2, f = (int)(p.pilY - p.defil + p.pilH) + 3;
        if (neuf || p.defil != p.defilVu) composer(s, p, d.bits);
        else composer(s, p, d.bits, std::min(a, p.vu0), std::max(f, p.vu1));
        p.vu0 = a; p.vu1 = f; p.defilVu = p.defil;
        GdiFlush();
    }
    UpdateLayeredWindow(p.hwnd, nullptr, &pos, &z, d.dc, &src, 0, &b, ULW_ALPHA);  // sinon l'image déjà prête est seulement déplacée ou estompée
    p.sale = p.fondu = false;
}

static bool capturer(Panneau& p, Image& im) {
    int L = p.l + 2 * p.m, H = p.h + 2 * p.m;
    Dib d(L, H);
    if (!d) return false;
    d.remplir(0xFF202228);
    // On ne lit que la partie visible de l'écran, puis on prolonge ses bords
    RECT voulu{p.ecran.left - p.m, p.ecran.top - p.m, p.ecran.right + p.m, p.ecran.bottom + p.m}, v;
    RECT vir{GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN)};
    vir.right = vir.left + GetSystemMetrics(SM_CXVIRTUALSCREEN);
    vir.bottom = vir.top + GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (!IntersectRect(&v, &voulu, &vir)) return false;
    OffsetRect(&v, -voulu.left, -voulu.top);
    HDC e = GetDC(nullptr);
    BitBlt(d.dc, v.left, v.top, v.right - v.left, v.bottom - v.top, e, voulu.left + v.left, voulu.top + v.top, SRCCOPY);
    ReleaseDC(nullptr, e);
    GdiFlush();
    im.taille(L, H);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < L; x++) im.en(x, y) = d.bits[(size_t)std::clamp(y, (int)v.top, (int)v.bottom - 1) * L + std::clamp(x, (int)v.left, (int)v.right - 1)];
    return true;
}

// ancre : point (menu principal) ou ligne parente (sous-menu)
static bool ouvrirPanneau(Session& s, HMENU menu, UINT pos, POINT pt, const RECT* parent, const RECT* eviter) {
    if (s.notifier()) SendMessageW(s.proprietaire, WM_INITMENUPOPUP, (WPARAM)menu, MAKELPARAM(pos, FALSE));
    if (s.fini || !IsWindow(s.proprietaire) || !IsMenu(menu)) return false;
    Panneau* p = new Panneau;
    p->menu = menu;
    lireMenu(s, *p);
    if (p->el.empty()) {
        if (s.notifier()) SendMessageW(s.proprietaire, WM_UNINITMENUPOPUP, (WPARAM)menu, 0);
        delete p;
        return false;
    }
    preparer(s, *p);
    MONITORINFO mi{};
    mi.cbSize = sizeof mi;
    GetMonitorInfoW(parent ? MonitorFromRect(parent, MONITOR_DEFAULTTONEAREST) : MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi);
    RECT z = mi.rcMonitor;
    int esp = s.px(4);
    p->h = std::min(p->contenuH, (int)(z.bottom - z.top) - 2 * esp);
    int x, y;
    if (parent) {
        x = parent->right - s.px(2);
        if (x + p->l > z.right - esp) x = parent->left - p->l + s.px(2);
        y = parent->top - s.px((float)s.reg.marge);
    } else {
        UINT f = s.drapeaux;
        x = (f & TPM_CENTERALIGN) ? pt.x - p->l / 2 : (f & TPM_RIGHTALIGN) ? pt.x - p->l : pt.x;
        y = (f & TPM_VCENTERALIGN) ? pt.y - p->h / 2 : (f & TPM_BOTTOMALIGN) ? pt.y - p->h : pt.y;
        if (x + p->l > z.right - esp && !(f & (TPM_CENTERALIGN | TPM_RIGHTALIGN))) x = pt.x - p->l;
        if (y + p->h > z.bottom - esp && pt.y - p->h >= z.top + esp) y = pt.y - p->h;
        RECT r{x, y, x + p->l, y + p->h}, q;
        if (eviter && IntersectRect(&q, &r, eviter)) {
            if (f & TPM_VERTICAL) y = eviter->bottom + p->h <= z.bottom - esp ? eviter->bottom : eviter->top - p->h;
            else x = eviter->right + p->l <= z.right - esp ? eviter->right : eviter->left - p->l;
        }
    }
    x = std::max((int)z.left + esp, std::min(x, (int)z.right - esp - p->l));
    y = std::max((int)z.top + esp, std::min(y, (int)z.bottom - esp - p->h));
    p->ecran = {x, y, x + p->l, y + p->h};
    p->m = s.px(26);
    Image fond;
    if (!capturer(*p, fond)) fond.taille(p->l + 2 * p->m, p->h + 2 * p->m);
    verre(fond, p->plaque, p->m, p->l, p->h, s.ech, s.reg, s.pal);
    p->hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kClasse, L"", WS_POPUP, x - p->m, y - p->m, p->l + 2 * p->m,
                              p->h + 2 * p->m, nullptr, nullptr, g_module, nullptr);
    if (!p->hwnd) { delete p; return false; }
    p->alpha = s.reg.animation ? 0.f : 1.f;
    s.pile.push_back(p);
    presenter(s, *p);
    ShowWindow(p->hwnd, SW_SHOWNOACTIVATE);
    return true;
}

static void fermerJusqua(Session& s, size_t n) {
    while (s.pile.size() > n) {
        Panneau* p = s.pile.back();
        s.pile.pop_back();
        DestroyWindow(p->hwnd);
        if (s.notifier() && IsWindow(s.proprietaire)) SendMessageW(s.proprietaire, WM_UNINITMENUPOPUP, (WPARAM)p->menu, 0);
        delete p;
    }
    if (!s.pile.empty()) s.pile.back()->ouvert = -1;
}

static void surligner(Session& s, Panneau& p, int i) {
    if (p.chaud == i) return;
    bool avant = p.chaud >= 0 && p.pilA > .3f;
    p.chaud = i;
    p.sale = true;
    if (i < 0) return;
    Element& e = p.el[i];
    if (!avant || !s.reg.animation) { p.pilY = (float)e.y; p.pilH = (float)e.h; }
    if (e.y - p.defil < s.px(24)) p.defil = std::max(0, e.y - s.px(24));
    if (e.y + e.h - p.defil > p.h - s.px(24)) p.defil = std::min(p.contenuH - p.h, e.y + e.h + s.px(24) - p.h);
    if (s.notifier()) {
        UINT f = MF_HILITE | (e.sous ? MF_POPUP : 0) | (e.grise() ? MF_GRAYED : 0) | ((e.etat & MFS_CHECKED) ? MF_CHECKED : 0) | ((e.type & MFT_OWNERDRAW) ? MF_OWNERDRAW : 0) | (s.clavier ? 0 : MF_MOUSESELECT);
        SendMessageW(s.proprietaire, WM_MENUSELECT, MAKEWPARAM(e.sous ? e.pos : e.id, f), (LPARAM)p.menu);
    }
}

static bool ouvrirSous(Session& s, size_t niveau, int i, bool premier) {
    if (niveau >= s.pile.size()) return false;
    Panneau* p = s.pile[niveau];
    if (i < 0 || i >= (int)p->el.size() || !p->el[i].sous || p->el[i].grise() || p->ouvert == i) return false;
    fermerJusqua(s, niveau + 1);
    p->alpha = 1;
    presenter(s, *p);  // le parent doit être net avant d'être vu à travers le sous-menu
    GdiFlush();
    DwmFlush();
    Element e = p->el[i];
    RECT r{p->ecran.left, p->ecran.top + e.y - p->defil, p->ecran.right, p->ecran.top + e.y - p->defil + e.h};
    if (!ouvrirPanneau(s, e.sous, e.pos, {}, &r, nullptr)) return false;
    p->ouvert = i;
    if (premier) {
        Panneau& q = *s.pile.back();
        for (size_t k = 0; k < q.el.size(); k++) if (!q.el[k].trait) { surligner(s, q, (int)k); break; }
    }
    return true;
}

static void valider(Session& s, size_t niveau, int i, bool clavier) {
    if (niveau >= s.pile.size()) return;
    Panneau& p = *s.pile[niveau];
    if (i < 0 || i >= (int)p.el.size() || p.el[i].trait || p.el[i].grise()) return;
    if (p.el[i].sous) { ouvrirSous(s, niveau, i, clavier); return; }
    s.choisi = p.el[i];
    s.menuChoisi = p.menu;
    s.fini = true;
}

static int niveauSous(const Session& s, POINT pt) {
    for (size_t n = s.pile.size(); n-- > 0;) if (PtInRect(&s.pile[n]->ecran, pt)) return (int)n;
    return -1;
}
static int elementSous(const Panneau& p, POINT pt) {
    int y = pt.y - p.ecran.top + p.defil;
    for (size_t i = 0; i < p.el.size(); i++) if (!p.el[i].trait && y >= p.el[i].y && y < p.el[i].y + p.el[i].h) return (int)i;
    return -1;
}

static void souris(Session& s, POINT pt) {
    if (pt.x == s.dernier.x && pt.y == s.dernier.y) return;
    bool premier = s.dernier.x == -32000;
    s.dernier = pt;
    if (premier) return;  // la souris n'a pas encore bougé
    s.clavier = false;
    int n = niveauSous(s, pt);
    if (n < 0) {
        if (!s.pile.empty() && s.pile.back()->chaud >= 0) surligner(s, *s.pile.back(), -1);
        s.survolNiveau = -1;
        return;
    }
    int i = elementSous(*s.pile[n], pt);
    if (n != s.survolNiveau || i != s.survolElement) { s.survolNiveau = n; s.survolElement = i; s.survolDepuis = GetTickCount64(); }
    surligner(s, *s.pile[n], i);
    for (int k = 0; k < n; k++) if (s.pile[k]->ouvert >= 0) surligner(s, *s.pile[k], s.pile[k]->ouvert);
}

static void touche(Session& s, WPARAM v) {
    if (s.pile.empty()) return;
    s.clavier = true;
    s.survolNiveau = -1;
    size_t n = s.pile.size() - 1;
    Panneau& p = *s.pile[n];
    int k = (int)p.el.size(), i = p.chaud;
    auto aller = [&](int depart, int pas) {
        for (int t = 0, j = depart; t < k; t++, j += pas) {
            j = (j % k + k) % k;
            if (!p.el[j].trait) { surligner(s, p, j); return; }
        }
    };
    switch (v) {
        case VK_DOWN: aller(i + 1, 1); break;
        case VK_UP: aller(i < 0 ? k - 1 : i - 1, -1); break;
        case VK_HOME: aller(0, 1); break;
        case VK_END: aller(k - 1, -1); break;
        case VK_RIGHT: ouvrirSous(s, n, i, true); break;
        case VK_LEFT: if (n) fermerJusqua(s, n); break;
        case VK_RETURN: valider(s, n, i, true); break;
        case VK_ESCAPE: if (n) fermerJusqua(s, n); else s.fini = true; break;
        case VK_MENU: case VK_F10: case VK_LWIN: case VK_RWIN: s.fini = true; break;
    }
}

static void caractere(Session& s, wchar_t c) {
    if (s.pile.empty() || c <= L' ') return;
    c = minuscules(std::wstring(1, c))[0];
    size_t n = s.pile.size() - 1;
    Panneau& p = *s.pile[n];
    int k = (int)p.el.size(), trouve = -1, nb = 0;
    for (int passe = 0; passe < 2 && !nb; passe++)
        for (int t = 1; t <= k; t++) {
            int j = ((p.chaud + t) % k + k) % k;
            const Element& e = p.el[j];
            if (e.trait || e.grise()) continue;
            wchar_t q = passe ? (e.lettre || e.texte.empty() ? 0 : minuscules(e.texte.substr(0, 1))[0]) : e.lettre;
            if (q == c) { if (!nb) trouve = j; nb++; }
        }
    if (!nb) { MessageBeep(0); return; }
    s.clavier = true;
    surligner(s, p, trouve);
    if (nb == 1) valider(s, n, trouve, true);
}

static bool animer(Session& s) {
    bool bouge = false;
    double t = millisecondes();
    float dt = std::clamp((float)(t - s.image), 1.f, 40.f), tau = 150.f - 1.38f * s.reg.vitesse, v = s.reg.animation ? 1 - std::exp(-dt / tau) : 1.f;
    s.image = t;
    for (Panneau* p : s.pile) {
        auto vers = [&](float& a, float b, float seuil, bool& quoi) {
            if (a == b) return;
            a += (b - a) * v;
            if (std::fabs(a - b) < seuil) a = b;
            quoi = bouge = true;
        };
        vers(p->alpha, 1, .01f, p->fondu);
        vers(p->pilA, p->chaud >= 0 ? 1.f : 0.f, .02f, p->sale);
        if (p->chaud >= 0) { vers(p->pilY, (float)p->el[p->chaud].y, .3f, p->sale); vers(p->pilH, (float)p->el[p->chaud].h, .3f, p->sale); }
        if (p->sale || p->fondu) presenter(s, *p);
    }
    return bouge;
}

static bool estClic(UINT m) {
    return m == WM_LBUTTONDOWN || m == WM_RBUTTONDOWN || m == WM_MBUTTONDOWN || m == WM_XBUTTONDOWN || m == WM_NCLBUTTONDOWN || m == WM_NCRBUTTONDOWN || m == WM_NCMBUTTONDOWN ||
           m == WM_LBUTTONDBLCLK || m == WM_RBUTTONDBLCLK || m == WM_NCLBUTTONDBLCLK;
}
static bool boutonEnfonce(bool* tape = nullptr) {  // tape : appuyé puis relâché depuis le dernier appel, comme sur un pavé tactile
    int e = GetAsyncKeyState(VK_LBUTTON) | GetAsyncKeyState(VK_RBUTTON) | GetAsyncKeyState(VK_MBUTTON);
    if (tape) *tape = e & 1;
    return (e & 0x8000) != 0;
}

// Clic molette : l'entrée disparaît des prochains menus. L'appli permet de la remettre.
static void masquerEntree(const std::wstring& t) {
    std::wstring l = lireRegistre(L"menus.masquees");
    if (t.find(L'|') != std::wstring::npos || l.size() > 4000) return;
    for (auto& x : decouperListe(l)) if (x == t) return;
    ecrireValeur(L"menus.masquees", l.empty() ? t : l + L"|" + t);
}

static void boucle(Session& s) {
    HWND premier = GetForegroundWindow();
    DWORD moi = GetCurrentThreadId();
    bool enfonceAvant = boutonEnfonce(), appuye = false, bouge = true;
    POINT depart;
    GetCursorPos(&depart);
    while (!s.fini && !g_arret && IsWindow(s.proprietaire)) {
        // En mouvement : une image par rafraîchissement de l'écran. Au repos : on dort jusqu'au prochain événement.
        if (!bouge || !attendreImage()) MsgWaitForMultipleObjectsEx(0, nullptr, bouge ? 8 : 25, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (!bouge) s.image = millisecondes() - 8;
        MSG m;
        while (!s.fini && PeekMessageW(&m, nullptr, 0, 0, PM_NOREMOVE)) {
            // un clic ailleurs ferme le menu et reste dans la file, pour la fenêtre visée
            if (estClic(m.message) && niveauSous(s, m.pt) < 0) { s.fini = true; break; }
            if (!PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) break;
            if (m.message == WM_QUIT) { PostQuitMessage((int)m.wParam); s.fini = true; break; }
            if (estClic(m.message) && niveauSous(s, m.pt) < 0) { PostMessageW(m.hwnd, m.message, m.wParam, m.lParam); s.fini = true; break; }
            if (CallMsgFilterW(&m, MSGF_MENU)) continue;
            if (m.message >= WM_MOUSEFIRST && m.message <= WM_MOUSELAST) {
                int n = niveauSous(s, m.pt), i = n >= 0 ? elementSous(*s.pile[n], m.pt) : -1;
                if (estClic(m.message)) {
                    appuye = true;
                    if (n >= 0 && i >= 0 && s.pile[n]->el[i].sous) ouvrirSous(s, n, i, false);
                } else if (m.message == WM_LBUTTONUP || (m.message == WM_RBUTTONUP)) {
                    // appui maintenu depuis l'ouverture : on ne valide que si la souris a vraiment bougé
                    bool glisse = std::abs(m.pt.x - depart.x) + std::abs(m.pt.y - depart.y) > s.px(8) && GetTickCount64() - s.debut > 250;
                    if ((appuye || glisse) && n >= 0) valider(s, n, i, false);
                    appuye = false;
                } else if (m.message == WM_MBUTTONUP && s.reg.molette && n >= 0 && i >= 0 && !s.pile[n]->el[i].texte.empty()) {
                    masquerEntree(s.pile[n]->el[i].texte);
                    s.fini = true;
                } else if (m.message == WM_MOUSEWHEEL && n >= 0) {
                    Panneau& p = *s.pile[n];
                    int max = p.contenuH - p.h, d = std::clamp(p.defil - GET_WHEEL_DELTA_WPARAM(m.wParam) * s.px(60) / 120, 0, std::max(0, max));
                    if (d != p.defil) { fermerJusqua(s, n + 1); p.defil = d; p.sale = true; s.dernier.x = -31999; }
                }
                continue;  // les autres fenêtres ne doivent pas réagir au survol
            }
            if (m.message == WM_KEYDOWN || m.message == WM_SYSKEYDOWN) { touche(s, m.wParam); if (!s.fini) TranslateMessage(&m); continue; }
            if (m.message == WM_CHAR || m.message == WM_SYSCHAR) { caractere(s, (wchar_t)m.wParam); continue; }
            if (m.message == WM_KEYUP || m.message == WM_SYSKEYUP) continue;
            DispatchMessageW(&m);
        }
        if (s.fini) break;
        POINT pt;
        if (GetCursorPos(&pt)) {
            souris(s, pt);
            bool tape, e = boutonEnfonce(&tape);
            if ((tape || (e && !enfonceAvant)) && niveauSous(s, pt) < 0) {
                HWND w = WindowFromPoint(pt);
                if (GetWindowThreadProcessId(w, nullptr) != moi) break;  // clic dans un autre logiciel
            }
            enfonceAvant = e;
        }
        // Alt+Tab, touche Windows, autre fenêtre qui passe devant
        HWND av = GetForegroundWindow();
        if (av != premier) {
            if (GetTickCount64() - s.debut < (s.interne ? 2500u : 200u) || !av) premier = av;
            else if (GetWindowThreadProcessId(av, nullptr) != moi) break;
        }
        // sous-menus : ouverture et fermeture avec un petit délai
        if (s.survolNiveau >= 0 && s.survolNiveau < (int)s.pile.size() && GetTickCount64() - s.survolDepuis > (ULONGLONG)s.reg.delai) {
            Panneau& p = *s.pile[s.survolNiveau];
            if (s.survolElement >= 0 && p.ouvert != s.survolElement) {
                if (p.el[s.survolElement].sous && !p.el[s.survolElement].grise()) { if (!ouvrirSous(s, s.survolNiveau, s.survolElement, false)) s.survolNiveau = -1; }
                else if ((int)s.pile.size() > s.survolNiveau + 1) fermerJusqua(s, s.survolNiveau + 1);
            }
        }
        bouge = animer(s);
    }
}

static HFONT creerPolice(const LOGFONTW& base, int haut, int poids, const wchar_t* nom = nullptr) {
    LOGFONTW f = base;
    f.lfHeight = -haut;
    f.lfWidth = 0;
    f.lfWeight = poids;
    f.lfQuality = ANTIALIASED_QUALITY;
    if (nom) { lstrcpynW(f.lfFaceName, nom, LF_FACESIZE); f.lfCharSet = DEFAULT_CHARSET; }
    return CreateFontIndirectW(&f);
}
static bool policeExiste(const wchar_t* nom) {
    HDC dc = GetDC(nullptr);
    LOGFONTW f{};
    f.lfCharSet = DEFAULT_CHARSET;
    lstrcpynW(f.lfFaceName, nom, LF_FACESIZE);
    bool ok = false;
    EnumFontFamiliesExW(dc, &f, [](const LOGFONTW*, const TEXTMETRICW*, DWORD, LPARAM l) -> int { *(bool*)l = true; return 0; }, (LPARAM)&ok, 0);
    ReleaseDC(nullptr, dc);
    return ok;
}

using SystemParametersInfoW_t = decltype(&SystemParametersInfoW);
static SystemParametersInfoW_t SystemParametersInfoW_Orig = SystemParametersInfoW;

// Cas où l'on laisse Windows faire
static bool laisserWindows(HMENU menu, UINT f, HWND w) {
    if (!g_menus || g_arret) return true;
    if (g_ctrl && GetAsyncKeyState(VK_CONTROL) < 0) return true;
    if ((f & TPM_RECURSE) || !IsMenu(menu) || GetMenuItemCount(menu) < 0 || !IsWindow(w) || GetWindowThreadProcessId(w, nullptr) != GetCurrentThreadId()) return true;
    BOOL lecteur = FALSE;
    SystemParametersInfoW_Orig(SPI_GETSCREENREADER, 0, &lecteur, 0);
    HIGHCONTRASTW hc{};
    hc.cbSize = sizeof hc;
    SystemParametersInfoW_Orig(SPI_GETHIGHCONTRAST, sizeof hc, &hc, 0);
    if (lecteur || (hc.dwFlags & HCF_HIGHCONTRASTON)) return true;
    for (int i = 0, n = GetMenuItemCount(menu); i < n; i++) {  // menus à colonnes
        MENUITEMINFOW m{};
        m.cbSize = sizeof m;
        m.fMask = MIIM_FTYPE;
        if (GetMenuItemInfoW(menu, i, TRUE, &m) && (m.fType & (MFT_MENUBREAK | MFT_MENUBARBREAK))) return true;
    }
    return false;
}

static void preparerPolices(Session& s) {
    NONCLIENTMETRICSW nm{};
    nm.cbSize = sizeof nm;
    SystemParametersInfoW_Orig(SPI_GETNONCLIENTMETRICS, sizeof nm, &nm, 0);
    int corps = s.px((float)s.reg.texte);
    const wchar_t* nom = s.reg.police == L"windows" || !policeExiste(s.reg.police.c_str()) ? nullptr : s.reg.police.c_str();
    s.police = creerPolice(nm.lfMenuFont, corps, s.reg.gras ? FW_SEMIBOLD : FW_NORMAL, nom);
    s.gras = creerPolice(nm.lfMenuFont, corps, s.reg.gras ? FW_BOLD : FW_SEMIBOLD, nom);
    const wchar_t* sy = policeExiste(L"Segoe Fluent Icons") ? L"Segoe Fluent Icons" : policeExiste(L"Segoe MDL2 Assets") ? L"Segoe MDL2 Assets" : nullptr;
    if (sy) s.symboles = creerPolice(nm.lfMenuFont, s.px(15), FW_NORMAL, sy);
    else s.reg.icones = false;
}

static BOOL montrerMenu(HMENU menu, UINT f, int x, int y, HWND w, const RECT* eviter, const Reglages* force = nullptr) {
    Session s;
    s.reg = force ? *force : reglages();
    s.interne = force != nullptr;
    s.pal = palette(s.reg);
    s.proprietaire = w;
    s.racine = menu;
    s.drapeaux = f;
    s.debut = GetTickCount64();
    POINT pt{x, y};
    UINT dx = 96, dy = 96;
    GetDpiForMonitor(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), MDT_EFFECTIVE_DPI, &dx, &dy);
    s.ech = std::clamp(dx / 96.f, 1.f, 5.f);
    preparerPolices(s);

    t_session = &s;
    if (s.notifier()) {
        SendMessageW(w, WM_ENTERMENULOOP, TRUE, 0);
        SendMessageW(w, WM_INITMENU, (WPARAM)menu, 0);
    }
    if (ouvrirPanneau(s, menu, 0, pt, nullptr, eviter)) boucle(s);
    fermerJusqua(s, 0);
    bool ok = s.menuChoisi != nullptr;
    if (s.notifier() && IsWindow(w)) {
        SendMessageW(w, WM_MENUSELECT, MAKEWPARAM(0, 0xFFFF), 0);
        SendMessageW(w, WM_EXITMENULOOP, TRUE, 0);
    }
    t_session = nullptr;
    for (HFONT h : {s.police, s.gras, s.symboles}) if (h) DeleteObject(h);
    if (f & TPM_RETURNCMD) return ok ? (BOOL)s.choisi.id : 0;
    if (ok && IsWindow(w)) {
        MENUINFO mi{};
        mi.cbSize = sizeof mi;
        mi.fMask = MIM_STYLE;
        GetMenuInfo(menu, &mi);
        if (mi.dwStyle & MNS_NOTIFYBYPOS) PostMessageW(w, WM_MENUCOMMAND, s.choisi.pos, (LPARAM)s.menuChoisi);
        else PostMessageW(w, WM_COMMAND, MAKEWPARAM(s.choisi.id, 0), 0);
    }
    return TRUE;
}

static BOOL essayer(HMENU menu, UINT f, int x, int y, HWND w, const RECT* eviter, BOOL& r) {
    if (t_session) {  // un menu est déjà ouvert sur ce fil : même réponse que Windows
        SetLastError(ERROR_POPUP_ALREADY_ACTIVE);
        r = FALSE;
        return TRUE;
    }
    g_sessions++;
    BOOL fait = !laisserWindows(menu, f, w);
    if (fait) r = montrerMenu(menu, f, x, y, w, eviter);
    g_sessions--;
    return fait;
}

using TrackPopupMenu_t = decltype(&TrackPopupMenu);
static TrackPopupMenu_t TrackPopupMenu_Orig;
static BOOL WINAPI TrackPopupMenu_Hook(HMENU menu, UINT f, int x, int y, int res, HWND w, const RECT* rc) {
    BOOL r;
    if (essayer(menu, f, x, y, w, nullptr, r)) return r;
    return TrackPopupMenu_Orig(menu, f, x, y, res, w, rc);
}
using TrackPopupMenuEx_t = decltype(&TrackPopupMenuEx);
static TrackPopupMenuEx_t TrackPopupMenuEx_Orig;
static BOOL WINAPI TrackPopupMenuEx_Hook(HMENU menu, UINT f, int x, int y, HWND w, LPTPMPARAMS t) {
    BOOL r;
    if (essayer(menu, f, x, y, w, t ? &t->rcExclude : nullptr, r)) return r;
    return TrackPopupMenuEx_Orig(menu, f, x, y, w, t);
}
using EndMenu_t = decltype(&EndMenu);
static EndMenu_t EndMenu_Orig;
static BOOL WINAPI EndMenu_Hook() {
    if (t_session) { t_session->fini = true; return TRUE; }
    return EndMenu_Orig();
}

// ------------------------------------------------- Menu classique (Windows 11)

using IUnknown_QueryService_t = HRESULT(WINAPI*)(IUnknown*, REFGUID, REFIID, void**);
static IUnknown_QueryService_t IUnknown_QueryService_Orig;
static HRESULT WINAPI IUnknown_QueryService_Hook(IUnknown* o, REFGUID service, REFIID iid, void** pp) {
    static const GUID presentateur = {0xb306c5b1, 0xb4f2, 0x473c, {0xb6, 0xff, 0x70, 0x1b, 0x24, 0x6c, 0xe2, 0xd2}};
    static const GUID v1 = {0x706461d1, 0xac5f, 0x4730, {0xbf, 0xe3, 0xca, 0xc6, 0xca, 0xd5, 0xef, 0x5e}};
    static const GUID v2 = {0x37a472f7, 0x63cf, 0x4ccf, {0xa8, 0x8b, 0x52, 0x31, 0xa3, 0xc7, 0xd8, 0xb6}};
    if (g_classique && IsEqualGUID(service, presentateur) && (IsEqualGUID(iid, v1) || IsEqualGUID(iid, v2)) && !(g_ctrl && GetAsyncKeyState(VK_CONTROL) < 0)) {
        if (pp) *pp = nullptr;
        return E_FAIL;
    }
    return IUnknown_QueryService_Orig(o, service, iid, pp);
}

// L'Explorateur habille ses menus lui-même, sauf si un lecteur d'écran est signalé.
// On le signale à lui seul, pour récupérer des menus standard avec leurs vraies icônes.
static BOOL WINAPI SystemParametersInfoW_Hook(UINT a, UINT u, PVOID p, UINT f) {
    if (a == SPI_GETSCREENREADER && p && g_menus && !(g_ctrl && GetAsyncKeyState(VK_CONTROL) < 0)) {
        *(BOOL*)p = TRUE;
        return TRUE;
    }
    return SystemParametersInfoW_Orig(a, u, p, f);
}

// ----------------------------------------------------------------- Fenêtres

enum { ATTR_SOMBRE = 20, ATTR_COINS = 33, ATTR_LISERE = 34, ATTR_TITRE = 35, ATTR_TEXTE = 36, ATTR_MATIERE = 38 };
// Réglage « coins » (1 arrondis, 2 petits arrondis, 3 carrés) vers les valeurs de Windows
static DWORD valeurCoins(int c) { return c == 1 ? 2 : c == 2 ? 3 : c == 3 ? 1 : 0; }
static DWORD texteTitre(COLORREF c) { return GetRValue(c) * .299f + GetGValue(c) * .587f + GetBValue(c) * .114f > 140 ? RGB(20, 22, 28) : RGB(255, 255, 255); }
using DwmSetWindowAttribute_t = decltype(&DwmSetWindowAttribute);
static DwmSetWindowAttribute_t DwmSetWindowAttribute_Orig = DwmSetWindowAttribute;
static const wchar_t kProp[] = L"WinShift";  // garde l'état d'origine du mode sombre

static void attribut(HWND h, DWORD a, DWORD v) { DwmSetWindowAttribute_Orig(h, a, &v, sizeof v); }

static bool fenetreNormale(HWND h) {
    LONG st = GetWindowLongW(h, GWL_STYLE), ex = GetWindowLongW(h, GWL_EXSTYLE);
    return (st & WS_CAPTION) == WS_CAPTION && !(st & WS_CHILD) && !(ex & WS_EX_TOOLWINDOW) && (!(ex & WS_EX_LAYERED) || GetPropW(h, L"WinShiftOpacite"));  // transparente, mais par nos soins
}

static void styler(HWND h, const Reglages& r) {
    if (!fenetreNormale(h)) return;
    HANDLE marque = GetPropW(h, kProp);
    if (!r.fenetres && !marque) return;
    if (!marque) {
        BOOL s = FALSE;
        DwmGetWindowAttribute(h, ATTR_SOMBRE, &s, sizeof s);
        SetPropW(h, kProp, marque = (HANDLE)(ULONG_PTR)(s ? 2 : 1));
    }
    bool on = r.fenetres;
    attribut(h, ATTR_COINS, on ? valeurCoins(r.coins) : 0);
    attribut(h, ATTR_TITRE, on && r.titre ? (DWORD)r.couleurTitre : 0xFFFFFFFF);
    attribut(h, ATTR_TEXTE, on && r.titre ? texteTitre(r.couleurTitre) : 0xFFFFFFFF);
    attribut(h, ATTR_LISERE, on && r.lisere ? (DWORD)r.couleurLisere : 0xFFFFFFFF);
    attribut(h, ATTR_MATIERE, on ? r.matiere : 0);
    attribut(h, ATTR_SOMBRE, (on && r.sombre) || marque == (HANDLE)2);
    if (!on) RemovePropW(h, kProp);
}
static void stylerTout(const Reglages& r) {
    EnumWindows([](HWND h, LPARAM l) -> BOOL {
        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        if (pid == GetCurrentProcessId()) styler(h, *(const Reglages*)l);
        return TRUE;
    }, (LPARAM)&r);
}

using CreateWindowExW_t = decltype(&CreateWindowExW);
static CreateWindowExW_t CreateWindowExW_Orig;
static HWND WINAPI CreateWindowExW_Hook(DWORD ex, LPCWSTR c, LPCWSTR n, DWORD st, int x, int y, int l, int h, HWND p, HMENU m, HINSTANCE i, LPVOID d) {
    HWND w = CreateWindowExW_Orig(ex, c, n, st, x, y, l, h, p, m, i, d);
    if (w && !(st & WS_CHILD) && !g_arret) {
        DWORD e = GetLastError();
        styler(w, reglages());
        SetLastError(e);
    }
    return w;
}
// Un logiciel qui règle lui-même ces attributs ne doit pas défaire les choix de l'utilisateur
static HRESULT WINAPI DwmSetWindowAttribute_Hook(HWND h, DWORD a, LPCVOID v, DWORD t) {
    if (!g_arret && v && t == 4 && (a == ATTR_COINS || a == ATTR_LISERE || a == ATTR_TITRE || a == ATTR_TEXTE || a == ATTR_MATIERE || a == ATTR_SOMBRE) && GetPropW(h, kProp)) {
        Reglages r = reglages();
        DWORD n = *(const DWORD*)v;
        if (a == ATTR_COINS && r.coins) n = valeurCoins(r.coins);
        if (a == ATTR_TITRE && r.titre) n = r.couleurTitre;
        if (a == ATTR_TEXTE && r.titre) n = texteTitre(r.couleurTitre);
        if (a == ATTR_LISERE && r.lisere) n = r.couleurLisere;
        if (a == ATTR_MATIERE && r.matiere) n = r.matiere;
        if (a == ATTR_SOMBRE) {
            SetPropW(h, kProp, (HANDLE)(ULONG_PTR)(n ? 2 : 1));
            if (r.sombre) n = TRUE;
        }
        return DwmSetWindowAttribute_Orig(h, a, &n, sizeof n);
    }
    return DwmSetWindowAttribute_Orig(h, a, v, t);
}

// ----------------------------------------------------------------- Windhawk

static LRESULT CALLBACK procMenu(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (m == WM_SETCURSOR) { SetCursor(LoadCursorW(nullptr, IDC_ARROW)); return TRUE; }
    return DefWindowProcW(h, m, w, l);
}

static bool enregistrerClasse() {
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)procMenu, &g_module);
    WNDCLASSEXW c{};
    c.cbSize = sizeof c;
    c.lpfnWndProc = procMenu;
    c.hInstance = g_module;
    c.lpszClassName = kClasse;
    return RegisterClassExW(&c) != 0;
}

BOOL Wh_ModInit() {
    chargerReglages();
    wchar_t exe[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    const wchar_t* nom = wcsrchr(exe, L'\\');
    g_explorateur = lstrcmpiW(nom ? nom + 1 : exe, L"explorer.exe") == 0;

    if (!enregistrerClasse()) return FALSE;

    WindhawkUtils::SetFunctionHook(TrackPopupMenu, TrackPopupMenu_Hook, &TrackPopupMenu_Orig);
    WindhawkUtils::SetFunctionHook(TrackPopupMenuEx, TrackPopupMenuEx_Hook, &TrackPopupMenuEx_Orig);
    WindhawkUtils::SetFunctionHook(EndMenu, EndMenu_Hook, &EndMenu_Orig);
    WindhawkUtils::SetFunctionHook(CreateWindowExW, CreateWindowExW_Hook, &CreateWindowExW_Orig);
    WindhawkUtils::SetFunctionHook(DwmSetWindowAttribute, DwmSetWindowAttribute_Hook, &DwmSetWindowAttribute_Orig);
    if (g_explorateur) {
        WindhawkUtils::SetFunctionHook(SystemParametersInfoW, SystemParametersInfoW_Hook, &SystemParametersInfoW_Orig);
        HMODULE sh = LoadLibraryExW(L"shcore.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        auto q = sh ? (IUnknown_QueryService_t)(void*)GetProcAddress(sh, "IUnknown_QueryService") : nullptr;
        if (q) WindhawkUtils::SetFunctionHook(q, IUnknown_QueryService_Hook, &IUnknown_QueryService_Orig);
        else Wh_Log(L"IUnknown_QueryService introuvable");
    }
    return TRUE;
}

void Wh_ModAfterInit() { stylerTout(reglages()); }

void Wh_ModSettingsChanged() {
    chargerReglages();
    stylerTout(reglages());
}

void Wh_ModBeforeUninit() {
    g_arret = true;
    Reglages r = reglages();
    r.fenetres = false;
    stylerTout(r);
}

void Wh_ModUninit() {
    for (int i = 0; g_sessions > 0 && i < 500; i++) Sleep(10);  // un menu encore ouvert se ferme d'abord
    UnregisterClassW(kClasse, g_module);
}
