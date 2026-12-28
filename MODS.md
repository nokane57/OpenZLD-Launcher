# Faire un pack de textures ou un mod

Un pack et un mod remplacent des images du jeu. La ROM et le jeu compilé ne changent pas : retirer le fichier rend le jeu d'origine. Rien n'est fourni avec
le launcher, c'est à chacun d'ajouter les siens. Tout ce qui suit vaut pour Ocarina of Time et pour Majora's Mask.

| | Pack de textures | Mod |
|---|---|---|
| Dossier | `data/packs` | `data/mods` |
| Où le choisir | Paramètres, **Textures** | page **Mods** |
| Combien à la fois | un par jeu | autant que voulu, le premier de la liste l'emporte |
| Sert à | refaire tout le jeu | changer quelques images : une tunique, un bouclier, l'affichage |

Un mod passe toujours avant le pack. Modèles 3D, sons, textes et code ne sont pas pris en charge.

## Installer
1. Poser l'archive `.zip` (ou `.rtz`) dans le dossier. Le launcher a un bouton pour l'ouvrir, un autre pour choisir un fichier ; on peut aussi la déposer dans la fenêtre.
2. La choisir dans la liste. Le changement prend effet au prochain lancement du jeu.

L'archive est lue sur place : rien n'est décompressé sur le disque. Un dossier non compressé convient aussi.

## Faire un pack, pas à pas
1. **Extraire.** Ouvrir OpenZLD-Upscaler, « Extraire les textures d'une ROM… », choisir sa ROM, puis un dossier : les images vont dans un nouveau sous-dossier. Compter plus de 5 000 images PNG.
2. **Agrandir ou redessiner.**
   - Agrandir : le dossier extrait est déjà choisi, il ne reste que la taille.
   - Redessiner : ouvrir les PNG dans un logiciel de dessin et les enregistrer sous le même nom, à la taille voulue.
3. **Assembler.** Dans OpenZLD-Upscaler, cocher « En faire un pack de textures (.zip) », donner un nom et le jeu, puis « Agrandir ».
4. **Poser** l'archive dans `data/packs` et la choisir dans le launcher.

Le nom d'une image, par exemple `0a1b2c3d4e5f6789.png`, est l'empreinte qui permet au jeu de la reconnaître. **Ne pas la renommer.** Les images que l'on ne veut
pas changer peuvent être retirées : le jeu garde les siennes. Le sous-dossier `voisins` et le fichier `textures.cfg` aident seulement à l'agrandissement.

Pour savoir quelle image sert où, jouer en enregistrant ce qui est affiché :

```powershell
& "data\moteur\0.24.0\ocarina.exe" --module "data\jeux\pal-1.0\jeu.dll" --dump-textures C:\mes_textures
```

Une même texture a souvent la même empreinte dans toutes les versions d'un jeu, mais pas toujours : essayer le pack sur la version visée.

## OpenZLD-Upscaler
Agrandit toutes les images d'un dossier, sous-dossiers compris. Il marche aussi sur des images quelconques, sans rapport avec le jeu. La source n'est jamais modifiée.

| Réglage | Choix |
|---|---|
| Taille | de ×2 à ×16, un facteur libre, de 480 à 8640 lignes, ou une hauteur libre |
| Style | automatique, dessin (contours nets), photo, pixels (gros points gardés), doux |
| Les bords se raccordent | pour un mur ou un sol qui se répète : aucune couture |
| Redessiner les décors | herbe, pierre, bois du jeu redessinés ; demande un dossier extrait comme ci-dessus |
| Format | PNG ; BC7, quatre fois plus léger pour la carte graphique, conseillé pour un pack ; DDS sans perte |

Il lit PNG, JPEG, BMP, TGA et GIF. « Avant » et « Après » montrent le résultat avant de lancer. Un travail arrêté reprend où il en était.

Pour des images quelconques, « 4K » donne des images de 2 160 lignes. Pour des textures extraites du jeu, c'est l'écran qui compte : « 4K » les agrandit 8 fois, ce
qu'il faut pour jouer en 4K, et « 1080 lignes » 4 fois. Une icône de 16 points n'a pas à faire 2 160 lignes.

