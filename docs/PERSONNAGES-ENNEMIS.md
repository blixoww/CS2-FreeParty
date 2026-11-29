# Rendre jouables des personnages ennemis (McBurn, Duvalie…)

[English version](ENEMY-CHARACTERS.md)

Travail en cours sur la branche `dev`. Ce document rassemble ce que j'ai trouvé dans les
données et dans l'exécutable, ce qui manque, et l'ordre dans lequel je compte avancer.

## 1. Qui a quoi dans les données

J'ai cherché chaque personnage demandé dans `t_name.tbl` (identifiant et modèle), dans
`data/scripts/ani/dat_us` (script d'animation) et dans `data/scripts/battle/dat_us` (IA de
combat, `alnpcNNN.dat`).

| Personnage | Id | Modèle | Animations de combat | Verdict |
|---|---|---|---|---|
| Xeno | 24 | `C_NPC023` | oui | possible |
| Leonidas | 25 | `C_NPC024` | oui | possible |
| Rufus | 26 | `C_NPC010` | oui | possible |
| **McBurn** | **27** | `C_NPC071` | oui | **possible** |
| Bleublanc | 28 | `C_NPC048` | oui | possible |
| **Duvalie** | **29** | `C_NPC073` | oui | **possible** |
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

## 2. Ce qu'un personnage jouable a, et ce qui manque à McBurn et Duvalie

Toutes les tables « de groupe » s'arrêtent à Crow (id 23) :

| Donnée | Fichier | McBurn / Duvalie |
|---|---|---|
| Fiche de combat du membre (modèle, script, croissance) | `t_status.tbl` `status_p` | absente, mais leur fiche de **boss** existe (`t_mons.tbl` `status`) |
| Données de personnage | `t_chrdata.tbl` `CharData` | absentes |
| Orbement (emplacements, coût) | `t_slot.tbl` | absent |
| Liens (link abilities) | `t_linkab.tbl` | absents |
| Crafts | `t_magic.tbl` | absents : leurs crafts n'existent qu'en version ennemie |
| Arme | `t_item.tbl` | aucune arme prévue |
| Portraits de menu | `I_CHR_0NN`, `I_CHR_BU_0NN`, `I_CHR_F_0NN` | absents |
| Bandeaux et visages de combat | `I_BTLFN`, `I_BTLNN`, `I_BTLCBN`, `I_BTLCEN` | absents |
| Icône de la barre d'action | `I_BTLSM071`, `I_BTLSM073` | présente |

### 2.1 La fiche de combat

Le jeu charge `t_status.tbl` puis `t_mons.tbl` avec le même chargeur (`0x51EDB0`, appelé deux
fois par `0x515450`) dans un seul objet, `[game + 0x108318]` (le même que la table de portée
des attaques de terrain) :

