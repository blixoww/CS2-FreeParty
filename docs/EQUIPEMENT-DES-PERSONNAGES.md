# Équipement, quartz, crafts et liens donnés par le mod

[English version](CHARACTER-SETUP.md)

Un personnage ajouté à l'équipe hors de l'histoire arrive avec ses stats, mais souvent sans rien
d'autre : ni arme, ni quartz, ni craft, parfois sans portée. Ce document explique ce que le mod
donne, quand, et comment il évite de toucher à ce que le joueur a déjà réglé.

## 1. La règle : remplir ce qui est vide, ne jamais remplacer

- Tout est donné quand **tu appliques ta formation** (F8), aux personnages qui en font partie.
- Un objet n'est donné **que si l'emplacement est vide**. Un personnage équipé garde son build.
- Ce qui est donné **une fois** ne l'est jamais une seconde fois, même si tu vides les
  emplacements ensuite.
- Tout se coupe avec `GiveStarterKit=0` dans le `.ini` (seules la correction de portée et la
  mise à jour de la liste des arts restent, elles ne donnent rien).

Ordre, pour chaque personnage de la formation (`WriteMine` dans `src/core.cpp`) : kit de
départ, master quartz, arme, crafts, quartz de départ, portée d'attaque, arts, stats.

## 2. Kit de départ et master quartz

- **Jamais équipé** (ni arme ni master quartz) : son arme de départ de CS2, Reinforced Vest,
  Reinforced Boots et sa master quartz. Kits personnalisés : section `[Kits]` du `.ini`.
- **Emplacement de master quartz vide**, pour tous les personnages : sa master quartz.
- **Emplacement d'arme vide** (McBurn et Duvalie, dont le jeu n'a pas les armes) : l'arme de
  leur kit.

Le jeu ne donne aucune master quartz aux personnages qu'il ne rend jamais jouables. J'en ai
choisi une pour chacun, selon son rôle :

| Personnage | Master quartz | Pourquoi |
|---|---|---|
| Clotilde | Magius | arts |
| Altina | Criminal | arts |
| Crow | Force | CP, comme Rean |
| Lloyd | Chevalier | une que personne d'autre ne porte |
| Rixia | Calamity | une que personne d'autre ne porte |
| McBurn | Vermillion | |
| Duvalie | Murakumo | |

## 3. Quartz de départ (8 par personnage)

Un personnage dont **les 8 emplacements de quartz sont tous vides** reçoit 8 quartz, une seule
fois.

- **Personnages de l'histoire** (Lloyd et Rixia compris) : les quartz que l'histoire équipe à
  leur toute première arrivée. Je les ai lus dans les scripts de scène
  (`data/scripts/scena/dat_us`) : `65 00 objet` donne un objet, `66 03 personnage quartz
  position 01` équipe un quartz. L'histoire en donne entre 2 et 6 ; j'ai complété chaque jeu
  jusqu'à 8 avec des quartz courants dans le même esprit.
- **Les autres** (Clotilde, Altina, Crow, McBurn, Duvalie) : un jeu que j'ai choisi selon leur
  rôle, rien de trop fort (celui de McBurn l'est un peu plus).
- **Position** : la « position » de `66 03` n'est **pas** un numéro d'emplacement, mais un rang
  le long des lignes de l'orbement (`t_orb.tbl`, `OrbLineList`). Lue comme un numéro
  d'emplacement, elle mettait des quartz au mauvais endroit.
- **Éléments** : certains emplacements n'acceptent qu'un élément (`t_orb.tbl`, `BaseList`). Au
  début, seuls 6 quartz sur 8 étaient posés ; chaque jeu est maintenant vérifié contre les
  emplacements de chaque personnage.
- **Une seule fois** : le niveau de l'emplacement 0 (celui de la master quartz, que le jeu
  n'améliore jamais) sert de marque. Il vaut 1 pour tout le monde ; le mod le passe à 3 une fois
  les quartz donnés (2 = donnés par une version précédente qui n'en posait qu'une partie,
  complétés alors).
- **Arts** : le jeu ne recalcule la liste des arts d'un personnage que quand le menu d'orbement
  la change. Sans ça, les quartz posés par le mod ne donnaient aucun art en combat. Le mod
  appelle le recalcul du jeu lui-même (`0x5960E0` sur `0x533630()`, liste en
  `game + 0x183E04 + id × 8`).

## 4. Crafts

- **Personnages formés par l'histoire** : un personnage **sans aucun craft** reçoit ses crafts
  de base et son S-craft.
- **Personnages jamais formés** (Clotilde, Lloyd, Rixia, Altina, Crow, McBurn, Duvalie) : les
  crafts arrivent **avec le niveau**. S-craft d'emblée, crafts normaux aux niveaux 1, 15, 30, 45
  et 60, dans l'ordre de leur liste. Un nouveau craft arrive quelques secondes après la montée
  de niveau (vérification toutes les 2 s tant qu'ils sont dans l'équipe). Les crafts sont
  seulement ajoutés, jamais retirés.
- En New Game+ à haut niveau, tout est débloqué d'un coup.

Les crafts sont rangés par personnage dans deux tableaux dynamiques (`game + 0x183B04 + id × 8` :
affichés en combat ; `+ 0x183C84` : appris). Le mod leur donne ses propres tampons, marqués
« pas à moi » (bit 31 du nombre) pour que le jeu ne les libère jamais.

## 5. Liens

- **Link abilities et EXP de lien** : le jeu les gère pour tout personnage qui a une fiche
  `t_linkab.tbl`. McBurn et Duvalie reçoivent une copie ; leur EXP et leur niveau de lien
  montent comme pour les autres.
- **Animations de lien** : Clotilde, Altina et Crow ont les leurs. McBurn et Duvalie n'en
  avaient pas : voir [PERSONNAGES-ENNEMIS.md](PERSONNAGES-ENNEMIS.md), section 2.6.

## 6. Portée et stats

- **Portée d'attaque** : le jeu ne fixe la portée d'un personnage qu'à son arrivée dans
  l'histoire. Pour ceux ajoutés en avance, elle vaut zéro (ils ne touchent rien) : le mod met la
  bonne.
- **Stats** : les personnages que le jeu ne rend jamais jouables (Clotilde, Lloyd, Rixia, Altina,
  Crow, McBurn, Duvalie) sont remis au niveau, à l'EXP et aux stats de Rean s'ils sont en
  dessous, jamais à la baisse (`CopyReanStats=0` pour couper). Décidé à chaque fois d'après la
  sauvegarde chargée.

## 7. Où c'est dans le code

| Quoi | Où |
|---|---|
| Personnages, kits, master quartz, crafts, quartz de départ | `src/characters.h` (`kChars`, `kStarterQuartz`) |
| Fonctions qui donnent | `src/equipment.cpp` : `GiveKitIfUnequipped`, `GiveMasterQuartzIfNone`, `GiveWeaponIfNone`, `GiveCraftsIfNone`, `UnlockCraftsByLevel`, `GiveQuartzIfNone`, `RebuildArts`, `FixAttackRangeIfZero`, `CopyStatsFromRean` |
| Quand | `src/core.cpp` : `WriteMine` (à l'application), `EnsureGameData` dans `Tick` (crafts par niveau) |
| Crafts atteints à un niveau | `src/rules.cpp` : `CraftsAtLevel` (testé) |
