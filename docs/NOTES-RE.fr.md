# Notes de rétro-ingénierie - ed8_2_PC_US.exe

[English](NOTES-RE.md) · **Français**

Exécutable Steam, md5 `a970b1eeabfde716156db0dab17d7ef3`, 32 bits, **sans ASLR**
(`DllCharacteristics = 0x8100`) : les adresses sont fixes. `Sen2Launcher.exe` lance
`bin\Win32\ed8_2_PC_US.exe`.

## Objet principal

- `[0x00A7D454]` → pointeur vers l'objet principal du jeu (valeur observée `0x00A7DD98`).
- Tableaux dynamiques : `{ u32 count | flag, T* data }`. Le bit 31 de `count` signifie
  « mémoire non possédée, ne pas libérer » (voir `0x0051C55C`). Le mod s'en sert pour fournir ses
  propres tampons sans que le jeu tente un `free`.

| Offset (objet) | Contenu |
|---|---|
| `+0x18259C` | Équipe : `u16` ids de personnage, ordre de formation (max 7 en pratique) |
| `+0x1825A4` | Réserve : ids des membres **hors combat** (= membres 5 à 7, ordre de remplacement) |
| `+0x1825AC` / `+0x1825B4` | Équipe/réserve « alternatives », utilisées si `byte[+0xFF6]==0 && byte[+0x1751]&2` |
| `+0x108400` | Bloc de sauvegarde : **instantané** reconstruit à chaque sauvegarde (taille `0x78998`) ; y écrire n'a aucun effet en jeu |
| `+0x183804 + id×0x10` | Équipement **en jeu** : arme, armure, chaussures, accessoire 1, accessoire 2, … (`9999` = vide) |
| `+0x1846A4 + id×0x12` | Orbement **en jeu** : master quartz + 8 quartz |
| `+0x9C8` | → objet « terrain » : personnage contrôlé à `+0x6148`, acteurs de la carte à `+0xA90` (u16 nombre) / `+0xA94` (pointeurs, id du perso à `acteur+0x3C4`) |
| `+0x18520C` | Groupes de `PartySelectMenu` (5 × 0x20, id `0x270F` = vide) |

Une réserve vide avec 7 membres = **7 combattants** et 7 personnages jouables sur le terrain :
il faut toujours écrire la réserve en même temps que l'équipe.

Fonctions repérées :

