# CS2 Free Party

[English](README.md) · **Français**

Mod pour **The Legend of Heroes: Trails of Cold Steel II** (PC, Steam) qui permet de jouer
l'équipe de ton choix, à n'importe quel chapitre et dans n'importe quel combat.

- Une fenêtre (touche **F8** en jeu) pour cocher jusqu'à **7 personnages** (4 actifs + 3 en réserve).
- Tu réorganises ensuite dans le **menu formation du jeu**, comme d'habitude. Le mod retient l'ordre.
- **Presets** : enregistre plusieurs formations et recharge-les quand tu veux.
- **Priorité** : par défaut c'est **le jeu** qui décide (l'histoire peut changer l'équipe).
  Passe la priorité sur **Ma formation** et ta formation est remise automatiquement dès que
  l'histoire change l'équipe. Modifiable à chaud, sans relancer le jeu.
- **Revenir à la formation du jeu** à tout moment.
- **Modèles sur la carte** : le jeu ne crée les modèles 3D que pour l'équipe, au chargement de
  la carte. Le mod garde aussi chargés les personnages prévus par l'histoire (les scènes les
  trouvent toujours) et ceux de ta formation (le changement de personnage sur le terrain marche
  tout de suite, sans changer de zone). Les modèles devenus inutiles sont libérés quand tu
  appliques une autre formation, pour éviter le lag.
- **Personnage contrôlé** : si celui que tu contrôles n'est plus dans les 4 actifs, la main passe
  au 1er de ta formation (sinon la touche de changement de personnage ne marche plus).
- **Scènes** : pendant une cinématique, si tu contrôles un personnage que l'histoire n'attend pas,
  la main passe au leader prévu par l'histoire (seuls les bons personnages s'affichent), puis
  revient à toi à la fin de la scène.
- **Équipement de départ** : un personnage qui n'a **jamais été équipé** (ni arme ni master
  quartz) reçoit un kit de base (son arme CS2 de départ, Reinforced Vest, Reinforced Boots et son
  master quartz). Un personnage déjà équipé **garde son build**, sauf un **emplacement de master
  quartz vide**, qui reçoit sa master quartz. Idem pour les **crafts** : un personnage sans aucun
  craft reçoit ses crafts de base et son S-craft.
- **Portée d'attaque** : le jeu ne fixe la portée d'un personnage qu'à son arrivée dans
  l'histoire ; le mod la corrige pour ceux ajoutés en avance (sinon ils ne touchent rien).
- **Personnages jamais jouables** (Clotilde, Altina…) : remis au niveau de Rean (niveau, EXP,
  stats) s'ils sont en dessous, jamais à la baisse.
- **Attaques de terrain** pour Clotilde, Altina (avec son mecha) et Crow, qui n'en ont pas dans
  le jeu : animation, impact, étourdissement et monstre vaincu comme pour les autres
  personnages.
- **Interface en anglais ou en français** : menu déroulant dans la fenêtre F8 et dans
  l'installateur (anglais par défaut).
- **Sécurité** : validation de tout ce qui est écrit, auto-réparation si l'équipe devient
  incohérente, bouton **Réparer**, **mode sûr** automatique après un crash, journal
  `CS2FreeParty.log` qui se nettoie tout seul (2 Mo maximum).

Aucun fichier du jeu n'est modifié : le mod est une DLL qui se place à côté de l'exécutable.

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

Tu peux supprimer `CS2FreeParty-Setup.exe` après l'installation, ou le garder pour désinstaller.

Le jeu en **plein écran exclusif** peut se réduire quand la fenêtre du mod s'ouvre : choisis le
mode fenêtré ou fenêtré sans bordure dans les options du jeu.

### Mettre à jour / désinstaller

Relance `CS2FreeParty-Setup.exe` :
- **Mettre à jour** remplace le mod en gardant tes formations ;
- **Désinstaller** enlève le mod (il te demande si tu veux garder tes formations enregistrées).

Le jeu doit être fermé ; l'installateur te le rappelle s'il est ouvert. Pour couper le mod sans
le désinstaller : `Enabled=0` dans `bin\Win32\CS2FreeParty.ini`.

### Ce que fait l'installateur

- Il cherche le jeu dans tes bibliothèques Steam (sur tous les disques), dans le registre
  Windows (Steam et GOG), puis dans les dossiers habituels.
