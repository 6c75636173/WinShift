// Réglages partagés entre l'appli et le moteur. Tout est rangé dans HKCU\Software\VerreLiquide.
#pragma once
#include <windows.h>
#include <string>

static const wchar_t kCle[] = L"Software\\VerreLiquide";

// Tous les effets sont éteints au départ. Les curseurs ont juste une valeur de base, utilisée une fois l'effet activé.
struct Defaut { const wchar_t* nom; const wchar_t* valeur; };
static const Defaut kDefauts[] = {
    {L"menus.actif", L"0"}, {L"menus.classique", L"0"}, {L"menus.style", L"sombre"}, {L"menus.opacite", L"60"}, {L"menus.flou", L"14"},
    {L"menus.liquide", L"60"}, {L"menus.arrondi", L"14"}, {L"menus.couleur", L"#3D86FF"}, {L"menus.taille", L"normal"}, {L"menus.icones", L"0"},
    {L"menus.ombre", L"0"}, {L"menus.animation", L"0"}, {L"menus.ctrl", L"1"}, {L"fenetres.actif", L"0"}, {L"fenetres.coins", L"0"},
    {L"fenetres.lisere", L"0"}, {L"fenetres.couleurLisere", L"#8A8F99"}, {L"fenetres.matiere", L"aucune"}, {L"fenetres.sombre", L"0"}};

static std::wstring lireValeur(const std::wstring& nom) {
    wchar_t b[2048];
    DWORD t = sizeof b;
    if (RegGetValueW(HKEY_CURRENT_USER, kCle, nom.c_str(), RRF_RT_REG_SZ, nullptr, b, &t) == ERROR_SUCCESS) return b;
    for (auto& d : kDefauts) if (nom == d.nom) return d.valeur;
    return L"";
}
static void ecrireValeur(const std::wstring& nom, const std::wstring& v) {
    RegSetKeyValueW(HKEY_CURRENT_USER, kCle, nom.c_str(), REG_SZ, v.c_str(), (DWORD)((v.size() + 1) * 2));
}
static std::wstring nomEvenement(DWORD pid) { return L"Local\\VerreLiquide_" + std::to_wstring(pid); }

static int Wh_GetIntSetting(PCWSTR n) {
    std::wstring v = lireValeur(n);
    if (!wcscmp(n, L"fenetres.actif")) return lireValeur(L"fenetres.coins") == L"1" || lireValeur(L"fenetres.lisere") == L"1" || lireValeur(L"fenetres.sombre") == L"1" || lireValeur(L"fenetres.matiere") != L"aucune";
    return _wtoi(v.c_str());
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
