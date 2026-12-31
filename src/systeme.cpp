// Briques système de la barre : images, icônes, volume, musique, appel Discord, fond d'écran.
#include <initguid.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <audiopolicy.h>
#include <shobjidl.h>
#include <propsys.h>
#include <propvarutil.h>
#include <wincodec.h>
#include <roapi.h>
#include <winstring.h>
#include <asyncinfo.h>
#include <shcore.h>

template <class T> struct Com {  // pointeur COM minimal
    T* p = nullptr;
    Com() = default;
    Com(const Com& o) : p(o.p) { if (p) p->AddRef(); }
    Com(Com&& o) noexcept : p(o.p) { o.p = nullptr; }
    ~Com() { if (p) p->Release(); }
    Com& operator=(Com o) { std::swap(p, o.p); return *this; }
    T* operator->() const { return p; }
    operator T*() const { return p; }
    T** operator&() { if (p) { p->Release(); p = nullptr; } return &p; }
    void** v() { return (void**)&*this; }
};
#define IIDP(x) __uuidof(*(x).p), (x).v()

#include "travail.cpp"
#include "luminosite.cpp"

static const PROPERTYKEY kAumid = {{0x9F4C2855, 0x9F79, 0x4B39, {0xA8, 0xD0, 0xE1, 0xD4, 0x2D, 0xE1, 0xD5, 0xF3}}, 5};
static const PROPERTYKEY kDescription = {{0x0CEF7D53, 0xFA64, 0x11D1, {0xA2, 0x03, 0x00, 0x00, 0xF8, 0x1F, 0xED, 0xEE}}, 3};

// ------------------------------------------------------------------ Images
static void collerDirect(Image& d, const Image& s, int x, int y, float a = 1) {  // même taille, au pixel près
    for (int j = std::max(0, -y); j < std::min(s.h, d.h - y); j++) {
        const uint32_t* q = &s.p[(size_t)j * s.l];
        uint32_t* o = &d.p[(size_t)(y + j) * d.l] + x;
        for (int i = std::max(0, -x); i < std::min(s.l, d.l - x); i++) if (q[i]) o[i] = poser(o[i], a < 1 ? estomper(q[i], a) : q[i]);
    }
}
static void collerLisse(Image& d, const Image& s, float x, float y, float cote, float a = 1, float ray = 0) {
    if (!s.l || cote < 1 || a <= 0) return;
    float k = s.l / cote;
    if (ray <= 0 && std::fabs(cote - s.l) < .02f) { collerDirect(d, s, (int)std::floor(x + .5f), (int)std::floor(y + .5f), a); return; }
    for (int j = std::max(0, (int)y); j < std::min(d.h, (int)std::ceil(y + cote)); j++)
        for (int i = std::max(0, (int)x); i < std::min(d.l, (int)std::ceil(x + cote)); i++) {
            float u = i + .5f - x, v = j + .5f - y, f = a;
            if (u < 0 || v < 0 || u > cote || v > cote) continue;
            if (ray > 0) f *= couverture(distance(u, v, cote, cote, ray));
            uint32_t c;
            if (k > 1.6f) {  // forte réduction : moyenne de quatre points
                uint32_t q[4] = {bilineaire(s, (u - .25f) * k, (v - .25f) * k), bilineaire(s, (u + .25f) * k, (v - .25f) * k), bilineaire(s, (u - .25f) * k, (v + .25f) * k), bilineaire(s, (u + .25f) * k, (v + .25f) * k)};
                c = 0;
                for (int b = 0; b < 32; b += 8) { uint32_t t = 2; for (uint32_t z : q) t += (z >> b) & 255; c |= (t / 4) << b; }
            } else c = bilineaire(s, u * k, v * k);
            if (!c) continue;
            uint32_t& o = d.en(i, j);
            o = poser(o, f < 1 ? estomper(c, f) : c);
        }
}
// Rectangle arrondi, avec un liseré clair facultatif. Le milieu de chaque ligne, uniforme, est rempli d'un coup.
static void paveVers(uint32_t* bits, int L, int H, float x, float y, float l, float h, float r, COLORREF c, float a, float lisere = 0, float ech = 1) {
    if (l <= 0 || h <= 0 || (a <= 0 && lisere <= 0)) return;
    r = std::min(r, std::min(l, h) / 2);
    int i0 = std::max(0, (int)std::floor(x) - 1), i1 = std::min(L, (int)(x + l) + 2);
    float bord = std::max(r, lisere > 0 ? 1.2f * ech + 1 : 1.f) + 1;
    int m0 = std::clamp((int)std::ceil(x + bord), i0, i1), m1 = std::clamp((int)(x + l - bord), i0, i1);
    for (int j = std::max(0, (int)std::floor(y) - 1); j < std::min(H, (int)(y + h) + 2); j++) {
        uint32_t* o = bits + (size_t)j * L;
        auto point = [&](float px, uint32_t& p, uint32_t& q) {
            float t = distance(px, j + .5f - y, l, h, r), k = couverture(t);
            p = k > 0 && a > 0 ? pre(c, k * a) : 0;
            q = k > 0 && lisere > 0 ? pre(RGB(255, 255, 255), k * lisere * std::clamp(1.2f * ech + t, 0.f, 1.f)) : 0;
        };
        uint32_t p, q;
        for (int i = i0; i < i1; i++) {
            if (i == m0 && m1 > m0) {
                point(l / 2, p, q);
                if (p >> 24 == 255 && !q) std::fill(o + m0, o + m1, p);
                else if (p || q) for (; i < m1; i++) { if (p) o[i] = poser(o[i], p); if (q) o[i] = poser(o[i], q); }
                i = m1;
                if (i >= i1) break;
            }
            point(i + .5f - x, p, q);
            if (p) o[i] = poser(o[i], p);
            if (q) o[i] = poser(o[i], q);
        }
    }
}
static void pave(Image& d, float x, float y, float l, float h, float r, COLORREF c, float a, float lisere = 0, float ech = 1) { paveVers(d.p.data(), d.l, d.h, x, y, l, h, r, c, a, lisere, ech); }

