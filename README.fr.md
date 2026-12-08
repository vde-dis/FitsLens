# FitsLens

🇫🇷 Français · [🇬🇧 English](README.md)

**Voir vos images astro directement dans l'Explorateur Windows.** FitsLens affiche des **vignettes pour les images FITS** (`.fits`, `.fit`, `.fts`), comme pour un JPEG : plus besoin d'ouvrir un logiciel pour retrouver la bonne brute.

## Pourquoi FitsLens ?

- 🎯 **Une seule fonction, bien faite** : afficher les vignettes FITS. Pas de visionneuse, pas de traitement, pas de menu en plus : FitsLens s'intègre à l'Explorateur et se fait oublier.
- ⚡ **Rapide** : seules les lignes utiles à la vignette sont lues. Une brute de plusieurs dizaines de Mo s'affiche sans charger le fichier entier en mémoire.
- 🪶 **Ultra léger** : une DLL d'environ 190 Ko, environ 1 000 lignes de C++.
- 📦 **Zéro dépendance** : ni CFITSIO, ni .NET, ni Python, ni redistribuable Visual C++. Le lecteur FITS est intégré et le runtime C++ est lié statiquement.
- 🔓 **Sans droits administrateur** : l'installeur s'installe pour l'utilisateur courant et se désinstalle depuis « Applications installées ».
- 🌈 **Couleurs justes** : débayérisation des brutes de caméra couleur et étirement automatique type STF, pour une vignette lisible même sur une image linéaire très sombre.
- 🔒 **100 % local** : aucune connexion réseau, vos fichiers FITS sont seulement lus, jamais modifiés.
- 🆓 **Libre et gratuit** : code source ouvert sous licence MIT.

## Téléchargement

Téléchargez `FitsLens-Setup-<version>.exe` depuis la page [Releases](https://github.com/gilgamir/FitsLens/releases/latest), lancez-le, puis ouvrez un dossier de fichiers FITS en affichage « Grandes icônes ». Windows 10/11 x64 requis.

## Ce qui est pris en charge

- Images mono : BITPIX 8, 16, 32, 64, -32, -64, avec BZERO/BSCALE ; les NaN sont affichés en noir.
- Cubes couleur RGB (`NAXIS3 = 3`).
- Brutes de caméra couleur : débayérisation selon `BAYERPAT` (RGGB, BGGR, GRBG, GBRG) et `XBAYROFF`/`YBAYROFF`.
- Étirement automatique de type STF (médiane + MAD), par canal pour la couleur.
- Orientation : origine FITS en bas à gauche, sauf `ROWORDER = 'TOP-DOWN'`.
- Premier HDU contenant une image, y compris dans une extension `IMAGE`.
- Rapide sur les gros fichiers : seules les lignes utiles à la vignette sont lues.

Les fichiers compressés (`.fz`, tuiles compressées) ne sont pas gérés.

## Compilation

Il faut Visual Studio 2022 avec la charge de travail C++ (CMake est fourni avec).

```bat
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Le dossier `build\Release` contient alors `fitslens.dll`, `fitslens_cli.exe` et les scripts.

## Installation

Copiez `fitslens.dll` et les `.bat` dans un dossier permanent (par ex. `C:\Program Files\FitsLens`). La DLL est enregistrée à cet endroit : ne la déplacez plus ensuite. Puis lancez :

| Commande | Effet |
|---|---|
| `register.bat` | active les vignettes pour l'utilisateur courant (pas besoin d'être administrateur) |
| `register.bat machine` | active les vignettes pour tous les utilisateurs (à lancer en administrateur) |
| `unregister.bat` / `unregister.bat machine` | désactive les vignettes |
| `rebuild_cache.bat` | vide le cache des vignettes et redémarre l'Explorateur |

Ouvrez ensuite un dossier de fichiers FITS en affichage « Grandes icônes ».

## Installeur à distribuer

```bat
build_installer.bat
```

Ce script compile la DLL puis produit `dist\FitsLens-Setup-<version>.exe` avec Inno Setup 6 (`winget install JRSoftware.InnoSetup`). Pour une nouvelle version, modifiez `project(VERSION ...)` dans `CMakeLists.txt` : l'installeur reprend ce numéro.

L'installeur :
- installe pour l'utilisateur courant dans `%LocalAppData%\Programs\FitsLens`, sans droits administrateur ;
- propose un assistant en français, ou en anglais selon la langue de Windows ;
- ajoute FitsLens dans « Applications installées », d'où on peut le désinstaller ;
- met à jour une version déjà installée si on relance un installeur plus récent ;
- refuse de s'installer ailleurs que sur Windows 10/11 x64. Les PC ARM (Snapdragon) ne sont pas pris en charge.

Pour une installation sans fenêtre, passez `/VERYSILENT` à l'installeur.

L'exécutable n'est pas signé : au premier lancement, Windows SmartScreen affiche « Windows a protégé votre ordinateur ». Il faut cliquer sur **Informations complémentaires** puis **Exécuter quand même**.

## Tests

Tests automatiques du lecteur FITS et du rendu (sans dépendance, exécutables aussi sous Linux) :

```bat
ctest --test-dir build -C Release --output-on-failure
```

Chaque push et chaque pull request lancent le workflow GitHub Actions (`.github/workflows/ci.yml`) : compilation Windows de la DLL, de l'outil en ligne de commande et de l'installeur, rendu des fichiers d'exemple, tests sous AddressSanitizer/UndefinedBehaviorSanitizer sous Linux et deux minutes de fuzzing du lecteur avec libFuzzer (`tests/fuzz_render.cpp`).

Contrôle visuel :

```bat
python tests\make_samples.py
build\Release\fitslens_cli.exe tests\samples\bayer_rggb_topdown.fits out.png 256
build\Release\fitslens_cli.exe tests\samples\rgb_i32.fits out.png 256 --dll build\Release\fitslens.dll
```

Les fichiers de test représentent tous la même scène : un carré blanc en haut à gauche, une tache rouge en haut à gauche, une verte au centre et une bleue en bas à droite. L'option `--dll` passe par l'objet COM, comme le fait l'Explorateur.

## Dépannage

- **Les anciennes icônes restent affichées** : lancez `rebuild_cache.bat`.
- **Impossible de recompiler car la DLL est verrouillée** : l'Explorateur la charge dans des processus `dllhost.exe`. `rebuild_cache.bat` les arrête.
- **Les couleurs d'une brute sont fausses** : `BAYERPAT` est appliqué dans l'ordre des lignes du fichier, comme le font N.I.N.A., ASIAIR et SharpCap. Un logiciel qui écrit le motif dans l'autre sens donnera des couleurs inversées.
- **Les vignettes n'apparaissent pas alors que le handler est enregistré** : vérifiez que l'option « Toujours afficher des icônes, jamais des miniatures » est décochée dans les options de l'Explorateur.

## Licence

FitsLens est distribué sous licence [MIT](LICENSE).
