<p align="center"><img src="launcher/res/icone.png" alt="" width="128"></p>
<h1 align="center">OpenZLD-Launcher</h1>
<p align="center">Jouez à <i>Ocarina of Time</i> et <i>Majora's Mask</i> en version native PC, à partir de vos propres ROM Nintendo 64.<br>
<b>Windows · Linux · Steam Deck</b></p>
<p align="center"><a href="https://github.com/nokane57/OpenZLD-Launcher/releases/latest"><b>⬇ Télécharger</b></a> · <a href="#versions-acceptées">Versions acceptées</a> · <a href="#avant--après">Avant / après</a> · <a href="MODS.md">Faire un mod</a></p>

![Le launcher](images/launcher-ocarina.jpg)

> [!IMPORTANT]
> **Aucune ROM n'est fournie, ni aucun lien pour en trouver.** Vous devez posséder les jeux et utiliser vos propres copies.
> Votre ROM reste sur votre PC : elle est lue, jamais modifiée ni envoyée. OpenZLD n'est pas affilié à Nintendo.

## Comment ça marche

1. **Installez le launcher.** Il est léger : il ne contient ni jeu ni moteur.
2. **Sélectionnez votre ROM.** Il reconnaît la version tout seul, par son empreinte SHA-1.
3. **Il installe le reste :** le moteur d'OpenZLD et le compilateur [Zig](https://ziglang.org), vérifiés par leur empreinte avant d'être ouverts.
4. **Il traduit le jeu** en programme pour votre PC, une seule fois (un peu plus d'une minute sur un Ryzen 5 5600).
5. **Jouez.**

Ce n'est pas un émulateur : le code du jeu est traduit en C++, puis compilé pour votre machine.

## Installation

| Système | Fichier | |
|---|---|---|
| **Windows 10 / 11** | `OpenZLD-Launcher-Installation.exe` | installateur : vous choisissez le disque et le dossier, et tout y va (moteur, jeux, packs, sauvegardes) ; sans droits d'administrateur |
| **Windows, portable** | `OpenZLD-Launcher-windows-portable.zip` | **rien à installer** : à décompresser où vous voulez, clé USB comprise ; tout reste dans ce dossier |
| **Steam Deck, Linux** | `OpenZLD-Launcher.flatpak` | voir ci-dessous |
| **Ubuntu 24.04, Debian 13 et plus récents** | `OpenZLD-Launcher-linux-amd64.deb` | `sudo apt install ./OpenZLD-Launcher-linux-amd64.deb` |

**Steam Deck** : en mode Bureau, téléchargez le `.flatpak` et ouvrez-le avec Discover, ou dans Konsole :

```sh
flatpak install --user ./OpenZLD-Launcher.flatpak
```

Dans Steam, « Ajouter un jeu non-Steam » le rend visible en mode Jeu.

**Mises à jour** : sous Windows, le launcher installe tout seul les nouvelles versions, vérifiées puis mises en place à son démarrage suivant ; si l'une ne démarre pas, la précédente
revient. Cela se coupe dans Paramètres, Mises à jour. Jusqu'à la 0.27.0, cette fonction n'existait pas : téléchargez une fois la dernière version, vos jeux et sauvegardes restent en place.
Sous Linux, le launcher vous prévient et vous installez le nouveau paquet.

Windows peut afficher « éditeur inconnu » : le programme n'est pas signé. `SHA256SUMS.txt` permet de vérifier votre téléchargement.

Il faut une connexion Internet au premier lancement, environ 1 Go libre et une carte graphique compatible Direct3D 12 ou Vulkan.

> [!NOTE]
> **Linux est nouveau.** Le launcher et le moteur y sont compilés et le launcher y est ouvert automatiquement à chaque version, mais aucune partie n'y a encore
> été jouée, ni sur Steam Deck. Vos retours sont bienvenus dans les [Issues](https://github.com/nokane57/OpenZLD-Launcher/issues).

## Versions acceptées

Une ROM est reconnue par son contenu, pas par son nom. Une ROM modifiée, traduite ou abîmée est refusée. Les formats `.z64`, `.n64` et `.v64` conviennent.

### Ocarina of Time

| | Version | Langues | Essayée jusqu'à | SHA-1 de la ROM (`.z64`) |
|:-:|---|---|---|---|
| <img src="images/drapeaux/europe.svg" alt="Europe" width="26"> | **Europe 1.0** | <img src="images/drapeaux/royaume-uni.svg" alt="anglais" width="26"> <img src="images/drapeaux/france.svg" alt="français" width="26"> <img src="images/drapeaux/allemagne.svg" alt="allemand" width="26"> | berceuse de Zelda | `328a1f1beba30ce5e178f031662019eb32c5f3b5` |
| <img src="images/drapeaux/europe.svg" alt="Europe" width="26"> | **Europe 1.1 (Rev A)** | <img src="images/drapeaux/royaume-uni.svg" alt="anglais" width="26"> <img src="images/drapeaux/france.svg" alt="français" width="26"> <img src="images/drapeaux/allemagne.svg" alt="allemand" width="26"> | berceuse de Zelda | `cfbb98d392e4a9d39da8285d10cbef3974c2f012` |
| <img src="images/drapeaux/europe.svg" alt="Europe" width="26"> | **Europe GameCube** | <img src="images/drapeaux/royaume-uni.svg" alt="anglais" width="26"> <img src="images/drapeaux/france.svg" alt="français" width="26"> <img src="images/drapeaux/allemagne.svg" alt="allemand" width="26"> | berceuse de Zelda | `0227d7c0074f2d0ac935631990da8ec5914597b4` |
| <img src="images/drapeaux/usa.svg" alt="États-Unis" width="26"> | **États-Unis 1.2** | <img src="images/drapeaux/royaume-uni.svg" alt="anglais" width="26"> | entrée de l'Arbre Mojo | `41b3bdc48d98c48529219919015a1af22f5057c2` |
| <img src="images/drapeaux/japon.svg" alt="Japon" width="26"> | **Japon 1.0** | <img src="images/drapeaux/japon.svg" alt="Japon" width="26"> | entrée de l'Arbre Mojo | `c892bbda3993e66bd0d56a10ecd30b1ee612210f` |

### Majora's Mask

| | Version | Langues | Essayée jusqu'à | SHA-1 de la ROM (`.z64`) |
|:-:|---|---|---|---|
| <img src="images/drapeaux/europe.svg" alt="Europe" width="26"> | **Europe 1.0** | <img src="images/drapeaux/royaume-uni.svg" alt="anglais" width="26"> <img src="images/drapeaux/france.svg" alt="français" width="26"> <img src="images/drapeaux/allemagne.svg" alt="allemand" width="26"> <img src="images/drapeaux/espagne.svg" alt="espagnol" width="26"> | transformation en Mojo | `c04599cdafee1c84a7af9a71df68f139179ada84` |
| <img src="images/drapeaux/europe.svg" alt="Europe" width="26"> | **Europe 1.1 (Rev A)** | <img src="images/drapeaux/royaume-uni.svg" alt="anglais" width="26"> <img src="images/drapeaux/france.svg" alt="français" width="26"> <img src="images/drapeaux/allemagne.svg" alt="allemand" width="26"> <img src="images/drapeaux/espagne.svg" alt="espagnol" width="26"> | transformation en Mojo | `bb4e4757d10727c7584c59c1f2e5f44196e9c293` |
| <img src="images/drapeaux/europe.svg" alt="Europe" width="26"> | **Europe GameCube** | <img src="images/drapeaux/royaume-uni.svg" alt="anglais" width="26"> <img src="images/drapeaux/france.svg" alt="français" width="26"> <img src="images/drapeaux/allemagne.svg" alt="allemand" width="26"> <img src="images/drapeaux/espagne.svg" alt="espagnol" width="26"> | transformation en Mojo | `a849a65e56d57d4dd98b550524150f898df90a9f` |
| <img src="images/drapeaux/usa.svg" alt="États-Unis" width="26"> | **États-Unis 1.0** | <img src="images/drapeaux/royaume-uni.svg" alt="anglais" width="26"> | transformation en Mojo | `d6133ace5afaa0882cf214cf88daba39e266c078` |
| <img src="images/drapeaux/japon.svg" alt="Japon" width="26"> | **Japon 1.0** | <img src="images/drapeaux/japon.svg" alt="Japon" width="26"> | transformation en Mojo | `5fb2301aacbf85278af30dca3e4194ad48599e36` |

**Essayée jusqu'à** : ce qui a été réellement joué pendant les essais, sous Windows. **Aucun des deux jeux n'a encore été joué jusqu'à la fin** ; au-delà du point
indiqué, rien n'est garanti. Les versions européennes tournent à 50 Hz, les autres à 60 Hz (Majora's Mask GameCube européenne aussi).

### Reconnues, pas encore jouables

| | Jeu | Versions |
|:-:|---|---|
| <img src="images/drapeaux/usa.svg" alt="États-Unis" width="26"> | Ocarina of Time | 1.0, 1.1, GameCube, GameCube Master Quest |
| <img src="images/drapeaux/japon.svg" alt="Japon" width="26"> | Ocarina of Time | 1.1, 1.2, GameCube, GameCube Collector's Edition, GameCube Master Quest |
| <img src="images/drapeaux/europe.svg" alt="Europe" width="26"> | Ocarina of Time | GameCube Master Quest |
| <img src="images/drapeaux/europe.svg" alt="Europe" width="26"> | Majora's Mask | 1.1 de mise au point |

Les versions 3DS, Wii U et Switch ne sont pas prises en charge.

<details><summary>Vérifier l'empreinte de sa ROM à la main</summary>

```powershell
Get-FileHash -Algorithm SHA1 "ma_rom.z64"
```
```sh
sha1sum ma_rom.z64
```
L'empreinte du tableau est celle du format `.z64`. Le launcher convertit les autres en mémoire, sans toucher au fichier.
</details>

## Avant / après

À gauche, le rendu de la console. À droite, OpenZLD avec le rendu « Nouvelle génération » en grand écran. **Mêmes textures, celles du jeu : aucun pack n'est installé.**

**Plaine d'Hyrule** — herbe en volume, nuages, lumière et image large
![Plaine d'Hyrule](images/ocarina-plaine.jpg)

**Lac Hylia** — reflets et vagues sur l'eau
![Lac Hylia](images/ocarina-lac.jpg)

**Village Cocorico** — herbe et ombres
![Village Cocorico](images/ocarina-village.jpg)

**Plaine de Termina** — ciel, soleil et brume
![Plaine de Termina](images/majora-plaine.jpg)

Tout se règle ou se coupe : le rendu d'origine reste disponible.

## Ce que le launcher propose

| | |
|---|---|
| **Image** | rendu d'origine à « Nouvelle génération », échelle de 25 % à la 8K, grand écran, anticrénelage, réglages conseillés pour votre PC |
| **Fluidité** | 30, 60, 100 images par seconde, plus, ou sans limite ; la vitesse du jeu ne change pas |
| **Textures et mods** | posez une archive `.zip` dans le dossier et choisissez-la ; aucun pack n'est fourni ([guide](MODS.md)) |
| **Difficultés** | Facile, Normal, Difficile et Hardcore, choisies en créant une partie ; Normal est le jeu d'origine |
| **Lancer de rayons** | ombres, lumière et reflets de l'eau, au choix, avec une carte graphique capable et Direct3D 12 |
| **Ocarina au micro** | sifflez ou fredonnez un chant que Link a appris, il le joue ; à activer dans Paramètres, Son ; le son n'est ni enregistré ni envoyé |
| **Trophées** | pour les deux jeux, avec un platine |
| **Commandes** | clavier et manettes, tout est modifiable |
| **Ambiance** | une illustration par jeu, ou des images de votre ROM ; police et musiques de chaque jeu, tirées de votre ROM |

<p align="center"><img src="images/launcher-majora.jpg" alt="Majora's Mask" width="49%"> <img src="images/launcher-reglages.jpg" alt="Réglages" width="49%"></p>

| Pendant le jeu | Clavier (AZERTY) | Manette |
|---|---|---|
| Se déplacer | Z Q S D | stick gauche |
| A, B | Espace, Maj gauche | A, X |
| Z, R, L | A, E, Tab | gâchette gauche, gâchette ou bouton droit, bouton gauche |
| Boutons C | flèches | stick droit |
| Start | Entrée | Start |
| Trophées, plein écran | F9, F11 | retour, — |
| Échelle du rendu, images par seconde | F7 / F8, F10 | — |

## Où sont mes fichiers ?

| | |
|---|---|
| Windows, installateur | dans le dossier choisi à l'installation (avant la 0.27.0 : `%LOCALAPPDATA%\OpenZLD`) |
| Windows, portable | à côté du launcher |
| Linux, `.deb` | `~/.local/share/OpenZLD` |
| Linux, Flatpak | `~/.var/app/io.github.nokane57.OpenZLDLauncher/data/OpenZLD` |

Les sauvegardes sont dans `data/saves`. Désinstaller le launcher ne les efface pas.

## Compiler le launcher

CMake 3.24, Ninja, PowerShell 7 et un compilateur C++23 (Visual Studio 2022 ou GCC 13). Sous Linux, ajoutez `libsdl2-dev` et `libdbus-1-dev`.

```sh
pwsh tools/bibliotheques.ps1
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

## Licence

Le code est sous licence [MIT](LICENSE) ; les bibliothèques utilisées ont [les leurs](LICENCES-TIERCES.md). Cette licence ne couvre pas les images de
l'interface (`launcher/res`). Les captures montrent les jeux et appartiennent à leurs
ayants droit. *The Legend of Zelda* et Nintendo 64 sont des marques de Nintendo, qui n'a ni approuvé ni soutenu ce projet.