// Textes : Windows ne dessine chaque mot qu'une fois. On garde sa forme, rognée au plus juste, et on la recolore à volonté.
struct Trace { int x = 0, y = 0, l = 0, h = 0; ULONGLONG vu = 0; HFONT f = nullptr; std::vector<uint8_t> a; };
static std::map<std::wstring, Trace> g_traces;
static std::map<std::pair<HFONT, std::wstring>, int> g_largeurs;
static void jeterPolice(HFONT& f) {
    if (!f) return;
    for (auto i = g_traces.begin(); i != g_traces.end();) i = i->second.f == f ? g_traces.erase(i) : std::next(i);
    for (auto i = g_largeurs.begin(); i != g_largeurs.end();) i = i->first.first == f ? g_largeurs.erase(i) : std::next(i);
    DeleteObject(f);
    f = nullptr;
}
static const Trace& tracer(const std::wstring& t, int l, int h, HFONT f, UINT o) {
    static ULONGLONG tour;
    std::wstring cle = t + L"\x1" + std::to_wstring((UINT_PTR)f) + L"/" + std::to_wstring(l) + L"/" + std::to_wstring(h) + L"/" + std::to_wstring(o);
    auto i = g_traces.find(cle);
    if (i != g_traces.end()) { i->second.vu = ++tour; return i->second; }
    if (g_traces.size() > 220) for (auto k = g_traces.begin(); k != g_traces.end();) k = k->second.vu + 150 < tour ? g_traces.erase(k) : std::next(k);
    Trace& r = g_traces[cle];
    r.f = f;
    r.vu = ++tour;
    Dib d(l, h);
    if (!d) return r;
    d.remplir(0);
    HGDIOBJ v = SelectObject(d.dc, f);
    SetBkMode(d.dc, TRANSPARENT);
    SetTextColor(d.dc, RGB(255, 255, 255));
    RECT q{0, 0, l, h};
    DrawTextW(d.dc, t.c_str(), (int)t.size(), &q, o | DT_NOPREFIX | DT_END_ELLIPSIS | ((o & DT_WORDBREAK) ? 0 : DT_SINGLELINE | DT_VCENTER));
    GdiFlush();
    SelectObject(d.dc, v);
    int x0 = l, x1 = 0, y0 = h, y1 = 0;
    for (int y = 0; y < h; y++) for (int x = 0; x < l; x++) if (d.bits[(size_t)y * l + x] & 0xFF00) { x0 = std::min(x0, x); x1 = std::max(x1, x + 1); y0 = std::min(y0, y); y1 = std::max(y1, y + 1); }
    if (x1 <= x0) return r;
    r.x = x0; r.y = y0; r.l = x1 - x0; r.h = y1 - y0;
    r.a.resize((size_t)r.l * r.h);
    for (int y = 0; y < r.h; y++) for (int x = 0; x < r.l; x++) r.a[(size_t)y * r.l + x] = (uint8_t)(d.bits[(size_t)(y + y0) * l + x + x0] >> 8);
    return r;
}
static void ecrireVers(uint32_t* bits, int L, int H, const std::wstring& t, RECT r, HFONT f, COLORREF c, UINT o = DT_LEFT, float a = 1) {
    if (t.empty() || r.right <= r.left || r.bottom <= r.top || a <= 0) return;
    const Trace& k = tracer(t, r.right - r.left, r.bottom - r.top, f, o);
    if (k.a.empty()) return;
    uint32_t nuance[256];
    bool fait[256]{};
    int X = r.left + k.x, Y = r.top + k.y;
    for (int y = std::max(0, -Y); y < std::min(k.h, H - Y); y++) {
        const uint8_t* q = &k.a[(size_t)y * k.l];
        uint32_t* s = bits + (size_t)(Y + y) * L + X;
        for (int x = std::max(0, -X); x < std::min(k.l, L - X); x++) {
            uint8_t v = q[x];
            if (!v) continue;
            if (!fait[v]) { fait[v] = true; nuance[v] = pre(c, v / 255.f * a); }
            s[x] = poser(s[x], nuance[v]);
        }
    }
}
static void ecrireImage(Image& im, const std::wstring& t, RECT r, HFONT f, COLORREF c, UINT o = DT_LEFT, float a = 1) { ecrireVers(im.p.data(), im.l, im.h, t, r, f, c, o, a); }
static int largeurTexte(const std::wstring& t, HFONT f) {
    auto cle = std::make_pair(f, t);
    auto i = g_largeurs.find(cle);
    if (i != g_largeurs.end()) return i->second;
    if (g_largeurs.size() > 300) g_largeurs.clear();
    HDC dc = CreateCompatibleDC(nullptr);
    HGDIOBJ v = SelectObject(dc, f);
    SIZE z{};
    GetTextExtentPoint32W(dc, t.c_str(), (int)t.size(), &z);
    SelectObject(dc, v);
    DeleteDC(dc);
    return g_largeurs[cle] = z.cx;
}

