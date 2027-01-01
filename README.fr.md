[English](README.md) · **Français**

# ATARI Star Wars Arcade — Recomp Edition

[![Voir la bande-annonce sur YouTube](docs/vr/trailer.jpg)](https://youtu.be/oH2hwTSsn6s)

**[▶ Voir la bande-annonce sur YouTube (4K, 1 min 47)](https://youtu.be/oH2hwTSsn6s)**

**Star Wars (1983)** et **The Empire Strikes Back (L'Empire contre-attaque, 1985)**,
les classiques vectoriels d'Atari, **recompilés pour les PC d'aujourd'hui** : un vrai
champ de vision 16:9 (pas une image 4:3 étirée), un menu d'options dessiné en vectoriel
dans le style des jeux, une fluidité de 120 Hz et plus, le tir automatique, toutes les
manettes, et une page de sélection vectorielle. **Depuis la v2.0, les deux jeux se jouent
aussi en réalité virtuelle**, dans la borne cockpit ou au milieu de la bataille.

- **Star Wars (1983)** tourne sur le [portage en C](c_src/README.md) de ce dépôt : le programme 6809 d'Atari traduit en C.
- **The Empire Strikes Back (1985)** exécute sa ROM d'origine sur des processeurs 6809 émulés ([`esb_src/`](esb_src/README.md)), derrière le même moteur PC.

> **Aucune ROM n'est fournie.** Vous devez avoir vos propres ROM MAME et les placer
> vous-même dans le dossier `roms` (voir [Installer vos ROM](#installer-vos-rom)).

Les menus du programme et les documents techniques sont en anglais.

## Nouveautés

- **v2.0** — **réalité virtuelle** pour les deux jeux : assis dans la borne cockpit de 1983, dans une salle d'arcade, ou en full VR sans aucun écran. Son binaural, manettes VR, nouveau menu VR. En 2D comme en VR : voix à la vitesse de la vraie borne, et plus de ralentissement dans le niveau des marcheurs de L'Empire. Voir [Réalité virtuelle](#réalité-virtuelle).
- **v1.15** — réglages d'affichage communs aux deux jeux. La croix directionnelle marche dans le menu d'options.
- **v1.14** — le menu d'options (F1) s'utilise à la **souris** et avec une **manette ou un yoke**. Corrigé : HOT SPOTS, CURVE et REFLECTION sont enregistrés.
- **v1.13** — aspect d'un écran vectoriel, trois nouvelles lignes désactivées au départ : **HOT SPOTS**, **CURVE**, **REFLECTION**. Traînée **PHOSPHOR** lissée.
- **v1.12** — page **CONTROLS** (F1) pour choisir les boutons dans le jeu. **F1 met le jeu en pause**, F1 de nouveau pour reprendre.
- **v1.11** — halo corrigé sur les traits rouges et bleus.
- **v1.10** — halo lumineux dans les deux jeux, ligne **GLOW** du menu d'options.
- **v1.0 à v1.9** — voir la page [Releases](../../releases), en anglais et en français.

## Réalité virtuelle

| Star Wars, full VR | L'Empire contre-attaque, full VR |
|---|---|
| ![Star Wars in full VR: towers](docs/vr/star-wars-full-vr.gif) | ![Empire in full VR: a walker](docs/vr/empire-full-vr.gif) |
| ![Star Wars in full VR: the trench](docs/vr/star-wars-trench.gif) | ![The selection page](docs/vr/menu.gif) |

| Star Wars, dans la borne | L'Empire contre-attaque, dans la borne |
|---|---|
| ![Star Wars in the cabinet](docs/vr/star-wars-cabinet.gif) | ![Empire in the cabinet](docs/vr/empire-cabinet.gif) |

**Penchez-vous hors de la borne pour voir ses décors extérieurs**

![Penchez-vous hors de la borne pour voir ses décors extérieurs](docs/vr/cabinet-outside.gif)

Les deux jeux se jouent maintenant dans un casque VR, de deux façons : assis dans la borne d'arcade, ou sans borne, au milieu de la bataille. Les versions 2D classiques restent là, avec deux corrections.

**Ce que ça apporte.** En 1983, on s'asseyait dans une cabine pour piloter un X-wing. Sur un écran de PC, il manquait la cabine, la distance des vaisseaux et le son tout autour. La VR rend les trois : on retrouve la borne telle qu'elle était, ou on passe de l'autre côté de l'écran.

**Ma règle : ne pas toucher au jeu d'origine.** Sa vitesse et ses règles restent celles d'Atari. La VR ne change que la façon de le montrer, de l'entendre et de le commander. Il y a une seule exception, le niveau des marcheurs de L'Empire, expliquée plus bas.

### Deux façons de jouer en VR

- **Full VR.** Pas d'écran ni de borne : les vaisseaux, les étoiles et les tirs sont à leur distance autour de vous. *Pourquoi c'est possible :* le jeu de 1983 calculait déjà la distance de chaque objet pour le dessiner. Je récupère ce calcul, je n'invente pas un relief.
- **Dans la borne.** Vous êtes assis dans la borne cockpit, avec le jeu à plat sur son écran. *Pourquoi à plat :* c'est ainsi qu'on y jouait en salle.

### L'image : ce que j'ai choisi, et pourquoi

- **Le viseur s'adapte à la distance.** Il se place à la profondeur de ce que vous visez : un TIE, un mur ou le sol de la tranchée. S'il n'y a rien dessous, il repart au loin. *Pourquoi :* s'il restait à une distance fixe, les yeux devraient choisir entre le viseur et la cible, et verraient l'un des deux en double. Le passage dure environ 60 millièmes de seconde : plus lent, il traînait derrière la cible.
- **Les lasers finissent sur le viseur.** Ils partent des canons et rejoignent le point visé en ligne droite. *Pourquoi :* sans cela, ils semblaient pliés ou dédoublés à mi-chemin.
- **Un relief mesuré, pas spectaculaire.** *Pourquoi :* j'ai essayé plus fort, et cela me faisait mal aux yeux. J'ai repris le réglage confortable.
- **Une image fluide, à la vitesse d'origine.** Le jeu ne recalcule son monde que 10 à 20 fois par seconde. J'ajoute les images intermédiaires. Le mouvement n'occupe que 60 % du temps entre deux calculs. *Pourquoi 60 % :* étalé sur tout l'intervalle, le jeu paraissait plus lent que l'original, alors que sa vitesse était la même. Le prix à payer est un léger retard de l'image, d'environ 60 millièmes de seconde.
- **Les traits sont suivis un par un d'une image à l'autre.** *Pourquoi :* quand un vaisseau tournait, ses traits s'échangeaient entre eux et il semblait se déformer.
- **La tranchée est dessinée un peu plus grande en full VR.** *Pourquoi :* ses murs passaient trop près des yeux et le viseur se retrouvait derrière eux.
- **Le score et les boucliers restent au premier plan, les étoiles tout au fond.** *Pourquoi :* on lit les informations sans chercher, et l'espace garde sa profondeur.
- **Le logo et le texte d'introduction fuient vers l'horizon,** comme au cinéma.
- **Des traits plus fins,** d'environ 40 % par rapport à mes premiers essais. *Pourquoi :* épais, ils cachaient les détails des vaisseaux. Les étoiles gardent leur taille, sinon elles disparaissaient.
- **Votre vaisseau reste devant les ennemis,** et l'Executor est loin derrière le texte. *Pourquoi :* sur un écran plat, tout est au même niveau ; en relief, un objet lointain affiché devant saute aux yeux.
- **Pas de traînée lumineuse en VR.** *Pourquoi :* elle est belle sur un écran, mais dans un casque elle peut faire voir double. Les réglages de la VR sont donc séparés de ceux de la 2D.

### Le son

Les deux modes VR n'ont pas le même son, parce qu'on n'y est pas assis au même endroit. Les bruitages, la musique et les voix restent ceux des jeux d'origine.

**Dans la borne : le son d'une vraie borne**

- **Deux enceintes derrière la tête, les graves sous le siège.** *Pourquoi :* c'est la disposition décrite dans le manuel d'Atari. Tout sort donc des enceintes, comme en salle, et non de l'écran.
- **Le circuit de la vraie carte son.** Jed Margolin, l'ingénieur d'Atari, y avait mis un « faux stéréo » : le son passe dans un circuit qui le retarde de 13,5 millièmes de seconde, puis il est ajouté à gauche et retranché à droite. La musique est aussi un peu plus basse que les bruitages, comme sur la carte d'origine. *Pourquoi :* c'est ce qui élargissait le son dans la cabine.
- **Une très légère résonance.** Le son rebondit un peu sur les parois, le toit et le sol. *Pourquoi :* on doit sentir qu'on est dans une cabine fermée, sans que cela gêne le jeu.
- **Des aigus relevés.** *Pourquoi :* sans cela, la cabine étouffait le son.
- **Environ 5 décibels de graves en plus.** *Pourquoi :* il m'en manquait pour l'immersion pendant mes essais.
- **L'ambiance de la salle d'arcade autour de vous.** Elle arrive étouffée par les deux côtés ouverts et un peu de derrière, environ 25 décibels sous le jeu. *Pourquoi si bas :* c'est un habillage, le son du jeu passe toujours en premier. Son volume se règle (`arcade_volume`), jusqu'à la couper.

**En full VR : un son binaural, tout autour de vous**

- **Chaque bruitage vient de ce qui le produit.** Un tir ennemi, une explosion ou un vaisseau qui passe s'entend là où il se trouve, et le son le suit quand il bouge. Vos canons tirent à gauche puis à droite, devant vous. *Pourquoi devant :* trop sur les côtés, les tirs semblaient partir de vos oreilles. La musique vous entoure, les voix sont au centre, comme dans un casque de pilote. *Pourquoi :* placés au centre ou des deux côtés à la fois, les sons n'avaient aucune direction.
- **Pas de faux stéréo ici.** *Pourquoi :* il brouille exprès la direction des sons, le contraire de ce qu'on cherche en full VR.
- **Les sons restent en place quand vous tournez la tête.** *Pourquoi :* un tir venu de la gauche doit rester à gauche, même si vous regardez ailleurs.
- **De vraies mesures d'oreilles :** un son venu de la droite arrive un peu plus tôt et plus fort à l'oreille droite, et un son venu de derrière est plus sourd. Les mesures viennent du mannequin KEMAR (Bill Gardner et Keith Martin, MIT Media Lab, 1994).
- **Environ 6 décibels de graves en plus,** pour la même raison que dans la borne.
- **Pas d'ambiance de salle.** *Pourquoi :* on n'est plus dans une salle d'arcade.
- *Les limites :* les mesures sont celles d'un mannequin, l'effet varie donc d'une personne à l'autre. Il faut un casque audio, ou les écouteurs du casque VR.

**Dans le menu VR**

- **L'ouverture de Star Wars ou la marche impériale,** selon le jeu choisi. Elles sont jouées par les puces sonores des bornes d'origine. *Pourquoi :* le menu jouait d'abord la Cantina, et c'est le grand thème qu'on attend en entrant.
- **Un volume plus bas** que dans mes premiers essais, où je la trouvais trop forte.

**Dans tous les modes, 2D comprise :** les voix vont 5 % plus vite et sont un peu plus aiguës. *Pourquoi :* la borne fait tourner sa puce vocale plus vite que la normale, et mes voix étaient trop lentes. Le reste du son 2D n'a pas changé.

### La borne et la salle

![La borne cockpit, modélisée sous Blender, qui tourne sur elle-même](docs/vr/cabinet-turntable.gif)

*La borne cockpit, modélisée sous Blender.*

- **Une borne refaite sous Blender d'après l'originale :** je l'ai modélisée en 3D à partir de plans de découpe, du manuel d'Atari et de photos de vraies bornes.
- **Elle est 30 % plus grande que la vraie.** *Pourquoi :* à taille réelle, je m'y sentais trop à l'étroit dans le casque. L'image du jeu garde la même taille à l'œil.
- **La manette bouge avec votre visée :** elle tourne à gauche et à droite, et les poignées basculent.
- **L'écran se reflète dans l'habitacle,** avec une limite. *Pourquoi :* un éclair blanc ne doit pas éblouir.
- **Une salle d'arcade des années 80 autour de vous :** 24 bornes, chacune avec son jeu inventé qui tourne à l'écran, quelques joueurs de dos, une lumière qui bouge sur la moquette. *Pourquoi si sombre :* elle donne de la vie sans distraire du jeu.

### Les commandes en VR

- **Viser :** pointez la manette vers l'image, à droite ou à gauche au choix. *Pourquoi :* j'avais d'abord imité les poignées de la borne, à deux mains. C'était trop compliqué ; pointer est plus précis.
- **Recentrer :** le bouton de côté de la main qui vise. *Pourquoi :* pour jouer les mains posées sur les genoux.
- **Tirer :** les gâchettes. **Crédit :** clic sur un joystick. **Quitter la VR :** bouton Y.
- **Câble de remorquage de L'Empire :** bouton X de la manette gauche, ou A ou B à droite. *Pourquoi pas les gâchettes :* les câbles sont comptés, et le tir automatique les viderait d'un coup.
- **Partie gratuite d'office en VR.** *Pourquoi :* casque sur la tête, on n'a pas de pièce sous la main.
- **Manettes VR, gamepad ou souris :** la dernière commande utilisée prend la visée. Rien à régler.

### L'Empire contre-attaque : le niveau des marcheurs

- **Plus de ralentissement.** *Pourquoi :* quand plusieurs marcheurs étaient à l'écran, la borne de 1985 n'arrivait plus à suivre et le jeu tournait deux fois moins vite. Dans un casque, cela donnait des à-coups.
- **Le niveau garde une durée normale :** 20 à 25 secondes si vous survivez, contre 17 à 41 sur la borne selon la partie. *Pourquoi le préciser :* sans ralentissement, il passait en moins de 10 secondes.
- **Le revers :** les passages chargés sont un peu plus difficiles que sur la borne. Cette correction vaut aussi en 2D.

### Le menu

- **VR MODE** ouvre le choix du jeu, puis le choix du mode.
- **Un seul clic pour jouer :** le programme démarre Virtual Desktop s'il le faut, attend le casque et lance la partie tout seul.
- **Retour :** le bouton Back ou Échap. Dans une partie en VR, Y ramène au menu.
- **UPDATE installe aussi les fichiers de la VR.** Depuis une version 1.x, il faut deux clics : le premier met le programme à jour, puis VR MODE télécharge le reste.

### À savoir

- Je l'ai conçu et essayé avec un Meta Quest 3 et Virtual Desktop. Je n'ai pas essayé d'autres casques.
- Je n'ai pas encore fait l'écran en relief dans la borne.
- Aucune ROM n'est fournie.
- Ambiance de salle : « Arcade 1983 » d'Andy Hofle, usage non commercial.

## Téléchargement

Un paquet prêt à jouer est sur la page [Releases](../../releases) : **un seul programme,
`AtariStarWarsArcadeRE.exe`**, les fichiers de la VR, un dossier `roms` vide et **aucune ROM**.
Décompressez-le où vous voulez, mettez vos ROM dans `roms`, lancez `AtariStarWarsArcadeRE.exe`.

La page de sélection a un bouton **GITHUB PAGE** et un bouton **UPDATE** : il cherche la
dernière version ici et, s'il y en a une plus récente, remplace le programme et les fichiers
de la VR, puis redémarre (vos ROM, réglages et scores sont conservés).

**Configuration :** Windows 10 ou 11 (64 bits), une carte graphique avec OpenGL 3.3. Rien à
installer. La VR demande un casque avec OpenXR ; elle a été faite avec un Meta Quest 3 et
Virtual Desktop. Le programme n'est pas signé : Windows SmartScreen ou un antivirus peut
demander une confirmation au premier lancement.

![Page de sélection](docs/vr/menu.gif)

| Star Wars, 2D | L'Empire contre-attaque, 2D |
|---|---|
| ![Star Wars en 2D](docs/vr/star-wars-2d.gif) | ![L'Empire en 2D](docs/vr/empire-2d.gif) |

## Fonctions

| | |
|---|---|
| **Vrai 16:9** | Le champ de vision des jeux est élargi : objets, étoiles et lasers utilisent toute la largeur, et les canons sont aux bords de l'image. La ligne **SCREEN** passe du 16:9 au 4:3 d'origine, en direct. |
| **Menu d'options vectoriel** | Touche **F1** (affiché aussi au lancement), dessiné avec le faisceau du jeu. |
| **Préréglages** | `ARCADE 1983` / `ARCADE 1985` (la borne : 4:3 et cadence d'origine, sans traînée, halo ni tir automatique) et `MODERN PC` (16:9, 120 Hz et plus, courte traînée, halo, tir automatique). Tout changement affiche `CUSTOM`. |
| **Fluidité** | `DISPLAY 120HZ+` redessine à la fréquence de l'écran ; la vitesse du jeu ne change pas. |
| **Halo** | Un halo doux autour des traits, comme sur un écran vectoriel. Ligne **GLOW**, de OFF à 10 (4 par défaut). |
| **Tir automatique** | Gardez la gâchette appuyée ; de 1 à 30 tirs par seconde. |
| **Commandes** | Souris, clavier, manettes et yokes (GRS Star Wars Flight Yoke compris). Les boutons se choisissent dans le jeu (**F1 → CONTROLS**). |
| **Page de sélection** | Les deux logos dessinés en vectoriel, avec le thème d'attente de Star Wars. Les jeux produisent eux-mêmes les logos et la musique au premier lancement : la page ne contient aucune donnée des ROM. |
| **Plein écran** | Sans bordure, dès le lancement (**Alt+Entrée** pour changer). |
| **Son propre** | Flux XAudio2 corrigé, sans craquement. |

## Réglages d'affichage (F1)

**F1** ouvre le menu et met le jeu en pause.

**Un seul réglage pour les deux jeux.** Les réglages d'affichage sont communs : ce que vous changez dans Star Wars s'applique aussi à L'Empire contre-attaque, et inversement. Ceux de la VR sont à part.

![Menu d'options de la version 2.0](docs/widescreen/options-menu.png)

| Ligne | Effet | Valeurs |
|---|---|---|
| **PRESET** | `ARCADE` donne l'aspect de la borne, `MODERN PC` les réglages conseillés sur PC. | ARCADE · MODERN PC |
| **FULLSCREEN** | Plein écran sans bordure (aussi **Alt+Entrée**). | ON · OFF |
| **SCREEN** | Champ de vision élargi, ou image d'origine. | 16:9 · 4:3 |
| **VSYNC** | Synchronise avec l'écran, pour éviter les déchirures. | ON · OFF |
| **SMOOTHNESS** | Redessine à la fréquence de l'écran ; la vitesse du jeu ne change pas. | ORIGINAL · DISPLAY 120HZ+ |
| **PHOSPHOR** | Traînée des objets en mouvement ; 6 à 12 ms pour commencer. | 0 ms (coupé) et plus |
| **GLOW** | Halo doux autour des traits. | OFF à 10 |
| **HOT SPOTS** | Bouts et angles des traits plus brillants. | OFF à 10 |
| **CURVE** | Face bombée du tube. Les menus restent plats. | OFF à 10 |
| **REFLECTION** | Lumière renvoyée par la vitre, dans les coins. | OFF à 10 |
| **LINE WIDTH** | Épaisseur des traits. | nombre |
| **BRIGHTNESS** | Luminosité des traits. | nombre |

**HOT SPOTS**, **CURVE** et **REFLECTION** sont désactivés au départ : essayez 5 pour commencer.

## Installer vos ROM

Utilisez vos propres ROM **MAME**, obtenues légalement, en fichiers zip. Les puces sont
reconnues par leur CRC, comme dans MAME : des jeux de ROM plus anciens, aux noms différents,
marchent aussi. Vos zips ne sont jamais modifiés.

| Jeu | Nom MAME | Où le mettre |
|---|---|---|
| Star Wars | `starwars` (révision 2, ou révision 1 `starwars1`) | `roms/starwars.zip` |
| L'Empire contre-attaque | `esb` | `roms/esb.zip` |

S'il manque quelque chose, le jeu dit quel fichier il attendait, et où.

## Contenu du dossier

```
AtariStarWarsArcadeRE.exe        <- à lancer : la page de sélection
openxr_loader.dll                <- ces quatre fichiers : pour la VR seulement
cabine.bin                       <- la borne et la salle d'arcade
ecrans.bin                       <- les écrans des autres bornes
salle.wav                        <- le son de la salle
roms/
    starwars.zip                 <- votre ROM
    esb.zip                      <- votre ROM
```

Créés à côté du programme quand vous jouez : `starwars.ini` / `esb.ini` / `selection.ini`
(réglages ; ceux de la VR sont dans `starwars_vr.ini` / `esb_vr.ini`), `starwars.nv` / `esb.nv`
(scores), `logos/` (logos et musiques). `AtariStarWarsArcadeRE.exe --game starwars` ou
`--game esb` lance directement un jeu.

## Commandes (2D)

| Action | Souris | Clavier | Manette (numéro de bouton Windows) |
|---|---|---|---|
| Viser | déplacer | flèches | stick |
| Tirer | bouton gauche · Star Wars : le droit aussi | Ctrl gauche, Alt | 1, 2 |
| Boutons du pouce — Star Wars : tir · **L'Empire : câble de remorquage** | L'Empire : boutons droit et du milieu | Espace, Maj | 3, 4 |
| Mettre une pièce | — | 5 | 7 |
| Menu d'options (met en pause) | — | F1 | — |
| Quitter | — | Échap | — |

Le tir automatique ne s'applique jamais au câble de remorquage : un bouton gardé appuyé ne
vide pas les quatre câbles.

**Changer les boutons :** **F1 → CONTROLS**, choisissez une action, appuyez sur Entrée, puis
sur le bouton. Pour ignorer un périphérique pris à tort pour une manette, mettez son nom dans
`ignore=`, section `[joystick]` de `starwars.ini` / `esb.ini`.

## Compilation et détails techniques

Visual Studio 2022 (les Build Tools suffisent), x64 : `cmd /c trilogy_src\build_trilogy.bat`.
Les quatre fichiers de la VR ne sont pas dans le dépôt : prenez-les dans le zip de la version.
Les détails sont dans la [page en anglais](README.md#building), ainsi que les changements du
16:9 pour [Star Wars](docs/widescreen/PATCHES-16-9.md) et pour
[L'Empire contre-attaque](docs/widescreen/PATCHES-ESB-16-9.md).

## Crédits et licence

- Désassemblage, portage en C, émulateur jumeau et moteur PC : **Tim Cottrill**, l'auteur du projet d'origine (voir [README-upstream.md](README-upstream.md)).
- Puce Slapstic 137412-101 et cycles morts du 6809 : d'après **MAME** (BSD-3-Clause ; Aaron Giles, Nathan Woods et l'équipe MAME).
- Ambiance de salle : « Arcade Ambience 1983 », Andy Hofle (arcade.hofle.com), gratuit pour un usage non commercial.
- Oreilles du son binaural : mesures KEMAR, Bill Gardner et Keith Martin, MIT Media Lab, 1994.
- Circuit sonore : d'après le [récit de Jed Margolin](https://www.jmargolin.com/vgens/vgens.htm) sur les générateurs vectoriels d'Atari.
- Joueurs de la salle : d'après les Human Base Meshes de Blender Studio (CC0).
- Chargeur et en-têtes OpenXR : The Khronos Group (Apache-2.0 OR MIT).
- Licences des sources : voir [LICENSE](LICENSE) et les en-têtes SPDX de chaque fichier.

### Visuels de la borne

**Tous les visuels de la borne d'arcade appartiennent à Atari et à Lucasfilm Ltd. :**
décors des flancs, enseigne, panneau de commande, logos, personnages et vaisseaux. Ils
ne sont montrés ici que pour recréer la machine d'origine de 1983. Ils ne sont **pas**
couverts par la licence libre de ce projet, et aucun droit de les réutiliser n'est accordé.

*Star Wars* et *The Empire Strikes Back* sont des marques de Lucasfilm Ltd. Les jeux sont
© Atari / Atari Games. Projet de fan non commercial, sans lien avec Lucasfilm, Disney ou Atari,
ni approuvé par eux. **Aucune donnée des ROM n'est distribuée** : il vous faut vos propres ROM.
