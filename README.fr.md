# CS2 Free Party

[English](README.md) · **Français**

Mod pour **The Legend of Heroes: Trails of Cold Steel II** (PC, Steam) qui permet de jouer
l'équipe de ton choix, à n'importe quel chapitre et dans n'importe quel combat.

- Une fenêtre (touche **F8** en jeu) pour cocher jusqu'à **7 personnages** (4 actifs + 3 en
  réserve). Tu réorganises ensuite dans le **menu formation du jeu**, comme d'habitude : le mod
  retient l'ordre.
- **Presets** : enregistre plusieurs formations et recharge-les quand tu veux.
- **Priorité** : par défaut c'est **le jeu** qui décide (l'histoire peut changer l'équipe).
  Passe-la sur **Ma formation** et ta formation est remise dès que l'histoire change l'équipe.
  **Revenir à la formation du jeu** à tout moment.
- **Modèles sur la carte** : le mod garde chargés les personnages de ta formation et ceux prévus
  par l'histoire, donc le changement de personnage et les scènes marchent tout de suite. Pendant
  une scène, la main passe au leader attendu par l'histoire, puis te revient.
- **Personnages prêts à combattre** : un personnage ajouté en avance reçoit ce qui lui manque,
  **seulement là où l'emplacement est vide** : arme et protections de départ, master quartz,
  8 quartz de départ (ceux que l'histoire lui donne), crafts, portée d'attaque. Les personnages
  que l'histoire ne forme jamais reçoivent leurs crafts **en montant de niveau**. Détails :
  [docs/EQUIPEMENT-DES-PERSONNAGES.md](docs/EQUIPEMENT-DES-PERSONNAGES.md).
- **Personnages jamais jouables** (Clotilde, Lloyd, Rixia, Altina, Crow) remis au niveau de
  Rean, jamais à la baisse, avec une master quartz choisie pour eux.
- **McBurn et Duvalie (expérimental)** : jouables, avec leurs crafts et S-craft, une arme, master
  quartz, quartz, arts, liens, portraits et une attaque de terrain. Détails :
  [docs/PERSONNAGES-ENNEMIS.md](docs/PERSONNAGES-ENNEMIS.md).
- **Attaques de terrain** pour Clotilde, Altina (avec son mecha), Crow, McBurn et Duvalie, qui
  n'en ont pas dans le jeu : animation, impact, étourdissement et monstre vaincu comme pour les
  autres.
- **Interface en anglais ou en français** (anglais par défaut).
- **Sécurité** : validation de tout ce qui est écrit, auto-réparation, bouton **Réparer**,
  **mode sûr** automatique après un crash, journal `CS2FreeParty.log` (2 Mo maximum).

Aucun fichier du jeu n'est modifié : le mod est une DLL qui se place à côté de l'exécutable,
plus quelques nouveaux fichiers (les portraits de McBurn et Duvalie) que la désinstallation
retire.

## Installation (2 minutes)

1. Télécharge **`CS2FreeParty-Setup.exe`** (c'est le seul fichier).
2. Double-clique dessus.
   - Si Windows affiche « Windows a protégé votre ordinateur » : clique sur
     **Informations complémentaires**, puis **Exécuter quand même**. Le fichier n'est pas signé
     numériquement, c'est normal pour un mod.
3. La fenêtre trouve le jeu toute seule. Choisis **Français** dans le menu en bas à droite si tu
   veux (la langue choisie sera aussi celle du mod), puis clique sur **Installer**.
   - Si le jeu n'est pas trouvé, clique sur **Choisir le dossier…** et montre le dossier
     « Trails of Cold Steel II ».
   - Si Windows demande une autorisation (jeu installé dans « Program Files »), clique sur **Oui**.
4. Lance le jeu comme d'habitude depuis Steam, charge ta partie et appuie sur **F8**.

Le jeu en **plein écran exclusif** peut se réduire quand la fenêtre du mod s'ouvre : choisis le
mode fenêtré ou fenêtré sans bordure dans les options du jeu.

### Mettre à jour / désinstaller

Relance `CS2FreeParty-Setup.exe` : **Mettre à jour** remplace le mod en gardant tes formations ;
**Désinstaller** l'enlève (il te demande si tu veux garder tes formations enregistrées). Le jeu
doit être fermé. Pour couper le mod sans le désinstaller : `Enabled=0` dans
`bin\Win32\CS2FreeParty.ini`.

Après une mise à jour, réapplique ta formation (F8) pour que les changements atteignent les
personnages déjà présents sur la carte.

### Ce que fait l'installateur

- Il cherche le jeu dans tes bibliothèques Steam, dans le registre Windows (Steam et GOG), puis
  dans les dossiers habituels.
- Il copie dans `bin\Win32` du jeu : `xinput9_1_0.dll` (le mod), `CS2FreeParty.ini` (tes
  réglages, jamais écrasé) et `CS2FreeParty.pak` (pack de données). Les images du pack (portraits
  de McBurn et Duvalie) sont extraites dans les dossiers du jeu **sous de nouveaux noms** : aucun
  fichier du jeu n'est remplacé.
- Si un autre mod utilise déjà `xinput9_1_0.dll`, il n'y touche pas et te le dit.
- Si ta version du jeu n'est pas celle qui a été testée, il te prévient (le mod se met alors en
  pause tout seul).

> Une sauvegarde faite pendant que ta formation est active contient cette équipe (une équipe
> valide pour le jeu). Une sauvegarde qui contient les armes ou les crafts de McBurn ou Duvalie
> contient des ids que seul le mod connaît : garde une sauvegarde plus ancienne si tu comptes
> désinstaller.

## La fenêtre

| Élément | Effet |
|---|---|
| Menu de langue (en haut à droite) | English / Français, changé tout de suite et retenu. |
| Cases à cocher | Ta formation, dans l'ordre où tu coches (les 4 premiers sont actifs). |
| Reprendre l'équipe en jeu | Coche les membres actuellement dans l'équipe. |
| Presets : Charger / Enregistrer / Supprimer | Écris un nom puis Enregistrer ; choisis-en un puis Charger. |
| Priorité : Le jeu / Ma formation | Qui gagne quand l'histoire change l'équipe. |
| Appliquer ma formation | Met ta formation maintenant. |
| Revenir à la formation du jeu | Remet l'équipe prévue par l'histoire (et la priorité au jeu). |
| Masquer la fenêtre après « Appliquer » | Cochée par défaut : la fenêtre se cache et le jeu reprend la main. |
| Réparer (sécurité) | Remet l'équipe de l'histoire (mémorisée même après un crash) ou remet l'équipe actuelle en ordre. |

Conseil : applique ta formation **hors combat et menus fermés**. Juste après « Appliquer »,
attends la fin de « Chargement des modèles… » avant d'ouvrir le menu formation (sinon les
nouveaux personnages y apparaissent en blanc).

