# FitsLens

[🇫🇷 Français](README.fr.md) · 🇬🇧 English

**See your astro images right in Windows File Explorer.** FitsLens shows **thumbnails for FITS images** (`.fits`, `.fit`, `.fts`), just like for a JPEG: no need to open another program to find the right sub.

## Why FitsLens?

- 🎯 **One job, done well**: showing FITS thumbnails. No viewer, no processing, no extra menus: FitsLens plugs into Explorer and stays out of your way.
- ⚡ **Fast**: only the rows needed for the thumbnail are read. A raw frame of several tens of MB shows up without loading the whole file into memory.
- 🪶 **Very lightweight**: a DLL of about 190 KB, about 1,000 lines of C++.
- 📦 **No dependencies**: no CFITSIO, no .NET, no Python, no Visual C++ redistributable. The FITS reader is built in and the C++ runtime is statically linked.
- 🔓 **No admin rights needed**: the installer installs for the current user and can be uninstalled from "Installed apps".
- 🌈 **Accurate colors**: debayering of one-shot-color camera raws and an automatic STF-style stretch, so the thumbnail is readable even for a very dark linear image.
- 🔒 **100% local**: no network connection; your FITS files are only read, never modified.
- 🆓 **Free and open source**: released under the MIT license.

## Download

Download `FitsLens-Setup-<version>.exe` from the [Releases](https://github.com/gilgamir/FitsLens/releases/latest) page, run it, then open a folder of FITS files in "Large icons" view. Requires Windows 10/11 x64.

## What is supported

- Mono images: BITPIX 8, 16, 32, 64, -32, -64, with BZERO/BSCALE; NaN values are shown as black.
- RGB color cubes (`NAXIS3 = 3`).
- Color camera raws: debayering according to `BAYERPAT` (RGGB, BGGR, GRBG, GBRG) and `XBAYROFF`/`YBAYROFF`.
- Automatic STF-style stretch (median + MAD), per channel for color images.
- Orientation: FITS origin at the bottom left, unless `ROWORDER = 'TOP-DOWN'`.
- First HDU containing an image, including in an `IMAGE` extension.
- Fast on large files: only the rows needed for the thumbnail are read.

Compressed files (`.fz`, tile-compressed images) are not supported.

## Building

You need Visual Studio 2022 with the C++ workload (CMake is included).

```bat
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

The `build\Release` folder then contains `fitslens.dll`, `fitslens_cli.exe` and the scripts.

## Manual installation

Copy `fitslens.dll` and the `.bat` files to a permanent folder (e.g. `C:\Program Files\FitsLens`). The DLL is registered at that location, so do not move it afterwards. Then run:

| Command | Effect |
|---|---|
| `register.bat` | enables thumbnails for the current user (no admin rights needed) |
| `register.bat machine` | enables thumbnails for all users (run as administrator) |
| `unregister.bat` / `unregister.bat machine` | disables thumbnails |
| `rebuild_cache.bat` | clears the thumbnail cache and restarts Explorer |

Then open a folder of FITS files in "Large icons" view.

## Building the installer

```bat
build_installer.bat
```

This script builds the DLL, then produces `dist\FitsLens-Setup-<version>.exe` with Inno Setup 6 (`winget install JRSoftware.InnoSetup`). For a new version, change `project(VERSION ...)` in `CMakeLists.txt`: the installer uses that number.

The installer:
- installs for the current user in `%LocalAppData%\Programs\FitsLens`, without admin rights;
- shows a wizard in French or English depending on the Windows language;
- adds FitsLens to "Installed apps", from where it can be uninstalled;
- updates an existing installation when a newer installer is run;
- only installs on Windows 10/11 x64. ARM PCs (Snapdragon) are not supported.

For a silent installation, pass `/VERYSILENT` to the installer.

The executable is not signed: on first launch, Windows SmartScreen shows "Windows protected your PC". Click **More info**, then **Run anyway**.

## Tests

Automated tests of the FITS reader and the rendering (no dependencies, also run on Linux):

```bat
ctest --test-dir build -C Release --output-on-failure
```

Every push and pull request runs the GitHub Actions workflow (`.github/workflows/ci.yml`): Windows build of the DLL, CLI and installer, rendering of the sample files, tests under AddressSanitizer/UndefinedBehaviorSanitizer on Linux, and two minutes of fuzzing of the reader with libFuzzer (`tests/fuzz_render.cpp`).

Visual check:

```bat
python tests\make_samples.py
build\Release\fitslens_cli.exe tests\samples\bayer_rggb_topdown.fits out.png 256
build\Release\fitslens_cli.exe tests\samples\rgb_i32.fits out.png 256 --dll build\Release\fitslens.dll
```

All test files show the same scene: a white square at the top left, a red spot at the top left, a green one in the center and a blue one at the bottom right. The `--dll` option goes through the COM object, as Explorer does.

## Troubleshooting

- **Old icons are still shown**: run `rebuild_cache.bat`.
- **Cannot rebuild because the DLL is locked**: Explorer loads it in `dllhost.exe` processes. `rebuild_cache.bat` stops them.
- **A raw frame has wrong colors**: `BAYERPAT` is applied in the file's row order, as N.I.N.A., ASIAIR and SharpCap do. Software that writes the pattern the other way round will give swapped colors.
- **Thumbnails do not appear although the handler is registered**: make sure "Always show icons, never thumbnails" is unchecked in Explorer's folder options.

## License

FitsLens is released under the [MIT](LICENSE) license.
