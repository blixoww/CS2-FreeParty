# Notes de rétro-ingénierie — ed8_2_PC_US.exe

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
17 Elise, 18 Alfin, 19 Clotilde, 20 Lloyd, 21 Rixia, 22 Altina, 23 Crow.

Objets (`t_item.tbl`) : armes par personnage dans les catégories `0x8C`–`0xA3` (le champ
« personnage » de l'objet = id ci-dessus), armures `0xBE` (400 = Reinforced Vest), chaussures
`0xBF` (550 = Reinforced Boots), master quartz `0xC9` (3200–3230 ; 3240–3244 = variantes
d'événement).

## Observations en jeu

- Le menu formation a **7 places** ; une 8ᵉ entrée fait planter le jeu à la sélection.
- Les personnages ajoutés hors histoire ont leurs stats (niveau, PV) mais aucun équipement.
- Le jeu traite ses messages avec `PeekMessageA`/`DispatchMessageA` à chaque image : la fenêtre
  du jeu est sous-classée et le mod travaille dans `WM_TIMER` / `WM_APP` sur le fil principal.