- Il copie deux fichiers dans `bin\Win32` du jeu : `xinput9_1_0.dll` (le mod) et
  `CS2FreeParty.ini` (tes réglages, jamais écrasé ; seule la langue choisie y est mise à jour).
  Aucun fichier du jeu n'est modifié.
- Si un autre mod utilise déjà `xinput9_1_0.dll`, il n'y touche pas et te le dit.
- Si ta version du jeu n'est pas celle qui a été testée, il te prévient (le mod se met alors en
  pause tout seul, sans risque).

> Une sauvegarde faite pendant que ta formation est active contient cette équipe (c'est une
> équipe valide pour le jeu). Sans le mod, l'histoire la remplacera au prochain changement
> d'équipe scripté.

## La fenêtre

| Élément | Effet |
|---|---|
| Menu de langue (en haut à droite) | English / Français, changé tout de suite et retenu. |
| Cases à cocher | Ta formation, dans l'ordre où tu coches (les 4 premiers sont actifs). |
| Reprendre l'équipe en jeu | Coche les membres actuellement dans l'équipe. |
| Presets : Charger / Enregistrer / Supprimer | Écris un nom puis Enregistrer ; choisis-en un puis Charger. |
| Priorité : Le jeu / Ma formation | Qui gagne quand l'histoire change l'équipe. Choisir « Ma formation » l'applique tout de suite ; « Le jeu » remet celle du jeu. |
| Appliquer ma formation | Met ta formation maintenant. |
| Revenir à la formation du jeu | Remet l'équipe prévue par l'histoire (et la priorité au jeu). |
| Masquer la fenêtre après « Appliquer » | Cochée par défaut : la fenêtre se cache et le jeu reprend la main. |
| Réparer (sécurité) | Remet l'équipe de l'histoire (mémorisée même après un crash) ou, à défaut, remet l'équipe actuelle en ordre. Priorité au jeu. |

Conseil : applique ta formation **hors combat et menus fermés**, puis ouvre le menu formation
du jeu pour choisir qui est actif. Juste après « Appliquer », la fenêtre affiche « Chargement des
modèles… » pendant quelques secondes : attends la fin avant d'ouvrir le menu formation (sinon
les nouveaux personnages y apparaissent en blanc).

## Options du `.ini`

`bin\Win32\CS2FreeParty.ini` (modifié par la fenêtre, éditable à la main, jeu fermé) :

| Option | Défaut | Effet |
|---|---|---|
| `Enabled` | `1` | `0` coupe complètement le mod. |
| `Language` | `en` | Langue de l'interface : `en` ou `fr` (aussi réglable dans la fenêtre). |
| `Hotkey` | `F8` | Touche de la fenêtre (`F1`…`F12` ou code hexa). |
| `Priority` | `Game` | `Mine` : ta formation est remise après chaque changement de l'histoire. |
| `GiveStarterKit` | `1` | Kit et crafts de départ pour les personnages jamais équipés. |
| `CopyReanStats` | `1` | Personnages jamais jouables remis au niveau de Rean. |
| `PreloadAll` | `0` | `1` garde **tous** les personnages chargés sur chaque carte (lourd : lag, textures blanches). |
| `HideAfterApply` | `1` | Masquer la fenêtre après « Appliquer ». |
| `GameDebugLog` | `0` | Diagnostic : copie les messages internes du jeu dans le journal. |