## Options du `.ini`

`bin\Win32\CS2FreeParty.ini` (modifié par la fenêtre, éditable à la main, jeu fermé) :

| Option | Défaut | Effet |
|---|---|---|
| `Enabled` | `1` | `0` coupe complètement le mod. |
| `Language` | `en` | Langue de l'interface : `en` ou `fr`. |
| `Hotkey` | `F8` | Touche de la fenêtre (`F1`…`F12` ou code hexa). |
| `Priority` | `Game` | `Mine` : ta formation est remise après chaque changement de l'histoire. |
| `GiveStarterKit` | `1` | Équipement, master quartz, quartz et crafts pour les emplacements vides. |
| `CopyReanStats` | `1` | Personnages jamais jouables remis au niveau de Rean. |
| `PreloadAll` | `0` | `1` garde **tous** les personnages chargés sur chaque carte (lourd : lag, textures blanches). |
| `HideAfterApply` | `1` | Masquer la fenêtre après « Appliquer ». |
| `GameDebugLog` | `0` | Diagnostic : copie les messages internes du jeu dans le journal (peut ralentir). |

`[Preset.Nom]` : tes formations enregistrées. `[Kits]` : kits de départ personnalisés (ids de
`t_item.tbl`). `[State]` : mémoire interne du mod, à ne pas modifier.

## Sécurité et dépannage

- **Mode sûr** : si le jeu ne s'est pas fermé normalement, au lancement suivant la priorité est
  forcée sur « Le jeu » et rien n'est appliqué automatiquement (`[MODE SÛR]`). Il s'arrête dès
  que tu choisis toi-même « Ma formation » ou que tu utilises « Réparer ».
- **Auto-réparation** : tant que ta formation est en place, le mod vérifie qu'elle reste
  cohérente (personnages connus, pas de doublon, 7 max, réserve = membres 5 à 7).
