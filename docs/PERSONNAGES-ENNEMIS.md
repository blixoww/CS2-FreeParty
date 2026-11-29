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