L'agrandissement est un calcul, pas une intelligence artificielle : il rend les contours nets, il n'invente pas de détails.

En ligne de commande :

```powershell
& ".\OpenZLD-Upscaler.exe" --source C:\textures --vers C:\textures_x4 --taille x4 --format bc7 --pack data\packs\MonPack.zip --jeu "Ocarina of Time"
```

`--taille` accepte `x4`, `1080p`, `4K`, `8K` ou une hauteur. Autres options : `--style auto|dessin|photo|pixels|doux`, `--raccord`, `--remplacer`, `--sans-matieres`.

## Faire un mod
Une archive contenant `mod.cfg`, une image de présentation si on veut, et un dossier de textures :

```
TuniqueNoire.zip
├── mod.cfg
├── apercu.png
└── textures
    ├── rt64.json
    ├── 0a1b2c3d4e5f6789.png
    └── 89abcdef01234567.dds
```

`mod.cfg`, en UTF-8, une ligne `clé = valeur` par information :

```
format = 1
nom = Tunique noire
jeu = Ocarina of Time
auteur = Moi
version = 1.0
description = La tunique de Link en noir
image = apercu.png
textures = textures
```

| Clé | Sens |
|---|---|
| `format` | `1`, obligatoire |
| `jeu` | `Ocarina of Time` ou `Majora's Mask`, obligatoire |
| `nom`, `description`, `auteur`, `version`, `image` | affichés dans le launcher ; `image` est un PNG du mod |
| `versions`, `regions` | restreignent le mod, par exemple `pal-1.0, pal-1.1` ou `EUROPE` ; absent : toutes |
| `dependances` | noms des mods nécessaires, ou de leurs fichiers |
| `textures` | dossiers contenant un `rt64.json`, séparés par des virgules ; le premier l'emporte |

`rt64.json` relie chaque empreinte à son image :

```json
{
  "configuration": {"autoPath": "rt64", "configurationVersion": 3, "hashVersion": 5, "defaultOperation": "stream", "defaultShift": "half"},
  "textures": [
    {"hashes": {"rt64": "0a1b2c3d4e5f6789"}, "path": "0a1b2c3d4e5f6789.png"},
    {"hashes": {"rt64": "89abcdef01234567"}, "path": "89abcdef01234567.dds"}
  ]
}
```

`"path"` peut porter un autre nom, dans un sous-dossier. `defaultOperation` vaut `stream` (l'image arrive en route ; pour les grosses) ou `stall` (chargée avant
d'être dessinée ; pour les petites). Le plus simple est de laisser OpenZLD-Upscaler écrire ce fichier : le pack qu'il fait est aussi un mod valable.

Le format est celui de RT64 : un pack fait pour RT64 s'installe tel quel, même sans `mod.cfg`.

### Images
- PNG, ou DDS en BC1 à BC7, RGBA8 ou BGRA8, avec leurs réductions (mipmaps) si possible : sans elles, l'image scintille au loin.
- Garder les proportions de l'original. Côté de 16 384 points au plus ; multiple de 4 pour un DDS compressé.
- Noms de fichiers sans accent.

## Si un mod est refusé
Le launcher affiche la raison à côté du nom. Les plus fréquentes :

| Message | Quoi faire |
|---|---|
| ni mod.cfg ni pack de textures RT64 | l'archive ne contient pas `rt64.json` |
| image(s) illisible(s) | l'image nommée est coupée, ou dans un format non prévu : l'enregistrer de nouveau |
| aucune des images que cite rt64.json n'est là | noms ou dossiers différents entre `rt64.json` et l'archive |
| nom de fichier mal codé | retirer les accents des noms |
| chemin interdit | un chemin sort du mod, ou emploie un nom réservé par Windows |

Un mod refusé n'est jamais chargé et n'empêche pas les autres.

## Droits
- Un pack agrandi à partir de la ROM contient des images du jeu : **usage personnel, ne pas le distribuer**.
- Pour partager, ne mettre que des images que l'on a dessinées, ou dont la licence le permet.
- Beaucoup de packs trouvés en ligne interdisent d'en redistribuer une version modifiée, conversion comprise.
