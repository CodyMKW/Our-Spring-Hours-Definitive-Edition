# Blossom Drop for Wii U (Aroma .wuhb)

The standalone Blossom Drop on the Wii U. It is the same game code as the 3DS version (`3ds/bd/source/`) running on the SDL2 backend
(`3ds/source_sdl/plat_sdl.c`, built with `-D__WIIU__` for wut + wiiu-sdl2). Built by `.github/workflows/build-blossom-wiiu.yml` and published to the
**blossom-wiiu-latest** release.

## Install
1. Use a Wii U with [Aroma](https://aroma.foryour.cafe/).
2. Copy `BlossomDrop.wuhb` to `sd:/wiiu/apps/` (a file there appears in the Aroma menu). Saves go to `sd:/wiiu/apps/BlossomDrop/save/`.
3. If something goes wrong, `sd:/wiiu/apps/BlossomDrop/log.txt` says which content folder was found and whether video/audio/controllers started.

## Controls
| Wii U | Game |
|---|---|
| A / B / X / Y | A / B / X / Y |
| L / R, ZL / ZR | L / R, ZL / ZR |
| + / - | Start / Select |
| D-pad or left stick | Directions |
| GamePad touch | The 3DS touch screen (the right-hand picture; the GamePad shows a copy of the TV) |

Pro Controller, Classic Controller and Wii Remote work through SDL's game-controller mapping.

## Screen layout
One 1280x720 picture, shown on the TV and copied to the GamePad: header with the logo, the 3DS top screen (left, 1.7x) and touch screen (right, 1.7x) in frames, and a controls footer. Touch coordinates are mapped from the GamePad onto the right-hand screen.

## Online play and cross-play
Uses the same relay as the 3DS and web versions (plain `http://bdonlinerelay.codymkw.workers.dev/`, via libcurl) and shows up on the relay's status page with a **Wii U** badge. The Wii U has no friend list the game can read, so you play with a **room code**: on the Online screen press Room code, type the same code as your opponent (on a 3DS, a Wii U or in the web version's "Play on 3DS" tab) and challenge them. The on-screen keyboard: touch keys or D-pad + A, B = delete, + = OK, - = cancel. You appear as `Player###`.

## Differences from the 3DS version
- No friend list (room codes instead), no 3ds-Achievements tracker (in-game achievements work the same).
- Sound is generated in code exactly like the 3DS version.
- If something goes wrong, `sd:/wiiu/apps/BlossomDrop/log.txt` records content folder, video/audio/controllers and network state.

## Build locally
`sh 3ds/tools/build_bd_wiiu.sh OUT_DIR` with devkitPPC, wut, `wiiu-sdl2`, `wiiu-sdl2_ttf` (via `dkp-pacman`) and Python 3 + Pillow.
