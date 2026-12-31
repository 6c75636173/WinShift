// Verre de la barre : des formes qui se bombent et se rejoignent comme des gouttes. Inclus par barre.cpp.
#pragma once

struct Elastique {  // comme Ressort, avec un léger dépassement avant de se poser
    float x = 0, v = 0;
    bool avancer(float but, float dt, float raideur, float frein) {
        if (x == but && v == 0) return false;
        int n = std::max(1, (int)std::ceil(dt / .004f));
        for (int i = 0; i < n; i++) { v += (raideur * raideur * (but - x) - 2 * frein * raideur * v) * dt / n; x += v * dt / n; }
        if (std::fabs(x - but) < .0022f && std::fabs(v) < .05f) { x = but; v = 0; }
        return true;
    }
    void poser(float a) { x = a; v = 0; }
};
static float melanger(float a, float b, float t) { return a + (b - a) * t; }
static uint32_t moyenne(uint32_t a, uint32_t b, float t) {  // passe d'une couleur à l'autre
    uint32_t k = (uint32_t)std::clamp((int)(t * 256), 0, 256), n = 256 - k;
    return ((((a & 0xFF00FF) * n + (b & 0xFF00FF) * k) >> 8) & 0xFF00FF) | (((a >> 8 & 0xFF00FF) * n + (b >> 8 & 0xFF00FF) * k) & 0xFF00FF00);
}
static float marche(float a, float b, float x) { x = std::clamp((x - a) / (b - a), 0.f, 1.f); return x * x * (3 - 2 * x); }

// Partage un calcul par lignes entre plusieurs cœurs : sur un écran 4K, une image de panneau compte un million de points.
// L'appelant fait sa part et n'attend que les dernières lignes ; les fils viennent de la réserve de Windows, qui les rend après usage.
template <class F> static void parBandes(int y0, int y1, int points, F f) {
    static const int coeurs = [] { SYSTEM_INFO s; GetSystemInfo(&s); return (int)s.dwNumberOfProcessors; }();
    int n = std::clamp(std::min(coeurs / 2, points / 50000), 1, 4);
    if (n < 2) { f(y0, y1); return; }
    struct Tour { F* f; int fin, pas; std::atomic<int> y; } t{&f, y1, std::max(8, (y1 - y0) / (n * 3)), {y0}};
    auto part = [](PTP_CALLBACK_INSTANCE, PVOID p, PTP_WORK) { Tour& t = *(Tour*)p; for (int a; (a = t.y.fetch_add(t.pas)) < t.fin;) (*t.f)(a, std::min(a + t.pas, t.fin)); };
    PTP_WORK w = CreateThreadpoolWork(part, &t, nullptr);
    if (w) for (int i = 1; i < n; i++) SubmitThreadpoolWork(w);
    part(nullptr, &t, nullptr);
    if (w) { WaitForThreadpoolWorkCallbacks(w, TRUE); CloseThreadpoolWork(w); }
}
struct Forme {  // rectangle arrondi, en pixels de l'écran
    float x = 0, y = 0, l = 0, h = 0, r = 0, op = .7f;
    COLORREF teinte = 0;
    const std::vector<float>* bosse = nullptr;  // hauteur ajoutée au-dessus, colonne par colonne à partir de x
};
struct Fond { const Image* im; int x, y; };  // image floutée et sa place à l'écran

