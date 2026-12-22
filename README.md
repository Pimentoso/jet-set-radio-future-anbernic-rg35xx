# Jet Set Radio Future for KNULLI

A native ARM64 port of **Jet Set Radio Future** for the Anbernic RG35XX H (Allwinner H700, Mali-G31), based on [Jet2](https://github.com/2Jet2Set/Jet2/tree/72c60ad44048ad772cb771bacf236996f25249bc) and [Jet2Decomp](https://github.com/2Jet2Set/Jet2Decomp/tree/96976d820f34572e43eef3a65270e2473da8e61f). It runs offline at **640×480** by default.

You need your own **standalone USA Xbox ISO**. The ZIP contains no disc data. Other regions and the Sega GT 2002 combo disc are unsupported.

## Install

1. Extract `jsrf-knulli-test.zip` directly into `roms/ports/`. The launcher and the game folder should sit side by side.
2. Copy exactly one `.iso` into `jetsetradiofuture/`, beside `jsrf`. Spaces in the filename are fine. Use a filesystem that supports files larger than 4 GiB. Allow about **10.5 GB free** before copying the retail ISO, or **2.6 GB additional space** if it is already on the card.
3. Refresh the Ports list in KNULLI and launch **Jet Set Radio Future**. The first launch extracts about 2.5 GB before the game window opens. Keep the handheld powered on while it works.

```text
roms/ports/
├── Jet Set Radio Future.sh
└── jetsetradiofuture/
    ├── JSRF - Jet Set Radio Future (USA).iso
    ├── jsrf
    ├── lib/
    └── …other packaged files
```

Once the game starts successfully, you can remove the ISO from the card. Keep the extracted `game/` directory for future launches.

## Controls

**Hold Hotkey and press Start to quit.** This is the only port shortcut. The free-camera, hide-HUD and skip-song shortcuts are disabled.

| RG35XX H button | Xbox button |
| --- | --- |
| B (bottom) | A — jump |
| A (right) | B |
| Y (left) | X |
| X (top) | Y |

If the face buttons are reversed on your setup, create an empty file named `no_face_swap` beside `jsrf`. Remove it to restore the default mapping.

## Saves and updates

Close the game and back up `jetsetradiofuture/save/` and `jetsetradiofuture/jsrf.ini`. Extract the updated ZIP into `roms/ports/`, replacing the packaged files. Keep the existing game folder and its contents. The launcher creates `jsrf.ini` from `default.ini` only when it is missing, so updates preserve your settings.

## Performance and settings

The Garage and Dogenzaka Hill reached 30 FPS or more in short handheld tests with a warm shader cache. New areas and effects can cause temporary stutters while shaders compile. A sustained 30 FPS is not guaranteed.

To trade detail for speed, close the game and edit `renderscale` in `jetsetradiofuture/jsrf.ini`. The HUD and menus stay at 640×480.

| Setting | Gameplay resolution |
| --- | --- |
| `renderscale=100` | 640×480 (default) |
| `renderscale=75` | 480×360 |
| `renderscale=50` | 320×240 |

The game runs at 60 simulation ticks per second with automatic frame skipping. The default stereo mix skips Xbox DSP effects to reduce CPU use. Setting `xboxdsp=1` restores those effects and may cause audio dropouts.

## Troubleshooting

- **ISO rejected.** The [importer](port/disc.py) checks the Xbox filesystem and the SHA-256 of `default.xbe` inside the disc. The expected executable hash is `fd19055756719893c466302809b433b785ecf5732df0441286f3f605f0f3ef9c`.
- **Extraction interrupted.** With the game closed, remove only leftover `game.partial-*` folders and retry. The importer refuses to overwrite an existing `game/`. If that directory is incomplete, move it aside before retrying with the ISO.
- **Rendering problems after an update.** Close the game and move `shaders/` aside to rebuild the shader cache. Expect some stuttering as it fills again.
- **Startup fails.** Run the launcher from a terminal to see errors. The packaged game does not create diagnostic logs or record controller input.

## Build on Apple Silicon

Use Docker Desktop with Linux ARM64 support, Git, Python 3, rsync, curl, bsdtar and unrar. From the repository root, run the following commands with Docker running.

```sh
git submodule update --init --recursive
mkdir -p logs
docker build --platform linux/arm64 -f port/Dockerfile -t jet2-h700 upstream >logs/image.log 2>&1
port/sdk.sh >logs/sdk.log 2>&1
port/build.sh >logs/build.log 2>&1
port/package.sh >logs/package.log 2>&1
```

The output is `build/jsrf-knulli-test.zip`. If you already have the Xbox XDK 4361 headers, put them in `build/sdk/XDK/xbox/include/` and skip `port/sdk.sh`. The helper verifies the archive checksum and extracts headers without running the installer. Keep SDK files and game data out of Git.

The build uses LLVM 20 on Ubuntu 22.04 and applies the port changes to a disposable copy of the pinned sources. KNULLI's SDL2 drives the fullscreen OpenGL ES display. SDL3 handles controllers and audio. The [renderer](port/gpu_es.cpp) uses a dedicated graphics thread and caches translated shaders and linked programs. See the [shader compiler](port/compiler/shader.cpp) and [platform patches](port/patch.py) for implementation details.

## Local checks

After building, put one standalone USA `.iso` in `gamedata/`. Skip the extraction command if `build/game/` is already prepared.

```sh
python3 port/check_package.py >logs/validation.log 2>&1
(cd build && python3 ../port/disc.py ../gamedata/*.iso) >logs/extract.log 2>&1
port/retest.sh >logs/normal.log 2>&1
```

These checks validate the archive and boot the packaged executable via the launcher and directly. The smoke test checks that a save marker survives and that no diagnostic files or routine console output appear.

For optional scene, resolution and virtual controller tests, build the separate diagnostic executable.

```sh
port/build.sh --diagnostics >logs/diagnostics.log 2>&1
JSRF_START=1,0,0 JSRF_EXIT=p4,18 port/test.sh >logs/garage.log 2>&1
JSRF_START=1,10,0 JSRF_EXIT=p5,18 port/test.sh >logs/dogenzaka.log 2>&1
port/scale_test.sh >logs/scale.log 2>&1
port/pad_test.sh >logs/pad.log 2>&1
```

The diagnostic scripts use `build/diagnostics/jsrf` in isolated containers with software rendering and dummy audio. Measure performance on the handheld. The packager uses only the release build in `build/work/`.

## Credits and distribution

The controller mapping helper is adapted from [kirklandsig's Halo port for KNULLI](https://github.com/kirklandsig/halo-ce-anbernic-rg35xx/tree/f0ff9e969a9397bab4c171b2c20e5cf7ab7f498f/port/knulli). Dependency notices are included in `jetsetradiofuture/NOTICES.txt`.

The ZIP is for private testing. It contains compiled game code. Jet2Decomp is CC0, and the pinned Jet2 checkout has no top-level licence granting redistribution. Confirm redistribution permissions before publishing the binary.