// ------------------------------------------------------------------ Icônes
static Image imageDepuisIcone(HICON h, int cote) {
    Image im;
    Dib d(cote, cote);
    if (!h || !d) return im;
    d.remplir(0);
    DrawIconEx(d.dc, 0, 0, h, cote, cote, 0, nullptr, DI_NORMAL);
    GdiFlush();
    std::vector<uint32_t> noir(d.bits, d.bits + (size_t)cote * cote);
    d.remplir(0xFFFFFF);
    DrawIconEx(d.dc, 0, 0, h, cote, cote, 0, nullptr, DI_NORMAL);
    GdiFlush();
    im.taille(cote, cote);
    for (size_t i = 0; i < noir.size(); i++) {
        int e = 0;
        for (int k = 0; k < 24; k += 8) e = std::max(e, (int)((d.bits[i] >> k) & 255) - (int)((noir[i] >> k) & 255));
        uint32_t al = 255 - std::clamp(e, 0, 255), v = al << 24;
        for (int k = 0; k < 24; k += 8) v |= std::min(al, (noir[i] >> k) & 255) << k;
        im.p[i] = v;
    }
    return im;
}
// Réduction par moyenne exacte des surfaces : bien plus nette que celle de Windows sur les icônes
static Image reduire(const Image& s, int cote) {
    if (!s.l || (s.l == cote && s.h == cote)) return s;
    Image d;
    d.taille(cote, cote);
    float kx = (float)s.l / cote, ky = (float)s.h / cote;
    if (kx < 1) { for (int y = 0; y < cote; y++) for (int x = 0; x < cote; x++) d.en(x, y) = bilineaire(s, (x + .5f) * kx, (y + .5f) * ky); return d; }
    for (int y = 0; y < cote; y++)
        for (int x = 0; x < cote; x++) {
            float x0 = x * kx, x1 = x0 + kx, y0 = y * ky, y1 = y0 + ky, v[4]{}, t = 0;
            for (int j = (int)y0; j < std::min(s.h, (int)std::ceil(y1)); j++)
                for (int i = (int)x0; i < std::min(s.l, (int)std::ceil(x1)); i++) {
                    float p = (std::min(x1, i + 1.f) - std::max(x0, (float)i)) * (std::min(y1, j + 1.f) - std::max(y0, (float)j));
                    uint32_t c = s.lire(i, j);
                    t += p;
                    for (int k = 0; k < 4; k++) v[k] += ((c >> (k * 8)) & 255) * p;
                }
            uint32_t c = 0;
            for (int k = 0; k < 4; k++) c |= (uint32_t)std::min(255.f, v[k] / t + .5f) << (k * 8);
            d.en(x, y) = c;
        }
    return d;
}
static int tailleNative(int cote) { for (int t : {32, 48, 64, 128}) if (t >= cote) return t; return 256; }
static bool imageVide(const Image& i) {  // transparente, ou d'une seule couleur
    bool vu = false, varie = false;
    for (uint32_t c : i.p) { vu |= c >> 24 > 16; varie |= c != i.p[0]; }
    return !vu || !varie;
}
static Image iconeCoquille(const std::wstring& nom, int voulu) {  // passe par Windows : marche aussi pour les applis du Store
    Image im;
    int cote = tailleNative(voulu);
    Com<IShellItemImageFactory> f;
    HBITMAP b = nullptr;
    if (SUCCEEDED(SHCreateItemFromParsingName(nom.c_str(), nullptr, IIDP(f))) && f.p && SUCCEEDED(f->GetImage({cote, cote}, SIIGBF_ICONONLY, &b)) && b) {
        lireBitmap(b, im);
        DeleteObject(b);
    }
    return imageVide(im) ? Image() : reduire(im, voulu);
}
static Image iconeFichier(const std::wstring& exe, int voulu) {
    int cote = tailleNative(voulu);
    HICON h = nullptr;
    UINT id = 0;
    Image im;
    if (PrivateExtractIconsW(exe.c_str(), 0, cote, cote, &h, &id, 1, 0) == 1 && h) { im = imageDepuisIcone(h, cote); DestroyIcon(h); }
    if (!im.l || imageVide(im)) {
        SHFILEINFOW s{};
        if (SHGetFileInfoW(exe.c_str(), 0, &s, sizeof s, SHGFI_ICON | SHGFI_LARGEICON) && s.hIcon) { im = imageDepuisIcone(s.hIcon, 32); DestroyIcon(s.hIcon); }
    }
    return imageVide(im) ? Image() : reduire(im, voulu);
}
static Image iconeFenetre(HWND w, int cote) {
    DWORD_PTR r = 0;
    for (WPARAM t : {(WPARAM)ICON_BIG, (WPARAM)2, (WPARAM)ICON_SMALL}) if (SendMessageTimeoutW(w, WM_GETICON, t, 0, SMTO_ABORTIFHUNG, 80, &r) && r) break;
    if (!r) r = GetClassLongPtrW(w, GCLP_HICON);
    return r ? reduire(imageDepuisIcone((HICON)r, 32), cote) : Image();
}

