<div align="center">

<img src="docs/icone.png" width="96" alt="">

# WinShift

**La barre des tâches, le clic droit et les fenêtres de Windows 11, en verre liquide.**
Gratuit, open source, sans compte ni connexion. Tout est éteint au départ : vous allumez seulement ce qui vous plaît.

[![Télécharger](https://img.shields.io/badge/T%C3%A9l%C3%A9charger-WinShift-3D86FF?style=for-the-badge)](https://github.com/6c75636173/WinShift/releases/latest)

![Windows 11](https://img.shields.io/badge/Windows-11%20(64%20bits)-3D86FF)
![C++20](https://img.shields.io/badge/C%2B%2B-20-8B5CF6)
![Licence MIT](https://img.shields.io/badge/licence-MIT-22A35A)
![État : bêta](https://img.shields.io/badge/%C3%A9tat-b%C3%AAta-F97316)

[Fonctions](#fonctions) · [Installation](#installation) · [Sécurité](#sécurité-et-vie-privée) · [Mémoire](#mémoire) · [Questions](#questions) · [English](README.en.md)

<img src="docs/bureau.jpg" alt="Un bureau avec la barre WinShift, une bulle de musique, une bulle Discord et un menu en verre">

</div>

> [!IMPORTANT]
> WinShift est en **bêta**. Créez un point de restauration avant de remplacer votre barre des tâches.

## Fonctions

### Barre des tâches

<div align="center"><img src="docs/zoom.gif" alt="Les icônes grossissent au passage de la souris"></div>

- **Vos applis** : les épinglées sont reprises de la barre de Windows au premier lancement, et se rangent en les glissant.
- **Musique** : titre, pochette et commandes, pour les lecteurs que Windows reconnaît.
- **Appel Discord** : une bulle avec la durée, tant que Discord utilise votre micro.
- **À votre goût** : taille, zoom, alignement, masquage automatique, plusieurs écrans, aperçus des fenêtres.

| Lanceur avec recherche | Centre de contrôle | Clic droit |
|---|---|---|
| ![Lanceur d'applications avec recherche](docs/lanceur.png) | ![Réseau, mode sombre, musique et volume par logiciel](docs/centre.png) | ![Menu d'une appli dans la barre](docs/menu-barre.png) |

### Menus du clic droit

<div align="center"><img src="docs/themes.gif" alt="Les cinq thèmes : Minuit, Givre, Cristal, Néon, Léger"></div>

- **Cinq thèmes** modifiables, avec un aperçu en direct.
- **Le menu complet de Windows 11**, sans passer par « Afficher plus d'options ».
- **Un tri facile** : un clic molette masque une entrée, l'appli permet de la remettre.

WinShift redessine le vrai menu : les commandes restent celles de Windows et de vos logiciels.

### Fenêtres

- Coins arrondis, petits ou carrés, et liseré de couleur
- Barre de titre en verre dépoli, en Mica ou en couleur unie
- Fenêtre active repérée par sa propre couleur
- Raccourcis pour garder une fenêtre au premier plan, la centrer ou la rendre transparente

### Et aussi

- **Performances** : mémoire du PC, logiciels les plus gourmands, économie sur batterie, pause en plein écran
- **Styles à partager** dans un petit fichier `.winshift`
- **Par programme** : menus, fenêtres, ou les deux

<details>
<summary><b>Voir les écrans de réglages</b></summary>
<br>

| Accueil | Barre des tâches |
|---|---|
| ![Page d'accueil](docs/reglages-accueil.png) | ![Réglages de la barre](docs/reglages-barre.png) |
| **Menus** | **Fenêtres** |
| ![Réglages des menus avec aperçu en direct](docs/reglages-menus.png) | ![Réglages des fenêtres](docs/reglages-fenetres.png) |

</details>

<sub>Captures faites dans un environnement de test, avec des applis, une musique et un appel de démonstration.</sub>

## Installation

**Il vous faut** Windows 11 en 64 bits. La barre de titre en verre demande la version 22H2 ou plus récente.

1. Téléchargez `WinShift.zip` dans la [dernière version](https://github.com/6c75636173/WinShift/releases/latest).
2. Extrayez **tout** le dossier : `WinShift.exe` a besoin de `WinShift.dll` à côté de lui.
3. Lancez `WinShift.exe`, allumez un effet, puis cliquez sur **Personnaliser**.

L'appli n'est pas signée, Windows peut donc afficher un avertissement. Ne désactivez pas votre protection : en cas de doute, [compilez WinShift vous-même](#compiler).

> [!WARNING]
> N'ajoutez pas de jeux en ligne dans la page Programmes : un anti-triche peut sanctionner un jeu modifié. WinShift refuse les dossiers de jeux connus, mais ne peut pas tous les reconnaître.

### Revenir en arrière

| Situation | Que faire |
|---|---|
| Retrouver un menu normal | **Ctrl + clic droit** |
| Tout éteindre | Accueil, puis **Tout couper** |
| La barre de Windows n'est pas revenue | Relancez WinShift, éteignez la barre, puis quittez |
| L'Explorateur ne répond plus | **Ctrl + Maj + Échap**, puis terminez WinShift |

## Sécurité et vie privée

- **Aucune connexion Internet** et aucune statistique. Vos réglages restent sur votre PC, dans `HKCU\Software\WinShift`.
- **La barre de Windows est masquée, jamais modifiée.** Si WinShift s'arrête brutalement, un petit processus de secours la rétablit.
- **Pour les menus en verre**, `WinShift.dll` est chargée dans les programmes que vous choisissez. Au départ, c'est l'Explorateur uniquement.
- **En cas de plantage** d'un programme juste après l'activation, tous les effets sont coupés.

Le chargement d'une DLL dans un autre programme explique qu'un antivirus puisse se méfier. Le code est entièrement ouvert pour que vous puissiez le vérifier.

## Mémoire

WinShift est écrit en C++ natif, sans moteur web ni .NET, et prend moins de 1 Mo sur le disque. Sa règle : **ne rien garder en mémoire qui ne serve pas maintenant.** Les images sont libérées dès qu'une fenêtre se ferme, et seules les fonctions utiles aux effets allumés sont chargées.

| Mémoire privée, réglages fermés | |
|---|---:|
| Programme presque vide, pour comparer | 4,6 Mo |
| WinShift, menus seuls | 8,6 Mo |
| WinShift, barre et fenêtres | 12,9 Mo |
| Processus de secours de la barre | 7,6 Mo |

<sub>Mesuré sous Wine 9. Les valeurs seront différentes sous Windows : la page <b>Performances</b> affiche celles de votre PC.</sub>

Pour consommer le moins possible, ouvrez la page Performances et cliquez sur **Tout au plus léger**.

## Limites connues

- Les icônes près de l'horloge restent dans la barre de Windows. La flèche **^** l'affiche pendant 10 secondes.
- Les menus que les logiciels dessinent eux-mêmes ne changent pas : navigateurs, Discord, VS Code.
- Les menus en verre ne couvrent ni les programmes 32 bits, ni ceux lancés en administrateur.
- Avec l'option « Fond en direct », la barre n'apparaît pas dans les captures d'écran.
- Une fenêtre rendue transparente au clavier le reste après la fermeture de WinShift. Remettez-la d'abord à 100 %.
- L'interface est en français uniquement.

## Questions

**WinShift ralentit-il les jeux ?**
Activez **Pause en plein écran** : les effets se débranchent pendant la partie.

**Fermer l'Explorateur Windows fait-il gagner de la mémoire ?**
Un peu, mais vous perdez aussi le bureau. S'il rame, redémarrez-le plutôt depuis la page Performances.

**Comment mettre à jour ?**
Quittez WinShift, redémarrez le PC, puis remplacez les fichiers. Vos réglages sont conservés.

**Comment désinstaller ?**
Éteignez « Lancer avec Windows », quittez WinShift, redémarrez le PC, puis supprimez le dossier. Pour effacer aussi vos réglages, supprimez la clé `HKCU\Software\WinShift`.

## Compiler

Sous Ubuntu 24.04 ou WSL :

```sh
sudo apt install g++-mingw-w64-x86-64-posix
sh compiler.sh
```

Le résultat arrive dans `dist/`.

<details>
<summary><b>Organisation du code</b></summary>
<br>

| Fichier | Rôle |
|---|---|
| `src/appli.cpp` | L'appli de réglages |
| `src/barre.cpp` | La barre, le lanceur, le centre de contrôle et les aperçus |
| `src/systeme.cpp` | Icônes, son, musique, fond d'écran |
| `src/effets.cpp` | Le dessin du verre, les menus et les fenêtres |
| `src/moteur.cpp` | Ce qui est chargé dans les programmes choisis |
| `src/config.hpp` | Les réglages et leurs valeurs de départ |

</details>

## Participer

Un bug, une idée ? [Ouvrez une *issue*](https://github.com/6c75636173/WinShift/issues) avec une capture et le texte de **Options > Copier un diagnostic**. Relisez-le avant de l'envoyer : il contient votre version de Windows, vos réglages et les programmes choisis.

## Crédits

- [MinHook](https://github.com/TsudaKageyu/minhook) de Tsuda Kageyu, licence BSD 2 clauses
- Les mods [Windhawk](https://windhawk.net) *Classic context menu on Windows 11* et *Disable Immersive Context Menus*, pour deux techniques liées au menu de Windows 11
- [Glass Dock](https://github.com/Nixouuu/glass-dock) de Nixouuu, qui a inspiré la barre. Le code et les dessins de WinShift sont originaux.

Projet indépendant, sans lien avec Microsoft, Apple ni Discord. Distribué sous licence [MIT](LICENSE).
