// Réglages partagés entre l'appli et le moteur. Tout est rangé dans HKCU\Software\VerreLiquide.
#pragma once
#include <windows.h>
#include <string>

static const wchar_t kCle[] = L"Software\\VerreLiquide";

// Tous les effets sont éteints au départ. Les curseurs ont juste une valeur de base, utilisée une fois l'effet activé.
struct Defaut { const wchar_t* nom; const wchar_t* valeur; };
static const Defaut kDefauts[] = {
    // Menus : interrupteurs
    {L"menus.actif", L"0"}, {L"menus.classique", L"0"}, {L"menus.icones", L"0"}, {L"menus.ombre", L"0"}, {L"menus.animation", L"0"},
    {L"menus.sansRaccourcis", L"0"}, {L"menus.sansTraits", L"0"}, {L"menus.ctrl", L"1"},
    // Menus : apparence
    {L"menus.style", L"sombre"}, {L"menus.teinte", L"auto"}, {L"menus.opacite", L"60"}, {L"menus.flou", L"14"}, {L"menus.saturation", L"35"},
    {L"menus.liquide", L"60"}, {L"menus.lisere", L"50"}, {L"menus.arrondi", L"14"}, {L"menus.couleur", L"#3D86FF"}, {L"menus.styleSurvol", L"plein"},
    {L"menus.taille", L"normal"}, {L"menus.texte", L"13"}, {L"menus.marge", L"6"}, {L"menus.vitesse", L"40"}, {L"menus.delai", L"220"},
    // Fenêtres
    {L"fenetres.coins", L"0"}, {L"fenetres.lisere", L"0"}, {L"fenetres.couleurLisere", L"#8A8F99"}, {L"fenetres.matiere", L"aucune"},
    {L"fenetres.sombre", L"0"}, {L"fenetres.titre", L"0"}, {L"fenetres.couleurTitre", L"#1F2230"}};
static const wchar_t* kEffets[] = {L"menus.actif", L"menus.classique", L"fenetres.coins", L"fenetres.lisere", L"fenetres.matiere", L"fenetres.titre", L"fenetres.sombre"};

#ifdef VL_APPLI
// L'appli est seule à écrire les réglages : elle garde une copie, pour ne pas relire le registre à chaque image.
#include <map>
static std::map<std::wstring, std::wstring> g_copie;
#endif
static std::wstring lireRegistre(const std::wstring& nom) {
    wchar_t b[2048];
    DWORD t = sizeof b;
    if (RegGetValueW(HKEY_CURRENT_USER, kCle, nom.c_str(), RRF_RT_REG_SZ, nullptr, b, &t) == ERROR_SUCCESS) return b;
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
static std::wstring nomEvenement(DWORD pid) { return L"Local\\VerreLiquide_" + std::to_wstring(pid); }
// À changer avec le moteur : repère un ancien moteur resté en mémoire après une mise à jour
static std::wstring nomVersion(DWORD pid) { return L"Local\\VerreLiquide_moteur2_" + std::to_wstring(pid); }

static bool allume(const std::wstring& nom) {
    std::wstring v = lireValeur(nom);
    return !v.empty() && v != L"0" && v != L"aucune";
}
static int Wh_GetIntSetting(PCWSTR n) {
    if (!wcscmp(n, L"fenetres.actif")) {
        for (auto e : kEffets) if (!wcsncmp(e, L"fenetres.", 9) && allume(e)) return 1;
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