// ------------------------------------------------------------ Fond d'écran
enum { REMPLIR, AJUSTER, ETIRER, CENTRER };  // façons de placer un fond d'écran
static Image fluxVersImage(IStream* flux, const wchar_t* fichier, int l, int h, const RECT* zone, int place = REMPLIR, COLORREF autour = 0) {
    // Décode en remplissant l x h, et ne garde que « zone » si elle est donnée
    Image im;
    Com<IWICImagingFactory> f;
    Com<IWICBitmapDecoder> d;
    Com<IWICBitmapFrameDecode> t;
    Com<IWICFormatConverter> c;
    Com<IWICBitmapScaler> e;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IIDP(f)))) return im;
    HRESULT r = flux ? f->CreateDecoderFromStream(flux, nullptr, WICDecodeMetadataCacheOnDemand, &d) : f->CreateDecoderFromFilename(fichier, nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &d);
    UINT w = 0, v = 0;
    if (FAILED(r) || FAILED(d->GetFrame(0, &t)) || FAILED(t->GetSize(&w, &v)) || !w || !v || FAILED(f->CreateFormatConverter(&c)) ||
        FAILED(c->Initialize(t, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) || FAILED(f->CreateBitmapScaler(&e))) return im;
    double kx = (double)l / w, ky = (double)h / v;
    if (place == REMPLIR) kx = ky = std::max(kx, ky);
    if (place == AJUSTER) kx = ky = std::min(kx, ky);
    if (place == CENTRER) kx = ky = 1;
    int L = std::max(1, (int)(w * kx + .5)), H = std::max(1, (int)(v * ky + .5));
    if (FAILED(e->Initialize(c, L, H, WICBitmapInterpolationModeFant))) return im;
    RECT z = zone ? *zone : RECT{0, 0, l, h}, q, entier{0, 0, L, H};
    im.taille(z.right - z.left, z.bottom - z.top);
    std::fill(im.p.begin(), im.p.end(), pre(autour, 1));
    OffsetRect(&z, (L - l) / 2, (H - h) / 2);
    if (!IntersectRect(&q, &z, &entier)) return im;
    WICRect lu{q.left, q.top, q.right - q.left, q.bottom - q.top};
    std::vector<uint32_t> pix((size_t)lu.Width * lu.Height);
    if (FAILED(e->CopyPixels(&lu, lu.Width * 4, (UINT)pix.size() * 4, (BYTE*)pix.data()))) return Image();
    for (int y = 0; y < lu.Height; y++) for (int x = 0; x < lu.Width; x++) im.en(q.left - z.left + x, q.top - z.top + y) = pix[(size_t)y * lu.Width + x] | 0xFF000000;
    return im;
}
static Image morceauFondEcran(const RECT& ecran, const RECT& zone) {
    RECT z, tout = ecran;
    if (!IntersectRect(&z, &zone, &ecran)) return Image();  // ne jamais demander un morceau hors de l'écran
    std::wstring f;
    int place = REMPLIR;
    COLORREF autour = GetSysColor(COLOR_DESKTOP);
    {   // chaque écran peut avoir sa propre image
        Com<IDesktopWallpaper> b;
        UINT n = 0;
        if (SUCCEEDED(CoCreateInstance(__uuidof(DesktopWallpaper), nullptr, CLSCTX_ALL, IIDP(b))) && b.p && SUCCEEDED(b->GetMonitorDevicePathCount(&n))) {
            DESKTOP_WALLPAPER_POSITION p = DWPOS_FILL;
            for (UINT i = 0; i < n && f.empty(); i++) {
                PWSTR id = nullptr, w = nullptr;
                RECT r{};
                if (SUCCEEDED(b->GetMonitorDevicePathAt(i, &id)) && id && SUCCEEDED(b->GetMonitorRECT(id, &r)) && EqualRect(&r, &ecran) && SUCCEEDED(b->GetWallpaper(id, &w)) && w) f = w;
                CoTaskMemFree(id);
                CoTaskMemFree(w);
            }
            if (SUCCEEDED(b->GetPosition(&p))) place = p == DWPOS_FIT ? AJUSTER : p == DWPOS_STRETCH ? ETIRER : p == DWPOS_CENTER || p == DWPOS_TILE ? CENTRER : REMPLIR;
            if (p == DWPOS_SPAN) {
                tout.left = GetSystemMetrics(SM_XVIRTUALSCREEN); tout.top = GetSystemMetrics(SM_YVIRTUALSCREEN);
                tout.right = tout.left + GetSystemMetrics(SM_CXVIRTUALSCREEN); tout.bottom = tout.top + GetSystemMetrics(SM_CYVIRTUALSCREEN);
            }
            b->GetBackgroundColor(&autour);
        }
    }
    if (f.empty()) { wchar_t c[MAX_PATH] = L""; SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, c, 0); f = c; }
    OffsetRect(&z, -tout.left, -tout.top);
    Image im;
    if (!f.empty()) im = fluxVersImage(nullptr, f.c_str(), tout.right - tout.left, tout.bottom - tout.top, &z, place, autour);
    if (!im.l) {  // l'image d'origine a été déplacée : Windows en garde une copie
        wchar_t c[MAX_PATH] = L"";
        ExpandEnvironmentStringsW(L"%APPDATA%\\Microsoft\\Windows\\Themes\\TranscodedWallpaper", c, MAX_PATH);
        if (GetFileAttributesW(c) != INVALID_FILE_ATTRIBUTES) im = fluxVersImage(nullptr, c, tout.right - tout.left, tout.bottom - tout.top, &z, place, autour);
    }
    if (!im.l) { im.taille(z.right - z.left, z.bottom - z.top); std::fill(im.p.begin(), im.p.end(), pre(autour, 1)); }
    return im;
}

