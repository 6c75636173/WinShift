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

[Fonctions](#fonctions) · [Installation](#installation) · [Sécurité](#sécurité-et-vie-privée) · [Mémoire](#mémoire) · [Questions](#questions) · [Nouveautés](CHANGELOG.md) · [English](README.en.md)

<img src="docs/bureau.jpg" alt="Un bureau avec la barre WinShift, son centre de contrôle ouvert et une fenêtre de fichiers en verre">

</div>

> [!IMPORTANT]
> WinShift est en **bêta**. Créez un point de restauration avant de remplacer votre barre des tâches.

## Fonctions

### Barre des tâches

<div align="center"><img src="docs/zoom.gif" alt="Les icônes grossissent au passage de la souris et la barre se bombe au-dessus d'elles"></div>

- **Du vrai verre** : sombre, transparent, à peine flouté, avec chaque icône posée sur sa petite plaque.
- **Vos applis** : les épinglées sont reprises de la barre de Windows au premier lancement, et se rangent en les glissant.
- **Des panneaux qui coulent** : chacun sort de son bouton comme une goutte, puis se détache.
- **À votre goût** : taille, zoom au survol, couleurs, alignement, masquage automatique, plusieurs écrans, aperçus des fenêtres.

<div align="center"><img src="docs/goutte.gif" width="440" alt="Le calendrier sort de l'horloge comme une goutte, puis y retourne"></div>

| Lanceur avec recherche | Centre de contrôle | Calendrier |
|---|---|---|
| ![Lanceur d'applications avec recherche](docs/lanceur.png) | ![Réseau, mode sombre, musique, luminosité et volume par logiciel](docs/centre.png) | ![L'heure, le mois et l'accès aux notifications de Windows](docs/calendrier.png) |
| **Musique** | **Appel Discord** | **Applis en arrière-plan** |
| ![Pochette, avancée du morceau, commandes et volume](docs/musique.png) | ![Durée de l'appel, micro et volume](docs/discord.png) | ![Les icônes habituelles de l'horloge, en liste](docs/icones.png) |

La musique vient des lecteurs que Windows reconnaît. La bulle Discord apparaît tant que Discord utilise votre micro.

### Menus du clic droit

<div align="center"><img src="docs/themes.gif" alt="Les six thèmes : Liquide, Minuit, Givre, Cristal, Néon, Léger"></div>

- **Six thèmes** modifiables, avec un aperçu en direct.
- **Le menu complet de Windows 11**, sans passer par « Afficher plus d'options ». Il s'allume avec les menus en verre : le petit menu de l'Explorateur, dessiné par Windows, ne peut pas changer de matière.
- **Un tri facile** : un clic molette masque une entrée, l'appli permet de la remettre.

WinShift redessine le vrai menu : les commandes restent celles de Windows et de vos logiciels.

### Fenêtres

<div align="center"><img src="docs/fenetre.jpg" width="720" alt="Une fenêtre de fichiers en verre : le fond d'écran se devine derrière, flouté"></div>

- **L'Explorateur de fichiers en verre**, ainsi que les logiciels que vous choisissez, avec une transparence réglable
- Coins arrondis, petits ou carrés, et liseré de couleur
- Barre de titre en verre dépoli, en Mica ou en couleur unie
- Fenêtre active repérée par sa propre couleur
- Raccourcis pour garder une fenêtre au premier plan, la centrer ou la rendre transparente

### Et aussi

- **En français et en anglais**, selon la langue de Windows ou votre choix
- **Au clavier** : **Tab**, les flèches et **Entrée** suffisent dans les réglages et les volets ; **Ctrl + Alt + Espace** ouvre le lanceur, si vous l'activez
- **Lecteurs d'écran** : chaque commande annonce son nom et son état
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
| **Options** | **En anglais** |
| ![Langue, démarrage et partage](docs/reglages-options.png) | ![La page d'accueil en anglais](docs/settings-en.png) |
| **Programmes** | **Clic droit dans la barre** |
| ![Le choix des programmes, et de ce qui change pour chacun](docs/reglages-programmes.png) | ![Ouvrir, détacher, déplacer](docs/menu-barre.png) |

</details>

<sub>Captures faites dans un environnement de test, avec des applis, une musique et un appel de démonstration. Le flou derrière les fenêtres est dessiné par Windows : il est reproduit sur ces images.</sub>

## Installation

**Il vous faut** Windows 11 en 64 bits. La barre de titre en verre demande la version 22H2 ou plus récente.

1. Téléchargez `WinShift.zip` dans la [dernière version](https://github.com/6c75636173/WinShift/releases/latest).
2. Extrayez **tout** le dossier : `WinShift.exe` a besoin des autres fichiers à côté de lui.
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
- **La barre de Windows est masquée, jamais modifiée.** Si WinShift s'arrête brutalement, `WinShiftSecours.exe` la rétablit et rend aux fenêtres leur apparence.
- **Pour les menus en verre**, `WinShift.dll` est chargée dans les programmes que vous choisissez. Au départ, c'est l'Explorateur uniquement.
- **Pour les fenêtres en verre**, rien n'est chargé nulle part : WinShift rend la fenêtre un peu transparente et place derrière elle une vitre vide, que Windows floute.
- **Pour les icônes près de l'horloge**, WinShift reçoit ce que les logiciels envoient à la barre de Windows, puis le lui transmet. Rien n'est enregistré.
- **En cas de plantage** d'un programme juste après l'activation, tous les effets sont coupés.

Le chargement d'une DLL dans un autre programme explique qu'un antivirus puisse se méfier. Le code est entièrement ouvert pour que vous puissiez le vérifier.

## Mémoire

WinShift est écrit en C++ natif, sans moteur web ni .NET, et prend environ 1,2 Mo sur le disque. Sa règle : **ne rien garder en mémoire qui ne serve pas maintenant.** Les images d'un panneau sont libérées quand il se ferme, et seules les fonctions utiles aux effets allumés sont chargées.

| Mémoire privée, réglages fermés | |
|---|---:|
| Programme presque vide, pour comparer | 4,6 Mo |
| WinShift, menus seuls | 8,6 Mo |
| WinShift, barre et icônes | 16,2 Mo |
| WinShift, tout allumé | 18,3 Mo |
| `WinShiftSecours.exe` | 3,3 Mo |

<sub>Mesuré sous Wine 9. Les valeurs seront différentes sous Windows : la page <b>Performances</b> affiche celles de votre PC.</sub>

Pour consommer le moins possible, ouvrez la page Performances et cliquez sur **Tout au plus léger**.

## Limites connues

- La luminosité ne s'affiche que si l'écran accepte d'être réglé par Windows : la plupart des portables, et certains écrans externes.
- Le volume, le réseau et la batterie gardent l'icône de WinShift. Les notifications restent celles de Windows.
- Les menus que les logiciels dessinent eux-mêmes ne changent pas : navigateurs, Discord, VS Code.
- Les menus en verre ne couvrent ni les programmes 32 bits, ni ceux lancés en administrateur. Les fenêtres en verre laissent seulement de côté les seconds.
- Quand vous déplacez vite une fenêtre en verre, son flou peut la suivre avec une image de retard.
- Le verre de la barre montre votre fond d'écran. Avec un fond animé, allumez « Fond en direct ».
- Avec l'option « Fond en direct », la barre n'apparaît pas dans les captures d'écran.

## Questions

**Le verre ne s'applique pas dans l'Explorateur de fichiers ?**
Pour le clic droit, vérifiez que **Menu complet de Windows 11** est allumé dans la page Menus. Pour la fenêtre elle-même, allumez **Fenêtres en verre** dans la page Fenêtres. Après une mise à jour, redémarrez le PC.

**WinShift ralentit-il les jeux ?**
Activez **Pause en plein écran** : les effets se débranchent pendant la partie.

**Fermer l'Explorateur Windows fait-il gagner de la mémoire ?**
Un peu, mais vous perdez aussi le bureau. S'il rame, redémarrez-le plutôt depuis la page Performances.

**Pourquoi la luminosité n'apparaît-elle pas ?**
L'écran ne se laisse pas régler par Windows. Sur un écran externe, cherchez « DDC/CI » dans son propre menu et activez-le.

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
| `src/barre.cpp` | La barre et les aperçus |
| `src/volets.cpp` | Le lanceur, le centre de contrôle et les autres panneaux |
| `src/liquide.cpp` | Le verre qui se bombe et se rejoint comme des gouttes |
| `src/vitre.cpp` | Les fenêtres en verre |
| `src/icones.cpp` | Les icônes près de l'horloge |
| `src/systeme.cpp` | Icônes des applis, son, musique, fond d'écran |
| `src/luminosite.cpp` | La luminosité des écrans |
| `src/travail.cpp` | Le rythme des animations et le travail en arrière-plan |
| `src/acces.cpp` | La description pour les lecteurs d'écran |
| `src/langue.hpp` | Les textes anglais |
| `src/secours.c` | La remise en état après un arrêt brutal |
| `src/effets.cpp` | Les menus, les barres de titre et les outils de dessin |
| `src/moteur.cpp` | Ce qui est chargé dans les programmes choisis |
| `src/config.hpp` | Les réglages et leurs valeurs de départ |

</details>

## Participer

Un bug, une idée ? [Ouvrez une *issue*](https://github.com/6c75636173/WinShift/issues/new/choose) avec une capture et le texte de **Options > Copier un diagnostic**. Relisez-le avant de l'envoyer : il contient votre version de Windows, vos réglages et les programmes choisis.

## Crédits

- [MinHook](https://github.com/TsudaKageyu/minhook) de Tsuda Kageyu, licence BSD 2 clauses
- Les mods [Windhawk](https://windhawk.net) *Classic context menu on Windows 11* et *Disable Immersive Context Menus*, pour deux techniques liées au menu de Windows 11
- Le mod Windhawk [*Frosted Window Blur*](https://windhawk.net/mods/frosted-window-blur) de JeremyWayne93, licence MIT, pour le principe de la vitre floutée placée derrière une fenêtre
- [ManagedShell](https://github.com/cairoshell/ManagedShell) de Cairo Shell, dont l'étude a permis de comprendre comment Windows transmet les icônes près de l'horloge
- [Glass Dock](https://github.com/Nixouuu/glass-dock) de Nixouuu, qui a inspiré la barre, ses panneaux et leur verre. Le code et les dessins de WinShift sont originaux.

Projet indépendant, sans lien avec Microsoft, Apple ni Discord. Distribué sous licence [MIT](LICENSE).
