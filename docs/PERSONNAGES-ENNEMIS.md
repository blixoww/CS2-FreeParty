# Rendre jouables des personnages ennemis (McBurn, Duvalie)

[English version](ENEMY-CHARACTERS.md)

McBurn et Duvalie sont des boss dans CS2 : le jeu n'a aucune donnée de groupe pour eux. Depuis
la v1.0.0, ils sont jouables (groupe « Ennemis (expérimental) » dans la fenêtre F8). Ce document
explique ce qui manquait, ce que le mod construit en mémoire pour combler le manque, et ce qui
reste fragile. La façon dont leur équipement, leurs quartz, leurs crafts et leurs liens sont
donnés est dans [EQUIPEMENT-DES-PERSONNAGES.md](EQUIPEMENT-DES-PERSONNAGES.md).

## 1. Qui a quoi dans les données

J'ai cherché chaque personnage demandé dans `t_name.tbl` (identifiant et modèle), dans
`data/scripts/ani/dat_us` (script d'animation) et dans `data/scripts/battle/dat_us` (IA de
combat, `alnpcNNN.dat`).

| Personnage | Id | Modèle | Animations de combat | Verdict |
|---|---|---|---|---|
| Xeno | 24 | `C_NPC023` | oui | possible |
| Leonidas | 25 | `C_NPC024` | oui | possible |
| Rufus | 26 | `C_NPC010` | oui | possible |
| **McBurn** | **27** | `C_NPC071` | oui | **fait** |
| Bleublanc | 28 | `C_NPC048` | oui | possible |
| **Duvalie** | **29** | `C_NPC073` | oui | **fait** |
| Victor | 31 | `C_NPC029` | oui | possible |
| Olivert | 33 | `C_NPC043` | non | terrain seulement |
| Scarlet | 7002 | `C_NPC020` | oui | possible, il faut un id libre (34 à 43) |
| Vulcan | 7003 | `C_NPC021` | oui | possible, il faut un id libre |
| Osborne | 7004 | `C_NPC042` | non | terrain seulement |
| Cedric | 7012 | `C_NPC013` | non | terrain seulement |
| Céline | 122 | `C_NPC052` | non | terrain seulement |
| George | 80 | `C_NPC004` | non | terrain seulement |
| Arianrhod | - | - | - | absente de CS2 |

Les ids 24 à 33 sont dans la plage des membres d'équipe (le code de sauvegarde gère 48
personnages), comme Altina (22) et Crow (23). Les ids 34 à 43 sont libres.

Tout ce que le mod construit pour l'un d'eux est dans **une seule fiche**, `kEnemies` dans
`src/characters.h` : script d'animation, donneur de données, arme, crafts, fonctions des liens,
modèle de terrain et cadrage des portraits. Ajouter un autre boss commence par une nouvelle
fiche, sa ligne dans `kChars` et ses quartz de départ ; les tests (`tests/tests.cpp`) vérifient
qu'ils concordent.

## 2. Ce qui manquait, et ce que fait le mod

Toutes les tables « de groupe » du jeu s'arrêtent à Crow (id 23). Le mod ajoute les fiches
manquantes **en mémoire**, à chaque lancement, en copiant une fiche existante et en changeant ce
qui doit changer. Aucun fichier du jeu n'est modifié.

| Donnée | Fichier | Manque chez eux | Ce que fait le mod |
|---|---|---|---|
| Fiche de combat de membre | `t_status.tbl` `status_p` | oui (seulement une fiche de **boss**) | copie d'une fiche de membre (Crow pour McBurn, Laura pour Duvalie) avec leur modèle et leur script, clé `npc071p` / `npc073p` |
| Données de personnage | `t_chrdata.tbl` | oui | copie (mêmes donneurs), numéro d'ordre unique |
| Orbement (emplacements) | `t_slot.tbl`, `t_orb.tbl` | oui | copie, restrictions d'élément retirées |
| Liens (link abilities) | `t_linkab.tbl` | oui | copie |
| Crafts | `t_magic.tbl` | oui (actions ennemies seulement) | 9 crafts construits (section 2.2) |
| Arme | `t_item.tbl` | oui | 2 armes construites (section 2.3) |
| Portraits de menu et de combat | `I_CHR_0NN`… | oui | images livrées dans le pack de données (section 2.5) |
| Animations de lien | leur script d'animation | oui | ajoutées au chargement (section 2.6) |
| Animations d'échelle | leur script d'animation | oui | empruntées à un personnage de même gabarit (section 2.7) |
| Attaque de terrain | leur script d'animation | oui | leur attaque de combat jouée sur le terrain |

