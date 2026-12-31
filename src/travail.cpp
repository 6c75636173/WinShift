// Cadence des animations et travail en arrière-plan. Inclus par systeme.cpp.
#pragma once
#include <functional>
#include <deque>
#include <memory>

// ---------------------------------------------------------------- Cadence
// Un fil attend le rafraîchissement de l'écran et demande une image à la fois. Il dort dès que plus rien ne bouge.
// (Les minuteurs de Windows passent après la souris : une animation y saccade justement quand on bouge.)
#define WM_IMAGE (WM_APP + 13)
static HWND g_cadenceVers;
static HANDLE g_evCadence;
static std::atomic<bool> g_cadence{false}, g_imageDemandee{false};
static double g_imageAvant = 0;

static DWORD WINAPI filCadence(void*) {
    HANDLE t = CreateWaitableTimerExW(nullptr, nullptr, 2 /* haute précision */, TIMER_ALL_ACCESS);
    if (!t) t = CreateWaitableTimerW(nullptr, FALSE, nullptr);
    int vite = 0;
    for (;;) {
        if (WaitForSingleObject(g_evCadence, 0) != WAIT_OBJECT_0) { WaitForSingleObject(g_evCadence, INFINITE); vite = 0; }
        if (vite < 4) vite = attendreImage() ? 0 : vite + 1;
        if (vite) {  // Windows ne donne pas le rythme : on le suit à la fréquence de l'écran principal
            DEVMODEW m{};
            m.dmSize = sizeof m;
            DWORD hz = EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &m) ? m.dmDisplayFrequency : 0;
            LARGE_INTEGER d;
            d.QuadPart = -10000000LL / (hz >= 50 && hz <= 360 ? (int)hz : 60);
            SetWaitableTimer(t, &d, 0, nullptr, nullptr, FALSE);
            WaitForSingleObject(t, 40);
        }
        if (g_cadence && !g_imageDemandee.exchange(true)) PostMessageW(g_cadenceVers, WM_IMAGE, 0, 0);
    }
}
static void demanderImages() {  // à appeler dès que quelque chose doit bouger
    if (g_cadence) return;
    if (!g_evCadence) {
        g_evCadence = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        HANDLE f = CreateThread(nullptr, 64 * 1024, filCadence, nullptr, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
        if (f) { SetThreadPriority(f, THREAD_PRIORITY_ABOVE_NORMAL); CloseHandle(f); }
    }
    g_imageAvant = millisecondes() - 8;
    g_cadence = true;
    SetEvent(g_evCadence);
}
static float tempsImage() {  // secondes depuis l'image précédente
    double t = millisecondes();
    float d = std::clamp((float)(t - g_imageAvant), 1.f, 40.f) / 1000;
    g_imageAvant = t;
    return d;
}
static void finImage(bool encore) {
    if (!encore) { g_cadence = false; ResetEvent(g_evCadence); }
    g_imageDemandee = false;
}

// ----------------------------------------------------------------- Travail
// Tout ce qui peut faire attendre (icônes, liste des applis, son, réseau) se fait ici, jamais pendant le dessin.
#define WM_RETOUR (WM_APP + 14)  // lParam : fonction à exécuter dans le fil de l'interface
using Tache = std::function<void()>;
static CRITICAL_SECTION g_csTravail;
static std::deque<Tache> g_taches;
static HANDLE g_evTravail;

static DWORD WINAPI filTravail(void*) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    for (;;) {
        Tache t;
        EnterCriticalSection(&g_csTravail);
        if (!g_taches.empty()) { t = std::move(g_taches.front()); g_taches.pop_front(); }
        LeaveCriticalSection(&g_csTravail);
        if (t) { t(); continue; }
        MsgWaitForMultipleObjects(1, &g_evTravail, FALSE, INFINITE, QS_ALLINPUT);
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
    }
}
static void enFond(Tache t, bool urgent = false) {
    static bool pret;
    if (!pret) {
        pret = true;
        InitializeCriticalSection(&g_csTravail);
        g_evTravail = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        HANDLE f = CreateThread(nullptr, 1024 * 1024, filTravail, nullptr, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
        if (f) { SetThreadPriority(f, THREAD_PRIORITY_BELOW_NORMAL); CloseHandle(f); }
    }
    EnterCriticalSection(&g_csTravail);
    if (urgent) g_taches.push_front(std::move(t)); else g_taches.push_back(std::move(t));
    LeaveCriticalSection(&g_csTravail);
    SetEvent(g_evTravail);
}
static void auDessin(Tache t) {  // revient dans le fil de l'interface
    Tache* p = new Tache(std::move(t));
    if (!PostMessageW(g_cadenceVers, WM_RETOUR, 0, (LPARAM)p)) delete p;
}
static void executerRetour(LPARAM l) { std::unique_ptr<Tache> t((Tache*)l); if (*t) (*t)(); }