// ------------------------------------------------------------------- Volume
static Com<IAudioEndpointVolume> sortieAudio() {
    Com<IMMDeviceEnumerator> e;
    Com<IMMDevice> d;
    Com<IAudioEndpointVolume> v;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IIDP(e))) && SUCCEEDED(e->GetDefaultAudioEndpoint(eRender, eMultimedia, &d)))
        d->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, v.v());
    return v;
}
static float lireVolume(bool* muet = nullptr) {  // -1 : aucune sortie audio
    auto v = sortieAudio();
    float f = -1;
    BOOL m = FALSE;
    if (v.p) { v->GetMasterVolumeLevelScalar(&f); v->GetMute(&m); }
    if (muet) *muet = m;
    return f;
}
static void reglerVolume(float f) { if (auto v = sortieAudio(); v.p) { v->SetMasterVolumeLevelScalar(std::clamp(f, 0.f, 1.f), nullptr); if (f > 0) v->SetMute(FALSE, nullptr); } }
// Pendant un glissement, seule la dernière valeur part vers Windows, sans faire attendre le dessin
static std::atomic<int> g_volumeVoulu{-1};
static void demanderVolume(float f) { if (g_volumeVoulu.exchange((int)(std::clamp(f, 0.f, 1.f) * 1000 + .5f)) < 0) enFond([] { int v = g_volumeVoulu.exchange(-1); if (v >= 0) reglerVolume(v / 1000.f); }, true); }
static Com<IAudioEndpointVolume> entreeAudio() {  // le micro utilisé pour les appels
    Com<IMMDeviceEnumerator> e;
    Com<IMMDevice> d;
    Com<IAudioEndpointVolume> v;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IIDP(e))) && SUCCEEDED(e->GetDefaultAudioEndpoint(eCapture, eCommunications, &d)))
        d->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, v.v());
    return v;
}
static int microCoupe() { BOOL m = FALSE; auto v = entreeAudio(); return v.p && SUCCEEDED(v->GetMute(&m)) ? m != FALSE : -1; }
static void couperMicro(bool oui) { if (auto v = entreeAudio(); v.p) v->SetMute(oui, nullptr); }
static void basculerMuet() { bool m; if (lireVolume(&m) >= 0) sortieAudio()->SetMute(!m, nullptr); }