// Distance signée au bord d'une forme, et direction vers l'extérieur
static float distForme(const Forme& f, float X, float Y, float& nx, float& ny) {
    float px = X - f.x, py = Y - f.y, moitie = f.h / 2;
    if (f.bosse && py < moitie && !f.bosse->empty()) {
        int n = (int)f.bosse->size(), i = std::clamp((int)px, 0, n - 1);
        float b = (*f.bosse)[i];
        if (b > .01f) {
            float pente = ((*f.bosse)[std::min(i + 1, n - 1)] - (*f.bosse)[std::max(i - 1, 0)]) / 2, s = moitie / (moitie + b);
            float d = distance(px, (py + b) * s, f.l, f.h, f.r, &nx, &ny);
            nx += ny * pente * moitie * (moitie - py) / ((moitie + b) * (moitie + b));
            ny *= s;
            float g = std::max(.2f, std::sqrt(nx * nx + ny * ny));
            nx /= g; ny /= g;
            return d / g;
        }
    }
    return distance(px, py, f.l, f.h, f.r, &nx, &ny);
}
// Partie de la ligne Y assez loin des bords pour n'être que du verre uni
static bool profond(const Forme& f, float Y, float bande, int& a, int& b) {
    float py = std::min(Y - f.y, f.y + f.h - Y), dx = f.l / 2 - bande;
    if (py < bande || dx <= 0) return false;
    if (py < f.r) {
        float R = f.r - bande, dy = f.r - py;
        dx = R > dy ? f.l / 2 - f.r + std::sqrt(R * R - dy * dy) : f.l / 2 - std::max(f.r, bande);
        if (R <= dy) return false;
    }
    a = (int)std::ceil(f.x + f.l / 2 - dx);
    b = (int)std::floor(f.x + f.l / 2 + dx);
    return b > a;
}
// Peint une forme, ou deux formes réunies en douceur (« k » : largeur du raccord), par-dessus ce qui est déjà dans « im ».
// « ox, oy » : place de l'image à l'écran. Hors du bord, tout se calcule d'un bloc.
// « cou » : filet de verre qui relie encore les deux formes quand elles s'éloignent
static void peindreVerre(Image& im, int ox, int oy, const Fond& fond, const Forme* f, int n, float k, float e, const Reglages& r, const Forme* cou = nullptr) {
    if (!fond.im || !fond.im->l) return;
    const float bande = 13 * e, force = r.liquide / 100.f * 26 * e, bord = r.lisereMenu / 50.f, portee = 13 * e, noir = r.ombre ? r.ombreForce * .0062f : 0, sat = 1 + r.saturation / 100.f;
    const Image& F = *fond.im;
    float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f, bosse = 0;
    for (int i = 0; i < n; i++) {
        if (f[i].bosse) for (float b : *f[i].bosse) bosse = std::max(bosse, b);
        bx0 = std::min(bx0, f[i].x); by0 = std::min(by0, f[i].y - bosse); bx1 = std::max(bx1, f[i].x + f[i].l); by1 = std::max(by1, f[i].y + f[i].h);
    }
    int x0 = std::max(0, (int)(bx0 - portee) - ox), x1 = std::min(im.l, (int)(bx1 + portee) + 2 - ox), y0 = std::max(0, (int)(by0 - portee) - oy), y1 = std::min(im.h, (int)(by1 + portee) + 2 - oy);
    if (x0 >= x1 || y0 >= y1) return;
    bool memeTeinte = n < 2 || (f[0].teinte == f[1].teinte && std::fabs(f[0].op - f[1].op) < .004f);
    auto couleur = [](COLORREF c) { return _mm_set_ps(0, GetRValue(c), GetGValue(c), GetBValue(c)); };
    const __m128 ZERO = _mm_setzero_ps(), PLEIN = _mm_set1_ps(255), SAT = _mm_set1_ps(sat), GRIS_ = _mm_set_ps(0, .299f, .587f, .114f);
    __m128 T[2], O[2];
    for (int i = 0; i < 2; i++) { const Forme& g = f[std::min(i, n - 1)]; O[i] = _mm_set1_ps(g.op); T[i] = _mm_mul_ps(couleur(g.teinte), O[i]); }
    auto teinter = [&](uint32_t q, float w, float a) {
        __m128i z = _mm_setzero_si128();
        __m128 v = _mm_cvtepi32_ps(_mm_unpacklo_epi16(_mm_unpacklo_epi8(_mm_cvtsi32_si128((int)q), z), z)), t = T[0], o = O[0];
        if (w < 1) { __m128 W = _mm_set1_ps(w), U = _mm_set1_ps(1 - w); t = _mm_add_ps(_mm_mul_ps(T[0], W), _mm_mul_ps(T[1], U)); o = _mm_add_ps(_mm_mul_ps(O[0], W), _mm_mul_ps(O[1], U)); }
        if (sat != 1) {
            __m128 g = _mm_mul_ps(v, GRIS_);
            g = _mm_add_ps(g, _mm_movehl_ps(g, g));
            g = _mm_add_ss(g, _mm_shuffle_ps(g, g, 1));
            g = _mm_shuffle_ps(g, g, 0);
            v = _mm_min_ps(_mm_max_ps(_mm_add_ps(g, _mm_mul_ps(_mm_sub_ps(v, g), SAT)), ZERO), PLEIN);
        }
        v = _mm_add_ps(_mm_mul_ps(v, _mm_sub_ps(_mm_set1_ps(1), o)), t);
        if (a > 0) v = _mm_add_ps(v, _mm_mul_ps(_mm_sub_ps(PLEIN, v), _mm_set1_ps(a)));
        __m128i i = _mm_cvtps_epi32(v);
        i = _mm_packs_epi32(i, i);
        return ((uint32_t)_mm_cvtsi128_si32(_mm_packus_epi16(i, i)) & 0xFFFFFF) | 0xFF000000;
    };
    // Version entière pour le plein milieu : quatre pixels à la fois
    auto uni = [&](int q, uint32_t* o, const uint32_t* s, int nb) {
        int A = (int)((1 - f[q].op) * 256 + .5f);
        auto t = [&](int c) { return (short)(int)(c * f[q].op * 256 + 128); };
        const __m128i a = _mm_set1_epi16((short)A), z = _mm_setzero_si128(), opaque = _mm_set1_epi32((int)0xFF000000);
        const __m128i b = _mm_set_epi16(0, t(GetRValue(f[q].teinte)), t(GetGValue(f[q].teinte)), t(GetBValue(f[q].teinte)), 0, t(GetRValue(f[q].teinte)), t(GetGValue(f[q].teinte)), t(GetBValue(f[q].teinte)));
        int i = 0;
        if (sat == 1) for (; i + 4 <= nb; i += 4) {
            __m128i v = _mm_loadu_si128((const __m128i*)(s + i));
            __m128i u = _mm_srli_epi16(_mm_add_epi16(_mm_mullo_epi16(_mm_unpacklo_epi8(v, z), a), b), 8), w = _mm_srli_epi16(_mm_add_epi16(_mm_mullo_epi16(_mm_unpackhi_epi8(v, z), a), b), 8);
            _mm_storeu_si128((__m128i*)(o + i), _mm_or_si128(_mm_packus_epi16(u, w), opaque));
        }
        for (; i < nb; i++) o[i] = teinter(s[i], q ? 0.f : 1.f, 0);
    };
    const float kc = 15 * e;
    parBandes(y0, y1, (x1 - x0) * (y1 - y0), [&](int j0, int j1) {
    for (int j = j0; j < j1; j++) {
        float Y = oy + j + .5f;
        const bool avecCou = cou && Y > cou->y - kc && Y < cou->y + cou->h + kc;
        int sa = im.l, sb = im.l, sq = 0;  // tronçon uni de la ligne
        if (memeTeinte) for (int q = 0; q < n; q++) {
            int a, b;
            if (profond(f[q], Y, bande, a, b)) { a = std::clamp(a - ox, x0, x1); b = std::clamp(b - ox, x0, x1); if (b - a > (sa < im.l ? sb - sa : 0)) { sa = a; sb = b; sq = q; } }
        }
        uint32_t* o = &im.p[(size_t)j * im.l];
        const int fy = std::clamp(oy + j - fond.y, 0, F.h - 1);
        for (int i = x0; i < x1; i++) {
            if (i == sa && sb > sa) {
                const uint32_t* s = &F.p[(size_t)fy * F.l];
                int g = ox + sa - fond.x, nb = sb - sa;
                if (g >= 0 && g + nb <= F.l) uni(sq, o + sa, s + g, nb);
                else for (int c = 0; c < nb; c++) o[sa + c] = teinter(s[std::clamp(g + c, 0, F.l - 1)], sq ? 0.f : 1.f, 0);
                i = sb;
                if (i >= x1) break;
            }
            float X = ox + i + .5f, nx, ny, d = distForme(f[0], X, Y, nx, ny), w = 1;
            if (n > 1) {
                float mx, my, d2 = distForme(f[1], X, Y, mx, my);
                w = k > .01f ? std::clamp(.5f + .5f * (d2 - d) / k, 0.f, 1.f) : d <= d2 ? 1.f : 0.f;
                nx = melanger(mx, nx, w); ny = melanger(my, ny, w);
                d = melanger(d2, d, w) - std::max(k, 0.f) * w * (1 - w);
                if (w > 0 && w < 1) { float g = std::max(.05f, std::sqrt(nx * nx + ny * ny)); nx /= g; ny /= g; }
            }
            if (avecCou && X > cou->x - 2 * kc && X < cou->x + cou->l + 2 * kc) {
                float mx, my, dc = distForme(*cou, X, Y, mx, my), h = std::clamp(.5f + .5f * (d - dc) / kc, 0.f, 1.f);
                if (h > 0) {
                    d = melanger(d, dc, h) - kc * h * (1 - h);
                    nx = melanger(nx, mx, h); ny = melanger(ny, my, h);
                    float g = std::max(.05f, std::sqrt(nx * nx + ny * ny));
                    nx /= g; ny /= g;
                }
            }
            if (d >= portee) continue;
            float c = couverture(d);
            if (c < 1 && noir > 0) { float t = 1 - std::max(d, 0.f) / portee; o[i] = poser(o[i], pre(RGB(0, 0, 0), noir * t * t * (.7f + .3f * ny))); }
            if (c <= 0) continue;
            float dx = 0, dy = 0;
            if (force > 0 && d > -bande) { float t = 1 + std::min(d, 0.f) / bande; t *= t * force; dx = -nx * t; dy = -ny * t; }  // le bord agit comme une lentille
            float lis = std::clamp(1.4f * e + d, 0.f, 1.f), g = std::clamp(1 + d / (11 * e), 0.f, 1.f);
            float a = std::min(1.f, bord * (lis * (.215f + .03f * std::fabs(ny) + .09f * std::max(0.f, ny)) + g * g * .055f));
            uint32_t v = teinter(F.p[(size_t)std::clamp((int)(oy + j + dy + .5f) - fond.y, 0, F.h - 1) * F.l + std::clamp((int)(ox + i + dx + .5f) - fond.x, 0, F.l - 1)], w, a);
            o[i] = c >= 1 ? v : poser(o[i], estomper(v, c));
        }
    }
    });
}
// Petite plaque de verre sous une icône : claire en haut, reflet sur le bord, ombre douce dessous
static void tuile(Image& im, float x, float y, float l, float force, float e, const Palette& pal, float op = 1) {
    if (l < 3 || op <= 0) return;
    const float r = l * .27f, om = 4 * e, base = pal.clair ? .55f : 1.f;
    const COLORREF c = RGB(255, 255, 255);
    int i0 = std::max(0, (int)(x - om)), i1 = std::min(im.l, (int)(x + l + om) + 1), marge = (int)std::ceil(r) + 1;
    int m0 = (int)x + marge, m1 = (int)(x + l) - marge;
    for (int j = std::max(0, (int)(y - om)); j < std::min(im.h, (int)(y + l + om * 1.6f) + 1); j++) {
        float py = j + .5f - y, v = std::clamp(py / l, 0.f, 1.f), corps = melanger(.20f, .085f, v) * force * op, reflet = melanger(.34f, .13f, v) * op;
        uint32_t* o = &im.p[(size_t)j * im.l];
        auto point = [&](float px, uint32_t& a, uint32_t& b) {
            float d = distance(px, py, l, l, r), k = couverture(d);
            a = b = 0;
            if (k < 1) { float s = distance(px, py - 1.6f * e, l, l, r); if (s < om) a = pre(RGB(0, 0, 0), .30f * base * op * (1 - std::max(0.f, s) / om) * (1 - std::max(0.f, s) / om) * (1 - k)); }
            if (k > 0) b = pre(c, k * std::min(1.f, corps + reflet * std::clamp(1.15f * e + d, 0.f, 1.f)));
        };
        uint32_t a, b;
        for (int i = i0; i < i1; i++) {
            if (i == m0 && m1 > m0) {
                point(l / 2, a, b);
                if (a || b) for (; i < m1; i++) { if (i < 0 || i >= im.l) continue; if (a) o[i] = poser(o[i], a); if (b) o[i] = poser(o[i], b); }
                i = std::max(i, m1);
                if (i >= i1) break;
            }
            point(i + .5f - x, a, b);
            if (a) o[i] = poser(o[i], a);
            if (b) o[i] = poser(o[i], b);
        }
    }
}
