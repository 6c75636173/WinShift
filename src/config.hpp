// Réglages partagés entre l'appli et le moteur. Tout est rangé dans HKCU\Software\WinShift.
#pragma once
#include <windows.h>
#include <string>

static const wchar_t kCle[] = L"Software\\WinShift";

// Tous les effets sont éteints au départ. Les curseurs ont juste une valeur de base, utilisée une fois l'effet activé.
struct Defaut { const wchar_t* nom; const wchar_t* valeur; };
static const Defaut kDefauts[] = {
    // Menus : interrupteurs
    {L"menus.actif", L"0"}, {L"menus.classique", L"0"}, {L"menus.icones", L"0"}, {L"menus.ombre", L"0"}, {L"menus.animation", L"0"},
    {L"menus.gras", L"0"}, {L"menus.molette", L"0"}, {L"menus.sansRaccourcis", L"0"}, {L"menus.sansTraits", L"0"}, {L"menus.ctrl", L"1"},
    // Menus : apparence
    {L"menus.style", L"sombre"}, {L"menus.teinte", L"auto"}, {L"menus.opacite", L"70"}, {L"menus.flou", L"7"}, {L"menus.saturation", L"0"},
    {L"menus.liquide", L"35"}, {L"menus.lisere", L"50"}, {L"menus.arrondi", L"14"}, {L"menus.couleur", L"#3D86FF"}, {L"menus.styleSurvol", L"plein"},
    {L"menus.taille", L"normal"}, {L"menus.texte", L"13"}, {L"menus.marge", L"6"}, {L"menus.vitesse", L"40"}, {L"menus.delai", L"220"},
    {L"menus.police", L"windows"}, {L"menus.grain", L"0"}, {L"menus.ombreForce", L"50"}, {L"menus.largeur", L"150"}, {L"menus.ouverture", L"glisse"}, {L"menus.masquees", L""},
    // Fenêtres
    {L"fenetres.verre", L"0"}, {L"fenetres.verreForce", L"28"}, {L"fenetres.coins", L"0"}, {L"fenetres.lisere", L"0"}, {L"fenetres.couleurLisere", L"#8A8F99"}, {L"fenetres.matiere", L"aucune"},
    {L"fenetres.sombre", L"0"}, {L"fenetres.titre", L"0"}, {L"fenetres.couleurTitre", L"#1F2230"},
    {L"fenetres.partout", L"0"}, {L"fenetres.lisereActif", L"0"}, {L"fenetres.couleurActif", L"#3D86FF"}, {L"fenetres.raccourcis", L"0"},
    // Barre des tâches : l'interrupteur général et les extras sont éteints ; l'essentiel est prêt pour l'allumage
    {L"dock.actif", L"0"}, {L"dock.masquerWindows", L"1"}, {L"dock.reserver", L"1"}, {L"dock.autoMasque", L"0"}, {L"dock.ecrans", L"0"}, {L"dock.position", L"centre"},
    {L"dock.taille", L"44"}, {L"dock.tuiles", L"1"}, {L"dock.zoom", L"35"}, {L"dock.marge", L"10"}, {L"dock.espace", L"9"}, {L"dock.indicateur", L"points"},
    {L"dock.style", L"sombre"}, {L"dock.teinte", L"auto"}, {L"dock.opacite", L"70"}, {L"dock.flou", L"7"}, {L"dock.saturation", L"0"}, {L"dock.liquide", L"35"},
    {L"dock.lisere", L"50"}, {L"dock.arrondi", L"32"}, {L"dock.ombre", L"1"}, {L"dock.couleur", L"#3D86FF"}, {L"dock.direct", L"0"},
    {L"dock.demarrer", L"winshift"}, {L"dock.horloge", L"1"}, {L"dock.date", L"1"}, {L"dock.secondes", L"0"}, {L"dock.systeme", L"1"}, {L"dock.batterie", L"1"},
    {L"dock.barreWindows", L"1"}, {L"dock.bureau", L"0"}, {L"dock.corbeille", L"0"}, {L"dock.libelles", L"0"}, {L"dock.apercus", L"0"}, {L"dock.rebond", L"0"},
    {L"dock.musique", L"0"}, {L"dock.musiqueBoutons", L"0"}, {L"dock.discord", L"0"}, {L"dock.icones", L"0"}, {L"dock.raccourci", L"0"}};
