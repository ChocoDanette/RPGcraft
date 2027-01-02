# RPGcraft

Jeu homebrew pour Nintendo DS (fonctionne sur 3DS via une carte R4 en mode DS).
Un monde de blocs en 3D, façon Minecraft, vu de dessus, dans lequel on dirige
des villageois.

![Capture dans un émulateur](docs/capture.png)

## État actuel

- Terrain de 64 × 64 colonnes (12 blocs de haut) généré aléatoirement :
  herbe, terre, pierre, sable, eau, neige et environ 70 arbres.
- Le monde est découpé en *chunks* de 8 × 8 colonnes. Chaque chunk a son
  propre maillage (une « display list » envoyée au GPU par DMA), qui ne
  contient que les faces visibles ; les faces latérales identiques empilées
  sont fusionnées. On ne dessine que les chunks dans le champ de la caméra,
  du plus proche au plus lointain, sans dépasser le budget de la DS
  (6144 sommets, soit 1536 quads par image).
- Caméra orbitale qu'on peut déplacer, tourner, incliner et zoomer.
- 6 villageois. On en choisit un en le touchant au stylet, puis on touche le
  terrain pour lui donner un ordre :
  - **aller** quelque part (il calcule son chemin en contournant l'eau, les
    arbres et les marches de plus d'un bloc ; si l'endroit est inaccessible,
    il va au plus près) ;
  - **couper un arbre** (toucher le tronc ou le feuillage) : il va à côté,
    travaille, et l'arbre disparaît (+ bois) ;
  - **miner un bloc** (bouton pioche) : il va à côté, travaille, et le bloc
    disparaît (+ la ressource). La pierre est plus longue à miner.
  - **construire** (bouton bloc) : il pose un bloc contre la face touchée,
    pris dans les ressources. Retoucher le bouton change de matériau :
    planches (faites avec le bois), pierre, terre, sable. Poser un bloc dans
    l'eau la remplace, pour faire des ponts. Les villageois peuvent marcher
    sur les blocs posés et les remonter s'ils ne font qu'un bloc de haut.
- **Chantiers en zone** : en mode pioche ou bloc, **glisse le stylet** d'un
  bloc à un autre pour tracer un rectangle (16 × 16 au maximum, 8 chantiers
  en même temps). Tous les villageois libres viennent y travailler, sans
  qu'il faille les choisir :
  - zone à miner : ils creusent tout le rectangle, de haut en bas, jusqu'au
    niveau le plus bas touché (les arbres dedans sont abattus) ;
  - zone à construire : ils posent une couche du matériau choisi sur tout le
    rectangle, au niveau de la première face touchée (pratique pour un sol ou
    un pont). Le chantier attend s'il n'y a plus de matériau en stock.
  - Maintenir SELECT une seconde annule tous les chantiers.
- Les ressources récoltées s'affichent sur l'écran du haut.
- Les blocs ont des **textures** 16 × 16 (herbe, terre, pierre, sable, eau,
  neige, écorce, cernes du bois, feuilles, planches) fabriquées au démarrage
  par le jeu : pas de fichier image à gérer.
- Un **brouillard** couleur ciel cache le bord de la zone affichée ; il suit
  le zoom.
- **Sauvegarde sur la carte SD** (`/Games/rpgcraft.sav`) : le monde, les
  villageois, le stock et les chantiers. La partie est rechargée au
  démarrage, sauvegardée automatiquement toutes les 2 minutes, et tout de
  suite avec **L + R**. Pour recommencer à zéro : START (nouveau monde) ou
  supprimer `rpgcraft.sav` de la carte.
- Les villageois qui n'ont pas d'ordre se promènent.
- **Cycle jour / nuit** : la lumière et le ciel changent avec l'heure (environ
  5 minutes de jour et 1 minute 30 de nuit). De 21 h à 6 h, les villageois
  finissent ce qu'ils font puis dorment sur place, et les chantiers attendent.
  Un villageois choisi au stylet se réveille et obéit normalement. L'heure est
  gardée dans la sauvegarde.
- Le **numéro du build** s'affiche sur l'écran du haut, à côté de la graine.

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

## Mettre à jour le jeu par Wi-Fi

L'appli `rpgcraft-maj.nds` télécharge le dernier build sur la console, sans
sortir la carte microSD.

