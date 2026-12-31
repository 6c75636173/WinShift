// Accessibilité : décrit les commandes dessinées par WinShift aux lecteurs d'écran (Narrateur, NVDA).
#pragma once
#include <oleacc.h>
struct ElementAcces { std::wstring nom, valeur; RECT ecran; long role = ROLE_SYSTEM_PUSHBUTTON, etat = 0; std::function<void()> agir; };
using ListeAcces = std::function<std::vector<ElementAcces>()>;

class Acces : public IAccessible {
    LONG n = 1;
    HWND h;
    std::wstring titre;
    ListeAcces liste;
    bool lire(const VARIANT& v, ElementAcces& e) {
        if (v.vt != VT_I4 || v.lVal < 1) return false;
        auto l = liste();
        if (v.lVal > (long)l.size()) return false;
        e = l[v.lVal - 1];
        return true;
    }
    static HRESULT rendre(const std::wstring& s, BSTR* r) { *r = s.empty() ? nullptr : SysAllocString(s.c_str()); return *r ? S_OK : S_FALSE; }
public:
    Acces(HWND f, const wchar_t* t, ListeAcces l) : h(f), titre(t), liste(l) {}
    virtual ~Acces() = default;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID i, void** p) override {
        if (i != IID_IUnknown && i != IID_IDispatch && i != IID_IAccessible) { *p = nullptr; return E_NOINTERFACE; }
        *p = static_cast<IAccessible*>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&n); }
    ULONG STDMETHODCALLTYPE Release() override { LONG r = InterlockedDecrement(&n); if (!r) delete this; return r; }
    HRESULT STDMETHODCALLTYPE GetTypeInfoCount(UINT* c) override { *c = 0; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetTypeInfo(UINT, LCID, ITypeInfo**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetIDsOfNames(REFIID, LPOLESTR*, UINT, LCID, DISPID*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Invoke(DISPID, REFIID, LCID, WORD, DISPPARAMS*, VARIANT*, EXCEPINFO*, UINT*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE get_accParent(IDispatch** p) override { return AccessibleObjectFromWindow(h, (DWORD)OBJID_WINDOW, IID_IDispatch, (void**)p); }
    HRESULT STDMETHODCALLTYPE get_accChildCount(long* c) override { *c = (long)liste().size(); return S_OK; }
    HRESULT STDMETHODCALLTYPE get_accChild(VARIANT, IDispatch** p) override { *p = nullptr; return S_FALSE; }
    HRESULT STDMETHODCALLTYPE get_accName(VARIANT v, BSTR* r) override { ElementAcces e; if (v.vt == VT_I4 && !v.lVal) return rendre(titre, r); *r = nullptr; return lire(v, e) ? rendre(e.nom, r) : E_INVALIDARG; }
    HRESULT STDMETHODCALLTYPE get_accValue(VARIANT v, BSTR* r) override { ElementAcces e; *r = nullptr; return lire(v, e) ? rendre(e.valeur, r) : S_FALSE; }
    HRESULT STDMETHODCALLTYPE get_accDescription(VARIANT, BSTR* r) override { *r = nullptr; return S_FALSE; }
    HRESULT STDMETHODCALLTYPE get_accRole(VARIANT v, VARIANT* r) override { ElementAcces e; r->vt = VT_I4; r->lVal = lire(v, e) ? e.role : ROLE_SYSTEM_WINDOW; return S_OK; }
    HRESULT STDMETHODCALLTYPE get_accState(VARIANT v, VARIANT* r) override { ElementAcces e; r->vt = VT_I4; r->lVal = lire(v, e) ? e.etat | STATE_SYSTEM_FOCUSABLE : 0; return S_OK; }
    HRESULT STDMETHODCALLTYPE get_accHelp(VARIANT, BSTR* r) override { *r = nullptr; return S_FALSE; }
    HRESULT STDMETHODCALLTYPE get_accHelpTopic(BSTR* r, VARIANT, long*) override { *r = nullptr; return S_FALSE; }
    HRESULT STDMETHODCALLTYPE get_accKeyboardShortcut(VARIANT, BSTR* r) override { *r = nullptr; return S_FALSE; }
    HRESULT STDMETHODCALLTYPE get_accFocus(VARIANT* r) override {
        r->vt = VT_EMPTY;
        auto l = liste();
        for (size_t i = 0; i < l.size(); i++) if (l[i].etat & STATE_SYSTEM_FOCUSED) { r->vt = VT_I4; r->lVal = (long)i + 1; return S_OK; }
        return S_FALSE;
    }
    HRESULT STDMETHODCALLTYPE get_accSelection(VARIANT* r) override { r->vt = VT_EMPTY; return S_FALSE; }
    HRESULT STDMETHODCALLTYPE get_accDefaultAction(VARIANT v, BSTR* r) override { ElementAcces e; *r = nullptr; return lire(v, e) && e.agir ? rendre(tr(L"Appliquer"), r) : S_FALSE; }
    HRESULT STDMETHODCALLTYPE accSelect(long, VARIANT) override { return S_FALSE; }
    HRESULT STDMETHODCALLTYPE accLocation(long* x, long* y, long* l, long* t, VARIANT v) override {
        RECT r;
        ElementAcces e;
        if (lire(v, e)) r = e.ecran; else GetWindowRect(h, &r);
        *x = r.left; *y = r.top; *l = r.right - r.left; *t = r.bottom - r.top;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE accNavigate(long d, VARIANT v, VARIANT* r) override {
        long c = (long)liste().size(), i = v.vt == VT_I4 ? v.lVal : 0;
        i = d == NAVDIR_FIRSTCHILD ? 1 : d == NAVDIR_LASTCHILD ? c : d == NAVDIR_NEXT ? i + 1 : d == NAVDIR_PREVIOUS ? i - 1 : 0;
        r->vt = VT_EMPTY;
        if (i < 1 || i > c) return S_FALSE;
        r->vt = VT_I4;
        r->lVal = i;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE accHitTest(long x, long y, VARIANT* r) override {
        auto l = liste();
        POINT p{x, y};
        r->vt = VT_I4;
        r->lVal = CHILDID_SELF;
        for (size_t i = l.size(); i-- > 0;) if (PtInRect(&l[i].ecran, p)) { r->lVal = (long)i + 1; break; }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE accDoDefaultAction(VARIANT v) override { ElementAcces e; if (!lire(v, e) || !e.agir) return DISP_E_MEMBERNOTFOUND; e.agir(); return S_OK; }
    HRESULT STDMETHODCALLTYPE put_accName(VARIANT, BSTR) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE put_accValue(VARIANT, BSTR) override { return E_NOTIMPL; }
};
// À appeler sur WM_GETOBJECT
static bool repondreAcces(HWND h, WPARAM w, LPARAM l, const wchar_t* titre, ListeAcces liste, LRESULT& r) {
    if ((DWORD)l != (DWORD)OBJID_CLIENT) return false;
    Acces* a = new Acces(h, titre, liste);
    r = LresultFromObject(IID_IAccessible, w, a);
    a->Release();
    return true;
}
