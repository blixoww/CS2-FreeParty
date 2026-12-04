# Attaques de terrain des personnages « expérimentaux »

[English](FIELD-ATTACKS.md) · **Français**

Ce document raconte comment le mod donne une attaque de terrain (le coup que l'on porte en se
promenant, avant un combat) à des personnages qui n'en ont pas dans le jeu : **Clotilde**,
**Altina** et **Crow** (et, depuis la v1.0.0, **McBurn** et **Duvalie**, voir la fin de la
section 5). Il couvre aussi les impasses, les fausses pistes et la façon dont j'ai
fini par **reproduire des comportements du moteur** au lieu de les obtenir « gratuitement ».

Les adresses sont celles de `ed8_2_PC_US.exe` (version Steam, md5
`a970b1eeabfde716156db0dab17d7ef3`, pas d'ASLR). Le reste des adresses du mod est dans
[NOTES-RE.fr.md](NOTES-RE.fr.md).

---

## Sommaire

1. [Le problème de départ](#1-le-problème-de-départ)
2. [Comment fonctionne une attaque de terrain dans le moteur](#2-comment-fonctionne-une-attaque-de-terrain-dans-le-moteur)
3. [Étape 1 - Faire jouer une animation (Clotilde)](#3-étape-1---faire-jouer-une-animation-clotilde)
4. [Étape 2 - Le mecha d'Altina](#4-étape-2---le-mecha-daltina)
5. [Étape 3 - Crow, qui n'a rien du tout](#5-étape-3---crow-qui-na-rien-du-tout)
6. [Étape 4 - Le coup qui ne touche rien](#6-étape-4---le-coup-qui-ne-touche-rien)
7. [Étape 5 - Reproduire la décision du moteur](#7-étape-5---reproduire-la-décision-du-moteur)
8. [Étape 6 - Le « ressenti » : effets, secousse, son](#8-étape-6---le--ressenti---effets-secousse-son)
9. [Ce qui reste approximatif](#9-ce-qui-reste-approximatif)
10. [Méthodes et outils qui ont servi](#10-méthodes-et-outils-qui-ont-servi)
11. [Leçons](#11-leçons)
12. [Table des adresses](#12-table-des-adresses)

---

## 1. Le problème de départ

Le mod permet de jouer n'importe quel personnage à n'importe quel chapitre. Les personnages
« expérimentaux » (Clotilde 19, Lloyd 20, Rixia 21, Altina 22, Crow 23) ne sont pas prévus
pour être contrôlés sur le terrain dans Cold Steel II. Une fois aux commandes :

- en **combat**, tout va bien : leurs animations et attaques existent ;
- sur le **terrain**, appuyer sur « attaque » ne faisait **rien** : pas d'animation, pas de coup.

Mon objectif : qu'ils attaquent sur le terrain **comme les autres**,
c'est-à-dire avec une animation crédible, un vrai impact sur le monstre (étourdissement →
combat avec avantage) et les mêmes retours visuels et sonores.

Contrainte permanente du mod : **ne jamais modifier les fichiers du jeu**. Tout se fait en
mémoire, sur le fil principal du jeu (fenêtre sous-classée, `WM_TIMER` à 100 ms).

---

## 2. Comment fonctionne une attaque de terrain dans le moteur

C'est ce que j'ai mis le plus de temps à comprendre, et l'essentiel du document en découle.
Voici le tableau complet, tel que je l'ai reconstitué.

### 2.1 Le déclenchement (C++)

Dans la mise à jour du terrain (`0x548970`), quand le joueur appuie sur attaque :

1. le moteur vérifie que le personnage a **une arme équipée** (`0x592260(id, 0) != 9999`) ;
2. il note la demande dans `field+0x6157` (1 = `AniFieldAttack`, 2 = `AniFieldAttack2`, le
   deuxième coup d'un enchaînement, autorisé par `field+0x6154`) ;
3. il appelle **`0x556C40`**, qui :
   - met le personnage dans l'état d'acteur `0x66` (« attaque ») via `0x501590` ;
   - lance la fonction de script **`AniFieldAttack`** du personnage via `PlayAniFunction`
     (`0x501760`) ;
   - **choisit une cible** : le monstre le plus proche, **devant** le personnage, à moins
     de 2 unités de hauteur et dans la **portée** lue dans une table par personnage
     (`[game+0x108318]`, enregistrements de `0x28` octets, flottant à `+8`) ;
   - tourne le personnage vers cette cible et la range dans **`field+0x615C`**.

**Point clé, découvert tard :** `0x556C40` **ne frappe pas** la cible. Elle la choisit et
oriente le personnage, rien de plus.

### 2.2 Le script d'animation

`AniFieldAttack` est une fonction du script d'animation du personnage
(`data/scripts/ani/dat_us/<modèle>.dat`). Celle de Clotilde (`npc016`) fait en gros :

```
02 0B "ShowEquip"                     ; sous-fonction : sortir l'arme
22 FE FF "FIELD_ATTACK" …            ; jouer le clip d'animation FIELD_ATTACK (paquet DF1)
62 FE FF 1.2f                         ; vitesse
33 03 FE FF "6" "0"                   ; (pose / paramètre d'animation)
27 0C FE FF 82 … FE FF 83 …          ; JOUER L'EFFET de l'emplacement 0x82
32 3A FE FF <voix> <voix>             ; voix au hasard
10 F4 01                              ; attendre 500 ms
A3 01 01   A3 00 01                   ; rouvrir l'enchaînement, rendre le contrôle
10 42 00   23 FE FF …   01            ; fin
```

### 2.3 L'impact : c'est l'EFFET qui frappe

C'est la découverte qui a tout débloqué (section 6). L'instruction `27 0C` (« jouer un
effet », gestionnaire `0x5F24E0`) crée l'effet puis lui attache un **rappel de collision** :

```
005f2d33  mov dword ptr [eax + 0x104], 0x538b00
```

À chaque image, le moteur appelle **`0x538B00`** avec l'effet. Si l'effet possède une zone
de collision (champs internes de l'effet : `+0x1C & 0x100`, `[+0x3EC]+0x34 & 2`, échelle
`[+0x3EC]+0x64` non nulle), elle parcourt les monstres qu'il recouvre et **décide de
l'issue** : étourdi, simple coup, vaincu…

Les trois boules violettes de Clotilde touchent donc le monstre **en tant qu'effet**, environ
1 seconde après le début de l'attaque. C'est d'ailleurs pour ça qu'un seul coup de Clotilde
peut tuer un monstre faible : l'effet le recouvre pendant plusieurs images, le premier
passage l'étourdit et le suivant l'achève.

### 2.4 L'état du monstre

Les monstres sont des acteurs avec `+0x3C8 == 2`. Leur état est le mot `+0x998` (avec un état
« en attente » à `+0x99A`, appliqué en priorité par `0x501590`). États observés :

| État | Sens |
|---|---|
| 0, 1, 2 | repos / déplacement |
| 3, 5, 9, 0xB | vigilance / poursuite |
| **6** | **étourdi** (durée en `+0x9A8`) |
| 7 | touché (encaisse, pas étourdi) |
| 8 | étourdi « court » (coup dans le dos) |

Le gestionnaire de l'état 7 joue la fonction `AniDamage` du monstre (`0x4F6D30`).

---

## 3. Étape 1 - Faire jouer une animation (Clotilde)

### Constat

Clotilde n'a pas de fonction `AniFieldAttack` utilisable sur le terrain, et son paquet
d'animations de combat (`C_NPC016_BT1`) n'y est pas chargé.

### Ce que j'ai essayé

1. **Appeler `0x5007E0`** en pensant lancer une animation : faux, cette fonction
   **interroge** seulement si une animation est en cours. Rien ne se passait.
2. **`PlayAniFunction` (`0x501760`)**, la vraie fonction de lancement (thiscall, 9 arguments,
   `ret 0x24`, emplacement < 4) : fonctionne.
3. Lancer la séquence de chargement de combat sur le terrain : erreur du jeu
   **« effect 130 : not effect data »**. L'effet de l'attaque (emplacement `0x82` = 130)
   n'était pas chargé au moment où l'animation le demandait.

### Solution retenue : réécrire le script en mémoire

Le script d'animation est chargé **tel quel** en mémoire. Son en-tête
(`{0x20, 0x20, tableFonctions, ?, tableNoms, nombre, ?, 0xABCDEF00}`) donne une table des
fonctions dont chaque entrée est un **décalage** depuis le début du script.

Technique de redirection (`src/anifile.cpp`, `Redirect`) :

- construire un nouveau corps de fonction dans une mémoire `VirtualAlloc` ;
- écrire dans la table `nouvelleAdresse − base` (l'arithmétique 32 bits boucle, ça marche
  même si la mémoire est « avant » le script) ;
- reconnaître un script déjà patché : l'entrée dépasse `0x200000` (aucun script n'est aussi
  gros).

Pour Clotilde : `Ani_BT1_Load` est réécrite pour charger **d'abord les effets**, puis le
bloc « combat » de son `Init`, dans l'**emplacement 3** (pour ne pas écraser l'animation en
cours dans l'emplacement 0).

### Difficultés

- **Boucle de réessai** : le script n'est pas toujours chargé quand le personnage devient
  contrôlé. J'ai ajouté un réessai par seconde, mais le premier critère (« le pointeur de
  script de l'emplacement 0 est nul ») déclenchait des rechargements en boucle qui
  **réinitialisaient Altina**. Le bon critère est le **conteneur de script** de l'acteur
  (`+0x4B4`, données à `+0xB4`), pas l'emplacement.

**Résultat : Clotilde attaque, et étourdit (son effet `atk027` a une collision).**

---

## 4. Étape 2 - Le mecha d'Altina

C'est la partie la plus longue. En combat, l'attaque d'Altina est un coup de poing de son
mecha (Claíomh Solais, modèle `C_NPC079`, acteur n° 71 / `0x47`, attaché à Altina via
`+0x984`). Sur le terrain : **effet visuel et voix, mais pas de mecha**.

### 4.1 Le mecha n'existe pas vraiment sur le terrain

L'acteur du mecha est créé sur le terrain comme une **coquille vide** : pas de script
d'animation. J'ai dû :

- lui charger son script (`LoadAniScript`, `0x5009A0`, `"npc079"`) ;
- charger son paquet de combat via son `Ani_BT1_Load`, dans l'emplacement 3 ;
- au plus 5 tentatives, une seule fois par mecha (`PrepareMecha`).

### 4.2 Le faire apparaître : une série d'échecs

| Tentative | Résultat |
|---|---|
| Instruction `28 1A` (attaque de terrain avec acteur attaché, celle du moteur) | **Altina figée** : la fonction `AniFieldAttack` du mecha commence par une condition fausse sur le terrain |
| Effacer les drapeaux de masquage (`+0x3D4`) | rien de visible |
| Opacité, pointeur de scène `+0x314` | rien |
| `ShowActor` (`0x4FDDE0`, la routine du jeu qui affiche aussi les nœuds du modèle) | rien |
| **Copier la séquence d'apparition de sa pose de victoire** (`AniBtlWin` de `npc070`, de `28 24 51 47` à `28 3C 47 00 FD FF int int`) | **le mecha apparaît enfin** |

Remarque utile faite en jouant pendant cette phase : en appuyant sur **sprint** avec Altina,
l'effet et le bruit d'apparition du mecha se produisaient **ailleurs**. Ça confirmait que le
mecha existait bien, mais positionné n'importe où.

### 4.3 Le garder au bon endroit

La séquence copiée contenait une instruction `2E 47 00 …` qui place le mecha à une
**position fixe** (0, 0, −1) : il n'apparaissait qu'une fois, puis plus jamais au bon endroit.
Je l'ai **retirée** de la copie, et le mod place lui-même le mecha **un pas derrière
Altina** tant qu'il est caché.

J'ai mesuré en jeu (enregistrement de la marche d'Altina) : l'angle `rotation.y` (radians) donne
la direction d'avance `(sin y, 0, cos y)`. La formule « derrière » était donc juste.

### 4.4 Les régressions

Dans une version, j'ai voulu tout faire dans le script d'Altina : apparition, coup du mecha
(`AniBtlAttack_Sub`) en **synchrone**, attente, masquage. Résultat :

- le mecha ne disparaissait plus ;
- son bras s'arrêtait au milieu du coup ;
- Altina **courait sur place**.

Une fonction de script longue et bloquante sur le terrain casse la logique de déplacement.
**Solution :** script d'Altina court, mecha **piloté en parallèle par le mod**
(`TickMecha`) :

- quand une attaque d'Altina commence, le mod replace le mecha et lance son `AniBtlAttack`
  dans son propre emplacement ;
- il est masqué 1,1 s plus tard (drapeaux `0x80 | 0x20`), ou dès qu'Altina s'éloigne une fois
  l'attaque finie (voir 4.6).

### 4.5 L'orientation

Le mecha était parfois de travers, et surtout **ne se réorientait pas** selon le regard
d'Altina. Deux causes :

1. **Le mauvais champ.** L'orientation avec laquelle le modèle est dessiné est en
   **`+0xD0C`** (et `+0xD2C`), pas seulement `+0xEC`. Je ne l'ai compris qu'en lisant
   **`0x540220`**, la vraie attaque « avec acteur attaché » du moteur (celle de `28 1A`), qui
   écrit les trois champs.
2. **Le mauvais moment.** Altina pivote vers l'ennemi **juste avant** de frapper. Le mecha est
   donc replacé à l'instant même où il apparaît, et tourné vers la cible choisie par le moteur
   (`field+0x615C`) s'il y en a une, comme dans `0x540220`.

### 4.6 Attaques répétées, sprint et paquet déchargé

Trois problèmes sont apparus en jouant, une fois tout le reste en place :

- **Le mecha figé après un changement de personnage.** En passant sur un autre personnage
  puis en revenant sur Altina, le mecha apparaissait mais ne bougeait plus. Le journal montrait
  pourtant son coup lancé : le jeu avait **déchargé son paquet de combat**, et son coup n'avait
  plus de clip à jouer. Le mod ne le préparait qu'une fois par mecha ; il le prépare maintenant
  **chaque fois qu'Altina redevient contrôlée**.
- **Le mecha « plus loin » en spammant l'attaque.** Ma première détection d'une nouvelle
  attaque regardait la fonction courante d'Altina (emplacement 0 `+0x74`), avec un délai de
  0,4 s pour ne pas couper le premier coup. Or une attaque relancée pendant qu'elle tourne
  **reste dans la même fonction**, elle repart simplement du début : rien n'était vu, le mecha
  réapparaissait là où Altina était au coup précédent, sans frapper. La détection suit
  maintenant la **position dans le script** (emplacement 0 `+0x68`, déduite du code des
  gestionnaires d'instructions) pendant l'état d'attaque `0x66` : si elle revient en arrière,
  c'est une relance. Le journal l'a confirmé : un coup du mecha par attaque, sans doublon.
- **Altina qui « court dans le vide ».** Son attaque reprend celle de Clotilde, qui joue le
  clip `FIELD_ATTACK`, qu'Altina n'a pas (même problème que Crow, section 5). Le moteur arrête
  bien le déplacement, mais faute de nouveau clip elle gardait son animation : à l'arrêt ça ne
  se voyait pas, en sprint elle courait sur place. Elle joue maintenant son clip de combat
  `BTL_ATTACK`. Le mecha disparaît aussi dès qu'elle s'éloigne de plus de 2,5 unités une fois
  l'attaque finie, pour ne pas rester sur son chemin.

---

## 5. Étape 3 - Crow, qui n'a rien du tout

Crow (`npc018`) n'a **aucune** fonction `AniFieldAttack`, ni clip `FIELD_ATTACK`.

- **Pas de fonction.** Le jeu cherche les fonctions **par nom, linéairement**. Une fonction de
  test inutilisée, `AniBtl_AttackTest`, est **renommée en place** en `AniFieldAttack` (même
  longueur de nom ou plus courte), puis redirigée vers un nouveau corps.
- **Pas d'animation, essai 1.** Reprendre le `33 03 FE FF …` de son attaque de combat :
  effet visible, mais pas d'animation.
- **Pas d'animation, essai 2.** Utiliser la forme `"6" "2"` des autres personnages : toujours
  rien.
- **Vraie cause.** Le clip est joué par **`22 FE FF "FIELD_ATTACK"`**, pas par `33 03`. Crow
  n'a pas de clip `FIELD_ATTACK`, mais il a `BTL_ATTACK` dans son paquet de combat. Je
  remplace le nom du clip : **l'animation apparaît.**
- `Ani_BT1_Load` = le bloc « combat » de son `Init` (arme `C_EQU528`, paquet BT1, effets).

**McBurn et Duvalie** (`npc071`, `npc073`, voir [PERSONNAGES-ENNEMIS.md](PERSONNAGES-ENNEMIS.md))
sont dans la même situation que Crow et ont le même traitement (`PatchBattleAttack` dans
`src/fieldattack.cpp`) : leur attaque de combat jouée sur le terrain, à la place d'une fonction de
test inutilisée. Une différence : leur attaque joue des effets que leur `Init` ne charge qu'en
combat, donc les chargements d'effets `27 0A FE FF` de leur `Init` sont placés en tête du corps ;
sans eux, le coup n'avait aucun effet visuel.

---

## 6. Étape 4 - Le coup qui ne touche rien

À ce stade, les animations d'Altina et de Crow étaient bonnes, mais en jeu, le constat était simple :
**« c'est comme si je frappais dans le vide »**. Pas d'étourdissement, donc pas d'avantage en
combat. Clotilde, elle, étourdissait.

### Fausses pistes

1. **`FieldMonsterData`** (index stocké en `+0xA00` par `LoadAniScript`) : sans rapport, Rean
   n'en a pas non plus.
2. **La portée.** `0x556C40` lit une portée par personnage. Hypothèse : Altina et Crow n'ont
   pas d'enregistrement, donc portée 0. J'ai préparé le mod pour leur en cloner un, mais le
   journal a montré qu'ils **en avaient déjà un** (Altina 4,0, Crow 1,5) et que le moteur
   **choisissait bien une cible**. Ce n'était pas ça. (Le clonage reste dans le code comme
   filet de sécurité.)
3. **Les drapeaux `A3`** de son script : ils gèrent le contrôle (`field+0x6153`) et
   l'enchaînement (`+0x6154`), pas l'impact.
4. **L'état `0x66` du joueur** : rien ne le teste côté monstre.

### La mesure qui a tranché

Faute de trouver par la seule lecture du code, j'ai fait un **enregistrement en direct** (lecture de la
mémoire du jeu toutes les 30 ms) pour comparer un coup de Clotilde et un coup d'Altina. Il
relevait l'état et les drapeaux de chaque monstre, plus quelques octets du terrain :

```
 1.74  P19 état 0x66                 ← Clotilde attaque, cible = monstre 2005
 2.78  M2005 état 0x6                ← 1 s plus tard : étourdi
 3.09  M2005 drapeaux 0x40004 → 0x400a6
…
14.06  P22 état 0x66                 ← Altina attaque, cible = monstre 2007
14.12  M2007 état 0x9                ← il réagit, mais jamais d'état 6
```

La cible était la bonne. C'est l'étape d'**après** qui manquait. En cherchant qui peut écrire
l'état 6 sur un monstre, je n'ai trouvé qu'**un seul** endroit : `0x538B00`. Je n'ai trouvé aussi
qu'**une seule** référence à cette fonction, dans le gestionnaire de `27 0C` : le rappel de
collision de l'**effet** (section 2.3).

### Pourquoi leurs effets ne touchent pas

Leurs effets d'attaque (`atk044`, `atk014`) ne passent pas le test de collision de
`0x538B00`. La cause exacte n'est **pas élucidée** : l'effet de Rean (`atk000`) vient lui
aussi du combat et fonctionne sur le terrain. Ce sont donc des propriétés internes de chaque
fichier `.eff`, que le mod ne modifie pas (règle : ne pas toucher aux fichiers du jeu).

### Pourquoi ne pas appeler `0x538B00` avec un faux effet

C'était tentant : elle fait tout (issue, effets, son, récompenses). Mais elle lit beaucoup de
champs de l'effet (positions précédentes `+0x21C…`, objets du décor `field+0xA98`) et fait des
**appels virtuels** sur lui. Un faux objet aurait très probablement planté le jeu.
**J'ai donc décidé de reproduire sa logique.**

---

## 7. Étape 5 - Reproduire la décision du moteur

Ma première version : étourdir systématiquement la cible 0,45 s après le début du coup.
Ça « marchait », mais en jouant j'ai remarqué que le vrai jeu est plus subtil :

> « parfois le fait de le taper ne le met pas stun car l'écart de niveau est trop faible.
> A l'inverse parfois un coup ou deux coups suffisent à tuer le monstre. »

J'ai donc relu la logique de `0x538B00` et je l'ai reproduite dans `game::HitFieldMonster` :

```
faible  = 0x500630(monstre, joueur, 0)  ; écart de niveau ≥ 10 (≥ 5 avec un certain équipement)
spécial = 0x5005F0(monstre)
boss    = FieldMonsterData du monstre de type 2

si faible et pas spécial et pas boss :
    si déjà étourdi (et pas le drapeau 0x20000000) → VAINCU
        (0x6079E0(m, 0xA2), 0x504220(m, 0xFF, 0), 0x54D780(field, joueur, m) = récompenses)
    sinon → état 6, 3,0 s
sinon, si le monstre n'est ni en 6 ni en 8 :
    état 7 (simple coup), durée = enregistrement de portée
    si pas spécial et pas boss :
        coup dans le dos → état 8, 1,5 s
        sinon chance : sous-enregistrement (portée + 0x10 + 12 × étape d'enchaînement)
              octet +8 = type (1 → état 6, 2 → état 8), octet +9 = pourcentage
```

Application exactement comme le moteur : `[m+0x99A] = état`, `0x501590(état, 1)`,
`[m+0x9A8] = durée`.

Côté mod (`core.cpp`) : au passage du personnage à l'état `0x66`, je mémorise la cible
`field+0x615C`. Le coup est appliqué **0,45 s** plus tard si le monstre est toujours sur la
carte (pointeur revalidé via la liste d'acteurs), éveillé et à portée (portée + rayon du
monstre + 1). Seulement pour Altina et Crow : Clotilde garde le mécanisme natif.

### Difficultés

- **Les filtres du moteur.** `0x538B00` ignore les monstres dont les drapeaux contiennent
  `0xA3`. Or un monstre étourdi reçoit `0xA2` environ 0,3 s après. Chez Clotilde, le « second
  impact qui tue » a lieu **avant**, grâce aux images successives de l'effet. Avec un coup
  unique, ce n'est pas possible. Le mod accepte donc un monstre **déjà en état 6** malgré ces
  drapeaux : il faut **deux coups** pour achever un monstre faible, comme l'enchaînement de
  Rean.
- **Le sens « dans le dos ».** Le moteur compare un produit scalaire au cosinus de −π/2
  (≈ 0). J'ai dû identifier `0x81619C` comme `cos` (`_libm_sse2_cos_precise`) et non
  `sin`. Le sens exact du vecteur comparé reste une **déduction** (voir section 9).

---

## 8. Étape 6 - Le « ressenti » : effets, secousse, son

Même avec la bonne issue, ça faisait encore « faux ». Le moteur ajoute en
effet plusieurs retours au moment de l'impact, tous reproduits avec **ses propres
fonctions** :

| Retour | Appel | Détail |
|---|---|---|
| Étincelle d'impact | `0x5283E0` (13 arguments, `ret 0x34`) sur le gestionnaire `0x533600()` | effet global `game+0x1057B8`, échelle 0,3, sur le flanc du monstre côté attaquant (rayon × 0,5, hauteur × 0,5), décalage aléatoire ±0,1 |
| Effet d'étourdi | idem | effet global `game+0x1057C8` (états 6 et 8) |
| Effet « vaincu » | idem | effet global `game+0x1057BC`, échelle 1, sur le nœud du modèle (`[m+0x96C]+0x40`), argument 12 = `0x100` |
| Secousse de caméra | `0x4DB220` sur `0x5335F0()` (5 flottants, `ret 0x14`, le 4ᵉ inutilisé) | (0,05 ; 0,05 ; 0,05 ; 0,1 s) pour un coup, (0,1 ; 0,2 ; 0,1 ; 0,2 s) pour étourdi/vaincu |
| Vibration | `0x5828C0(type, 0)` sur l'objet jeu | 1 = coup, 3 = étourdi |
| Son | `0x57C9D0` (PlaySE, 10 arguments, `ret 0x28`) | `0x36CB` |

Pour reconstituer ces appels, j'ai dû **recompter les `push`** à la main pour retrouver l'ordre
des arguments et les variables locales (`[esp+0x88]` = `game[0x1057B8]`, etc.). Les décalages
de pile changent à chaque `push`, donc j'ai recalculé chaque argument depuis la valeur de
`esp` au début de la séquence.

---

## 9. Ce qui reste approximatif

- **Le choix de l'élément** (`0x51CC30` sur `monstre+0x3B4`, comparaison avec les octets de
  l'enregistrement du joueur) n'est pas reproduit. Je garde la valeur par défaut (5), qui
  correspond au cas courant.
- **Le sens « dans le dos »** (état 8) est déduit, pas mesuré. Si des monstres s'étourdissent
  quand on les frappe **de face**, il suffit d'inverser la condition dans `HitFieldMonster`.
- **Le délai de 0,45 s** est réglé à l'œil sur le coup du mecha et l'animation de Crow. Le
  moteur, lui, frappe quand l'effet recouvre le monstre.
- **Un seul impact par attaque** (au lieu de plusieurs images de collision) : un monstre faible
  demande deux coups au lieu d'un parfois.
- **La cause exacte** du refus de collision des effets d'Altina et de Crow n'est pas connue.
- La position exacte de l'étincelle (le moteur ajoute un ajustement vertical) est
  simplifiée.

---

## 10. Méthodes et outils qui ont servi

- **Désassemblage complet** de l'exécutable (capstone) sauvegardé une fois, puis interrogé par
  scripts Python :
  - références croisées aux chaînes (`"AniFieldAttack"`, `"AniDamage"`…) ;
  - recherche de tous les écrivains d'un champ (`+0x998`, `+0x99A`, `+0x6153`, `+0x615C`) ;
  - tables de saut des `switch` ;
  - table des gestionnaires d'instructions de script, reconstituée depuis la fonction qui la
    remplit (`0x10F78A8 + 8 × opcode`).
- **Décompilateur communautaire** [SenScriptsDecompiler](https://github.com/TwnKey/SenScriptsDecompiler)
  pour la forme des instructions de script (CS1, très proche).
- **Lecture de la mémoire en direct** (scripts Python, lecture seule) : direction de marche
  d'Altina, et surtout l'enregistrement comparatif Clotilde / Altina qui a débloqué la
  section 6.
- **Journal du mod** (`CS2FreeParty.log`) :
  - « portée du personnage » ;
  - « cible de chaque attaque » ;
  - « issue du coup ».

  Plus, en option (`GameDebugLog=1`), le journal interne du jeu. Il est utile mais **coûteux** :
  il a provoqué du lag, donc il est coupé par défaut.
- **Une itération par test en jeu**, avec un protocole fixe à chaque message :
  - mod à mettre à jour ou non (installé puis vérifié par md5) ;
  - jeu à fermer, lancer ou garder ouvert ;
  - action précise à faire.

---

## 11. Leçons

1. **Chercher qui écrit la donnée qui change**, pas qui lit l'entrée. J'ai longtemps suivi le
   chemin « bouton → attaque » (`0x548970` → `0x556C40`), qui ne frappe pas. C'est en
   cherchant « qui met un monstre à l'état 6 » que j'ai trouvé `0x538B00`.
2. **Mesurer avant de supposer.** L'hypothèse de la portée nulle était élégante et fausse. Une
   ligne de journal l'a réfutée en une minute.
3. **Comparer un cas qui marche et un cas qui ne marche pas**, en direct, montre exactement où
   les deux divergent.
4. **Ne pas réécrire de longues fonctions de script bloquantes** pour le terrain : tout ce qui
   dure doit être piloté en parallèle par le mod.
5. **Imiter le moteur à l'identique** (mêmes fonctions, mêmes constantes, même ordre) plutôt
   qu'« à peu près » : c'est ce qui a supprimé l'impression de « faux ».
6. **Quand le moteur a déjà la fonction** (`0x540220` pour un acteur attaché), la lire en
   entier, même si on ne l'appelle pas : elle a donné le bon champ d'orientation et le bon
   comportement face à la cible.

---

## 12. Table des adresses

| Adresse | Rôle |
|---|---|
| `0x548970` | mise à jour du terrain ; déclenche l'attaque (`field+0x6157`) |
| `0x556C40` | lance `AniFieldAttack`, choisit la cible (`field+0x615C`), ne frappe pas |
| `0x540220` | attaque de terrain avec acteur attaché (instruction `28 1A`) : affiche, place et oriente l'acteur, lance son `AniFieldAttack` |
| `0x5ECCE0` | gestionnaire de `28` (sous-instruction `0x1A` → `0x540220`, `0x1F` → distance à la cible) |
| `0x5F24E0` | gestionnaire de `27` (`0x0A` charger un effet, `0x0C` le jouer + rappel de collision) |
| `0x538B00` | **rappel de collision d'un effet** : issue du coup sur les monstres |
| `0x603C50` | gestionnaire de `A3` (drapeaux de terrain `0x6153`, `0x6154`, `0x61B8`, `0x6158`) |
| `0x501590` | changer l'état d'un acteur (`état`, `forcer`), `ret 8` |
| `0x501760` | `PlayAniFunction` (emplacement, nom, …), `ret 0x24` |
| `0x5009A0` | `LoadAniScript` |
| `0x500630` | test « monstre bien plus faible » (écart de niveau) |
| `0x5005F0` | test « monstre spécial » |
| `0x51CCA0` | recherche dans la table de portée par personnage |
| `0x54E4B0` | sous-enregistrement « chance d'étourdir » (`+0x10 + 12 × étape`) |
| `0x4F6D30` | état 7 du monstre : joue `AniDamage` |
| `0x6079E0`, `0x504220`, `0x54D780` | monstre vaincu : drapeaux, disparition, récompenses |
| `0x5283E0` / `0x533600` | jouer un effet / gestionnaire d'effets |
| `0x4DB220` / `0x5335F0` | secousse / caméra |
| `0x5828C0` | vibration de la manette |
| `0x57C9D0` | jouer un son (`PlaySE`) |
| `game+0x108318` | table de portée (enregistrements de `0x28` octets) |
| `game+0x1057B8 / BC / C8` | effets globaux : étincelle / vaincu / étourdi |
| acteur `+0x998 / +0x99A / +0x9A8` | état / état en attente / durée |
| acteur `+0xD0C`, `+0xD2C` | orientation dessinée (en plus de `+0xEC`) |
| acteur `+0x984` | acteur attaché (mecha d'Altina = 71) |
| `field+0x615C` | cible de l'attaque de terrain |