- **Mode spécial de l'histoire** : certaines séquences utilisent une équipe alternative ; le mod
  n'écrit rien pendant ce temps.
- **Version du jeu** : si le mod ne reconnaît pas l'exécutable, il se désactive.
- **Journal** : `bin\Win32\CS2FreeParty.log` (actions du mod, changements d'équipe, adresse d'un
  éventuel crash). Les lignes plus anciennes et la session précédente passent dans
  `CS2FreeParty.old.log`. Joins les deux si tu signales un problème.

## Personnages

- **Classe VII** : Rean, Alisa, Elliot, Laura, Machias, Emma, Jusis, Fie, Gaius, Millium.
- **Invités** : Sara, Angelica, Towa, Sharon, Claire, Toval, Elise, Alfin.
- **Expérimental** : Clotilde, Lloyd, Rixia, Altina, Crow. Pensés pour les combats ; sur le
  terrain, le jeu ne prévoit pas de les contrôler. Faire apparaître le mecha d'Altina, le garder
  en place, le tourner dans le bon sens et lui faire vraiment bouger le bras sur le terrain a
  été, comme on dit en anglais, *a pain in the ass*.
- **Ennemis (expérimental)** : McBurn, Duvalie. Des boss dans CS2 : le mod construit en mémoire
  tout ce qui leur manque. C'est la partie la plus récente et la moins testée du mod.

## Documentation

| Document | Contenu |
|---|---|
| [EQUIPEMENT-DES-PERSONNAGES.md](docs/EQUIPEMENT-DES-PERSONNAGES.md) | Équipement, quartz, crafts et liens donnés par le mod |
| [PERSONNAGES-ENNEMIS.md](docs/PERSONNAGES-ENNEMIS.md) | McBurn et Duvalie : ce qui manquait et comment c'est construit |
| [ATTAQUES-DE-TERRAIN.md](docs/ATTAQUES-DE-TERRAIN.md) | Comment les attaques de terrain ont été reconstruites (impasses comprises) |
| [NOTES-RE.fr.md](docs/NOTES-RE.fr.md) | Notes techniques et adresses de l'exécutable |
| [ORGANISATION-DU-CODE.md](docs/ORGANISATION-DU-CODE.md) | Où se trouve chaque partie du code, tests |

## Compiler

Prérequis : [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) (variante `ucrt-x86_64`)
décompressé dans `tools\llvm-mingw` (ignoré par git).

```
build.bat
```

Produit `dist\CS2FreeParty-Setup.exe` : l'installateur, qui contient le mod
(`build\xinput9_1_0.dll`, 32 bits), le `.ini` par défaut et, s'il existe, le pack de données
`assets\CS2FreeParty.pak`. Le pack contient des images tirées des jeux de Falcom : il n'est
jamais dans le dépôt. On le fabrique une fois avec
`CS2FreeParty-Setup.exe /makepack "<jeu>" "<sortie.pak>"` sur une machine qui a aussi Trails
into Reverie.

Avant de compiler, `build.bat` compile et lance `tests\tests.cpp`, sans lancer le jeu : règles
d'équipe, événements de carte (scènes, interactions, cheval), crafts par niveau, données des
personnages, `.ini` et pack de données (et, avec `CS2_GAME_DIR` réglé sur le dossier du jeu, la
réécriture des scripts d'animation). Si une vérification échoue, rien n'est compilé.

Icône personnalisée (optionnelle, jamais versionnée) : `assets\custom.ico`.

Options de l'installateur : `/install "<dossier du jeu>"`, `/uninstall "<dossier du jeu>" [/all]`,
`/detect <fichier>`, `/lang en|fr`, `/makepack`. Codes de sortie : 0 OK, 1 échec, 2 accès
refusé, 3 DLL d'un autre mod présente.

## Fonctionnement

Le jeu charge `XINPUT9_1_0.dll` depuis son dossier avant celui de Windows : la DLL du mod
transmet les appels XInput à la vraie DLL système et démarre le mod. Toutes les lectures et
écritures de la mémoire du jeu se font sur le fil principal du jeu, jamais en parallèle. Les
données du jeu (tables, scripts d'animation) ne sont modifiées **qu'en mémoire**.

Version supportée : `ed8_2_PC_US.exe` Steam, md5 `a970b1eeabfde716156db0dab17d7ef3`.