static std::wstring exeDe(DWORD pid) {
    wchar_t b[1024] = L"";
    DWORD n = 1024;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return L"";
    if (!QueryFullProcessImageNameW(p, 0, b, &n)) b[0] = 0;
    CloseHandle(p);
    return b;
}
static std::wstring nomFichier(const std::wstring& p) { size_t i = p.rfind(L'\\'); return i == std::wstring::npos ? p : p.substr(i + 1); }
static std::wstring nomJoli(const std::wstring& exe) {
    Com<IShellItem2> i;
    PWSTR s = nullptr;
    std::wstring r;
    if (SUCCEEDED(SHCreateItemFromParsingName(exe.c_str(), nullptr, IIDP(i))) && i.p && SUCCEEDED(i->GetString(kDescription, &s)) && s) { r = s; CoTaskMemFree(s); }
    if (r.empty()) { r = nomFichier(exe); r = r.substr(0, r.rfind(L'.')); if (!r.empty()) CharUpperBuffW(&r[0], 1); }
    return r;
}
struct SonAppli { std::wstring nom; float volume = 1; bool muet = false; };
static std::vector<std::pair<std::wstring, Com<ISimpleAudioVolume>>> g_reglagesSon;  // réservé au fil de travail
// Parcourt les logiciels qui utilisent le son ; « capture » cible les micros
template <class F> static void parcourirSons(EDataFlow sens, F f) {
    Com<IMMDeviceEnumerator> e;
    Com<IMMDeviceCollection> c;
    UINT n = 0;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IIDP(e))) || FAILED(e->EnumAudioEndpoints(sens, DEVICE_STATE_ACTIVE, &c)) || FAILED(c->GetCount(&n))) return;
    for (UINT i = 0; i < n; i++) {
        Com<IMMDevice> d;
        Com<IAudioSessionManager2> m;
        Com<IAudioSessionEnumerator> s;
        int k = 0;
        if (FAILED(c->Item(i, &d)) || FAILED(d->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, m.v())) || FAILED(m->GetSessionEnumerator(&s)) || FAILED(s->GetCount(&k))) continue;
        for (int j = 0; j < k; j++) {
            Com<IAudioSessionControl> a;
            Com<IAudioSessionControl2> b;
            DWORD pid = 0;
            AudioSessionState st = AudioSessionStateInactive;
            if (FAILED(s->GetSession(j, &a)) || FAILED(a->QueryInterface(IIDP(b))) || FAILED(b->GetProcessId(&pid)) || !pid || FAILED(a->GetState(&st))) continue;
            f(pid, st, a);
        }
    }
}
static std::vector<SonAppli> sonsParAppli() {
    std::vector<SonAppli> r;
    g_reglagesSon.clear();
    parcourirSons(eRender, [&](DWORD pid, AudioSessionState st, IAudioSessionControl* a) {
        if (st == AudioSessionStateExpired || r.size() >= 5) return;
        SonAppli s;
        Com<ISimpleAudioVolume> ctl;
        std::wstring exe = exeDe(pid);
        BOOL m = FALSE;
        if (exe.empty() || FAILED(a->QueryInterface(IIDP(ctl))) || FAILED(ctl->GetMasterVolume(&s.volume))) return;
        ctl->GetMute(&m);
        s.muet = m;
        s.nom = nomJoli(exe);
        for (auto& x : r) if (x.nom == s.nom) return;
        r.push_back(s);
        g_reglagesSon.push_back({s.nom, ctl});
    });
    return r;
}
static void reglerSonAppli(const std::wstring& nom, float v) { for (auto& s : g_reglagesSon) if (s.first == nom) { s.second->SetMasterVolume(v, nullptr); s.second->SetMute(FALSE, nullptr); } }
static bool appelDiscord(DWORD* quel = nullptr) {  // Discord utilise le micro : un appel ou un salon vocal est en cours
    bool oui = false;
    parcourirSons(eCapture, [&](DWORD pid, AudioSessionState st, IAudioSessionControl*) {
        if (st == AudioSessionStateActive && !oui) { oui = minuscules(nomFichier(exeDe(pid))).rfind(L"discord", 0) == 0; if (oui && quel) *quel = pid; }
    });
    return oui;
}