static const wchar_t* kEffets[] = {L"dock.actif", L"menus.actif", L"menus.classique", L"fenetres.verre", L"fenetres.coins", L"fenetres.lisere", L"fenetres.matiere", L"fenetres.titre", L"fenetres.sombre"};

#ifdef VL_APPLI
// L'appli est seule à écrire les réglages : elle garde une copie, pour ne pas relire le registre à chaque image.
#include <map>
static std::map<std::wstring, std::wstring> g_copie;
#endif
static std::wstring lireRegistre(const std::wstring& nom) {
    wchar_t b[256];
    DWORD t = sizeof b;
    LSTATUS e = RegGetValueW(HKEY_CURRENT_USER, kCle, nom.c_str(), RRF_RT_REG_SZ, nullptr, b, &t);
    if (e == ERROR_SUCCESS) return b;
    if (e == ERROR_MORE_DATA) {  // listes : épinglés, entrées masquées
        std::wstring s(t / 2 + 1, 0);
        t = (DWORD)s.size() * 2;
        if (RegGetValueW(HKEY_CURRENT_USER, kCle, nom.c_str(), RRF_RT_REG_SZ, nullptr, &s[0], &t) == ERROR_SUCCESS) return s.c_str();
    }
    for (auto& d : kDefauts) if (nom == d.nom) return d.valeur;
    return L"";
}
static std::wstring lireValeur(const std::wstring& nom) {
#ifdef VL_APPLI
    auto i = g_copie.find(nom);
    return i != g_copie.end() ? i->second : g_copie[nom] = lireRegistre(nom);
#else
    return lireRegistre(nom);
#endif
}
static void ecrireValeur(const std::wstring& nom, const std::wstring& v) {
#ifdef VL_APPLI
    g_copie[nom] = v;
#endif
    RegSetKeyValueW(HKEY_CURRENT_USER, kCle, nom.c_str(), REG_SZ, v.c_str(), (DWORD)((v.size() + 1) * 2));
}
static std::wstring nomEvenement(DWORD pid) { return L"Local\\WinShift_" + std::to_wstring(pid); }
// À changer avec le moteur : repère un ancien moteur resté en mémoire après une mise à jour
static std::wstring nomVersion(DWORD pid) { return L"Local\\WinShift_moteur5_" + std::to_wstring(pid); }

static bool allume(const std::wstring& nom) {
    std::wstring v = lireValeur(nom);
    return !v.empty() && v != L"0" && v != L"aucune";
}
// Portée choisie pour un programme : « 1 » tout, « m » menus seulement, « f » fenêtres seulement
static bool g_porteeMenus = true, g_porteeFenetres = true;
static int Wh_GetIntSetting(PCWSTR n) {
    if ((!g_porteeMenus && (!wcscmp(n, L"menus.actif") || !wcscmp(n, L"menus.classique"))) || (!g_porteeFenetres && !wcsncmp(n, L"fenetres.", 9))) return 0;
    if (!wcscmp(n, L"fenetres.actif")) {
        for (auto e : kEffets) if (!wcsncmp(e, L"fenetres.", 9) && wcscmp(e, L"fenetres.verre") && allume(e)) return 1;  // le verre se passe du moteur
        if (allume(L"fenetres.lisereActif")) return 1;
        return 0;
    }
    return _wtoi(lireValeur(n).c_str());
}
static PCWSTR Wh_GetStringSetting(PCWSTR n) { return _wcsdup(lireValeur(n).c_str()); }
static void Wh_FreeStringSetting(PCWSTR p) { free((void*)p); }
#define Wh_Log(...) do {} while (0)

#ifdef VL_MOTEUR
#include "minhook/include/MinHook.h"
namespace WindhawkUtils {
template <class T> BOOL SetFunctionHook(T cible, T remplacant, T* origine) { return MH_CreateHook((LPVOID)cible, (LPVOID)remplacant, (LPVOID*)origine) == MH_OK; }
}
#else
namespace WindhawkUtils { template <class T> BOOL SetFunctionHook(T, T, T*) { return FALSE; } }
#endif
