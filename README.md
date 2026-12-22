# RPGcraft

Jeu homebrew pour Nintendo DS (fonctionne sur 3DS via une carte R4 en mode DS).
Un monde de blocs en 3D, façon Minecraft, vu de dessus, dans lequel on dirige
des villageois.

![Capture dans un émulateur](docs/capture.png)

## État actuel (squelette)

- Terrain de 16 × 16 colonnes généré aléatoirement : herbe, terre, pierre,
  sable, eau, neige et quelques arbres.
- Seules les faces visibles sont dessinées (environ 700 faces, alors que la DS
  accepte au plus 2048 polygones par image). Le terrain est envoyé au GPU sous
  forme de « display list », ce qui coûte très peu de processeur.
- Caméra orbitale qu'on peut déplacer, tourner, incliner et zoomer.
- 4 villageois qui se promènent au hasard (en attendant les ordres et la
  recherche de chemin).
- Écran du bas : commandes et infos de debug.

## Commandes

| Touche          | Action                          |
|-----------------|---------------------------------|
| Croix           | Déplacer la vue                 |
| L / R           | Tourner autour du point regardé |
| X / B           | Incliner la caméra              |
| A / Y           | Zoomer / dézoomer               |
| SELECT          | Recentrer la caméra             |
| START           | Générer un nouveau monde        |

## Compiler (Windows)

Prérequis : BlocksDS et Nitro Engine installés avec Wonderful Toolchains dans
`/opt/wonderful` (shell **MSYS2 UCRT64**).

Le fichier `~/.bashrc` doit contenir :

```bash
source /opt/wonderful/bin/wf-env
export BLOCKSDS=/opt/wonderful/thirdparty/blocksds/core
export BLOCKSDSEXT=/opt/wonderful/thirdparty/blocksds/external
```

(Si ces variables ne sont pas définies, le Makefile utilise ces mêmes chemins
par défaut.)

Puis, dans le shell UCRT64 :

```bash
cd /c/chemin/vers/RPGcraft   # adapte le chemin
git pull
make
```

On obtient le fichier `rpgcraft.nds`. Pour tout recompiler depuis zéro :
`make clean` puis `make`.

## Télécharger le .nds sans compiler

À chaque modification de `main` (et à chaque pull request), GitHub compile le
jeu automatiquement. Pour récupérer le fichier :

1. va dans l'onglet **Actions** du dépôt ;
2. clique sur la dernière exécution « Compilation du .nds » réussie (coche verte) ;
3. en bas de la page, section **Artifacts**, télécharge `rpgcraft-…` ;
4. c'est un `.zip` : extrais-le pour obtenir `rpgcraft.nds`.

## Tester

1. **melonDS** : ouvre `rpgcraft.nds` avec *File > Open ROM*.
2. **Sur la 3DS avec la R4** :
   - éteins la console et retire la carte microSD de la R4 ;
   - copie `rpgcraft.nds` sur la microSD (à la racine ou dans un dossier) ;
   - remets la microSD dans la R4, la R4 dans la 3DS, et lance la carte
     depuis le menu de la 3DS ;
   - choisis `rpgcraft.nds` dans le menu de la R4.

Remarque : le compteur « Polygones » de l'écran du bas peut rester à 0 sur
certains émulateurs (c'est le cas de DeSmuME) ; seul le compteur « Faces » est calculé par le jeu lui-même.

## Organisation du code

```
Makefile            compilation (BlocksDS + Nitro Engine)
source/main.c       boucle principale, écran du bas, touches globales
source/world.c      stockage des blocs, génération du terrain, maillage
source/camera.c     caméra orbitale
source/villager.c   villageois (promenade aléatoire pour l'instant)
```

Unités : un bloc mesure 0,5 unité 3D. La DS limite les coordonnées des sommets
à ±8 unités, ce qui donne un monde de 32 blocs de large au maximum autour de
l'origine (pour plus grand, il faudra découper le monde en morceaux).

## Prochaines étapes

1. Sélectionner un bloc ou un villageois avec l'écran tactile.
2. Donner des ordres (aller ici, couper un arbre, miner un bloc).
3. Recherche de chemin (A*) sur la grille de blocs.
4. Textures pour les blocs.