### 2.1 La fiche de combat

Le jeu charge `t_status.tbl` puis `t_mons.tbl` avec le même chargeur (`0x51EDB0`, appelé deux
fois par `0x515450`) dans un seul objet, `[game + 0x108318]` :

| Offset | Contenu |
|---|---|
| `+0x20` / `+0x24` | nombre / tableau des fiches, `0xE4` octets chacune, cherchées **par nom** (`0x51C760`) |
| `+0x28` / `+0x2C` | `weapon_attribute`, `0x28` octets (la portée de l'attaque de terrain) |
| `+0x40` / `+0x44` | correspondance **id de personnage → nom de fiche**, `{u16 id, nom}` de 8 octets |

Les fiches des membres portent un `p` final (`ply000p` pour Rean), celles des boss n'en ont
pas. La fonction `0x51C700` cherche l'id dans la correspondance, puis la fiche par son nom.

Mon premier essai reliait leur id à leur fiche de **boss** : le combat plantait (`0x447E8C`),
car une fiche de boss est du côté 2 (les ennemis). Une copie de fiche de membre (côté 1) avec
leur modèle (`C_NPC071`) et leur script (`npc071`) a réglé le problème.

Les chaînes du jeu sont des pointeurs dont le bit 0 veut dire « pas à moi, ne pas libérer »
(les lecteurs font `p - (p & 1)`). Le mod s'en sert pour ajouter ses propres noms sans que le
jeu tente de les libérer.

### 2.2 Les crafts

Leurs actions de boss utilisent **les mêmes noms de fonctions** que les crafts de groupe
(`AniBtlCraft00`…) : une fiche `t_magic` qui nomme leur animation suffit. Chaque craft est la
copie d'un craft de groupe **de même forme**, puis renommé et ajusté (puissance, CP, effet,
déséquilibre). Noms et effets d'après leurs actions de boss et Trails into Reverie.

| Personnage | Crafts | Fiches de base |
|---|---|---|
| McBurn | Flames of Judgment, Hellhounds, S-craft Incandescent Hellfire | Blue Lullaby (zone à placer), Ethereal Edge (ligne), Ragna Bringer |
| Duvalie | Flame / Glacial / Storm Brand, Swift Slash, Bladelord Specter, S-craft Prism Caliber | Flame Impact (zone), Arc Slash (ligne), Armor Breaker (une cible), Ragna Bringer |

Une leçon apprise deux fois (Hellhounds, puis Swift Slash) : une ligne copiée sur un craft en
zone **n'a pas de portée** en combat. Écrire les champs de forme ne suffit pas, d'autres champs
de la fiche en dépendent. La base doit déjà avoir la bonne forme.

Disposition d'une fiche (`0x50` octets) : `+0` id, `+2` personnage, `+0x10` nom, `+0x14`
description, `+0x1C` catégorie (30 craft, 31 S-craft), `+0x20` puissance, `+0x2C` chance,
`+0x30` tours, `+0x38` forme / portée / zone, `+0x3C` effet, `+0x40` CP, `+0x44` fonction
d'animation, `+0x49` déséquilibre. Codes d'effet : 11 scellé, 14 sommeil, 15 brûlure, 16 gel,
17 pétrification, 45 aucun.

### 2.3 Les armes