// ------------------------------------------------------------------ Musique
// API « Global System Media Transport Controls » de Windows, appelée par position dans sa table de fonctions.
template <class... A> static HRESULT appel(IUnknown* o, int rang, A... a) {
    using F = HRESULT(STDMETHODCALLTYPE*)(IUnknown*, A...);
    return ((F)(*(void***)o)[rang])(o, a...);
}
struct Musique { bool la = false, joue = false; std::wstring titre, artiste, source; Image pochette; double duree = 0, ou = 0; LONGLONG quand = 0; };  // durée et position en secondes
static LONGLONG maintenant() { FILETIME f; GetSystemTimeAsFileTime(&f); return ((LONGLONG)f.dwHighDateTime << 32) | f.dwLowDateTime; }
static double positionMusique(const Musique& m) { return std::clamp(m.ou + (m.joue && m.quand ? (maintenant() - m.quand) / 1e7 : 0), 0., std::max(m.duree, 0.)); }
enum { M_PRECEDENT = 17, M_LECTURE = 20, M_SUIVANT = 16 };
static CRITICAL_SECTION g_csMusique;
static std::shared_ptr<const Musique> g_musique = std::make_shared<Musique>();
static std::atomic<int> g_ordreMusique{0};
static std::atomic<bool> g_musiqueVoulue{false};
static HANDLE g_evMusique, g_filMusique;
static HWND g_avertir;
#define WM_MUSIQUE (WM_APP + 10)