- `0x0057A9F0` `IsInParty(id)` (signature utilisée pour vérifier la version).
- `0x0057A6D0`, `0x0057A8A0`, `0x0057A930` : variantes qui basculent sur les tableaux alternatifs.
- `0x0056F440` : écriture de la sauvegarde (équipe → bloc `+0x46C`, réserve → `+0x47C`).
- `0x0060AE70` : `PartySelectMenu` (sélection d'équipe en partie 2).
- `0x00540FC0` : `setLeader(mode, id)` sur l'objet terrain (message de debug « setLeader %d %d »).

Toutes les fonctions du jeu que le mod appelle ou intercepte sont listées dans
`src/addresses.h` avec leurs premiers octets. Elles sont toutes comparées au démarrage : si une
seule diffère (autre version de l'exe), le mod ne touche à rien.

## Bloc de sauvegarde (offsets relatifs à `+0x108400`, identiques dans `saveNNN.dat`)

Copie faite par `0x56F440` à partir des données en jeu (boucle `0x56F9F0`, 48 personnages).

| Offset | Contenu |
|---|---|
| `0x046C` | Équipe, 8 × u16 (`0xFFFF` = vide) |
| `0x047C` | Réserve, 4 × u16 |
| `0x1C84 + id×0x10` | Équipement : arme, armure, chaussures, accessoire 1, accessoire 2, … (`9999` = vide) |
| `0x26A4 + id×0x12` | Orbement : master quartz + 8 quartz (`9999` = vide) |
| `0x78580` | Équipe alternative sauvegardée |

## Identifiants

Personnages (`t_name.tbl`) : 0 Rean, 1 Alisa, 2 Elliot, 3 Laura, 4 Machias, 5 Emma, 6 Jusis,
7 Fie, 8 Gaius, 9 Millium, 11 Sara, 12 Angelica, 13 Towa, 14 Sharon, 15 Claire, 16 Toval,
17 Elise, 18 Alfin, 19 Clotilde, 20 Lloyd, 21 Rixia, 22 Altina, 23 Crow, 27 McBurn, 29 Duvalie
(des boss : le mod construit leurs données de groupe, voir [PERSONNAGES-ENNEMIS.md](PERSONNAGES-ENNEMIS.md)).

Objets (`t_item.tbl`) : armes par personnage dans les catégories `0x8C`-`0xA3` (le champ
« personnage » de l'objet = id ci-dessus), armures `0xBE` (400 = Reinforced Vest), chaussures
`0xBF` (550 = Reinforced Boots), master quartz `0xC9` (3200-3230 ; 3240-3244 = variantes
d'événement).

## Observations en jeu

- Le menu formation a **7 places** ; une 8ᵉ entrée fait planter le jeu à la sélection.
- Les personnages ajoutés hors histoire ont leurs stats (niveau, PV) mais aucun équipement.
- Le jeu traite ses messages avec `PeekMessageA`/`DispatchMessageA` à chaque image : la fenêtre
  du jeu est sous-classée et le mod travaille dans `WM_TIMER` / `WM_APP` sur le fil principal.

## Modèles 3D sur la carte, stats, crafts (ajouts)

| Adresse / offset | Rôle |
|---|---|
| `0x00553830` | `Field::SyncPartyActors()` (thiscall, sans argument) : crée avec `createChara` (`0x0054A930`) le modèle de chaque membre de l'équipe absent de la carte, marque l'acteur `+0x3C8 = 1`. Appelée au chargement de carte, par les menus d'équipe et les scripts. **Accrochée par le mod.** |
| `0x00553640` | `Field::releaseCharacter(acteur)` (thiscall, 1 argument) : libère proprement un modèle (enfants, liste `+0xA90`, caméra, `+0xB34`/`+0xB38`). |
| `0x00543990` | Met à jour les données par personnage `+0x1891B8 + id×0x20` pour chaque membre. |
| `0x00600050` | Instruction de script `popup` : « Specified character does not exist » si le modèle manque (la scène se bloque ensuite). |
| objet + `0x180D9C + id×0x40` | Stats (mots u16) : PV u32, PV max u32, PE, PE max, PC, PC max, FOR, DEF, ATS, ADF, VIT, DEX, AGI, MOV, …, **niveau (mot 18)**, **EXP u32 (mots 20-21)**. Deuxième copie à `+0x18199C`. |
| objet + `0x183B04 + id×8` | Crafts affichés en combat (tableau dynamique). `+0x183C84` : crafts appris. `+0x183E04` : arts. |

Animations de terrain : les personnages jouables ont un paquet `C_xxx_HS1.pkg` chargé par
`Ani_HS1_Load` dans `data/scripts/ani/dat_us/<perso>.dat`. Clotilde (`npc016`) a une fonction
`AniFieldAttack` mais pas de paquet HS1 ; Crow (`npc018`) n'a ni fonction ni clip d'attaque de
terrain. Le fonctionnement complet des attaques de terrain (choix de la cible, impact porté par
l'effet, états des monstres) est dans [ATTAQUES-DE-TERRAIN.md](ATTAQUES-DE-TERRAIN.md).

## Événements (scènes)

| Offset (objet terrain) | Rôle |
|---|---|
| `+0xE28` | Nom de la fonction d'événement en cours (texte, ex. `TU_00_BTL4_WIN`), vide sur le terrain |
| `+0xE58` | Non nul pendant un événement (2 observé) |
| `+0x61EC` | Objet du combat en cours (null hors combat) |
| `+0x6148` | Personnage contrôlé ; `0x555980` `ChangeLeader(id)` le change proprement |

Le modèle du personnage contrôlé reste affiché pendant les scènes : le mod rend la main au
leader de l'histoire au début d'un événement si besoin, puis la redonne à la fin.

## Scripts d'animation (`data/scripts/ani/dat_us/*.dat`)

Chargés tels quels en mémoire ; un acteur y pointe par `acteur + 0x4B8 + 0x64` (emplacement 0).
En-tête `u32[8]` : `{0x20, 0x20, tableFonctions, ?, tableNoms, nbFonctions, ?, 0xABCDEF00}`,
nom du script en `+0x20`. Fonction i : corps à `base + u32 tableFonctions[i]`, nom à
`base + u16 tableNoms[i]`. Les sauts (`05 …`) sont des adresses absolues dans le fichier.

Instructions repérées : `01` fin · `02 0B "nom"` appel · `05` saut conditionnel · `10 u16` attente ·
`22 chr "CLIP" …` jouer un clip d'animation (ex. `FIELD_ATTACK`, `BTL_ATTACK`) · `24 04 chr "PAQUET"`
charger un paquet · `27 0A chr n "x.eff"` charger l'effet n · `27 0C chr n …` jouer l'effet n (et
lui attacher le rappel de collision `0x538B00`) · `28 1A` attaque de terrain de l'objet attaché
(→ `0x540220`) · `2B`/`2C chr u32` poser/effacer des drapeaux (`0x80`, `0x20`, `0x01` = caché) ·
`32 3A chr u16…` voix · `33 03 chr "6" "n"` paramètre de pose (rôle exact non établi) ·
`A3 type valeur` drapeaux de terrain (contrôle `+0x6153`, enchaînement `+0x6154`).

Gestionnaires : table `0x10F78A8 + 8 × opcode`, remplie par le code d'initialisation vers
`0x8BDA00` (ex. `0x27` → `0x5F24E0`, `0xA3` → `0x603C50`). Les sous-codes de `0x28` sont traités
par `0x5ECCE0` (`0x1A` → `0x540220`, `0x1F` → distance à la cible).
`0x501760` lance une fonction d'animation (9 arguments) ; `0x5007E0` teste seulement si elle tourne.

Clotilde : son `Init` ne charge paquet de combat, arme et effets 130/129 qu'en combat ; sur le
terrain l'attaque échoue sur « play_effect(130): not effect data ». Altina : `AniFieldAttack`
sans animation ; son mecha (`C_NPC079`, acteur id 71 attaché via `+0x984`) n'a pas de script
chargé sur le terrain (`slot+0x64 = 0`). Ce qu'en fait le mod : voir
[ATTAQUES-DE-TERRAIN.md](ATTAQUES-DE-TERRAIN.md).

## Tables de données en mémoire (v1.0.0)

Le jeu charge ses fichiers `.tbl` dans des objets dont les pointeurs se suivent dans l'objet
principal. Le mod y ajoute des fiches en mémoire (McBurn, Duvalie), jamais sur le disque.

| Pointeur (objet) | Table | Contenu |
|---|---|---|
| `+0x1082E8` | `t_item` | index direct `[+0x28 + id × 4]` (`0x519A10`) ; fiches de `0x64` octets : `+0x14` id, `+0x16` personnage, `+0x24` nom, `+0x28` description |
| `+0x1082EC` | `t_magic` | `+0x20` / `+0x24`, fiches de `0x50` octets (disposition dans [PERSONNAGES-ENNEMIS.md](PERSONNAGES-ENNEMIS.md)) |
| `+0x108308` | `t_name` | fiches de `0x34` octets : `+4` nom, `+8` modèle, `+0x10` script d'animation ; c'est la **première** fiche d'un id qui sert |
| `+0x108314` | `t_chrdata` | fiches de `0x18` octets |
| `+0x108318` | `t_status` + `t_mons` | fiches de combat par nom, portée, correspondance id → nom |
| `+0x108328` | `t_orb` | `BaseList` en `+0x20` (`0x14` octets : id, nombre de lignes, 8 restrictions d'élément, 1 terre à 7 mirage), `OrbLineList` en `+0x28` (id, ligne, emplacements, terminé par `0xFFFF`) |
| `+0x108330` | `t_linkab` | fiches de `0x10` octets |
| `+0x108360` | `t_slot` | fiches de `0x16` octets |

## Données par personnage (v1.0.0)

| Offset (objet) | Contenu |
|---|---|
| `+0x183804 + id×0x10` | équipement |
| `+0x1846A4 + id×0x12` | orbement : master quartz + 8 quartz (`9999` = vide) |
| `+0x183B04 + id×8` / `+0x183C84 + id×8` | crafts affichés en combat / appris (tableaux dynamiques) |
| `+0x183E04 + id×8` | liste des arts, recalculée par `0x5960E0(id)` (thiscall sur `0x533630()` = objet `+0x1837E8`) |
| `+0x183F84 + (id×9 + emplacement)×2` | niveaux des emplacements (emplacement 0 = master quartz ; la marque « quartz donnés » du mod) |

Instructions de scène (`data/scripts/scena/dat_us`) : `65 00 u32` ajoute un objet, `66 03
personnage quartz position 01` équipe un quartz (position = rang le long de `OrbLineList`, pas
un numéro d'emplacement), `66 06` niveau d'emplacement, `5C 00 personnage craft` apprend un
craft.

## Chargeur de scripts d'animation (v1.0.0)

`0x5009A0` `LoadAniScript(nom, drapeau)` : thiscall sur l'acteur, `ret 8`, prologue
`55 8B EC 83 EC 48`. Une copie du script par acteur, dans le support en `acteur + 0x4B4`
(données en `+0xB4`) ; 19 appelants, combat compris. **Intercepté par le mod** (6 octets
déplacés dans un tremplin) pour ajouter les animations de lien aux copies de McBurn et Duvalie
après le chargement.

Avant de rendre la main, il charge les paquets de l'acteur (`0x4F95E0`, thiscall, `ret 4` :
modèle, puis `0x4F8460` avec la catégorie 1, les paquets de terrain de l'`AnimeClipTable`).
**Intercepté par le mod** aussi, pour ajouter les clips d'échelle avant ce chargement.
`0x4F8460(nom, ?, liste, catégorie, drapeau)` construit les symboles des clips en
`<nom du paquet jusqu'à son dernier '_'>_CLIP_<clip>` (format en `0x8F7560`).

Les entrées de la table des noms sont des positions sur 16 bits dans le script : une fonction ne
peut être renommée qu'avec les chaînes du script lui-même (les noms de fonctions de test
inutilisées donnent la place).
