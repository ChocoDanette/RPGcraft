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
- 4 villageois. On en sélectionne un en le touchant au stylet, puis on touche
  le terrain pour l'y envoyer : il calcule son chemin (A*) en contournant
  l'eau, les arbres et les marches de plus d'un bloc. Si l'endroit est
  inaccessible, il va au plus près. Les autres se promènent au hasard.
- La 3D est sur l'écran du bas (tactile) ; l'écran du haut affiche les
  commandes, la sélection et des infos de debug.

## Commandes

| Touche          | Action                          |
|-----------------|---------------------------------|
| Stylet sur un villageois | Le sélectionner (ou le libérer) |
| Stylet sur le terrain    | Envoyer le villageois choisi    |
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


## Organisation du code

```
Makefile            compilation (BlocksDS + Nitro Engine)
source/main.c       boucle principale, écran du bas, touches globales
source/world.c      stockage des blocs, génération du terrain, maillage
source/camera.c     caméra orbitale
source/villager.c   villageois (sélection, ordres, déplacements)
source/path.c       recherche de chemin A* sur la grille de colonnes
```

Unités : un bloc mesure 0,5 unité 3D. La DS limite les coordonnées des sommets
à ±8 unités, ce qui donne un monde de 32 blocs de large au maximum autour de
l'origine (pour plus grand, il faudra découper le monde en morceaux).

## Prochaines étapes

1. Ordres de travail : couper un arbre, miner un bloc (le villageois va à
   côté puis retire le bloc, et le maillage est reconstruit).
2. Inventaire / ressources récoltées.
3. Textures pour les blocs.
