# Blossom Drop for Wii U (Aroma .wuhb)

The standalone Blossom Drop on the Wii U. It is the same game code as the 3DS version (`3ds/bd/source/`) running on the SDL2 backend
(`3ds/source_sdl/plat_sdl.c`, built with `-D__WIIU__` for wut + wiiu-sdl2). Built by `.github/workflows/build-blossom-wiiu.yml` and published to the
**blossom-wiiu-latest** release.

## Install
1. Use a Wii U with [Aroma](https://aroma.foryour.cafe/).
2. Copy `BlossomDrop.wuhb` to `sd:/wiiu/apps/` (a file there appears in the Aroma menu). Saves go to `sd:/wiiu/apps/BlossomDrop/save/`.
3. If something goes wrong, `sd:/wiiu/apps/BlossomDrop/log.txt` says which content folder was found and how the screens were set up.
4. `BlossomDrop-mirror.wuhb` is a fallback build (see "Two builds" below); keep only one of them on the SD card at a time.

## Controls
| Wii U | Game |
|---|---|
| A / B / X / Y | A / B / X / Y |
| L / R, ZL / ZR | L / R, ZL / ZR |
| + / - | Start / Select |
| D-pad or left stick | Directions |
| GamePad touch | The 3DS touch screen (the picture on the GamePad) |

Pro Controller, Classic Controller and Wii Remote work through SDL's game-controller mapping. HOME works as usual (the dual build shuts down OSScreen and re-enables GX2 output around the HOME menu; a `home_try` marker plus a `home_level` file in the save folder step down to a plainer method if a previous attempt crashed).

The GamePad is read only through `VPAD`; SDL is told not to open it, because SDL's Wii U driver drains the same VPAD queue and was stealing touch samples. The 8 side buttons beside the touch screen (L Y B − / R X A +) are touch targets. `log.txt` prints `controller N: <name>` for each SDL controller and a perf line every 300 frames.

## Screen layout (BlossomDrop.wuhb)
Both displays are drawn separately, so each gets its own layout:
- **TV, "Console" layout (default):** the 3DS top screen at 2x in a framed panel, the touch screen mirrored beside it for anyone watching, a status panel (Online/Offline, controller), a header with the logo and a controls footer, over an animated petal background.
- **TV, "Theater" layout:** press **ZL + ZR** together to switch: the top screen at 3x, full height, with a petal border.
- **GamePad:** the touch screen at 2x in the middle of the 854x480 display, logo and status on the left, a controls cheat-sheet on the right.
- The SDL2 port for Wii U can only mirror one picture to both displays, so this build does not use SDL video at all: a small built-in pixel renderer (not SDL's software renderer, which was far too slow on the Wii U CPU) draws the two 3DS screens and composes the TV/GamePad pictures in memory and the program writes the pixels to the TV and GamePad itself through `OSScreen` (coreinit). Buttons/touch come from `VPAD` (GamePad) and SDL (other controllers), HOME/exit from `ProcUI`. The row pitch of each OSScreen buffer is measured at start-up (two marker pixels are plotted and searched for) and logged to `log.txt`; if that fails it falls back to plotting pixel by pixel (slow but correct).
- `log.txt` starts with `build dual-screen <date>` for this build and `build mirror <date>` for the fallback, so you can tell which one actually ran.

## Two builds
| File | Screens | Notes |
|---|---|---|
| `BlossomDrop.wuhb` ("Blossom Drop" in Aroma) | TV = top screen (+ touch mirror), GamePad = touch screen | default; software-rendered, so a bit heavier on the CPU |
| `BlossomDrop-mirror.wuhb` ("Blossom Drop (mirror)" in Aroma) | one 1280x720 picture (both 3DS screens side by side, header, controls bar) on the TV, GamePad mirrors it | the earlier SDL/GPU build, compiled with `-DBD_WIIU_MIRROR`; use it if the default misbehaves |

## Online play and cross-play
Uses the same relay as the 3DS and web versions (plain `http://bdonlinerelay.codymkw.workers.dev/`, via libcurl) and shows up on the relay's status page with a **Wii U** badge. The Wii U has no friend list the game can read, so you play with a **room code**: on the Online screen press Room code, type the same code as your opponent (on a 3DS, a Wii U or in the web version's "Play on 3DS" tab) and challenge them. The on-screen keyboard: touch keys or D-pad + A, B = delete, + = OK, - = cancel. You appear as `Player###` until you press Name on the Online screen (ABC/abc key toggles case).

## Differences from the 3DS version
- No friend list (room codes instead), no 3ds-Achievements tracker (in-game achievements work the same).
- Sound is generated in code exactly like the 3DS version.
- If something goes wrong, `sd:/wiiu/apps/BlossomDrop/log.txt` records content folder, video/audio/controllers and network state.

## Build locally
`sh 3ds/tools/build_bd_wiiu.sh OUT_DIR` with devkitPPC, wut, `wiiu-sdl2`, `wiiu-sdl2_ttf` (via `dkp-pacman`) and Python 3 + Pillow.
