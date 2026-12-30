<div align="center">

<img src="docs/icone.png" width="96" alt="">

# Verre liquide

**Le clic droit et les fenêtres de Windows, en verre liquide.**
Léger, en C++ natif, sans compte ni connexion. Tout est éteint au départ : tu allumes ce que tu veux.

![Windows 11](https://img.shields.io/badge/Windows-11%20(64%20bits)-3D86FF)
![C++20](https://img.shields.io/badge/C%2B%2B-20-8B5CF6)
![Licence MIT](https://img.shields.io/badge/licence-MIT-22A35A)
![État : bêta](https://img.shields.io/badge/%C3%A9tat-b%C3%AAta-F97316)

[Télécharger](../../releases/latest) · [Mémoire](#mémoire) · [Questions](#questions) · [English](README.en.md)

<img src="docs/banniere.png" alt="Deux menus en verre liquide, thèmes Minuit et Cristal">

</div>

## Ce que ça fait

| | |
|---|---|
| **Menus en verre** | Flou, bords qui déforment l'arrière-plan, liseré lumineux, pastille de survol |
| **Menu complet de Windows 11** | Toutes les entrées du clic droit, sans passer par « Afficher plus d'options » |
| **Fenêtres** | Forme des coins, liseré, barre de titre en verre, Mica, couleur unie ou mode sombre |
| **Cinq thèmes** | Minuit, Givre, Cristal, Néon, Léger, tous modifiables |
| **Réglages en direct** | Aperçu instantané, rien à redémarrer |
| **Pause en plein écran** | Les effets se débranchent pendant un jeu ou une vidéo |
| **Styles à partager** | Un petit fichier `.verre` à enregistrer et à envoyer |

<div align="center">
<img src="docs/themes.gif" alt="Les cinq thèmes, l'un après l'autre">
</div>

## Captures

| Accueil | Menus |
|---|---|
| ![Accueil, tous les effets éteints](docs/accueil.png) | ![Personnalisation des menus avec aperçu](docs/menus.png) |
| **Fenêtres** | **Performances** |
| ![Réglages des fenêtres](docs/fenetres.png) | ![Mémoire utilisée et mode jeu](docs/performances.png) |

<sub>Captures de l'appli dans un environnement de test. Les menus y sont ouverts dans un petit logiciel de démonstration.</sub>

## Installation

1. Télécharge `VerreLiquide.zip` dans les [versions publiées](../../releases/latest).
2. Extrais **tout** le dossier : `VerreLiquide.exe` a besoin de `VerreLiquide.dll` à côté de lui.
3. Lance `VerreLiquide.exe`, allume un effet, puis clique sur **Personnaliser**.

L'appli n'est pas signée : Windows peut afficher un avertissement. Ne désactive pas ta protection. Si tu préfères, [compile-la toi-même](#compiler).

> [!WARNING]
> N'ajoute pas de jeux en ligne dans la page Programmes. Un anti-triche peut sanctionner un jeu dont l'affichage est modifié.

## Mémoire

La règle du projet : **ne rien garder en mémoire qui ne serve pas maintenant.**

- **Fenêtre fermée, images libérées.** L'appli reste près de l'horloge sans garder ses décors ni ses aperçus.
- **Rien d'allumé, rien de chargé.** Le moteur n'est chargé qu'au premier effet activé.
- **Seulement le nécessaire.** Avec les menus seuls, les fonctions liées aux fenêtres ne sont pas branchées, et inversement.
- **Un menu fermé ne coûte presque rien.** Ses images sont créées à l'ouverture et libérées à la fermeture.
- **Surveillance au ralenti.** Toutes les 4 secondes fenêtre fermée, arrêtée si aucun effet n'est allumé.
- **Aucun moteur web.** Pas d'Electron, pas de .NET : du Win32 et moins de 1 Mo sur le disque.

| Mémoire privée | Verre liquide 1.0 | Verre liquide 1.1 |
|---|---:|---:|
| Fenêtre ouverte | 15,2 Mo | 14,3 Mo |
| Fenêtre fermée | 15,3 Mo | **8,7 Mo** |

<sub>Mesuré sous Wine 9, où un programme presque vide prend déjà 4,6 Mo. Les valeurs sous Windows seront différentes : la page <b>Performances</b> affiche celles de ton PC.</sub>

**Pour consommer le moins possible :** page Performances, bouton **Tout au plus léger**, et active **Pause en plein écran** si tu joues.

## Comment ça marche

L'appli charge `VerreLiquide.dll` dans les programmes que **tu** as choisis, et seulement ceux-là. Au départ, c'est l'Explorateur uniquement. Le moteur lit alors le vrai menu de Windows et le redessine : les commandes restent celles de Windows et de tes logiciels.

- **Retour à la normale automatique** quand tu quittes l'appli, ou si elle s'arrête brutalement.
- **Sécurité anti-plantage** : si un programme plante juste après l'activation, tous les effets sont coupés.
- **Ctrl + clic droit** ouvre toujours le menu normal de Windows.
- **Aucune connexion Internet**, aucune statistique. Les réglages sont dans `HKCU\Software\VerreLiquide`.

Cette technique explique qu'un antivirus puisse se méfier. Tout le code est ici pour vérifier.

## Limites

- Les menus dessinés par les logiciels eux-mêmes ne changent pas : navigateurs, Discord, VS Code.
- Les menus « Fichier, Édition… » en haut des fenêtres non plus.
- Programmes 32 bits et programmes lancés en administrateur non pris en charge.
- L'arrière-plan d'un menu est figé à son ouverture.
- Avec un lecteur d'écran ou un contraste élevé, le menu normal de Windows est gardé.

## Questions

**Fermer l'Explorateur Windows fait-il gagner de la RAM ?**
Un peu, mais ça n'en vaut pas la peine. `explorer.exe` affiche aussi le bureau et la barre des tâches, et Windows sait récupérer sa mémoire quand un autre programme en a besoin. S'il a gonflé ou s'il rame, **redémarre-le** plutôt : il y a un bouton dans la page Performances.

**Comment mettre à jour ?**
Quitte l'appli, redémarre l'Explorateur ou le PC, puis remplace les fichiers. Windows garde `VerreLiquide.dll` ouverte jusque-là.

**Comment désinstaller ?**
Éteins « Lancer avec Windows », quitte l'appli, redémarre l'Explorateur, puis supprime le dossier. Pour effacer aussi les réglages, supprime la clé `HKCU\Software\VerreLiquide`.

**L'Explorateur ne répond plus ?**
Ctrl + Maj + Échap, puis termine « Verre liquide ». Les effets se retirent tout seuls.

## Compiler

Sous Ubuntu, Debian ou WSL :

```sh
sudo apt install g++-mingw-w64-x86-64-posix
sh compiler.sh
```

Le résultat arrive dans `dist/`. Sur GitHub, chaque envoi est aussi compilé automatiquement, et un tag comme `v1.1.0` publie une version.

| Fichier | Rôle |
|---|---|
| `src/appli.cpp` | L'appli de réglages |
| `src/moteur.cpp` | Ce qui est chargé dans les programmes choisis |
| `src/effets.cpp` | Le dessin du verre, les menus et les fenêtres |
| `src/config.hpp` | Les réglages et leurs valeurs de départ |

## Participer

Le projet est en bêta. Pour signaler un problème, ouvre une *issue* avec ta version de Windows (`Win + R`, puis `winver`), les effets allumés et une capture.

## Crédits

- [MinHook](https://github.com/TsudaKageyu/minhook) de Tsuda Kageyu, licence BSD 2 clauses.
- Les mods [Windhawk](https://windhawk.net) *Classic context menu on Windows 11* et *Disable Immersive Context Menus*, pour deux techniques liées au menu de Windows 11.

Projet indépendant, sans lien avec Microsoft ni Apple. Sous licence [MIT](LICENSE).