| Offset | Contenu |
|---|---|
| `+0x20` / `+0x24` | nombre / tableau des fiches, `0xE4` octets chacune, cherchées **par nom** (`0x51C760`) |
| `+0x28` / `+0x2C` | `weapon_attribute`, `0x28` octets (la portée de l'attaque de terrain) |
| `+0x40` / `+0x44` | correspondance **id de personnage → nom de fiche**, `{u16 id, nom}` de 8 octets |

Les fiches des membres portent un `p` final (`npc070p` pour Altina, `ply000p` pour Rean), celles
des boss n'en ont pas (`npc070` pour Altina en ennemie). La fonction `0x51C700` cherche l'id dans
la correspondance puis la fiche par son nom. Ses **7 appels vérifient tous le cas « absente »** :
sans fiche, le personnage est ignoré (message `0x8EF13C` dans le journal interne), le jeu ne
plante pas à cet endroit.

Les chaînes du jeu sont des pointeurs dont le bit 0 veut dire « pas à moi, ne pas libérer »
(les lecteurs font `p - (p & 1)`). Le mod s'en sert pour ajouter ses propres noms sans que le
jeu tente de les libérer.

### 2.2 Les crafts

Les crafts de McBurn et Duvalie sont dans la table d'actions de leur IA :

- McBurn (`alnpc071.dat`) : `AniBtlCraft00` Flames of Judgment, `AniBtlCraft01` Hellhounds,
  `AniBtlSCraft00` Incandescent Hellfire ;
- Duvalie (`alnpc073.dat`) : `AniBtlCraft00` Flame Brand, `AniBtlCraft01` Ice Brand,
  `AniBtlCraft02` Lightning Brand.

Ce sont **les mêmes noms de fonctions** que ceux des crafts de groupe de `t_magic.tbl` (Maser
Arm d'Altina = `AniBtlCraft00`). Il faudra donc créer en mémoire des fiches `t_magic` pour eux,
remplies à partir de leurs actions ennemies.

### 2.3 Les portraits (constaté en jeu, essai 1)

McBurn et Duvalie apparaissent dans l'équipe, mais sans image dans le menu de formation ni
dans la colonne des 4 combattants. Ce qui se passe :

- les noms des paquets sont fabriqués à partir de l'id : `I_CHR_%03d` (`0x4DFE80`, portrait),
  `I_CHR_BU_%03d` (`0x4DFDB0`, buste), `I_CHR_F_%03d` (`0x578C50`, visage). `I_CHR_027` et
  `I_CHR_029` n'existent pas ;
- chaque paquet contient une image au nom interne (`ch22.png`, `chbu22.png`, `chf_22.png`) ;
- l'interface déclare ces images une par une dans une grande fonction d'initialisation
  (`0x698260`) : `chf_00` à `chf_47` en 256 × 256, codés en dur, **sans 27 ni 29** ;
- les visages de dialogue `avfNNNV` sont « id du personnage + variante » (`avf0071` = Fie,
  variante 1), pas des numéros de modèle : McBurn et Duvalie n'en ont pas.

**Aucune image de McBurn ou Duvalie n'existe au format des menus.** Les seules images d'eux
dans le jeu : `I_NOTE_NPC071` / `I_NOTE_NPC073` (portrait du carnet), `I_SVIS071` /
`I_SVIS073` (grande illustration), `I_BTLSM071` / `I_BTLSM073` (icône de la barre d'action).

Pistes, de la plus simple à la plus complète :

1. emprunter le portrait d'un autre personnage (simple, mais faux visage) ;
2. leur portrait du carnet : charger `I_NOTE_NPC071` à la place de `I_CHR_027` et déclarer
   l'image correspondante dans le registre de l'interface (en mémoire), au risque d'un cadrage
   imparfait ;
3. des images faites exprès, livrées avec le mod et chargées à la place (format `.phyre`
   compressé de Falcom à produire).

### 2.4 Fabriquer des images (option 3)

- **Paquet `.pkg`** : `u32 0`, `u32 n`, puis `n` entrées de `0x50` octets (nom sur `0x40`, taille
  finale, taille stockée, position, drapeaux). Drapeau 1 = compressé, 2 = somme de contrôle de
  4 octets en tête. Le lecteur (`0x41AD80`) accepte une entrée **sans compression** (drapeau 0) :
  pas besoin d'écrire un compresseur.
- **Compression** (`0x41AA50`) : en-tête `u32 taille finale, u32 taille compressée, u32
  marqueur`. Un octet différent du marqueur est copié ; `marqueur, marqueur` donne le marqueur ;
  `marqueur, d, n` recopie `n` octets situés `d` octets en arrière (`d - 1` si `d` dépasse le
  marqueur).
- **Texture** (`.phyre`, PhyreEngine) : un en-tête (2657 octets pour `ch23`) puis les pixels
  bruts, **de bas en haut**. Largeur et hauteur (`u32`, non alignés) suivent le chemin de
  l'image. `I_CHR` et `I_CHR_BU` : 1024 × 1024 RGBA sans mipmap ; `I_CHR_F` : 256 × 256 RGBA,
  une **planche** de vignettes (visages à plusieurs tailles, nom, icônes) ; portraits du carnet :
  256 × 256 ARGB avec mipmaps.
- Les noms internes de Crow (`ch23`, `chbu23`, `chf_23`) ont la même longueur que ceux de
  McBurn (`ch27`…) : ses fichiers servent de modèle, renommés à longueur égale, pixels remplacés.
- Les seules images de McBurn et Duvalie sont leur portrait du carnet (buste 256 px sur fond
  hexagonal) ; `I_SVIS071` est un décor, pas un portrait. Pour un beau résultat, il faut des
  images sources fournies à part.
- Ces images viennent du jeu ou d'ailleurs : **jamais dans le dépôt public** (voir 2.5 pour le
  pack de données). Les paquets sont
  fabriqués sur la machine du joueur, à partir de ses propres fichiers.

### 2.5 Ce qui est fait (branche `dev`)

- **Fiche de combat** : id relié à leur fiche de boss (`npc071`, `npc073`).
- **Orbement, données de personnage, liens** : copies des fiches de Crow (McBurn) et de Laura
  (Duvalie), avec un numéro d'ordre unique.
- **Master quartz** : Vermillion (McBurn), Murakumo (Duvalie).
- **Crafts** : créés dans la table des crafts à partir de crafts de groupe de même nature, avec
  leur propre animation. McBurn : Flames of Judgment, Hellhounds, S-craft Incandescent Hellfire.
  Duvalie : Flame / Glacial / Storm Brand, Swift Slash, Bladelord Specter, S-craft Prism Caliber.
  Noms et effets d'après leurs actions de boss et Trails into Reverie. Codes d'effet : 11 scellé,
  14 sommeil, 15 brûlure, 16 gel, 17 pétrification, 45 aucun.
- **Armes** : `t_item` se lit par un index direct (`[table + 0x28 + id × 4]`, `0x519A10`). Une
  copie de fiche (0x64 octets : `+0x14` id, `+0x16` personnage, `+0x24` nom, `+0x28`
  description) y est ajoutée : Stahlritter Blade (2400, comme Bakuya de Rixia) pour Duvalie,
  Gehenna Ember (2401, comme Purity Fist d'Angelica) pour McBurn. Un emplacement d'arme vide
  reçoit celle du kit.
- **Images** : 14 paquets faits à partir de Trails into Reverie (McBurn = `C034`, Duvalie =
  `C035` : portrait de statut, planche de visages, visages, bustes et yeux de combat, en BC7
  dans `assets.pka`, LZ4) et des paquets de Crow comme modèles (`installer/portraits.cpp` :
  décodeur BC7 dont les tables de partition ont été mesurées sur un décodeur de référence).
- **Pack de données** `CS2FreeParty.pak` (`installer/pack.h`) : fichiers compressés en LZMS
  (API de compression de Windows, `cabinet.dll`, chargée à l'exécution), chacun avec son chemin
  dans le jeu. Fabriqué une fois par `CS2FreeParty-Setup.exe /makepack "<jeu>" "<sortie>"` sur
  une machine qui a Reverie, posé en `assets/CS2FreeParty.pak` (non versionné) et embarqué par
  `build.bat` s'il existe. À l'installation, il est déposé à côté de la DLL et ses fichiers
  sont extraits dans le jeu, sous de nouveaux noms : le joueur n'a pas besoin de Reverie. La
  désinstallation retire le pack et les paquets (seulement s'ils sont non compressés, ceux du
  jeu l'étant tous).
- **Sauvegardes** : une partie sauvegardée avec leurs armes ou leurs crafts contient des ids
  que seule la branche `dev` connaît.

## 3. Étapes prévues

1. **(cette version)** McBurn et Duvalie sélectionnables dans F8 (groupe « Ennemis »), stats
   copiées sur Rean, et leur id relié à leur **fiche de boss** (`npc071`, `npc073`). Le but est de
   voir ce que fait le jeu : modèle sur le terrain, menus, entrée en combat.
2. Une vraie fiche de membre (`npc071p`) : copie de celle de Crow avec leur modèle et leur
   script, pour ne pas hériter des réglages de boss.
3. Leurs crafts, ajoutés à la table `t_magic` en mémoire.
4. Orbement, données de personnage et liens : copies de fiches existantes.
5. Images manquantes : rediriger vers des images existantes, sans toucher aux fichiers du jeu.
6. Une attaque de terrain, comme pour Altina et Crow.

## 4. Protocole de test

- **Copie de ta sauvegarde** avant de commencer, et ne sauvegarde pas par-dessus pendant les
  tests : une sauvegarde avec McBurn dans l'équipe pourrait ne plus se charger avec `main`.
- `GameDebugLog=1` dans le `.ini` pendant les tests (journal interne du jeu, utile ici).
- Dans l'ordre : sélection dans F8, terrain, menu de formation, menu de statut, un combat.
- Après un plantage : `CS2FreeParty.log` contient l'adresse, c'est ce qu'il me faut.