`[Preset.Nom]` : tes formations enregistrées. `[Kits]` : kits de départ personnalisés (ids de
`t_item.tbl`). `[State]` : mémoire interne du mod (équipe de l'histoire), à ne pas modifier.

## Sécurité et dépannage

- **Mode sûr** : si le jeu ne s'est pas fermé normalement, au lancement suivant la priorité est
  forcée sur « Le jeu » et rien n'est appliqué automatiquement (indiqué `[MODE SÛR]`). Le mode
  sûr s'arrête dès que tu choisis toi-même « Ma formation » ou que tu utilises « Réparer ».
- **Auto-réparation** : tant que ta formation est en place, le mod vérifie qu'elle reste
  cohérente (personnages connus, pas de doublon, 7 max, réserve = membres 5 à 7) et la répare
  sinon.
- **Mode spécial de l'histoire** : certaines séquences utilisent une équipe alternative ; le mod
  n'écrit rien pendant ce temps.
- **Version du jeu** : au démarrage, le mod vérifie l'exécutable. S'il ne reconnaît pas la
  version, il se désactive (rien n'est écrit) et le dit dans la fenêtre.
- **Journal** : `bin\Win32\CS2FreeParty.log` (actions du mod, changements d'équipe, et adresse
  d'un éventuel crash). Il ne dépasse jamais 2 Mo : les lignes plus anciennes, et le journal de
  la session précédente, passent dans `CS2FreeParty.old.log`. Joins les deux si tu signales un
  problème.

## Personnages

- **Classe VII** : Rean, Alisa, Elliot, Laura, Machias, Emma, Jusis, Fie, Gaius, Millium.
- **Invités** : Sara, Angelica, Towa, Sharon, Claire, Toval, Elise, Alfin.
- **Expérimental** : Clotilde, Lloyd, Rixia, Altina, Crow. Le jeu ne leur donne aucune master
  quartz : le mod donne Magius à Clotilde et Criminal à Altina (arts), Force à Crow (CP, comme
  Rean), Chevalier à Lloyd et Calamity à Rixia.
  Sur le terrain, le jeu ne prévoit pas de les contrôler ; le mod donne une attaque de terrain
  à trois d'entre eux :
  - **Clotilde** : son attaque (les trois boules électriques), qui étourdit comme celle des
    autres ;
  - **Altina** : son mecha apparaît derrière elle, tourné vers l'ennemi, et frappe. Le faire
    apparaître, rester en place, regarder dans la bonne direction et vraiment bouger le bras
    sur le terrain a été, comme on dit en anglais, *a pain in the ass* ;
  - **Crow** : son attaque de combat jouée sur le terrain.

  Pour Altina et Crow, le mod reproduit aussi l'**impact** comme le jeu : selon l'écart de
  niveau, le monstre est étourdi, simplement touché ou vaincu (avec ses récompenses), avec
  l'étincelle, la secousse de caméra, la vibration et le son du jeu.

  Pour cela, le mod réécrit **en mémoire** (jamais sur le disque) quelques fonctions de leur
  script d'animation, à partir des fichiers du jeu. Le récit détaillé (impasses comprises) est
  dans [docs/ATTAQUES-DE-TERRAIN.md](docs/ATTAQUES-DE-TERRAIN.md).

Les kits de départ se personnalisent dans `[Kits]` du `.ini` (ids d'objets de `t_item.tbl`).

## Compiler

Prérequis : [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) (variante `ucrt-x86_64`)
décompressé dans `tools\llvm-mingw` (ignoré par git).

```
build.bat
```

Produit `dist\CS2FreeParty-Setup.exe` : l'installateur, qui contient le mod
(`build\xinput9_1_0.dll`, 32 bits) et le `.ini` par défaut. C'est le seul fichier à distribuer.

Icône personnalisée (optionnelle, jamais versionnée) : place un `assets\custom.ico` ; l'installateur
l'utilise alors, avec un thème azur, au lieu de l'emblème du projet (`assets/make_logo.py`).

Options en ligne de commande de l'installateur (relance en administrateur, tests) :
`/install "<dossier du jeu>"`, `/uninstall "<dossier du jeu>" [/all]`, `/detect <fichier>`
(écrit le dossier détecté), `/lang en|fr` (langue de l'installateur, écrite aussi dans le `.ini`). Codes de sortie : 0 OK, 1 échec, 2 accès refusé, 3 DLL d'un autre
mod présente.

## Fonctionnement

Le jeu charge `XINPUT9_1_0.dll` depuis son dossier avant celui de Windows : la DLL du mod
transmet les appels XInput à la vraie DLL système et démarre le mod. Toutes les lectures et
écritures de la mémoire du jeu se font sur le fil principal du jeu (via sa fenêtre), jamais en
parallèle. Détails techniques et adresses : [docs/NOTES-RE.fr.md](docs/NOTES-RE.fr.md).
Comment les attaques de terrain de Clotilde, Altina et Crow ont été reconstruites (impasses,
mécanique du moteur, reproduction de l'impact) : [docs/ATTAQUES-DE-TERRAIN.md](docs/ATTAQUES-DE-TERRAIN.md).

Version supportée : `ed8_2_PC_US.exe` Steam, md5 `a970b1eeabfde716156db0dab17d7ef3`.
