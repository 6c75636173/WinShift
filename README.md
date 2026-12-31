<div align="center">

<img src="docs/icone.png" width="96" alt="">

# WinShift

**La barre des tâches, le clic droit et les fenêtres de Windows, en verre liquide.**
C++ natif, sans compte ni connexion. Tout est éteint au départ : tu allumes ce que tu veux.

![Windows 11](https://img.shields.io/badge/Windows-11%20(64%20bits)-3D86FF)
![C++20](https://img.shields.io/badge/C%2B%2B-20-8B5CF6)
![Licence MIT](https://img.shields.io/badge/licence-MIT-22A35A)
![État : bêta](https://img.shields.io/badge/%C3%A9tat-b%C3%AAta-F97316)

[Télécharger](https://github.com/6c75636173/WinShift/releases/latest) · [Barre des tâches](#barre-des-tâches) · [Mémoire](#mémoire) · [Questions](#questions) · [English](README.en.md)

<img src="docs/bureau.jpg" alt="Un bureau avec la barre WinShift, une bulle de musique, une bulle Discord et un menu en verre">

</div>

## En bref

| Catégorie | Ce que tu peux changer |
|---|---|
| **Barre des tâches** | Applis épinglées et ouvertes, lanceur, centre de contrôle, musique, appel Discord, zoom, aperçus, masquage automatique |
| **Menus** | Verre, cinq thèmes, survol, police, icônes, entrées à masquer, animations |
| **Fenêtres** | Coins, liseré, barre de titre, fenêtre active en couleur, raccourcis |
| **Programmes** | Où les effets s'appliquent, et lesquels |
| **Performances** | Mémoire du PC, logiciels gourmands, économie sur batterie, pause en jeu |
| **Options** | Styles à partager, raccourci général, diagnostic |

## Barre des tâches

<div align="center"><img src="docs/zoom.gif" alt="Les icônes grossissent au passage de la souris"></div>

- **Tes épinglés sont repris** de la barre de Windows au premier lancement. Glisse les icônes pour les ranger.
- **Clic** pour ouvrir ou réduire, **molette** pour passer d'une fenêtre à l'autre, **clic molette** pour une nouvelle fenêtre.
- **Bulle de musique** : titre, pochette et commandes, pour les lecteurs reconnus par Windows (Spotify, navigateurs...).
- **Bulle Discord** : la durée de l'appel, tant que Discord utilise ton micro.
- **Masquage automatique, plusieurs écrans, alignement, taille, espacement** et tout le style du verre.

| Lanceur | Centre de contrôle | Clic droit |
|---|---|---|
| ![Lanceur d'applications avec recherche](docs/lanceur.png) | ![Réseau, mode sombre, musique et volume par logiciel](docs/centre.png) | ![Menu d'une appli dans la barre](docs/menu-barre.png) |

La barre tourne dans l'appli WinShift : elle ne charge rien dans tes autres logiciels.

## Menus

<div align="center"><img src="docs/themes.gif" alt="Les cinq thèmes : Minuit, Givre, Cristal, Néon, Léger"></div>

WinShift lit le vrai menu de Windows et le redessine. Les commandes restent celles de Windows et de tes logiciels.

- **Menu complet de Windows 11**, sans passer par « Afficher plus d'options ».
- **Clic molette sur une entrée** pour ne plus la voir. L'appli permet de la remettre.
- **Ctrl + clic droit** ouvre toujours le menu normal.

## Réglages

| Accueil | Barre des tâches |
|---|---|
| ![Page d'accueil](docs/reglages-accueil.png) | ![Réglages de la barre](docs/reglages-barre.png) |
| **Menus** | **Fenêtres** |
| ![Réglages des menus avec aperçu en direct](docs/reglages-menus.png) | ![Réglages des fenêtres](docs/reglages-fenetres.png) |

<sub>Captures faites dans un environnement de test, avec des applis, une musique et un appel de démonstration.</sub>

## Installation

1. Télécharge `WinShift.zip` dans les [versions publiées](https://github.com/6c75636173/WinShift/releases/latest).
2. Extrais **tout** le dossier : `WinShift.exe` a besoin de `WinShift.dll` à côté de lui.
3. Lance `WinShift.exe`, allume un effet, puis clique sur **Personnaliser**.

L'appli n'est pas signée : Windows peut afficher un avertissement. Ne désactive pas ta protection. Si tu préfères, [compile-la toi-même](#compiler).

**Tu avais Verre liquide 1.x ?** Quitte-la, redémarre le PC, puis lance WinShift : tes réglages sont repris.

> [!WARNING]
> N'ajoute pas de jeux en ligne dans la page Programmes. Un anti-triche peut sanctionner un jeu modifié. WinShift refuse les dossiers de jeux connus, mais ne peut pas tous les reconnaître.

## Mémoire

La règle du projet : **ne rien garder en mémoire qui ne serve pas maintenant.**

- **Fenêtre de réglages fermée, images libérées.** Pareil pour le lanceur et le centre de contrôle.
- **Le fond d'écran n'est lu qu'une fois.** La barre n'en garde que la bande située derrière elle.
- **Des messages plutôt que des vérifications en boucle.** Windows prévient WinShift quand une fenêtre s'ouvre ou se ferme.
- **Rien d'allumé, rien de chargé.** Seules les fonctions utiles aux effets choisis sont branchées.
- **Aucun moteur web.** Pas d'Electron, pas de .NET, et moins de 1 Mo sur le disque.

| Mémoire privée, réglages fermés | |
|---|---:|
| Programme presque vide, pour comparer | 4,6 Mo |
| WinShift, menus seuls | 8,6 Mo |
| WinShift, barre et fenêtres | 12,9 Mo |
| Processus de secours de la barre | 7,6 Mo |

<sub>Mesuré sous Wine 9 : les valeurs sous Windows seront différentes. La page <b>Performances</b> affiche celles de ton PC.</sub>

**Pour consommer le moins possible :** page Performances, bouton **Tout au plus léger**. Laisse éteints **Fond en direct** et **Secondes**, les deux options qui travaillent en continu.

## Comment ça marche

| Effet | Technique |
|---|---|
| Barre des tâches | Fenêtre de WinShift. Celle de Windows est masquée, jamais modifiée |
| « Toutes les fenêtres » | Réglages officiels de Windows, appliqués de l'extérieur |
| Menus, et fenêtres par programme | `WinShift.dll` chargée dans les programmes que **tu** choisis. Au départ, l'Explorateur seulement |

- **Retour à la normale** quand tu quittes l'appli. Si elle s'arrête brutalement, un petit processus de secours rend la barre de Windows.
- **Sécurité anti-plantage** : si un programme plante juste après l'activation, tous les effets sont coupés.
- **Aucune connexion Internet**, aucune statistique. Les réglages sont dans `HKCU\Software\WinShift`.

Le chargement d'une DLL explique qu'un antivirus puisse se méfier. Tout le code est ici pour vérifier.

## Limites

- Projet en **bêta** : garde un point de restauration avant de remplacer ta barre des tâches.
- Les icônes cachées près de l'horloge restent dans la barre de Windows. La flèche **^** la montre pendant 10 secondes.
- La luminosité n'est pas dans le centre de contrôle.
- Les menus dessinés par les logiciels eux-mêmes ne changent pas : navigateurs, Discord, VS Code.
- Programmes 32 bits et programmes lancés en administrateur non pris en charge par les menus.
- Avec « Fond en direct », la barre n'apparaît pas dans les captures d'écran.

## Questions

**La barre de Windows n'est pas revenue ?**
Relance WinShift, éteins la barre, puis quitte. Sinon, redémarre l'Explorateur depuis le Gestionnaire des tâches (Ctrl + Maj + Échap).

**Fermer l'Explorateur Windows fait-il gagner de la RAM ?**
Un peu, mais ça n'en vaut pas la peine : `explorer.exe` affiche aussi le bureau, et Windows sait récupérer sa mémoire. S'il rame, **redémarre-le** depuis la page Performances.

**Comment mettre à jour ?**
Quitte l'appli, redémarre l'Explorateur ou le PC, puis remplace les fichiers.

**Comment désinstaller ?**
Éteins « Lancer avec Windows », quitte l'appli, redémarre le PC, puis supprime le dossier. Pour effacer aussi les réglages, supprime la clé `HKCU\Software\WinShift`.

## Compiler

Sous Ubuntu 24.04 ou WSL :

```sh
sudo apt install g++-mingw-w64-x86-64-posix
sh compiler.sh
```

Le résultat arrive dans `dist/`. Sur GitHub, chaque envoi est compilé automatiquement, et un tag comme `v2.0.0` publie une version.

| Fichier | Rôle |
|---|---|
| `src/appli.cpp` | L'appli de réglages |
| `src/barre.cpp` | La barre, le lanceur, le centre de contrôle et les aperçus |
| `src/systeme.cpp` | Icônes, son, musique, fond d'écran |
| `src/effets.cpp` | Le dessin du verre, les menus et les fenêtres |
| `src/moteur.cpp` | Ce qui est chargé dans les programmes choisis |
| `src/config.hpp` | Les réglages et leurs valeurs de départ |

## Participer

Ouvre une [*issue*](https://github.com/6c75636173/WinShift/issues) avec une capture et le texte de **Options > Copier un diagnostic**. Relis-le avant de l'envoyer : il contient ta version de Windows, tes réglages et les programmes choisis.

## Crédits

- [MinHook](https://github.com/TsudaKageyu/minhook) de Tsuda Kageyu, licence BSD 2 clauses.
- Les mods [Windhawk](https://windhawk.net) *Classic context menu on Windows 11* et *Disable Immersive Context Menus*, pour deux techniques liées au menu de Windows 11.
- [Glass Dock](https://github.com/Nixouuu/glass-dock) de Nixouuu, qui a inspiré la barre. Le code et les dessins de WinShift sont originaux.

Projet indépendant, sans lien avec Microsoft, Apple ni Discord. Sous licence [MIT](LICENSE).
