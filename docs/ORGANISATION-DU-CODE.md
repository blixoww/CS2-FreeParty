# Organisation du code

[English version](CODE-LAYOUT.md)

Où se trouve chaque partie du mod, pour qui veut le lire ou le modifier. Toutes les lectures et
écritures de la mémoire du jeu se font sur le fil principal du jeu (`core.cpp`).

## Le mod (`src/`, `xinput9_1_0.dll`)

| Fichier | Rôle |
|---|---|
| `dllmain.cpp` | Point d'entrée : transmet XInput à la DLL système et démarre le mod |
| `core.cpp` / `core.h` | Boucle principale sur le fil du jeu (`Tick`, toutes les 100 ms), découpée en étapes nommées ; lien avec la fenêtre |
| `ui.cpp` | La fenêtre F8 (son propre fil, elle ne fait que poster des demandes) |
| `config.cpp` | `CS2FreeParty.ini` |
| `rules.cpp` / `rules.h` | Décisions qui ne touchent pas le jeu : équipe valide, nature d'un événement de carte, crafts par niveau. Testées |
| `characters.h` | Personnages (`kChars`), une fiche par ennemi rendu jouable (`kEnemies` : script, donneur, arme, crafts, liens, portraits), quartz de départ |
| `addresses.h` | Toutes les fonctions du jeu que le mod appelle ou intercepte, avec leurs premiers octets (vérifiés au démarrage) |
| `patch.cpp` / `patch.h` | Modifier le code du jeu : hooks, vérification des octets d'origine |
| `hook.cpp` | Les hooks : synchro des acteurs (`0x553830`), chargeur de scripts (`0x5009A0`), paquets d'animation (`0x4F95E0`), journal du jeu ; changement de leader, libération d'acteurs |
| `game.h` | Accès aux données du jeu, pour le reste du mod |
| `game_internal.h` | Objet du jeu et disposition des données, partagés par les quatre fichiers suivants |
| `game.cpp` | Vérification de version, équipe, terrain, acteurs |
| `equipment.cpp` | Ce que le mod donne : kit, master quartz, arme, quartz, crafts, stats ([EQUIPEMENT-DES-PERSONNAGES.md](EQUIPEMENT-DES-PERSONNAGES.md)) |
| `tables.cpp` | Fiches ajoutées aux tables du jeu pour McBurn et Duvalie ([PERSONNAGES-ENNEMIS.md](PERSONNAGES-ENNEMIS.md)) |
| `fieldcombat.cpp` | Coups sur le terrain que la collision du jeu rate ([ATTAQUES-DE-TERRAIN.md](ATTAQUES-DE-TERRAIN.md)) |
| `anipatch.h` | Réécriture en mémoire des scripts d'animation, pour le reste du mod |
| `anifile.cpp` / `anifile.h` | Format des scripts : fonctions, noms, lecture sur disque, redirection d'une fonction |
| `fieldattack.cpp` | Attaques de terrain (Clotilde, Altina et son méca, Crow, McBurn, Duvalie) |
| `links.cpp` | Animations de lien de McBurn et Duvalie |
| `climb.cpp` | Clips d'échelle des personnages jouables qui n'en ont pas (Altina, Crow, McBurn, Duvalie) |
| `log.cpp` | `CS2FreeParty.log` |

## L'installateur (`installer/`, `CS2FreeParty-Setup.exe`)

| Fichier | Rôle |
|---|---|
| `installer.cpp` | Fenêtre, installation, mise à jour, désinstallation |
| `pack.cpp` | Pack de données `CS2FreeParty.pak` (LZMS) |
| `portraits.cpp` | `/makepack` : portraits fabriqués à partir de Trails into Reverie (personnages de `kEnemies`) |

## Tests (`tests/tests.cpp`)

`build.bat` les compile et les lance avant tout le reste : si une vérification échoue, rien n'est
compilé. Ils couvrent les règles d'équipe, les événements de carte (scènes, interactions,
cheval), les crafts par niveau, les données des personnages, le `.ini` et le pack de données.
Avec `CS2_GAME_DIR` réglé sur le dossier du jeu, ils réécrivent aussi des copies des scripts
d'animation du jeu (attaques de terrain des 5 personnages, liens de McBurn et Duvalie, clips
d'échelle) et vérifient le résultat ; sans lui, ces deux-là sont sautés.

## Ajouter une fonction du jeu

1. Son adresse et ses premiers octets dans `addresses.h` (`kCode`) : la vérification de version
   la couvre.
2. L'appeler par son nom (`addr::k...`), sur le fil principal.
3. Un hook passe par `patch::InstallHook`, qui vérifie les octets avant d'écrire.