`t_item` se lit par un index direct (`[table + 0x28 + id × 4]`, `0x519A10`). Une copie de fiche
(`0x64` octets : `+0x14` id, `+0x16` personnage, `+0x24` nom, `+0x28` description) y est
ajoutée : **Stahlritter Blade** (2400, comme Bakuya de Rixia) pour Duvalie, **Gehenna Ember**
(2401, comme Purity Fist d'Angelica) pour McBurn.

### 2.4 Modèle et attaque de terrain

- **Tenue de Duvalie** : le terrain utilise la **première** fiche `t_name` d'un id, ce qui
  donnait à Duvalie sa tenue civile (`C_NPC073_C00`) alors que ses clips sont faits pour son
  armure. Le mod fait pointer cette fiche sur `C_NPC073`, comme en combat. Comme c'est lu à la
  création de l'acteur, le mod le fait aussi juste avant que le jeu crée les acteurs du groupe
  (`0x553830`) : une partie chargée dès le lancement du jeu montrait sa tenue civile.
- **Attaque de terrain** : comme pour Crow (voir [ATTAQUES-DE-TERRAIN.md](ATTAQUES-DE-TERRAIN.md)),
  leur attaque de combat est jouée sur le terrain, précédée des chargements d'effets de leur
  `Init`.

### 2.5 Les portraits : le pack de données

Aucune image de McBurn ou Duvalie n'existe au format des menus (`I_CHR_0NN`, `I_CHR_BU_0NN`,
`I_CHR_F_0NN`, bandeaux et visages de combat). J'ai fait 14 paquets à partir de Trails into
Reverie (McBurn = `C034`, Duvalie = `C035`, textures BC7 dans `assets.pka`, LZ4), avec les
paquets de Crow comme modèles.

- **Paquet `.pkg`** : `u32 0`, `u32 n`, puis `n` entrées de `0x50` octets (nom, taille finale,
  taille stockée, position, drapeaux). Le lecteur (`0x41AD80`) accepte une entrée **sans
  compression**.