static Com<IUnknown> attendre(Com<IUnknown> op) {
    Com<IUnknown> r;
    Com<IAsyncInfo> i;
    if (!op.p || FAILED(op->QueryInterface(IIDP(i)))) return r;
    AsyncStatus s = AsyncStatus::Started;
    for (int k = 0; k < 150 && SUCCEEDED(i->get_Status(&s)) && s == AsyncStatus::Started; k++) Sleep(10);
    if (s == AsyncStatus::Completed) appel(op, 8, (void**)&r);
    return r;
}
static std::wstring texteWinrt(IUnknown* o, int rang) {
    HSTRING h = nullptr;
    std::wstring r;
    if (SUCCEEDED(appel(o, rang, &h)) && h) { UINT32 n; PCWSTR p = WindowsGetStringRawBuffer(h, &n); r.assign(p, n); WindowsDeleteString(h); }
    return r;
}
static DWORD WINAPI filMusique(void*) {
    if (FAILED(RoInitialize(RO_INIT_MULTITHREADED))) return 1;
    {
        static const IID iid = {0x2050c4ee, 0x11a0, 0x57de, {0xae, 0xd7, 0xc9, 0x7c, 0x70, 0x33, 0x82, 0x45}};
        static const wchar_t nom[] = L"Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager";
        Com<IUnknown> usine, gest;
        HSTRING h = nullptr;
        WindowsCreateString(nom, ARRAYSIZE(nom) - 1, &h);
        if (SUCCEEDED(RoGetActivationFactory(h, iid, usine.v())) && usine.p) {
            Com<IUnknown> op;
            if (SUCCEEDED(appel(usine, 6, (void**)&op))) gest = attendre(op);
        }
        WindowsDeleteString(h);
        while (g_musiqueVoulue && gest.p) {
            Musique m;
            Com<IUnknown> s;
            if (SUCCEEDED(appel(gest, 6, (void**)&s)) && s.p) {
                if (int o = g_ordreMusique.exchange(0)) { Com<IUnknown> op; if (SUCCEEDED(appel(s, o, (void**)&op))) attendre(op); }
                Com<IUnknown> op, props, info;
                if (SUCCEEDED(appel(s, 7, (void**)&op))) props = attendre(op);
                int etat = 0;
                if (SUCCEEDED(appel(s, 9, (void**)&info)) && info.p) appel(info, 7, &etat);
                if (props.p) {
                    m.titre = texteWinrt(props, 6);
                    m.artiste = texteWinrt(props, 9);
                    m.source = texteWinrt(s, 6);
                    m.joue = etat == 4;
                    m.la = !m.titre.empty();
                    Com<IUnknown> temps;  // début, fin, position et moment du relevé
                    LONGLONG debut = 0, fin = 0, ou = 0, quand = 0;
                    if (SUCCEEDED(appel(s, 8, (void**)&temps)) && temps.p && SUCCEEDED(appel(temps, 6, &debut)) && SUCCEEDED(appel(temps, 7, &fin)) && SUCCEEDED(appel(temps, 10, &ou)) && SUCCEEDED(appel(temps, 11, &quand)) && fin > debut) {
                        m.duree = (fin - debut) / 1e7;
                        m.ou = (ou - debut) / 1e7;
                        m.quand = quand > 0 && std::llabs(maintenant() - quand) < 864000000000LL ? quand : 0;  // certains logiciels ne datent pas leur relevé
                    }
                }
                EnterCriticalSection(&g_csMusique);
                auto avant = g_musique;
                bool meme = m.titre == avant->titre && m.artiste == avant->artiste;
                LeaveCriticalSection(&g_csMusique);
                Com<IUnknown> ref;
                if (m.la && (!meme || !avant->pochette.l) && SUCCEEDED(appel(props, 15, (void**)&ref)) && ref.p) {
                    Com<IUnknown> op2;
                    Com<IStream> flux;
                    if (SUCCEEDED(appel(ref, 6, (void**)&op2)))
                        if (auto st = attendre(op2); st.p && SUCCEEDED(CreateStreamOverRandomAccessStream(st, IIDP(flux))) && flux.p) m.pochette = fluxVersImage(flux, nullptr, 96, 96, nullptr);
                }
                if (meme && !m.pochette.l) m.pochette = avant->pochette;
            }
            EnterCriticalSection(&g_csMusique);
            bool change = m.la != g_musique->la || m.joue != g_musique->joue || m.titre != g_musique->titre || m.artiste != g_musique->artiste || m.pochette.l != g_musique->pochette.l || std::fabs(m.duree - g_musique->duree) > .5 || std::fabs(positionMusique(m) - positionMusique(*g_musique)) > 1.5;
            if (change) g_musique = std::make_shared<Musique>(std::move(m));
            LeaveCriticalSection(&g_csMusique);
            if (change) PostMessageW(g_avertir, WM_MUSIQUE, 0, 0);
            WaitForSingleObject(g_evMusique, 1500);
        }
    }
    RoUninitialize();
    return 0;
}
static void suivreMusique(bool oui, HWND avertir) {
    static bool pret;
    if (!pret) { pret = true; InitializeCriticalSection(&g_csMusique); g_evMusique = CreateEventW(nullptr, FALSE, FALSE, nullptr); }
    if (g_filMusique && WaitForSingleObject(g_filMusique, 0) == WAIT_OBJECT_0) { CloseHandle(g_filMusique); g_filMusique = nullptr; }
    g_avertir = avertir;
    if (g_musiqueVoulue.exchange(oui) == oui) return;
    if (oui && !g_filMusique) g_filMusique = CreateThread(nullptr, 256 * 1024, filMusique, nullptr, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    if (!oui) {
        SetEvent(g_evMusique);
        EnterCriticalSection(&g_csMusique);
        g_musique = std::make_shared<Musique>();
        LeaveCriticalSection(&g_csMusique);
    }
}
static std::shared_ptr<const Musique> musique() {
    static const auto rien = std::make_shared<const Musique>();
    if (!g_evMusique) return rien;
    EnterCriticalSection(&g_csMusique);
    auto m = g_musique;
    LeaveCriticalSection(&g_csMusique);
    return m;
}
static void commanderMusique(int o) { g_ordreMusique = o; if (g_evMusique) SetEvent(g_evMusique); }

// --------------------------------------------------------------- Raccourcis
static void toucheWindows(WORD k) {  // Win + touche ; 0 : la touche Windows seule
    INPUT i[4]{};
    int n = 0;
    auto t = [&](WORD v, DWORD f) { i[n].type = INPUT_KEYBOARD; i[n].ki.wVk = v; i[n++].ki.dwFlags = f; };
    t(VK_LWIN, 0);
    if (k) { t(k, 0); t(k, KEYEVENTF_KEYUP); }
    t(VK_LWIN, KEYEVENTF_KEYUP);
    SendInput(n, i, sizeof(INPUT));
}
static void lancer(const std::wstring& f, const wchar_t* arg = nullptr) { ShellExecuteW(nullptr, L"open", f.c_str(), arg, nullptr, SW_SHOWNORMAL); }
