# Nouveautés

## 2.4.0

### Ajouts

- **Nouveau verre pour la barre** : sombre, transparent, à peine flouté, avec un fin contour. La barre se bombe au-dessus de l'icône survolée, et chaque icône a sa petite plaque de verre
- **Panneaux liquides** : ils sortent de leur bouton comme une goutte, s'en détachent, puis y retournent
- Trois nouveaux panneaux : calendrier, musique et appel Discord, avec le micro et le volume
- **Fenêtres en verre** : l'Explorateur de fichiers en entier, et les logiciels de votre choix, avec une transparence réglable
- La batterie a sa place dans la barre, et la bulle de musique s'anime pendant la lecture
- Thème de menu « Liquide », et bouton « Verre liquide » pour donner cette apparence à la barre

### Corrections

- La barre pouvait afficher une couleur unie au lieu du fond d'écran, selon la taille de l'image et de l'écran
- Le verre du clic droit ne s'appliquait pas dans l'Explorateur de fichiers sans « Menu complet de Windows 11 » : les deux s'allument maintenant ensemble
- Les fonds d'écran ajustés, étirés, centrés ou étendus sur plusieurs écrans sont pris en compte
- Avec le masquage automatique, la barre restait affichée au démarrage
- Après un arrêt brutal de WinShift, Windows gardait la place de l'ancienne barre et la nouvelle s'affichait trop haut
- La barre reprend sa place quand une autre barre arrive en bas de l'écran ou s'en va
- L'ancien panneau pouvait laisser une trace dans le verre du suivant
- Sur un petit écran, les volumes par logiciel pouvaient recouvrir les boutons du bas

### Changements

- Après la mise à jour, la barre prend une fois la nouvelle apparence. Vos applis épinglées et vos autres réglages sont conservés
- Les boutons de musique de la barre laissent leur place au panneau. Une option les remet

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
