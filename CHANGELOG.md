# Nouveautés

## 2.3.0

### Animations

- Toutes les animations suivent maintenant le rythme de l'écran et le temps écoulé, au lieu d'un minuteur que les mouvements de la souris ralentissaient
- Icônes, liste des applis, son, réseau et fond d'écran se chargent en arrière-plan : la barre n'attend plus leur réponse
- Chaque image demande moins de calculs, et rien n'est redessiné quand rien ne bouge
- Nouveau : ouverture et fermeture des panneaux en douceur, arrivée et départ des applis dans la barre, défilement progressif du lanceur et des réglages
- L'icône que vous déplacez suit la souris, et les autres s'écartent

### Corrections

- Avec les icônes près de l'horloge, la place réservée en bas de l'écran pouvait être perdue, pour WinShift comme pour d'autres logiciels
- Discord, Steam, Riot, EA, Ubisoft Connect et Battle.net pouvaient apparaître deux fois : une fois épinglés, une fois ouverts
- La barre pouvait rester devant un jeu ou une vidéo en plein écran
- La barre de Windows pouvait réapparaître un instant par-dessus celle de WinShift
- L'aperçu d'une fenêtre pouvait s'ouvrir par-dessus un menu, ou clignoter d'une icône à l'autre
- Un appui très bref en dehors d'un menu ne le fermait pas toujours
- Un arrêt brutal était possible quand une appli se fermait pendant que la souris survolait la barre

### Changements

- La barre garde quelques images de plus en mémoire, environ 3 Mo, en échange de sa fluidité

## 2.2.0

### Ajouts

- Icônes des logiciels près de l'horloge, dans la barre ou dans un volet
- Luminosité dans le centre de contrôle, pour les portables et les écrans externes compatibles
- Interface en anglais
- Navigation au clavier dans les réglages, le lanceur et le centre de contrôle
- Noms et états des commandes pour les lecteurs d'écran
- Raccourci **Ctrl + Alt + Espace** pour ouvrir le lanceur, éteint au départ

### Corrections

- Une fenêtre rendue transparente ou gardée au premier plan revient à la normale quand WinShift se ferme, même brutalement
- La durée d'un appel Discord ne repart plus de zéro quand WinShift redémarre

### Changements

- Le processus de secours devient un petit programme à part, `WinShiftSecours.exe`, plus léger en mémoire
- L'appli vouvoie, comme le README

## 2.1.0

- README réécrit pour les visiteurs

## 2.0.0

- Le projet devient WinShift
- Barre des tâches en verre, avec lanceur, centre de contrôle, musique, appel Discord et aperçus
- Menus et fenêtres : davantage de réglages, thèmes et raccourcis
- Pages Programmes, Performances et Options