- **Texture** (`.phyre`) : un en-tête puis les pixels bruts, de bas en haut. `I_CHR` et
  `I_CHR_BU` : 1024 × 1024 ; `I_CHR_F` : 256 × 256, une planche de visages à plusieurs tailles.
  Ses deux visages utilisés hors des menus (l'affichage du groupe sur le terrain, entre autres)
  sont taillés dans le grand portrait, la tête à la taille de celle de Crow : les petites icônes
  de Reverie, cadrées trop serré, donnaient une tête trop grande et un peu floue. Duvalie est
  un peu plus zoomée (casque et plumes prennent de la place), et les visages sont légèrement
  renforcés en netteté. Le visage moyen est affiché dans un cercle (onglets du menu équipement) :
  ceux du jeu sont découpés en arrondi en bas, donc le mod découpe les leurs selon le même bord,
  mesuré sur les planches des 23 membres du groupe.
- **Pack de données** `CS2FreeParty.pak` (`installer/pack.h`) : fichiers compressés en LZMS
  (API de compression de Windows, `cabinet.dll` chargée à l'exécution, pour que l'installateur
  démarre encore sous Windows 7), chacun avec son chemin dans le jeu. Fabriqué une fois par
  `CS2FreeParty-Setup.exe /makepack "<jeu>" "<sortie>"` sur une machine qui a Reverie
  (`installer/portraits.cpp` : lecteur de Reverie et décodeur BC7 en C++), posé en
  `assets/CS2FreeParty.pak` (non versionné) et embarqué par `build.bat` s'il existe.
- **À l'installation**, le pack est déposé à côté de la DLL et ses fichiers sont extraits dans
  le jeu sous de **nouveaux noms** : le joueur n'a pas besoin de Reverie. La désinstallation les
  retire.

Ces images viennent des jeux de Falcom : elles ne sont jamais dans le dépôt public, seulement
dans l'installateur des releases.

### 2.6 Les animations de lien

Leurs scripts (de boss) n'ont aucune animation de lien (`AniBtlLinkChase`, `AniBtlLinkRush`…) :
les liens marchaient (l'EXP de lien est gagnée) mais n'avaient rien à jouer. Le mod intercepte
le chargeur de scripts d'animation du jeu (`0x5009A0`, `LoadAniScript`, thiscall, `ret 8`),
utilisé sur le terrain et en combat, une copie par acteur. Sur chaque copie de `npc071` ou
`npc073` :

- les noms de fonctions de test inutilisées (`AniWait_Test1`, `AniBtlSCraft00_MotisionTest`…)
  sont réécrits sur place : la table des noms contient des positions sur 16 bits, donc les
  nouveaux noms doivent tenir dans les anciennes chaînes (rangés au premier emplacement libre,
  les plus longs d'abord) ;
- les 5 fonctions de lien de Crow **sans saut** (début d'assaut, assaut, rafale, coup final,
  voix) sont recopiées, avec leur propre voix d'attaque ;
- **poursuite** et **dégâts d'assaut** pointent vers leur propre code (leur attaque ; les dégâts
  de l'attaque de McBurn, ceux de Swift Slash pour Duvalie). Les versions de Crow contiennent des
  sauts, et les sauts sont des **positions absolues dans leur propre fichier** : recopiés tels
  quels, ils envoyaient le script de Duvalie à l'adresse 1 pendant un assaut (plantage).

### 2.7 Les échelles

Ils montaient aux échelles debout, immobiles. Le jeu fait grimper avec les scènes `AniClimbUp` /
`AniClimbDown` (`system.dat`), qui jouent les clips `FIELD_CLIMB_UP_START`, `FIELD_CLIMB_UP` et
`FIELD_CLIMB_UP_END` sur le personnage contrôlé. Chaque personnage jouable les a dans son paquet
de terrain (`C_PLY000_DF1` pour Rean) ; Altina, Crow, McBurn et Duvalie non.

- Un clip est cherché dans la table `AnimeClipTable` du script (fiches de `0x44` octets :
  catégorie, paquet, clip ; la catégorie 0 la termine), puis joué sous le nom
  `<modèle du paquet>_CLIP_<clip>` depuis ce paquet (`0x4F8460`). C'est le nom du paquet qui donne
  le symbole, pas celui de l'acteur : un clip se joue sur tout squelette de la même famille, comme
  le font déjà les paquets d'événement partagés (`C_NPCX98_EV0` hommes, `C_NPCX99_EV0` femmes).
- Le mod ajoute les 3 fiches, catégorie 1 (terrain), depuis le paquet de Rean pour McBurn et
  Crow, celui de Laura pour Duvalie et celui de Millium pour Altina (même taille). Tout autre
  personnage jouable sans clips d'échelle recevrait ceux de Rean ou de Laura, selon sa famille de
  squelette.
- **Quand** : `LoadAniScript` (`0x5009A0`) charge lui-même les paquets de terrain avant de rendre
  la main (`0x4F95E0`, puis `0x4F8460` avec la catégorie 1). Des fiches ajoutées après ne sont
  jamais chargées : le mod intercepte `0x4F95E0` et pointe `AnimeClipTable` vers une copie plus
  longue juste avant.

## 3. Limites connues

- **Nouveau, peu testé** : combats, crafts, arts, liens et attaque de terrain ont été vérifiés
  un par un, pas sur une partie entière. Les deux dernières corrections (plantage de l'assaut,
  portée de Swift Slash) sont les moins testées.
- **Sauvegardes** : une sauvegarde qui contient leurs armes (2400, 2401) ou leurs crafts (660
  et plus) contient des ids que seul le mod connaît. Garde une sauvegarde d'avant leur arrivée
  si tu comptes désinstaller.
- **Cheval** : monter à cheval est un événement du jeu (`TK_horse`) et des scènes de quête se
  lancent pendant qu'on chevauche. Le mod passait alors la main au leader de l'histoire puis la
  rendait en pleine montée en selle, ce qui laissait un cavalier courir à pied sans cheval : à
  cheval et pendant les événements de cheval, la main est maintenant toujours gardée. Leurs
  scripts n'ont aucune animation d'équitation, donc pas de posture de cavalier. J'ai essayé de
  leur greffer celles de Rean et de Laura (copie du script avec les fonctions et les clips
  `RIDE_HORSE`) : rien ne s'affichait, j'ai retiré ce code. Crow, Altina et Clotilde
  sont dans le même cas.
- **Cinématiques** : l'histoire ne les attend jamais. Comme pour tout personnage, le mod donne
  la main au leader prévu par l'histoire pendant les scènes.

## 4. Si tu les testes

- **Copie ta sauvegarde** avant.
- `GameDebugLog=1` dans le `.ini` (journal interne du jeu) aide beaucoup.
- Après un plantage : `CS2FreeParty.log` contient l'adresse et les registres, c'est ce qu'il me
  faut.