**Une seule fois** : copie `rpgcraft-maj.nds` (dans les *Artifacts*, ou dans la
release [console](https://github.com/ChocoDanette/RPGcraft/releases/tag/console))
dans le dossier `/Games` de la microSD de la R4. Ensuite, elle se met à jour
toute seule.

**À chaque mise à jour** :

1. sur GitHub, **Actions > Compilation du .nds > Run workflow**, choisis la
   branche (`main` ou celle d'une pull request) et le jeu (`rpgcraft` ou
   `pvwatch`), puis attends la coche verte ;
2. sur la console, lance `rpgcraft-maj.nds` depuis le menu de la R4 et choisis
   le même jeu ;
3. à la fin, relance la R4 et ouvre `rpgcraft.nds` ou `pvwatch.nds`.

Publier ou installer un jeu ne change pas l'autre. Le jeu est installé dans
`/Games` et remplace la
version précédente. Le fichier est vérifié avant le remplacement : si le
téléchargement échoue, l'ancien jeu et la partie restent en place. Après une
mise à jour, la sauvegarde du jeu (`.sav`) est supprimée et la partie repart de zéro. Si le jeu
était déjà à jour, la partie est conservée.

**Wi-Fi** : avec une R4, la 3DS fonctionne en mode DS, qui ne gère que les
réseaux 2,4 GHz **sans mot de passe** ou WEP, pas WPA/WPA2. Le plus simple est
un partage de connexion ouvert depuis un téléphone, le temps du
téléchargement. L'appli propose la liste des réseaux ouverts et mémorise ton
choix (`rpgcraft-maj.cfg`) ; pour un réseau WEP, enregistre-le d'abord dans les
paramètres Internet de la console, rubrique connexions Nintendo DS. La liaison
avec GitHub est chiffrée (HTTPS) : il faut que la date de la console soit juste.

Si la connexion échoue, l'appli réessaie trois fois et indique l'étape qui
bloque. L'écran du haut montre le journal de la puce Wi-Fi, utile pour
comprendre le problème.

## Tester

1. **melonDS** : ouvre `rpgcraft.nds` avec *File > Open ROM*.
2. **Sur la 3DS avec la R4** :
   - éteins la console et retire la carte microSD de la R4 ;
   - copie `rpgcraft.nds` dans le dossier `/Games` de la microSD ;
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
source/path.c       recherche de chemin (parcours en largeur) sur les colonnes
source/zone.c       chantiers en zone (miner / construire un rectangle)
source/daynight.c   heure, lumière et couleur du ciel
source/textures.c   textures des blocs, générées au démarrage
source/save.c       sauvegarde et chargement sur la carte SD
pvwatch/            PVwatch, prototype de FPS à héros contre robots (voir plus bas)
updater/            appli de mise à jour par Wi-Fi (rpgcraft-maj.nds)
```

Unités : un bloc mesure 0,5 unité 3D. La DS limite les coordonnées des sommets
à ±8 unités : les sommets de chaque chunk sont donc relatifs à son coin, et le
chunk est placé dans le monde par une translation.

## PVwatch

Second jeu, indépendant de RPGcraft : un FPS à héros contre des robots.
`make -C pvwatch` produit `pvwatch/pvwatch.nds`.

**Capture de point** : deux équipes de 6, le joueur et 5 alliés contre 6 robots
(2 tanks à bouclier, 2 attaquants et 2 soigneurs de chaque côté). Le point
s'ouvre au bout de 15 s. Il faut être seuls dessus pour le capturer, puis le
tenir 70 s en tout. Trois niveaux de difficulté.

Commandes façon clavier-souris : tout l'écran du bas sert de tapis de souris.

- croix ou stick : bouger ; deux appuis rapides dans une direction : élan ;
- glisser le stylet : viser ; le tapoter : sauter (ou lancer l'élan ou la
  grenade sur leurs boutons) ;
- L ou R : tirer ; ABXY : viser sans stylet ;
- START : pause ; SELECT : mesures de performance ;
- gauche / droite, sur le titre ou en pause : sensibilité de 1 à 9.

```
pvwatch/source/game.c     règles, PNJ, tirs
pvwatch/source/arena.c    décor, collisions, chemin vers le point
pvwatch/source/render.c   dessin 3D
pvwatch/source/controls.c visée, saut, élan
pvwatch/source/panel.c    écran du bas (minicarte, pouvoirs, textes)
pvwatch/source/models.c   formes, textures et personnages
pvwatch/outils/           parties simulées sur PC, pour régler l'équilibre
```

## Prochaines étapes

1. Faim des villageois et nourriture.
2. Monde plus grand découpé en régions chargées depuis la carte SD.
3. Sons et musique (maxmod).
