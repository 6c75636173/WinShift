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

#include "luminosite.cpp"

static const PROPERTYKEY kAumid = {{0x9F4C2855, 0x9F79, 0x4B39, {0xA8, 0xD0, 0xE1, 0xD4, 0x2D, 0xE1, 0xD5, 0xF3}}, 5};
static const PROPERTYKEY kDescription = {{0x0CEF7D53, 0xFA64, 0x11D1, {0xA2, 0x03, 0x00, 0x00, 0xF8, 0x1F, 0xED, 0xEE}}, 3};

// ------------------------------------------------------------------ Images
static uint32_t bilineaire(const Image& s, float x, float y) {
    x = std::clamp(x - .5f, 0.f, s.l - 1.f);
    y = std::clamp(y - .5f, 0.f, s.h - 1.f);
    int i = (int)x, j = (int)y;
    float fx = x - i, fy = y - j;
    uint32_t a = s.lire(i, j), b = s.lire(i + 1, j), c = s.lire(i, j + 1), d = s.lire(i + 1, j + 1), r = 0;
    for (int k = 0; k < 32; k += 8) {
        auto o = [k](uint32_t v) { return (float)((v >> k) & 255); };
        r |= (uint32_t)((o(a) * (1 - fx) + o(b) * fx) * (1 - fy) + (o(c) * (1 - fx) + o(d) * fx) * fy + .5f) << k;
    }
    return r;
}
static void collerLisse(Image& d, const Image& s, float x, float y, float cote, float a = 1, float ray = 0) {
    if (!s.l || cote < 1) return;
    float k = s.l / cote;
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
            uint32_t& o = d.en(i, j);
            o = poser(o, f < 1 ? estomper(c, f) : c);
        }
}
static void pave(Image& d, float x, float y, float l, float h, float r, COLORREF c, float a, float lisere = 0, float ech = 1) {
    r = std::min(r, std::min(l, h) / 2);
    for (int j = std::max(0, (int)y - 1); j < std::min(d.h, (int)(y + h) + 2); j++)
        for (int i = std::max(0, (int)x - 1); i < std::min(d.l, (int)(x + l) + 2); i++) {
            float t = distance(i + .5f - x, j + .5f - y, l, h, r), k = couverture(t);
            if (k <= 0) continue;
            uint32_t& o = d.en(i, j);
            if (a > 0) o = poser(o, pre(c, k * a));
            if (lisere > 0) o = poser(o, pre(RGB(255, 255, 255), k * lisere * std::clamp(1.2f * ech + t, 0.f, 1.f)));
        }
}
static void ecrireImage(Image& im, const std::wstring& t, RECT r, HFONT f, COLORREF c, UINT o = DT_LEFT, float a = 1) {
    r.left = std::max(0L, r.left); r.top = std::max(0L, r.top);
    r.right = std::min((LONG)im.l, r.right); r.bottom = std::min((LONG)im.h, r.bottom);
    if (t.empty() || r.right <= r.left || r.bottom <= r.top) return;
    Dib d(r.right - r.left, r.bottom - r.top);
    if (!d) return;
    d.remplir(0);
    SelectObject(d.dc, f);
    SetBkMode(d.dc, TRANSPARENT);
    SetTextColor(d.dc, RGB(255, 255, 255));
    RECT q{0, 0, d.l, d.h};
    DrawTextW(d.dc, t.c_str(), (int)t.size(), &q, o | DT_NOPREFIX | DT_END_ELLIPSIS | ((o & DT_WORDBREAK) ? 0 : DT_SINGLELINE | DT_VCENTER));
    GdiFlush();
    for (int y = 0; y < d.h; y++)
        for (int x = 0; x < d.l; x++)
            if (uint32_t k = (d.bits[(size_t)y * d.l + x] >> 8) & 255) { uint32_t& p = im.en(r.left + x, r.top + y); p = poser(p, pre(c, k / 255.f * a)); }
}
static int largeurTexte(const std::wstring& t, HFONT f) {
    HDC dc = CreateCompatibleDC(nullptr);
    HGDIOBJ v = SelectObject(dc, f);
    SIZE z{};
    GetTextExtentPoint32W(dc, t.c_str(), (int)t.size(), &z);
    SelectObject(dc, v);
    DeleteDC(dc);
    return z.cx;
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
static Image fluxVersImage(IStream* flux, const wchar_t* fichier, int l, int h, const RECT* zone) {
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
    double k = std::max((double)l / w, (double)h / v);
    UINT L = std::max(l, (int)(w * k + .5)), H = std::max(h, (int)(v * k + .5));
    if (FAILED(e->Initialize(c, L, H, WICBitmapInterpolationModeFant))) return im;
    RECT z = zone ? *zone : RECT{0, 0, l, h};
    WICRect q{(INT)(L - l) / 2 + z.left, (INT)(H - h) / 2 + z.top, z.right - z.left, z.bottom - z.top};
    if (q.X < 0 || q.Y < 0 || q.Width < 1 || q.Height < 1 || q.X + q.Width > (INT)L || q.Y + q.Height > (INT)H) return im;
    im.taille(q.Width, q.Height);
    if (FAILED(e->CopyPixels(&q, q.Width * 4, (UINT)im.p.size() * 4, (BYTE*)im.p.data()))) return Image();
    for (auto& p : im.p) p |= 0xFF000000;
    return im;
}
static Image morceauFondEcran(const RECT& ecran, const RECT& zone) {
    wchar_t f[MAX_PATH] = L"";
    SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, f, 0);
    RECT z = zone;
    OffsetRect(&z, -ecran.left, -ecran.top);
    Image im;
    if (f[0]) im = fluxVersImage(nullptr, f, ecran.right - ecran.left, ecran.bottom - ecran.top, &z);
    if (!im.l) {
        im.taille(z.right - z.left, z.bottom - z.top);
        COLORREF c = GetSysColor(COLOR_DESKTOP);
        std::fill(im.p.begin(), im.p.end(), pre(c, 1));
    }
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
struct SonAppli { std::wstring nom; float volume; bool muet; Com<ISimpleAudioVolume> ctl; };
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
    parcourirSons(eRender, [&](DWORD pid, AudioSessionState st, IAudioSessionControl* a) {
        if (st == AudioSessionStateExpired || r.size() >= 5) return;
        SonAppli s;
        std::wstring exe = exeDe(pid);
        BOOL m = FALSE;
        if (exe.empty() || FAILED(a->QueryInterface(IIDP(s.ctl))) || FAILED(s.ctl->GetMasterVolume(&s.volume))) return;
        s.ctl->GetMute(&m);
        s.muet = m;
        s.nom = nomJoli(exe);
        for (auto& x : r) if (x.nom == s.nom) return;
        r.push_back(s);
    });
    return r;
}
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
struct Musique { bool la = false, joue = false; std::wstring titre, artiste, source; Image pochette; };
enum { M_PRECEDENT = 17, M_LECTURE = 20, M_SUIVANT = 16 };
static CRITICAL_SECTION g_csMusique;
static Musique g_musique;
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
                }
                EnterCriticalSection(&g_csMusique);
                bool meme = m.titre == g_musique.titre && m.artiste == g_musique.artiste;
                LeaveCriticalSection(&g_csMusique);
                Com<IUnknown> ref;
                if (m.la && (!meme || !g_musique.pochette.l) && SUCCEEDED(appel(props, 15, (void**)&ref)) && ref.p) {
                    Com<IUnknown> op2;
                    Com<IStream> flux;
                    if (SUCCEEDED(appel(ref, 6, (void**)&op2)))
                        if (auto st = attendre(op2); st.p && SUCCEEDED(CreateStreamOverRandomAccessStream(st, IIDP(flux))) && flux.p) m.pochette = fluxVersImage(flux, nullptr, 96, 96, nullptr);
                }
                if (meme && !m.pochette.l) { EnterCriticalSection(&g_csMusique); m.pochette = g_musique.pochette; LeaveCriticalSection(&g_csMusique); }
            }
            EnterCriticalSection(&g_csMusique);
            bool change = m.la != g_musique.la || m.joue != g_musique.joue || m.titre != g_musique.titre || m.artiste != g_musique.artiste || m.pochette.l != g_musique.pochette.l;
            if (change) g_musique = std::move(m);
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
        g_musique = Musique();
        LeaveCriticalSection(&g_csMusique);
    }
}
static Musique musique() {
    if (!g_evMusique) return {};
    EnterCriticalSection(&g_csMusique);
    Musique m = g_musique;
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
